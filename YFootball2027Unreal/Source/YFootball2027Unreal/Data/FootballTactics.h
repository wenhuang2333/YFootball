#pragma once

#include "CoreMinimal.h"
#include "Data/FootballTypes.h"

/**
 * Unified Tactical Rules Engine:
 * - 13 standard eFootball positions (GK fixed + 12 outfield)
 * - 14 independent tactical roles / playstyles
 * - 4 coaches with tactical style bonuses
 * - 9 preset formations with clean vertical coordinates
 * - Coordinate -> Allowed Positions inference & clamping
 * - Role-weighted OVR & proficiency rating (natural 1.00 / playable 0.93 / makeshift 0.85 / unfit 0.76)
 * - ATT / MID / DEF line balance evaluation
 * - 8 progression buckets with escalating skill point costs & lossless stat rebuild
 */
namespace YFTactics
{
	constexpr int32 NumProgressionBuckets = 8;
	constexpr int32 MaxPlayerStat = 110;
	constexpr int32 SkillPointsPerLevel = 2;
	constexpr int32 BenchSlotCount = 12;

	// ---- Coaches & Formations ----
	const TArray<FCoachInfo>& GetPresetCoaches();
	FCoachInfo GetCoachById(int32 CoachId);
	TArray<FSquadSlotConfig> GetFormationPresetSlots(EFormationPreset Preset);
	FString FormationSubLabel(EFormationPreset Preset);

	// ---- 13 Positions & Coordinate Inference ----
	const TArray<FString>& GetAllPositions();
	FString PosToCN(const FString& Pos);
	FString PosShortCN(const FString& Pos);
	EFootballZone PosToZone(const FString& Pos);
	FVector2D ClampOutfieldCoord(float NormX, float NormY);
	void ResolveAntiOverlap(TArray<FSquadSlotConfig>& Slots, int32 MovedSlotIdx);
	TArray<FString> GetAllowedPositionsAtCoord(float NormX, float NormY, bool bIsGKSlot);
	FString InferDefaultPositionAtCoord(float NormX, float NormY, bool bIsGKSlot);

	// ---- 14 Independent Tactical Playstyles / Roles ----
	const TArray<FString>& GetRolesForPosition(const FString& Pos);
	FString GetDefaultRoleForPosition(const FString& Pos);
	FString GetRoleDescription(const FString& Role);
	int32 RoleToSimCode(const FString& Role);

	// ---- Player Proficiency & Role-Weighted Rating ----
	// Returns 3=Natural, 2=Playable, 1=Makeshift, 0=Unfit
	int32 GetPositionProficiency(const FFootballPlayerCard& Card, const FString& SlotPos);
	float ProficiencyMultiplier(int32 ProfLevel);
	FString ProficiencyLabel(int32 ProfLevel);
	int32 ComputeRoleWeightedOVR(const FFootballPlayerCard& Card, const FString& SlotPos);
	int32 ComputeEffectiveSlotOVR(const FFootballPlayerCard& Card, const FString& SlotPos, const FCoachInfo& Coach);

	// ---- Team Three-Line Balance ----
	FLineBalanceSummary EvaluateLineBalance(
		const TArray<FFootballPlayerCard>& Owned,
		const TArray<int32>& StartingXI,
		const TArray<FSquadSlotConfig>& Slots,
		const FCoachInfo& Coach);

	// ---- Player Progression (Skill Points & Escalating Cost) ----
	int32 GetBaseMaxLevelForStar(int32 Star);
	int32 GetSkillPointsForLevel(int32 Star, int32 NewLevel);
	void EnsureCardDefaults(FFootballPlayerCard& Card);
	int32 GetExpForNextLevel(int32 CurrentLevel);
	void GrantPlayerExp(FFootballPlayerCard& Card, int32 Amount);
	int32 GetBucketLevelCost(int32 CurrentBucketLevel); // 0..3 -> 1, 4..7 -> 2, 8..11 -> 3, 12+ -> 4
	int32 GetBucketTotalCost(int32 BucketLevel);
	int32 GetTotalSpentSkillPoints(const FFootballPlayerCard& Card);
	FString GetBucketName(int32 BucketIdx);
	FString GetBucketHint(int32 BucketIdx);
	bool TryAllocateBucket(FFootballPlayerCard& Card, int32 BucketIdx, FString& OutErr);
	bool TryDecrementBucket(FFootballPlayerCard& Card, int32 BucketIdx);
	void ResetBuckets(FFootballPlayerCard& Card);
	void ApplyRecommendedBuckets(FFootballPlayerCard& Card);
	void RebuildCardStatsFromBase(FFootballPlayerCard& Card, const FCoachInfo* OptionalCoach = nullptr);
	FPlayerMatchStats GetDisplayStatsWithCoach(const FFootballPlayerCard& Card, const FCoachInfo& Coach);

	// ---- 7-Tier Stat Color Coding (User Spec) ----
	// <40 red, 40-59 orange, 60-69 yellow, 70-79 yellow-green, 80-89 green, 90-99 blue, >=100 deep blue
	FLinearColor GetStatTierColor(int32 Value, bool bOnDarkBg = true);
	bool IsEliteStat(int32 Value);
}
