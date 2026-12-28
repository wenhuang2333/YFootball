#include "Match3D/CampNouStreet.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include <cmath>

// Street coordinates and lengths are in site metres. Convert the mirrored Y
// once, when writing a component transform. All paths are closed.
namespace CampStreet
{
constexpr double Turn=6.28318530717958647692;
constexpr double SignalPeriod=39.;
constexpr double PedestrianOn=16.95,PedestrianOff=37.9;
constexpr double HalfTrack=.91075; // centre of a Matchday tyre cross section
constexpr double TableTop=.026,TableEdge=2.82,TableSlope=4.30;
constexpr double Arm=.313,UpperLeg=.448,LowerLeg=.428;
constexpr double Stride=1.306,Contact=.574;
constexpr int32 Channels=21;
enum EPart : int32
{
    Top0,Top1,Top2,Head0,Head1,Head2,Thigh,Calf,Shoe,Upper,Lower,Canopy,
    Body0,Body1,Axle0,Axle1,Taxi,Shuttle,Crossing,PartCount
};

static double Cycle(double Value,double Length)
{
    return Value-Length*std::floor(Value/Length);
}

static FVector WorldPoint(FVector2D Point,double Height)
{
    return FVector(Point.X*100.,-Point.Y*100.,Height*100.);
}
// The raised crossing has two gentle approaches, not a row of steps.
// Its profile also controls the pitch of the vehicle and pedestrian contact.
static double RoadHeight(const FVector2D& P,bool bAcademy,bool bTable)
{
    const double D=std::abs(P.X-(bAcademy?15.:8.));
    const double DefaultLevel=bAcademy?.001:.006;
    if(!bTable || D>TableSlope+1. || std::abs(P.Y+(bAcademy?36.:331.31))>(bAcademy?8.2:14.))return DefaultLevel;
    const double Base=bAcademy?0.:P.Y>-331.31?.005:.001;
    const double Ramp=FMath::Clamp((TableSlope-D)/(TableSlope-TableEdge),0.,1.);
    const double Blend=FMath::Clamp(D-TableSlope,0.,1.);
    return FMath::Lerp(FMath::Lerp(Base,TableTop,Ramp)+.001,DefaultLevel,Blend);
}

static double StepLevel(FVector2D P,bool bAcademy,bool bZebra,bool bTable)
{
    if(!bZebra)return bAcademy?.051:P.Y>-129.?-.017:.007;
    const double Y=P.Y;
    if(bAcademy)
    {
        if(Y>-28.)return std::abs(Y+27.313)<.30?.070:.051;
        if(Y< -44.)return std::abs(Y+44.728)<.30?.034:.016;
        return .035;
    }
    if(Y< -355.2 || Y> -303.17)return -.031;
    if(std::abs(Y+317.93)<.30 || std::abs(Y+344.323)<.30)return .036;
    if(std::abs(Y+324.107)<5.24 || std::abs(Y+338.493)<5.24)return bTable?.033:.0325;
    return .016;
}

static FLinearColor Tint(uint32 RGB)
{
    return FLinearColor::FromSRGBColor(FColor((RGB>>16)&255,(RGB>>8)&255,RGB&255));
}
struct FAttire
{
    float RGB[Channels]={};
    void Set(int32 Offset,const FLinearColor& Dye)
    {
        RGB[Offset]=Dye.R; RGB[Offset+1]=Dye.G; RGB[Offset+2]=Dye.B;
    }
};
struct FBatch
{
    TArray<FTransform> Matrices,Previous;
    TArray<float> Colors;
    void Clear()
    {
        Matrices.Reset();
        Colors.Reset();
    }
    void Add(const FTransform& Transform,const FAttire& Values)
    {
        Matrices.Add(Transform);
        Colors.Append(Values.RGB,Channels);
    }
    void Publish(UInstancedStaticMeshComponent* Component,bool bDye,bool bResetMotion)
    {
        const int32 N=Matrices.Num();
        const bool Rebuild=Component->GetInstanceCount()!=N;
        if(Rebuild)
        {
            Component->ClearInstances();
            if(N) Component->AddInstances(Matrices,false,false,false);
        }
        if(!N){Previous.Reset();return;}
        if(Rebuild || bDye)
            Component->SetCustomData(0,N-1,TConstArrayView<float>(Colors),false);
        // Supply bone, axle and vehicle motion to temporal reconstruction.
        // Never reuse history across camera cuts or different instance lists.
        if(!Rebuild)
        {
            const auto& Last=(bResetMotion || Previous.Num()!=N)?Matrices:Previous;
            Component->BatchUpdateInstancesTransforms(0,Matrices,Last,false,true,false);
        }
        else Component->MarkRenderStateDirty();
        Previous=Matrices;
    }
};

struct FRoute
{
    TArray<FVector2D> P;
    TArray<double> M;
    TArray<double> Stop;
    double Length=0;
    void Append(FVector2D V)
    {
        if(P.Num())
        {
            const double Arc=(P.Last()-V).Size();
            if(Arc<.00001) return;
            Length+=Arc;
        }
        P.Add(V); M.Add(Length);
    }
    void Round(const TArray<FVector2D>& Vertices,double Radius)
    {
        const int32 N=Vertices.Num();
        for(int32 I=0;I<N;++I)
        {
            const FVector2D B=Vertices[I],BA=Vertices[(I+N-1)%N]-B,BC=Vertices[(I+1)%N]-B;
            const FVector2D A=B+BA.GetSafeNormal()*FMath::Min(BA.Size()*.45,Radius);
            const FVector2D C=B+BC.GetSafeNormal()*FMath::Min(BC.Size()*.45,Radius);
            for(int32 K=0;K<=10;++K)
            {
                const double U=double(K)/10.,V=1.-U;
                Append(A*(V*V)+B*(2.*V*U)+C*(U*U));
            }
        }
        Append(P[0]);
    }
    void StopAt(double X,double Y)
    {
        const FVector2D Goal(X,Y);
        double Min=1.e9,Chain=0;
        for(int32 I=1;I<P.Num();++I)
        {
            const FVector2D Delta=P[I]-P[I-1];
            const double U=FMath::Clamp((Goal-P[I-1]).Dot(Delta)/Delta.SizeSquared(),0.,1.);
            const double Dist=(Goal-P[I-1]-U*Delta).Size();
            if(Dist<Min){Min=Dist;Chain=FMath::Lerp(M[I-1],M[I],U);}
        }
        Stop.Add(Chain);
    }
    FVector2D Sample(double Chain) const
    {
        const double D=Cycle(Chain,Length);
        int32 Lo=0,Hi=P.Num()-1;
        while(Hi>Lo+1)
        {
            const int32 Mid=(Hi+Lo)/2;
            if(M[Mid]<=D) Lo=Mid; else Hi=Mid;
        }
        return FMath::Lerp(P[Lo],P[Hi],(D-M[Lo])/(M[Hi]-M[Lo]));
    }
    double Bend(double Chain) const
    {
        const FVector2D A=Sample(Chain-3.),B=Sample(Chain),C=Sample(Chain+3.);
        // Reverse the signed turn once for the mirrored Y axis in UE.
        const FVector2D In=B-A,Out=C-B;
        return std::atan2(In.Y*Out.X-In.X*Out.Y,In.Dot(Out))/3.;
    }
};

struct FCar
{
    int32 Route=0,Next=0,Type=0;
    double Chain=0.,Speed=0.,Cruise=0.,Acceleration=0.,Travel=0.,Step=0.;
    double Bend=0.,Brake=0.;
    double WheelTravel[4]={};
    int32 CommittedLine=INDEX_NONE;
    double Half() const {return Type==3?3.415:2.38;}
    double Rear() const {return Type==3?2.055:1.467;}
    double Front() const {return Type==3?2.055:1.44;}
    double Track() const {return HalfTrack*(Type==3?1.103:1.);}
    double WheelYaw(double Side) const
    {
        return std::atan2((Front()+Rear())*Bend,1.-Side*Track()*Bend);
    }
    void IntegrateWheels(double Target,double Dt)
    {
        // Each wheel follows its own circular arc about the instantaneous
        // turn centre on the rear axle. Travel is integrated in metres.
        const double Limit=Type==3?.185:.235;
        const double Aim=FMath::Clamp(Target,-Limit,Limit);
        const double Old=Bend;
        Bend+=FMath::Clamp(Aim-Bend,-.49*Dt,.49*Dt);
        const double K=.5*(Old+Bend);
        const double Centre=Step/std::sqrt(1.+FMath::Square(Rear()*K));
        for(int32 J=0;J<2;++J)
        {
            const double Local=1.-(J?1.:-1.)*Track()*K;
            WheelTravel[J]+=Centre*std::hypot(Local,(Rear()+Front())*K);
            WheelTravel[J+2]+=Centre*Local;
        }
    }
    FAttire Finish;
};
enum class EActivity : uint8 { Walk, Serve, Order, Wait, CheckIn, Terrace };
struct FPerson
{
    int32 Lane=0,Style=0,Face=0;
    double Start=0.,Phase=0.,Height=1.,Build=1.,Sway=0.,Pick=0.,Jitter=0.;
    EActivity Activity=EActivity::Walk;
    FVector2D Position=FVector2D::ZeroVector,Direction=FVector2D::ZeroVector;
    double Floor=0.,GroupPhase=0.,Delay=0.;
    FAttire Suit;
};
struct FLane
{
    // Two parallel paths joined by semicircular turns. A crossing group
    // makes exactly one half-lap per signal cycle and waits at each kerb.
    FVector2D Centre;
    double Straight=0.,Radius=1.,Speed=1.;
    bool bHorizontal=false,bZebra=false;
    double Half() const {return Straight+.5*Turn*Radius;}
    double Length() const {return 2.*Half();}
    void Place(double D,double Lateral,FVector2D& Here,FVector2D& Facing) const
    {
        const double T=Cycle(D,Length());
        const bool Back=T>=Half();
        const double Q=Back?T-Half():T;
        const double R=Radius+Lateral;
        FVector2D Offset;
        if(Q<Straight)
        {
            Offset=FVector2D(R,Q-.5*Straight);
            Facing=FVector2D(0.,1.);
        }
        else
        {
            const double A=(Q-Straight)/Radius;
            Offset=FVector2D(R*std::cos(A),.5*Straight+R*std::sin(A));
            Facing=FVector2D(-std::sin(A),std::cos(A));
        }
        if(Back){Offset=-Offset;Facing=-Facing;}
        if(bHorizontal){Swap(Offset.X,Offset.Y);Swap(Facing.X,Facing.Y);}
        Here=Centre+Offset;
        if(Speed<0.) Facing=-Facing;
    }
};
struct FBeam
{
    double Distance;
    FVector Centre;
    double Angle,Spacing;
};
}

