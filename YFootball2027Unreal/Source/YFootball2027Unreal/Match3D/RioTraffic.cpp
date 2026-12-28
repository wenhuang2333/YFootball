#include "Match3D/RioTraffic.h"
#include "Algo/BinarySearch.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace RioDrive
{
    static double Wrap(double D,double Length)
    {
        return D-Length*FMath::FloorToDouble(D/Length);
    }

    // Both approaches to the same crosswalk stop together. Adjacent crossings
    // have distinct offsets, keeping the groups of cars from pulsing in sync.
    static int32 Phase(double Seconds,int32 Crossing)
    {
        const double Clock=Wrap(Seconds+8.65*Crossing+11.,34.7);
        return Clock<20.7?0:Clock<23.7?1:2;
    }

    constexpr int32 Beams=2;
    constexpr double BodyLength=477.;
    constexpr double Setback=462.+19.+238.;
}

void ARioTraffic::FLane::Build(const TArray<FVector>& Line,const TArray<FVector>& Walks,bool bReverse)
{
    const int32 N=Line.Num();
    Points.Reset(N+1);Chain.Reset(N+1);CurveSpeed.SetNum(N+1);
    Length=0.;
    for(int32 I=0;I<=N;++I)
    {
        Points.Add(Line[(bReverse?N-I:I)%N]);
        if(I) Length+=FVector::Dist(Points[I],Points[I-1]);
        Chain.Add(Length);
    }
    // Limit cornering acceleration and allow enough distance to brake on
    // approach. Carry the backwards pass across the closed spline seam.
    for(int32 I=0;I<N;++I)
    {
        const FVector A=Points[I]-Points[(I+N-1)%N];
        const FVector B=Points[I+1]-Points[I];
        const double Bend=(A.GetSafeNormal()-B.GetSafeNormal()).Size();
        const double Radius=.5*(A.Size()+B.Size())/FMath::Max(.0001,Bend);
        CurveSpeed[I]=FMath::Clamp(FMath::Sqrt(219.*Radius),335.,1150.);
    }
    for(int32 J=N*2-1;J>=0;--J)
    {
        const int32 I=J%N;
        const double Next=CurveSpeed[(I+1)%N];
        CurveSpeed[I]=FMath::Min(CurveSpeed[I],FMath::Sqrt(Next*Next+295.*(Chain[I+1]-Chain[I])));
    }
    CurveSpeed[N]=CurveSpeed[0];
    Stops.Reset();
    for(const FVector& Crossing:Walks)
    {
        double Best=MAX_dbl,AtLine=0.;
        for(int32 I=0;I<N;++I)
        {
            const FVector Foot=FMath::ClosestPointOnSegment(Crossing,Points[I],Points[I+1]);
            const double Gap=FVector::DistSquared(Foot,Crossing);
            if(Gap<Best)
            {
                Best=Gap;
                AtLine=Chain[I]+FVector::Dist(Foot,Points[I]);
            }
        }
        Stops.Add(RioDrive::Wrap(AtLine-RioDrive::Setback,Length));
    }
}

int32 ARioTraffic::FLane::Segment(double S) const
{
    return FMath::Clamp(Algo::UpperBound(Chain,S)-1,0,Points.Num()-2);
}

FVector ARioTraffic::FLane::At(double S) const
{
    S=RioDrive::Wrap(S,Length);
    const int32 I=Segment(S);
    return FMath::Lerp(Points[I],Points[I+1],(S-Chain[I])/(Chain[I+1]-Chain[I]));
}

double ARioTraffic::FLane::Limit(double S) const
{
    const int32 I=Segment(S);
    return FMath::Lerp(CurveSpeed[I],CurveSpeed[I+1],(S-Chain[I])/(Chain[I+1]-Chain[I]));
}

ARioTraffic::ARioTraffic()
{
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.TickGroup=TG_PostUpdateWork;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("RioCirculation")));
}

