#pragma once
#include "CoreMinimal.h"
class AWembleyLife;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
struct FWembleyFrame;

class FWembleySward
{
    struct FSection
    {
        TWeakObjectPtr<UInstancedStaticMeshComponent> Grass,Snow;
        TWeakObjectPtr<UMaterialInstanceDynamic> Blade,Crust;
        FVector Centre;
        bool bIndoor=false;
    };
    TArray<FSection> Grounds;
    TWeakObjectPtr<AWembleyLife> Owner;
    TArray<FTransform> Tiles,Blankets;
    void Add(FSection& Patch);
    float LastRain=-1,LastSnow=-1,LastWind=-1;
public:
    void Init(AWembleyLife& Owner,const FWembleyFrame& Frame);
    void Update(const FWembleyFrame& Frame);
};