struct FCNStreetWorld
{
    TArray<CampStreet::FRoute> Routes;
    TArray<CampStreet::FCar> Cars;
    TArray<CampStreet::FLane> Lanes;
    TArray<CampStreet::FPerson> People;
    CampStreet::FBatch Batches[CampStreet::PartCount];
    TArray<CampStreet::FBeam> Beams;
    bool bAcademy=false,bOutside=true,bCloth=true,bAudit=false,bHubs=false;
    int32 PriorLamp=-1;
#if WITH_EDITOR
    int32 ConflictSamples=0,CrossingPasses=0;
    double MaxSteer=0.;
#endif
    FVector DetailEye=FVector(1.e8);
    double Clock=0.,WalkTime=0.,LastLog=-1.;
    FVector4 PreviousSky=FVector4(-1.,-1.,-1.,-1.);
    int32 LastRain=-1,LastSignal=-1;
    double Phase() const {return CampStreet::Cycle(Clock+8.5,CampStreet::SignalPeriod);}
    int32 Light() const {const double T=Phase();return T<12.?0:T<15.?1:2;}

    explicit FCNStreetWorld(bool bSchool):bAcademy(bSchool)
    {
        using namespace CampStreet;
        FRandomStream Rand(bSchool?1979:1899);
        bAudit=FParse::Param(FCommandLine::Get(),TEXT("CNStreetAudit"));
        if(bSchool)
        {
            for(int32 J=0;J<2;++J)
            {
                auto& Path=Routes.AddDefaulted_GetRef();
                const double D=J?-2.95:2.95;
                const FVector2D SW(-153.+D,-36.+D),SE(383.-D,-36.+D);
                const FVector2D NW(-153.+D,256.-D),NE(383.-D,256.-D);
                if(J) Path.Round({SE,SW,NW,NE},12.9);
                else Path.Round({SW,SE,NE,NW},7.25);
                Path.StopAt(J?19.5:10.5,-36.+D);
            }
        }
        else
        {
            // The Palau-facing divided carriageway and the eastern roundabout.
            // Ease the tight western return into the 3.8 m service lane.
            // Plan points from the project's les_corts.json, © OpenStreetMap
            // contributors, ODbL. Eased curves use the measured road widths.
            auto& Path=Routes.AddDefaulted_GetRef();
            Path.Round({{-54.36,-318.75},{-36.83,-321.71},{-3.47,-324.89},
                {37.96,-322.05},{69.57,-314.90},{85.98,-311.12},{90.91,-310.69},
                {94.72,-302.48},{100.47,-297.01},{109.12,-293.59},{117.91,-293.82},
                {126.11,-297.47},{131.14,-302.39},{134.82,-309.79},{135.38,-319.88},
                {132.92,-326.97},{127.81,-333.30},{121.46,-337.16},{112.07,-338.75},
                {105.60,-337.52},{95.22,-330.14},{88.54,-328.68},{77.21,-328.74},
                {29.67,-337.48},{1.23,-338.81},{-27.57,-337.94},{-53.06,-334.11}},7.6);
            Path.StopAt(2.39,-324.45);
            Path.StopAt(13.61,-338.18);
        }
        const uint32 Paints[]={0x133d61,0x6d8191,0xd9dee1,0x99242c,0x273b36,0xcca88c,0xf8eee2,0x424857};
        for(int32 J=0;J<Routes.Num();++J)
        {
            const int32 Count=bSchool?16:20;
            const int32 Start=Cars.Num();
            for(int32 I=0;I<Count;++I)
            {
                auto& V=Cars.AddDefaulted_GetRef();
                V.Chain=Routes[J].Length*(I+.52+Rand.FRandRange(-.12f,.12f))/Count;
                V.Route=J;V.Next=Start+(I+1)%Count;
                V.Type=I%11==2?3:I%7==1?2:I%2;
                V.Cruise=(V.Type==3?7.83:9.94)+Rand.FRandRange(-1.23f,.72f);
                V.Speed=FMath::Min(5.6,V.Cruise);
                V.Finish.Set(0,Tint(V.Type==2?0x1c1d21:Paints[Rand.RandRange(0,7)]));
            }
        }
        auto AddLane=[&](FLane Path,int32 N)
        {
            const int32 Lane=Lanes.Add(Path);
            for(int32 J=0;J<N;++J)
            {
                auto& W=People.AddDefaulted_GetRef();
                W.Lane=Lane;
                W.Style=Rand.RandRange(0,2);W.Face=Rand.RandRange(0,2);
                W.Phase=Rand.FRand();W.Pick=Rand.FRand();
                W.Height=Rand.FRandRange(.914f,1.074f);
                W.Build=Rand.FRandRange(.904f,1.124f);
                W.Sway=Rand.FRandRange(-.22f,.22f);
                W.Jitter=Rand.FRand()*Turn;
                W.GroupPhase=(J/3)*2.636+Lane*1.791;
                if(Path.bZebra)
                {
                    W.Start=(bSchool?.16:11.1)+(J%2?Path.Half():0.)-(bSchool?1.87:1.97)*(J/2);
                    W.Delay=.17*(J/2)+.055*W.Phase;
                }
                else
                {
                    const double Spacing=Path.Length()/N;
                    // Groups of two or three share speed and maintain formation.
                    const double Group=J/3*3*Spacing+Path.Length()*Cycle(.1618*Lane,1.)+
                        Spacing*(N%3?.08:.38)*std::sin((J/3)*3.71+2.41*Lane);
                    W.Start=Group+(J%3)*(1.91+Rand.FRandRange(-.085f,.16f))+Rand.FRandRange(-.11f,.11f);
                }
                const int32 Team=Rand.RandRange(0,6);
                const uint32 Tops[]={0x173f97,0xad123b,0x172444,0xe3ad2d,0x457169,0xe4dac6,0x302d37};
                const uint32 Trim[]={0x9d1337,0x163d89,0x862746,0x9b1737,0x22312c,0x6a6279,0x173781};
                const uint32 Skin[]={0xd59669,0xac6f4f,0xe2b393,0x804a33,0xb57d54,0xe3a378};
                const uint32 Hair[]={0x19171b,0x543729,0x282021,0x886142,0x362420};
                const uint32 Denim[]={0x172238,0x3f4f68,0x363942,0x665748,0x262129};
                const uint32 Boot[]={0x2c2738,0x6d182b,0xa69983,0x2e3d55};
                W.Suit.Set(0,Tint(Tops[Team]));
                W.Suit.Set(3,Tint(Trim[Team]));
                W.Suit.Set(6,Tint(Skin[Rand.RandRange(0,5)]));
                W.Suit.Set(9,Tint(Hair[Rand.RandRange(0,4)]));
                W.Suit.Set(12,Tint(Denim[Rand.RandRange(0,4)]));
                W.Suit.Set(15,Tint(Boot[Rand.RandRange(0,3)]));
            }
        };
        if(bSchool)
        {
            // Keep a free corridor to the crossing and the residence. The
            // two loops straddle the trees at Y=-25. End their turns before
            // the signal hardware, outside the waiting groups and bollards.
            AddLane({FVector2D(-7.6,-25.26),33.6,1.38,1.21,true,false},10);
            AddLane({FVector2D(25.4,-25.26),10.6,1.38,-1.04,true,false},6);
            AddLane({FVector2D(15.,-36.),17.72,1.035,1.,false,true},4);
        }
        else
        {
            for(int32 J=0;J<7;++J)
                AddLane({FVector2D(0.,-220.8),125.4,1.57+1.56*J,(J%2?-1.:1.)*(1.18+.053*J),false,false},24+3*(J%3));
            AddLane({FVector2D(8.,-331.75),52.5,1.34,1.,false,true},6);
            // Under the main canopy, the 6 m bays run between the columns
            // at X=0, ±6 and ±12. Turn before the apron of the readers.
            for(int32 J=0;J<4;++J)
                AddLane({FVector2D(-9.+6.*J,-135.86),16.26,1.32,
                    (J%2?-1.:1.)*(1.09+.061*J),false,false},9);
            const int32 Walking=People.Num()-6;
            auto Stand=[&](EActivity Action,FVector2D At,double Floor,double Angle,bool Covered)
            {
                FPerson W=People[Rand.RandRange(0,Walking-1)];
                W.Lane=0; W.Activity=Action; W.Position=At; W.Floor=Floor;
                W.Direction=FVector2D(std::cos(Angle),std::sin(Angle));
                W.Jitter=Rand.FRand()*Turn;
                W.Pick=Covered?2.:Rand.FRand(); W.Phase=Rand.FRand();
                if(Action==EActivity::Serve)
                {
                    W.Style=1; W.Face=1;
                    W.Height=Rand.FRandRange(.956f,1.023f);
                    W.Suit.Set(0,Tint(0x24325a));
                    W.Suit.Set(3,Tint(0x991333));
                }
                People.Add(W);
            };
            for(double Side:{-1.,1.})
            {
                for(double Y:{-165.,-255.})
                {
                    // Aisle stays inside the slab. The espresso machines
                    // occupy the outer bays. Both sales points are central.
                    const double Heading=Side>0.?0.:.5*Turn;
                    for(double Till:{-1.,1.})
                    {
                        Stand(EActivity::Serve,{21.87*Side,Y+Till*.74},.215,
                            Heading+.5*Turn+.071*Side*Till,true);
                        Stand(EActivity::Order,{20.085*Side,Y+Till*1.03},.007,
                            Heading-.24*Side*Till,true);
                    }
                    const double Offset=Y< -200.?1.:-1.;
                    Stand(EActivity::Wait,{18.76*Side,Y+Offset*1.33},.007,Heading+.19*Side,false);
                    Stand(EActivity::Wait,{17.13*Side,Y+Offset*1.71},.007,Heading-.07*Side,false);
                    if(Side<0. || Y< -200.)
                        Stand(EActivity::Wait,{18.49*Side,Y-Offset*1.2},.007,Heading-.16*Side,false);
                }
                for(int32 J=0;J<4;++J)
                {
                    const double X=Side*(2.55+J*5.1);
                    Stand(EActivity::CheckIn,{X+.37,-122.14},-.017,Turn*.25-.33,true);
                    Stand(EActivity::Wait,{X-.21,-123.31},-.017,Turn*.25+.09*Side,true);
                    if(J%2) Stand(EActivity::Wait,{X+.01,-124.41},-.017,Turn*.25-.12*Side,true);
                }
            }
            // Balcony slabs follow the same superellipse as CN_Promenades.
            // The gaps after the fins start at 0.024 radians in each pair
            // of bays. Leave the approach to the southern sign clear.
            const double Deck[]={8.1,21.9,36.6,51.};
            const double Rim[]={78.,79.,80.,79.};
            for(int32 Level=0;Level<4;++Level)
                for(int32 J=Level*2;J<92;J+=8)
                {
                    const double D=Rim[Level]-1.29;
                    const int32 Pair=Rand.FRand()>.26?2:1;
                    const double Pivot=J+(Rand.FRand()>.48?.605:1.44);
                    for(int32 K=0;K<Pair;++K)
                    {
                        const double A=Turn*Pivot/92.+(K-.5)*.0087;
                        const double U=std::cos(A),V=std::sin(A);
                        const double F=std::pow(std::pow(std::abs(U),2.55)+std::pow(std::abs(V),2.55),-1./2.55);
                        const FVector2D At((64.+D)*U*F,(44.+D)*V*F);
                        if(!Level && At.Y< -100. && std::abs(At.X)<25.) continue;
                        const double Gaze=Pair==2?(K?-.38:.27):-.11;
                        Stand(EActivity::Terrace,At,Deck[Level]+.001,A+Gaze,true);
                    }
                }
        }
    }

