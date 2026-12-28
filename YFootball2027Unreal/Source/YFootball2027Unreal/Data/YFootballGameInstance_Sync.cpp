#include "Data/YFootballGameInstance.h"
#include "Data/FootballVenues.h"
#include "Data/FootballTactics.h"
#include "Data/FootballTeamSpirit.h"
#include "YFootball2027Unreal.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Modules/ModuleManager.h"
#include "Engine/Texture2D.h"
#include "Engine/Engine.h"
#include "TextureResource.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Misc/Guid.h"
#include "Misc/CommandLine.h"
#include "GenericPlatform/GenericPlatformHttp.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

void UYFootballGameInstance::SetServerUrl(const FString& Url)
{
	FString Clean = Url.TrimStartAndEnd();
	while (Clean.EndsWith(TEXT("/"))) Clean.LeftChopInline(1);
	if (Clean.IsEmpty()) Clean = TEXT("http://127.0.0.1:12344");
	if (!Clean.StartsWith(TEXT("http://")) && !Clean.StartsWith(TEXT("https://")))
	{
		Clean = TEXT("http://") + Clean;
	}
	Backend.BaseUrl = Clean;
	Backend.SaveSessionMeta();
}

FString UYFootballGameInstance::GetConnStatusLabel() const
{
	switch (ConnState)
	{
	case EAuthConnState::Connecting:             return TEXT("连接中…");
	case EAuthConnState::Online:                 return TEXT("在线已同步");
	case EAuthConnState::OfflineCached:          return TEXT("离线模式");
	case EAuthConnState::UnauthenticatedOnline:  return TEXT("未登录 · 服务器在线");
	case EAuthConnState::UnauthenticatedOffline: return TEXT("未连接服务器");
	default: return TEXT("未知");
	}
}

void UYFootballGameInstance::ProbeServerAndRestoreSession()
{
#if WITH_EDITOR
	if (FParse::Param(FCommandLine::Get(), TEXT("YFUseStarterDB")))
	{
		ConnState = EAuthConnState::UnauthenticatedOffline;
		UE_LOG(LogYFootball, Log, TEXT("ProbeServer skipped due to -YFUseStarterDB (editor preview mode)"));
		return;
	}
#endif
	FString SavedUrl, SavedTok, SavedUser, SavedClub;
	const bool bHasSavedSession = Backend.LoadSessionMeta(SavedUrl, SavedTok, SavedUser, SavedClub);
	Backend.BaseUrl = SavedUrl;
	Backend.AuthToken = SavedTok;
	Backend.LoggedInUser = SavedUser;
	Backend.LoggedInClubName = SavedClub;
	ConnState = EAuthConnState::Connecting;
	LastOnlineError = FBackendErrorInfo();

	// Allow command-line override for automated test verification
	FString CmdUrl;
	if (FParse::Value(FCommandLine::Get(), TEXT("YFServer="), CmdUrl) && !CmdUrl.IsEmpty())
	{
		SetServerUrl(CmdUrl);
	}

	TWeakObjectPtr<UYFootballGameInstance> WeakSelf(this);
	Backend.RequestJSON(TEXT("GET"), TEXT("/api/v1/meta"), nullptr, FYFHttpCallback::CreateLambda(
		[WeakSelf, bHasSavedSession, SavedUser, SavedTok](bool bOk, int32 Code, TSharedPtr<FJsonObject> Obj)
		{
			if (!WeakSelf.IsValid()) return;
			UYFootballGameInstance* Self = WeakSelf.Get();
			Self->bServerReachable = bOk;
			UE_LOG(LogYFootball, Log, TEXT("ProbeServer: ok=%d code=%d"), bOk ? 1 : 0, Code);
			if (Self->IsAuthenticated())
			{
				Self->OnDataUpdated.Broadcast();
				return;
			}
			if (!bOk)
			{
				Self->LastOnlineError.bHasError = true;
				Self->LastOnlineError.StatusCode = Code;
				Self->LastOnlineError.Title = TEXT("无法连接游戏服务器");
				Self->LastOnlineError.Message = FFootballBackendClient::TranslateErrorToFriendlyCN(Code, TEXT(""));
				Self->LastOnlineError.ActionHint = TEXT("");
				if (bHasSavedSession && Self->Backend.HasClubSnapshot(SavedUser))
				{
					Self->LoadLocalClubCache(SavedUser);
					Self->ConnState = EAuthConnState::OfflineCached;
				}
				else
				{
					Self->ConnState = EAuthConnState::UnauthenticatedOffline;
				}
				Self->OnDataUpdated.Broadcast();
				return;
			}
			if (Obj.IsValid())
			{
				double CatVer = 0;
				Obj->TryGetNumberField(TEXT("catalog_version"), CatVer);
				Self->ServerCatalogVersion = (int64)CatVer;
				Obj->TryGetStringField(TEXT("server_now"), Self->ServerNowStr);
			}
			if (bHasSavedSession && !SavedTok.IsEmpty())
			{
				Self->FetchPlayerStateFromServer();
			}
			else if (!Self->IsAuthenticated())
			{
				Self->ConnState = EAuthConnState::UnauthenticatedOnline;
				Self->OnDataUpdated.Broadcast();
			}
		}));
}

void UYFootballGameInstance::LoginPlayer(const FString& Username, const FString& Password, const FString& ServerUrl)
{
	if (!ServerUrl.IsEmpty()) SetServerUrl(ServerUrl);
	bIsSyncing = true;
	LastOnlineError = FBackendErrorInfo();
	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("username"), Username.TrimStartAndEnd());
	Body->SetStringField(TEXT("password"), Password);

	TWeakObjectPtr<UYFootballGameInstance> WeakSelf(this);
	Backend.RequestJSON(TEXT("POST"), TEXT("/api/v1/auth/login"), Body, FYFHttpCallback::CreateLambda(
		[WeakSelf](bool bOk, int32 Code, TSharedPtr<FJsonObject> Obj)
		{
			if (!WeakSelf.IsValid()) return;
			UYFootballGameInstance* Self = WeakSelf.Get();
			Self->bIsSyncing = false;
			if (!bOk || !Obj.IsValid())
			{
				FString ErrMsg;
				if (Obj.IsValid()) Obj->TryGetStringField(TEXT("error"), ErrMsg);
				const FString Friendly = FFootballBackendClient::TranslateErrorToFriendlyCN(Code, ErrMsg);
				Self->bServerReachable = (Code != 0);
				Self->LastOnlineError = { true, TEXT("登录失败"), Friendly, TEXT(""), Code };
				Self->OnAuthCompleted.Broadcast(false, Friendly);
				Self->OnDataUpdated.Broadcast();
				UE_LOG(LogYFootball, Warning, TEXT("Login failed: code=%d msg=%s"), Code, *Friendly);
				return;
			}
			Self->bServerReachable = true;
			Obj->TryGetStringField(TEXT("token"), Self->Backend.AuthToken);
			const TSharedPtr<FJsonObject>* UserObj = nullptr;
			if (Obj->TryGetObjectField(TEXT("user"), UserObj) && UserObj && UserObj->IsValid())
			{
				(*UserObj)->TryGetStringField(TEXT("username"), Self->Backend.LoggedInUser);
				(*UserObj)->TryGetStringField(TEXT("club_name"), Self->Backend.LoggedInClubName);
				(*UserObj)->TryGetStringField(TEXT("club_id"), Self->UserClubId);
				(*UserObj)->TryGetStringField(TEXT("league_id"), Self->UserLeagueId);
				(*UserObj)->TryGetBoolField(TEXT("club_locked"), Self->bClubLocked);
				(*UserObj)->TryGetBoolField(TEXT("club_selected"), Self->bClubSelected);
				if (!Self->UserClubId.IsEmpty()) Self->UserClubNumericId = FCString::Atoi(*Self->UserClubId);
				if (!Self->Backend.LoggedInClubName.IsEmpty()) Self->UserClubNameCN = Self->Backend.LoggedInClubName;
			}
			double Rev = 1;
			Obj->TryGetNumberField(TEXT("revision"), Rev);
			Self->ServerStateRevision = (int32)Rev;
			Self->HomeVenue = TEXT("old_trafford");
			const TSharedPtr<FJsonObject>* CsObj = nullptr;
			if (Obj->TryGetObjectField(TEXT("club_state"), CsObj) && CsObj && CsObj->IsValid())
			{
				FString VenueId;
				(*CsObj)->TryGetStringField(TEXT("home_venue"), VenueId);
				Self->HomeVenue = YFVenues::Get(VenueId).Id;
				bool bInit = false;
				(*CsObj)->TryGetBoolField(TEXT("initialized"), bInit);
				if (bInit)
				{
					Self->ApplyClubStateJsonObj(*CsObj);
					if (Self->bClubSelected && !Self->UserClubId.IsEmpty() && !Self->UserLeagueId.IsEmpty())
					{
						Self->RefreshActiveUserCups();
					}
				}
			}
			Self->ParseEventProgress(Obj);
			Self->ConnState = EAuthConnState::Online;
			Self->Backend.SaveSessionMeta();
			Self->SaveLocalClubCache();
			Self->RefreshServerPools();
			Self->RefreshServerEvents();
            Self->RetryEventResults();
			Self->OnAuthCompleted.Broadcast(true, Self->bClubSelected ? TEXT("登录成功，已同步俱乐部数据") : TEXT("登录成功，请选择联赛与俱乐部"));
			Self->OnDataUpdated.Broadcast();
			UE_LOG(LogYFootball, Log, TEXT("Login OK: user=%s rev=%d"), *Self->Backend.LoggedInUser, Self->ServerStateRevision);
		}));
}

void UYFootballGameInstance::RegisterPlayer(const FString& Username, const FString& Password, const FString& ClubName, const FString& ServerUrl, FString Venue)
{
	if (!ServerUrl.IsEmpty()) SetServerUrl(ServerUrl);
	bIsSyncing = true;
	LastOnlineError = FBackendErrorInfo();
	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("username"), Username.TrimStartAndEnd());
	Body->SetStringField(TEXT("password"), Password);
	Body->SetStringField(TEXT("club_name"), ClubName.TrimStartAndEnd());
	Body->SetStringField(TEXT("home_venue"), YFVenues::Get(Venue).Id);

	TWeakObjectPtr<UYFootballGameInstance> WeakSelf(this);
	Backend.RequestJSON(TEXT("POST"), TEXT("/api/v1/auth/register"), Body, FYFHttpCallback::CreateLambda(
		[WeakSelf, Venue](bool bOk, int32 Code, TSharedPtr<FJsonObject> Obj)
		{
			if (!WeakSelf.IsValid()) return;
			UYFootballGameInstance* Self = WeakSelf.Get();
			Self->bIsSyncing = false;
			if (!bOk || !Obj.IsValid())
			{
				FString ErrMsg;
				if (Obj.IsValid()) Obj->TryGetStringField(TEXT("error"), ErrMsg);
				const FString Friendly = FFootballBackendClient::TranslateErrorToFriendlyCN(Code, ErrMsg);
				Self->LastOnlineError = { true, TEXT("注册失败"), Friendly, TEXT("换个账号名或确认服务器（12344）已启动。"), Code };
				Self->OnAuthCompleted.Broadcast(false, Friendly);
				Self->OnDataUpdated.Broadcast();
				UE_LOG(LogYFootball, Warning, TEXT("Login failed: code=%d msg=%s"), Code, *Friendly);
				return;
			}
			Self->bServerReachable = true;
			Obj->TryGetStringField(TEXT("token"), Self->Backend.AuthToken);
			const TSharedPtr<FJsonObject>* UserObj = nullptr;
			if (Obj->TryGetObjectField(TEXT("user"), UserObj) && UserObj && UserObj->IsValid())
			{
				(*UserObj)->TryGetStringField(TEXT("username"), Self->Backend.LoggedInUser);
				(*UserObj)->TryGetStringField(TEXT("club_name"), Self->Backend.LoggedInClubName);
				(*UserObj)->TryGetStringField(TEXT("club_id"), Self->UserClubId);
				(*UserObj)->TryGetStringField(TEXT("league_id"), Self->UserLeagueId);
				(*UserObj)->TryGetBoolField(TEXT("club_locked"), Self->bClubLocked);
				(*UserObj)->TryGetBoolField(TEXT("club_selected"), Self->bClubSelected);
			}
			Self->HomeVenue = YFVenues::Get(Venue).Id;
			Self->ConnState = EAuthConnState::Online;
			Self->Backend.SaveSessionMeta();
			Self->RefreshServerPools();
			Self->RefreshServerEvents();
            Self->RetryEventResults();
			Self->OnAuthCompleted.Broadcast(true, Self->bClubSelected ? TEXT("注册成功") : TEXT("注册成功，请选择五大联赛或中超俱乐部"));
			Self->OnDataUpdated.Broadcast();
		}));
}

