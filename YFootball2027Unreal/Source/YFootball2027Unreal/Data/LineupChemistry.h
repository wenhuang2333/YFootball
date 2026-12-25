#pragma once

#include "CoreMinimal.h"

// Exists only during a lineup edit. Never serialized or retained after settlement.
struct FYFStarter
{
	int32 OwnedIndex;
	FString Position;
	float X, Y;
	int32 Rating;
};

struct FYFChemistryPreview
{
	float Score = 20.f;
	float Previous = 20.f;
	float Growth = 0;
	int32 Replaced = 0;
	int32 Moved = 0;
	int32 Tier() const { return FMath::FloorToInt(Score / 20.f); }
	float BonusPct() const { return .5f * Tier(); }
	float After() const { return FMath::Min(100.f, Score + Growth); }
	static FYFChemistryPreview Evaluate(float Base, const TArray<FYFStarter>& Before, const TArray<FYFStarter>& Current);
};
