#include "Munich/MunichTraffic.h"
#include "Munich/MunichTrafficSpray.h"
#include "Munich/MunichParked.h"

#include "Algo/BinarySearch.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

namespace MunichRoad
{
constexpr int32 MeshCount=6;
constexpr int32 Attributes=5; // linear paint RGB, brake, per-car lamp multiplier
constexpr int32 DriverStride=128; // matches ma_traffic_registration.number
constexpr double Rear=-146.7, Front=144., TwoPi=2.*UE_DOUBLE_PI;
const FLinearColor Lacquer[]={
    {.45f,.48f,.52f},{.031f,.039f,.052f},{.265f,.285f,.31f},{.015f,.025f,.039f},
    {.153f,.19f,.21f},{.021f,.066f,.137f},{.292f,.011f,.014f},{.57f,.554f,.517f},
    {.013f,.048f,.035f},{.063f,.074f,.097f},{.206f,.128f,.072f},{.59f,.614f,.613f}
};
struct FDriver
{
    double Start=0, Threshold=0, Scale=1;
    int32 Shape=0;
    FLinearColor Paint;
    float Lamps=1;
    FTransform Last[3];
    int32 LastGroup=INDEX_NONE;
};
struct FPath
{
    TArray<double> Distances;
    TArray<FDriver> Drivers;
    double Length=0;
    bool bUrban=false, bOutgoing=false;
    int32 Crests=0;

    FVector Sample(const FMunichLane& Guide,double S) const
    {
        const int32 J=FMath::Clamp(int32(Algo::UpperBound(Distances,S)),1,Distances.Num()-1);
        const double Rate=(S-Distances[J-1])/FMath::Max(.001,Distances[J]-Distances[J-1]);
        return FMath::Lerp(Guide.Points[J-1],Guide.Points[J],Rate);
    }
    void Seed(const FMunichLane& Guide,int32 Index)
    {
        Drivers.Reset();Distances.Reset();
        if(Guide.Points.Num()<2 || Guide.Capacity<1)return;
        Distances.Reserve(Guide.Points.Num());
        Distances.Add(0.);
        for(int32 J=1;J<Guide.Points.Num();++J)
        {
            const double Segment=FVector::Dist(Guide.Points[J],Guide.Points[J-1]);
            if(!FMath::IsFinite(Segment) || Segment<.01)return;
            Distances.Add(Distances.Last()+Segment);
        }
        Length=Distances.Last();
        if(Length<5000.)return;
        bOutgoing=Guide.Route==FName(TEXT("Esplanade"));
        bUrban=bOutgoing || Guide.Route==FName(TEXT("Arena"));
        Crests=FMath::Max(1,FMath::RoundToInt32(Length/(bUrban?17800.:33800.)));
        const int32 Count=FMath::Clamp(Guide.Capacity,1,FMath::FloorToInt32(Length/1780.));
        const double Gap=Length/Count;
        FRandomStream Dice(24353+113*Index+Guide.Lane);
        const double Advance=Dice.FRand()*Gap;
        Drivers.Reserve(Count);
        for(int32 I=0;I<Count;++I)
        {
            FDriver& Driver=Drivers.AddDefaulted_GetRef();
            Driver.Start=Advance+Gap*(I+.15*(2.*Dice.FRand()-1.));
            // A low-discrepancy density threshold keeps existing drivers in
            // place when switching periods instead of re-indexing each queue.
            Driver.Threshold=FMath::Frac(.61803398875*I+.23437*Index+.087);
            Driver.Shape=Dice.FRand()<.385f ? 1 : 0;
            Driver.Scale=.889+.118*Dice.FRand();
            Driver.Paint=Lacquer[Dice.RandRange(0,int32(UE_ARRAY_COUNT(Lacquer))-1)];
            Driver.Lamps=.76f+.43f*Dice.FRand();
        }
    }
};

struct FBatch
{
    TArray<FTransform> Current,Previous;
    TArray<float> Data;
    void Reset()
    {
        Current.Reset();Previous.Reset();Data.Reset();
    }
    void Push(FDriver& Driver,const FTransform& Pose,bool Retain,int32 Part)
    {
        Current.Add(Pose);
        Previous.Add(Retain ? Driver.Last[Part] : Pose);
        Driver.Last[Part]=Pose;
    }
    void PushStatic(const FTransform& Pose)
    {
        Current.Add(Pose);
        Previous.Add(Pose);
    }
    void Submit(UInstancedStaticMeshComponent& Component,bool Wheels) const
    {
        const int32 Num=Current.Num();
        const int32 Prev=Component.GetInstanceCount();
        if(!Num)
        {
            if(Prev>0)
            {
                Component.SetHasPerInstancePrevTransforms(false);
                Component.ClearInstances();
                Component.SetHasPerInstancePrevTransforms(true);
            }
            return;
        }
        if(Num<Prev)
        {
            TArray<int32> Removed;
            Removed.Reserve(Prev-Num);
            for(int32 J=Prev-1;J>=Num;--J)Removed.Add(J);
            Component.RemoveInstances(Removed,true);
        }
        if(Num>Prev)
        {
            TArray<FTransform> Newcomers;
            Newcomers.Append(Current.GetData()+Prev,Num-Prev);
            Component.AddInstances(Newcomers,false,false,false);
        }
        if(!Wheels)Component.SetCustomData(0,Num-1,MakeArrayView(Data),false);
        // The old transform follows the driver, not its current LOD buffer slot.
        Component.BatchUpdateInstancesTransforms(0,Current,Previous,false,true,true);
    }
};

struct FLightPair
{
    double Range=0;
    FTransform Pose;
    float Power=0, Brake=0, LampHeight=0;
};
}