void UYFootballGameInstance::LogoutPlayer()
{
	if (!Backend.AuthToken.IsEmpty())
	{
		Backend.RequestJSON(TEXT("POST"), TEXT("/api/v1/auth/logout"), nullptr, FYFHttpCallback());
	}
	HomeVenue = TEXT("old_trafford");
	Backend.ClearSessionMeta();
	ServerPools.Reset();
	ServerEvents.Reset();
	ServerCards.Reset();
    EventSyncStatus.Reset();
    InFlightReport.Reset();
	EventStageProgress.Reset();
	ConnState = bServerReachable ? EAuthConnState::UnauthenticatedOnline : EAuthConnState::UnauthenticatedOffline;
	OnDataUpdated.Broadcast();
}

void UYFootballGameInstance::FetchPlayerStateFromServer()
{
	bIsSyncing = true;
	TWeakObjectPtr<UYFootballGameInstance> WeakSelf(this);
	Backend.RequestJSON(TEXT("GET"), TEXT("/api/v1/player/state"), nullptr, FYFHttpCallback::CreateLambda(
		[WeakSelf](bool bOk, int32 Code, TSharedPtr<FJsonObject> Obj)
		{
			if (!WeakSelf.IsValid()) return;
			UYFootballGameInstance* Self = WeakSelf.Get();
			Self->bIsSyncing = false;
			if (!bOk || !Obj.IsValid())
			{
				if (Code == 401)
				{
					Self->bServerReachable = true;
					Self->Backend.ClearSessionMeta();
					Self->ConnState = EAuthConnState::UnauthenticatedOnline;
					Self->LastOnlineError = { true, TEXT("登录已过期"), TEXT("请重新登录账号以继续查看俱乐部数据。"), TEXT(""), 401 };
				}
				else if (!Self->Backend.LoggedInUser.IsEmpty() && Self->Backend.HasClubSnapshot(Self->Backend.LoggedInUser))
				{
					Self->bServerReachable = false;
					Self->LoadLocalClubCache(Self->Backend.LoggedInUser);
					Self->ConnState = EAuthConnState::OfflineCached;
					Self->LastOnlineError = { true, TEXT("已切换到离线模式"), FFootballBackendClient::TranslateErrorToFriendlyCN(Code, TEXT("")), TEXT(""), Code };
				}
				else
				{
					Self->bServerReachable = false;
					Self->ConnState = EAuthConnState::UnauthenticatedOffline;
				}
				Self->OnDataUpdated.Broadcast();
				return;
			}
			Self->bServerReachable = true;
			double Rev = 1;
			Obj->TryGetNumberField(TEXT("revision"), Rev);
			Self->ServerStateRevision = (int32)Rev;
			const TSharedPtr<FJsonObject>* UserObj = nullptr;
			if (Obj->TryGetObjectField(TEXT("user"), UserObj) && UserObj && UserObj->IsValid())
			{
				(*UserObj)->TryGetStringField(TEXT("username"), Self->Backend.LoggedInUser);
				(*UserObj)->TryGetStringField(TEXT("club_name"), Self->Backend.LoggedInClubName);
			}
			const TSharedPtr<FJsonObject>* CsObj = nullptr;
			if (Obj->TryGetObjectField(TEXT("club_state"), CsObj) && CsObj && CsObj->IsValid())
			{
				FString VenueId;
				(*CsObj)->TryGetStringField(TEXT("home_venue"), VenueId);
				Self->HomeVenue = YFVenues::Get(VenueId).Id;
				bool bInit = false;
				(*CsObj)->TryGetBoolField(TEXT("initialized"), bInit);
				if (bInit) Self->ApplyClubStateJsonObj(*CsObj);
				else Self->PushPlayerStateToServer();
			}
			Self->ParseEventProgress(Obj);
			Self->ConnState = EAuthConnState::Online;
			Self->LastOnlineError = FBackendErrorInfo();
			Self->SaveLocalClubCache();
			Self->RefreshServerPools();
			Self->RefreshServerEvents();
            Self->RetryEventResults();
			Self->OnDataUpdated.Broadcast();
		}));
}

void UYFootballGameInstance::PushPlayerStateToServer()
{
	if (!IsOnline() || Backend.AuthToken.IsEmpty()) return;
	TSharedPtr<FJsonObject> Wrapper = MakeShared<FJsonObject>();
	Wrapper->SetObjectField(TEXT("club_state"), BuildClubStateJsonObj());

	TWeakObjectPtr<UYFootballGameInstance> WeakSelf(this);
	Backend.RequestJSON(TEXT("PUT"), TEXT("/api/v1/player/state"), Wrapper, FYFHttpCallback::CreateLambda(
		[WeakSelf](bool bOk, int32 Code, TSharedPtr<FJsonObject> Obj)
		{
			if (!WeakSelf.IsValid()) return;
			UYFootballGameInstance* Self = WeakSelf.Get();
			if (bOk && Obj.IsValid())
			{
				double Rev = Self->ServerStateRevision;
				Obj->TryGetNumberField(TEXT("revision"), Rev);
				Self->ServerStateRevision = (int32)Rev;
				Self->LastOnlineError = FBackendErrorInfo();
			}
			else if (Code == 0)
			{
				Self->bServerReachable = false;
				Self->ConnState = EAuthConnState::OfflineCached;
				Self->LastOnlineError = { true, TEXT("与服务器断开"), TEXT("已保存至本地缓存。"), TEXT(""), 0 };
				Self->OnDataUpdated.Broadcast();
			}
		}));
}

void UYFootballGameInstance::RefreshServerPools()
{
	TWeakObjectPtr<UYFootballGameInstance> WeakSelf(this);
	Backend.RequestJSON(TEXT("GET"), TEXT("/api/v1/pools"), nullptr, FYFHttpCallback::CreateLambda(
		[WeakSelf](bool bOk, int32 Code, TSharedPtr<FJsonObject> Obj)
		{
			if (!WeakSelf.IsValid()) return;
			UYFootballGameInstance* Self = WeakSelf.Get();
			if (!bOk || !Obj.IsValid())
			{
				Self->LastPoolError = { true, TEXT("无法获取限时卡池"), FFootballBackendClient::TranslateErrorToFriendlyCN(Code, TEXT("")), TEXT(""), Code };
				Self->OnDataUpdated.Broadcast();
				return;
			}
			Self->LastPoolError = FBackendErrorInfo();
			Self->bServerReachable = true;
			Self->ServerPools.Reset();
			const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
			if (Obj->TryGetArrayField(TEXT("items"), Items))
			{
				for (const auto& V : *Items)
				{
					const auto O = V->AsObject();
					if (!O.IsValid()) continue;
					FServerPoolInfo Info;
					O->TryGetStringField(TEXT("id"), Info.Id);
					O->TryGetStringField(TEXT("name"), Info.Name);
					O->TryGetStringField(TEXT("intro"), Info.Intro);
					O->TryGetStringField(TEXT("rules"), Info.Rules);
					O->TryGetStringField(TEXT("state"), Info.State);
					O->TryGetStringField(TEXT("banner_url"), Info.BannerUrl);
					O->TryGetStringField(TEXT("start_at"), Info.StartAt);
					O->TryGetStringField(TEXT("end_at"), Info.EndAt);
					double Num = 0;
					if (O->TryGetNumberField(TEXT("price"), Num)) Info.Price = (int64)Num;
					if (O->TryGetNumberField(TEXT("ten_price"), Num)) Info.TenPrice = (int64)Num;
					if (O->TryGetNumberField(TEXT("target_units"), Num)) Info.TargetUnits = (int32)Num;
					if (O->TryGetNumberField(TEXT("ordinary_units"), Num)) Info.OrdinaryUnits = (int32)Num;
					if (O->TryGetNumberField(TEXT("n4"), Num)) Info.N4 = (int32)Num;
					if (O->TryGetNumberField(TEXT("n5"), Num)) Info.N5 = (int32)Num;
					if (O->TryGetNumberField(TEXT("ten_any_rate"), Num)) Info.TenAnyRate = (float)Num;
					O->TryGetBoolField(TEXT("paused"), Info.bPaused);
					const TArray<TSharedPtr<FJsonValue>>* TArr = nullptr;
					if (O->TryGetArrayField(TEXT("targets"), TArr))
					{
						for (const auto& TV : *TArr)
						{
							const auto TO = TV->AsObject();
							if (!TO.IsValid()) continue;
							FServerPoolTarget T;
							TO->TryGetStringField(TEXT("id"), T.Id);
							TO->TryGetStringField(TEXT("name"), T.Name);
							TO->TryGetStringField(TEXT("series"), T.Series);
							TO->TryGetStringField(TEXT("pos"), T.Pos);
							TO->TryGetStringField(TEXT("art_url"), T.ArtUrl);
							if (TO->TryGetNumberField(TEXT("ovr"), Num)) T.OVR = (int32)Num;
							if (TO->TryGetNumberField(TEXT("prob_units"), Num)) T.ProbUnits = (int32)Num;
							Info.Targets.Add(T);
						}
					}
					Self->ServerPools.Add(Info);
				}
			}
			Self->OnDataUpdated.Broadcast();
		}));
}

void UYFootballGameInstance::RefreshServerEvents()
{
	TWeakObjectPtr<UYFootballGameInstance> WeakSelf(this);
	Backend.RequestJSON(TEXT("GET"), TEXT("/api/v1/events"), nullptr, FYFHttpCallback::CreateLambda(
		[WeakSelf](bool bOk, int32 Code, TSharedPtr<FJsonObject> Obj)
		{
			if (!WeakSelf.IsValid()) return;
			UYFootballGameInstance* Self = WeakSelf.Get();
			if (!bOk || !Obj.IsValid())
			{
				Self->LastEventError = { true, TEXT("无法获取活动赛事"), FFootballBackendClient::TranslateErrorToFriendlyCN(Code, TEXT("")), TEXT(""), Code };
				Self->OnDataUpdated.Broadcast();
				return;
			}
			Self->LastEventError = FBackendErrorInfo();
			Self->bServerReachable = true;
			Self->ServerEvents.Reset();
			const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
			if (Obj->TryGetArrayField(TEXT("items"), Items))
			{
				for (const auto& V : *Items)
				{
					const auto O = V->AsObject();
					if (!O.IsValid()) continue;
					FServerEventInfo Ev;
					O->TryGetStringField(TEXT("id"), Ev.Id);
					O->TryGetStringField(TEXT("name"), Ev.Name);
					O->TryGetStringField(TEXT("intro"), Ev.Intro);
					O->TryGetStringField(TEXT("state"), Ev.State);
					O->TryGetStringField(TEXT("cover_url"), Ev.CoverUrl);
					O->TryGetStringField(TEXT("start_at"), Ev.StartAt);
					O->TryGetStringField(TEXT("end_at"), Ev.EndAt);
					double Num = 0;
					if (O->TryGetNumberField(TEXT("stages_count"), Num)) Ev.StagesCount = (int32)Num;
					if (O->TryGetNumberField(TEXT("bonus"), Num)) Ev.BonusEur = (int32)Num;
					O->TryGetBoolField(TEXT("paused"), Ev.bPaused);
					Self->ServerEvents.Add(Ev);
					Self->FetchServerEventDetail(Ev.Id);
				}
			}
			Self->OnDataUpdated.Broadcast();
		}));
}

