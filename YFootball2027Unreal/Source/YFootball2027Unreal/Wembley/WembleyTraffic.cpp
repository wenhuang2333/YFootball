#include "WembleyTraffic.h"
#include "WembleyFrame.h"
#include "WembleyLife.h"
#include "Algo/BinarySearch.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"

namespace WembleyMotor
{
// Author in metres, +Y north. Reflect only once when sampling the final pose.
// Changing a road also requires changing the corresponding kerbs in traffic.py.
using V=FVector2D;
constexpr double HalfGap=1.85, HeadRadius=7.9, PorticoRadius=10.4;
constexpr int32 Floats=22, MaxBeams=4;
constexpr double Pi=UE_DOUBLE_PI;
static V Left(V D) { return V(-D.Y,D.X); }
static V Rotate(V D,double A) { return D*FMath::Cos(A)+Left(D)*FMath::Sin(A); }

struct FGuide
{
    V P,D;
    double Speed=0,Signal=0,S=0,T=0,Z=0;
    // Front right, front left, rear right, rear left. Axle centres are
    // measured directly from both shared Matchday bodies. Metres throughout.
    double Travel[4]={};
    double Curvature=0;
    V Hub(int32 Index) const
    {
        return P+D*(Index<2?1.44:-1.467)+Left(D)*(Index%2?.87:-.87);
    }
};
struct FRoute
{
    TArray<FGuide> Points;
    bool bPark=false;
    double MaxSpeed=0,Period=0,Length=0,Delivery=-1;

