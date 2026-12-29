#pragma once

#include "CoreMinimal.h"
#include "Widgets/SWidget.h"
#include "Data/FootballTypes.h"

class UYFootballGameInstance;
class AFootballMatchManager;
class SFootballRootWidget;
struct FSlateBrush;

enum class EYFPage : uint8
{
	Hub          = 0,
	Locker       = 1,
	Squad        = 2,
	League       = 3,
	Events       = 4,
	Academy3D    = 5,
	Market            = 6,
	Finance           = 7,
	PlayerDetail      = 8,
	PlayerProgression = 9,
	GachaSettlement   = 10,
	PreMatchLineup    = 11,
	Training          = 12
};

enum class EPauseSubTab : uint8
{
	Menu     = 0,
	Squad    = 1,
	Controls = 2,
	Camera   = 3,
	Settings = 4,
	Stats    = 5
};

enum class EMatchSettlementTab : uint8
{
	Overview = 0,
	Stats    = 1,
	Events   = 2,
	Ratings  = 3,
	Finance  = 4
};

enum class ESquadDrawerMode : uint8
{
	None   = 0,
	Bench  = 1,
	Locker = 2
};

/** Shared UI view state owned by SFootballRootWidget and passed to stateless page builders */
struct FYFUIState
{
	EYFPage CurrentPage = EYFPage::Hub;
	EYFPage DetailReturnPage = EYFPage::Squad;

	// Locker filters
	FString LockerSearch;
	int32 LockerZoneFilter = -1; // -1 all, 0..3 zone
	int32 LockerStarFilter = 0;  // 0 all, 1..5
	int32 LockerSort = 0;        // 0 OVR, 1 Star, 2 Energy, 3 Value
	int32 LockerScope = 0;       // 0 all, 1 starter, 2 bench
	FString LockerSeriesFilter = TEXT("全部");
	int32 LockerPage = 0;
	int32 SelectedOwnedIdx = 0;
	int32 DetailTab = 0;         // 0 overview+radar, 1 26 stats, 2 skills, 3 career

	// Squad (eFootball vertical layout)
	int32 SelectedPitchSlot = -1;
	bool bSquadEditPositions = false;
	ESquadDrawerMode SquadDrawer = ESquadDrawerMode::None;
	bool bShowCoachModal = false;
	bool bShirtPanel = false;
	int32 ShirtSelection = INDEX_NONE;
	int32 ShirtChoice = 0;
	int32 SquadPopupOwnedIdx = -1;      // >=0 opens Player Action Modal
	int32 SquadPopupSlotIdx = -1;       // >=0 if opened from pitch slot
	int32 SquadPopupMode = 0;           // 0 menu, 1 role/pos, 2 progression buckets
	int32 DetailPlayerOwnedIdx = 0;     // Used by EYFPage::PlayerDetail
	int32 DetailPlayerSlotIdx = -1;
	int32 DetailBottomMode = 0;         // 0 attributes table, 1 skills & career
	bool bDetailHighlightCoach = true;

	// Dedicated Player Progression Draft Page
	EYFPage ProgReturnPage = EYFPage::Squad;
	int32 ProgPlayerOwnedIdx = 0;
	int32 ProgPlayerSlotIdx = -1;
	bool bProgDraftActive = false;
	bool bProgHighlightCoach = true;
	TArray<int32> ProgDraftBuckets;
	int32 ProgDraftSkillPoints = 0;
	TArray<int32> ProgBaselineBuckets;
	int32 ProgBaselineSkillPoints = 0;
	int32 ProgBaselineOVR = 0;
	FPlayerMatchStats ProgBaselineStats;

	// Hub Panorama Slide, Season Calendar, Weather Popup & Club Profile / Team Spirit Modals
	bool bHubPanoramaMode = false;
	float HubSlideProgress = 0.f;       // 0=normal 40/20/40, 1=slid off-screen panorama
	bool bShowCalendarModal = false;
	int32 CalendarViewYear = 0;
	int32 CalendarViewMonth = 0;
	bool bShowWeatherModal = false;
	bool bShowClubProfileModal = false;

	// Events
	int32 EventsTab = 0;         // 0 limited events, 1 cup bracket
	int32 SelectedEventIdx = 0;

	// Market
	int32 MarketTab = 0;         // 0 normal pool, 1 limited pool, 2 online catalog
	int32 SelectedPoolIdx = 0;
	FString CatalogQuery;
	FString CatalogSeries = TEXT("全部");
	int32 CatalogPage = 0;
	TArray<FGachaPullResult> LastGachaResults;
	bool bGachaAnimating = false;
	bool bGachaPullPending = false;
	int32 GachaCloseupIdx = -1; // -1 intro stages, 0..N-1 active player close-up

