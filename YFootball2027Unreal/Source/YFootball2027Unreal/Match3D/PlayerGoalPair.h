#pragma once
#include "SimCore/SimMatchCore.h"
#include <algorithm>
#include <cmath>

// One goal event, one pair, one meeting point. The source world is frozen for 2.5 s.
// Only the drawing positions change, and only if the approach is clear and short enough.
struct FPlayerGoalPair
{
    bool Active=false,Partner=false;
    int Scorer=-1,Friend=-1;
    float Span=1.f,Age=0.f,Frame=0.f,Facing=0.f,RunSpeed=0.f;
    YSim::Vec3 From{},Along{},Across{},Middle{},Actor{},Motion{};
    static constexpr float Delay=.085f,TravelTime=.946f;
    static float Width(const YSim::FSimPlayer& P)
    {
        const float Z=std::clamp(P.Profile.HeightM/1.8f,.88f,1.15f);
        return std::clamp(std::sqrt(std::max(0.f,P.Profile.WeightKg)/(75.f*Z)),.88f,1.16f);
    }
    static int GoalPlayer(const YSim::FSimMatchWorld& W)
    {
        if(W.Phase!=YSim::EMatchPhase::GoalScored)return -1;
        const int Team=1-W.SetPieceTeam;
        if(!W.Timeline.empty()){
            const auto& Event=W.Timeline.back();
            if(Event.Type=="GOAL" && Event.PlayerId>0 && Event.Team==Team)
                for(const auto& P:W.Players)
                    if(P.Team==Team && P.Profile.Id==Event.PlayerId && !P.bSentOff)return P.Index;
        }
        const int Last=W.Ball.LastTouchPlayerIdx;
        return Last>=0 && Last<int(W.Players.size()) && W.Players[Last].Team==Team ? Last:-1;
    }
    void Plan(const YSim::FSimMatchWorld& W,int Index)
    {
        *this=FPlayerGoalPair{};
        Scorer=GoalPlayer(W);
        if(Scorer<0 || Scorer>=int(W.Players.size()) || Index<0 || Index>=int(W.Players.size()))return;
        const auto& A=W.Players[Scorer];
        if(W.Players[Index].Team!=A.Team || A.bSentOff || A.Profile.bIsGK || A.Pos.Z>.1f)return;
        if(A.LastAccuracy.Style==YSim::EStrikeTechnique::Bicycle || A.LastAccuracy.Style==YSim::EStrikeTechnique::SlideShot ||
           A.LastAccuracy.Style==YSim::EStrikeTechnique::DiveHead || A.LastAccuracy.Style==YSim::EStrikeTechnique::Scorpion)return;
        int Assist=-1;
        if(!W.Timeline.empty() && W.Timeline.back().Type=="GOAL")Assist=W.Timeline.back().AssistPlayerId;
        float Best=10000.f;
        for(int J=0;J<int(W.Players.size());++J){
            const auto& B=W.Players[J];
            if(J==Scorer || B.Team!=A.Team || B.Profile.bIsGK || B.bSentOff || B.Pos.Z>.1f || B.StunTimer>0 ||
                B.AnimState==YSim::EActionAnim::SlideTackle)continue;
            const float D=(B.Pos-A.Pos).Len2D();
            if(D<.85f || D>7.3f || std::abs(A.Profile.HeightM-B.Profile.HeightM)>.105f ||
               std::abs(Width(A)-Width(B))>.13f)continue;
            // Reject an obstructed run. Team-mates, defenders and the pitch boundary all
            // stay where the match left them. Never pull a player through a group.
            const auto V=(B.Pos-A.Pos).Norm2D();
            bool Clear=true;
            for(int K=0;K<int(W.Players.size());++K)if(K!=Scorer && K!=J && !W.Players[K].bSentOff){
                const auto R=W.Players[K].Pos-A.Pos;
                const float U=std::clamp(YSim::Vec3::Dot2D(R,V),0.f,D);
                if((R-V*U).Len2D()<.81f){Clear=false;break;}
            }
            if(!Clear)continue;
            const float Cost=D+std::abs(A.Profile.HeightM-B.Profile.HeightM)*15.f-
                (Assist>0 && B.Profile.Id==Assist?1.75f:0.f);
            if(Cost<Best){Best=Cost;Friend=J;}
        }
        if(Friend<0 || (Index!=Scorer && Index!=Friend))return;
        Active=true;Partner=Index==Friend;
        const auto& B=W.Players[Friend];
        From=W.Players[Index].Pos;From.Z=0.f;
        Middle=(A.Pos+B.Pos)*.5f;Middle.Z=0.f;
        Along=(B.Pos-A.Pos).Norm2D();Across={-Along.Y,Along.X,0.f};
        Span=(Width(A)+Width(B))*.5f;
        // Both partners share the same authored forward axis. The second track already
        // faces the first, so drop its root yaw when driving the body in world space.
        Facing=std::atan2(Along.Y,Along.X)+(Partner?3.14159265f:0.f);
    }
    bool Close()const{return Age>=Delay+TravelTime;}
    void Advance(float T,float LateralCm,float ForwardCm)
    {
        if(!Active)return;
        Age=T;Frame=std::clamp((T-Delay-TravelTime)*60.f,0.f,84.f);
        const float U=std::clamp((T-Delay)/TravelTime,0.f,1.f);
        const float Weight=U*U*(3.f-2.f*U);
        // Centre of the pair is fixed. Scale separations to the two actual shirt widths.
        const auto Target=Middle+(Along*ForwardCm-Across*LateralCm)*((Partner?.005f:-.005f)*Span);
        Actor=From+(Target-From)*Weight;
        Motion=(Target-From)*(6.f*U*(1.f-U)/TravelTime);
        RunSpeed=Motion.Len2D();
    }
};