void UYFootballGameInstance::FetchServerEventDetail(const FString& EventId)
{
	if (EventId.IsEmpty()) return;
	TWeakObjectPtr<UYFootballGameInstance> WeakSelf(this);
	Backend.RequestJSON(TEXT("GET"), TEXT("/api/v1/events/") + EventId, nullptr, FYFHttpCallback::CreateLambda(
		[WeakSelf, EventId](bool bOk, int32, TSharedPtr<FJsonObject> Obj)
		{
			if (!WeakSelf.IsValid() || !bOk || !Obj.IsValid()) return;
			UYFootballGameInstance* Self = WeakSelf.Get();
			for (FServerEventInfo& Ev : Self->ServerEvents)
			{
				if (Ev.Id != EventId) continue;
				Ev.Stages.Reset();
				const TArray<TSharedPtr<FJsonValue>>* SArr = nullptr;
				if (Obj->TryGetArrayField(TEXT("stages"), SArr))
				{
					for (const auto& SV : *SArr)
					{
						const auto SO = SV->AsObject();
						if (!SO.IsValid()) continue;
						FServerEventStage St;
						SO->TryGetStringField(TEXT("id"), St.Id);
						SO->TryGetStringField(TEXT("name"), St.Name);
						SO->TryGetStringField(TEXT("description"), St.Description);
						SO->TryGetStringField(TEXT("team"), St.Team);
						SO->TryGetStringField(TEXT("formation"), St.Formation);
						SO->TryGetStringField(TEXT("condition"), St.Condition);
						SO->TryGetStringField(TEXT("weather"), St.Weather);
						SO->TryGetStringField(TEXT("time_of_day"), St.TimeOfDay);
						SO->TryGetStringField(TEXT("cover_url"), St.CoverUrl);
						double N = 0;
						if (SO->TryGetNumberField(TEXT("power"), N)) St.Power = (int32)N;
						if (SO->TryGetNumberField(TEXT("difficulty"), N)) St.Difficulty = (int32)N;
						if (SO->TryGetNumberField(TEXT("minutes"), N)) St.Minutes = (int32)N;
						if (SO->TryGetNumberField(TEXT("first"), N)) St.FirstRewardEur = (int32)N;
						if (SO->TryGetNumberField(TEXT("repeat"), N)) St.RepeatRewardEur = (int32)N;
						if (SO->TryGetNumberField(TEXT("limit"), N)) St.RepeatLimit = (int32)N;
						if (SO->TryGetNumberField(TEXT("attempts"), N)) St.AttemptsLimit = (int32)N;
						const TArray<TSharedPtr<FJsonValue>>* RArr = nullptr;
						if (SO->TryGetArrayField(TEXT("requires"), RArr))
						{
							for (const auto& RV : *RArr) St.Requires.Add(RV->AsString());
						}
						Ev.Stages.Add(St);
					}
				}
				break;
			}
			Self->OnDataUpdated.Broadcast();
		}));
}

void UYFootballGameInstance::SearchServerCards(const FString& Query, const FString& Series, int32 Page)
{
	FString Url = FString::Printf(TEXT("/api/v1/cards?page=%d&limit=18&q=%s"), Page, *FGenericPlatformHttp::UrlEncode(Query));
	if (!Series.IsEmpty() && Series != TEXT("全部"))
	{
		Url += TEXT("&series=") + FGenericPlatformHttp::UrlEncode(Series);
	}
	TWeakObjectPtr<UYFootballGameInstance> WeakSelf(this);
	Backend.RequestJSON(TEXT("GET"), Url, nullptr, FYFHttpCallback::CreateLambda(
		[WeakSelf](bool bOk, int32 Code, TSharedPtr<FJsonObject> Obj)
		{
			if (!WeakSelf.IsValid()) return;
			UYFootballGameInstance* Self = WeakSelf.Get();
			if (!bOk || !Obj.IsValid())
			{
				Self->LastCardSearchError = { true, TEXT("无法加载在线球员图鉴"), FFootballBackendClient::TranslateErrorToFriendlyCN(Code, TEXT("")), TEXT(""), Code };
				Self->OnDataUpdated.Broadcast();
				return;
			}
			Self->LastCardSearchError = FBackendErrorInfo();
			Self->ServerCards.Reset();
			double Tot = 0;
			Obj->TryGetNumberField(TEXT("total"), Tot);
			Self->ServerCardsTotal = (int32)Tot;
			const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
			if (Obj->TryGetArrayField(TEXT("items"), Items))
			{
				for (const auto& V : *Items)
				{
					const auto O = V->AsObject();
					if (!O.IsValid()) continue;
					FServerCardItem C;
					O->TryGetStringField(TEXT("id"), C.Id);
					O->TryGetStringField(TEXT("name"), C.Name);
					O->TryGetStringField(TEXT("series"), C.Series);
					O->TryGetStringField(TEXT("club"), C.Club);
					O->TryGetStringField(TEXT("pos"), C.Pos);
					O->TryGetStringField(TEXT("source_kind"), C.SourceKind);
					O->TryGetStringField(TEXT("thumb_url"), C.ThumbUrl);
					double N = 0;
					if (O->TryGetNumberField(TEXT("ovr"), N)) C.OVR = (int32)N;
					if (O->TryGetNumberField(TEXT("stars"), N)) C.Stars = (int32)N;
					Self->ServerCards.Add(C);
				}
			}
			Self->OnDataUpdated.Broadcast();
		}));
}

void UYFootballGameInstance::PullGachaAsync(const FString& PoolId, int32 PullCount, EFootballZone TargetZone)
{
	if (!IsOnline())
	{
		TArray<FGachaPullResult> Empty;
		OnGachaCompleted.Broadcast(false, Empty, TEXT("离线无法招募"));
		return;
	}
	const TCHAR* ZName = (TargetZone == EFootballZone::ATT) ? TEXT("ATT") : (TargetZone == EFootballZone::MID ? TEXT("MID") : (TargetZone == EFootballZone::DEF ? TEXT("DEF") : TEXT("GK")));
	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("pool_id"), PoolId);
	Body->SetNumberField(TEXT("count"), PullCount);
	Body->SetStringField(TEXT("zone"), ZName);
	Body->SetStringField(TEXT("idempotency_key"), FGuid::NewGuid().ToString(EGuidFormats::Digits));

	// Push latest client club balance/owned snapshot? Only server-authoritative pull!
	TWeakObjectPtr<UYFootballGameInstance> WeakSelf(this);
	Backend.RequestJSON(TEXT("POST"), TEXT("/api/v1/gacha/pull"), Body, FYFHttpCallback::CreateLambda(
		[WeakSelf](bool bOk, int32 Code, TSharedPtr<FJsonObject> Obj)
		{
			if (!WeakSelf.IsValid()) return;
			UYFootballGameInstance* Self = WeakSelf.Get();
			TArray<FGachaPullResult> Out;
			if (!bOk || !Obj.IsValid())
			{
				FString ErrMsg;
				if (Obj.IsValid()) Obj->TryGetStringField(TEXT("error"), ErrMsg);
				if (Code == 0)
				{
					Self->bServerReachable = false;
					Self->ConnState = EAuthConnState::OfflineCached;
				}
				Self->OnGachaCompleted.Broadcast(false, Out, FFootballBackendClient::TranslateErrorToFriendlyCN(Code, ErrMsg));
				Self->OnDataUpdated.Broadcast();
				return;
			}
			double N = 0;
			if (Obj->TryGetNumberField(TEXT("balance_eur"), N)) Self->BalanceEur = (int64)N;
			if (Obj->TryGetNumberField(TEXT("zone_pity"), N)) Self->GachaZonePityCount = (int32)N;
			if (Obj->TryGetNumberField(TEXT("five_star_pity"), N)) Self->GachaFiveStarPityCount = (int32)N;
			if (Obj->TryGetNumberField(TEXT("revision"), N)) Self->ServerStateRevision = (int32)N;

			const TArray<TSharedPtr<FJsonValue>>* RArr = nullptr;
			if (Obj->TryGetArrayField(TEXT("results"), RArr))
			{
				for (const auto& RV : *RArr)
				{
					const auto RO = RV->AsObject();
					if (!RO.IsValid()) continue;
					FGachaPullResult Res;
					RO->TryGetBoolField(TEXT("is_duplicate"), Res.bIsDuplicate);
					RO->TryGetBoolField(TEXT("triggered_zone_pity"), Res.bTriggeredZonePity);
					RO->TryGetBoolField(TEXT("triggered_five_star_pity"), Res.bTriggeredFiveStarPity);
					double Ref = 0;
					if (RO->TryGetNumberField(TEXT("duplicate_refund_eur"), Ref)) Res.DuplicateRefundEur = (int64)Ref;
					const TSharedPtr<FJsonObject>* PO = nullptr;
					if (RO->TryGetObjectField(TEXT("player"), PO) && PO && PO->IsValid())
					{
						Self->ApplyServerPlayerCard(*PO, Res.Player);
						int32 ExistingIdx = INDEX_NONE;
						for (int32 k = 0; k < Self->OwnedPlayers.Num(); ++k)
						{
							const bool bMatch = !Res.Player.ServerCardId.IsEmpty()
								? Self->OwnedPlayers[k].ServerCardId == Res.Player.ServerCardId
								: Self->OwnedPlayers[k].Id == Res.Player.Id;
							if (bMatch) { ExistingIdx = k; break; }
						}
						if (ExistingIdx != INDEX_NONE)
						{
							Self->OwnedPlayers[ExistingIdx].OVR = FMath::Min(99, Self->OwnedPlayers[ExistingIdx].OVR + 1);
							Self->OwnedPlayers[ExistingIdx].Level = FMath::Min(30, Self->OwnedPlayers[ExistingIdx].Level + 1);
						}
						else
						{
							Self->OwnedPlayers.Add(Res.Player);
							Self->TotalPlayersAcquired++;
						}
					}
					Out.Add(Res);
				}
			}
			Self->SaveLocalClubCache();
			Self->OnGachaCompleted.Broadcast(true, Out, FString::Printf(TEXT("招募完成，共获得 %d 张球员卡"), Out.Num()));
			Self->OnDataUpdated.Broadcast();
		}));
}

// A compact last result survives a club reload. The complete sheet stays
// in MatchResults. No timeline, pose, or replay buffers are synced here.
static FMatchSettlementReport ReadLastResult(const TSharedPtr<FJsonObject>& State)
{
    FMatchSettlementReport Report;
    const TSharedPtr<FJsonObject>* Last=nullptr;
    if (!State->TryGetObjectField(TEXT("last_match"),Last)) return Report;
    (*Last)->TryGetStringField(TEXT("id"),Report.MatchId);
    (*Last)->TryGetStringField(TEXT("opponent"),Report.OpponentNameCN);
    (*Last)->TryGetNumberField(TEXT("opponent_id"),Report.OpponentClubId);
    (*Last)->TryGetBoolField(TEXT("event"),Report.bEventMatch);
    (*Last)->TryGetNumberField(TEXT("goals_for"),Report.HomeGoals);
    (*Last)->TryGetNumberField(TEXT("goals_against"),Report.AwayGoals);
    (*Last)->TryGetNumberField(TEXT("kicks_for"),Report.HomeShootout);
    (*Last)->TryGetNumberField(TEXT("kicks_against"),Report.AwayShootout);
    (*Last)->TryGetNumberField(TEXT("shots_for"),Report.HomeShots);
    (*Last)->TryGetNumberField(TEXT("shots_against"),Report.AwayShots);
    double Number;
    if ((*Last)->TryGetNumberField(TEXT("possession"),Number)) Report.HomePossessionPct=float(Number);
    if ((*Last)->TryGetNumberField(TEXT("revenue"),Number)) Report.MatchRevenueEur=int64(Number);
    (*Last)->TryGetBoolField(TEXT("quick"),Report.bWasQuickSim);
    return Report;
}

#if WITH_EDITOR
bool UYFootballGameInstance::ReviewResultTransfer()
{
    // Transient fixture only. Empty account prevents any club cache or HTTP write.
    auto* Trial=NewObject<UYFootballGameInstance>(GEngine);
    Trial->UserClubNumericId=100;
    Trial->OwnedPlayers.SetNum(2);
    Trial->OwnedPlayers[0].Id=Trial->OwnedPlayers[1].Id=7;
    auto& Game=Trial->LeagueFixtures.AddDefaulted_GetRef();
    Game.HomeClubId=101; Game.AwayClubId=100;
    Game.Round=Trial->CurrentRoundIndex+1;
    const int Day=Trial->CalendarDayOfSeason;
    const int Round=Trial->CurrentRoundIndex;
    const int64 Balance=Trial->BalanceEur;
    FMatchSettlementReport Report;
    Report.MatchId=TEXT("review");
    Report.HomeGoals=Report.AwayGoals=1;
    if (Report.Outcome()!=0) return false;
    Report.HomeShootout=3; Report.AwayShootout=4;
    if (Report.Outcome()!=-1) return false;
    Report.HomeShootout=4; Report.AwayShootout=3;
    if (Report.Outcome()!=1) return false;
    Report.OpponentClubId=101;
    Report.bEventMatch=true;
    TMap<int32,FYFLiveContribution> Rows;
    Rows.Add(0,FYFLiveContribution{3.f,80,1,0});
    Rows.Add(1,FYFLiveContribution{1.f,10,0,1});
    Trial->ApplyMatchSettlement(Report,{},&Rows);
    if (Game.bPlayed || Trial->TotalMatchesPlayed || Trial->BalanceEur!=Balance ||
        Trial->CurrentRoundIndex!=Round || Trial->CalendarDayOfSeason!=Day) return false;
    Report.bEventMatch=false;
    Report.OpponentClubId=102;
    Trial->ApplyMatchSettlement(Report,{},&Rows);
    Trial->ApplyMatchSettlement(Report,{},&Rows);
    if (Game.bPlayed || Trial->TotalMatchesWon!=1 || Trial->TotalMatchesPlayed!=1 ||
        Trial->CurrentRoundIndex!=Round || Trial->CalendarDayOfSeason!=Day) return false;
    const auto Snapshot=Trial->BuildClubStateJsonObj();
    const auto Restored=ReadLastResult(Snapshot);
    if (Restored.MatchId!=Report.MatchId || Restored.HomeGoals!=1 || Restored.AwayGoals!=1 ||
        Restored.HomeShootout!=4 || Restored.AwayShootout!=3 || Restored.Outcome()!=1) return false;
    const auto& Cards=Snapshot->GetArrayField(TEXT("owned_players"));
    if (Cards.Num()!=2) return false;
    FFootballPlayerCard A,B;
    Trial->ApplyServerPlayerCard(Cards[0]->AsObject(),A);
    Trial->ApplyServerPlayerCard(Cards[1]->AsObject(),B);
    if (A.SeasonApps!=1 || B.SeasonApps!=1 || A.SeasonGoals!=1 || B.SeasonGoals ||
        A.SeasonAssists || B.SeasonAssists!=1) return false;
    Report.MatchId=TEXT("away");
    Report.OpponentClubId=101;
    Report.HomeShootout=Report.AwayShootout=-1;
    Report.HomeGoals=2;
    Trial->ApplyMatchSettlement(Report,{},&Rows);
    return Game.bPlayed && Game.HomeGoals==1 && Game.AwayGoals==2 && Trial->CurrentRoundIndex==Round+1;
}
#endif

