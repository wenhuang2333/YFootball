#pragma once
#include "SimCore/SimMatchCore.h"
#include <algorithm>
#include <cmath>

// Physical follow-through after the whistle. No decisions, touches, random
// draws or changes to a live player during the separate interval procession.
namespace YSim::AfterWhistle
{
using Role=EWhistleRole;

inline float Fatigue(const FSimPlayer& P)
{
    return std::clamp((88.f-P.Stamina)/74.f,0.f,1.f);
}

inline float Delay(const FSimPlayer& P)
{
    // Someone looking at the incident reacts sooner than a far-side runner.
    return (P.WhistleRole==Role::Challenger || P.WhistleRole==Role::Fouled?.055f:
        P.WhistleRole==Role::Watch || P.WhistleRole==Role::Collect?.105f:.16f)
        +.075f*Fatigue(P)+.08f*std::clamp((96.f-P.Profile.Positioning)/52.f,0.f,1.f);
}

inline void StopOrders(FSimPlayer& P,Role Cue)
{
    P.WhistleRole=Cue;
    if (P.WindTicks || P.AnimState==EActionAnim::Celebrate)
    {
        P.AnimTimer=0.f;
        P.AnimState=EActionAnim::Idle;
    }
    P.WindTicks=P.WindLength=0;
    if (P.AnimTimer<=0.f) P.StrikeType=0;
    P.PendingStrike={};
    P.SkillTimer=P.SkillMiss=P.HoldTime=P.StunTimer=P.SettleTime=0.f;
    P.bInCornerBoxReady=P.InRestartWall=false;
    if (!P.WallLift()) P.WallFrame=-1;
}

// Only the current decision can prompt a reaction. An earlier booking that
// happens to be shown at the same stoppage is not a second foul.
inline void Begin(FSimMatchWorld& W)
{
    int Challenger=-1, Fouled=-1;
    for (auto It=W.Ref.Log.rbegin();It!=W.Ref.Log.rend() && It->AtStep==W.WorldStep();++It)
    {
        if (It->Outcome!=Laws::Call::Stop && It->Outcome!=Laws::Call::Recall) continue;
        Challenger=It->F.Offender;
        Fouled=It->F.Victim;
        break;
    }
    const bool GoalKick=W.SetPieceType==ESetPieceType::GoalKick;
    float Reach=GoalKick?32.f:22.f;
    int Closest=-1;
    for (const auto& P:W.Players)
    {
        if (P.Unavailable() || P.Team!=W.SetPieceTeam || P.Profile.bIsGK!=GoalKick) continue;
        const float Distance=(P.Pos-W.SetPieceSpot).Len2D();
        if (Distance<Reach) { Reach=Distance; Closest=P.Index; }
    }
    for (auto& P:W.Players)
    {
        const float Distance=(P.Pos-W.SetPieceSpot).Len2D();
        const auto Cue=P.Index==Challenger?Role::Challenger:
            P.Index==Fouled?Role::Fouled:P.Index==Closest?Role::Collect:
            P.Profile.bIsGK || Distance<8.f ? Role::Watch:
            P.Team==W.SetPieceTeam?Role::Show:Role::Retreat;
        StopOrders(P,Cue);
    }
}

inline bool InMotion(const FSimPlayer& P)
{
    return P.AirLeapTimer>0.f || P.Pos.Z>.012f || P.WallLift()>0.f ||
        (P.AnimTimer>0.f && (P.AnimState==EActionAnim::SlideTackle ||
        P.AnimState==EActionAnim::GKDiveLeft || P.AnimState==EActionAnim::GKDiveRight ||
        P.AnimState==EActionAnim::KickPass || P.AnimState==EActionAnim::KickShoot ||
        P.AnimState==EActionAnim::Header));
}

inline void FinishMotion(FSimPlayer& P,float Dt)
{
    P.AnimTimer=std::max(0.f,P.AnimTimer-Dt);
    P.BraceTime=std::max(0.f,P.BraceTime-Dt);
    P.RecoverTime=std::max(0.f,P.RecoverTime-Dt);
    P.DiveLead=std::max(0.f,P.DiveLead-Dt);
    if (P.WallFrame>=0)
    {
        ++P.WallFrame;
        P.Pos.Z=P.WallLift();
        if (P.WallFrame>=50) P.WallFrame=-1;
    }
    else if (P.AirLeapTimer>0.f && P.AirLeapDuration>0.f)
    {
        P.AirLeapTimer=std::max(0.f,P.AirLeapTimer-Dt);
        const float Fraction=P.AirLeapTimer/std::max(.10f,P.AirLeapDuration);
        P.Pos.Z=std::max(0.f,P.AirLeapHeight*std::sin(Fraction*3.14159265f));
        if (!P.AirLeapTimer) P.bAirClearPose=false;
    }
    else if (P.Pos.Z>0.f)
    {
        P.Vel.Z-=GravityZ*Dt;
        P.Pos.Z=std::max(0.f,P.Pos.Z+P.Vel.Z*Dt);
        P.AirLeapTimer=0.f;
    }
    if (P.Pos.Z<=0.f) P.Vel.Z=0.f;
    if (!P.AnimTimer) P.StrikeType=0;
}

inline void Move(FSimPlayer& P,float Age,float Dt,Vec3 Destination,float Pace,float Ease)
{
    const bool Finishing=InMotion(P);
    FinishMotion(P,Dt);
    const float Time=Age-Delay(P);
    const auto Offset=Destination-P.Pos;
    const float Range=Offset.Len2D();
    const float Walk=std::min(Pace,1.5f*std::max(0.f,Range-.65f));
    const float Turn=Range>.05f?std::remainder(std::atan2(Offset.Y,Offset.X)-P.FacingYawRad,6.28318531f):0.f;
    if (Time>0 && !Finishing)
    {
        const float Rate=std::max(1.2f,3.65f-.4f*P.Vel.Len2D());
        P.FacingYawRad+=std::clamp(Turn,-Dt*Rate,Dt*Rate);
    }
    const Vec3 Forward(std::cos(P.FacingYawRad),std::sin(P.FacingYawRad),0);
    // Turn before walking away. Braking is acceleration limited, with extra
    // friction during slides and dives. Never accelerate a player in mid-air.
    const bool Low=P.AnimState==EActionAnim::SlideTackle || P.AnimState==EActionAnim::GKDiveLeft ||
        P.AnimState==EActionAnim::GKDiveRight;
    if ((Time>0.f || Low) && P.Pos.Z<=.01f)
    {
        const auto Aim=Forward*(Finishing?0.f:Walk*std::max(0.f,std::cos(Turn)));
        auto Brake=Aim-P.Vel;
        Brake.Z=0;
        const float Limit=Low?15.f:7.8f-1.35f*Fatigue(P);
        P.Vel+=Brake*std::min(1.f,Limit*Dt/std::max(.001f,Brake.Len2D()));
    }
    P.Pos.X+=P.Vel.X*Dt;
    P.Pos.Y+=P.Vel.Y*Dt;
    const float X=PitchHalfX+1.65f,Y=PitchHalfY+1.65f;
    if (std::fabs(P.Pos.X)>X) { P.Pos.X=std::clamp(P.Pos.X,-X,X); P.Vel.X=0; }
    if (std::fabs(P.Pos.Y)>Y) { P.Pos.Y=std::clamp(P.Pos.Y,-Y,Y); P.Vel.Y=0; }
    if (!Finishing)
    {
        const float Speed=P.Vel.Len2D();
        P.StridePhase+=Speed*Dt*2.25f;
        P.AnimState=Speed>5.2f?EActionAnim::Sprint:Speed>.3f?EActionAnim::Jog:EActionAnim::Idle;
        const float Relax=Ease*std::clamp(Time*1.8f,0.f,1.f)*std::clamp((4.5f-Speed)/2.7f,0.f,1.f);
        P.Relaxed+=std::clamp(Relax-P.Relaxed,-3.2f*Dt,2.1f*Dt);
    }
}

inline void Respond(FSimMatchWorld& W,float Age,float Dt)
{
    const auto Spot=W.SetPieceSpot;
    for (auto& P:W.Players)
    {
        if (P.Care.Outside() || P.Care.Checking() || (P.bSentOff && !W.ShowingDismissal(P.Index))) continue;
        const float Direction=float(P.Team?-W.HomeAttackDir:W.HomeAttackDir);
        const bool Foul=P.WhistleRole==Role::Challenger || P.WhistleRole==Role::Fouled;
        const auto Target=Foul?W.Ref.Crew[0].Pos:Spot;
        Vec3 Goal=Target;
        float Pace=0.f;
        const float Tired=Fatigue(P);
        const float Look=std::clamp((Age-.87f)*1.35f,0.f,1.f);
        float Ease=.5f+.32f*Tired;
        switch(P.WhistleRole)
        {
            case Role::Collect:
                Pace=(1.3f-.14f*Tired)*std::clamp((Age-.48f)*2.f,0.f,1.f);
                Ease=.45f;
                break;
            case Role::Challenger:
            case Role::Fouled:
                Ease=.07f+.15f*Tired+Look*(P.WhistleRole==Role::Fouled?.55f:.14f);
                if (Age>1.2f && (P.Pos-Target).Len2D()>3.f) Pace=.52f;
                break;
            case Role::Show:
            case Role::Retreat:
            {
                const bool Back=P.WhistleRole==Role::Retreat;
                // Open a passing lane, or retreat goalside to pick up a runner.
                Goal=Vec3(P.Pos.X+Direction*(Back?-4.f:2.5f),
                    std::clamp(P.Pos.Y+(Spot.Y>P.Pos.Y?-1.5f:1.5f),-33.5f,33.5f),0);
                // First turn the shoulders, then start the walk. Blend
                // directions of equal length so a far-away restart cannot
                // pull a retreating defender back the way he came.
                const auto LookAt=P.Pos+(Target-P.Pos).Norm2D()*4.f;
                Goal=LookAt*(1.f-Look)+Goal*Look;
                Pace=std::clamp((Age-1.52f)*1.9f,0.f,1.f)*
                    (Back?1.14f:.94f)*(1.f-.23f*Tired);
                break;
            }
            default:break;
        }
        Move(P,Age,Dt,Goal,Pace,Ease);
    }
}

inline void Dismiss(const FSimMatchWorld& W,FSimPlayer& P,bool Final,Vec3 Tunnel)
{
    const int Winner=W.HomeGoals==W.AwayGoals?W.Shootout.Series.Winner:
        W.HomeGoals>W.AwayGoals?0:1;
    const bool Dejected=Winner>=0 && Winner!=P.Team;
    const bool NearTunnel=(P.Pos-Tunnel).Len2D()<12.f;
    const bool Salute=Final && !P.bSentOff && !W.Ref.Abandoned && !NearTunnel &&
        (!Dejected || P.GoalsScored>0 || std::fabs(P.Pos.Y)>21.f);
    StopOrders(P,Salute?Role::Salute:Role::Leave);
    P.Relaxed=0;
}

inline float WaveAt(const FSimPlayer& P)
{
    return 2.86f+.65f*Fatigue(P)+.73f*std::clamp(std::fabs(P.Pos.X)/PitchHalfX,0.f,1.f);
}

inline void Depart(FSimPlayer& P,float Time,float Dt,Vec3 Tunnel,const std::array<Vec3,22>& Group)
{
    const bool Fans=P.WhistleRole==Role::Salute;
    const float Side=P.Pos.Y>=0?1.f:-1.f;
    const float Tired=Fatigue(P);
    const float BeginWalk=.83f+.68f*Tired+.17f*std::fabs(std::sin(P.FacingYawRad));
    const float Gate=std::clamp((Time-BeginWalk)*2.f,0.f,1.f);
    float Pace=Gate*(Fans?.83f:1.23f-.36f*Tired);
    if (Fans) Pace*=std::clamp((2.55f-Time)*2.f,0.f,1.f);
    Vec3 Goal=Fans?Vec3(P.Pos.X,Side*42.f,0):Tunnel+Vec3(P.Pos.X*.04f,0,0);
    auto Forward=(Goal-P.Pos).Norm2D();
    // Every player sees the same pre-step positions, independent of slot order.
    if (Pace>0.f)
    {
        for (const auto& Other:Group)
        {
            auto D=Other-P.Pos;
            const float Distance=D.Len2D();
            if (Distance<=.001f || Distance>1.25f || Vec3::Dot2D(D,Forward)<=0.f) continue;
            const float Room=std::clamp((Distance-.45f)/.8f,0.f,1.f);
            Forward=Forward-D.Norm2D()*(1.f-Room);
            Pace*=Room;
        }
        if (Forward.Len2D()>.1f) Goal=P.Pos+Forward.Norm2D()*std::min(3.f,(Goal-P.Pos).Len2D());
    }
    Move(P,Time,Dt,Goal,Pace,Fans?.12f:.48f+.4f*Tired);
}
}
