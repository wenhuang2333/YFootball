#pragma once

#include "CoreMinimal.h"
#include "Http.h"
#include "Dom/JsonObject.h"
#include "Data/FootballTypes.h"

DECLARE_DELEGATE_ThreeParams(FYFHttpCallback, bool /*bOk*/, int32 /*StatusCode*/, TSharedPtr<FJsonObject> /*Json*/);
DECLARE_DELEGATE_TwoParams(FYFBytesCallback, bool /*bOk*/, const TArray<uint8>& /*Bytes*/);

/** Lightweight async HTTP client targeting the YFootball Go server (default http://127.0.0.1:12344) */
class FFootballBackendClient
{
public:
	FString BaseUrl = TEXT("http://127.0.0.1:12344");
	FString AuthToken;
	FString LoggedInUser;
	FString LoggedInClubName;

	static FString TranslateErrorToFriendlyCN(int32 StatusCode, const FString& ServerErrMsg);

	void RequestJSON(const FString& Verb, const FString& Path, TSharedPtr<FJsonObject> Body, FYFHttpCallback OnDone, const FString& IdempotencyKey = TEXT(""));
	void RequestBytes(const FString& PathOrAbsUrl, FYFBytesCallback OnDone);

	// Local session & offline club cache under Saved/ClubSyncCache/
	static FString GetCacheDir();
	bool LoadSessionMeta(FString& OutServerUrl, FString& OutToken, FString& OutUsername, FString& OutClubName) const;
	bool SaveSessionMeta() const;
	void ClearSessionMeta();

	bool SaveClubSnapshot(const FString& Username, const FString& JsonText) const;
	bool LoadClubSnapshot(const FString& Username, FString& OutJsonText) const;
	bool HasClubSnapshot(const FString& Username) const;

	FString ResolveMediaUrl(const FString& PathOrUrl) const;
};
