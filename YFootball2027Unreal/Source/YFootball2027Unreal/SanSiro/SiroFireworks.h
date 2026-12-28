#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SiroFireworks.generated.h"

class UMaterialInterface;
class UPointLightComponent;
class UProceduralMeshComponent;
struct FSiroFireworkShow;

UENUM(BlueprintType)
enum class ESiroCue : uint8
{
    Opening,
    Goal,
    Champions
};

/** Place at the centre mark with local +X along the pitch. Dormant until PlayCue. */
UCLASS(Blueprintable)
class YFOOTBALL2027UNREAL_API ASiroFireworks : public AActor
{
    GENERATED_BODY()
public:
    ASiroFireworks();
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void Tick(float DeltaSeconds) override;

    /** Restart an isolated cue. No callbacks, input bindings or match state are required. */
    UFUNCTION(BlueprintCallable, Category="San Siro|Fireworks")
    void PlayCue(ESiroCue Cue, int32 Seed = 54);

    /** Set normalized wind, precipitation and darkness. The actor never modifies global lighting. */
    UFUNCTION(BlueprintCallable, Category="San Siro|Fireworks")
    void SetConditions(float Wind, float Rain, float Night);

    /** Re-evaluate the current cue at an exact time. Seeking to its end stops and clears the show. */
    UFUNCTION(BlueprintCallable, Category="San Siro|Fireworks")
    void SeekShow(float ElapsedSeconds);

    UFUNCTION(BlueprintCallable, Category="San Siro|Fireworks")
    void StopShow();

    UFUNCTION(BlueprintPure, Category="San Siro|Fireworks")
    bool IsPlaying() const { return Show.IsValid(); }

    UFUNCTION(BlueprintPure, Category="San Siro|Fireworks")
    float GetElapsedTime() const { return float(Clock); }

    UFUNCTION(BlueprintPure, Category="San Siro|Fireworks")
    float GetDuration() const { return Duration; }

    /** Two-sided unlit additive material. Linear vertex RGB, alpha intensity, radial falloff on UV0. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="San Siro|Fireworks")
    TObjectPtr<UMaterialInterface> SparkMaterial;

private:
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Sparks;
    UPROPERTY() TArray<TObjectPtr<UPointLightComponent>> Flashes;
    TSharedPtr<FSiroFireworkShow> Show;
    double Clock=0.;
    float Duration=0.f;
    float Breeze=.16f, Wetness=0.f, Darkness=1.f;
    void Sample(double Time);
};
