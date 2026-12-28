#include "Match3D/RioMetro.h"
#include "Match3D/RioMatchday.h"
#include "Algo/BinarySearch.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "ProfilingDebugging/CsvProfiler.h"

namespace RioTrack
{
    constexpr double Cruise=1540., Ramp=16.5, Stop=14., Reverse=8., Buffer=7000.;
    constexpr double DoorTimes[]={-644.,-216.,216.,644.};
    constexpr int32 Counts[]={2,4,96,12,24,5};
    double Ease(double X)
    {
        X=FMath::Clamp(X,0.,1.);
        return X*X*(3.-2.*X);
    }

    // Speed is a smoothstep on the outer ramps. Integrate it analytically:
    // a retained time, including an editor seek, always gives the same axle positions.
    void Journey(double T,double Length,double Dock,double& S,double& Velocity,double& Open,int32& Direction,double& Exchange)
    {
        const double W=Buffer,E=Length-Buffer;
        const double A=(Dock-W)/Cruise+Ramp,B=(E-Dock)/Cruise+Ramp;
        const double Period=2.*(A+B+Stop+Reverse);
        double U=FMath::Fmod(T+A-11.8,Period);
        Direction=1;Velocity=0.;Open=0.;Exchange=0.;
        auto Run=[&](double Start,double End,double Time)
        {
            const double Near=FMath::Min(U,Time-U);
            const double X=FMath::Min(Near/Ramp,1.);
            const double D=Cruise*(Near<Ramp?Ramp*X*X*X*(1.-.5*X):Near-.5*Ramp);
            S=U<Time*.5?Start+D*Direction:End-D*Direction;
            Velocity=Cruise*Direction*Ease(X);
        };
        auto Dwell=[&]()
        {
            S=Dock;
            Exchange+=U/Stop;
            Open=Ease((U-1.2)/1.78)-Ease((U-11.)/1.78);
        };
        if(U<A){Run(W,Dock,A);return;} U-=A;
        if(U<Stop){Dwell();return;} U-=Stop; Exchange=1.;
        if(U<B){Run(Dock,E,B);return;} U-=B;
        if(U<Reverse){S=E;Direction=U<Reverse*.5?1:-1;return;} U-=Reverse;
        Direction=-1;
        if(U<B){Run(E,Dock,B);return;} U-=B;
        if(U<Stop){Dwell();return;} U-=Stop; Exchange=2.;
        if(U<A){Run(Dock,W,A);return;} U-=A;
        S=W;Direction=U<Reverse*.5?-1:1;
    }
}

ARioMetro::ARioMetro()
{
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.TickGroup=TG_PostUpdateWork;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("RailOrigin")));
    for(int32 I=0;I<6;++I)
    {
        auto* C=CreateDefaultSubobject<UInstancedStaticMeshComponent>(*FString::Printf(TEXT("MetroKit%d"),I));
        C->SetupAttachment(RootComponent);
        C->SetMobility(EComponentMobility::Movable);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetGenerateOverlapEvents(false);
        C->SetCanEverAffectNavigation(false);
        C->SetVisibleInRayTracing(false);
        C->bAffectDistanceFieldLighting=false;
        C->SetCullDistances(74000,84000);
        C->SetCastShadow(I!=4);
        Parts.Add(C);
    }
}

bool ARioMetro::Prepare()
{
    if(Parts.Num()!=6 || Equipment.Num()!=6 || Route.Num()<8)return false;
    Chain.Reset(Route.Num());Chain.Add(0.);
    for(int32 I=1;I<Route.Num();++I)
    {
        const double D=FVector::Dist(Route[I-1],Route[I]);
        if(D<.01)return false;
        Chain.Add(Chain.Last()+D);
    }
    if(FMath::Min(Station,Chain.Last()-Station)<RioTrack::Buffer+RioTrack::Cruise*RioTrack::Ramp)return false;
    for(int32 I=0;I<6;++I)
    {
        if(!Equipment[I])return false;
        auto* C=Parts[I].Get();
        C->SetStaticMesh(Equipment[I].Get());
        C->SetNumCustomDataFloats(4);
        Batches[I].Poses.Reserve(RioTrack::Counts[I]);
        Batches[I].Channels.Reserve(RioTrack::Counts[I]*4);
    }
    return true;
}

FVector ARioMetro::At(double S) const
{
    const int32 I=FMath::Clamp(Algo::UpperBound(Chain,S)-1,0,Chain.Num()-2);
    return FMath::Lerp(Route[I],Route[I+1],FMath::Clamp((S-Chain[I])/(Chain[I+1]-Chain[I]),0.,1.));
}

