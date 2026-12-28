#pragma once
#include "Munich/MunichEnvironment.h"
#include "MunichStorm.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMesh;
class UMaterialInterface;

/** A moving observer only selects which fixed, world-space cells are submitted. */
UCLASS()
class YFOOTBALL2027UNREAL_API AMunichStorm : public AMunichLayer
{
    GENERATED_BODY()
public:
    UPROPERTY(EditInstanceOnly,Category="Munich|Weather") TArray<TObjectPtr<UStaticMesh>> Fields;
    UPROPERTY(EditInstanceOnly,Category="Munich|Weather") TArray<TObjectPtr<UMaterialInterface>> RainAndSnow;
    UPROPERTY(VisibleInstanceOnly,Transient,BlueprintReadOnly,Category="Munich|Weather") int32 VisibleCells = 0;
    virtual void ApplyFrame(const FMunichFrame& Frame) override;
private:
    UPROPERTY(Transient,DuplicateTransient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> Banks;
    int32 Selected=-3;
    FIntVector Cell=FIntVector::ZeroValue;
};
