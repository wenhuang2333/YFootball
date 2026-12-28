#include "WembleyLife.h"
#include "WembleyFrame.h"
#include "WembleyClimate.h"
#include "WembleySward.h"
#include "WembleyTraining.h"
#include "WembleyPyro.h"
#include "WembleyTraffic.h"
#include "WembleyRail.h"
#include "WembleyReview.h"
#include "WembleyWalkers.h"
#include "WembleyBowl.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Components/SceneComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/GameModeBase.h"
#include "InputCoreTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

struct FWembleyWorld
{
    FWembleyFrame Frame;
    FWembleyClimate Climate;
    FWembleySward Sward;
    FWembleyTraining Training;
    FWembleyPyro Pyro;
    FWembleyTraffic Traffic;
    FWembleyRail Rail;
    FWembleyWalkers Walkers;
    FWembleyBowl Bowl;
    FWembleyReview Review;
    int32 View=-1, Cue=0;
    double LastShow=-100.;
    float Envelope=0;
#if !UE_BUILD_SHIPPING
    int32 StartView=0, StartCue=0;
    bool bTestView=false;
#endif
};

AWembleyLife::AWembleyLife()
{
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.TickGroup=TG_PostPhysics;
    RootComponent=CreateDefaultSubobject<USceneComponent>(TEXT("WembleyOrigin"));
    RootComponent->SetMobility(EComponentMobility::Movable);
}

UStaticMesh* AWembleyLife::Mesh(const FString& Name) const
{
    const auto* Value=LibraryMeshes.Find(Name);
    if(!Value || !Value->Get())
    {
        UE_LOG(LogTemp,Error,TEXT("WEM LIVE missing mesh %s"),*Name);
        return nullptr;
    }
    return Value->Get();
}

UMaterialInterface* AWembleyLife::Material(const FString& Name) const
{
    const auto* Value=LibrarySurfaces.Find(Name);
    if(!Value || !Value->Get())
    {
        UE_LOG(LogTemp,Error,TEXT("WEM LIVE missing material %s"),*Name);
        return nullptr;
    }
    return Value->Get();
}

void AWembleyLife::BeginPlay()
{
    Super::BeginPlay();
    if(GetNetMode()==NM_DedicatedServer){SetActorTickEnabled(false);return;}
    Live=MakeShared<FWembleyWorld>();
    auto& F=Live->Frame;
    F.bPark=bPark;
    if(auto* P=GetWorld()->GetFirstPlayerController())
    {
        FRotator R;
        P->GetPlayerViewPoint(F.Eye,R);
    }
#if !UE_BUILD_SHIPPING
    int32 Slot=0;
    if(FParse::Value(FCommandLine::Get(),TEXT("WemPeriod="),Slot)) Period=EWembleyPeriod(FMath::Clamp(Slot,0,4));
    if(FParse::Value(FCommandLine::Get(),TEXT("WemWeather="),Slot)) Weather=EWembleySky(FMath::Clamp(Slot,0,4));
    if(FParse::Param(FCommandLine::Get(),TEXT("WemQuiet"))) bStreetLife=bSupporters=false;
    if(FParse::Param(FCommandLine::Get(),TEXT("WemEmpty"))) bSupporters=false;
    Live->Review.Init(*this);
    if(!Live->Review.bRunning && GetWorld()->GetAuthGameMode() &&
        GetWorld()->GetAuthGameMode()->GetClass()==AGameModeBase::StaticClass())
    {
        FParse::Value(FCommandLine::Get(),TEXT("WemView="),Live->StartView);
        FParse::Value(FCommandLine::Get(),TEXT("WemCue="),Live->StartCue);
        Live->bTestView=FParse::Param(FCommandLine::Get(),TEXT("WemFlightTest"));
    }
#endif
    F.Period=int32(Period); F.Weather=int32(Weather);
    Live->Climate.Init(*this,F);
#if !UE_BUILD_SHIPPING
    if(FParse::Param(FCommandLine::Get(),TEXT("WemFlat"))) bDetailedTurf=false;
#endif
    if(bDetailedTurf) Live->Sward.Init(*this,F);
    if(bPark && bTraining) Live->Training.Init(*this,F);
    if(bStreetLife)
    {
        Live->Traffic.Init(*this,F);
        if(!bPark)Live->Rail.Init(*this,F);
        Live->Walkers.Init(*this,F);
    }
    if(!bPark)
    {
        if(bSupporters) Live->Bowl.Init(*this,F);
        Live->Pyro.Init(*this,F);
    }
    UE_LOG(LogTemp,Display,TEXT("WEM LIVE BEGIN park=%d street=%d supporters=%d dependencies=%d/%d"),
        bPark,bStreetLife,bSupporters,LibraryMeshes.Num(),LibrarySurfaces.Num());
}

