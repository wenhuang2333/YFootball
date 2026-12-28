#pragma once

#include "CoreMinimal.h"
#include "Munich/MunichEnvironment.h"
#include "MunichTraffic.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMesh;
class USpotLightComponent;
class UPointLightComponent;
class UProceduralMeshComponent;
class UMaterialInterface;
struct FMunichDriveCache;

/** Path and speed are measured in Unreal centimetres and centimetres per second. */
USTRUCT(BlueprintType)
struct FMunichLane
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, Category="Munich|Traffic") FName Route;
    UPROPERTY(EditAnywhere, Category="Munich|Traffic") int32 Lane = 0;
    UPROPERTY(EditAnywhere, Category="Munich|Traffic") float Cruise = 1500.f;
    UPROPERTY(EditAnywhere, Category="Munich|Traffic") int32 Capacity = 0;
    UPROPERTY(EditAnywhere, Category="Munich|Traffic") TArray<FVector> Points;
};

/** Seekable, local road traffic for the Munich site. No global subsystem or game state. */
UCLASS()
class YFOOTBALL2027UNREAL_API AMunichTraffic : public AMunichLayer
{
    GENERATED_BODY()
public:
    virtual void ApplyFrame(const FMunichFrame& Frame) override;

    UPROPERTY(EditInstanceOnly, Category="Munich|Traffic") TArray<FMunichLane> Roads;
    /** Two near bodies, two corresponding axle pairs, then their two distant silhouettes. */
    UPROPERTY(EditInstanceOnly, Category="Munich|Traffic") TArray<TObjectPtr<UStaticMesh>> Vehicles;
    /** Occupied garage bays in actor-local UE centimetres. Array order fixes paint and plate. */
    UPROPERTY(EditInstanceOnly, Category="Munich|Traffic") TArray<FTransform> Garage;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Munich|Traffic", meta=(ClampMin=0,ClampMax=20))
    int32 HeadlightBudget = 10;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Munich|Traffic", meta=(ClampMin=5000,ClampMax=30000))
    float DetailRange = 14700.f;
    /** Optional. Earlier saved scenes with no spray material still run the original traffic. */
    UPROPERTY(EditInstanceOnly, Category="Munich|Traffic") TObjectPtr<UMaterialInterface> TyreSprayMaterial;
    /** Number of nearest moving cars eligible for wet or snow wakes. Zero disables the layer. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Munich|Traffic", meta=(ClampMin=0,ClampMax=14))
    int32 SprayBudget = 14;

    UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category="Munich|Traffic") int32 ActiveCars = 0;
    UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category="Munich|Traffic") int32 CloseCars = 0;
    UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category="Munich|Traffic") int32 ParkedCars = 0;
    UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category="Munich|Traffic") int32 ParkedNear = 0;
    UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category="Munich|Traffic") int32 ActiveBeams = 0;
    UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category="Munich|Traffic") int32 BrakingCars = 0;
    UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category="Munich|Traffic") float SpeedFraction = 1.f;
    UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category="Munich|Traffic") float MinimumGap = 0.f;
    UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category="Munich|Traffic") int32 SprayingCars = 0;
    UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category="Munich|Traffic") int32 ActivePlumes = 0;
    UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category="Munich|Traffic") int32 ActiveDroplets = 0;

private:
    UPROPERTY(Transient, DuplicateTransient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> Instances;
    UPROPERTY(Transient, DuplicateTransient) TArray<TObjectPtr<USpotLightComponent>> Headlights;
    UPROPERTY(Transient, DuplicateTransient) TArray<TObjectPtr<UPointLightComponent>> TailGlow;
    UPROPERTY(Transient, DuplicateTransient) TObjectPtr<UProceduralMeshComponent> TyreSpray;
    TSharedPtr<FMunichDriveCache> Cache;
    void SetUpTraffic();
};
