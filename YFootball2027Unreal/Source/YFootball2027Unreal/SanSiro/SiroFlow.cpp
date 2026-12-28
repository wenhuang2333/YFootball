#include "SanSiro/SiroFlow.h"
#include "SanSiro/rotaia.inl"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Level.h"
#include "ProceduralMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

// Portable portion exercised directly by tests/ss54_flow.py. Path distances are
// metres in the source survey (Blender +Y, Unreal -Y). Joint offsets are cm.
// BEGIN SIRO FLOW MODEL
namespace SiroFlow54
{
constexpr double Pi=3.14159265358979323846;
constexpr double Rad=Pi/180.;
constexpr double Deg=180./Pi;
double Wrap(double X,double Length) { return X-Length*std::floor(X/Length); }
double Sat(double X) { return std::clamp(X,0.,1.); }
double Smooth(double X) { X=Sat(X);return X*X*(3.-2.*X); }

struct FPlace
{
    double X=0., Y=0., Z=0., Angle=0.;
};
struct FSection
{
    FPlace Begin;
    double Offset, Length, Curvature, EndZ;
    FPlace At(double U) const
    {
        const double A=Begin.Angle, B=A+Curvature*U;
        const double DX=Curvature ? (std::sin(B)-std::sin(A))/Curvature : U*std::cos(A);
        const double DY=Curvature ? (std::cos(A)-std::cos(B))/Curvature : U*std::sin(A);
        return {Begin.X+DX,Begin.Y+DY,Begin.Z+(EndZ-Begin.Z)*U/Length,B};
    }
};

// A centre line of tangent straights and arcs, with a linear grade on each
// section. Both the position and heading match at every loop seam.
struct FLoop
{
    FPlace End;
    std::vector<FSection> Pieces;
    double Length=0.;
    FLoop(double X,double Y,double Z,double Heading) : End{X,Y,Z,Heading*Rad} {}
    void Segment(double L,double K,double Z)
    {
        Pieces.push_back({End,Length,L,K,Z});
        End=Pieces.back().At(L);
        Length+=L;
    }
    void Line(double L) { Segment(L,0.,End.Z); }
    void Turn(double Angle,double R) { Segment(std::abs(Angle)*Rad*R,Angle>0. ? 1./R : -1./R,End.Z); }
    // Sideways movement with identical entering and exiting headings.
    void Shift(double L,double Side)
    {
        const double A=2.*std::atan(Side/L)*Deg;
        const double R=(L*L+Side*Side)/(4.*std::abs(Side));
        Turn(A,R);Turn(-A,R);
    }
    const FSection& Section(double S) const
    {
        for(const auto& P:Pieces)if(S<P.Offset+P.Length)return P;
        return Pieces.back();
    }
    FPlace At(double S) const
    {
        S=Wrap(S,Length);
        const auto& P=Section(S);
        return P.At(S-P.Offset);
    }
    void Capsule(double Straight,double Radius)
    {
        for(int I=0;I<2;++I){Line(Straight);Turn(180.,Radius);}
    }
};

struct FVehicle
{
    double S=0., Speed=0., Limit=0., Accel=0., Travel=0., Step=0.;
    int Style=0;
};
struct FWalker
{
    double S=0., Speed=0., Scale=1., Stride=.61, Steps=0., Phase=0., Cover=0., Capacity=0.;
    int Style=0;
};
enum class EWalk { Promenade, Scanner, Crossing };
struct FFootway : FLoop
{
    using FLoop::FLoop;
    EWalk Use=EWalk::Promenade;
    double Pace=0.;
    bool Canopy=false;
    std::vector<FWalker> People;
    FPlace At(double S) const
    {
        FPlace P=FLoop::At(S);
        if(Use==EWalk::Scanner)
        {
            // The box on the reader is wider than the rails. Approach on
            // the centre line, move right to clear the fixed rotor, return.
            const double D=P.X+137.46;
            const double T=Sat((std::abs(D)-.39)/.95);
            P.Y+=.21*Smooth(T);
            P.Angle+=std::atan((D>0. ? 1. : -1.)*.21*6.*T*(1.-T)/.95);
        }
        return P;
    }
};
struct FRoad : FLoop
{
    using FLoop::FLoop;
    double Cross[2]={0.,0.};
    std::vector<FVehicle> Cars;
};

struct FMobility
{
    std::vector<FRoad> Roads;
    std::vector<FFootway> Paths;
    std::uint32_t Sequence=54601;
    double Seconds=0., Weather=0., Rush=.65, Wet=0., Wind=.2;
    double MinGap=1.e6;
    int Crossings=0;
    double Unit() { Sequence=1664525u*Sequence+1013904223u; return double(Sequence>>8)/16777216.; }

    void Cars(FRoad& Road,int Count,double Speed)
    {
        const double Spacing=Road.Length/Count;
        for(int I=0;I<Count;++I)
        {
            FVehicle V;
            V.S=Spacing*(I+.19+.55*Unit());
            V.Limit=Speed*(.91+.18*Unit());
            V.Speed=V.Limit*.72;
            V.Style=(I*7+int(Unit()*5.))%10;
            Road.Cars.push_back(V);
        }
    }
    void Walk(double X,double Y,double Z,double Heading,double L,double R,int Count,
              double Speed,bool Canopy=true,EWalk Use=EWalk::Promenade)
    {
        auto& W=Paths.emplace_back(X,Y,Z,Heading);
        W.Capsule(L,R);W.Pace=Speed;W.Use=Use;W.Canopy=Canopy;
        for(int I=0;I<Count;++I)
        {
            FWalker V;
            const bool Queue=Use==EWalk::Scanner;
            V.S=W.Length*(I+(Use==EWalk::Crossing ? 0. : .22+Unit()*.53))/Count;
            V.Scale=Queue ? .927+.056*Unit() : .917+.154*Unit();
            V.Stride=(.575+.066*Unit())*V.Scale;
            V.Style=(I+int(6.*Unit()))%6;
            V.Capacity=Unit();V.Phase=Unit()*2.*Pi;
            if(Use==EWalk::Crossing) V.Capacity=I==0?.24:.76;
            if(Queue && !W.People.empty() && W.People.back().Style==V.Style) V.Style=(V.Style+1+(I%4))%6;
            V.Steps=Unit();
            W.People.push_back(V);
        }
    }