FString UYFootballGameInstance::PendingResultFolder() const
{
    const auto Scope = Backend.LoggedInUser.IsEmpty() ? FString(TEXT("local")) :
        FGuid::NewDeterministicGuid(Backend.LoggedInUser).ToString(EGuidFormats::Digits);
    const auto Server = FGuid::NewDeterministicGuid(Backend.BaseUrl).ToString(EGuidFormats::Digits);
    return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("MatchResults"), Scope, TEXT("Pending"), Server);
}

void UYFootballGameInstance::RetryEventResults()
{
    const FString Folder = PendingResultFolder();
    if (!InFlightReport.IsEmpty()) return;
    auto& Files = IFileManager::Get();
    TArray<FString> Pending;
    Files.FindFiles(Pending, *FPaths::Combine(Folder,TEXT("*.json")), true, false);
    if (Pending.IsEmpty())
    {
        TArray<FString> Rejected;
        Files.FindFiles(Rejected, *FPaths::Combine(Folder,TEXT("Rejected"),TEXT("*.json")), true, false);
        if (!Rejected.IsEmpty())
            EventSyncStatus=FString::Printf(TEXT("有 %d 场活动被服务器拒绝，已保留赛报"),Rejected.Num());
        return;
    }
    EventSyncStatus = TEXT("活动赛报已保存，联网后刷新重试");
    if (!IsOnline() || Backend.AuthToken.IsEmpty() || Backend.LoggedInUser.IsEmpty()) return;
    Pending.Sort([&](const FString& A, const FString& B) {
        return Files.GetTimeStamp(*FPaths::Combine(Folder,A)) < Files.GetTimeStamp(*FPaths::Combine(Folder,B));
    });
    for (const auto& Name : Pending)
    {
        const FString Path = FPaths::Combine(Folder, Name);
        FString Text, Id, EventId, StageId;
        TSharedPtr<FJsonObject> Record;
        int32 GF, GA;
        if (!FFileHelper::LoadFileToString(Text,*Path) ||
            !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Record) || !Record ||
            !Record->TryGetStringField(TEXT("id"),Id) || Id != FPaths::GetBaseFilename(Name) ||
            !Record->TryGetStringField(TEXT("eventId"),EventId) || EventId.IsEmpty() ||
            !Record->TryGetStringField(TEXT("stageId"),StageId) || StageId.IsEmpty() ||
            !Record->TryGetNumberField(TEXT("homeGoals"),GF) || !Record->TryGetNumberField(TEXT("awayGoals"),GA))
        {
            EventSyncStatus = TEXT("活动赛报损坏，已保留原件");
            continue;
        }
        auto Body = MakeShared<FJsonObject>();
        Body->SetStringField(TEXT("stage_id"),StageId);
        Body->SetNumberField(TEXT("goals_for"),GF);
        Body->SetNumberField(TEXT("goals_against"),GA);
        Body->SetBoolField(TEXT("completed"),true);
        Body->SetStringField(TEXT("idempotency_key"),Id);
        const TSharedPtr<FJsonObject>* Series = nullptr;
        if (Record->TryGetObjectField(TEXT("shootout"),Series))
        {
            int32 Home, Away;
            if (!(*Series)->TryGetNumberField(TEXT("home"),Home) || !(*Series)->TryGetNumberField(TEXT("away"),Away))
            {
                EventSyncStatus=TEXT("点球数据不完整，已保留原件");
                continue;
            }
            auto Kicks = MakeShared<FJsonObject>();
            Kicks->SetNumberField(TEXT("for"),Home);
            Kicks->SetNumberField(TEXT("against"),Away);
            Body->SetObjectField(TEXT("shootout"),Kicks);
        }
        EventSyncStatus = TEXT("正在提交活动赛报");
        InFlightReport = Path;
        TWeakObjectPtr<UYFootballGameInstance> WeakSelf(this);
        Backend.RequestJSON(TEXT("POST"), TEXT("/api/v1/events/") + FGenericPlatformHttp::UrlEncode(EventId) + TEXT("/settle"),
            Body, FYFHttpCallback::CreateLambda([WeakSelf, Folder, Path, Name, EventId, StageId](bool Ok, int32 Code, TSharedPtr<FJsonObject> Obj)
        {
            auto* Self = WeakSelf.Get();
            if (!Self || Self->InFlightReport != Path) return;
            Self->InFlightReport.Reset();
            if (Self->PendingResultFolder()!=Folder || !Self->IsOnline()) return;
            double Rev, Balance;
            bool Passed = false;
            FString Event, Stage;
            if (!Ok || !Obj || !Obj->TryGetStringField(TEXT("event_id"),Event) || Event!=EventId ||
                !Obj->TryGetStringField(TEXT("stage_id"),Stage) || Stage!=StageId ||
                !Obj->TryGetBoolField(TEXT("passed"),Passed) || !Obj->TryGetNumberField(TEXT("revision"),Rev))
            {
                Self->EventSyncStatus = FString::Printf(TEXT("活动结算未确认（%d），刷新重试"), Code);
                // A closed stage or a conflicting receipt cannot be solved by
                // resending. Preserve the record, let later matches through.
                if (Code==400 || Code==404 || Code==409)
                {
                    const auto Rejected=FPaths::Combine(Folder,TEXT("Rejected"));
                    auto& Store=IFileManager::Get();
                    if (Store.MakeDirectory(*Rejected,true) && Store.Move(*FPaths::Combine(Rejected,Name),*Path,false))
                        Self->RetryEventResults();
                }
                Self->OnDataUpdated.Broadcast();
                return;
            }
            if (Rev >= Self->ServerStateRevision)
            {
                Self->ServerStateRevision = int32(Rev);
                if (Obj->TryGetNumberField(TEXT("balance_eur"),Balance)) Self->BalanceEur = int64(Balance);
                const TSharedPtr<FJsonObject>* Progress = nullptr;
                if (Obj->TryGetObjectField(TEXT("event_progress"),Progress))
                {
                    auto Events = MakeShared<FJsonObject>();
                    Events->SetObjectField(EventId,*Progress);
                    auto Summary = MakeShared<FJsonObject>();
                    Summary->SetObjectField(TEXT("event_progress"),Events);
                    Self->ParseEventProgress(Summary);
                }
                Self->SaveLocalClubCache();
            }
            const auto Archive = FPaths::Combine(FPaths::GetPath(FPaths::GetPath(Folder)),Name);
            const bool Moved = IFileManager::Get().Move(*Archive,*Path,false);
            Self->EventSyncStatus = !Moved ? TEXT("已结算，赛报待归档") :
                Passed ? TEXT("活动关卡已通过") : TEXT("活动关卡未通过");
            if (Moved) Self->RetryEventResults();
            Self->OnDataUpdated.Broadcast();
        }));
        return;
    }
}

