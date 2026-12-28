#include "Data/YFootballGameInstance.h"
#include "Data/FootballVenues.h"
#include "Data/FootballTactics.h"
#include "Data/FootballWeather.h"
#include "YFootball2027Unreal.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "ImageUtils.h"
#include "Engine/Texture2D.h"

static EFootballZone ParseZoneStrV2(const FString& Z)
{
	if (Z.Equals(TEXT("ATT"), ESearchCase::IgnoreCase)) return EFootballZone::ATT;
	if (Z.Equals(TEXT("DEF"), ESearchCase::IgnoreCase)) return EFootballZone::DEF;
	if (Z.Equals(TEXT("GK"), ESearchCase::IgnoreCase))  return EFootballZone::GK;
	return EFootballZone::MID;
}

static int64 ComputeMarketValueEurV2(int32 OVR, int32 Star)
{
	const double Base = 2500.0 * FMath::Pow(1.135, FMath::Max(0, OVR - 58));
	const double StarMul = (Star == 5) ? 1.35 : (Star == 4 ? 1.12 : 1.0);
	return FMath::RoundToInt64(Base * StarMul / 100.0) * 100;
}

void UYFootballGameInstance::LoadLeagueV2Catalog()
{
	AllLeaguesV2.Reset();
	AllClubsV2.Reset();
	AllCupsV2.Reset();

	// 1. clubs_catalog.json
	const FString CatPath = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Data/clubs_catalog.json"));
	FString CatText;
	if (FFileHelper::LoadFileToString(CatText, *CatPath))
	{
		TSharedPtr<FJsonObject> Root;
		TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(CatText);
		if (FJsonSerializer::Deserialize(Reader, Root) && Root.IsValid())
		{
			const TArray<TSharedPtr<FJsonValue>>* LArr = nullptr;
			if (Root->TryGetArrayField(TEXT("leagues"), LArr))
			{
				for (const auto& V : *LArr)
				{
					const TSharedPtr<FJsonObject> O = V->AsObject();
					if (!O.IsValid()) continue;
					FLeagueV2Info L;
					O->TryGetStringField(TEXT("league_id"), L.LeagueId);
					O->TryGetStringField(TEXT("name_cn"), L.NameCN);
					O->TryGetStringField(TEXT("short_cn"), L.ShortCN);
					O->TryGetStringField(TEXT("name_en"), L.NameEN);
					O->TryGetStringField(TEXT("country"), L.Country);
					O->TryGetStringField(TEXT("continent"), L.Continent);
					O->TryGetNumberField(TEXT("tier"), L.Tier);
					O->TryGetStringField(TEXT("sub_id"), L.SubId);
					O->TryGetStringField(TEXT("top_id"), L.TopId);
					O->TryGetNumberField(TEXT("team_count"), L.TeamCount);
					O->TryGetNumberField(TEXT("matchdays"), L.Matchdays);
					O->TryGetNumberField(TEXT("auto_rel"), L.AutoRel);
					O->TryGetBoolField(TEXT("rel_playoff"), L.bRelPlayoff);
					O->TryGetNumberField(TEXT("auto_pro"), L.AutoPro);
					O->TryGetNumberField(TEXT("ucl_spots"), L.UCLSpots);
					O->TryGetNumberField(TEXT("uel_spots"), L.UELSpots);
					O->TryGetNumberField(TEXT("uecl_spots"), L.UECLSpots);
					O->TryGetNumberField(TEXT("acl_elite_spots"), L.ACLEliteSpots);
					O->TryGetNumberField(TEXT("acl2_spots"), L.ACL2Spots);
					O->TryGetStringField(TEXT("cadence"), L.Cadence);
					{
						int32 PIdx = L.Cadence.Find(TEXT("（"));
						if (PIdx == INDEX_NONE) PIdx = L.Cadence.Find(TEXT("("));
						if (PIdx != INDEX_NONE) L.Cadence = L.Cadence.Left(PIdx).TrimEnd();
					}
					O->TryGetStringField(TEXT("ue_crest"), L.UECrest);
					const TArray<TSharedPtr<FJsonValue>>* ProPO = nullptr;
					if (O->TryGetArrayField(TEXT("pro_playoff"), ProPO) && ProPO->Num() == 2)
					{
						L.ProPlayoffMin = (int32)(*ProPO)[0]->AsNumber();
						L.ProPlayoffMax = (int32)(*ProPO)[1]->AsNumber();
					}
					const TSharedPtr<FJsonObject>* StatsObj = nullptr;
					if (O->TryGetObjectField(TEXT("stats"), StatsObj) && StatsObj && StatsObj->IsValid())
					{
						double M = 60.0;
						if ((*StatsObj)->TryGetNumberField(TEXT("club_mean_ovr"), M)) L.ClubMeanOVR = (float)M;
					}
					AllLeaguesV2.Add(L);
				}
			}

			const TArray<TSharedPtr<FJsonValue>>* CArr = nullptr;
			if (Root->TryGetArrayField(TEXT("clubs"), CArr))
			{
				for (const auto& V : *CArr)
				{
					const TSharedPtr<FJsonObject> O = V->AsObject();
					if (!O.IsValid()) continue;
					FClubV2CatalogEntry C;
					O->TryGetStringField(TEXT("team_id"), C.TeamId);
					O->TryGetStringField(TEXT("name_cn"), C.NameCN);
					O->TryGetStringField(TEXT("name_en"), C.NameEN);
					O->TryGetStringField(TEXT("league_id"), C.LeagueId);
					O->TryGetStringField(TEXT("league_cn"), C.LeagueCN);
					O->TryGetStringField(TEXT("ue_crest"), C.UECrest);
					O->TryGetNumberField(TEXT("squad_count"), C.SquadCount);
					double D = 60.0;
					if (O->TryGetNumberField(TEXT("squad_mean_ovr"), D)) C.SquadMeanOVR = (float)D;
					if (O->TryGetNumberField(TEXT("best11_ovr"), D)) C.Best11OVR = (float)D;
					O->TryGetNumberField(TEXT("star_rating"), C.StarRating);
					O->TryGetStringField(TEXT("roster_status"), C.RosterStatus);
					O->TryGetBoolField(TEXT("is_placeholder"), C.bIsPlaceholder);
					O->TryGetStringField(TEXT("season1_comp_badge"), C.Season1CompBadge);
					O->TryGetBoolField(TEXT("selectable"), C.bSelectable);
					AllClubsV2.Add(C);
				}
			}
		}
	}

	// 2. season_schedules_v2.json (cup metadata & participant lists)
	const FString SchedPath = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Data/season_schedules_v2.json"));
	FString SchedText;
	if (FFileHelper::LoadFileToString(SchedText, *SchedPath))
	{
		TSharedPtr<FJsonObject> SRoot;
		TSharedRef<TJsonReader<>> SReader = TJsonReaderFactory<>::Create(SchedText);
		if (FJsonSerializer::Deserialize(SReader, SRoot) && SRoot.IsValid())
		{
			const TArray<TSharedPtr<FJsonValue>>* CupsArr = nullptr;
			if (SRoot->TryGetArrayField(TEXT("cups"), CupsArr))
			{
				for (const auto& V : *CupsArr)
				{
					const TSharedPtr<FJsonObject> O = V->AsObject();
					if (!O.IsValid()) continue;
					FCupV2Info CP;
					O->TryGetStringField(TEXT("comp_id"), CP.CompId);
					O->TryGetStringField(TEXT("name_cn"), CP.NameCN);
					O->TryGetStringField(TEXT("name_en"), CP.NameEN);
					O->TryGetStringField(TEXT("country"), CP.Country);
					O->TryGetStringField(TEXT("type"), CP.Type);
					O->TryGetStringField(TEXT("mode"), CP.Mode);
					O->TryGetNumberField(TEXT("team_count"), CP.TeamCount);
					O->TryGetNumberField(TEXT("rounds_count"), CP.RoundsCount);
					O->TryGetStringField(TEXT("format"), CP.Format);
					O->TryGetStringField(TEXT("ue_crest"), CP.UECrest);
					const TArray<TSharedPtr<FJsonValue>>* TArr = nullptr;
					if (O->TryGetArrayField(TEXT("teams"), TArr))
					{
						for (const auto& TV : *TArr) CP.Teams.Add(TV->AsString());
					}
					AllCupsV2.Add(CP);
				}
			}
		}
	}

	UE_LOG(LogYFootball, Log, TEXT("Loaded LeagueV2 catalog: %d leagues, %d clubs, %d cups"),
		AllLeaguesV2.Num(), AllClubsV2.Num(), AllCupsV2.Num());
}