bool ARioTraffic::Prepare()
{
    if(bPrepared) return true;
    int32 Slots=0;
    for(UStaticMesh* Mesh:Fleet)
    {
        if(!Mesh) return false;
        Slots+=Mesh->GetStaticMaterials().Num();
    }
    if(Fleet.Num()!=5 || Slots!=Finishes.Num() || OuterLane.Num()<3 || InnerLane.Num()!=OuterLane.Num()
        || Crossings.IsEmpty() || SignalOrigins.Num()!=Crossings.Num()*2 || SignalTangents.Num()!=SignalOrigins.Num())
        return false;
    for(const auto* Lane : {&OuterLane,&InnerLane})
    {
        for(int32 I=0;I<Lane->Num();++I)
            if(FVector::DistSquared((*Lane)[I],(*Lane)[(I+1)%Lane->Num()])<1.) return false;
    }
    Lanes[0].Build(OuterLane,Crossings,false);
    Lanes[1].Build(InnerLane,Crossings,true);
    if(FMath::Min(Lanes[0].Length,Lanes[1].Length)<100000.) return false;
    int32 FinishIndex=0;
    for(int32 I=0;I<Fleet.Num();++I)
    {
        auto* Batch=NewObject<UInstancedStaticMeshComponent>(this,NAME_None,RF_Transient|RF_DuplicateTransient);
        Batch->SetupAttachment(GetRootComponent());
        Batch->SetMobility(EComponentMobility::Movable);
        Batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Batch->SetCanEverAffectNavigation(false);
        Batch->SetGenerateOverlapEvents(false);
        Batch->SetVisibleInRayTracing(false);
        Batch->SetCastShadow(I<4);
        Batch->SetStaticMesh(Fleet[I]);
        Batch->SetNumCustomDataFloats(I<2?3:I==4?2:0);
        if(I<4) Batch->SetHasPerInstancePrevTransforms(true);
        for(int32 J=0;J<Batch->GetNumMaterials();++J)
        {
            auto* Base=Finishes[FinishIndex++].Get();
            if(I<2)
            {
                auto* Coat=UMaterialInstanceDynamic::Create(Base,this);
                Batch->SetMaterial(J,Coat);
                Coats.Add(Coat);
            }
            else Batch->SetMaterial(J,Base);
        }
        Batch->RegisterComponent();
        Groups.Add(Batch);
    }
    // A single small batch for all six three-aspect lights. The cylinders
    // point back at approaching vehicles; their backs sit inside the hood.
    for(int32 J=0;J<SignalOrigins.Num();++J)
    {
        const FVector Facing=-SignalTangents[J].GetSafeNormal();
        for(int32 Row=0;Row<3;++Row)
        {
            const FQuat Q=FQuat::FindBetweenNormals(FVector::UpVector,Facing);
            const FVector P=SignalOrigins[J]+Facing*1.39+FVector(0,0,Row*32.5);
            const int32 Id=Groups[4]->AddInstance(FTransform(Q,P,FVector(.222,.222,.029)));
            Groups[4]->SetCustomDataValue(Id,0,float(Row));
        }
    }
    for(int32 J=0;J<RioDrive::Beams*3+Crossings.Num();++J)
    {
        auto* Light=NewObject<USpotLightComponent>(this,NAME_None,RF_Transient|RF_DuplicateTransient);
        Light->SetupAttachment(GetRootComponent());
        const bool Fixed=J>=RioDrive::Beams*3;
        const bool Rear=!Fixed && J%3==2;
        Light->SetMobility(EComponentMobility::Movable);
        Light->SetIntensityUnits(ELightUnits::Candelas);
        Light->SetLightColor(Fixed?FLinearColor(1.f,.64f,.33f):Rear?FLinearColor(1.f,.015f,.004f):FLinearColor(.8f,.916f,1.f),false);
        Light->SetIntensity(0.f);
        Light->SetCastShadows(false);
        Light->SetSourceRadius(Fixed?12.f:7.f);
        Light->SetAttenuationRadius(Fixed?1350.f:Rear?374.f:1730.f);
        Light->SetInnerConeAngle(Fixed?32.f:Rear?26.f:8.f);
        Light->SetOuterConeAngle(Fixed?53.f:Rear?47.f:18.f);
        if(Fixed)
        {
            const int32 K=(J-RioDrive::Beams*3)*2;
            const FVector P=SignalOrigins[K]+FVector(0,0,137.);
            Light->SetRelativeLocationAndRotation(P,(Crossings[K/2]-P).Rotation());
        }
        Light->RegisterComponent();
        LightPool.Add(Light);
    }
    bPrepared=true;
    UE_LOG(LogTemp,Display,TEXT("RIO TRAFFIC lanes_cm=%.0f,%.0f ISM=%d signals=%d"),Lanes[0].Length,Lanes[1].Length,Groups.Num(),SignalOrigins.Num());
    return true;
}

