#include "Data/YFootballGameInstance.h"
#include "Data/FootballTactics.h"
#include "Data/FootballWeather.h"
#include "Data/FootballTeamSpirit.h"
#include "YFootball2027Unreal.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "IImageWrapper.h"
#include "ImageCore.h"
#include "IImageWrapperModule.h"
#include "Modules/ModuleManager.h"
#include "Engine/Texture2D.h"
#include "TextureResource.h"

static EFootballZone ParseZoneString(const FString& Z)
{
	if (Z.Equals(TEXT("ATT"), ESearchCase::IgnoreCase)) return EFootballZone::ATT;
	if (Z.Equals(TEXT("DEF"), ESearchCase::IgnoreCase)) return EFootballZone::DEF;
	if (Z.Equals(TEXT("GK"), ESearchCase::IgnoreCase))  return EFootballZone::GK;
	return EFootballZone::MID;
}

static int64 ComputeMarketValueEur(int32 OVR, int32 Star)
{
	// Anti-arbitrage valuation (doc/14 & doc/20): 1* ~2.5k, 3* ~18k, 5* ~120k-350k
	const double Base = 2500.0 * FMath::Pow(1.135, FMath::Max(0, OVR - 58));
	const double StarMul = (Star == 5) ? 1.35 : (Star == 4 ? 1.12 : 1.0);
	return FMath::RoundToInt64(Base * StarMul / 100.0) * 100;
}

void UYFootballGameInstance::Init()
{
	Super::Init();
    LoadCardIndex();
	LoadLeagueV2Catalog();
	LoadStarterDatabase();
	InitStarterClubState();
	ConnState=EAuthConnState::UnauthenticatedOffline;
	UE_LOG(LogYFootball, Log, TEXT("YFootballGameInstance initialized: %d pool players, %d owned, %d clubs, EUR %lld, server=%s"),
		AllPoolPlayers.Num(), OwnedPlayers.Num(), LeagueClubs.Num(), BalanceEur, *Backend.BaseUrl);
}

void UYFootballGameInstance::LoadStarterDatabase()
{
	AllPoolPlayers.Reset();
	LeagueClubs.Reset();

	const FString JsonPath = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Data/starter_database.json"));
	FString JsonText;
	if (!FFileHelper::LoadFileToString(JsonText, *JsonPath))
	{
		UE_LOG(LogYFootball, Warning, TEXT("starter_database.json not found at %s, creating fallback database."), *JsonPath);
		CreateFallbackDatabase();
		return;
	}

	TSharedPtr<FJsonObject> RootObj;
	TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonText);
	if (!FJsonSerializer::Deserialize(Reader, RootObj) || !RootObj.IsValid())
	{
		UE_LOG(LogYFootball, Warning, TEXT("Failed to parse starter_database.json, creating fallback database."));
		CreateFallbackDatabase();
		return;
	}

	// Parse players
	const TArray<TSharedPtr<FJsonValue>>* PlayersArr = nullptr;
	if (RootObj->TryGetArrayField(TEXT("players"), PlayersArr))
	{
		for (const TSharedPtr<FJsonValue>& Val : *PlayersArr)
		{
			const TSharedPtr<FJsonObject> Obj = Val->AsObject();
			if (!Obj.IsValid()) continue;

			FFootballPlayerCard Card;
			Card.Id = Obj->GetIntegerField(TEXT("id"));
			Card.NameCN = Obj->GetStringField(TEXT("name_cn"));
			Card.NameEN = Obj->GetStringField(TEXT("name_en"));
			Card.ClubCN = Obj->GetStringField(TEXT("club_cn"));
			Card.LeagueCN = Obj->GetStringField(TEXT("league_cn"));
			Card.Pos = Obj->GetStringField(TEXT("pos"));
			Card.Zone = ParseZoneString(Obj->GetStringField(TEXT("zone")));
			Card.Age = Obj->GetIntegerField(TEXT("age"));
			Card.HeightCm = Obj->GetIntegerField(TEXT("height_cm"));
			Card.WeightKg = Obj->GetIntegerField(TEXT("weight_kg"));
			Card.bLeftFoot = Obj->GetStringField(TEXT("foot")).Equals(TEXT("L"));
			Card.OVR = Obj->GetIntegerField(TEXT("ovr"));
			Card.Star = Obj->GetIntegerField(TEXT("star"));
			Card.CardFile = Obj->GetStringField(TEXT("card_file"));
			Card.MarketValueEur = ComputeMarketValueEur(Card.OVR, Card.Star);
			Card.Fame = FMath::Clamp((Card.OVR - 55) * 90, 80, 5000);

			const TArray<TSharedPtr<FJsonValue>>* SkillArr = nullptr;
			if (Obj->TryGetArrayField(TEXT("skills"), SkillArr))
			{
				for (const auto& SV : *SkillArr) Card.Skills.Add(SV->AsString());
			}
			const TArray<TSharedPtr<FJsonValue>>* TraitArr = nullptr;
			if (Obj->TryGetArrayField(TEXT("ai_traits"), TraitArr))
			{
				for (const auto& TV : *TraitArr) Card.AITraits.Add(TV->AsString());
			}

			const TSharedPtr<FJsonObject>* StatsObj = nullptr;
			if (Obj->TryGetObjectField(TEXT("stats"), StatsObj) && StatsObj && StatsObj->IsValid())
			{
				const auto& S = *StatsObj;
				auto GetS = [&](const TCHAR* K, int32 Def) -> int32 {
					int32 Out = Def;
					S->TryGetNumberField(K, Out);
					return Out;
				};
				Card.Stats.Speed        = GetS(TEXT("speed"), 70);
				Card.Stats.Burst        = GetS(TEXT("burst"), 70);
				Card.Stats.Stamina      = GetS(TEXT("stamina"), 75);
				Card.Stats.Strength     = GetS(TEXT("strength"), 70);
				Card.Stats.Agility      = GetS(TEXT("agility"), 70);
				Card.Stats.Balance      = GetS(TEXT("balance"), 70);
				Card.Stats.Jumping       = GetS(TEXT("jumping"), 70);
				Card.Stats.FootPower     = GetS(TEXT("foot_power"), 70);
				Card.Stats.FirstTouch    = GetS(TEXT("first_touch"), 70);
				Card.Stats.BallControl   = GetS(TEXT("ball_control"), 70);
				Card.Stats.Dribbling     = GetS(TEXT("dribbling"), 70);
				Card.Stats.ShortPass     = GetS(TEXT("short_pass"), 70);
				Card.Stats.LongPass      = GetS(TEXT("long_pass"), 68);
				Card.Stats.ThroughPass   = GetS(TEXT("through_pass"), 68);
				Card.Stats.Crossing      = GetS(TEXT("crossing"), 66);
				Card.Stats.Finishing     = GetS(TEXT("finishing"), 65);
				Card.Stats.ShotPower     = GetS(TEXT("shot_power"), 70);
				Card.Stats.LongShot      = GetS(TEXT("long_shot"), 65);
				Card.Stats.Heading       = GetS(TEXT("heading"), 65);
				Card.Stats.Tackling      = GetS(TEXT("tackling"), 60);
				Card.Stats.Sliding       = GetS(TEXT("sliding"), 58);
				Card.Stats.Interception  = GetS(TEXT("interception"), 62);
				Card.Stats.Marking       = GetS(TEXT("marking"), 60);
				Card.Stats.DefAwareness  = GetS(TEXT("def_awareness"), 62);
				Card.Stats.DefEngagement = GetS(TEXT("def_engagement"), 62);
				Card.Stats.Vision        = GetS(TEXT("vision"), 70);
				Card.Stats.Positioning   = GetS(TEXT("positioning"), 70);
				Card.Stats.GKAwareness   = GetS(TEXT("gk_awareness"), 40);
				Card.Stats.GKCatching    = GetS(TEXT("gk_catching"), 40);
				Card.Stats.GKReflexes    = GetS(TEXT("gk_reflexes"), 40);
				Card.Stats.GKReach       = GetS(TEXT("gk_reach"), 40);
				Card.Stats.GKSaving      = GetS(TEXT("gk_saving"), 40);
			}
			// Snapshot BaseStats AFTER JSON stats are loaded so UI deltas reflect only real progression/coach bonuses
			Card.BaseStats = Card.Stats;
			Card.BaseOVR = Card.OVR;
			Card.bHasBaseStats = true;
			Card.MaxLevel = YFTactics::GetBaseMaxLevelForStar(Card.Star);
			YFTactics::EnsureCardDefaults(Card);
			AllPoolPlayers.Add(Card);
		}
	}

	// Parse clubs
	const TArray<TSharedPtr<FJsonValue>>* ClubsArr = nullptr;
	if (RootObj->TryGetArrayField(TEXT("clubs"), ClubsArr))
	{
		for (const TSharedPtr<FJsonValue>& Val : *ClubsArr)
		{
			const TSharedPtr<FJsonObject> Obj = Val->AsObject();
			if (!Obj.IsValid()) continue;

			FFootballClubInfo Club;
			Club.Id = Obj->GetIntegerField(TEXT("id"));
			Club.NameCN = Obj->GetStringField(TEXT("name_cn"));
			Club.NameEN = Obj->GetStringField(TEXT("name_en"));
			Club.OVR = Obj->GetIntegerField(TEXT("ovr"));

			const TArray<TSharedPtr<FJsonValue>>* Prim = nullptr;
			if (Obj->TryGetArrayField(TEXT("primary"), Prim) && Prim->Num() >= 3)
			{
				Club.PrimaryColor = FLinearColor((*Prim)[0]->AsNumber(), (*Prim)[1]->AsNumber(), (*Prim)[2]->AsNumber(), 1.f);
			}
			const TArray<TSharedPtr<FJsonValue>>* Sec = nullptr;
			if (Obj->TryGetArrayField(TEXT("secondary"), Sec) && Sec->Num() >= 3)
			{
				Club.SecondaryColor = FLinearColor((*Sec)[0]->AsNumber(), (*Sec)[1]->AsNumber(), (*Sec)[2]->AsNumber(), 1.f);
			}
			LeagueClubs.Add(Club);
		}
	}

	if (AllPoolPlayers.Num() < 22)
	{
		CreateFallbackDatabase();
	}
}