TArray<FLeagueV2Info> UYFootballGameInstance::GetSelectableLeaguesV2() const
{
	TArray<FLeagueV2Info> Out;
	for (const auto& L : AllLeaguesV2)
	{
		if (L.Tier == 1) Out.Add(L);
	}
	return Out;
}

TArray<FClubV2CatalogEntry> UYFootballGameInstance::GetClubsForLeagueV2(const FString& LeagueId) const
{
	TArray<FClubV2CatalogEntry> Out;
	for (const auto& C : AllClubsV2)
	{
		if (C.LeagueId == LeagueId) Out.Add(C);
	}
	Out.Sort([](const FClubV2CatalogEntry& A, const FClubV2CatalogEntry& B)
	{
		if (!FMath::IsNearlyEqual(A.Best11OVR, B.Best11OVR, 0.05f)) return A.Best11OVR > B.Best11OVR;
		return A.TeamId < B.TeamId;
	});
	return Out;
}

FLeagueV2Info UYFootballGameInstance::GetLeagueV2ById(const FString& LeagueId) const
{
	for (const auto& L : AllLeaguesV2)
	{
		if (L.LeagueId == LeagueId) return L;
	}
	return AllLeaguesV2.Num() > 0 ? AllLeaguesV2[0] : FLeagueV2Info();
}

FString UYFootballGameInstance::GetZoneLabelForLeagueRank(const FString& LeagueId, int32 Rank1Based) const
{
	const FLeagueV2Info L = GetLeagueV2ById(LeagueId);
	if (L.Tier == 1)
	{
		if (L.UCLSpots > 0)
		{
			if (Rank1Based <= L.UCLSpots) return TEXT("UCL");
			if (Rank1Based <= L.UCLSpots + L.UELSpots) return TEXT("UEL");
			if (Rank1Based <= L.UCLSpots + L.UELSpots + L.UECLSpots) return TEXT("UECL");
		}
		if (L.ACLEliteSpots > 0)
		{
			if (Rank1Based <= L.ACLEliteSpots) return TEXT("ACLE");
			if (Rank1Based <= L.ACLEliteSpots + L.ACL2Spots) return TEXT("ACL2");
		}
		if (Rank1Based > L.TeamCount - L.AutoRel) return TEXT("REL");
		if (L.bRelPlayoff && Rank1Based == L.TeamCount - L.AutoRel) return TEXT("REL_PLAYOFF");
		return TEXT("");
	}
	if (Rank1Based <= L.AutoPro) return TEXT("PRO");
	if (L.ProPlayoffMin > 0 && Rank1Based >= L.ProPlayoffMin && Rank1Based <= L.ProPlayoffMax) return TEXT("PRO_PLAYOFF");
	return TEXT("");
}

FString UYFootballGameInstance::FormatSeasonDateCN(int32 DayOfSeason) const
{
	int32 Y = SeasonYear, M = 9, D = 1;
	YFWeather::DayOfSeasonToDate(SeasonYear, FMath::Clamp(DayOfSeason, 1, 365), Y, M, D);
	return FString::Printf(TEXT("%d月%d日"), M, D);
}

