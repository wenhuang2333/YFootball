#pragma once

#include "CoreMinimal.h"
#include "FootballTypes.generated.h"

UENUM(BlueprintType)
enum class EFootballZone : uint8
{
	ATT = 0,
	MID = 1,
	DEF = 2,
	GK  = 3
};

UENUM(BlueprintType)
enum class EAIDifficulty : uint8
{
	Novice    = 0, // 新手
	Easy      = 1, // 简单
	Medium    = 2, // 中等
	Hard      = 3, // 困难
	Super     = 4, // 超级
	Superstar = 5, // 巨星
	Legend    = 6  // 传奇
};

UENUM(BlueprintType)
enum class EMatchControlMode : uint8
{
	PlayerVsAI = 0, // 人机对战 (键盘/手柄)
	CoachSim   = 1  // 全自动AI对战 (教练观战)
};

UENUM(BlueprintType)
enum class EMatchSkillMove : uint8
{
	None          = 0,
	DoubleTouch   = 1, // 两次触球 (油炸丸子)
	MarseilleTurn = 2, // 马赛回旋 (施丹式转身)
	RainbowFlick  = 3, // 彩虹过人 (挑球过顶)
	StepOver      = 4, // 踩单车 (插花假动作)
	CruyffTurn    = 5  // 克鲁伊夫转身
};

UENUM(BlueprintType)
enum class EFormationPreset : uint8
{
	F_433   = 0,
	F_4123  = 1,
	F_4213  = 2,
	F_4231  = 3,
	F_4222  = 4,
	F_442   = 5,
	F_352   = 6,
	F_343   = 7,
	F_532   = 8
};

UENUM(BlueprintType)
enum class ECoachStyle : uint8
{
	Possession   = 0, // 控球游戏
	LongBall     = 1, // 长传反击
	QuickCounter = 2, // 快速反击
	WingPlay     = 3  // 外侧传中
};

USTRUCT(BlueprintType)
struct FCoachInfo
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Id = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FString NameCN;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) ECoachStyle Style = ECoachStyle::Possession;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FString StyleNameCN;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FString AvatarFile;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 AttackBonus = 2;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 MidBonus = 2;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 DefBonus = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 OVRBoost = 1;
};

USTRUCT(BlueprintType)
struct FSquadSlotConfig
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float NormX = 0.f; // -0.45 own goal .. +0.36 opp box
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float NormY = 0.f; // -0.39 right .. +0.39 left
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FString Pos = TEXT("CMF");
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FString Role = TEXT("全能中场");
};

USTRUCT(BlueprintType)
struct FLineBalanceSummary
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) int32 DefCount = 4;
	UPROPERTY(BlueprintReadOnly) int32 MidCount = 3;
	UPROPERTY(BlueprintReadOnly) int32 AttCount = 3;
	UPROPERTY(BlueprintReadOnly) float DefRating = 75.f;
	UPROPERTY(BlueprintReadOnly) float MidRating = 75.f;
	UPROPERTY(BlueprintReadOnly) float AttRating = 75.f;
	UPROPERTY(BlueprintReadOnly) float GKRating = 75.f;
	UPROPERTY(BlueprintReadOnly) float EffectiveTeamOVR = 75.f;
	UPROPERTY(BlueprintReadOnly) float AttackFactor = 1.0f;
	UPROPERTY(BlueprintReadOnly) float MidfieldFactor = 1.0f;
	UPROPERTY(BlueprintReadOnly) float DefenseFactor = 1.0f;
};

USTRUCT(BlueprintType)
struct FPlayerMatchStats
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Speed = 70;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Burst = 70;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Stamina = 75;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Strength = 70;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Agility = 70;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Balance = 70;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Jumping = 70;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 FootPower = 70;     // 脚下力量（传球速度/旋转、解围远度、射门力道）
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 FirstTouch = 70;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 BallControl = 70;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Dribbling = 70;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 ShortPass = 70;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 LongPass = 68;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 ThroughPass = 68;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Crossing = 66;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Finishing = 65;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 ShotPower = 70;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 LongShot = 65;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Heading = 65;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Tackling = 60;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Sliding = 58;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Interception = 62;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Marking = 60;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 DefAwareness = 62;  // 防守意识（上抢/回撤/补位协防、中前场落位回撤）
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 DefEngagement = 62; // 防守参与度（主动拦截、身体对抗、协防逼抢）
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Vision = 70;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Positioning = 70;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 GKAwareness = 40;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 GKCatching = 40;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 GKReflexes = 40;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 GKReach = 40;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 GKSaving = 40;      // 守门员扑救（扑救成功率、抱住/解出险区、防低级错误）
};

