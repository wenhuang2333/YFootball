#pragma once

#include <algorithm>
#include "SimCore/SimMatchCore.h"

namespace YSim
{
// These copies only drive the display. The match, timeline, result, and the
// inputs to the next period stay exactly as they were at the referee's signal.
struct FPeriodPresentation
{
    static constexpr double Hold = 6., Opaque = 6.4, Panel = 6.6, Reveal = 6.8, Finish = 7.2;
    double Age = 0;
    int Period = 0;
    // Store the 22 poses outside the UE actor (reflected property offsets are 16 bit).
    std::vector<FSimPlayer> Actors;
    FGoalFlight Flight;

    bool Active() const { return Period!=0; }
    bool Waiting() const { return Active() && Age<Panel; }
    float Fade() const
    {
        if (!Active() || Age<=Hold) return 0;
        if (Age<Opaque) return float((Age-Hold)/(Opaque-Hold));
        return float(std::clamp((Finish-Age)/(Finish-Reveal),0.,1.));
    }

    void Update(const FSimMatchWorld& W,float Dt,Vec3 Tunnel)
    {
        const bool Final=W.Phase==EMatchPhase::FullTime;
        if ((!Final && W.Phase!=EMatchPhase::HalfTime) || W.Clock().Whistle==EPeriodWhistle::None)
        {
            Period=0; Age=0;
            return;
        }
        if (Period!=W.Half)
        {
            Period=W.Half; Age=0;
            Actors.assign(W.Players.begin(),W.Players.end());
            Flight.Net=W.GoalNet;
            Flight.Ball=W.Ball;
            Flight.Ball.OwnerIdx=-1;
            Flight.Steps=0;
            for (auto& A:Actors)
            {
                A.AnimState=EActionAnim::Idle;
                A.WindTicks=A.StrikeType=A.WindLength=0;
                A.SkillTimer=A.AnimTimer=A.HoldTime=A.StunTimer=A.AirLeapTimer=0;
                A.SettleTime=A.BraceTime=A.RecoverTime=A.ImpactLoad=0;
                A.InRestartWall=A.bInCornerBoxReady=false;
            }
            return;
        }
        const double Last=Age;
        Age+=double(std::max(Dt,0.f));
        if (Last>=Opaque) return;
        if (Flight.Net.End) Flight.AdvanceTo(float(Age),W.Water,W.LooseSnow);
        // Substep the walk to keep a slow display frame from teleporting a runner.
        for (double T=Last;T<std::min(Opaque,Age);)
        {
            const double Next=std::min({T+1./60.,Opaque,Age});
            const float Step=float(Next-T);
            T=Next;
            if (!Flight.Net.End)
            {
                auto& B=Flight.Ball;
                B.Vel=B.Vel*std::exp(-2.25f*Step);
                B.Vel.Z-=GravityZ*Step;
                B.Pos+=B.Vel*Step;
                if (B.Pos.Z<=BallRadius) { B.Pos.Z=BallRadius; B.Vel.Z=0; }
                B.Spin=B.Spin*std::exp(-3.f*Step);
            }
            for (auto& A:Actors)
            {
                if (A.bSentOff) continue;
                const int I=A.Index;
                const float Time=float(T)-.065f*((I*7)%6);
                if (Time<0) continue;
                const bool Fans=Final && I%3!=0;
                const float Turn=std::clamp((Time-.35f)*1.3f,0.f,1.f);
                const float Side=A.Pos.Y>=0 ? 1.f : -1.f;
                const Vec3 Goal=Fans?Vec3(A.Pos.X,Side*42,0):Tunnel+Vec3(float(I%5)-2,0,0);
                const Vec3 Forward=(Goal-A.Pos).Norm2D();
                const float Yaw=std::atan2(Forward.Y,Forward.X);
                const float Delta=std::remainder(Yaw-A.FacingYawRad,6.28318531f);
                A.FacingYawRad+=std::clamp(Delta,-2.8f*Step,2.8f*Step)*Turn;
                const float Start=.82f+.16f*(I%7);
                const float Pace=(Fans?.62f:1.03f)+.083f*(I%5);
                float Speed=Pace*std::clamp((Time-Start)*2.f,0.f,1.f);
                if (Fans) Speed*=std::clamp((2.45f-Time)*2.f,0.f,1.f);
                if (I%9==0) Speed=0;
                Vec3 Walk=Forward*Speed;
                // Allow the two teams to disperse without walking through each other.
                for (const auto& Other:Actors)
                {
                    if (Other.Index==I || Other.bSentOff) continue;
                    const Vec3 D=A.Pos-Other.Pos;
                    if (D.Len2D()<.98f) Walk+=D.Norm2D()*((.98f-D.Len2D())*2.1f);
                }
                A.Vel+=(Walk-A.Vel)*(1.f-std::exp(-5.1f*Step));
                A.Pos+=A.Vel*Step;
                A.Pos.X=std::clamp(A.Pos.X,-PitchHalfX-1.3f,PitchHalfX+1.3f);
                A.Pos.Y=std::clamp(A.Pos.Y,-PitchHalfY-1.3f,PitchHalfY+1.3f);
                A.Pos.Z=std::max(0.f,A.Pos.Z-3.4f*Step);
                A.StridePhase+=A.Vel.Len2D()*Step*2.25f;
                A.AnimState=A.Vel.Len2D()>.3f?EActionAnim::Jog:EActionAnim::Idle;
                A.Relaxed=std::clamp(Time*1.6f,0.f,1.f)*(Fans?.12f:.44f+.11f*(I%5));
            }
        }
        // The background under the panel is stationary, including the feet.
        if (Age>=Opaque)
            for (auto& A:Actors) { A.Vel={}; A.AnimState=EActionAnim::Idle; }
    }
};
}
