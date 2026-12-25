#include "Match3D/FootballMatchManager.h"
#include "Match3D/FootballGachaStageActor.h"
#include "MatchdayAtmosphere.h"
#include "PlayerStrikeSkills.h"
#include "SimCore/Lineup.h"
#include "SimCore/MatchView.h"
#if WITH_EDITOR
#include "SimCore/TacticalSample.h"
#endif

#include "Match3D/FootballPitchActor.h"
#include "Match3D/FootballBallActor.h"
#include "Match3D/FootballPlayerActor.h"
#include "Facility3D/YouthAcademyActor.h"
#include "Data/YFootballGameInstance.h"
#include "Data/FootballTactics.h"
#include "Data/FootballTeamSpirit.h"
#include "Data/FootballClubAbbr.h"
#include "YFootball2027Unreal.h"
#include "Camera/CameraActor.h"
#if YF_STADIUM_SPEECH
#include "Engine/Engine.h"
#include "TextToSpeechEngineSubsystem.h"
#endif
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Match3D/MatchTacticsBridge.inl"

// Place Carrington Training Centre 1200m away on +Y so the 600m Old Trafford district & 380m Cheshire countryside never overlap!
const FVector AFootballMatchManager::AcademyWorldOffset = FVector(0.f, 120000.f, 0.f);

AFootballMatchManager::AFootballMatchManager()
{
	PrimaryActorTick.bCanEverTick = true;
}

void AFootballMatchManager::BeginPlay()
{
	Super::BeginPlay();
	EnsureSceneActorsSpawned();
	EnterHubMode();
}

void AFootballMatchManager::EnsureSceneActorsSpawned()
{
	UWorld* World = GetWorld();
	if (!World) return;

	if (!PitchActor)
	{
		TArray<AActor*> Found;
		UGameplayStatics::GetAllActorsOfClass(World, AFootballPitchActor::StaticClass(), Found);
		if (Found.Num() > 0) PitchActor = Cast<AFootballPitchActor>(Found[0]);
		else PitchActor = World->SpawnActor<AFootballPitchActor>(AFootballPitchActor::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator);
	}

	if (!AcademyActor)
	{
		TArray<AActor*> Found;
		UGameplayStatics::GetAllActorsOfClass(World, AYouthAcademyActor::StaticClass(), Found);
		if (Found.Num() > 0) AcademyActor = Cast<AYouthAcademyActor>(Found[0]);
		else AcademyActor = World->SpawnActor<AYouthAcademyActor>(AYouthAcademyActor::StaticClass(), AcademyWorldOffset, FRotator::ZeroRotator);
	}

	if (!GachaStageActor)
	{
		TArray<AActor*> Found;
		UGameplayStatics::GetAllActorsOfClass(World, AFootballGachaStageActor::StaticClass(), Found);
		if (Found.Num() > 0) GachaStageActor = Cast<AFootballGachaStageActor>(Found[0]);
		else GachaStageActor = World->SpawnActor<AFootballGachaStageActor>(AFootballGachaStageActor::StaticClass(), AFootballGachaStageActor::StageWorldOrigin, FRotator::ZeroRotator);
	}

	if (!BallActor)
	{
		BallActor = World->SpawnActor<AFootballBallActor>(AFootballBallActor::StaticClass(), FVector(0.f, 0.f, 11.f), FRotator::ZeroRotator);
	}

	if (!MainCameraActor)
	{
		MainCameraActor = World->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), SmoothCamLoc, FRotator(-28.f, 90.f, 0.f));
		if (MainCameraActor && MainCameraActor->GetCameraComponent())
		{
			MainCameraActor->GetCameraComponent()->FieldOfView = 48.f;
		}
		if (APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0))
		{
			PC->SetViewTarget(MainCameraActor);
		}
	}
}

#include "PlayerAppearance.h"

static void ApplyLineupBonus(YSim::FSimPlayerProfile& P, const FYFChemistryPreview& Kickoff)
{
	const float Scale = 1.f + Kickoff.BonusPct() / 100.f;
	P.ShortPass *= Scale;
	P.LongPass *= Scale;
	P.ThroughPass *= Scale;
	P.Crossing *= Scale;
	P.Vision *= Scale;
}

YSim::FSimPlayerProfile AFootballMatchManager::CardToSimProfile(const FFootballPlayerCard& Source) const
{
    FFootballPlayerCard Card = Source;
    YFMatchPlan::Expand(Card.Skills);
    YFMatchPlan::Expand(Card.AITraits);
    YSim::FSimPlayerProfile P;
    const FName Identity=FMatchLook::FromCard(Card);
    if(!Identity.IsNone())P.PortraitKey=TCHAR_TO_UTF8(*Identity.ToString());
	P.Id = Card.Id;
	P.Name = TCHAR_TO_UTF8(*Card.NameCN);
	P.Pos = TCHAR_TO_UTF8(*Card.Pos);
	P.OVR = Card.OVR;
	P.HeightM = FMath::Clamp(Card.HeightCm / 100.f, 1.60f, 2.08f);
	P.LeftFoot = Card.bLeftFoot;
	P.WeightKg = FMath::Clamp((float)Card.WeightKg, 56.f, 102.f);
	P.bIsGK = (Card.Zone == EFootballZone::GK);
    P.InitialStamina = FMath::Clamp(Card.Energy, 15.f, 100.f);
    P.FirstTouch = Card.Stats.FirstTouch;
    P.LongShot = Card.Stats.LongShot;
    P.Sliding = Card.Stats.Sliding;
    P.Marking = Card.Stats.Marking;
    P.Traits = {Card.HasSkill(TEXT("一脚传球")),          Card.AITraits.Contains(TEXT("惊人突破")),
                Card.AITraits.Contains(TEXT("长球专家")), Card.AITraits.Contains(TEXT("重炮手")),
                Card.AITraits.Contains(TEXT("疾速子弹")), Card.AITraits.Contains(TEXT("魔术师")),
                Card.AITraits.Contains(TEXT("内切突破")), Card.AITraits.Contains(TEXT("提前传中手"))};
    P.Speed = Card.Stats.Speed;
    P.Burst = Card.Stats.Burst;
	P.StaminaStat = Card.Stats.Stamina;
	P.Strength = Card.Stats.Strength;
	P.Jumping = Card.Stats.Jumping;
	P.Heading = Card.Stats.Heading;
	P.Balance = Card.Stats.Balance;
	P.Positioning = Card.Stats.Positioning;
	P.FootPower = Card.Stats.FootPower;
	P.Agility = Card.Stats.Agility;
	P.Dribbling = Card.Stats.Dribbling;
	P.BallControl = Card.Stats.BallControl;
	P.ShortPass = Card.Stats.ShortPass;
	P.LongPass = Card.Stats.LongPass;
	P.ThroughPass = Card.Stats.ThroughPass;
	P.Crossing = Card.Stats.Crossing;
	P.Finishing = Card.Stats.Finishing;
	P.ShotPower = Card.Stats.ShotPower;
	P.Tackling = Card.Stats.Tackling;
	P.Interception = Card.Stats.Interception;
	P.DefAwareness = Card.Stats.DefAwareness;
	P.DefEngagement = Card.Stats.DefEngagement;
	P.Vision = Card.Stats.Vision;
	P.GKAwareness = Card.Stats.GKAwareness;
	P.GKCatching = Card.Stats.GKCatching;
	P.GKReflexes = Card.Stats.GKReflexes;
	P.GKReach = Card.Stats.GKReach;
	P.GKSaving = Card.Stats.GKSaving;
	P.bHasDoubleTouch = Card.HasSkill(TEXT("两次触球"));
	P.bHasMarseilleTurn = Card.HasSkill(TEXT("施丹式转身"));
	P.bHasRainbowFlick = Card.HasSkill(TEXT("挑球过顶"));
	P.bHasLongShot = Card.HasSkill(TEXT("远射"));
	P.bHasCurveShot = Card.HasSkill(TEXT("远距离弧线球"));
	P.bHasOutsideCurve = Card.HasSkill(TEXT("外部弧线球"));
	P.bHasPinpointCross = Card.HasSkill(TEXT("精确横传球"));
	P.bHasPinpointLong = Card.HasSkill(TEXT("精准长传"));
	P.bHasPenaltySpec = Card.HasSkill(TEXT("点球专家"));
	P.bHasGKPenalty = Card.HasSkill(TEXT("守门员扑点球"));
	P.bHasHeadingSkill = Card.HasSkill(TEXT("头球"));
	YFootballStrikeSkills::Apply(Card,P.StrikeSkills);
	return P;
}

void AFootballMatchManager::ApplyPenaltyActorsForCurrentTurn()
{
	const int32 UCount = FMath::Max(1, PenaltyDrill.UserSquad.Num());
	const int32 OCount = FMath::Max(1, PenaltyDrill.OppSquad.Num());
	const int32 UT = ((PenaltyDrill.UserTakerIdx % UCount) + UCount) % UCount;
	const int32 UK = ((PenaltyDrill.UserKeeperIdx % UCount) + UCount) % UCount;
	const int32 OT = ((PenaltyDrill.OppTakerIdx % OCount) + OCount) % OCount;
	const int32 OK = ((PenaltyDrill.OppKeeperIdx % OCount) + OCount) % OCount;

	PenaltyDrill.UserTakerIdx = UT;
	PenaltyDrill.UserKeeperIdx = UK;
	PenaltyDrill.OppTakerIdx = OT;
	PenaltyDrill.OppKeeperIdx = OK;

	const FFootballPlayerCard& TakerCard = PenaltyDrill.bUserAttacks ? PenaltyDrill.UserSquad[UT] : PenaltyDrill.OppSquad[OT];
	const FFootballPlayerCard& KeeperCard = PenaltyDrill.bUserAttacks ? PenaltyDrill.OppSquad[OK] : PenaltyDrill.UserSquad[UK];
	PenaltyDrill.TakerCard = TakerCard;
	PenaltyDrill.KeeperCard = KeeperCard;
	PenaltyDrill.TakerName = TakerCard.NameCN;
	PenaltyDrill.KeeperName = KeeperCard.NameCN;
	PenaltyDrill.TakerProf = CardToSimProfile(TakerCard);
	PenaltyDrill.KeeperProf = CardToSimProfile(KeeperCard);
	PenaltyDrill.KeeperProf.bIsGK = true;

	for (int32 i = 0; i < PlayerActors.Num(); ++i)
	{
		if (PlayerActors[i]) PlayerActors[i]->SetActorHiddenInGame(i >= 2);
	}
	const FLinearColor TakerKit = PenaltyDrill.bUserAttacks ? PenaltyDrill.AttKit : PenaltyDrill.DefKit;
	const FLinearColor KeeperKit = PenaltyDrill.bUserAttacks ? FLinearColor(0.08f, 0.85f, 0.45f, 1.f) : FLinearColor(0.95f, 0.72f, 0.08f, 1.f);
	if (PlayerActors.IsValidIndex(0) && PlayerActors[0])
	{
		PlayerActors[0]->Tags.Remove(TEXT("PenaltyRegret"));
		PlayerActors[0]->ConfigureAppearance(PenaltyDrill.bUserAttacks ? 0 : 1, false, PenaltyDrill.TakerProf.HeightM, PenaltyDrill.TakerProf.WeightKg, TakerKit, FLinearColor::White);
	}
	if (PlayerActors.IsValidIndex(1) && PlayerActors[1])
	{
		PlayerActors[1]->ConfigureAppearance(PenaltyDrill.bUserAttacks ? 1 : 0, true, PenaltyDrill.KeeperProf.HeightM, PenaltyDrill.KeeperProf.WeightKg, KeeperKit, FLinearColor::White);
	}
	if (BallActor) BallActor->SetActorHiddenInGame(false);
}

