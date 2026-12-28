#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Match3D/BernabeuClimate.h"
#include "Match3D/BernabeuRoutes.h"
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
    UFUNCTION(BlueprintCallable,Category="Bernabeu")
    void TravelTo(float Fraction);
    UPROPERTY(EditAnywhere, Category="Bernabeu")
    TObjectPtr<UMaterialInterface> Fabric;
    UPROPERTY(EditAnywhere, Category="Bernabeu")
    TObjectPtr<UMaterialInterface> Lattice;
    UPROPERTY(EditAnywhere, Category="Bernabeu")
    TArray<TObjectPtr<class UStaticMesh>> Axles;
    UPROPERTY(EditAnywhere,Category="Madrid") TObjectPtr<UMaterialInterface> MembraneFinish;
    UPROPERTY(EditAnywhere,Category="Madrid") TObjectPtr<UMaterialInterface> TrackFinish;
    UPROPERTY(EditAnywhere,Category="Madrid") TObjectPtr<UMaterialInterface> ScoreFinish;
    UPROPERTY(EditAnywhere,Category="Madrid") TObjectPtr<UMaterialInterface> BurstFinish;
    UPROPERTY(EditAnywhere,Category="Madrid") TObjectPtr<UMaterialInterface> SprayFinish;
    UPROPERTY(EditAnywhere,Category="Madrid") TObjectPtr<UStaticMesh> SprayMesh;
    UPROPERTY(EditAnywhere,Category="Madrid") bool bOpeningAtEveryMatch=false;
    UPROPERTY(EditAnywhere,Category="Madrid") bool bAllScorers=false;
    UFUNCTION(BlueprintCallable,Category="Madrid") void PlayCelebration(EMadridCelebration Cue);
    UFUNCTION(BlueprintCallable,Category="Madrid") void StopCelebration();
    UFUNCTION(BlueprintPure,Category="Madrid") bool IsCelebrating() const {return Age>=0.f;}
#if WITH_EDITOR
    void AuditEventRouting();
#endif
    double BusDwell() const {return Transit;}
    double RoadSeconds() const {return RoadTime;}
    float Coverage() const {return Progress;}
private:
    friend class ABernabeuClimate;
    UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> Bursts;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Fire;
    UPROPERTY(Transient) TArray<TObjectPtr<class UPointLightComponent>> Reflected;
    TWeakObjectPtr<ABernabeuClimate> Climate;
    UPROPERTY(Transient) TObjectPtr<class UInstancedStaticMeshComponent> Spray;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> SprayMID;
    TArray<FTransform> Plumes;
    float Age=-1,LastBreeze=-1,LastMist=-1,LastEvening=-1;
    float LastSprayRain=-1,LastSprayDark=-1;
    EMadridCelebration Active=EMadridCelebration::Opening;
    int32 LastHomeGoals=0,LastAwayGoals=0;
    double Transit=-1;
    bool bFinal=false,bAwarded=false,bRoadLinked=false;
    void PrepareCelebration();
    void UpdateCelebration(float Dt);
    void OnCeremonyStart();
    void OnScoring(int32 Home,int32 Away,bool FinalWhistle,int32 ShootoutWinner=-1);
    struct FCar : MadridRoad::Vehicle
    {
        TWeakObjectPtr<class AStaticMeshActor> Body;
        TWeakObjectPtr<class UStaticMeshComponent> Wheels[2];
        double Radius=.33;
        float BrakeLevel=-1, Slide=-1,BeamPower=-1,SignalPower=-1;
        TWeakObjectPtr<UMaterialInstanceDynamic> Indicator;
        TWeakObjectPtr<UMaterialInstanceDynamic> Leaves[4];
        TWeakObjectPtr<class USpotLightComponent> Beam;

        TWeakObjectPtr<UMaterialInstanceDynamic> Tail;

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
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> SlidingSkin;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> SlidingTruss;
    float PreviousSlide=-1.f,PreviousDim=-1.f;
    bool bRoofMoving=false;
    FLinearColor FoldTravel=FLinearColor::Black;
    void PublishFold(float Slide);
    void RebuildRoof(bool bCreate);
    void RefreshCrowd();
    void BuildFrontLODs();
    void SetupDisplay();
    void DisplayLine(const FString& Line,bool Flash);
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> ScoreMesh;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> ScoreMID;
    FLinearColor ScoreCodes[12];
    FName ScoreNames[12];
    int32 DisplayWidth=-1;
    bool bUseStrip=false,bDisplayFlash=false;
    void UpdateFrontLODs(bool bReset);
    TMap<class UInstancedStaticMeshComponent*,class UInstancedStaticMeshComponent*> FrontLODs;
    bool bCloseView=false;
    float Progress=0, TargetCoverage=0, Cheer=0;
    int32 Weather=-1, LastSecond=-1, Goals=0, LastHalf=-1;
    int32 LastPensHome=-1,LastPensAway=-1;
    bool bClose=false, bLive=false, bSwap=false, bReview=false;
    int32 ReviewFrame=0;
};
