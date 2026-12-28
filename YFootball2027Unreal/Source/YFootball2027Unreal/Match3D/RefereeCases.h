#pragma once

#if WITH_EDITOR
#include "SimCore/SimMatchCore.h"
// Editor-only checks on the read-only match entry. This file is included by
// MatchReview46.inl. Set up the incident, then let the normal match step, law
// engine, crew, camera cut, HUD and restart play out on the real stadium.
namespace YSim
{
struct FOfficialReview
{
    static bool StartHandPlay(FSimMatchWorld& W,bool Low,bool Mirror)
    {
        W.ResetPlay();
        W.Phase=EMatchPhase::LivePlay;
        W.SetPieceType=ESetPieceType::None;
        W.ClockRunning=true;
        W.RestartStage=ERestartStage::None;
        W.bIsPenaltyKick=W.WaitingPenalty=false;
        W.PenaltyViewTicks=0;
        W.Ref.Pending={}; W.Ref.LastReason=Laws::Reason::None;
        W.Ref.ToBook.clear(); W.Ref.CardSignals.clear();
        W.Ball={}; W.Ball.OwnerIdx=W.Ball.LastTouchPlayerIdx=0; W.Ball.LastTouchTeam=0;
        W.HomeAttackDir=Mirror?-1:1;
        const float D=float(W.HomeAttackDir);
        for(auto& Q:W.Players)
        {
            Q.Vel={}; Q.AnimTimer=Q.StunTimer=Q.TouchCooldown=Q.RecoverTime=Q.HoldTime=Q.SettleTime=0;
            Q.WindTicks=Q.StrikeType=0; Q.AnimState=EActionAnim::Idle;
            Q.Pos={D*(Q.Team?30.f:-10.f)-D*float(Q.Slot%3)*6.f,(float(Q.Slot)-5.f)*5.4f,0};
            Q.FacingYawRad=(Q.Team?-D:D)>0?0.f:3.14159265359f;
        }
        auto& G=W.Players[0];
        G.Profile.LeftFoot=Mirror;
        G.Pos={-44.f*D,0.f,0.f};
        auto& R=W.Players[4];
        R.Pos={(Low?-33.f:-24.f)*D,Low?6.f:9.f,0.f};
        W.Ball.Pos=G.Pos+Vec3(.32f*D,0.f,1.21f*(G.Profile.HeightM/1.8f));
        G.ContactBall=W.Ball.Pos;
        W.KeeperControl(G);
        if(W.CheckKeeperTime()) return false;
        const FBallChoice Choice{Low?EChoice::Pass:EChoice::Loft,4,R.Pos,.92f,.91f,.52f};
        return W.PrepareHandDelivery(G,Choice);
    }

