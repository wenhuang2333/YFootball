#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BernabeuClimate.generated.h"

// One per streamed sublevel. Shares dynamic material instances within the
// sublevel, never mutating the persistent ground's instances.
UCLASS()
class YFOOTBALL2027UNREAL_API ABernabeuClimate : public AActor
{
    GENERATED_BODY()
public:
    ABernabeuClimate();
    virtual void BeginPlay() override;
    virtual void Tick(float Dt) override;
private:
    UPROPERTY() TArray<TObjectPtr<class UMaterialInstanceDynamic>> Finishes;
    TWeakObjectPtr<class AMatchdayAtmosphere> Sky;
    FVector Last=FVector(-1);
    int32 Night=-1;
};

UCLASS()
class YFOOTBALL2027UNREAL_API ABernabeuGrove : public AActor
{
    GENERATED_BODY()
public:
    ABernabeuGrove();
    UPROPERTY(VisibleAnywhere) TObjectPtr<class UHierarchicalInstancedStaticMeshComponent> Trees;
};