TArray<FCupCalendarFixture> UYFootballGameInstance::GetCupFixturesForDay(int32 DayOfSeason) const
{
	TArray<FCupCalendarFixture> Out;
	for (const auto& CF : UserCupFixtures)
	{
		if (CF.DayOfSeason == DayOfSeason) Out.Add(CF);
	}
	return Out;
}

void UYFootballGameInstance::RefreshActiveUserCups()
{
	ActiveUserCups.Reset();
	if (UserClubId.IsEmpty()) return;
	for (const auto& CP : AllCupsV2)
	{
		if (CP.Teams.Contains(UserClubId))
		{
			ActiveUserCups.Add(CP);
		}
	}
}

UTexture2D* UYFootballGameInstance::GetOrLoadCrestTexture(const FString& RelCrestPath)
{
	if (RelCrestPath.IsEmpty()) return nullptr;
	if (auto* Found = CrestTextureCache.Find(RelCrestPath))
	{
		return Found->Get();
	}
	const FString FullPath = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("UI/Crests"), RelCrestPath);
	if (!FPaths::FileExists(FullPath))
	{
		CrestTextureCache.Add(RelCrestPath, nullptr);
		return nullptr;
	}
	UTexture2D* Tex = FImageUtils::ImportFileAsTexture2D(FullPath);
	if (Tex)
	{
		Tex->SRGB = true;
		Tex->AddToRoot();
	}
	CrestTextureCache.Add(RelCrestPath, Tex);
	return Tex;
}

