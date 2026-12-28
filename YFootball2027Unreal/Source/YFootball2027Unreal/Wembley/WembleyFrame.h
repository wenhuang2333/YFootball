#pragma once
#include "CoreMinimal.h"

struct FWembleyFrame
{
    // Local time since activation, world-space camera in UE cm. Weather channels are 0..1.
    double Time=0;
    float Dt=0, Night=0, Rain=0, Snow=0, Wind=0, Clouds=0, Wet=0, Crowd=1;
    FVector Eye=FVector::ZeroVector;
    FVector WindDir=FVector(0.85,0.5268,0);
    int32 Period=1; // morning, noon, afternoon, dusk, night
    int32 Weather=0; // clear, overcast, wind, rain, snow
    bool bPark=false;
    int32 Athletes=0;
    float SolarAltitude=0, DayWeight=0, MoonWeight=0;
};
