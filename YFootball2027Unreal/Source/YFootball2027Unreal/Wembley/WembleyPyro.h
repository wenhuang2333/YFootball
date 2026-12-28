#pragma once

#include "CoreMinimal.h"

class AWembleyLife;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class UProceduralMeshComponent;
struct FWembleyFrame;

// Transient in-world show for the Wembley bowl. Its owner registers the
// components and retains the two material assets. No match or camera state.
class FWembleyPyro
{
public:
    void Init(AWembleyLife& Owner, const FWembleyFrame& Frame);
    void Update(const FWembleyFrame& Frame);
    void Play(int32 Cue);   // 1 opening, 2 goal, 3 trophy. Re-cue from the start.
    void Stop();
    bool IsActive() const { return bPlaying; }
    int32 Count() const { return LiveCount; }
    // 0..1 envelope shared with architectural reflection accents after Update.
    float Pulse() const { return FlashLevel; }

private:
    struct FFlash
    {
        FVector Centre;
        FLinearColor Tint;
        float Time;
        float Power;
        float Decay;
    };

    void Build(int32 Cue);
    TWeakObjectPtr<UProceduralMeshComponent> Emitter;
    TWeakObjectPtr<UMaterialInstanceDynamic> Sparks;
    TWeakObjectPtr<UMaterialInstanceDynamic> Smoke;
    TWeakObjectPtr<UPointLightComponent> Reflections[3];
    TArray<FFlash> Flashes;
    TArray<float> Births;
    TArray<float> Deaths;
    double Clock=0;
    double CueStart=0;
    float Length=0;
    float FlashLevel=0;
    int32 CachedCue=0;
    int32 LiveCount=0;
    bool bPlaying=false;
};
