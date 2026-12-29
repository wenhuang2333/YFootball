#pragma once
#include <memory>
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SimCore/PeriodPresentation.h"
#include "SimCore/MatchTracking.h"
#include "SimCore/PolicyValue.h"
#include "SimCore/TrainingDrillCore.h"
#include "Data/FootballTypes.h"
#include "Data/LineupChemistry.h"
#include "PlayerContactStage.h"
#include "Match3D/MatchStrip.h"
#include "FootballMatchManager.generated.h"
class AFootballPitchActor;
class AFootballBallActor;
class AFootballPlayerActor;
class AYouthAcademyActor;
class AFootballGachaStageActor;
class ACameraActor;
class UYFootballGameInstance;

UENUM(BlueprintType)
enum class EAppViewMode : uint8
{
	HubStadiumVista = 0, // 2D Management Hub hovering over live 3D Stadium showcase
	YouthAcademy3D  = 1, // Interactive 3D Youth Academy sandbox + right/bottom UI
	Live3DMatch     = 2, // Full real-time 60Hz 11v11 match (Human-vs-AI or Coach-Sim)
	GachaShowcase   = 3, // Cinematic 3D ball-draw & player card reveal stage
	TrainingPenalty = 4, // Isolated 3D Penalty Drill sandbox
	TrainingCorner  = 5, // Isolated 3D Corner Drill sandbox
	VenueTour       = 6
};

UENUM(BlueprintType)
enum class ESubFadePhase : uint8
{
	None      = 0,
	FadingOut = 1,
	HoldBlack = 2,
	FadingIn  = 3
};

struct FSubBannerDisplay
{
    int32 OutNumber=0, InNumber=0;
	FString OutName;
	FString InName;
    FString OutVoice, InVoice;
	int32 Minute = 0;
    int32 AddedSeconds = 0;
	float RemainingSec = 0.f;
	float TotalSec = 3.0f;
    bool Announced = false;
};

enum class EDrillPhase : uint8
{
	Ready   = 0,
	RunUp   = 1,
	Flight  = 2,
	Settled = 3
};

struct FPenaltyDrillRuntime
{
	bool bActive = false;
	bool bUserAttacks = true;
	bool bUserStartsFirst = true;
	bool bShootoutMode = false;
	EDrillPhase Phase = EDrillPhase::Ready;
	float PhaseTimer = 0.f;
	float FlightClock = 0.f;          // Monotonic timer across Flight -> Settled (prevents double GK dive!)
	float SettledWaitSec = 0.f;       // Counts up while Settled before auto-advancing
	float AutoNextDelaySec = 2.8f;    // Hold duration after kick settles before next round
	int32 AttemptCount = 0;
	int32 GoalsCount = 0;
	int32 SavesCount = 0;
	int32 SpillCount = 0;
	int32 MissCount = 0;
	int32 Side = 0; // 0=user team, 1=opp team (in shootout)
	bool bHasLastSwipe = false;
	YDrill::FPenaltySwipeResult LastSwipe;
	YDrill::FPenaltyShotResolution LastRes;
    YSim::FGoalFlight Finish;
	Shootout27::Series ShootoutScore;
	TArray<bool> ShootoutMarks[2];
	FLinearColor AttKit = FLinearColor(0.85f, 0.14f, 0.16f, 1.f); // User club kit
	FLinearColor DefKit = FLinearColor(0.12f, 0.34f, 0.85f, 1.f); // Opponent club kit
	TArray<FFootballPlayerCard> UserSquad;
	TArray<FFootballPlayerCard> OppSquad;
	int32 InitialUserTaker = 0, InitialOppTaker = 0;
	int32 UserTakerIdx = 0;
	int32 UserKeeperIdx = 0;
	int32 OppTakerIdx = 0;
	int32 OppKeeperIdx = 0;
	FString TakerName;
	FString KeeperName;
	FFootballPlayerCard TakerCard;
	FFootballPlayerCard KeeperCard;
	YSim::FSimPlayerProfile TakerProf;
	YSim::FSimPlayerProfile KeeperProf;
	FString LastHeadlineCN;
	FString LastDetailCN;
};

