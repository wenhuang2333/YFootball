#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Match3D/MatchdayAtmosphere.h"
#include "ManchesterLife.generated.h"

class AFootballMatchManager;
class AMunichFireworks;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class USpotLightComponent;
class UStaticMeshComponent;

UENUM(BlueprintType)
enum class EManchesterTime : uint8 { Morning, Noon, Afternoon, Dusk, Night };
UENUM(BlueprintType)
enum class EManchesterCue : uint8 { Off, Opening, Goal, Trophy };

// Lives on the two Manchester maps only. All component transforms use UE centimetres.
UCLASS()
class YFOOTBALL2027UNREAL_API AManchesterLife : public AActor
{
    GENERATED_BODY()
public:
    AManchesterLife();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    UFUNCTION(BlueprintCallable,Category="Manchester") void Tour(int32 View);
    virtual void Tick(float DeltaSeconds) override;
    UFUNCTION(BlueprintCallable,Category="Manchester") void SetPeriod(EManchesterTime Value);
    UFUNCTION(BlueprintCallable,Category="Manchester") void SetConditions(EGroundWeather Value);
    UFUNCTION(BlueprintCallable,Category="Manchester") void AfterRain();
    UFUNCTION(BlueprintCallable,Category="Manchester") bool PlayCelebration(EManchesterCue Value);
    UFUNCTION(BlueprintPure,Category="Manchester") bool IsLocalView() const;
    UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Manchester") EManchesterTime Period=EManchesterTime::Noon;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Manchester") bool bOpeningShow=true;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Manchester") bool bGoalShow=true;
    UPROPERTY(EditAnywhere,Category="Manchester") bool bCampusOnly=false;
    UPROPERTY(EditAnywhere,Category="Manchester") TObjectPtr<AMunichFireworks> DisplayRig;
    UPROPERTY(EditAnywhere,Category="Manchester") TObjectPtr<UStaticMesh> DomeMesh;
    UPROPERTY(EditAnywhere,Category="Manchester") TObjectPtr<UMaterialInterface> SkyFinish;
    UPROPERTY(EditAnywhere,Category="Manchester") TObjectPtr<UMaterialInterface> CanopyRain;
    UPROPERTY(EditAnywhere,Category="Manchester") TObjectPtr<UMaterialInterface> CanopySnow;
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> OriginalRain;
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> OriginalSnow;
    UPROPERTY(EditAnywhere,Category="Manchester") TArray<TObjectPtr<UStaticMesh>> Cars;
    UPROPERTY(EditAnywhere,Category="Manchester") TArray<TObjectPtr<UMaterialInterface>> CarPaint;
    UPROPERTY(EditAnywhere,Category="Manchester") TMap<FName,TObjectPtr<UMaterialInterface>> CarTrim;
    UPROPERTY(EditAnywhere,Category="Manchester") TObjectPtr<UMaterialInterface> Headlamp;
    UPROPERTY(EditAnywhere,Category="Manchester") TObjectPtr<UMaterialInterface> TailLamp;
    UPROPERTY(EditAnywhere,Category="Manchester") TArray<TObjectPtr<UStaticMesh>> NearFigures;
    UPROPERTY(EditAnywhere,Category="Manchester") TArray<TObjectPtr<UStaticMesh>> StreetFigures;
    UPROPERTY(EditAnywhere,Category="Manchester") TObjectPtr<UMaterialInterface> WalkingFabric;
    UPROPERTY(EditAnywhere,Category="Manchester") TObjectPtr<UMaterialInterface> DistantFabric;
    // Shared generic practice assets. No extra players enter the simulation roster.
    UPROPERTY(EditAnywhere,Category="Manchester") TObjectPtr<USkeletalMesh> TrainingRunner;
    UPROPERTY(EditAnywhere,Category="Manchester") TObjectPtr<UAnimSequence> JogCycle;
    void OnMatchEvent(bool bOpening);
private:
    UPROPERTY(Transient) TObjectPtr<AMatchdayAtmosphere> Climate;
    UPROPERTY(Transient) TObjectPtr<AFootballMatchManager> Manager;
    UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Dome;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Sky;
    UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> OldClouds;
    UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> Fleet;
    UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> People;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Finishes;
    UPROPERTY(Transient) TArray<TObjectPtr<UPointLightComponent>> Lights;
    UPROPERTY(Transient) TArray<TObjectPtr<USpotLightComponent>> Beams;
    UPROPERTY(Transient) TArray<TObjectPtr<USpotLightComponent>> TrainingLights;
    UPROPERTY(Transient) TObjectPtr<class USkyLightComponent> AmbientLight;
    UPROPERTY(Transient) TArray<TObjectPtr<AActor>> DialHands;
    float AmbientPower=0;
    FRotator OriginalSun;
    FRotator OriginalFill;
    uint32 LastWeatherRevision=0;
    float StartHours[5]={0,1,0,0,0};
    float HourWeight(int32 Index) const;
    bool InVenueTour() const;
    bool bWasTour=false;
    float OriginalAngle=.5357f;
    float DayBlend=1;
    float Dark=0,LastWet=-1,LastSnow=-1,LastCloud=-1,LastWind=-1;
    bool bEnabled=false,bWasNight=false,bDirty=true,bWasCampus=false,bLastCeremony=false;
    double RoadTime=0,WalkTime=0,Elapsed=0,CueTime=0;
    TMap<int32,FTransform> PreviousStreetPoses;
    TSet<int32> NearLastFrame;
    int32 Serial=0,Visitors=0,Umbrellas=0,Vehicles=0,Demo=0;
    EManchesterCue Cue=EManchesterCue::Off;
    UPROPERTY(Transient) TArray<TObjectPtr<USkeletalMeshComponent>> Runners;
    int32 CurrentGroup=0;
    double WarmupMetres=0;
    void Warmup(float DeltaSeconds,bool bCampus,const FVector& Eye);
    void UpdateSky();
    void MakeStreet(bool Moving=false);
    void Animate(const FVector& Eye,bool bCampus);
    void StepShow(float DeltaSeconds);
    void Activate(bool bShow);
    bool CampusView() const;
    UPROPERTY(Transient) TObjectPtr<class ACameraActor> TourCamera;
    TWeakObjectPtr<AActor> PreviousTarget;
    void UpdateTour();
    void SetPanel(bool bVisible);
    void FadePeriod(EManchesterTime Value);
    void Preview(EManchesterCue Value);
    TSharedPtr<class SWidget> Panel;
    int32 TourIndex=0,ResumeTour=0;
    bool bClearing=false,bManualCue=false,bHadBloom=false;
    void ShowLight();
    bool bStartPending=false,bTourCampus=false,bOpeningCamera=false,bPreviewCamera=false;
    double TourStart=0,CloudTime=0;
#if WITH_EDITOR
    void Review();
    int32 Frame=0;
    TWeakObjectPtr<ACameraActor> ReviewCamera;
#endif
};
