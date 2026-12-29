#pragma once

#include "CoreMinimal.h"
#include "Http.h"
#include "Dom/JsonObject.h"
#include "Data/FootballTypes.h"

DECLARE_DELEGATE_ThreeParams(FYFHttpCallback, bool /*bOk*/, int32 /*StatusCode*/, TSharedPtr<FJsonObject> /*Json*/);

/** Lightweight async HTTP client targeting the YFootball Go server (default http://127.0.0.1:12344) */
class FFootballBackendClient
{
public:
	FString BaseUrl = TEXT("http://127.0.0.1:12344");
	FString AuthToken;
    bool bBlockNetwork=false;
    TSharedPtr<int32> RequestScope=MakeShared<int32>(0);
	FString LoggedInUser;
	FString LoggedInClubName;

	static FString TranslateErrorToFriendlyCN(int32 StatusCode, const FString& ServerErrMsg);

	void RequestJSON(const FString& Verb, const FString& Path, TSharedPtr<FJsonObject> Body, FYFHttpCallback OnDone, const FString& IdempotencyKey = TEXT(""));

	FString ResolveMediaUrl(const FString& PathOrUrl) const;
};
