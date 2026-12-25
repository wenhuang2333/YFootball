#include "Data/YFootballGameInstance.h"

#if WITH_EDITOR
#include "Dom/JsonObject.h"

// Run from the offline preview only. Exercise match settlement on a separate, unconnected club.
void UYFootballGameInstance::ReviewChemistry()
{
	if (!Backend.LoggedInUser.IsEmpty() || IsOnline() || BenchIndices.Num() < 3 || StartingXI.Num() != 11) return;
	int32 Checks = 0;
	auto Expect = [&](bool Ok, const TCHAR* Name)
	{
		++Checks;
		if (!Ok) UE_LOG(LogTemp, Error, TEXT("Chemistry FAIL %s"), Name);
	};
	auto XI = CurrentStarters();
	for (auto& P : XI) P.Rating = 80;
	auto Test = [&](const TArray<FYFStarter>& Next){ return FYFChemistryPreview::Evaluate(90, XI, Next); };
	auto SwapOut = XI;
	SwapOut[1].OwnedIndex = 101;
	Expect(Test(SwapOut).Score == 86, TEXT("one"));
	auto Move = XI;
	Move[1].X += .05f;
	Expect(FMath::IsNearlyEqual(Test(Move).Score, 89.2f), TEXT("position"));
	auto Two = SwapOut;
	Two[2].OwnedIndex = 102;
	Expect(Test(Two).Score == 81.5f, TEXT("two"));
	Move[2].Y += .05f;
	Expect(FMath::IsNearlyEqual(Test(Move).Score, 88.3f), TEXT("two positions"));
	XI[1].Rating = 100;
	auto Weak = XI;
	Weak[2].OwnedIndex = 102;
	Expect(Test(SwapOut).Score < Test(Weak).Score && Test(SwapOut).Score < 86, TEXT("star"));
	Expect(Test(XI).Growth > Test(SwapOut).Growth, TEXT("growth"));
	for (int32 I = 1; I <= 5; ++I)
	{
		Expect(FYFChemistryPreview::Evaluate(I * 20.f, XI, XI).BonusPct() == I * .5f, TEXT("threshold"));
		Expect(FYFChemistryPreview::Evaluate(I * 20.f - .01f, XI, XI).Tier() == I-1, TEXT("below"));
	}
	Expect(FYFChemistryPreview::Evaluate(99, XI, XI).After() == 100, TEXT("cap"));
	Expect(FYFChemistryPreview::Evaluate(6, XI, SwapOut).Score == 5, TEXT("floor"));

	auto* Club = NewObject<UYFootballGameInstance>();
	Club->OwnedPlayers = OwnedPlayers;
	Club->StartingXI = StartingXI;
	Club->SquadSlots = SquadSlots;
	Club->BenchIndices = BenchIndices;
	Club->ChemistryScore = 82;
	const int32 Original = StartingXI[1];
	Club->SwapStartingPlayer(1, BenchIndices[0]);
	Club->SwapStartingPlayer(1, BenchIndices[1]);
	Expect(Club->PreviewChemistry().Replaced == 1, TEXT("net"));
	Expect(Club->BuildClubStateJsonObj()->GetNumberField(TEXT("chemistry")) == 82, TEXT("preview only"));
	Club->SwapStartingPlayer(1, Original);
	Expect(Club->PreviewChemistry().Score == 82, TEXT("undo"));
	Club->SwapStartingPlayer(1, StartingXI[2]);
	Expect(Club->PreviewChemistry().Moved == 2 && !Club->PreviewChemistry().Replaced, TEXT("switch"));
	Club->SwapStartingPlayer(3, BenchIndices[0]);
	const auto Pending = Club->PreviewChemistry();
	Club->RunQuickSimMatch();
	Expect(Club->BeforeEdit.IsEmpty() && Club->ChemistryScore == Pending.After(), TEXT("commit"));
	const auto Saved = Club->BuildClubStateJsonObj();
	Club->RunQuickSimMatch();
	Expect(Club->ChemistryScore > Pending.After(), TEXT("repeat"));
	Club->ApplyClubStateJsonObj(Saved);
	Expect(Club->PreviewChemistry().Score == Pending.After(), TEXT("reload"));
	Saved->RemoveField(TEXT("chemistry"));
	Club->ApplyClubStateJsonObj(Saved);
	Expect(Club->PreviewChemistry().Score == 20, TEXT("legacy"));

	ChemistryScore = 84.f;
	for (int32 I = 0; I < 3; ++I) SwapStartingPlayer(3+I, BenchIndices[I]);
	SwapStartingPlayer(1, StartingXI[2]);
	const auto Preview = PreviewChemistry();
	Expect(Preview.Replaced == 3 && Preview.Moved == 2, TEXT("combined"));
	UE_LOG(LogTemp, Display, TEXT("Chemistry checks=%d previous=%.2f preview=%.2f after=%.2f bonus=%.1f"),
		Checks, Preview.Previous, Preview.Score, Preview.After(), Preview.BonusPct());
}
#endif
