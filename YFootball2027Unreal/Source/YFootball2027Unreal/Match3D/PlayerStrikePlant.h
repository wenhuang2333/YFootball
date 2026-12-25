#pragma once
// Only the displayed body pivots. The simulation's player and ball stay at the measured
// positions and the accuracy calculation is independent of camera, LOD and framerate.
#include "SimCore/StrikeAccuracy.h"
#include <algorithm>
#include <cmath>

struct FPlayerStrikePlant
{
    using Technique=YSim::EStrikeTechnique;
    using Family=YSim::EStrikeFamily;
    Technique Approach=Technique::Auto;
    int LastTicks=0;
    float Initial=0.f,Target=0.f;
    static float ClampUnit(float V){return std::clamp(V,0.f,1.f);}
    static float Ease(float V){V=ClampUnit(V);return V*V*(3.f-2.f*V);}
    static float Short(float Angle){return std::remainder(Angle,360.f);}
    static bool GroundFall(Technique T)
    {
        return T==Technique::SlideShot || T==Technique::Scorpion || T==Technique::Bicycle || T==Technique::DiveHead;
    }
    static float Bearing(Technique T,bool Left)
    {
        return YSim::StrikeStanceDeg(T,Left);
    }
    // Cache an approach heading, not a world position. This keeps the arc continuous
    // across +/-180 degrees and if the sim waits a tick for a bouncing ball to settle.
    float Evaluate(Technique T,bool Left,int Ticks,int Length,float From,float Aim)
    {
        Target=Short(Aim+Bearing(T,Left));
        if(Ticks<=0){LastTicks=0;Approach=Technique::Auto;return Target;}
        if(!LastTicks || Ticks>LastTicks || Approach!=T){Initial=From;Approach=T;}
        LastTicks=Ticks;
        const float U=1.f-float(Ticks-1)/std::max(1,Length-1);
        return Short(Initial+Short(Target-Initial)*Ease(U));
    }
    // Recovery phase steps through the rest of the authored take, including ground
    // contact, arm support and rising. A new live event always has priority.
    static float NextFloorSample(float Frame,float Delta,float Speed)
    {
        const float Rate=1.f+.65f*Ease((Speed-.85f)/4.6f);
        return Frame+60.f*std::max(0.f,Delta)*Rate;
    }
};
