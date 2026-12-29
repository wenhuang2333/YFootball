#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "FootballTypes.h"
#include "Data/ClubEconomy.h"
#include "LineupChemistry.h"
#include "FootballWeather.h"
#include "FootballTeamSpirit.h"
#include "FootballBackendClient.h"
#include "YFootballGameInstance.generated.h"

class UTexture2D;

struct FYFCareerFile
{
    FString File, Club, League, Crest, Venue, Date;
    FDateTime Modified;
    int64 Size=0, Balance=0;
    int32 W=0,D=0,L=0,Players=0;
    bool Valid=false;
};

DECLARE_MULTICAST_DELEGATE(FYFOnDataUpdated);
DECLARE_MULTICAST_DELEGATE_ThreeParams(FYFOnGachaCompleted, bool /*bOk*/, const TArray<FGachaPullResult>& /*Results*/, const FString& /*Msg*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FYFOnAuthCompleted, bool /*bOk*/, const FString& /*Msg*/);

UCLASS()
class YFOOTBALL2027UNREAL_API UYFootballGameInstance : public UGameInstance
{
	GENERATED_BODY()

public:
	virtual void Init() override;
    virtual void Shutdown() override;
    TSet<int32> PlaceholderIds;
    int64 MatchRequestTicks=0;
    FString LocalFile;
    FDateTime LocalStamp;
    bool IsLocalCareer() const { return !LocalFile.IsEmpty(); }
    TArray<FYFCareerFile> CareerFiles() const;
    bool OpenCareer(const FString& File,FDateTime Expected,bool NewGame,FString& Error);
    bool SaveCareerAs(const FString& File,FDateTime Expected,FString& Error);
    bool CopyCareer(const FYFCareerFile& Original,const FString& File,FString& Error) const;
    bool DeleteCareer(const FString& File,FDateTime Expected,FString& Error);
    bool WriteCareer();
    FString FirstWinTen;
    static constexpr int64 ExchangePrice=10000;
    TArray<FString> VenuePasses;
    FString ExchangeNotice;
    bool CanVisit(const FString& Id) const;
    void BuyExchange(const FString& Id);
    bool HasFreeTen() const { return FirstWinTen == TEXT("ready"); }
    bool bSavingState=false, bRepeatSave=false;
    FString LastCareerSave;
    void FlushCareer();

	// ---- Database & Assets ----
	UPROPERTY(BlueprintReadOnly) TArray<FFootballPlayerCard> AllPoolPlayers;
	UPROPERTY(BlueprintReadOnly) TArray<FFootballClubInfo> LeagueClubs;
	UPROPERTY(BlueprintReadWrite) TArray<FLeagueFixture> LeagueFixtures;

	// ---- User Club Root State ----
	UPROPERTY(BlueprintReadWrite) bool bClubSelected = false;
	UPROPERTY(BlueprintReadWrite) bool bClubLocked = false;
	UPROPERTY(BlueprintReadWrite) FString UserClubId;
	UPROPERTY(BlueprintReadWrite) FString UserLeagueId = TEXT("113");
	UPROPERTY(BlueprintReadWrite) FString UserLeagueCN = TEXT("英格兰足球超级联赛");
	UPROPERTY(BlueprintReadWrite) FString UserCompBadge;
	UPROPERTY(BlueprintReadWrite) FString UserClubNameCN = TEXT("未选定俱乐部");
	UPROPERTY(BlueprintReadWrite) int32 UserClubNumericId = 1;
	UPROPERTY(BlueprintReadWrite) int64 BalanceEur = 380000; // 1:100 Game EUR

	// ---- Real League & Club V2 Catalog (2026/27) ----
	UPROPERTY(BlueprintReadOnly) TArray<FLeagueV2Info> AllLeaguesV2;
	UPROPERTY(BlueprintReadOnly) TArray<FClubV2CatalogEntry> AllClubsV2;
	UPROPERTY(BlueprintReadOnly) TArray<FCupV2Info> AllCupsV2;
	UPROPERTY(BlueprintReadOnly) TArray<FCupV2Info> ActiveUserCups;
	UPROPERTY(BlueprintReadOnly) TArray<FCupCalendarFixture> UserCupFixtures;
	FString HomeVenue = TEXT("old_trafford");
	void RestoreVenueSchedule();
	FString ResolveMatchVenue(int32& OpponentId, int64 KickoffTicks=0) const;
	UPROPERTY(BlueprintReadWrite) int32 StadiumLevel = 1;    // Lv.1..10
	UPROPERTY(BlueprintReadWrite) int32 TicketPriceEur = 24;
	UPROPERTY(BlueprintReadWrite) int32 SeasonYear = 2026;
	UPROPERTY(BlueprintReadWrite) int32 CalendarDayOfSeason = 1; // 1..365 (Day 1 = Sep 1)
	UPROPERTY(BlueprintReadWrite) ESeasonWeather CurrentWeather = ESeasonWeather::Sunny;
	UPROPERTY(BlueprintReadWrite) int32 CurrentRoundIndex = 0;   // 0..17
	UPROPERTY(BlueprintReadWrite) int32 ActiveOpponentClubId = 2;