struct FMunichDriveCache
{
    TArray<MunichRoad::FPath> Guides;
    MunichRoad::FBatch Groups[MunichRoad::MeshCount];
    TArray<MunichRoad::FLightPair> Lamps;
    MunichRoad::FTyreSpray Spray;
    MunichRoad::FGarageParking Parking;
    double Clock=0, PreviousTime=-1;
    bool bCulled=false;
    bool bIndividualPlates=false;
};

void AMunichTraffic::SetUpTraffic()
{
    using namespace MunichRoad;
    Cache=MakeShared<FMunichDriveCache>();
    // The original six-mesh library still uses five floats. Only new near
    // bodies carry the license card slot. Far bodies and axles are unchanged.
    Cache->bIndividualPlates=Vehicles[0]->GetMaterialIndex(TEXT("MTR_Registry"))!=INDEX_NONE &&
                             Vehicles[1]->GetMaterialIndex(TEXT("MTR_Registry"))!=INDEX_NONE;
    Cache->Guides.SetNum(Roads.Num());
    for(int32 I=0;I<Roads.Num();++I)
        Cache->Guides[I].Seed(Roads[I],I);
    if(Instances.Num()!=MeshCount)
    {
        for(UInstancedStaticMeshComponent* C:Instances)if(IsValid(C))C->DestroyComponent();
        Instances.Reset();
        for(int32 I=0;I<MeshCount;++I)
        {
            auto* C=NewObject<UInstancedStaticMeshComponent>(this,NAME_None,RF_Transient);
            C->SetMobility(EComponentMobility::Movable);
            C->SetupAttachment(GetRootComponent());
            C->SetCanEverAffectNavigation(false);
            C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            C->SetGenerateOverlapEvents(false);
            C->SetVisibleInRayTracing(false);
            C->SetStaticMesh(Vehicles[I]);
            C->SetHasPerInstancePrevTransforms(true);
            const int32 Extra=(I<2 && Cache->bIndividualPlates)?1:0;
            C->SetNumCustomDataFloats((I==2 || I==3)?0:Attributes+Extra);
            C->SetCastShadow(I<4);
            C->RegisterComponent();
            Instances.Add(C);
        }
    }
    for(int32 I=0;I<MeshCount;++I)
    {
        if(Instances[I]->GetStaticMesh()==Vehicles[I])continue;
        Instances[I]->SetStaticMesh(Vehicles[I]);
        if(I<2)Instances[I]->SetNumCustomDataFloats(Attributes+(Cache->bIndividualPlates?1:0));
    }
}

