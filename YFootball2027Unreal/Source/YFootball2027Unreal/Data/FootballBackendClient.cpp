#include "Data/FootballBackendClient.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/PlatformFileManager.h"

FString FFootballBackendClient::TranslateErrorToFriendlyCN(int32 StatusCode, const FString& ServerErrMsg)
{
	if (!ServerErrMsg.IsEmpty() && StatusCode >= 400 && StatusCode < 500)
	{
		return ServerErrMsg;
	}
	if (StatusCode == 0)
	{
		return TEXT("无法连接服务器");
	}
	if (StatusCode == 401)
	{
		return TEXT("登录状态已过期或账号密码不正确，请重新登录。");
	}
	if (StatusCode == 404)
	{
		return TEXT("所请求的在线内容不存在或已下线。");
	}
	if (StatusCode == 409)
	{
		return ServerErrMsg.IsEmpty() ? TEXT("数据刚刚发生了变化，请刷新后再试。") : ServerErrMsg;
	}
	if (StatusCode >= 500)
	{
		return TEXT("服务器正在处理异常，请稍后重试。");
	}
	return ServerErrMsg.IsEmpty() ? TEXT("网络请求未成功，请稍后重试。") : ServerErrMsg;
}

FString FFootballBackendClient::ResolveMediaUrl(const FString& PathOrUrl) const
{
	if (PathOrUrl.IsEmpty()) return TEXT("");
	if (PathOrUrl.StartsWith(TEXT("http://")) || PathOrUrl.StartsWith(TEXT("https://")))
	{
		return PathOrUrl;
	}
	FString Base = BaseUrl;
	while (Base.EndsWith(TEXT("/"))) Base.LeftChopInline(1);
	return PathOrUrl.StartsWith(TEXT("/")) ? (Base + PathOrUrl) : (Base + TEXT("/") + PathOrUrl);
}

void FFootballBackendClient::RequestJSON(const FString& Verb, const FString& Path, TSharedPtr<FJsonObject> Body, FYFHttpCallback OnDone, const FString& IdempotencyKey)
{
	FHttpModule& Http = FHttpModule::Get();
	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = Http.CreateRequest();
	Req->SetURL(ResolveMediaUrl(Path));
	Req->SetVerb(Verb);
	Req->SetTimeout(6.0f);
	Req->SetHeader(TEXT("Accept"), TEXT("application/json"));
	Req->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
	if (!AuthToken.IsEmpty())
	{
		Req->SetHeader(TEXT("Authorization"), FString::Printf(TEXT("Bearer %s"), *AuthToken));
	}
	if (!IdempotencyKey.IsEmpty())
	{
		Req->SetHeader(TEXT("X-Idempotency-Key"), IdempotencyKey);
	}
	if (Body.IsValid())
	{
		FString OutStr;
		TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&OutStr);
		FJsonSerializer::Serialize(Body.ToSharedRef(), Writer);
		Req->SetContentAsString(OutStr);
	}

	Req->OnProcessRequestComplete().BindLambda([OnDone](FHttpRequestPtr, FHttpResponsePtr Resp, bool bConnected)
	{
		if (!bConnected || !Resp.IsValid())
		{
			OnDone.ExecuteIfBound(false, 0, nullptr);
			return;
		}
		const int32 Code = Resp->GetResponseCode();
		const FString BodyStr = Resp->GetContentAsString();
		TSharedPtr<FJsonObject> Obj;
		if (!BodyStr.IsEmpty())
		{
			TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(BodyStr);
			FJsonSerializer::Deserialize(Reader, Obj);
		}
		OnDone.ExecuteIfBound(Code >= 200 && Code < 300, Code, Obj);
	});

	Req->ProcessRequest();
}

void FFootballBackendClient::RequestBytes(const FString& PathOrAbsUrl, FYFBytesCallback OnDone)
{
	FHttpModule& Http = FHttpModule::Get();
	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = Http.CreateRequest();
	Req->SetURL(ResolveMediaUrl(PathOrAbsUrl));
	Req->SetVerb(TEXT("GET"));
	Req->SetTimeout(10.0f);
	Req->OnProcessRequestComplete().BindLambda([OnDone](FHttpRequestPtr, FHttpResponsePtr Resp, bool bConnected)
	{
		if (!bConnected || !Resp.IsValid() || Resp->GetResponseCode() < 200 || Resp->GetResponseCode() >= 300)
		{
			TArray<uint8> Empty;
			OnDone.ExecuteIfBound(false, Empty);
			return;
		}
		OnDone.ExecuteIfBound(true, Resp->GetContent());
	});
	Req->ProcessRequest();
}