void UYFootballGameInstance::CreateFallbackDatabase()
{
	const TCHAR* Zones[4] = { TEXT("ATT"), TEXT("MID"), TEXT("DEF"), TEXT("GK") };
	for (int32 i = 0; i < 40; ++i)
	{
		FFootballPlayerCard C;
		C.Id = i + 1;
		C.Zone = static_cast<EFootballZone>(i % 4);
		C.Pos = (C.Zone == EFootballZone::GK) ? TEXT("GK") : (C.Zone == EFootballZone::DEF ? TEXT("CB") : (C.Zone == EFootballZone::MID ? TEXT("CMF") : TEXT("CF")));
		C.NameCN = FString::Printf(TEXT("球员 %s-%02d"), Zones[i % 4], i + 1);
		C.NameEN = FString::Printf(TEXT("Player_%02d"), i + 1);
		C.ClubCN = TEXT("星火竞技 FC");
		C.OVR = 66 + (i % 20);
		C.Star = FMath::Clamp((C.OVR - 58) / 6 + 1, 1, 5);
		C.MarketValueEur = ComputeMarketValueEur(C.OVR, C.Star);
		AllPoolPlayers.Add(C);
	}
	if (LeagueClubs.Num() == 0)
	{
		FFootballClubInfo Home; Home.Id = 1; Home.NameCN = UserClubNameCN; Home.NameEN = TEXT("Spark Athletic FC"); Home.OVR = 78;
		FFootballClubInfo Away; Away.Id = 2; Away.NameCN = TEXT("皇家马德里"); Away.NameEN = TEXT("Real Madrid"); Away.OVR = 85;
		Away.PrimaryColor = FLinearColor(0.95f, 0.95f, 0.98f, 1.f);
		LeagueClubs.Add(Home);
		LeagueClubs.Add(Away);
	}
}

void UYFootballGameInstance::InitStarterClubState()
{
	OwnedPlayers.Reset();
	ShirtNumbers.Reset();
    bPreserveBenchVacancies = false;
    BenchIndices.Reset();
	StartingXI.Reset();
	LedgerHistory.Reset();

	// Pick a fun, authentic starter squad of 18 players (1x5* star captain + 4x4* + 7x3* + 6x2*) balanced across GK/DEF/MID/ATT
	auto AddFromPool = [&](EFootballZone Z, int32 DesiredStar, int32 Count)
	{
		int32 Added = 0;
		for (const FFootballPlayerCard& P : AllPoolPlayers)
		{
			if (P.Zone != Z || P.Star != DesiredStar) continue;
			bool bAlready = false;
			for (const auto& O : OwnedPlayers) if (O.Id == P.Id) { bAlready = true; break; }
			if (bAlready) continue;
			OwnedPlayers.Add(P);
			if (++Added >= Count) break;
		}
		// Fallback any star in zone
		if (Added < Count)
		{
			for (const FFootballPlayerCard& P : AllPoolPlayers)
			{
				if (P.Zone != Z) continue;
				bool bAlready = false;
				for (const auto& O : OwnedPlayers) if (O.Id == P.Id) { bAlready = true; break; }
				if (bAlready) continue;
				OwnedPlayers.Add(P);
				if (++Added >= Count) break;
			}
		}
	};

	// Starter squad: 11 starters + 12 bench + extra locker reserves = 26 players so bench & locker drawers are immediately rich!
	AddFromPool(EFootballZone::GK,  4, 1);
	AddFromPool(EFootballZone::GK,  3, 2);
	AddFromPool(EFootballZone::DEF, 4, 2);
	AddFromPool(EFootballZone::DEF, 3, 4);
	AddFromPool(EFootballZone::DEF, 2, 2);
	AddFromPool(EFootballZone::MID, 5, 1);
	AddFromPool(EFootballZone::MID, 4, 2);
	AddFromPool(EFootballZone::MID, 3, 3);
	AddFromPool(EFootballZone::MID, 2, 2);
	AddFromPool(EFootballZone::ATT, 5, 1);
	AddFromPool(EFootballZone::ATT, 4, 2);
	AddFromPool(EFootballZone::ATT, 3, 2);
	AddFromPool(EFootballZone::ATT, 2, 2);

	// All starter players truly begin at Lv.1 / 0 skill points with star-governed base level caps
	for (FFootballPlayerCard& P : OwnedPlayers)
	{
		P.Level = 1;
		P.Exp = 0;
		P.SkillPoints = 0;
		P.MaxLevel = YFTactics::GetBaseMaxLevelForStar(P.Star);
		YFTactics::EnsureCardDefaults(P);
	}
	ActiveCoachId = 0;
	ActiveFormation = EFormationPreset::F_433;
	SquadSlots = YFTactics::GetFormationPresetSlots(ActiveFormation);
	AutoPickBestLineup();

	// Init 3 Youth Academy bases (Slot 0 owned Lv.1, Slots 1 & 2 purchasable)
	Academies.SetNum(3);
	const TCHAR* BaseNames[3] = { TEXT("拉玛西亚青训一号基地"), TEXT("克莱枫丹二号基地"), TEXT("阿贾克斯三号基地") };
	for (int32 i = 0; i < 3; ++i)
	{
		Academies[i].SlotIndex = i;
		Academies[i].BaseName = BaseNames[i];
		Academies[i].bOwned = (i == 0);
		Academies[i].Level = 1;
		Academies[i].FreeBuildPoints = 40;
		Academies[i].PointsA_Training = 10;
		Academies[i].PointsB_Medical = 10;
		Academies[i].PointsC_Scouting = 10;
		Academies[i].PointsD_Living = 10;
		Academies[i].CooldownDaysLeft = 0;
	}

	ActiveOpponentClubId = (LeagueClubs.Num() > 1) ? LeagueClubs[1].Id : 2;
	TotalEarnedEur = BalanceEur;
	TotalSpentEur = 0;
	TotalPlayersAcquired = OwnedPlayers.Num();
	TotalMatchesPlayed = 0;
	ChemistryScore = 20.f;
	BeforeEdit.Reset();
	TotalMatchesWon = 0;
	TotalMatchesDrawn = 0;
	TotalMatchesLost = 0;
	ClubSpiritState = FClubSpiritState();
	LastSpiritChangeMsg.Reset();
	PostLedger(TEXT("俱乐部初始注资"), 0);
	InitFinanceExtensions();
	GenerateSeasonFixtures();
	SyncWeatherForToday(false); // Stable starter day until an authoritative club snapshot arrives.
}

FString UYFootballGameInstance::GetFormattedDateString() const
{
	int32 Y = SeasonYear, M = 9, D = 1;
	YFWeather::DayOfSeasonToDate(SeasonYear, CalendarDayOfSeason, Y, M, D);
	return FString::Printf(TEXT("%04d年%02d月%02d日"), Y, M, D);
}

ESeasonType UYFootballGameInstance::GetCurrentSeason() const
{
	int32 Y = SeasonYear, M = 9, D = 1;
	YFWeather::DayOfSeasonToDate(SeasonYear, CalendarDayOfSeason, Y, M, D);
	return YFWeather::GetSeasonForMonth(M);
}

FCalendarDateInfo UYFootballGameInstance::GetDateInfo(int32 DayOffset) const
{
	FCalendarDateInfo Info;
	int32 TargetDay = CalendarDayOfSeason + DayOffset;
	int32 TargetYearBase = SeasonYear;
	while (TargetDay > 365) { TargetDay -= 365; TargetYearBase++; }
	while (TargetDay < 1) { TargetDay += 365; TargetYearBase--; }

	YFWeather::DayOfSeasonToDate(TargetYearBase, TargetDay, Info.Year, Info.Month, Info.Day);
	Info.DayOfSeason = TargetDay;
	Info.Weekday = YFWeather::GetWeekdayMon0(Info.Year, Info.Month, Info.Day);
	Info.Season = YFWeather::GetSeasonForMonth(Info.Month);
	Info.Weather = (DayOffset == 0)
		? CurrentWeather
		: YFWeather::RollDeterministicWeather(TargetYearBase, TargetDay, Info.Month);
	Info.bIsToday = (DayOffset == 0);
	Info.bIsMatchDay = false;
	for (const auto& F : LeagueFixtures)
	{
		if (F.DayOfSeason == TargetDay && (F.HomeClubId == UserClubNumericId || F.AwayClubId == UserClubNumericId))
		{
			Info.bIsMatchDay = true;
			Info.RoundNumber = F.Round;
			Info.OpponentClubId = (F.HomeClubId == UserClubNumericId) ? F.AwayClubId : F.HomeClubId;
			break;
		}
	}
	if (!Info.bIsMatchDay)
	{
		for (const auto& CF : UserCupFixtures)
		{
			if (CF.DayOfSeason == TargetDay) { Info.bIsMatchDay = true; break; }
		}
	}
	return Info;
}

