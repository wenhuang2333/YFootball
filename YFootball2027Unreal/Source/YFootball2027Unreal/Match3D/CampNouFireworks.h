#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CampNouFireworks.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class UProceduralMeshComponent;
struct FCNFireworkPlan;

UENUM(BlueprintType)
enum class ECNShowCue : uint8
{
    Opening,
    Goal,
    Trophy
};

// Level-local, opt-in visual show. Calling PlayShow restarts at the supplied cue.
// No dependencies on match state, player input, a specific camera, or wall time.
UCLASS()
class YFOOTBALL2027UNREAL_API ACampNouFireworks : public AActor
{
    GENERATED_BODY()

public:
    ACampNouFireworks();
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

    UFUNCTION(BlueprintCallable, Category="Camp Nou|Fireworks")
    void PlayShow(ECNShowCue Cue);

    UFUNCTION(BlueprintCallable, Category="Camp Nou|Fireworks")
    void StopShow();

    UFUNCTION(BlueprintPure, Category="Camp Nou|Fireworks")
    bool IsPlaying() const { return bPlaying; }

    // Deterministic replay and still-frame inspection of the current cue.
    UFUNCTION(BlueprintCallable, Category="Camp Nou|Fireworks")
    void SeekShow(float Seconds);

    UFUNCTION(BlueprintCallable, Category="Camp Nou|Fireworks")
    void ApplyConditions(float Night, float Rain, float Snow, float Wind);

    UPROPERTY(BlueprintReadOnly, Transient, Category="Camp Nou|Fireworks")
    float ElapsedSeconds = 0.f;

    UPROPERTY(BlueprintReadOnly, Transient, Category="Camp Nou|Fireworks")
    float DurationSeconds = 0.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp Nou|Fireworks", meta=(ClampMin="0", ClampMax="3"))
    float Brightness = 1.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camp Nou|Fireworks")
    bool bLightRoof = true;

    UPROPERTY(EditAnywhere, Category="Camp Nou|Fireworks")
    TObjectPtr<UMaterialInterface> SparkMaterial;

    UPROPERTY(EditAnywhere, Category="Camp Nou|Fireworks")
    TObjectPtr<UMaterialInterface> SmokeMaterial;

private:
    UPROPERTY(VisibleAnywhere, Category="Camp Nou|Fireworks")
    TObjectPtr<UProceduralMeshComponent> Stars;

    UPROPERTY(VisibleAnywhere, Category="Camp Nou|Fireworks")
    TObjectPtr<UProceduralMeshComponent> Mist;

    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> StarMID;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> MistMID;
    UPROPERTY() TArray<TObjectPtr<UPointLightComponent>> Lights;
    TSharedPtr<FCNFireworkPlan> Show;
    FLinearColor Climate = FLinearColor(0.f, 0.f, .12f, 1.f);
    bool bPlaying = false;
};
