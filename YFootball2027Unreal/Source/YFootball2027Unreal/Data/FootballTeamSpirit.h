#pragma once

#include "CoreMinimal.h"
#include "Data/FootballTypes.h"
#include "FootballTeamSpirit.generated.h"

/**
 * Team Spirit (球队精神) data model & transition engine aligned with doc/球队精神.txt.
 * Data-driven registry supports permanent club/national-team spirits, finite-duration
 * event/match spirits, stat deltas, bonus multipliers, and reserved off-pitch/training/finance hooks.
 */
UENUM(BlueprintType)
enum class ESpiritTone : uint8
{
	Positive = 0, // 纯正向
	Mixed    = 1, // 双刃剑（有增有减）
	Negative = 2  // 负面
};

USTRUCT(BlueprintType)
struct FTeamSpiritDef
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) FString Id;
	UPROPERTY(BlueprintReadOnly) FString NameCN;
	UPROPERTY(BlueprintReadOnly) FString Category;       // 连胜 / 连败 / 反弹 / 豪门 / 国家队 / 赛事 / 财务
	UPROPERTY(BlueprintReadOnly) FString AcquireHint;    // 简短获取条件
	UPROPERTY(BlueprintReadOnly) FString LoseHint;       // 简短失去条件
	UPROPERTY(BlueprintReadOnly) ESpiritTone Tone = ESpiritTone::Mixed;
	UPROPERTY(BlueprintReadOnly) bool bPermanent = false;
	UPROPERTY(BlueprintReadOnly) int32 DefaultMatches = -1; // -1=按条件维持, >0=持续N场
	UPROPERTY(BlueprintReadOnly) int32 DefaultDays = -1;    // -1=按条件维持, >0=持续N天

	// Match effects
	UPROPERTY(BlueprintReadOnly) int32 AllStatsDelta = 0;
	UPROPERTY(BlueprintReadOnly) FPlayerMatchStats StatDelta;
	UPROPERTY(BlueprintReadOnly) int32 MatchBonusPct = 0;   // +10 / -30 / +20

	// Reserved future hooks (off-pitch energy, training, finance)
	UPROPERTY(BlueprintReadOnly) float OffPitchEnergyDelta = 0.f;
	UPROPERTY(BlueprintReadOnly) int32 TrainingExpPct = 0;
	UPROPERTY(BlueprintReadOnly) int32 SponsorIncomePct = 0;
	UPROPERTY(BlueprintReadOnly) int32 TicketRevenuePct = 0;
};

USTRUCT(BlueprintType)
struct FActiveTeamSpirit
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadWrite) FString SpiritId;
	UPROPERTY(BlueprintReadWrite) bool bPermanent = false;
	UPROPERTY(BlueprintReadWrite) int32 RemainingMatches = -1;
	UPROPERTY(BlueprintReadWrite) int32 RemainingDays = -1;
	UPROPERTY(BlueprintReadWrite) int32 ProgressCount = 0; // e.g., wins while holding 剩勇追寇 / 胜利之师
};

USTRUCT(BlueprintType)
struct FClubSpiritState
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadWrite) int32 WinStreak = 0;
	UPROPERTY(BlueprintReadWrite) int32 LossStreak = 0;
	UPROPERTY(BlueprintReadWrite) TArray<FActiveTeamSpirit> ActiveSpirits;
};

namespace YFTeamSpirit
{
	// Base spirit IDs (exact doc/球队精神.txt spec)
	extern const TCHAR* ID_PressAdvantage;   // 剩勇追寇
	extern const TCHAR* ID_VictoriousArmy;   // 胜利之师
	extern const TCHAR* ID_RoyalAura;        // 王者气概
	extern const TCHAR* ID_ResilientDefeat;  // 败而不馁
	extern const TCHAR* ID_DefiantUnderdogs; // 哀兵必胜
	extern const TCHAR* ID_MoraleShaken;     // 军心动摇
	extern const TCHAR* ID_LongAwaitedWin;   // 久违的胜利

	const TArray<FTeamSpiritDef>& GetAllSpiritDefs();
	const FTeamSpiritDef* FindSpiritDef(const FString& SpiritId);
	bool HasSpirit(const FClubSpiritState& State, const FString& SpiritId);
	FActiveTeamSpirit* FindActive(FClubSpiritState& State, const FString& SpiritId);
	void GrantSpirit(FClubSpiritState& State, const FString& SpiritId);
	void RemoveSpirit(FClubSpiritState& State, const FString& SpiritId);

	/** Summary of active effect lines for UI display (concise pills, zero redundant prose) */
	TArray<FString> FormatEffectPills(const FTeamSpiritDef& Def);
	FString FormatDurationLabel(const FActiveTeamSpirit& Active, const FTeamSpiritDef& Def);

	/** Apply active spirits' StatDelta + AllStatsDelta to a player's stats copy (clamped 1..110) */
	void ApplySpiritsToStats(FPlayerMatchStats& InOutStats, const FClubSpiritState& State);
	float GetMatchBonusMultiplier(const FClubSpiritState& State);
	float GetEnergyRecoveryDelta(const FClubSpiritState& State);
	float GetTrainingExpMultiplier(const FClubSpiritState& State);

	/**
	 * Advance the Team Spirit state machine after a match completes.
	 * Result: 1 = Win, 0 = Draw, -1 = Loss.
	 * Returns human-readable notification summary of gained/lost spirits (empty if unchanged).
	 */
	FString ProcessMatchOutcome(FClubSpiritState& State, int32 MatchResult);

	/** Decrement day-limited spirits on AdvanceOneDay() */
	void TickDailySpirits(FClubSpiritState& State);
}