    int32 GatePrice[3]={24,42,342};
	int32 FinancePage=0, Partner=0, Term=12, Ask=0, LoanChoice=0;
    bool bReviewDeal=false;
    // Academy
	int32 SelectedAcademySlot = 0;

	// Training Sandbox (strictly in-memory snapshot; NEVER persisted!)
	int32 TrainingSubTab = 0;         // 0=Hub, 1=Attacking Match Setup
	bool bTrainOppInitialized = false;
	FString TrainOppClubName = TEXT("训练假想敌");
	FString TrainOppTeamId;
	FLinearColor TrainOppKitColor = FLinearColor(0.12f, 0.36f, 0.85f, 1.f);
	TArray<FFootballPlayerCard> TrainOppXI;
	TArray<FSquadSlotConfig> TrainOppSlots;
	int32 TrainOppCoachId = 0;
	EFormationPreset TrainOppFormation = EFormationPreset::F_433;
	int32 TrainSelectedOppSlot = 9;
	bool bTrainEditPositions = false;
	EAIDifficulty TrainDifficulty = EAIDifficulty::Medium;
	int32 TrainDurationMin = 4;
	FString TrainPoolSearch;
	int32 TrainPoolZoneFilter = -1;   // -1 all, 0..3 zone
	int32 TrainPoolStarFilter = 0;    // 0 all, 1..5
	int32 TrainPoolClubIdx = -1;      // -1 all clubs
	int32 TrainPoolSort = 0;          // 0 OVR, 1 Star, 2 Speed, 3 Shot, 4 Pass, 5 Def, 6 GK, 7 Height
	int32 TrainPoolPage = 0;
	bool bTrainPenaltyAttack = true;
	bool bTrainPenaltyShootout = false;
	int32 TrainPenaltyTakerIdx = 0;   // index into OwnedPlayers (att) or Opp/Pool (def)
	int32 TrainPenaltyKeeperIdx = 0;  // index into Opp/Pool (att) or OwnedPlayers (def)
	bool bTrainCornerLeft = true;
	int32 TrainCornerTakerSlot = 7;   // slot 1..10 in StartingXI snapshot

	// Auth Modal
	bool bShowAuthModal = false;
	bool bAuthRegisterMode = false;
	FString RegisterVenue = TEXT("old_trafford");
	FString AuthUsername;
	FString AuthPassword;
	FString AuthClubName;
	FString AuthServerUrl = TEXT("http://127.0.0.1:12344");
	FString AuthMessage;
	bool bAuthMsgIsError = false;

	// League & Club Picker Modal (after Register / unbound Login)
	bool bShowClubPickerModal = false;
    bool WorldOpen=false,ConfirmPass=false;
    FString WorldFocus;
    FVector2D MapCentre=FVector2D::ZeroVector,MapFrom=FVector2D::ZeroVector;
    double MapZoom=1.,MapFromZoom=1.;
    double ZoomStarted=0;
	FString PickerLeagueId = TEXT("113");
	FString PickerClubId, ClubSearch, PoolKey;
    TSharedPtr<struct FYFSaveBrowser> SaveBrowser;
    float SaveTimer=0;

	// Match Flow, Matchmaking, Pre-Match, Pause & Settlement UI
	bool bMatchmakingActive = false;
	bool bMatchmakingHumanControl = true;
	bool bMatchmakingFound = false;
	float MatchmakingTimer = 0.f;
	EYFPage PreMatchReturnPage = EYFPage::Hub;
	bool bPreMatchHumanControl = true;
    bool bExtraTimeIfDraw = false;
    bool bShootoutIfDraw = false;
    bool bExtraTimeSubstitution = false;
	EPauseSubTab PauseSubTab = EPauseSubTab::Menu;
	bool bPauseConfirmForfeit = false;
	bool bShowHalfTimeSquad = false;
	bool bShowMatchRadar = false;
	bool bShowMatchControlsHint = true;
	int32 SelectedSubBenchOwnedIdx = -1;
	int32 SelectedPreMatchBenchIdx = -1;
	EMatchSettlementTab SettlementTab = EMatchSettlementTab::Overview;
	int32 SelectedRatingStatIdx = -1;
	int32 RatingSortMode = 0;

	// Toast
	FString ToastMsg;
	bool bToastError = false;
};

struct FYFViewCtx
{
	UYFootballGameInstance* GI = nullptr;
	AFootballMatchManager* MatchMgr = nullptr;
	SFootballRootWidget* Root = nullptr;
	FYFUIState* State = nullptr;