    // Heights follow the existing kerb crossings and surfaces (in metres).
    double Height(V P) const
    {
        double H=bPark?.008:-.044;
        auto Rise=[&](double Dist,double Edge,double Level)
        {
            H=FMath::Max(H,FMath::Lerp(H,Level,1.-FMath::SmoothStep(Edge-1.1,Edge+1.1,Dist)));
        };
        if(bPark)
        {
            Rise((P-V(-936,88)).Size(),10.45,.016);
            Rise((P-V(-472,107)).Size(),15.3,.031);
            Rise(FMath::Abs(P.X+610.),1.8,.061);
            Rise(FMath::Abs(P.X+521.),1.25,.043);
            Rise(FMath::Abs(P.X+792.),2.45,.032);
        }
        else
        {
            const double X=FMath::Abs(P.X);
            if (P.Y<0.)
            {
                Rise((V(X,P.Y)-V(969,-171)).Size(),10.45,-.011);
                Rise(FMath::Abs(X-410.),6.,-.030);
                Rise(FMath::Abs(X-206.),4.5,-.030);
                Rise(FMath::Abs(X-51.),4.,-.028);
            }
            else
            {
                Rise((V(X,P.Y)-V(410,205)).Size(),10.45,-.011);
                Rise((V(X,P.Y)-V(57,205)).Size(),10.45,-.011);
            }
        }
        return H;
    }
    // Height of each tyre at the wheel track, not at the vehicle centre.
    // The two trail crossings are short enough for one axle to leave
    // before the second reaches the crown. Smooth just the tyre contact.
    double Contact(V P) const
    {
        auto Patch=[](double Distance,double Radius)
        {
            return 1.-FMath::SmoothStep(Radius-.18,Radius+.18,Distance);
        };
        if(!bPark)
        {
            const double X=FMath::Abs(P.X);
            double H=-.044;
            if(P.Y<0.)
            {
                H+=.014*Patch(FMath::Abs(X-410.),6.);
                H+=.014*Patch(FMath::Abs(X-206.),4.5)*Patch(FMath::Abs(P.Y+83.),85.);
                H=FMath::Lerp(H,-.011,Patch((V(X,P.Y)-V(969,-171)).Size(),10.45));
            }
            else
            {
                const double End=FMath::Min(FMath::Abs(X-410.),FMath::Abs(X-57.));
                H=FMath::Lerp(H,-.011,Patch(V(End,P.Y-205.).Size(),10.45));
            }
            return H;
        }
        double H=.008;
        if(P.X<-910.) H+=.008*Patch((P-V(-936,88)).Size(),10.45);
        else if(P.X>-500.) H+=.023*Patch((P-V(-472,107)).Size(),14.78);
        else if(FMath::Abs(P.X+521.)<2.4)
        {
            const double U=FMath::Clamp((FMath::Abs(P.X+521.)-1.005)/1.33,0.,1.);
            H=FMath::Lerp(.047,.008,U);
        }
        else if(FMath::Abs(P.X+610.)<15.)
        {
            const V D=V(38.,15.).GetSafeNormal();
            const V Q=P-V(-610.,66.);
            const double Span=V::DotProduct(Q,D);
            const double Diagonal=Patch(FMath::Abs(V::DotProduct(Q,Left(D))),1.50)*Patch(Span,.06);
            const double Straight=Patch(FMath::Abs(Q.X),1.50)*Patch(-Q.Y,.06);
            H+=.053*FMath::Max(Diagonal,Straight);
        }
        else if(FMath::Abs(P.X+792.)<3.)
            H+=.024*Patch(FMath::Abs(P.X+792.),2.6)*Patch(P.Y-66.,.06);
        return H;
    }
    void Add(V P,V D,double Speed,double Signal=0.)
    {
        const double Span=Points.IsEmpty()?0.:(P-Points.Last().P).Size();
        if(!Points.IsEmpty() && Span<.00001)
        {
            Points.Last().Speed=FMath::Min(Speed,Points.Last().Speed);
            return;
        }
        const double S=Span+(Points.IsEmpty()?0.:Points.Last().S);
        Points.Add(FGuide{P,D,Speed,Signal,S,0.,Height(P)});
    }
    void Straight(V End,V D)
    {
        const V Start=Points.Last().P;
        const int32 Steps=FMath::Max(1,FMath::CeilToInt((End-Start).Size()/1.1));
        for(int32 I=1;I<=Steps;++I) Add(FMath::Lerp(Start,End,double(I)/Steps),D,MaxSpeed);
    }
    static double Join(double R)
    {
        // Tangency between a 7 m left entry arc and a clockwise island.
        return FMath::Sqrt(FMath::Square(7.+R)-FMath::Square(7.+HalfGap));
    }
    void Turn(V End,V D,double Radius,bool bHotel)
    {
        const V N=Left(D);
        const double H=Join(Radius),Alpha=FMath::Atan2(H,7.+HalfGap);
        const double Cruise=bHotel?2.66:3.72;
        Straight(End-H*D+HalfGap*N,D);
        Points.Last().Speed=Cruise;
        auto Spur=[&](double A,double Sign)
        {
            Add(End+(7.*FMath::Sin(A)-H)*D+Sign*(HalfGap+7.-7.*FMath::Cos(A))*N,
                Sign*FMath::Cos(A)*D+FMath::Sin(A)*N,Cruise,Sign);
        };
        for(int32 I=1;I<=24;++I) Spur(Alpha*I/24.,1.);
        for(int32 I=1;I<=120;++I)
        {
            const double A=(Pi*.5+Alpha)*(1.-I/60.);
            const V Radial=Rotate(D,A);
            Add(End+Radius*Radial,-Left(Radial),Cruise,A>-.53?1.:-1.);
            if(bHotel && I==60)
            {
                // Every arrival actually pauses at the hotel, then pulls away.
                Points.Last().Speed=0.;
                Delivery=Points.Last().S;
            }
        }
        for(int32 I=23;I>=0;--I) Spur(Alpha*I/24.,-1.);
    }
    void Build(TArray<V> Path,bool Park,double Limit)
    {
        bPark=Park;
        MaxSpeed=Limit;
        const V D0=(Path[1]-Path[0]).GetSafeNormal();
        Add(Path[0]+D0*Join(HeadRadius)+Left(D0)*HalfGap,D0,3.72,-1.);
        for(int32 Side=0;Side<2;++Side)
        {
            V D=(Path[1]-Path[0]).GetSafeNormal();
            for(int32 I=1;I<Path.Num()-1;++I)
            {
                const V Out=(Path[I+1]-Path[I]).GetSafeNormal();
                const double A=FMath::Atan2(D.X*Out.Y-D.Y*Out.X,D.X*Out.X+D.Y*Out.Y);
                constexpr double Radius=18.;
                const double Bend=FMath::Sign(A)*Radius;
                const V Tangent=Path[I]-D*(Radius*FMath::Tan(FMath::Abs(A)*.5));
                const V Centre=Tangent+Left(D)*Bend;
                Straight(Tangent+Left(D)*HalfGap,D);
                for(int32 J=1;J<=36;++J)
                {
                    const V T=Rotate(D,A*J/36.);
                    Add(Centre+Left(T)*(HalfGap-Bend),T,5.51);
                }
                D=Out;
            }
            const bool bEntry=bPark && Side==0;
            // The hotel curb is close to the east door. Offset the approach
            // westwards to widen the turn while retaining the east drop-off.
            Turn(Path.Last()-D*(bEntry?.5:0.),D,bEntry?PorticoRadius:HeadRadius,bEntry);
            for(int32 I=0;I<Path.Num()/2;++I) Path.Swap(I,Path.Num()-1-I);
        }
        check((Points[0].P-Points.Last().P).Size()<.001);
        // Limit acceleration and braking on both sides of each turn, including
        // across wrap-around. Phase uses travel time, so vehicles queue naturally.
        for(int32 Pass=0;Pass<2;++Pass)
        {
            for(int32 I=1;I<Points.Num();++I)
            {
                auto& B=Points[I]; const auto& A=Points[I-1];
                B.Speed=FMath::Min(B.Speed,FMath::Sqrt(A.Speed*A.Speed+2.8*(B.S-A.S)));
            }
            Points[0].Speed=FMath::Min(Points[0].Speed,Points.Last().Speed);
            for(int32 I=Points.Num()-2;I>=0;--I)
            {
                auto& A=Points[I]; const auto& B=Points[I+1];
                A.Speed=FMath::Min(A.Speed,FMath::Sqrt(B.Speed*B.Speed+4.2*(B.S-A.S)));
            }
            Points.Last().Speed=Points[0].Speed;
        }
        TArray<FGuide> Data=MoveTemp(Points);
        Points.Reserve(Data.Num()+1);
        for(int32 I=0;I<Data.Num();++I)
        {
            FGuide Q=Data[I];
            if(I)
            {
                const auto& A=Points.Last();
                Q.T=A.T+2.*(Q.S-A.S)/(Q.Speed+A.Speed);
            }
            Points.Add(Q);
            if(Q.S==Delivery)
            {
                Q.T+=2.3;
                Points.Add(Q);
            }
        }
        Period=Points.Last().T;
        Length=Points.Last().S;
        // Integrate each tyre's actual path at authoring resolution. Equal
        // guide positions during the hotel stop integrate to zero, including
        // the two wheels on the outside of the island.
        for(int32 I=1;I<Points.Num();++I)
        {
            const FGuide& A=Points[I-1];
            FGuide& B=Points[I];
            for(int32 Wheel=0;Wheel<4;++Wheel)
                B.Travel[Wheel]=A.Travel[Wheel]+(B.Hub(Wheel)-A.Hub(Wheel)).Size();
        }
        // Tangent change over a short rolling neighbourhood anticipates a
        // bend and eases off on exit, including the wrap back to guide 0.
        const int32 N=Points.Num()-1;
        for(int32 I=0;I<N;++I)
        {
            int32 Ahead=I,Behind=I;
            double ForwardSpan=0.,BackSpan=0.;
            while(ForwardSpan<1.35 && Ahead<I+N)
            {
                ++Ahead;
                ForwardSpan=Points[Ahead%N].S+(Ahead>=N?Length:0.)-Points[I].S;
            }
            while(BackSpan<1.35 && Behind>I-N)
            {
                --Behind;
                BackSpan=Points[I].S+(Behind<0?Length:0.)-Points[(Behind+N)%N].S;
            }
            const V Before=Points[(Behind+N)%N].D,After=Points[Ahead%N].D;
            Points[I].Curvature=FMath::Atan2(V::DotProduct(Left(Before),After),V::DotProduct(Before,After))/(ForwardSpan+BackSpan);
        }
        Points.Last().Curvature=Points[0].Curvature;
    }