void AWembleyLife::SetConditions(EWembleyPeriod NewPeriod,EWembleySky NewWeather,float Seconds)
{
    if(uint8(NewPeriod)>4 || uint8(NewWeather)>4)return;
    Period=NewPeriod;
    Weather=NewWeather;
    if(!Live)return;
    Live->Frame.Period=int32(Period);
    Live->Frame.Weather=int32(Weather);
    Live->Climate.Change(Live->Frame,FMath::Clamp(Seconds,0.f,120.f));
    UE_LOG(LogTemp,Display,TEXT("WEM LIVE CONDITIONS period=%d weather=%d fade=%.2f"),int32(Period),int32(Weather),Seconds);
}

bool AWembleyLife::StartCelebration(EWembleyCelebration Event)
{
    if(!Live || bPark || uint8(Event)>2) return false;
    Live->LastShow=Live->Frame.Time;
    Live->Cue=1+int32(Event);
    Live->Pyro.Play(Live->Cue);
    if(bSupporters) Live->Bowl.Celebrate(Live->Cue);
    UE_LOG(LogTemp,Display,TEXT("WEM LIVE CUE %d at=%.4f"),Live->Cue,Live->LastShow);
    return Live->Pyro.IsActive();
}

void AWembleyLife::StopCelebration()
{
    if(!Live || bPark)return;
    Live->Pyro.Stop();
    Live->Cue=0; Live->Envelope=0;
    if(bSupporters) Live->Bowl.Celebrate(0);
}

bool AWembleyLife::CelebrationActive() const { return Live && Live->Pyro.IsActive(); }

void AWembleyLife::NextView()
{
    if(!Live || Viewpoints.IsEmpty())return;
    auto* P=GetWorld()->GetFirstPlayerController();
    if(!P)return;
    Live->View=(Live->View+1)%Viewpoints.Num();
    if(auto* View=Viewpoints[Live->View].Get())
    {
        P->SetViewTarget(View);
        UE_LOG(LogTemp,Display,TEXT("WEM VIEW preset=%d pawn=%d match=%d"),Live->View+1,P->GetPawn()!=nullptr,P->GetViewTarget()==View);
        if(P->PlayerCameraManager)P->PlayerCameraManager->SetGameCameraCutThisFrame();
    }
}

void AWembleyLife::FreeView()
{
    if(!Live)return;
    if(auto* P=GetWorld()->GetFirstPlayerController())
    {
        if(APawn* Pawn=P->GetPawn())
        {
            if(Viewpoints.IsValidIndex(Live->View) && Viewpoints[Live->View])
            {
                const auto* View=Viewpoints[Live->View].Get();
                Pawn->SetActorLocation(View->GetActorLocation(),false,nullptr,ETeleportType::TeleportPhysics);
                P->SetControlRotation(View->GetActorRotation());
            }
            P->SetViewTarget(Pawn);
            UE_LOG(LogTemp,Display,TEXT("WEM VIEW flight restored=%d pos=%s"),P->GetViewTarget()==Pawn,*Pawn->GetActorLocation().ToCompactString());
            Live->View=-1;
        }
    }
}