void UYFootballGameInstance::ApplyServerPlayerCard(const TSharedPtr<FJsonObject>& Obj, FFootballPlayerCard& C)
{
	double N = 0;
	if (Obj->TryGetNumberField(TEXT("id"), N)) C.Id = (int32)N;
	Obj->TryGetStringField(TEXT("server_card_id"), C.ServerCardId);
	Obj->TryGetStringField(TEXT("name_cn"), C.NameCN);
	Obj->TryGetStringField(TEXT("name_en"), C.NameEN);
	Obj->TryGetStringField(TEXT("club_cn"), C.ClubCN);
	Obj->TryGetStringField(TEXT("league_cn"), C.LeagueCN);
	Obj->TryGetStringField(TEXT("pos"), C.Pos);
	Obj->TryGetStringField(TEXT("series"), C.Series);
	if (C.Series.IsEmpty()) C.Series = TEXT("普通");
	FString Z;
	Obj->TryGetStringField(TEXT("zone"), Z);
	C.Zone = Z.Equals(TEXT("ATT"), ESearchCase::IgnoreCase) ? EFootballZone::ATT
		: (Z.Equals(TEXT("DEF"), ESearchCase::IgnoreCase) ? EFootballZone::DEF
		: (Z.Equals(TEXT("GK"), ESearchCase::IgnoreCase) ? EFootballZone::GK : EFootballZone::MID));
	if (Obj->TryGetNumberField(TEXT("age"), N)) C.Age = (int32)N;
	if (Obj->TryGetNumberField(TEXT("height_cm"), N)) C.HeightCm = (int32)N;
	if (Obj->TryGetNumberField(TEXT("weight_kg"), N)) C.WeightKg = (int32)N;
	FString Foot;
	Obj->TryGetStringField(TEXT("foot"), Foot);
	C.bLeftFoot = Foot.Equals(TEXT("L"), ESearchCase::IgnoreCase);
	if (Obj->TryGetNumberField(TEXT("ovr"), N)) C.OVR = (int32)N;
	if (Obj->TryGetNumberField(TEXT("star"), N)) C.Star = (int32)N;
	Obj->TryGetStringField(TEXT("card_file"), C.CardFile);
	Obj->TryGetStringField(TEXT("art_url"), C.ArtUrl);
	if (Obj->TryGetNumberField(TEXT("energy"), N)) C.Energy = (float)N;
	if (Obj->TryGetNumberField(TEXT("season_apps"), N)) C.SeasonApps = FMath::Max(0,int32(N));
	if (Obj->TryGetNumberField(TEXT("season_assists"), N)) C.SeasonAssists = FMath::Max(0,int32(N));
	if (Obj->TryGetNumberField(TEXT("season_goals"), N)) C.SeasonGoals = FMath::Max(0,int32(N));
	if (Obj->TryGetNumberField(TEXT("level"), N)) C.Level = (int32)N;
	if (Obj->TryGetNumberField(TEXT("fame"), N)) C.Fame = (int32)N;
	if (Obj->TryGetNumberField(TEXT("market_value_eur"), N)) C.MarketValueEur = (int64)N;
	Obj->TryGetBoolField(TEXT("locked"), C.bLocked);
	Obj->TryGetBoolField(TEXT("academy"), C.bIsAcademyGraduate);
	const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
	if (Obj->TryGetArrayField(TEXT("skills"), Arr)) { C.Skills.Reset(); for (const auto& V : *Arr) C.Skills.Add(V->AsString()); }
	if (Obj->TryGetArrayField(TEXT("ai_traits"), Arr)) { C.AITraits.Reset(); for (const auto& V : *Arr) C.AITraits.Add(V->AsString()); }
	const TSharedPtr<FJsonObject>* SObj = nullptr;
	if (Obj->TryGetObjectField(TEXT("stats"), SObj) && SObj && SObj->IsValid())
	{
		auto G = [&](const TCHAR* K, int32 Def) { double X = Def; (*SObj)->TryGetNumberField(K, X); return (int32)X; };
		C.Stats.Speed = G(TEXT("speed"), 70); C.Stats.Burst = G(TEXT("burst"), 70); C.Stats.Stamina = G(TEXT("stamina"), 75);
		C.Stats.Strength = G(TEXT("strength"), 70); C.Stats.Agility = G(TEXT("agility"), 70); C.Stats.Balance = G(TEXT("balance"), 70);
		C.Stats.Jumping = G(TEXT("jumping"), 70); C.Stats.FootPower = G(TEXT("foot_power"), 70); C.Stats.FirstTouch = G(TEXT("first_touch"), 70); C.Stats.BallControl = G(TEXT("ball_control"), 70);
		C.Stats.Dribbling = G(TEXT("dribbling"), 70); C.Stats.ShortPass = G(TEXT("short_pass"), 70); C.Stats.LongPass = G(TEXT("long_pass"), 68);
		C.Stats.ThroughPass = G(TEXT("through_pass"), 68); C.Stats.Crossing = G(TEXT("crossing"), 66); C.Stats.Finishing = G(TEXT("finishing"), 65);
		C.Stats.ShotPower = G(TEXT("shot_power"), 70); C.Stats.LongShot = G(TEXT("long_shot"), 65); C.Stats.Heading = G(TEXT("heading"), 65);
		C.Stats.Tackling = G(TEXT("tackling"), 60); C.Stats.Sliding = G(TEXT("sliding"), 58); C.Stats.Interception = G(TEXT("interception"), 62);
		C.Stats.Marking = G(TEXT("marking"), 60); C.Stats.DefAwareness = G(TEXT("def_awareness"), 62); C.Stats.DefEngagement = G(TEXT("def_engagement"), 62); C.Stats.Vision = G(TEXT("vision"), 70); C.Stats.Positioning = G(TEXT("positioning"), 70);
		C.Stats.GKAwareness = G(TEXT("gk_awareness"), 40); C.Stats.GKCatching = G(TEXT("gk_catching"), 40);
		C.Stats.GKReflexes = G(TEXT("gk_reflexes"), 40); C.Stats.GKReach = G(TEXT("gk_reach"), 40); C.Stats.GKSaving = G(TEXT("gk_saving"), 40);
	}
	if (Obj->TryGetNumberField(TEXT("max_level"), N)) C.MaxLevel = (int32)N;
	if (Obj->TryGetNumberField(TEXT("exp"), N)) C.Exp = (int32)N;
	if (Obj->TryGetNumberField(TEXT("skill_points"), N)) C.SkillPoints = (int32)N;
	if (Obj->TryGetNumberField(TEXT("daily_train_count"), N)) C.DailyTrainCount = (int32)N;
	Obj->TryGetStringField(TEXT("tactical_role"), C.TacticalRole);
	if (Obj->TryGetNumberField(TEXT("base_ovr"), N)) C.BaseOVR = (int32)N;
	const TArray<TSharedPtr<FJsonValue>>* BkArr = nullptr;
	if (Obj->TryGetArrayField(TEXT("alloc_buckets"), BkArr) && BkArr->Num() == YFTactics::NumProgressionBuckets)
	{
		C.AllocBuckets.Reset();
		for (const auto& V : *BkArr) C.AllocBuckets.Add(FMath::Max(0, (int32)V->AsNumber()));
	}
	const TSharedPtr<FJsonObject>* BObj = nullptr;
	if (Obj->TryGetObjectField(TEXT("base_stats"), BObj) && BObj && BObj->IsValid())
	{
		auto G = [&](const TCHAR* K, int32 Def) { double X = Def; (*BObj)->TryGetNumberField(K, X); return (int32)X; };
		C.BaseStats.Speed = G(TEXT("speed"), C.Stats.Speed); C.BaseStats.Burst = G(TEXT("burst"), C.Stats.Burst);
		C.BaseStats.Stamina = G(TEXT("stamina"), C.Stats.Stamina); C.BaseStats.Strength = G(TEXT("strength"), C.Stats.Strength);
		C.BaseStats.Agility = G(TEXT("agility"), C.Stats.Agility); C.BaseStats.Balance = G(TEXT("balance"), C.Stats.Balance);
		C.BaseStats.Jumping = G(TEXT("jumping"), C.Stats.Jumping); C.BaseStats.FootPower = G(TEXT("foot_power"), C.Stats.FootPower); C.BaseStats.FirstTouch = G(TEXT("first_touch"), C.Stats.FirstTouch);
		C.BaseStats.BallControl = G(TEXT("ball_control"), C.Stats.BallControl); C.BaseStats.Dribbling = G(TEXT("dribbling"), C.Stats.Dribbling);
		C.BaseStats.ShortPass = G(TEXT("short_pass"), C.Stats.ShortPass); C.BaseStats.LongPass = G(TEXT("long_pass"), C.Stats.LongPass);
		C.BaseStats.ThroughPass = G(TEXT("through_pass"), C.Stats.ThroughPass); C.BaseStats.Crossing = G(TEXT("crossing"), C.Stats.Crossing);
		C.BaseStats.Finishing = G(TEXT("finishing"), C.Stats.Finishing); C.BaseStats.ShotPower = G(TEXT("shot_power"), C.Stats.ShotPower);
		C.BaseStats.LongShot = G(TEXT("long_shot"), C.Stats.LongShot); C.BaseStats.Heading = G(TEXT("heading"), C.Stats.Heading);
		C.BaseStats.Tackling = G(TEXT("tackling"), C.Stats.Tackling); C.BaseStats.Sliding = G(TEXT("sliding"), C.Stats.Sliding);
		C.BaseStats.Interception = G(TEXT("interception"), C.Stats.Interception); C.BaseStats.Marking = G(TEXT("marking"), C.Stats.Marking);
		C.BaseStats.DefAwareness = G(TEXT("def_awareness"), C.Stats.DefAwareness); C.BaseStats.DefEngagement = G(TEXT("def_engagement"), C.Stats.DefEngagement);
		C.BaseStats.Vision = G(TEXT("vision"), C.Stats.Vision); C.BaseStats.Positioning = G(TEXT("positioning"), C.Stats.Positioning);
		C.BaseStats.GKAwareness = G(TEXT("gk_awareness"), C.Stats.GKAwareness); C.BaseStats.GKCatching = G(TEXT("gk_catching"), C.Stats.GKCatching);
		C.BaseStats.GKReflexes = G(TEXT("gk_reflexes"), C.Stats.GKReflexes); C.BaseStats.GKReach = G(TEXT("gk_reach"), C.Stats.GKReach);
		C.BaseStats.GKSaving = G(TEXT("gk_saving"), C.Stats.GKSaving);
		C.bHasBaseStats = true;
	}
	YFTactics::EnsureCardDefaults(C);
}

void UYFootballGameInstance::ParseEventProgress(const TSharedPtr<FJsonObject>& Obj)
{
	const TSharedPtr<FJsonObject>* All = nullptr;
	if (!Obj->TryGetObjectField(TEXT("event_progress"), All) || !All || !All->IsValid()) return;
	for (const auto& EvPair : (*All)->Values)
	{
		const auto EvObj = EvPair.Value->AsObject();
		if (!EvObj.IsValid()) continue;
		for (const auto& StPair : EvObj->Values)
		{
			const auto StObj = StPair.Value->AsObject();
			if (!StObj.IsValid()) continue;
			FServerStageProgress SP;
			StObj->TryGetBoolField(TEXT("cleared"), SP.bCleared);
			StObj->TryGetBoolField(TEXT("first_claimed"), SP.bFirstClaimed);
			double N = 0;
			if (StObj->TryGetNumberField(TEXT("repeat_claimed"), N)) SP.RepeatClaimed = (int32)N;
			if (StObj->TryGetNumberField(TEXT("attempts"), N)) SP.Attempts = (int32)N;
			EventStageProgress.Add(FString(EvPair.Key) + TEXT(":") + FString(StPair.Key), SP);
		}
	}
}

