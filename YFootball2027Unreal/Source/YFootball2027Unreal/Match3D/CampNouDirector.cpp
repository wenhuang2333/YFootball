#include "Match3D/CampNouDirector.h"
#include "Match3D/CampNouStreet.h"
#include "Match3D/CampNouFans.h"
#include "Match3D/MatchdayAtmosphere.h"
#include "Match3D/FootballMatchManager.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/DefaultPawn.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "Engine/Engine.h"
#include "GameFramework/PawnMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "InputCoreTypes.h"

ACampNouDirector::ACampNouDirector()
{
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.TickGroup=TG_PostUpdateWork;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("LocalOrigin")));
    Drops=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Rain"));
    Flakes=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Snow"));
    for(auto* Mesh:{Drops.Get(),Flakes.Get()})
    {
        Mesh->SetupAttachment(RootComponent);
        Mesh->SetCastShadow(false);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetCanEverAffectNavigation(false);
        Mesh->SetVisibility(false);
        Mesh->SetVisibleInRayTracing(false);
    }
}
void ACampNouDirector::BeginPlay()
{
    Super::BeginPlay();
    if(GetNetMode()==NM_DedicatedServer){SetActorTickEnabled(false);return;}
    Discover();
    bLive=true;
    if(FParse::Param(FCommandLine::Get(),TEXT("CNImportant")))bImportantFixture=true;
    if(FParse::Param(FCommandLine::Get(),TEXT("CNNoFireworks")))bAllowShows=false;
    int32 H=int32(Hour),W=int32(Weather);
    FParse::Value(FCommandLine::Get(),TEXT("CNHour="),H);
    if(FParse::Value(FCommandLine::Get(),TEXT("CNWeather="),W))bFollowMatchWeather=false;
    SetConditions(ECNHour(FMath::Clamp(H,0,4)),ECNSky(FMath::Clamp(W,0,5)),0.f);
    if(RainMaterial)Drops->SetMaterial(0,RainMaterial);
    if(SnowMaterial)Flakes->SetMaterial(0,SnowMaterial);
#if WITH_EDITOR
    PrepareAudit();
    FString FixedView;
    if(!Finish && !bSharedHost && FParse::Value(FCommandLine::Get(),TEXT("CNView="),FixedView))
    {
        int32 Index=Views.IndexOfByPredicate([&](const FPhoto& P){return P.Name.Equals(FixedView,ESearchCase::IgnoreCase);});
        if(Index>=0){SelectView(Index);UE_LOG(LogTemp,Display,TEXT("CNLive profile view %s"),*FixedView);}
    }
#endif
}

void ACampNouDirector::PreviewScene(ECNHour NewHour,ECNSky NewWeather)
{
    Discover();
    SetConditions(NewHour,NewWeather,0.f);
}

void ACampNouDirector::SetConditions(ECNHour NewHour,ECNSky NewWeather,float TransitionSeconds)
{
    Discover();
    Hour=NewHour;Weather=NewWeather;
    Previous=State;Target=MakeSky(NewHour,NewWeather);
    Duration=FMath::Clamp(TransitionSeconds,0.f,600.f);
    Fade=Duration>KINDA_SMALL_NUMBER?0.f:1.f;
    if(Fade==1.f){State=Target;RenderEnvironment();}
    UE_LOG(LogTemp,Display,TEXT("CNLive conditions hour=%d weather=%d transition=%.2f"),int32(Hour),int32(Weather),Duration);
}