TArray<FCalendarDateInfo> UYFootballGameInstance::GetMonthCalendar(int32 Year, int32 Month) const
{
	TArray<FCalendarDateInfo> Out;
	const int32 Days = YFWeather::GetDaysInMonth(Year, Month);
	Out.Reserve(Days);
	for (int32 D = 1; D <= Days; ++D)
	{
		const int32 Dos = YFWeather::DateToDayOfSeason(SeasonYear, Year, Month, D);
		FCalendarDateInfo Info;
		Info.Year = Year;
		Info.Month = Month;
		Info.Day = D;
		Info.DayOfSeason = Dos;
		Info.Weekday = YFWeather::GetWeekdayMon0(Year, Month, D);
		Info.Season = YFWeather::GetSeasonForMonth(Month);
		Info.bIsToday = (Dos == CalendarDayOfSeason);
		Info.Weather = Info.bIsToday ? CurrentWeather : YFWeather::RollDeterministicWeather(SeasonYear, Dos, Month);
		Info.bIsMatchDay = false;
		for (const auto& F : LeagueFixtures)
		{
			if (F.DayOfSeason == Dos && (F.HomeClubId == UserClubNumericId || F.AwayClubId == UserClubNumericId))
			{
				Info.bIsMatchDay = true;
				Info.RoundNumber = F.Round;
				Info.OpponentClubId = (F.HomeClubId == UserClubNumericId) ? F.AwayClubId : F.HomeClubId;
				break;
			}
		}
		if (!Info.bIsMatchDay)
		{
			for (const auto& CF : UserCupFixtures)
			{
				if (CF.DayOfSeason == Dos) { Info.bIsMatchDay = true; break; }
			}
		}
		Out.Add(Info);
	}
	return Out;
}

void UYFootballGameInstance::SyncWeatherForToday(bool bBroadcast)
{
	int32 Y = SeasonYear, M = 9, D = 1;
	YFWeather::DayOfSeasonToDate(SeasonYear, CalendarDayOfSeason, Y, M, D);
	CurrentWeather = YFWeather::RollDeterministicWeather(SeasonYear, CalendarDayOfSeason, M);
	if (bBroadcast)
	{
		OnWeatherChanged.Broadcast(YFWeather::GetSeasonForMonth(M), CurrentWeather, GetDateInfo(0));
	}
}

void UYFootballGameInstance::RollWeatherForTodayFromTimestamp(int64 TimestampTicks, int32 Salt, bool bBroadcast)
{
	int32 Y = SeasonYear, M = 9, D = 1;
	YFWeather::DayOfSeasonToDate(SeasonYear, CalendarDayOfSeason, Y, M, D);
	const ESeasonType Season = YFWeather::GetSeasonForMonth(M);
	CurrentWeather = YFWeather::RollWeatherFromTimestamp(TimestampTicks, Season, Salt);
	if (bBroadcast)
	{
		OnWeatherChanged.Broadcast(Season, CurrentWeather, GetDateInfo(0));
	}
}

FWeatherPlayerModifier UYFootballGameInstance::GetPlayerWeatherModifier(const FFootballPlayerCard& Card) const
{
	return YFWeather::ComputePlayerWeatherModifier(Card, CurrentWeather, GetCurrentSeason());
}

const FCupCalendarFixture* UYFootballGameInstance::TodayCup() const
{
    int32 Skip=CupPlayedToday;
    for (const auto& Cup:UserCupFixtures)
        if (Cup.DayOfSeason==CalendarDayOfSeason && Skip--==0) return &Cup;
    return nullptr;
}

bool UYFootballGameInstance::IsMatchDayToday() const
{
    if (TodayCup()) return true;
    return LeagueFixtures.ContainsByPredicate([this](const auto& F){
        return !F.bPlayed && F.DayOfSeason==CalendarDayOfSeason &&
            (F.HomeClubId==UserClubNumericId || F.AwayClubId==UserClubNumericId);
    });
}

int32 UYFootballGameInstance::GetDaysUntilNextMatch() const
{
    if (IsMatchDayToday()) return 0;
    int32 Next=366;
    for (const auto& F:LeagueFixtures)
        if (F.HomeClubId==UserClubNumericId || F.AwayClubId==UserClubNumericId)
            Next=FMath::Min(Next,F.DayOfSeason-CalendarDayOfSeason+
                ((F.bPlayed || F.DayOfSeason<=CalendarDayOfSeason)?365:0));
    for (const auto& C:UserCupFixtures)
        Next=FMath::Min(Next,C.DayOfSeason-CalendarDayOfSeason+(C.DayOfSeason<=CalendarDayOfSeason?365:0));
    return Next;
}

int32 UYFootballGameInstance::NextOpponent() const
{
    const int32 Offset=GetDaysUntilNextMatch();
    const int32 Day=(CalendarDayOfSeason+Offset-1)%365+1;
    const auto* Cup=Offset==0?TodayCup():UserCupFixtures.FindByPredicate([Day](const auto& C){return C.DayOfSeason==Day;});
    if (Cup)
    {
        const int32 Opp=FCString::Atoi(*(Cup->bIsHome?Cup->AwayToken:Cup->HomeToken));
        if (Opp>0) return Opp;
    }
    for (const auto& F:LeagueFixtures)
    {
        if (F.DayOfSeason!=Day) continue;
        if (F.HomeClubId==UserClubNumericId) return F.AwayClubId;
        if (F.AwayClubId==UserClubNumericId) return F.HomeClubId;
    }
    return ActiveOpponentClubId;
}

FString UYFootballGameInstance::UserCrest() const
{
    for (const auto& Club:AllClubsV2)
        if (Club.TeamId==UserClubId && !Club.UECrest.IsEmpty()) return Club.UECrest;
    return ResolveClubCrestPathByName(UserClubNameCN);
}

FFootballClubInfo UYFootballGameInstance::GetClubById(int32 ClubId) const
{
	for (const auto& C : LeagueClubs)
	{
		if (C.Id == ClubId) return C;
	}
	// A visiting cup side can be outside the user's league.
	for (const auto& Entry : AllClubsV2)
	{
		if (Entry.TeamId != FString::FromInt(ClubId)) continue;
		FFootballClubInfo Club;
		Club.Id = ClubId;
		Club.TeamIdStr = Entry.TeamId;
		Club.NameCN = Entry.NameCN;
		Club.NameEN = Entry.NameEN;
		Club.UECrest = Entry.UECrest;
		Club.OVR = FMath::RoundToInt(Entry.Best11OVR);
		return Club;
	}
	for (const auto& Cup:UserCupFixtures)
    {
        const auto& Other=Cup.bIsHome?Cup.AwayToken:Cup.HomeToken;
        if (FCString::Atoi(*Other)!=ClubId) continue;
        FFootballClubInfo Visitor;
        Visitor.Id=ClubId;
        Visitor.TeamIdStr=Other;
        Visitor.NameCN=Cup.OpponentLabel;
        Visitor.UECrest=Cup.OpponentCrest;
        return Visitor;
    }
    return LeagueClubs.Num() > 0 ? LeagueClubs[0] : FFootballClubInfo();
}

float UYFootballGameInstance::GetTeamAverageOVR() const
{
	return GetSquadLineBalance().EffectiveTeamOVR;
}

TArray<FVector2D> UYFootballGameInstance::GetFormationAnchorNormPositions(EFormationPreset Preset) const
{
	const auto Slots = (Preset == ActiveFormation && SquadSlots.Num() == 11)
		? SquadSlots
		: YFTactics::GetFormationPresetSlots(Preset);
	TArray<FVector2D> Out;
	Out.Reserve(Slots.Num());
	for (const auto& S : Slots) Out.Add(FVector2D(S.NormX, S.NormY));
	return Out;
}

void UYFootballGameInstance::PostLedger(const FString& Category, int64 DeltaEur)
{
	BalanceEur += DeltaEur;
	if (DeltaEur > 0) TotalEarnedEur += DeltaEur;
	else if (DeltaEur < 0) TotalSpentEur += (-DeltaEur);
	FLedgerEntry E;
	E.DateStr = GetFormattedDateString();
	E.Category = Category;
	E.DeltaEur = DeltaEur;
	E.BalanceAfter = BalanceEur;
	LedgerHistory.Insert(E, 0);
	if (LedgerHistory.Num() > 40)
	{
		LedgerHistory.SetNum(40);
	}
}

void UYFootballGameInstance::EnsureSquadIntegrity()
{
	if (SquadSlots.Num() != 11)
	{
		SquadSlots = YFTactics::GetFormationPresetSlots(ActiveFormation);
	}
	for (FFootballPlayerCard& P : OwnedPlayers)
	{
		YFTactics::EnsureCardDefaults(P);
	}
	// Remove invalid/duplicate indices from StartingXI & BenchIndices
	TSet<int32> Used;
	for (int32 i = StartingXI.Num() - 1; i >= 0; --i)
	{
		if (!OwnedPlayers.IsValidIndex(StartingXI[i]) || Used.Contains(StartingXI[i]))
			StartingXI.RemoveAt(i);
		else
			Used.Add(StartingXI[i]);
	}
	for (int32 i = 0; i < OwnedPlayers.Num() && StartingXI.Num() < 11; ++i)
	{
		if (!Used.Contains(i)) { StartingXI.Add(i); Used.Add(i); }
	}
	for (int32 i = BenchIndices.Num() - 1; i >= 0; --i)
	{
		if (!OwnedPlayers.IsValidIndex(BenchIndices[i]) || Used.Contains(BenchIndices[i]))
			BenchIndices.RemoveAt(i);
		else
			Used.Add(BenchIndices[i]);
	}
	if (BenchIndices.Num() > YFTactics::BenchSlotCount) BenchIndices.SetNum(YFTactics::BenchSlotCount);
	// An explicitly vacated seat must remain free after saving or changing formations.
    if (BenchIndices.Num() >= YFTactics::BenchSlotCount) bPreserveBenchVacancies = false;
	if (!bPreserveBenchVacancies && BenchIndices.Num() < YFTactics::BenchSlotCount)
	{
		TArray<int32> Rest;
		for (int32 i = 0; i < OwnedPlayers.Num(); ++i) if (!Used.Contains(i)) Rest.Add(i);
		Rest.Sort([this](int32 A, int32 B) { return OwnedPlayers[A].OVR > OwnedPlayers[B].OVR; });
		for (int32 Idx : Rest)
		{
			if (BenchIndices.Num() >= YFTactics::BenchSlotCount) break;
			BenchIndices.Add(Idx);
		}
	}
	RefreshShirtNumbers();
}