void AMunichTraffic::ApplyFrame(const FMunichFrame& Frame)
{
    TRACE_CPUPROFILER_EVENT_SCOPE(MunichTraffic);
    using namespace MunichRoad;
    SprayingCars=ActivePlumes=ActiveDroplets=0;
    ParkedCars=ParkedNear=0;
    if(Vehicles.Num()!=MeshCount || Roads.IsEmpty() || !GetWorld() ||
       Vehicles.ContainsByPredicate([](const auto& Mesh){return !IsValid(Mesh.Get());}))
    {
        if(IsValid(TyreSpray))TyreSpray->SetVisibility(false);
        return;
    }
    if(!Cache || Cache->Guides.Num()!=Roads.Num() || Instances.Num()!=MeshCount ||
       Instances[0]->GetStaticMesh()!=Vehicles[0] || Instances[1]->GetStaticMesh()!=Vehicles[1])
        SetUpTraffic();
    FMunichDriveCache& State=*Cache;
    // Rebuild the affected lookup if the artist edited a guide in the map.
    if(Frame.bReset)
    {
        for(int32 I=0;I<Roads.Num();++I)
            State.Guides[I].Seed(Roads[I],I);
    }
    const bool Rain=Frame.Weather==EMunichWeather::Rain;
    const bool Snow=Frame.Weather==EMunichWeather::Snow;
    const double Target=Snow?.655:Rain?.784:Frame.Weather==EMunichWeather::Wind?.946:1.;
    const double Dt=Frame.Seconds-State.PreviousTime;
    const bool Seek=Frame.bReset || State.PreviousTime<0. || Dt<0.;
    if(Seek)
    {
        State.Clock=Frame.Seconds*Target;
        SpeedFraction=float(Target);
    }
    else
    {
        // Integrate an exponential approach exactly. A change of weather does
        // not teleport vehicles or depend on the game's frame rate.
        const double Diff=SpeedFraction-Target;
        const double Factor=FMath::Exp(-Dt/1.35);
        State.Clock+=Dt*Target+1.35*Diff*(1.-Factor);
        SpeedFraction=float(Target+Diff*Factor);
    }
    State.PreviousTime=Frame.Seconds;
    const auto& Views=GetWorld()->ViewLocationsRenderedLastFrame;
    const FVector Eye=GetActorTransform().InverseTransformPosition(
        Frame.bHasEye?Frame.Eye:Views.IsEmpty()?GetActorLocation():Views[0]);
    const bool Inside=Frame.bHasEye && Eye.Z<3230. && FMath::Abs(Eye.X)<5700. && FMath::Abs(Eye.Y)<3650.;
    if(!Inside && State.bIndividualPlates && !Garage.IsEmpty() && (Frame.bHasEye || !Views.IsEmpty()))
    {
        TRACE_CPUPROFILER_EVENT_SCOPE(MunichParking);
        State.Parking.Select(Garage,Eye,Frame.bReset);
        ParkedCars=State.Parking.Visible.Num();
        ParkedNear=State.Parking.NearCount;
    }
    const bool RoadsHidden=Inside || Frame.Traffic<=0.f;
    const bool Hidden=RoadsHidden && ParkedCars==0;
    if(Hidden!=State.bCulled)
    {
        for(UInstancedStaticMeshComponent* C:Instances)C->SetVisibility(!Hidden);
        for(USpotLightComponent* C:Headlights)C->SetVisibility(false);
        for(UPointLightComponent* C:TailGlow)C->SetVisibility(false);
        State.bCulled=Hidden;
    }
    ActiveCars=CloseCars=ActiveBeams=BrakingCars=0; MinimumGap=0;
    State.Spray.Begin();
    const bool SprayEnabled=!RoadsHidden && (Rain || Snow) && SprayBudget>0 && IsValid(TyreSprayMaterial);
    if(!SprayEnabled && IsValid(TyreSpray))TyreSpray->SetVisibility(false);
    if(Hidden)return;
    const float Night=FMath::SmoothStep(.065f,.81f,Frame.Darkness);
    const float Lamps=FMath::Max(Night,Snow?.46f:Rain?.58f:0.f);
    for(FBatch& G:State.Groups)G.Reset();
    State.Lamps.Reset();
    double Clearance=1.e9;
    for(int32 K=0;!RoadsHidden && K<Roads.Num();++K)
    {
        const FMunichLane& Guide=Roads[K];
        FPath& Path=State.Guides[K];
        if(Path.Drivers.IsEmpty())continue;
        // Both arrival and departure stay on their signed one-way carriageways.
        const double Demand=Frame.Traffic*(Path.bUrban && Frame.bDeparting!=Path.bOutgoing?.79:1.);
        const double Rate=FMath::Clamp(double(Guide.Cruise),120.,3500.);
        const double Wave=TwoPi*Path.Crests/Path.Length;
        const double Amp=Path.bUrban?.329:.177;
        const double Phase=.436*K;
        double PreviousS=-1.;
        double PreviousHalf=0.;
        for(int32 Index=0;Index<Path.Drivers.Num();++Index)
        {
            FDriver& Driver=Path.Drivers[Index];
            if(Driver.Threshold>=Demand)
            {
                Driver.LastGroup=INDEX_NONE;
                continue;
            }
            // Signed variation of progress is strictly monotone in Start:
            // dS/dStart >= 1-Amp-.075. Thus even dense queues never overtake.
            const double Base=Driver.Start+Rate*State.Clock;
            const double Angle=Base*Wave+Phase;
            const double Detail=2.*Angle+.816*K;
            const double Distance=Base+(Amp*FMath::Sin(Angle)+.0375*FMath::Sin(Detail))/Wave;
            const double S=Distance-Path.Length*FMath::FloorToDouble(Distance/Path.Length);
            const double Decel=Wave*Rate*Rate*(Amp*FMath::Sin(Angle)+.15*FMath::Sin(Detail));
            const float Braking=float(FMath::SmoothStep(57.,122.,Decel));
            const double Half=Driver.Scale*239.5;
            if(PreviousS>=0. && S>PreviousS)Clearance=FMath::Min(Clearance,S-PreviousS-Half-PreviousHalf);
            PreviousS=S;PreviousHalf=Half;
            const FVector Back=Path.Sample(Guide,S+Rear*Driver.Scale);
            const FVector Nose=Path.Sample(Guide,S+Front*Driver.Scale);
            const FVector Position=FMath::Lerp(Back,Nose,-Rear/(Front-Rear))+FVector(0,0,.24);
            const double Range=(Position-Eye).Size();
            const bool Near=Range<DetailRange;
            const int32 Group=Driver.Shape+(Near?0:4);
            const FQuat Heading=(Nose-Back).Rotation().Quaternion();
            const FTransform Pose(Heading,Position,FVector(Driver.Scale));
            const bool Hold=!Seek && Dt<.34 && Driver.LastGroup==Group &&
                FVector::DistSquared(Driver.Last[0].GetTranslation(),Position)<FMath::Square(1500.);
            FBatch& Body=State.Groups[Group];
            Body.Push(Driver,Pose,Hold,0);
            Driver.LastGroup=Group;
            Body.Data.Add(Driver.Paint.R);
            Body.Data.Add(Driver.Paint.G);
            Body.Data.Add(Driver.Paint.B);
            Body.Data.Add(Braking);
            Body.Data.Add(Driver.Lamps);
            // Keep the same driver identity as density, daylight and LOD
            // change. The integer slot stays exact even in a half interpolator.
            if(Near && State.bIndividualPlates)Body.Data.Add(float(K*DriverStride+Index));
            ++ActiveCars;
            if(Braking>.57f)++BrakingCars;
            if(!Near)continue;
            ++CloseCars;
            FBatch& Wheels=State.Groups[2+Driver.Shape];
            const double R=Driver.Shape?35.5:33.2;
            if(SprayEnabled && Range<FTyreSpray::RangeCm)
            {
                // Derivative of the same signed progress used for tyre spin.
                const double Speed=Rate*SpeedFraction*(1.+Amp*FMath::Cos(Angle)+.075*FMath::Cos(Detail));
                State.Spray.Consider(K,Index,S,Path.Length,Speed,R,Driver.Scale,Range,Braking);
            }
            const FQuat Spin(FVector::RightVector,FMath::Fmod(Distance/(R*Driver.Scale),TwoPi));
            for(int32 I=0;I<2;++I)
            {
                const FTransform Axle(Spin,FVector(I?Front:Rear,0,R));
                Wheels.Push(Driver,Axle*Pose,Hold,1+I);
            }
            if(Lamps>.03f && Range<8850.)
                State.Lamps.Add(FLightPair{Range,Pose,Lamps*Driver.Lamps,Braking,Driver.Shape?75.f:61.f});
        }
    }
    if(Clearance<1.e8)MinimumGap=float(Clearance);
    if(ParkedCars>0)State.Parking.Append(Garage,State.Groups,Lacquer,int32(UE_ARRAY_COUNT(Lacquer)),Rear,Front);
    for(int32 I=0;I<MeshCount;++I)State.Groups[I].Submit(*Instances[I],I==2 || I==3);
    if(SprayEnabled)
    {
        TRACE_CPUPROFILER_EVENT_SCOPE(MunichTyreSpray);
        State.Spray.Build(Frame,GetActorTransform(),SprayBudget,Rear,Front,
            [this,&State](int32 Lane,double At){return State.Guides[Lane].Sample(Roads[Lane],At);});
        SprayingCars=State.Spray.Cars;
        ActivePlumes=State.Spray.Clouds;
        ActiveDroplets=State.Spray.Drops;
        if(ActivePlumes+ActiveDroplets>0)
        {
            if(!IsValid(TyreSpray))
            {
                TyreSpray=NewObject<UProceduralMeshComponent>(this,NAME_None,RF_Transient);
                TyreSpray->SetupAttachment(GetRootComponent());
                TyreSpray->SetMobility(EComponentMobility::Movable);
                TyreSpray->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                TyreSpray->SetGenerateOverlapEvents(false);
                TyreSpray->SetCanEverAffectNavigation(false);
                TyreSpray->SetCastShadow(false);
                TyreSpray->SetVisibleInRayTracing(false);
                TyreSpray->SetReceivesDecals(false);
                TyreSpray->SetTranslucentSortPriority(1);
                TyreSpray->SetMaterial(0,TyreSprayMaterial);
                TyreSpray->RegisterComponent();
            }
            if(TyreSpray->GetMaterial(0)!=TyreSprayMaterial.Get())
                TyreSpray->SetMaterial(0,TyreSprayMaterial);
            State.Spray.Upload(*TyreSpray);
        }
        else if(IsValid(TyreSpray))TyreSpray->SetVisibility(false);
    }
    State.Lamps.Sort([](const FLightPair& A,const FLightPair& B){return A.Range<B.Range;});
    ActiveBeams=FMath::Min(State.Lamps.Num(),FMath::Clamp(HeadlightBudget,0,20));
    while(Headlights.Num()<ActiveBeams)
    {
        auto* Beam=NewObject<USpotLightComponent>(this,NAME_None,RF_Transient);
        Beam->SetMobility(EComponentMobility::Movable);
        Beam->SetupAttachment(GetRootComponent());
        Beam->SetIntensityUnits(ELightUnits::Candelas);
        Beam->SetAttenuationRadius(1840.f);
        Beam->SetSourceRadius(32.f);
        Beam->SetInnerConeAngle(11.f);Beam->SetOuterConeAngle(25.f);
        Beam->SetCastShadows(false);Beam->SetLightColor(FLinearColor(.854f,.914f,1.f));
        Beam->RegisterComponent();
        Headlights.Add(Beam);
        auto* RearLight=NewObject<UPointLightComponent>(this,NAME_None,RF_Transient);
        RearLight->SetMobility(EComponentMobility::Movable);
        RearLight->SetupAttachment(GetRootComponent());
        RearLight->SetIntensityUnits(ELightUnits::Candelas);
        RearLight->SetAttenuationRadius(291.f);
        RearLight->SetSourceRadius(26.f);
        RearLight->SetCastShadows(false);RearLight->SetLightColor(FLinearColor(1.f,.012f,.003f));
        RearLight->RegisterComponent();
        TailGlow.Add(RearLight);
    }
    for(int32 I=0;I<Headlights.Num();++I)
    {
        auto* Beam=Headlights[I].Get();
        auto* RearLight=TailGlow[I].Get();
        const bool Active=I<ActiveBeams;
        Beam->SetVisibility(Active);RearLight->SetVisibility(Active);
        if(!Active)continue;
        const FLightPair& Pair=State.Lamps[I];
        const float Gain=Pair.Power*float(1.-FMath::SmoothStep(5350.,8850.,Pair.Range));
        Beam->SetRelativeLocationAndRotation(Pair.Pose.TransformPosition(FVector(237.,0,Pair.LampHeight)),
            Pair.Pose.GetRotation()*FRotator(-7.25,0,0).Quaternion());
        Beam->SetIntensity(80.f*Gain);
        RearLight->SetRelativeLocation(Pair.Pose.TransformPosition(FVector(-252.,0,Pair.LampHeight+4.)));
        RearLight->SetIntensity((.293f+.942f*Pair.Brake)*Gain);
    }
    if(Seek)UE_LOG(LogTemp,Display,TEXT("Munich traffic lanes=%d active=%d detail=%d lamps=%d brake=%d speed=%.3f gap_cm=%.2f"),
        Roads.Num(),ActiveCars,CloseCars,ActiveBeams,BrakingCars,SpeedFraction,MinimumGap);
}