void ACampNouDirector::Effect(ECNShowCue Cue)
{
    if(!bReady)Discover();
    if(bAcademy)return;
    if(Fans.IsValid())Fans->Celebrate(Cue==ECNShowCue::Opening?.72f:1.f);
    if(Show.IsValid()&&bAllowShows)
    {
        CurrentCue=Cue;
        Show->PlayShow(Cue);
        SyncRibbons();
    }
}
void ACampNouDirector::StartOpening(){Effect(ECNShowCue::Opening);}
void ACampNouDirector::GoalCelebration(){Effect(ECNShowCue::Goal);}
void ACampNouDirector::PresentTrophy(){Effect(ECNShowCue::Trophy);}
void ACampNouDirector::StopShow(){if(Show.IsValid())Show->StopShow();SyncRibbons();}
void ACampNouDirector::SyncRibbons()
{
    const bool Playing=Show.IsValid() && Show->IsPlaying();
    if(!Playing && !bRibbonRunning)return;
    bRibbonRunning=Playing;
    const float Live=Playing?Show->ElapsedSeconds:0.f;
    const float End=Playing?Show->DurationSeconds:1.f;
    const float FadeLevel=FMath::SmoothStep(.04f,.82f,Live)*(1.f-FMath::SmoothStep(End-1.32f,End-.08f,Live));
    for(UMaterialInstanceDynamic* Material:Ribbons)
        Material->SetVectorParameterValue(TEXT("Celebration"),FLinearColor(Live,FadeLevel,float(CurrentCue),1.f));
}
void ACampNouDirector::SetMatchScore(int32 HomeGoals,int32 AwayGoals,int32 ClockSeconds)
{
    HomeGoals=FMath::Max(0,HomeGoals);
    AwayGoals=FMath::Max(0,AwayGoals);
    ClockSeconds=FMath::Max(0,ClockSeconds);
    const int32 NewScore=HomeGoals+AwayGoals;
    // A first snapshot may already be mid-match. Retransmitted frames never retrigger a goal.
    if(ScoreTotal>=0 && NewScore>ScoreTotal)
    {
        if(bImportantFixture && bGoalFireworks)GoalCelebration();
        else if(Fans.IsValid())Fans->Celebrate(1.f);
    }
    ScoreTotal=NewScore;MatchSeconds=ClockSeconds;
    if(Fans.IsValid())Fans->SetScore(HomeGoals,AwayGoals,ClockSeconds);
}
void ACampNouDirector::Events(float Dt)
{
    if(!Match.IsValid()||!HostWeather.IsValid())
    {
        TraceAge-=Dt;
        if(TraceAge<0)
        {
            TraceAge=1.25f;
            if(!Match.IsValid())
                if(TActorIterator<AFootballMatchManager> It(GetWorld());It) Match=*It;
            if(!HostWeather.IsValid())
                if(TActorIterator<AMatchdayAtmosphere> It(GetWorld());It) HostWeather=*It;
        }
    }
    if(HostWeather.IsValid() && bFollowMatchWeather)
    {
        const int32 Next=int32(HostWeather->Weather)*2+(HostWeather->IsNight()?1:0);
        if(LastClimate!=Next)
        {
            ECNSky SkyMode=ECNSky::Clear;
            switch(HostWeather->Weather)
            {
                case EGroundWeather::Rain:SkyMode=ECNSky::Rain;break;
                case EGroundWeather::Snow:SkyMode=ECNSky::Snow;break;
                case EGroundWeather::Overcast:SkyMode=ECNSky::Cloudy;break;
                case EGroundWeather::Wind:SkyMode=ECNSky::Wind;break;
                default:break;
            }
            SetConditions(HostWeather->IsNight()?ECNHour::Night:Hour==ECNHour::Night?ECNHour::Afternoon:Hour,SkyMode,LastClimate<0?0.f:5.f);
            LastClimate=Next;
        }
    }
    if(!Match.IsValid()||bAcademy)return;
    const bool OnPitch=Match->GetViewMode()==EAppViewMode::Live3DMatch && !Match->IsTrainingSandbox();
    if(OnPitch)
    {
        const auto& Sim=Match->GetSimWorld();
        const int32 Sec=FMath::Max(0,FMath::FloorToInt(Sim.MatchMinutes*60.f)+Sim.AddedSeconds());
        if(!bWasMatch)
        {
            ScoreTotal=-1;
            UE_LOG(LogTemp,Display,TEXT("CNLive kickoff matchClock=%d important=%d"),Sec,bImportantFixture);
            if(Sec<=4 && bImportantFixture)StartOpening();
        }
        if(MatchSeconds!=Sec||ScoreTotal!=Sim.HomeGoals+Sim.AwayGoals)
            SetMatchScore(Sim.HomeGoals,Sim.AwayGoals,Sec);
    }
    else if(bWasMatch)
    {
        SetMatchScore(0,0,0);
        ScoreTotal=-1;
        MatchSeconds=-1;
    }
    bWasMatch=OnPitch;
}

void ACampNouDirector::FindViews()
{
    Views.Reset();
    for(TActorIterator<ACameraActor> It(GetWorld());It;++It)
    {
        if(It->GetLevel()!=GetLevel() && !(bSharedHost && It->GetLevel()==GetWorld()->PersistentLevel))continue;
        for(const FName& Tag:It->Tags)
        {
            FString Key=Tag.ToString();
            if(!Key.RemoveFromStart(TEXT("CNL_View_")))continue;
            Views.Add(FPhoto{Key,It->GetActorLocation(),It->GetActorRotation(),It->GetCameraComponent()->FieldOfView});
        }
    }
    Views.Sort([](const FPhoto& A,const FPhoto& B){return A.Name<B.Name;});
}

