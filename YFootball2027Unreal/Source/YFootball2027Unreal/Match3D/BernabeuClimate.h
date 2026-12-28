#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "BernabeuClimate.generated.h"

UENUM(BlueprintType)
enum class EMadridTime : uint8 { Morning, Noon, Afternoon, Dusk, Night };

UENUM(BlueprintType)
enum class EMadridCelebration : uint8 { Opening, Goal, Trophy };

class ABernabeuClimate;
class ABernabeuShow;
class AFootballMatchManager;
class AMatchdayAtmosphere;
class USpotLightComponent;
class UMaterialInstanceDynamic;
class UInstancedStaticMeshComponent;

// Retain a user's Madrid choices across Madrid stadium/academy streams, never
// through a global CVar or a savegame. The original ground owns its own lights.
UCLASS()
class YFOOTBALL2027UNREAL_API UBernabeuSettings : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    int32 Period=-1, Conditions=-1;
    bool bEffects=true;
    TWeakObjectPtr<ABernabeuClimate> Owner;
};

UCLASS()
class YFOOTBALL2027UNREAL_API ABernabeuClimate : public AActor
{
    GENERATED_BODY()
public:
    ABernabeuClimate();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void Tick(float Dt) override;
    UPROPERTY(EditAnywhere,Category="Madrid") bool bCampus=false;
    UPROPERTY(EditAnywhere,Category="Madrid") TObjectPtr<class UStaticMesh> SkySphere;
    UPROPERTY(EditAnywhere,Category="Madrid") TObjectPtr<class UMaterialInterface> SkyFinish;
    UPROPERTY(EditAnywhere,Category="Madrid") TArray<TObjectPtr<class UStaticMesh>> Pedestrians;
    UPROPERTY(EditAnywhere,Category="Madrid") TObjectPtr<UMaterialInterface> Wardrobe;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="Madrid") EMadridTime Period=EMadridTime::Noon;
    UFUNCTION(BlueprintCallable,Category="Madrid") void SetTimeOfDay(EMadridTime NewPeriod, float BlendSeconds=3.0f);
    UFUNCTION(BlueprintCallable,Category="Madrid") void UseMatchCalendar();
    UFUNCTION(BlueprintCallable,Category="Madrid") void SetFireworksEnabled(bool bEnabled);
    float Evening() const {return Current.Dark;}
    float TrafficRate() const {return Current.Pace;}
    float Footfall() const {return Current.People;}
    void SetRadiance(float Gain,FLinearColor Hue);
private:
    struct FLook
    {
        double Angle=0., Bearing=0.;
        float Power=0, Fill=0, Ambient=0, Dark=0, Lamps=0, Haze=0, Pace=1, People=1;
        FLinearColor Direct,Soft,Zenith,Horizon,Vapour,Mist;
    };
    FLook Current, From, To;
    float Transition=1,Duration=0,Accum=1,Cloud=0,Water=0,Frost=0;
    FVector Last=FVector(-1);
    int32 Day=-1;
    uint8 StartingWeather=0;
    float OldAmbience=1, LastKeyPower=-1;
    bool bStartedNight=false,bNight=false,bOriginalClouds=false,bOwner=false,bLive=false,bManualWeather=false;
    FRotator OldSun,OldFill;
    float OldKeyAngle=0,OldKeyPower=0,OldFillPower=0,OldFogDensity=0;
    FLinearColor OldSunColour,OldFillColour,OldMist;
    FVector ArrivalMix=FVector(-1);
    int32 ArrivalWeather=-1;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Dome;
    UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> SkyComponent;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Finishes;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Ribbons;
    // Indices refer to Finishes, which holds the owning references.
    struct FSurfaceChannel
    {
        TArray<int32> Dest;
        FLinearColor Value=FLinearColor(-1,-1,-1,-1);
    };
    FSurfaceChannel SurfaceChannels[8];
    bool bRoofTracked=false;
    int64 ParamUpdates=0,SurfaceTicks=0;
    void TrackSurface(UMaterialInstanceDynamic* M, UMaterialInterface* Base);
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Clothes;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Readers;
    FLinearColor GateOpenness[7];
    FName GateKeys[7];
    UPROPERTY(Transient) TObjectPtr<UBernabeuSettings> Settings;
    TWeakObjectPtr<class UDirectionalLightComponent> Key, Bounce;
    TWeakObjectPtr<class USkyLightComponent> Ambient;
    TWeakObjectPtr<class UExponentialHeightFogComponent> Fog;
    TWeakObjectPtr<UStaticMeshComponent> CloudSheet;
    TWeakObjectPtr<AMatchdayAtmosphere> Sky;
    TWeakObjectPtr<AFootballMatchManager> Match;
    TWeakObjectPtr<ABernabeuShow> Show;
    struct FStreetLight
    {
        TWeakObjectPtr<USpotLightComponent> Bulb;
        float Power;
    };
    TArray<FStreetLight> Posts;
    void AddLights();
    void TakeLightControl();
    void Restore();
    void SelectPeriod(EMadridTime NewPeriod, float Blend);
    void CalendarTime(bool bInstant);
    void UpdateLight(float Dt);
    void UpdateFinish(float Dt,bool bForce);
    void OverrideWeather(int32 Index);
    void UpdateControls();
    void TogglePanel();
    TSharedPtr<class SWidget> Controls;
    TWeakObjectPtr<class ACameraActor> Lens;
    TWeakObjectPtr<AActor> FormerView;
    TWeakPtr<class SWidget> Hud;
    float FormerOpacity=1.f;
    bool bHudWasVisible=false;
    int32 FocusPoint=0;
    void LookFrom(int32 Choice);
    void SetLens(FVector Eye,FVector Target,float Fov);
    void LeaveLens();
    void SelectControl(int32 Group,int32 Option);
    bool Highlight(int32 Group,int32 Option) const;
    struct FPopulation
    {
        TWeakObjectPtr<UInstancedStaticMeshComponent> Mesh;
        TArray<FTransform> Transforms;
        TArray<float> Data;
    };
    TArray<FPopulation> Crowd;
    double WalkTime=0., Metres=0.;
    float Leaving=0.f;
    bool bStreetDrawn=false;
    int32 VisibleWalkers=0,VisibleParasols=0;
    void SetupCrowd();
    void MoveCrowd(float Dt);
#if WITH_EDITOR
    void Review(float Dt);
    FString ReviewPath;
    int32 AuditFrame=0,EndFrames=0;
#endif
};

UCLASS()
class YFOOTBALL2027UNREAL_API ABernabeuGrove : public AActor
{
    GENERATED_BODY()
public:
    ABernabeuGrove();
    UPROPERTY(VisibleAnywhere) TObjectPtr<class UHierarchicalInstancedStaticMeshComponent> Trees;
};
