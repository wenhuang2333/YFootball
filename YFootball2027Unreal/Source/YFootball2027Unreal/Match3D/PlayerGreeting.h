#pragma once
#include "PlayerMotionBank.h"

// Two performers share the authored stage origin. Root translations are
// in stage cm and the arm endpoints are in unscaled component coordinates.
struct FPlayerGreetingPose
{
    FVector Root=FVector::ZeroVector;
    FVector Elbow=FVector::ZeroVector;
    FVector Hand=FVector::ZeroVector;
    FQuat Roll=FQuat::Identity;
    bool Active=false;
    bool Write(const FFootballRigBinding& Rig,bool Mirror,TArray<FTransform>& Bones) const;
};

struct FPlayerGreeting
{
    const FFootballRigBinding* Rig=nullptr;
    FPlayerProportions Body;
    double Scale=1.;
    FPlayerGreetingPose Goal;
    // No gameplay actor, capsule, decision, animation clock or world transform is moved.
    static bool Pair(FPlayerGreeting (&Actors)[2],float Frame,bool Mirror);
};