	// Owned cards, active 11-man lineup, 12-man bench & custom coordinate slots
	UPROPERTY(BlueprintReadWrite) TArray<FFootballPlayerCard> OwnedPlayers;
	UPROPERTY(BlueprintReadWrite) TArray<int32> StartingXI; // 11 indices into OwnedPlayers
	UPROPERTY(BlueprintReadWrite) TArray<int32> BenchIndices; // Fixed max 12 bench indices into OwnedPlayers
	UPROPERTY(BlueprintReadWrite) TArray<FSquadSlotConfig> SquadSlots; // 11 coordinate/pos/role boxes (slot 0 GK fixed)
	UPROPERTY(BlueprintReadWrite) int32 ActiveCoachId = 0; // 0..3
	UPROPERTY(BlueprintReadWrite) EFormationPreset ActiveFormation = EFormationPreset::F_433;
	UPROPERTY(BlueprintReadWrite) FClubTactics Tactics;

	// Gacha pity state (orthogonal 10-pull zone pity + 40-pull 5* soft pity)
	UPROPERTY(BlueprintReadWrite) EFootballZone GachaTargetZone = EFootballZone::ATT;
	UPROPERTY(BlueprintReadWrite) int32 GachaZonePityCount = 0;      // 0..9 -> 10th guarantees TargetZone
	UPROPERTY(BlueprintReadWrite) int32 GachaFiveStarPityCount = 0;  // 0..39 -> 40th guarantees 5*

	// 3 Independent Youth Academies
	UPROPERTY(BlueprintReadWrite) TArray<FYouthAcademyBase> Academies;

	// Loans & Sponsors
	UPROPERTY(BlueprintReadWrite) TArray<FLoanOffer> Loans;
	UPROPERTY(BlueprintReadWrite) TArray<FSponsorSlot> Sponsors;
	UPROPERTY(BlueprintReadWrite) int32 MonthlyPrice = 42;
    int32 SeasonPrice = 342;
    int32 CupPlayedToday = 0;

	// Match launch settings
	UPROPERTY(BlueprintReadWrite) EAIDifficulty SelectedDifficulty = EAIDifficulty::Medium;
	UPROPERTY(BlueprintReadWrite) EMatchControlMode SelectedControlMode = EMatchControlMode::PlayerVsAI;
	UPROPERTY(BlueprintReadWrite) int32 MatchDurationMinutes = 10; // Legacy Blueprint display, official matches use the standard clock.
	UPROPERTY(BlueprintReadWrite) FMatchSettlementReport LastMatchReport;
	UPROPERTY(BlueprintReadWrite) bool bHasPendingMatchSummary = false;
	UPROPERTY(BlueprintReadWrite) FString PendingEventId;
	UPROPERTY(BlueprintReadWrite) FString PendingStageId;

	// Finance ledger & Club lifetime statistics (displayed in Club Profile modal)
	UPROPERTY(BlueprintReadOnly) TArray<FLedgerEntry> LedgerHistory;
	UPROPERTY(BlueprintReadWrite) int64 TotalEarnedEur = 0;
	UPROPERTY(BlueprintReadWrite) int64 TotalSpentEur = 0;
	UPROPERTY(BlueprintReadWrite) int32 TotalPlayersAcquired = 0;
	UPROPERTY(BlueprintReadWrite) int32 TotalMatchesPlayed = 0;
	UPROPERTY(BlueprintReadWrite) int32 TotalMatchesWon = 0;
	UPROPERTY(BlueprintReadWrite) int32 TotalMatchesDrawn = 0;
	UPROPERTY(BlueprintReadWrite) int32 TotalMatchesLost = 0;