    void Advance(double Dt,double Wet)
    {
        using namespace CampStreet;
        // Read all positions before advancing the column. A green-to-amber
        // decision uses stopping distance, so a car already committed clears.
        const double SpeedFactor=1.-.27*Wet;
        WalkTime+=Dt*(1.-.105*Wet);
        for(double Left=Dt;Left>0.;)
        {
            const double Step=FMath::Min(Left,.035);
            const int32 Lamp=Light();
            for(auto& V:Cars)
            {
                const auto& Path=Routes[V.Route];
                const auto& Leader=Cars[V.Next];
                double Gap=Cycle(Leader.Chain-V.Chain,Path.Length)-V.Half()-Leader.Half();
                double Ahead=Leader.Speed;
                if(!Lamp)V.CommittedLine=INDEX_NONE;
                else
                {
                    for(int32 I=0;I<Path.Stop.Num();++I)
                    {
                        const double D=Cycle(Path.Stop[I]-V.Chain-V.Half(),Path.Length);
                        // Decide once as yellow begins. A vehicle that has
                        // room to stop must not change its mind halfway
                        // through braking. Admit a committed vehicle only if
                        // the entire body can clear the pedestrian corridor.
                        if(Lamp==1 && PriorLamp!=1 && D<Gap &&
                           D<.46*V.Speed+V.Speed*V.Speed/8. &&
                           D+2.*V.Half()+8.45<4.90*V.Speed)
                            V.CommittedLine=I;
                        if(D<Gap && (Lamp==2 || I!=V.CommittedLine))
                        {
                            Gap=D;
                            Ahead=0.;
                        }
                    }
                }
                const double Curve=std::abs(Path.Bend(V.Chain+6.));
                const double Top=FMath::Min(V.Cruise*SpeedFactor,
                    std::sqrt((V.Type==3?1.94:2.56)/FMath::Max(.002,Curve)));
                const double Buffer=1.28+FMath::Max(0.,V.Speed*(1.22+.49*Wet)+V.Speed*(V.Speed-Ahead)/3.74);
                const double Sqr=FMath::Square(V.Speed/Top);
                V.Acceleration=FMath::Max(-5.5,1.56*(1.-Sqr*Sqr-FMath::Square(Buffer/FMath::Max(.3,Gap))));
                V.Step=FMath::Clamp(Step*(V.Speed+.5*V.Acceleration*Step),0.,FMath::Max(0.,Gap-.77));
                if(bHubs) V.IntegrateWheels(Path.Bend(V.Chain+.5*V.Step),Step);
                V.Brake=FMath::Clamp(V.Brake+Step*((V.Acceleration<-.83 || V.Speed<.54)?13.:-5.6),0.,1.);
            }
            PriorLamp=Lamp;
            for(auto& V:Cars)
            {
                V.Speed=FMath::Clamp(V.Speed+V.Acceleration*Step,0.,2.*V.Step/Step);
                V.Chain=Cycle(V.Chain+V.Step,Routes[V.Route].Length);
                V.Travel+=V.Step;
#if WITH_EDITOR
                if(bAudit)
                {
                    const FVector2D At=Routes[V.Route].Sample(V.Chain);
                    const double Dx=std::abs(At.X-(bAcademy?15.:8.));
                    const double Dy=std::abs(At.Y+(bAcademy?36.:331.31));
                    if(Dy<(bAcademy?8.2:14.) && Dx<2.61+V.Half())
                    {
                        ++CrossingPasses;
                        if(Phase()>PedestrianOn && Phase()<PedestrianOff)++ConflictSamples;
                    }
                    MaxSteer=FMath::Max(MaxSteer,std::abs(V.WheelYaw(V.Bend<0.?-1.:1.)));
                }
#endif
            }
            Clock+=Step;
            Left-=Step;
        }
    }

