#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RioProcession.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;

/** Closed footpath in local centimetres, or a single stationary visitor with a facing angle. */
USTRUCT(BlueprintType)
struct FRioFootpath
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, Category="Rio") FName Zone;
    UPROPERTY(EditAnywhere, Category="Rio") TArray<FVector> Points;
    UPROPERTY(EditAnywhere, Category="Rio") int32 People = 1;
    UPROPERTY(EditAnywhere, Category="Rio") float Pace = 110.f;
    UPROPERTY(EditAnywhere, Category="Rio") float Heading = 0.f;
    UPROPERTY(EditAnywhere, Category="Rio") bool bOpenSky = false;
    /** An inner oval on a surveyed ramp can accompany selected people on an outer oval. */
    UPROPERTY(EditAnywhere, Category="Rio") FName CompanionRoute;
};

/** Independent of the pitch simulation. One distance-based walk cycle every 129 scaled centimetres. */
UCLASS()
class YFOOTBALL2027UNREAL_API ARioProcession : public AActor
{
    GENERATED_BODY()
public:
    ARioProcession();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;

    UFUNCTION(BlueprintCallable, Category="Rio|People")
    void SetConditions(float Night, float Wet, float Wind, float Hour);
    UFUNCTION(BlueprintCallable, Category="Rio|People")
    void SetRaining(bool bRain);
    /** Deterministic editor preview and frame comparison, including pose and contact phase. */
    UFUNCTION(BlueprintCallable, Category="Rio|People")
    void PreviewCrowd(float Seconds);
    UPROPERTY(EditAnywhere, Category="Rio|People")
    TArray<FRioFootpath> Paths;
    /** Six dry outfits followed by three fitted umbrella outfits. */
    UPROPERTY(EditAnywhere, Category="Rio|People")
    TArray<TObjectPtr<UStaticMesh>> Wardrobe;
    UPROPERTY(EditAnywhere, Category="Rio|People")
    TObjectPtr<UMaterialInterface> Fabric;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Rio|People", meta=(ClampMin="0",ClampMax="1"))
    float Attendance = 1.f;
    UPROPERTY(EditAnywhere, Category="Rio|People")
    int32 Seed = 195012;
    UPROPERTY(EditAnywhere, Category="Rio|People") float NightFactor = 0.f;
    UPROPERTY(EditAnywhere, Category="Rio|People") float WetFactor = 0.f;
    UPROPERTY(EditAnywhere, Category="Rio|People") float WindFactor = 0.f;
    UPROPERTY(EditAnywhere, Category="Rio|People") float LocalHour = 12.f;
    UPROPERTY(EditAnywhere, Category="Rio|People") bool bRaining = false;
private:
    struct FLane
    {
        TArray<float> Station;
        FBox Box = FBox(ForceInit);
        bool bConcourse=false;
        bool bIsGate=false;
        int32 Group=0;
        int32 Parent=INDEX_NONE;
        double Turn=0.;
    };
    struct FWalker
    {
        float Start, Phase, Width, Height, Chance, Shade;
        int32 Variant, Cover;
    };
    struct FBatch
    {
        TArray<FTransform> Transforms;
        TArray<float> Values;
        TArray<int32> Ids;
        TArray<int32> Previous;
    };
    UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> Batches;
    TArray<FLane> Lanes;
    TArray<TArray<FWalker>> Walkers;
    TArray<FBatch> Upload;
    TWeakObjectPtr<class ARioMetro> Line;
    double Clock = 0.;
    double Travel = 0.;
    double NextReport = 0.;
    bool bHiddenLastTick = false;
    bool bTraceCrossing = false;
    void Prepare();
    void DrawPeople(bool bPreview);
    float SpeedScale() const;
    float Density() const;
};
