#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WembleyLife.generated.h"

class UStaticMesh;
class USkeletalMesh;
class UMaterialInterface;
class ADirectionalLight;
class ASkyLight;
class AExponentialHeightFog;
class APostProcessVolume;
class AStaticMeshActor;
class ACameraActor;
struct FWembleyWorld;

UENUM(BlueprintType)
enum class EWembleyPeriod : uint8 { Morning, Noon, Afternoon, Dusk, Night };
UENUM(BlueprintType)
enum class EWembleySky : uint8 { Clear, Overcast, Wind, Rain, Snow };
UENUM(BlueprintType)
enum class EWembleyCelebration : uint8 { Opening, Goal, Trophy };

/** Local to a standalone England venue. All dependencies live on this actor.
 * No global postprocess, travel, match clock, or venue assignment is changed. */
UCLASS(BlueprintType)
class YFOOTBALL2027UNREAL_API AWembleyLife final : public AActor
{
    GENERATED_BODY()
public:
    AWembleyLife();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    UFUNCTION(BlueprintCallable, Category="Wembley|Climate")
    void SetConditions(EWembleyPeriod NewPeriod, EWembleySky NewWeather, float TransitionSeconds=2.f);
    UFUNCTION(BlueprintCallable, Category="Wembley|Show")
    bool StartCelebration(EWembleyCelebration Event);
    UFUNCTION(BlueprintCallable, Category="Wembley|Show")
    void StopCelebration();
    UFUNCTION(BlueprintPure, Category="Wembley|Show")
    bool CelebrationActive() const;
    UFUNCTION(BlueprintCallable, Category="Wembley|Preview")
    void NextView();
    UFUNCTION(BlueprintCallable, Category="Wembley|Preview")
    void FreeView();

    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="Wembley") bool bPark=false;
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="Wembley") bool bPreviewKeys=true;
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="Wembley") bool bStreetLife=true;
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="Wembley") bool bSupporters=true;
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="Wembley") EWembleyPeriod Period=EWembleyPeriod::Noon;
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="Wembley") EWembleySky Weather=EWembleySky::Clear;
    UPROPERTY(EditInstanceOnly, Category="Wembley|Rig") TObjectPtr<ADirectionalLight> Sun;
    UPROPERTY(EditInstanceOnly, Category="Wembley|Rig") TObjectPtr<ADirectionalLight> Bounce;
    UPROPERTY(EditInstanceOnly, Category="Wembley|Rig") TObjectPtr<ASkyLight> Sky;
    UPROPERTY(EditInstanceOnly, Category="Wembley|Rig") TObjectPtr<AExponentialHeightFog> Haze;
    UPROPERTY(EditInstanceOnly, Category="Wembley|Rig") TObjectPtr<APostProcessVolume> Grade;
    UPROPERTY(EditInstanceOnly, Category="Wembley|Rig") TObjectPtr<AStaticMeshActor> Dome;
    UPROPERTY(EditInstanceOnly, Category="Wembley|Rig") TArray<FVector> RoadLights;
    /** Fixture positions in world centimetres. Profiles are lumens, throw (m), Kelvin. */
    UPROPERTY(EditInstanceOnly, Category="Wembley|Rig") TArray<FVector> InteriorPoints;
    UPROPERTY(EditInstanceOnly, Category="Wembley|Rig") TArray<FVector> InteriorProfiles;
    UPROPERTY(EditInstanceOnly, Category="Wembley|Rig") TArray<float> InteriorDay;
    UPROPERTY(EditInstanceOnly, Category="Wembley|Rig") TArray<FVector> LitPitches;
    UPROPERTY(EditInstanceOnly, Category="Wembley|Rig") TArray<TObjectPtr<ACameraActor>> Viewpoints;
    UPROPERTY(EditInstanceOnly, Category="Wembley|Rig") TArray<int32> PreviewStops;
    UPROPERTY(EditInstanceOnly, Category="Wembley|Library") TMap<FString,TObjectPtr<UStaticMesh>> LibraryMeshes;
    UPROPERTY(EditInstanceOnly, Category="Wembley|Library") TMap<FString,TObjectPtr<UMaterialInterface>> LibrarySurfaces;
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="Wembley|Training") bool bTraining=false;
    UPROPERTY(EditInstanceOnly, Category="Wembley|Training") TMap<FString,TObjectPtr<USkeletalMesh>> TrainingRigs;
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="Wembley|Pitch") bool bDetailedTurf=false;
    UPROPERTY(EditInstanceOnly, Category="Wembley|Pitch") TArray<FVector> FullSizePitches;
    UStaticMesh* Mesh(const FString& Key) const;
    UMaterialInterface* Material(const FString& Key) const;
private:
    TSharedPtr<FWembleyWorld> Live;
    void PreviewKeys();
};