    // Closed routes follow ss_district.py and ss_academy.py. The right-hand
    // lanes never share a section. A marked crossing has a dedicated pair of
    // stop lines. Terminal bends are outside the entrances and tram throat.
    explicit FMobility(int Site)
    {
        if(Site==0)
        {
            auto& R=Roads.emplace_back(-149.,-117.2,-.125,0.);
            R.Cross[0]=33.+149.;
            R.Line(385.);R.Turn(90.,15.2);R.Segment(266.,0.,-.132);
            R.Turn(90.,15.2);R.Segment(441.,0.,-.128);R.Turn(180.,3.2);
            R.Line(441.);R.Turn(-90.,8.8);R.Segment(266.,0.,-.125);R.Turn(-90.,8.8);
            R.Cross[1]=R.Length+236.-33.;
            R.Line(385.);R.Turn(180.,3.2);
            Cars(R,62,9.6);
            Walk(33.68,-120.69,-.118,90.,13.38,.68,2,1.40,true,EWalk::Crossing);
            // Viale by the tram loop. The poles, 16 stop and both ticket
            // offices remain clear. Gates 11–15 use the opening on the right
            // of each fixed rotor, not the centre of its axle.
            Walk(-146.25,-93.,-.139,90.,232.,.91,91,1.31);
            for(int I=0;I<5;++I)
            {
                const double Y=127.7-50.6*I;
                for(int J=-1;J<=1;++J)
                    Walk(-144.44,Y+2.68*J-1.005,-.138,0.,16.34,.67,I==2 ? 11 : 8,
                         .88,false,EWalk::Scanner);
            }
            // Keep the returning promenade and its raised umbrellas outside the four flag footings.
            Walk(-133.,-104.27,-.145,0.,301.,.82,72,1.27);
            Walk(-132.,168.33,-.147,0.,273.,.72,59,1.29);
            Walk(-111.,115.7,-.141,0.,134.,.90,28,1.18);
            Walk(132.16,-41.,-.14,90.,78.,.95,24,1.28);
        }
        else if(Site==1)
        {
            auto& R=Roads.emplace_back(-70.48,-371.,-.106,90.);
            R.Cross[0]=371.-50.75;
            R.Line(486.);R.Turn(-90.,8.48);R.Segment(440.,0.,-.098);
            R.Shift(7.,-.7);R.Turn(180.,3.22);R.Shift(7.,.7);
            R.Line(440.);R.Turn(90.,13.52);
            R.Cross[1]=R.Length+115.+50.75;
            R.Segment(486.,0.,-.106);R.Shift(7.,-.7);R.Turn(180.,3.22);R.Shift(7.,.7);
            Cars(R,39,9.3);
            Walk(-78.55,-51.41,-.098,0.,11.1,.66,2,1.3,true,EWalk::Crossing);
            Walk(-66.18,-46.26,-.083,0.,113.,.77,27,1.29);
            Walk(-59.6,-38.,-.076,90.,78.,.70,15,1.23);
            Walk(66.,46.8,-.043,0.,94.,.67,16,1.22);
            Walk(56.,-103.33,-.043,0.,72.,.65,11,1.19);
        }
        else
        {
            auto& R=Roads.emplace_back(-212.,-215.,-.106,0.);
            R.Line(62.);R.Turn(90.,11.);
            R.Cross[0]=R.Length+108.;
            R.Line(135.);R.Turn(-90.,6.);R.Segment(52.,0.,-.086);
            // East end of Viale: wrap round the planted island at (-73,-61).
            R.Shift(8.,-1.56);R.Turn(180.,3.56);R.Shift(8.,1.56);
            R.Line(52.);R.Turn(90.,10.);
            R.Cross[1]=R.Length+27.;
            R.Segment(135.,0.,-.106);R.Turn(-90.,7.);
            R.Line(62.);R.Shift(11.,-1.84);R.Turn(180.,3.84);R.Shift(11.,1.84);
            Cars(R,11,6.1);
            Walk(-145.54,-96.65,-.092,0.,9.08,.65,2,1.20,true,EWalk::Crossing);
            Walk(-57.21,-38.,-.043,90.,87.,.79,17,1.28);
            Walk(-121.88,-51.,-.043,90.,98.,.78,14,1.17);
            Walk(-48.,-41.76,-.043,0.,60.,.76,12,1.24);
            Walk(-118.35,-159.,-.043,90.,47.4,.65,9,1.22);
        }
    }