TSharedPtr<FJsonObject> UYFootballGameInstance::BuildClubStateJsonObj() const
{
	TSharedPtr<FJsonObject> O = MakeShared<FJsonObject>();
	O->SetBoolField(TEXT("initialized"), true);
	O->SetBoolField(TEXT("club_selected"), bClubSelected);
	O->SetBoolField(TEXT("club_locked"), bClubLocked);
	O->SetStringField(TEXT("user_club_id"), UserClubId);
	O->SetStringField(TEXT("user_league_id"), UserLeagueId);
	O->SetStringField(TEXT("user_league_cn"), UserLeagueCN);
	O->SetStringField(TEXT("user_comp_badge"), UserCompBadge);
	O->SetStringField(TEXT("user_club_name_cn"), UserClubNameCN);
	O->SetNumberField(TEXT("balance_eur"), (double)BalanceEur);
	O->SetStringField(TEXT("home_venue"), HomeVenue);
	O->SetNumberField(TEXT("stadium_level"), StadiumLevel);
	O->SetNumberField(TEXT("ticket_price_eur"), TicketPriceEur);
	O->SetNumberField(TEXT("season_year"), SeasonYear);
	O->SetNumberField(TEXT("calendar_day"), CalendarDayOfSeason);
	O->SetNumberField(TEXT("current_weather"), (int32)CurrentWeather);
	O->SetNumberField(TEXT("total_earned_eur"), (double)TotalEarnedEur);
	O->SetNumberField(TEXT("total_spent_eur"), (double)TotalSpentEur);
	O->SetNumberField(TEXT("total_players_acquired"), TotalPlayersAcquired);
	O->SetNumberField(TEXT("total_matches_played"), TotalMatchesPlayed);
    if (!LastMatchReport.MatchId.IsEmpty())
    {
        const auto& R=LastMatchReport;
        auto Last=MakeShared<FJsonObject>();
        Last->SetStringField(TEXT("id"),R.MatchId);
        Last->SetStringField(TEXT("opponent"),R.OpponentNameCN);
        Last->SetNumberField(TEXT("opponent_id"),R.OpponentClubId);
        Last->SetBoolField(TEXT("event"),R.bEventMatch);
        Last->SetNumberField(TEXT("goals_for"),R.HomeGoals);
        Last->SetNumberField(TEXT("goals_against"),R.AwayGoals);
        Last->SetNumberField(TEXT("kicks_for"),R.HomeShootout);
        Last->SetNumberField(TEXT("kicks_against"),R.AwayShootout);
        Last->SetNumberField(TEXT("shots_for"),R.HomeShots);
        Last->SetNumberField(TEXT("shots_against"),R.AwayShots);
        Last->SetNumberField(TEXT("possession"),R.HomePossessionPct);
        Last->SetNumberField(TEXT("revenue"),double(R.MatchRevenueEur));
        Last->SetBoolField(TEXT("quick"),R.bWasQuickSim);
        O->SetObjectField(TEXT("last_match"),Last);
    }
	O->SetNumberField(TEXT("total_matches_won"), TotalMatchesWon);
	O->SetNumberField(TEXT("total_matches_drawn"), TotalMatchesDrawn);
	O->SetNumberField(TEXT("total_matches_lost"), TotalMatchesLost);
	O->SetNumberField(TEXT("win_streak"), ClubSpiritState.WinStreak);
	O->SetNumberField(TEXT("loss_streak"), ClubSpiritState.LossStreak);
	TArray<TSharedPtr<FJsonValue>> SpArr;
	for (const auto& A : ClubSpiritState.ActiveSpirits)
	{
		TSharedPtr<FJsonObject> SO = MakeShared<FJsonObject>();
		SO->SetStringField(TEXT("id"), A.SpiritId);
		SO->SetBoolField(TEXT("permanent"), A.bPermanent);
		SO->SetNumberField(TEXT("remaining_matches"), A.RemainingMatches);
		SO->SetNumberField(TEXT("remaining_days"), A.RemainingDays);
		SO->SetNumberField(TEXT("progress"), A.ProgressCount);
		SpArr.Add(MakeShared<FJsonValueObject>(SO));
	}
	O->SetArrayField(TEXT("active_spirits"), SpArr);
	O->SetNumberField(TEXT("round_index"), CurrentRoundIndex);
	O->SetNumberField(TEXT("active_opponent_club_id"), ActiveOpponentClubId);
	O->SetNumberField(TEXT("active_formation"), (int32)ActiveFormation);
	O->SetNumberField(TEXT("coach_id"), ActiveCoachId);
	O->SetNumberField(TEXT("zone_pity"), GachaZonePityCount);
	O->SetNumberField(TEXT("five_star_pity"), GachaFiveStarPityCount);
	O->SetBoolField(TEXT("commercial_assistant_auto"), bCommercialAssistantAuto);

	TArray<TSharedPtr<FJsonValue>> OwnedArr;
	for (const auto& P : OwnedPlayers)
	{
		TSharedPtr<FJsonObject> PO = MakeShared<FJsonObject>();
		PO->SetNumberField(TEXT("id"), P.Id);
		PO->SetNumberField(TEXT("shirt_number"), ShirtNumber(OwnedArr.Num()));
		PO->SetNumberField(TEXT("season_apps"), P.SeasonApps);
		PO->SetNumberField(TEXT("season_assists"), P.SeasonAssists);
		PO->SetNumberField(TEXT("season_goals"), P.SeasonGoals);
		PO->SetStringField(TEXT("server_card_id"), P.ServerCardId);
		PO->SetStringField(TEXT("name_cn"), P.NameCN);
		PO->SetStringField(TEXT("name_en"), P.NameEN);
		PO->SetStringField(TEXT("club_cn"), P.ClubCN);
		PO->SetStringField(TEXT("league_cn"), P.LeagueCN);
		PO->SetStringField(TEXT("pos"), P.Pos);
		PO->SetStringField(TEXT("series"), P.Series);
		PO->SetStringField(TEXT("zone"), P.Zone == EFootballZone::ATT ? TEXT("ATT") : (P.Zone == EFootballZone::DEF ? TEXT("DEF") : (P.Zone == EFootballZone::GK ? TEXT("GK") : TEXT("MID"))));
		PO->SetNumberField(TEXT("age"), P.Age);
		PO->SetNumberField(TEXT("height_cm"), P.HeightCm);
		PO->SetNumberField(TEXT("weight_kg"), P.WeightKg);
		PO->SetStringField(TEXT("foot"), P.bLeftFoot ? TEXT("L") : TEXT("R"));
		PO->SetNumberField(TEXT("ovr"), P.OVR);
		PO->SetNumberField(TEXT("star"), P.Star);
		PO->SetStringField(TEXT("card_file"), P.CardFile);
		PO->SetStringField(TEXT("art_url"), P.ArtUrl);
		PO->SetNumberField(TEXT("energy"), P.Energy);
		PO->SetNumberField(TEXT("level"), P.Level);
		PO->SetNumberField(TEXT("fame"), P.Fame);
		PO->SetNumberField(TEXT("market_value_eur"), (double)P.MarketValueEur);
		PO->SetBoolField(TEXT("locked"), P.bLocked);
		PO->SetBoolField(TEXT("academy"), P.bIsAcademyGraduate);
		TArray<TSharedPtr<FJsonValue>> Sk; for (const auto& S : P.Skills) Sk.Add(MakeShared<FJsonValueString>(S));
		PO->SetArrayField(TEXT("skills"), Sk);
		auto PackStats = [](const FPlayerMatchStats& PS) {
			TSharedPtr<FJsonObject> St = MakeShared<FJsonObject>();
			St->SetNumberField(TEXT("speed"), PS.Speed); St->SetNumberField(TEXT("burst"), PS.Burst); St->SetNumberField(TEXT("stamina"), PS.Stamina);
			St->SetNumberField(TEXT("strength"), PS.Strength); St->SetNumberField(TEXT("agility"), PS.Agility); St->SetNumberField(TEXT("balance"), PS.Balance);
			St->SetNumberField(TEXT("jumping"), PS.Jumping); St->SetNumberField(TEXT("foot_power"), PS.FootPower); St->SetNumberField(TEXT("first_touch"), PS.FirstTouch); St->SetNumberField(TEXT("ball_control"), PS.BallControl);
			St->SetNumberField(TEXT("dribbling"), PS.Dribbling); St->SetNumberField(TEXT("short_pass"), PS.ShortPass); St->SetNumberField(TEXT("long_pass"), PS.LongPass);
			St->SetNumberField(TEXT("through_pass"), PS.ThroughPass); St->SetNumberField(TEXT("crossing"), PS.Crossing); St->SetNumberField(TEXT("finishing"), PS.Finishing);
			St->SetNumberField(TEXT("shot_power"), PS.ShotPower); St->SetNumberField(TEXT("long_shot"), PS.LongShot); St->SetNumberField(TEXT("heading"), PS.Heading);
			St->SetNumberField(TEXT("tackling"), PS.Tackling); St->SetNumberField(TEXT("sliding"), PS.Sliding); St->SetNumberField(TEXT("interception"), PS.Interception);
			St->SetNumberField(TEXT("marking"), PS.Marking); St->SetNumberField(TEXT("def_awareness"), PS.DefAwareness); St->SetNumberField(TEXT("def_engagement"), PS.DefEngagement); St->SetNumberField(TEXT("vision"), PS.Vision); St->SetNumberField(TEXT("positioning"), PS.Positioning);
			St->SetNumberField(TEXT("gk_awareness"), PS.GKAwareness); St->SetNumberField(TEXT("gk_catching"), PS.GKCatching);
			St->SetNumberField(TEXT("gk_reflexes"), PS.GKReflexes); St->SetNumberField(TEXT("gk_reach"), PS.GKReach); St->SetNumberField(TEXT("gk_saving"), PS.GKSaving);
			return St;
		};
		PO->SetObjectField(TEXT("stats"), PackStats(P.Stats));
		PO->SetNumberField(TEXT("max_level"), P.MaxLevel);
		PO->SetNumberField(TEXT("exp"), P.Exp);
		PO->SetNumberField(TEXT("skill_points"), P.SkillPoints);
		PO->SetNumberField(TEXT("daily_train_count"), P.DailyTrainCount);
		PO->SetStringField(TEXT("tactical_role"), P.TacticalRole);
		PO->SetNumberField(TEXT("base_ovr"), P.BaseOVR);
		TArray<TSharedPtr<FJsonValue>> Bk; for (int32 Bv : P.AllocBuckets) Bk.Add(MakeShared<FJsonValueNumber>(Bv));
		PO->SetArrayField(TEXT("alloc_buckets"), Bk);
		if (P.bHasBaseStats) PO->SetObjectField(TEXT("base_stats"), PackStats(P.BaseStats));
		OwnedArr.Add(MakeShared<FJsonValueObject>(PO));
	}
	O->SetArrayField(TEXT("owned_players"), OwnedArr);

	TArray<TSharedPtr<FJsonValue>> XIArr;
	for (int32 Idx : StartingXI) XIArr.Add(MakeShared<FJsonValueNumber>(Idx));
	O->SetArrayField(TEXT("starting_xi"), XIArr);
	O->SetNumberField(TEXT("chemistry"), ChemistryScore);

	TArray<TSharedPtr<FJsonValue>> BenchArr;
	for (int32 Idx : BenchIndices) BenchArr.Add(MakeShared<FJsonValueNumber>(Idx));
	O->SetArrayField(TEXT("bench_indices"), BenchArr);
    O->SetBoolField(TEXT("preserve_bench_vacancies"),bPreserveBenchVacancies);

	TArray<TSharedPtr<FJsonValue>> SlotArr;
	for (const auto& S : SquadSlots)
	{
		TSharedPtr<FJsonObject> SO = MakeShared<FJsonObject>();
		SO->SetNumberField(TEXT("nx"), S.NormX);
		SO->SetNumberField(TEXT("ny"), S.NormY);
		SO->SetStringField(TEXT("pos"), S.Pos);
		SO->SetStringField(TEXT("role"), S.Role);
		SlotArr.Add(MakeShared<FJsonValueObject>(SO));
	}
	O->SetArrayField(TEXT("squad_slots"), SlotArr);

	TArray<TSharedPtr<FJsonValue>> LedgerArr;
	for (const auto& L : LedgerHistory)
	{
		TSharedPtr<FJsonObject> LO = MakeShared<FJsonObject>();
		LO->SetStringField(TEXT("date_str"), L.DateStr);
		LO->SetStringField(TEXT("category"), L.Category);
		LO->SetNumberField(TEXT("delta_eur"), (double)L.DeltaEur);
		LO->SetNumberField(TEXT("balance_after"), (double)L.BalanceAfter);
		LedgerArr.Add(MakeShared<FJsonValueObject>(LO));
	}
	O->SetArrayField(TEXT("ledger_history"), LedgerArr);
	return O;
}

FString UYFootballGameInstance::SerializeClubStateJson() const
{
	FString OutStr;
	TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&OutStr);
	FJsonSerializer::Serialize(BuildClubStateJsonObj().ToSharedRef(), Writer);
	return OutStr;
}