	// Team Spirit state (doc/球队精神.txt)
	UPROPERTY(BlueprintReadWrite) FClubSpiritState ClubSpiritState;
	UPROPERTY(BlueprintReadOnly) FString LastSpiritChangeMsg;

	// ---- Online / Auth / Offline Sync State ----
	FFootballBackendClient Backend;
	EAuthConnState ConnState = EAuthConnState::Connecting;
	int32 ServerStateRevision = 1;
	int64 ServerCatalogVersion = 0;
	FString ServerNowStr;
	FBackendErrorInfo LastOnlineError;
	FBackendErrorInfo LastPoolError;
	FBackendErrorInfo LastEventError;
	FBackendErrorInfo LastCardSearchError;
	bool bIsSyncing = false;
	bool bServerReachable = false;

	TArray<FServerPoolInfo> ServerPools;
	TArray<FServerEventInfo> ServerEvents;
	TArray<FServerCardItem> ServerCards;
	int32 ServerCardsTotal = 0;
	TMap<FString, FServerStageProgress> EventStageProgress; // key: eventId + ":" + stageId

	FYFOnDataUpdated OnDataUpdated;
	FYFOnGachaCompleted OnGachaCompleted;
	FYFOnAuthCompleted OnAuthCompleted;
	FYFOnWeatherChanged OnWeatherChanged;

	// Auth & Sync Queries
	bool IsAuthenticated() const { return IsLocalCareer() || IsOnline(); }
	bool IsOnline() const { return ConnState == EAuthConnState::Online; }
	FString GetServerUrl() const { return Backend.BaseUrl; }
	void SetServerUrl(const FString& Url);
	FString GetConnStatusLabel() const;

	// Backend Operations
	void ProbeServerAndRestoreSession();
	void LoginPlayer(const FString& Username, const FString& Password, const FString& ServerUrl = TEXT(""));
	void RegisterPlayer(const FString& Username, const FString& Password, const FString& ClubName, const FString& ServerUrl = TEXT(""), FString Venue = TEXT("old_trafford"));
	void LogoutPlayer();
	void FetchPlayerStateFromServer();
	void PushPlayerStateToServer();
	void SaveLocalClubCache();
	void RefreshServerPools();
	void RefreshServerEvents();
	void FetchServerEventDetail(const FString& EventId);
	void SearchServerCards(const FString& Query, const FString& Series = TEXT(""), int32 Page = 0);
	void PullGachaAsync(const FString& PoolId, int32 PullCount, EFootballZone TargetZone);
	#if WITH_EDITOR
    static bool ReviewResultTransfer();
#endif
    FString PendingResultFolder() const;
    void RetryEventResults();
    FString EventSyncStatus, InFlightReport;

	// ---- Core Actions & Seasonal Calendar/Weather API (decoupled from 3D MatchdayAtmosphere) ----
	FString GetFormattedDateString() const;
	FCalendarDateInfo GetDateInfo(int32 DayOffset = 0) const;
	TArray<FCalendarDateInfo> GetMonthCalendar(int32 Year, int32 Month) const;
	ESeasonType GetCurrentSeason() const;
	ESeasonWeather GetCurrentWeather() const { return CurrentWeather; }
	void SyncWeatherForToday(bool bBroadcast = true);
	void RollWeatherForTodayFromTimestamp(int64 TimestampTicks, int32 Salt = 0, bool bBroadcast = true);
	FWeatherPlayerModifier GetPlayerWeatherModifier(const FFootballPlayerCard& Card) const;
	bool IsMatchDayToday() const;
    const FCupCalendarFixture* TodayCup() const;
    int32 NextOpponent() const;
    FString UserCrest() const;
    FString GroundTitle(const FString& Venue) const;
	int32 GetDaysUntilNextMatch() const;
	FFootballClubInfo GetClubById(int32 ClubId) const;
	int32 GetUserLeagueRank() const;
	float GetTeamAverageOVR() const;
	FYFChemistryPreview PreviewChemistry() const;
#if WITH_EDITOR
	void ReviewChemistry();
    bool ReviewShirtNumbers();
#endif
	int32 GetPendingAlertsCount() const;
	TArray<FVector2D> GetFormationAnchorNormPositions(EFormationPreset Preset) const;

