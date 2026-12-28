#pragma once

#include "CoreMinimal.h"

class AWembleyLife;
class UInstancedStaticMeshComponent;
struct FWembleyFrame;

// One batch per joint mesh. The walk paths, foot plants, contacts and wardrobe
// are independent of the camera. The camera only selects mesh detail / culling.
class FWembleyWalkers
{
public:
    void Init(AWembleyLife& Owner,const FWembleyFrame& Frame);
    void Update(const FWembleyFrame& Frame);
    int32 Count() const { return Active; }

private:
    struct FStep
    {
        FVector Point, Right;
        float Spread;
        float SlopeX=0.f; // world dZ/dX, unchanged by doubling back on a ramp
    };
    struct FLoop
    {
        TArray<FStep> Feet;
        float Pace=1.9f;
        int32 DriftCycles=1;
        bool bOutside=false;
        bool bNarrow=false;
        bool bStation=false;
    };
    struct FPed
    {
        int32 Path, Head, Coat;
        double Offset, Phase;
        float Rank, Scale, Side, Distance, Tone, Umbrella;
        FLinearColor Cloth, Denim, Canopy;
    };
    struct FBatch
    {
        TWeakObjectPtr<UInstancedStaticMeshComponent> Mesh;
        // Packed instance numbers shift on wardrobe, distance or visibility
        // changes. Remember which visitor and limb occupied each slot.
        TArray<int32> Ids, OldIds;
        TArray<FTransform> Transforms, Last, Aligned;
        TArray<float> Swatches, OldSwatches;
    };
    TArray<FLoop> Routes;
    TArray<FPed> Visitors;
    TArray<FBatch> Parts;
    int32 Active=0;
    void RoutesAndVisitors(bool bPark,bool bRail);
};