void UYFootballGameInstance::ApplyClubStateJsonObj(const TSharedPtr<FJsonObject>& O)
{
	if (!O.IsValid()) return;
	LastMatchReport=ReadLastResult(O);
    const int32 PreviousYear = SeasonYear, PreviousDay = CalendarDayOfSeason;
	const ESeasonWeather PreviousWeather = CurrentWeather;
	O->TryGetStringField(TEXT("user_club_name_cn"), UserClubNameCN);
	O->TryGetBoolField(TEXT("club_selected"), bClubSelected);
	O->TryGetBoolField(TEXT("club_locked"), bClubLocked);
	FString VenueId;
	O->TryGetStringField(TEXT("home_venue"), VenueId);
	HomeVenue = YFVenues::Get(VenueId).Id;
	const FString PreviousClub = UserClubId;
	O->TryGetStringField(TEXT("user_club_id"), UserClubId);
	O->TryGetStringField(TEXT("user_league_id"), UserLeagueId);
	O->TryGetStringField(TEXT("user_league_cn"), UserLeagueCN);
	O->TryGetStringField(TEXT("user_comp_badge"), UserCompBadge);
	if (!UserClubId.IsEmpty()) UserClubNumericId = FCString::Atoi(*UserClubId);
	double N = 0;
	if (O->TryGetNumberField(TEXT("balance_eur"), N)) BalanceEur = (int64)N;
	if (O->TryGetNumberField(TEXT("stadium_level"), N)) StadiumLevel = FMath::Clamp((int32)N, 1, 10);
	if (O->TryGetNumberField(TEXT("ticket_price_eur"), N)) TicketPriceEur = FMath::Clamp((int32)N, 10, 90);
	if (O->TryGetNumberField(TEXT("season_year"), N)) SeasonYear = (int32)N;
	if (O->TryGetNumberField(TEXT("calendar_day"), N)) CalendarDayOfSeason = FMath::Clamp((int32)N, 1, 365);
	if (O->TryGetNumberField(TEXT("current_weather"), N)) CurrentWeather = (ESeasonWeather)FMath::Clamp((int32)N, 0, 3);
	else SyncWeatherForToday(false);
	if (O->TryGetNumberField(TEXT("total_earned_eur"), N)) TotalEarnedEur = (int64)N;
	else TotalEarnedEur = FMath::Max<int64>(0, BalanceEur);
	if (O->TryGetNumberField(TEXT("total_spent_eur"), N)) TotalSpentEur = (int64)N;
	else TotalSpentEur = 0;
	if (O->TryGetNumberField(TEXT("total_players_acquired"), N)) TotalPlayersAcquired = FMath::Max(0, (int32)N);
	if (O->TryGetNumberField(TEXT("total_matches_played"), N)) TotalMatchesPlayed = FMath::Max(0, (int32)N);
	if (O->TryGetNumberField(TEXT("total_matches_won"), N)) TotalMatchesWon = FMath::Max(0, (int32)N);
	if (O->TryGetNumberField(TEXT("total_matches_drawn"), N)) TotalMatchesDrawn = FMath::Max(0, (int32)N);
	if (O->TryGetNumberField(TEXT("total_matches_lost"), N)) TotalMatchesLost = FMath::Max(0, (int32)N);
	if (O->TryGetNumberField(TEXT("win_streak"), N)) ClubSpiritState.WinStreak = FMath::Max(0, (int32)N);
	if (O->TryGetNumberField(TEXT("loss_streak"), N)) ClubSpiritState.LossStreak = FMath::Max(0, (int32)N);
	const TArray<TSharedPtr<FJsonValue>>* SpArr = nullptr;
	if (O->TryGetArrayField(TEXT("active_spirits"), SpArr))
	{
		ClubSpiritState.ActiveSpirits.Reset();
		for (const auto& V : *SpArr)
		{
			const auto SO = V->AsObject();
			if (!SO.IsValid()) continue;
			FActiveTeamSpirit A;
			SO->TryGetStringField(TEXT("id"), A.SpiritId);
			SO->TryGetBoolField(TEXT("permanent"), A.bPermanent);
			if (SO->TryGetNumberField(TEXT("remaining_matches"), N)) A.RemainingMatches = (int32)N;
			if (SO->TryGetNumberField(TEXT("remaining_days"), N)) A.RemainingDays = (int32)N;
			if (SO->TryGetNumberField(TEXT("progress"), N)) A.ProgressCount = (int32)N;
			if (!A.SpiritId.IsEmpty()) ClubSpiritState.ActiveSpirits.Add(A);
		}
	}
	if (O->TryGetNumberField(TEXT("round_index"), N)) CurrentRoundIndex = FMath::Max(0, (int32)N);
	if (bClubSelected && !UserClubId.IsEmpty() && (PreviousClub != UserClubId || LeagueFixtures.IsEmpty() ||
		!LeagueClubs.ContainsByPredicate([this](const auto& Club){ return Club.TeamIdStr == UserClubId; })))
		RestoreVenueSchedule();
	if (O->TryGetNumberField(TEXT("active_opponent_club_id"), N)) ActiveOpponentClubId = (int32)N;
	if (O->TryGetNumberField(TEXT("active_formation"), N)) ActiveFormation = (EFormationPreset)FMath::Clamp((int32)N, 0, 8);
	if (O->TryGetNumberField(TEXT("coach_id"), N)) ActiveCoachId = FMath::Clamp((int32)N, 0, YFTactics::GetPresetCoaches().Num() - 1);
	if (O->TryGetNumberField(TEXT("zone_pity"), N)) GachaZonePityCount = (int32)N;
	if (O->TryGetNumberField(TEXT("five_star_pity"), N)) GachaFiveStarPityCount = (int32)N;
	O->TryGetBoolField(TEXT("commercial_assistant_auto"), bCommercialAssistantAuto);

	const TArray<TSharedPtr<FJsonValue>>* OArr = nullptr;
	if (O->TryGetArrayField(TEXT("owned_players"), OArr) && OArr->Num() >= 11)
	{
		OwnedPlayers.Reset();
		ShirtNumbers.Reset();
		for (const auto& V : *OArr)
		{
			const auto PO = V->AsObject();
			if (!PO.IsValid()) continue;
			FFootballPlayerCard C;
			ApplyServerPlayerCard(PO, C);
			double Shirt = 0;
			const bool ValidShirt = PO->TryGetNumberField(TEXT("shirt_number"), Shirt) &&
				Shirt >= 1 && Shirt <= 99 && Shirt == int32(Shirt);
			ShirtNumbers.Add(ValidShirt ? int32(Shirt) : 0);
			OwnedPlayers.Add(C);
		}
	}
	const TArray<TSharedPtr<FJsonValue>>* XIArr = nullptr;
	if (O->TryGetArrayField(TEXT("starting_xi"), XIArr) && XIArr->Num() == 11)
	{
		StartingXI.Reset();
		for (const auto& V : *XIArr) StartingXI.Add(FMath::Clamp((int32)V->AsNumber(), 0, FMath::Max(0, OwnedPlayers.Num() - 1)));
	}
	else if (StartingXI.Num() != 11) AutoPickBestLineup();

	bPreserveBenchVacancies=false;
    O->TryGetBoolField(TEXT("preserve_bench_vacancies"),bPreserveBenchVacancies);
    const TArray<TSharedPtr<FJsonValue>>* BenchArr = nullptr;
	if (O->TryGetArrayField(TEXT("bench_indices"), BenchArr))
	{
		BenchIndices.Reset();
		for (const auto& V : *BenchArr) BenchIndices.Add((int32)V->AsNumber());
	}
	const TArray<TSharedPtr<FJsonValue>>* SlotArr = nullptr;
	if (O->TryGetArrayField(TEXT("squad_slots"), SlotArr) && SlotArr->Num() == 11)
	{
		SquadSlots.Reset();
		for (const auto& V : *SlotArr)
		{
			const auto SO = V->AsObject();
			if (!SO.IsValid()) continue;
			FSquadSlotConfig SC;
			SC.NormX = (float)SO->GetNumberField(TEXT("nx"));
			SC.NormY = (float)SO->GetNumberField(TEXT("ny"));
			SC.Pos = SO->GetStringField(TEXT("pos"));
			SC.Role = SO->GetStringField(TEXT("role"));
			SquadSlots.Add(SC);
		}
	}
	else
	{
		SquadSlots = YFTactics::GetFormationPresetSlots(ActiveFormation);
	}
	EnsureSquadIntegrity();
	BeforeEdit.Reset();
	double SavedScore = 20;
	O->TryGetNumberField(TEXT("chemistry"), SavedScore);
	ChemistryScore = FMath::Clamp((float)SavedScore, 5.f, 100.f);
	if (!O->HasField(TEXT("total_players_acquired"))) TotalPlayersAcquired = OwnedPlayers.Num();
	else if (TotalPlayersAcquired < OwnedPlayers.Num()) TotalPlayersAcquired = OwnedPlayers.Num();

	const TArray<TSharedPtr<FJsonValue>>* LArr = nullptr;
	if (O->TryGetArrayField(TEXT("ledger_history"), LArr))
	{
		LedgerHistory.Reset();
		for (const auto& V : *LArr)
		{
			const auto LO = V->AsObject();
			if (!LO.IsValid()) continue;
			FLedgerEntry E;
			LO->TryGetStringField(TEXT("date_str"), E.DateStr);
			LO->TryGetStringField(TEXT("category"), E.Category);
			if (LO->TryGetNumberField(TEXT("delta_eur"), N)) E.DeltaEur = (int64)N;
			if (LO->TryGetNumberField(TEXT("balance_after"), N)) E.BalanceAfter = (int64)N;
			LedgerHistory.Add(E);
		}
	}
	if (PreviousYear != SeasonYear || PreviousDay != CalendarDayOfSeason || PreviousWeather != CurrentWeather)
		OnWeatherChanged.Broadcast(GetCurrentSeason(), CurrentWeather, GetDateInfo(0));
}

void UYFootballGameInstance::SaveLocalClubCache()
{
	if (Backend.LoggedInUser.IsEmpty()) return;
	Backend.SaveClubSnapshot(Backend.LoggedInUser, SerializeClubStateJson());
}

bool UYFootballGameInstance::LoadLocalClubCache(const FString& Username)
{
	FString JsonStr;
	if (!Backend.LoadClubSnapshot(Username, JsonStr)) return false;
	TSharedPtr<FJsonObject> Obj;
	TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonStr);
	if (!FJsonSerializer::Deserialize(Reader, Obj) || !Obj.IsValid()) return false;
	ApplyClubStateJsonObj(Obj);
	return true;
}

// ---- Extended Club Helpers ----
int32 UYFootballGameInstance::GetUserLeagueRank() const
{
	TArray<FFootballClubInfo> Sorted = LeagueClubs;
	Sorted.Sort([](const FFootballClubInfo& A, const FFootballClubInfo& B)
	{
		if (A.Points != B.Points) return A.Points > B.Points;
		return (A.GoalsFor - A.GoalsAgainst) > (B.GoalsFor - B.GoalsAgainst);
	});
	for (int32 i = 0; i < Sorted.Num(); ++i) if (Sorted[i].Id == 1) return i + 1;
	return 1;
}

int32 UYFootballGameInstance::GetPendingAlertsCount() const
{
	int32 Cnt = 0;
	for (const auto& B : Academies) if (B.bOwned && B.bHasGraduateReady) Cnt++;
	for (int32 Idx : StartingXI) if (OwnedPlayers.IsValidIndex(Idx) && OwnedPlayers[Idx].Energy < 60.f) Cnt++;
	if (CalendarDayOfSeason >= 274 && CalendarDayOfSeason <= 303) Cnt++;
	return Cnt;
}

bool UYFootballGameInstance::TogglePlayerLock(int32 OwnedPlayerIdx)
{
	if (!OwnedPlayers.IsValidIndex(OwnedPlayerIdx)) return false;
	OwnedPlayers[OwnedPlayerIdx].bLocked = !OwnedPlayers[OwnedPlayerIdx].bLocked;
	SaveLocalClubCache();
	PushPlayerStateToServer();
	return true;
}

bool UYFootballGameInstance::ReleasePlayer(int32 OwnedPlayerIdx, FString& OutMsg)
{
	if (!OwnedPlayers.IsValidIndex(OwnedPlayerIdx)) { OutMsg = TEXT("无效球员"); return false; }
	if (OwnedPlayers[OwnedPlayerIdx].bLocked) { OutMsg = TEXT("球员已锁定，请先解锁再解约"); return false; }
	if (OwnedPlayers.Num() <= 11) { OutMsg = TEXT("至少保留 11 名球员以满足首发要求"); return false; }
	if (StartingXI.Contains(OwnedPlayerIdx)) { OutMsg = TEXT("请先将球员移出首发阵容再解约"); return false; }

	const FFootballPlayerCard P = OwnedPlayers[OwnedPlayerIdx];
	const int64 Refund = FMath::Max<int64>(800, P.MarketValueEur * 8 / 100);
	OwnedPlayers.RemoveAt(OwnedPlayerIdx);
	if (ShirtNumbers.IsValidIndex(OwnedPlayerIdx)) ShirtNumbers.RemoveAt(OwnedPlayerIdx);
	for (auto& P0 : BeforeEdit)
	{
		if (P0.OwnedIndex == OwnedPlayerIdx) P0.OwnedIndex = INDEX_NONE;
		else if (P0.OwnedIndex > OwnedPlayerIdx) --P0.OwnedIndex;
	}
	for (int32& XI : StartingXI) if (XI > OwnedPlayerIdx) XI--;
	for (int32 i = BenchIndices.Num() - 1; i >= 0; --i)
	{
		if (BenchIndices[i] == OwnedPlayerIdx) BenchIndices.RemoveAt(i);
		else if (BenchIndices[i] > OwnedPlayerIdx) BenchIndices[i]--;
	}
	EnsureSquadIntegrity();
	// Note: legacy saves without total_players_acquired are normalized after owned_players loads
	if (TotalPlayersAcquired < OwnedPlayers.Num()) TotalPlayersAcquired = OwnedPlayers.Num();
	PostLedger(FString::Printf(TEXT("解约补偿 (%s)"), *P.NameCN), Refund);
	OutMsg = FString::Printf(TEXT("已解约 %s，回收 €%lld"), *P.NameCN, Refund);
	SaveLocalClubCache();
	PushPlayerStateToServer();
	return true;
}

int64 UYFootballGameInstance::GetAcademySellRefund(int32 SlotIdx) const
{
	if (!Academies.IsValidIndex(SlotIdx) || !Academies[SlotIdx].bOwned || SlotIdx == 0) return 0;
	const int64 Invested = GetAcademyBuyCost(SlotIdx) + (int64)(Academies[SlotIdx].Level - 1) * 120000;
	return Invested * 28 / 100; // 10%-40% band per Doc 02
}

int32 UYFootballGameInstance::GetAcademyImbalanceDelta(int32 SlotIdx) const
{
	if (!Academies.IsValidIndex(SlotIdx)) return 0;
	const auto& B = Academies[SlotIdx];
	const int32 MinP = FMath::Min(FMath::Min(B.PointsA_Training, B.PointsB_Medical), FMath::Min(B.PointsC_Scouting, B.PointsD_Living));
	const int32 MaxP = FMath::Max(FMath::Max(B.PointsA_Training, B.PointsB_Medical), FMath::Max(B.PointsC_Scouting, B.PointsD_Living));
	return (MaxP - MinP) / 10;
}

bool UYFootballGameInstance::SellAcademyBase(int32 SlotIdx, FString& OutMsg)
{
	if (!Academies.IsValidIndex(SlotIdx) || !Academies[SlotIdx].bOwned) { OutMsg = TEXT("基地未持有"); return false; }
	if (SlotIdx == 0) { OutMsg = TEXT("一号主场青训基地不可出售"); return false; }
	const int64 Refund = GetAcademySellRefund(SlotIdx);
	Academies[SlotIdx].bOwned = false;
	Academies[SlotIdx].Level = 1;
	Academies[SlotIdx].bHasGraduateReady = false;
	Academies[SlotIdx].ScoutDaysLeft = 0;
	PostLedger(FString::Printf(TEXT("出售青训基地：%s"), *Academies[SlotIdx].BaseName), Refund);
	OutMsg = FString::Printf(TEXT("已出售基地，回收 €%lld"), Refund);
	SaveLocalClubCache();
	return true;
}

void UYFootballGameInstance::InitFinanceExtensions()
{
	Loans.Reset();
	Loans.Add({ 1, TEXT("发展周转贷"), 120000, 0, 3, false });
	Loans.Add({ 2, TEXT("球场扩建贷"), 360000, 0, 5, false });
	Loans.Add({ 3, TEXT("豪门战略贷"), 800000, 0, 7, false });

	Sponsors.Reset();
	Sponsors.Add({ 0, TEXT("星际云科技"), TEXT("胸前主赞"), 22000, 10, true });
	Sponsors.Add({ 1, TEXT("极速能量饮"), TEXT("衣袖赞助"), 11000, 0, false });
	Sponsors.Add({ 2, TEXT("欧陆航空"), TEXT("训练场冠名"), 16000, 0, false });
	Sponsors.Add({ 3, TEXT("绿茵保险"), TEXT("社区伙伴"), 8000, 0, false });
}