    static void Begin(FSimMatchWorld& W,int Case)
    {
        using K=ESetPieceType;
        using R=Laws::Reason;
        W.ResetPlay();
        W.Ref.LastReason=R::None;
        W.Ref.Indirect=false; W.Ref.SignalStep=0;
        W.Ref.SentThisStop=0;
        W.Ref.LastOfficial=-1000;
        W.Phase=EMatchPhase::LivePlay;
        W.ClockRunning=true;
        W.RestartStage=ERestartStage::None;
        W.SetPieceType=K::None;
        W.bIsPenaltyKick=W.WaitingPenalty=false;
        W.PenaltyViewTicks=0;
        W.Ref.Pending={};
        W.Ref.ToBook.clear();
        W.Ref.CardSignals.clear();
        W.Ball={}; W.Ball.LastTouchTeam=0; W.Ball.LastTouchPlayerIdx=W.Ball.OwnerIdx=9;
        W.GoalNet.Reset();
        W.ResetOfficials();
        for (auto& P:W.Players)
        {
            if (P.bSentOff) continue;
            const float D=W.Attack(P.Team);
            P.Pos={D*(P.Slot?-24.f+(P.Slot/4)*10.5f:-49.f),P.Slot?(P.Slot%4-1.5f)*10.f:0.f,0};
            P.Vel={}; P.StunTimer=P.AnimTimer=P.HoldTime=P.BraceTime=P.RecoverTime=P.TouchCooldown=0;
            P.WindTicks=P.StrikeType=0; P.AnimState=EActionAnim::Idle;
            P.FacingYawRad=P.Team?3.14159265f:0;
        }
        auto& U=W.Ref.Crew[0];
        auto& A=W.Players[9];
        // Only the two cautions for cases 1 and 8 involve the same player.
        auto& B=W.Players[Case==2?17:Case==4?18:15];
        const auto At=[&](float X,float Y)
        {
            A.Pos={X,Y,0}; B.Pos={X-.8f,Y-.55f,0};
            W.Ball.Pos={X+.36f,Y,BallRadius};
            U.Pos={X-6.f,Y-6.75f,0}; U.Yaw=.75f;
        };
        At(7,2);
        if (Case==0 || Case==9 || Case==10)
        {
            const float Lane=Case==0?-18.f:Case==9?5.f:18.f;
            At(20,1.5f);
            auto& Runner=W.Players[10];
            Runner.Pos={33.1f,Lane,0};
            W.Players[12].Pos={31.75f,Lane+3.f,0};
            W.Ref.Crew[1].Pos.X=31.75f;
            W.Ball.OwnerIdx=-1; W.Ball.Vel={17.f,Lane,0};
            W.OnPassReleased(A,W.Ball.Vel,false);
            Runner.Pos.X+=2.1f; W.Players[12].Pos.X+=1.5f;
            W.Ball.Pos=Runner.Pos; W.Ball.Pos.Z=BallRadius;
            W.RecordTouch(Runner.Index);
        }
        else if (Case==1 || Case==8)
        {
            At(28,4);
            Laws::Incident F{R::Slide,B.Index,A.Index,A.Pos};
            F.Reckless=true; F.PlayedBall=true; F.Closing=8.3f;
            W.Incident(F,false);
        }
        else if (Case==2)
        {
            At(2,-3);
            A.Vel={3.05f,0,0}; B.StunTimer=2.f;
            A.DecisionTimer=1.62f;
            for (auto& Q:W.Players)
                if (Q.Team && Q.Slot && Q.Index!=B.Index && (A.Pos-Q.Pos).Len2D()<9.f) Q.Pos.X+=10;
            W.Incident({R::Charge,B.Index,A.Index,A.Pos},true);
        }
        else if (Case==3)
        {
            At(26,33); W.Ball.OwnerIdx=-1; W.Ball.Pos.Y=34.2f;
            W.Ball.LastTouchTeam=1; W.Ball.LastTouchPlayerIdx=B.Index;
            W.HandleBallBoundariesAndGoals();
        }
        else if (Case==4)
        {
            At(42,5);
            W.Players[16].Pos={45,2,0};
            W.Incident({R::Trip,B.Index,A.Index,A.Pos},false);
        }
        else if (Case==5)
        {
            At(-12,-6);
            W.Ref.ContactAt=W.Ball.Pos; W.Ref.ContactTeam=0; W.Ref.ContactLast=0;
            W.CheckOfficialContact(1);
        }
        else if (Case==6)
        {
            auto& GK=W.Players[11];
            GK.Pos={48.7f,1.1f,0}; W.Ball.OwnerIdx=W.Ball.LastTouchPlayerIdx=11;
            W.Ball.LastTouchTeam=1; W.Ball.Pos={48.4f,1.1f,1.12f};
            GK.ContactBall=W.Ball.Pos; GK.HoldTime=GK.ControlDuration=9.4f;
            U.Pos={33.5f,-7.f,0}; U.Yaw=.5f;
        }
        else if (Case==11 || Case==13)
        {
            At(35,-2);
            B.Pos={22,10,0};
            auto& Keeper=W.Players[11];
            Keeper.Pos={50,5.7f,0}; Keeper.RecoverTime=1.7f; Keeper.StunTimer=1.6f;
            A.Vel={3.65f,.08f,0}; A.NextTechnique=EStrikeTechnique::Auto;
            // A preceding tight but legal reception uses player 12 as the
            // second-last defender, then an actual strike and net flight.
            W.Players[12].Pos={Case==13?34.63f:35.37f,9.f,0};
            W.Players[8].Pos={21.f,-4.f,0};
            W.Ball.Pos={21.38f,-4.f,BallRadius}; W.Ball.OwnerIdx=-1;
            W.OnPassReleased(W.Players[8],{18.f,2.1f,0},false);
            W.Ball.Pos={35.45f,-2.f,BallRadius};
            W.Ball.OwnerIdx=W.Ball.LastTouchPlayerIdx=A.Index;
            W.RecordTouch(A.Index);
            W.ExecuteShot(A,{1,0,0},.45f,0.f,false,nullptr);
        }
        else if (Case==12 || Case==14)
        {
            if (Case==14)
            {
                At(38,6);
                U.Pos={37.5f,-3.4f,0}; U.Yaw=1.43f;
            }
            else At(16,3);
            A.Vel={3.1f,.1f,0}; A.DecisionTimer=3;
            Approach(W,0);
            W.Ref.CollisionLock=W.WorldStep()+54;
            B.TouchCooldown=2;
        }
        else if (Case==7)
        {
            At(47,-11); W.Ball.OwnerIdx=-1;
            W.Ball.Pos={52.68f,-9.f,.8f};
            W.Ball.LastTouchTeam=0; W.HandleBallBoundariesAndGoals();
        }
    }
    static void AddTime(FSimMatchWorld& W)
    {
        const int T=W.TicksPerMinute();
        W.Periods[0].Lost=T+80;
        W.Periods[0].Ticks=45*T-1;
        W.AdvanceClock();
    }
    // This rehearsal controls only the run-in. Arrive at the measured
    // collision gap continuously instead of snapping from a loose mark.
    static void Approach(FSimMatchWorld& W,int Frame)
    {
        const auto& A=W.Players[9]; auto& B=W.Players[15];
        const float T=float(Frame)/27.f;
        const float Fraction=.25f*T+.75f*T*T;
        B.Pos=A.Pos-Vec3(2.5f-2.04f*Fraction,.55f-.32f*T,0);
        B.Vel=A.Vel+Vec3((.25f+1.5f*T)*2.04f/.90f,.32f/.90f,0);
        B.FacingYawRad=std::atan2(B.Vel.Y,B.Vel.X);
        B.AnimState=EActionAnim::Jog;
        B.DecisionTimer=1;
    }
    static void Contact(FSimMatchWorld& W)
    {
        auto& A=W.Players[9]; auto& B=W.Players[15];
        Approach(W,27);
        B.Vel={7.2f,.8f,0};
        B.FacingYawRad=0;
        A.HoldTime=B.HoldTime=0; A.BraceTime=B.BraceTime=0;
        B.WindTicks=B.StrikeType=0; B.AnimState=EActionAnim::Jog; B.StunTimer=0;
        A.Vel={2.6f,0,0}; A.FacingYawRad=0;
        W.Ball.OwnerIdx=9; W.Ball.Pos=A.Pos+Vec3(.53f,0,BallRadius);
        W.Ref.CollisionLock=0;
        W.ResolveContact(B,A);
        if (W.Ref.Advantage())
        {
            W.Ball.OwnerIdx=B.Index; W.Ball.LastTouchPlayerIdx=B.Index; W.Ball.LastTouchTeam=1;
            W.AssessBenefit();
        }
    }
};
}

#endif
