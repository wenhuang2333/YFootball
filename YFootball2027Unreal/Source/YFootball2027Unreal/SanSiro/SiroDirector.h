#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SanSiro/SiroFireworks.h"
#include "SiroDirector.generated.h"

class ASiroFlow;
class ASupporterSection;
class ACameraActor;
class UDirectionalLightComponent;
class UExponentialHeightFogComponent;
class ULightComponent;
class USkyLightComponent;
class UMaterialInstanceDynamic;
class APostProcessVolume;
struct FSiroReview;
struct FSiroLinea;
struct FSiroPractice;
struct FSiroTifo;
class SWidget;

UENUM(BlueprintType)
enum class ESiroTime : uint8 { Morning, Noon, Afternoon, Dusk, Night };
UENUM(BlueprintType)
enum class ESiroWeather : uint8 { Clear, Wind, Overcast, Rain, Snow, AfterRain, Mist };

USTRUCT(BlueprintType)
struct FSiroHour
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) float Altitude=30;
    UPROPERTY(EditAnywhere) float Azimuth=220;
    UPROPERTY(EditAnywhere) float SunPower=4;
    UPROPERTY(EditAnywhere) float FillPower=.50f;
    UPROPERTY(EditAnywhere) float SkyPower=.83f;
    UPROPERTY(EditAnywhere) float Exposure=1.7f;
    UPROPERTY(EditAnywhere) float Night=0;
    UPROPERTY(EditAnywhere) float Fog=.003f;
    UPROPERTY(EditAnywhere) float Demand=.7f;
    UPROPERTY(EditAnywhere) FLinearColor Sun=FLinearColor::White;
    UPROPERTY(EditAnywhere) FLinearColor Ambient=FLinearColor::White;
    UPROPERTY(EditAnywhere) FLinearColor Zenith=FLinearColor::Blue;
    UPROPERTY(EditAnywhere) FLinearColor Horizon=FLinearColor::White;
    UPROPERTY(EditAnywhere) FLinearColor Sunlit=FLinearColor::White;
    UPROPERTY(EditAnywhere) FLinearColor Shade=FLinearColor::Gray;
};

USTRUCT(BlueprintType)
struct FSiroSky
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) float Wind=.12f;
    UPROPERTY(EditAnywhere) float Wet=0;
    UPROPERTY(EditAnywhere) float Snow=0;
    UPROPERTY(EditAnywhere) float Cover=.17f;
    UPROPERTY(EditAnywhere) float Rain=0;
    UPROPERTY(EditAnywhere) float Mist=0;
};