void UYFootballGameInstance::AutoPickBestLineup()
{
	BeginLineupEdit();
	if (SquadSlots.Num() != 11) SquadSlots = YFTactics::GetFormationPresetSlots(ActiveFormation);
	for (FFootballPlayerCard& P : OwnedPlayers) YFTactics::EnsureCardDefaults(P);

	// Candidate pool = existing starters + bench (if fewer than 11, allow all owned players)
	TArray<int32> Pool;
	for (int32 Idx : StartingXI) if (OwnedPlayers.IsValidIndex(Idx) && !Pool.Contains(Idx)) Pool.Add(Idx);
	for (int32 Idx : BenchIndices) if (OwnedPlayers.IsValidIndex(Idx) && !Pool.Contains(Idx)) Pool.Add(Idx);
	if (Pool.Num() < 11)
	{
		for (int32 i = 0; i < OwnedPlayers.Num(); ++i) if (!Pool.Contains(i)) Pool.Add(i);
	}

	const FCoachInfo Coach = GetActiveCoach();
	StartingXI.SetNumZeroed(11);
	TSet<int32> Used;
	for (int32 s = 0; s < 11; ++s)
	{
		const FString& SlotPos = SquadSlots[s].Pos;
		int32 BestIdx = -1;
		float BestScore = -999.f;
		for (int32 Idx : Pool)
		{
			if (Used.Contains(Idx)) continue;
			const auto& P = OwnedPlayers[Idx];
			const int32 EffOVR = YFTactics::ComputeEffectiveSlotOVR(P, SlotPos, Coach);
			const int32 Prof = YFTactics::GetPositionProficiency(P, SlotPos);
			const float Score = EffOVR * (0.80f + 0.20f * (P.Energy / 100.f)) + Prof * 8.f;
			if (Score > BestScore) { BestScore = Score; BestIdx = Idx; }
		}
		if (BestIdx < 0)
		{
			for (int32 i = 0; i < OwnedPlayers.Num(); ++i) if (!Used.Contains(i)) { BestIdx = i; break; }
		}
		if (BestIdx >= 0) { StartingXI[s] = BestIdx; Used.Add(BestIdx); }
	}
	// Put remaining pool candidates back into Bench first, then top up to 12
	TArray<int32> OldPool = Pool;
	BenchIndices.Reset();
	for (int32 Idx : OldPool)
	{
		if (!Used.Contains(Idx) && BenchIndices.Num() < YFTactics::BenchSlotCount) BenchIndices.Add(Idx);
	}
	EnsureSquadIntegrity();
}

bool UYFootballGameInstance::SwapStartingPlayer(int32 StartingSlotIdx, int32 OwnedPlayerIdx)
{
	if (!StartingXI.IsValidIndex(StartingSlotIdx) || !OwnedPlayers.IsValidIndex(OwnedPlayerIdx))
	{
		return false;
	}
	const int32 OldStarter = StartingXI[StartingSlotIdx];
	if (OldStarter == OwnedPlayerIdx) return true;
	BeginLineupEdit();

	const int32 ExistingSlot = StartingXI.Find(OwnedPlayerIdx);
	if (ExistingSlot != INDEX_NONE)
	{
		Swap(StartingXI[StartingSlotIdx], StartingXI[ExistingSlot]);
	}
	else
	{
		const int32 BenchPos = BenchIndices.Find(OwnedPlayerIdx);
		StartingXI[StartingSlotIdx] = OwnedPlayerIdx;
		if (BenchPos != INDEX_NONE)
		{
			BenchIndices[BenchPos] = OldStarter;
		}
	}
	EnsureSquadIntegrity();
	return true;
}

void UYFootballGameInstance::SetFormation(EFormationPreset NewPreset)
{
	BeginLineupEdit();
	ActiveFormation = NewPreset;
	SquadSlots = YFTactics::GetFormationPresetSlots(NewPreset);
	AutoPickBestLineup();
}

void UYFootballGameInstance::SetCoach(int32 CoachId)
{
	ActiveCoachId = FMath::Clamp(CoachId, 0, YFTactics::GetPresetCoaches().Num() - 1);
}

void UYFootballGameInstance::SetCoachAndFormation(int32 CoachId, EFormationPreset NewPreset)
{
	SetCoach(CoachId);
	SetFormation(NewPreset);
}

FCoachInfo UYFootballGameInstance::GetActiveCoach() const
{
	return YFTactics::GetCoachById(ActiveCoachId);
}

FLineBalanceSummary UYFootballGameInstance::GetSquadLineBalance() const
{
	const auto Slots = (SquadSlots.Num() == 11) ? SquadSlots : YFTactics::GetFormationPresetSlots(ActiveFormation);
	return YFTactics::EvaluateLineBalance(OwnedPlayers, StartingXI, Slots, GetActiveCoach());
}

void UYFootballGameInstance::MoveSquadSlotCoord(int32 SlotIdx, float NewNormX, float NewNormY)
{
	if (SquadSlots.Num() != 11) SquadSlots = YFTactics::GetFormationPresetSlots(ActiveFormation);
	if (!SquadSlots.IsValidIndex(SlotIdx) || SlotIdx == 0) return; // GK box is fixed!
	BeginLineupEdit();
	const FVector2D C = YFTactics::ClampOutfieldCoord(NewNormX, NewNormY);
	SquadSlots[SlotIdx].NormX = C.X;
	SquadSlots[SlotIdx].NormY = C.Y;
	YFTactics::ResolveAntiOverlap(SquadSlots, SlotIdx);
	const auto Allowed = YFTactics::GetAllowedPositionsAtCoord(SquadSlots[SlotIdx].NormX, SquadSlots[SlotIdx].NormY, false);
	if (!Allowed.Contains(SquadSlots[SlotIdx].Pos))
	{
		SquadSlots[SlotIdx].Pos = Allowed[0];
		SquadSlots[SlotIdx].Role = YFTactics::GetDefaultRoleForPosition(SquadSlots[SlotIdx].Pos);
	}
}

void UYFootballGameInstance::SetSlotPosition(int32 SlotIdx, const FString& NewPos)
{
	if (SquadSlots.Num() != 11) SquadSlots = YFTactics::GetFormationPresetSlots(ActiveFormation);
	if (!SquadSlots.IsValidIndex(SlotIdx) || SlotIdx == 0) return;

	BeginLineupEdit();
	SquadSlots[SlotIdx].Pos = NewPos;
	const auto& Roles = YFTactics::GetRolesForPosition(NewPos);
	if (!Roles.Contains(SquadSlots[SlotIdx].Role))
	{
		SquadSlots[SlotIdx].Role = YFTactics::GetDefaultRoleForPosition(NewPos);
	}
}

void UYFootballGameInstance::SetPlayerTacticalRole(int32 OwnedPlayerIdx, const FString& NewRole)
{
	if (!OwnedPlayers.IsValidIndex(OwnedPlayerIdx)) return;
	OwnedPlayers[OwnedPlayerIdx].TacticalRole = NewRole;
	const int32 SlotIdx = StartingXI.Find(OwnedPlayerIdx);
	if (SquadSlots.IsValidIndex(SlotIdx))
	{
		SquadSlots[SlotIdx].Role = NewRole;
	}
}

bool UYFootballGameInstance::TrainPlayerDaily(int32 OwnedPlayerIdx, FString& OutMsg)
{
	if (!OwnedPlayers.IsValidIndex(OwnedPlayerIdx)) { OutMsg = TEXT("无效球员"); return false; }
	FFootballPlayerCard& P = OwnedPlayers[OwnedPlayerIdx];
	YFTactics::EnsureCardDefaults(P);
	if (P.Level >= P.MaxLevel) { OutMsg = TEXT("该球员已满级"); return false; }
	if (P.DailyTrainCount >= 2) { OutMsg = TEXT("今日训练次数已用完（推进天数重置）"); return false; }
	if (P.Energy < 28.f) { OutMsg = TEXT("球员精力不足 28%，请休息恢复后再训练"); return false; }

	const int32 OldLv = P.Level;
	const int32 OldSP = P.SkillPoints;
    const int Cloud=SponsorGrade(ClubEconomy::Orbit);
    const int Youth=P.Age<=21?SponsorGrade(ClubEconomy::Junior):0;
    const int Senior=P.Age>=30?SponsorGrade(ClubEconomy::Veteran):0;
    const int Extra=P.DailyTrainCount==1?SponsorGrade(ClubEconomy::Double):0;
    const int CostPct=100+(Cloud?5+Cloud*5:0)+6*Youth-15*Senior+15*Extra-10*SponsorGrade(ClubEconomy::Light);
    const float TrainingCost=14.f*FMath::Max(15,CostPct)/100.f;
    if (P.Energy<TrainingCost) { OutMsg=TEXT("赞助训练计划消耗较高，请先恢复精力"); return false; }
    P.Energy-=TrainingCost;
    P.DailyTrainCount++;
    const float ExpMul=YFTeamSpirit::GetTrainingExpMultiplier(ClubSpiritState)+(.12f*Youth-.05f*Senior+.20f*Extra);
    const int32 Gain=FMath::RoundToInt((120+(Academies.Num()>0?Academies[0].Level*12:0))*ExpMul);
	YFTactics::GrantPlayerExp(P, Gain);
	if (P.Level > OldLv)
		OutMsg = FString::Printf(TEXT("%s 训练 +%d EXP · 升至 Lv.%d（获得 +%d 技能点！）"), *P.NameCN, Gain, P.Level, P.SkillPoints - OldSP);
	else
		OutMsg = FString::Printf(TEXT("%s 训练 +%d EXP（%d/%d）"), *P.NameCN, Gain, P.Exp, YFTactics::GetExpForNextLevel(P.Level));
    OutMsg+=FString::Printf(TEXT(" · 精力 −%.1f"),TrainingCost);
	SaveLocalClubCache();
	PushPlayerStateToServer();
	return true;
}

