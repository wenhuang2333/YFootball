#pragma once
#include <algorithm>
#include <cmath>

// Relative to the 180 cm bind pose. The outer transform supplies stature once.
// These are visual controls only. No reach, ball radius or skill in SimCore changes.
struct FPlayerProportions
{
    float Leg=1,Arm=1,Head=1,Boot=1,Trunk=1,Hand=1;
    float Shape[6]{};
    float Girth=0;
    bool ExplicitFrame=false;
    static float Bound(float V,float A=-1.f,float B=1.f) { return std::clamp(std::isfinite(V)?V:0.f,A,B); }

    static FPlayerProportions Make(float HeightM,float Kg,bool Keeper,float Inseam=0,float Reach=0,
                                    float GirthBias=0,float ShoulderBias=0)
    {
        FPlayerProportions R;
        const float H=Bound(HeightM,1.50f,2.20f)/1.8f;
        const float Z=Bound((HeightM-1.8f)/.22f);
        const float Mass=Bound((Kg/(75.f*H*H)-1.f)/.169f+GirthBias);
        const float Taper=Bound(Mass-.34f*Z);
        R.Girth=Mass;
        R.Shape[0]=Bound(.78f*Taper+(Keeper?.15f:0.f)+ShoulderBias);
        R.Shape[1]=Bound(.89f*Taper+.06f*Mass);
        R.Shape[2]=Bound(.73f*Taper+.085f*Mass);
        R.Shape[3]=Bound(.91f*Taper-.025f*Z);
        R.Shape[4]=Bound(.85f*Taper-.035f*Z);
        R.Shape[5]=Bound(.86f*Taper+(Keeper?.095f:0.f));
        R.Boot=Bound(1.f+.60f*(1.f/H-1.f),.919f,1.085f);
        R.Head=Bound(1.f+.65f*(1.f/H-1.f),.914f,1.094f);
        R.Hand=Bound(1.f+.75f*(1.f/H-1.f),.862f,1.151f);
        R.Leg=Bound(1.f+.014f*Z+.043f*Bound(Inseam),.944f,1.056f);
        R.Arm=Bound(1.f+.008f*Z+.059f*Bound(Reach)+(Keeper?.024f:0.f),.937f,1.084f);
        R.Trunk=1.f-(86.852708f*(R.Leg-1.f)+9.824f*(R.Boot-1.f)+15.451829f*(R.Head-1.f))/67.36629f;
        return R;
    }
    // At takeoff the hips follow leg length. A prone keeper needs no vertical shift.
    float PelvisLift(float Zcm) const
    {
        float U=Bound((Zcm-19.f)/47.f,0.f,1.f);
        U*=U*(3.f-2.f*U);
        return U*((Zcm-10.329197f)*(Leg-1.f)+9.824f*(Boot-1.f));
    }
    bool HasLengths() const
    {
        return std::abs(Leg-1.f)+std::abs(Arm-1.f)+std::abs(Boot-1.f)+std::abs(Head-1.f)+std::abs(Hand-1.f)>.00001f;
    }
};
