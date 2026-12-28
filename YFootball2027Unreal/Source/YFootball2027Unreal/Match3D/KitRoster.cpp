#include "Match3D/FootballMatchManager.h"
#include "Match3D/FootballPlayerActor.h"
#include "Data/YFootballGameInstance.h"

namespace KitRoster
{
    FString Label(const FFootballPlayerCard& Card)
    {
        FString Name=Card.NameEN.TrimStartAndEnd();
        if (Name.IsEmpty()) Name=Card.NameCN.TrimStartAndEnd();
        Name.RemoveFromEnd(TEXT(" (青训)"));
        // Shorten very long forenames, retaining compound / hyphenated surnames.
        TArray<FString> Parts;
        Name.ParseIntoArrayWS(Parts);
        if (Name.Len()>17 && Parts.Num()>1)
        {
            int32 Start=Parts.Num()-1;
            while (Start>0)
            {
                const FString Prefix=Parts[Start-1].ToLower();
                if (Prefix!=TEXT("de") && Prefix!=TEXT("van") && Prefix!=TEXT("der") && Prefix!=TEXT("dos") &&
                    Prefix!=TEXT("da") && Prefix!=TEXT("del") && Prefix!=TEXT("di") && Prefix!=TEXT("la")) break;
                --Start;
            }
            Parts.RemoveAt(0,Start);
            Name=FString::Join(Parts,TEXT(" "));
        }
        return Name.ToUpper();
    }

    bool Visiting(const UYFootballGameInstance& Club,int32 Opponent)
    {
        for (const auto& Cup:Club.UserCupFixtures)
            if (Cup.DayOfSeason==Club.CalendarDayOfSeason)
                return !Cup.bIsHome && FCString::Atoi(*Cup.HomeToken)==Opponent;
        for (const auto& Game:Club.LeagueFixtures)
            if (!Game.bPlayed && Game.Round==Club.CurrentRoundIndex+1 &&
                Game.AwayClubId==Club.UserClubNumericId && Game.HomeClubId==Opponent) return true;
        return false;
    }
}

void AFootballMatchManager::SelectStrips(const UYFootballGameInstance& GI, const FFootballClubInfo& Home,
    const FFootballClubInfo& Away,bool Training)
{
#if WITH_EDITOR
    if (FParse::Param(FCommandLine::Get(),TEXT("YFShirtReview")) &&
        FParse::Param(FCommandLine::Get(),TEXT("YFKitLegacy"))) return;
#endif
    const FString User=GI.UserClubId.IsEmpty()?FMatchStrip::Club(Home):GI.UserClubId;
    const FString Visitor=FMatchStrip::Club(Away);
    const bool SwapSides=!Training && KitRoster::Visiting(GI,ActiveOpponentId);
    if (FMatchStrip::Select(User,Visitor,SwapSides,Strips[0],Strips[1]))
    {
        HomeKitColor=Strips[0].Colour;
        AwayKitColor=Strips[1].Colour;
    }
}

void AFootballMatchManager::RegisterShirts(const UYFootballGameInstance& GI,const TArray<FFootballPlayerCard>& Home,
    const TArray<FFootballPlayerCard>& Away,const TArray<FFootballPlayerCard>& AwayBench)
{
    // Snapshot registration at kick-off. A live substitution never reassigns
    // a shirt from the outgoing player or consults a global player ID table.
    RegisteredShirts.Reset();
    VisitingShirts.Reset();
    auto Save=[&](int32 I)
    {
        if (GI.OwnedPlayers.IsValidIndex(I))
            RegisteredShirts.Add(I,TPair<int32,FString>(GI.ShirtNumber(I),KitRoster::Label(GI.OwnedPlayers[I])));
    };
    for (int32 I:GI.StartingXI) Save(I);
    for (int32 I:GI.BenchIndices) Save(I);
    for (const auto& Card:AwayBench) VisitingShirts.Add(KitRoster::Label(Card));
    for (int32 I=0;I<11;++I)
    {
        MatchLabels[I]=KitRoster::Label(Home[I%Home.Num()]);
        MatchLabels[I+11]=KitRoster::Label(Away[I%Away.Num()]);
    }
}

void AFootballMatchManager::DressSlot(int32 Slot)
{
#if WITH_EDITOR
    if (FParse::Param(FCommandLine::Get(),TEXT("YFShirtReview")) &&
        FParse::Param(FCommandLine::Get(),TEXT("YFKitLegacy")))
    {
        PlayerActors[Slot]->SetPresentationNumber(MatchNumbers[Slot]);
        return;
    }
#endif
    if (PlayerActors.IsValidIndex(Slot) && PlayerActors[Slot])
        PlayerActors[Slot]->Dress(Strips[Slot/11],MatchLabels[Slot],MatchNumbers[Slot]);
}

void AFootballMatchManager::PrepareDrillShirts(const TArray<FFootballPlayerCard>& User,const TArray<FFootballPlayerCard>& Other)
{
    const auto* GI=Cast<UYFootballGameInstance>(GetGameInstance());
    if (!GI || User.IsEmpty() || Other.IsEmpty()) return;
    SelectStrips(*GI,GI->GetClubById(GI->UserClubNumericId),GI->GetClubById(GI->ActiveOpponentClubId),true);
    RegisterShirts(*GI,User,Other,{});
    // Drills place their actors in a different order. Only use a roster
    // assignment for the matching lineup slot, never a global player ID.
    LiveSlotOwnedIdx.Reset();
    for (int I=0;I<11;++I)
    {
        const int32 Candidate=GI->StartingXI.IsValidIndex(I) ? GI->StartingXI[I] : INDEX_NONE;
        const auto* Registered=RegisteredShirts.Find(Candidate);
        LiveSlotOwnedIdx.Add(Registered && MatchLabels[I]==Registered->Value ? Candidate : INDEX_NONE);
    }
    UsedNumbers[0].Reset();
    UsedNumbers[1].Reset();
    for (int I=0;I<22;++I) TakeShirtNumber(I);
}
