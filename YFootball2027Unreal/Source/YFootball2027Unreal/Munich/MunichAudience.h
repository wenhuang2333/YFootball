#pragma once
#include "Munich/MunichEnvironment.h"
#include "Munich/MunichCloseSeats.h"
#include "MunichAudience.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMesh;
class UMaterialInterface;

// Only anchors are serialized. The three poses are the shared Matchday_005 source.
UCLASS()
class YFOOTBALL2027UNREAL_API AMunichAudience : public AMunichLayer
{
    GENERATED_BODY()
public:
    virtual void ApplyFrame(const FMunichFrame& Frame) override;
    UPROPERTY(EditInstanceOnly,Category="Munich|Seating") TArray<FVector4> Seats;
    UPROPERTY(EditInstanceOnly,Category="Munich|Seating") TArray<TObjectPtr<UStaticMesh>> Poses;
    UPROPERTY(EditInstanceOnly,Category="Munich|Seating") TArray<TObjectPtr<UMaterialInterface>> Kits;
    UPROPERTY(VisibleInstanceOnly,Transient,BlueprintReadOnly,Category="Munich|Seating") int32 Occupied = 0;
    UPROPERTY(EditInstanceOnly,Category="Munich|Seating") TArray<TObjectPtr<UStaticMesh>> NearPoses;
    UPROPERTY(EditInstanceOnly,Category="Munich|Seating") TObjectPtr<UMaterialInterface> NearFabric;
    UPROPERTY(EditInstanceOnly,Category="Munich|Seating",meta=(ClampMin="0",ClampMax="1")) float NearStrength = 1.f;
    UPROPERTY(VisibleInstanceOnly,Transient,BlueprintReadOnly,Category="Munich|Seating") int32 NearOccupied = 0;
private:
    UPROPERTY(Transient,DuplicateTransient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> NearSections;
    FMunichCloseSeats CloseSeats;
    UPROPERTY(Transient,DuplicateTransient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> Sections;
    int32 Cached = -1;
};