void AWembleyLife::PreviewKeys()
{
    auto* P=GetWorld()->GetFirstPlayerController();
    // An explicit opt-in on the standalone maps. Do not intercept a host match's player input.
    if(!P || !P->IsLocalController() || !P->GetPawn() || P->bShowMouseCursor)return;
    const FKey Keys[]={EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five};
    const FKey Storm[]={EKeys::Six,EKeys::Seven,EKeys::Eight,EKeys::Nine,EKeys::Zero};
    // Local inspection only. A shortcut never changes the weather or scene time.
    const bool Shift=P->IsInputKeyDown(EKeys::LeftShift) || P->IsInputKeyDown(EKeys::RightShift);
    if(Shift && Live)
    {
        for(int32 I=0;I<10;++I)
        {
            if(!P->WasInputKeyJustPressed(I<5?Keys[I]:Storm[I-5]))continue;
            if(PreviewStops.IsValidIndex(I) && Viewpoints.IsValidIndex(PreviewStops[I]))
            {
                Live->View=PreviewStops[I]-1;
                NextView();
            }
            return;
        }
    }
    for(int32 I=0;I<5;++I)
    {
        if(P->WasInputKeyJustPressed(Keys[I])) SetConditions(EWembleyPeriod(I),Weather,2.2f);
        if(P->WasInputKeyJustPressed(Storm[I])) SetConditions(Period,EWembleySky(I),2.8f);
    }
    if(P->WasInputKeyJustPressed(EKeys::J)) StartCelebration(EWembleyCelebration::Opening);
    if(P->WasInputKeyJustPressed(EKeys::K)) StartCelebration(EWembleyCelebration::Goal);
    if(P->WasInputKeyJustPressed(EKeys::L)) StartCelebration(EWembleyCelebration::Trophy);
    if(P->WasInputKeyJustPressed(EKeys::BackSpace)) StopCelebration();
    if(P->WasInputKeyJustPressed(EKeys::V))
    {
        if(Shift && Live && !Viewpoints.IsEmpty())
            Live->View=(FMath::Max(0,Live->View)+Viewpoints.Num()-1)%Viewpoints.Num()-1;
        NextView();
    }
    if(P->WasInputKeyJustPressed(EKeys::B)) FreeView();
}

void AWembleyLife::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if(!Live)return;
    auto& F=Live->Frame;
    F.Dt=FMath::Clamp(DeltaSeconds,0.f,.125f);
#if !UE_BUILD_SHIPPING
    // Diagnostics select the actual saved camera and use the same public event as Blueprints.
    if(Live->StartView>0 && F.Time>.18 && GetWorld()->GetFirstPlayerController())
    {
        Live->View=FMath::Clamp(Live->StartView,1,FMath::Max(1,Viewpoints.Num()))-2;
        NextView();
        Live->StartView=0;
    }
    if(Live->StartCue>0 && F.Time>1.73)
    {
        if(Live->StartCue<=3)StartCelebration(EWembleyCelebration(Live->StartCue-1));
        Live->StartCue=0;
    }
    if(Live->bTestView && F.Time>2.5)
    {
        NextView();
        FreeView();
        Live->bTestView=false;
    }
    if(bPreviewKeys && !Live->Review.bRunning && GetWorld()->GetAuthGameMode()
        && GetWorld()->GetAuthGameMode()->GetClass()==AGameModeBase::StaticClass())PreviewKeys();
#endif
    if(auto* PC=GetWorld()->GetFirstPlayerController())
    {
        FRotator R;
        PC->GetPlayerViewPoint(F.Eye,R);
    }
#if !UE_BUILD_SHIPPING
    if(Live->Review.bRunning)Live->Review.Prepare(*this,F);
#endif
    F.Time+=F.Dt;
    if(!bPark)Live->Pyro.Update(F);
    const float Active=CelebrationActive()?1.f:0.f;
    Live->Envelope=FMath::FInterpConstantTo(Live->Envelope,Active,F.Dt,Active>0?3.7f:1.5f);
    Live->Climate.Update(F,Live->Envelope+.75f*Live->Pyro.Pulse(),Live->Cue);
    if(bStreetLife)
    {
        Live->Walkers.Update(F);
        Live->Traffic.Update(F);
        if(!bPark)Live->Rail.Update(F);
    }
    if(bDetailedTurf)Live->Sward.Update(F);
    if(bPark && bTraining)
    {
        Live->Training.Update(F);
        F.Athletes=Live->Training.Count();
    }
    if(bSupporters && !bPark)Live->Bowl.Update(F);
#if !UE_BUILD_SHIPPING
    if(Live->Review.bRunning)
        Live->Review.Complete(*this,F,bStreetLife?Live->Walkers.Count():0,bStreetLife?Live->Traffic.Count():0,
            (bSupporters && !bPark)?Live->Bowl.Count():0,Live->Pyro.Count());
#endif
}

void AWembleyLife::EndPlay(const EEndPlayReason::Type Reason)
{
    StopCelebration();
    Live.Reset();
    Super::EndPlay(Reason);
}