void AFootballMatchManager::EnterTrainingPenalty(
	const TArray<FFootballPlayerCard>& UserSquad,
	const TArray<FFootballPlayerCard>& OppSquad,
	int32 UserTakerIdx,
	int32 UserKeeperIdx,
	int32 OppTakerIdx,
	int32 OppKeeperIdx,
	bool bUserAttacks,
	bool bShootoutMode,
	const FLinearColor& UserKit,
	const FLinearColor& OppKit)
{
	if (UserSquad.Num() == 0 || OppSquad.Num() == 0) return;
	EnsureSceneActorsSpawned();
	EnsurePlayerActorCount(22);
	bTrainingSandbox = true;
	bMatchPaused = false;

	PenaltyDrill = FPenaltyDrillRuntime{};
	PenaltyDrill.bActive = true;
	PenaltyDrill.bUserAttacks = bUserAttacks;
	PenaltyDrill.bUserStartsFirst = bUserAttacks;
	PenaltyDrill.bShootoutMode = bShootoutMode;
	PenaltyDrill.AttKit = UserKit;
	PenaltyDrill.DefKit = OppKit;
	PenaltyDrill.UserSquad = UserSquad;
	PenaltyDrill.OppSquad = OppSquad;
	PenaltyDrill.UserTakerIdx = UserTakerIdx;
	PenaltyDrill.UserKeeperIdx = UserKeeperIdx;
	PenaltyDrill.OppTakerIdx = OppTakerIdx;
	PenaltyDrill.OppKeeperIdx = OppKeeperIdx;
	PenaltyDrill.ShootoutScore.First = bUserAttacks ? 0 : 1;
	PenaltyDrill.ShootoutScore.Eligible = FMath::Max(1, FMath::Min(11, FMath::Min(UserSquad.Num(), OppSquad.Num())));
	PenaltyDrill.Side = PenaltyDrill.ShootoutScore.Team();
	PenaltyDrill.Finish.Net.Reset();
    if(BallActor) BallActor->RestNet();
	PenaltyDrill.Phase = EDrillPhase::Ready;
	PenaltyDrill.PhaseTimer = 0.f;
	PenaltyDrill.FlightClock = 0.f;
	PenaltyDrill.SettledWaitSec = 0.f;
	DrillRng = YDrill::FRng(static_cast<uint32>(FDateTime::Now().GetTicks() & 0xFFFFFFFFu));

	ApplyPenaltyActorsForCurrentTurn();
    if(FParse::Param(FCommandLine::Get(),TEXT("PenaltyDrillReview")))
        DrillRng=YDrill::FRng(2700u+2u*int(bShootoutMode)+int(bUserAttacks));
    PenaltyDrill.InitialUserTaker=PenaltyDrill.UserTakerIdx;
    PenaltyDrill.InitialOppTaker=PenaltyDrill.OppTakerIdx;

    CurrentMode = EAppViewMode::TrainingPenalty;
	SmoothCamLoc = bUserAttacks ? FVector(3120.f, 0.f, 208.f) : FVector(3080.f, 0.f, 232.f);
	SmoothCamLook = FVector(5250.f, 0.f, 15.f);
	MatchUIRevision++;
}

void AFootballMatchManager::SubmitPenaltyUserSwipe(const YDrill::FPenaltySwipeResult& Swipe)
{
	if (CurrentMode != EAppViewMode::TrainingPenalty || PenaltyDrill.Phase != EDrillPhase::Ready) return;
	PenaltyDrill.bHasLastSwipe = true;
	PenaltyDrill.LastSwipe = Swipe;
	PenaltyDrill.AttemptCount++;

	YDrill::FPenaltySwipeResult ShotSwipe = Swipe;
	float DiveY = 0.f, DiveZ = 1.0f, DiveTiming = 0.90f;

	if (PenaltyDrill.bUserAttacks)
	{
		// AI Keeper dives randomly biased modestly toward its GK skill
		const float KR = YDrill::ComputeDrillRatings(PenaltyDrill.KeeperProf).GKPenaltySkill;
		const float ReadProb = YDrill::ClampF(0.28f + (KR - 45.f) / 140.f, 0.18f, 0.62f);
		const bool bGuessRight = DrillRng.Next01() < ReadProb;
		DiveY = bGuessRight
			? (Swipe.TargetY * DrillRng.Range(0.55f, 1.05f))
			: ((Swipe.TargetY >= 0.f ? -1.f : 1.f) * DrillRng.Range(0.8f, 2.8f));
		DiveZ = DrillRng.Range(0.55f, 1.85f);
		DiveTiming = bGuessRight ? 0.96f : 0.72f;
	}
	else
	{
		// AI Taker picks a realistic penalty spot aim; User swipe controls GK dive!
		const float Side = (DrillRng.Next01() < 0.16f) ? 0.f : (DrillRng.Next01() < 0.5f ? 1.f : -1.f);
		ShotSwipe.TargetY = Side * DrillRng.Range(1.2f, 3.65f);
		ShotSwipe.TargetZ = DrillRng.Range(0.25f, 2.38f);
		ShotSwipe.Power = DrillRng.Range(0.45f, 1.06f);
		DiveY = Swipe.TargetY;
		DiveZ = Swipe.TargetZ;
		DiveTiming = YDrill::ClampF(0.75f + (1.f - Swipe.HoldSec / 5.0f) * 0.25f, 0.65f, 1.0f);
	}

	PenaltyDrill.LastRes = YDrill::ResolvePenaltyKick(
		PenaltyDrill.TakerProf, PenaltyDrill.KeeperProf, ShotSwipe, DiveY, DiveZ, DiveTiming, DrillRng);
	PenaltyDrill.Phase = EDrillPhase::RunUp;
	PenaltyDrill.PhaseTimer = 0.f;
	MatchUIRevision++;
}

void AFootballMatchManager::ResetPenaltyDrillKick()
{
	if (CurrentMode != EAppViewMode::TrainingPenalty) return;
	PenaltyDrill.Finish.Net.Reset();
    if(BallActor) BallActor->RestNet();
	PenaltyDrill.Phase = EDrillPhase::Ready;
	PenaltyDrill.PhaseTimer = 0.f;
	PenaltyDrill.FlightClock = 0.f;
	PenaltyDrill.SettledWaitSec = 0.f;
	ApplyPenaltyActorsForCurrentTurn();
	MatchUIRevision++;
}

void AFootballMatchManager::AdvancePenaltyDrillNextRound()
{
	if (CurrentMode != EAppViewMode::TrainingPenalty) return;
	if (PenaltyDrill.bShootoutMode)
	{
		if (PenaltyDrill.ShootoutScore.Winner >= 0) return;
        if(PenaltyDrill.Phase!=EDrillPhase::Settled) return;
        auto& D=PenaltyDrill;
        D.UserTakerIdx=Shootout27::OrderedSlot(D.InitialUserTaker,D.UserKeeperIdx,D.UserSquad.Num(),D.ShootoutScore.Eligible,D.ShootoutScore.Kicks[0]);
        D.OppTakerIdx=Shootout27::OrderedSlot(D.InitialOppTaker,D.OppKeeperIdx,D.OppSquad.Num(),D.ShootoutScore.Eligible,D.ShootoutScore.Kicks[1]);
		PenaltyDrill.bUserAttacks = (PenaltyDrill.ShootoutScore.Team() == 0);
		PenaltyDrill.Side = PenaltyDrill.ShootoutScore.Team();
	}
	ResetPenaltyDrillKick();
}

void AFootballMatchManager::RestartPenaltyDrillShootout()
{
	if(CurrentMode!=EAppViewMode::TrainingPenalty || !PenaltyDrill.bShootoutMode) return;
    PenaltyDrill.UserTakerIdx=PenaltyDrill.InitialUserTaker;
    PenaltyDrill.OppTakerIdx=PenaltyDrill.InitialOppTaker;
    PenaltyDrill.bUserAttacks = PenaltyDrill.bUserStartsFirst;
	PenaltyDrill.ShootoutScore = Shootout27::Series{};
	PenaltyDrill.ShootoutScore.First = PenaltyDrill.bUserStartsFirst ? 0 : 1;
	PenaltyDrill.ShootoutScore.Eligible = FMath::Max(1, FMath::Min(11, FMath::Min(PenaltyDrill.UserSquad.Num(), PenaltyDrill.OppSquad.Num())));
	PenaltyDrill.ShootoutMarks[0].Reset();
	PenaltyDrill.ShootoutMarks[1].Reset();
	PenaltyDrill.GoalsCount = PenaltyDrill.SavesCount = PenaltyDrill.SpillCount = PenaltyDrill.MissCount = PenaltyDrill.AttemptCount = 0;
	PenaltyDrill.Side = PenaltyDrill.ShootoutScore.Team();
	PenaltyDrill.LastHeadlineCN.Reset();
	PenaltyDrill.LastDetailCN.Reset();
	PenaltyDrill.bHasLastSwipe = false;
	ResetPenaltyDrillKick();
}