USTRUCT(BlueprintType)
struct FFootballPlayerCard
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Id = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FString NameCN;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FString NameEN;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FString ClubCN;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FString LeagueCN;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FString Pos = TEXT("CMF");
	UPROPERTY(EditAnywhere, BlueprintReadWrite) EFootballZone Zone = EFootballZone::MID;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Age = 24;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 HeightCm = 180;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 WeightKg = 75;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bLeftFoot = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 OVR = 72;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Star = 3;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FString CardFile;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<FString> Skills;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<FString> AITraits;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FPlayerMatchStats Stats;

	// Dynamic club ownership state
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Energy = 100.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Level = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 MaxLevel = 30;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Exp = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 SkillPoints = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 DailyTrainCount = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<int32> AllocBuckets; // 8 buckets: 射门/传球/盘带/敏捷/下肢/空中/防守/门将
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FString TacticalRole;        // Playstyle e.g. 偷猎者/高产翼锋/指挥官/靠山
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 BaseOVR = 72;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bHasBaseStats = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FPlayerMatchStats BaseStats;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Fame = 250;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 SeasonGoals = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 SeasonAssists = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 SeasonApps = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int64 MarketValueEur = 35000;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bIsAcademyGraduate = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bLocked = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FString Series = TEXT("普通");
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FString ServerCardId;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FString ArtKey;

	bool HasSkill(const TCHAR* SkillName) const
	{
		for (const FString& S : Skills)
		{
			if (S.Equals(SkillName))
			{
				return true;
			}
		}
		return false;
	}
};