    double CycleTime() const { return Wrap(Seconds+22.,34.); }
    int LampState() const
    {
        const double Phase=CycleTime();
        return Phase<17. ? 0 : Phase>=30. ? 1 : 2;
    }
    double CrossStart=-99.;
    bool CrossingActive=false;
    // A protected phase at an existing zebra. Drivers approaching the limit
    // can clear it on amber. A blocked junction never grants right of way.
    void Drive(FRoad& R,double Dt,double Phase)
    {
        for(std::size_t I=0;I<R.Cars.size();++I)
        {
            auto& V=R.Cars[I];
            const auto& Next=R.Cars[(I+1)%R.Cars.size()];
            double Gap=Wrap(Next.S-V.S,R.Length)-4.82;
            MinGap=std::min(MinGap,Gap);
            double Lead=Next.Speed;
            for(const double Crossing:R.Cross)
            {
                const double Stop=Wrap(Crossing-5.29-V.S,R.Length);
                if(Stop<Gap && (LampState()==0 || (LampState()==1 && Stop>V.Speed*V.Speed/6.+.8)))
                {
                    Gap=Stop;Lead=0.;
                }
            }
            // Anticipate tight junctions instead of changing speed abruptly at
            // their tangent points. A single lane holds its order for all time.
            double Target=V.Limit*(1.-.29*Weather-.094*Rush);
            for(const auto& P:R.Pieces)
            {
                if(!P.Curvature)continue;
                const double Ahead=Wrap(P.Offset-V.S,R.Length);
                const double Distance=(V.S>=P.Offset && V.S<P.Offset+P.Length) ? 0. : Ahead;
                if(Distance>40.)continue;
                const double Limit2=(2.64-.78*Weather)/std::abs(P.Curvature);
                Target=std::min(Target,std::sqrt(Limit2+3.1*Distance));
            }
            const double Speed=V.Speed;
            const double Headway=Speed*(1.24+.62*Weather)+Speed*(Speed-Lead)/4.01;
            const double Required=1.31+std::max(0.,Headway);
            const double Ratio=Required/std::max(.1,Gap), Load=Speed/Target;
            V.Accel=std::max(-4.7,1.61*(1.-Load*Load*Load*Load-Ratio*Ratio));
            const double Step=std::max(0.,(Speed+.5*V.Accel*Dt)*Dt);
            V.Step=std::min(Step,std::max(0.,Gap-.73));
        }
        for(auto& V:R.Cars)
        {
            V.Speed=std::clamp(V.Speed+Dt*V.Accel,0.,2.*V.Step/Dt);
            V.S=Wrap(V.S+V.Step,R.Length);
            V.Travel=Wrap(V.Travel+V.Step,2.*Pi*(V.Style>=5 ? .355 : .332));
        }
        if(Phase>=3.35 && Phase<4.05 && Seconds-CrossStart>20.)
        {
            for(const auto& V:R.Cars)
                for(const double S:R.Cross)
                {
                    const double D=std::abs(S-V.S);
                    if(std::min(D,R.Length-D)<4.89)return;
                }
            CrossStart=Seconds;++Crossings;
        }
    }
    static double CrossingProgress(double Time)
    {
        // Trapezoidal velocity profile: ramp, walk, come to rest on the curb.
        constexpr double Duration=11.52, Rise=.68;
        const double U=std::clamp(Time,0.,Duration);
        const double Tail=Duration-U;
        if(U<Rise)return U*U/(2.*Rise*(Duration-Rise));
        if(Tail<Rise)return 1.-Tail*Tail/(2.*Rise*(Duration-Rise));
        return (U-.5*Rise)/(Duration-Rise);
    }
    void Step(double Dt)
    {
        Seconds+=Dt;
        const double Phase=CycleTime();
        for(auto& R:Roads)Drive(R,Dt,Phase);
        const double Progress=CrossingProgress(Seconds-CrossStart);
        CrossingActive=Progress>0. && Progress<1.;
        for(auto& W:Paths)
        {
            const bool Crossing=W.Use==EWalk::Crossing, Gate=W.Use==EWalk::Scanner;
            const double Front=W.People.front().S;
            for(std::size_t I=0;I<W.People.size();++I)
            {
                auto& V=W.People[I];
                const double Desire=W.Canopy ? Wet*(.86-.26*Wind) : 0.;
                // Hysteresis sets a complete target. Only the opening/closing animation may be half open.
                const double Cover=Desire>V.Capacity+(V.Cover>.5?.075:.12)?1.:0.;
                V.Cover+=std::clamp(Cover-V.Cover,-2.2*Dt,2.2*Dt);
                double Advance;
                if(Crossing)
                {
                    Advance=.5*W.Length*(Progress-CrossingProgress(Seconds-CrossStart-Dt));
                }
                else
                {
                    const double Ahead=I+1==W.People.size() ? Front : W.People[I+1].S;
                    const double Gap=Wrap(Ahead-V.S,W.Length);
                    const double Clearance=Gate ? .91 : 1.64;
                    const double Follow=Smooth((Gap-Clearance)/1.04);
                    const double Cadence=1.+.063*std::sin(.94*Seconds+V.Phase);
                    double Target=W.Pace*Cadence*(.86+.19*Rush-.13*Weather)*Follow;
                    if(Gate)
                    {
                        // Short, staggered pauses at the ticket reader. Walkers
                        // use the open half of a turnstile in both directions.
                        const double Dist=std::abs(W.At(V.S).X+139.43);
                        const double Hold=Smooth((1.37-Dist)/.53)*Smooth(5.*(std::sin(2.09*Seconds+V.Phase)-.18));
                        Target*=1.-.92*Hold;
                    }
                    Advance=std::min(std::max(0.,Gap-Clearance),
                        Dt*(V.Speed+std::clamp(Target-V.Speed,-2.85*Dt,1.44*Dt)));
                }
                V.Speed=Advance/Dt;
                V.S=Wrap(V.S+Advance,W.Length);
                V.Steps=Wrap(V.Steps+.5*Advance/V.Stride,1.);
            }
        }
    }
};

struct FFoot
{
    double X=0., Z=0., Pitch=0., Thigh=0., Shin=0.;
};
struct FGait
{
    FFoot Legs[2];
    double Height=0., Weight=0., Cycle=0.;
    explicit FGait(const FWalker& V)
    {
        Weight=Smooth(V.Speed/.77);
        Cycle=V.Steps*2.*Pi;
        Height=91.74-Weight*(2.86+2.01*std::cos(2.*Cycle-.28));
        for(int Side=0;Side<2;++Side)
        {
            const double Phase=Wrap(V.Steps+.5*Side,1.);
            const double Step=V.Stride*100./V.Scale;
            auto& F=Legs[Side];
            constexpr double Plant=.548;
            double Lift=0.;
            if(Phase<=Plant)
            {
                // The ground moves back by exactly one stride per cycle.
                F.X=Step*(Plant-2.*Phase);
                F.Pitch=9.*Smooth(1.-Phase/.117)-20.*Smooth((Phase-.389)/(Plant-.389));
            }
            else
            {
                const double T=(Phase-Plant)/(1.-Plant),Curve=Smooth(T);
                const double Bell=std::sin(Pi*T);
                F.X=Step*(Plant*(2.*Curve-1.)-2.*(1.-Plant)*T*(1.-T)*(1.-2.*T));
                F.Pitch=-20.+29.*Curve-12.*Bell*Bell;
                Lift=5.64*Bell*Bell;
            }
            F.X=F.X*Weight+(Side ? -4. : 4.)*(1.-Weight);
            F.Pitch*=Weight;
            const double C=std::cos(Rad*F.Pitch),S=std::sin(Rad*F.Pitch);
            // Envelope of the curved heel and toe in ss54_walk.py. Roll
            // around the supporting point, not the ankle in mid-air.
            double PivotX=0.,PivotH=0.;
            for(double X:{-7.,-6.12,-3.08,11.46,15.41,15.83,18.31,18.41,19.})
            {
                const double T=std::max(0.,(X-12.)/7.);
                const double H=8.5-.82*T*T-.31*std::max(0.,(-X-4.)/3.);
                const double Heel=C*H-X*S;
                if(Heel>F.Z){F.Z=Heel;PivotX=X;PivotH=H;}
            }
            F.X+=PivotX*(1.-C)-PivotH*S;
            F.Z+=Weight*Lift;
            Height=std::min(Height,F.Z+std::sqrt(84.31*84.31-F.X*F.X));
        }
        for(auto& F:Legs)
        {
            const double D=std::hypot(F.X,Height-F.Z);
            const double Phi=std::atan2(F.X,Height-F.Z);
            F.Thigh=Deg*(Phi+std::acos((43.*43.+D*D-41.5*41.5)/(86.*D)));
            F.Shin=Deg*(Phi-std::acos((41.5*41.5+D*D-43.*43.)/(83.*D)));
        }
    }
};
}
// END SIRO FLOW MODEL

namespace SiroFlow54
{
#include "SanSiro/boarding.inl"
}

namespace SiroFlow54
{
    // Two procedural sections for all nearby license plates. The original
    // metre-scale vehicles supply the white plate. The added ink sits 2.5 mm
    // above it, travels with the body, and is legible at kerb distance.
    struct FPlateLayer
    {
        TArray<FVector> Vertices,Normals;
        TArray<FProcMeshTangent> Tangents;
        TArray<int32> Indices;
        void Rect(const FTransform& Base,double Side,double U,double Z,double HalfWidth,double HalfHeight)
        {
            const FVector O=Base.TransformPosition(FVector(237.05*Side,-Side*U,44.5+Z));
            const FVector Right=Base.GetUnitAxis(EAxis::Y)*(-Side);
            const FVector N=Base.GetUnitAxis(EAxis::X)*Side;
            const FVector H=HalfWidth*Right, V(0.,0.,HalfHeight);
            Vertices.Append({O-H+V,O+H+V,O+H-V,O-H-V});
            for(int K=0;K<4;++K){Normals.Add(N);Tangents.Emplace(Right,false);}
        }
        void Draw(UProceduralMeshComponent& Batch,int32 Number,int32 Quads)
        {
            // A fixed index buffer. Pad the unused strokes at the first
            // vertex to keep the bounds local. No shape rebuild at passing.
            const int32 MaxVertices=4*Quads;
            check(!Vertices.IsEmpty() && Vertices.Num()<=MaxVertices);
            const FVector Position=Vertices[0];
            while(Vertices.Num()<MaxVertices)
            {
                Vertices.Add(Position);
                Normals.Add(FVector::ForwardVector);
                Tangents.Emplace(FVector::RightVector,false);
            }
            if(Indices.IsEmpty())
            {
                Indices.Reserve(6*Quads);
                for(int32 K=0;K<MaxVertices;K+=4)Indices.Append({K,K+2,K+1,K,K+3,K+2});
                Batch.CreateMeshSection(Number,Vertices,Indices,Normals,{}, {},Tangents,false);
            }
            else Batch.UpdateMeshSection(Number,Vertices,Normals,{}, {},Tangents);
            Vertices.Reset();Normals.Reset();Tangents.Reset();
        }
    };