bool UYFootballGameInstance::SelectLeagueAndClub(const FString& LeagueId, const FString& ClubId, bool bSyncServer, FString& OutError)
{
	if (bClubLocked && !UserClubId.IsEmpty() && UserClubId != ClubId)
	{
		OutError = TEXT("不可更换已选俱乐部");
		return false;
	}
	FLeagueV2Info L = GetLeagueV2ById(LeagueId);
	if (L.LeagueId != LeagueId || L.Tier != 1)
	{
		OutError = TEXT("请选择五大联赛或中超联赛。");
		return false;
	}
	const FClubV2CatalogEntry* Chosen = nullptr;
	for (const auto& C : AllClubsV2)
	{
		if (C.TeamId == ClubId && C.LeagueId == LeagueId && C.bSelectable)
		{
			Chosen = &C;
			break;
		}
	}
	if (!Chosen)
	{
		OutError = TEXT("未找到对应的可选俱乐部。");
		return false;
	}

	// Load full Lv.1 roster for the chosen club from club_rosters.json
	const FString RosPath = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Data/club_rosters.json"));
	FString RosText;
	TArray<FFootballPlayerCard> NewSquad;
	if (FFileHelper::LoadFileToString(RosText, *RosPath))
	{
		TSharedPtr<FJsonObject> RRoot;
		TSharedRef<TJsonReader<>> RReader = TJsonReaderFactory<>::Create(RosText);
		if (FJsonSerializer::Deserialize(RReader, RRoot) && RRoot.IsValid())
		{
			const TSharedPtr<FJsonObject>* RostersObj = nullptr;
			if (RRoot->TryGetObjectField(TEXT("rosters"), RostersObj) && RostersObj && RostersObj->IsValid())
			{
				const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
				if ((*RostersObj)->TryGetArrayField(ClubId, Arr))
				{
					for (const auto& PV : *Arr)
					{
						const TSharedPtr<FJsonObject> O = PV->AsObject();
						if (!O.IsValid()) continue;
						FFootballPlayerCard Card;
						O->TryGetNumberField(TEXT("id"), Card.Id);
						O->TryGetStringField(TEXT("name_cn"), Card.NameCN);
						O->TryGetStringField(TEXT("name_en"), Card.NameEN);
						Card.ClubCN = Chosen->NameCN;
						Card.LeagueCN = L.NameCN;
						O->TryGetStringField(TEXT("pos"), Card.Pos);
						FString ZStr;
						O->TryGetStringField(TEXT("zone"), ZStr);
						Card.Zone = ParseZoneStrV2(ZStr);
						O->TryGetNumberField(TEXT("age"), Card.Age);
						O->TryGetNumberField(TEXT("height_cm"), Card.HeightCm);
						O->TryGetNumberField(TEXT("weight_kg"), Card.WeightKg);
						FString FootStr;
						O->TryGetStringField(TEXT("foot"), FootStr);
						Card.bLeftFoot = FootStr.StartsWith(TEXT("L"), ESearchCase::IgnoreCase);
						O->TryGetNumberField(TEXT("ovr"), Card.OVR);
						O->TryGetNumberField(TEXT("star"), Card.Star);
						O->TryGetStringField(TEXT("card_file"), Card.CardFile);
						const TArray<TSharedPtr<FJsonValue>>* SkillArr = nullptr;
						if (O->TryGetArrayField(TEXT("skills"), SkillArr))
							for (const auto& SV : *SkillArr) Card.Skills.Add(SV->AsString());
						const TArray<TSharedPtr<FJsonValue>>* TraitArr = nullptr;
						if (O->TryGetArrayField(TEXT("ai_traits"), TraitArr))
							for (const auto& TV : *TraitArr) Card.AITraits.Add(TV->AsString());
						const TSharedPtr<FJsonObject>* SObj = nullptr;
						if (O->TryGetObjectField(TEXT("stats"), SObj) && SObj && SObj->IsValid())
						{
							const auto& S = *SObj;
							auto GS = [&](const TCHAR* K, int32 D) { int32 V = D; S->TryGetNumberField(K, V); return V; };
							Card.Stats.Speed        = GS(TEXT("speed"), 55);
							Card.Stats.Burst        = GS(TEXT("burst"), 55);
							Card.Stats.Stamina      = GS(TEXT("stamina"), 55);
							Card.Stats.Strength     = GS(TEXT("strength"), 55);
							Card.Stats.Agility      = GS(TEXT("agility"), 55);
							Card.Stats.Balance      = GS(TEXT("balance"), 55);
							Card.Stats.Jumping       = GS(TEXT("jumping"), 55);
							Card.Stats.FootPower     = GS(TEXT("foot_power"), 55);
							Card.Stats.FirstTouch    = GS(TEXT("first_touch"), 55);
							Card.Stats.BallControl   = GS(TEXT("ball_control"), 55);
							Card.Stats.Dribbling     = GS(TEXT("dribbling"), 55);
							Card.Stats.ShortPass     = GS(TEXT("short_pass"), 55);
							Card.Stats.LongPass      = GS(TEXT("long_pass"), 55);
							Card.Stats.ThroughPass   = GS(TEXT("through_pass"), 55);
							Card.Stats.Crossing      = GS(TEXT("crossing"), 55);
							Card.Stats.Finishing     = GS(TEXT("finishing"), 55);
							Card.Stats.ShotPower     = GS(TEXT("shot_power"), 55);
							Card.Stats.LongShot      = GS(TEXT("long_shot"), 55);
							Card.Stats.Heading       = GS(TEXT("heading"), 55);
							Card.Stats.Tackling      = GS(TEXT("tackling"), 55);
							Card.Stats.Sliding       = GS(TEXT("sliding"), 55);
							Card.Stats.Interception  = GS(TEXT("interception"), 55);
							Card.Stats.Marking       = GS(TEXT("marking"), 55);
							Card.Stats.DefAwareness  = GS(TEXT("def_awareness"), 55);
							Card.Stats.DefEngagement = GS(TEXT("def_engagement"), 55);
							Card.Stats.Vision        = GS(TEXT("vision"), 55);
							Card.Stats.Positioning   = GS(TEXT("positioning"), 55);
							Card.Stats.GKAwareness   = GS(TEXT("gk_awareness"), 40);
							Card.Stats.GKCatching    = GS(TEXT("gk_catching"), 40);
							Card.Stats.GKReflexes    = GS(TEXT("gk_reflexes"), 40);
							Card.Stats.GKReach       = GS(TEXT("gk_reach"), 40);
							Card.Stats.GKSaving      = GS(TEXT("gk_saving"), 40);
						}
						// True Lv.1 baseline
						Card.Level = 1;
						Card.Exp = 0;
						Card.SkillPoints = 0;
						Card.Energy = 100.f;
						Card.BaseStats = Card.Stats;
						Card.BaseOVR = Card.OVR;
						Card.bHasBaseStats = true;
						Card.MaxLevel = YFTactics::GetBaseMaxLevelForStar(Card.Star);
						Card.MarketValueEur = ComputeMarketValueEurV2(Card.OVR, Card.Star);
						Card.Fame = FMath::Clamp((Card.OVR - 45) * 60, 50, 4500);
						YFTactics::EnsureCardDefaults(Card);
						NewSquad.Add(Card);
					}
				}
			}
		}
	}

	if (NewSquad.Num() == 0)
	{
		OutError = TEXT("未读取到该俱乐部的阵容数据。");
		return false;
	}

	// Bind club identity & uniform default opening balance/facilities (decision A9)
	bClubSelected = true;
	bClubLocked = true;
	UserClubId = Chosen->TeamId;
	UserClubNumericId = FCString::Atoi(*Chosen->TeamId);
	UserLeagueId = L.LeagueId;
	UserLeagueCN = L.NameCN;
	UserClubNameCN = Chosen->NameCN;
	UserCompBadge = Chosen->Season1CompBadge;
	BalanceEur = 380000;
	StadiumLevel = 1;
	TicketPriceEur = 24;
	SeasonYear = 2026;
	CalendarDayOfSeason = 1;
	CurrentRoundIndex = 0;

	OwnedPlayers = MoveTemp(NewSquad);
	ShirtNumbers.Reset();
    bPreserveBenchVacancies = false;
    StartingXI.Reset();
    BenchIndices.Reset();
	TotalPlayersAcquired = OwnedPlayers.Num();
	AutoPickBestLineup();
	EnsureSquadIntegrity();
	ChemistryScore = 20.f;
	BeforeEdit.Reset();

	RestoreVenueSchedule();
	RefreshActiveUserCups();
	Backend.LoggedInClubName = UserClubNameCN;

	// Sync selection to Go server when online
	if (bSyncServer && IsOnline() && !Backend.AuthToken.IsEmpty())
	{
		TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
		Body->SetStringField(TEXT("league_id"), LeagueId);
		Body->SetStringField(TEXT("club_id"), ClubId);
		TWeakObjectPtr<UYFootballGameInstance> WeakSelf(this);
		Backend.RequestJSON(TEXT("POST"), TEXT("/api/v1/player/select-club"), Body, FYFHttpCallback::CreateLambda(
			[WeakSelf](bool bOk, int32 Code, TSharedPtr<FJsonObject> Obj)
			{
				if (!WeakSelf.IsValid()) return;
				if (bOk && Obj.IsValid())
				{
					double Rev = 1;
					if (Obj->TryGetNumberField(TEXT("revision"), Rev)) WeakSelf->ServerStateRevision = (int32)Rev;
					WeakSelf->SaveLocalClubCache();
				}
				WeakSelf->OnDataUpdated.Broadcast();
			}));
	}

	SaveLocalClubCache();
	OnDataUpdated.Broadcast();
	UE_LOG(LogYFootball, Log, TEXT("Selected club: [%s] %s (%s) | squad=%d | cups=%d | badge=%s"),
		*UserLeagueId, *UserClubNameCN, *UserClubId, OwnedPlayers.Num(), ActiveUserCups.Num(), *UserCompBadge);
	return true;
}

