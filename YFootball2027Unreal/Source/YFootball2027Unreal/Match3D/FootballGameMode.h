#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "FootballGameMode.generated.h"

UCLASS()
class YFOOTBALL2027UNREAL_API AFootballGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AFootballGameMode();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    bool bOwnsFrameLimit=false;
};
