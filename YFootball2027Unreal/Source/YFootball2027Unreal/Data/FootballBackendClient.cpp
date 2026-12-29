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
	if (bBlockNetwork) return;
    TWeakPtr<int32> Session=RequestScope;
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

	Req->OnProcessRequestComplete().BindLambda([OnDone,Session](FHttpRequestPtr, FHttpResponsePtr Resp, bool bConnected)
	{
		if (!Session.IsValid()) return;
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