TArray<int32> UYFootballGameInstance::GetLockerReserveIndices() const
{
	TArray<int32> Out;
	for (int32 i = 0; i < OwnedPlayers.Num(); ++i)
	{
		if (!StartingXI.Contains(i) && !BenchIndices.Contains(i)) Out.Add(i);
	}
	return Out;
}

bool UYFootballGameInstance::PullGacha(int32 PullCount, EFootballZone TargetZone, TArray<FGachaPullResult>& OutResults, FString& OutError)
{
	OutResults.Reset();
	if (PullCount != 1 && PullCount != 10)
	{
		OutError = TEXT("仅支持单抽或十抽");
		return false;
	}

	if (!IsLocalCareer() || !bClubSelected || AllPoolPlayers.IsEmpty()) { OutError=TEXT("请先进入本地生涯"); return false; }
    const bool Free=PullCount==10 && HasFreeTen();
    const int64 CostEur = Free ? 0 : (PullCount == 10) ? 90000 : 10000;
	if (!Free && BalanceEur < CostEur)
	{
		OutError = TEXT("余额不足");
		return false;
	}

	if (Free) FirstWinTen=TEXT("spent");
    GachaTargetZone = TargetZone;
	PostLedger(PullCount == 10 ? TEXT("卡池十连抽") : TEXT("卡池单抽"), -CostEur);

	for (int32 i = 0; i < PullCount; ++i)
	{
		FGachaPullResult Res;

		// 1) Orthogonal 10-pull target zone hard pity (doc/01 & doc/20)
		EFootballZone RolledZone = TargetZone;
		if (GachaZonePityCount >= 9)
		{
			RolledZone = TargetZone;
			Res.bTriggeredZonePity = true;
		}
		else
		{
			const float ZRoll = FMath::FRand();
			if (ZRoll < 0.34f) RolledZone = TargetZone; // boosted rate-up
			else RolledZone = static_cast<EFootballZone>(FMath::RandRange(0, 3));
		}

		if (RolledZone == TargetZone)
		{
			GachaZonePityCount = 0; // Reset immediately on hit!
		}
		else
		{
			GachaZonePityCount++;
		}

		// 2) Orthogonal 40-pull 5* soft/hard pity (doc/01 & doc/20)
		int32 RolledStar = 2;
		const float FiveStarChance = (GachaFiveStarPityCount >= 39) ? 1.0f : (GachaFiveStarPityCount >= 30 ? 0.14f : 0.045f);
		const float SRoll = FMath::FRand();
		if (SRoll < FiveStarChance)
		{
			RolledStar = 5;
			if (GachaFiveStarPityCount >= 39) Res.bTriggeredFiveStarPity = true;
			GachaFiveStarPityCount = 0;
		}
		else
		{
			GachaFiveStarPityCount++;
			if (SRoll < FiveStarChance + 0.16f) RolledStar = 4;
			else if (SRoll < FiveStarChance + 0.48f) RolledStar = 3;
			else if (SRoll < FiveStarChance + 0.80f) RolledStar = 2;
			else RolledStar = 1;
		}

		// 3) Sample player from AllPoolPlayers matching (RolledZone, RolledStar)
		TArray<int32> Candidates;
		for (int32 idx = 0; idx < AllPoolPlayers.Num(); ++idx)
		{
			if (AllPoolPlayers[idx].Zone == RolledZone && AllPoolPlayers[idx].Star == RolledStar)
			{
				Candidates.Add(idx);
			}
		}
		if (Candidates.Num() == 0)
		{
			for (int32 idx = 0; idx < AllPoolPlayers.Num(); ++idx)
			{
				if (AllPoolPlayers[idx].Zone == RolledZone) Candidates.Add(idx);
			}
		}
		if (Candidates.Num() == 0 && AllPoolPlayers.Num() > 0)
		{
			Candidates.Add(FMath::RandRange(0, AllPoolPlayers.Num() - 1));
		}

		const FFootballPlayerCard Drawn = AllPoolPlayers[Candidates[FMath::RandRange(0, Candidates.Num() - 1)]];
		Res.Player = Drawn;

		// Duplicate handling: give 15% EUR compensation & +1 OVR breakthrough (up to 99)
		int32 ExistingIdx = INDEX_NONE;
		for (int32 o = 0; o < OwnedPlayers.Num(); ++o)
		{
			if (OwnedPlayers[o].Id == Drawn.Id && OwnedPlayers[o].NameCN==Drawn.NameCN) { ExistingIdx = o; break; }
		}
		if (ExistingIdx != INDEX_NONE)
		{
			Res.bIsDuplicate = true;
			Res.DuplicateRefundEur = FMath::Max<int64>(1500, Drawn.MarketValueEur / 8);
			OwnedPlayers[ExistingIdx].OVR = FMath::Min(99, OwnedPlayers[ExistingIdx].OVR + 1);
			OwnedPlayers[ExistingIdx].Level = FMath::Min(30, OwnedPlayers[ExistingIdx].Level + 1);
			PostLedger(FString::Printf(TEXT("重复卡补偿 (%s)"), *Drawn.NameCN), Res.DuplicateRefundEur);
		}
		else
		{
			OwnedPlayers.Add(Drawn);
			TotalPlayersAcquired++;
		}
		OutResults.Add(Res);
	}
	return true;
}

int64 UYFootballGameInstance::GetAcademyBuyCost(int32 SlotIdx) const
{
	return (SlotIdx == 0) ? 0 : (SlotIdx == 1 ? 180000 : 320000);
}

int64 UYFootballGameInstance::GetAcademyUpgradeCost(int32 Level) const
{
	// Scaled so Lv1->Lv10 cumulative is ~2,000,000 EUR (doc/02)
	static const int64 Costs[10] = { 0, 80000, 120000, 160000, 200000, 240000, 280000, 320000, 300000, 300000 };
	return (Level >= 1 && Level < 10) ? Costs[Level]*(100-12*SponsorGrade(ClubEconomy::Academy))/100 : 0;
}

bool UYFootballGameInstance::BuyAcademyBase(int32 SlotIdx, FString& OutMsg)
{
	if (!Academies.IsValidIndex(SlotIdx)) { OutMsg = TEXT("无效基地编号"); return false; }
	if (Academies[SlotIdx].bOwned) { OutMsg = TEXT("已拥有该青训基地"); return false; }
	const int64 Cost = GetAcademyBuyCost(SlotIdx);
	if (BalanceEur < Cost) { OutMsg = FString::Printf(TEXT("余额不足，需 €%lld"), Cost); return false; }
	PostLedger(FString::Printf(TEXT("购置青训基地：%s"), *Academies[SlotIdx].BaseName), -Cost);
	Academies[SlotIdx].bOwned = true;
	OutMsg = TEXT("成功购置青训基地！");
	return true;
}

bool UYFootballGameInstance::UpgradeAcademyBase(int32 SlotIdx, FString& OutMsg)
{
	if (!Academies.IsValidIndex(SlotIdx) || !Academies[SlotIdx].bOwned) { OutMsg = TEXT("基地未解锁"); return false; }
	FYouthAcademyBase& B = Academies[SlotIdx];
	if (B.Level >= 10) { OutMsg = TEXT("已达满级 Lv.10"); return false; }
	const int64 Cost = GetAcademyUpgradeCost(B.Level);
	if (BalanceEur < Cost) { OutMsg = FString::Printf(TEXT("升级需 €%lld，余额不足"), Cost); return false; }
	PostLedger(FString::Printf(TEXT("升级 %s Lv.%d->Lv.%d"), *B.BaseName, B.Level, B.Level + 1), -Cost);
	B.Level++;
	B.FreeBuildPoints += 150;
	OutMsg = FString::Printf(TEXT("升级成功！当前 Lv.%d，冷却底线 %d 天"), B.Level, B.GetMaxCooldownDays());
	return true;
}

bool UYFootballGameInstance::AllocateAcademyPoint(int32 SlotIdx, int32 CategoryABCD, FString& OutMsg)
{
	if (!Academies.IsValidIndex(SlotIdx) || !Academies[SlotIdx].bOwned) return false;
	FYouthAcademyBase& B = Academies[SlotIdx];
	const int32 Step = FMath::Min(10, B.FreeBuildPoints);
	if (Step <= 0) { OutMsg = TEXT("可用建设点数不足，请升级基地"); return false; }
	B.FreeBuildPoints -= Step;
	switch (CategoryABCD)
	{
	case 0: B.PointsA_Training += Step; break;
	case 1: B.PointsB_Medical += Step; break;
	case 2: B.PointsC_Scouting += Step; break;
	default: B.PointsD_Living += Step; break;
	}
	OutMsg = TEXT("建设点数已分配");
	return true;
}

