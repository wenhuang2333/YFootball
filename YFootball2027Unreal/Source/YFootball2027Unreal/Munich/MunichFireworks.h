#pragma once

#include "CoreMinimal.h"
#include "Munich/MunichEnvironment.h"
#include "MunichFireworks.generated.h"

class UMaterialInterface;
class UPointLightComponent;
class UProceduralMeshComponent;
struct FMunichFireworkBuffers;

/**
 * Local, seekable match ceremony. No match manager, timer, camera, or global
 * post-processing dependency. Placed once at the stadium origin.
 */
UCLASS()
class YFOOTBALL2027UNREAL_API AMunichFireworks : public AMunichLayer
{
    GENERATED_BODY()
public:
    virtual void ApplyFrame(const FMunichFrame& Frame) override;

    UPROPERTY(EditAnywhere, Category="Munich|Show") TObjectPtr<UMaterialInterface> SparkMaterial;
    UPROPERTY(EditAnywhere, Category="Munich|Show") TObjectPtr<UMaterialInterface> SmokeMaterial;
    UPROPERTY(EditAnywhere, Category="Munich|Show") TObjectPtr<UMaterialInterface> PaperMaterial;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Munich|Show") bool bPitchEffects = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Munich|Show") bool bPulseLighting = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Munich|Show") bool bTrophyFoil = true;

    UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category="Munich|Show") int32 ActiveSparkPrisms = 0;
    UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category="Munich|Show") int32 ActiveSmokeVolumes = 0;
    UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category="Munich|Show") int32 ActiveConfetti = 0;
    UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category="Munich|Show") int32 ActivePulseLights = 0;
    UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category="Munich|Show") int32 DroppedPrisms = 0;

private:
    UPROPERTY(Transient, DuplicateTransient) TObjectPtr<UProceduralMeshComponent> Fire;
    UPROPERTY(Transient, DuplicateTransient) TObjectPtr<UProceduralMeshComponent> Mist;
    UPROPERTY(Transient, DuplicateTransient) TObjectPtr<UProceduralMeshComponent> Foil;
    UPROPERTY(Transient, DuplicateTransient) TArray<TObjectPtr<UPointLightComponent>> Pulses;
    TSharedPtr<FMunichFireworkBuffers> Buffers;
    void ReleaseShow();
};
