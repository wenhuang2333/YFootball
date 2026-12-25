#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SimCore/SimMatchCore.h"
#include "FootballBallActor.generated.h"

class UStaticMeshComponent;

UCLASS()
class YFOOTBALL2027UNREAL_API AFootballBallActor : public AActor
{
	GENERATED_BODY()

public:
	AFootballBallActor();
	virtual void BeginPlay() override;

	void SyncFromSim(const YSim::FSimBall& BallState, float Dt, const YSim::FGoalNet* Net=nullptr);
    void RestNet();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
	TObjectPtr<USceneComponent> RootScene;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
	TObjectPtr<UStaticMeshComponent> BallMeshComp;

private:
    TWeakObjectPtr<class AFootballGoal> ActiveGoal;
	FQuat CurrentSpinQuat = FQuat::Identity;
};
