#pragma once
// Camera-independent test fixture with all 22 players. Put the ball on a
// controlled delivery, then let the ordinary 120 Hz ball integrator, body
// contacts, restarts and AI decide what happens. No referee command injection.
#include "PlayerContactFrame.h"

namespace YWallTrial
{
using WMatch=YSim::FSimMatchWorld;
using V=YSim::Vec3;
constexpr int First=22,Count=4,Release=74,Length=165;
constexpr int Role(int K){return K<4?13+K:K==4?18:0;}
inline void Prepare(WMatch& W,int Case)
{
    std::vector<YSim::FSimPlayerProfile> A(11),B(11);
    std::vector<std::pair<float,float>> Anchors(11);
    for(int I=0;I<11;++I){
        A[I].Id=I+1;B[I].Id=I+12;A[I].bIsGK=B[I].bIsGK=(I==0);
        Anchors[I]={I==0?.02f:.14f+.062f*I,.15f+.144f*(I%5)};
    }
    YSim::FSimMatchConfig C;C.RealDurationMinutes=10;C.RandomSeed=5919;
    W.Initialize(C,A,B,Anchors,Anchors);
    W.Phase=YSim::EMatchPhase::SetPiece;W.MatchMinutes=32.f;W.PhaseTimer=Release/60.f;
    W.RestartStage=YSim::ERestartStage::None;
    W.SetPieceType=YSim::ESetPieceType::FreeKick; W.SetPieceTeam=0;
    const float Across=(Case==0?-.38f:Case==1?.38f:Case==2?-1.14f:1.97f);
    W.SetPieceSpot=V(19.45f,Across,0);
    W.Ball.Pos=V(19.45f,Across,.11f);
    W.Ball.OwnerIdx=7;W.Ball.LastTouchPlayerIdx=7;W.Ball.LastTouchTeam=0;
    W.Ball.Vel=V();W.Ball.Spin=V();
    for(auto& P:W.Players){
        const int Slot=P.Index%11;
        P.bSentOff=false;P.InRestartWall=false;P.WallFrame=-1;
        P.TouchCooldown=0.f;P.Pos=V(Slot==0?(P.Team?51.f:-51.f):P.Team?38.f:8.f,Slot?((Slot%2?1.f:-1.f)*(9+Slot)):0.f,0);
        P.FacingYawRad=P.Team?3.14159265f:0.f;
        P.Vel={};P.AnimState=YSim::EActionAnim::Idle;
    }
    W.Players[7].Pos=W.SetPieceSpot-V(1.42f,.32f,0.f);
    for(int K=0;K<4;++K){
        auto& P=W.Players[Role(K)];
        constexpr float Heights[]={1.69f,1.88f,1.77f,1.96f};
        constexpr float Masses[]={66.f,87.f,74.f,95.f};
        P.Pos={29.f,(K-1.5f)*.76f,0};
        P.InRestartWall=true;P.Profile.HeightM=Heights[K];P.Profile.WeightKg=Masses[K];
    }
}
inline void Play(WMatch& W,int Case,int Frame)
{
    if(Frame<Release){
        W.PhaseTimer=(Release-Frame)/60.f;
        return;
    }
    if(Frame==Release){
        W.Phase=YSim::EMatchPhase::LivePlay;
        W.PhaseTimer=0.f;W.Ball.OwnerIdx=-1;
        W.Ball.Vel=V(26.f,0,Case==1?4.65f:Case==2?.94f:6.65f);
        W.Players[7].TouchCooldown=.4f;
        W.Ref.WallSteps=55;
        W.Ref.Delivery={YSim::ESetPieceType::FreeKick,7,-1,false,false,W.WorldStep()};
        // Controlled initial pose offsets. The simulator advances every wall
        // counter from this point. No assumed block, deflection or target.
        for(auto& P:W.Players)if(P.InRestartWall){
            const float T=(P.Pos.X-W.Ball.Pos.X)/W.Ball.Vel.X;
            const V Near=W.Ball.Pos+W.Ball.Vel*T;
            if((Near-P.Pos).Len2D()<1.62f && Near.Z-.5f*9.81f*T*T>1.48f)
                P.WallFrame=std::clamp(34-int(T*60.f+.5f),0,17);
        }
    }
    W.Step(YSim::SimFixedDt,{});
}
}