bool UYFootballGameInstance::DispatchScout(int32 SlotIdx, int32 Tier1To7, FString& OutMsg)
{
	if (!Academies.IsValidIndex(SlotIdx) || !Academies[SlotIdx].bOwned) { OutMsg = TEXT("基地未解锁"); return false; }
	FYouthAcademyBase& B = Academies[SlotIdx];
	if (B.CooldownDaysLeft > 0) { OutMsg = FString::Printf(TEXT("基地孵化冷却中，剩余 %d 天"), B.CooldownDaysLeft); return false; }
	if (B.ScoutDaysLeft > 0) { OutMsg = FString::Printf(TEXT("球探外出考察中，剩余 %d 天"), B.ScoutDaysLeft); return false; }

	const int32 Tier = FMath::Clamp(Tier1To7, 1, 7);
	const int64 Cost = 4000LL * Tier * Tier;
	if (BalanceEur < Cost) { OutMsg = FString::Printf(TEXT("派遣 %d 档球探需 €%lld"), Tier, Cost); return false; }
	PostLedger(FString::Printf(TEXT("派遣%d档青训球探 (%s)"), Tier, *B.BaseName), -Cost);

	B.ScoutTier = Tier;
	B.ScoutDaysLeft = FMath::Clamp(5 + Tier * 2, 7, 21)-2*SponsorGrade(ClubEconomy::Scout); // Fast responsive primary-build expedition
	OutMsg = FString::Printf(TEXT("已派遣 %d 档球探，预计 %d 天带回新星！"), Tier, B.ScoutDaysLeft);
	return true;
}

bool UYFootballGameInstance::ClaimAcademyGraduate(int32 SlotIdx, FString& OutMsg)
{
	if (!Academies.IsValidIndex(SlotIdx) || !Academies[SlotIdx].bHasGraduateReady) { OutMsg = TEXT("暂无待签约青训毕业生"); return false; }
	FYouthAcademyBase& B = Academies[SlotIdx];
	if(IsLocalCareer() && (B.ReadyGraduate.Series!=TEXT("普通") || !B.ReadyGraduate.ServerCardId.IsEmpty() || !B.ReadyGraduate.ArtKey.IsEmpty()))
    {
        OutMsg=TEXT("本地生涯仅限普通球员");
        return false;
    }
    OwnedPlayers.Add(B.ReadyGraduate);
	TotalPlayersAcquired++;
	OutMsg = FString::Printf(TEXT("成功提拔青训天才 %s (%d★ OVR %d) 至一线队！"), *B.ReadyGraduate.NameCN, B.ReadyGraduate.Star, B.ReadyGraduate.OVR);
	B.bHasGraduateReady = false;
	B.CooldownDaysLeft = B.GetMaxCooldownDays();
	return true;
}

int64 UYFootballGameInstance::GetStadiumUpgradeCost() const
{
	return (StadiumLevel < 10) ? (60000LL * StadiumLevel)*(100-10*SponsorGrade(ClubEconomy::Build))/100 : 0;
}

int32 UYFootballGameInstance::GetStadiumCapacity() const
{
	return 8000 + (StadiumLevel - 1) * 7500;
}

bool UYFootballGameInstance::UpgradeStadium(FString& OutMsg)
{
	if (StadiumLevel >= 10) { OutMsg = TEXT("球场已达 Lv.10 顶配"); return false; }
	const int64 Cost = GetStadiumUpgradeCost();
	if (BalanceEur < Cost) { OutMsg = FString::Printf(TEXT("扩建球场需 €%lld"), Cost); return false; }
	PostLedger(FString::Printf(TEXT("球场扩建 Lv.%d->Lv.%d"), StadiumLevel, StadiumLevel + 1), -Cost);
	StadiumLevel++;
	OutMsg = FString::Printf(TEXT("球场升级至 Lv.%d，容量 %d 人！"), StadiumLevel, GetStadiumCapacity());
	return true;
}

void UYFootballGameInstance::TickDailyAcademiesAndEnergy()
{
	// Daily player energy recovery (with reserved Team Spirit hook) & reset daily training limit
	const float SpiritEnergyBonus = YFTeamSpirit::GetEnergyRecoveryDelta(ClubSpiritState);
	for (FFootballPlayerCard& P : OwnedPlayers)
	{
		P.Energy = FMath::Min(100.f, P.Energy + 6.5f + SpiritEnergyBonus);
		P.DailyTrainCount = 0;
	}
	YFTeamSpirit::TickDailySpirits(ClubSpiritState);

	// Daily youth academy cooldowns & scout returns
	for (FYouthAcademyBase& B : Academies)
	{
		if (!B.bOwned) continue;
		if (B.CooldownDaysLeft > 0) B.CooldownDaysLeft--;
		if (B.ScoutDaysLeft > 0)
		{
			B.ScoutDaysLeft--;
			if (B.ScoutDaysLeft == 0)
			{
				// Generate academy graduate based on Level, ScoutTier, and A/B/C/D balance!
				const int32 MinP = FMath::Min(FMath::Min(B.PointsA_Training, B.PointsB_Medical), FMath::Min(B.PointsC_Scouting, B.PointsD_Living));
				const int32 MaxP = FMath::Max(FMath::Max(B.PointsA_Training, B.PointsB_Medical), FMath::Max(B.PointsC_Scouting, B.PointsD_Living));
				const float BalanceFactor = (MaxP > 0) ? (float)MinP / (float)MaxP : 1.0f; // penalizes 8/0/0/0 extreme build!

				const float BaseOVR = 60.f + B.Level * 1.8f + B.ScoutTier * 2.1f * (0.55f + 0.45f * BalanceFactor) + FMath::FRandRange(-4.f, 6.f);
				const int32 GradOVR = FMath::Clamp(FMath::RoundToInt(BaseOVR), 60, 88);
				const int32 GradStar = (GradOVR >= 82) ? 5 : (GradOVR >= 76 ? 4 : (GradOVR >= 70 ? 3 : (GradOVR >= 64 ? 2 : 1)));

				// Pick a template card from pool so portrait & skills feel real
				FFootballPlayerCard Grad;
				if (AllPoolPlayers.Num() > 0)
				{
					Grad = AllPoolPlayers[FMath::RandRange(0, AllPoolPlayers.Num() - 1)];
				}
				static const TCHAR* YouthSurnames[8] = { TEXT("林"), TEXT("陈"), TEXT("卡洛斯·"), TEXT("卢卡·"), TEXT("马尔科·"), TEXT("莱昂·"), TEXT("雨果·"), TEXT("埃里克·") };
				static const TCHAR* YouthGiven[8] = { TEXT("星辰"), TEXT("明轩"), TEXT("门德斯"), TEXT("佩德罗"), TEXT("罗西"), TEXT("席尔瓦"), TEXT("莫雷诺"), TEXT("贝尔纳") };
				Grad.Id = 90000 + CalendarDayOfSeason * 10 + B.SlotIndex;
				Grad.NameCN = FString::Printf(TEXT("%s%s (青训)"), YouthSurnames[FMath::RandRange(0, 7)], YouthGiven[FMath::RandRange(0, 7)]);
				Grad.Age = FMath::RandRange(16, 18);
				Grad.OVR = GradOVR;
				Grad.Star = GradStar;
				Grad.ClubCN = UserClubNameCN;
				Grad.bIsAcademyGraduate = true;
				Grad.MarketValueEur = ComputeMarketValueEur(GradOVR, GradStar);

				B.ReadyGraduate = Grad;
				B.bHasGraduateReady = true;
				B.ScoutTier = 0;
			}
		}
	}
}

void UYFootballGameInstance::AdvanceOneDay()
{
	if (IsMatchDayToday()) return;
    CupPlayedToday=0;
    TickContracts();
    CalendarDayOfSeason++;
	if (CalendarDayOfSeason > 365)
	{
		CalendarDayOfSeason = 1;
		SeasonYear++;
        BeginSponsorSeason();
        const int64 YearTax=EstimateFFPTaxEur();
        RestoreVenueSchedule();
		CurrentRoundIndex = 0;
		// June 30 Cashflow FFP Progressive Tax check (doc/03 & doc/21)
		const int64 Tax = YearTax;
		PostLedger(TEXT("赛季财政公平现金流税"), -Tax);
	}
	TickDailyAcademiesAndEnergy();

	ActiveOpponentClubId=NextOpponent();
    for (const auto& F:LeagueFixtures)
        if (!F.bPlayed && F.DayOfSeason==CalendarDayOfSeason &&
            (F.HomeClubId==UserClubNumericId || F.AwayClubId==UserClubNumericId))
            CurrentRoundIndex=F.Round-1;
    if (GetDateInfo(0).Day==1)
	{
		TickMonthlyFinance();
	}
	// Roll tomorrow's weather using click timestamp + season probabilities (never shown in calendar beforehand!)
	RollWeatherForTodayFromTimestamp(FDateTime::UtcNow().GetTicks(), CalendarDayOfSeason * 31 + SeasonYear, true);
}

TArray<FFootballPlayerCard> UYFootballGameInstance::GetStartingXICards() const
{
	TArray<FFootballPlayerCard> Out;
	for (int32 Idx : StartingXI)
	{
		if (OwnedPlayers.IsValidIndex(Idx))
		{
			Out.Add(OwnedPlayers[Idx]);
		}
	}
	while (Out.Num() < 11 && AllPoolPlayers.Num() > 0)
	{
		Out.Add(AllPoolPlayers[Out.Num() % AllPoolPlayers.Num()]);
	}
	return Out;
}