    struct FRegistration
    {
        struct FNearby { double D2; FTransform Position; int32 ID; };
        static constexpr int32 Capacity=10;
        TArray<FNearby,TInlineAllocator<16>> Nearby;
        FPlateLayer Bands,Ink;
        UProceduralMeshComponent* Batch=nullptr;
        void Markings(const FTransform& Body,int32 ID)
        {
            static constexpr int Digit[]={0x3f,0x6,0x5b,0x4f,0x66,0x6d,0x7d,0x7,0x7f,0x6f};
            // A, C, E, F, H, P, U, L. Synthetic labels, paired front and back.
            static constexpr int Letters[]={0x77,0x39,0x79,0x71,0x76,0x73,0x3e,0x38};
            const int Number=(ID*317+83)%1000;
            const int Code[]={Letters[(ID/5)%8],Letters[(ID*3+1)%8],
                Digit[Number/100],Digit[(Number/10)%10],Digit[Number%10],Letters[(ID/2+4)%8],Letters[(ID+3)%8]};
            for(double Side:{-1.,1.})
            {
                for(double S:{-1.,1.})Bands.Rect(Body,Side,24.15*S,0.,2.04,5.94);
                for(int I=0;I<7;++I)
                {
                    const double X=(I-3)*5.74+(I<2 ? -.67 : I>4 ? .67 : 0.);
                    if(Code[I]&1)Ink.Rect(Body,Side,X,3.46,2.24,.49);
                    if(Code[I]&8)Ink.Rect(Body,Side,X,-3.46,2.24,.49);
                    if(Code[I]&64)Ink.Rect(Body,Side,X,0.,2.24,.49);
                    for(int J=0;J<4;++J)
                    {
                        static constexpr int Bits[]={2,4,16,32};
                        if(!(Code[I]&Bits[J]))continue;
                        const double Sign=J==0 || J==3 ? 1. : -1.;
                        const double Max=(Code[I]&(Sign>0 ? 1 : 8)) ? 2.97 : 3.95;
                        const double Min=Code[I]&64 ? .49 : 0.;
                        Ink.Rect(Body,Side,X+(J<2 ? 1.75 : -1.75),Sign*(Max+Min)*.5,.49,(Max-Min)*.5);
                    }
                }
            }
        }
        void Draw()
        {
            Batch->SetVisibility(!Nearby.IsEmpty());
            if(Nearby.IsEmpty())return;
            Nearby.Sort([](const FNearby& A,const FNearby& B){return A.D2<B.D2;});
            for(int I=0;I<FMath::Min(Capacity,Nearby.Num());++I)
                Markings(Nearby[I].Position,Nearby[I].ID);
            Bands.Draw(*Batch,0,4*Capacity);
            Ink.Draw(*Batch,1,98*Capacity);
            Nearby.Reset();
        }
    };

    struct FLightBinding
    {
        TWeakObjectPtr<UStaticMeshComponent> Mesh;
        TWeakObjectPtr<UMaterialInterface> Default;
        int32 Slot=INDEX_NONE,Role=0;
    };

    struct FCrossingLights
    {
        TArray<FLightBinding> Original;
        TWeakObjectPtr<UMaterialInstanceDynamic> Lights[5];
        int32 LastVehicle=-1,LastWalk=-1;
        float LastDark=-2.f;
        void Bind(ASiroFlow& Host)
        {
            static const FName Roles[]={TEXT("SS_live_red"),TEXT("SS_live_yellow"),TEXT("SS_live_green"),
                                      TEXT("SS_live_ped_red"),TEXT("SS_live_ped_green")};
            int Count=0;
            for(AActor* A:Host.GetLevel()->Actors)
            {
                if(!IsValid(A) || !A->ActorHasTag(TEXT("SiroSignals")))continue;
                TInlineComponentArray<UStaticMeshComponent*> Meshes(A);
                for(auto* Mesh:Meshes)
                {
                    if(!Mesh || !Mesh->GetStaticMesh())continue;
                    for(int I=0;I<5;++I)
                    {
                        const int32 K=Mesh->GetMaterialIndex(Roles[I]);
                        if(K==INDEX_NONE)continue;
                        auto* Source=Mesh->GetMaterial(K);
                        if(!Source)continue;
                        if(!Lights[I].IsValid())
                        {
                            Lights[I]=UMaterialInstanceDynamic::Create(Source,&Host);
                            if(!Lights[I].IsValid())continue;
                            ++Count;
                        }
                        Original.Add(FLightBinding{Mesh,Source,K,I});
                        Mesh->SetMaterial(K,Lights[I].Get());
                    }
                }
            }
            UE_LOG(LogTemp,Display,TEXT("SS54 SIGNAL site=%d bindings=%d roles=%d"),Host.SiteIndex,Original.Num(),Count);
        }
        void Refresh(const FMobility& Model,float Dark,bool Audit)
        {
            const int Vehicle=Model.LampState();
            const int Walk=Model.CrossingActive && Vehicle==0 ? 4 : 3;
            const bool Change=Vehicle!=LastVehicle || Walk!=LastWalk;
            if(!Change && FMath::Abs(Dark-LastDark)<.02f)return;
            for(int I=0;I<5;++I)
            {
                auto* M=Lights[I].Get();
                if(!M)continue;
                const float Level=(I==0 || I==3) ? 11.4f : 9.6f;
                const float Emission=I==Vehicle || I==Walk ? Level-2.27f*Dark : .02f;
                M->SetScalarParameterValue(TEXT("Emit"),Emission);
            }
            if(Change && Audit)
                UE_LOG(LogTemp,Display,TEXT("SS54 SIGNAL t=%.3f vehicle=%d walk=%d"),Model.Seconds,Vehicle,Walk==4?1:0);
            LastVehicle=Vehicle;LastWalk=Walk;LastDark=Dark;
        }
        void Restore()
        {
            for(const auto& Saved:Original)
            {
                auto* Mesh=Saved.Mesh.Get();
                if(Mesh && Saved.Default.IsValid() && Mesh->GetMaterial(Saved.Slot)==Lights[Saved.Role].Get())
                    Mesh->SetMaterial(Saved.Slot,Saved.Default.Get());
            }
        }
    };