    // Acceleration between guides is constant. Integrate distance before
    // interpolating position and heading so a stopped tyre stays stopped.
    FGuide Sample(double Time,double& Brake) const
    {
        const double Lap=FMath::FloorToDouble(Time/Period);
        const double T=Time-Lap*Period;
        const int32 I=FMath::Clamp(Algo::UpperBoundBy(Points,T,&FGuide::T),1,Points.Num()-1);
        const FGuide& A=Points[I-1];
        const FGuide& B=Points[I];
        const double Dt=T-A.T;
        const double Acc=(B.Speed-A.Speed)/(B.T-A.T);
        const double DS=(A.Speed+.5*Acc*Dt)*Dt;
        const double W=B.S==A.S?0.:FMath::Clamp(DS/(B.S-A.S),0.,1.);
        const double Speed=A.Speed+Acc*Dt;
        Brake=Speed<.15?1.:FMath::Clamp(-Acc*.51,0.,1.);
        FGuide Q{FMath::Lerp(A.P,B.P,W),FMath::Lerp(A.D,B.D,W).GetSafeNormal(),Speed,A.Signal,
                 Lap*Length+A.S+DS,T,FMath::Lerp(A.Z,B.Z,W)};
        for(int32 Wheel=0;Wheel<4;++Wheel)
            Q.Travel[Wheel]=Lap*Points.Last().Travel[Wheel]+FMath::Lerp(A.Travel[Wheel],B.Travel[Wheel],W);
        Q.Curvature=FMath::Lerp(A.Curvature,B.Curvature,W);
        return Q;
    }
};

struct FDriver
{
    int32 Road,Body,Index;
    double Start,Seed;
    FLinearColor Colour;
    double GlassTime=-1.;
    double Period=1.,Active=1.;
    int32 Sweep=0;
};
struct FRainArm
{
    FVector Pin;
    FQuat Mount;
    double Scale, Park, Full, Rock;
};
#include "WembleyWipers.inl"

// Keep a stroke in progress even when a weather transition ends. The
// windscreen and tailgate are pivoted in the original body coordinate system.
static FTransform GlassPose(const FRainArm& Arm,double T,const FTransform& Body)
{
    const double Alpha=(T>0. && T<1.)?.5-.5*FMath::Cos(Pi*(T<=.47?T/.47:(1.-T)/.53)):0.;
    const double Rad=FMath::DegreesToRadians(FMath::Lerp(Arm.Park,Arm.Full,Alpha));
    FQuat Q=Arm.Mount*FQuat(FVector::UpVector,-Rad);
    if(Arm.Rock>0.)
    {
        const double Angle=Arm.Rock*FMath::Sqrt(.001+.999*FMath::Square(FMath::Cos(Rad)));
        Q=Q*FQuat(FVector::RightVector,Angle);
    }
    return FTransform(Q,Arm.Pin,FVector(Arm.Scale))*Body;
}
static void RainClock(FDriver& Car,double Water,double Dt)
{
    if(Car.GlassTime>=0.)Car.GlassTime+=Dt;
    if(Car.GlassTime>=Car.Period)
    {
        Car.GlassTime-=Car.Period;
        Car.Sweep=(Car.Sweep+1)%3;
        if(Water<=.022 && Car.Sweep!=1)Car.GlassTime=-1.;
    }
    if(Car.GlassTime<0. && Water>.022)
    {
        Car.GlassTime=0.;
        Car.Sweep=2; // front first, allow the hatch to finish its slower cycle
    }
    if(Car.GlassTime>=0. && Car.GlassTime<=Dt && Car.Sweep!=1)
    {
        Car.Active=(1.34-.58*Water)*(.921+.167*Car.Seed);
        Car.Period=Car.Active+2.6*FMath::Square(1.-Water)+.121*Car.Seed;
    }
}
struct FBatch
{
    TWeakObjectPtr<UInstancedStaticMeshComponent> Cars,Equipment,Blades;
    TArray<FTransform> Poses,Previous,Glass,OldGlass;
    int32 Arms=0;
    TArray<float> Params;
};
struct FBeam
{
    FRotator Rot;
    FVector P;
    double Distance;
    float Power;
};
}