void AFootballMatchManager::TickTrainingPenalty(float DeltaTime)
{
	const float Dt = FMath::Min(DeltaTime, 0.05f);
	PenaltyDrill.PhaseTimer += Dt;

	YSim::FSimPlayer Shooter{}, Keeper{};
	Shooter.Index = 0; Shooter.Team = 0; Shooter.Slot = 9; Shooter.Profile = PenaltyDrill.TakerProf;
	Keeper.Index = 1;  Keeper.Team = 1;  Keeper.Slot = 0;  Keeper.Profile = PenaltyDrill.KeeperProf;
	Keeper.Profile.bIsGK = true;

	YSim::FSimBall B{};
	B.Pos = { 41.5f, 0.f, YSim::BallRadius };

	const float StartX = 41.5f - (PenaltyDrill.TakerProf.LeftFoot ? 2.8f : 3.1f);
	const float StartY = PenaltyDrill.TakerProf.LeftFoot ? 1.35f : -1.35f;
    const float PlantY = PenaltyDrill.TakerProf.LeftFoot ? .16f : -.16f;
	Shooter.Pos = { StartX, StartY, 0.f };
	Shooter.FacingYawRad = FMath::Atan2(-StartY, 41.5f - StartX);
	Keeper.Pos = { 52.54f, 0.f, 0.f };
	Keeper.FacingYawRad = PI;

	if (PenaltyDrill.Phase == EDrillPhase::RunUp)
	{
		const float Dur = 0.85f;
		const float U = FMath::Clamp(PenaltyDrill.PhaseTimer / Dur, 0.f, 1.f);
		const float Ease = U * U * (3.f - 2.f * U);
		Shooter.Pos = { FMath::Lerp(StartX, 41.05f, Ease), FMath::Lerp(StartY, PlantY, Ease), 0.f };
		Shooter.Vel = { (41.05f - StartX) / Dur, -StartY / Dur, 0.f };
		Shooter.FacingYawRad = 0.f;
		if (U > 0.65f)
		{
			Shooter.StrikeType = 3;
			Shooter.WindLength = 18;
			Shooter.WindTicks = FMath::Max(0, FMath::RoundToInt((1.f - U) * 50.f));
			Shooter.AnimState = YSim::EActionAnim::KickShoot;
			Shooter.AnimTimer = 0.31f;
			Shooter.ContactBall = { 41.5f, 0.f, 0.11f };
		}
		if (PenaltyDrill.PhaseTimer >= Dur)
		{
			Shooter.StrikeSerial=1;
            PenaltyDrill.Phase = EDrillPhase::Flight;
			PenaltyDrill.PhaseTimer = 0.f;
			PenaltyDrill.FlightClock = 0.f;
			PenaltyDrill.SettledWaitSec = 0.f;
			MatchUIRevision++;
		}
	}
	else if (PenaltyDrill.Phase == EDrillPhase::Flight || PenaltyDrill.Phase == EDrillPhase::Settled)
	{
		// Advance FlightClock monotonically across Flight -> Settled so ball & GK dive NEVER replay twice!
		PenaltyDrill.FlightClock += Dt;
		const auto& R = PenaltyDrill.LastRes;
		const float FlightT = PenaltyDrill.FlightClock;
		const float ClampedT = FMath::Min(FlightT, R.FlightSec);
		const int32 SampleIdx = FMath::Clamp(FMath::RoundToInt(ClampedT * 60.f), 0, FMath::Max(0, (int32)R.Trajectory.size() - 1));
		if (R.Trajectory.size() > 0) B.Pos = R.Trajectory[SampleIdx];
		B.Spin = R.Spin;

		// Post-line / deflection visual motion
		const float PostT = FMath::Max(0.f, FlightT - R.FlightSec);
		if (PostT > 0.f)
		{
			if (R.Outcome == YDrill::EPenaltyOutcome::SavedClean || R.Outcome == YDrill::EPenaltyOutcome::SavedParried)
			{
				B.Pos.X=FMath::Min(B.Pos.X,52.28f);
                if(R.Outcome==YDrill::EPenaltyOutcome::SavedClean){
                    Keeper.HoldTime=1.f;
                    const float Cradle=FMath::SmoothStep(.12f,.68f,PostT);
                    B.Pos.X=FMath::Lerp(52.28f,51.71f,Cradle);
                    B.Pos.Y=FMath::Lerp(R.ActualY,FMath::Sign(R.ActualY)*FMath::Max(0.f,FMath::Abs(R.ActualY)-1.18f),Cradle);
                    B.Pos.Z=FMath::Lerp(R.ActualZ,1.12f,Cradle);
                    B.Spin={};
                } else {
                B.Pos.X -= 3.8f * (1.f - FMath::Exp(-2.8f * PostT));
				B.Pos.Y += (R.ActualY >= 0.f ? 1.f : -1.f) * 2.1f * (1.f - FMath::Exp(-3.0f * PostT));
				B.Pos.Z = FMath::Max(YSim::BallRadius, B.Pos.Z - 2.6f * PostT * PostT);
                }
			}
			else if (R.Outcome == YDrill::EPenaltyOutcome::Post || R.Outcome == YDrill::EPenaltyOutcome::Crossbar)
			{
				B.Pos.X -= 5.2f * (1.f - FMath::Exp(-3.2f * PostT));
				B.Pos.Z = FMath::Max(YSim::BallRadius, B.Pos.Z + (R.Outcome == YDrill::EPenaltyOutcome::Crossbar ? 2.2f * PostT : 0.f) - 4.9f * PostT * PostT);
			}
			else if (YDrill::IsPenaltyGoal(R.Outcome))
			{
				auto& Continuation=PenaltyDrill.Finish;
                if(!Continuation.Net.End)
                    Continuation.Start(YDrill::PenaltyAtLine(R),1);
                Continuation.AdvanceTo(PostT,SimWorld.Water,SimWorld.LooseSnow);
                B=Continuation.Ball;
			}
			else
			{
				B.Pos.X += 4.5f * PostT;
				B.Pos.Z = FMath::Max(YSim::BallRadius, B.Pos.Z - 3.2f * PostT * PostT);
			}
		}

		Shooter.Pos = { 41.05f+.3f*FMath::SmoothStep(0.f,.36f,FlightT), PlantY, 0.f };
        Shooter.StrikeSerial=1;
        if(FlightT<.31f){
            Shooter.StrikeType=3;
            Shooter.AnimState=YSim::EActionAnim::KickShoot;
            Shooter.AnimTimer=.31f-FlightT;
            Shooter.ContactBall={41.5f,0,.11f};
        }
		Shooter.FacingYawRad = 0.f;

		const float DiveU = FMath::SmoothStep(0.f, R.FlightSec, FlightT);
		const bool Contact=R.bKeeperSpill || R.Outcome==YDrill::EPenaltyOutcome::SavedClean || R.Outcome==YDrill::EPenaltyOutcome::SavedParried;
        const float DiveTargetY = Contact ? R.ActualY : R.EffectiveDiveY;
        const float DiveHeight = Contact ? R.ActualZ : R.EffectiveDiveZ;
		Keeper.Pos = { 52.54f - 0.45f * DiveU, FMath::Sign(DiveTargetY)*FMath::Max(0.f,FMath::Abs(DiveTargetY)-1.18f)*DiveU, 0.f };
		// Trigger dive clip ONCE through impact, then let FootballPlayerActor play GK_Rise_L/R smoothly once!
		if (FMath::Abs(DiveTargetY) > 0.35f && FlightT < R.FlightSec + 0.22f)
		{
			Keeper.AnimState = DiveTargetY > 0.f ? YSim::EActionAnim::GKDiveLeft : YSim::EActionAnim::GKDiveRight;
			Keeper.DiveLead = R.FlightSec;
			Keeper.AnimTimer = 0.32f + R.FlightSec - FlightT;
			Keeper.DiveTarget = { 52.28f, DiveTargetY, DiveHeight };
			Keeper.LowSave = (DiveHeight < 1.05f);
		}

		if (PenaltyDrill.Phase == EDrillPhase::Flight && FlightT >= R.FlightSec + 0.12f)
		{
			PenaltyDrill.Phase = EDrillPhase::Settled;
			PenaltyDrill.SettledWaitSec = 0.f;
			const bool bGoal = YDrill::IsPenaltyGoal(R.Outcome);
			if (bGoal) PenaltyDrill.GoalsCount++;
			if (R.Outcome == YDrill::EPenaltyOutcome::GoalThroughHands) PenaltyDrill.SpillCount++;
			if (R.Outcome == YDrill::EPenaltyOutcome::SavedClean || R.Outcome == YDrill::EPenaltyOutcome::SavedParried) PenaltyDrill.SavesCount++;
			if (R.Outcome == YDrill::EPenaltyOutcome::Wide || R.Outcome == YDrill::EPenaltyOutcome::Skied ||
				R.Outcome == YDrill::EPenaltyOutcome::Post || R.Outcome == YDrill::EPenaltyOutcome::Crossbar) PenaltyDrill.MissCount++;

			PenaltyDrill.LastHeadlineCN = UTF8_TO_TCHAR(YDrill::PenaltyOutcomeCN(R.Outcome));
			FString Extra;
			if (R.bLimitSave) Extra = TEXT(" · 极限飞扑！");
			else if (R.bKeeperSpill) Extra = TEXT(" · 扑对方向但脱手漏勺");
			else if (R.bFooledKeeper && !bGoal) Extra = TEXT(" · 骗过门将但仍失手");
			if (PenaltyDrill.bHasLastSwipe && PenaltyDrill.LastSwipe.bTimedOut) Extra += TEXT(" · 5s超时结算");
			PenaltyDrill.LastDetailCN = FString::Printf(TEXT("球速 %.1fm/s · 力度 %.0f%% · 主罚 %.0f / 扑点 %.0f%s"),
				R.SpeedMs, R.Power * 100.f, R.TakerRating, R.KeeperRating, *Extra);

			if (PenaltyDrill.bShootoutMode && PenaltyDrill.ShootoutScore.Winner < 0)
			{
				const int32 T = PenaltyDrill.ShootoutScore.Team();
				const Shootout27::Result SR = bGoal ? Shootout27::Result::Goal
					: ((R.Outcome == YDrill::EPenaltyOutcome::SavedClean || R.Outcome == YDrill::EPenaltyOutcome::SavedParried) ? Shootout27::Result::Saved : Shootout27::Result::Wide);
				PenaltyDrill.ShootoutScore.Record(SR);
				PenaltyDrill.ShootoutMarks[T].Add(bGoal);
				PenaltyDrill.Side = PenaltyDrill.ShootoutScore.Team();
			}
			MatchUIRevision++;
		}
		else if (PenaltyDrill.Phase == EDrillPhase::Settled)
		{
			if (!YDrill::IsPenaltyGoal(R.Outcome) && PlayerActors.IsValidIndex(0) && PlayerActors[0])
			{
				PlayerActors[0]->Tags.AddUnique(TEXT("PenaltyRegret"));
			}
			const bool bShootoutOver = PenaltyDrill.bShootoutMode && PenaltyDrill.ShootoutScore.Winner >= 0;
			if (!bShootoutOver)
			{
				PenaltyDrill.SettledWaitSec += Dt;
				if (PenaltyDrill.SettledWaitSec >= PenaltyDrill.AutoNextDelaySec)
				{
					AdvancePenaltyDrillNextRound();
					return;
				}
			}
		}
	}

	if (BallActor) BallActor->SyncFromSim(B, Dt, &PenaltyDrill.Finish.Net);
	if (PlayerActors.IsValidIndex(0) && PlayerActors[0])
	{
		PlayerActors[0]->LiveBall = FVector(B.Pos.X, B.Pos.Y, B.Pos.Z) * 100.f;
		PlayerActors[0]->SyncFromSim(Shooter, false, false, Dt);
	}
	if (PlayerActors.IsValidIndex(1) && PlayerActors[1])
	{
		PlayerActors[1]->LiveBall = FVector(B.Pos.X, B.Pos.Y, B.Pos.Z) * 100.f;
		PlayerActors[1]->SyncFromSim(Keeper, false, Keeper.HoldTime>0, Dt);
	}
}

void AFootballMatchManager::EnterTrainingCorner(
	const TArray<FFootballPlayerCard>& AttXI,
	const TArray<FFootballPlayerCard>& DefXI,
	int32 TakerSlotIdx,
	bool bLeftCorner,
	const FLinearColor& AttKit,
	const FLinearColor& DefKit)
{
	EnsureSceneActorsSpawned();
	EnsurePlayerActorCount(22);
	bTrainingSandbox = true;
	bMatchPaused = false;

	CornerDrill.bActive = true;
	CornerDrill.bLeftCorner = bLeftCorner;
	CornerDrill.TakerSlotIdx = FMath::Clamp(TakerSlotIdx, 1, 10);
	CornerDrill.AttKit = AttKit;
	CornerDrill.DefKit = YFClubAbbr::PickContrastingAwayColor(AttKit, DefKit, FLinearColor(0.10f, 0.34f, 0.88f, 1.f));
	CornerDrill.Phase = EDrillPhase::Ready;
	CornerDrill.PhaseTimer = 0.f;
	CornerDrill.SettledWaitSec = 0.f;
	CornerDrill.DefHoldSec = 0.f;
	CornerDrill.bHasPlan = false;
	CornerDrill.Plan = YDrill::FCornerDeliveryPlan{};
	CornerDrill.bInitialKickReleased = false;
	CornerDrill.OutcomeCN.Reset();
	CornerDrill.DetailCN.Reset();
	CornerDrill.ActualTrailSamples.Reset();
	DrillRng = YDrill::FRng(static_cast<uint32>(FDateTime::Now().GetTicks() & 0xFFFFFFFFu));

	std::vector<YSim::FSimPlayerProfile> HomeXI, AwayXI;
	std::vector<std::pair<float, float>> DummyA;
	for (int32 i = 0; i < 11; ++i)
	{
		HomeXI.push_back(CardToSimProfile(AttXI[i % FMath::Max(1, AttXI.Num())]));
		AwayXI.push_back(CardToSimProfile(DefXI[i % FMath::Max(1, DefXI.Num())]));
		HomeXI.back().bIsGK = (i == 0);
		AwayXI.back().bIsGK = (i == 0);
		DummyA.push_back({ i == 0 ? -0.45f : 0.0f, 0.f });
	}
	CornerDrill.TakerName = UTF8_TO_TCHAR(HomeXI[CornerDrill.TakerSlotIdx].Name.c_str());

	YSim::FSimMatchConfig Cfg;
	Cfg.RealDurationMinutes = 6;
	Cfg.DifficultyTier = 3;
	Cfg.bHumanControlsHome = false;
	Cfg.RandomSeed = static_cast<uint32>(FDateTime::Now().GetTicks() & 0xFFFFFFFFu);
	CornerSimWorld.Initialize(Cfg, HomeXI, AwayXI, DummyA, DummyA);
	CornerSimWorld.HomeAttackDir = 1;
	CornerSimWorld.Phase = YSim::EMatchPhase::SetPiece;
	CornerSimWorld.SetPieceType = YSim::ESetPieceType::CornerKick;
	CornerSimWorld.SetPieceTeam = 0;
	CornerSimWorld.PhaseTimer = 999.f; // Hold until user draws corner arc!

	const float SideSign = bLeftCorner ? -1.f : 1.f;
	const auto AttSlots = YDrill::BuildAttackingCornerSlots(1.f, SideSign, CornerDrill.TakerSlotIdx, HomeXI);
	const auto DefSlots = YDrill::BuildDefendingCornerSlots(1.f, SideSign, AwayXI, AttSlots, CornerDrill.TakerSlotIdx);
	for (int32 s = 0; s < 11; ++s)
	{
		auto& AP = CornerSimWorld.Players[s];
		AP.Pos = AttSlots[s].Pos; AP.Vel = {}; AP.FacingYawRad = AttSlots[s].FacingYaw; AP.bInCornerBoxReady = AttSlots[s].bBoxReady;
		AP.JostlePhase = DrillRng.Range(0.f, 6.28f);
		auto& DP = CornerSimWorld.Players[11 + s];
		DP.Pos = DefSlots[s].Pos; DP.Vel = {}; DP.FacingYawRad = DefSlots[s].FacingYaw; DP.bInCornerBoxReady = DefSlots[s].bBoxReady;
		DP.JostlePhase = DrillRng.Range(0.f, 6.28f);
	}
	const YSim::Vec3 CSpot = YDrill::CornerSpotWorld(bLeftCorner, 1.f);
	CornerSimWorld.Ball.Pos = CSpot;
	CornerSimWorld.Ball.Vel = {};
	CornerSimWorld.Ball.Spin = {};
	CornerSimWorld.Ball.OwnerIdx = CornerDrill.TakerSlotIdx;
	CornerSimWorld.Ball.LastTouchTeam = 0;
	CornerSimWorld.Ball.LastTouchPlayerIdx = CornerDrill.TakerSlotIdx;

	for (int32 i = 0; i < 22; ++i)
	{
		if (!PlayerActors[i]) continue;
		const auto& SP = CornerSimWorld.Players[i];
		PlayerActors[i]->SetActorHiddenInGame(false);
		PlayerActors[i]->ConfigureAppearance(SP.Team, SP.Profile.bIsGK, SP.Profile.HeightM, SP.Profile.WeightKg,
			SP.Team == 0 ? CornerDrill.AttKit : CornerDrill.DefKit, FLinearColor::White);
		PlayerActors[i]->LiveBall = FVector(CSpot.X, CSpot.Y, CSpot.Z) * 100.f;
		PlayerActors[i]->SyncFromSim(SP, false, false, 0.016f);
	}
	if (BallActor)
	{
		BallActor->SetActorHiddenInGame(false);
		BallActor->SyncFromSim(CornerSimWorld.Ball, 0.016f);
	}

	CurrentMode = EAppViewMode::TrainingCorner;
	SmoothCamLoc = FVector(5440.f, SideSign * 4280.f, 320.f);
	SmoothCamLook = FVector(4720.f, SideSign * 400.f, 95.f);
	MatchUIRevision++;
}

