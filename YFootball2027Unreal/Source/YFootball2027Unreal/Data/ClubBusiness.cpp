#include "Data/YFootballGameInstance.h"
#include "Data/SponsorCatalog.h"
#include "Data/FootballVenues.h"
#include "JsonObjectConverter.h"

FString UYFootballGameInstance::GroundTitle(const FString& Venue) const
{
    return (Venue==HomeVenue && Sponsors.IsValidIndex(2) && Sponsors[2].bSigned?
        FString(TEXT("欧陆航空 · ")):FString())+YFVenues::Get(Venue).Label;
}

ClubEconomy::Gate UYFootballGameInstance::ForecastGate(int32 Single,int32 Month,int32 Season) const
{
    const int Share=SponsorGrade(ClubEconomy::GateShare);
    const int Lift=4*SponsorGrade(ClubEconomy::Aeris)+8*Share+(Single<=24?10:-5)*SponsorGrade(ClubEconomy::Transit);
    auto Gate=ClubEconomy::Forecast(GetStadiumCapacity(),Single,Month,Season,Lift);
    for (auto& Amount:Gate.Income) Amount=Amount*(100-5*Share)/100;
    return Gate;
}

void UYFootballGameInstance::RefreshSponsors()
{
    Sponsors.SetNum(UE_ARRAY_COUNT(YFPartner::Brands));
    for (int I=0;I<Sponsors.Num();++I)
    {
        auto& S=Sponsors[I];
        if (S.Term!=3 && S.Term!=12 && S.Term!=36) S={};
        if (S.bSigned && (S.MonthsLeft<=0 || S.MonthsLeft>S.Term || S.MonthlyIncomeEur<=0 ||
            S.MonthlyIncomeEur>ClubEconomy::MaxAsk(I,S.Term)+5000)) S={};
        S.SlotIndex=I;
        S.BrandName=YFPartner::Brands[I].Name;
        S.Category=YFPartner::Brands[I].Slot;
        if (!S.bSigned) S.MonthlyIncomeEur=0;
    }
}

void UYFootballGameInstance::BeginSponsorSeason()
{
    SponsorInvites.Reset();
    std::array<bool,ClubEconomy::CompanyCount> Active{};
    for (auto& S:Sponsors)
    {
        if (S.bSigned) Active[S.SlotIndex]=true;
        else S={};
    }
    RefreshSponsors();
    for (int I:ClubEconomy::DrawInvites(PartnerSeed,SeasonYear,Active))
        if (I>=0) SponsorInvites.Add(I);
}

void UYFootballGameInstance::RestoreSponsors(const TSharedPtr<FJsonObject>& State)
{
    int32 Year=0;
    if (!State->TryGetNumberField(TEXT("sponsor_seed"),PartnerSeed) || PartnerSeed<=0)
        PartnerSeed=1+(GetTypeHash(UserClubNumericId)%10000000);
    const TArray<TSharedPtr<FJsonValue>> *List=nullptr,*Rows=nullptr;
    const bool Saved=State->TryGetNumberField(TEXT("sponsor_year"),Year) && Year==SeasonYear &&
        State->TryGetArrayField(TEXT("sponsor_invites"),List);
    SponsorInvites.Reset();
    if (Saved) for (const auto& V:*List)
    {
        int32 I;
        if (V->TryGetNumber(I) && Sponsors.IsValidIndex(I)) SponsorInvites.AddUnique(I);
        if (SponsorInvites.Num()>=ClubEconomy::InviteLimit) break;
    }
    if (State->TryGetArrayField(TEXT("sponsors"),Rows))
    {
        const bool Legacy=!State->HasField(TEXT("sponsor_invites"));
        // Pre-list saves displayed all four/six rows. Count them in this season.
        if (Legacy) for (int J=0;J<Rows->Num() && J<ClubEconomy::InviteLimit;++J)
            SponsorInvites.Add(J);
        for (int J=0;J<Rows->Num();++J)
        {
            const auto& Row=(*Rows)[J];
            FSponsorSlot S;
            if (Row->Type!=EJson::Object || !FJsonObjectConverter::JsonObjectToUStruct(Row->AsObject().ToSharedRef(),&S)) continue;
            if (Legacy) S.SlotIndex=J;
            if (!Sponsors.IsValidIndex(S.SlotIndex)) continue;
            if (Legacy && Rows->Num()==4 && S.bSigned)
            {
                if (J==0 && TotalMatchesPlayed==0 && CalendarDayOfSeason==1 && S.MonthsLeft==10) continue;
                S.SignedDate=TEXT("原有协议");
                S.ContractDays=(12-S.MonthsLeft)*365/12;
            }
            if (!S.bSigned)
            {
                if (!S.Rounds) continue;
                if (!SponsorInvites.Contains(S.SlotIndex)) continue;
            }
            Sponsors[S.SlotIndex]=S;
        }
    }
    RefreshSponsors();
    if (!Saved)
    {
        std::array<bool,ClubEconomy::CompanyCount> Excluded{};
        for (const auto& S:Sponsors) Excluded[S.SlotIndex]=S.bSigned || SponsorInvites.Contains(S.SlotIndex);
        for (int I:ClubEconomy::DrawInvites(PartnerSeed,SeasonYear,Excluded))
            if (I>=0 && SponsorInvites.Num()<ClubEconomy::InviteLimit) SponsorInvites.Add(I);
    }
}