TArray<FFootballPlayerCard> UYFootballGameInstance::BuildOpponentXICards(int32 OpponentClubId) const
{
	const FFootballClubInfo Opp = GetClubById(OpponentClubId);
	TArray<FFootballPlayerCard> Out;
	auto PickBest = [&](EFootballZone Z, int32 Count)
	{
		TArray<FFootballPlayerCard> Matches;
		for (const auto& P : AllPoolPlayers)
		{
			if (P.Zone == Z) Matches.Add(P);
		}
		Matches.Sort([&](const FFootballPlayerCard& A, const FFootballPlayerCard& B)
		{
			return FMath::Abs(A.OVR - Opp.OVR) < FMath::Abs(B.OVR - Opp.OVR);
		});
		for (int32 i = 0; i < Count && i < Matches.Num(); ++i)
		{
			Out.Add(Matches[i]);
		}
	};

	PickBest(EFootballZone::GK,  1);
	PickBest(EFootballZone::DEF, 4);
	PickBest(EFootballZone::MID, 3);
	PickBest(EFootballZone::ATT, 3);
	while (Out.Num() < 11 && AllPoolPlayers.Num() > 0)
	{
		Out.Add(AllPoolPlayers[Out.Num() % AllPoolPlayers.Num()]);
	}
	return Out;
}

FMatchSettlementReport UYFootballGameInstance::RunQuickSimMatch()
{
	if (bClubSelected && !IsMatchDayToday()) return {};
    // Statistically aligned Poisson Quick-Sim powered by Role-Weighted Ratings + ATT/MID/DEF Line Balance + Team Spirits!
	ResolveMatchVenue(ActiveOpponentClubId);
	const FFootballClubInfo Opp = GetClubById(ActiveOpponentClubId);
	const FLineBalanceSummary Bal = GetSquadLineBalance();
    // The simulator has no individual touches. Weight the same contract stats
    // as the live team, including keeper, build-up play and aerial advantages.
    float SpiritAttDelta=0.f, SpiritDefDelta=0.f;
    for (const auto& A:ClubSpiritState.ActiveSpirits)
    {
        const auto* Def=YFTeamSpirit::FindSpiritDef(A.SpiritId);
        if (!Def) continue;
        const auto& B=Def->StatDelta;
        const float Attack=B.Positioning+B.Finishing+B.Speed+B.Burst+B.Dribbling
            +.7f*(B.ShotPower+B.LongShot+B.Heading+B.Jumping+B.Crossing)
            +.6f*(B.FirstTouch+B.BallControl+B.Vision+B.LongPass+B.ThroughPass+B.ShortPass);
        const float Defense=B.Tackling+B.Interception+B.Marking+B.Balance+B.Strength
            +.7f*(B.DefEngagement+B.Agility+B.Stamina)+B.GKReflexes+B.GKCatching;
        SpiritAttDelta+=(Def->AllStatsDelta+.25f*Attack)*.6f;
        SpiritDefDelta+=(Def->AllStatsDelta+.25f*Defense)*.6f;
    }
	const auto Kickoff = PreviewChemistry();
	const float HomeOvr = Bal.EffectiveTeamOVR * (1.f + Kickoff.BonusPct() / 300.f) + (SpiritAttDelta + SpiritDefDelta) * 0.5f;
	const float AwayOvr = (float)Opp.OVR;
	const float Diff = (HomeOvr - AwayOvr) / 10.f;

	const float LambdaH = FMath::Clamp(1.38f * FMath::Exp(0.28f * Diff) * Bal.AttackFactor * (0.85f + 0.15f * Bal.MidfieldFactor), 0.25f, 4.6f);
	const float LambdaA = FMath::Clamp(1.18f * FMath::Exp(-0.28f * Diff) / FMath::Clamp(Bal.DefenseFactor, 0.55f, 1.35f), 0.25f, 4.6f);

	auto SamplePoisson = [](float Lambda) -> int32
	{
		const float L = FMath::Exp(-Lambda);
		int32 K = 0;
		float P = 1.f;
		do { ++K; P *= FMath::FRand(); } while (P > L && K < 9);
		return K - 1;
	};

	FMatchSettlementReport Rep;
    Rep.MatchId=FGuid::NewGuid().ToString(EGuidFormats::Digits);
	Rep.OpponentClubId = ActiveOpponentClubId;
	Rep.OpponentNameCN = Opp.NameCN;
	Rep.HomeGoals = SamplePoisson(LambdaH);
	Rep.AwayGoals = SamplePoisson(LambdaA);
	Rep.HomeShots = FMath::Max(Rep.HomeGoals + 2, FMath::RoundToInt(LambdaH * 6.5f + FMath::FRandRange(-2.f, 4.f)));
	Rep.AwayShots = FMath::Max(Rep.AwayGoals + 2, FMath::RoundToInt(LambdaA * 6.5f + FMath::FRandRange(-2.f, 4.f)));
	Rep.HomePossessionPct = FMath::Clamp(50.f + Diff * 5.5f + (Bal.MidfieldFactor - 1.0f) * 18.f + FMath::FRandRange(-4.f, 4.f), 28.f, 72.f);
	Rep.bWasQuickSim = true;

	// A smaller share of chances also goes to the back line.
	TMap<int32,int32> Scorers;
    for (int32 g = 0; g < Rep.HomeGoals; ++g)
	{
		const int32 Slot = FMath::RandRange(FMath::FRand()<.12f?1:5, FMath::Min(10, StartingXI.Num() - 1));
		if (StartingXI.IsValidIndex(Slot) && OwnedPlayers.IsValidIndex(StartingXI[Slot]))
		{
			auto& Scorer=OwnedPlayers[StartingXI[Slot]];
            ++Scorer.SeasonGoals;
            if (Scorer.Age<=21) ++Rep.YoungGoals;
            if (Scorer.Zone==EFootballZone::DEF) ++Rep.DefenderGoals;
            Rep.BestScorerGoals=FMath::Max(Rep.BestScorerGoals,++Scorers.FindOrAdd(StartingXI[Slot]));
			Rep.GoalScorerLog.Add(FString::Printf(TEXT("%d' %s (主队)"), FMath::RandRange(4, 89), *OwnedPlayers[StartingXI[Slot]].NameCN));
		}
	}

	Rep.DistinctScorers=Scorers.Num();
    ApplyMatchSettlement(Rep, Kickoff);
    return LastMatchReport;
}

