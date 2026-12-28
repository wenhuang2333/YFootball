#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RioMatchday.generated.h"

class ARioTraffic;
class ARioFireworks;
class ARioProcession;
class AFootballMatchManager;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMeshComponent;
class UInstancedStaticMeshComponent;
class USkyLightComponent;
class UDirectionalLightComponent;
class UExponentialHeightFogComponent;
class APostProcessVolume;
class ULightComponent;
class ACameraActor;

UENUM(BlueprintType)
enum class ERioPeriod : uint8 { Morning, Noon, Afternoon, Dusk, Night };

UENUM(BlueprintType)
enum class ERioWeather : uint8 { Clear, Overcast, Wind, Rain, AfterRain, Snow };

UENUM(BlueprintType)
enum class ERioCelebration : uint8 { Opening, Goal, Trophy };

USTRUCT(BlueprintType)
struct FRioDaylight
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, Category="Rio") TMap<FName,float> Values;
    UPROPERTY(EditAnywhere, Category="Rio") TMap<FName,FLinearColor> Colours;
};

// Owns only lights and materials carrying Rio tags. In the streaming layer,
// the stadium borrows the host's lighting; no host actors are hidden or rewritten.
UCLASS()
class YFOOTBALL2027UNREAL_API ARioMatchday : public AActor
{
    GENERATED_BODY()
public:
    ARioMatchday();
    virtual void BeginPlay() override;
    virtual void Tick(float Seconds) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Rio|Environment")
    ERioPeriod Period=ERioPeriod::Noon;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Rio|Environment")
    ERioWeather Weather=ERioWeather::Clear;
    UPROPERTY(EditAnywhere, Category="Rio|Environment")
    TArray<FRioDaylight> Presets;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Rio|Environment")
    TObjectPtr<UInstancedStaticMeshComponent> RainCells;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Rio|Environment")
    TObjectPtr<UInstancedStaticMeshComponent> SnowCells;
    /** Dry, wind, rain and snow materials on the original OT foliage. */
    UPROPERTY(EditAnywhere, Category="Rio|Environment")
    TArray<TObjectPtr<UMaterialInterface>> Leaves;
    UPROPERTY(EditAnywhere, Category="Rio|Environment")
    TArray<TObjectPtr<UMaterialInterface>> WetFinishes;
    /** Automatically celebrate a featured kick-off and score increments. Never infer a championship from a whistle. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Rio|Events")
    bool bFeaturedFixture=false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Rio|Events")
    bool bFireworksEnabled=true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Rio|Events")
    bool bCelebrateGoals=true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Rio|Events")
    bool bFollowHostWeather=true;
    UPROPERTY(Transient, VisibleInstanceOnly, BlueprintReadOnly, Category="Rio|Events")
    TObjectPtr<ARioFireworks> Display;
    UFUNCTION(BlueprintCallable,Category="Rio|Environment")
    void SetConditions(ERioPeriod NewPeriod, ERioWeather NewWeather, float BlendSeconds=2.f);
    /** Read the interpolated state for optional local equipment in this level. */
    const FRioDaylight& GetLightingState() const { return Current; }
    UFUNCTION(BlueprintCallable,Category="Rio|Events")
    bool Celebrate(ERioCelebration Event);
    UFUNCTION(BlueprintCallable,Category="Rio|Events")
    void StopCelebration();
    /** Send only from the trophy presentation. Repeating a ceremony id is harmless. */
    UFUNCTION(BlueprintCallable,Category="Rio|Events")
    bool PresentTrophy(FName CeremonyId);
    UFUNCTION(BlueprintCallable,Category="Rio|Events")
    void SetFeaturedFixture(bool bEnabled);
    UFUNCTION(BlueprintCallable,Category="Rio|Events")
    void SetScore(int32 HomeGoals,int32 AwayGoals,bool bAnimate);
private:
    UPROPERTY(Transient) TObjectPtr<ARioTraffic> Traffic;
    UPROPERTY(Transient) TObjectPtr<ARioProcession> Procession;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Surface;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Dome;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Fabric;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Fans;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Fall;
    UPROPERTY(Transient) TObjectPtr<UDirectionalLightComponent> Sun;
    UPROPERTY(Transient) TObjectPtr<UDirectionalLightComponent> Fill;
    UPROPERTY(Transient) TObjectPtr<USkyLightComponent> Sky;
    UPROPERTY(Transient) TObjectPtr<UExponentialHeightFogComponent> Haze;
    UPROPERTY(Transient) TObjectPtr<APostProcessVolume> Exposure;
    TWeakObjectPtr<AFootballMatchManager> Match;
    TWeakObjectPtr<class AMatchdayAtmosphere> Host;
    struct FLamp { TWeakObjectPtr<ULightComponent> Component; float Power; bool Stadium; bool Tier; };
    struct FPart { TWeakObjectPtr<UStaticMeshComponent> Part; TWeakObjectPtr<UMaterialInterface> Dry; int32 Slot; int32 Style; };
    TArray<FLamp> Banks;
    TArray<FPart> Landscape;
    FRioDaylight Start,Current;
    FName LastTrophy;
    int32 ScoreA=0,ScoreB=0,LastClimate=-1,LastFinish=-1,LastHost=-1;
    float Age=0,Duration=0,Refresh=0,Capture=0,Flash=0,Cheer=0,CheerSpan=0,Envelope=0;
    double WindOffset=0.;
    float PreviousWind=-1.f;
    bool bLive=false,bReady=false,bSynced=false,bHostNight=false;
    ERioCelebration Cue=ERioCelebration::Opening;
    void Bind();
    void UpdateLights(bool bRecapture);
    void UpdateEffects();
    void MatchEvents();
    void Animate(float Seconds);
#if WITH_EDITOR
    bool bReel=false,bExplore=false;
    TWeakObjectPtr<ACameraActor> Inspect;
    TWeakObjectPtr<class ARioMetro> TourTrain;
    FTransform LastCarriage=FTransform::Identity;
    bool bInSaloon=false;
    int32 InspectFrame=0,InspectIndex=0,InspectHold=0,ExploreIndex=-1;
    FString ReelName,InspectPath;
    struct FReviewFrame
    {
        FString File,Command; int32 At=0,Day=0,Mode=0;
        FVector Eye=FVector::ZeroVector,Target=FVector::ZeroVector;
        float Fov=60,Blend=0;
    };
    TArray<FReviewFrame> Schedule;
    void InitReview();
    void Review(float Dt);
#endif
};
