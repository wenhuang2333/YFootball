#pragma once
#include "CoreMinimal.h"
struct FWembleyFrame;
class AWembleyLife;
class ACameraActor;
struct FWembleyReview
{
    bool bRunning=false;
#if !UE_BUILD_SHIPPING
    struct FTake
    {
        FString Name;
        FVector Eye,Look;
        float Lens;
        int32 Period,Weather,Cue,Frames,Warmup,Every,Start,Fade;
        bool bMove=false;
        FVector EndEye=FVector::ZeroVector,EndLook=FVector::ZeroVector;
    };
    TArray<FTake> Takes;
    TWeakObjectPtr<ACameraActor> Camera;
    FString Folder;
    int32 Index=0,Frame=0,Requests=0,Tail=0;
    bool bStarted=false;
    void Init(AWembleyLife& Owner);
    void Prepare(AWembleyLife& Owner, FWembleyFrame& State);
    void Complete(AWembleyLife& Owner, const FWembleyFrame& State,int32 People,int32 Cars,int32 Fans,int32 Sparks);
#endif
};