struct FCornerDrillRuntime
{
	bool bActive = false;
	bool bLeftCorner = true;
	EDrillPhase Phase = EDrillPhase::Ready;
	float PhaseTimer = 0.f;
	float SettledWaitSec = 0.f;
	float AutoNextDelaySec = 2.8f;
	float DefHoldSec = 0.f;
	int32 TakerSlotIdx = 7;
	int32 AttemptCount = 0;
	int32 DoubleNegCount = 0;
	int32 GoalCount = 0;
	int32 ClearCount = 0;
	bool bHasPlan = false;
	YDrill::FCornerDeliveryPlan Plan;
	FLinearColor AttKit = FLinearColor(0.85f, 0.14f, 0.16f, 1.f);
	FLinearColor DefKit = FLinearColor(0.12f, 0.34f, 0.85f, 1.f);
	FString TakerName;
	FString OutcomeCN;
	FString DetailCN;
	int32 ShotsBefore = 0;
	int32 ClearsBefore = 0;
	int32 GoalsBefore = 0;
	bool bInitialKickReleased = false;
	TArray<FVector> ActualTrailSamples;
};

UCLASS()
class YFOOTBALL2027UNREAL_API AFootballMatchManager : public AActor
{
	GENERATED_BODY()

public:
    AFootballPlayerActor* AthleteAt(int I) const;
    TWeakObjectPtr<class AMatchdayAtmosphere> SurfaceSky;
    uint32 RenderedStrike[22]{};
    uint32 RenderedSkill[22]{};
	AFootballMatchManager();
	virtual ~AFootballMatchManager() override;
	virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaTime) override;

	// ---- Mode Switching ----
	void EnterHubMode();
    bool EnterTour(bool Academy,const FString& Destination=FString());
    bool BeginFilm(const FString& Id);
    FString FlightFrom, FlightTo;
    void StartFlight(const FString& From,const FString& To);
    bool AdvanceFlight(bool Ready,float Dt);
    TWeakObjectPtr<class ULevelStreamingDynamic> DepartingGround;
    TArray<FName> FlightPackages;
    bool HiddenDuringStream=false;
    void CoverStream(bool Hide);
    float FlightProgress=0.f;
    void ExitTour();
    TSharedPtr<struct FVenueTour> GetTour() const { return Tour; }
	void EnterAcademy3DMode();
	void StartLiveMatch(bool bHumanControlsHome, bool ExtraTimeIfDraw = false, bool ShootoutIfDraw = false, bool ExtraTimeSubstitution = false);
	void StartTrainingAttackMatch(
		const TArray<FFootballPlayerCard>& OppXI,
		const TArray<FSquadSlotConfig>& OppSlots,
		int32 OppCoachId,
		EAIDifficulty Diff,
		int32 DurationMin,
		const FString& OppName,
		const FLinearColor& OppKitColor);
	bool IsTrainingSandbox() const { return bTrainingSandbox; }
	void EndMatchAndReturnToHub(bool bCommitResult);
    void ForfeitMatch();

	// ---- Isolated Training Drills (Penalty & Corner — zero GI/save mutation!) ----
	void EnterTrainingPenalty(
		const TArray<FFootballPlayerCard>& UserSquad,
		const TArray<FFootballPlayerCard>& OppSquad,
		int32 UserTakerIdx,
		int32 UserKeeperIdx,
		int32 OppTakerIdx,
		int32 OppKeeperIdx,
		bool bUserAttacks,
		bool bShootoutMode,
		const FLinearColor& UserKit,
		const FLinearColor& OppKit);
	void SubmitPenaltyUserSwipe(const YDrill::FPenaltySwipeResult& Swipe);
	void ResetPenaltyDrillKick();
	void AdvancePenaltyDrillNextRound();
	void RestartPenaltyDrillShootout();
	void ExitTrainingDrill();
	const FPenaltyDrillRuntime& GetPenaltyDrillState() const { return PenaltyDrill; }

	void EnterTrainingCorner(
		const TArray<FFootballPlayerCard>& AttXI,
		const TArray<FFootballPlayerCard>& DefXI,
		int32 TakerSlotIdx,
		bool bLeftCorner,
		const FLinearColor& AttKit,
		const FLinearColor& DefKit);
	void SubmitCornerUserStroke(const std::vector<YSim::Vec3>& RawWorldPts, float HoldSec, bool bUseFacingFit = false);
	void ResetCornerDrillKick(bool bLeftCorner, int32 TakerSlotIdx);
	const FCornerDrillRuntime& GetCornerDrillState() const { return CornerDrill; }
	const YSim::FSimMatchWorld& GetCornerSimWorld() const { return CornerSimWorld; }
	void StartGachaShowcase(const TArray<FGachaPullResult>& Results);
	void AdvanceGachaShowcase();
	void SkipGachaShowcase();
	void ExitGachaShowcase();
	bool IsGachaActive() const { return CurrentMode == EAppViewMode::GachaShowcase; }
	int32 GetGachaCloseupIndex() const;
	AFootballGachaStageActor* GetGachaStage() const { return GachaStageActor; }
	void TogglePause();
	void SetPaused(bool bPaused);
    const struct FReviewGraphic* ReviewGraphic() const;
    bool ShowingReview() const;
    void SkipReview();
    void SetReviewView(int32 Role); // -1 broadcast, 0 referee, 1/2 assistants, 3 fourth
    void HoldReview();
    void RepeatReview();
    void NudgeReview(int32 Direction);
    bool ShowReplays() const { return ReplaysEnabled; }
    void ToggleReplays();
    bool IsEventFixture() const { return !FieldEventId.IsEmpty(); }
    bool ReportNeedsRetry() const { return bFieldWriteFailed; }
    bool KeyReplaysOnly() const { return bKeyReplaysOnly; }
    void CycleReplayMode()
    {
        if (ReplaysEnabled && !bKeyReplaysOnly) bKeyReplaysOnly=true;
        else { bKeyReplaysOnly=false; ToggleReplays(); }
    }
	void CycleCameraMode();
	void SetCameraMode(int32 Mode);
    void SetTrackSlot(bool Enabled);
    bool IsTrackingSlot() const { return CameraTarget.BySlot; }
    const FString& GetTrackingNotice() const { return TrackingNotice; }
    int32 ShirtAt(int32 Index) const { return Index>=0 && Index<22?MatchNumbers[Index]:0; }
	void ToggleControlModeInMatch();
    float ChargeGauge() const { return PendingHumanCmd.bCharging ? PendingHumanCmd.ChargeRatio : -1.f; }
	void SetMatchDifficulty(EAIDifficulty NewDiff);

	// ---- Substitution & Half-Time Controls ----
	bool QueueHomeSub(int32 SlotIdx, int32 BenchOwnedIdx, FString& OutError);
	bool CancelHomeSub(int32 SlotIdx);
    void ApplyLiveTactics();
    void SetLiveFormation(EFormationPreset Preset);
    EFormationPreset GetLiveFormation() const { return LiveFormation; }
    FClubTactics& GetLiveTactics() { return LiveTactics; }
    bool SelectShootoutTaker(int32 PlayerId);
    void ResumeSecondHalfWithFade();
	bool WaitingForPeriodPanel() const { return PeriodPresentation.Waiting(); }
    float GetSubFadeAlpha() const;
	bool IsSubTransitionActive() const { return GetSubFadeAlpha()>0.f; }
	bool GetActiveSubBanner(FSubBannerDisplay& OutBanner) const;
	int32 GetSubBannerQueueCount() const { return SubBannerQueue.Num(); }
	const TArray<int32>& GetLiveSlotOwnedIdx() const { return LiveSlotOwnedIdx; }
	const TArray<int32>& GetLiveBenchOwnedIdx() const { return LiveBenchOwnedIdx; }
	const TArray<int32>& GetLiveSubbedOutOwnedIdx() const { return LiveSubbedOutOwnedIdx; }
	bool IsOwnedIdxSubbedOut(int32 OwnedIdx) const { return LiveSubbedOutOwnedIdx.Contains(OwnedIdx); }
	bool IsOwnedIdxPendingIn(int32 OwnedIdx) const;
	bool IsSlotPendingSub(int32 SlotIdx) const { return SimWorld.IsSlotQueuedForSub(SlotIdx); }
	FString GetPendingInNameForSlot(int32 SlotIdx) const;
	void DebugPushSubBanner(const FString& OutName, const FString& InName, int32 Minute = 62);
	uint32 GetMatchUIRevision() const { return MatchUIRevision; }

	// Hub & Academy orbit controls (camera-only; never mutates 3D scene assets)
	void AddHubOrbit(float DeltaYaw, float DeltaPitch, float DeltaZoom);
	void ToggleHubAutoOrbit() { bHubAutoOrbit = !bHubAutoOrbit; }
	bool IsHubAutoOrbit() const { return bHubAutoOrbit; }
	void AddAcademyOrbit(float DeltaYaw, float DeltaZoom);

	// Human input push from PlayerController
	void SetHumanInput(const YSim::FPlayerInputCmd& Cmd);
    void DiscardMatchInput() { PendingHumanCmd={}; SimWorld.DiscardBufferedInput(); }

	// Accessors for Match HUD
	EAppViewMode GetViewMode() const { return CurrentMode; }
    bool IsManchesterView() const
    {
        return !VenueLevel && PresentedGround.IsEmpty() && CurrentMode!=EAppViewMode::GachaShowcase
            && (CurrentMode!=EAppViewMode::Live3DMatch || FixtureVenue==TEXT("old_trafford"));
    }
	bool IsMatchPaused() const { return bMatchPaused; }
	int32 GetCameraMode() const { return CameraMode; }
	const YSim::FSimMatchWorld& GetSimWorld() const { return SimWorld; }
	FString GetHomeClubName() const { return HomeClubName; }
	FString GetAwayClubName() const { return AwayClubName; }
	FString GetHomeClubAbbr() const { return HomeClubAbbr; }
	FString GetAwayClubAbbr() const { return AwayClubAbbr; }
	FString GetHomeClubCrest() const { return HomeClubCrest; }
	FString GetAwayClubCrest() const { return AwayClubCrest; }
	FLinearColor GetHomeKitColor() const { return HomeKitColor; }
	FLinearColor GetAwayKitColor() const { return AwayKitColor; }
	int32 GetHomeClubOVR() const { return HomeClubOVR; }
	int32 GetAwayClubOVR() const { return AwayClubOVR; }
	int32 GetActiveOpponentId() const { return ActiveOpponentId; }
	int64 EstimateLiveMatchTicketRev() const { return FieldEventId.IsEmpty() && !SimWorld.Ref.Abandoned ? CachedTicketRevEur : 0; }
	int64 EstimateLiveMatchResultBonus() const;
	float GetCachedSpiritBonusMul() const { return CachedSpiritBonusMul; }
	void PrepareMatchMetadata(int32 OpponentId);

	static const FVector AcademyWorldOffset;

