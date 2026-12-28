#pragma once

#include "CoreMinimal.h"

class AWembleyLife;
struct FWembleyFrame;
struct FWembleyMotorPool;

/** Closed left-hand routes with separate components for the two Matchday meshes. */
class FWembleyTraffic
{
public:
    void Init(AWembleyLife& Owner, const FWembleyFrame& Frame);
    void Update(const FWembleyFrame& Frame);
    int32 Count() const;

private:
    TSharedPtr<FWembleyMotorPool> MotorPool;
};