FString UYFootballGameInstance::ResolveClubCrestPathByName(const FString& ClubCN) const
{
	const FString Key = ClubCN.TrimStartAndEnd();
	if (Key.IsEmpty()) return TEXT("crest_empty.png");

	for (const FClubV2CatalogEntry& C : AllClubsV2)
	{
		if (C.NameCN == Key || C.NameEN.Equals(Key, ESearchCase::IgnoreCase) ||
			(!C.NameCN.IsEmpty() && (C.NameCN.Contains(Key) || Key.Contains(C.NameCN))))
		{
			if (!C.UECrest.IsEmpty())
			{
				const FString Full = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("UI/Crests"), C.UECrest);
				if (FPaths::FileExists(Full)) return C.UECrest;
			}
		}
	}
	return TEXT("crest_empty.png");
}

FLinearColor UYFootballGameInstance::ResolveClubKitColorByName(const FString& ClubCN) const
{
	const FString Key = ClubCN.TrimStartAndEnd();
	for (const FFootballClubInfo& C : LeagueClubs)
	{
		if (!Key.IsEmpty() && (C.NameCN == Key || C.NameEN.Equals(Key, ESearchCase::IgnoreCase)))
		{
			return C.PrimaryColor;
		}
	}
	// Neutral slate kit when player has no club logo / club name
	if (Key.IsEmpty() || Key == TEXT("无俱乐部")) return FLinearColor(0.14f, 0.17f, 0.22f, 1.f);
	// Deterministic athletic palette for well-known clubs & saturated fallback
	if (Key.Contains(TEXT("曼彻斯特城")) || Key.Contains(TEXT("曼城"))) return FLinearColor(0.30f, 0.68f, 0.94f, 1.f);
	if (Key.Contains(TEXT("皇家马德里")) || Key.Contains(TEXT("皇马"))) return FLinearColor(0.92f, 0.94f, 0.97f, 1.f);
	if (Key.Contains(TEXT("巴塞罗那")) || Key.Contains(TEXT("巴萨"))) return FLinearColor(0.10f, 0.24f, 0.62f, 1.f);
	if (Key.Contains(TEXT("拉齐奥")) || Key.Contains(TEXT("那不勒斯")) || Key.Contains(TEXT("马拉加"))) return FLinearColor(0.32f, 0.66f, 0.92f, 1.f);
	if (Key.Contains(TEXT("阿森纳")) || Key.Contains(TEXT("利物浦")) || Key.Contains(TEXT("拜仁")) || Key.Contains(TEXT("曼联")) || Key.Contains(TEXT("马德里竞技")) || Key.Contains(TEXT("竞技")) || Key.Contains(TEXT("米兰")) || Key.Contains(TEXT("本菲卡")) || Key.Contains(TEXT("罗马"))) return FLinearColor(0.76f, 0.12f, 0.16f, 1.f);
	if (Key.Contains(TEXT("多特"))) return FLinearColor(0.95f, 0.78f, 0.06f, 1.f);
	if (Key.Contains(TEXT("国际米兰")) || Key.Contains(TEXT("切尔西")) || Key.Contains(TEXT("巴黎")) || Key.Contains(TEXT("亚特兰大"))) return FLinearColor(0.08f, 0.24f, 0.68f, 1.f);
	if (Key.Contains(TEXT("尤文"))) return FLinearColor(0.14f, 0.15f, 0.18f, 1.f);
	// Athletic deep jewel fallback (never washed-out pastel!)
	const uint32 H = GetTypeHash(Key);
	const float Hue = (float)(H % 360);
	return FLinearColor::MakeFromHSV8((uint8)(Hue * 255.f / 360.f), 205, 165);
}

