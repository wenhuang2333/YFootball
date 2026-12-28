#pragma once
#include <cmath>

// Deterministic face performance. The same query also works when the card
// scrubber jumps or when replays evaluate a pose more than once per frame.
namespace FiveStarMotion
{
struct FPose
{
    float Blink, Smile, Jaw, Brow, Focus, Left, Right, Up, Down, Press, Exhale;
};
inline float Limit(float V,float Low=0.f,float High=1.f)
{
    return V<Low ? Low : V>High ? High : V;
}
inline float Ramp(float V)
{
    const float T=Limit(V);
    return T*T*(3.f-2.f*T);
}
inline float Variation(unsigned Key)
{
    // Stable per identity, independent of runtime spawn order.
    Key=Key*1664525u+1013904223u;
    Key^=Key>>14;
    Key=Key*22695477u+1u;
    return float((Key>>8)&65535u)/65535.f;
}
inline float Flutter(float T,float Duration)
{
    const float U=T/Duration;
    return Ramp(U/.323f)*(1.f-Ramp((U-.508f)/.492f));
}
inline float Look(float Time,unsigned Seed,float Rate)
{
    const float T=Time*Rate+Variation(Seed);
    const unsigned J=static_cast<unsigned>(T);
    const float A=Variation(Seed+J*71u);
    const float B=Variation(Seed+(J+1u)*71u);
    return 2.f*(A+(B-A)*Ramp((T-float(J))/.157f))-1.f;
}
inline FPose Evaluate(unsigned Seed,float Clock,float Effort,float Celebration,
                      float Gaze,float Pitch,float Contact,bool Showcase)
{
    const float T=Clock>0.f ? Clock : 0.f;
    const float ID=Variation(Seed);
    const float Push=Limit(Effort);
    const float Hit=Limit(Contact);
    const float Joy=Limit(Celebration);
    const float Cycle=3.46f+ID*1.18f;
    const float Epoch=T+(1.f+Variation(Seed+2u)*2.f);
    const unsigned K=static_cast<unsigned>(Epoch/Cycle);
    const float Phase=Epoch-float(K)*Cycle-(.36f+1.34f*Variation(Seed+K*29u));
    const float Duration=.187f+.037f*Variation(Seed*5u+K);
    float Blink=Flutter(Phase,Duration);
    if(Variation(Seed*17u+K)>.84f)
        Blink+=.95f*Flutter(Phase-.318f,Duration*.9f);
    if(Showcase && T<3.55f)
        Blink=Flutter(T-1.12f,.206f);
    const float Open=1.f-Blink;
    const float Breath=.5f+.5f*std::sin(T*(2.67f+.6f*ID)+ID*6.28f+.46f*std::sin(T*1.31f));
    const float Release=Ramp((Breath-.36f)/.64f);
    const float Press=(1.f-Joy)*Limit(Hit*.89f+Push*.115f*(1.f-Breath));
    const float Exhale=Push*Release*(1.f-Press)*(1.f-Joy)*(.5f+.28f*ID);
    const float Moving=1.f-.73f*Blink;
    const float Refocus=Showcase ? .174f : .083f;
    const float X=Limit(Gaze+Refocus*Look(T,Seed*73u+1u,1.93f+.38f*ID),-.89f,.89f)*Moving;
    const float Y=Limit(Pitch+Refocus*.62f*Look(T,Seed+567u,1.42f),-.81f,.81f)*Moving;
    FPose P{};
    P.Blink=Blink;
    P.Smile=Joy*(.93f+.065f*Breath);
    P.Jaw=Limit((Joy*(.32f+.16f*Breath)+Push*(.035f+.31f*Breath))*(1.f-Press));
    P.Brow=(.037f+Joy*.35f+.075f*Breath+.122f*Limit(Y)) * Open;
    P.Focus=Limit((Push*.72f+Hit*.26f)*(1.f-Joy))*Open;
    P.Left=Limit(-X); P.Right=Limit(X);
    P.Up=Limit(Y); P.Down=Limit(-Y);
    P.Press=Press; P.Exhale=Exhale;
    return P;
}
}