FString FFootballBackendClient::GetCacheDir()
{
	const FString Dir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("ClubSyncCache"));
	IPlatformFile& PF = FPlatformFileManager::Get().GetPlatformFile();
	if (!PF.DirectoryExists(*Dir))
	{
		PF.CreateDirectoryTree(*Dir);
	}
	return Dir;
}

bool FFootballBackendClient::LoadSessionMeta(FString& OutServerUrl, FString& OutToken, FString& OutUsername, FString& OutClubName) const
{
	const FString FilePath = FPaths::Combine(GetCacheDir(), TEXT("session.json"));
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *FilePath))
	{
		OutServerUrl = TEXT("http://127.0.0.1:12344");
		return false;
	}
	TSharedPtr<FJsonObject> Obj;
	TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
	if (!FJsonSerializer::Deserialize(Reader, Obj) || !Obj.IsValid())
	{
		OutServerUrl = TEXT("http://127.0.0.1:12344");
		return false;
	}
	Obj->TryGetStringField(TEXT("server_url"), OutServerUrl);
	if (OutServerUrl.IsEmpty()) OutServerUrl = TEXT("http://127.0.0.1:12344");
	Obj->TryGetStringField(TEXT("token"), OutToken);
	Obj->TryGetStringField(TEXT("username"), OutUsername);
	Obj->TryGetStringField(TEXT("club_name"), OutClubName);
	return !OutUsername.IsEmpty();
}

bool FFootballBackendClient::SaveSessionMeta() const
{
	TSharedRef<FJsonObject> Obj = MakeShared<FJsonObject>();
	Obj->SetStringField(TEXT("server_url"), BaseUrl);
	Obj->SetStringField(TEXT("token"), AuthToken);
	Obj->SetStringField(TEXT("username"), LoggedInUser);
	Obj->SetStringField(TEXT("club_name"), LoggedInClubName);

	FString Text;
	TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Text);
	FJsonSerializer::Serialize(Obj, Writer);
	return FFileHelper::SaveStringToFile(Text, *FPaths::Combine(GetCacheDir(), TEXT("session.json")));
}

void FFootballBackendClient::ClearSessionMeta()
{
	AuthToken.Reset();
	LoggedInUser.Reset();
	LoggedInClubName.Reset();
	SaveSessionMeta();
}

bool FFootballBackendClient::SaveClubSnapshot(const FString& Username, const FString& JsonText) const
{
	if (Username.IsEmpty()) return false;
	const FString SafeName = Username.Replace(TEXT("/"), TEXT("_")).Replace(TEXT("\\"), TEXT("_")).Replace(TEXT(".."), TEXT("_"));
	return FFileHelper::SaveStringToFile(JsonText, *FPaths::Combine(GetCacheDir(), SafeName + TEXT(".json")));
}

bool FFootballBackendClient::LoadClubSnapshot(const FString& Username, FString& OutJsonText) const
{
	if (Username.IsEmpty()) return false;
	const FString SafeName = Username.Replace(TEXT("/"), TEXT("_")).Replace(TEXT("\\"), TEXT("_")).Replace(TEXT(".."), TEXT("_"));
	return FFileHelper::LoadFileToString(OutJsonText, *FPaths::Combine(GetCacheDir(), SafeName + TEXT(".json")));
}

bool FFootballBackendClient::HasClubSnapshot(const FString& Username) const
{
	if (Username.IsEmpty()) return false;
	const FString SafeName = Username.Replace(TEXT("/"), TEXT("_")).Replace(TEXT("\\"), TEXT("_")).Replace(TEXT(".."), TEXT("_"));
	return FPaths::FileExists(FPaths::Combine(GetCacheDir(), SafeName + TEXT(".json")));
}