private:
	friend struct FVenueTour;
    TSharedPtr<struct FVenueTour> Tour;
    void EnsureSceneActorsSpawned();
	void UpdateCamera(float DeltaTime);
	void RefreshCoachBench();
    void ApplyPendingSubsAndSyncActors();
    void SyncFieldActors(float DeltaTime);
    FName AnnouncerChannel=NAME_None;
    TWeakObjectPtr<class UAudioComponent> WhistleSource;
    FTimerHandle WhistleTimer;
    void PlayMatchWhistle(int32 Blows=1);
    void ClearMatchSignals();
	void StepSubTransitionAndBanners(float DeltaTime);
	void RefreshFinancePreviewCache();
	void TickTrainingPenalty(float DeltaTime);
	void TickTrainingCorner(float DeltaTime);
	void EnsurePlayerActorCount(int32 Count);
	void ApplyPenaltyActorsForCurrentTurn();
	YSim::FSimPlayerProfile CardToSimProfile(const FFootballPlayerCard& Card) const;
	void ClearMatchPolicy();
	void ConfigureSimPolicy(YSim::FSimMatchConfig& Cfg);
	void LogPolicyMatchSummary(const TCHAR* Reason);

	FPenaltyDrillRuntime PenaltyDrill;
	FCornerDrillRuntime CornerDrill;
	YDrill::FRng DrillRng{ 20270421u };

	EAppViewMode CurrentMode = EAppViewMode::HubStadiumVista;
	bool bMatchPaused = false;
	bool bMatchSettlementCommitted = false;
    FString FieldMatchId, FieldEventId, FieldStageId, FieldAccount;
    bool bFieldReportSaved = false, bFieldReportAttempted = false, bFieldWriteFailed = false;
    TArray<int32> KickoffOwned;
    double AnnouncerDeadline = 0.;
    YSim::FPeriodPresentation PeriodPresentation;
    YSim::FBoardPresentation BoardPresentation;
	bool bTrainingSandbox = false;
	int32 CameraMode = 0;
    YSim::FMatchTracking CameraTarget;
    FString TrackingNotice;
    float TrackingNoticeLeft=0.f;
    void FollowAppearance(float DeltaTime);
    int32 LastCamera = -1, LastCut = -1;
    bool PenaltyCamera = false;
    bool ReplaysEnabled=true, bKeyReplaysOnly=false;
    TSharedPtr<struct FFieldBroadcast> Broadcast;
    void RecordBroadcast();
    bool PresentBroadcast(float DeltaSeconds);
    void ReleaseBroadcast();
    void ReleaseFieldCast();
    bool SaveFieldResult(bool bDiagnostic);
    void ResetFieldSession();
    bool CastReleased=false;
    float HubOrbitAngle = -22.f;
	float HubOrbitDist = 15200.f;
	float HubOrbitHeight = 6800.f;
	bool bHubAutoOrbit = true;
	float AcademyOrbitYaw = -38.f;
	float AcademyOrbitDist = 13200.f;

	FString HomeClubName = TEXT("星火竞技 FC");
	FString AwayClubName = TEXT("皇家马德里");
	FString HomeClubAbbr = TEXT("SPK");
	FString AwayClubAbbr = TEXT("RMA");
	FString HomeClubCrest;
	FString AwayClubCrest;
	FLinearColor HomeKitColor = FLinearColor(0.85f, 0.14f, 0.16f, 1.f);
	FLinearColor AwayKitColor = FLinearColor(0.96f, 0.96f, 0.98f, 1.f);
	int32 HomeClubOVR = 78;
	int32 AwayClubOVR = 82;
	int32 ActiveOpponentId = 2;

	// Live lineup & substitution state