void UYFootballGameInstance::EnsureTrainingPoolLoaded()
{
	if (bTrainingPoolLoaded) return;
	bTrainingPoolLoaded = true;
	TrainingPoolPlayers.Reset();
	TrainingClubRosterIndices.Reset();
	TrainingPoolClubNames.Reset();

	TMap<FString, FString> TeamIdToClubCN;
	TMap<FString, FString> TeamIdToLeagueCN;
	for (const auto& C : AllClubsV2)
	{
		TeamIdToClubCN.Add(C.TeamId, C.NameCN);
		const FLeagueV2Info L = GetLeagueV2ById(C.LeagueId);
		TeamIdToLeagueCN.Add(C.TeamId, L.NameCN);
	}

	TMap<FString, int32> KeyToIdx;
	TSet<FString> SeenClubs;

	auto ParseCardObj = [&](const TSharedPtr<FJsonObject>& O, const FString& ClubCN, const FString& LeagueCN, FFootballPlayerCard& Card)
	{
		O->TryGetNumberField(TEXT("id"), Card.Id);
		O->TryGetStringField(TEXT("name_cn"), Card.NameCN);
		O->TryGetStringField(TEXT("name_en"), Card.NameEN);
		Card.ClubCN = ClubCN;
		Card.LeagueCN = LeagueCN;
		O->TryGetStringField(TEXT("pos"), Card.Pos);
		FString ZStr;
		O->TryGetStringField(TEXT("zone"), ZStr);
		Card.Zone = ParseZoneStrV2(ZStr);
		O->TryGetNumberField(TEXT("age"), Card.Age);
		O->TryGetNumberField(TEXT("height_cm"), Card.HeightCm);
		O->TryGetNumberField(TEXT("weight_kg"), Card.WeightKg);
		FString FootStr;
		O->TryGetStringField(TEXT("foot"), FootStr);
		Card.bLeftFoot = FootStr.StartsWith(TEXT("L"), ESearchCase::IgnoreCase);
		O->TryGetNumberField(TEXT("ovr"), Card.OVR);
		O->TryGetNumberField(TEXT("star"), Card.Star);
		O->TryGetStringField(TEXT("card_file"), Card.CardFile);
		const TArray<TSharedPtr<FJsonValue>>* SkillArr = nullptr;
		if (O->TryGetArrayField(TEXT("skills"), SkillArr))
			for (const auto& SV : *SkillArr) Card.Skills.Add(SV->AsString());
		const TArray<TSharedPtr<FJsonValue>>* TraitArr = nullptr;
		if (O->TryGetArrayField(TEXT("ai_traits"), TraitArr))
			for (const auto& TV : *TraitArr) Card.AITraits.Add(TV->AsString());
		const TSharedPtr<FJsonObject>* SObj = nullptr;
		if (O->TryGetObjectField(TEXT("stats"), SObj) && SObj && SObj->IsValid())
		{
			const auto& S = *SObj;
			auto GS = [&](const TCHAR* K, int32 D) { int32 V = D; S->TryGetNumberField(K, V); return V; };
			Card.Stats.Speed         = GS(TEXT("speed"), 58);
			Card.Stats.Burst         = GS(TEXT("burst"), 58);
			Card.Stats.Stamina       = GS(TEXT("stamina"), 60);
			Card.Stats.Strength      = GS(TEXT("strength"), 58);
			Card.Stats.Agility       = GS(TEXT("agility"), 58);
			Card.Stats.Balance       = GS(TEXT("balance"), 58);
			Card.Stats.Jumping       = GS(TEXT("jumping"), 58);
			Card.Stats.FootPower     = GS(TEXT("foot_power"), 58);
			Card.Stats.FirstTouch    = GS(TEXT("first_touch"), 58);
			Card.Stats.BallControl   = GS(TEXT("ball_control"), 58);
			Card.Stats.Dribbling     = GS(TEXT("dribbling"), 58);
			Card.Stats.ShortPass     = GS(TEXT("short_pass"), 58);
			Card.Stats.LongPass      = GS(TEXT("long_pass"), 58);
			Card.Stats.ThroughPass   = GS(TEXT("through_pass"), 58);
			Card.Stats.Crossing      = GS(TEXT("crossing"), 58);
			Card.Stats.Finishing     = GS(TEXT("finishing"), 58);
			Card.Stats.ShotPower     = GS(TEXT("shot_power"), 58);
			Card.Stats.LongShot      = GS(TEXT("long_shot"), 58);
			Card.Stats.Heading       = GS(TEXT("heading"), 58);
			Card.Stats.Tackling      = GS(TEXT("tackling"), 58);
			Card.Stats.Sliding       = GS(TEXT("sliding"), 58);
			Card.Stats.Interception  = GS(TEXT("interception"), 58);
			Card.Stats.Marking       = GS(TEXT("marking"), 58);
			Card.Stats.DefAwareness  = GS(TEXT("def_awareness"), 58);
			Card.Stats.DefEngagement = GS(TEXT("def_engagement"), 58);
			Card.Stats.Vision        = GS(TEXT("vision"), 58);
			Card.Stats.Positioning   = GS(TEXT("positioning"), 58);
			Card.Stats.GKAwareness   = GS(TEXT("gk_awareness"), 40);
			Card.Stats.GKCatching    = GS(TEXT("gk_catching"), 40);
			Card.Stats.GKReflexes    = GS(TEXT("gk_reflexes"), 40);
			Card.Stats.GKReach       = GS(TEXT("gk_reach"), 40);
			Card.Stats.GKSaving      = GS(TEXT("gk_saving"), 40);
		}
		if (Card.HeightCm <= 100) Card.HeightCm = 180;
		if (Card.WeightKg <= 40) Card.WeightKg = 74;
		if (Card.NameCN.IsEmpty()) Card.NameCN = Card.NameEN;
		Card.Level = 1;
		Card.Energy = 100.f;
	};

	// 1) Load 153 curated starter_database players first (highest art/detail quality)
	for (const auto& P : AllPoolPlayers)
	{
		const FString K = (P.NameEN + TEXT("|") + P.ClubCN).ToLower();
		if (KeyToIdx.Contains(K)) continue;
		KeyToIdx.Add(K, TrainingPoolPlayers.Num());
		TrainingPoolPlayers.Add(P);
		if (!P.ClubCN.IsEmpty() && !SeenClubs.Contains(P.ClubCN))
		{
			SeenClubs.Add(P.ClubCN);
			TrainingPoolClubNames.Add(P.ClubCN);
		}
	}

	// 2) Merge full real rosters from Content/Data/club_rosters.json
	const FString RosPath = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Data/club_rosters.json"));
	FString RosText;
	if (FFileHelper::LoadFileToString(RosText, *RosPath))
	{
		TSharedPtr<FJsonObject> RRoot;
		TSharedRef<TJsonReader<>> RReader = TJsonReaderFactory<>::Create(RosText);
		if (FJsonSerializer::Deserialize(RReader, RRoot) && RRoot.IsValid())
		{
			const TSharedPtr<FJsonObject>* RostersObj = nullptr;
			if (RRoot->TryGetObjectField(TEXT("rosters"), RostersObj) && RostersObj && RostersObj->IsValid())
			{
				for (const auto& Pair : (*RostersObj)->Values)
				{
					const FString TeamId(*Pair.Key);
					const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
					if (!Pair.Value.IsValid() || !Pair.Value->TryGetArray(Arr) || !Arr) continue;
					const FString ClubCN = TeamIdToClubCN.Contains(TeamId) ? TeamIdToClubCN[TeamId] : TeamId;
					const FString LeagueCN = TeamIdToLeagueCN.Contains(TeamId) ? TeamIdToLeagueCN[TeamId] : TEXT("");
					TArray<int32>& RosterList = TrainingClubRosterIndices.FindOrAdd(TeamId);
					for (const auto& PV : *Arr)
					{
						const TSharedPtr<FJsonObject> O = PV->AsObject();
						if (!O.IsValid()) continue;
						FFootballPlayerCard Card;
						ParseCardObj(O, ClubCN, LeagueCN, Card);
						const FString K = (Card.NameEN + TEXT("|") + Card.ClubCN).ToLower();
						if (const int32* FoundIdx = KeyToIdx.Find(K))
						{
							RosterList.Add(*FoundIdx);
						}
						else
						{
							const int32 NewIdx = TrainingPoolPlayers.Add(MoveTemp(Card));
							KeyToIdx.Add(K, NewIdx);
							RosterList.Add(NewIdx);
							if (!ClubCN.IsEmpty() && !SeenClubs.Contains(ClubCN))
							{
								SeenClubs.Add(ClubCN);
								TrainingPoolClubNames.Add(ClubCN);
							}
						}
					}
				}
			}
		}
	}
	TrainingPoolClubNames.Sort();
	UE_LOG(LogYFootball, Display, TEXT("[Training] Loaded read-only player pool: %d players across %d clubs."),
		TrainingPoolPlayers.Num(), TrainingPoolClubNames.Num());
}

