#pragma once
#include "CoreMinimal.h"

class AWembleyLife;
struct FWembleyFrame;
struct FWembleyRailState;

// A single local service in the Wembley show map. No level travel, simulation
// clock, roster or shared transport subsystem is required.
class FWembleyRail
{
public:
    void Init(AWembleyLife& Site,const FWembleyFrame& Frame);
    void Update(const FWembleyFrame& Frame);
private:
    TSharedPtr<FWembleyRailState> State;
};