#if WITH_EDITOR
    int NetReviewFrame=0;
    void ReviewGoals();
    void ReviewMatch46();
    void ReviewReuse60();
    void ReviewShirts();
    int32 ReuseRound60=-1, ReuseTick60=0, ReuseHub60=0;
    double ReuseGC60=0.;
    TArray<TWeakObjectPtr<AActor>> PreviousCast60;
    void ReviewOfficials(int Frame);
    void ReviewFieldBroadcast();
    int Match46Frame = 0;
    double Match46Start = 0;
    // Offline cadence experiment only. Never persist thread scheduling to config.
    int PacingWindow60 = -1, PacingOriginal60 = -1;
    void RestorePacing60();
    bool bTraceTactics = false;
    float TacticSampleAge = 0;
#endif
    EFormationPreset LiveFormation = EFormationPreset::F_433;
    FClubTactics LiveTactics;
    TArray<FSquadSlotConfig> LiveSlots;
    TArray<int32> LiveSlotOwnedIdx;
    TArray<int32> LiveBenchOwnedIdx;
	TArray<int32> LiveSubbedOutOwnedIdx;
	TArray<FSubBannerDisplay> SubBannerQueue;
	uint32 MatchUIRevision = 0;

	// Cached finance estimate for Full-Time screen
	int64 CachedTicketRevEur = 0;
	float CachedSpiritBonusMul = 1.0f;

	float WalkOn=0;
    bool bOpeningPending=false;
    TWeakObjectPtr<class UAudioComponent> OpeningMusic;
    TSharedPtr<struct FVenueActivity> Activity;
    void UpdateActivity(bool Ready);
	double HalfDeadline=0.;
    YSim::FPlayerInputCmd PendingHumanCmd;

	UPROPERTY() TObjectPtr<AFootballPitchActor> PitchActor;
	UPROPERTY() TObjectPtr<AFootballBallActor> BallActor;
	UPROPERTY() TArray<TObjectPtr<AFootballPlayerActor>> PlayerActors;
    // The match officials never occupy one of the 22 roster slots.
    int32 MatchNumbers[22]{};
    TSet<int32> UsedNumbers[2];
    FMatchStrip Strips[2];
    FString MatchLabels[22];
    TMap<int32,TPair<int32,FString>> RegisteredShirts;
    TArray<FString> VisitingShirts;
    void SelectStrips(const UYFootballGameInstance& GI,const FFootballClubInfo& Home,const FFootballClubInfo& Away,bool Training);
    void RegisterShirts(const UYFootballGameInstance& GI,const TArray<FFootballPlayerCard>& Home,
        const TArray<FFootballPlayerCard>& Away,const TArray<FFootballPlayerCard>& AwayBench);
    void DressSlot(int32 Slot);
    int32 TakeShirtNumber(int32 Slot,int32 Bench=INDEX_NONE);
    void FitMatchNumbers();
    void PrepareDrillShirts(const TArray<FFootballPlayerCard>& User,const TArray<FFootballPlayerCard>& Other);
    UPROPERTY() TArray<TObjectPtr<AFootballPlayerActor>> MatchOfficials;
    bool bOfficialsReady=false;
    uint32 LastDecisionStep=0, LastWhistleCue=0;
    int32 DecisionsPresented=0;
    YSim::EMatchPhase OfficialPhase=YSim::EMatchPhase::FullTime;
    void PresentOfficial(float DeltaSeconds);
	UPROPERTY() TObjectPtr<AYouthAcademyActor> AcademyActor;
	UPROPERTY() TObjectPtr<AFootballGachaStageActor> GachaStageActor;
	UPROPERTY() TObjectPtr<ACameraActor> MainCameraActor;

	FString SelectGround(bool bFixture);
	bool UpdateVenue();
	void SetOriginalGroundVisible(bool bVisible);
	FString FixtureVenue, RequestedGround, PresentedGround;
	UPROPERTY(Transient) TObjectPtr<class ULevelStreamingDynamic> VenueLevel;
	TArray<TWeakObjectPtr<class UStaticMeshComponent>> OriginalComponents, OriginalHiddenCasters;
