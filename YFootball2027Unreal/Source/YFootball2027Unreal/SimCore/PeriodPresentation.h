#pragma once

#include <algorithm>
#include "SimCore/WhistleMotion.h"

namespace YSim
{
// Wall time starts only when the interactive break is actually visible.
inline int BreakTicks(double& Deadline,double Now)
{
    if (!Deadline) Deadline=Now+60.;
    return int(std::ceil(std::clamp(Deadline-Now,0.,60.)*60.));
}

// Physical board and caption use the same visible seconds. A substitution
// takes priority. Resume the remaining added-time message after the change,
// even if the world signal has expired behind a blackout or a replay.
struct FBoardPresentation
{
    int Period=0, Minutes=0;
    uint32_t LastCue=0;
    double Shown=0., Duration=0.;
    bool Interrupted=false;
    void Update(Laws::Official& Visible,int Half,bool Ended,bool Hidden,float Dt,
                int Out,int In,float SubAge,float SubLeft)
    {
        using S=Laws::Signal;
        if (Ended || Period!=Half) { *this={}; Period=Half; }
        if (Ended) return;
        const bool Added=Visible.Gesture==S::Board && !Visible.BoardOut && Visible.BoardIn>0;
        if (Added && (Visible.Cue!=LastCue || Visible.BoardIn!=Minutes))
        {
            LastCue=Visible.Cue;
            Minutes=Visible.BoardIn;
            Duration=std::max(1.,(Visible.Hold+Visible.Age)/60.);
            Shown=0.; Interrupted=false;
        }
        if (Hidden) return;
        if (Out>0 && In>0 && SubLeft>0.f)
        {
            if (Duration>Shown) Interrupted=true;
            Visible.Gesture=S::Board;
            Visible.Cue=0x50000000u+100u*uint32_t(Out)+uint32_t(In);
            Visible.BoardOut=Out; Visible.BoardIn=In;
            Visible.Age=int(60.f*SubAge+.5f);
            Visible.Hold=std::max(1,int(60.f*SubLeft+.5f));
            Visible.Yaw=-1.57079633f;
            return;
        }
        if (Duration<=Shown)
        {
            if (Added) Visible.Gesture=S::None;
            return;
        }
        if (Interrupted)
        {
            // If the switch cut off the last few digits, give them enough
            // time to be read once the substitution is finished.
            Duration=std::max(Duration,Shown+1.55);
            Interrupted=false;
        }
        Visible.Gesture=S::Board;
        Visible.Cue=LastCue; Visible.BoardOut=0; Visible.BoardIn=Minutes;
        Visible.Age=int(Shown*60.);
        Visible.Hold=std::max(1,int((Duration-Shown)*60.+.5));
        Visible.Yaw=-1.57079633f;
        Shown+=std::clamp(double(Dt),0.,.1);
    }
};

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
        if ((!Final && W.Phase!=EMatchPhase::HalfTime) || (!W.Ref.Abandoned && W.Clock().Whistle==EPeriodWhistle::None))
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
            for (auto& A:Actors) AfterWhistle::Dismiss(W,A,Final,Tunnel);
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
            std::array<Vec3,22> Group;
            for (const auto& A:Actors)
                Group[A.Index]=A.Unavailable()?Vec3(200,0,0):A.Pos;
            for (auto& A:Actors)
            {
                if (A.Care.Outside() || (A.bSentOff && !W.ShowingDismissal(A.Index))) continue;
                AfterWhistle::Depart(A,float(T),Step,Tunnel,Group);
            }
        }
        // The background under the panel is stationary, including the feet.
        if (Age>=Opaque)
            for (auto& A:Actors) { A.Vel={}; A.AnimState=EActionAnim::Idle; }
    }
};
}
