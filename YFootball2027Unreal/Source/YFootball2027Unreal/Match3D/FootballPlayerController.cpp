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
    ShotChargeSec=LoftChargeSec=0.f;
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
    ShotChargeSec=.65f;
    LoftChargeSec=.38f;
    FlushPressedKeys();
    return bSampleControlsFirst && !bWasShotDown && !bWasLobDown &&
        ShotChargeSec==0.f && LoftChargeSec==0.f;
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
                int32 Start=0;
                FParse::Value(FCommandLine::Get(),TEXT("TourStart="),Start);
                MatchManager->GetTour()->Choose(Start);
            }
        }
#endif
        if(auto Visit=MatchManager->GetTour())
        {
            if(WasInputKeyJustPressed(EKeys::Escape))
            {
                if(Visit->Menu) Visit->Menu=false;
                else MatchManager->ExitTour();
            }
            else Visit->Control(*this,DeltaTime);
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
	float MoveX = 0.f, MoveY = 0.f;
	if (IsInputKeyDown(EKeys::D) || IsInputKeyDown(EKeys::Right)) MoveX += 1.f;
	if (IsInputKeyDown(EKeys::A) || IsInputKeyDown(EKeys::Left))  MoveX -= 1.f;
	if (IsInputKeyDown(EKeys::W) || IsInputKeyDown(EKeys::Up))    MoveY -= 1.f;
	if (IsInputKeyDown(EKeys::S) || IsInputKeyDown(EKeys::Down))  MoveY += 1.f;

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

	const bool bPassNow    = IsInputKeyDown(EKeys::J) || IsInputKeyDown(EKeys::Gamepad_FaceButton_Bottom);
	const bool bThroughNow = IsInputKeyDown(EKeys::K) || IsInputKeyDown(EKeys::Gamepad_FaceButton_Top);
	const bool ShotHeld   = IsInputKeyDown(EKeys::L) || IsInputKeyDown(EKeys::SpaceBar) || IsInputKeyDown(EKeys::Gamepad_FaceButton_Left);
	const bool LoftHeld   = IsInputKeyDown(EKeys::I) || IsInputKeyDown(EKeys::Gamepad_FaceButton_Right);
	const bool bSkillNow   = IsInputKeyDown(EKeys::E) || IsInputKeyDown(EKeys::Gamepad_RightShoulder);
	const bool bSwitchNow  = IsInputKeyDown(EKeys::Q) || IsInputKeyDown(EKeys::Gamepad_LeftShoulder);
	const bool bEscNow = IsInputKeyDown(EKeys::Escape) || IsInputKeyDown(EKeys::P);
    // Pauses, transitions and replay are modal. A button pressed there
    // must be released once before it can charge a new shot or loft.
    const auto DiscardActions=[&]() {
        ShotChargeSec=LoftChargeSec=0;
        bBlockShotUntilUp=ShotHeld; bBlockLoftUntilUp=LoftHeld;
        bWasShotDown=bWasLobDown=false;
        bWasPassDown=bPassNow; bWasThroughDown=bThroughNow; bWasSkillDown=bSkillNow;
        bWasSwitchDown=bSwitchNow; bWasEscDown=bEscNow;
        bWasTabDown=IsInputKeyDown(EKeys::Tab); bWasCamDown=IsInputKeyDown(EKeys::C);
    };
    if (bSampleControlsFirst)
    {
        bSampleControlsFirst=false;
        DiscardActions();
        MatchManager->DiscardMatchInput();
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
        MatchManager->DiscardMatchInput();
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
    // Hold the existing loft button to look for a teammate before a throw,
    // goal kick or goalkeeper release. Do not leak its release into live play.
    const bool WaitingForOutlet=MatchManager->GetSimWorld().CanWaitForOutlet();
    Cmd.bWaitForOutlet=bLobNow && WaitingForOutlet;
    const bool bTabNow     = IsInputKeyDown(EKeys::Tab);
	const bool bCamNow     = IsInputKeyDown(EKeys::C);
    const FKey Views[]={EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five};
    for (int I=0; I<5; ++I) if (WasInputKeyJustPressed(Views[I])) MatchManager->SetCameraMode(I);
    for (int I=0; I<4; ++I) if (WasInputKeyJustPressed(Officials[I])) MatchManager->SetCameraMode(28+I);

	// Power charge gauge on Shoot button hold + release
	if (bShotNow)
	{
		ShotChargeSec = FMath::Min(1.0f, ShotChargeSec + DeltaTime * 1.4f);
	}
	else if (bWasShotDown)
	{
		Cmd.bShootPressed = true;
		Cmd.ChargeRatio = FMath::Clamp(0.35f + ShotChargeSec * 0.65f, 0.35f, 1.0f);
		ShotChargeSec = 0.f;
	}

	if (bPassNow && !bWasPassDown)       Cmd.bPassPressed = true;
	if (bThroughNow && !bWasThroughDown) { Cmd.bThroughPressed = true; Cmd.bTacklePressed = true; }
    if (Cmd.bWaitForOutlet) LoftChargeSec=0.f;
    else if (bLobNow) LoftChargeSec=FMath::Min(.65f,LoftChargeSec+DeltaTime);
    if (!bLobNow && bWasLobDown)
    {
        if (!WaitingForOutlet && !Cmd.bShootPressed)
        {
            Cmd.bLobPressed=true;
            Cmd.ChargeRatio=FMath::Clamp(.35f+LoftChargeSec,.35f,1.f);
        }
        LoftChargeSec=0.f;
    }
	if (bSkillNow && !bWasSkillDown)     Cmd.bSkillPressed = true;
	if (bSwitchNow && !bWasSwitchDown)   Cmd.bSwitchPressed = true;

	if (bTabNow && !bWasTabDown) MatchManager->ToggleControlModeInMatch();
	if (bCamNow && !bWasCamDown) MatchManager->CycleCameraMode();
	if (bEscNow && !bWasEscDown) MatchManager->TogglePause();

	bWasShotDown = bShotNow;
	bWasPassDown = bPassNow;
	bWasThroughDown = bThroughNow;
	bWasLobDown = bLobNow && !Cmd.bWaitForOutlet;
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