void ARioTraffic::SetConditions(float Night,float Wet,float Wind,float Hour)
{
    Darkness=FMath::Clamp(Night,0.f,1.f);
    Water=FMath::Clamp(Wet,0.f,1.f);
    Gusts=FMath::Clamp(Wind,0.f,1.f);
    LocalHour=FMath::Clamp(Hour,0.f,24.f);
    const float Twilight=1.f-FMath::SmoothStep(6.25f,7.15f,LocalHour)
                        +FMath::SmoothStep(17.08f,18.33f,LocalHour);
    Lamps=bAdaptiveLamps?FMath::Clamp(FMath::Max(Darkness*1.12f,.78f*Twilight)+.51f*Water,0.f,1.f):
                         FMath::Clamp(Darkness*1.21f+.56f*Water,0.f,1.f);
    if(!bPrepared) return;
    for(UMaterialInstanceDynamic* Coat:Coats)
    {
        Coat->SetScalarParameterValue(TEXT("Lamps"),Lamps);
        Coat->SetScalarParameterValue(TEXT("Rain"),Water);
    }
    for(int32 I=RioDrive::Beams*3;I<LightPool.Num();++I)
        LightPool[I]->SetIntensity(92.f*Darkness+13.f*Water);
}

void ARioTraffic::ResetTraffic(double Seconds)
{
    FRandomStream Seed(2789541);
    Phases.Init(-1,Crossings.Num());
    for(int32 I=0;I<4;++I)
    {
        // ClearInstances alone leaves the previous-transform buffer intact.
        Groups[I]->SetHasPerInstancePrevTransforms(false);
        Groups[I]->ClearInstances();
        Groups[I]->SetHasPerInstancePrevTransforms(true);
        Poses[I].Reset();Previous[I].Reset();
    }
    for(int32 K=0;K<2;++K)
    {
        const int32 N=K==0?58:54;
        const double Pitch=Lanes[K].Length/N;
        Cars[K].Reset(N);
        for(int32 J=0;J<N;++J)
        {
            FVehicle& Car=Cars[K].AddDefaulted_GetRef();
            Car.S=Pitch*(J+Seed.FRandRange(.19f,.77f));
            Car.Cruise=Seed.FRandRange(850.f,1110.f);
            Car.Headway=Seed.FRandRange(1.06f,1.43f);
            Car.Speed=FMath::Min(785.,Lanes[K].Limit(Car.S));
            Car.Model=Seed.FRand()<.37f?1:0;
            Car.Spin=Seed.FRandRange(-UE_PI,UE_PI);
            auto* Body=Groups[Car.Model].Get();
            Car.Index=Body->AddInstance(FTransform::Identity);
            Body->SetCustomDataValue(Car.Index,0,Seed.FRand());
            Body->SetCustomDataValue(Car.Index,2,Seed.FRand());
            Poses[Car.Model].Add(FTransform::Identity);
            for(int32 Axle=0;Axle<2;++Axle)
            {
                Groups[2+Car.Model]->AddInstance(FTransform::Identity);
                Poses[2+Car.Model].Add(FTransform::Identity);
            }
        }
    }
    // Enter with settled headways rather than starting every vehicle from rest.
    Elapsed=-28.;Pending=0.;NextReport=0.;
    Simulate(28.);
    Simulate(Seconds);
    SetConditions(Darkness,Water,Gusts,LocalHour);
    DrawTraffic(true);
    FrameStats();
}

