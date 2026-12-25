#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "FootballPlayerController.generated.h"

class AFootballMatchManager;
class SFootballRootWidget;

UCLASS()
class YFOOTBALL2027UNREAL_API AFootballPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AFootballPlayerController();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void PlayerTick(float DeltaTime) override;

private:
	UPROPERTY()
	TObjectPtr<AFootballMatchManager> MatchManager;

	TSharedPtr<SFootballRootWidget> RootUIWidget;
	TSharedPtr<SWidget> ViewportWrapper;

	float LoftChargeSec = 0.f;
    float ShotChargeSec = 0.f;
	bool bWasShotDown = false;
	bool bWasPassDown = false;
	bool bWasThroughDown = false;
	bool bWasLobDown = false;
	bool bWasSkillDown = false;
	bool bWasSwitchDown = false;
	bool bWasTabDown = false;
	bool bWasCamDown = false;
	bool bWasEscDown = false;
};
