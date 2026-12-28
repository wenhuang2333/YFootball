#pragma once
#include "CoreMinimal.h"

class AWembleyLife;
struct FWembleyFrame;
struct FWembleyTrainingState;

// The park only owns preview participants. This is never a roster or a match.
class FWembleyTraining
{
public:
    void Init(AWembleyLife& Site,const FWembleyFrame& Frame);
    void Update(const FWembleyFrame& Frame);
    int32 Count() const;
private:
    TSharedPtr<FWembleyTrainingState> State;
};
