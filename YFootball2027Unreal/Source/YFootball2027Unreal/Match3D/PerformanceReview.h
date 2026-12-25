#pragma once
#include "CoreMinimal.h"
#if WITH_EDITOR
void ReviewPerformance(UWorld* World,APlayerController* PC,int32 Frame);
#endif
#if WITH_EDITOR
void ReviewLiveAthletes(class AFootballMatchManager* Manager,APlayerController* PC,int32 Frame,int32 Weather);
#endif