    int32 Walk(const FVector4& Weather,const FVector& Eye,bool bPreview)
    {
        using namespace CampStreet;
        const double Wet=FMath::Min(1.,Weather.Y+Weather.Z);
        const double Coverage=FMath::Clamp(.83*Weather.Y+.34*Weather.Z,0.,.91);
        // Align the two walking streams as the first umbrellas open. Waiting
        // until heavy rain would let the rims touch in a light shower.
        const double Wander=(1.-.76*FMath::SmoothStep(0.,.19,Wet))*(bAcademy?.28:1.);
        // Only revisit stationary packets when the camera changes districts.
        // Palette data has the same ordering as the visible instance stream.
        if(bPreview || (Eye-DetailEye).SizeSquared()>FMath::Square(820.))
        {
            DetailEye=Eye;
            bCloth=true;
        }
        int32 Umbrellas=0;

        for(const auto& W:People)
        {
            const auto& Path=Lanes[W.Lane];
            // Companions share a small variation of pace. Integrate it
            // as bounded distance, so spacing cannot drift over a full game.
            double D=WalkTime*Path.Speed+.149*(std::sin(.61*WalkTime+W.GroupPhase)-std::sin(W.GroupPhase));
            double Motion=1.;
            const bool Idle=W.Activity!=EActivity::Walk;
            const bool Merchant=W.Activity==EActivity::Serve;
            const bool Patron=W.Activity==EActivity::Order;
            const bool Ticket=W.Activity==EActivity::CheckIn;
            const bool Balcony=W.Activity==EActivity::Terrace;
            FVector2D Centre,Direction;
            double Floor=bAcademy?.051:.007;
            if(Idle)
            {
                const double Radius=Balcony?11800.+6200.*W.Phase:21600.;
                if(!bPreview && (WorldPoint(W.Position,W.Floor)-DetailEye).SizeSquared()>Radius*Radius)
                    continue;
                Centre=W.Position; Direction=W.Direction; Floor=W.Floor;
                D=0.; Motion=0.;
            }
            if(Path.bZebra)
            {
                // The pedestrian green comes on after the last committed car.
                // Integrate a trapezoidal velocity curve with a standing queue.
                const double Duration=bAcademy?18.65:34.;
                constexpr double Ramp=.73;
                const double T=Clock+8.5-17.1-W.Delay;
                const double Q=Cycle(T,SignalPeriod);
                const double Speed=Path.Half()/(Duration-Ramp);
                Motion=FMath::Clamp(FMath::Min(Q,Duration-Q)/Ramp,0.,1.);
                const double S=Q<Ramp?.5*Q*Q/Ramp:Q<Duration-Ramp?Q-.5*Ramp:
                    Duration-Ramp-.5*FMath::Square(FMath::Max(0.,Duration-Q))/Ramp;
                D=std::floor(T/SignalPeriod)*Path.Half()+Speed*S;
            }
            auto DriftAt=[&](double Progress)
            {
                return (W.Sway+.06*std::sin(Progress*.44+W.Jitter))*Wander;
            };
            if(!Idle)
            {
                Path.Place(W.Start+D,DriftAt(D),Centre,Direction);
                Floor=StepLevel(Centre,bAcademy,Path.bZebra,bHubs);
            }
            const double StrideT=Cycle(D*(Path.Speed<0.?-1.:1.)/(Stride*W.Height)+W.Phase,1.);
            const double Gait=Turn*StrideT;
            const double Twist=std::sin(Gait-.3)*Motion;
            const double Yaw=std::atan2(-Direction.Y,Direction.X);
            const FQuat Facing(FVector::UpVector,Yaw);
            const FVector Base=WorldPoint(Centre,Floor);
            const FVector Scale(W.Height,W.Height*W.Build,W.Height);
            auto Add=[&](int32 K,FVector Pos,double Pitch=0.,double Spin=0.,double Roll=0.)
            {
                const FQuat R=Facing*FRotator(Pitch,Spin,Roll).Quaternion();
                const FVector P=Base+Facing.RotateVector(100.*(Pos*Scale));
                Batches[K].Add(FTransform(R,P,Scale),W.Suit);
            };
            // The stance phase lasts 57.4% of each stride. Evaluate swing
            // and contact on the same continuous path for both feet.
            double X[2],Y[2],Z[2],Toe[2],Splay[2];
            const double Bob=std::sin(Clock*.95+W.Jitter);
            const double Shift=Idle?std::sin(Clock*1.29+W.Jitter):0.;
            const double Reach=Idle?FMath::SmoothStep(-.45,.65,
                std::sin(Clock*(.84+.18*W.Phase)+W.Jitter)):0.;
            double Pelvis=.898-.020*std::cos(2.*Gait-.48)*Motion+.053*(1.-Motion)+.003*Shift;
            for(int32 J=0;J<2;++J)
            {
                const double U=Cycle(StrideT+.5*J,1.);
                const double V=FMath::Clamp((U-Contact)/(1.-Contact),0.,1.);
                const double Lift=std::sin(.5*Turn*V)*Motion;
                X[J]=Stride*(Contact*.5-U+V*V*(3.-2.*V))*Motion+
                    (Idle?(J?-1.:1.)*(W.Phase-.5)*.129:0.);
                Toe[J]=(-21.+41.*V)*Lift;
                const double Side=J?1.:-1.;
                Y[J]=Side*.088;Splay[J]=Side*3.5;
                Z[J]=.085+.093*Lift*Lift+.056*Lift;
                // Sample the stance point in path space. Its coordinate is
                // constant through contact, including the curved returns.
                if(!Idle)
                {
                    const double SampleD=D+X[J]*W.Height*(Path.Speed<0.?-1.:1.);
                    FVector2D Anchor,Tangent;
                    Path.Place(W.Start+SampleD,DriftAt(SampleD),Anchor,Tangent);
                    const double Heading=std::atan2(-Tangent.Y,Tangent.X);
                    const FVector Foot=WorldPoint(Anchor,StepLevel(Anchor,bAcademy,Path.bZebra,bHubs))+
                        FVector(-std::sin(Heading),std::cos(Heading),0.)*(Y[J]*W.Height*W.Build*100.);
                    const FVector Locked=Facing.UnrotateVector(Foot-Base)*.01;
                    X[J]=Locked.X/W.Height;Y[J]=Locked.Y/(W.Height*W.Build);
                    Z[J]+=Locked.Z/W.Height;
                    Splay[J]+=FMath::RadiansToDegrees(FMath::UnwindRadians(Heading-Yaw));
                }
                const double Horizontal=FMath::Square(X[J])+FMath::Square((Y[J]-Side*.088)*W.Build);
                const double MaxZ=Z[J]+std::sqrt(FMath::Max(.01,FMath::Square(UpperLeg+LowerLeg-.001)-Horizontal));
                Pelvis=FMath::Min(Pelvis,MaxZ);
            }
            const double Sway=.015*Twist+.009*Shift;
            const double Lean=Idle?-1.8-(Merchant || Patron || Ticket?3.1:1.)*Reach:
                (W.Style==2?-4.:-1.5)-4.*Weather.W;
            const FVector Hips(0.,Sway,Pelvis);
            const double Pivot=3.5*Twist+3.2*Shift;
            const FQuat Chest=FRotator(Lean,Pivot,0.).Quaternion();
            Add(Top0+W.Style,Hips,Lean,Pivot);
            Add(Head0+W.Face,Hips+Chest.RotateVector(FVector(.022,0.,.573)),
                (Merchant || Ticket?-9.*Reach:Balcony?-7.:Patron?3.2:-.9-3.1*Weather.W)+Bob,
                9.*Bob+5.*std::sin(Clock*1.8+W.Jitter)+1.1*Twist);
            const bool bBrolly=W.Pick<Coverage;
            for(int32 J=0;J<2;++J)
            {
                const double Side=J?1.:-1.;
                const double Drop=Pelvis-Z[J],Offset=(Y[J]-Side*.088)*W.Build;
                const double Vertical=std::hypot(Drop,Offset),Len=std::hypot(X[J],Vertical);
                const double C=FMath::Clamp((Len*Len+UpperLeg*UpperLeg-LowerLeg*LowerLeg)/(2.*Len*UpperLeg),-1.,1.);
                const double Leg=std::atan2(X[J],Vertical)+std::acos(C);
                const double KneeX=UpperLeg*std::sin(Leg);
                const double UpperDrop=UpperLeg*std::cos(Leg);
                const double KneeZ=Pelvis-UpperDrop*Drop/Vertical;
                const double KneeY=Side*.088+UpperDrop*Offset/(Vertical*W.Build);
                const double Knee=std::atan2(X[J]-KneeX,Vertical-UpperDrop);
                // Rotate the bend plane around local X to place the boot on
                // its exact inside/outside arc without forcing the knee sideways.
                const FQuat Lateral(FVector::ForwardVector,std::atan2(Offset,Drop));
                auto Bone=[&](int32 Part,const FVector& Joint,double Angle)
                {
                    const FQuat Q=Facing*Lateral*FQuat(FVector::RightVector,-Angle);
                    Batches[Part].Add(FTransform(Q,Base+Facing.RotateVector(100.*(Joint*Scale)),Scale),W.Suit);
                };
                Bone(Thigh,FVector(0.,Side*.088,Pelvis),Leg);
                Bone(Calf,FVector(KneeX,KneeY,KneeZ),Knee);
                Add(Shoe,FVector(X[J],Y[J],Z[J]),Toe[J],Splay[J]);

                const bool bHold=bBrolly && J==1;
                const FVector Joint=Hips+Chest.RotateVector(FVector(.004,Side*.206,.465));
                const double Swing=Side*std::cos(Gait-.15)*Motion;
                const bool Offer=J==1 && (Merchant || Patron || Ticket);
                const double A=bHold?10.4+1.8*Twist:Offer?3.+14.*Reach:
                    Idle?-6.+3.5*Shift*Side:-8.+18.*Swing;
                const double B=bHold?113.+3.*Twist:Offer?48.+(Merchant?44.:58.)*Reach:
                    Idle?18.+7.*Shift+(Balcony?11.:0.):12.+21.*Swing+6.*Weather.W;
                const FVector Elbow=Joint+FRotator(A,0.,0.).RotateVector(FVector(0.,0.,-Arm));
                Add(Upper,Joint,A);
                Add(Lower,Elbow,B);
                if(bHold)
                {
                    const FVector Grip=Elbow+FRotator(B,0.,0.).RotateVector(FVector(.015,0.,-.305));
                    // Keep the ferrule above the head even when leaning.
                    // The grip remains fixed at the palm throughout the stride.
                    const double CanopyTilt=10.2+1.4*Twist+Weather.W*5.4;
                    Add(Canopy,Grip,CanopyTilt,4.*Bob,-12.8+1.2*Bob);
                    ++Umbrellas;
                }
            }
        }
        return Umbrellas;
    }

