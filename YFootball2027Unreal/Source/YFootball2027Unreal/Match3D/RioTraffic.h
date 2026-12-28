#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RioTraffic.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class USpotLightComponent;
class UStaticMesh;

/** Maracanã's two through lanes. Stored with the Rio level only.
 * Both paths are in actor-local centimetres. The two lists use the same
 * survey order and the inside lane travels in reverse. */
UCLASS()
class YFOOTBALL2027UNREAL_API ARioTraffic final : public AActor
{
    GENERATED_BODY()

public:
    ARioTraffic();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;

    UFUNCTION(BlueprintCallable, Category="Rio|Traffic")
    void SetConditions(float Night, float Wet, float Wind, float Hour);

    /** Repeatable preview for editor captures. Does not place level actors. */
    UFUNCTION(BlueprintCallable, Category="Rio|Traffic")
    void Preview(float Seconds, float Night, float Wet, float Wind, float Hour);

    /** Optional level-editor viewpoint, used only to budget local lights. */
    UFUNCTION(BlueprintCallable, Category="Rio|Traffic")
    void PreviewEye(FVector WorldPosition);

    UPROPERTY(EditAnywhere, Category="Rio|Geometry")
    TArray<FVector> OuterLane;

    UPROPERTY(EditAnywhere, Category="Rio|Geometry")
    TArray<FVector> InnerLane;

    UPROPERTY(EditAnywhere, Category="Rio|Geometry")
    TArray<FVector> Crossings;

    UPROPERTY(EditAnywhere, Category="Rio|Geometry")
    TArray<FVector> SignalOrigins;

    UPROPERTY(EditAnywhere, Category="Rio|Geometry")
    TArray<FVector> SignalTangents;

    /** Sport body, wagon body, sport axle, wagon axle and signal lens. */
    UPROPERTY(EditAnywhere, Category="Rio|Traffic")
    TArray<TObjectPtr<UStaticMesh>> Fleet;

    /** Component overrides, in Fleet order then mesh-section order. */
    UPROPERTY(EditAnywhere, Category="Rio|Traffic")
    TArray<TObjectPtr<UMaterialInterface>> Finishes;

    /** Opt in only on the newly authored district. Preserve legacy light timing. */
    UPROPERTY(EditAnywhere, Category="Rio|Traffic")
    bool bAdaptiveLamps=false;

private:
    struct FLane
    {
        TArray<FVector> Points;
        TArray<double> Chain, CurveSpeed, Stops;
        double Length=0.;
        void Build(const TArray<FVector>& Line, const TArray<FVector>& Walks, bool bReverse);
        int32 Segment(double S) const;
        FVector At(double S) const;
        double Limit(double S) const;
    };
    struct FVehicle
    {
        double S=0., Speed=0., Cruise=0., Accel=0., Step=0., Spin=0., Headway=0.;
        int32 Model=0, Index=0;
        float Brake=-1.f, Pedal=0.f;
    };

    FLane Lanes[2];
    TArray<FVehicle> Cars[2];
    TArray<FTransform> Poses[4], Previous[4];
    TArray<int32> Phases;
    double Elapsed=0., Pending=0., NextReport=0.;
    float Darkness=0.f, Water=0.f, Gusts=0.f, LocalHour=12.f, Lamps=0.f;
    FVector EditorEye=FVector::ZeroVector;
    bool bPrepared=false, bPreviewEye=false, bInside=false, bTrace=false;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UInstancedStaticMeshComponent>> Groups;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UMaterialInstanceDynamic>> Coats;

    UPROPERTY(Transient)
    TArray<TObjectPtr<USpotLightComponent>> LightPool;

    bool Prepare();
    void ResetTraffic(double Seconds);
    void Simulate(double Seconds);
    void DrawTraffic(bool bJump);
    void Illuminate(const FVector& Eye);
    FVector Viewpoint() const;
    bool bTraceCrossing=false;
    void FrameStats() const;
};
