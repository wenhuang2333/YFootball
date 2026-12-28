#include "Data/SquadNumbers.h"
#include "Data/FootballTactics.h"
#include "Data/YFootballGameInstance.h"

void UYFootballGameInstance::RefreshShirtNumbers()
{
    TArray<int32> Active = StartingXI;
    Active.Append(BenchIndices);
    ShirtNumbers.SetNumZeroed(OwnedPlayers.Num());
    TArray<int32> Next;
    Next.SetNumZeroed(OwnedPlayers.Num());
    YFSquadNumbers::Reconcile(Active, ShirtNumbers, OwnedPlayers.Num(), Next);
    ShirtNumbers = MoveTemp(Next);
}

int32 UYFootballGameInstance::ShirtNumber(int32 OwnedIndex) const
{
    return ShirtNumbers.IsValidIndex(OwnedIndex) &&
        (StartingXI.Contains(OwnedIndex) || BenchIndices.Contains(OwnedIndex)) ? ShirtNumbers[OwnedIndex] : 0;
}

bool UYFootballGameInstance::ChangeShirtNumber(int32 OwnedIndex, int32 Wanted, int32 ExpectedOwner)
{
    RefreshShirtNumbers();
    if (!YFSquadNumbers::Assign(ShirtNumbers, ShirtNumbers.Num(), OwnedIndex, Wanted, ExpectedOwner)) return false;
    SaveLocalClubCache();
    PushPlayerStateToServer();
    return true;
}

bool UYFootballGameInstance::SetBenchRegistration(int32 OwnedIndex,bool Add)
{
    if (!OwnedPlayers.IsValidIndex(OwnedIndex) || StartingXI.Contains(OwnedIndex) ||
        BenchIndices.Contains(OwnedIndex)==Add || (Add && BenchIndices.Num()>=YFTactics::BenchSlotCount)) return false;
    if (Add) BenchIndices.Add(OwnedIndex);
    else BenchIndices.Remove(OwnedIndex);
    bPreserveBenchVacancies=BenchIndices.Num()<YFTactics::BenchSlotCount;
    EnsureSquadIntegrity();
    SaveLocalClubCache();
    PushPlayerStateToServer();
    return true;
}