void ARioTraffic::Simulate(double Seconds)
{
    // Longitudinal car-following in cm. Read all leaders before advancing any
    // vehicle. The cyclic list stays sorted by construction (no teleport wrap).
    const bool Rush=(LocalHour>=7.f && LocalHour<9.6f) || (LocalHour>=16.5f && LocalHour<19.25f);
    const double Flow=(Rush?.88:1.)*(1.-.185*Water-.045*Gusts-.04*Darkness);
    for(double Left=Seconds;Left>1.e-9;)
    {
        const double Dt=FMath::Min(Left,1./25.);
        Left-=Dt;
        for(int32 K=0;K<2;++K)
        {
            auto& Queue=Cars[K];
            const auto& Lane=Lanes[K];
            for(int32 I=0;I<Queue.Num();++I)
            {
                FVehicle& V=Queue[I];
                const FVehicle& Lead=Queue[(I+1)%Queue.Num()];
                double Gap=RioDrive::Wrap(Lead.S-V.S,Lane.Length)-RioDrive::BodyLength;
                double SpeedAhead=Lead.Speed;
                for(int32 J=0;J<Lane.Stops.Num();++J)
                {
                    const double Distance=RioDrive::Wrap(Lane.Stops[J]-V.S,Lane.Length);
                    if(Distance>=Gap) continue;
                    const int32 Phase=RioDrive::Phase(Elapsed,J);
                    const bool StopOnAmber=Phase==1 && Distance>V.Speed*.45+V.Speed*V.Speed/(660.-104.*Water);
                    if(Phase==2 || StopOnAmber) { Gap=Distance;SpeedAhead=0.; }
                }
                const double Free=Flow*FMath::Min(V.Cruise,Lane.Limit(V.S));
                const double Ratio=V.Speed/Free;
                const double Wanted=126.+FMath::Max(0.,V.Speed*(V.Headway+.42*Water)
                    +V.Speed*(V.Speed-SpeedAhead)/(2.*FMath::Sqrt(165.*(235.-41.*Water))));
                const double Pressure=Wanted/FMath::Max(1.,Gap);
                V.Accel=FMath::Max(-465.,165.*(1.-Ratio*Ratio*Ratio*Ratio-Pressure*Pressure));
                V.Step=FMath::Clamp(V.Speed*Dt+.5*V.Accel*Dt*Dt,0.,FMath::Max(0.,Gap-57.));
            }
            for(FVehicle& V:Queue)
            {
                V.S=RioDrive::Wrap(V.S+V.Step,Lane.Length);
                V.Speed=FMath::Clamp(V.Speed+V.Accel*Dt,0.,V.Step*2./Dt);
                // Small release lag keeps the stop lamps steady in creeping traffic.
                if(bAdaptiveLamps)
                {
                    const float Demand=V.Speed<31. ? 1.f : FMath::SmoothStep(34.f,98.f,float(-V.Accel));
                    V.Pedal+=(Demand-V.Pedal)*float(1.-FMath::Exp(-Dt*(Demand>V.Pedal?29.:8.)));
                }
                V.Spin=FMath::Fmod(V.Spin+V.Step/(V.Model?35.5:33.2),2.*UE_DOUBLE_PI);
            }
        }
        Elapsed+=Dt;
    }
}

FVector ARioTraffic::Viewpoint() const
{
    if(GetWorld() && GetWorld()->IsGameWorld())
    {
        if(auto* PC=GetWorld()->GetFirstPlayerController())
        {
            FVector P;FRotator R;
            PC->GetPlayerViewPoint(P,R);
            return GetActorTransform().InverseTransformPosition(P);
        }
    }
    if(bPreviewEye) return GetActorTransform().InverseTransformPosition(EditorEye);
    return FVector::ZeroVector;
}