    // Instance indices stay stable through weather changes. Paired transforms
    // give TSR the velocity of the individual wheel, shin, or coat.
    struct FBuffer
    {
        UInstancedStaticMeshComponent* Mesh=nullptr;
        TArray<FTransform> Now,Previous;
        void Create(ASiroFlow& Owner,UStaticMesh* Source,int32 Cull,bool Shadows)
        {
            Mesh=NewObject<UInstancedStaticMeshComponent>(&Owner);
            Mesh->SetupAttachment(Owner.GetRootComponent());
            Mesh->SetMobility(EComponentMobility::Movable);
            Mesh->SetCanEverAffectNavigation(false);
            Mesh->SetGenerateOverlapEvents(false);
            Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Mesh->SetStaticMesh(Source);
            Mesh->SetCastShadow(Shadows);
            Mesh->SetVisibleInRayTracing(false);
            Mesh->SetCullDistances(Cull-1500,Cull);
            Mesh->SetHasPerInstancePrevTransforms(true);
        }
        void Flush(bool Cut)
        {
            if(Mesh->GetInstanceCount()!=Now.Num())
            {
                Mesh->ClearInstances();
                if(!Now.IsEmpty())Mesh->AddInstances(Now,false,false,false);
            }
            else if(!Now.IsEmpty())
            {
                Mesh->BatchUpdateInstancesTransforms(0,Now,Cut ? Now : Previous,false,false,false);
                Mesh->MarkRenderInstancesDirty();
            }
            if(!Mesh->IsRegistered())Mesh->RegisterComponent();
            Swap(Now,Previous);Now.Reset();
        }
    };

    FVector Centimetres(const FPlace& P) { return {P.X*100.,-P.Y*100.,P.Z*100.}; }
    FLinearColor Linear(uint32 Rgb)
    {
        return FLinearColor::FromSRGBColor(FColor((Rgb>>16)&255,(Rgb>>8)&255,Rgb&255,255));
    }
    // Six shared kits and portraits. Sleeve and hand matches reuse the
    // same MID as the corresponding torso. Accent colours are venue-local.
    FLinearColor Fabric(FName Slot,int Style,int Site)
    {
        static constexpr uint32 Coats[]={0x313e4d,0x837258,0x84312d,0x364f43,0x171d25,0x9f826d};
        static constexpr uint32 Trims[]={0x242731,0x35433a,0x442835,0x374237,0x313847,0x64595a};
        static constexpr uint32 Denim[]={0x384158,0x262d37,0x262d39,0x49484d,0x495b71,0x343745};
        static constexpr uint32 Skin[]={0xc58e6c,0xd19975,0x885037,0x704331,0xdbad89,0xc78a71};
        static constexpr uint32 Primary[]={0xa82027,0x1152a1,0xd0bfa3,0x2a2c34,0x792232,0x141a27};
        static constexpr uint32 Accent[]={0x1d1e22,0x111725,0x78312d,0xc8b185,0x111829,0xa52729};
        static constexpr uint32 Canopy[]={0x25345a,0x712633,0x164c47,0x4f535d,0x101f32,0x67432e};
        if(Slot==TEXT("Walk_Jacket")) return Linear(Coats[Style]);
        if(Slot==TEXT("Walk_Trim"))return Linear(Trims[Style]);
        if(Slot==TEXT("Walk_Pants"))return Linear(Denim[Style]);
        if(Slot==TEXT("Walk_Tone"))return Linear(Skin[Style]);
        if(Slot==TEXT("Walk_Chestnut") && Style==4)return Linear(0x362522);
        if(Slot==TEXT("Walk_Scarf"))return Linear(Site && Style==0 ? 0x17427e : Primary[Style]);
        if(Slot==TEXT("Walk_Stripe"))return Linear(Site ? 0x181e2b : Accent[Style]);
        if(Slot==TEXT("Walk_Canopy"))return Linear(Canopy[Style]);
        if(Slot==TEXT("Walk_Panel"))return Linear(Canopy[Style])*1.38f;
        return FLinearColor::Transparent;
    }
}

#include "SanSiro/spruzzo.inl"

struct FSiroFlowState
{
    SiroSpray54::FBatch Spray;
    SiroFlow54::FMobility Model;
    SiroFlow54::FRegistration Plates;
    SiroFlow54::FBoarding Boarders;
    bool bPassengers=false;
    int32 BoardSample=MIN_int32;
    SiroFlow54::FCrossingLights Signals;
    SiroFlow54::FBuffer Bodies[10], Wheels[2], People[6][11], Umbrellas[3], LED,Brakes;
    UMaterialInstanceDynamic* Lamp=nullptr;
    UMaterialInstanceDynamic* Rear=nullptr;
    TArray<UMaterialInstanceDynamic*> WeatherMaterials;
    USpotLightComponent* Headlights[6]={};
    float Night=0.f, Rain=0.f, Snow=0.f, LastNight=-2.f, LastRain=-2.f, LastSnow=-2.f;
    int32 LampCount=0,Open=0;
    bool bFirst=true,bHidden=false,bAudit=false;
    int32 HostSite=0;