void UYFootballGameInstance::SyncContractSpirits()
{
    // Rebuild, never merge a client snapshot of the whole unlock catalogue.
    using namespace YFTeamSpirit;
    auto& State=ClubSpiritState;
    const bool Rebound=State.WinStreak==1 && TotalMatchesLost>=5 && HasSpirit(State,ID_LongAwaitedWin);
    State.ActiveSpirits.Reset();
    State.WinStreak=FMath::Clamp(State.WinStreak,0,TotalMatchesWon);
    State.LossStreak=State.WinStreak?0:FMath::Clamp(State.LossStreak,0,TotalMatchesLost);
    if (State.WinStreak>=18) GrantSpirit(State,ID_RoyalAura);
    else if (State.WinStreak>=8)
    {
        GrantSpirit(State,ID_VictoriousArmy);
        State.ActiveSpirits.Last().ProgressCount=State.WinStreak-8;
    }
    else if (State.WinStreak>=3)
    {
        GrantSpirit(State,ID_PressAdvantage);
        State.ActiveSpirits.Last().ProgressCount=State.WinStreak-3;
    }
    else if (State.LossStreak>=5) GrantSpirit(State,ID_MoraleShaken);
    else if (State.LossStreak==4) GrantSpirit(State,ID_DefiantUnderdogs);
    else if (State.LossStreak==3) GrantSpirit(State,ID_ResilientDefeat);
    else if (Rebound && State.WinStreak==1) GrantSpirit(State,ID_LongAwaitedWin);
    for (const auto& S:Sponsors) if (S.bSigned && S.MonthsLeft>0)
    {
        GrantSpirit(State,YFPartner::Id(S.SlotIndex,S.Term));
        State.ActiveSpirits.Last().ProgressCount=S.MonthsLeft;
    }
}

bool UYFootballGameInstance::Negotiate(int32 I,int32 Months,int32 Ask,FString& Message)
{
    if (!SponsorInvites.Contains(I) || !Sponsors.IsValidIndex(I) || (Months!=3 && Months!=12 && Months!=36)) return false;
    auto& S=Sponsors[I];
    if (S.bSigned || S.Rounds>=3 || (S.Rounds && S.Term!=Months) ||
        Ask<FMath::Max(S.Offer,ClubEconomy::Opening(I,Months)) || Ask>ClubEconomy::MaxAsk(I,Months))
    {
        Message=TEXT("报价或期限已变化，请核对当前条件"); return false;
    }
    if (!S.Rounds)
    {
        S.Seed=FMath::RandRange(1,10000000);
        S.Term=Months;
        S.Offer=ClubEconomy::Opening(I,Months);
    }
    S.LastAsk=Ask;
    ++S.Rounds;
    const int Limit=ClubEconomy::Ceiling(I,Months,S.Seed);
    if (S.Rounds==3 && Ask>Limit && Ask>S.Offer+500)
    {
        // The final round is binding. A failed ultimatum withdraws the counteroffer.
        S.Offer=0;
        Message=TEXT("最后报价超出预算，本月谈判破裂");
        FlushCareer();
        return false;
    }
    S.Offer=ClubEconomy::Counter(S.Offer,Ask,Limit);
    if (Ask<=Limit) S.Rounds=3;
    Message=Ask<=Limit?TEXT("对方接受报价，请核对合同"):S.Rounds==3?TEXT("对方给出了最终报价"):TEXT("超出预算，对方已还价");
    FlushCareer();
    return true;
}

bool UYFootballGameInstance::SignSponsor(int32 I,int32 Months,int32 Fee,FString& Message)
{
    if (!SponsorInvites.Contains(I) || !Sponsors.IsValidIndex(I)) return false;
    auto& S=Sponsors[I];
    if (S.bSigned || !S.Rounds || S.Term!=Months || Fee!=S.Offer ||
        Fee<ClubEconomy::Opening(I,Months) || Fee>ClubEconomy::Ceiling(I,Months,S.Seed))
    {
        Message=TEXT("合同条件已变化，请重新核对"); return false;
    }
    S.bSigned=true;
    S.MonthsLeft=Months;
    S.MonthlyIncomeEur=Fee;
    S.ContractDays=S.Progress=S.Breaches=0;
    S.SignedDate=GetFormattedDateString();
    SyncContractSpirits();
    Message=S.BrandName+TEXT(" · 合同已签署，球队精神已生效");
    FlushCareer();
    return true;
}

void UYFootballGameInstance::TickContracts()
{
    bool Changed=false;
    const bool NewMonth=GetDateInfo(1).Day==1;
    for (auto& S:Sponsors)
    {
        if (!S.bSigned)
        {
            if (NewMonth && S.Rounds) S={};
            continue;
        }
        ++S.ContractDays;
        const int Due=((S.Term-S.MonthsLeft+1)*365+11)/12;
        if (S.ContractDays<Due) continue;
        Changed=true;
        const int Fee=int(S.MonthlyIncomeEur);
        const bool Failed=ClubEconomy::Objective(S.SlotIndex) &&
            S.Progress<ClubEconomy::Target(S.SlotIndex,ClubEconomy::Grade(S.Term));
        PostLedger(S.BrandName+(Failed?TEXT(" · 未达标，减付 50%"):TEXT(" · 赞助月款")),Failed?Fee/2:Fee);
        S.Progress=0;
        if (Failed && ++S.Breaches>=ClubEconomy::StrikeLimit(Fee))
        {
            PostLedger(S.BrandName+TEXT(" · 解约赔偿"),-Fee*ClubEconomy::DamagePct(Fee)/100);
            S={};
        }
        else if (--S.MonthsLeft==0)
        {
            PostLedger(S.BrandName+TEXT(" · 合同期满"),0);
            S={};
        }
    }
    RefreshSponsors();
    if (Changed) SyncContractSpirits();
}