    void Traffic(const FVector4& Weather,FVector Eye,int32& Stopped,float& Minimum)
    {
        using namespace CampStreet;
        const double Wet=FMath::Min(1.,Weather.Y+Weather.Z);
        const float Lights=FMath::Clamp(float(Weather.X+Wet*.56),0.f,1.f);
        FAttire Junction;
        const int32 Signal=Light();
        const bool ClearToWalk=Phase()>PedestrianOn && Phase()<PedestrianOff;
        Junction.Set(0,Tint(0x47ff9b)*(Signal==0?3.25f:.005f));
        Junction.Set(3,Tint(0xff9e21)*(Signal==1?3.82f:.004f));
        Junction.Set(6,Tint(0xff321a)*(Signal==2?4.34f:.005f));
        Junction.Set(9,Tint(0x61ffc4)*(ClearToWalk?3.4f:.003f));
        Junction.Set(12,Tint(0xff2027)*(ClearToWalk?.004f:3.65f));
        Batches[Crossing].Add(FTransform::Identity,Junction);
        Stopped=0; Minimum=1.e5f;
        Beams.Reset();
        for(auto& V:Cars)
        {
            const auto& Road=Routes[V.Route];
            const auto& Leader=Cars[V.Next];
            const double Gap=Cycle(Leader.Chain-V.Chain,Road.Length)-V.Half()-Leader.Half();
            Minimum=FMath::Min(Minimum,float(Gap));
            if(V.Speed<.17) ++Stopped;
            const bool Estate=V.Type!=0;
            const bool Bus=V.Type==3;
            const double Radius=Estate?.355:.332;
            const double Front=V.Front(),Rear=V.Rear();
            const FVector2D P=Road.Sample(V.Chain);
            const FVector2D Dir=Road.Sample(V.Chain+Front)-Road.Sample(V.Chain-Rear);
            const double Radians=std::atan2(-Dir.Y,Dir.X)-std::atan(Rear*V.Bend);
            const FQuat Chassis(FVector::UpVector,Radians);
            const FVector2D Longitudinal(std::cos(Radians),-std::sin(Radians));
            const FVector2D Lateral(-std::sin(Radians),-std::cos(Radians));
            const double Z0=RoadHeight(P+Front*Longitudinal,bAcademy,bHubs);
            const double Z1=RoadHeight(P-Rear*Longitudinal,bAcademy,bHubs);
            const double Rise=std::atan2(Z0-Z1,Front+Rear);
            const FVector At=WorldPoint(P,FMath::Lerp(Z1,Z0,Rear/(Front+Rear)));
            const FQuat R=Chassis*FQuat(FVector::RightVector,-Rise);
            if(Bus)V.Finish.Set(3,Tint(0xffb643)*(1.68f+Lights*.49f));
            V.Finish.Set(6,FLinearColor(1.f,.937f,.813f)*(.024f+6.4f*Lights));
            V.Finish.Set(9,FLinearColor(1.f,.028f,.012f)*FMath::Lerp(.036f+.66f*Lights,4.35f,float(V.Brake)));
            const FTransform Frame(R,At);
            Batches[Bus?Shuttle:Estate?Body1:Body0].Add(Frame,V.Finish);
            if(V.Type==2) Batches[Taxi].Add(Frame,V.Finish);
            const FVector Scale(1.,Bus?1.103:1.,1.);
            for(int32 Axle=0;Axle<2;++Axle)
            {
                const double X=Axle?-Rear:Front;
                auto& Wheels=Batches[Estate?Axle1:Axle0];
                if(!bHubs)
                {
                    const FQuat Wheel=R*FQuat(FVector::RightVector,Cycle(V.Travel/Radius,Turn));
                    Wheels.Add(FTransform(Wheel,At+R.RotateVector(FVector(100.*X,0.,100.*Radius)),Scale),V.Finish);
                    continue;
                }
                for(int32 J=0;J<2;++J)
                {
                    const double Side=J?1.:-1.;
                    const FVector2D Hub=P+Longitudinal*X+Lateral*(Side*V.Track());
                    const FVector Axis=WorldPoint(Hub,Radius+RoadHeight(Hub,bAcademy,true));
                    const double Steering=Axle?0.:V.WheelYaw(Side);
                    const double Roll=Cycle(V.WheelTravel[2*Axle+J]/Radius,Turn);
                    const FQuat Wheel=Chassis*FQuat(FVector::UpVector,Steering+(J?.5*Turn:0.))*
                        FQuat(FVector::RightVector,J?-Roll:Roll);
                    Wheels.Add(FTransform(Wheel,Axis,Scale),V.Finish);
                }
            }
            if(Lights>.055f)
            {
                const double Distance=(At-Eye).Size();
                if(Distance<5660.)
                {
                    // Align each light origin with the measured lens pair.
                    const FVector Nose=At+R.RotateVector(FVector(Bus?342.:233.,0.,Bus?71.6:Estate?79.4:66.9));
                    Beams.Add(FBeam{Distance,Nose,Radians,Bus?76.4:60.9});
                }
            }
        }
        Beams.Sort([](const FBeam& A,const FBeam& B){return A.Distance<B.Distance;});
    }
};