#if WITH_EDITOR
	int32 VenueFrame = 0;
	void ReviewBernabeu();
#endif
	FVector SmoothCamLoc = FVector(0.f, -5200.f, 2900.f);
	FVector SmoothCamLook = FVector::ZeroVector;

    // UHT emits 16-bit reflected member offsets. Keep these large, native-only
    // worlds after all UPROPERTY fields, including editor-only venue references.
    // Policy lifetime strictly exceeds SimWorld (destroyed in reverse order).
    std::unique_ptr<YSim::PolicyModelLoader::FPolicyModel> PolicyModel;
    std::unique_ptr<YSim::PolicyValue::FHybridModelPolicy> HybridPolicy;
    std::unique_ptr<YSim::PolicyValue::FAnalyticValuePolicy> AnalyticPolicy;
    FString LoadedPolicyKind = TEXT("none");
    FString LoadedPolicySimVersion = TEXT("n/a");
    FString LoadedPolicySha256 = TEXT("n/a");
    uint64 LoadedPolicyHash = 0;
    uint64 LoadedSchemaHash = 0;
    float LoadedPolicyCMax = 0.0f;
    bool bPolicyEnabledForMatch = false;
    bool bPolicySummaryLogged = false;
    YSim::FSimMatchWorld CornerSimWorld;
    YSim::FSimMatchWorld SimWorld;
    FPlayerContactStage ContactStage;
    FYFChemistryPreview KickoffChemistry;
};
