#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SiroFlow.generated.h"

class UStaticMesh;
class UMaterialInterface;
struct FSiroFlowState;
namespace SiroRail { class FTrack; }
class UInstancedStaticMeshComponent;

/** One editable parking section per reused model and finish. */
UCLASS()
class YFOOTBALL2027UNREAL_API ASiroParking : public AActor
{
    GENERATED_BODY()
public:
    ASiroParking();
    UPROPERTY(VisibleAnywhere, Category="San Siro|Parking")
    TObjectPtr<UInstancedStaticMeshComponent> Cars;
};

/** Live traffic and walking groups in local venue coordinates. Place at the ground origin.
 *  No world searches, vehicle physics or changes to shared mesh/material assets. */
UCLASS(Blueprintable)
class YFOOTBALL2027UNREAL_API ASiroFlow : public AActor
{
    GENERATED_BODY()
public:
    ASiroFlow();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void Tick(float DeltaSeconds) override;

    /** 0 = Meazza, 1 = Interello, 2 = Appiano. Chosen before BeginPlay. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="San Siro|Flow", meta=(ClampMin="0", ClampMax="2"))
    int32 SiteIndex=0;

    /** Split Matchday_003 sport and touring bodies followed by the corresponding axle pairs. */
    UPROPERTY(EditAnywhere, Category="San Siro|Flow")
    TArray<TObjectPtr<UStaticMesh>> FleetParts;

    /** ISM material with Tint, Rough, Metal, Emit. */
    UPROPERTY(EditAnywhere, Category="San Siro|Flow")
    TObjectPtr<UMaterialInterface> FleetFinish;

    /** Vertex-coloured water and slush volume, unused on the legacy maps. */
    UPROPERTY(EditAnywhere, Category="San Siro|Flow")
    TObjectPtr<UMaterialInterface> SprayFinish;

    /** Unit metre box. Lens pieces are independent of the plate on the original vehicle. */
    UPROPERTY(EditAnywhere, Category="San Siro|Flow")
    TObjectPtr<UStaticMesh> LensMesh;

    /** Three sets of torso, thighs, shins, upper arms, forearms, shoes (left first), umbrella, optional alternate torsos. */
    UPROPERTY(EditAnywhere, Category="San Siro|Flow")
    TArray<TObjectPtr<UStaticMesh>> WalkerParts;

    /** Normalized values. Rush is the latent demand for travel, independent of local time. */
    UFUNCTION(BlueprintCallable, Category="San Siro|Flow")
    void SetConditions(float Wind, float Rain, float Snow, float Night, float Rush);

    void UpdateBoarding(double RailwaySeconds,const SiroRail::FTrack& Track);
    void SetRoadMoisture(float Wetness) { RoadFilm=FMath::Clamp(Wetness,0.f,1.f); }
    float GetRoadMoisture() const { return RoadFilm; }
private:
    TSharedPtr<FSiroFlowState> State;
    float RoadFilm=-1.f;
    float Breeze=.2f, Rainfall=0.f, Snowfall=0.f, Darkness=0.f, Demand=.65f;
};