ACampNouStreet::ACampNouStreet()
{
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.TickGroup=TG_PostUpdateWork;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("StreetOrigin")));
    RootComponent->SetMobility(EComponentMobility::Movable);
}

void ACampNouStreet::ClearStreet()
{
    for(const auto& C:StreetParts) if(C) C->DestroyComponent();
    for(const auto& L:DippedBeams) if(L) L->DestroyComponent();
    StreetParts.Reset();DippedBeams.Reset();SceneData.Reset();
}

bool ACampNouStreet::CreateStreet()
{
    using namespace CampStreet;
    if(SceneData.IsValid()) return true;
    if(Prototypes.Num()!=PartCount || Prototypes.Contains(nullptr) || Finishes.Contains(nullptr))
    {
        UE_LOG(LogTemp,Error,TEXT("CN STREET incomplete library (%d meshes)"),Prototypes.Num());
        return false;
    }
    int32 SlotCount=0;
    for(const auto& Mesh:Prototypes) SlotCount+=Mesh->GetStaticMaterials().Num();
    if(SlotCount!=SurfaceSlots.Num())
    {
        UE_LOG(LogTemp,Error,TEXT("CN STREET material table mismatch %d/%d"),SlotCount,SurfaceSlots.Num());
        return false;
    }
    SceneData=MakeShared<FCNStreetWorld>(bAcademy);
    // Earlier levels have full axle meshes. Their lateral span is wider
    // than one wheel diameter. Reject a partially reimported pair.
    auto SingleHub=[&](int32 Part)
    {
        const auto Extent=Prototypes[Part]->GetBounds().BoxExtent;
        return Extent.Y<Extent.Z;
    };
    if(SingleHub(Axle0)!=SingleHub(Axle1))
    {
        UE_LOG(LogTemp,Error,TEXT("CN STREET incomplete wheelset"));
        SceneData.Reset();
        return false;
    }
    SceneData->bHubs=SingleHub(Axle0);
    UE_LOG(LogTemp,Display,TEXT("CN STREET independent_hubs=%d wheel_instances=%d"),
        SceneData->bHubs,(SceneData->bHubs?4:2)*SceneData->Cars.Num());
    int32 Slot=0;
    for(int32 I=0;I<PartCount;++I)
    {
        auto* C=NewObject<UInstancedStaticMeshComponent>(this,NAME_None,RF_Transient|RF_DuplicateTransient);
        StreetParts.Add(C);
        C->SetMobility(EComponentMobility::Movable);
        C->SetupAttachment(RootComponent);
        C->SetStaticMesh(Prototypes[I]);
        C->SetCanEverAffectNavigation(false);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetVisibleInRayTracing(false);
        C->bAffectDistanceFieldLighting=false;
        C->SetCastShadow(I!=Crossing);
        if(I!=Crossing) C->SetCullDistances(0,I<Body0?27400:58200);
        C->SetHasPerInstancePrevTransforms(true);
        C->SetNumCustomDataFloats(Channels);
        for(int32 J=0;J<C->GetNumMaterials();++J)
        {
            const int32 Index=SurfaceSlots[Slot++];
            if(Finishes.IsValidIndex(Index)) C->SetMaterial(J,Finishes[Index]);
        }
        C->RegisterComponent();
    }
    for(int32 I=0;I<8;++I)
    {
        USpotLightComponent* L=NewObject<USpotLightComponent>(this,NAME_None,RF_Transient|RF_DuplicateTransient);
        DippedBeams.Add(L);
        L->SetupAttachment(RootComponent); L->SetMobility(EComponentMobility::Movable);
        L->SetIntensityUnits(ELightUnits::Candelas);
        L->SetCastShadows(false);
        L->SetInnerConeAngle(10.f);L->SetOuterConeAngle(25.f);
        L->SetAttenuationRadius(1420.f);L->SetSourceRadius(6.f);
        L->SetLightColor(FLinearColor(1.f,.93f,.813f));
        L->SetIntensity(0.f);L->SetVisibility(false);
        L->RegisterComponent();
    }
    VehicleCount=SceneData->Cars.Num();
    PedestrianCount=SceneData->People.Num();
    UE_LOG(LogTemp,Display,TEXT("CN STREET ready site=%s cars=%d axles=%d pedestrians=%d paths=%d routes=%d"),
        bAcademy?TEXT("academy"):TEXT("stadium"),VehicleCount,VehicleCount*2,PedestrianCount,
        SceneData->Lanes.Num(),SceneData->Routes.Num());
    return true;
}