void AFootballMatchManager::SubmitCornerUserStroke(const std::vector<YSim::Vec3>& RawWorldPts, float HoldSec, bool bUseFacingFit)
{
	if (CurrentMode != EAppViewMode::TrainingCorner || CornerDrill.Phase != EDrillPhase::Ready) return;
	const auto& Taker = CornerSimWorld.Players[CornerDrill.TakerSlotIdx];
	CornerDrill.Plan = YDrill::BuildCornerDeliveryPlan(
		Taker.Profile, CornerDrill.bLeftCorner, RawWorldPts, HoldSec, DrillRng,
		0.f, 0.f, false, Taker.FacingYawRad, bUseFacingFit);
	CornerDrill.bHasPlan = true;
	CornerDrill.AttemptCount++;
	if (CornerDrill.Plan.bDoubleNegative) CornerDrill.DoubleNegCount++;

	CornerDrill.GoalsBefore = CornerSimWorld.HomeGoals;
	CornerDrill.ShotsBefore = CornerSimWorld.TeamStats[0].Shots;
	CornerDrill.ClearsBefore = CornerSimWorld.TeamStats[1].Clearances;
	CornerDrill.ActualTrailSamples.Reset();
	CornerDrill.SettledWaitSec = 0.f;
	CornerDrill.DefHoldSec = 0.f;
	CornerDrill.Phase = EDrillPhase::Flight;
	CornerDrill.PhaseTimer = 0.f;

	// Launch ball immediately into isolated live CornerSimWorld!
	CornerSimWorld.Phase = YSim::EMatchPhase::LivePlay;
	CornerSimWorld.Ball.OwnerIdx = -1;
	CornerSimWorld.Ball.LastTouchPlayerIdx = CornerDrill.TakerSlotIdx;
	CornerSimWorld.Ball.LastTouchTeam = 0;
	CornerSimWorld.Ball.Pos = CornerDrill.Plan.CornerSpot;
	CornerSimWorld.Ball.Vel = CornerDrill.Plan.ActualLaunchVel;
	CornerSimWorld.Ball.Spin = { 0.f, -2.5f, CornerDrill.Plan.ActualSpinZ };
	for (auto& A : CornerSimWorld.Players) A.bInCornerBoxReady = false;
	CornerSimWorld.Players[CornerDrill.TakerSlotIdx].AnimState = YSim::EActionAnim::KickPass;
	CornerSimWorld.Players[CornerDrill.TakerSlotIdx].AnimTimer = 0.45f;
	CornerSimWorld.Players[CornerDrill.TakerSlotIdx].TouchCooldown = 0.65f;
	MatchUIRevision++;
}

void AFootballMatchManager::ResetCornerDrillKick(bool bLeftCorner, int32 TakerSlotIdx)
{
	if (CurrentMode != EAppViewMode::TrainingCorner) return;
	CornerDrill.bLeftCorner = bLeftCorner;
	CornerDrill.TakerSlotIdx = FMath::Clamp(TakerSlotIdx, 1, 10);
	CornerDrill.Phase = EDrillPhase::Ready;
	CornerDrill.PhaseTimer = 0.f;
	CornerDrill.SettledWaitSec = 0.f;
	CornerDrill.DefHoldSec = 0.f;
	// Clear ALL previous radar curves & trail samples so zero leftover marks remain!
	CornerDrill.bHasPlan = false;
	CornerDrill.Plan = YDrill::FCornerDeliveryPlan{};
	CornerDrill.OutcomeCN.Reset();
	CornerDrill.DetailCN.Reset();
	CornerDrill.ActualTrailSamples.Reset();

	std::vector<YSim::FSimPlayerProfile> HomeXI, AwayXI;
	for (int32 s = 0; s < 11; ++s) { HomeXI.push_back(CornerSimWorld.Players[s].Profile); AwayXI.push_back(CornerSimWorld.Players[11 + s].Profile); }
	const float SideSign = bLeftCorner ? -1.f : 1.f;
	const auto AttSlots = YDrill::BuildAttackingCornerSlots(1.f, SideSign, CornerDrill.TakerSlotIdx, HomeXI);
	const auto DefSlots = YDrill::BuildDefendingCornerSlots(1.f, SideSign, AwayXI, AttSlots, CornerDrill.TakerSlotIdx);
	for (int32 s = 0; s < 11; ++s)
	{
		auto& AP = CornerSimWorld.Players[s];
		AP.Pos = AttSlots[s].Pos; AP.Vel = {}; AP.FacingYawRad = AttSlots[s].FacingYaw; AP.bInCornerBoxReady = AttSlots[s].bBoxReady;
		AP.AirLeapTimer = 0.f; AP.TouchCooldown = 0.f; AP.HoldTime = 0.f; AP.AnimState = YSim::EActionAnim::Idle; AP.AnimTimer = 0.f;
		auto& DP = CornerSimWorld.Players[11 + s];
		DP.Pos = DefSlots[s].Pos; DP.Vel = {}; DP.FacingYawRad = DefSlots[s].FacingYaw; DP.bInCornerBoxReady = DefSlots[s].bBoxReady;
		DP.AirLeapTimer = 0.f; DP.TouchCooldown = 0.f; DP.HoldTime = 0.f; DP.AnimState = YSim::EActionAnim::Idle; DP.AnimTimer = 0.f;
	}
	const YSim::Vec3 CSpot = YDrill::CornerSpotWorld(bLeftCorner, 1.f);
	CornerSimWorld.Ball.Pos = CSpot; CornerSimWorld.Ball.Vel = {}; CornerSimWorld.Ball.Spin = {};
	CornerSimWorld.Ball.OwnerIdx = CornerDrill.TakerSlotIdx;
	CornerSimWorld.Ball.LastTouchTeam = 0;
	CornerSimWorld.Ball.LastTouchPlayerIdx = CornerDrill.TakerSlotIdx;
	CornerSimWorld.Phase = YSim::EMatchPhase::SetPiece;
	CornerSimWorld.SetPieceType = YSim::ESetPieceType::CornerKick;
	CornerSimWorld.SetPieceTeam = 0;
	CornerSimWorld.PhaseTimer = 999.f;
	CornerDrill.TakerName = UTF8_TO_TCHAR(HomeXI[CornerDrill.TakerSlotIdx].Name.c_str());
	SmoothCamLoc = FVector(5440.f, SideSign * 4280.f, 320.f);
	SmoothCamLook = FVector(4720.f, SideSign * 400.f, 95.f);
	MatchUIRevision++;
}

void AFootballMatchManager::TickTrainingCorner(float DeltaTime)
{
	const float Dt = FMath::Min(DeltaTime, 0.05f);
	CornerDrill.PhaseTimer += Dt;

	if (CornerDrill.Phase == EDrillPhase::Ready)
	{
		for (auto& A : CornerSimWorld.Players) A.JostlePhase += Dt * 3.8f;
	}
	else if (CornerDrill.Phase == EDrillPhase::Flight)
	{
		CornerSimWorld.Step(Dt, YSim::FPlayerInputCmd{});
		const auto& B = CornerSimWorld.Ball;
		CornerDrill.ActualTrailSamples.Add(FVector(B.Pos.X, B.Pos.Y, B.Pos.Z));
		if (CornerDrill.ActualTrailSamples.Num() > 180) CornerDrill.ActualTrailSamples.RemoveAt(0);

		const bool bBallOwnedByDef = (B.OwnerIdx >= 11 && B.OwnerIdx < 22);
		const bool bBallOwnedByAtt = (B.OwnerIdx >= 0 && B.OwnerIdx < 11 && B.OwnerIdx != CornerDrill.TakerSlotIdx);
		if (bBallOwnedByDef || (bBallOwnedByAtt && CornerDrill.PhaseTimer > 1.4f)) CornerDrill.DefHoldSec += Dt;
		else CornerDrill.DefHoldSec = 0.f;

		const bool bGoal = (CornerSimWorld.HomeGoals > CornerDrill.GoalsBefore || CornerSimWorld.Phase == YSim::EMatchPhase::GoalScored);
		const bool bGKHeld = (B.OwnerIdx == 11 && CornerSimWorld.Players[11].HoldTime > 0.08f);
		const bool bControlled = (CornerDrill.DefHoldSec >= 0.70f);
		const bool bCleared = (CornerSimWorld.TeamStats[1].Clearances > CornerDrill.ClearsBefore && B.Pos.X < 28.f) || (B.Pos.X < 20.f);
		const bool bOutOfBounds = (CornerDrill.PhaseTimer > 0.9f && CornerSimWorld.Phase == YSim::EMatchPhase::SetPiece)
			|| (CornerDrill.PhaseTimer > 0.7f && (FMath::Abs(B.Pos.X) > YSim::PitchHalfX + 0.35f || FMath::Abs(B.Pos.Y) > YSim::PitchHalfY + 0.35f));
		const bool bTimeout = (CornerDrill.PhaseTimer > 5.5f);

		if (bGoal || bGKHeld || bControlled || bCleared || bOutOfBounds || bTimeout)
		{
			CornerDrill.Phase = EDrillPhase::Settled;
			CornerDrill.SettledWaitSec = 0.f;
			if (bGoal)
			{
				CornerDrill.GoalCount++;
				CornerDrill.OutcomeCN = TEXT("角球破门！");
			}
			else if (bGKHeld)
			{
				CornerDrill.OutcomeCN = TEXT("门将高空摘球化解");
			}
			else if (bCleared)
			{
				CornerDrill.ClearCount++;
				CornerDrill.OutcomeCN = TEXT("防守成功解围");
			}
			else if (bControlled)
			{
				CornerDrill.OutcomeCN = bBallOwnedByDef ? TEXT("防守方控球化解") : TEXT("进攻方控住二点球");
			}
			else if (bOutOfBounds)
			{
				CornerDrill.OutcomeCN = TEXT("球出界，回合结束");
			}
			else
			{
				CornerDrill.OutcomeCN = TEXT("二点混战结束");
			}
			const auto& P = CornerDrill.Plan;
			CornerDrill.DetailCN = FString::Printf(TEXT("落点偏差 %.2fm · 旋速偏差 %.1f rad/s · 手绘 %.0f 分%s"),
				P.DeviationDistM, P.SpinDeviationRad, P.RawQualityScore,
				P.bDoubleNegative ? TEXT(" · ★负负得正！") : (P.bRawIsProper ? TEXT(" · 正规弧线") : TEXT(" · 非正规轨迹")));
			MatchUIRevision++;
		}
	}
	else if (CornerDrill.Phase == EDrillPhase::Settled)
	{
		// A goal is scored at the line. Keep resolving its flight while the
        // training result stays up, without starting the next kick-off.
        if(CornerSimWorld.Phase==YSim::EMatchPhase::GoalScored && CornerSimWorld.PhaseTimer>Dt+YSim::SimFixedDt)
            CornerSimWorld.Step(Dt,YSim::FPlayerInputCmd{});
        CornerDrill.SettledWaitSec += Dt;
		if (CornerDrill.SettledWaitSec >= CornerDrill.AutoNextDelaySec)
		{
			ResetCornerDrillKick(CornerDrill.bLeftCorner, CornerDrill.TakerSlotIdx);
			return;
		}
	}

	const FVector LastDelivery=BallActor?BallActor->GetActorLocation():FVector::ZeroVector;
	if (BallActor) BallActor->SyncFromSim(CornerSimWorld.Ball, Dt, &CornerSimWorld.GoalNet);
	for (int32 i = 0; i < 22 && i < PlayerActors.Num(); ++i)
	{
		if (PlayerActors[i])
		{
			PlayerActors[i]->ObserveMatch(CornerSimWorld,i,Dt,LastDelivery);
			PlayerActors[i]->LiveBall = FVector(CornerSimWorld.Ball.Pos.X, CornerSimWorld.Ball.Pos.Y, CornerSimWorld.Ball.Pos.Z) * 100.f;
			PlayerActors[i]->SyncFromSim(CornerSimWorld.Players[i], false, i == CornerSimWorld.Ball.OwnerIdx, Dt);
            FVector DisplayPosition;
            if(!CornerSimWorld.GoalNet.End && BallActor && PlayerActors[i]->PresentationBall(DisplayPosition))BallActor->SetActorLocation(DisplayPosition);
		}
	}
}

void AFootballMatchManager::ExitTrainingDrill()
{
	if(PlayerActors.IsValidIndex(0) && PlayerActors[0]) PlayerActors[0]->Tags.Remove(TEXT("PenaltyRegret"));
    PenaltyDrill.bActive = false;
    CornerDrill.bActive = false;
	bTrainingSandbox = false;
	EnterHubMode();
}

void AFootballMatchManager::EnterHubMode()
{
	if (GachaStageActor && GachaStageActor->IsActive()) GachaStageActor->StopSequence();
	CurrentMode = EAppViewMode::HubStadiumVista;
	bMatchPaused = false;
	for (auto& P : PlayerActors) if (P) P->SetActorHiddenInGame(true);
	if (BallActor) { BallActor->RestNet(); BallActor->SetActorHiddenInGame(true); }
}

void AFootballMatchManager::EnterAcademy3DMode()
{
	if (GachaStageActor && GachaStageActor->IsActive()) GachaStageActor->StopSequence();
	EnsureSceneActorsSpawned();
	CurrentMode = EAppViewMode::YouthAcademy3D;
	bMatchPaused = false;
	for (auto& P : PlayerActors) if (P) P->SetActorHiddenInGame(true);
	if (BallActor) { BallActor->RestNet(); BallActor->SetActorHiddenInGame(true); }

	const FVector Target = AcademyWorldOffset + FVector(0.f, 0.f, 300.f);
	const float Rad = FMath::DegreesToRadians(AcademyOrbitYaw);
	SmoothCamLoc = Target + FVector(FMath::Cos(Rad) * AcademyOrbitDist, FMath::Sin(Rad) * AcademyOrbitDist, 2400.f);
	SmoothCamLook = Target;
}

