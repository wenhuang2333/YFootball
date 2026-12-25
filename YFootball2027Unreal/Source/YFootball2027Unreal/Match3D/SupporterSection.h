#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SupporterSection.generated.h"

class UInstancedStaticMeshComponent;

UCLASS()
class YFOOTBALL2027UNREAL_API ASupporterSection : public AActor
{
    GENERATED_BODY()
public:
    ASupporterSection();
    UPROPERTY(VisibleAnywhere,Category="Crowd")
    TObjectPtr<UInstancedStaticMeshComponent> Spectators;
    virtual void BeginPlay() override;
    void SetAttendance(float Ratio);
private:
    TArray<FTransform> Seats;
};