void UYFootballGameInstance::ApplyMatchSettlement(const FMatchSettlementReport& Report, const FYFChemistryPreview& Kickoff,
        const TMap<int32, FYFLiveContribution>* LiveLoad)
{
	if (Report.bEventMatch || (!Report.MatchId.IsEmpty() && Report.MatchId == LastMatchReport.MatchId)) return;
    if (bClubSelected && (!IsMatchDayToday() || Report.OpponentClubId!=NextOpponent())) return;
    ChemistryScore = Kickoff.After();
	BeforeEdit.Reset();
	FMatchSettlementReport FinalRep = Report;
	// Gate receipts + Win/Draw bonus modified by active Team Spirits (applied BEFORE post-match spirit transition!)
	int32 OppId=Report.OpponentClubId;
    const bool AtHome=ResolveMatchVenue(OppId,MatchRequestTicks)==HomeVenue;
    const int64 TicketRev = !Report.bForfeit && AtHome ? EstimateMatchTicketRevenue() : 0;
	const int64 RawResultBonus = (FinalRep.Outcome() > 0) ? 28000 : ((FinalRep.Outcome() == 0) ? 12000 : 4000);
	const float SpiritBonusMul = YFTeamSpirit::GetMatchBonusMultiplier(ClubSpiritState);
	const int64 ResultBonus = FMath::RoundToInt64((double)RawResultBonus * (double)SpiritBonusMul);
	FinalRep.MatchRevenueEur = Report.bForfeit ? 0 : TicketRev + ResultBonus;
	PostLedger(FString::Printf(TEXT("%s vs %s (%d-%d)"), Report.bForfeit ? TEXT("弃赛判负") : TEXT("比赛日收入"), *FinalRep.OpponentNameCN, FinalRep.HomeGoals, FinalRep.AwayGoals), FinalRep.MatchRevenueEur);

	// Track lifetime club match totals & process Team Spirit state transitions
	const int32 MatchOutcome = FinalRep.Outcome();
	if (!Report.bForfeit)
    {
        ClubEconomy::MatchFacts Facts;
        Facts.Result=MatchOutcome;
        Facts.For=Report.HomeGoals;
        Facts.Against=Report.AwayGoals;
        Facts.Shots=Report.HomeShots;
        Facts.Possession=Report.HomePossessionPct;
        Facts.Home=AtHome;
        if (LiveLoad)
        {
            for (const auto& Row:*LiveLoad)
            {
                if (Row.Value.Goals<=0 || !OwnedPlayers.IsValidIndex(Row.Key)) continue;
                const auto& Player=OwnedPlayers[Row.Key];
                ++Facts.Scorers;
                Facts.Best=FMath::Max(Facts.Best,Row.Value.Goals);
                if (Player.Age<=21) Facts.Young+=Row.Value.Goals;
                if (Player.Zone==EFootballZone::DEF) Facts.Back+=Row.Value.Goals;
            }
        }
        else
        {
            Facts.Best=Report.BestScorerGoals;
            Facts.Young=Report.YoungGoals;
            Facts.Back=Report.DefenderGoals;
            Facts.Scorers=Report.DistinctScorers;
        }
        for (auto& Deal:Sponsors) if (Deal.bSigned)
            Deal.Progress=ClubEconomy::Progress(Deal.SlotIndex,Deal.Progress,Facts);
    }
    TotalMatchesPlayed++;
	if (MatchOutcome > 0)
    {
        if (TotalMatchesWon==0 && FirstWinTen.IsEmpty()) FirstWinTen=TEXT("ready");
        ++TotalMatchesWon;
    }
	else if (MatchOutcome == 0) TotalMatchesDrawn++;
	else TotalMatchesLost++;
	LastSpiritChangeMsg = YFTeamSpirit::ProcessMatchOutcome(ClubSpiritState, MatchOutcome);

	// Never consume another opponent's fixture.
    const bool CupToday = TodayCup()!=nullptr;
    FLeagueFixture* Fixture = CupToday ? nullptr : LeagueFixtures.FindByPredicate([&](const FLeagueFixture& F)
    {
        return !F.bPlayed && (bClubSelected?F.DayOfSeason==CalendarDayOfSeason:F.Round==CurrentRoundIndex+1) &&
            ((F.HomeClubId == UserClubNumericId && F.AwayClubId == FinalRep.OpponentClubId) ||
             (F.AwayClubId == UserClubNumericId && F.HomeClubId == FinalRep.OpponentClubId));
    });
    if (Fixture)
    for (FFootballClubInfo& C : LeagueClubs)
	{
		if (C.Id == UserClubNumericId)
		{
			C.Played++; C.GoalsFor += FinalRep.HomeGoals; C.GoalsAgainst += FinalRep.AwayGoals;
			if (FinalRep.HomeGoals > FinalRep.AwayGoals) { C.Won++; C.Points += 3; }
			else if (FinalRep.HomeGoals == FinalRep.AwayGoals) { C.Drawn++; C.Points += 1; }
			else { C.Lost++; }
		}
		else if (C.Id == FinalRep.OpponentClubId)
		{
			C.Played++; C.GoalsFor += FinalRep.AwayGoals; C.GoalsAgainst += FinalRep.HomeGoals;
			if (FinalRep.AwayGoals > FinalRep.HomeGoals) { C.Won++; C.Points += 3; }
			else if (FinalRep.AwayGoals == FinalRep.HomeGoals) { C.Drawn++; C.Points += 1; }
			else { C.Lost++; }
		}
	}

	// Drain starter energy, grant fame & match EXP (levels grant Skill Points!)
	const int32 StarterExp = (FinalRep.Outcome() > 0) ? 140 : ((FinalRep.Outcome() == 0) ? 95 : 70);
    if (LiveLoad)
    {
        // Only participants appear in live load. A substitute can come off again.
        for (const auto& Entry : *LiveLoad)
        {
            if (!OwnedPlayers.IsValidIndex(Entry.Key)) continue;
            auto& Player = OwnedPlayers[Entry.Key];
            Player.Energy = FMath::Max(15.f,Player.Energy - Entry.Value.Energy);
            ++Player.SeasonApps;
            if (Report.bForfeit) continue;
            Player.SeasonGoals += Entry.Value.Goals;
            Player.SeasonAssists += Entry.Value.Assists;
            const float Fraction = FMath::Clamp(Entry.Value.Minutes / 90.f,0.f,1.f);
            Player.Fame += FMath::RoundToInt((FinalRep.Outcome() > 0 ? 24.f : 10.f)*Fraction);
            YFTactics::GrantPlayerExp(Player,FMath::Max(1,FMath::RoundToInt(StarterExp*Fraction)));
        }
    }
    else
    {
		for (int32 Idx : StartingXI)
		{
			if (OwnedPlayers.IsValidIndex(Idx))
			{
				OwnedPlayers[Idx].Energy = FMath::Max(20.f, OwnedPlayers[Idx].Energy - FMath::FRandRange(14.f, 24.f));
				OwnedPlayers[Idx].SeasonApps++;
				OwnedPlayers[Idx].Fame += (FinalRep.Outcome() > 0) ? 24 : 10;
				YFTactics::GrantPlayerExp(OwnedPlayers[Idx], StarterExp);
			}
		}
		for (int32 Idx : BenchIndices)
		{
			if (OwnedPlayers.IsValidIndex(Idx))
			{
				YFTactics::GrantPlayerExp(OwnedPlayers[Idx], StarterExp / 3);
			}
		}
    }

	LastMatchReport = FinalRep;
    bHasPendingMatchSummary = true;
    if (Fixture)
    {
        Fixture->bPlayed = true;
        const bool Home = Fixture->HomeClubId == UserClubNumericId;
        Fixture->HomeGoals = Home ? FinalRep.HomeGoals : FinalRep.AwayGoals;
        Fixture->AwayGoals = Home ? FinalRep.AwayGoals : FinalRep.HomeGoals;
        CurrentRoundIndex=Fixture->Round;
        SimulateOtherFixturesForRound(CurrentRoundIndex-1);
    }
    if (CupToday) ++CupPlayedToday;
    ActiveOpponentClubId=NextOpponent();
    SaveLocalClubCache();
	if (IsOnline())
	{
		PushPlayerStateToServer();
	}
	OnDataUpdated.Broadcast();
}

// Only metadata is resident on startup. No server-supplied path is opened.
void UYFootballGameInstance::LoadCardIndex()
{
    TArray<FString> Lines;
    if (!FFileHelper::LoadFileToStringArray(Lines,*(FPaths::ProjectContentDir()/TEXT("Data/card_art.tsv"))))
    {
        UE_LOG(LogYFootball,Warning,TEXT("Missing local card index"));
        return;
    }
    TArray<FString> Fields;
    for (const auto& Line:Lines)
    {
        Line.ParseIntoArray(Fields,TEXT("\t"),false);
        if (Fields.Num()<3 || Fields[2].Contains(TEXT("..")) || !FPaths::IsRelative(Fields[2])) continue;
        CardPaths.Add(Fields[0],Fields[2]);
        CardSeries.Add(Fields[0],Fields[1]);
        if (Fields.Num()==4 && !Fields[3].IsEmpty() && Fields[1]==TEXT("普通"))
            RosterArt.Add(FCString::Atoi(*Fields[3]),Fields[0]);
    }
}

FString UYFootballGameInstance::ResolveCardFile(const FString& Series,const FString& Key,int32 Id,const FString& BuiltIn) const
{
    if (!Key.IsEmpty() && CardSeries.FindRef(Key)==Series) return TEXT("@")+Key;
    if (Series==TEXT("普通"))
    {
        if (BuiltIn.StartsWith(TEXT("card_")) && BuiltIn.EndsWith(TEXT(".png")) &&
            FPaths::GetCleanFilename(BuiltIn)==BuiltIn) return BuiltIn;
        if (const auto* Local=RosterArt.Find(Id)) return TEXT("@")+*Local;
        return FString();
    }
    const FString Blank=TEXT("blank-")+Series;
    return CardPaths.Contains(Blank)?TEXT("@")+Blank:FString();
}

UTexture2D* UYFootballGameInstance::GetOrLoadCardTexture(const FString& CardFile)
{
	if (CardFile.IsEmpty()) return nullptr;
	if (TObjectPtr<UTexture2D>* Found = CardTextureCache.Find(CardFile))
	{
		return Found->Get();
	}

	FString FullPath;
    if (CardFile.StartsWith(TEXT("@")))
    {
        const FString Key=CardFile.Mid(1);
        const auto* Rel=CardPaths.Find(Key);
        if (!Rel || (IsLocalCareer() && CardSeries.FindRef(Key)!=TEXT("普通"))) return nullptr;
#if WITH_EDITOR
        FullPath=FPaths::ConvertRelativePathToFull(FPaths::ProjectDir()/TEXT("../card")/(*Rel));
        FPaths::CollapseRelativeDirectories(FullPath);
#else
        FullPath=FPaths::ProjectContentDir()/TEXT("CardArt")/(Key+FPaths::GetExtension(*Rel,true));
#endif
    }
    else
    {
        if (FPaths::GetCleanFilename(CardFile)!=CardFile || CardFile.Contains(TEXT(".."))) return nullptr;
        FullPath=FPaths::ProjectContentDir()/TEXT("Data/Cards")/CardFile;
    }
	TArray<uint8> RawData;
	if (!FFileHelper::LoadFileToArray(RawData, *FullPath))
	{
		return nullptr;
	}

	IImageWrapperModule& ImageWrapperModule = FModuleManager::LoadModuleChecked<IImageWrapperModule>(FName("ImageWrapper"));
	EImageFormat Format = ImageWrapperModule.DetectImageFormat(RawData.GetData(),RawData.Num());
	if (Format!=EImageFormat::JPEG && Format!=EImageFormat::PNG) return nullptr;
    TSharedPtr<IImageWrapper> Wrapper = ImageWrapperModule.CreateImageWrapper(Format);
	if (!Wrapper.IsValid() || !Wrapper->SetCompressed(RawData.GetData(), RawData.Num()))
	{
		return nullptr;
	}

	TArray<uint8> UncompressedBGRA;
	if (!Wrapper->GetRaw(ERGBFormat::BGRA, 8, UncompressedBGRA))
	{
		return nullptr;
	}

	const int32 W=Wrapper->GetWidth(), H=Wrapper->GetHeight();
    const double Scale=FMath::Min(1.,768./FMath::Max(W,H));
    const int32 TW=FMath::Max(1,FMath::RoundToInt(W*Scale)), TH=FMath::Max(1,FMath::RoundToInt(H*Scale));
    UTexture2D* Tex = UTexture2D::CreateTransient(TW,TH, PF_B8G8R8A8);
	if (!Tex || !Tex->GetPlatformData() || Tex->GetPlatformData()->Mips.Num() == 0)
	{
		return nullptr;
	}

	void* MipData = Tex->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE);
	if (Scale==1.) FMemory::Memcpy(MipData, UncompressedBGRA.GetData(), UncompressedBGRA.Num());
    else FImageCore::ResizeImage(FImageView(UncompressedBGRA.GetData(),W,H,ERawImageFormat::BGRA8),
                                 FImageView(MipData,TW,TH,ERawImageFormat::BGRA8));
	Tex->GetPlatformData()->Mips[0].BulkData.Unlock();
	Tex->UpdateResource();

	CardTextureCache.Add(CardFile, Tex);
	return Tex;
}