void AFootballMatchManager::StartGachaShowcase(const TArray<FGachaPullResult>& Results)
{
	EnsureSceneActorsSpawned();
	if (!GachaStageActor || Results.Num() == 0) return;
	for (auto& P : PlayerActors) if (P) P->SetActorHiddenInGame(true);
	if (BallActor) { BallActor->RestNet(); BallActor->SetActorHiddenInGame(true); }
	bMatchPaused = false;
	CurrentMode = EAppViewMode::GachaShowcase;
	if (APlayerController* PC = UGameplayStatics::GetPlayerController(GetWorld(), 0))
	{
		if (MainCameraActor) PC->SetViewTarget(MainCameraActor);
	}
	GachaStageActor->StartSequence(Results, MainCameraActor);
}

void AFootballMatchManager::AdvanceGachaShowcase()
{
	if (GachaStageActor && CurrentMode == EAppViewMode::GachaShowcase)
	{
		GachaStageActor->AdvanceOrSkipPlayer();
	}
}

void AFootballMatchManager::SkipGachaShowcase()
{
	if (GachaStageActor && CurrentMode == EAppViewMode::GachaShowcase)
	{
		GachaStageActor->SkipToEnd();
	}
}

void AFootballMatchManager::ExitGachaShowcase()
{
	if (GachaStageActor) GachaStageActor->StopSequence();
	EnterHubMode();
}

int32 AFootballMatchManager::GetGachaCloseupIndex() const
{
	return (GachaStageActor && CurrentMode == EAppViewMode::GachaShowcase) ? GachaStageActor->GetActiveCloseupIndex() : -1;
}

void AFootballMatchManager::PrepareMatchMetadata(int32 OpponentId)
{
	UYFootballGameInstance* GI = Cast<UYFootballGameInstance>(GetGameInstance());
	if (!GI) return;
	ActiveOpponentId = OpponentId;
	const FFootballClubInfo HomeClub = GI->GetClubById(GI->UserClubNumericId > 0 ? GI->UserClubNumericId : 1);
	const FFootballClubInfo AwayClub = GI->GetClubById(ActiveOpponentId);
	HomeClubName = GI->UserClubNameCN.IsEmpty() ? HomeClub.NameCN : GI->UserClubNameCN;
	AwayClubName = AwayClub.NameCN;
	HomeClubAbbr = YFClubAbbr::GetClubAbbr(HomeClub.NameEN, HomeClubName, HomeClub.TeamIdStr);
	AwayClubAbbr = YFClubAbbr::GetClubAbbr(AwayClub.NameEN, AwayClubName, AwayClub.TeamIdStr);
	if (HomeClubAbbr == AwayClubAbbr) AwayClubAbbr = AwayClubAbbr.Left(2) + TEXT("A");
	HomeClubCrest = HomeClub.UECrest;
	if (HomeClubCrest.IsEmpty())
	{
		const FString Resolved = GI->ResolveClubCrestPathByName(HomeClubName);
		if (Resolved != TEXT("crest_empty.png")) HomeClubCrest = Resolved;
	}
	AwayClubCrest = AwayClub.UECrest;
	if (AwayClubCrest.IsEmpty())
	{
		const FString Resolved = GI->ResolveClubCrestPathByName(AwayClubName);
		if (Resolved != TEXT("crest_empty.png")) AwayClubCrest = Resolved;
	}
	HomeKitColor = HomeClub.PrimaryColor;
	AwayKitColor = YFClubAbbr::PickContrastingAwayColor(HomeClub.PrimaryColor, AwayClub.PrimaryColor, AwayClub.SecondaryColor);
	HomeClubOVR = FMath::RoundToInt(GI->GetSquadLineBalance().EffectiveTeamOVR);
	AwayClubOVR = AwayClub.OVR;
	RefreshFinancePreviewCache();
}

void AFootballMatchManager::RefreshFinancePreviewCache()
{
	UYFootballGameInstance* GI = Cast<UYFootballGameInstance>(GetGameInstance());
	if (!GI) return;
	CachedTicketRevEur = GI->EstimateMatchTicketRevenue();
	CachedSpiritBonusMul = YFTeamSpirit::GetMatchBonusMultiplier(GI->ClubSpiritState);
}

int64 AFootballMatchManager::EstimateLiveMatchResultBonus() const
{
	const int64 Raw = (SimWorld.HomeGoals > SimWorld.AwayGoals) ? 28000 : ((SimWorld.HomeGoals == SimWorld.AwayGoals) ? 12000 : 4000);
	return FMath::RoundToInt64((double)Raw * (double)CachedSpiritBonusMul);
}

void AFootballMatchManager::StartLiveMatch(bool bHumanControlsHome, bool ExtraTimeIfDraw)
{
	EnsureSceneActorsSpawned();
	UWorld* World = GetWorld();
	UYFootballGameInstance* GI = Cast<UYFootballGameInstance>(GetGameInstance());
	if (!World || !GI) return;

	FixtureVenue = SelectGround(true);
	GI->EnsureSquadIntegrity();
	PrepareMatchMetadata(GI->ActiveOpponentClubId);
	const FFootballClubInfo HomeClub = GI->GetClubById(GI->UserClubNumericId > 0 ? GI->UserClubNumericId : 1);
	const FFootballClubInfo AwayClub = GI->GetClubById(ActiveOpponentId);

	const TArray<FFootballPlayerCard> HomeCards = GI->GetStartingXICards();
    TArray<FFootballPlayerCard> AwayCards;
    TArray<FSquadSlotConfig> AwaySlots;
    const auto AwayCoach = YFMatchPlan::BuildVisitors(*GI, AwayClub, AwayCards, AwaySlots);
    LiveFormation = GI->ActiveFormation;
    LiveTactics = GI->Tactics;
    LiveSlots = GI->SquadSlots.Num() == 11 ? GI->SquadSlots : YFTactics::GetFormationPresetSlots(LiveFormation);
    if (HomeCards.Num() != 11 || AwayCards.Num() != 11 || LiveSlots.Num() != 11 || AwaySlots.Num() != 11)
    {
        UE_LOG(LogTemp,Error,TEXT("No starting lineup"));
        return;
    }

	LiveSlotOwnedIdx.Reset();
	for (int32 i = 0; i < 11; ++i)
	{
		LiveSlotOwnedIdx.Add(GI->StartingXI.IsValidIndex(i) ? GI->StartingXI[i] : -1);
	}
	LiveBenchOwnedIdx = GI->BenchIndices;
	LiveSubbedOutOwnedIdx.Reset();
	SubBannerQueue.Reset();
    LastCamera = LastCut = -1;
    PenaltyCamera = false;
	MatchUIRevision++;

	const FCoachInfo Coach = GI->GetActiveCoach();
	KickoffChemistry = GI->PreviewChemistry();
	const FLineBalanceSummary Bal = GI->GetSquadLineBalance();
	std::vector<YSim::FSimPlayerProfile> HomeXI, AwayXI;
	std::vector<std::pair<float, float>> HomeA, AwayA;
	for (int32 i = 0; i < 11; ++i)
	{
		FFootballPlayerCard BoostedCard = HomeCards[i % HomeCards.Num()];
		YFTeamSpirit::ApplySpiritsToStats(BoostedCard.Stats, GI->ClubSpiritState);
		YSim::FSimPlayerProfile HP = CardToSimProfile(BoostedCard);
        YFMatchPlan::InSlot(HP, BoostedCard, LiveSlots[i], Coach);
        ApplyLineupBonus(HP, KickoffChemistry);
        HomeXI.push_back(HP);
        auto AP = CardToSimProfile(AwayCards[i]);
        YFMatchPlan::InSlot(AP, AwayCards[i], AwaySlots[i], AwayCoach, true);
        AwayXI.push_back(AP);
        HomeA.emplace_back(LiveSlots[i].NormX, LiveSlots[i].NormY);
        AwayA.emplace_back(AwaySlots[i].NormX, AwaySlots[i].NormY);
    }

	YSim::FSimMatchConfig Cfg;
	Cfg.RealDurationMinutes = YSim::FSimMatchConfig::StandardMinutes;
    Cfg.ExtraTimeIfDraw = ExtraTimeIfDraw;
	Cfg.DifficultyTier = static_cast<int32>(GI->SelectedDifficulty);
	Cfg.bHumanControlsHome = bHumanControlsHome;
	Cfg.RandomSeed = static_cast<uint32>(FDateTime::Now().GetTicks() & 0xFFFFFFFFu);
	Cfg.HomeAttackFactor = Bal.AttackFactor;
	Cfg.HomeMidfieldFactor = Bal.MidfieldFactor;
	Cfg.HomeDefenseFactor = Bal.DefenseFactor;

    YFMatchPlan::Setup(Cfg, Coach, LiveTactics, AwayCoach, AwayCards, AwaySlots);
    bool bAutoHT = false;
#if WITH_EDITOR
    if (FParse::Param(FCommandLine::Get(),TEXT("StadiumSeason")))
    {
        // Legacy stadium checks stay at two minutes. The match audit uses
        // regulation timing and the tactical trace can set its own duration.
        int32 TraceMinutes = 2;
        if (FParse::Param(FCommandLine::Get(), TEXT("Tactics44")))
            FParse::Value(FCommandLine::Get(), TEXT("Tactics44Minutes="), TraceMinutes);
        Cfg.RealDurationMinutes = FParse::Param(FCommandLine::Get(),TEXT("Match46")) ?
            YSim::FSimMatchConfig::StandardMinutes : FMath::Clamp(TraceMinutes, 2, 15);
        Cfg.RandomSeed=2027;
        bAutoHT = true;
    }
#endif
    SimWorld.bAutoResumeHalfTime = bAutoHT;
    WalkOn=0;
    if (auto* Sky=Cast<AMatchdayAtmosphere>(UGameplayStatics::GetActorOfClass(this,AMatchdayAtmosphere::StaticClass())))
    {
        WalkOn=4.f;
        SurfaceSky=Sky; Sky->SyncCalendar();
        Sky->Opening(FMath::Clamp(.91f+.009f*GI->StadiumLevel-.006f*(GI->TicketPriceEur-24),.25f,1.f));
    }
    SimWorld.Initialize(Cfg, HomeXI, AwayXI, HomeA, AwayA);
    PeriodPresentation.Period=0;
#if WITH_EDITOR
    if (FParse::Param(FCommandLine::Get(), TEXT("YFChemistryReview")) &&
        FParse::Param(FCommandLine::Get(), TEXT("YFUseStarterDB")))
    {
        int32 Verified = 0;
        const float Scale = 1.f + KickoffChemistry.BonusPct() * .01f;
        for (int32 I = 0; I < 11; ++I)
        {
            auto Card = HomeCards[I];
            YFTeamSpirit::ApplySpiritsToStats(Card.Stats, GI->ClubSpiritState);
            const auto& P = SimWorld.Players[I].Profile;
            if (FMath::IsNearlyEqual(P.ShortPass, Card.Stats.ShortPass * Scale, .001f) &&
                FMath::IsNearlyEqual(P.LongPass, Card.Stats.LongPass * Scale, .001f) &&
                FMath::IsNearlyEqual(P.ThroughPass, Card.Stats.ThroughPass * Scale, .001f) &&
                FMath::IsNearlyEqual(P.Crossing, Card.Stats.Crossing * Scale, .001f) &&
                FMath::IsNearlyEqual(P.Vision, Card.Stats.Vision * Scale, .001f) &&
                P.Speed == Card.Stats.Speed && P.Finishing == Card.Stats.Finishing) ++Verified;
        }
        UE_LOG(LogTemp, Display, TEXT("Chemistry live verified=%d/11 scale=%.3f"), Verified, Scale);
    }
    bTraceTactics = bAutoHT && FParse::Param(FCommandLine::Get(), TEXT("Tactics44"));
    if (bTraceTactics)
    {
        TacticSampleAge = .1f;
        UE_LOG(LogTemp, Display, TEXT("YFAI44 duration %d"), Cfg.RealDurationMinutes);
        UE_LOG(LogTemp, Display, TEXT("YFAI44 setup %u %d %d %d %d %d %d %d %d %d"), Cfg.RandomSeed,
               int(Cfg.Tactics[0].Style), int(Cfg.Tactics[1].Style), int(Cfg.bHumanControlsHome),
               Cfg.DifficultyTier, LiveTactics.Mentality, LiveTactics.Pressing, LiveTactics.Tempo,
               LiveTactics.Width, int(LiveFormation));
        for (const auto& P : SimWorld.Players)
        {
            UE_LOG(LogTemp, Display, TEXT("YFAI44 player %d %s %d %d %s"), P.Index,
                   UTF8_TO_TCHAR(P.Profile.Pos.c_str()), P.Profile.RoleCode, int(P.Profile.Vision),
                   UTF8_TO_TCHAR(P.Profile.Name.c_str()));
            const auto TraceAttributes = YSim::Observer::Attributes(P.Profile);
            UE_LOG(LogTemp, Display, TEXT("YFAI44 attributes %d %s"), P.Index,
                   UTF8_TO_TCHAR(TraceAttributes.c_str()));
        }
    }
#endif
    for(int I=0;I<22;++I) { RenderedStrike[I]=SimWorld.Players[I].StrikeSerial; RenderedSkill[I]=SimWorld.Players[I].SkillTouches; }

	// Spawn or reuse 22 AFootballPlayerActor instances
	if (PlayerActors.Num() != 22)
	{
		for (auto& Old : PlayerActors) if (Old) Old->Destroy();
		PlayerActors.Reset();
		for (int32 i = 0; i < 22; ++i)
		{
			AFootballPlayerActor* PA = World->SpawnActor<AFootballPlayerActor>(AFootballPlayerActor::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator);
			PlayerActors.Add(PA);
		}
	}

	for (int32 i = 0; i < 22; ++i)
	{
		const YSim::FSimPlayer& SP = SimWorld.Players[i];
		const bool bHome = (SP.Team == 0);
		PlayerActors[i]->SetActorHiddenInGame(false);
		PlayerActors[i]->ConfigureAppearance(
			SP.Team, SP.Profile.bIsGK, SP.Profile.HeightM, SP.Profile.WeightKg,
			bHome ? HomeClub.PrimaryColor : AwayKitColor,
			bHome ? HomeClub.SecondaryColor : AwayClub.SecondaryColor);
		PlayerActors[i]->SyncFromSim(SP, false, false, 0.016f);
	}

	if (BallActor)
	{
		BallActor->SetActorHiddenInGame(false);
		BallActor->SyncFromSim(SimWorld.Ball, 0.016f);
	}

	bMatchPaused = false;
	bMatchSettlementCommitted = false;
	bTrainingSandbox = false;
	CurrentMode = EAppViewMode::Live3DMatch;
	SmoothCamLoc = WalkOn>0 ? FVector(-4560,2910,2730) : FVector(0.f,3650.f,3200.f);
	SmoothCamLook = FVector::ZeroVector;
}

