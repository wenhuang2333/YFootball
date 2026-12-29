#include "Match3D/FootballPlayerController.h"
#include "Match3D/VenueTour.h"
#include "MatchdayAtmosphere.h"
#include "Match3D/FootballMatchManager.h"
#include "Data/YFootballGameInstance.h"
#include "UI/SFootballRootWidget.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "InputCoreTypes.h"
#include "Widgets/SWeakWidget.h"
#include "PenaltyScene27.inl"
#include "ReviewPenaltyDrill.inl"

AFootballPlayerController::AFootballPlayerController()
{
	bShowMouseCursor = true;
	bEnableClickEvents = true;
	bEnableMouseOverEvents = true;
}

void AFootballPlayerController::BeginPlay()
{
	Super::BeginPlay();

	UWorld* World = GetWorld();
	if (!World) return;

	// Find or spawn AFootballMatchManager
	TArray<AActor*> Found;
	UGameplayStatics::GetAllActorsOfClass(World, AFootballMatchManager::StaticClass(), Found);
	if (Found.Num() > 0)
	{
		MatchManager = Cast<AFootballMatchManager>(Found[0]);
	}
	else
	{
		MatchManager = World->SpawnActor<AFootballMatchManager>(AFootballMatchManager::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator);
	}

    if (GEngine && GEngine->GameViewport && FParse::Param(FCommandLine::Get(),TEXT("Shootout")))
    {
        PenaltyScene27::Scenes.Add(this).Start(this);
        return;
    }

	#if WITH_EDITOR
    if(FParse::Param(FCommandLine::Get(),TEXT("GoalReview"))){ bShowMouseCursor=false; return; }
    if (FParse::Param(FCommandLine::Get(),TEXT("YFShirtReview")) &&
        FParse::Param(FCommandLine::Get(),TEXT("YFUseStarterDB"))) { bShowMouseCursor=false; return; }
#endif
    // Mount Master Slate UI (2D Club Management + 3D Academy + Live Match HUD)
	if (GEngine && GEngine->GameViewport)
	{
		UYFootballGameInstance* GI = Cast<UYFootballGameInstance>(GetGameInstance());
		RootUIWidget = SNew(SFootballRootWidget)
			.GameInstance(GI)
			.MatchManager(MatchManager);

		ViewportWrapper = SNew(SWeakWidget).PossiblyNullContent(RootUIWidget.ToSharedRef());
		GEngine->GameViewport->AddViewportWidgetContent(ViewportWrapper.ToSharedRef(), 10);
	}

	FInputModeGameAndUI InputMode;
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	InputMode.SetHideCursorDuringCapture(false);
	SetInputMode(InputMode);
}

void AFootballPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (GEngine && GEngine->GameViewport && ViewportWrapper.IsValid())
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(ViewportWrapper.ToSharedRef());
	}
    if(auto* Scene=PenaltyScene27::Scenes.Find(this)){
        if(GEngine && GEngine->GameViewport)
            GEngine->GameViewport->RemoveViewportWidgetContent(Scene->Board.ToSharedRef());
        PenaltyScene27::Scenes.Remove(this);
    }
	RootUIWidget.Reset();
	ViewportWrapper.Reset();
	Super::EndPlay(EndPlayReason);
}

void AFootballPlayerController::FlushPressedKeys()
{
    Super::FlushPressedKeys();
    // A focus change must never act like the release of a charged kick.
    ChargingKey=ChargeOwner=-1; ChargeSec=0.f;
    bWasShotDown=bWasLobDown=false;
    bSampleControlsFirst=true;
    if (IsValid(MatchManager) && MatchManager->GetViewMode()==EAppViewMode::Live3DMatch)
        MatchManager->DiscardMatchInput();
}

#if WITH_EDITOR
bool AFootballPlayerController::ReviewFocusChange60()
{
    // Simulate the state *before* losing focus. Exercise the real handler.
    bSampleControlsFirst=false;
    bWasShotDown=bWasLobDown=true;
    ChargingKey=2; ChargeOwner=9; ChargeSec=.65f;
    FlushPressedKeys();
    return bSampleControlsFirst && !bWasShotDown && !bWasLobDown &&
        ChargeSec==0.f && ChargingKey==-1 && ChargeOwner==-1;
}
#endif

void AFootballPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
#if WITH_EDITOR
    if (FParse::Param(FCommandLine::Get(),TEXT("YFUseStarterDB")))
    {
        if (FParse::Param(FCommandLine::Get(),TEXT("YFShirtReview"))) return;
        if (FParse::Param(FCommandLine::Get(),TEXT("YFShirtPanel")))
        {
            static int Frame=0;
            if (++Frame==65)
            {
                FString Folder;
                if (FParse::Value(FCommandLine::Get(),TEXT("YFKitReport="),Folder))
                    FScreenshotRequest::RequestScreenshot(Folder/TEXT("numbers.png"),true,false);
            }
            if (Frame==82) FPlatformMisc::RequestExit(false);
            return;
        }
    }
#endif
    if(auto* Scene=PenaltyScene27::Scenes.Find(this)){
        Scene->Tick(this,DeltaTime);
        return;
    }
#if WITH_EDITOR
    if(MatchManager && FParse::Param(FCommandLine::Get(),TEXT("PenaltyDrillReview"))){ ReviewPenaltyDrill::Step(MatchManager); return; }
    // Automated camera and AI fixtures own their input while the window has focus.
    static const bool bAutomatedFixture =
        FParse::Param(FCommandLine::Get(), TEXT("WeatherReview")) ||
        FParse::Param(FCommandLine::Get(), TEXT("StadiumSeason")) ||
        FParse::Param(FCommandLine::Get(), TEXT("StadiumReview")) ||
        FParse::Param(FCommandLine::Get(), TEXT("CalendarReview")) ||
        FParse::Param(FCommandLine::Get(), TEXT("PitchReview"));
    if (bAutomatedFixture) return;
#endif
    if (MatchManager)
    {
#if WITH_EDITOR
        if(FParse::Param(FCommandLine::Get(),TEXT("VenueTourReview")) && FParse::Param(FCommandLine::Get(),TEXT("YFUseStarterDB")))
        {
            static int ReviewFrame=0;
            static int ReturnFrame=0;
            static int InitialDay=0;
            auto* GI=CastChecked<UYFootballGameInstance>(GetGameInstance());
            if(++ReviewFrame==24 && !FParse::Param(FCommandLine::Get(),TEXT("TourBake")))
            {
                InitialDay=GI->CalendarDayOfSeason;
                FString Report;
                FParse::Value(FCommandLine::Get(),TEXT("TourReport="),Report);
                FScreenshotRequest::RequestScreenshot(Report/TEXT("entry.png"),true,false);
            }
            if(ReviewFrame>35 && !MatchManager->GetTour())
            {
                ++ReturnFrame;
                if(ReturnFrame==15 && !FParse::Param(FCommandLine::Get(),TEXT("TourBake")))
                {
                    check(MatchManager->GetViewMode()==EAppViewMode::HubStadiumVista);
                    check(InitialDay==GI->CalendarDayOfSeason);
                    FString Report;
                    FParse::Value(FCommandLine::Get(),TEXT("TourReport="),Report);
                    FScreenshotRequest::RequestScreenshot(Report/TEXT("return.png"),true,false);
                }
                const bool Fixture=FParse::Param(FCommandLine::Get(),TEXT("TourMatch"));
                if(Fixture && ReturnFrame==25)
                {
                    MatchManager->StartLiveMatch(false);
                    check(MatchManager->GetViewMode()==EAppViewMode::Live3DMatch);
                    check(!MatchManager->EnterTour(true));
                    UE_LOG(LogTemp,Display,TEXT("TOUR blocked during match"));
                }
                if(ReturnFrame==(Fixture?110:25))
                {
                    UE_LOG(LogTemp,Display,TEXT("TOUR COMPLETE day=%d"),GI->CalendarDayOfSeason);
                    FPlatformMisc::RequestExit(false);
                }
                return;
            }
            if(ReviewFrame==35)
            {
                if(!MatchManager->EnterTour(false))
                {
                    UE_LOG(LogTemp,Error,TEXT("TOUR could not start"));
                    FPlatformMisc::RequestExit(false);
                    return;
                }
            }
        }
#endif
        auto SetTourCapture=[this](bool Capture)
        {
            if (bTourCapture==Capture) return;
            bTourCapture=Capture;
            bShowMouseCursor=!Capture;
            if (Capture) SetInputMode(FInputModeGameOnly());
            else
            {
                FInputModeGameAndUI Mode;
                Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
                Mode.SetHideCursorDuringCapture(false);
                SetInputMode(Mode);
            }
        };
        auto Visit=MatchManager->GetTour();
        if (!Visit || Visit->Film) SetTourCapture(false);
        if (!MatchManager->FlightTo.IsEmpty() && !Visit) { bSampleControlsFirst=true; return; }
        if(Visit)
        {
            const bool Esc=WasInputKeyJustPressed(EKeys::Escape);
            if(WasInputKeyJustPressed(EKeys::BackSpace) || (Esc && Visit->Film))
            {
                SetTourCapture(false);
                MatchManager->ExitTour();
                return;
            }
            if (Visit->Film) return;
            if(Esc)
            {
                if(Visit->Menu) Visit->Menu=Visit->Cursor=false;
                else Visit->Cursor=!Visit->Cursor;
            }
            if (MatchManager->FlightTo.IsEmpty()) Visit->Control(*this,DeltaTime);
            SetTourCapture(!Visit->Cursor && !Visit->Menu && Visit->Ready && !Visit->Failed && MatchManager->FlightTo.IsEmpty());
            return;
        }
    }
    // During a match 9 selects the fourth official. Do not also change
    // the lighting, including when a camera key is pressed during replay.
    const bool MatchKeys=MatchManager && MatchManager->GetViewMode()==EAppViewMode::Live3DMatch;
    if (!MatchKeys) bSampleControlsFirst=true;
    if (!MatchKeys && WasInputKeyJustPressed(EKeys::Nine))
        if (auto* Sky=Cast<AMatchdayAtmosphere>(UGameplayStatics::GetActorOfClass(this,AMatchdayAtmosphere::StaticClass())))
            Sky->SetNight(!Sky->IsNight());
