#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OutdoorWeather.h"
#include "MatchdayAtmosphere.generated.h"
class UStaticMeshComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UDirectionalLightComponent;
class UExponentialHeightFogComponent;

UENUM(BlueprintType)
enum class EGroundWeather : uint8 { Clear, Wind, Rain, Snow, Overcast };

UCLASS()
class YFOOTBALL2027UNREAL_API AMatchdayAtmosphere : public AActor
{
    GENERATED_BODY()
public:
    AMatchdayAtmosphere();
    void SyncCalendar();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    UFUNCTION(BlueprintCallable, Category="Grounds") void SetWeather(EGroundWeather Mode);
    UFUNCTION(BlueprintCallable, Category="Grounds") void CelebrateGoal();
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Grounds") EGroundWeather Weather = EGroundWeather::Clear;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> RainField;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> SnowField;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UInstancedStaticMeshComponent> Sparks;
    UFUNCTION(BlueprintCallable, Category="Grounds") void SetAttendance(float Ratio);
    UFUNCTION(BlueprintCallable, Category="Grounds") void SetNight(bool Enabled);
    bool IsNight() const { return Night; }
    void SetPitchExposure(float OpenFraction);
    FVector ExteriorMix() const { return Mix; }
    void SetExteriorView(bool Exterior);
    float SurfaceWater() const {return Puddle;}
    float SurfaceSnow() const {return Pack;}
    UPROPERTY(EditAnywhere, Category="Squad") TArray<TObjectPtr<class USkeletalMesh>> PlayerModels;
    // Role first, then tier. Club plates are resolved only for playing teams.
    UPROPERTY(EditAnywhere, Category="Squad") TArray<TObjectPtr<class USkeletalMesh>> MatchGarments;
    UPROPERTY(EditAnywhere, Category="Squad") TArray<TObjectPtr<class UAnimSequence>> MotionLibrary;
    // Soft references keep the full squad selectable without loading every portrait at kick-off.
    UPROPERTY(EditAnywhere, Category="Squad") TArray<TSoftObjectPtr<USkeletalMesh>> StarPortraits;
    void Opening(float Ratio);
private:
    friend class AManchesterLife;
    uint32 WeatherRevision=0;
    void StartFountains(bool bOpening);
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Fans;
    UPROPERTY(Transient) TArray<TObjectPtr<class USpotLightComponent>> Banks;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Lamps;
    bool Night=false;
    float Ceremony=0, Cheer=0;
    void CreateBanks();
    void LightBanks();
    UPROPERTY(Transient) TObjectPtr<class APlayingSurface> Sward;
    void Audit();
#if WITH_EDITOR
    int32 ContactFrames=0;
    bool PitchReview=false;
    void PersonAudit();
    void PitchAudit();
#endif
    int32 TestFrame=0, TestStage=-1;
    bool Season=false, Inspect=false;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Surfaces;
    UPROPERTY(Transient) TObjectPtr<UDirectionalLightComponent> Sun;
    UPROPERTY(Transient) TObjectPtr<UDirectionalLightComponent> Fill;
    float Cloud=0,CloudStart=0;
    float PitchExposure=1.f;
    bool bExteriorView=false;
    void UpdateFall();
    float Puddle=0, Pack=0, WeatherClock=0;
    float AppliedWet=-1.f, AppliedSnow=-1.f, AppliedWind=-1.f;
    void Accumulate(float Seconds);
    float FillPower=1.55f;
    UPROPERTY(Transient) TObjectPtr<UExponentialHeightFogComponent> Mist;
    FVector StartMix = FVector(.06,0,0), Mix = StartMix, Target = StartMix;
    float Fade = 1, Age = -1, SunPower = 5.5f, DryFog = .001f;
    struct FExterior
    {
        TWeakObjectPtr<UMaterialInstanceDynamic> Material;
        OutdoorWeather::Surface Type;
        FLinearColor Base;
        float Roughness;
        bool HasColor;
    };
    TArray<FExterior> Exteriors;
    TWeakObjectPtr<class AFootballMatchManager> ViewManager;
    bool Showcase = false;
    int32 AppliedYear = 0, AppliedDay = 0;
    void ApplySurfaces();
    void ApplyWeather();
    void UpdateBurst(float Dt);
#if WITH_EDITOR
    bool bReview = false;
    int32 ReviewFrame = 0;
    void Review();
#endif
};