void AFootballMatchManager::EnsurePlayerActorCount(int32 Count)
{
	UWorld* World = GetWorld();
	if (!World) return;
	if (PlayerActors.Num() < Count)
	{
		for (int32 i = PlayerActors.Num(); i < Count; ++i)
		{
			AFootballPlayerActor* PA = World->SpawnActor<AFootballPlayerActor>(AFootballPlayerActor::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator);
			PlayerActors.Add(PA);
		}
	}
}

void AFootballMatchManager::StartTrainingAttackMatch(
	const TArray<FFootballPlayerCard>& OppXI,
	const TArray<FSquadSlotConfig>& OppSlots,
	int32 OppCoachId,
	EAIDifficulty Diff,
	int32 DurationMin,
	const FString& OppName,
	const FLinearColor& OppKitColor)
{
	EnsureSceneActorsSpawned();
	UWorld* World = GetWorld();
	UYFootballGameInstance* GI = Cast<UYFootballGameInstance>(GetGameInstance());
	if (!World || !GI) return;

	// STRICT READ-ONLY SNAPSHOT: never mutate GI state, energy, records, difficulty, or caches!
	const FFootballClubInfo HomeClub = GI->GetClubById(GI->UserClubNumericId > 0 ? GI->UserClubNumericId : 1);
	const TArray<FFootballPlayerCard> HomeCards = GI->GetStartingXICards();
	if (HomeCards.Num() == 0 || OppXI.Num() == 0) return;

	HomeClubName = GI->UserClubNameCN.IsEmpty() ? HomeClub.NameCN : GI->UserClubNameCN;
	AwayClubName = OppName.IsEmpty() ? TEXT("训练假想敌") : OppName;
	HomeClubAbbr = YFClubAbbr::GetClubAbbr(HomeClub.NameEN, HomeClubName, HomeClub.TeamIdStr);
	AwayClubAbbr = TEXT("TRN");
	HomeClubCrest = HomeClub.UECrest;
	AwayClubCrest.Reset();
	HomeKitColor = HomeClub.PrimaryColor;
	AwayKitColor = YFClubAbbr::PickContrastingAwayColor(HomeClub.PrimaryColor, OppKitColor, FLinearColor::White);
	const FLineBalanceSummary Bal = GI->GetSquadLineBalance();
	HomeClubOVR = FMath::RoundToInt(Bal.EffectiveTeamOVR);

	const FCoachInfo HomeCoach = GI->GetActiveCoach();
	const FCoachInfo OppCoach = YFTactics::GetCoachById(OppCoachId);
    LiveFormation = GI->ActiveFormation;
    LiveTactics = GI->Tactics;
    LiveSlots = GI->SquadSlots.Num() == 11 ? GI->SquadSlots : YFTactics::GetFormationPresetSlots(LiveFormation);
    const auto Visitors =
        OppSlots.Num() == 11 ? OppSlots : YFTactics::GetFormationPresetSlots(EFormationPreset::F_433);

    std::vector<YSim::FSimPlayerProfile> HomeXI, AwayXISim;
	std::vector<std::pair<float, float>> HomeA, AwayA;
	float SumOppOVR = 0.f;
	for (int32 i = 0; i < 11; ++i)
	{
		FFootballPlayerCard HC = HomeCards[i % HomeCards.Num()];
		YFTeamSpirit::ApplySpiritsToStats(HC.Stats, GI->ClubSpiritState);
		YSim::FSimPlayerProfile HP = CardToSimProfile(HC);
        YFMatchPlan::InSlot(HP, HC, LiveSlots[i], HomeCoach);
        HomeXI.push_back(HP);
        HomeA.emplace_back(LiveSlots[i].NormX, LiveSlots[i].NormY);

        const auto& AC = OppXI[i % OppXI.Num()];
        auto AP = CardToSimProfile(AC);
        YFMatchPlan::InSlot(AP, AC, Visitors[i], OppCoach, true);
        SumOppOVR += AP.OVR;
        AwayXISim.push_back(AP);
        AwayA.emplace_back(Visitors[i].NormX, Visitors[i].NormY);
    }
	AwayClubOVR = FMath::RoundToInt(SumOppOVR / 11.f);

	LiveSlotOwnedIdx.Reset();
	for (int32 i = 0; i < 11; ++i) LiveSlotOwnedIdx.Add(GI->StartingXI.IsValidIndex(i) ? GI->StartingXI[i] : -1);
	LiveBenchOwnedIdx = GI->BenchIndices;
	LiveSubbedOutOwnedIdx.Reset();
	SubBannerQueue.Reset();
    LastCamera = LastCut = -1;
    PenaltyCamera = false;
	MatchUIRevision++;

	YSim::FSimMatchConfig Cfg;
	Cfg.RealDurationMinutes = FMath::Clamp(DurationMin, 2, 12);
	Cfg.DifficultyTier = static_cast<int32>(Diff);
	Cfg.bHumanControlsHome = false; // Automatic AI-vs-AI match per spec
	Cfg.RandomSeed = static_cast<uint32>(FDateTime::Now().GetTicks() & 0xFFFFFFFFu);
	Cfg.HomeAttackFactor = Bal.AttackFactor;
	Cfg.HomeMidfieldFactor = Bal.MidfieldFactor;
	Cfg.HomeDefenseFactor = Bal.DefenseFactor;

    YFMatchPlan::Setup(Cfg, HomeCoach, LiveTactics, OppCoach, OppXI, Visitors);
    SimWorld.bAutoResumeHalfTime = false;
    WalkOn = 0.f;
	SimWorld.Initialize(Cfg, HomeXI, AwayXISim, HomeA, AwayA);
    PeriodPresentation.Period=0;
	for (int I = 0; I < 22; ++I) { RenderedStrike[I] = SimWorld.Players[I].StrikeSerial; RenderedSkill[I]=SimWorld.Players[I].SkillTouches; }

	EnsurePlayerActorCount(22);
	for (int32 i = 0; i < 22; ++i)
	{
		const YSim::FSimPlayer& SP = SimWorld.Players[i];
		const bool bHome = (SP.Team == 0);
		PlayerActors[i]->SetActorHiddenInGame(false);
		PlayerActors[i]->ConfigureAppearance(
			SP.Team, SP.Profile.bIsGK, SP.Profile.HeightM, SP.Profile.WeightKg,
			bHome ? HomeKitColor : AwayKitColor,
			bHome ? HomeClub.SecondaryColor : FLinearColor::White);
		PlayerActors[i]->SyncFromSim(SP, false, false, 0.016f);
	}
	if (BallActor)
	{
		BallActor->SetActorHiddenInGame(false);
		BallActor->SyncFromSim(SimWorld.Ball, 0.016f);
	}

	bMatchPaused = false;
	bMatchSettlementCommitted = true; // hard guard
	bTrainingSandbox = true;
	CurrentMode = EAppViewMode::Live3DMatch;
	SmoothCamLoc = FVector(0.f, 3400.f, 1700.f);
	SmoothCamLook = FVector::ZeroVector;
}

void AFootballMatchManager::EndMatchAndReturnToHub(bool bCommitResult)
{
	if (bTrainingSandbox)
	{
		// HARD SANDBOX ISOLATION: training matches NEVER commit any state or stats!
		bCommitResult = false;
		bTrainingSandbox = false;
	}
	if (bCommitResult && !bMatchSettlementCommitted)
	{
		if (UYFootballGameInstance* GI = Cast<UYFootballGameInstance>(GetGameInstance()))
		{
			FMatchSettlementReport Rep;
			Rep.OpponentClubId = ActiveOpponentId;
			Rep.OpponentNameCN = AwayClubName;
			Rep.HomeGoals = SimWorld.HomeGoals;
			Rep.AwayGoals = SimWorld.AwayGoals;
			Rep.HomeShots = SimWorld.HomeShots;
			Rep.AwayShots = SimWorld.AwayShots;
			Rep.HomePossessionPct = SimWorld.GetHomePossessionPct();
			Rep.bWasQuickSim = false;
			for (const std::string& Ev : SimWorld.EventLog)
			{
				Rep.GoalScorerLog.Add(UTF8_TO_TCHAR(Ev.c_str()));
			}
			GI->ApplyMatchSettlement(Rep, KickoffChemistry);
			bMatchSettlementCommitted = true;
		}
	}
	EnterHubMode();
}

void AFootballMatchManager::TogglePause()
{
	if (CurrentMode == EAppViewMode::Live3DMatch &&
		SimWorld.Phase != YSim::EMatchPhase::HalfTime &&
		SimWorld.Phase != YSim::EMatchPhase::FullTime)
	{
		bMatchPaused = !bMatchPaused;
		MatchUIRevision++;
	}
}

void AFootballMatchManager::SetPaused(bool bPaused)
{
	if (bMatchPaused != bPaused)
	{
		bMatchPaused = bPaused;
		MatchUIRevision++;
	}
}

void AFootballMatchManager::CycleCameraMode()
{
	CameraMode = CameraMode>=4 ? 0 : CameraMode+1;
	MatchUIRevision++;
}

void AFootballMatchManager::SetCameraMode(int32 Mode)
{
	CameraMode = FMath::Clamp(Mode, 0, 26);
	MatchUIRevision++;
}

void AFootballMatchManager::ToggleControlModeInMatch()
{
	SimWorld.SetHumanControl(!SimWorld.Config.bHumanControlsHome);
	MatchUIRevision++;
}

void AFootballMatchManager::SetMatchDifficulty(EAIDifficulty NewDiff)
{
	SimWorld.SetDifficulty(static_cast<int32>(NewDiff));
	if (UYFootballGameInstance* GI = Cast<UYFootballGameInstance>(GetGameInstance()))
	{
        if (!bTrainingSandbox) GI->SelectedDifficulty = NewDiff;
    }
	MatchUIRevision++;
}

bool AFootballMatchManager::IsOwnedIdxPendingIn(int32 OwnedIdx) const
{
	for (const auto& R : SimWorld.PendingHomeSubs)
	{
		if (R.BenchOwnedIdx == OwnedIdx) return true;
	}
	return false;
}

FString AFootballMatchManager::GetPendingInNameForSlot(int32 SlotIdx) const
{
	for (const auto& R : SimWorld.PendingHomeSubs)
	{
		if (R.SlotIdx == SlotIdx) return UTF8_TO_TCHAR(R.InProfile.Name.c_str());
	}
	return FString();
}

bool AFootballMatchManager::QueueHomeSub(int32 SlotIdx, int32 BenchOwnedIdx, FString& OutError)
{
	UYFootballGameInstance* GI = Cast<UYFootballGameInstance>(GetGameInstance());
	if (!GI || !GI->OwnedPlayers.IsValidIndex(BenchOwnedIdx))
	{
		OutError = TEXT("无效的替补球员");
		return false;
	}
	if (!LiveBenchOwnedIdx.Contains(BenchOwnedIdx))
	{
		OutError = TEXT("仅可从替补席换人（无法调用更衣室）");
		return false;
	}
	if (LiveSubbedOutOwnedIdx.Contains(BenchOwnedIdx))
	{
		OutError = TEXT("已被换下的球员无法再次登场");
		return false;
	}

	FFootballPlayerCard Card = GI->OwnedPlayers[BenchOwnedIdx];
	YFTeamSpirit::ApplySpiritsToStats(Card.Stats, GI->ClubSpiritState);
	YSim::FSimPlayerProfile Prof = CardToSimProfile(Card);
    if (LiveSlots.IsValidIndex(SlotIdx)) YFMatchPlan::InSlot(Prof, Card, LiveSlots[SlotIdx], GI->GetActiveCoach());
    if (!bTrainingSandbox) ApplyLineupBonus(Prof, KickoffChemistry);
    std::string ErrUtf8;
	const float StartStam = FMath::Clamp(Card.Energy > 1.f ? Card.Energy : 100.f, 55.f, 100.f);
	if (!SimWorld.QueueHomeSubstitution(SlotIdx, Prof, StartStam, BenchOwnedIdx, ErrUtf8))
	{
		OutError = UTF8_TO_TCHAR(ErrUtf8.c_str());
		return false;
	}
	MatchUIRevision++;
	return true;
}

