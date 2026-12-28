#pragma once
#include "Munich/MunichEnvironment.h"
#include "MunichMatchday.generated.h"

class UMaterialParameterCollection;
class APostProcessVolume;
class ACameraActor;

USTRUCT(BlueprintType)
struct FMunichFixture
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, Category="Light") TObjectPtr<AActor> Lamp;
    UPROPERTY(EditAnywhere, Category="Light") float Output = 0;
    UPROPERTY(EditAnywhere, Category="Light") float Day = 0;
    UPROPERTY(EditAnywhere, Category="Light") bool bPitch = false;
};

/** Only instantiated in /Game/MunichArena/L_MunichArena_Live. No match or menu dependencies. */
UCLASS(BlueprintType)
class YFOOTBALL2027UNREAL_API AMunichMatchday : public AActor
{
    GENERATED_BODY()
public:
    AMunichMatchday();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
#if WITH_EDITOR
    virtual bool ShouldTickIfViewportsOnly() const override;
#endif
    UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Munich|Scene") EMunichTime Period = EMunichTime::Dusk;
    UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Munich|Scene") EMunichWeather Weather = EMunichWeather::Clear;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Munich|Scene",meta=(ClampMin=0,ClampMax=1)) float PedestrianDensity = 1.f;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Munich|Scene",meta=(ClampMin=0,ClampMax=1)) float TrafficDensity = 1.f;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Munich|Scene",meta=(ClampMin=0,ClampMax=1)) float Attendance = .88f;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Munich|Scene") bool bDeparting = false;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Munich|Scene") bool bPreviewKeys = true;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Munich|Scene") bool bNaturalFlow = true;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Munich|Scene",meta=(ClampMin=0)) float StartSeconds = 11.f;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Transient,Category="Munich|Show") EMunichCue ActiveCue = EMunichCue::None;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Transient,Category="Munich|Show") float Elapsed = -1.f;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Transient,Category="Munich|Show") int32 ShowCount = 0;

    UFUNCTION(BlueprintCallable,Category="Munich|Scene") void SetEnvironment(EMunichTime TimeOfDay, EMunichWeather Conditions);
    UFUNCTION(BlueprintCallable,Category="Munich|Scene") void SetFlow(float Pedestrians, float Vehicles, float Seats, bool Departing);
    UFUNCTION(BlueprintCallable,Category="Munich|Show") void PlayFireworks(EMunichCue Programme);
    UFUNCTION(BlueprintPure,Category="Munich|Show") static float ProgrammeDuration(EMunichCue Programme);
    UFUNCTION(BlueprintCallable,CallInEditor,Category="Munich|Show") void StopFireworks();
    UFUNCTION(BlueprintCallable,CallInEditor,Category="Munich|Show") void Opening();
    UFUNCTION(BlueprintCallable,CallInEditor,Category="Munich|Show") void Goal();
    UFUNCTION(BlueprintCallable,CallInEditor,Category="Munich|Show") void Trophy();
    UFUNCTION(CallInEditor,Category="Munich|Scene") void ApplyScene();
    UFUNCTION(CallInEditor,Category="Munich|Scene") void TogglePreview();
    UFUNCTION(BlueprintCallable,Category="Munich|Review") void SampleAt(double Seconds, EMunichCue Programme, float AtCueSeconds);
    UFUNCTION(BlueprintCallable,Category="Munich|Review") void StepScene(float Interval);
    UFUNCTION(BlueprintCallable,Category="Munich|Review") void ReviewPosition(FVector Position);
    UFUNCTION(BlueprintCallable,Category="Munich|Review") void CycleCamera();

    UPROPERTY(EditInstanceOnly,Category="Munich|Rig") TObjectPtr<UMaterialParameterCollection> Parameters;
    /** Optional local grass treatment, kept separate from the original material collections. */
    UPROPERTY(EditInstanceOnly,Category="Munich|Rig") TObjectPtr<UMaterialParameterCollection> TurfParameters;
    UPROPERTY(VisibleInstanceOnly,BlueprintReadOnly,Transient,Category="Munich|Show") float TurfPress = 0.f;
    UPROPERTY(EditInstanceOnly,Category="Munich|Rig") TObjectPtr<AActor> Sun;
    UPROPERTY(EditInstanceOnly,Category="Munich|Rig") TObjectPtr<AActor> Fill;
    UPROPERTY(EditInstanceOnly,Category="Munich|Rig") TObjectPtr<AActor> Sky;
    UPROPERTY(EditInstanceOnly,Category="Munich|Rig") TObjectPtr<AActor> Haze;
    UPROPERTY(EditInstanceOnly,Category="Munich|Rig") TObjectPtr<AActor> HillRotor;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Transient,Category="Munich|Scene") double RotorRPM = 0.;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Transient,Category="Munich|Scene") double RotorPhase = 0.;
    UPROPERTY(EditInstanceOnly,Category="Munich|Rig") TObjectPtr<APostProcessVolume> Exposure;
    UPROPERTY(EditInstanceOnly,Category="Munich|Rig") TArray<FMunichFixture> Fixtures;
    UPROPERTY(EditInstanceOnly,Category="Munich|Rig") TArray<TObjectPtr<AMunichLayer>> SceneLayers;
    UPROPERTY(EditInstanceOnly,Category="Munich|Rig") TArray<TObjectPtr<ACameraActor>> Views;
    UPROPERTY(EditInstanceOnly,Category="Munich|Rig") TArray<TObjectPtr<AActor>> Trees;
    UPROPERTY(EditInstanceOnly,Category="Munich|Rig") TArray<TObjectPtr<UMaterialInterface>> Leaves;
private:
    float PressPhase = 0.f;
    FMunichFrame Frame;
    int32 SelectedCamera = -1;
    bool bPreview = false;
    bool bAutoStop = false;
    bool bReady = false;
    void ClearCue();
    void RefreshLights();
    void Publish(float Dt, bool bReset=false);
    void CheckShortcuts();
    void SelectPreviewCamera(int32 Index);
    void FlyFromView();
    bool bPreviewPaused = false;
    bool bStartOnView = false;
#if WITH_EDITOR
    void ReviewTick();
    void VerifyPreviewControls();
    int32 ProbeStep = -1;
    bool bInputPassed = true;
    int32 ReviewStep = -1;
    int32 ReviewShot = 0;
    bool bReviewProfile = false;
#endif
};
