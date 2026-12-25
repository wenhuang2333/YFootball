#pragma once
// Editor-only paired motion test. The same unmodified contact solver is called in both builds.
// Relative speeds and footedness vary. A free ball beyond the players keeps both running.
#include "SimCore/SimMatchCore.h"
struct FShoulderReview
{
    static constexpr int Count=8;
    static constexpr int Length=96;
    static constexpr int Mark=31;
    static float Side(int ID){return ID%2?-1.f:1.f;}
    static int Index(int Slot){return Slot?15:7;}
    static void Set(YSim::FSimMatchWorld& W,int ID)
    {
        W.Phase=YSim::EMatchPhase::LivePlay;W.MatchMinutes=28.f;
        W.Water=ID/2==2?.84f:0.f;W.LooseSnow=ID/2==3?.61f:0.f;
        W.Ball.OwnerIdx=-1;W.Ball.LastTouchPlayerIdx=4;W.Ball.LastTouchTeam=0;
        W.Ball.Pos={14.f,.1f,.11f};W.Ball.Vel={4.f,0.f,0.f};
        for(int I=0;I<22;++I){
            auto& P=W.Players[I];P.Index=I;P.Team=I/11;P.Slot=I%11;P.Profile.Id=I+1;P.bSentOff=true;
        }
        struct Sample{float Height,Weight,Strength,Speed,Across;};
        static constexpr Sample Data[][2]={
            {{1.80f,75,80,4.42f,.74f},{1.80f,75,81,4.42f,.74f}},
            {{1.73f,66,69,5.81f,1.13f},{1.89f,84,91,5.98f,2.18f}},
            {{1.94f,91,84,6.15f,1.88f},{1.71f,64,66,5.87f,3.04f}},
            {{1.74f,65,59,2.73f,2.62f},{1.87f,82,76,3.08f,3.54f}}
        };
        for(int K=0;K<2;++K){
            const auto& C=Data[ID/2][K];auto& P=W.Players[Index(K)];
            const float D=Side(ID)*(K?1.f:-1.f);
            P.bSentOff=false;P.Stamina=ID/2==3?52:87;
            P.Profile.HeightM=C.Height;P.Profile.WeightKg=C.Weight;
            P.Profile.Strength=C.Strength;P.Profile.LeftFoot=D>0;
            P.FacingYawRad=0;
            P.Vel={C.Speed,-D*C.Across,0.f};
            P.Pos=YSim::Vec3(-2.f,.289f*D,0.f)-P.Vel*(Mark/60.f);
        }
    }
    static void Step(YSim::FSimMatchWorld& W,int Frame)
    {
        if(!Frame)return;
        for(int Sub=0;Sub<2;++Sub){
            for(int K=0;K<2;++K){
                auto& P=W.Players[Index(K)];
                P.BraceTime=std::max(0.f,P.BraceTime-1.f/120.f);
                P.StunTimer=std::max(0.f,P.StunTimer-1.f/120.f);
                P.Pos+=P.Vel*(1.f/120.f);
            }
            W.ResolveContact(W.Players[Index(0)],W.Players[Index(1)]);
        }
        W.Ball.Pos+=W.Ball.Vel*(1.f/60.f);
    }
};
