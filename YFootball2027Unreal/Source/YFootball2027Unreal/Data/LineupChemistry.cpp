#include "Data/LineupChemistry.h"
#include "Data/YFootballGameInstance.h"

FYFChemistryPreview FYFChemistryPreview::Evaluate(float Base, const TArray<FYFStarter>& Before, const TArray<FYFStarter>& Current)
{
	FYFChemistryPreview Result;
	Result.Score = Result.Previous = Base;
	if (Current.Num() != 11) return Result;
	Result.Growth = 1.5f;
	for (const auto& P : Current)
	{
		const float Ability = FMath::Clamp(P.Rating / 100.f, 0.f, 1.2f);
		Result.Growth += 2.5f * Ability * Ability / 11.f;
	}
	if (Before.Num() != 11) return Result;
	float Mean = 0, Variance = 0;
	for (const auto& P : Before) Mean += P.Rating;
	Mean /= 11.f;
	for (const auto& P : Before) Variance += FMath::Square(P.Rating - Mean);
	const float Spread = FMath::Min(0.4f, FMath::Sqrt(Variance / 11.f) / 30.f);
	float Loss = 0;
	for (const auto& P : Before)
	{
		const auto* Now = Current.FindByPredicate([&](const auto& Q){ return P.OwnedIndex == Q.OwnedIndex; });
		const float Weight = 1.f + Spread + FMath::Clamp((P.Rating - Mean) / 30.f, -.45f, .85f);
		if (!Now)
		{
			++Result.Replaced;
			Loss += 4.f * Weight;
		}
		else if (Now->Position != P.Position || FMath::Square(Now->X-P.X) + FMath::Square(Now->Y-P.Y) > .000001f)
		{
			++Result.Moved;
			Loss += .8f * Weight;
		}
	}
	// Count the two kinds separately so changing N positions costs 1/5 of replacing those N players.
	const float Pairs = Result.Replaced * (Result.Replaced - 1) + .2f * Result.Moved * (Result.Moved - 1);
	Result.Score = FMath::Max(5.f, Base - Loss - .25f * Pairs);
	return Result;
}

TArray<FYFStarter> UYFootballGameInstance::CurrentStarters() const
{
	if (StartingXI.Num() != 11 || SquadSlots.Num() != 11) return {};
	TArray<FYFStarter> XI;
	for (int32 I = 0; I < 11; ++I)
	{
		if (!OwnedPlayers.IsValidIndex(StartingXI[I])) return {};
		const auto& Slot = SquadSlots[I];
		XI.Add(FYFStarter{StartingXI[I], Slot.Pos, Slot.NormX, Slot.NormY, OwnedPlayers[StartingXI[I]].OVR});
	}
	return XI;
}

void UYFootballGameInstance::BeginLineupEdit()
{
	if (BeforeEdit.IsEmpty()) BeforeEdit = CurrentStarters();
}

FYFChemistryPreview UYFootballGameInstance::PreviewChemistry() const
{
	return FYFChemistryPreview::Evaluate(ChemistryScore, BeforeEdit, CurrentStarters());
}
