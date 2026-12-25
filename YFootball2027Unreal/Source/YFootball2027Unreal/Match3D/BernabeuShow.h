#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BernabeuShow.generated.h"

class AFootballMatchManager;
class AMatchdayAtmosphere;
class ASupporterSection;
class UProceduralMeshComponent;
class UTextRenderComponent;

// Lives in the Madrid streaming level. No references back from the host map.
UCLASS()
class YFOOTBALL2027UNREAL_API ABernabeuShow : public AActor
{
    GENERATED_BODY()
public:
    ABernabeuShow();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void Tick(float DeltaSeconds) override;
    UFUNCTION(BlueprintCallable, Category="Bernabeu")
    void SetRoofClosed(bool bClosed);
    UPROPERTY(EditAnywhere, Category="Bernabeu")
    TObjectPtr<UMaterialInterface> Fabric;
    UPROPERTY(EditAnywhere, Category="Bernabeu")
    TObjectPtr<UMaterialInterface> Lattice;
    UPROPERTY(EditAnywhere, Category="Bernabeu")
    TArray<TObjectPtr<class UStaticMesh>> Axles;
private:
    struct FCar
    {
        TWeakObjectPtr<class AStaticMeshActor> Body;
        TWeakObjectPtr<class UStaticMeshComponent> Wheels[2];
        double Offset=0, Radius=0, Speed=800, Cruise=900, Accel=0, Advance=0, Travel=0;
        TWeakObjectPtr<UMaterialInstanceDynamic> Tail;
        bool North=false;
    };
    TArray<FCar> Cars;
    TSharedPtr<struct FStreamableHandle> AppearanceWarmup;
    UPROPERTY() TArray<TObjectPtr<class USpotLightComponent>> RoofLights;
    void InitRoad();
    void Drive(float Dt);
    void LightRoof();
    double RoadTime=0;
    int32 LastSignal=-1;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> Signals;
    bool bColdStart=true;
    bool bOutside=false;

    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Roof;
    UPROPERTY() TArray<TObjectPtr<UTextRenderComponent>> Screens;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> CrowdMaterials;
    TArray<TWeakObjectPtr<ASupporterSection>> Blocks;
    TWeakObjectPtr<AFootballMatchManager> Match;
    TWeakObjectPtr<AMatchdayAtmosphere> Atmosphere;
    void RebuildRoof(bool bCreate);
    void RefreshCrowd();
    void BuildFrontLODs();
    void UpdateFrontLODs(bool bReset);
    TMap<class UInstancedStaticMeshComponent*,class UInstancedStaticMeshComponent*> FrontLODs;
    bool bCloseView=false;
    float Progress=0, Cheer=0;
    int32 Weather=-1, LastSecond=-1, Goals=0, LastHalf=-1;
    bool bClose=false, bLive=false, bSwap=false, bReview=false;
    int32 ReviewFrame=0;
};