TArray<FFootballPlayerCard> UYFootballGameInstance::GetTrainingClubRosterByTeamId(const FString& TeamIdStr)
{
	EnsureTrainingPoolLoaded();
	TArray<FFootballPlayerCard> Out;
	if (const TArray<int32>* Idxs = TrainingClubRosterIndices.Find(TeamIdStr))
	{
		for (int32 i : *Idxs)
		{
			if (TrainingPoolPlayers.IsValidIndex(i)) Out.Add(TrainingPoolPlayers[i]);
		}
	}
	return Out;
}

TArray<FFootballPlayerCard> UYFootballGameInstance::GetTrainingDefaultOpponentXI(int32 OpponentClubId)
{
	EnsureTrainingPoolLoaded();
	const FFootballClubInfo Opp = GetClubById(OpponentClubId);
	TArray<FFootballPlayerCard> Pool;
	if (!Opp.TeamIdStr.IsEmpty())
	{
		Pool = GetTrainingClubRosterByTeamId(Opp.TeamIdStr);
	}
	if (Pool.Num() < 11)
	{
		return BuildOpponentXICards(OpponentClubId);
	}

	TArray<FFootballPlayerCard> Out;
	TSet<int32> UsedIdx;
	auto Pick = [&](EFootballZone Z, int32 Count)
	{
		TArray<int32> Cand;
		for (int32 i = 0; i < Pool.Num(); ++i)
		{
			if (!UsedIdx.Contains(i) && Pool[i].Zone == Z) Cand.Add(i);
		}
		Cand.Sort([&](int32 A, int32 B) { return Pool[A].OVR > Pool[B].OVR; });
		for (int32 k = 0; k < Count && k < Cand.Num(); ++k)
		{
			UsedIdx.Add(Cand[k]);
			Out.Add(Pool[Cand[k]]);
		}
	};
	Pick(EFootballZone::GK, 1);
	Pick(EFootballZone::DEF, 4);
	Pick(EFootballZone::MID, 3);
	Pick(EFootballZone::ATT, 3);
	for (int32 i = 0; i < Pool.Num() && Out.Num() < 11; ++i)
	{
		if (!UsedIdx.Contains(i)) { UsedIdx.Add(i); Out.Add(Pool[i]); }
	}
	return Out;
}