struct FWembleyMotorPool
{
    TArray<WembleyMotor::FRoute> Lanes;
    TArray<WembleyMotor::FDriver> Drivers;
    WembleyMotor::FBatch Groups[2];
    TWeakObjectPtr<USpotLightComponent> Beams[WembleyMotor::MaxBeams];
    double Clock=0,Rate=1.;
    bool bVisible=true;
};

int32 FWembleyTraffic::Count() const
{
    return MotorPool?MotorPool->Drivers.Num():0;
}

void FWembleyTraffic::Init(AWembleyLife& Owner, const FWembleyFrame& Frame)
{
    using namespace WembleyMotor;
    if(MotorPool)
    {
        for(auto& Layer:MotorPool->Groups)
        {
            if(Layer.Cars.IsValid()) Layer.Cars->DestroyComponent();
            if(Layer.Equipment.IsValid()) Layer.Equipment->DestroyComponent();
            if(Layer.Blades.IsValid()) Layer.Blades->DestroyComponent();
        }
        for(auto& Beam:MotorPool->Beams) if(Beam.IsValid()) Beam->DestroyComponent();
    }
    MotorPool=MakeShared<FWembleyMotorPool>();
    auto& Pool=*MotorPool;
    FRandomStream Random(20270429);
    const FLinearColor Colours[]={
        {.62f,.658f,.67f},{.035f,.043f,.052f},{.19f,.21f,.239f},{.372f,.023f,.016f},
        {.021f,.042f,.114f},{.011f,.022f,.027f},{.202f,.268f,.339f},{.032f,.113f,.092f},
        {.398f,.335f,.237f},{.52f,.545f,.571f},{.119f,.146f,.184f},{.032f,.025f,.023f}
    };
    auto Street=[&](TArray<V> Path,double Limit,int32 N)
    {
        const int32 Road=Pool.Lanes.Num();
        auto& Line=Pool.Lanes.AddDefaulted_GetRef();
        Line.Build(MoveTemp(Path),Frame.bPark,Limit);
        const double Step=Line.Period/N;
        for(int32 I=0;I<N;++I)
        {
            const int32 Model=Random.FRand()<.43f?1:0;
            auto& Layer=Pool.Groups[Model];
            const int32 Id=Layer.Poses.Add(FTransform::Identity);
            Layer.Params.AddZeroed(Floats);
            const double Seed=Random.FRand();
            const double Start=(I+.32+.07*Road+Random.FRandRange(-.095f,.095f))*Step;
            Pool.Drivers.Add(FDriver{Road,Model,Id,Start,Seed,Colours[Random.RandRange(0,UE_ARRAY_COUNT(Colours)-1)]});
        }
        UE_LOG(LogTemp,Display,TEXT("WML lane=%d cars=%d length=%.2fm circuit=%.2fs interval=%.2fs"),
               Road,N,Line.Length,Line.Period,Step);
    };
    if(Frame.bPark) Street({{-936,88},{-882,88},{-830,66},{-603,66},{-545,107},{-472,107}},6.8,16);
    else
    {
        Street({{-969,-171},{969,-171}},10.8,127);
        Street({{-410,205},{-57,205}},8.55,31);
        Street({{57,205},{410,205}},8.55,31);
    }
    for(int32 B=0;B<2;++B)
    {
        UStaticMesh* Mesh=Owner.Mesh(B?TEXT("CarTouringV"):TEXT("CarSportV"));
        if(!Mesh)
        {
            UE_LOG(LogTemp,Error,TEXT("WML traffic missing Matchday car %d"),B);
            continue;
        }
        auto* C=NewObject<UInstancedStaticMeshComponent>(&Owner,NAME_None,RF_Transient);
        C->SetupAttachment(Owner.GetRootComponent());
        C->SetMobility(EComponentMobility::Movable);
        C->SetStaticMesh(Mesh);
        C->SetCanEverAffectNavigation(false);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetGenerateOverlapEvents(false);
        C->SetVisibleInRayTracing(false);
        C->bAffectDistanceFieldLighting=false;
        C->SetCastShadow(true);
        C->SetWorldPositionOffsetDisableDistance(7800);
        C->SetCullDistances(58000,68000);
        C->SetNumCustomDataFloats(Floats);
        C->SetHasPerInstancePrevTransforms(true);
        for(int32 I=0;I<Mesh->GetStaticMaterials().Num();++I)
        {
            const FString Key=TEXT("Car")+Mesh->GetStaticMaterials()[I].MaterialSlotName.ToString();
            if(UMaterialInterface* M=Owner.Material(Key)) C->SetMaterial(I,M);
            else UE_LOG(LogTemp,Error,TEXT("WML traffic missing material %s"),*Key);
        }
        C->RegisterComponent();
        auto& Batch=Pool.Groups[B];
        Batch.Cars=C;
        auto Accessory=[&](const TCHAR* Id,int32 FarDistance)->UInstancedStaticMeshComponent*
        {
            UStaticMesh* Local=Owner.Mesh(Id);
            if(!Local)return nullptr; // preserve previous levels and their old maps
            auto* Part=NewObject<UInstancedStaticMeshComponent>(&Owner,NAME_None,RF_Transient);
            Part->SetupAttachment(Owner.GetRootComponent());
            Part->SetMobility(EComponentMobility::Movable);
            Part->SetStaticMesh(Local);
            Part->SetCanEverAffectNavigation(false);
            Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Part->SetGenerateOverlapEvents(false);
            Part->SetVisibleInRayTracing(false);
            Part->bAffectDistanceFieldLighting=false;
            Part->SetCastShadow(false);
            Part->SetCullDistances(FarDistance-900,FarDistance);
            Part->SetNumCustomDataFloats(Floats);
            Part->SetHasPerInstancePrevTransforms(true);
            Part->RegisterComponent();
            return Part;
        };
        Batch.Equipment=Accessory(B?TEXT("Motor_TouringV"):TEXT("Motor_SportV"),13800);
        Batch.Blades=Accessory(TEXT("Motor_AeroWiper"),6300);
        if(Batch.Blades.IsValid())
        {
            Batch.Arms=B?3:2;
            Batch.Glass.Init(FTransform::Identity,Batch.Arms*Batch.Poses.Num());
        }
    }
    for(auto& Ref:Pool.Beams)
    {
        auto* Beam=NewObject<USpotLightComponent>(&Owner,NAME_None,RF_Transient);
        Beam->SetupAttachment(Owner.GetRootComponent());
        Beam->SetMobility(EComponentMobility::Movable);
        Beam->SetLightColor(FLinearColor(.895f,.938f,1.f));
        Beam->SetIntensityUnits(ELightUnits::Candelas);
        Beam->SetSourceRadius(9.f);
        Beam->SetSourceLength(22.f);
        Beam->SetInnerConeAngle(11.f);
        Beam->SetOuterConeAngle(28.f);
        Beam->SetAttenuationRadius(1450.f);
        Beam->SetIndirectLightingIntensity(0.f);
        Beam->SetAffectTranslucentLighting(false);
        Beam->SetCastShadows(false);
        Beam->SetIntensity(0.f);
        Beam->RegisterComponent();
        Ref=Beam;
    }
    Update(Frame);
}

