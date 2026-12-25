#pragma once
#include "CoreMinimal.h"
#include "SimCore/StrikeAccuracy.h"

struct FFootballPlayerCard;
namespace YFootballStrikeSkills
{
    // Called when a starter, opponent or substitute becomes a match profile.
    void Apply(const FFootballPlayerCard& Card,YSim::FStrikeSkills& Result);
}
