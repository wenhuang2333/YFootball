#pragma once
#include "CoreMinimal.h"

class UInstancedStaticMeshComponent;
struct FTourFloor;
struct FTourPlace;

// Equipment and walking clearances use the same ground-space transforms.
struct FTrainingStations
{
    static constexpr int32 NumStations = 6;
    void Arrange(AActor& Owner,const FTourFloor& Floor,const FVector& Centre,const FTourPlace& Place);
    void Clear();
    bool Blocks(const FVector& P,double Radius,bool Camera) const;
    bool Approach(int32 Station,FVector& Point,float& Yaw) const;
    static TConstArrayView<const TCHAR*> Names();
    static int32 Shortcut(APlayerController& PC);
#if WITH_EDITOR
    bool Audit(const FTourFloor& Floor,const TCHAR* Venue) const;
#endif
private:
    struct FObstacle
    {
        FVector Base;
        FVector Forward;
        FVector Extent;
        bool Roof = false;
    };
    TMap<FName,TWeakObjectPtr<UInstancedStaticMeshComponent>> Batches;
    TArray<FObstacle> Obstacles;
    FVector Entries[NumStations]{};
    bool Placed[NumStations]{};
};
