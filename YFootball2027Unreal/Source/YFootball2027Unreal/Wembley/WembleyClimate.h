#pragma once
#include "CoreMinimal.h"
#include "WembleyFrame.h"

class AWembleyLife;
class ULightComponent;
class UExponentialHeightFogComponent;
class USkyLightComponent;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;
class UDirectionalLightComponent;
class USpotLightComponent;

class FWembleyClimate
{
    struct FLook
    {
        FLinearColor Sun, Horizon, Zenith, Haze, Fields, State;
        FVector ToSun=FVector::UpVector;
        float Direct=1, Fill=1, Sky=1, Fog=0, Exposure=0, Scene=0, Crowd=1, Lunar=0;
    };
    struct FLamp
    {
        TWeakObjectPtr<ULightComponent> Lamp;
        float Brightness, DayRatio;
    };
    struct FLeaf { TWeakObjectPtr<UStaticMeshComponent> Component; int32 Index; };
    TWeakObjectPtr<AWembleyLife> Owner;
    TWeakObjectPtr<UDirectionalLightComponent> Key, Fill;
    TWeakObjectPtr<USkyLightComponent> Sky;
    TWeakObjectPtr<UExponentialHeightFogComponent> Haze;
    TWeakObjectPtr<UMaterialInstanceDynamic> Dome;
    TArray<TWeakObjectPtr<UMaterialInstanceDynamic>> Surfaces;
    TArray<TWeakObjectPtr<UMaterialInstanceDynamic>> Accents;
    TArray<FLeaf> Trees;
    TArray<FLamp> Lamps;
    struct FLocalFixture
    {
        TWeakObjectPtr<USpotLightComponent> Light;
        int32 Index=INDEX_NONE;
        float Strength=0;
    };
    TArray<FLocalFixture> LocalPool;
    TArray<int32> VisibleRooms;
    FVector LastSample=FVector(0.,0.,-1.e8);
    float LastDusk=-1;
    TArray<TWeakObjectPtr<UStaticMeshComponent>> Water;
    TArray<TWeakObjectPtr<UMaterialInstanceDynamic>> Drops;
    FLook Current, Start, Target;
    int32 LeafType=-1;
    double CloudTravel=0., DropTravel=0.;
    float Blend=0, Duration=0, LastFlash=-1;
    void Apply(FWembleyFrame& Frame);
    void Illuminate(AWembleyLife& Site);
    void RoomLights(const FWembleyFrame& Frame);
    void Precipitation(AWembleyLife& Site);
    FLook Look(int32 Period,int32 Weather) const;
public:
    void Init(AWembleyLife& Site, FWembleyFrame& Frame);
    void Change(FWembleyFrame& Frame, float Seconds);
    void Update(FWembleyFrame& Frame,float Celebration,int32 Cue);
};
