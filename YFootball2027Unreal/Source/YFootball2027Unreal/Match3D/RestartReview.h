#pragma once
#include "SimCore/SimMatchCore.h"
// Generate reproducible dead-ball run-ups through the normal fixed-tick simulation.
// Start at the phase boundary. The camera observes a player after restart positioning.
struct FRestartReview
{
    using Kind=YSim::ESetPieceType;
    using World=YSim::FSimMatchWorld;
    using Vec=YSim::Vec3;
    static constexpr int Count=12;
    static constexpr int Pre=92;
    static constexpr int Post=36;
    static Kind Type(int ID){
        return ID<4?Kind::CornerKick:ID<6?Kind::ThrowIn:ID<10?Kind::FreeKick:Kind::GoalKick;
    }
    static void Set(World& W,int ID)
    {
        YSim::FSimMatchConfig Config;
        Config.bHumanControlsHome=false;Config.RandomSeed=1781+ID*97;Config.RealDurationMinutes=10;
        W.Initialize(Config,{},{},{},{});
        W.Phase=YSim::EMatchPhase::LivePlay;
        W.RestartStage=YSim::ERestartStage::None;
        const int Team=(ID/2)%2;
        const float D=float(Team?-W.HomeAttackDir:W.HomeAttackDir);
        const float Side=ID%2?-1.f:1.f;
        const bool Left=ID<4?Team:ID%2;
        for(auto& P:W.Players){
            P.Profile.HeightM=ID%2?1.94f:1.71f;
            P.Profile.WeightKg=ID%2?87.f:68.f;
            P.Profile.LeftFoot=Left;
            P.Profile.Strength=ID%2?86.f:69.f;
            P.Stamina=90.f;
        }
        const bool Spot=ID==8||ID==9;
        const Vec Mark=ID<4?Vec(51.9f*D,33.4f*Side,.11f):ID<6?Vec(8.f*D,34.f*Side,.11f):
            ID<8?Vec(27.f*D,7.f*Side,.11f):Spot?Vec(41.5f*D,0,.11f):Vec(-47.f*D,3.5f*Side,.11f);
        W.ReviewDecision(Type(ID),Team,Mark,Spot);
    }
    static int Prepare(World& W,int ID){
        Set(W,ID);
        for(int N=0; N<610;++N){
            if(W.Phase==YSim::EMatchPhase::SetPiece && W.RestartStage==YSim::ERestartStage::Ready && W.Ball.OwnerIdx>=0)return N;
            W.Step(1.f/60.f,{});
        }
        return -1;
    }
    static int Measure(World& W,int ID){
        if(Prepare(W,ID)<0)return -1;
        for(int N=1;N<=380;++N){
            W.Step(1.f/60.f,{});
            if(W.Phase==YSim::EMatchPhase::LivePlay && W.Ball.OwnerIdx<0)return N;
        }
        return -1;
    }
};