void ARioTraffic::Illuminate(const FVector& Eye)
{
    // Two nearest pairs of dipped beams plus a short wet-road brake bounce.
    // Lens emissives remain on for the entire procession, including aerial views.
    const FVehicle* Nearby[RioDrive::Beams]={nullptr,nullptr};
    double Range[RioDrive::Beams]={6600.*6600.,6600.*6600.};
    double Third=Range[1];
    if(Lamps>.01f)
        for(const auto& Queue:Cars) for(const FVehicle& V:Queue)
        {
            const auto& T=Poses[V.Model][V.Index];
            const double D=FVector::DistSquared(T.GetLocation(),Eye);
            if(D<Range[0])
            {
                Third=Range[1];
                Nearby[1]=Nearby[0];Range[1]=Range[0];
                Nearby[0]=&V;Range[0]=D;
            }
            else if(D<Range[1]) { Third=Range[1]; Nearby[1]=&V;Range[1]=D; }
            else if(D<Third)Third=D;
        }
    for(int32 I=0;I<RioDrive::Beams;++I)
        for(int32 J=0;J<3;++J)
        {
            const FVehicle* V=Nearby[I];
            auto* Light=LightPool[I*3+J].Get();
            if(!V) { Light->SetIntensity(0.f);continue; }
            const FTransform& T=Poses[V->Model][V->Index];
            const bool Rear=J==2;
            const float DistanceCm=float(FMath::Sqrt(Range[I]));
            const float Fade=(1.f-FMath::SmoothStep(3600.f,6600.f,DistanceCm))*
                             (bAdaptiveLamps?FMath::SmoothStep(0.f,285.f,float(FMath::Sqrt(Third))-DistanceCm):1.f);
            const FVector Mount=Rear?FVector(-246.,0.,69.):FVector(237.,J?57.:-57.,V->Model?74.:62.);
            const FQuat Aim=T.GetRotation()*FRotator(Rear?-27.:-7.5,Rear?180.:J?3.1:-3.1,0).Quaternion();
            Light->SetRelativeLocationAndRotation(T.TransformPosition(Mount),Aim);
            const float BackPower=(bAdaptiveLamps?2.f+19.f*V->Brake:18.f*V->Brake)*(.32f+.68f*Water);
            Light->SetIntensity(Fade*Lamps*(Rear?BackPower:bAdaptiveLamps?104.f-9.f*Water:102.f));
        }
}

void ARioTraffic::DrawTraffic(bool bJump)
{
    for(int32 J=0;J<Phases.Num();++J)
    {
        const int32 Aspect=RioDrive::Phase(Elapsed,J);
        if(Aspect==Phases[J]) continue;
        Phases[J]=Aspect;
        for(int32 R=0;R<6;++R)
            Groups[4]->SetCustomDataValue(J*6+R,1,R%3==Aspect?1.f:.006f,R==5);
    }
    for(int32 K=0;K<2;++K)
    {
        const FLane& Lane=Lanes[K];
        for(FVehicle& V:Cars[K])
        {
            // A chord through the axle locations keeps the body and wheels
            // tangent even in the tight service-road bends.
            const FVector Rear=Lane.At(V.S-146.7),Front=Lane.At(V.S+144.);
            const FQuat Heading=(Front-Rear).Rotation().Quaternion();
            const FVector Centre=FMath::Lerp(Rear,Front,146.7/290.7);
            Poses[V.Model][V.Index]=FTransform(Heading,Centre);
            const double Radius=V.Model?35.5:33.2;
            const FQuat Roll=Heading*FQuat(FVector::RightVector,V.Spin);
            for(int32 I=0;I<2;++I)
            {
                const FVector Axle=Centre+Heading.RotateVector(FVector(I?144.:-146.7,0,Radius));
                Poses[V.Model+2][V.Index*2+I]=FTransform(Roll,Axle);
            }
            const float Brake=bAdaptiveLamps?FMath::RoundToFloat(V.Pedal*31.f)/31.f:
                              (V.Speed<33. || V.Accel< -63.?1.f:0.f);
            if(Brake!=V.Brake)
            {
                V.Brake=Brake;
                Groups[V.Model]->SetCustomDataValue(V.Index,1,Brake);
            }
        }
    }
    for(int32 I=0;I<4;++I)
    {
        if(bJump || Previous[I].Num()!=Poses[I].Num()) Previous[I]=Poses[I];
        Groups[I]->BatchUpdateInstancesTransforms(0,Poses[I],Previous[I],false,true,bJump);
        Previous[I]=Poses[I];
    }
    Illuminate(Viewpoint());
}