void ARioMetro::Place(double Seconds,float Night,float Wet)
{
    int32 Direction=1;
    const double PrevProgress=Progress, PrevOpening=Opening;
    double Exchange=0.;
    RioTrack::Journey(Seconds,Chain.Last(),Station,Progress,Speed,Opening,Direction,Exchange);
    // Door travel and the metro floor use one exact clock. Passengers
    // exchange sides again on the return leg, including through reversals.
    const bool Return=Exchange>=1.;
    const double StopTime=(Exchange-double(Return))*RioTrack::Stop;
    int32 Crossing=0, OnBoard=0;
    Riders.Reset(24);
    for(auto& B:Batches){B.Poses.Reset();B.Channels.Reset();}
    auto Add=[&](int32 I,const FVector& P,const FQuat& Q,float Front=0.f,double Length=1.)
    {
        auto& B=Batches[I];
        B.Poses.Emplace(Q,P,FVector(Length,1.,1.));
        B.Channels.Append({Night,Wet,Front,float(Opening)});
    };
    const FQuat Flip(FVector::UpVector,UE_DOUBLE_PI);
    FVector Last=FVector::ZeroVector;
    double MinGap=1.e10,MaxGap=0.;
    for(int32 Car=0;Car<6;++Car)
    {
        const double S=Progress+(Car-2.5)*1900.;
        FVector Supports[2];
        for(int32 End=0;End<2;++End)
        {
            const double Bogie=S+(End?625.:-625.);
            const FVector A=At(Bogie-110.),B=At(Bogie+110.);
            const FQuat Aim=(B-A).Rotation().Quaternion();
            Supports[End]=(A+B)*.5;
            Add(3,Supports[End],Aim);
            const FQuat Roll(FVector::RightVector,FMath::Fmod(Bogie/36.,2.*UE_DOUBLE_PI));
            Add(4,A+FVector(0,0,36),Aim*Roll);
            Add(4,B+FVector(0,0,36),Aim*Roll);
        }
        const FVector Pivot=(Supports[0]+Supports[1])*.5;
        const FQuat Q=(Supports[1]-Supports[0]).Rotation().Quaternion();
        const double Mark=Station+(Car-2.5)*1900.;
        const FVector OnPlatform=At(Mark);
        const FQuat DockQ=(At(Mark+110.)-At(Mark-110.)).Rotation().Quaternion();
        for(int32 Door=0;Door<4;++Door)
        {
            const int32 Id=Car*4+Door;
            const bool Alight=((Car+Door)%2==0)!=Return;
            const double Start=(Alight?3.19:7.04)+.129*((Id*13+1)%7);
            const double Duration=2.15+.064*((Id*11+3)%5);
            const double T=FMath::Clamp((StopTime-Start)/Duration,0.,1.);
            // Trapezoid gait velocity with smooth start and stop over the
            // first and last 14% of each trip. Integrate instead of lerping frames.
            constexpr double Acc=.14;
            const double E=FMath::Min(T,1.-T);
            const double R=FMath::Min(1.,E/Acc);
            const double Distance01=(E<Acc?Acc*R*R*R*(1.-.5*R):E-.5*Acc)/(1.-Acc);
            const double Walk=T<.5?Distance01:1.-Distance01;
            const double Out=Alight?Walk:1.-Walk;
            const double Along=RioTrack::DoorTimes[Door];
            const FVector Inside=Pivot+Q.RotateVector(FVector(Along,68.,91.15));
            const FVector StopFoot=OnPlatform+DockQ.RotateVector(FVector(Along,280.,91.15));
            const double Turn=RioTrack::Ease((StopTime-Start-Duration-.13)/.72);
            const double Angle=UE_DOUBLE_PI*(Alight?Turn:1.-Turn);
            const FVector Facing=(Out>.5?DockQ:Q).RotateVector(FVector(FMath::Sin(Angle),FMath::Cos(Angle),0.));
            Riders.Add({FMath::Lerp(Inside,StopFoot,Out),Facing,float(Walk*212.),float(RioTrack::Ease(R))});
            if(Out<.5) ++OnBoard;
            if(T>0. && T<1.) ++Crossing;
        }
        if(Car==0 || Car==5)Add(0,Pivot,Car==0?Q*Flip:Q,(Car==5)==(Direction>0)?1.f:-1.f);
        else Add(1,Pivot,Q);
        const FVector Nose=Q.RotateVector(FVector(926.,0.,0.));
        if(Car>0)
        {
            const FVector Back=Pivot-Nose;
            const FVector Delta=Back-Last;
            const double Size=Delta.Size();
            Add(5,(Back+Last)*.5,Delta.Rotation().Quaternion(),0.f,(Size+12.)/45.9);
            MinGap=FMath::Min(MinGap,Size); MaxGap=FMath::Max(MaxGap,Size);
        }
        Last=Pivot+Nose;
        for(double X:RioTrack::DoorTimes) for(int Side:{-1,1}) for(int Leaf:{-1,1})
        {
            // UE Y is the reversed Blender Y. Only the right platform has a landing.
            const double Offset=36.3+(Side==1?Opening*70.1:0.);
            Add(2,Pivot+Q.RotateVector(FVector(X+Leaf*Offset,Side*154.9,0.)),Q);
        }
    }
    if(bTrace)UE_LOG(LogTemp,Display,TEXT("RIO RIDERS sec=%.4f onboard=%d exchange=%d doors=%.5f speed=%.2f"),
        Seconds,OnBoard,Crossing,Opening,Speed);
    if(bTrace)UE_LOG(LogTemp,Display,TEXT("RIO METRO sec=%.4f station_cm=%.3f speed=%.2f doors=%.5f dir=%d joint_cm=%.3f/%.3f"),
        Seconds,Progress-Station,Speed,Opening,Direction,MinGap,MaxGap);
    // When stopped only the walkers move. Avoid dirtying all 143 instances.
    if(PrevProgress==Progress && PrevOpening==Opening && UploadedNight==Night &&
       UploadedWet==Wet && UploadedDirection==Direction && Parts[0]->GetInstanceCount()==2)return;
    UploadedNight=Night; UploadedWet=Wet; UploadedDirection=Direction;
    for(int32 I=0;I<6;++I)
    {
        auto* C=Parts[I].Get();
        const auto& B=Batches[I];
        if(C->GetInstanceCount()!=B.Poses.Num())
        {
            C->ClearInstances();C->AddInstances(B.Poses,false,false,false);
        }
        else C->BatchUpdateInstancesTransforms(0,B.Poses,false,false,false);
        C->SetCustomData(0,B.Poses.Num()-1,B.Channels,true);
    }
}