bool AFootballMatchManager::CancelHomeSub(int32 SlotIdx)
{
	const bool bOk = SimWorld.CancelHomeSubstitution(SlotIdx);
	if (bOk) MatchUIRevision++;
	return bOk;
}

void AFootballMatchManager::SetLiveFormation(EFormationPreset Preset)
{
    const auto* GI = Cast<UYFootballGameInstance>(GetGameInstance());
    if (!GI || LiveSlotOwnedIdx.Num() != 11) return;
    const auto Board = Preset == GI->ActiveFormation && GI->SquadSlots.Num() == 11
                           ? GI->SquadSlots
                           : YFTactics::GetFormationPresetSlots(Preset);
    // Assign roles to the eleven existing actors. Keep substitution, card
    // and match-stat identities intact, including the gap left by a red card.
    TArray<FFootballPlayerCard> Cards;
    for (int32 Idx : LiveSlotOwnedIdx)
    {
        if (!GI->OwnedPlayers.IsValidIndex(Idx)) return;
        Cards.Add(GI->OwnedPlayers[Idx]);
    }
    const auto Map = YFMatchPlan::Select(Cards, Board, &LiveSlots);
    if (Map.Player[0] != 0 || Board.Num() != 11) return;
    LiveFormation = Preset;
    for (int32 S = 0; S < 11; ++S) LiveSlots[Map.Player[S]] = Board[S];
    ApplyLiveTactics();
}

void AFootballMatchManager::ApplyLiveTactics()
{
    auto* GI = Cast<UYFootballGameInstance>(GetGameInstance());
    if (!GI || LiveSlots.Num() != 11) return;
    const FCoachInfo Coach = GI->GetActiveCoach();
    if (!bTrainingSandbox) GI->Tactics = LiveTactics;
    TArray<int32> OnPitch = LiveSlotOwnedIdx;
    std::vector<std::pair<float, float>> Anchors;
    std::vector<std::string> SlotPos;
    for (int32 I = 0; I < 11; ++I)
    {
        const auto& Slot = LiveSlots[I];
        Anchors.emplace_back(Slot.NormX, Slot.NormY);
        SlotPos.emplace_back(TCHAR_TO_UTF8(*Slot.Pos));
        auto& Player = SimWorld.Players[I];
        if (!OnPitch.IsValidIndex(I)) continue;
        if (Player.bSentOff)
        {
            OnPitch[I] = -1;
            continue;
        }
        auto Update = [&](int32 Idx, YSim::FSimPlayerProfile& Profile)
        {
            if (!GI->OwnedPlayers.IsValidIndex(Idx)) return;
            auto Card = GI->OwnedPlayers[Idx];
            YFTeamSpirit::ApplySpiritsToStats(Card.Stats, GI->ClubSpiritState);
            YFMatchPlan::InSlot(Profile, Card, Slot, Coach);
        };
        Update(OnPitch[I], Player.Profile);
        if (Player.StatIdx >= 0 && Player.StatIdx < int32(SimWorld.PlayerStats.size()))
            SimWorld.PlayerStats[Player.StatIdx].OVR = Player.Profile.OVR;
        for (auto& Sub : SimWorld.PendingHomeSubs)
            if (Sub.SlotIdx == I) Update(Sub.BenchOwnedIdx, Sub.InProfile);
    }
    const auto Bal = YFTactics::EvaluateLineBalance(GI->OwnedPlayers, OnPitch, LiveSlots, Coach);
    SimWorld.Config.HomeAttackFactor = Bal.AttackFactor;
    SimWorld.Config.HomeMidfieldFactor = Bal.MidfieldFactor;
    SimWorld.Config.HomeDefenseFactor = Bal.DefenseFactor;
    SimWorld.Config.Tactics[0] = YFMatchPlan::Instructions(Coach, LiveTactics);
    SimWorld.UpdateHomeAnchors(Anchors, SlotPos);
    MatchUIRevision++;
}

void AFootballMatchManager::ResumeSecondHalfWithFade()
{
	if (CurrentMode != EAppViewMode::Live3DMatch || SimWorld.Phase != YSim::EMatchPhase::HalfTime) return;
	bMatchPaused = false;
	SimWorld.ResumeSecondHalf();
    if (!SimWorld.CompletedSubEvents.empty()) ApplyPendingSubsAndSyncActors();
    MatchUIRevision++;
}

bool AFootballMatchManager::GetActiveSubBanner(FSubBannerDisplay& OutBanner) const
{
	if (SubBannerQueue.Num() == 0) return false;
	OutBanner = SubBannerQueue[0];
	return true;
}

void AFootballMatchManager::DebugPushSubBanner(const FString& OutName, const FString& InName, int32 Minute)
{
	FSubBannerDisplay D;
	D.OutName = OutName;
	D.InName = InName;
	D.Minute = Minute;
	D.TotalSec = 3.0f;
	D.RemainingSec = 3.0f;
	SubBannerQueue.Add(D);
	MatchUIRevision++;
}

void AFootballMatchManager::ApplyPendingSubsAndSyncActors()
{
	UYFootballGameInstance* GI = Cast<UYFootballGameInstance>(GetGameInstance());
	const FFootballClubInfo HomeClub = GI ? GI->GetClubById(GI->UserClubNumericId > 0 ? GI->UserClubNumericId : 1) : FFootballClubInfo();
	// SimCore owns the transaction. Its event survives until the renderer has
    // synchronized the actual bench, kit, body, tactical role and notification.
    for (const auto& Ev : SimWorld.CompletedSubEvents)
	{
		if (LiveSlotOwnedIdx.IsValidIndex(Ev.SlotIdx))
		{
			const int32 OutOwned = LiveSlotOwnedIdx[Ev.SlotIdx];
			if (OutOwned >= 0 && !LiveSubbedOutOwnedIdx.Contains(OutOwned))
			{
				LiveSubbedOutOwnedIdx.Add(OutOwned);
			}
			if (Ev.BenchOwnedIdx >= 0)
            {
                LiveSlotOwnedIdx[Ev.SlotIdx] = Ev.BenchOwnedIdx;
                LiveBenchOwnedIdx.Remove(Ev.BenchOwnedIdx);
            }
		}
		if (PlayerActors.IsValidIndex(Ev.SlotIdx) && PlayerActors[Ev.SlotIdx])
		{
			const YSim::FSimPlayer& SP = SimWorld.Players[Ev.SlotIdx];
			PlayerActors[Ev.SlotIdx]->ConfigureAppearance(
				0, SP.Profile.bIsGK, SP.Profile.HeightM, SP.Profile.WeightKg,
				HomeClub.PrimaryColor, HomeClub.SecondaryColor);
			PlayerActors[Ev.SlotIdx]->SyncFromSim(SP, false, false, 0.016f);
		}
		FSubBannerDisplay D;
		D.OutName = UTF8_TO_TCHAR(Ev.OutName.c_str());
		D.InName = UTF8_TO_TCHAR(Ev.InName.c_str());
		D.Minute = Ev.Minute;
        D.AddedSeconds = Ev.AddedSeconds;
		D.TotalSec = 3.0f;
		D.RemainingSec = 3.0f;
		SubBannerQueue.Add(D);
	}
    if (!SimWorld.CompletedSubEvents.empty()) ApplyLiveTactics();
    SimWorld.CompletedSubEvents.clear();
    MatchUIRevision++;
}

void AFootballMatchManager::StepSubTransitionAndBanners(float DeltaTime)
{
	// Sequential 3.0-second top-center substitution banners (only tick while not paused)
	if (!bMatchPaused && SubBannerQueue.Num() > 0 && !IsSubTransitionActive() && SimWorld.Phase!=YSim::EMatchPhase::HalfTime)
	{
        auto& Change=SubBannerQueue[0];
        if (!Change.Announced)
        {
#if YF_STADIUM_SPEECH
            if (GEngine && GetWorld()->AllowAudioPlayback() && !FParse::Param(FCommandLine::Get(),TEXT("nosound")))
            {
                if (auto* Speech=GEngine->GetEngineSubsystem<UTextToSpeechEngineSubsystem>())
                {
                    static const FName PA(TEXT("MatchSubstitution"));
                    if (!Speech->DoesChannelExist(PA)) Speech->AddDefaultChannel(PA);
                    if (Speech->DoesChannelExist(PA))
                    {
                        if (!Speech->IsChannelActive(PA)) Speech->ActivateChannel(PA);
                        // Don't interrupt the names in a multiple substitution.
                        if (Speech->IsSpeakingOnChannel(PA)) return;
                        Speech->SetVolumeOnChannel(PA,.45f);
                        Speech->SpeakOnChannel(PA,FString::Printf(TEXT("换人，%s 下场，%s 上场。"),*Change.OutName,*Change.InName));
#if WITH_EDITOR
                        UE_LOG(LogTemp,Display,TEXT("Sub46 speech active=%d speaking=%d"),
                               int(Speech->IsChannelActive(PA)),int(Speech->IsSpeakingOnChannel(PA)));
#endif
                    }
                }
            }
#endif
            Change.Announced=true;
            UE_LOG(LogTemp,Display,TEXT("Sub46 on air %s -> %s"),*Change.OutName,*Change.InName);
        }
        Change.RemainingSec -= DeltaTime;
		if (SubBannerQueue[0].RemainingSec <= 0.f)
		{
			SubBannerQueue.RemoveAt(0);
			MatchUIRevision++;
		}
	}

}

void AFootballMatchManager::AddHubOrbit(float DeltaYaw, float DeltaPitch, float DeltaZoom)
{
	HubOrbitAngle += DeltaYaw;
	HubOrbitHeight = FMath::Clamp(HubOrbitHeight + DeltaPitch, 2600.f, 12800.f);
	HubOrbitDist = FMath::Clamp(HubOrbitDist + DeltaZoom, 8200.f, 24000.f);
}

void AFootballMatchManager::AddAcademyOrbit(float DeltaYaw, float DeltaZoom)
{
	AcademyOrbitYaw += DeltaYaw;
	AcademyOrbitDist = FMath::Clamp(AcademyOrbitDist + DeltaZoom, 4200.f, 22000.f);
}

void AFootballMatchManager::SetHumanInput(const YSim::FPlayerInputCmd& Cmd)
{
	PendingHumanCmd = Cmd;
}

AFootballPlayerActor* AFootballMatchManager::AthleteAt(int I) const {return PlayerActors.IsValidIndex(I)?PlayerActors[I].Get():nullptr;}
#if WITH_EDITOR
#include "Match3D/GoalReview.inl"
#include "Match3D/MatchReview46.inl"
#endif
void AFootballMatchManager::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if(FieldOfficial && CurrentMode!=EAppViewMode::Live3DMatch && !FieldOfficial->IsHidden()){
        FieldOfficial->SetActorHiddenInGame(true);
        PresentedSequence=-1;
    }
    const bool Ready=UpdateVenue();
#if WITH_EDITOR
    if(FParse::Param(FCommandLine::Get(),TEXT("GoalReview")))
    {
        if(Ready) ReviewGoals();
        return;
    }