	const FSlateBrush* GetCardBrush(const FString& CardFile) const;
	const FSlateBrush* GetBannerBrush(const FString& BannerFile) const;
	const FSlateBrush* GetSquadBrush(const FString& SquadFile) const;
	const FSlateBrush* GetHubBrush(const FString& HubFile) const;
	const FSlateBrush* GetCrestBrush(const FString& RelCrestPath) const;
	void Navigate(EYFPage Page) const;
	void OpenPlayerDetail(int32 OwnedIdx, int32 SlotIdx = -1) const;
	void OpenPlayerProgression(int32 OwnedIdx, int32 SlotIdx = -1) const;
	void RegisterHubWings(TSharedPtr<SWidget> LeftWing, TSharedPtr<SWidget> RightWing) const;
	void Refresh() const;
	void Toast(const FString& Msg, bool bError = false) const;
	void OpenAuth(bool bRegister = false) const;
	void StartMatch(bool bHumanControl) const;
};

TSharedRef<SWidget> YFGlobe(const FYFViewCtx& Ctx);
TSharedRef<SWidget> YFWorld(const FYFViewCtx& Ctx);
TSharedRef<SWidget> YFFlight(const FYFViewCtx& Ctx);
TSharedRef<SWidget> YFFilm(const FYFViewCtx& Ctx);
void YFOpenWorld(const FYFViewCtx& Ctx);
TSharedRef<SWidget> YFTourButton(const FYFViewCtx& Ctx,bool Campus);
TSharedRef<SWidget> YFBuildTourView(const FYFViewCtx& Ctx);
TSharedRef<SWidget> YFBuildHubView(const FYFViewCtx& Ctx);
TSharedRef<SWidget> YFBuildLockerView(const FYFViewCtx& Ctx);
TSharedRef<SWidget> YFBuildSquadView(const FYFViewCtx& Ctx);
TSharedRef<SWidget> YFBuildSquadViewEx(const FYFViewCtx& Ctx, bool bPreMatchMode);
TSharedRef<SWidget> YFBuildMatchmakingOverlay(const FYFViewCtx& Ctx);
TSharedRef<SWidget> YFBuildPreMatchView(const FYFViewCtx& Ctx);
TSharedRef<SWidget> YFBuildLiveMatchHUD(const FYFViewCtx& Ctx);
TSharedRef<SWidget> YFBuildPauseOverlay(const FYFViewCtx& Ctx);
TSharedRef<SWidget> YFBuildMatchSettlementOverlay(const FYFViewCtx& Ctx, bool bHalfTime);
TSharedRef<SWidget> YFBuildInMatchSquadPanel(const FYFViewCtx& Ctx, bool bHalfTimeContext);
TSharedRef<SWidget> YFBuildPlayerDetailView(const FYFViewCtx& Ctx);
TSharedRef<SWidget> YFBuildPlayerProgressionView(const FYFViewCtx& Ctx);
TSharedRef<SWidget> YFBuildLeagueView(const FYFViewCtx& Ctx);
TSharedRef<SWidget> YFBuildEventsView(const FYFViewCtx& Ctx);
TSharedRef<SWidget> YFBuildAcademyView(const FYFViewCtx& Ctx);
TSharedRef<SWidget> YFBuildMarketView(const FYFViewCtx& Ctx);
TSharedRef<SWidget> YFBuildGachaOverlay(const FYFViewCtx& Ctx);
TSharedRef<SWidget> YFBuildGachaSettlementView(const FYFViewCtx& Ctx);
TSharedRef<SWidget> YFBuildFinanceView(const FYFViewCtx& Ctx);
TSharedRef<SWidget> YFBuildTrainingView(const FYFViewCtx& Ctx);
TSharedRef<SWidget> YFBuildTrainingPenaltyOverlay(const FYFViewCtx& Ctx);
TSharedRef<SWidget> YFBuildTrainingCornerOverlay(const FYFViewCtx& Ctx);
TSharedRef<SWidget> YFBuildClubPickerModal(const FYFViewCtx& Ctx);
TSharedRef<SWidget> YFBuildCalendarModal(const FYFViewCtx& Ctx);

/** Star-tier rarity color: 1-2 Silver-Grey, 3 Warm Bronze, 4 Ice Blue, 5 Purple-Blue. */
FLinearColor YFGetStarRarityColor(int32 Star);
FLinearColor YFGetStarRarityGlowColor(int32 Star);
TSharedRef<SWidget> YFMakeStarRow(int32 Star, float FontSize = 18.f, const FLinearColor& Tint = FLinearColor::White);

/** Shared league/cup logo helpers (handles light/dark contrast backing for official logos). */
FString YFCompBadgeToCrestPath(const FString& BadgeCode);
TSharedRef<SWidget> YFMakeCompLogoBadge(const FYFViewCtx& Ctx, const FString& RelCrestPath, float Size, const FString& FallbackLabel);
TSharedRef<SWidget> YFMakeCompLogoPill(const FYFViewCtx& Ctx, const FString& Label, const FString& RelCrestPath, const FLinearColor& Bg, const FLinearColor& Fg, int32 FontSize = 8, float IconSize = 14.f);