    explicit FSiroFlowState(ASiroFlow& Host) : Model(Host.SiteIndex),HostSite(Host.SiteIndex)
    {
        using namespace SiroFlow54;
        TMap<FName,UMaterialInstanceDynamic*> Metals;
        static const FName Paints[]={TEXT("Graphite"),TEXT("Marine"),TEXT("Ivory"),TEXT("Moss"),TEXT("Berry")};
        auto Metal=[&](FName Name,FLinearColor Colour,float Rough,float Metallic)
        {
            auto* M=UMaterialInstanceDynamic::Create(Host.FleetFinish.Get(),&Host);
            M->SetVectorParameterValue(TEXT("Tint"),Colour);
            M->SetScalarParameterValue(TEXT("Metal"),Metallic);
            M->SetScalarParameterValue(TEXT("Rough"),Rough);
            M->SetScalarParameterValue(TEXT("Emit"),0.f);
            WeatherMaterials.Add(M);Metals.Add(Name,M);
            return M;
        };
        static constexpr uint32 PaintRGB[]={0x343c43,0x224478,0xc5cacf,0x2d5447,0x991e2b};
        for(int I=0;I<5;++I) Metal(Paints[I],Linear(PaintRGB[I]),.253f,.56f);
        Metal(TEXT("Alloy"),Linear(0xb2b7c1),.29f,.77f);
        Metal(TEXT("Tyre"),Linear(0x171a1e),.79f,.02f);
        Metal(TEXT("Tint"),Linear(0x1f3440),.164f,.62f);
        Metal(TEXT("Charcoal"),Linear(0x212630),.40f,.40f);
        Metal(TEXT("AmberPlate"),Linear(0xe0dcd0),.36f,.15f);
        Metal(TEXT("Pearl"),Linear(0xe9e6d9),.27f,.27f);
        Rear=Metal(TEXT("Stop"),Linear(0xc71912),.32f,.12f);
        // Wheel calipers should not glow when the taillights come on.
        Metal(TEXT("Caliper"),Linear(0xac1816),.51f,.43f);
        for(int I=0;I<12;++I)
        {
            const bool Axle=I>=10;
            auto& Batch=Axle ? Wheels[I-10] : Bodies[I];
            auto* Source=Host.FleetParts[Axle ? I-8 : I/5].Get();
            Batch.Create(Host,Source,29200,true);
            const auto& Slots=Source->GetStaticMaterials();
            for(int32 K=0;K<Slots.Num();++K)
            {
                FString S=Slots[K].MaterialSlotName.ToString();S.RemoveFromStart(TEXT("BE_"));
                FName Name(*S);
                if(Name==TEXT("Paint"))Name=Paints[I%5];
                if(Name==TEXT("Stop") && Axle)Name=TEXT("Caliper");
                auto* M=Metals.FindRef(Name);
                if(!M)UE_LOG(LogTemp,Warning,TEXT("SS54 FLOW unknown vehicle slot %s"),*S);
                Batch.Mesh->SetMaterial(K,M ? M : Metals.FindChecked(TEXT("Charcoal")));
            }
        }
        LED.Create(Host,Host.LensMesh.Get(),21100,false);
        Brakes.Create(Host,Host.LensMesh.Get(),21100,false);
        Lamp=Metal(TEXT("Running"),Linear(0xfff0dc),.15f,0.f);
        LED.Mesh->SetMaterial(0,Lamp);
        auto* Stop=Metal(TEXT("Brake"),Linear(0xff1806),.22f,0.f);
        Stop->SetScalarParameterValue(TEXT("Emit"),3.8f);
        Brakes.Mesh->SetMaterial(0,Stop);
        auto* Labels=NewObject<UProceduralMeshComponent>(&Host);
        Labels->SetupAttachment(Host.GetRootComponent());
        Labels->SetMobility(EComponentMobility::Movable);
        Labels->SetCanEverAffectNavigation(false);
        Labels->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Labels->SetGenerateOverlapEvents(false);
        Labels->SetCastShadow(false);
        Labels->SetVisibleInRayTracing(false);
        Labels->SetMaterial(0,Metal(TEXT("PlateBlue"),Linear(0x153575),.36f,.1f));
        Labels->SetMaterial(1,Metal(TEXT("PlateInk"),Linear(0x121820),.41f,.03f));
        Labels->SetVisibility(false);
        Labels->RegisterComponent();
        Plates.Batch=Labels;
        Signals.Bind(Host);
        UE_LOG(LogTemp,Display,TEXT("SS54 WARDROBE parts=%d portraits=%d"),Host.WalkerParts.Num(),Host.WalkerParts.Num()==37?6:3);
        Spray.Bind(Host,Host.SprayFinish.Get());
        for(auto& Head:Headlights)
        {
            Head=NewObject<USpotLightComponent>(&Host);
            Head->SetupAttachment(Host.GetRootComponent());
            Head->SetMobility(EComponentMobility::Movable);
            Head->SetIntensityUnits(ELightUnits::Candelas);
            Head->SetIntensity(0.f);
            Head->SetLightColor(FLinearColor(1.f,.84f,.65f));
            Head->SetSourceRadius(8.f);
            Head->SetInnerConeAngle(13.f);
            Head->SetOuterConeAngle(25.f);
            Head->SetAttenuationRadius(1780.f);
            Head->SetCastShadows(false);
            Head->SetVisibility(false);
            Head->RegisterComponent();
        }

        for(int I=0;I<6;++I)
        {
            TMap<FName,UMaterialInstanceDynamic*> Finishes;
            for(int J=0;J<(I<3 ? 12 : 11);++J)
            {
                auto& Batch=J==11 ? Umbrellas[I] : People[I][J];
                const int Part=J==11 ? 33 : (J==0 && I>=3 && Host.WalkerParts.Num()==37 ? 34+(I-3) : (I%3)*11+J);
                auto* Mesh=Host.WalkerParts[Part].Get();
                Batch.Create(Host,Mesh,13600,true);
                const auto& Slots=Mesh->GetStaticMaterials();
                for(int32 K=0;K<Slots.Num();++K)
                {
                    const FName Key=Slots[K].MaterialSlotName;
                    const FLinearColor Swatch=Fabric(Key,I,Host.SiteIndex);
                    if(!Swatch.A)continue;
                    auto*& M=Finishes.FindOrAdd(Key);
                    if(!M)
                    {
                        M=UMaterialInstanceDynamic::Create(Mesh->GetMaterial(K),&Host);
                        if(!M)continue;
                        M->SetVectorParameterValue(TEXT("Tint"),Swatch);
                        WeatherMaterials.Add(M);
                    }
                    Batch.Mesh->SetMaterial(K,M);
                }
            }
        }
#if WITH_EDITOR
        bAudit=FParse::Param(FCommandLine::Get(),TEXT("SS54FlowAudit"));
#endif
        int32 Total=0;
        for(const auto& W:Model.Paths)Total+=int32(W.People.size());
        UE_LOG(LogTemp,Display,TEXT("SS54 FLOW site=%d cars=%d people=%d loops=%d road=%.2fm"),
            Host.SiteIndex,int32(Model.Roads.front().Cars.size()),Total,int32(Model.Paths.size()),Model.Roads.front().Length);
    }
    void Conditions(float Wind,float InRain,float InSnow,float InNight,float Rush)
    {
        Rain=InRain;Snow=InSnow;Night=InNight;
        Model.Wind=Wind;Model.Weather=FMath::Max(Rain,.97f*Snow);
        Model.Wet=FMath::Max(Rain,.48f*Snow);Model.Rush=Rush;
        if(FMath::Abs(LastNight-Night)+FMath::Abs(LastRain-Rain)+FMath::Abs(LastSnow-Snow)<.004f)return;
        LastNight=Night;LastRain=Rain;LastSnow=Snow;
        for(auto* M:WeatherMaterials)
        {
            M->SetScalarParameterValue(TEXT("Night"),Night);
            M->SetScalarParameterValue(TEXT("Rain"),Rain);
            M->SetScalarParameterValue(TEXT("Snow"),Snow);
        }
        Lamp->SetScalarParameterValue(TEXT("Emit"),.27f+2.94f*Night+.59f*Rain+.33f*Snow);
        Rear->SetScalarParameterValue(TEXT("Emit"),.12f+1.41f*Night+.19f*Rain);
    }