#endif
    if (!Ready && CurrentMode == EAppViewMode::Live3DMatch) return;

	if (CurrentMode == EAppViewMode::GachaShowcase)
	{
		if (GachaStageActor) GachaStageActor->TickSequence(DeltaTime);
		return;
	}

	if (CurrentMode == EAppViewMode::TrainingPenalty)
	{
		TickTrainingPenalty(DeltaTime);
		UpdateCamera(DeltaTime);
		return;
	}
	if (CurrentMode == EAppViewMode::TrainingCorner)
	{
		TickTrainingCorner(DeltaTime);
		UpdateCamera(DeltaTime);
		return;
	}

	if (CurrentMode == EAppViewMode::Live3DMatch)
	{
		StepSubTransitionAndBanners(DeltaTime);

		if (!bMatchPaused)
        {
            {
                if(SurfaceSky.IsValid()) SimWorld.SetSurface(SurfaceSky->SurfaceWater(),SurfaceSky->SurfaceSnow());
				const auto GoalsBefore = SimWorld.HomeGoals;
				if (WalkOn>0) WalkOn=FMath::Max(0.f,WalkOn-DeltaTime);
				else SimWorld.Step(DeltaTime, PendingHumanCmd);
                // The south stand tunnel in Old Trafford is off-centre.
                PeriodPresentation.Update(SimWorld,DeltaTime,
                    YSim::Vec3(FixtureVenue==TEXT("old_trafford")?-42.f:0.f,38.f,0.f));
                if (!SimWorld.CompletedSubEvents.empty()) ApplyPendingSubsAndSyncActors();
                if (CameraMode>=5 && SimWorld.Players[CameraMode-5].bSentOff) SetCameraMode(0);
#if WITH_EDITOR
                if (bTraceTactics)
                {
                    TacticSampleAge += DeltaTime;
                    const bool End = SimWorld.Phase == YSim::EMatchPhase::FullTime;
                    if (TacticSampleAge >= .1f || End)
                    {
                        TacticSampleAge = FMath::Fmod(TacticSampleAge, .1f);
                        const auto Sample = YSim::Observer::Sample(SimWorld);
                        UE_LOG(LogTemp, Display, TEXT("YFAI44 frame %s"), UTF8_TO_TCHAR(Sample.c_str()));
                        if (End) bTraceTactics = false;
                    }
                }
#endif
                if (SimWorld.HomeGoals > GoalsBefore)
                    if (auto* Sky=Cast<AMatchdayAtmosphere>(UGameplayStatics::GetActorOfClass(this,AMatchdayAtmosphere::StaticClass())))
						Sky->CelebrateGoal();
			}

			// Reset single-frame edge buttons after stepping
			PendingHumanCmd.bPassPressed = false;
			PendingHumanCmd.bThroughPressed = false;
			PendingHumanCmd.bShootPressed = false;
			PendingHumanCmd.bLobPressed = false;
			PendingHumanCmd.bSkillPressed = false;
			PendingHumanCmd.bTacklePressed = false;
			PendingHumanCmd.bSwitchPressed = false;

			int SkillActor=INDEX_NONE;
            const FVector PreviousDisplay=BallActor?BallActor->GetActorLocation():FVector::ZeroVector;
            if (BallActor)
			{
				// The 60 Hz solver can advance multiple steps before the next display frame.
				// Pair the marker pose with its ball snapshot once, leaving simulation untouched.
				auto Visual=SimWorld.Ball;
				for(int I=0;I<22;++I)
				{
					const auto& Kicker=SimWorld.Players[I];
					if(RenderedStrike[I]!=Kicker.StrikeSerial && SimWorld.Ball.LastTouchPlayerIdx==I)
						Visual.Pos=Kicker.ContactBall;
					RenderedStrike[I]=Kicker.StrikeSerial;
                    // Show skipped 60 Hz contact samples once. Never rewind a turnover.
                    if(RenderedSkill[I]!=Kicker.SkillTouches && Kicker.SkillTimer>0 &&
                       SimWorld.Ball.LastTouchPlayerIdx==I && Kicker.SkillFrame>=Kicker.SkillTouchFrame &&
                       Kicker.SkillFrame-Kicker.SkillTouchFrame<=3 &&
                       (SimWorld.Ball.OwnerIdx==I || (Kicker.ActiveSkillType==3 && SimWorld.Ball.OwnerIdx<0))){
                        SkillActor=I;
                        Visual.Pos=Kicker.SkillContact;
                    }
                    RenderedSkill[I]=Kicker.SkillTouches;
				}
				if (PeriodPresentation.Active())
                    BallActor->SyncFromSim(PeriodPresentation.Flight.Ball,DeltaTime,&PeriodPresentation.Flight.Net);
                else
                    BallActor->SyncFromSim(SimWorld.GoalNet.End ? SimWorld.Ball : Visual, DeltaTime, &SimWorld.GoalNet);
			}

			for (int32 i = 0; i < 22 && i < PlayerActors.Num(); ++i)
			{
				if (PlayerActors[i])
				{
					PlayerActors[i]->SetActorHiddenInGame(SimWorld.Players[i].bSentOff);
					if (!SimWorld.Players[i].bSentOff)
					{
						const bool bHumanCtrl = SimWorld.Config.bHumanControlsHome && (i == SimWorld.HumanControlledIdx);
						const bool bHasBall = (i == SimWorld.Ball.OwnerIdx);
						PlayerActors[i]->ObserveMatch(SimWorld,i,DeltaTime,PreviousDisplay);
                        if (PeriodPresentation.Active())
                        {
                            PlayerActors[i]->LiveBall=FVector::ZeroVector;
                            PlayerActors[i]->SyncFromSim(PeriodPresentation.Actors[i],false,false,DeltaTime);
                            continue;
                        }
						if(i==SkillActor){
                            auto Sample=SimWorld.Players[i];
                            Sample.Pos=Sample.SkillPlant;
                            Sample.FacingYawRad=Sample.SkillTouchYaw;
                            Sample.SkillFrame=Sample.SkillTouchFrame;
                            PlayerActors[i]->LiveBall=FVector(Sample.SkillContact.X,Sample.SkillContact.Y,Sample.SkillContact.Z)*100.;
                            PlayerActors[i]->SyncFromSim(Sample,bHumanCtrl,bHasBall,DeltaTime);
                            continue;
                        }
                        PlayerActors[i]->LiveBall=FVector(SimWorld.Ball.Pos.X,SimWorld.Ball.Pos.Y,SimWorld.Ball.Pos.Z)*100.;
						PlayerActors[i]->SyncFromSim(SimWorld.Players[i], bHumanCtrl, bHasBall, DeltaTime);
                        FVector DisplayPosition;
                        if(!SimWorld.GoalNet.End && BallActor && PlayerActors[i]->PresentationBall(DisplayPosition))
                            BallActor->SetActorLocation(DisplayPosition);
					}
				}
			}
            PresentOfficial(DeltaTime);
		}
	}

	UpdateCamera(DeltaTime);
#if WITH_EDITOR
	if (FParse::Param(FCommandLine::Get(),TEXT("BernReview"))) ReviewBernabeu();
    if (CurrentMode==EAppViewMode::Live3DMatch && FParse::Param(FCommandLine::Get(),TEXT("Match46"))
        && FParse::Param(FCommandLine::Get(),TEXT("YFUseStarterDB"))) ReviewMatch46();
#endif
}

void AFootballMatchManager::UpdateCamera(float DeltaTime)
{
	if (!MainCameraActor) return;

	FVector DesiredLoc = SmoothCamLoc;
	FVector DesiredLook = SmoothCamLook;
    float HorizontalFov = CurrentMode==EAppViewMode::TrainingCorner ? 70.f : 48.f;
    bool Cut=false;

	if (CurrentMode == EAppViewMode::HubStadiumVista)
	{
		if (bHubAutoOrbit)
		{
			HubOrbitAngle += DeltaTime * 3.8f;
		}
		const float Rad = FMath::DegreesToRadians(HubOrbitAngle);
		// Sweeping aerial showcase of Old Trafford, East Forecourt, Bridgewater Canal & Trafford Park!
		DesiredLoc = FVector(FMath::Cos(Rad) * HubOrbitDist, FMath::Sin(Rad) * (HubOrbitDist * 0.88f), HubOrbitHeight);
		DesiredLook = FVector(1200.f, 400.f, 800.f);
		if (VenueLevel)
		{
			DesiredLoc = FVector(FMath::Cos(Rad) * (HubOrbitDist+18000), FMath::Sin(Rad) * (HubOrbitDist+18000), HubOrbitHeight+10100);
			DesiredLook = FVector(0,0,2800);
		}
	}
	else if (CurrentMode == EAppViewMode::YouthAcademy3D)
	{
		const FVector Center = AcademyWorldOffset + FVector(1200.f, -200.f, 400.f);
		const float Rad = FMath::DegreesToRadians(AcademyOrbitYaw);
		DesiredLoc = Center + FVector(FMath::Cos(Rad) * AcademyOrbitDist, FMath::Sin(Rad) * AcademyOrbitDist, AcademyOrbitDist * 0.52f);
		DesiredLook = Center;
	}
	else if (CurrentMode == EAppViewMode::TrainingPenalty)
	{
		DesiredLoc = PenaltyDrill.bUserAttacks ? FVector(3120.f, 0.f, 208.f) : FVector(3080.f, 0.f, 232.f);
		DesiredLook = FVector(5250.f, 0.f, 15.f);
	}
	else if (CurrentMode == EAppViewMode::TrainingCorner)
	{
		const float SideSign = CornerDrill.bLeftCorner ? -1.f : 1.f;
		if (CornerDrill.Phase == EDrillPhase::Ready)
		{
			// Behind corner flag looking across full flag pole + full taker + penalty box + goal mouth
			DesiredLoc = FVector(5440.f, SideSign * 4280.f, 320.f);
			DesiredLook = FVector(4720.f, SideSign * 400.f, 95.f);
		}
		else
		{
			const FVector BallUE(CornerSimWorld.Ball.Pos.X * 100.f, CornerSimWorld.Ball.Pos.Y * 100.f, CornerSimWorld.Ball.Pos.Z * 100.f);
			DesiredLoc = FVector(5220.f, SideSign * 3650.f, 680.f);
			DesiredLook = FVector(FMath::Clamp(BallUE.X, 3400.f, 5250.f), FMath::Clamp(BallUE.Y * 0.35f, -700.f, 700.f), 130.f);
		}
	}
    else if (CurrentMode==EAppViewMode::Live3DMatch)
    {
        // Continue the same shot until opaque. In particular don't follow a
        // dead ball into the crowd, or show the new setup during a dissolve.
        if ((SimWorld.Reacting() || PeriodPresentation.Active()) && LastCamera!=-1) return;
        int32 Width=0, Height=0;
        if (auto* PC=GetWorld()->GetFirstPlayerController()) PC->GetViewportSize(Width,Height);
        const float Aspect=Height>0 && Width>0 ? float(Width)/Height : 16.f/9.f;
        const bool Penalty=(SimWorld.bIsPenaltyKick && SimWorld.Phase==YSim::EMatchPhase::SetPiece)
            || SimWorld.PenaltyViewTicks>0;
        const int32 Mode=Penalty ? -2 : CameraMode;
        Cut=LastCut!=SimWorld.RestartSerial || LastCamera!=Mode;
        LastCut=SimWorld.RestartSerial;
        LastCamera=Mode;
        PenaltyCamera=Penalty;
        auto View=YSim::MatchView(SimWorld,Mode,Aspect);
        if (WalkOn>0.f && Mode==0)
        {
            const auto Wide=YSim::MatchView(SimWorld,27,Aspect);
            const float Weight=FMath::SmoothStep(.02f,1.84f,WalkOn);
            View.Eye=View.Eye+(Wide.Eye-View.Eye)*Weight;
            View.Aim=View.Aim+(Wide.Aim-View.Aim)*Weight;
            View.Fov=FMath::Lerp(View.Fov,Wide.Fov,Weight);
        }
        DesiredLoc=FVector(View.Eye.X,View.Eye.Y,View.Eye.Z)*100.;
        DesiredLook=FVector(View.Aim.X,View.Aim.Y,View.Aim.Z)*100.;
        HorizontalFov=View.Fov;
    }

	// Walk down from the high corner, keeping both launch lanes in the wide view.
    if (CurrentMode==EAppViewMode::Live3DMatch && WalkOn>0)
    {
        const float Blend=FMath::SmoothStep(0.f,3.8f,WalkOn);
        DesiredLoc=FMath::Lerp(DesiredLoc,FVector(-4560,2910,2730),Blend);
        DesiredLook=FMath::Lerp(DesiredLook,FVector(1000,-620,540),Blend);
    }
    const bool NearBall=CameraMode==4 && !PenaltyCamera && CurrentMode==EAppViewMode::Live3DMatch;
    if (auto* Lens=MainCameraActor->GetCameraComponent())
    {
        Lens->PostProcessSettings.bOverride_MotionBlurAmount=NearBall;
        if (NearBall) Lens->PostProcessSettings.MotionBlurAmount=.035f;
        Lens->bConstrainAspectRatio=false;
        Lens->bOverrideAspectRatioAxisConstraint=true;
        Lens->AspectRatioAxisConstraint=EAspectRatioAxisConstraint::AspectRatio_MaintainXFOV;
        const bool Zoom=CurrentMode==EAppViewMode::Live3DMatch && !Cut && CameraMode==0 && !PenaltyCamera;
        Lens->FieldOfView=Zoom ? FMath::Lerp(Lens->FieldOfView,HorizontalFov,1.f-FMath::Exp(-6.f*DeltaTime)) : HorizontalFov;
    }
    const float RailSpeed=WalkOn>1.8f?3.f:WalkOn>0.f?6.f:
        4.2f+5.8f*FMath::SmoothStep(8.f,33.f,SimWorld.Ball.Pos.Y);
    const float Speed=NearBall?16.f:CameraMode>=5?8.f:CameraMode==0?RailSpeed:5.5f;
    const float Alpha=Cut?1.f:1.f-FMath::Exp(-DeltaTime*Speed);
	SmoothCamLoc = FMath::Lerp(SmoothCamLoc, DesiredLoc, Alpha);
	SmoothCamLook = FMath::Lerp(SmoothCamLook, DesiredLook, Alpha);
    if (NearBall && WalkOn<=0.f)
    {
        // Limit lag to keep a fast shot in view even on a sudden change of possession.
        SmoothCamLoc=DesiredLoc+(SmoothCamLoc-DesiredLoc).GetClampedToMaxSize(52.);
        SmoothCamLook=DesiredLook+(SmoothCamLook-DesiredLook).GetClampedToMaxSize(18.);
    }

	MainCameraActor->SetActorLocation(SmoothCamLoc);
	MainCameraActor->SetActorRotation((SmoothCamLook - SmoothCamLoc).Rotation());
}