void ACampNouStreet::ApplyConditions(float Night,float Rain,float Snow,float Wind,float SurfaceWet)
{
    ResidualWet=FMath::Clamp(SurfaceWet,0.f,1.f);
    Climate=FVector4(FMath::Clamp(Night,0.f,1.f),FMath::Clamp(Rain,0.f,1.f),
        FMath::Clamp(Snow,0.f,1.f),FMath::Clamp(Wind,0.f,1.f));
}

void ACampNouStreet::PreviewStreet(float ElapsedSeconds)
{
    const double Seconds=FMath::Clamp(double(ElapsedSeconds),0.,600.);
    if(SceneData && Seconds<SceneData->Clock) ClearStreet();
    if(!CreateStreet()) return;
    SceneData->Advance(Seconds-SceneData->Clock,FMath::Min(1.,FMath::Max(Climate.Y,.55*ResidualWet)+Climate.Z));
    DrawStreet(true);
}

void ACampNouStreet::BeginPlay()
{
    Super::BeginPlay();
    if(GetNetMode()==NM_DedicatedServer || !CreateStreet())
    {
        SetActorTickEnabled(false);
        return;
    }
    DrawStreet(true);
}
void ACampNouStreet::EndPlay(const EEndPlayReason::Type Reason)
{
    ClearStreet();
    Super::EndPlay(Reason);
}
void ACampNouStreet::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if(!SceneData) return;
    CSV_SCOPED_TIMING_STAT_EXCLUSIVE(CampNouStreet);
    SceneData->Advance(FMath::Clamp(double(DeltaSeconds),0.,.25),FMath::Min(1.,FMath::Max(Climate.Y,.55*ResidualWet)+Climate.Z));
    DrawStreet(false);
}
void ACampNouStreet::DrawStreet(bool bForce)
{
    using namespace CampStreet;
    auto& S=*SceneData;
    const auto* PC=GetWorld()->GetFirstPlayerController();
    const bool HasCamera=PC && PC->PlayerCameraManager;
    const FVector Eye=HasCamera?GetActorTransform().InverseTransformPosition(PC->PlayerCameraManager->GetCameraLocation()):
        (bAcademy?FVector(0,4200,200):FVector(1800,32100,200));
    const bool Outside=bForce || !HasCamera || bAcademy || Eye.Z>4330. ||
        FMath::Square(Eye.X/11500.)+FMath::Square(Eye.Y/9600.)>1.;
    if(S.bOutside!=Outside)
    {
        S.bOutside=Outside;
        for(const auto& C:StreetParts) C->SetVisibility(Outside);
        if(!Outside) for(const auto& L:DippedBeams) L->SetVisibility(false);
        S.bCloth=true;
    }
    if(!Outside) return;
    for(auto& B:S.Batches) B.Clear();
    UmbrellaCount=S.Walk(Climate,Eye,bForce || !HasCamera);
    FVector4 CarSky=Climate;
    CarSky.Y=FMath::Max(Climate.Y,.24*ResidualWet);
    S.Traffic(CarSky,Eye,StoppedCars,MinimumGapMetres);
    const bool RainChanged=UmbrellaCount!=S.LastRain;
    const bool WeatherChanged=!Climate.Equals(S.PreviousSky,.015);
    for(int32 K=0;K<PartCount;++K)
    {
        auto& Output=S.Batches[K];
        const bool bPaint=K>=Body0 || S.bCloth || RainChanged || WeatherChanged;
        if(bPaint)
            for(int32 I=18;I<Output.Colors.Num();I+=Channels)
            {
                Output.Colors[I]=K>=Body0?FMath::Max(ResidualWet,float(Climate.Y)):float(Climate.Y);
                Output.Colors[I+1]=float(Climate.Z);
                Output.Colors[I+2]=float(Climate.X);
            }
        Output.Publish(StreetParts[K],bPaint,bForce || S.bCloth || (K==Canopy && RainChanged));
    }
    if(WeatherChanged) S.PreviousSky=Climate;
    S.bCloth=false;
    S.LastRain=UmbrellaCount;
    const float Headlights=FMath::Clamp(float(CarSky.X+.56*(CarSky.Y+CarSky.Z)),0.f,1.f);
    for(int32 I=0;I<DippedBeams.Num();++I)
    {
        auto* L=DippedBeams[I].Get();
        if(!S.Beams.IsValidIndex(I/2)){L->SetVisibility(false);continue;}
        const auto& Car=S.Beams[I/2];
        const double Side=I%2?1.:-1.;
        const FVector Source=Car.Centre+FVector(-Side*Car.Spacing*std::sin(Car.Angle),Side*Car.Spacing*std::cos(Car.Angle),0.);
        L->SetRelativeLocationAndRotation(Source,FRotator(-8.,FMath::RadiansToDegrees(Car.Angle)+Side*2.,0.));
        const double Fade=1.-FMath::SmoothStep(3110.,5600.,Car.Distance);
        L->SetIntensity(float(Headlights*Fade*51.));
        L->SetVisibility(true);
    }
#if WITH_EDITOR
    if(bForce || S.LastSignal!=S.Light() || (S.bAudit && S.Clock-S.LastLog>=.33))
    {
        int32 OnRoad=0;
        for(int32 K=Top0;K<=Top2;++K)
            for(const auto& Entry:S.Batches[K].Matrices)
            {
                const double Y=Entry.GetTranslation().Y;
                if(bAcademy?(Y>2800. && Y<4400.):((Y>31900. && Y<32910.) || (Y>33330. && Y<34360.))) ++OnRoad;
            }
        UE_LOG(LogTemp,Display,TEXT("CN STREET t=%.3f light=%d phase=%.3f cars=%d stopped=%d gap=%.3f travel=%.3f walkers=%d umbrella=%d crossing=%d beams=%d"),
            S.Clock,S.Light(),S.Phase(),VehicleCount,StoppedCars,MinimumGapMetres,S.Cars[0].Travel,
            PedestrianCount,UmbrellaCount,OnRoad,FMath::Min(8,S.Beams.Num()*2));
        if(S.bAudit)
        {
            UE_LOG(LogTemp,Display,TEXT("CN STREET audit t=%.3f steer_deg=%.3f passage_samples=%d conflicting_samples=%d wheels=%d"),
                S.Clock,FMath::RadiansToDegrees(S.MaxSteer),S.CrossingPasses,S.ConflictSamples,
                S.Batches[Axle0].Matrices.Num()+S.Batches[Axle1].Matrices.Num());
        }
        S.LastSignal=S.Light();S.LastLog=S.Clock;
    }
#endif
}