int64 UYFootballGameInstance::EstimateMatchTicketRevenue() const
{
	const float PriceRatio = FMath::Clamp(1.18f - (TicketPriceEur - 18) * 0.016f, 0.35f, 1.0f);
	const int32 Attendance = FMath::RoundToInt(GetStadiumCapacity() * PriceRatio * 0.88f);
	return (int64)Attendance * (int64)(TicketPriceEur / 8 + 1);
}

int64 UYFootballGameInstance::EstimateFFPTaxEur() const
{
	const int32 Rank = GetUserLeagueRank();
	const float Rate = (Rank <= 2) ? 0.14f : (Rank <= 4 ? 0.10f : (Rank <= 7 ? 0.07f : 0.04f));
	return FMath::Max<int64>(15000, (int64)(BalanceEur * Rate));
}

int64 UYFootballGameInstance::GetTotalDebtEur() const
{
	int64 Sum = 0;
	for (const auto& L : Loans) if (L.bActive) Sum += L.RemainingEur;
	return Sum;
}

int64 UYFootballGameInstance::GetMonthlySponsorIncome() const
{
	int64 Sum = 0;
	for (const auto& S : Sponsors) if (S.bSigned) Sum += S.MonthlyIncomeEur;
	return Sum;
}

bool UYFootballGameInstance::TakeLoan(int32 TierIdx, FString& OutMsg)
{
	if (!Loans.IsValidIndex(TierIdx)) return false;
	if (Loans[TierIdx].bActive) { OutMsg = TEXT("该档位贷款尚未结清"); return false; }
	Loans[TierIdx].bActive = true;
	Loans[TierIdx].RemainingEur = Loans[TierIdx].PrincipalEur;
	PostLedger(FString::Printf(TEXT("银行放款：%s"), *Loans[TierIdx].Name), Loans[TierIdx].PrincipalEur);
	OutMsg = FString::Printf(TEXT("已获批 €%lld"), Loans[TierIdx].PrincipalEur);
	SaveLocalClubCache();
	PushPlayerStateToServer();
	return true;
}

bool UYFootballGameInstance::RepayLoan(int32 TierIdx, FString& OutMsg)
{
	if (!Loans.IsValidIndex(TierIdx) || !Loans[TierIdx].bActive) return false;
	const int64 Pay = Loans[TierIdx].RemainingEur;
	if (BalanceEur < Pay) { OutMsg = FString::Printf(TEXT("结清需 €%lld，余额不足"), Pay); return false; }
	Loans[TierIdx].bActive = false;
	Loans[TierIdx].RemainingEur = 0;
	PostLedger(FString::Printf(TEXT("提前结清：%s"), *Loans[TierIdx].Name), -Pay);
	OutMsg = TEXT("贷款已全部结清");
	SaveLocalClubCache();
	PushPlayerStateToServer();
	return true;
}

bool UYFootballGameInstance::SignSponsor(int32 SlotIdx, FString& OutMsg)
{
	if (!Sponsors.IsValidIndex(SlotIdx)) return false;
	if (Sponsors[SlotIdx].bSigned) { OutMsg = TEXT("已签约生效中"); return false; }
	Sponsors[SlotIdx].bSigned = true;
	Sponsors[SlotIdx].MonthsLeft = 10;
	PostLedger(FString::Printf(TEXT("赞助签约金：%s"), *Sponsors[SlotIdx].BrandName), Sponsors[SlotIdx].MonthlyIncomeEur);
	OutMsg = FString::Printf(TEXT("已签约 %s（月结 €%lld）"), *Sponsors[SlotIdx].BrandName, Sponsors[SlotIdx].MonthlyIncomeEur);
	SaveLocalClubCache();
	return true;
}

void UYFootballGameInstance::TickMonthlyFinance()
{
	int64 SponsorIn = 0;
	for (auto& S : Sponsors)
	{
		if (!S.bSigned) continue;
		SponsorIn += S.MonthlyIncomeEur;
		if (--S.MonthsLeft <= 0 && !bCommercialAssistantAuto) S.bSigned = false;
		else if (S.MonthsLeft <= 0) S.MonthsLeft = 10;
	}
	if (SponsorIn > 0) PostLedger(TEXT("月度商业赞助分期"), SponsorIn);
	for (auto& L : Loans)
	{
		if (!L.bActive) continue;
		const int64 Pay = FMath::Min(L.RemainingEur, L.PrincipalEur / 12 + L.PrincipalEur * L.MonthlyRatePct / 100);
		L.RemainingEur = FMath::Max<int64>(0, L.RemainingEur - L.PrincipalEur / 12);
		if (L.RemainingEur == 0) L.bActive = false;
		PostLedger(FString::Printf(TEXT("月度还贷：%s"), *L.Name), -Pay);
	}
}

void UYFootballGameInstance::GenerateSeasonFixtures()
{
	LeagueFixtures.Reset();
	const int32 N = LeagueClubs.Num();
	if (N < 2) return;
	for (int32 r = 0; r < N - 1; ++r)
	{
		for (int32 i = 0; i < N / 2; ++i)
		{
			const int32 AIdx = (i == 0) ? 0 : (1 + (r + i - 1) % (N - 1));
			const int32 BIdx = 1 + (r + (N - 1 - i) - 1) % (N - 1);
			FLeagueFixture F;
			F.Round = r + 1;
			F.DayOfSeason = 4 + r * 7;
			F.HomeClubId = (r % 2 == 0) ? LeagueClubs[AIdx].Id : LeagueClubs[BIdx].Id;
			F.AwayClubId = (r % 2 == 0) ? LeagueClubs[BIdx].Id : LeagueClubs[AIdx].Id;
			LeagueFixtures.Add(F);
		}
	}
}

void UYFootballGameInstance::SimulateOtherFixturesForRound(int32 RoundIdx)
{
	for (FLeagueFixture& F : LeagueFixtures)
	{
		if (F.bPlayed || F.Round != RoundIdx + 1 || F.HomeClubId == UserClubNumericId || F.AwayClubId == UserClubNumericId) continue;
		const int32 HG = FMath::RandRange(0, 3);
		const int32 AG = FMath::RandRange(0, 3);
		F.bPlayed = true;
		F.HomeGoals = HG;
		F.AwayGoals = AG;
		for (auto& C : LeagueClubs)
		{
			if (C.Id == F.HomeClubId) { C.Played++; C.GoalsFor += HG; C.GoalsAgainst += AG; C.Points += (HG > AG ? 3 : (HG == AG ? 1 : 0)); if (HG > AG) C.Won++; else if (HG == AG) C.Drawn++; else C.Lost++; }
			else if (C.Id == F.AwayClubId) { C.Played++; C.GoalsFor += AG; C.GoalsAgainst += HG; C.Points += (AG > HG ? 3 : (AG == HG ? 1 : 0)); if (AG > HG) C.Won++; else if (AG == HG) C.Drawn++; else C.Lost++; }
		}
	}
}

// ---- Banner & Remote Media Texture Loaders ----
UTexture2D* UYFootballGameInstance::DecodeBytesToTexture(const TArray<uint8>& RawData, bool bIsJpeg)
{
	if (RawData.Num() < 16) return nullptr;
	IImageWrapperModule& ImageWrapperModule = FModuleManager::LoadModuleChecked<IImageWrapperModule>(FName("ImageWrapper"));
	// Auto-detect magic bytes for webp/png/jpeg fallback
	EImageFormat Format = bIsJpeg ? EImageFormat::JPEG : EImageFormat::PNG;
	if (RawData[0] == 0xFF && RawData[1] == 0xD8) Format = EImageFormat::JPEG;
	else if (RawData[0] == 0x89 && RawData[1] == 0x50) Format = EImageFormat::PNG;
	else if (RawData[0] == 'R' && RawData[1] == 'I' && RawData[2] == 'F' && RawData[3] == 'F') return nullptr; // WebP fallback handled cleanly if not supported

	TSharedPtr<IImageWrapper> Wrapper = ImageWrapperModule.CreateImageWrapper(Format);
	if (!Wrapper.IsValid() || !Wrapper->SetCompressed(RawData.GetData(), RawData.Num())) return nullptr;
	TArray<uint8> BGRA;
	if (!Wrapper->GetRaw(ERGBFormat::BGRA, 8, BGRA)) return nullptr;
	UTexture2D* Tex = UTexture2D::CreateTransient(Wrapper->GetWidth(), Wrapper->GetHeight(), PF_B8G8R8A8);
	if (!Tex || !Tex->GetPlatformData() || Tex->GetPlatformData()->Mips.Num() == 0) return nullptr;
	void* MipData = Tex->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE);
	FMemory::Memcpy(MipData, BGRA.GetData(), BGRA.Num());
	Tex->GetPlatformData()->Mips[0].BulkData.Unlock();
	Tex->UpdateResource();
	return Tex;
}

UTexture2D* UYFootballGameInstance::GetOrLoadBannerTexture(const FString& BannerFile)
{
	if (BannerFile.IsEmpty()) return nullptr;
	if (TObjectPtr<UTexture2D>* Found = BannerTextureCache.Find(BannerFile)) return Found->Get();
	const FString FullPath = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("UI/Banners"), BannerFile);
	TArray<uint8> RawData;
	if (!FFileHelper::LoadFileToArray(RawData, *FullPath)) return nullptr;
	UTexture2D* Tex = DecodeBytesToTexture(RawData, BannerFile.EndsWith(TEXT(".jpg"), ESearchCase::IgnoreCase));
	if (Tex) BannerTextureCache.Add(BannerFile, Tex);
	return Tex;
}

UTexture2D* UYFootballGameInstance::GetOrLoadSquadTexture(const FString& SquadFile)
{
	if (SquadFile.IsEmpty()) return nullptr;
	if (TObjectPtr<UTexture2D>* Found = SquadTextureCache.Find(SquadFile)) return Found->Get();
	const FString FullPath = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("UI/Squad"), SquadFile);
	TArray<uint8> RawData;
	if (!FFileHelper::LoadFileToArray(RawData, *FullPath)) return nullptr;
	UTexture2D* Tex = DecodeBytesToTexture(RawData, SquadFile.EndsWith(TEXT(".jpg"), ESearchCase::IgnoreCase));
	if (Tex) SquadTextureCache.Add(SquadFile, Tex);
	return Tex;
}

UTexture2D* UYFootballGameInstance::GetOrLoadHubTexture(const FString& HubFile)
{
	if (HubFile.IsEmpty()) return nullptr;
	if (TObjectPtr<UTexture2D>* Found = HubTextureCache.Find(HubFile)) return Found->Get();
	const FString FullPath = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("UI/Hub"), HubFile);
	TArray<uint8> RawData;
	if (!FFileHelper::LoadFileToArray(RawData, *FullPath)) return nullptr;
	UTexture2D* Tex = DecodeBytesToTexture(RawData, HubFile.EndsWith(TEXT(".jpg"), ESearchCase::IgnoreCase));
	if (Tex) HubTextureCache.Add(HubFile, Tex);
	return Tex;
}

UTexture2D* UYFootballGameInstance::GetOrLoadRemoteTexture(const FString& UrlOrPath)
{
	if (UrlOrPath.IsEmpty()) return nullptr;
	if (TObjectPtr<UTexture2D>* Found = RemoteTextureCache.Find(UrlOrPath)) return Found->Get();
	if (RemotePendingUrls.Contains(UrlOrPath)) return nullptr;
	RemotePendingUrls.Add(UrlOrPath);
	TWeakObjectPtr<UYFootballGameInstance> WeakSelf(this);
	Backend.RequestBytes(UrlOrPath, FYFBytesCallback::CreateLambda(
		[WeakSelf, UrlOrPath](bool bOk, const TArray<uint8>& Bytes)
		{
			if (!WeakSelf.IsValid()) return;
			UYFootballGameInstance* Self = WeakSelf.Get();
			Self->RemotePendingUrls.Remove(UrlOrPath);
			if (!bOk) return;
			if (UTexture2D* Tex = Self->DecodeBytesToTexture(Bytes, true))
			{
				Self->RemoteTextureCache.Add(UrlOrPath, Tex);
				Self->OnDataUpdated.Broadcast();
			}
		}));
	return nullptr;
}