USTRUCT(BlueprintType)
struct FFootballClubInfo
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Id = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FString TeamIdStr;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FString NameCN;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FString NameEN;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FString UECrest;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FString CompBadge;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FString ZoneTag;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bIsPlaceholder = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FLinearColor PrimaryColor = FLinearColor(0.85f, 0.14f, 0.16f, 1.f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FLinearColor SecondaryColor = FLinearColor(0.96f, 0.96f, 0.98f, 1.f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 OVR = 78;

	// League standings
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Played = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Won = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Drawn = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Lost = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 GoalsFor = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 GoalsAgainst = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Points = 0;
	/** Inherent permanent Team Spirit IDs for storied clubs / national teams (future registry ready) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<FString> InherentSpiritIds;
};

USTRUCT(BlueprintType)
struct FYouthAcademyBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 SlotIndex = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bOwned = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FString BaseName;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Level = 1; // 1..10
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 FreeBuildPoints = 40;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 PointsA_Training = 10;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 PointsB_Medical = 10;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 PointsC_Scouting = 10;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 PointsD_Living = 10;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 CooldownDaysLeft = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 ScoutTier = 0; // 0=idle, 1..7
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 ScoutDaysLeft = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bHasGraduateReady = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FFootballPlayerCard ReadyGraduate;

	int32 GetMaxCooldownDays() const
	{
		// Lv1=180d -> Lv10>=90d hard floor (doc/02 & 最高级别机制设计)
		return FMath::Max(90, 180 - (Level - 1) * 10);
	}
};

USTRUCT(BlueprintType)
struct FGachaPullResult
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite) FFootballPlayerCard Player;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bIsDuplicate = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bTriggeredZonePity = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bTriggeredFiveStarPity = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int64 DuplicateRefundEur = 0;
};

USTRUCT(BlueprintType)
struct FLedgerEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite) FString DateStr;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FString Category;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int64 DeltaEur = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int64 BalanceAfter = 0;
};

struct FYFLiveContribution
{
    float Energy = 0.f;
    int32 Minutes = 0, Goals = 0, Assists = 0;
};

USTRUCT(BlueprintType)
struct FMatchSettlementReport
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 OpponentClubId = 2;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FString OpponentNameCN;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 HomeGoals = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 AwayGoals = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 HomeShots = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 AwayShots = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float HomePossessionPct = 50.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int64 MatchRevenueEur = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bWasQuickSim = false;
    UPROPERTY() bool bForfeit = false;
    int32 BestScorerGoals = 0, YoungGoals = 0, DefenderGoals = 0, DistinctScorers = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<FString> GoalScorerLog;
    UPROPERTY(BlueprintReadOnly) FString MatchId;
    UPROPERTY(BlueprintReadOnly) bool bEventMatch = false;
    UPROPERTY(BlueprintReadOnly) int32 HomeShootout = -1;
    UPROPERTY(BlueprintReadOnly) int32 AwayShootout = -1;

    int32 Outcome() const
    {
        if (HomeGoals != AwayGoals) return HomeGoals > AwayGoals ? 1 : -1;
        if (HomeShootout < 0 || AwayShootout < 0 || HomeShootout == AwayShootout) return 0;
        return HomeShootout > AwayShootout ? 1 : -1;
    }
};

UENUM(BlueprintType)
enum class EAuthConnState : uint8
{
	Connecting              = 0,
	UnauthenticatedOnline   = 1,
	UnauthenticatedOffline  = 2,
	Online                  = 3,
	OfflineCached           = 4
};

USTRUCT(BlueprintType)
struct FBackendErrorInfo
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) bool bHasError = false;
	UPROPERTY(BlueprintReadOnly) FString Title;
	UPROPERTY(BlueprintReadOnly) FString Message;
	UPROPERTY(BlueprintReadOnly) FString ActionHint;
	UPROPERTY(BlueprintReadOnly) int32 StatusCode = 0;
};

USTRUCT(BlueprintType)
struct FLeagueFixture
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadWrite) int32 Round = 1;
	UPROPERTY(BlueprintReadWrite) int32 DayOfSeason = 4;
	UPROPERTY(BlueprintReadWrite) int32 HomeClubId = 1;
	UPROPERTY(BlueprintReadWrite) int32 AwayClubId = 2;
	UPROPERTY(BlueprintReadWrite) bool bPlayed = false;
	UPROPERTY(BlueprintReadWrite) int32 HomeGoals = 0;
	UPROPERTY(BlueprintReadWrite) int32 AwayGoals = 0;
};

USTRUCT(BlueprintType)
struct FClubTactics
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadWrite) int32 Mentality = 55;
	UPROPERTY(BlueprintReadWrite) int32 Pressing = 58;
	UPROPERTY(BlueprintReadWrite) int32 Tempo = 52;
	UPROPERTY(BlueprintReadWrite) int32 Width = 54;
};

USTRUCT(BlueprintType)
struct FLoanOffer
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadWrite) int32 Tier = 1;
	UPROPERTY(BlueprintReadWrite) FString Name;
	UPROPERTY(BlueprintReadWrite) int64 PrincipalEur = 0;
	UPROPERTY(BlueprintReadWrite) int64 RemainingEur = 0;
	UPROPERTY(BlueprintReadWrite) int32 MonthlyRatePct = 4;
	UPROPERTY(BlueprintReadWrite) bool bActive = false;
};

USTRUCT(BlueprintType)
struct FSponsorSlot
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadWrite) int32 SlotIndex = 0;
	UPROPERTY(BlueprintReadWrite) FString BrandName;
	UPROPERTY(BlueprintReadWrite) FString Category;
	UPROPERTY(BlueprintReadWrite) int64 MonthlyIncomeEur = 0;
	UPROPERTY(BlueprintReadWrite) int32 MonthsLeft = 0;
	UPROPERTY(BlueprintReadWrite) bool bSigned = false;
    UPROPERTY() int32 Term = 12;
    UPROPERTY() int32 ContractDays = 0;
    UPROPERTY() int32 Progress = 0;
    UPROPERTY() int32 Breaches = 0;
    UPROPERTY() int32 Rounds = 0;
    UPROPERTY() int32 Offer = 0;
    UPROPERTY() int32 LastAsk = 0;
    UPROPERTY() int32 Seed = 0;
    UPROPERTY() FString SignedDate;
};

USTRUCT(BlueprintType)
struct FServerPoolTarget
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) FString Id;
	UPROPERTY(BlueprintReadOnly) FString Name;
	UPROPERTY(BlueprintReadOnly) FString Series;
	UPROPERTY(BlueprintReadOnly) FString Pos;
	UPROPERTY(BlueprintReadOnly) int32 OVR = 0;
	UPROPERTY(BlueprintReadOnly) int32 ProbUnits = 0;
	UPROPERTY(BlueprintReadOnly) FString CardFile;
};

USTRUCT(BlueprintType)
struct FServerPoolInfo
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) FString Id;
	UPROPERTY(BlueprintReadOnly) FString Name;
	UPROPERTY(BlueprintReadOnly) FString Intro;
	UPROPERTY(BlueprintReadOnly) FString Rules;
	UPROPERTY(BlueprintReadOnly) FString State;
	UPROPERTY(BlueprintReadOnly) FString BannerUrl;
	UPROPERTY(BlueprintReadOnly) FString StartAt;
	UPROPERTY(BlueprintReadOnly) FString EndAt;
	UPROPERTY(BlueprintReadOnly) int64 Price = 10000;
	UPROPERTY(BlueprintReadOnly) int64 TenPrice = 90000;
	UPROPERTY(BlueprintReadOnly) int32 TargetUnits = 0;
	UPROPERTY(BlueprintReadOnly) int32 OrdinaryUnits = 0;
	UPROPERTY(BlueprintReadOnly) int32 N4 = 0;
	UPROPERTY(BlueprintReadOnly) int32 N5 = 0;
	UPROPERTY(BlueprintReadOnly) float TenAnyRate = 0.f;
	UPROPERTY(BlueprintReadOnly) bool bPaused = false;
	UPROPERTY(BlueprintReadOnly) TArray<FServerPoolTarget> Targets;
};

USTRUCT(BlueprintType)
struct FServerEventStage
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) FString Id;
	UPROPERTY(BlueprintReadOnly) FString Name;
	UPROPERTY(BlueprintReadOnly) FString Description;
	UPROPERTY(BlueprintReadOnly) FString Team;
	UPROPERTY(BlueprintReadOnly) FString Formation;
	UPROPERTY(BlueprintReadOnly) FString Condition;
	UPROPERTY(BlueprintReadOnly) FString Weather;
	UPROPERTY(BlueprintReadOnly) FString TimeOfDay;
	UPROPERTY(BlueprintReadOnly) int32 Power = 0;
	UPROPERTY(BlueprintReadOnly) int32 Difficulty = 3;
	UPROPERTY(BlueprintReadOnly) int32 Minutes = 6;
	UPROPERTY(BlueprintReadOnly) int32 FirstRewardEur = 0;
	UPROPERTY(BlueprintReadOnly) int32 RepeatRewardEur = 0;
	UPROPERTY(BlueprintReadOnly) int32 RepeatLimit = 0;
	UPROPERTY(BlueprintReadOnly) int32 AttemptsLimit = 0;
	UPROPERTY(BlueprintReadOnly) FString CoverUrl;
	UPROPERTY(BlueprintReadOnly) TArray<FString> Requires;
};

USTRUCT(BlueprintType)
struct FServerStageProgress
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) bool bCleared = false;
	UPROPERTY(BlueprintReadOnly) bool bFirstClaimed = false;
	UPROPERTY(BlueprintReadOnly) int32 RepeatClaimed = 0;
	UPROPERTY(BlueprintReadOnly) int32 Attempts = 0;
};

USTRUCT(BlueprintType)
struct FServerEventInfo
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) FString Id;
	UPROPERTY(BlueprintReadOnly) FString Name;
	UPROPERTY(BlueprintReadOnly) FString Intro;
	UPROPERTY(BlueprintReadOnly) FString State;
	UPROPERTY(BlueprintReadOnly) FString CoverUrl;
	UPROPERTY(BlueprintReadOnly) FString StartAt;
	UPROPERTY(BlueprintReadOnly) FString EndAt;
	UPROPERTY(BlueprintReadOnly) int32 StagesCount = 0;
	UPROPERTY(BlueprintReadOnly) int32 BonusEur = 0;
	UPROPERTY(BlueprintReadOnly) bool bPaused = false;
	UPROPERTY(BlueprintReadOnly) TArray<FServerEventStage> Stages;
};

USTRUCT(BlueprintType)
struct FServerCardItem
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) FString Id;
	UPROPERTY(BlueprintReadOnly) FString Name;
	UPROPERTY(BlueprintReadOnly) FString Series;
	UPROPERTY(BlueprintReadOnly) FString Club;
	UPROPERTY(BlueprintReadOnly) FString Pos;
	UPROPERTY(BlueprintReadOnly) FString SourceKind;
	UPROPERTY(BlueprintReadOnly) int32 OVR = 0;
	UPROPERTY(BlueprintReadOnly) int32 Stars = 0;
	UPROPERTY(BlueprintReadOnly) FString CardFile;
};

USTRUCT(BlueprintType)
struct FLeagueV2Info
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) FString LeagueId;
	UPROPERTY(BlueprintReadOnly) FString NameCN;
	UPROPERTY(BlueprintReadOnly) FString ShortCN;
	UPROPERTY(BlueprintReadOnly) FString NameEN;
	UPROPERTY(BlueprintReadOnly) FString Country;
	UPROPERTY(BlueprintReadOnly) FString Continent;
	UPROPERTY(BlueprintReadOnly) int32 Tier = 1;
	UPROPERTY(BlueprintReadOnly) FString SubId;
	UPROPERTY(BlueprintReadOnly) FString TopId;
	UPROPERTY(BlueprintReadOnly) int32 TeamCount = 20;
	UPROPERTY(BlueprintReadOnly) int32 Matchdays = 38;
	UPROPERTY(BlueprintReadOnly) int32 AutoRel = 3;
	UPROPERTY(BlueprintReadOnly) bool bRelPlayoff = false;
	UPROPERTY(BlueprintReadOnly) int32 AutoPro = 2;
	UPROPERTY(BlueprintReadOnly) int32 ProPlayoffMin = 0;
	UPROPERTY(BlueprintReadOnly) int32 ProPlayoffMax = 0;
	UPROPERTY(BlueprintReadOnly) int32 UCLSpots = 0;
	UPROPERTY(BlueprintReadOnly) int32 UELSpots = 0;
	UPROPERTY(BlueprintReadOnly) int32 UECLSpots = 0;
	UPROPERTY(BlueprintReadOnly) int32 ACLEliteSpots = 0;
	UPROPERTY(BlueprintReadOnly) int32 ACL2Spots = 0;
	UPROPERTY(BlueprintReadOnly) FString Cadence;
	UPROPERTY(BlueprintReadOnly) FString UECrest;
	UPROPERTY(BlueprintReadOnly) float ClubMeanOVR = 60.f;
};

USTRUCT(BlueprintType)
struct FClubV2CatalogEntry
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) FString TeamId;
	UPROPERTY(BlueprintReadOnly) FString NameCN;
	UPROPERTY(BlueprintReadOnly) FString NameEN;
	UPROPERTY(BlueprintReadOnly) FString LeagueId;
	UPROPERTY(BlueprintReadOnly) FString LeagueCN;
	UPROPERTY(BlueprintReadOnly) FString UECrest;
	UPROPERTY(BlueprintReadOnly) int32 SquadCount = 0;
	UPROPERTY(BlueprintReadOnly) float SquadMeanOVR = 60.f;
	UPROPERTY(BlueprintReadOnly) float Best11OVR = 60.f;
	UPROPERTY(BlueprintReadOnly) int32 StarRating = 2;
	UPROPERTY(BlueprintReadOnly) FString RosterStatus;
	UPROPERTY(BlueprintReadOnly) bool bIsPlaceholder = false;
	UPROPERTY(BlueprintReadOnly) FString Season1CompBadge;
	UPROPERTY(BlueprintReadOnly) bool bSelectable = false;
};

USTRUCT(BlueprintType)
struct FCupV2Info
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) FString CompId;
	UPROPERTY(BlueprintReadOnly) FString NameCN;
	UPROPERTY(BlueprintReadOnly) FString NameEN;
	UPROPERTY(BlueprintReadOnly) FString Country;
	UPROPERTY(BlueprintReadOnly) FString Type;
	UPROPERTY(BlueprintReadOnly) FString Mode;
	UPROPERTY(BlueprintReadOnly) int32 TeamCount = 0;
	UPROPERTY(BlueprintReadOnly) int32 RoundsCount = 0;
	UPROPERTY(BlueprintReadOnly) FString Format;
	UPROPERTY(BlueprintReadOnly) FString UECrest;
	UPROPERTY(BlueprintReadOnly) TArray<FString> Teams;
};

USTRUCT(BlueprintType)
struct FCupCalendarFixture
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) FString CompId;
	UPROPERTY(BlueprintReadOnly) FString CompNameCN;
	UPROPERTY(BlueprintReadOnly) FString CompType;
	UPROPERTY(BlueprintReadOnly) FString RoundName;
	UPROPERTY(BlueprintReadOnly) int32 DayOfSeason = 2;
	UPROPERTY(BlueprintReadOnly) FString HomeToken;
	UPROPERTY(BlueprintReadOnly) FString AwayToken;
	UPROPERTY(BlueprintReadOnly) FString OpponentLabel;
	UPROPERTY(BlueprintReadOnly) FString OpponentCrest;
	UPROPERTY(BlueprintReadOnly) FString CompCrest;
	UPROPERTY(BlueprintReadOnly) bool bIsHome = true;
};

namespace FootballHelpers
{
	inline FString ZoneToCN(EFootballZone Z)
	{
		switch (Z)
		{
		case EFootballZone::ATT: return TEXT("前锋 (ATT)");
		case EFootballZone::MID: return TEXT("中场 (MID)");
		case EFootballZone::DEF: return TEXT("后卫 (DEF)");
		case EFootballZone::GK:  return TEXT("门将 (GK)");
		default: return TEXT("中场");
		}
	}

	inline FString DifficultyToCN(EAIDifficulty D)
	{
		switch (D)
		{
		case EAIDifficulty::Novice:    return TEXT("新手");
		case EAIDifficulty::Easy:      return TEXT("简单");
		case EAIDifficulty::Medium:    return TEXT("中等");
		case EAIDifficulty::Hard:      return TEXT("困难");
		case EAIDifficulty::Super:     return TEXT("超级");
		case EAIDifficulty::Superstar: return TEXT("巨星");
		case EAIDifficulty::Legend:    return TEXT("传奇");
		default: return TEXT("中等");
		}
	}

	inline FString FormationToCN(EFormationPreset F)
	{
		switch (F)
		{
		case EFormationPreset::F_433:  return TEXT("4-3-3");
		case EFormationPreset::F_4123: return TEXT("4-1-2-3");
		case EFormationPreset::F_4213: return TEXT("4-2-1-3");
		case EFormationPreset::F_4231: return TEXT("4-2-3-1");
		case EFormationPreset::F_4222: return TEXT("4-2-2-2");
		case EFormationPreset::F_442:  return TEXT("4-4-2");
		case EFormationPreset::F_352:  return TEXT("3-5-2");
		case EFormationPreset::F_343:  return TEXT("3-4-3");
		case EFormationPreset::F_532:  return TEXT("5-3-2");
		default: return TEXT("4-3-3");
		}
	}

	inline FString SkillMoveToCN(EMatchSkillMove M)
	{
		switch (M)
		{
		case EMatchSkillMove::DoubleTouch:   return TEXT("两次触球 / 油炸丸子");
		case EMatchSkillMove::MarseilleTurn: return TEXT("马赛回旋");
		case EMatchSkillMove::RainbowFlick:  return TEXT("彩虹过人");
		case EMatchSkillMove::StepOver:      return TEXT("踩单车假动作");
		case EMatchSkillMove::CruyffTurn:    return TEXT("克鲁伊夫转身");
		default: return TEXT("");
		}
	}
}