void ACampNouDirector::Focus(const FVector& Position,const FVector& TargetPoint,float Fov)
{
    auto* PC=GetWorld()->GetFirstPlayerController();
    if(!PC)return;
    // OwnerNoSee stops hiding the stock flight sphere after the view target
    // leaves the pawn. Retain its movement and collision, and leave teams alone.
    if(const auto* Pilot=Cast<ADefaultPawn>(PC->GetPawn()); Pilot && (!bSharedHost || bAcademy))
    {
        if(auto* Marker=Pilot->GetMeshComponent())
        {
            Marker->SetCastShadow(false);
            Marker->SetVisibility(false);
        }
    }
    if(!ReviewCamera.IsValid())
    {
        FActorSpawnParameters Opt;
        Opt.ObjectFlags|=RF_Transient;
        Opt.OverrideLevel=GetLevel();
        ReviewCamera=GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(),FTransform::Identity,Opt);
    }
    if(ReviewCamera.IsValid())
    {
        ReviewCamera->SetActorLocationAndRotation(Position,(TargetPoint-Position).Rotation());
        ReviewCamera->GetCameraComponent()->SetFieldOfView(Fov);
        ReviewCamera->GetCameraComponent()->SetConstraintAspectRatio(false);
        PC->SetViewTarget(ReviewCamera.Get());
        if(PC->PlayerCameraManager)PC->PlayerCameraManager->SetGameCameraCutThisFrame();
    }
}
void ACampNouDirector::SelectView(int32 Index)
{
    if(Views.IsEmpty())FindViews();
    if(Index<0)
    {
        if(auto* PC=GetWorld()->GetFirstPlayerController();PC && PC->GetPawn()) PC->SetViewTarget(PC->GetPawn());
        ViewIndex=-1;
        return;
    }
    if(Views.IsEmpty())return;
    ViewIndex=Index%Views.Num();
    const FPhoto& V=Views[ViewIndex];
    Focus(V.Pos,V.Pos+V.Rot.Vector()*1000.,V.Angle);
}
void ACampNouDirector::ReadControls()
{
    if(bSharedHost || !GetWorld())return;
    auto* PC=GetWorld()->GetFirstPlayerController();
    if(!PC)return;
    auto Key=[PC](const FKey& K){return PC->WasInputKeyJustPressed(K);};
    const bool Reverse=PC->IsInputKeyDown(EKeys::LeftShift)||PC->IsInputKeyDown(EKeys::RightShift);
    bool Changed=Key(EKeys::H);
    static const FKey Hours[]={EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five};
    for(int32 I=0;I<5;++I)if(Key(Hours[I])){SetConditions(ECNHour(I),Weather,3.25f);Changed=true;}
    if(Key(EKeys::T)){SetConditions(Hour,ECNSky((int32(Weather)+(Reverse?5:1))%6),3.25f);Changed=true;}
    if(Key(EKeys::V))
    {
        if(Views.IsEmpty())FindViews();
        if(!Views.IsEmpty())SelectView(Reverse?(FMath::Max(ViewIndex,0)+Views.Num()-1)%Views.Num():ViewIndex+1);
        Changed=true;
    }
    if(Key(EKeys::B))
    {
        // Resume exploration at the last camera. Only the stand-alone fly pawn may move.
        if(Views.IsValidIndex(ViewIndex))
        {
            if(auto* Pilot=Cast<ADefaultPawn>(PC->GetPawn()))
            {
                const FPhoto& Last=Views[ViewIndex];
                Pilot->TeleportTo(Last.Pos,Last.Rot,false,false);
                PC->SetControlRotation(Last.Rot);
                if(auto* Movement=Pilot->GetMovementComponent())Movement->StopMovementImmediately();
            }
        }
        SelectView(-1);
        Changed=true;
    }
    static const FKey Groups[]={EKeys::Six,EKeys::Seven,EKeys::Eight,EKeys::Nine,EKeys::Zero};
    for(int32 Group=0;Group<5;++Group)
    {
        if(!Key(Groups[Group]))continue;
        // Skip missing views if an earlier revision of a level is opened.
        static const TCHAR* Stadium[]={
            TEXT("Bowl Seats Pennants Boards UnderRoof RainLine Rigs NetAtGoal Dugout Bucket Kit BallRack Medical Visiting Touchline DugoutBack"),
            TEXT("Turnstile Porta Passage Bar Information Vomitori PitchEntry CrossAisle LowerGate Return Scala Balcony NorthHall"),
            TEXT("Zebra Facing ShuttleStop Turn Junction Walk FansFront"),
            TEXT("Festival SkyBox Finale Oculus CNL_CableBowl CNL_CableRear CNL_CableWalk CNL_CableNode CNL_CableOrbit"),
            TEXT("Ridge Roof Campus CanPlanes MasiaApproach MasiaGate MasiaWindow MasiaDial MasiaEaves MasiaRear MasiaCourt Diagonal Sarria Vilana Sunset")};
        static const TCHAR* Academy[]={
            TEXT("Gamper Practice Graders TrainingSeats Catchnet Trolley Casters"),
            TEXT("Residence Atrium Gallery Legacy Classroom Reading Commons Dining Buffet"),
            TEXT("Zebra SchoolTurn ShuttleStop Facing AcademyRoad HomeRoad"),
            TEXT("GardenDoor GardenWindow NightFacade GardenPath TrainingGate AcademyLights NightRun"),
            TEXT("Ridge Hill Diagonal Sarria Vilana OriolTort")};
        TArray<FString> Names;
        FString((bAcademy?Academy:Stadium)[Group]).ParseIntoArrayWS(Names);
        TArray<int32,TInlineAllocator<12>> Available;
        for(const FString& Name:Names)
        {
            const int32 Id=Views.IndexOfByPredicate([&](const FPhoto& P){return P.Name==Name;});
            if(Id>=0)Available.Add(Id);
        }
        if(Available.IsEmpty())continue;
        const int32 Current=Available.IndexOfByKey(ViewIndex),Count=Available.Num();
        const int32 Next=Reverse?((Current<0?0:Current)+Count-1)%Count:(Current+1)%Count;
        SelectView(Available[Next]);Changed=true;
    }
    if(Key(EKeys::J))StartOpening();
    if(Key(EKeys::K))GoalCelebration();
    if(Key(EKeys::L))PresentTrophy();
    if(Key(EKeys::BackSpace))StopShow();
    if(Changed && GEngine)
    {
        static const TCHAR* ClockNames[]={TEXT("Morning"),TEXT("Noon"),TEXT("Afternoon"),TEXT("Dusk"),TEXT("Night")};
        static const TCHAR* SkyNames[]={TEXT("Clear"),TEXT("Cloudy"),TEXT("Wind"),TEXT("Rain"),TEXT("After rain"),TEXT("Snow")};
        const FString Label=Views.IsValidIndex(ViewIndex)?Views[ViewIndex].Name:FString(TEXT("Free"));
        const FString Summary=FString::Printf(TEXT("%s  /  %s  /  %s  /  %s"),
            bAcademy?TEXT("La Masia"):TEXT("Camp Nou"),*Label,ClockNames[int32(Hour)],SkyNames[int32(Weather)]);
        GEngine->AddOnScreenDebugMessage(uint64(0x434e4c31),2.75f,FColor(255,224,150),Summary);
    }
}

void ACampNouDirector::Tick(float Dt)
{
    Super::Tick(Dt);
    LocalTime+=Dt;
    if(!bLive)return;
#if WITH_EDITOR
    if(bFixtureAudit)AdvanceFixture();
    if(Finish)
    {
        if(bFixtureAudit)Events(Dt);
        AdvanceAudit();
    }
    else
#endif
    {
        ReadControls();
        Events(Dt);
    }
    if(Fade<1.f)
    {
        Fade=FMath::Min(1.f,Fade+Dt/Duration);
        const float Smooth=Fade*Fade*(3.f-2.f*Fade);
        State=Blend(Previous,Target,Smooth);
        RenderEnvironment();
    }
    if(Dome)
    {
        Drift+=Dt*(.004+.033*State.Wind)*FVector2D(1.,.29);
        Dome->SetVectorParameterValue(TEXT("WindShift"),FLinearColor(Drift.X,Drift.Y,0,1));
    }
    SyncRibbons();
    AnimateFall(Dt);
}

void ACampNouDirector::EndPlay(const EEndPlayReason::Type Reason)
{
    Streaks.Reset();Crystals.Reset();
    if(ReviewCamera.IsValid())ReviewCamera->Destroy();
    Super::EndPlay(Reason);
}
