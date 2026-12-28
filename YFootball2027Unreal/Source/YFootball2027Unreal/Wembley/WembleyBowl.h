#pragma once

#include "CoreMinimal.h"

class AWembleyLife;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
struct FWembleyFrame;

class FWembleyBowl
{
public:
    void Init(AWembleyLife& Owner,const FWembleyFrame& Frame);
    void Update(const FWembleyFrame& Frame);
    void Celebrate(int32 Cue);
    int32 Count() const { return Occupied; }

private:
    struct FBank
    {
        TWeakObjectPtr<UInstancedStaticMeshComponent> Mesh;
        float Admission=0;
        int32 Tickets=0;
    };
    TArray<FBank> Banks;
    TArray<TWeakObjectPtr<UMaterialInstanceDynamic>> Finishes;
    double Clock=0,Start=0;
    int32 Event=0,Occupied=0;
    float PreviousAttendance=-1.f;
    bool bInside=false;
};