bool ARioMetro::GetSaloonPose(FTransform& OutPose) const
{
    return Parts.IsValidIndex(1) && Parts[1] && Parts[1]->GetInstanceTransform(1,OutPose,true);
}

void ARioMetro::PreviewMetro(float Seconds,float Night,float Wet)
{
    if(Prepare())Place(FMath::Max(0.f,Seconds),Night,Wet);
    else UE_LOG(LogTemp,Error,TEXT("RIO METRO invalid route or equipment"));
}

void ARioMetro::BeginPlay()
{
    Super::BeginPlay();
    if(GetNetMode()==NM_DedicatedServer){SetActorTickEnabled(false);return;}
    if(!Prepare())
    {
        UE_LOG(LogTemp,Error,TEXT("RIO METRO missing route or equipment"));
        SetActorTickEnabled(false);
        return;
    }
    for(TActorIterator<ARioMatchday> I(GetWorld());I;++I)
        if(I->GetLevel()==GetLevel()){Environment=*I;break;}
    bTrace=FParse::Param(FCommandLine::Get(),TEXT("RioTrainAudit"));
    Place(0.,0.,0.);
    UE_LOG(LogTemp,Display,TEXT("RIO METRO ready=1 cars=6 doors=96 axles=24 length_cm=%.2f"),Chain.Last());
}

void ARioMetro::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    CSV_SCOPED_TIMING_STAT_EXCLUSIVE(RioMetro);
    Elapsed+=FMath::Clamp(DeltaSeconds,0.f,.45f);
    if(!bTrace && Elapsed-LastUpload<.19)
    {
        const auto* PC=GetWorld()->GetFirstPlayerController();
        if(PC && PC->PlayerCameraManager)
        {
            const FVector Eye=GetActorTransform().InverseTransformPosition(PC->PlayerCameraManager->GetCameraLocation());
            if(Eye.Z<2900. && Eye.SizeSquared2D()<6800.*6800.)return;
        }
    }
    LastUpload=Elapsed;
    float Lamps=0.f,Water=0.f;
    if(Environment.IsValid())
    {
        const auto& State=Environment->GetLightingState().Values;
        Lamps=State.FindRef(TEXT("Night"));Water=State.FindRef(TEXT("Wet"));
    }
    Place(Elapsed,Lamps,Water);
}