#if WITH_EDITOR
    if (!MatchKeys && FParse::Param(FCommandLine::Get(), TEXT("WeatherPreview")))
    {
        const FKey* Keys[]={&EKeys::Five,&EKeys::Six,&EKeys::Seven,&EKeys::Eight};
        for (int32 I=0; I<4; ++I)
            if (WasInputKeyJustPressed(*Keys[I]))
                if (auto* Sky=Cast<AMatchdayAtmosphere>(UGameplayStatics::GetActorOfClass(this,AMatchdayAtmosphere::StaticClass())))
                    Sky->SetWeather(EGroundWeather(I));
    }
#endif
	if (!MatchManager) return;

	// Handle 3D Youth Academy mouse drag / wheel orbit
	if (MatchManager->GetViewMode() == EAppViewMode::YouthAcademy3D)
	{
		if (IsInputKeyDown(EKeys::RightMouseButton) || IsInputKeyDown(EKeys::LeftMouseButton))
		{
			float MouseDX = 0.f, MouseDY = 0.f;
			GetInputMouseDelta(MouseDX, MouseDY);
			if (FMath::Abs(MouseDX) > 0.01f)
			{
				MatchManager->AddAcademyOrbit(MouseDX * 1.8f, 0.f);
			}
		}
		if (IsInputKeyDown(EKeys::MouseScrollUp))   MatchManager->AddAcademyOrbit(0.f, -350.f);
		if (IsInputKeyDown(EKeys::MouseScrollDown)) MatchManager->AddAcademyOrbit(0.f,  350.f);
		return;
	}

	if (MatchManager->GetViewMode() != EAppViewMode::Live3DMatch) return;

	// ---- Real-Time Keyboard + Gamepad Input (eFootball Layout) ----
	YSim::FPlayerInputCmd Cmd;

	// Movement: WASD / Arrows / Gamepad Left Stick (aligned with Old Trafford South-to-North Broadcast Camera: D=+X Right, W=-Y Up!)
	const auto Active=[&](const FKey& Key){return IsInputKeyDown(Key) || WasInputKeyJustPressed(Key);};
    float MoveX = 0.f, MoveY = 0.f;
    if (Active(EKeys::D) || Active(EKeys::Right)) MoveX += 1.f;
    if (Active(EKeys::A) || Active(EKeys::Left))  MoveX -= 1.f;
    if (Active(EKeys::W) || Active(EKeys::Up))    MoveY -= 1.f;
    if (Active(EKeys::S) || Active(EKeys::Down))  MoveY += 1.f;

    const float StickX = GetInputAnalogKeyState(EKeys::Gamepad_LeftX);
	const float StickY = GetInputAnalogKeyState(EKeys::Gamepad_LeftY);
	if (FMath::Abs(StickX) > 0.15f) MoveX = StickX;
	if (FMath::Abs(StickY) > 0.15f) MoveY = -StickY;

	const int Mode=MatchManager->GetCameraMode();
    if (Mode>=28)
    {
        // Map the stick to the visible touchline / diagonal, regardless
        // of which team is attacking or which period is being played.
        FVector Eye;
        FRotator Look;
        GetPlayerViewPoint(Eye,Look);
        const double Angle=FMath::DegreesToRadians(Look.Yaw);
        Cmd.MoveX=float(-MoveY*FMath::Cos(Angle)-MoveX*FMath::Sin(Angle));
        Cmd.MoveY=float(-MoveY*FMath::Sin(Angle)+MoveX*FMath::Cos(Angle));
    }
    else if (Mode==2 || Mode==3 || Mode>=5)
    {
        const float Direction=MatchManager->GetSimWorld().HomeAttackDir*((Mode==3 || Mode>=16)?-1.f:1.f);
        Cmd.MoveX=-MoveY*Direction;
        Cmd.MoveY=MoveX*Direction;
    }
    else { Cmd.MoveX=MoveX; Cmd.MoveY=MoveY; }
	Cmd.bSprint = IsInputKeyDown(EKeys::LeftShift) || IsInputKeyDown(EKeys::RightShift)
		|| (GetInputAnalogKeyState(EKeys::Gamepad_RightTriggerAxis) > 0.3f);

	const bool bPassNow    = Active(EKeys::J) || Active(EKeys::Gamepad_FaceButton_Bottom);
	const bool bThroughNow = Active(EKeys::K) || Active(EKeys::Gamepad_FaceButton_Top);
	const bool ShotHeld   = Active(EKeys::L) || Active(EKeys::SpaceBar) || Active(EKeys::Gamepad_FaceButton_Left);
	const bool LoftHeld   = Active(EKeys::I) || Active(EKeys::Gamepad_FaceButton_Right);
	const bool bSkillNow   = Active(EKeys::E) || Active(EKeys::Gamepad_RightShoulder);
	const bool bSwitchNow  = Active(EKeys::Q) || Active(EKeys::Gamepad_LeftShoulder);
	const bool bEscNow = IsInputKeyDown(EKeys::Escape) || IsInputKeyDown(EKeys::P);
    // Pauses, transitions and replay are modal. A button pressed there
    // must be released once before it can charge an action.
    const auto DiscardActions=[&]() {
        ChargingKey=ChargeOwner=-1; ChargeSec=0;
        bBlockShotUntilUp=ShotHeld; bBlockLoftUntilUp=LoftHeld;
        MatchManager->DiscardMatchInput();
        bWasShotDown=bWasLobDown=false;
        bWasPassDown=bPassNow; bWasThroughDown=bThroughNow; bWasSkillDown=bSkillNow;
        bWasSwitchDown=bSwitchNow; bWasEscDown=bEscNow;
        bWasTabDown=IsInputKeyDown(EKeys::Tab); bWasCamDown=IsInputKeyDown(EKeys::C);
    };
    if (bSampleControlsFirst)
    {
        bSampleControlsFirst=false;
        DiscardActions();
        return;
    }
    const FKey Officials[]={EKeys::Six,EKeys::Seven,EKeys::Eight,EKeys::Nine};
    if (MatchManager->ShowingReview())
    {
        if (WasInputKeyJustPressed(EKeys::One)) MatchManager->SetReviewView(-1);
        for (int I=0;I<4;++I)
            if (WasInputKeyJustPressed(Officials[I])) MatchManager->SetReviewView(I);
        if (WasInputKeyJustPressed(EKeys::SpaceBar)) MatchManager->HoldReview();
        if (WasInputKeyJustPressed(EKeys::R)) MatchManager->RepeatReview();
        if (WasInputKeyJustPressed(EKeys::Left)) MatchManager->NudgeReview(-1);
        if (WasInputKeyJustPressed(EKeys::Right)) MatchManager->NudgeReview(1);
        if (WasInputKeyJustPressed(EKeys::Enter) || WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Bottom)
            || (bEscNow && !bWasEscDown)) MatchManager->SkipReview();
        DiscardActions();
        return;
    }
	const auto Phase = MatchManager->GetSimWorld().Phase;
	if (Phase == YSim::EMatchPhase::HalfTime || Phase == YSim::EMatchPhase::FullTime || MatchManager->IsSubTransitionActive())
	{
		DiscardActions();
		return;
	}
	if (MatchManager->IsMatchPaused())
	{
		if (bEscNow && !bWasEscDown) MatchManager->TogglePause();
		DiscardActions();
		return;
	}

	if (!ShotHeld) bBlockShotUntilUp=false;
    if (!LoftHeld) bBlockLoftUntilUp=false;
    const bool bShotNow=ShotHeld && !bBlockShotUntilUp;
    const bool bLobNow=LoftHeld && !bBlockLoftUntilUp;
    const bool bTabNow     = IsInputKeyDown(EKeys::Tab);
	const bool bCamNow     = IsInputKeyDown(EKeys::C);
    const FKey Views[]={EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five};
    for (int I=0; I<5; ++I) if (WasInputKeyJustPressed(Views[I])) MatchManager->SetCameraMode(I);
    for (int I=0; I<4; ++I) if (WasInputKeyJustPressed(Officials[I])) MatchManager->SetCameraMode(28+I);

	// One action per hold. A turnover cancels the charge instead of
    // letting another player inherit a shot or a standing tackle.
    const auto& WorldState=MatchManager->GetSimWorld();
    const int32 Owner=WorldState.ChargeTarget();
    const bool Down[]={bPassNow,bThroughNow,bShotNow,bLobNow};
    const bool Before[]={bWasPassDown,bWasThroughDown,bWasShotDown,bWasLobDown};
    if (ChargingKey>=0 && (ChargeOwner!=Owner || ChargeEpoch!=WorldState.InputEpoch))
    {
        ChargingKey=ChargeOwner=-1;
        ChargeSec=0.f;
    }
    if (ChargingKey<0)
    {
        for(int32 Key=0;Key<4;++Key)
        {
            if (!Down[Key] || Before[Key]) continue;
            if (Owner>=0 && Owner<11)
            {
                ChargingKey=Key;
                ChargeOwner=Owner;
                ChargeEpoch=WorldState.InputEpoch;
                ChargeSec=0.f;
            }
            else if (Phase==YSim::EMatchPhase::LivePlay)
            {
                Cmd.bPassPressed=Key==0;
                Cmd.bTacklePressed=Key==1;
            }
            break;
        }
    }
    if (ChargingKey>=0)
    {
        Cmd.bCharging=Down[ChargingKey];
        Cmd.ChargingAction=ChargingKey;
        if (Cmd.bCharging) ChargeSec+=DeltaTime;
        Cmd.ChargeRatio=FMath::Clamp(.05f+ChargeSec/.75f,.05f,1.f);
        Cmd.bWaitForOutlet=Cmd.bCharging && WorldState.CanWaitForOutlet(true);
        if (!Cmd.bCharging)
        {
            Cmd.bPassPressed=ChargingKey==0;
            Cmd.bThroughPressed=ChargingKey==1;
            Cmd.bShootPressed=ChargingKey==2;
            Cmd.bLobPressed=ChargingKey==3;
            ChargingKey=ChargeOwner=-1;
        }
    }
    if (bSkillNow && !bWasSkillDown)     Cmd.bSkillPressed = true;
	if (bSwitchNow && !bWasSwitchDown)   Cmd.bSwitchPressed = true;

	if (bTabNow && !bWasTabDown) { MatchManager->ToggleControlModeInMatch(); DiscardActions(); return; }
	if (bCamNow && !bWasCamDown) MatchManager->CycleCameraMode();
	if (bEscNow && !bWasEscDown) MatchManager->TogglePause();

	bWasShotDown = bShotNow;
	bWasPassDown = bPassNow;
	bWasThroughDown = bThroughNow;
	bWasLobDown = bLobNow;
	bWasSkillDown = bSkillNow;
	bWasSwitchDown = bSwitchNow;
	bWasTabDown = bTabNow;
	bWasCamDown = bCamNow;
	bWasEscDown = bEscNow;

	MatchManager->SetHumanInput(Cmd);
}

void AFootballPlayerController::SetManchesterTour(bool bTour)
{
    if(ViewportWrapper.IsValid())ViewportWrapper->SetVisibility(bTour?EVisibility::Collapsed:EVisibility::Visible);
}