/** All references and material changes are scoped to the owning Milan exhibition level. */
UCLASS(Blueprintable)
class YFOOTBALL2027UNREAL_API ASiroDirector : public AActor
{
    GENERATED_BODY()
public:
    ASiroDirector();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type Why) override;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="San Siro") ESiroTime TimeOfDay=ESiroTime::Afternoon;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="San Siro") ESiroWeather Weather=ESiroWeather::Clear;
    UPROPERTY(EditAnywhere, Category="San Siro") int32 SiteIndex=0;
    UPROPERTY(EditAnywhere, Category="San Siro") TArray<FSiroHour> Hours;
    UPROPERTY(EditAnywhere, Category="San Siro") TArray<FSiroSky> Weathers;
    UPROPERTY(EditAnywhere, Category="San Siro") bool bTourKeys=true;
    UPROPERTY(EditAnywhere, Category="San Siro") TArray<TObjectPtr<ACameraActor>> TourStops;
    UPROPERTY(EditAnywhere, Category="San Siro") TObjectPtr<UStaticMesh> RainMesh;
    UPROPERTY(EditAnywhere, Category="San Siro") TObjectPtr<UStaticMesh> SnowMesh;
    UPROPERTY(EditAnywhere, Category="San Siro") TObjectPtr<UMaterialInterface> RainMaterial;
    UPROPERTY(EditAnywhere, Category="San Siro") TObjectPtr<UMaterialInterface> SnowMaterial;
    UFUNCTION(BlueprintCallable,Category="San Siro") void SetScene(ESiroTime NewTime, ESiroWeather NewWeather, float Seconds=3.f);
    UFUNCTION(BlueprintCallable,Category="San Siro") void SetTimeOfDay(ESiroTime NewTime,float Seconds=3.f);
    /** A single accelerated day in the current weather. Any manual time or weather request takes over. */
    UFUNCTION(BlueprintCallable,Category="San Siro") void PlayDayTour(float SecondsPerPeriod=5.f);
    UFUNCTION(BlueprintCallable,Category="San Siro") void SetWeather(ESiroWeather NewWeather,float Seconds=4.f);
    UFUNCTION(BlueprintCallable,Category="San Siro") void Celebrate(ESiroCue Cue,int32 Seed=54);
    UFUNCTION(BlueprintCallable,Category="San Siro") void EndCelebration();
    /** Optional manual terrace display. Independent from the fixture and fireworks. */
    UFUNCTION(BlueprintCallable,Category="San Siro") void SetTifo(bool bRaise);
    /** -1 restores arrival rhythm for the time of day. 0 is empty. 1 fills all allocated seats. */
    UFUNCTION(BlueprintCallable,Category="San Siro") void SetOccupancy(float Ratio=-1.f);
    UFUNCTION(BlueprintCallable,Category="San Siro") void TourCamera(int32 Index);

private:
    UPROPERTY(Transient) TObjectPtr<UDirectionalLightComponent> Sun;
    UPROPERTY(Transient) TObjectPtr<UDirectionalLightComponent> Fill;
    UPROPERTY(Transient) TObjectPtr<USkyLightComponent> Sky;
    UPROPERTY(Transient) TObjectPtr<UExponentialHeightFogComponent> Fog;
    UPROPERTY(Transient) TObjectPtr<APostProcessVolume> Exposure;
    UPROPERTY(Transient) TObjectPtr<ASiroFlow> Traffic;
    UPROPERTY(Transient) TObjectPtr<ASiroFireworks> Fireworks;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Dome;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Facings;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Trees;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Fans;
    UPROPERTY(Transient) TArray<TObjectPtr<ULightComponent>> Spots;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Drops;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Fall;
    TArray<float> Power;
    TArray<uint8> LightType;
    TArray<TWeakObjectPtr<ASupporterSection>> Banks;
    float FixedOccupancy=-1.f;
    int32 RefreshBank=-1,DisplayedTime=-1;
    void UpdateGates();
    FSiroHour Now,FromHour;
    FSiroSky Air,FromSky;
    float Elapsed=0,Duration=0,CloudClock=39,Cheer=0,CheerTime=0,CheerStrength=0;
    int32 TourIndex=-1;
    int32 DayCursor=-1;
    float PeriodSeconds=5.f,DayCountdown=0.f;
    void AdvanceDayTour(float Dt);
    float Dial=940.f,FromDial=940.f,TargetDial=940.f;
    TArray<TWeakObjectPtr<AActor>> ClockHands;
    void UpdateDials(float Ratio);
    TSharedPtr<FSiroLinea> Tram;
    TSharedPtr<FSiroPractice> Practice;
    TSharedPtr<FSiroTifo> Tifo;
    TSharedPtr<SWidget> Guide;
    void Ride(APlayerController* PC);
    bool bLaunch=false,bTourReady=false;
    void ShowGuide(bool bShow);
    void LaunchTour(APlayerController* PC);
    bool bReady=false;
    FIntVector LastCell=FIntVector(INT32_MAX,0,0);
    void ReadTourInput(APlayerController* PC);
    void Apply(float Alpha);
    void BuildWeather();
    void FallAround(const FVector& Origin);
    void Crowd(float Seconds);
#if WITH_EDITOR
    TSharedPtr<FSiroReview> Review;
    void LoadReview();
    void Capture(APlayerController* PC);
#endif
};