	void PostLedger(const FString& Category, int64 DeltaEur);
	void EnsureSquadIntegrity();
	int32 ShirtNumber(int32 OwnedIndex) const;
	bool ChangeShirtNumber(int32 OwnedIndex, int32 Wanted, int32 ExpectedOwner = INDEX_NONE);
    bool SetBenchRegistration(int32 OwnedIndex, bool Add);
private:
    bool bPreserveBenchVacancies = false;
	TArray<int32> ShirtNumbers;
	void RefreshShirtNumbers();
public:
	void AutoPickBestLineup();
	bool SwapStartingPlayer(int32 StartingSlotIdx, int32 OwnedPlayerIdx);
	void SetFormation(EFormationPreset NewPreset);
	void SetCoach(int32 CoachId);
	void SetCoachAndFormation(int32 CoachId, EFormationPreset NewPreset);
	FCoachInfo GetActiveCoach() const;
	FLineBalanceSummary GetSquadLineBalance() const;
	void MoveSquadSlotCoord(int32 SlotIdx, float NewNormX, float NewNormY);
	void SetSlotPosition(int32 SlotIdx, const FString& NewPos);
	void SetPlayerTacticalRole(int32 OwnedPlayerIdx, const FString& NewRole);
	bool TrainPlayerDaily(int32 OwnedPlayerIdx, FString& OutMsg);
	TArray<int32> GetLockerReserveIndices() const;
	bool TogglePlayerLock(int32 OwnedPlayerIdx);
	bool ReleasePlayer(int32 OwnedPlayerIdx, FString& OutMsg);

	// Local fallback Gacha (10,000 EUR single / 90,000 EUR 10-pull)
	bool PullGacha(int32 PullCount, EFootballZone TargetZone, TArray<FGachaPullResult>& OutResults, FString& OutError);

	// Youth Academy (3 independent bases)
	int64 GetAcademyBuyCost(int32 SlotIdx) const;
	int64 GetAcademySellRefund(int32 SlotIdx) const;
	int64 GetAcademyUpgradeCost(int32 Level) const;
	int32 GetAcademyImbalanceDelta(int32 SlotIdx) const;
	bool BuyAcademyBase(int32 SlotIdx, FString& OutMsg);
	bool SellAcademyBase(int32 SlotIdx, FString& OutMsg);
	bool UpgradeAcademyBase(int32 SlotIdx, FString& OutMsg);
	bool AllocateAcademyPoint(int32 SlotIdx, int32 CategoryABCD, FString& OutMsg);
	bool DispatchScout(int32 SlotIdx, int32 Tier1To7, FString& OutMsg);
	bool ClaimAcademyGraduate(int32 SlotIdx, FString& OutMsg);

	// Economy, Loans, Sponsors & Calendar
	int64 GetStadiumUpgradeCost() const;
	int32 GetStadiumCapacity() const;
	int64 EstimateMatchTicketRevenue() const;
    float HomeOccupancy() const
    {
        return float(ForecastGate(TicketPriceEur,MonthlyPrice,SeasonPrice).Crowd())/GetStadiumCapacity();
    }
	int64 EstimateFFPTaxEur() const;
	int64 GetTotalDebtEur() const;
	int64 GetMonthlySponsorIncome() const;
	bool UpgradeStadium(FString& OutMsg);
	bool TakeLoan(int32 TierIdx, FString& OutMsg);
	bool RepayLoan(int32 TierIdx, FString& OutMsg);
	ClubEconomy::Gate ForecastGate(int32 Single,int32 Month,int32 Season) const;
    bool Negotiate(int32 I,int32 Months,int32 Ask,FString& Message);
    bool SignSponsor(int32 I,int32 Months,int32 Fee,FString& Message);
    void SyncContractSpirits();
    void RefreshSponsors();
    void BeginSponsorSeason();
    void RestoreSponsors(const TSharedPtr<FJsonObject>& State);
    TArray<int32> SponsorInvites;
    int32 PartnerSeed=0;
    int32 SponsorGrade(int32 I) const
    {
        return Sponsors.IsValidIndex(I) && Sponsors[I].bSigned?ClubEconomy::Grade(Sponsors[I].Term):0;
    }
	void AdvanceOneDay();

	void GenerateSeasonFixtures();

	// Match & Quick-Sim
	TArray<FFootballPlayerCard> GetStartingXICards() const;
	TArray<FFootballPlayerCard> BuildOpponentXICards(int32 OpponentClubId) const;
	FMatchSettlementReport RunQuickSimMatch();
	void ApplyMatchSettlement(const FMatchSettlementReport& Report, const FYFChemistryPreview& Kickoff,
        const TMap<int32, FYFLiveContribution>* LiveLoad = nullptr);