void ARioTraffic::FrameStats() const
{
    int32 Stopped=0;
    double MinGap=MAX_dbl;
    double WestMargin=MAX_dbl;
    for(int32 K=0;K<2;++K)
    {
        const auto& Queue=Cars[K];
        for(int32 I=0;I<Queue.Num();++I)
        {
            const FVehicle& V=Queue[I];
            if(V.Speed<40.) ++Stopped;
            const double D=RioDrive::Wrap(Queue[(I+1)%Queue.Num()].S-V.S,Lanes[K].Length);
            MinGap=FMath::Min(MinGap,D-RioDrive::BodyLength);
            // Measure each bumper against the swept pedestrian corridor on both approaches.
            // The outer footpath runs 161 cm off centre, with another 36 cm for shoulders.
            const double S=RioDrive::Wrap(V.S-Lanes[K].Stops[0]-RioDrive::Setback,Lanes[K].Length);
            WestMargin=FMath::Min(WestMargin,FMath::Min(S,Lanes[K].Length-S)-RioDrive::BodyLength*.5-197.);
        }
    }
    const auto& Sample=Cars[0][0];
    UE_LOG(LogTemp,Display,TEXT("RIO TRAFFIC t=%.3f cars=%d axles=%d west=%d stopped=%d gap_cm=%.2f sample_cm=%.2f wheel_rad=%.4f wet=%.2f night=%.2f hour=%.2f in_bowl=%d clear_cm=%.2f"),
        Elapsed,Cars[0].Num()+Cars[1].Num(),Groups[2]->GetInstanceCount()+Groups[3]->GetInstanceCount(),
        RioDrive::Phase(Elapsed,0),Stopped,MinGap,Sample.S,Sample.Spin,Water,Darkness,LocalHour,int32(bInside),WestMargin);
}

void ARioTraffic::BeginPlay()
{
    Super::BeginPlay();
    if(GetNetMode()==NM_DedicatedServer) { SetActorTickEnabled(false);return; }
    bTrace=FParse::Param(FCommandLine::Get(),TEXT("RioTrafficReport"));
    bTraceCrossing=FParse::Param(FCommandLine::Get(),TEXT("RioCrosswalkAudit"));
    if(!Prepare())
    {
        UE_LOG(LogTemp,Error,TEXT("RIO TRAFFIC missing or inconsistent scene bindings"));
        SetActorTickEnabled(false);
        return;
    }
    ResetTraffic(0.);
}

void ARioTraffic::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if(!bPrepared || DeltaSeconds<=0.f) return;
    const FVector Eye=Viewpoint();
    const bool Hidden=Eye.Z<2900. && Eye.SizeSquared2D()<7600.*7600.;
    const bool Change=Hidden!=bInside;
    if(Change)
    {
        bInside=Hidden;
        for(UInstancedStaticMeshComponent* Batch:Groups) Batch->SetVisibility(!Hidden);
        for(USpotLightComponent* Light:LightPool) Light->SetVisibility(!Hidden);
    }
    Pending+=FMath::Min(DeltaSeconds,.45f);
    if(Hidden && Pending<.19) return;
    Simulate(Pending);Pending=0.;
    if(!Hidden) DrawTraffic(Change);
    if(bTraceCrossing || (bTrace && Elapsed>=NextReport)) { FrameStats();NextReport=Elapsed+1.; }
}

void ARioTraffic::PreviewEye(FVector WorldPosition)
{
    EditorEye=WorldPosition;bPreviewEye=true;
    if(bPrepared && !GetWorld()->IsGameWorld() && !Cars[0].IsEmpty()) Illuminate(Viewpoint());
}

void ARioTraffic::Preview(float Seconds,float Night,float Wet,float Wind,float Hour)
{
    if(!GetWorld() || GetWorld()->IsGameWorld() || !Prepare()) return;
    SetConditions(Night,Wet,Wind,Hour);
    ResetTraffic(FMath::Clamp(double(Seconds),0.,300.));
}