    void Vehicles(const FVector& Eye,bool Cut)
    {
        using namespace SiroFlow54;
        const float Darkness=FMath::Max3(Night,Rain*.41f,Snow*.31f);
        double Nearest[4]={6400.*6400.,6400.*6400.,6400.*6400.,6400.*6400.};
        FTransform Selected[4]={FTransform::Identity,FTransform::Identity,FTransform::Identity,FTransform::Identity};
        double Heights[4]={};
        int32 Identifier=0;
        for(const auto& R:Model.Roads)
        {
            for(const auto& V:R.Cars)
            {
                const int Type=V.Style/5;
                const auto P=R.At(V.S);
                const double Radius=Type ? 35.5 : 33.2;
                const double H=Type ? 96. : 83.5;
                const FTransform Base(FRotator(0.,-P.Angle*Deg,0.),Centimetres(P));
                Bodies[V.Style].Now.Add(Base);
                const double Spin=-100.*V.Travel/Radius*Deg;
                for(double X:{-146.7,144.})
                    Wheels[Type].Now.Add(FTransform(FRotator(Spin,0.,0.),FVector(X,0.,Radius))*Base);
                for(double Side:{-1.,1.})
                {
                    // The original Pearl slot includes the registration plate.
                    // Follow the swept headlight contour with separate strips.
                    for(double T:{1./6.,.5,5./6.})
                    {
                        const FVector Centre(232.55-19.8*T*T,Side*(40.7+39.6*T),H-20.6+7.9*T);
                        const FVector Size(.022,.141*std::sqrt(1.+T*T),.029);
                        LED.Now.Add(FTransform(FRotator(0.,Side*Deg*std::atan(T),-Side*10.),Centre,Size)*Base);
                    }
                    const bool Braking=V.Accel<-.65 || V.Speed<.31;
                    const FVector Back(Braking ? -237. : -224.,Side*56.1,H-13.29);
                    Brakes.Now.Add(FTransform(FQuat::Identity,Back,FVector(.011,.406,.037))*Base);
                }
                const double D=FVector::DistSquared(Eye,Base.GetLocation());
                if(D<2240.*2240.)Plates.Nearby.Add(FRegistration::FNearby{D,Base,Identifier});
                ++Identifier;
                if(Darkness>.025f)
                {
                    for(int I=0;I<4;++I)
                    {
                        if(D>=Nearest[I])continue;
                        for(int K=3;K>I;--K)
                        {
                            Nearest[K]=Nearest[K-1]; Selected[K]=Selected[K-1]; Heights[K]=Heights[K-1];
                        }
                        Nearest[I]=D;Selected[I]=Base;Heights[I]=H-16.65;
                        break;
                    }
                }
            }
        }
        LampCount=0;
        for(int I=0;I<6;++I)
        {
            auto* L=Headlights[I];
            const int Rank=I/2;
            const double Distance=std::sqrt(Nearest[Rank]);
            const double Scale=Smooth((6400.-Distance)/2300.)*Smooth((std::sqrt(Nearest[3])-Distance)/612.);
            if(Scale<=.001){L->SetVisibility(false);continue;}
            const double Side=I%2 ? 1. : -1.;
            const auto& B=Selected[Rank];
            L->SetRelativeLocationAndRotation(B.TransformPosition({235.,Side*60.5,Heights[Rank]}),
                B.GetRotation()*FRotator(-7.6,Side*3.1,0.).Quaternion());
            L->SetIntensity(float(Scale*Spray.Beam*Darkness));
            L->SetVisibility(true);++LampCount;
        }
        for(auto& B:Bodies)B.Flush(Cut);
        for(auto& W:Wheels)W.Flush(Cut);
        LED.Flush(Cut);Brakes.Flush(Cut);Plates.Draw();
    }

    void Walkers(const FVector& Eye,bool Cut)
    {
        using namespace SiroFlow54;
        Open=0;
        for(const auto& W:Model.Paths)
        {
            const bool Narrow=W.Use==EWalk::Scanner;
            for(const auto& V:W.People)
            {
                const FPlace P=W.At(V.S);
                FVector Floor=Centimetres(P);
                if(W.Use==EWalk::Crossing && !Signals.Original.IsEmpty())
                {
                    // Feet follow the short tactile apron and then the existing painted surface.
                    const double FromAxis=HostSite==0 ? std::abs(P.Y+114.) :
                        (HostSite==1 ? std::abs(P.X+73.) : std::abs(P.X+141.));
                    const double Lip=Smooth((FromAxis-(HostSite==0?6.:(HostSite==1?5.:4.))+.12)/.41);
                    Floor.Z=(HostSite==0?-11.9:-10.05)+Lip*(HostSite==0?2.91:4.42);
                }
                auto* Group=People[V.Style];
                const bool HasShade=W.Canopy && V.Capacity<.86;
                auto& Shade=Umbrellas[V.Style%3];
                if(HasShade && V.Cover>.82)++Open;
                if(FVector::DistSquared(Floor,Eye)>15600.*15600.)
                {
                    // Keep indices and local coordinates stable outside the
                    // draw distance without spending 11 joint solves per fan.
                    const FTransform Distant(FQuat::Identity,Floor,FVector(.01));
                    for(int K=0;K<11;++K)Group[K].Now.Add(Distant);
                    if(HasShade)Shade.Now.Add(Distant);
                    continue;
                }
                const FGait G(V);
                const FTransform Base(FRotator(0.,-P.Angle*Deg,0.),Floor,FVector(V.Scale));
                const double Move=G.Weight;
                const double Pulse=std::sin(G.Cycle)*Move;
                const double Wave=std::cos(G.Cycle-.16)*Move;
                const double Wait=std::sin(Model.Seconds*1.88+V.Phase)*(1.-Move);
                const FVector Pelvis(0.,Narrow ? Pulse*.64 : Pulse*1.45,G.Height);
                const FQuat Torso=FRotator(-1.35-1.5*Move-2.*Model.Wind,
                    (Narrow ? 2.7 : 4.8)*Wave+2.7*Wait,.94*Pulse).Quaternion();
                Group[0].Now.Add(FTransform(Torso,Pelvis)*Base);
                for(int J=0;J<2;++J)
                {
                    const double Side=J ? 1. : -1.;
                    const auto& F=G.Legs[J];
                    const FVector Hip(0.,Side*9.,G.Height);
                    const FQuat Upper=FRotator(F.Thigh,0.,0.).Quaternion();
                    const FVector Knee=Hip+Upper.RotateVector(FVector(0.,0.,-43.));
                    Group[1+J].Now.Add(FTransform(Upper,Hip)*Base);
                    Group[3+J].Now.Add(FTransform(FRotator(F.Shin,0.,0.),Knee)*Base);
                    Group[9+J].Now.Add(FTransform(FRotator(F.Pitch,0.,0.),FVector(F.X,Side*9.,F.Z))*Base);
                    const FVector Shoulder=Pelvis+Torso.RotateVector(FVector(0.,Side*20.,51.));
                    const double Raised=J && HasShade ? Smooth(V.Cover/.65) : 0.;
                    const double Swing=(Narrow ? 10. : 18.)*Side*Wave;
                    const double Angle=(-7.+Swing+.62*Wait)*(1.-Raised)+(4.+.93*Pulse)*Raised;
                    const FQuat Bicep=Torso*FRotator(Angle,0.,-Side*(Narrow ? 1.7 : 3.9)).Quaternion();
                    const FVector Elbow=Shoulder+Bicep.RotateVector(FVector(0.,0.,-31.));
                    const double Bend=(15.-Side*3.*Wave)*(1.-Raised)+(82.-Pulse)*Raised;
                    const FQuat Forearm=Bicep*FRotator(Bend,0.,0.).Quaternion();
                    Group[5+J].Now.Add(FTransform(Bicep,Shoulder)*Base);
                    Group[7+J].Now.Add(FTransform(Forearm,Elbow)*Base);
                    if(J && HasShade)
                    {
                        const FVector Hand=Elbow+Forearm.RotateVector(FVector(0.,0.,-27.));
                        const double Opening=Smooth((V.Cover-.62)/.38);
                        const double Lean=Model.Wind*(3.6+.83*std::sin(Model.Seconds*3.+V.Phase));
                        // Lift first and then open the canopy. Park unused
                        // compact instances inside the hand until the next rain.
                        const FVector Scale(.001+Opening*.999,.001+Opening*.999,
                            .001+.999*Smooth((V.Cover-.53)/.21));
                        Shade.Now.Add(FTransform(FRotator(Lean,0.,-1.6),Hand,Scale)*Base);
                    }
                }
            }
        }
        if(bPassengers)
        {
            // No spawning, hiding or swapping a person at the threshold. A single
            // continuous pose in the track clock drives both feet across the sill.
            for(const auto& Guest:Boarders.People)
            {
                const auto& P=Guest.Place;
                const auto& V=Guest.Walker;
                const FTransform Base(FRotator(0.,-P.Angle*Deg,0.),Centimetres(P),FVector(V.Scale));
                auto* Group=People[V.Style];
                for(int K=0;K<11;++K)
                {
                    const auto& J=Guest.Parts[K];
                    Group[K].Now.Add(FTransform(FRotator(J.Pitch,J.Yaw,J.Roll),FVector(J.X,J.Y,J.Z))*Base);
                }
            }
        }
        for(auto& Set:People)for(auto& B:Set)B.Flush(Cut);
        for(auto& B:Umbrellas)
        {
            B.Flush(Cut);
            B.Mesh->SetVisibility(Model.Wet>.004 || Open>0);
        }
    }

