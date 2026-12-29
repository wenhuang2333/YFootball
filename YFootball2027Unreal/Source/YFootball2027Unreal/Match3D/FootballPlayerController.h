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
    void SetManchesterTour(bool bTour);
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void PlayerTick(float DeltaTime) override;
    virtual void FlushPressedKeys() override;
#if WITH_EDITOR
    bool ReviewFocusChange60();
#endif

    // Temporary venue previews restore this layer when the camera returns.
    TWeakPtr<SWidget> MainHudLayer() const { return ViewportWrapper; }

private:
	UPROPERTY()
	TObjectPtr<AFootballMatchManager> MatchManager;

	TSharedPtr<SFootballRootWidget> RootUIWidget;
	TSharedPtr<SWidget> ViewportWrapper;

	bool bTourCapture=false;
	float ChargeSec = 0.f;
    int32 ChargingKey = -1;
    int32 ChargeOwner = -1;
    uint32 ChargeEpoch = 0;
    bool bSampleControlsFirst = true;
    bool bBlockShotUntilUp = false;
    bool bBlockLoftUntilUp = false;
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