// Restore the fixture list from Content on login without resetting the manager's roster or finances.
void UYFootballGameInstance::RestoreVenueSchedule()
{
	const FString& LeagueId = UserLeagueId;
	if (GetClubsForLeagueV2(LeagueId).IsEmpty()) return;
	UserCupFixtures.Reset();
	// Replace LeagueClubs with the real clubs of the chosen league
	LeagueClubs.Reset();
	const TArray<FClubV2CatalogEntry> RealClubs = GetClubsForLeagueV2(LeagueId);
	for (const auto& RC : RealClubs)
	{
		FFootballClubInfo Info;
		Info.Id = FCString::Atoi(*RC.TeamId);
		Info.TeamIdStr = RC.TeamId;
		Info.NameCN = RC.NameCN;
		Info.NameEN = RC.NameEN;
		Info.UECrest = RC.UECrest;
		Info.CompBadge = RC.Season1CompBadge;
		Info.bIsPlaceholder = RC.bIsPlaceholder;
		Info.OVR = FMath::RoundToInt(RC.Best11OVR);
		LeagueClubs.Add(Info);
	}

	const TSharedPtr<FJsonObject>* NamesMapObj = nullptr;
	TMap<FString, FString> ExtraClubNames;
	// Parse clubs_catalog.json name map for non-core cup opponents (e.g. ACL J1/K1/West Asia)
	{
		const FString CatPath2 = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Data/clubs_catalog.json"));
		FString CatText2;
		if (FFileHelper::LoadFileToString(CatText2, *CatPath2))
		{
			TSharedPtr<FJsonObject> CRoot2;
			TSharedRef<TJsonReader<>> CR2 = TJsonReaderFactory<>::Create(CatText2);
			if (FJsonSerializer::Deserialize(CR2, CRoot2) && CRoot2.IsValid() && CRoot2->TryGetObjectField(TEXT("all_club_names"), NamesMapObj) && NamesMapObj && NamesMapObj->IsValid())
			{
				for (const auto& Pair : (*NamesMapObj)->Values)
				{
					ExtraClubNames.Add(FString(*Pair.Key), Pair.Value->AsString());
				}
			}
		}
	}

	// Load real double-RR schedule from season_schedules_v2.json
	LeagueFixtures.Reset();
	const FString SchedPath = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Data/season_schedules_v2.json"));
	FString SchedText;
	if (FFileHelper::LoadFileToString(SchedText, *SchedPath))
	{
		TSharedPtr<FJsonObject> SRoot;
		TSharedRef<TJsonReader<>> SReader = TJsonReaderFactory<>::Create(SchedText);
		if (FJsonSerializer::Deserialize(SReader, SRoot) && SRoot.IsValid())
		{
			const TSharedPtr<FJsonObject>* LSO = nullptr;
			if (SRoot->TryGetObjectField(TEXT("league_schedules"), LSO) && LSO && LSO->IsValid())
			{
				const TArray<TSharedPtr<FJsonValue>>* RArr = nullptr;
				if ((*LSO)->TryGetArrayField(LeagueId, RArr))
				{
					for (const auto& RV : *RArr)
					{
						const TSharedPtr<FJsonObject> RO = RV->AsObject();
						if (!RO.IsValid()) continue;
						int32 RNo = 1, MD = 1;
						RO->TryGetNumberField(TEXT("round"), RNo);
						RO->TryGetNumberField(TEXT("matchday"), MD);
						const TArray<TSharedPtr<FJsonValue>>* MArr = nullptr;
						if (RO->TryGetArrayField(TEXT("matches"), MArr))
						{
							for (const auto& MV : *MArr)
							{
								const auto Pair = MV->AsArray();
								if (Pair.Num() == 2)
								{
									FLeagueFixture Fix;
									Fix.Round = RNo;
									// Map league round onto real season calendar Saturdays (Sep 5 = Day 5, +7d/round)
									Fix.DayOfSeason = FMath::Clamp(5 + (RNo - 1) * 7, 1, 365);
									Fix.HomeClubId = FCString::Atoi(*Pair[0]->AsString());
									Fix.AwayClubId = FCString::Atoi(*Pair[1]->AsString());
									LeagueFixtures.Add(Fix);
									if ((Fix.HomeClubId == UserClubNumericId || Fix.AwayClubId == UserClubNumericId) && RNo == CurrentRoundIndex + 1)
									{
										ActiveOpponentClubId = (Fix.HomeClubId == UserClubNumericId) ? Fix.AwayClubId : Fix.HomeClubId;
									}
								}
							}
						}
					}
				}
			}

			// Parse user's real cup/continental fixtures onto midweek Wednesdays (Sep 2 = Day 2, +7d/slot)
			UserCupFixtures.Reset();
			const TArray<TSharedPtr<FJsonValue>>* CupsArr = nullptr;
			if (SRoot->TryGetArrayField(TEXT("cups"), CupsArr))
			{
				for (const auto& CV : *CupsArr)
				{
					const TSharedPtr<FJsonObject> CO = CV->AsObject();
					if (!CO.IsValid()) continue;
					FString CompId, CompName, CompType, CompCrest;
					CO->TryGetStringField(TEXT("comp_id"), CompId);
					CO->TryGetStringField(TEXT("name_cn"), CompName);
					CO->TryGetStringField(TEXT("type"), CompType);
					CO->TryGetStringField(TEXT("ue_crest"), CompCrest);
					const TArray<TSharedPtr<FJsonValue>>* RArr2 = nullptr;
					if (!CO->TryGetArrayField(TEXT("rounds"), RArr2)) continue;
					for (const auto& RV2 : *RArr2)
					{
						const TSharedPtr<FJsonObject> RO2 = RV2->AsObject();
						if (!RO2.IsValid()) continue;
						FString RName;
						int32 MD = 2;
						RO2->TryGetStringField(TEXT("name"), RName);
						RO2->TryGetNumberField(TEXT("matchday"), MD);
						const int32 WedDay = FMath::Clamp(2 + 7 * FMath::Max(0, (MD / 2) - 1), 2, 360);
						const TArray<TSharedPtr<FJsonValue>>* MArr2 = nullptr;
						if (!RO2->TryGetArrayField(TEXT("matches"), MArr2)) continue;
						for (const auto& MV2 : *MArr2)
						{
							const auto Trip = MV2->AsArray();
							if (Trip.Num() < 2) continue;
							const FString H = Trip[0]->AsString();
							const FString A = Trip[1]->AsString();
							if (H != UserClubId && A != UserClubId) continue;
							FCupCalendarFixture CF;
							CF.CompId = CompId;
							CF.CompNameCN = CompName;
							CF.CompType = CompType;
							CF.CompCrest = CompCrest;
							CF.RoundName = RName;
							CF.DayOfSeason = WedDay;
							CF.HomeToken = H;
							CF.AwayToken = A;
							CF.bIsHome = (H == UserClubId);
							const FString OppTok = CF.bIsHome ? A : H;
							CF.OpponentLabel = OppTok;
							bool bFoundClub = false;
							for (const auto& CE : AllClubsV2)
							{
								if (CE.TeamId == OppTok)
								{
									CF.OpponentLabel = CE.NameCN;
									CF.OpponentCrest = CE.UECrest;
									bFoundClub = true;
									break;
								}
							}
							if (!bFoundClub)
							{
								if (const FString* MappedName = ExtraClubNames.Find(OppTok))
								{
									CF.OpponentLabel = *MappedName;
								}
								const FString RelClubCrest = FString::Printf(TEXT("clubs/%s.png"), *OppTok);
								if (FPaths::FileExists(FPaths::Combine(FPaths::ProjectContentDir(), TEXT("UI/Crests"), RelClubCrest)))
								{
									CF.OpponentCrest = RelClubCrest;
								}
							}
							UserCupFixtures.Add(CF);
						}
					}
				}
			}
		}
	}

}

FString UYFootballGameInstance::ResolveMatchVenue(int32& OpponentId) const
{
	for (const auto& Cup : UserCupFixtures)
	{
		if (Cup.DayOfSeason != CalendarDayOfSeason) continue;
		const int32 Other = FCString::Atoi(*(Cup.bIsHome ? Cup.AwayToken : Cup.HomeToken));
		if (Other > 0) OpponentId = Other;
		return Cup.bIsHome ? HomeVenue : YFVenues::Away(HomeVenue, Other);
	}
	for (const auto& Game : LeagueFixtures)
	{
		if (Game.Round != CurrentRoundIndex + 1 || Game.bPlayed) continue;
		if (Game.HomeClubId == UserClubNumericId)
		{
			OpponentId = Game.AwayClubId;
			return HomeVenue;
		}
		if (Game.AwayClubId == UserClubNumericId)
		{
			OpponentId = Game.HomeClubId;
			return YFVenues::Away(HomeVenue, OpponentId);
		}
	}
	return HomeVenue;
}