    void Advance(ASiroFlow& Host,double Dt)
    {
        const int32 LastSecond=int32(Model.Seconds/2.);
        // The control law is independent of the render cadence. Always advance
        // out-of-view traffic so cuts to another street preserve the headway.
        for(double T=Dt;T>0.;)
        {
            const double Step=std::min(T,1./40.);
            Model.Step(Step);T-=Step;
        }
        Signals.Refresh(Model,Night,bAudit);
        FVector Eye=FVector::ZeroVector;
        if(const auto* PC=Host.GetWorld()->GetFirstPlayerController())
        {
            FRotator View;
            PC->GetPlayerViewPoint(Eye,View);
            Eye=Host.GetActorTransform().InverseTransformPosition(Eye);
        }
        const bool Inside=Host.SiteIndex==0 && FMath::Abs(Eye.X)<6400. && FMath::Abs(Eye.Y)<4200. && Eye.Z<2850.;
        Spray.Advance(Model,Eye,Host.GetRoadMoisture(),Rain,Snow,Night,Inside,bAudit);
        if(!Inside || bFirst)
        {
            Vehicles(Eye,bFirst || bHidden);
            Walkers(Eye,bFirst || bHidden);
            bFirst=false;
        }
        else if(!bHidden)
        {
            Plates.Batch->SetVisibility(false);
            for(auto* Head:Headlights)Head->SetVisibility(false);
            LampCount=0;
        }
        bHidden=Inside;
        if(bAudit && LastSecond!=int32(Model.Seconds/2.))
        {
            int32 Stopped=0;double Speed=0.;
            const auto& Fleet=Model.Roads.front().Cars;
            for(const auto& V:Fleet){Stopped+=V.Speed<.36;Speed+=V.Speed;}
            UE_LOG(LogTemp,Display,TEXT("SS54 FLOW t=%.2f speed=%.3f gapMin=%.3f waiting=%d crosses=%d onZebra=%d umbrellas=%d headlights=%d rush=%.3f sheltered=%d"),
                Model.Seconds,Speed/double(Fleet.size()),Model.MinGap,Stopped,Model.Crossings,
                int32(Model.CrossingActive),Open,LampCount,Model.Rush,int32(Inside));
        }
    }
};

ASiroParking::ASiroParking()
{
    Cars=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Cars"));
    SetRootComponent(Cars);
    Cars->SetMobility(EComponentMobility::Static);
    Cars->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Cars->SetCanEverAffectNavigation(false);
    PrimaryActorTick.bCanEverTick=false;
}

ASiroFlow::ASiroFlow()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("SiroFlowRoot")));
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.TickGroup=TG_PostUpdateWork;
}
void ASiroFlow::BeginPlay()
{
    Super::BeginPlay();
    if(GetNetMode()==NM_DedicatedServer){SetActorTickEnabled(false);return;}
    auto Missing=[](const TObjectPtr<UStaticMesh>& S) { return !IsValid(S.Get()); };
    if(SiteIndex<0 || SiteIndex>2 || (WalkerParts.Num()!=34 && WalkerParts.Num()!=37) || FleetParts.Num()!=4 ||
       WalkerParts.ContainsByPredicate(Missing) || FleetParts.ContainsByPredicate(Missing) || !FleetFinish || !LensMesh)
    {
        UE_LOG(LogTemp,Error,TEXT("SS54 FLOW invalid venue or missing kit: site=%d people=%d fleet=%d finish=%d lens=%d"),
            SiteIndex,WalkerParts.Num(),FleetParts.Num(),FleetFinish ? 1 : 0,LensMesh ? 1 : 0);
        SetActorTickEnabled(false);
        return;
    }
    State=MakeShared<FSiroFlowState>(*this);
    State->Conditions(Breeze,Rainfall,Snowfall,Darkness,Demand);
    State->Advance(*this,0.);
}
void ASiroFlow::UpdateBoarding(double RailwaySeconds,const SiroRail::FTrack& Track)
{
    if(!State || SiteIndex)return;
    if(!State->bPassengers)
    {
        State->Boarders.Prepare();
        State->bPassengers=true;
    }
    State->Boarders.Update(RailwaySeconds,Track);
    if(State->bAudit && int32(RailwaySeconds*6.)!=State->BoardSample)
    {
        State->BoardSample=int32(RailwaySeconds*6.);
        for(const auto& Guest:State->Boarders.People)
        {
            const auto& P=Guest.Place;
            UE_LOG(LogTemp,Display,TEXT("SIRO BOARD t=%.3f x=%.3f y=%.3f z=%.3f yaw=%.3f"),RailwaySeconds,P.X,P.Y,P.Z,P.Angle);
        }
    }
}
void ASiroFlow::SetConditions(float Wind,float Rain,float Snow,float Night,float Rush)
{
    auto Unit=[](float X) { return FMath::IsFinite(X) ? FMath::Clamp(X,0.f,1.f) : 0.f; };
    Breeze=Unit(Wind);Rainfall=Unit(Rain);Snowfall=Unit(Snow);Darkness=Unit(Night);Demand=Unit(Rush);
    if(State)State->Conditions(Breeze,Rainfall,Snowfall,Darkness,Demand);
}
void ASiroFlow::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if(State && DeltaSeconds>0.f && FMath::IsFinite(DeltaSeconds))State->Advance(*this,FMath::Min(double(DeltaSeconds),.5));
}
void ASiroFlow::EndPlay(const EEndPlayReason::Type Reason)
{
    if(State)State->Signals.Restore();
    State.Reset();
    Super::EndPlay(Reason);
}
