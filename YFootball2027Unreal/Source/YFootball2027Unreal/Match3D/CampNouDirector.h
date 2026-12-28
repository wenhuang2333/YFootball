#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ProceduralMeshComponent.h"
#include "CampNouFireworks.h"
#include "CampNouDirector.generated.h"

class ACampNouStreet;
class ACampNouFans;
class AFootballMatchManager;
class UDirectionalLightComponent;
class UExponentialHeightFogComponent;
class USkyLightComponent;
class ULightComponent;
class UMaterialInstanceDynamic;
class UProceduralMeshComponent;

UENUM(BlueprintType)
enum class ECNHour : uint8 { Morning, Noon, Afternoon, Dusk, Night };

UENUM(BlueprintType)
enum class ECNSky : uint8 { Clear, Cloudy, Wind, Rain, AfterRain, Snow };

/** The director only owns components tagged by the Camp Nou assembly.
 * A streamed venue never searches for or modifies another venue's materials and lights.
 */
UCLASS()
class YFOOTBALL2027UNREAL_API ACampNouDirector : public AActor
{
    GENERATED_BODY()
public:
    ACampNouDirector();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

    UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Camp Nou") bool bAcademy=false;
    UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Camp Nou") bool bSharedHost=false;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Camp Nou") bool bImportantFixture=false;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Camp Nou") bool bGoalFireworks=true;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Camp Nou") bool bAllowShows=true;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Camp Nou") bool bFollowMatchWeather=true;
    UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Camp Nou") ECNHour Hour=ECNHour::Afternoon;
    UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Camp Nou") ECNSky Weather=ECNSky::Clear;
    UPROPERTY(EditAnywhere,Category="Camp Nou") TObjectPtr<UMaterialInterface> RainMaterial;
    UPROPERTY(EditAnywhere,Category="Camp Nou") TObjectPtr<UMaterialInterface> SnowMaterial;
    UFUNCTION(BlueprintCallable,Category="Camp Nou|Weather")
    void SetConditions(ECNHour NewHour,ECNSky NewWeather,float TransitionSeconds=4.f);
    UFUNCTION(BlueprintCallable,Category="Camp Nou|Events")
    void StartOpening();
    UFUNCTION(BlueprintCallable,Category="Camp Nou|Events")
    void GoalCelebration();
    UFUNCTION(BlueprintCallable,Category="Camp Nou|Events")
    void PresentTrophy();
    UFUNCTION(BlueprintCallable,Category="Camp Nou|Events")
    void StopShow();
    UFUNCTION(BlueprintCallable,Category="Camp Nou|Events")
    void SetMatchScore(int32 HomeGoals,int32 AwayGoals,int32 ClockSeconds);
    UFUNCTION(BlueprintCallable,Category="Camp Nou|Review")
    void PreviewScene(ECNHour NewHour,ECNSky NewWeather);
    UFUNCTION(BlueprintCallable,Category="Camp Nou|Review")
    void SelectView(int32 Index);

private:
    struct FEnv
    {
        FLinearColor Zenith,Horizon,Solar,Tone,FillTint,Fog;
        FVector SunDir=FVector::UpVector;
        float Lux=0.f,Fill=0.f,Sky=0.f,Mist=0.f,Night=0.f,Cloud=0.f,Warm=0.f,Storm=0.f;
        float Rain=0.f,Wind=0.f,Wet=0.f,Snow=0.f,Pack=0.f,Flood=0.f,Bias=0.f;
    };
    FEnv State,Target,Previous;
    static FEnv MakeSky(ECNHour Time,ECNSky Sky);
    static FEnv Blend(const FEnv& A,const FEnv& B,float T);
    void Discover();
    void RenderEnvironment();
    void AnimateFall(float Dt);
    void Events(float Dt);
    void Effect(ECNShowCue Cue);
    void SyncRibbons();
    void ReadControls();
    void FindViews();
    void Focus(const FVector& Position,const FVector& TargetPoint,float Fov);
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Dome;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Surfaces;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Civic;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Ribbons;
    UPROPERTY(VisibleAnywhere,Category="Camp Nou") TObjectPtr<UProceduralMeshComponent> Drops;
    UPROPERTY(VisibleAnywhere,Category="Camp Nou") TObjectPtr<UProceduralMeshComponent> Flakes;
    TWeakObjectPtr<UDirectionalLightComponent> SunLight,FillLight;
    TWeakObjectPtr<USkyLightComponent> SkyLight;
    TWeakObjectPtr<UExponentialHeightFogComponent> FogLayer;
    TWeakObjectPtr<class APostProcessVolume> Grade;
    struct FFixture
    {
        TWeakObjectPtr<ULightComponent> Light;
        float Value=0.f;
        bool bMatch=false,bIndoor=false,bSeats=false,bCounter=false;
    };
    TArray<FFixture> Fixtures;
    TWeakObjectPtr<ACampNouStreet> Street;
    TWeakObjectPtr<ACampNouFans> Fans;
    TWeakObjectPtr<ACampNouFireworks> Show;
    TWeakObjectPtr<AFootballMatchManager> Match;
    TWeakObjectPtr<class AMatchdayAtmosphere> HostWeather;
    TWeakObjectPtr<class ACameraActor> ReviewCamera;
    struct FPhoto {FString Name;FVector Pos;FRotator Rot;float Angle;};
    TArray<FPhoto> Views;
    float Fade=1.f,Duration=1.f,TraceAge=0.f,TimeSinceScore=0.f,Dirty=0.f;
    ECNShowCue CurrentCue=ECNShowCue::Opening;
    bool bRibbonRunning=false;
    FVector2D Drift=FVector2D::ZeroVector;
    double LocalTime=0.,AirTravel=0.;
    int32 ViewIndex=-1,ScoreTotal=-1,MatchSeconds=-1,LastClimate=-1;
    bool bLive=false,bReady=false,bWasMatch=false,bPreview=false,bWasVisible=false;
    struct FPrecipBatch
    {
        TArray<FVector> V,N;
        TArray<FVector2D> UV;
        TArray<int32> I;
        TArray<FProcMeshTangent> Tangents;
        TArray<FColor> Color;
    };
    TSharedPtr<FPrecipBatch> Streaks,Crystals;
#if WITH_EDITOR
    void PrepareAudit();
    bool bFixtureAudit=false;
    int32 FixtureFrame=0;
    void AdvanceFixture();
    void AdvanceAudit();
    struct FCapture
    {
        FString Camera,Name,Cue;
        int32 Frame=0,Hour=0,Sky=0,FadeFrames=0;
        bool bSnap=false;
        float Seek=-1.f;
    };
    TArray<FCapture> Shots;
    int32 FrameNumber=0,ShotCount=0,Finish=0;
    FString AuditFolder;
#endif
};
