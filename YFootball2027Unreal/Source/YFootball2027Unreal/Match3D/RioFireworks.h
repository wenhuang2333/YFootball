#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RioFireworks.generated.h"

class UMaterialInterface;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class UProceduralMeshComponent;

/**
 * Three local displays above the Maracanã perimeter. Place at pitch centre.
 * The match director chooses when a display starts. No level or match state
 * is changed here, so a preview, a goal and a trophy scene use the same code.
 */
UCLASS()
class YFOOTBALL2027UNREAL_API ARioFireworks : public AActor
{
    GENERATED_BODY()
public:
    ARioFireworks();
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

    UFUNCTION(BlueprintCallable, Category="Rio|Fireworks")
    void SetConditions(float Night, float Wet, float Wind, float Hour);
    UFUNCTION(BlueprintCallable, Category="Rio|Fireworks")
    void PlayOpening();
    UFUNCTION(BlueprintCallable, Category="Rio|Fireworks")
    void PlayGoal();
    UFUNCTION(BlueprintCallable, Category="Rio|Fireworks")
    void PlayTrophy();
    UFUNCTION(BlueprintCallable, Category="Rio|Fireworks")
    void StopShow();

    /** Seek a running cue. In an editor world the clock only advances on seek. */
    UFUNCTION(BlueprintCallable, Category="Rio|Fireworks")
    void SeekPreview(float Seconds);
    UFUNCTION(BlueprintPure, Category="Rio|Fireworks")
    bool IsPlaying() const { return bPlaying; }
    UFUNCTION(BlueprintPure, Category="Rio|Fireworks")
    float GetShowTime() const { return Elapsed; }
    UFUNCTION(BlueprintPure, Category="Rio|Fireworks")
    float GetShowDuration() const { return EndTime; }

    UPROPERTY(EditAnywhere, Category="Rio|Fireworks")
    TObjectPtr<UMaterialInterface> SparkMaterial;
    UPROPERTY(EditAnywhere, Category="Rio|Fireworks")
    TObjectPtr<UMaterialInterface> SmokeMaterial;
    /** Same seed and cue index give the same show, independently of frame rate. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Rio|Fireworks")
    int32 PatternSeed = 1950;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Rio|Fireworks")
    bool bLightSpill = true;

private:
    enum class ECue : uint8 { Opening, Goal, Trophy };
    struct FFlash
    {
        FVector Centre;
        FLinearColor Colour;
        float At;
        float Strength;
    };
    struct FBatch;
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Geometry;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Stars;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Vapour;
    UPROPERTY(Transient) TArray<TObjectPtr<UPointLightComponent>> Spill;
    TArray<FFlash> Flashes;
    uint32 Variants[3] = {};
    float Darkness = 0, Moisture = 0, Breeze = 0, LocalHour = 12;
    float Elapsed = 0, EndTime = 0;
    bool bPlaying = false;
    const TCHAR* CueName = TEXT("Idle");
    void Start(ECue Cue);
    void SyncMaterials();
    void Present(float Seconds);
    void Light(float Seconds);
};