	// On-Demand Card, Banner, Squad, Hub Texture Cache
	UTexture2D* GetOrLoadCardTexture(const FString& CardFile);
	UTexture2D* GetOrLoadBannerTexture(const FString& BannerFile);
	UTexture2D* GetOrLoadSquadTexture(const FString& SquadFile);
	UTexture2D* GetOrLoadHubTexture(const FString& HubFile);
	UTexture2D* GetOrLoadCrestTexture(const FString& RelCrestPath);

	FString ResolveClubCrestPathByName(const FString& ClubCN) const;
	FLinearColor ResolveClubKitColorByName(const FString& ClubCN) const;

	// ---- Real League / Club Selection V2 ----
	void LoadLeagueV2Catalog();
	TArray<FLeagueV2Info> GetSelectableLeaguesV2() const;
	TArray<FClubV2CatalogEntry> GetClubsForLeagueV2(const FString& LeagueId) const;
	FLeagueV2Info GetLeagueV2ById(const FString& LeagueId) const;
	FString GetZoneLabelForLeagueRank(const FString& LeagueId, int32 Rank1Based) const;
	FString FormatSeasonDateCN(int32 DayOfSeason) const;
	TArray<FCupCalendarFixture> GetCupFixturesForDay(int32 DayOfSeason) const;
	bool SelectLeagueAndClub(const FString& LeagueId, const FString& ClubId, bool bSyncServer, FString& OutError, FString Ground = TEXT("old_trafford"));
	void RefreshActiveUserCups();

	// ---- Read-Only Training Player Pool (lazy-loaded snapshot, never mutates club state) ----
	void EnsureTrainingPoolLoaded();
	const TArray<FFootballPlayerCard>& GetTrainingPoolPlayers() const { return TrainingPoolPlayers; }
	TArray<FFootballPlayerCard> GetTrainingDefaultOpponentXI(int32 OpponentClubId);
	TArray<FFootballPlayerCard> GetTrainingClubRosterByTeamId(const FString& TeamIdStr);
	TArray<FString> GetTrainingPoolClubs() const { return TrainingPoolClubNames; }

private:
	float ChemistryScore = 20.f;
	TArray<FYFStarter> BeforeEdit;
	TArray<FYFStarter> CurrentStarters() const;
	void BeginLineupEdit();
	bool bTrainingPoolLoaded = false;
	UPROPERTY(Transient) TArray<FFootballPlayerCard> TrainingPoolPlayers;
	TMap<FString, TArray<int32>> TrainingClubRosterIndices;
	TArray<FString> TrainingPoolClubNames;
	void LoadStarterDatabase();
	void CreateFallbackDatabase();
	void InitStarterClubState();
	void InitFinanceExtensions();
	void TickDailyAcademiesAndEnergy();
	void TickMonthlyFinance();
    void TickContracts();
	void SimulateOtherFixturesForRound(int32 RoundIdx);

	FString SerializeClubStateJson() const;
	TSharedPtr<FJsonObject> BuildClubStateJsonObj() const;
	void ApplyClubStateJsonObj(const TSharedPtr<FJsonObject>& Obj);
	void ApplyServerPlayerCard(const TSharedPtr<FJsonObject>& Obj, FFootballPlayerCard& OutCard);
	void ParseEventProgress(const TSharedPtr<FJsonObject>& Obj);
	UTexture2D* DecodeBytesToTexture(const TArray<uint8>& RawData, bool bIsJpeg);

	UPROPERTY()
	TMap<FString, TObjectPtr<UTexture2D>> CardTextureCache;
	UPROPERTY()
	TMap<FString, TObjectPtr<UTexture2D>> BannerTextureCache;
	UPROPERTY()
	TMap<FString, TObjectPtr<UTexture2D>> SquadTextureCache;
	UPROPERTY()
	TMap<FString, TObjectPtr<UTexture2D>> HubTextureCache;
	UPROPERTY()
	TMap<FString, TObjectPtr<UTexture2D>> CrestTextureCache;
	TMap<FString,FString> CardPaths;
    TMap<FString,FString> CardSeries;
    TMap<int32,FString> RosterArt;
    void LoadCardIndex();
    FString ResolveCardFile(const FString& Series,const FString& Key,int32 Id,const FString& BuiltIn) const;
};