void FWembleyTraffic::Update(const FWembleyFrame& Frame)
{
    using namespace WembleyMotor;
    if(!MotorPool) return;
    auto& Pool=*MotorPool;
    const double Target=1.-.235*Frame.Snow-.138*Frame.Rain-.05*Frame.Night-.026*Frame.Wind;
    const double Dt=FMath::Max(0.f,Frame.Dt);
    // Analytic response keeps existing cars in the same place as a storm starts.
    const double Blend=1.-FMath::Exp(-Dt/1.6);
    Pool.Clock+=Target*Dt+(Pool.Rate-Target)*1.6*Blend;
    Pool.Rate+=(Target-Pool.Rate)*Blend;
    const bool Indoor=Frame.bPark?
        (FMath::Abs(Frame.Eye.X)<5200. && FMath::Abs(Frame.Eye.Y+9400.)<3700. && Frame.Eye.Z<1550.):
        (FMath::Square(Frame.Eye.X/10600.)+FMath::Square(Frame.Eye.Y/7600.)<1. && Frame.Eye.Z<3700.);
    const bool Resume=!Pool.bVisible && !Indoor;
    if(Pool.bVisible==Indoor)
    {
        Pool.bVisible=!Indoor;
        for(auto& Group:Pool.Groups)
        {
            if(Group.Cars.IsValid()) Group.Cars->SetVisibility(!Indoor);
            if(Group.Equipment.IsValid()) Group.Equipment->SetVisibility(!Indoor);
            if(Group.Blades.IsValid()) Group.Blades->SetVisibility(!Indoor);
        }
        if(Indoor) for(auto& Ref:Pool.Beams) if(Ref.IsValid()) Ref->SetIntensity(0.f);
    }
    if(Indoor) return;
    const float Head=FMath::Clamp(.96f*Frame.Night+.77f*Frame.Rain+.66f*Frame.Snow+.074f*Frame.Clouds,0.f,1.f);
    TArray<FBeam,TInlineAllocator<16>> Bright;
    for(auto& Group:Pool.Groups)
    {
        Swap(Group.Previous,Group.Poses);
        Group.Poses.SetNumUninitialized(Group.Previous.Num(),EAllowShrinking::No);
        Swap(Group.Glass,Group.OldGlass);
        Group.Glass.SetNumUninitialized(Group.OldGlass.Num(),EAllowShrinking::No);
    }
    const double Water=FMath::Clamp(double(Frame.Rain)+.67*Frame.Snow,0.,1.);
    for(auto& C:Pool.Drivers)
    {
        auto& G=Pool.Groups[C.Body];
        const auto& Route=Pool.Lanes[C.Road];
        double Brake;
        const double At=C.Start+Pool.Clock+.091*FMath::Sin(C.Seed*2.*Pi+Pool.Clock*.601);
        const FGuide A=Route.Sample(At,Brake);
        double Support[4];
        for(int32 Wheel=0;Wheel<4;++Wheel)Support[Wheel]=Route.Contact(A.Hub(Wheel));
        const double Rest=(Support[0]+Support[1]+Support[2]+Support[3])*.25;
        const FVector P(A.P.X*100.,-A.P.Y*100.,Rest*100.);
        const double Dist=(Frame.Eye-P).Size();
        const FVector D(A.D.X,-A.D.Y,0.);
        const FRotator Dir=D.Rotation();
        G.Poses[C.Index]=FTransform(Dir,P);
        if(G.Arms)
        {
            RainClock(C,Water,FMath::Min(.15,Dt));
            for(int32 Arm=0;Arm<G.Arms;++Arm)
            {
                double Time=C.GlassTime/C.Active;
                if(Arm==2)
                {
                    const double Start=C.Sweep*C.Period+C.GlassTime;
                    Time=C.GlassTime<0.?-1.:(Start-.34*C.Period)/(1.31*C.Active);
                }
                G.Glass[C.Index*G.Arms+Arm]=GlassPose(ArmProfile[(C.Body?2:0)+Arm],Time,G.Poses[C.Index]);
            }
        }
        const float Radius=C.Body?35.5f:33.2f;
        float* Vals=G.Params.GetData()+C.Index*Floats;
        Vals[0]=C.Colour.R; Vals[1]=C.Colour.G; Vals[2]=C.Colour.B;
        Vals[3]=Head;
        Vals[4]=float(Brake);
        Vals[5]=float(A.Signal)*(FMath::Sin((Frame.Time+C.Seed)*9.14)>.04?1.f:0.f);
        Vals[6]=Frame.Wet; Vals[7]=Frame.Snow;
        // Keep old materials usable. The first spin drives the original
        // single-phase material. There was no consumer for channels 12-14.
        constexpr int32 PhaseChannels[4]={8,12,13,14};
        for(int32 Wheel=0;Wheel<4;++Wheel)
        {
            Vals[PhaseChannels[Wheel]]=float(FMath::Fmod(A.Travel[Wheel]*100./Radius,2.*Pi));
            Vals[17+Wheel]=float((Support[Wheel]-Rest)*100.);
        }
        Vals[9]=float(D.X); Vals[10]=float(D.Y); Vals[11]=Radius;
        Vals[15]=float(C.Seed);
        Vals[16]=float(A.Curvature);
        Vals[21]=1.f-FMath::SmoothStep(5200.f,7550.f,float(Dist));
        if(Head>.12f)
        {
            if(Dist<6300.)
            {
                const float Strength=Head*FMath::SmoothStep(.12f,.30f,Head)*(1.f-FMath::SmoothStep(4200.f,6300.f,float(Dist)));
                Bright.Add(FBeam{FRotator(-8.,Dir.Yaw,0.),P+244.*D+FVector(0.,0.,C.Body?73.:62.),Dist,Strength});
            }
        }
    }
    for(auto& Group:Pool.Groups)
    {
        auto* C=Group.Cars.Get();
        if(!C) continue;
        if(Group.Poses.IsEmpty())continue;
        const bool World=!C->GetComponentTransform().Equals(FTransform::Identity);
        if(C->GetInstanceCount()==0) C->AddInstances(Group.Poses,false,World,false);
        else C->BatchUpdateInstancesTransforms(0,Group.Poses,Resume?Group.Poses:Group.Previous,World,false,false);
        C->SetCustomData(0,Group.Poses.Num()-1,TConstArrayView<float>(Group.Params),false);
        C->MarkRenderInstancesDirty();
        if(auto* Equipment=Group.Equipment.Get())
        {
            if(Equipment->GetInstanceCount()==0)Equipment->AddInstances(Group.Poses,false,World,false);
            else Equipment->BatchUpdateInstancesTransforms(0,Group.Poses,Resume?Group.Poses:Group.Previous,World,false,false);
            Equipment->SetCustomData(0,Group.Poses.Num()-1,TConstArrayView<float>(Group.Params),false);
            Equipment->MarkRenderInstancesDirty();
        }
        if(auto* Glass=Group.Blades.Get())
        {
            if(Glass->GetInstanceCount()==0)Glass->AddInstances(Group.Glass,false,World,false);
            else Glass->BatchUpdateInstancesTransforms(0,Group.Glass,Resume?Group.Glass:Group.OldGlass,World,false,false);
            Glass->MarkRenderInstancesDirty();
        }
    }
    Bright.Sort([](const FBeam& A,const FBeam& B){return A.Distance<B.Distance;});
    for(int32 I=0;I<MaxBeams;++I)
    {
        auto* L=Pool.Beams[I].Get();
        if(!L) continue;
        if(!Bright.IsValidIndex(I))
        {
            L->SetIntensity(0.f);
            continue;
        }
        const auto& Beam=Bright[I];
        L->SetWorldLocationAndRotation(Beam.P,Beam.Rot);
        // Smooth the transfer to the nearest four cars. A spotlight moving
        // between vehicles must have zero intensity at the handover.
        const float Retain=Bright.IsValidIndex(MaxBeams)?
            FMath::SmoothStep(0.f,610.f,float(Bright[MaxBeams].Distance-Beam.Distance)):1.f;
        L->SetIntensity(168.f*Beam.Power*Retain);
    }
}
