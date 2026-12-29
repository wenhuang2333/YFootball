// End-to-end rule examples against the same fixed-step world as the game.
// Command line test access only. The game has no debug switch to force a verdict.
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#define private public
#include "SimCore/SimMatchCore.h"
#undef private
#include "SimCore/SimMatchCore.cpp"
#include "Fixtures.h"
#include "SimCore/MatchView.h"
#include "SimCore/MatchTracking.h"
#include "SimCore/NameOverlay.h"
#include "SimCore/PeriodBreakdown.h"
#include "SimCore/PeriodPresentation.h"

using namespace YSim;
using namespace YSim::Laws;
using K=ESetPieceType;
using M=EMatchPhase;
using Stage=ERestartStage;
static int Checks=0;
#define REQUIRE(X) do { ++Checks; if (!(X)) { std::fprintf(stderr,"FAILED %s:%d: %s\n", __func__, __LINE__, #X); std::abort(); } } while(0)

static Squads SquadsIn;
static FSimMatchWorld scene(int dir=1)
{
    FSimMatchWorld w;
    FSimMatchConfig config;
    start(w,config,SquadsIn.at({433,100}),SquadsIn.at({433,101}));
    w.Phase=M::LivePlay; w.SetPieceType=K::None; w.ClockRunning=true;
    w.HomeAttackDir=dir; w.WorldStepCounter=200;
    w.Ball={}; w.Ball.OwnerIdx=w.Ball.LastTouchPlayerIdx=9; w.Ball.LastTouchTeam=0;
    for (auto& p:w.Players)
    {
        p.Pos={float((p.Team?-1:1)*dir)*(-46.f+float(p.Slot)*4.6f),float(p.Slot*2-8),0};
        p.Vel={}; p.BraceTime=0; p.StunTimer=0;
    }
    w.Players[9].Pos={}; w.Players[9].Vel={dir*4.f,0,0};
    return w;
}

static int count(const FSimMatchWorld& w,const char* type)
{
    return int(std::count_if(w.Timeline.begin(),w.Timeline.end(),[type](const auto& e){return e.Type==type;}));
}
static void settle(FSimMatchWorld& w)
{
    for (int i=0; i<500 && w.RestartStage!=Stage::Ready; ++i) w.Step(SimFixedDt,{});
    REQUIRE(w.RestartStage==Stage::Ready && !w.IsClockRunning());
}
static void restart(FSimMatchWorld& w)
{
    settle(w);
    const int ticks=w.Clock().Ticks;
    int age=0;
    for (;age<210 && w.Phase!=M::LivePlay; ++age) w.Step(SimFixedDt,{});
    REQUIRE(w.Phase==M::LivePlay && age>=120 && age<=185);
    REQUIRE(w.Clock().Ticks==ticks && w.IsClockRunning());
}

static void offside(int d)
{
    for (float gap:{-.12f,0.f,.12f})
    {
        auto w=scene(d);
        w.Players[12].Pos={d*43.f,1,0};
        w.Players[10].Pos={(43.f+gap)*d,-2,0};
        w.Players[8].Pos={47.f*d,-3,0};
        w.OnPassReleased(w.Players[9],{18.f*d,0,0},false);
        REQUIRE(w.AvoidOffside(8) && !w.AvoidOffside(10));
        w.Players[10].Pos.X=-d*.8f;
        w.RecordTouch(10);
        REQUIRE((w.TeamStats[0].Offsides==1)==(gap>0));
        REQUIRE(w.TeamStats[0].PassesCompleted==(gap<=0));
        if (gap>0)
        {
            REQUIRE(w.Ref.Review.Defender==12 && w.Ref.Review.Involved==10);
            REQUIRE(w.Ref.Indirect && w.SetPieceSpot.X==w.Players[10].Pos.X && w.SetPieceTeam==1);
            REQUIRE(w.Ref.Crew[d>0?1:2].Gesture==Signal::Offside);
            for(int i=0;i<68;++i) w.Step(SimFixedDt,{});
            REQUIRE(w.Ref.Crew[d>0?1:2].Gesture==Signal::Middle);
            restart(w);
            REQUIRE(w.Ref.Delivery.Indirect && w.Ref.Crew[0].Gesture==Signal::Indirect);
        }
    }
    for (int k=0;k<6;++k)
    {
        auto w=scene(d);
        w.Players[11].Pos={50.f*d,0,0};
        // Mirroring the scene also rotates the keeper towards the shot.
        w.Players[11].FacingYawRad=d>0?PI_F:0.f;
        w.Players[12].Pos={43.f*d,0,0};
        w.Players[10].Pos={46.f*d,0,0};
        w.Ball.Pos={d*30.f,0,BallRadius}; w.Ball.OwnerIdx=-1;
        w.Ball.Vel={d*24.f,0,.9f};
        w.OnShotReleased(w.Players[9],w.Ball.Vel,false);
        if (k==0) { w.Players[10].Pos.Y=2; REQUIRE(!w.Screened()); continue; }
        if (k==1) { REQUIRE(w.Screened()); REQUIRE(w.Ref.LastReason==Reason::OffsideScreen); }
        if (k==2) { w.RecordTouch(11,false); w.RecordTouch(10); }
        if (k==3) { w.RecordTouch(12,true); w.RecordTouch(10); REQUIRE(!w.Ref.Indirect); continue; }
        if (k==4) { w.RecordTouch(12,false); w.RecordTouch(10); }
        if (k==5) { w.Players[10].Pos.Y=1.f; REQUIRE(w.Involvement(10,Reason::OffsideDuel)); }
        REQUIRE(w.Ref.Indirect && count(w,"OFFSIDE")==1 && w.SetPieceTeam==1);
    }
    for (auto kind:{K::GoalKick,K::CornerKick,K::ThrowIn})
    {
        auto w=scene(d);
        w.Players[10].Pos={d*49.f,0,0};
        w.OnPassReleased(w.Players[9],{20.f*d,0,0},false,kind);
        w.RecordTouch(10);
        REQUIRE(w.Phase==M::LivePlay && !w.TeamStats[0].Offsides);
    }
    auto w=scene(d);
    w.Players[10].Pos={d*43.f,0,0}; w.Ball.Pos={d*44.f,0,BallRadius};
    w.OnPassReleased(w.Players[9],{-12.f*d,0,0},false);
    REQUIRE(!(w.OffsideMask&(1u<<10)));
    w.Players[10].Pos.X=d*44.3f;
    w.OnPassReleased(w.Players[9],{11.f*d,0,0},false);
    w.RecordTouch(10);
    REQUIRE(w.Ref.Review.BallSetsLine && w.Ref.Indirect);
}

static void releaseEvidence(int d)
{
    // Swapping who appears first in the roster must not add or remove one
    // tick of motion from either the runner or the second-last defender.
    for (int team:{0,1}) for (int slot:{1,10})
    {
        auto w=scene(d);
        const float dir=team?-float(d):float(d);
        auto& p=w.Players[team*11+slot];
        auto& runner=w.Players[team*11+5];
        auto& back=w.Players[(1-team)*11+5];
        for (auto& q:w.Players)
        {
            q.Pos={dir*(q.Team==team?-26.f:16.f),-28.f+q.Slot*5.f,0};
            q.Vel={}; q.StunTimer=.22f;
        }
        w.Players[(1-team)*11].Pos={dir*50.f,0,0};
        p.Pos={}; p.StunTimer=0; p.WindLength=11; p.WindTicks=p.StrikeType=1;
        p.ExitVelocity={dir*17.f,0,.2f}; p.StrikeRestart=K::None;
        runner.Pos={dir*32.93f,3,0}; runner.Vel={dir*4.9f,0,0};
        back.Pos={dir*33.f,-1,0}; back.Vel={-dir*2.5f,0,0};
        back.StridePhase=runner.StridePhase=0;
        w.Ball.OwnerIdx=w.Ball.LastTouchPlayerIdx=p.Index; w.Ball.LastTouchTeam=team;
        w.Ball.Pos={.44f*dir,0,BallRadius};
        w.StepAllPlayers(SimFixedDt,{});
        const auto& line=w.Ref.Lines[team];
        REQUIRE(line.Passer==p.Index && line.Step==w.WorldStepCounter && line.Defender==back.Index);
        REQUIRE(line.Players[runner.Index].X==runner.Pos.X && line.Players[back.Index].X==back.Pos.X);
        REQUIRE(runner.Pos.X*dir>back.Pos.X*dir && (line.Candidates&(1u<<runner.Index)));
    }
    for (int type=0;type<4;++type)
    {
        auto w=scene(d);
        auto& p=w.Players[10]; auto& q=w.Players[12];
        p.Pos={d*38.45f,1,0}; q.Pos={d*38.f,4,0};
        w.Ball.OwnerIdx=-1; w.Ball.Pos={d*22.f,4,BallRadius};
        w.OnPassReleased(w.Players[9],{d*16.f,1,1},false);
        const auto initial=w.Ref.Lines[0].Step;
        REQUIRE(w.OffsideMask&(1u<<p.Index));
        w.WorldStepCounter+=type==1?6:61;
        q.FacingYawRad=d>0?PI_F:0;
        w.Ball.Pos={d*38.f,4,type==1?2.41f:1.73f};
        const auto incoming=Vec3(d*(type==1?23.f:14.f),type==2?-3.9f:8.f,.1f);
        const auto meaning=w.ReadIntervention(q,incoming,true,type!=3);
        REQUIRE(meaning==(type==0?Intervention::Attempt:type==2?Intervention::Save:Intervention::Deflection));
        q.AnimState=EActionAnim::Header;
        w.RecordTouch(q.Index,false,meaning);
        REQUIRE(w.Ref.LastIntervention.Player==q.Index && w.Ref.LastIntervention.ReleaseStep==initial);
        w.OnPassReleased(q,{-d*8.f,2,1.1f},true);
        if (!type)
        {
            REQUIRE(w.Ref.Lines[0].Passer<0 && !w.Ref.Lines[0].Active);
            w.RecordTouch(10);
            REQUIRE(!w.Ref.Indirect && w.Ref.CloseReceipt.Involved<0 && !w.TeamStats[0].Offsides);
        }
        else
        {
            REQUIRE(w.Ref.Lines[0].Step==initial && w.Ref.Lines[0].ViaKind==meaning);
            REQUIRE(w.ActivePass.Exit==EPeriodWhistle::None);
            w.RecordTouch(10);
            REQUIRE(w.Ref.Indirect && w.Ref.Review.Via==q.Index && w.Ref.Review.InvolvedAt==w.WorldStepCounter);
        }
    }
    for (int scenario=0;scenario<7;++scenario)
    {
        auto w=scene(d);
        auto& p=w.Players[10]; auto& k=w.Players[11]; auto& q=w.Players[12];
        p.Pos={d*42.f,0,0}; k.Pos={d*50.f,0,0}; q.Pos={d*40.f,5,0};
        w.Ball.Pos={d*30.f,0,BallRadius}; w.Ball.OwnerIdx=-1; w.Ball.Vel={d*24.f,0,.9f};
        k.FacingYawRad=d>0?PI_F:0;
        w.OnShotReleased(w.Players[9],w.Ball.Vel,false);
        if (scenario==1) k.FacingYawRad+=PI_F;
        if (scenario==2) p.Pos.X=d*51.f;
        if (scenario==3) p.Pos.Y=.46f;
        if (scenario==4) w.Ball.Pos.Z=3.1f;
        if (scenario==5) { p.AnimState=EActionAnim::SlideTackle; p.AnimTimer=.5f; }
        if (scenario==6) w.PendingShot.bHitTarget=false;
        REQUIRE(w.Screened()==(scenario==0));
        if (!scenario)
        {
            REQUIRE(w.Ref.Review.Affected==k.Index && w.Ref.Log.back().F.Victim==k.Index);
            REQUIRE(w.Ref.LastReason==Reason::OffsideScreen && w.SetPieceSpot.X==p.Pos.X);
        }
    }
    for (int scenario=0;scenario<4;++scenario)
    {
        auto w=scene(d);
        auto& p=w.Players[10]; auto& q=w.Players[12];
        p.Pos={d*42.f,0,0}; q.Pos={d*40.f,5,0};
        w.Ball.Pos={d*26.f,0,BallRadius}; w.Ball.OwnerIdx=-1;
        w.OnPassReleased(w.Players[9],{d*16.f,0,.26f},false);
        w.WorldStepCounter+=45;
        w.Ball.Pos={d*42.65f,0,BallRadius};
        q.Pos={d*43.2f,0,0}; q.FacingYawRad=d>0?PI_F:0;
        p.Vel={d*2.f,0,0};
        if (scenario==1) p.Vel={};
        if (scenario==2) q.StunTimer=.3f;
        if (scenario==3) q.FacingYawRad+=PI_F;
        REQUIRE(w.Screened()==(scenario==0));
        if (!scenario) REQUIRE(w.Ref.Review.Affected==q.Index && w.Ref.LastReason==Reason::OffsideDuel);
    }
    auto w=scene(d);
    auto& a=w.Players[10];
    a.Pos={d*42.f,1,0}; a.Vel={d*6.f,0,0}; a.StridePhase=PI_F*.5f;
    w.Players[12].Pos={d*42.1f,5.f,0};
    w.CaptureLine(w.Players[9]);
    const auto& l=w.Ref.Lines[0];
    REQUIRE(l.Part[a.Index]==Playable::Foot && l.Height[a.Index]<.2f && l.Edge[a.Index]>l.Line);
    a.AirLeapTimer=.3f; a.AnimState=EActionAnim::Header; a.FacingYawRad=d>0?0:PI_F;
    a.Pos.Z=.32f; a.Vel={}; w.CaptureLine(w.Players[9]);
    REQUIRE(l.Part[a.Index]==Playable::Head && l.Height[a.Index]>a.Profile.HeightM);
    a.AirLeapTimer=0; a.Pos.Z=0; a.AnimState=EActionAnim::Idle;
    w.CaptureLine(w.Players[9]);
    REQUIRE(l.Part[a.Index]==Playable::Torso && !(l.Candidates&(1u<<a.Index)));
}

static void delayed(int d)
{
    for(int i=0;i<8;++i)
    {
        auto w=scene(d);
        auto& A=w.Players[10]; auto& Keeper=w.Players[11];
        Keeper.Pos={d*51.f,0,0}; Keeper.Profile.bIsGK=true;
        for(auto& p:w.Players) if (p.Team && p.Slot) p.Pos={-d*11.f,11,0};
        w.Players[12].Pos={d*38.f,i==1?0.f:8.f,0};
        A.Pos={d*(i==2?39.1f:38.31f),-.5f,0}; A.Vel={d*4.f,0,0};
        w.Ball.Pos={d*28.f,3,BallRadius}; w.Ball.OwnerIdx=-1;
        w.OnPassReleased(w.Players[9],{d*15.f,-4,0},false);
        w.WorldStepCounter+=37;
        const int line=int(w.Ref.Lines[0].Step);
        const float spot=d*39.f;
        A.Pos.X=spot;
        if (i==1) w.Players[12].Pos.X=d*40.f;
        w.Ball.Pos={spot+d*.2f,-.5f,BallRadius}; w.Ball.OwnerIdx=w.Ball.LastTouchPlayerIdx=10;
        w.RecordTouch(10);
        if (i==1 || i==2)
        {
            REQUIRE(w.Phase==M::SetPiece && !w.Ref.DelayedFlag && count(w,"OFFSIDE")==1);
            continue;
        }
        REQUIRE(w.Phase==M::LivePlay && w.Ref.DelayedFlag && w.Ref.Review.Involved==10);
        REQUIRE(int(w.Ref.Review.Step)==line && w.TeamStats[0].PassesCompleted==0);
        REQUIRE(!count(w,"OFFSIDE") && !w.TeamStats[0].Offsides);
        A.Pos.X+=d*3.f;
        w.WorldStepCounter+=22;
        if (i==3)
        {
            w.Ball.OwnerIdx=11;
            w.HandleBallBoundariesAndGoals();
        }
        else if (i==4)
        {
            Laws::Incident foul{Reason::Slide,13,10,A.Pos};
            foul.Reckless=true;
            w.Incident(foul);
            REQUIRE(w.TeamStats[1].YellowCards==1 && !w.bIsPenaltyKick);
        }
        else if (i==5)
        {
            w.OnPassReleased(A,{d*6.f,3,0},false);
            w.HandleBallBoundariesAndGoals();
            REQUIRE(w.TeamStats[0].PassesAttempted==1);
        }
        else
        {
            w.Ball.OwnerIdx=-1;
            w.OnShotReleased(A,{d*25.f,1,.7f},false);
            REQUIRE(w.PendingShot.bActive && w.Ref.FlagShot && !w.HomeShots);
            w.WorldStepCounter+=26;
            if (i==6) { w.ResolveSave(Keeper); w.Ball.OwnerIdx=11; }
            else w.Ball.Pos={d*52.7f,i==7?6.f:0.f,1.1f};
            w.HandleBallBoundariesAndGoals();
        }
        REQUIRE(!w.Ref.DelayedFlag && w.Ref.DisallowedGoal==(i==0));
        REQUIRE(w.TeamStats[0].DisallowedGoals==int(i==0) && !w.TeamStats[1].DisallowedGoals);
        REQUIRE((w.Ref.Crew[0].Gesture==Signal::VideoReview)==(i==0));
        if (i==0) REQUIRE(w.Ref.Crew[0].Hold==177);
        REQUIRE(!w.HomeShots && !w.HomeGoals && !w.TeamStats[0].Shots && !w.TeamStats[0].XG);
        REQUIRE(!w.PlayerStats[Keeper.StatIdx].Saves && !count(w,"SHOT") && !count(w,"GOAL"));
        REQUIRE(w.Phase==M::SetPiece && w.Ref.Indirect && w.SetPieceTeam==1 && w.SetPieceSpot.X==spot);
        REQUIRE(w.TeamStats[0].Offsides==1 && count(w,"OFFSIDE")==1 && count(w,"DISALLOWED")==int(i==0));
        REQUIRE(int(w.Ref.Review.Step)==line && w.Ref.Review.Involved==10 && w.Ref.Review.Defender==12);
    }
}
static void discipline(int d)
{
    for (int kind=0;kind<4;++kind)
    {
        auto w=scene(d);
        for (auto& p:w.Players) if (p.Team && p.Slot) p.Pos={-15.f*d,22,0};
        auto& v=w.Players[9];
        v.Pos=w.Ball.Pos={(kind==0?35.f:36.f)*d,0,0};
        v.Vel={5.f*d,0,0};
        Laws::Incident f{Reason::Trip,12,9,v.Pos};
        f.PlayedBall=kind!=2; f.Serious=kind==3;
        w.Incident(f,false);
        REQUIRE(w.Ref.Log.front().F.Obvious);
        REQUIRE(w.bIsPenaltyKick==(kind!=0));
        REQUIRE(w.Players[12].bSentOff==(kind!=1));
        REQUIRE(w.TeamStats[1].YellowCards==(kind==1));
        REQUIRE(count(w,"PENALTY")==int(kind!=0));
        if (kind!=0) REQUIRE(w.SetPieceSpot.X==41.5f*d);
    }
    auto w=scene(d);
    w.IssueCard(w.Players[14],false);
    w.Ref.CardSignals.clear();
    FSimPlayerProfile sub=w.Players[14].Profile;
    sub.Id+=105556;
    std::string err;
    w.Config.bEnableAwaySubs=true;
    REQUIRE(w.QueueTeamSubstitution(1,3,sub,100,6,err));
    Laws::Incident f{Reason::Charge,14,9,{1.f,2.f,0.f}};
    f.Reckless=true;
    w.Incident(f,true);
    REQUIRE(!w.Ref.Advantage() && w.ShowingDismissal(14) && w.PendingAwaySubs.empty());
    REQUIRE(w.Ref.CardSignals.size()==2 && w.Ref.CardSignals[0]==15 && w.Ref.CardSignals[1]==-15);
    REQUIRE(w.PlayerStats[w.Players[14].StatIdx].RedCards==1);
    for(int i=0;i<18;++i) w.Step(SimFixedDt,{});
    REQUIRE(w.Ref.Crew[0].Gesture==Signal::Yellow);
    for(int i=0;i<73;++i) w.Step(SimFixedDt,{});
    REQUIRE(w.Ref.Crew[0].Gesture==Signal::Red);
    restart(w);
    REQUIRE(w.Players[14].bSentOff && !w.ShowingDismissal(14));
    auto h=scene(d);
    h.IssueCard(h.Players[11],true);
    h.CompleteDismissals();
    REQUIRE(!h.Players[11].bSentOff && h.Players[11].Profile.bIsGK);
    REQUIRE(h.Ref.SlotSwaps[1]>=12 && h.Players[h.Ref.SlotSwaps[1]].bSentOff);
    for (int i=12;i<22 && !h.Ref.Abandoned;++i) if (!h.Players[i].bSentOff) h.IssueCard(h.Players[i],true);
    REQUIRE(h.Ref.Abandoned && h.Phase==M::FullTime && !h.IsClockRunning() && count(h,"ABANDONED")==1);
}

static void advantage(int d)
{
    for (int variant=0;variant<7;++variant)
    {
        auto w=scene(d);
        auto& v=w.Players[9];
        auto& q=w.Players[14];
        Laws::Incident f{Reason::Trip,14,9,{0,0,BallRadius}};
        f.Reckless=variant<=2;
        f.Promising=variant==3;
        if (variant>=4)
        {
            for(auto& p:w.Players) if (p.Team && p.Slot) p.Pos={-15.f*d,22,0};
            f.At=w.Ball.Pos=v.Pos={39.f*d,0,BallRadius};
            f.PlayedBall=true;
            if (variant==6)
            {
                w.Ball.OwnerIdx=-1;
                w.Ball.Vel={23.f*d,0,0};
                w.OnShotReleased(v,w.Ball.Vel,false);
                f.Why=Reason::Handling;
                f.Obvious=true;
            }
        }
        w.Incident(f);
        REQUIRE(w.Ref.Advantage() && w.Phase==M::LivePlay && w.Ref.Crew[0].Gesture==Signal::Advantage);
        auto& clock=w.Periods[0];
        clock.Ticks=45*w.TicksPerMinute();
        clock.Announced=0;
        clock.Target=0;
        w.CheckPeriodWhistle();
        REQUIRE(w.Phase==M::LivePlay);
        if (variant==0 || variant==6)
        {
            if (variant==6) {w.AssessBenefit(); REQUIRE(w.Ref.Advantage());}
            w.Ball.OwnerIdx=q.Index;
            w.AssessBenefit();
            REQUIRE(!w.Ref.Advantage() && w.Phase==M::SetPiece && w.SetPieceTeam==0);
            REQUIRE(w.bIsPenaltyKick==(variant==6));
            REQUIRE(count(w,"RECALL")==1 && w.TeamStats[1].YellowCards==1);
            REQUIRE(w.TeamStats[0].PenaltiesWon==int(variant==6));
        }
        if (variant==1)
        {
            w.AI.Control.Contested=false;
            w.Ball.Pos.X=4.f*d; v.Pos.X=3.6f*d;
            for(int i=0; i<12; ++i) { ++w.WorldStepCounter; w.AssessBenefit(); }
            REQUIRE(!w.Ref.Advantage() && !count(w,"CARD") && w.Ref.ToBook.size()==1);
            w.AwardSetPiece(K::ThrowIn,0,{5,34,BallRadius});
            REQUIRE(w.TeamStats[1].YellowCards==1 && count(w,"CARD")==1 && w.Ref.ToBook.empty());
            w.CheckPeriodWhistle();
            REQUIRE(w.Ref.CloseAfterSignal && !w.IsClockRunning() && w.Phase==M::SetPiece);
            for (int i=0;i<30;++i) w.Step(SimFixedDt,{});
            REQUIRE(w.Ref.Crew[0].Gesture==Signal::Yellow);
            for (int i=0;i<200 && w.Phase==M::SetPiece;++i) w.Step(SimFixedDt,{});
            REQUIRE(w.Phase==M::HalfTime && !w.IsClockRunning() && w.Ref.Crew[0].Gesture==Signal::End);
        }
        if (variant>=2 && variant<6)
        {
            w.Ball.OwnerIdx=-1;
            w.OnShotReleased(v,{d*22.f,0,.65f},false);
            REQUIRE(!w.Ref.Advantage() && !count(w,"CARD"));
            w.Ball.Pos={53.f*d,variant==5?5.f:0.f,.9f};
            w.HandleBallBoundariesAndGoals();
            REQUIRE(w.HomeGoals==(variant!=5));
            REQUIRE(count(w,"CARD")==int(variant==2 || variant==5));
            REQUIRE(w.Ref.ToBook.empty() && !w.TeamStats[1].RedCards);
        }
        REQUIRE(w.TeamStats[0].Advantages==1 && !w.TeamStats[1].Advantages);
        REQUIRE(w.TeamStats[0].AdvantagesPlayed==int(variant>0 && variant<6));
        REQUIRE(w.TeamStats[0].AdvantagesRecalled==int(variant==0 || variant==6));
    }
    auto w=scene(d);
    auto& q=w.Players[14];
    Laws::Incident f{Reason::Slide,14,9,{0,0,BallRadius}};
    f.Serious=true;
    w.Incident(f);
    REQUIRE(!w.Ref.Advantage() && q.bSentOff);
    auto h=scene(d);
    for(auto& p:h.Players) if (p.Team && p.Slot) p.Pos={-15.f*d,22,0};
    f.At=h.Ball.Pos=h.Players[9].Pos={40.f*d,0,BallRadius};
    h.Incident(f);
    REQUIRE(h.Ref.Advantage());
    h.OnShotReleased(h.Players[9],{d*20.f,0,0},false);
    h.RecordTouch(14);
    REQUIRE(h.Ref.LastReason==Reason::Reentry && h.Ref.Indirect && h.Players[14].bSentOff);
}

static const Incident& decisionOf(const FSimMatchWorld& w,Call outcome)
{
    for(auto i=w.Ref.Log.rbegin();i!=w.Ref.Log.rend();++i) if(i->Outcome==outcome) return i->F;
    std::fprintf(stderr,"missing decision %d\n",int(outcome));
    std::abort();
}

static void linkedFouls(int d)
{
    const auto space=[d](FSimMatchWorld& w,float x)
    {
        for(auto& p:w.Players) if (p.Team && p.Slot) p.Pos={-14.f*d,22,0};
        w.Ball.Pos=w.Players[9].Pos={x*d,0,BallRadius};
        w.AI.Control.Contested=false;
    };
    // A penalty must not turn into a free kick through another foul,
    // and two independent reckless actions can mean two yellows and a red.
    for(int variant=0;variant<3;++variant)
    {
        auto w=scene(d);
        space(w,37.f);
        Incident f{Reason::Trip,14,9,w.Ball.Pos};
        f.Reckless=f.PlayedBall=true;
        w.Incident(f);
        REQUIRE(w.Ref.Advantage() && w.Ref.Pending.Penalty);
        w.WorldStepCounter+=4;
        w.Incident(f); // same continuing impact
        REQUIRE(w.Ref.Advantage() && count(w,"FOUL")==1 && w.TeamStats[1].Fouls==1);
        w.WorldStepCounter+=11;
        Incident g{Reason::Slide,variant==0?14:variant==1?15:9,variant==2?14:9,{35.7f*d,0,BallRadius}};
        g.Reckless=true;
        w.Incident(g);
        REQUIRE(w.bIsPenaltyKick && w.SetPieceTeam==0 && count(w,"RECALL")==1 && count(w,"PENALTY")==1);
        REQUIRE(w.TeamStats[0].AdvantagesRecalled==1 && w.TeamStats[0].AdvantagesPlayed==0);
        REQUIRE(w.TeamStats[0].Fouls+w.TeamStats[1].Fouls==2 && count(w,"CARD")==2);
        REQUIRE(w.Ref.ToBook.empty() && !w.Ref.Advantage() && count(w,"FOUL")==2);
        REQUIRE(w.Players[14].bSentOff==(variant==0));
        REQUIRE(decisionOf(w,Call::Additional).Offender==g.Offender);
        REQUIRE(decisionOf(w,Call::Recall).Benefit==BenefitEnd::OriginalFoul);
        if (variant==0)
        {
            REQUIRE(w.Ref.CardSignals.size()==3 && w.Ref.CardSignals[0]==15 &&
                w.Ref.CardSignals[1]==15 && w.Ref.CardSignals[2]==-15);
            REQUIRE(w.RestartTicks>=235 && w.TeamStats[1].YellowCards==2 && w.TeamStats[1].RedCards==1);
        }
    }
    {
        auto w=scene(d);
        space(w,35.5f);
        // A covering defender makes this a promising run, not a certain goal.
        w.Players[15].Pos={42.f*d,.2f,0};
        Incident f{Reason::Trip,14,9,w.Ball.Pos};
        f.Reckless=true; w.Incident(f);
        REQUIRE(w.Ref.Advantage() && !w.Ref.Pending.Penalty && !w.Ref.Pending.Obvious);
        w.WorldStepCounter+=12;
        w.Ball.Pos=w.Players[9].Pos={36.2f*d,0,BallRadius};
        Incident g{Reason::Slide,14,9,w.Ball.Pos};
        g.Reckless=true; g.PlayedBall=true;
        w.Incident(g);
        REQUIRE(w.bIsPenaltyKick && count(w,"RECALL")==0 && count(w,"FOUL")==2);
        REQUIRE(w.Players[14].bSentOff && count(w,"CARD")==2 && w.TeamStats[0].AdvantagesPlayed==1);
        REQUIRE(decisionOf(w,Call::Realised).Benefit==BenefitEnd::BetterKick && w.Ref.ToBook.empty());
    }
    {
        auto w=scene(d);
        space(w,40.f);
        Incident f{Reason::Slide,14,9,w.Ball.Pos};
        f.Serious=true; w.Incident(f);
        w.OnShotReleased(w.Players[9],{d*20.f,0,0},false);
        REQUIRE(w.Ref.ToBook.size()==1 && w.CardsDue(14)>=2);
        // A legal-looking challenge is still involvement by a player awaiting red.
        auto& q=w.Players[14]; q.Pos=w.Ball.Pos+Vec3(0,.52f,0); q.Vel={0,-4,0};
        w.Ball.OwnerIdx=9; w.Players[9].FacingYawRad=0;
        w.ReviewCharge(q,w.Players[9],4.f,{0,-1,0});
        REQUIRE(w.Ref.Indirect && w.Ref.LastReason==Reason::Reentry && q.bSentOff && count(w,"CARD")==1);
        REQUIRE(w.TeamStats[1].Fouls==1 && !w.bIsPenaltyKick);
    }
    {
        auto w=scene(d); space(w,40.f);
        Incident f{Reason::Trip,14,9,w.Ball.Pos};
        f.PlayedBall=true; w.Incident(f);
        w.OnShotReleased(w.Players[9],{d*20.f,0,0},false);
        REQUIRE(w.Ref.ToBook.size()==1);
        w.RecordTouch(13,true,Intervention::Control);
        w.FlushCards(0);
        REQUIRE(count(w,"CARD")==1); // a later unrelated goal cannot undo the caution
    }
}

static void benefitQuality(int d)
{
    for(int k=0;k<8;++k)
    {
        auto w=scene(d);
        auto& v=w.Players[9];
        w.AI.Control.Contested=false;
        Incident f{Reason::Trip,14,9,w.Ball.Pos};
        w.Incident(f);
        REQUIRE(w.Ref.Advantage());
        w.Ball.Pos.X=4.f*d; v.Pos.X=3.6f*d;
        if (k==0) w.Players[16].Pos=w.Ball.Pos+Vec3(0,.93f,0);
        if (k==1) {w.Players[16].Pos=w.Ball.Pos+Vec3(.9f*d,2.1f,0); w.Players[16].Vel={0,-5,0};}
        if (k==2) {w.Ball.Pos.X=v.Pos.X=-4.4f*d;v.Vel.X=-2.f*d;}
        if (k==3) {w.OffsideMask=1u<<10;REQUIRE(w.Involvement(10,Reason::OffsideTouch));}
        if (k==5) {w.Ball.OwnerIdx=10;w.Players[10].Pos={0,15,0};} // stale owner far away
        if (k==6 || k==7) {w.Ball.OwnerIdx=-1;w.WorldStepCounter+=144;w.ActivePass.bActive=true;
            w.ActivePass.Team=0;w.AI.Team[0].Receiver=10;w.AI.Team[0].Flight=1.1f;
            w.AI.Team[0].PassAge=k==6?.72f:1.6f;}
        for (int j=1;j<=160 && w.Ref.Advantage();++j)
        {
            if (k==4 && j==11)
            {
                w.Ball.OwnerIdx=10;
                w.Players[10].Pos=w.Ball.Pos; w.Players[10].Vel={4.f*d,0,0};
            }
            if (k==6 && j==14)
            {
                REQUIRE(w.Ref.Advantage());
                w.ActivePass.bActive=false;
                w.Ball.OwnerIdx=10; w.Players[10].Pos=w.Ball.Pos;
                w.Players[10].Vel={4.f*d,0,0};
            }
            ++w.WorldStepCounter;
            w.AssessBenefit();
            if (k==4 && j==20) REQUIRE(w.Ref.Advantage()); // two short touches do not add up
        }
        REQUIRE(!w.Ref.Advantage() && w.TeamStats[1].Fouls==1);
        if(k==4 || k==6)
        {
            REQUIRE(w.Phase==M::LivePlay && decisionOf(w,Call::Realised).Benefit==BenefitEnd::OpenReceiver);
            REQUIRE(w.TeamStats[0].AdvantagesPlayed==1 && !count(w,"RECALL"));
        }
        else
        {
            REQUIRE(w.Phase==M::SetPiece && w.SetPieceTeam==0 && std::fabs(w.SetPieceSpot.X)<.001f);
            REQUIRE(w.TeamStats[0].AdvantagesRecalled==1 && count(w,"RECALL")==1);
            const auto how=decisionOf(w,Call::Recall).Benefit;
            REQUIRE(how==(k<2?BenefitEnd::UnderPressure:k==2?BenefitEnd::MovingBack:
                k==3?BenefitEnd::Offside:BenefitEnd::NoOpening));
        }
    }
    // Available defenders must be able to intervene on the actual path.
    for(int k=0;k<7;++k)
    {
        auto w=scene(d);
        for(auto& p:w.Players) if (p.Team && p.Slot) p.Pos={-14.f*d,22,0};
        auto& v=w.Players[9]; auto& q=w.Players[15];
        w.Ball.Pos=v.Pos={26.f*d,0,BallRadius};
        v.Vel={6.f*d,0,0};
        if(k==1) q.Pos={32.f*d,0,0};
        if(k==2) {q.Pos={30.f*d,3.2f,0};q.Vel={d*1.f,-5.f,0};}
        if(k==3) {q.Pos={32.f*d,0,0};q.StunTimer=2.2f;}
        if(k==4) v.Vel={-2.f*d,1.f,0};
        if(k==5) {w.Ball.OwnerIdx=-1;w.Ball.Pos.X=32.f*d;w.Ball.Vel={20.f*d,0,0};}
        if(k==6) w.Ball.Pos.Y=v.Pos.Y=27.f;
        Incident f{Reason::Trip,14,9,v.Pos}; w.Incident(f,false);
        const auto& read=decisionOf(w,Call::Stop);
        REQUIRE(read.Obvious==(k==0 || k==3));
        REQUIRE(w.Players[14].bSentOff==read.Obvious);
        if (k==1 || k==2) REQUIRE(read.Cover>0);
        if (k==5) REQUIRE(!read.CanPlay);
    }
}

static void latePlayRead(int d)
{
    for(int half=1;half<=4;++half) for(int v=0;v<13;++v)
    {
        auto w=scene(d);
        w.Half=half;
        auto& clock=w.Periods[half-1];
        clock.Ticks=(half<=2?45:15)*w.TicksPerMinute()+4800;
        clock.Announced=1; clock.Target=400;
        auto& passer=w.Players[5]; passer.StrikeType=2;
        w.Ball.LastTouchPlayerIdx=5; w.Ball.OwnerIdx=-1;
        w.Ball.Pos={-d*39.f,0,1};
        w.Ball.Vel={22.f*d,0,7};
        w.OnPassReleased(passer,w.Ball.Vel,true);
        w.CheckPeriodWhistle();
        REQUIRE(w.WhistleRead.Reason==EEndPlay::UnsafeEnd && w.Phase==M::LivePlay);
        auto& ctl=w.AI.Control;
        auto& claim=ctl.Claim[v==1 || v==4 ? 0:1];
        ctl.Advantage=v==1 || v==4?0:1;
        claim.Player=ctl.Advantage?20:8;
        claim.Point={d*(ctl.Advantage?-19.f:18.f),2.f,0};
        claim.ContactSec=(v==2?.45f:1.1f);
        if(v==4)w.Players[8].Vel.X=5.f*d;
        w.Ball.Pos.X=-14.f*d;
        w.CheckPeriodWhistle();
        REQUIRE(w.Phase==M::LivePlay && !w.Ref.CloseAfterSignal && clock.ExitThreat==1);
        REQUIRE(w.WhistleRead.Reason==(ctl.Advantage?EEndPlay::SecondBall:EEndPlay::RunOn));
        claim={}; ctl.Advantage=-1;
        ++w.WorldStepCounter; w.CheckPeriodWhistle();
        REQUIRE(w.Phase==M::LivePlay);
        w.WorldStepCounter+=13;
        if(v==3) {w.Ball.LastTouchPlayerIdx=18;w.RecordTouch(18,false,Intervention::Deflection);}
        if(v==5)w.Ref.DelayedFlag=true;
        if(v==6)w.Ref.ContactTeam=0;
        if(v==7)w.Ref.Pending={Reason::Charge,13,7,{}};
        if(v==8)w.Ball.Pos.X=-17.5f*d;
        if(v==9)ctl.Contested=true;
        if(v==10)w.AI.ReboundTime=.28f;
        if(v==11)
        {
            Incident late{Reason::Trip,15,7,{}};late.Reckless=true;
            w.Ref.ToBook.push_back(late);
        }
        if(v==12)
        {
            auto& plan=w.AI.Team[0]; plan.Receiver=7; plan.Passer=5;
            plan.Flight=1.6f; plan.Destination={29.f*d,0,0};
            w.Players[7].Vel.X=5.f*d;
        }
        w.CheckPeriodWhistle();
        if(v==0 || v==1 || v==11)
        {
            REQUIRE(clock.Whistle==EPeriodWhistle::Clearance && !w.IsClockRunning());
            REQUIRE(w.WhistleRead.Reason==EEndPlay::AtClearance && w.WhistleRead.Release==200u);
            if(v==11)
            {
                REQUIRE(w.Ref.CloseAfterSignal && w.Phase==M::SetPiece && w.Ref.ToBook.empty());
                const int frozen=clock.Ticks;
                for(int j=0;j<30;++j)w.Step(SimFixedDt,{});
                REQUIRE(w.Ref.Crew[0].Gesture==Signal::Yellow && count(w,"CARD")==1);
                for(int j=0;j<180 && w.Phase==M::SetPiece;++j)w.Step(SimFixedDt,{});
                REQUIRE(!w.Ref.CloseAfterSignal && clock.Ticks==frozen && clock.Whistle==EPeriodWhistle::Clearance);
                REQUIRE(w.Ref.Crew[0].Gesture==Signal::End && w.Ref.CardSignals.empty());
                int whistles=0;
                for(uint64_t j=1;j<=w.BallEventSerial();++j)
                    if(const auto* e=w.BallEventAt(j)) whistles+=e->Kind==EBallEventKind::Whistle;
                REQUIRE(whistles==1);
            }
        }
        else REQUIRE(w.Phase==M::LivePlay && clock.Whistle==EPeriodWhistle::None);
    }
    auto w=scene(d);
    auto& old=w.AI.Team[0];
    old.Receiver=6;old.Passer=8;old.Destination={28.f*d,0,0};old.Flight=1.2f;
    w.Players[6].Vel={5.f*d,0,0};w.Players[9].Vel={.05f*d,0,0};
    REQUIRE(!w.ActiveCounter(0)); // someone else's stale plan
    w.Ball.OwnerIdx=-1;w.Ball.LastTouchPlayerIdx=9;w.Ball.Vel={20.f*d,0,0};
    REQUIRE(!w.ActiveCounter(0));
    w.Ball.LastTouchPlayerIdx=8; REQUIRE(w.ActiveCounter(0));
}

static void keeper(int d)
{
    auto w=scene(d);
    auto& k=w.Players[0];
    k.Pos={-d*49.f,-1,0};
    w.Ball.OwnerIdx=0; w.Ball.Pos=k.Pos;
    k.HoldTime=9;
    for(int j=1;j<=480;++j)
    {
        REQUIRE(!w.CheckKeeperTime());
        if(j==179) REQUIRE(w.Ref.Crew[0].Gesture!=Signal::Count);
        if(j==180) REQUIRE(w.Ref.Crew[0].Gesture==Signal::Count);
    }
    REQUIRE(w.CheckKeeperTime() && w.SetPieceType==K::CornerKick && w.SetPieceTeam==1);
    REQUIRE(w.Ref.LastReason==Reason::KeeperDelay && count(w,"KEEPER_DELAY")==1);
    settle(w);
    REQUIRE(w.SetPieceSpot.Y<0 && w.SetPieceSpot.X*d<0);
    for (auto why:{Reason::BackPass,Reason::ThrowToKeeper,Reason::KeeperRepeat,Reason::KeeperOutside,Reason::None})
    {
        auto h=scene(d);
        auto& k2=h.Players[0];
        auto& p=h.Players[8];
        h.Ball.Pos=k2.Pos={-d*49.f,-1,0};
        h.AI.Team[0].Receiver=0;
        if (why==Reason::BackPass || why==Reason::None || why==Reason::ThrowToKeeper)
        {
            h.OnPassReleased(p,{-18.f*d,0,0},false,why==Reason::ThrowToKeeper?K::ThrowIn:K::None);
            if(why==Reason::None) h.RecordTouch(14,false);
        }
        if (why==Reason::KeeperRepeat) h.Ref.Rehandle=0;
        if (why==Reason::KeeperOutside)
        {
            h.Ball.Pos.X=-35.95f*d;
            REQUIRE(!h.CheckHands(k2)); // Part of the ball still overlaps the penalty area.
            h.Ball.Pos.X=-35.87f*d;
        }
        REQUIRE(h.CheckHands(k2)==(why!=Reason::None));
        REQUIRE(h.Ref.LastReason==why);
        if (why==Reason::None) continue;
        REQUIRE(!h.bIsPenaltyKick && h.SetPieceTeam==1 && h.Ref.Indirect==(why!=Reason::KeeperOutside));
        if (h.Ref.Indirect) REQUIRE(h.SetPieceSpot.X*d==-47.f);
    }
}

static void returnBall(int d)
{
    for (int team:{0,1})
    {
        const float q=float(team?-d:d);
        const float edge=GoalHalfY+16.5f;
        for (int side:{-1,1})
        {
            const auto near=Vec3(-q*35.93f,(edge+.07f)*side,0);
            const auto far=Vec3(-q*35.91f,(edge+.09f)*side,0);
            REQUIRE(Box(near,-q,BallRadius) && Keeping::InArea(near,q));
            REQUIRE(!Box(far,-q,BallRadius) && !Keeping::InArea(far,q));
            for(int outside:{0,1})
            {
                auto w=scene(d);
                auto& g=w.Players[team*11];
                g.Pos={-q*(outside?37.f:35.7f),edge*side,0};
                w.Ball.Pos=outside?far:near;
                REQUIRE(w.CheckHands(g)==bool(outside));
                if(outside) REQUIRE(w.Ref.LastReason==Reason::KeeperOutside && !w.Ref.Indirect);
            }
        }
        for(int variant=0;variant<12;++variant)
        {
            auto w=scene(d);
            const int index=team*11;
            auto& giver=w.Players[index+3];
            auto& g=w.Players[index];
            auto& p=w.AI.Team[team];
            g.Pos={-q*48.f,5.f,0};
            w.Ball.Pos=giver.Pos={-q*48.f,-5.f,0}; // level pass, not necessarily backwards
            w.Ball.LastTouchTeam=team; w.Ball.LastTouchPlayerIdx=giver.Index;
            w.Ball.Vel={0.f,14.f,.2f}; w.Ball.OwnerIdx=-1;
            p.Passer=giver.Index; p.Receiver=index;
            if(variant==1 || variant==8 || variant==9) p.Receiver=-1;
            if(variant==2) p.Receiver=index+8;
            if(variant==3) giver.AnimState=EActionAnim::Header;
            if(variant==7) p.Passer=index+5; // stale receiver
            if(variant==8) w.Players[index+8].Pos={-q*48.f,0.f,0};
            if(variant==9) w.Ball.Vel={q*3,12.f,1.f};
            const bool Throw=variant==10 || variant==11;
            w.OnPassReleased(giver,w.Ball.Vel,variant==4,Throw?K::ThrowIn:K::None);
            const unsigned from=w.WorldStep();
            w.WorldStepCounter+=40;
            if(variant==5 || variant==11) w.RecordTouch(team?4:15,false); // a deflection counts
            w.Ball.Pos=g.Pos+Vec3(.2f*q,0,.5f);
            if (variant==6)
            {
                REQUIRE(w.Ref.HandsRestricted==index);
                w.RecordTouch(index,true); // trap is not a release
                REQUIRE(w.Ref.HandsRestricted==index);
                g.AnimState=EActionAnim::KickPass;g.StrikeType=2;
                w.Ball.Vel={-q*2.f,1.f,.5f}; // attempted clearance goes backwards
                w.OnPassReleased(g,w.Ball.Vel,true,K::None);
            }
            const bool Prohibited=variant==0 || variant==1 || variant==10;
            REQUIRE(w.CheckHands(g)==Prohibited);
            if(!Prohibited) continue;
            REQUIRE(w.Ref.Indirect && !w.bIsPenaltyKick && w.SetPieceTeam==1-team);
            const auto& incident=decisionOf(w,Call::Stop);
            REQUIRE(incident.Why==(Throw?Reason::ThrowToKeeper:Reason::BackPass));
            REQUIRE(incident.Source.From==giver.Index && incident.Source.Delivered==from);
            REQUIRE(incident.Source.Named==(variant!=1));
            REQUIRE(!count(w,"YELLOW") && !count(w,"RED"));
            REQUIRE(std::fabs(w.SetPieceSpot.X+q*47.f)<.01f);
        }
        auto w=scene(d);
        auto& g=w.Players[team*11];
        w.Ball.Pos=g.Pos={-q*47,3.f,0}; w.Ball.OwnerIdx=g.Index;
        g.HoldTime=.2f;
        REQUIRE(!w.CheckKeeperTime());
        g.HoldTime=0;
        REQUIRE(!w.CheckKeeperTime() && w.Ref.Rehandle==g.Index);
        g.AnimState=EActionAnim::KickPass;g.StrikeType=2;
        w.OnPassReleased(g,{q*9,0,0},true,K::None);
        REQUIRE(w.CheckHands(g) && w.Ref.LastReason==Reason::KeeperRepeat);
    }
}

static void delays(int d)
{
    FPlayerInputCmd wait; wait.bWaitForOutlet=true;
    for(auto k:{K::ThrowIn,K::GoalKick}) for(int side:{-1,1})
    {
        auto w=scene(d);
        w.Config.bHumanControlsHome=true;
        const auto spot=k==K::ThrowIn?Vec3(7.f,34.f*side,BallRadius):Vec3(-47.f*d,4.f*side,BallRadius);
        w.AwardSetPiece(k,0,spot);
        REQUIRE(!w.CanWaitForOutlet() && !w.RestartDelay());
        settle(w);
        REQUIRE(w.CanWaitForOutlet());
        const int ticks=w.Clock().Ticks;
        const int actor=w.Ball.OwnerIdx;
        auto regular=w;regular.Config.bHumanControlsHome=false;
        for(int j=0;j<240 && regular.Phase==M::SetPiece;++j) regular.Step(SimFixedDt,wait);
        REQUIRE(regular.Ref.DelaySteps==0 && regular.Phase==M::LivePlay && !count(regular,"DELAY"));
        for(int j=0;j<740 && w.Ref.DelaySteps<600;++j)
        {
            w.Step(SimFixedDt,wait);
            REQUIRE(w.Clock().Ticks==ticks && !w.IsClockRunning());
            if (w.Ref.DelaySteps==300) REQUIRE(!w.Ref.Countdown());
            if (w.Ref.DelaySteps==301) REQUIRE(w.Ref.Countdown()==5);
        }
        REQUIRE(w.Ref.DelaySteps==600 && w.Ref.Countdown()==1);
        auto delivered=w;
        FPlayerInputCmd release; release.bPassPressed=true;
        delivered.Step(SimFixedDt,release);
        for(int j=0;j<125 && delivered.Phase==M::SetPiece;++j) delivered.Step(SimFixedDt,{});
        REQUIRE(delivered.Phase==M::LivePlay && !count(delivered,"DELAY") && !delivered.Ref.Countdown());
        auto committed=w;
        committed.PhaseTimer=.56f;
        // Even a late takeover still needs an explicit delivery.
        REQUIRE(committed.CanWaitForOutlet());
        committed.Step(SimFixedDt,release);
        REQUIRE(!committed.CanWaitForOutlet() && !committed.RestartDelay());
        REQUIRE(!committed.Ref.Countdown() && committed.PhaseTimer<.56f);
        auto impeded=w;
        impeded.Players[14].Pos=spot;
        impeded.Step(SimFixedDt,wait);
        REQUIRE(!impeded.Ref.DelaySteps && !count(impeded,"DELAY"));
        REQUIRE(impeded.SetPieceTeam==0 && !impeded.Ref.Countdown());
        w.Step(SimFixedDt,wait);
        REQUIRE(count(w,"DELAY")==1 && !count(w,"YELLOW") && w.SetPieceTeam==1);
        REQUIRE(w.Ref.LastReason==Reason::Countdown && decisionOf(w,Call::Stop).Offender==actor);
        REQUIRE(w.Clock().Ticks==ticks && (w.SetPieceType==(k==K::ThrowIn?K::ThrowIn:K::CornerKick)));
        REQUIRE(k==K::ThrowIn?(w.SetPieceSpot-spot).Len2D()<.02f:
                w.SetPieceSpot.Y*side==PitchHalfY && w.SetPieceSpot.X*d==-PitchHalfX);
    }
    auto w=scene(d);
    w.Config.bHumanControlsHome=true;
    auto& g=w.Players[0];g.Pos={-47.f*d,2.f,0};
    g.ContactBall=w.Ball.Pos=g.Pos+Vec3(0,0,1.15f);
    w.Ball.OwnerIdx=w.Ball.LastTouchPlayerIdx=w.HumanControlledIdx=0;w.Ball.LastTouchTeam=0;
    w.KeeperControl(g);
    const float duration=g.HoldTime;
    REQUIRE(w.CanWaitForOutlet() && duration<7.f);
    for(int i=0;i<480;++i)
    {
        w.Step(SimFixedDt,wait);
        REQUIRE(w.Phase==M::LivePlay && w.Ref.HoldSteps==i+1);
    }
    REQUIRE(w.Ref.Countdown()==1);
    w.Step(SimFixedDt,wait);
    REQUIRE(w.Phase==M::SetPiece && count(w,"KEEPER_DELAY")==1 && w.SetPieceType==K::CornerKick);
    REQUIRE(w.SetPieceSpot.Y==PitchHalfY && !w.Ref.Countdown());
}

static void deliveryFraming()
{
    struct Route { Vec3 a,b; int kind; };
    const Route runs[]={
        {{-5,31,0},{13,-28,0},1}, {{-5,-31,0},{13,28,0},1},
        {{-46,5,0},{7,8,0},1}, {{-48,0,0},{-12,26,0},1},
        {{17,6,0},{35,-11,0},0}, {{6,-18,0},{30,7,0},0},
        {{47,23,0},{38,-3,0},0}, {{45,-17,0},{29,2,0},0},
        {{39,29,0},{45,-8,0},2}, {{45,-30,0},{44,7,0},2},
        {{-15,7,0},{24,-8,0},1}, {{-32,-4,0},{-1,5,0},1},
        {{-21,13,0},{10,6,0},0}, {{-35,23,0},{-7,11,0},0},
        {{-23,31,0},{8,31,0},0}, {{-6,30,0},{33,31,0},1}
    };
    constexpr float dt=1.f/30;
    for (float aspect:{4.f/3,16.f/9,21.f/9,32.f/9})
    {
        int frames=0,hidden[2]{},pair[2]{};
        float edge[2]{},zoom=0;
        auto w=scene();
        for (const auto& pass:runs) for(int dir:{-1,1})
        {
            w.HomeAttackDir=dir;
            auto& b=w.Ball;
            const Vec3 from{dir*pass.a.X,pass.a.Y,BallRadius},to{dir*pass.b.X,pass.b.Y,pass.kind==2?1.16f:.27f};
            const auto delta=to-from;
            const float span=delta.Len2D();
            const float duration=pass.kind==0?span/23.f:Tactics::AirTime(span,.95f,pass.kind==2);
            const auto axis=delta.Norm2D();
            b={}; b.Pos=from; b.OwnerIdx=8; b.LastTouchTeam=0; b.LastTouchPlayerIdx=8;
            w.Players[9].Pos={to.X,to.Y,0};
            auto& plan=w.AI.Team[0];
            plan.Receiver=9; plan.Passer=8;
            plan.Destination=to; plan.Flight=duration; plan.PassAge=0;
            auto start=MatchView(w,0,aspect);
            auto regular=MatchView(w,0,aspect,false);
            REQUIRE((regular.Aim-start.Aim).Len()<1.e-4f && regular.Fov==start.Fov);
            FMatchView view[2]={start,start};
            b.OwnerIdx=-1; b.Spin={axis.Y*10.f,-axis.X*10.f,0};
            b.Vel=pass.kind==0?axis*27.f:PlanFlight(delta,b.Spin,duration,35.f);
            for (int n=0;n<duration*30;++n)
            {
                for(int step=0;step<4;++step) AdvanceBall(b,dt*.25f,0,0);
                if (std::fabs(b.Pos.X)>PitchHalfX || std::fabs(b.Pos.Y)>PitchHalfY) break;
                plan.PassAge+=dt;
                ++frames;
                for(int test:{0,1})
                {
                    const auto target=MatchView(w,0,aspect,bool(test));
                    auto& v=view[test];
                    const float u=std::clamp((b.Pos.Y-8.f)/25.f,0.f,1.f);
                    const float a=1.f-std::exp(-dt*(4.2f+5.8f*u*u*(3.f-2.f*u)));
                    v.Eye+=(target.Eye-v.Eye)*a;
                    v.Aim+=(target.Aim-v.Aim)*a;
                    v.Fov+=(target.Fov-v.Fov)*(1.f-std::exp(-6.f*dt));
                    const Vec3 ray=v.Aim-v.Eye, facing=ray*(1.f/ray.Len());
                    const Vec3 right=Vec3(-facing.Y,facing.X,0).Norm2D(), up=Vec3::Cross(facing,right);
                    auto ratio=[&](Vec3 p){
                        p=p-v.Eye;
                        const float size=Goal::Dot(facing,p)*std::tan(v.Fov*.00872664626f);
                        return size<=0?100.f:std::max(std::fabs(Goal::Dot(right,p)),aspect*std::fabs(Goal::Dot(up,p)))/size;
                    };
                    const float point=ratio(b.Pos);
                    edge[test]=std::max(edge[test],point);
                    hidden[test]+=point>.96f;
                    pair[test]+=point<=.96f && ratio(w.Players[9].Pos)<=.97f &&
                        ratio(w.Players[9].Pos+Vec3(0,0,1.90f))<=.97f;
                }
                zoom=std::max(zoom,std::fabs(view[0].Fov-view[1].Fov));
                REQUIRE((view[0].Eye-view[1].Eye).Len()<.0001f && std::fabs(view[1].Eye.Z-16.5f)<.0001f);
            }
        }
        std::printf("camera %.3f frames=%d clipped=%d/%d edge=%.3f/%.3f ball+target=%d/%d lens delta=%.2f\n",
            aspect,frames,hidden[0],hidden[1],edge[0],edge[1],pair[0],pair[1],zoom);
        std::fflush(stdout);
        REQUIRE(hidden[1]<=hidden[0] && pair[1]>=pair[0] && zoom<=4.501f);
    }
}

static void labels()
{
    using namespace YSim::Names;
    auto w=scene();
    auto& a=w.Players[12]; auto& b=w.Players[13];
    for (auto& p:w.Players) if (p.Team) p.Pos.Y=11;
    w.Ball.Pos={};
    a.Pos={1,0,0}; b.Pos={-1,0,0};
    a.Profile.Id=b.Profile.Id=w.Players[9].Profile.Id;
    REQUIRE(MatchNamePair(w)[1]==12);
    b.Pos.X=-.99f;
    REQUIRE(MatchNamePair(w)[1]==13);
    b.Care.Stage=FFieldAssessment::EStage::AtLine;
    REQUIRE(MatchNamePair(w)[1]==12);
    a.bSentOff=true;
    REQUIRE(MatchNamePair(w)[1]!=12);
    w.Ball.OwnerIdx=-1;
    REQUIRE(MatchNamePair(w)[0]==-1 && MatchNamePair(w)[1]==-1);
    for (double width:{360.,640.,960.,1280.,1920.})
        for (double aspect:{4./3,16./9,21./9,32./9})
            for (double fx:{0.,.1,.5,.99,1.}) for(double fy:{0.,.13,.54,.96,1.})
                for(double gap:{0.,-2.,8.,21.,100.})
                {
                    Point size{width,std::max(180.,width/aspect)};
                    Point h{width*fx,size.Y*fy};
                    std::array<Label,2> tags{{{h,98,24},{{std::clamp(h.X+gap,0.,width),h.Y},111,24}}};
                    YSim::Names::Box ball{h.X-10,h.Y+48,20,20};
                    auto r=Place(size,tags,ball);
                    REQUIRE(!r[0].Hits(r[1],3.));
                    for (auto& item:r)
                    {
                        REQUIRE(item.Visible() && item.X>=3. && item.Y>=3.);
                        REQUIRE(item.X+item.W<width && item.Y+item.H<size.Y);
                        REQUIRE(!item.Hits(ball));
                        for (const auto& tag:tags) REQUIRE(!item.Hits({tag.Head.X-3,tag.Head.Y,6.,13.}));
                    }
                }
}

static void following(int d)
{
    using Ch=FMatchTracking::Change;
    for (int i=0;i<22;++i)
    {
        auto w=scene(d);
        auto& p=w.Players[i];
        w.Players[(i+11)%22].Profile.Id=p.Profile.Id;
        FMatchTracking person,slot; slot.BySlot=true;
        person.Select(w,i); slot.Select(w,i);
        for (int dir:{-1,1})
        {
            w.HomeAttackDir=dir;
            REQUIRE(person.Update(w)==Ch::None && person.Target==i && slot.Update(w)==Ch::None);
            const auto v=MatchView(w,5+i,16.f/9);
            REQUIRE(std::fabs(v.Eye.Y)<37 && std::fabs(v.Eye.X)<56.5f);
        }
        p.Care.Stage=FFieldAssessment::EStage::AtLine;
        REQUIRE(person.Update(w)==Ch::Treatment && person.Waiting);
        REQUIRE(person.Update(w)==Ch::None && slot.Update(w)==Ch::Treatment);
        p.Care={};
        REQUIRE(person.Update(w)==Ch::Returned && !person.Waiting && slot.Update(w)==Ch::Returned);
        p.StatIdx=22;
        REQUIRE(person.Update(w)==Ch::Substituted && person.Target==-1);
        REQUIRE(slot.Update(w)==Ch::Successor && slot.Target==i && slot.Appearance==22);
        p.bSentOff=true;
        REQUIRE(slot.Update(w)==Ch::Dismissed && slot.Target==-1);
        person.Select(w,i);
        REQUIRE(person.Target==-1);
    }
    for (int team:{0,1})
    {
        auto w=scene(d);
        const int base=11*team;
        FMatchTracking sent,slot,fill;
        slot.BySlot=true;
        sent.Select(w,base); slot.Select(w,base);
        for(auto& p:w.Players) if (p.Team==team && p.Slot) p.Profile.GKSaving=p.Profile.GKReach=p.Slot==6?99.f:12.f;
        fill.Select(w,base+6);
        w.IssueCard(w.Players[base],true);
        w.CompleteDismissals();
        REQUIRE(sent.Update(w)==Ch::Dismissed && sent.Target==-1);
        REQUIRE(slot.Update(w)==Ch::Successor && slot.Target==base);
        REQUIRE(fill.Update(w)==Ch::Keeper && fill.Target==base);
    }
}

static void fieldAssessment(int d)
{
    auto meet=[d](FSimMatchWorld& w,int left,int right,float speed,float x=0.f) {
        w.Ball.OwnerIdx=-1;
        w.Ball.Pos={x,0,BallRadius};
        auto& a=w.Players[left];
        auto& b=w.Players[right];
        a.Pos={x-.27f*d,0,0}; b.Pos={x+.27f*d,0,0};
        a.Vel={speed*d,0,0}; b.Vel={-speed*d,0,0};
        w.ResolveContact(a,b);
    };
    for (int variant=0;variant<7;++variant)
    {
        auto w=scene(d);
        w.Config.bCoachSubstitutions=false;
        w.Config.bEnableAwaySubs=true;
        const int first=variant==2?0:9;
        const int second=variant==3?7:19;
        const bool partner=variant==4 || variant==5;
        meet(w,first,second,variant==1?4.f:5.86f,variant==2?-43.f*d:0.f);
        if (variant==1)
        {
            REQUIRE(w.Phase==M::LivePlay && !w.AssessmentTicks && !count(w,"ASSESS"));
            continue;
        }
        REQUIRE(w.Reacting() && w.SetPieceType==K::DroppedBall && w.AssessmentTicks==96);
        REQUIRE(w.Players[first].Care.Checking() && w.Players[second].Care.Checking());
        REQUIRE(count(w,"ASSESS")==2 && count(w,"DROP")==1);
        if (variant==2) REQUIRE(w.SetPieceTeam==0);
        const auto id=w.Players[first].StatIdx;
        auto sub=[&](){
            auto r=w.Players[first].Profile; r.Id=822017;
            std::string error;
            REQUIRE(w.QueueTeamSubstitution(0,first,r,96,30,error));
        };
        if (variant==4) sub();
        restart(w);
        REQUIRE(w.Clock().Assessment==96);
        REQUIRE(w.Clock().Lost==w.Clock().Discipline+w.Clock().Routine+w.Clock().Substitutions+w.Clock().Goals);
        const FPeriodBreakdown split(w,0);
        REQUIRE(split.AssessmentMs==14400 && split.RoutineMs==0);
        REQUIRE(w.TeamStats[0].Drops+w.TeamStats[1].Drops==1);
        if (variant==2 || variant==3 || variant==4)
        {
            REQUIRE(!w.Players[first].Unavailable() && !w.Players[second].Unavailable());
            REQUIRE(!w.AtLineCount && !count(w,"TREATMENT"));
            if (variant==4) REQUIRE(w.Players[first].Profile.Id==822017 && w.HomeSubsUsed==1);
            continue;
        }
        REQUIRE(w.AtLineCount==2 && count(w,"TREATMENT")==2);
        REQUIRE(!w.Players[first].bSentOff && w.Players[first].Unavailable());
        REQUIRE(w.Players[first].Pos.Y>PitchHalfY && w.Players[first].Care.TicksLeft==w.TicksPerMinute());
        REQUIRE(w.Ref.DropTo!=first && w.Ref.DropTo!=second);
        if (partner)
        {
            w.AwardSetPiece(K::ThrowIn,1,{d*5.f,PitchHalfY,BallRadius});
            sub();
            settle(w);
            REQUIRE(!w.AtLineCount && w.Players[first].Profile.Id==822017);
            REQUIRE(!w.Players[second].Unavailable() && count(w,"REENTER")==1);
            REQUIRE(!w.PlayerStats[id].bAwaitingPermission && !w.PlayerStats[id].bOnPitch);
            continue;
        }
        if (variant==6)
        {
            w.ClosePeriod();
            REQUIRE(w.Phase==M::HalfTime);
            w.StartPeriod();
            REQUIRE(!w.AtLineCount && count(w,"REENTER")==2);
            REQUIRE(w.Players[first].Profile.Id==w.PlayerStats[id].PlayerId);
            continue;
        }
        const auto ticks=w.PlayerStats[id].PlayedTicks;
        for (int i=1;i<w.TicksPerMinute();++i)
        {
            w.AdvanceClock();
            REQUIRE(w.AtLineCount==2 && w.Players[first].Care.TicksLeft==w.TicksPerMinute()-i);
        }
        w.Ref.Crew[0].Hold=0;
        w.Ball.Pos=w.Players[first].Care.Entry;
        w.Ball.Pos.Y=PitchHalfY-1.f;
        w.AdvanceClock();
        REQUIRE(w.Players[first].Care.Outside() && w.PlayerStats[id].PlayedTicks==ticks);
        w.Ball.Pos={0,0,BallRadius};
        for (int i=0;i<2;++i) { w.Ref.Crew[0].Hold=0; w.AdvanceClock(); }
        REQUIRE(count(w,"REENTER")==2 && !w.AtLineCount);
        REQUIRE(!w.Players[first].Unavailable() && !w.PlayerStats[id].bAwaitingPermission);
        REQUIRE(w.Players[first].Pos.Y==PitchHalfY && w.Players[first].Vel.Y<0);
        REQUIRE(w.Ref.Crew[0].Gesture==Signal::Beckon);
    }
    for (int variant=0;variant<6;++variant)
    {
        auto w=scene(d);
        const int kicker=w.PenaltyCandidate(0);
        const int patient=variant==3?kicker:(kicker==9?8:9);
        Incident f{Reason::Charge,14,patient,{(variant>=3?45.f:8.f)*d,0,0}};
        f.Step=w.WorldStep();
        f.Penalty=variant==3 || variant==4;
        f.Reckless=variant==2;
        w.Players[14].Profile.WeightKg=w.Players[patient].Profile.WeightKg=74.f;
        f.Closing=variant==1?3.f:9.f;
        if (variant==5) for (int i=1;i<5;++i) w.Players[i].bSentOff=true;
        w.Penalise(f,false);
        settle(w);
        REQUIRE(w.SetPieceType==K::FreeKick && w.bIsPenaltyKick==f.Penalty);
        REQUIRE(count(w,"ASSESS")==int(variant!=1));
        const bool leave=variant==0 || variant==4 || variant==5;
        REQUIRE(w.Players[patient].Care.Outside()==leave);
        REQUIRE(!w.Ref.Abandoned && !w.Players[patient].bSentOff);
        if (f.Penalty) REQUIRE(w.Ball.OwnerIdx==kicker);
    }
}

static void offBallRuns(int d)
{
    for (int side:{1,-1}) for (int team:{0,1}) for (bool corner:{false,true})
    for(bool reduced:{false,true})
    {
        auto w=scene(d);
        w.ClockRunning=false;
        const float D=w.Attack(team);
        if(reduced)
        {
            w.Players[11*team+7].bSentOff=true;
            w.Players[11*(1-team)+6].bSentOff=true;
        }
        const auto kind=corner?K::CornerKick:K::FreeKick;
        w.SetupSetPiece(kind,team,{D*(corner?52.f:29.f),side*(corner?33.f:4.f),BallRadius},false);
        auto start=w.Players;
        const auto ball=w.Ball.Pos;
        const auto seed=w.RngState;
        const auto time=w.Clock().Ticks;
        for (int k=0;k<99;++k)
        {
            w.PhaseTimer=(98-k)*SimFixedDt;
            w.StepRestartRuns(SimFixedDt);
            for (const auto& p:w.Players) if (!p.bSentOff)
            {
                REQUIRE(p.Vel.Len2D()<3.6f);
                if (p.Team!=team && corner) REQUIRE((p.Pos-Vec3(D*PitchHalfX,side*PitchHalfY,0)).Len2D()>=10.149f);
                if (p.InRestartWall || p.Index==w.Ball.OwnerIdx)
                    REQUIRE((p.Pos-start[p.Index].Pos).Len2D()<.001f);
            }
        }
        int runs=0,cover=0;
        for (const auto& p:w.Players)
        {
            const auto& move=w.RestartRuns[p.Index];
            if (p.bSentOff || p.InRestartWall) REQUIRE(move.Lead==0.f);
            if (move.Mark>=0)
            {
                REQUIRE(move.Lead<w.RestartRuns[move.Mark].Lead);
                REQUIRE(!w.Players[move.Mark].bSentOff && w.Players[move.Mark].Team!=p.Team);
            }
            if ((p.Pos-start[p.Index].Pos).Len2D()>.15f)
            {
                if (p.Team==team) ++runs; else ++cover;
            }
        }
        REQUIRE(runs>=2 && cover>=1);
        REQUIRE(w.RngState==seed && (w.Ball.Pos-ball).Len2D()==0 && w.Clock().Ticks==time);
        REQUIRE(!w.CheckRelease());
    }
}

static void goalFrameMatrix(int d)
{
    for (auto k:{K::ThrowIn,K::FreeKick,K::CornerKick,K::GoalKick,K::KickOff,K::DroppedBall})
    for (int mode=0;mode<1+(k==K::FreeKick);++mode)
    for (int end:{-1,1})
    for (int next:{-1,9,7,17})
    {
        auto w=scene(d);
        const bool indirect=mode==1;
        w.Ref.Indirect=indirect;
        w.SetPieceTeam=0;
        if (k==K::DroppedBall)
        {
            w.Ref.Delivery={k,-1,-1,false,false,w.WorldStep()};
            w.RecordTouch(9);
        }
        else w.TrackDelivery(w.Players[9],k,false);
        w.Ball.OwnerIdx=-1;
        const int X=end*d;
        w.Ball.Pos={X*(PitchHalfX-.24f),Goal::PostY,.8f};
        w.Ball.Vel={X*18.f,0,0};
        REQUIRE(AdvanceFreeBall(w.Ball,1.f/120,0,0) && w.Ball.Vel.X*X<0);
        w.WorldStepCounter+=30;
        if(next>=0)
        {
            w.Ball.Pos.X-=X*1.5f;
            w.RecordTouch(next);
            if(next==9 && k!=K::DroppedBall)
            {
                REQUIRE(w.Phase==M::SetPiece && w.Ref.LastReason==Reason::SecondTouch);
                REQUIRE(w.Ref.Indirect && w.SetPieceTeam==1 && !w.HomeGoals && !w.AwayGoals);
                continue;
            }
        }
        const bool touched=next>=0 && next!=9;
        if (touched) REQUIRE(w.Ref.Delivery.Kind==K::None);
        w.Ball.Pos={X*53.f,.6f,.5f};
        w.Ball.Vel={X*9.f,-1.f,0};
        w.HandleBallBoundariesAndGoals();
        const bool goal=touched || (end>0 && k!=K::DroppedBall && k!=K::ThrowIn && !indirect);
        REQUIRE(w.HomeGoals==int(goal && end>0) && w.AwayGoals==int(goal && end<0));
        REQUIRE(count(w,"GOAL")==int(goal));
        if(!goal) REQUIRE(w.SetPieceType==(end<0?K::CornerKick:K::GoalKick) && w.SetPieceTeam==1);
    }
}

static void freeKickWall(int d)
{
    for(int n:{2,3,4})
    {
        auto w=scene(d);
        const float x=n==2?14.f:n==3?22.f:28.f;
        w.SetupSetPiece(K::FreeKick,0,{x*d,0,BallRadius},false);
        REQUIRE(!w.CheckRelease());
        int wall=-1,counted=0;
        for (const auto& p:w.Players) if (p.InRestartWall)
        {
            ++counted; wall=p.Index;
            REQUIRE(p.Team==1 && (p.Pos-w.SetPieceSpot).Len2D()>=9.15f);
        }
        REQUIRE(wall>=0 && counted==n);
        auto& attacker=w.Players[w.Ball.OwnerIdx==8?9:8];
        attacker.Pos=w.Players[wall].Pos+Vec3(1.01f*d,0,0);
        REQUIRE(!w.CheckRelease());
        attacker.Pos.X-=d*.06f;
        REQUIRE(w.CheckRelease()==(n>=3));
        if (n>=3) REQUIRE(w.Ref.Indirect && w.SetPieceTeam==1 && w.Ref.LastReason==Reason::Wall);
    }
    for (int outcome=0;outcome<=4;++outcome)
    {
        auto w=scene(d);
        const Vec3 spot(22.f*d,1.f,BallRadius);
        w.Ref.Indirect=outcome>0;
        w.SetupSetPiece(K::FreeKick,0,spot,false);
        const int taker=w.Ball.OwnerIdx;
        REQUIRE(taker>=0);
        auto& t=w.Players[taker];
        t.StrikeRestart=K::FreeKick;
        t.StrikeType=outcome?1:3;
        t.ExitVelocity={d*28.f,-.8f,5.6f};
        const int defender=12;
        auto& p=w.Players[defender];
        p.Pos=spot+Vec3(d*(outcome==3?1.f:7.1f),0,0);
        if (outcome==4) w.PlayerStats[p.StatIdx].YellowCards=1;
        if (outcome>=3)
        {
            REQUIRE(w.CheckRelease() && !w.Ref.Advantage() && w.Ref.Indirect);
            REQUIRE(w.SetPieceTeam==0 && w.SetPieceType==K::FreeKick && w.Ref.LastReason==Reason::Encroachment);
            REQUIRE(p.bSentOff==(outcome==4));
            continue;
        }
        REQUIRE(!w.CheckRelease() && w.Ref.Advantage());
        w.Ball.OwnerIdx=-1; w.Ball.LastTouchTeam=0; w.Ball.LastTouchPlayerIdx=taker;
        if (!outcome) w.OnShotReleased(t,t.ExitVelocity,false);
        else w.OnPassReleased(t,t.ExitVelocity,false,K::FreeKick);
        w.FinishRestart();
        REQUIRE(w.Ref.Advantage() && !p.bSentOff && !w.TeamStats[1].YellowCards);
        if (outcome==0)
        {
            w.Ball.Pos={d*53.f,.7f,1.f};
            w.HandleBallBoundariesAndGoals();
            REQUIRE(w.HomeGoals==1 && w.TeamStats[0].AdvantagesPlayed==1 && count(w,"GOAL")==1);
        }
        else if(outcome==1)
        {
            w.Ball.OwnerIdx=defender;
            w.AssessBenefit();
            REQUIRE(w.Ref.Indirect && w.SetPieceTeam==0 && (w.SetPieceSpot-spot).Len2D()<.001f);
            REQUIRE(w.TeamStats[0].AdvantagesRecalled==1 && count(w,"RECALL")==1);
        }
        else
        {
            int receiver=taker==7?8:7;
            auto& a=w.Players[receiver];
            w.Ball.OwnerIdx=receiver;
            a.Pos={d*31.f,14.f,0}; a.Vel={d*2.f,0,0};
            w.Ball.Pos=a.Pos+Vec3(0,0,BallRadius);
            for(auto& q:w.Players) if(q.Team==1) q.Pos.Y=-5.f;
            w.AI.Control.Contested=false;
            for(int k=0;k<20;++k){ ++w.WorldStepCounter; w.AssessBenefit(); }
            REQUIRE(!w.Ref.Advantage() && w.TeamStats[0].AdvantagesPlayed==1);
            REQUIRE(w.Ref.ToBook.size()==1 && !w.TeamStats[1].YellowCards);
            w.FlushCards();
        }
        REQUIRE(!w.Ref.Advantage() && w.TeamStats[1].YellowCards==1);
    }
}

static void restarts(int d)
{
    for (auto kind:{K::ThrowIn,K::FreeKick,K::CornerKick,K::GoalKick,K::KickOff,K::DroppedBall})
    for (int outcome=0;outcome<3;++outcome)
    {
        auto w=scene(d);
        w.Ref.Indirect=kind==K::FreeKick;
        w.TrackDelivery(w.Players[9],kind,false);
        w.Ball.OwnerIdx=-1;
        if(outcome==2)
        {
            w.RecordTouch(9);
            REQUIRE(w.Ref.Indirect==(kind!=K::DroppedBall));
            if (kind!=K::DroppedBall) REQUIRE(w.Ref.LastReason==Reason::SecondTouch && w.SetPieceTeam==1);
            continue;
        }
        w.Ball.Pos={(outcome?-53.f:53.f)*d,0,BallRadius};
        w.SetPieceTeam=0;
        w.HandleBallBoundariesAndGoals();
        const bool legal=outcome==0 && (kind==K::GoalKick || kind==K::CornerKick || kind==K::KickOff);
        REQUIRE(w.HomeGoals==legal && w.AwayGoals==0);
        if(!legal) REQUIRE(w.SetPieceType==(outcome?K::CornerKick:K::GoalKick));
    }
    for (auto kind:{K::ThrowIn,K::GoalKick})
    {
        auto w=scene(d);
        w.AwardSetPiece(kind,0,kind==K::ThrowIn?Vec3(3,34,BallRadius):Vec3(-47.f*d,3,BallRadius));
        settle(w);
        for(int i=0; i<600; ++i) REQUIRE(!w.RestartDelay());
        REQUIRE(w.Ref.Crew[0].Gesture==Signal::Count);
        REQUIRE(w.RestartDelay() && w.SetPieceTeam==1 && w.Ref.LastReason==Reason::Countdown);
        REQUIRE(w.SetPieceType==(kind==K::ThrowIn?K::ThrowIn:K::CornerKick));
    }
    for(int i=0;i<3;++i)
    {
        auto w=scene(d);
        w.AwardSetPiece(K::ThrowIn,0,{2,34,BallRadius});
        settle(w);
        auto& t=w.Players[w.Ball.OwnerIdx];
        if (i==0) t.Pos.Y=33.6f;
        if (i==1) t.Pos.Z=.12f;
        if (i==2) w.Players[19].Pos={2,33,0};
        REQUIRE(w.CheckRelease() && w.SetPieceType==K::ThrowIn);
        REQUIRE(w.SetPieceTeam==(i<2) && w.TeamStats[1].YellowCards==(i==2));
    }
    auto w=scene(d);
    w.AwardSetPiece(K::FreeKick,0,{d*28.f,0,BallRadius});
    settle(w);
    REQUIRE(!w.CheckRelease());
    const auto wall=std::find_if(w.Players.begin(),w.Players.end(),[](const auto& p){return p.InRestartWall;});
    REQUIRE(wall!=w.Players.end());
    w.Players[w.Ball.OwnerIdx==8?9:8].Pos=wall->Pos+Vec3(0,.6f,0);
    REQUIRE(w.CheckRelease() && w.Ref.LastReason==Reason::Wall && w.Ref.Indirect && w.SetPieceTeam==1);
}


static void assistants(int d)
{
    for(int variant=0;variant<4;++variant)
    {
        auto w=scene(d);
        w.Ball.Pos={0,0,BallRadius};
        w.Ball.OwnerIdx=-1;
        w.Ball.Vel={d*25.f,0,0};
        w.Ref.Crew[0].Pos={d*.22f,0,0};
        REQUIRE(!w.FieldContacts({-d*.18f,0,BallRadius}));
        REQUIRE(w.Ball.Vel.X*d<0 && w.Ref.ContactLast==0);
        if(variant==0)
        {
            w.RecordTouch(9);
            REQUIRE(w.Ref.ContactTeam<0 && w.Phase==M::LivePlay);
            continue;
        }
        if(variant==1) w.RecordTouch(14);
        if(variant==2)
        {
            w.Ball.Pos={53.f*d,0,BallRadius}; w.HandleBallBoundariesAndGoals();
            REQUIRE(w.HomeGoals==0 && w.AwayGoals==0);
        }
        if(variant==3)
        {
            w.Ref.ContactAt={42.f*d,0,BallRadius};
            REQUIRE(w.CheckOfficialContact(0,true));
        }
        REQUIRE(w.SetPieceType==K::DroppedBall && w.SetPieceTeam==(variant==3) && count(w,"DROP")==1);
        settle(w);
        const auto to=w.Ref.DropTo;
        REQUIRE(to>=0 && (variant!=3 || to==11));
        for(const auto& p:w.Players) if(p.Index!=to) REQUIRE((p.Pos-w.SetPieceSpot).Len2D()>=4);
        const int ticks=w.Clock().Ticks;
        for(int j=0;j<170 && w.Phase==M::SetPiece;++j)
        {
            REQUIRE(!w.IsClockRunning());
            w.Step(SimFixedDt,{});
        }
        REQUIRE(w.Phase==M::LivePlay && w.IsClockRunning() && w.Clock().Ticks==ticks);
        REQUIRE(w.Ball.Pos.Z==BallRadius && w.Ball.OwnerIdx==-1);
    }
    auto w=scene(d);
    w.Ball.Pos={0,0,BallRadius};
    for(int j=0;j<420;++j) w.MoveOfficials(SimFixedDt);
    for(int i:{1,2})
    {
        const float side=i==1?1.f:-1.f;
        const auto& ar=w.Ref.Crew[i];
        REQUIRE(ar.Pos.Y*side>34.f && std::fabs(ar.Pos.X*side-w.OffsideLine(d==side?0:1))<.15f);
    }
}

static void viewingAngles(int d)
{
    auto w=scene(d);
    auto& ref=w.Ref.Crew[0];
    ref.Pos={-12.f,0.f,0.f};
    w.Ball.Pos={0.f,0.f,BallRadius};
    for(auto& p:w.Players) p.Pos.Y=12.f;
    auto& screen=w.Players[13];screen.Pos={-5.f,0,0};
    const auto point=Sight::Focus(w.Ball.Pos);
    const auto eye=ref.Pos+Vec3(0,0,Sight::EyeHeight(0));
    REQUIRE(Sight::Inspect(w,eye,point).Blocker==13);
    REQUIRE(Sight::Inspect(w,eye,point).Clearance<0);
    REQUIRE(Sight::Inspect(w,eye,point,0,13).Clearance>0);
    REQUIRE(std::fabs(Sight::Shift(w,ref,point))>1.f);
    screen.AnimState=EActionAnim::SlideTackle;
    REQUIRE(Sight::Inspect(w,eye,point).Clearance>0);
    screen.AnimState=EActionAnim::Idle;
    screen.Pos.Y=3.f;
    REQUIRE(!Sight::Shift(w,ref,point));
    for (int j=0;j<280;++j)
    {
        w.Ball.Pos.X=(j<135?50.f:-50.f)*d;
        const auto before=w.Ref.Crew;
        ++w.WorldStepCounter;
        w.MoveOfficials(SimFixedDt);
        for(int i:{0,1,2,3})
        {
            const auto& u=w.Ref.Crew[i];
            const auto view=MatchView(w,28+i,16.f/9.f);
            REQUIRE(u.Observing);
            if (i==1 || i==2)
            {
                const float side=i==1?1.f:-1.f;
                REQUIRE(std::sin(u.Yaw)*side<-.47f);
                REQUIRE((u.Pos-before[i].Pos).Len2D()<.142f);
            }
            REQUIRE(std::fabs(Sight::Angle(u.EyeYaw-u.Yaw))<=1.321f);
            REQUIRE(Vec3::Dot2D((view.Aim-view.Eye).Norm2D(),Sight::Facing(u))>.999f);
            if (before[i].Observing)
                REQUIRE(std::fabs(Sight::Angle(u.EyeYaw-before[i].EyeYaw))<.23f);
        }
    }
    for (int side:{-1,1})
    {
        auto r=scene(d);
        r.AwardSetPiece(K::ThrowIn,0,{d*6.f,side*34.f,BallRadius},false);
        const int assistant=side>0?1:2;
        bool saw=false;
        for(int i=1;i<72;++i)
        {
            r.Step(SimFixedDt,{});
            const auto& main=r.Ref.Crew[0]; const auto& ar=r.Ref.Crew[assistant];
            saw|=main.Partner==assistant && ar.Partner==0 && ar.Gesture==Signal::FlagThrow;
        }
        REQUIRE(saw && r.Ref.Crew[0].Partner<0);
        auto goal=scene(d);
        const int lead=d>0?1:2;
        goal.Ball.Pos={53.f*d,0,.6f};goal.Ball.OwnerIdx=-1;
        goal.Ball.LastTouchTeam=0;goal.Ball.LastTouchPlayerIdx=8;
        goal.Ref.Crew[lead].Pos.X=50.f*d;
        goal.HandleBallBoundariesAndGoals();
        REQUIRE(goal.Phase==M::GoalScored);
        bool confirmed=false;
        for(int j=0;j<110;++j)
        {
            goal.Step(SimFixedDt,{});
            const auto& ar=goal.Ref.Crew[lead];
            confirmed|=goal.Ref.Crew[0].Partner==lead && ar.Partner==0;
            REQUIRE(ar.Gesture==Signal::None);
        }
        REQUIRE(confirmed && goal.Ref.Crew[lead].Pos.X*d<46.f);
    }
}

static void offBall(int d)
{
    for(int k=0;k<8;++k)
    {
        auto w=scene(d);
        auto& receiver=w.Players[10];
        auto& screen=w.Players[15];
        receiver.Pos={39.f*d,0,0}; receiver.Vel={5.f*d,0,0};
        const bool hit=k!=1;
        screen.Pos={d*(hit?39.35f:39.70f),hit?.28f:.5f,0};
        screen.Vel={0,-3.8f,0};
        w.Ball.Pos={35.f*d,0,BallRadius};w.Ball.Vel={17.f*d,0,.1f};
        w.Ball.OwnerIdx=-1; w.ActivePass.bActive=true;
        w.ActivePass.Team=0;w.ActivePass.PasserIdx=9;
        auto& play=w.AI.Team[0];play.Passer=9;play.Receiver=10;
        play.PassAge=.28f;play.Flight=.69f;play.Destination={41.f*d,0,0};
        if(k==2) screen.Vel={}; // player already there
        if(k==3) w.Ball.Pos.X=39.2f*d; // both within playing distance
        if(k==4) screen.Vel={0,4,0}; // moving out of the way
        if(k==5) play.Receiver=7;
        if(k==6) w.ActivePass.bIsClearance=true;
        if(k==7) play.Destination={35.f*d,0,0}; // not crossing receiver's route
        w.ResolveContact(receiver,screen);
        if(k>1) {REQUIRE(!count(w,"FOUL") && w.Phase==M::LivePlay); continue;}
        REQUIRE(w.TeamStats[1].Fouls==1 && count(w,"FOUL")==1);
        if(w.Ref.Advantage()){w.Ball.OwnerIdx=16;w.AssessBenefit();}
        REQUIRE(w.Phase==M::SetPiece && w.SetPieceTeam==0 && w.bIsPenaltyKick==hit);
        REQUIRE(w.Ref.Indirect==!hit && w.Ref.LastReason==(hit?Reason::Blocking:Reason::Impeding));
        if(!hit)REQUIRE(receiver.Vel.Len2D()<2.5f);
    }
    for (int k=0;k<5;++k)
    {
        auto w=scene(d);
        auto& gk=w.Players[11];auto& a=w.Players[9];
        a.Pos={d*42.f,.2f,0};a.Vel={2.f*d,0,0};
        gk.Pos={d*42.55f,.2f,0};gk.Vel={-5.f*d,0,0};
        w.Ball.Pos={d*41.6f,.2f,BallRadius};
        if(k==1)w.Ball.Pos.X=d*42.31f; // clean access to the ball
        if(k==2)gk.Vel={};
        if(k==3) {gk.HoldTime=.4f; w.Ball.OwnerIdx=11; a.Vel={0,0,0};}
        if(k==4) {a.Pos.X=31.f*d;gk.Pos.X=31.55f*d;w.Ball.Pos.X=30.6f*d;}
        w.ResolveContact(gk,a);
        if(k>0 && k<4) {REQUIRE(!count(w,"FOUL")); continue;}
        if(w.Ref.Advantage()) {w.Ball.OwnerIdx=11; w.AssessBenefit();}
        REQUIRE(w.Ref.LastReason==Reason::KeeperRush && w.bIsPenaltyKick==(k==0));
        REQUIRE(w.SetPieceTeam==0 && !w.Ref.Indirect && w.TeamStats[1].Fouls==1);
    }
}

static void interference(int d)
{
    for(int mode=0;mode<8;++mode)
    {
        auto w=scene(d);
        const Vec3 spot{25.f*d,33.72f,BallRadius};
        w.Ball.Pos=spot; w.Ball.OwnerIdx=-1;w.Ball.Vel={0,12,0};
        w.Ref.Crew[1].Pos=spot+Vec3{0,.2f,0};w.Ref.Crew[1].Pos.Z=0;
        REQUIRE(!w.FieldContacts(spot-Vec3(0,.12f,0)));
        REQUIRE(w.Ref.ContactRole==1 && w.Ref.ContactTeam==1 && w.Ball.Vel.Y<0);
        if (mode==0)
        {
            // Deflected out: throw to the opponent, no invented possession.
            w.Ball.Pos.Y=34.3f; w.HandleBallBoundariesAndGoals();
            REQUIRE(w.SetPieceType==K::ThrowIn && w.SetPieceTeam==1 && !count(w,"DROP"));
        }
        else if (mode==1)
        {
            w.RecordTouch(15,false,Intervention::Deflection);
            REQUIRE(w.Phase==M::LivePlay && !count(w,"DROP") && w.Ref.ContactTeam>=0);
            w.Ball.Pos={-6.f*d,22.f,BallRadius}; w.RecordTouch(9);
            REQUIRE(w.Phase==M::LivePlay && w.Ref.ContactTeam<0);
        }
        else if (mode==2 || mode==3)
        {
            w.Ball.Pos={28.f*d,24,BallRadius};
            // The other team would clearly have had the throw, regardless
            // of who collects the ricochet in this promising position.
            w.RecordTouch(mode==2?9:16);
            REQUIRE(w.SetPieceType==K::DroppedBall && w.SetPieceTeam==1 && count(w,"DROP")==1);
            REQUIRE((w.SetPieceSpot-spot).Len2D()<.01f && w.TeamStats[1].Drops==1);
        }
        else if (mode==4)
        {
            w.Ref.ContactAt={35.95f*d,1,BallRadius};
            REQUIRE(w.CheckOfficialContact(1));
            settle(w);
            REQUIRE(w.SetPieceTeam==1 && w.Ref.DropTo==11); // ball overlaps the penalty area
        }
        else if (mode==5)
        {
            w.Ref.ContactAt={52.48f*d,33.96f,BallRadius};
            for(auto& p:w.Players) p.Pos=w.Ref.ContactAt;
            REQUIRE(w.CheckOfficialContact(1)); settle(w);
            for(const auto& p:w.Players)
            {
                REQUIRE(std::fabs(p.Pos.X)<=PitchHalfX && std::fabs(p.Pos.Y)<=PitchHalfY);
                REQUIRE(w.Ref.DropTo==p.Index || (p.Pos-w.SetPieceSpot).Len2D()>=4.f);
            }
        }
        else if(mode==6)
        {
            w.Ref.Pending={Reason::Trip,14,9,{}};
            REQUIRE(w.CheckOfficialContact(1));
            REQUIRE(!count(w,"DROP") && !w.TeamStats[1].Drops && w.SetPieceTeam==0 && count(w,"RECALL")==1);
        }
        else
        {
            w.Ball.Pos={0,0,BallRadius};w.Ball.Vel={12.f*d,0,0};
            auto& c=w.AI.Control; c.Advantage=1; c.Contested=false;
            c.Claim[1].Player=16;c.Claim[1].Point={4.2f*d,0,0};c.Claim[1].ContactSec=.35f;
            REQUIRE(PossessionBeforeContact(w,w.Ball.Pos,w.Ball.Vel)==1);
            c.Contested=true; REQUIRE(PossessionBeforeContact(w,w.Ball.Pos,w.Ball.Vel)==0);
            c.Contested=false; c.Claim[1].ClosingOnly=true;
            REQUIRE(PossessionBeforeContact(w,w.Ball.Pos,w.Ball.Vel)==0);
        }
    }
}

static void penalties(int d)
{
    for(int variant=0;variant<6;++variant)
    {
        auto w=scene(d);
        w.AwardSetPiece(K::FreeKick,0,{41.5f*d,0,BallRadius},true);
        settle(w);
        const int taker=w.Ball.OwnerIdx;
        const int early=variant==1?15:(taker==6?7:6);
        REQUIRE(!w.CheckRelease() && !w.Ref.Penalty.Early && !w.Ref.Penalty.KeeperAdvanced);
        if (variant<3) w.Players[early].Pos.X=37.f*d;
        else w.Players[11].Pos.X=52.f*d;
        REQUIRE(!w.CheckRelease());
        w.TrackDelivery(w.Players[taker],K::FreeKick,true);
        w.Ball.OwnerIdx=-1; w.FinishRestart();
        w.Ball.Pos={d*51.4f,0,1};
        w.Ball.Vel={d*12.f,0,0};
        if (variant==0 || variant==1)
        {
            w.RecordTouch(early);
            REQUIRE(w.Phase==M::SetPiece && w.bIsPenaltyKick==(variant==1) && w.Ref.Indirect==(variant==0));
        }
        if (variant>=3)
        {
            REQUIRE(!w.CheckHands(w.Players[11]));
            w.RecordTouch(11,false);
            REQUIRE(w.Phase==M::LivePlay);
        }
        if (variant==2 || variant==3)
        {
            w.Ball.Pos={53.f*d,0,1.f};
            w.HandleBallBoundariesAndGoals();
            REQUIRE(w.HomeGoals==1);
        }
        if (variant>=4)
        {
            if(variant==5) w.PlayerStats[w.Players[11].StatIdx].KeeperWarnings=1;
            REQUIRE(w.CheckPenalty(-1));
            REQUIRE(w.bIsPenaltyKick && w.Ref.LastReason==Reason::KeeperLine);
            REQUIRE(w.TeamStats[1].YellowCards==(variant==5));
        }
    }
}

static void morePenalties(int d)
{
    for (int i=0;i<9;++i)
    {
        auto w=scene(d);
        w.Config.bVideoGoalLine=(i%2==1);
        w.AwardSetPiece(K::FreeKick,0,{41.5f*d,0,BallRadius},true);
        settle(w);
        const int taker=w.Ball.OwnerIdx;
        auto& p=w.Players[taker];
        auto& g=w.Players[11];
        auto& ar=w.Ref.Crew[d>0?1:2];
        if (w.Config.bVideoGoalLine)
            REQUIRE(std::fabs(ar.Pos.X*d-41.5f)<.08f && ar.Pos.Y*d>34.f);
        else REQUIRE(ar.Pos.X*d>52.5f && std::fabs(ar.Pos.Y*d-20.16f)<.1f);
        p.ExitVelocity={d*23.f,0,.6f};
        if(i<2)
        {
            if(!i) p.ExitVelocity.X*=-1; else w.Ref.Nominated=taker==8?9:8;
            REQUIRE(w.PenaltyStrikeFault(p));
            REQUIRE(w.Ref.Indirect && w.SetPieceTeam==1 && !w.bIsPenaltyKick);
            REQUIRE(w.TeamStats[0].YellowCards==i);
            continue;
        }
        REQUIRE(!w.PenaltyStrikeFault(p));
        if (i==4 || i==5) g.Pos.X=52.f*d;
        if (i==6 || i==8) w.Players[taker==9?8:9].Pos=g.Pos-Vec3(.85f*d,0,0);
        if (i>=7) w.Players[15].Pos=p.Pos+Vec3(.9f*d,0,0);
        REQUIRE(!w.CheckRelease());
        p.ContactBall=w.Ball.Pos;
        w.Ball.LastTouchTeam=0; w.Ball.LastTouchPlayerIdx=taker;
        w.Ball.OwnerIdx=-1; w.Ball.Vel=p.ExitVelocity;
        w.OnShotReleased(p,p.ExitVelocity,true); w.FinishRestart();
        REQUIRE(w.TeamStats[0].Shots==1 && w.HomeShots==1);
        if (i==2 || i==3)
        {
            w.RecordTouch(taker,false);
            REQUIRE(w.Ref.Penalty.Double && w.Phase==M::LivePlay);
        }
        w.WorldStepCounter+=22;
        if (i==4)
        {
            w.Ball.Pos={51.f*d,0,.75f};
            REQUIRE(!w.CheckHands(g));
            w.ResolveSave(g); w.RecordTouch(11,false);
            REQUIRE(w.TeamStats[0].ShotsOnTarget==1 && w.PlayerStats[g.StatIdx].Saves==1);
        }
        const bool goal=i==2 || i==6 || i==7;
        w.Ball.Pos={53.f*d,goal?0.f:8.f,.81f};
        w.HandleBallBoundariesAndGoals();
        if (i==5 || i==7)
        {
            // Keeper stepped before an unaffected miss or defender impeded
            // the kicker on a successful shot. Neither warrants a retake.
            REQUIRE(!w.bIsPenaltyKick && w.HomeGoals==int(goal));
            REQUIRE(w.TeamStats[0].Shots==1);
        }
        else
        {
            REQUIRE(!w.HomeGoals && w.Phase==M::SetPiece);
            REQUIRE(w.Ref.Indirect==(i==3) && w.bIsPenaltyKick==(i!=3));
            REQUIRE(!w.TeamStats[0].Shots && !w.TeamStats[0].ShotsOnTarget && !w.HomeShots);
            REQUIRE(w.PlayerStats[p.StatIdx].Shots==0 && w.PlayerStats[p.StatIdx].XG==0.f);
            REQUIRE(w.PlayerStats[g.StatIdx].Saves==0 && !count(w,"SHOT"));
        }
    }
}

static void restartPoses(int d)
{
    using namespace RestartPose;
    auto w=scene(d);
    w.AwardSetPiece(K::FreeKick,0,{41.5f*d,0,BallRadius},true);settle(w);
    auto& g=w.Players[11];
    g.Profile.HeightM=1.8f;
    const float normal=d>0?3.14159265f:0;
    for(int airborne:{0,1}) for(int shuffle:{-1,0,1}) for(int lean:{-1,1})
    {
        g.Pos={d*(PitchHalfX-.115f),0,.11f*airborne};
        g.FacingYawRad=normal+lean*.57f;g.Vel={0,float(shuffle),0};
        auto boots=OnGoalLine(g);
        REQUIRE(Shuffling(g)==(shuffle!=0));
        if (shuffle)
        {
            REQUIRE(MirrorKeeper(g)==(shuffle*d<0));
            const auto& wide=MirrorKeeper(g)?boots.R:boots.L;
            REQUIRE(Vec3::Dot2D(wide.Heel-g.Pos,g.Vel)>0);
        }
        REQUIRE(boots.OnLine(d));
        REQUIRE((boots.L.AtLine(d)>=0)!=(boots.R.AtLine(d)>=0));
        REQUIRE(!w.CheckRelease() && !w.Ref.Penalty.KeeperAdvanced);
        REQUIRE(w.Ref.Penalty.LeftGap==boots.L.AtLine(d) && w.Ref.Penalty.RightGap==boots.R.AtLine(d));
        g.FacingYawRad=normal;
        REQUIRE(!w.CheckRelease() && w.Ref.Penalty.KeeperAdvanced);
        g.Pos.X=d*(PitchHalfX-.065f);
        REQUIRE(!w.CheckRelease() && !w.Ref.Penalty.KeeperAdvanced);
    }
    for(int side:{-1,1})for(float height:{1.52f,1.8f,2.12f})
    {
        auto b=scene(d);
        const Vec3 spot(5,side*PitchHalfY,BallRadius);
        b.AwardSetPiece(K::ThrowIn,0,spot);settle(b);
        auto& t=b.Players[b.Ball.OwnerIdx];t.Profile.HeightM=height;
        const Frame stance(t);
        auto grip=AtTouchline(stance);
        REQUIRE(grip.Legal(spot,stance));
        auto fault=grip; fault.Boots.R.Heel.Z=fault.Boots.R.Toe.Z=.12f;
        REQUIRE(!fault.Legal(spot,stance));
        fault=grip; fault.Boots.L.Heel.Y=fault.Boots.L.Toe.Y=side*33.8f;
        REQUIRE(!fault.Legal(spot,stance));
        fault=grip; fault.Above.Left.Z-=.33f;
        REQUIRE(!fault.Legal(spot,stance));
        fault=grip; fault.Back=fault.Release;
        REQUIRE(!fault.Legal(spot,stance));
        fault=grip; fault.Above.Ball.Z-=.18f;
        REQUIRE(!fault.Legal(spot,stance));
        REQUIRE(!b.CheckRelease());
        b.ReleaseThrow(t);
        REQUIRE((t.ContactBall-grip.Release.Ball).Len()<.001f && b.Ref.Throwing<0);
        REQUIRE(b.TeamStats[0].ThrowIns==1);
        for(bool missed:{true,false})
        {
            auto trial=scene(d);
            trial.AwardSetPiece(K::ThrowIn,0,spot);settle(trial);
            auto& a=trial.Players[trial.Ball.OwnerIdx];a.Pos.Y=side*(PitchHalfY+.96f);
            REQUIRE(!trial.CheckRelease());
            trial.ReleaseThrow(a);
            REQUIRE(trial.Ref.Throwing==a.Index && !trial.TeamStats[0].ThrowIns);
            trial.FinishRestart();
            REQUIRE(!trial.IsClockRunning());
            const auto ticks=trial.Clock().Ticks;
            if (missed) trial.Ball.Vel={0.f,1.f*side,-4.f};
            else trial.Ball.Vel={0.f,-4.f*side,2.f};
            for (int j=0;j<90 && trial.Ref.Throwing>=0;++j) trial.Step(SimFixedDt,{});
            REQUIRE(trial.Ref.Throwing<0 && ticks==trial.Clock().Ticks);
            if(missed)
            {
                REQUIRE(trial.SetPieceType==K::ThrowIn && trial.SetPieceTeam==0 && !trial.IsClockRunning());
                REQUIRE(trial.Ref.LastReason==Reason::ThrowNotIn && !trial.TeamStats[0].ThrowIns);
            }
            else REQUIRE(trial.IsClockRunning() && trial.Phase==M::LivePlay && trial.TeamStats[0].ThrowIns==1);
        }
    }
}

static void penaltyImpact(int d)
{
    for(int which=0;which<8;++which)
    {
        auto w=scene(d);
        w.AwardSetPiece(K::FreeKick,0,{d*41.5f,0,BallRadius},true); settle(w);
        const int taker=w.Ball.OwnerIdx;
        const int attack=taker==7?8:7;
        auto& a=w.Players[attack]; auto& b=w.Players[16];
        const bool earlyA=which==0 || which==2 || which==4 || which==5;
        const bool earlyB=which==1 || which==3 || which==4 || which==5 || which==6;
        if (earlyA){a.Pos={36.38f*d,11,0};a.Vel={d*2.f,0,0};}
        if (earlyB){b.Pos={36.48f*d,-11,0};b.Vel={d*2.f,0,0};}
        if (which==7) w.Players[11].Pos=w.Players[taker].Pos+Vec3(1.2f*d,0,0);
        REQUIRE(!w.CheckRelease());
        const auto& read=w.Ref.Penalty;
        REQUIRE(bool(read.Early&(1u<<attack))==earlyA && bool(read.Early&(1u<<16))==earlyB);
        if(earlyA) REQUIRE(std::abs(read.Position(attack,{}).X*d-36.f)<.01f);
        w.TrackDelivery(w.Players[taker],K::FreeKick,true);
        w.Ball.OwnerIdx=-1;w.FinishRestart();
        w.WorldStepCounter+=29;
        w.Ball.Pos=which<2?Vec3(21.f*d,27,0):Vec3(49.1f*d,1,.18f);
        w.Ball.Vel={-2.f*d,0,0};
        if (which==7)
        {
            REQUIRE(w.CheckPenalty(-1));
            REQUIRE(w.bIsPenaltyKick && w.Ref.LastReason==Reason::KeeperLine);
            continue;
        }
        REQUIRE(!w.CheckPenalty(11,true));
        if(which==3) a.Pos=w.Ball.Pos-Vec3(1.1f*d,0.f,0.f);
        if(which==5)
        {
            a.Pos=w.Ball.Pos+Vec3(-.66f*d,0.f,0.f);
            b.Pos=w.Ball.Pos+Vec3(.48f*d,0.f,0.f);b.Vel={-2.f*d,0,0};
        }
        const int touched=which==6?13:earlyA?attack:16;
        const bool affected=which>=2 && which!=6;
        REQUIRE(w.CheckPenalty(touched)==affected);
        if (!affected) { REQUIRE(w.Phase==M::LivePlay); continue; }
        REQUIRE(w.Phase==M::SetPiece && w.Ref.LastReason==Reason::EarlyEntry);
        REQUIRE(w.bIsPenaltyKick==(which==3 || which==5));
        if (!w.bIsPenaltyKick)
        {
            REQUIRE(w.Ref.Indirect && w.SetPieceTeam==1);
            REQUIRE(std::fabs(w.SetPieceSpot.X*d-36.f)<.01f && w.SetPieceSpot.Y==11.f);
        }
    }
    for (int which:{0,1,2,3,4,5,6,7})
    {
        // An early run is recorded at the kick. Judge impact separately
        // when the ball comes back off a post, keeper or opponent.
        auto x=scene(d);
        x.AwardSetPiece(K::FreeKick,0,{41.5f*d,0,BallRadius},true);settle(x);
        const int taker=x.Ball.OwnerIdx;
        const int runner=taker==6?7:6;
        const int early=which==0 || which==3?runner:16;
        if (which<6) x.Players[early].Pos={37.f*d,8.f,0};
        else x.Players[11].Pos.X=51.9f*d;
        REQUIRE(!x.CheckRelease());
        x.TrackDelivery(x.Players[taker],K::FreeKick,true);
        x.Ball.OwnerIdx=-1;x.FinishRestart();
        x.WorldStepCounter+=63;
        x.Ball.Pos={51.f*d,1.f,which==4?3.2f:.58f};
        x.Ball.Vel={d*float(which==2 || which==4 || which>=6?12:-4),which==6?42.f:0.f,0};
        if (which>=6)
        {
            REQUIRE(!x.CheckHands(x.Players[11]));
            REQUIRE(x.Ref.Penalty.PreventedGoal==(which==7));
            REQUIRE(x.CheckPenalty(-1)==(which==7));
            continue;
        }
        if (which==5)
        {
            // After a post, the kicker is still barred from a second touch.
            x.Players[taker].Pos=x.Ball.Pos;
            x.Players[taker].Pos.Z=0;
        }
        const auto kind=which==0?Intervention::Deflection:Intervention::Control;
        const bool called=which==2 || which==3;
        REQUIRE(x.CheckPenalty(early,false,false,kind)==called);
        if (called) REQUIRE(x.bIsPenaltyKick==(which==2));
        else REQUIRE(x.Phase==M::LivePlay);
    }
    for(int which:{0,1,2,3})
    {
        auto w=scene(d);
        w.Config.bHumanControlsHome=true;
        w.AwardSetPiece(K::FreeKick,0,{41.5f*d,0,BallRadius},true);settle(w);
        const int ticks=w.Clock().Ticks;
        const int shooter=w.Ball.OwnerIdx;
        bool acted=false,shift=false,forward=false;
        for(int j=0;j<260 && w.RestartStage==Stage::Ready;++j)
        {
            FPlayerInputCmd cmd;
            cmd.bShootPressed=j==0;
            if (which && !acted && (which==1?w.PhaseTimer<1.f:
                which==3?w.PhaseTimer<.05f:w.Players[shooter].WindTicks>1))
            { cmd.bSkillPressed=true;acted=true; }
            w.Step(SimFixedDt,cmd);
            REQUIRE(w.Clock().Ticks==ticks);
            shift|=std::fabs(w.Players[11].Pos.Y)>.025f;
            for(auto& p:w.Players)
                if (!p.Profile.bIsGK && p.Index!=shooter && p.Vel.X*d>.5f) forward=true;
        }
        REQUIRE(shift && forward && acted==bool(which));
        if(which==2)
        {
            REQUIRE(w.Ref.LastReason==Reason::IllegalFeint && w.Ref.Indirect && w.SetPieceTeam==1);
            REQUIRE(!w.HomeShots && w.TeamStats[0].YellowCards==1 && !w.IsClockRunning());
        }
        else REQUIRE(w.Phase==M::LivePlay && w.HomeShots==1 && !w.TeamStats[0].YellowCards);
    }
}

static void boardOverlap()
{
    FBoardPresentation board;
    Official src;src.BoardIn=4;src.Show(Signal::Board,258,{});
    int seen=0;
    for(int frame=0;frame<840;++frame)
    {
        auto view=src;
        if(frame>257)view.Gesture=Signal::None;
        const bool black=frame>=20 && frame<71;
        const bool first=frame>=71 && frame<251;
        const bool second=frame>=251 && frame<431;
        const auto last=board.Shown;
        board.Update(view,2,false,black,SimFixedDt,first?12:second?7:0,first?24:second?9:0,
            (frame-(first?71:251))*SimFixedDt,first||second?1.f:0.f);
        if(black) {REQUIRE(board.Shown==last);continue;}
        if(first || second)
        {
            REQUIRE(view.Gesture==Signal::Board && view.BoardOut==(first?12:7) && view.BoardIn==(first?24:9));
            REQUIRE(board.Shown==last);
        }
        else if(view.Gesture==Signal::Board)
        {
            REQUIRE(!view.BoardOut && view.BoardIn==4);
            ++seen;
        }
    }
    REQUIRE(seen>=257 && seen<=259);
    board.Update(src,2,true,false,SimFixedDt,0,0,0,0);
    REQUIRE(!board.Minutes && board.Duration==0.);
}

static void handGeometry(int d)
{
    for(int side:{-1,1}) for(int tier=0;tier<7;++tier)
    {
        auto w=scene(d);
        auto& p=w.Players[15];p.Pos={d*40.f,0,0};p.Profile.HeightM=1.8f;
        p.FacingYawRad=d>0?0.f:3.14159265f;
        p.BraceTime=.31f;p.ImpactLoad=.96f;p.ShoulderSide=float(side);
        float offset=.55f,z=1.18f;
        if(tier==1)z=1.48f; // above armpit
        if(tier==2)p.ShoulderSide=-float(side);
        if(tier==3)p.BraceTime=0;
        if(tier==4){p.ImpactLoad=.43f;offset=.385f;z=1.03f;}
        if(tier==5){offset=.9f;z=1.1f;}
        if(tier==6){p.AnimState=EActionAnim::SlideTackle;p.AnimTimer=.17f;
            offset=side>0?.41f:.55f;z=side>0?.27f:.735f;w.Ref.SlideUntil=w.WorldStepCounter+10;}
        const auto from=p.Pos+Vec3(-.38f*d,offset*side*d,z);
        const auto to=p.Pos+Vec3(.01f*d,offset*side*d,z);
        const auto arm=ReadArmContact(p,from,to);
        const bool touch=tier==0 || tier==4 || tier==6;
        const bool offence=tier==0 || (tier==6 && side<0);
        REQUIRE((arm.Part!=ArmPart::None)==touch);
        if(arm.Enlarged!=offence) std::fprintf(stderr,"direction=%d side=%d pose=%d part=%d spread=%.3f\n",
            d,side,tier,int(arm.Part),arm.Spread);
        REQUIRE(arm.Enlarged==offence);
        REQUIRE(arm.Supporting==(tier==6 && side>0));
        w.Ball.Vel={d*24.f,0,0};w.Ball.Pos=to;w.Ball.OwnerIdx=-1;
        w.Ref.Crew[0].Pos={};
        w.FieldContacts(from);
        if(offence)
        {
            REQUIRE(w.Ref.LastReason==Reason::Handling && w.bIsPenaltyKick);
            const auto& cause=decisionOf(w,Call::Stop);
            REQUIRE(cause.Arm.Enlarged && cause.Arm.Side==side && cause.Arm.Point.Z>.2f);
            REQUIRE(!cause.DeliberateHand && !w.Players[15].bSentOff);
        }
        else if(touch)
        {
            REQUIRE(w.Phase==M::LivePlay && !count(w,"FOUL") && w.Ref.LastArm==15);
            REQUIRE(decisionOf(w,Call::PlayOn).Arm.Side==side);
        }
        else REQUIRE(w.Ref.LastArm<0 && w.Ref.Log.empty());
    }
}

static void geometry(int d)
{
    for (int i=0;i<4;++i)
    {
        auto w=scene(d);
        auto& p=w.Players[12]; p.Pos={d*12.f,0,0}; p.FacingYawRad=d>0?3.141593f:0;
        p.InRestartWall=true; p.Profile.HeightM=1.82f;
        w.Ball.Pos={d*2.5f,0,BallRadius}; w.Ball.OwnerIdx=-1;
        w.Ball.Vel={d*22.f,0,i%2==0?7.25f:.12f};
        w.TrackDelivery(w.Players[9],K::FreeKick,false);
        REQUIRE((p.WallFrame>=0)==(i%2==0));
        if (p.WallFrame>=0) p.WallFrame=34;
        const float z=i<2?2.05f:BallRadius;
        w.Ball.Pos={d*11.94f,0,z}; w.Ball.Vel.Z=0;
        REQUIRE(!w.FieldContacts({d*11.76f,0,z}));
        REQUIRE((w.Ball.LastTouchPlayerIdx==12)==(i==0 || i==3));
        REQUIRE((w.Ball.Vel.X*d<0)==(i==0 || i==3));
    }
    for (int i=0;i<4;++i)
    {
        auto w=scene(d);
        w.Ball.OwnerIdx=-1;
        const float side=i<2?-1:1;
        const bool first=i%2==0;
        w.Ball.Pos={(PitchHalfX+BallRadius-(first?.028f:.091f))*d,(PitchHalfY+BallRadius-(first?.091f:.028f))*side,.9f};
        w.Ball.Vel={d*21.f,side*21.f,0};
        w.StepBall120Hz(SimFixedDt); w.HandleBallBoundariesAndGoals();
        REQUIRE(w.SetPieceType==(first?K::GoalKick:K::ThrowIn));
        REQUIRE(w.SetPieceTeam==1);
    }
    for (int i=0;i<3;++i)
    {
        auto w=scene(d);
        auto& p=w.Players[9]; auto& o=w.Players[12];
        p.PendingStrike.Style=i==2?EStrikeTechnique::SlideShot:EStrikeTechnique::Bicycle;
        p.FacingYawRad=0; p.Profile.LeftFoot=true; p.ExitVelocity={-24,0,1};
        o.Pos={-.245f,.229f+(i==0?.48f:.045f),0}; o.Profile.HeightM=1.90f;
        o.AnimState=EActionAnim::Header;
        REQUIRE(w.CheckHighBoot(p)==(i<2));
        REQUIRE(w.Ref.Indirect==(i==0) && p.bSentOff==(i==1));
        if (i==1) REQUIRE(w.Ref.LastReason==Reason::HighKick);
    }
    for (auto kind:{K::KickOff,K::CornerKick,K::GoalKick,K::FreeKick})
    {
        auto w=scene(d);
        if (kind==K::KickOff)
        {
            w.SetupKickOff(0); w.Ball.OwnerIdx=w.KickOffTaker(0);
        }
        else
        {
            w.AwardSetPiece(kind,0,kind==K::CornerKick?Vec3(d*51.9f,33.4f,BallRadius):Vec3(-47.f*d,3,BallRadius));
            settle(w);
        }
        REQUIRE(!w.CheckRelease());
        w.Players[14].Pos=kind==K::KickOff?Vec3{}:kind==K::CornerKick?Vec3(51.f*d,27,0):Vec3(-36.5f*d,0,0);
        REQUIRE(w.CheckRelease() && w.SetPieceType==kind && w.SetPieceTeam==0);
        REQUIRE(w.Ref.LastReason==Reason::Encroachment);
    }
}

static void fairness(int d)
{
    auto w=scene(d);
    auto& g=w.Players[0];
    w.Ball.OwnerIdx=0; w.Ball.Pos=g.Pos={-36.4f*d,0,0};
    w.Half=2; w.MatchMinutes=86; w.HomeGoals=2;
    w.KeeperControl(g);
    REQUIRE(g.HoldTime>4.f && g.HoldTime<8.f && !w.CheckKeeperTime());
    w.Ball.Pos.X=-35.65f*d;
    REQUIRE(w.CheckKeeperTime() && w.Ref.LastReason==Reason::KeeperOutside);
    auto h=scene(d);
    for (int j=0;j<5;++j)
    {
        h.Phase=M::LivePlay; h.WorldStepCounter+=350;
        h.Incident({Reason::Trip,14,-1,{0,0,0}},false);
        REQUIRE(!h.Players[14].bSentOff && h.TeamStats[1].YellowCards==int(j>=2));
    }
    h.Phase=M::LivePlay; h.WorldStepCounter+=350;
    h.Incident({Reason::Trip,14,-1,{0,0,0}},false);
    REQUIRE(h.Players[14].bSentOff);
}

static void selectedOrder(int d)
{
    auto w=scene(d);
    w.Config.bOfferShootoutOrder=w.Config.ExtraTimeIfDraw=w.Config.ShootoutIfDraw=true;
    w.Half=4; w.MatchMinutes=120.f;
    w.Players[2].bSentOff=w.Players[12].bSentOff=w.Players[13].bSentOff=true;
    w.Periods[3].Announced=0; w.Periods[3].Ticks=15*w.TicksPerMinute();
    const int ticks=w.Clock().Ticks;
    REQUIRE(!w.SelectShootoutTaker(w.Players[7].Profile.Id));
    w.AwardSetPiece(K::GoalKick,0,{-d*47.f,0,BallRadius});
    w.CheckPeriodWhistle();
    const auto autoOrder=w.ShootoutQueue(0);
    REQUIRE(w.ShootoutDue() && w.IntervalTicks==27*60);
    REQUIRE(!w.SelectShootoutTaker(w.Players[2].Profile.Id));
    REQUIRE(!w.SelectShootoutTaker(w.Players[18].Profile.Id));
    int excluded=0;
    for (int p=0;p<11;++p)
        if (std::find(autoOrder.begin(),autoOrder.end(),p)==autoOrder.end())
        { ++excluded; REQUIRE(!w.SelectShootoutTaker(w.Players[p].Profile.Id)); }
    REQUIRE(excluded==2);
    const int first=w.Players[autoOrder[6]].Profile.Id, second=w.Players[autoOrder[4]].Profile.Id;
    REQUIRE(w.SelectShootoutTaker(first) && w.SelectShootoutTaker(second));
    REQUIRE(w.SelectShootoutTaker(first) && w.ShootoutQueue(0)[0]==autoOrder[4]);
    REQUIRE(w.SelectShootoutTaker(-1) && w.ShootoutQueue(0)==autoOrder);
    REQUIRE(w.SelectShootoutTaker(first) && w.SelectShootoutTaker(second));
    const auto chosen=w.ShootoutQueue(0);
    REQUIRE(chosen[0]==autoOrder[6] && chosen[1]==autoOrder[4] && chosen[2]==autoOrder[0]);
    for(int k=1;k<27*60;++k) w.Step(SimFixedDt,{});
    REQUIRE(!w.Shootout.Started && w.Clock().Ticks==ticks);
    w.Step(SimFixedDt,{});
    REQUIRE(w.Shootout.Started && w.Shootout.Selections.empty() && !w.SelectShootoutTaker(first));
    REQUIRE(w.Shootout.Order[0]==chosen && w.Shootout.Series.Eligible==9 && w.Clock().Ticks==ticks);
    int count=0;
    while (w.Shootout.InProgress() && count++<5000)
    {
        if (w.Shootout.History.size()>=2) break;
        w.Step(SimFixedDt,{});
    }
    REQUIRE(w.Shootout.History.size()>=2);
    REQUIRE(w.Shootout.History[!w.Shootout.Series.First?0:1].PlayerId==first);
}

static void shootout(int d)
{
    using R=Shootout27::Result;
    // Alternating kicks. A win can be clinched between two kicks; sudden
    // death requires the same number of attempts on the two sides.
    for (int i=0; i<2;++i)
    {
        Shootout27::Series seq; seq.First=i;
        for (int j=0;j<4;++j) REQUIRE(seq.Record(j%2?R::Wide:R::Goal) && seq.Winner==-1);
        REQUIRE(!seq.Record(R::Retake) && seq.Team()==i);
        REQUIRE(seq.Record(R::Goal) && seq.Winner==-1);
        REQUIRE(seq.Record(R::Wide) && seq.Winner==i);
        Shootout27::Series sudden; sudden.First=i;
        for(int k=0;k<26;++k) REQUIRE(sudden.Record(R::Goal) && sudden.Winner<0);
        REQUIRE(sudden.Record(R::Wide) && sudden.Winner<0);
        REQUIRE(sudden.Record(R::Goal) && sudden.Winner==1-i);
    }
    auto w=scene(d);
    w.Config.ExtraTimeIfDraw=w.Config.ShootoutIfDraw=true;
    w.Half=4; w.MatchMinutes=120.f;
    w.HomeGoals=w.AwayGoals=2;
    w.Players[2].bSentOff=true;
    w.Players[1].bSentOff=true;
    w.Periods[3].Announced=0; w.Periods[3].Ticks=15*w.TicksPerMinute();
    const int ticks=w.Clock().Ticks;
    w.AwardSetPiece(K::GoalKick,0,{-d*47.f,0,BallRadius});
    w.CheckPeriodWhistle();
    REQUIRE(w.Phase==M::HalfTime && w.ShootoutDue() && !w.WindowAvailable(0));
    w.IntervalTicks=0; w.ResumeSecondHalf();
    auto& tie=w.Shootout;
    REQUIRE(w.Half==4 && tie.Series.Eligible==9 && tie.Started && tie.InProgress());
    REQUIRE(tie.Order[1][9]==-1 && tie.Order[0][10]==-1);
    for(int t=0;t<2;++t)
    {
        auto& list=tie.Order[t];
        REQUIRE(std::find(list.begin(),list.end(),11*t)!=list.end());
        for(int i=0;i<tie.Series.Eligible;++i) REQUIRE(list[i]>=0 && !w.Players[list[i]].bSentOff);
    }
    // Extreme misplant versus a clean strike, both mirrored feet. Pass
    // through the real strike marker without setting a referee outcome.
    for (bool left:{false,true}) for (bool goal:{false,true})
    {
        auto trial=w;
        settle(trial);
        auto& k=trial.Shootout;
        auto& p=trial.Players[k.Taker];
        p.Profile.LeftFoot=left;
        const float D=float(k.End);
        p.ExitVelocity={D*21,0,.5f};
        p.FacingYawRad=D>0?0.f:PI_F;
        p.PenaltyStrike=true; p.StrikeType=3; p.WindTicks=1;
        p.PendingStrike.Style=EStrikeTechnique::SpotPower;
        p.Pos=trial.Ball.Pos+Vec3(D*.21f,D*(left?-.5f:.5f),0);
        p.Pos.Z=0;
        trial.AdvanceStrike(p,SimFixedDt);
        trial.FinishRestart();
        REQUIRE(trial.Ref.Penalty.Double && count(trial,"SUPPORT_TOUCH")==1);
        trial.Ball.Pos={D*53.f,goal?0.f:9.f,.75f};
        if (goal) trial.GoalNet.Enter(k.End);
        trial.StepShootoutBall(SimFixedDt);
        REQUIRE(k.History.size()==1 && k.History.back().Outcome==(goal?R::Retake:R::Offence));
        REQUIRE(!k.Series.Goals[0] && !k.Series.Goals[1] && k.Series.Kicks[0]+k.Series.Kicks[1]==int(!goal));
    }
    // Retakes for a keeper who left the line. Independent of a caution in
    // the preceding game. A replacement must come from the eligible players.
    {
        auto trial=w;
        auto& k=trial.Shootout;
        const int keeper=k.Keeper, team=keeper/11, who=k.Taker;
        const int keeperStat=trial.Players[keeper].StatIdx;
        trial.PlayerStats[keeperStat].YellowCards=1;
        for(int n=1;n<=3;++n)
        {
            trial.ShootoutSanction(k.Keeper,Reason::KeeperLine);
            REQUIRE(trial.Players[keeper].bSentOff==(n==3));
            REQUIRE(int(trial.Ref.CardSignals.size())==n-1);
            trial.EndShootoutKick(R::Retake);
            settle(trial);
            REQUIRE(k.Taker==who && k.Round()==1 && k.Keeper==keeper);
            REQUIRE(!trial.Ref.Abandoned && trial.Clock().Ticks==ticks);
            REQUIRE(trial.PlayerStats[keeperStat].YellowCards==1 && !trial.TeamStats[team].RedCards);
        }
        REQUIRE(k.Series.Eligible==8 && trial.Players[keeper].StatIdx!=keeperStat && k.Warnings[team]==0);
        REQUIRE(count(trial,"TIE_CARD")==2 && count(trial,"TIE_WARNING")==1 && count(trial,"TIE_EXCLUDE")==1);
        REQUIRE(trial.Ref.SlotSwaps[team]>keeper && trial.Players[trial.Ref.SlotSwaps[team]].bSentOff);
        for(int t=0;t<2;++t)
        {
            const auto& queue=k.Order[t];
            REQUIRE(queue[8]==-1 && std::count(queue.begin(),queue.end(),11*t)==1);
            for(int i=0;i<8;++i)
                REQUIRE(queue[i]>=0 && !trial.Players[queue[i]].bSentOff && std::count(queue.begin(),queue.end(),queue[i])==1);
        }
        for(int i=0;i<18;++i)
        {
            REQUIRE(k.Taker==k.Order[k.Series.Team()][(i/2)%8]);
            trial.EndShootoutKick(R::Goal);
            settle(trial);
        }
        auto& p=trial.Players[k.Taker];
        const int Actor=k.Taker, Kicks=k.Series.Kicks[p.Team];
        p.ExitVelocity={-trial.Attack(p.Team)*12,0,0};
        REQUIRE(trial.PenaltyStrikeFault(p));
        REQUIRE(k.History.back().Outcome==R::Offence && k.Cautions[Actor]==1 && k.Series.Kicks[p.Team]==Kicks+1);
    }
    // Retaking must leave the identity, score and round untouched.
    const int who=tie.Taker;
    w.EndShootoutKick(R::Retake);
    for(int j=0; j<600 && w.RestartStage!=Stage::Ready; ++j) w.Step(SimFixedDt,{});
    REQUIRE(w.RestartStage==Stage::Ready && who==tie.Taker && tie.Round()==1);
    bool ready=false;
    int shown=0,steps=0;
    while(w.Phase!=M::FullTime && steps++<72000)
    {
        if (w.RestartStage==Stage::Ready && !ready)
        {
            ready=true;
            ++shown;
            REQUIRE(w.Attack(w.SetPieceTeam)==tie.End && w.Ball.OwnerIdx==tie.Taker);
            REQUIRE(w.Players[tie.Keeper].Pos.X*tie.End==PitchHalfX);
            const int near=tie.End>0?1:2;
            const auto& line=w.Ref.Crew[near];
            const auto& circle=w.Ref.Crew[3-near];
            REQUIRE(line.Pos.X*tie.End>PitchHalfX);
            REQUIRE(std::fabs(line.Pos.Y*tie.End-GoalHalfY-5.5f)<.01f);
            REQUIRE(circle.Pos.Len2D()<9.15f);
            REQUIRE(line.Observing && circle.Observing);
        }
        if (w.RestartStage!=Stage::Ready) ready=false;
        w.Step(SimFixedDt,{});
        if (w.IsClockRunning() || w.Clock().Ticks!=ticks || w.Half!=4)
           REQUIRE(false);
    }
    if(w.Phase!=M::FullTime) std::fprintf(stderr,"tie stalled phase=%d stage=%d at %.2f %.2f %.2f speed %.2f kick %d\n",int(w.Phase),int(w.RestartStage),w.Ball.Pos.X,w.Ball.Pos.Y,w.Ball.Pos.Z,w.Ball.Vel.Len(),shown);
    std::printf("shootout direction=%d attempts=%d goals=%d-%d end=%d steps=%d\n",
                d,shown,tie.Series.Goals[0],tie.Series.Goals[1],tie.End,steps);
    REQUIRE(w.Phase==M::FullTime && tie.Series.Winner>=0 && shown>=6);
    REQUIRE(tie.Series.Goals[tie.Series.Winner]>tie.Series.Goals[1-tie.Series.Winner]);
    REQUIRE(w.HomeGoals==2 && w.AwayGoals==2 && !w.HomeShots && !w.AwayShots);
    REQUIRE(w.HomeAttackDir==d && !w.TeamStats[0].Shots && !w.TeamStats[1].Shots);
    REQUIRE(count(w,"TIE_KICK")==int(tie.History.size()) && !count(w,"GOAL"));
    int num[2]={};
    for (auto k:tie.History)
    {
        const int team=k.Player/11;
        REQUIRE(k.Player==tie.Order[team][num[team]%tie.Series.Eligible]);
        if (k.Outcome!=R::Retake) ++num[team];
    }
}

static void edges(int d)
{
    for (int who:{-1,0,1})
    {
        auto w=scene(d);
        w.AwardSetPiece(K::DroppedBall,0,{4.f*d,1,BallRadius});
        settle(w);
        if (who<0)
        {
            w.Players[w.Ref.DropTo].Pos=w.SetPieceSpot;
            w.PhaseTimer=.28f;
            w.Step(SimFixedDt,{});
        }
        else
        {
            while (w.RestartStage==Stage::Ready) w.Step(SimFixedDt,{});
            w.Ball.Pos=who?Vec3(53.f*d,0,.85f):Vec3(4.f*d,35.f,.22f);
            w.HandleBallBoundariesAndGoals();
        }
        REQUIRE(w.Ref.LastReason==Reason::Dropped && w.SetPieceType==K::DroppedBall);
        REQUIRE(!w.HomeGoals && !w.AwayGoals && !w.GoalNet.End);
        REQUIRE(w.Ref.Log.back().Outcome==Call::Retake && w.SetPieceTeam==0);
        REQUIRE(std::abs(w.SetPieceSpot.X-d*4.f)<.001f);
    }
    for (int i=0;i<4;++i)
    {
        auto w=scene(d);
        w.Ref.LastArm=9; w.Ref.HandContact=w.WorldStepCounter;
        w.Ref.DirectArm=true; w.Ref.ArmAt={d*32.f,1,1.1f};
        if (i==1 || i==2) w.CaptureLine(w.Players[9]);
        if (i==3) {w.RecordTouch(10);w.Ball.LastTouchPlayerIdx=10;}
        w.WorldStepCounter+=i==1?24:165;
        w.Ball.OwnerIdx=-1; w.Ball.Pos={d*52.7f,0,.75f};
        w.HandleBallBoundariesAndGoals();
        REQUIRE(w.HomeGoals==(i>=2));
        if(i<2)
        {
            REQUIRE(w.Ref.LastReason==Reason::HandlingGoal && !w.Ref.Indirect);
            REQUIRE(count(w,"DISALLOWED")==1 && !count(w,"GOAL") && !w.GoalNet.End);
            REQUIRE(w.SetPieceTeam==1 && w.SetPieceType==K::FreeKick);
        }
    }
    for (int i=0;i<5;++i)
    {
        auto w=scene(d);
        w.Players[12].Pos={d*42.f,6,0};
        w.Players[10].Pos={d*(i==2?39.3f:i==1?42.f:41.57f),1,0};
        w.OnPassReleased(w.Players[9],{d*20.f,0,0},false);
        w.WorldStepCounter+=44;
        w.Ball.Pos=w.Players[10].Pos;
        w.RecordTouch(10);
        if (i==3) w.RecordTouch(12);
        if (i==4) w.WorldStepCounter+=258;
        w.Ball.OwnerIdx=-1; w.Ball.LastTouchPlayerIdx=10;
        w.Ball.Pos={d*52.7f,0,.75f};
        w.HandleBallBoundariesAndGoals();
        REQUIRE(w.HomeGoals==1 && !w.TeamStats[0].Offsides);
        REQUIRE(w.Ref.GoalChecked==(i<2));
        if (i<2)
        {
            REQUIRE(w.Ref.Review.Involved==10 && w.Ref.Review.Defender==12);
            REQUIRE(w.Ref.Review.Line>=w.Ref.Review.Edge[10]);
        }
    }
    auto w=scene(d);
    w.Periods[0].Ticks=45*w.TicksPerMinute()-1;
    w.Periods[0].Lost=w.TicksPerMinute()+1;
    w.AdvanceClock();
    const auto& fourth=w.Ref.Crew[3];
    REQUIRE(fourth.Gesture==Signal::Board && !fourth.BoardOut && fourth.BoardIn==2);
    REQUIRE(fourth.Pos.Y>35 && fourth.Pos.Y<=36.5f);
    for (int i=0;i<270;++i)
    {
        w.MoveOfficials(SimFixedDt);
        w.Ball.Pos={d*52.f*std::cos(i*.05f),34.f*std::sin(i*.044f),.2f};
        for (int view=28;view<=31;++view)
        {
            const auto shot=MatchView(w,view,16.f/9.f);
            REQUIRE(shot.Eye.Z>=1.6f && shot.Eye.Z<=1.8f && std::fabs(shot.Eye.Y)<=36.501f);
            REQUIRE(std::fabs(shot.Eye.X)<=56.1f && (shot.Aim-shot.Eye).Len2D()>5.f);
        }
    }
    REQUIRE(fourth.Gesture==Signal::None);
}
static void keeperHandPlay(int d)
{
    for(int side:{0,1}) for(bool low:{false,true}) for(bool left:{false,true})
    {
        const int me=11*side, receiver=me+4, marker=(1-side)*11+3;
        const float a=float(side?-d:d);
        const FBallChoice outlet{low?EChoice::Pass:EChoice::Loft,receiver,
            {a*(low?-33.f:-24.f),low?6.f:9.f,0},.92f,.91f,.52f};
        auto caught=[&]()
        {
            auto w=scene(d);
            auto& p=w.Players[me];
            for(auto& q:w.Players) { q.Pos={a*21.f,17.f,0};q.Vel={}; }
            p.Profile.LeftFoot=left;
            p.Pos={-44.f*a,0,0}; p.FacingYawRad=a>0?0.f:PI_F;
            w.Players[receiver].Pos=outlet.Target;
            w.Ball.OwnerIdx=w.Ball.LastTouchPlayerIdx=me;
            w.Ball.LastTouchTeam=side;w.Ball.Pos=p.Pos+Vec3(.32f*a,0,1.21f);
            w.KeeperControl(p);
            REQUIRE(!w.CheckKeeperTime() && w.Ref.Holding==me);
            return w;
        };
        if(!side)
        {
            auto live=caught();
            auto& g=live.Players[me];
            REQUIRE(live.PrepareHandDelivery(g,outlet));
            for(int f=0;f<64 && !g.Distribution.Contact();++f)live.Step(SimFixedDt,{});
            REQUIRE(g.Distribution.Contact() && (g.Distribution.AtRelease-live.Ball.Pos).Len()<.0001f);
            const auto contact=live.Ball.Pos;
            live.Step(SimFixedDt,{});
            REQUIRE((contact-live.Ball.Pos).Len()>.1f && live.Ball.OwnerIdx!=me);
        }
        auto w=caught(); auto& p=w.Players[me];
        const int held=w.Ref.HoldSteps;
        auto& hand=p.Distribution;
        const auto serial=w.BallEventSerial();
        REQUIRE(w.PrepareHandDelivery(p,outlet) && hand.Holding());
        const int duration=hand.Blend()+hand.Marker();
        for(int i=1;i<=duration;++i)
        {
            ++w.WorldStepCounter;
            REQUIRE(!w.CheckKeeperTime());
            w.AdvanceHandDelivery(p,0);
            REQUIRE(Box(w.Ball.Pos,-a,BallRadius));
            if(i<duration)
            {
                REQUIRE(w.Ball.OwnerIdx==me && hand.Holding() && p.HoldTime>0);
                REQUIRE(!w.ActivePass.bActive && w.BallEventSerial()==serial && w.Ref.FromHand<0);
                REQUIRE(w.Ref.HoldSteps==held+i && w.Ref.Lines[side].Passer==-1);
            }
        }
        REQUIRE(w.Ref.Lines[side].Step==w.WorldStep() && w.Ref.Lines[side].Passer==me);
        {
            auto exit=w;
            exit.ReleasePlaybackData();
            REQUIRE(!exit.Players[me].Distribution.Visible() && exit.Ref.FromHand<0);
            REQUIRE(exit.TeamStats[side].PassesAttempted==1 && !exit.BallEventSerial());
        }
        REQUIRE(hand.Contact() && w.Ball.OwnerIdx<0 && w.Ball.LastTouchPlayerIdx==me && !p.HoldTime);
        REQUIRE(w.BallEventSerial()==serial+1 && w.BallEventAt(serial+1)->Hand==
            (low?EHandDelivery::Roll:EHandDelivery::Throw));
        REQUIRE(w.ActivePass.bActive && w.ActivePass.Exit==EPeriodWhistle::None);
        REQUIRE(w.Ref.FromHand==me && w.Ref.Rehandle==me);
        REQUIRE(w.TeamStats[side].PassesAttempted==1 && w.AI.Team[side].Receiver==receiver);
        const auto origin=w.Ball.Pos;
        REQUIRE(low?(origin.Z<.66f && w.Ball.Vel.Z<0.f):(origin.Z>1.56f && w.Ball.Vel.Z>0.f));
        {
            auto flight=w;
            const auto& t=flight.AI.Team[side];
            float nearest=100.f;
            int step=0;
            for(;step<160;++step)
            {
                flight.StepBall120Hz(SimFixedDt);
                if(flight.Ball.Pos.Z<1.35f)
                    nearest=std::min(nearest,(flight.Ball.Pos-t.Destination).Len2D());
            }
            REQUIRE(nearest<.55f);
        }
        {
            auto repeat=w;
            REQUIRE(repeat.CheckHands(repeat.Players[me]) && repeat.Ref.LastReason==Reason::KeeperRepeat);
        }
        for(int outcome:{0,1,2})
        {
            auto goal=w;
            bool own=outcome==1;
            if(outcome==2)
            {
                goal.Ball.LastTouchPlayerIdx=receiver;
                goal.RecordTouch(receiver,false);
                REQUIRE(goal.Ref.FromHand<0);
            }
            goal.Ball.Pos={(own?-a:a)*53.f,0,1.f};
            goal.HandleBallBoundariesAndGoals();
            REQUIRE(goal.HomeGoals+goal.AwayGoals==int(outcome!=0));
            if(outcome==0)
                REQUIRE(goal.SetPieceType==K::GoalKick && goal.SetPieceTeam==1-side &&
                    goal.Ref.LastReason==Reason::NoDirectGoal);
            else REQUIRE((goal.HomeGoals==1)==(own?side==1:side==0));
        }
        for(int scenario=0;scenario<8;scenario++)
        {
            auto v=caught();auto& g=v.Players[me];
            if(scenario==0) v.Ref.HandsRestricted=me;
            if(scenario==1) v.Ref.Rehandle=me;
            if(scenario==2) v.Ref.Holding=-1;
            if(scenario==3) v.Ref.HoldSteps=468;
            if(scenario==4) v.Players[marker].Pos=outlet.Target;
            if(scenario==5) v.Ball.Pos.Z=BallRadius;
            if(scenario==6) { g.Pos.X=-52.46f*a;v.Ball.Pos.X=g.Pos.X+.1f*a; }
            if(scenario==7) g.Pos.X=-36.01f*a;
            REQUIRE(!v.PrepareHandDelivery(g,outlet) && !g.Distribution.Visible());
        }
        {
            auto v=caught();auto& g=v.Players[me];
            REQUIRE(v.PrepareHandDelivery(g,outlet));
            for(int i=0;i<120 && g.Distribution.Holding();++i)
            {
                ++v.WorldStepCounter;
                REQUIRE(!v.CheckKeeperTime());
                if(i==16)v.Players[marker].Pos=outlet.Target;
                v.AdvanceHandDelivery(g,0);
            }
            REQUIRE(v.Ref.HoldSteps>32 && g.Distribution.Declined && !g.Distribution.Visible());
            REQUIRE(v.Ball.OwnerIdx==me && v.Ref.Holding==me && v.Ref.Rehandle<0);
            REQUIRE(!v.TeamStats[side].PassesAttempted && !v.ActivePass.bActive && v.Ref.FromHand<0);
        }
    }
}

static void reboundCredit(int d)
{
    for(bool saved:{false,true})
    {
        auto w=scene(d);
        w.Ball.Pos={41.5f*d,0,BallRadius};
        w.OnShotReleased(w.Players[9],{22.f*d,0,0},true);
        const auto id=w.CurrentShotId;
        REQUIRE(id && w.ShotChainAt(id)->bPenalty);
        w.Ref.Penalty.Taker=9; w.Ref.Penalty.Shot=true;
        if(saved)
        {
            w.ResolveSave(w.Players[11]);
            w.Ref.Penalty.SavedBy=11;
            REQUIRE(w.ShotChainAt(id)->bTargetCounted);
        }
        w.UndoPenaltyShot();w.UndoPenaltyShot();
        const auto* shot=w.ShotChainAt(id);
        REQUIRE(shot->bVoided && shot->SavedByStat<0 && !shot->bTargetCounted);
        REQUIRE(w.TeamStats[0].XG==0 && !w.HomeShots && !w.TeamStats[0].ShotsOnTarget);
        REQUIRE(w.PlayerStats[w.Players[11].StatIdx].Saves==0);
        REQUIRE(count(w,"VOID_SHOT")==1 && count(w,"SHOT")==0);
    }
    using B=EBallEventKind;
    using G=EKeeperContactClass;
    enum Result { Clean, Nick, PalmedIn, SpillSame, SpillOther, NewPass, KeeperOwn, BlockOwn, KeeperCatch, Wide, Lost, Penalty };
    for(int team:{0,1}) for(auto result:{Clean,Nick,PalmedIn,SpillSame,SpillOther,NewPass,KeeperOwn,BlockOwn,KeeperCatch,Wide,Lost,Penalty})
    {
        auto w=scene(d);
        const float dir=float(team?-d:d);
        const int passer=11*team+7, first=11*team+9, other=first-1, keeper=11*(1-team);
        auto& p=w.Players[passer];auto& k=w.Players[keeper];
        auto touch=[&](int i,bool control=true)
        {
            w.Ball.LastTouchPlayerIdx=i;w.Ball.LastTouchTeam=w.Players[i].Team;
            w.Ball.OwnerIdx=control?i:-1;
            w.RecordTouch(i,control,control?Intervention::Control:Intervention::Save);
        };
        w.Ball.Pos={26.f*dir,2.f,BallRadius};
        touch(passer);w.OnPassReleased(p,{11.f*dir,-1,0},false);
        ++w.WorldStepCounter;
        touch(first);
        if (result==Lost) { touch(other); touch(first); }
        const bool own=result==KeeperOwn || result==BlockOwn;
        auto shot=[&](int i,bool wide)
        {
            w.Ball.Pos={41.f*dir,0,BallRadius};w.Ball.OwnerIdx=-1;
            const Vec3 vel={24.f*dir,wide?15.f:0.f,.2f};
            w.OnShotReleased(w.Players[i],vel,result==Penalty);
            REQUIRE(w.PendingShot.bHitTarget!=wide);
            return w.CurrentShotId;
        };
        const auto chain=shot(first,own);
        ++w.WorldStepCounter;
        auto contact=[&](int player,B kind,G classification)
        {
            w.Ball.Pos={49.f*dir,own?3.3f:0.f,BallRadius};
            const Vec3 outgoing={15.f*dir,-.95f,.25f};
            const auto serial=w.RecordBallEvent(kind,player,{},outgoing,w.Ball.Pos,0,chain,classification);
            w.AppendShotImpact(chain,serial,player,kind,classification,{},outgoing);
            touch(player,false);
        };
        const bool follow=result==SpillSame || result==SpillOther || result==NewPass;
        if (result==BlockOwn) contact(keeper+2,B::BlockDeflect,G::None);
        if (result==Nick || own) contact(keeper,B::KeeperBlunder,G::Slight);
        if (result==KeeperCatch || result==Wide || result==PalmedIn || follow)
        {
            contact(keeper,result==KeeperCatch?B::KeeperCatch:result==Wide?B::KeeperParryWide:B::KeeperSpill,
                    result==KeeperCatch?G::ClearCatch:result==Wide?G::Deflection:G::Rebound);
            w.ResolveSave(k);
            REQUIRE(w.PlayerStats[k.StatIdx].Saves==1);
        }
        if (result==KeeperCatch) { w.CloseActiveShotChain();touch(keeper); }
        else
        {
            if (follow)
            {
                w.CloseActiveShotChain(); ++w.WorldStepCounter;
                touch(result==SpillSame?first:other);
                if(result==NewPass) { w.OnPassReleased(w.Players[other],{8.f*dir,1,0},false);touch(first); }
                REQUIRE(shot(result==SpillOther?other:first,false)!=chain);
            }
            w.Ball.Pos={53.f*dir,result==Wide?6.f:0.f,BallRadius};w.Ball.OwnerIdx=-1;
            w.HandleBallBoundariesAndGoals();
        }
        const bool scores=result!=KeeperCatch && result!=Wide;
        REQUIRE(w.HomeGoals+w.AwayGoals==int(scores) && (team?w.HomeGoals:w.AwayGoals)==0);
        REQUIRE(w.PlayerStats[k.StatIdx].Saves==int(follow || !scores));
        REQUIRE(w.TeamStats[team].Shots==1+int(follow));
        REQUIRE(w.TeamStats[team].ShotsOnTarget==int(!own)+int(follow));
        const bool fed=result!=Penalty && result!=Lost;
        REQUIRE(w.PlayerStats[p.StatIdx].KeyPasses==int(fed));
        REQUIRE(w.PlayerStats[p.StatIdx].Assists==int(scores && fed && !own && !follow));
        REQUIRE(w.PlayerStats[w.Players[other].StatIdx].Assists==int(result==NewPass));
        if (result==Wide) REQUIRE(w.SetPieceType==K::CornerKick && w.SetPieceTeam==team);
        if (scores)
        {
            const int finisher=own?(result==BlockOwn?keeper+2:keeper):result==SpillOther?other:first;
            REQUIRE(w.LastGoalCreditedScorerIdx==finisher && w.bLastGoalOwnGoal==own);
            REQUIRE(w.PlayerStats[w.Players[finisher].StatIdx].Goals==int(!own));
            REQUIRE(w.ShotChainAt(chain)->bClosed);
            if (!follow) REQUIRE(w.ShotChainAt(chain)->CreditedScorer==finisher);
        }
    }
}

static void interruptedAttack(int d)
{
    for(int h=1;h<=4;++h) for (int team:{0,1}) for (int shape=0;shape<6;++shape)
    {
        auto w=scene(d);
        const float heading=team?-float(d):float(d);
        w.Half=h;
        auto& c=w.Periods[h-1];
        const int t=w.TicksPerMinute();
        c.Announced=5; c.Target=5*t+97;
        c.Ticks=(h<=2?45:15)*t+c.Target;
        w.Ball.LastTouchTeam=team;
        w.Ball.OwnerIdx=-1;
        w.Ball.LastTouchPlayerIdx=team*11+7;
        w.Ball.Vel={-heading*9,0,0};
        const float x=(shape==0||shape==5?28.f:shape==1||shape==4?44.f:3.f)*heading;
        const Vec3 spot{x,1,BallRadius};
        w.Ball.Pos=spot;
        if (shape==5)
            w.AwardSetPiece(K::DroppedBall,team,spot,false,Reason::Assessment);
        else
        {
            w.Ref.ContactTeam=w.Ref.ContactLast=team;
            w.Ref.CounterAtContact=shape==2 || shape==4;
            w.Ref.ContactAt=spot;
            REQUIRE(w.CheckOfficialContact(1-team,false));
        }
        REQUIRE(w.SetPieceType==K::DroppedBall);
        REQUIRE(w.SetPieceTeam==((shape==1 || shape==4)?1-team:team));
        const bool keep=shape==0 || shape==2 || shape==5;
        REQUIRE(w.ProtectedRestart==keep);
        w.CheckPeriodWhistle();
        REQUIRE(w.ExtraPlayRunawayHalfMask==0);
        if (keep)
        {
            REQUIRE(c.Whistle==EPeriodWhistle::None && c.AttacksKept==1);
            REQUIRE(shape==2?c.ProtectedCounter==1:c.ProtectedArea==1);
        }
        else REQUIRE(c.Whistle==EPeriodWhistle::DeadBall);
    }
}

static void closingRules(int d)
{
    auto w=scene(d);
    const int T=w.TicksPerMinute();
    for (int h=1;h<=4;++h)
    {
        w.Half=h;
        auto& c=w.Periods[h-1];
        const int end=(h<=2?45:15)*T;
        c.Ticks=1;
        REQUIRE(w.EventMinute()==w.PeriodStart()+1);
        c.Ticks=end; REQUIRE(w.EventMinute()==w.PeriodEnd() && !w.EventAdded());
        ++c.Ticks;
        REQUIRE(w.EventLabel()==std::to_string(w.PeriodEnd())+"+1'");
        w.RecordTimelineEvent("TEST",0,-1,"",-1,"",0,"",0,"");
        REQUIRE(w.Timeline.back().TimestampMs==60000*w.PeriodEnd()+60000/T);
        c.Ticks+=T;
        REQUIRE(w.EventLabel()==std::to_string(w.PeriodEnd())+"+2'");
        c.Ticks=end+5*T; c.Announced=0; c.Target=0;
        w.CheckPeriodWhistle();
        REQUIRE(w.ExtraPlayRunawayHalfMask & (1u<<(h-1)));
        w.AwardSetPiece(K::FreeKick,0,{d*41.5f,0,BallRadius},true);
        w.CheckPeriodWhistle();
        REQUIRE(c.PenaltyOnly && c.ProtectedPenalty==1);
        restart(w);
        REQUIRE(w.ExtendedKeeper==11 && !w.Ref.Penalty.Double);
        auto rebound=w;
        rebound.RecordTouch(8,false);
        REQUIRE(rebound.Clock().Whistle==EPeriodWhistle::DeadBall);
        auto caught=w;
        caught.Ball.OwnerIdx=11;
        caught.CheckPeriodWhistle();
        REQUIRE(caught.Clock().Whistle==EPeriodWhistle::DeadBall);
        auto parry=w;
        parry.RecordTouch(11,false);
        parry.CheckPeriodWhistle();
        REQUIRE(parry.Phase==M::LivePlay);
        parry.Ball.Pos={d*53.f,0,.4f};
        parry.HandleBallBoundariesAndGoals();
        parry.CheckPeriodWhistle();
        REQUIRE(parry.HomeGoals==1 && parry.Ref.CloseAfterSignal);
        auto retake=w;
        retake.Ref.Penalty.KeeperAdvanced=true;
        retake.Ref.Penalty.SavedBy=11;
        retake.Ref.Penalty.PreventedGoal=true;
        retake.Ball.OwnerIdx=11;
        retake.CheckPeriodWhistle();
        REQUIRE(retake.bIsPenaltyKick && retake.Clock().PenaltyOnly && !retake.HomeGoals);
        w.Ball.Pos={d*53.f,9.f,.4f};
        w.HandleBallBoundariesAndGoals();
        w.CheckPeriodWhistle();
        REQUIRE(c.Whistle==EPeriodWhistle::DeadBall && !w.HomeGoals);
        w=scene(d);
    }
    auto& a=w.PlayerStats[3];
    auto& b=w.PlayerStats[16];
    b.PlayerId=a.PlayerId;
    b.Goals=4;
    int id,home,entry;
    w.RecomputeRatingsAndMVP(id,home,&entry);
    REQUIRE(entry==16 && id==a.PlayerId);
}

static void lateReview(int d)
{
    for (int half:{1,2,3,4})
    for (int kind:{0,1,2})
    {
        auto w=scene(d);
        w.Half=half;
        auto& clock=w.Periods[half-1];
        clock.Announced=2; clock.Target=2*w.TicksPerMinute();
        clock.Ticks=(half<=2?47:17)*w.TicksPerMinute()+23;
        const int frozen=clock.Ticks, serial=w.RestartSerial;
        if (kind==0)
        {
            w.Ball.OwnerIdx=-1; w.Ball.Pos={d*52.7f,0,.75f};
            w.HandleBallBoundariesAndGoals();
        }
        else
        {
            w.AwardSetPiece(K::FreeKick,1,{d*43.f,0,0},false,
                            kind==1?Reason::OffsideTouch:Reason::Charge);
        }
        w.CheckPeriodWhistle();
        REQUIRE(!w.IsClockRunning() && w.Ref.CloseAfterSignal);
        REQUIRE(w.Reacting() && clock.Whistle==EPeriodWhistle::None);
        bool couldReview=false;
        int wait=0;
        while (w.Reacting() && ++wait<290)
        {
            if (w.RestartStage==Stage::FadeOut && w.RestartTicks<=12) couldReview=true;
            REQUIRE(w.Blackout()==0.f);
            w.Step(SimFixedDt,{});
        }
        REQUIRE(couldReview && wait==174 && !w.Ref.CloseAfterSignal);
        REQUIRE(w.Clock().Ticks==frozen && clock.Whistle==EPeriodWhistle::DeadBall);
        REQUIRE(w.RestartSerial==serial && w.SetPieceType==K::None);
        REQUIRE(w.Phase==((half==1 || half==3)?M::HalfTime:M::FullTime));
        REQUIRE(w.Ref.Crew[0].Gesture==Signal::End && count(w,"GOAL")==(kind==0));
        REQUIRE(w.PeriodSeconds(half-1)==(half<=2?2820:1020)+23*60/w.TicksPerMinute());
    }
}
static void whistleMotion(int d)
{
    using Role=EWhistleRole;
    auto w=scene(d);
    auto& p=w.Players[9]; auto& t=w.Players[15];
    p.Pos={d*13.f,0,.45f};p.Vel={4.f*d,0,0};
    p.AirLeapTimer=.28f;p.AirLeapDuration=.56f;p.AirLeapHeight=.45f;
    p.AnimTimer=.25f;p.AnimState=EActionAnim::Header;
    t.Pos={d*14.f,1,0};t.Vel={d*5.f,0,0};
    t.AnimState=EActionAnim::SlideTackle;t.AnimTimer=.32f;
    w.Ref.Crew[0].Pos={d*10.f,6.f,0};
    Incident foul;foul.Offender=15;foul.Victim=9;foul.Why=Reason::Slide;foul.At=t.Pos;
    w.LogDecision(foul,Call::Stop);
    w.AwardSetPiece(K::FreeKick,0,t.Pos,false,Reason::Slide);
    REQUIRE(w.RestartStage==Stage::Reaction && p.WhistleRole==Role::Fouled && t.WhistleRole==Role::Challenger);
    REQUIRE(AfterWhistle::InMotion(p) && AfterWhistle::InMotion(t));
    const auto log=w.Ref.Log.size(); const auto stats=w.TeamStats[0].Shots;
    const auto first=p.Pos;
    for(int tick=1;tick<=149;++tick)
    {
        ++w.WorldStepCounter;
        const auto foot=t.Pos; const auto prior=p.Pos;
        REQUIRE(w.StepTransition(SimFixedDt));
        REQUIRE((t.Pos-foot).Len2D()<.09f && (p.Pos-prior).Len2D()<.075f);
        if (tick<=15)
        {
            REQUIRE(p.Pos.Z>0 && p.Pos.Z<=prior.Z && p.AnimState==EActionAnim::Header);
            REQUIRE(t.AnimState==EActionAnim::SlideTackle && t.Vel.Len2D()<5.f);
        }
        if (tick==31)
        {
            REQUIRE(p.Pos.Z==0 && !AfterWhistle::InMotion(p) && !AfterWhistle::InMotion(t));
            REQUIRE((p.Pos-first).Len2D()>1.f);
        }
    }
    REQUIRE(p.Relaxed>.5f && t.Relaxed<.42f);
    REQUIRE(w.Ref.Log.size()==log && w.TeamStats[0].Shots==stats);
    REQUIRE(AfterWhistle::Delay(p)<AfterWhistle::Delay(w.Players[0]));
    auto b=t;b.Stamina=18; b.Profile.Positioning=p.Profile.Positioning;
    REQUIRE(AfterWhistle::Delay(b)>AfterWhistle::Delay(p));
    w.HomeGoals=1;w.AwayGoals=0;
    const Vec3 tunnel(-30,-36,0);
    AfterWhistle::Dismiss(w,p,true,tunnel);AfterWhistle::Dismiss(w,t,true,tunnel);
    REQUIRE(p.WhistleRole==Role::Salute && t.WhistleRole==Role::Leave);
    AfterWhistle::Dismiss(w,p,false,tunnel);
    REQUIRE(p.WhistleRole==Role::Leave);
    w.HomeGoals=0;w.Shootout.Series.Winner=1;
    AfterWhistle::Dismiss(w,p,true,tunnel);
    REQUIRE(p.WhistleRole==Role::Leave);
    auto restart=scene(d);
    restart.Players[8].Pos={12.f*d,31,0};
    restart.AwardSetPiece(K::ThrowIn,0,{12.f*d,34,0});
    REQUIRE(restart.Players[8].WhistleRole==Role::Collect);
    REQUIRE(restart.Players[0].WhistleRole==Role::Watch);
    auto previous=restart.Players[8].Pos;
    for(int j=0;j<140;j++){++restart.WorldStepCounter;restart.StepTransition(SimFixedDt);}
    REQUIRE(restart.Players[8].Pos.Y>previous.Y+.5f);
    for(int j=0;j<50;j++){++restart.WorldStepCounter;restart.StepTransition(SimFixedDt);}
    for(const auto& q:restart.Players) REQUIRE(q.WhistleRole==Role::None && q.Relaxed==0);
}

static void verifyPeriods()
{
    for (int rate:{6,10,16})
    {
        auto w=scene();
        w.Config.RealDurationMinutes=rate;
        const int ticks=w.TicksPerMinute();
        w.Half=4;
        for (int i=0;i<4;++i)
        {
            auto& p=w.Periods[i];
            p.Announced=i;
            p.Routine=ticks/40; p.Substitutions=ticks/20; p.Goals=ticks/5; p.Discipline=ticks/10;
            p.Target=i*ticks+ticks/10;
            p.Ticks=(i<2?45:15)*ticks+p.Target+ticks/5+1;
            const FPeriodBreakdown a(w,i);
            REQUIRE(a.Announced==i && a.Added==60*i+18);
            REQUIRE(a.LaterDelays==6 && a.AwaitingWhistle==12);
            REQUIRE(a.RoutineMs==1500 && a.SubstitutionsMs==3000 && a.GoalsMs==12000 && a.DisciplineMs==6000);
            REQUIRE(a.Added==a.Announced*60+a.LaterDelays+a.AwaitingWhistle);
        }
        REQUIRE(FPeriodBreakdown(w,-1).Added==0 && FPeriodBreakdown(w,4).Added==0);
    }
}
static void closingTransition()
{
    for(int h=1;h<=4;++h) for(auto stage:{Stage::FadeOut,Stage::Black})
    {
        auto w=scene();
        w.Half=h; w.HomeAttackDir=h%2?1:-1;
        w.AwardSetPiece(K::ThrowIn,0,{0,34,BallRadius});
        auto& c=w.Periods[h-1];
        c.Announced=1; c.Target=w.TicksPerMinute();
        c.Ticks=(h<3?45:15)*w.TicksPerMinute()+c.Target-1;
        w.RestartStage=stage; w.RestartTicks=8;
        w.DeadTicks=stage==Stage::FadeOut?155:180;
        w.Step(SimFixedDt,{});
        REQUIRE(w.Phase==M::SetPiece && c.Whistle==EPeriodWhistle::None);
        REQUIRE(w.WhistleRead.Reason==EEndPlay::OldRestart && w.WhistleRead.Step==w.WorldStep());
        REQUIRE(w.WhistleRead.Age==w.DeadTicks && c.AttacksKept==0 && c.Target==w.TicksPerMinute());
    }
}

static void openingChoices()
{
    unsigned observed[2]={};
    for (int i=0;i<48;++i) {
        FSimMatchWorld w;
        FSimMatchConfig config;
        config.RandomSeed=2027+i*113;
        config.bDrawEnds=config.ExtraTimeIfDraw=true;
        auto init=[&]{start(w,config,SquadsIn.at({433,100}),SquadsIn.at({433,101}));};
        init();
        REQUIRE(w.Openings[1].Winner==-1);
        auto first=w.Openings[0]; auto rng=w.RngState;
        for(int period=0;period<4;++period) {
            if (period) { w.Phase=M::HalfTime; w.StartPeriod(); }
            const auto o=w.Openings[period/2];
            REQUIRE(o.Winner==0 || o.Winner==1);
            REQUIRE(o.Kicking==(o.TookKick?o.Winner:1-o.Winner));
            REQUIRE(w.Half==period+1 && w.SetPieceTeam==(o.Kicking^(period&1)));
            REQUIRE(w.HomeAttackDir==o.HomeDirection*((period&1)?-1:1));
            REQUIRE(w.Players[0].Pos.X*w.HomeAttackDir<0 && w.Players[11].Pos.X*w.HomeAttackDir>0);
            observed[period/2]|=1u<<(o.Winner+2*int(o.TookKick)+4*int(o.HomeDirection>0));
            w.DecideOpening(period/2);
            REQUIRE(w.Openings[period/2].Kicking==o.Kicking && w.Openings[period/2].HomeDirection==o.HomeDirection);
        }
        init();
        REQUIRE(w.Openings[0].Winner==first.Winner && w.Openings[0].HomeDirection==first.HomeDirection &&
            w.SetPieceTeam==first.Kicking && w.Openings[1].Winner==-1);
        config.bDrawEnds=false;
        init();
        REQUIRE(w.RngState==rng && w.HomeAttackDir==1 && w.SetPieceTeam==0);
    }
    REQUIRE(observed[0]==255u && observed[1]==255u);
}

static void windows()
{
    for(int t:{0,1})
    {
        auto w=scene();
        w.Config.bEnableAwaySubs=true;
        w.Phase=M::SetPiece;
        std::string err;
        auto add=[&](int i) {
            auto p=w.Players[11*t+i].Profile; p.Id=110000+i;
            return w.QueueTeamSubstitution(t,i,p,98,22+i,err);
        };
        for(int round=1;round<=3;++round)
        {
            ++w.RestartSerial;
            REQUIRE(add(round) && w.ApplyPendingTeamSubs(t)==1);
            REQUIRE(w.Ref.Windows[t]==round);
        }
        REQUIRE(add(4) && w.ApplyPendingTeamSubs(t)==1 && w.Ref.Windows[t]==3);
        ++w.RestartSerial;
        REQUIRE(!add(5));
        w.Phase=M::HalfTime;
        REQUIRE(add(5) && w.ApplyPendingTeamSubs(t)==1 && w.Ref.Windows[t]==3);
        REQUIRE(!add(6) && w.CompletedSubEvents.size()==5);
        w.Config.bExtraTimeSubstitution=true;
        REQUIRE(!w.ExtraSubActive() && !add(6));
        w.Config.ExtraTimeIfDraw=true;
        REQUIRE(!w.ExtraSubActive());
        w.Half=2; w.HomeGoals=1;
        REQUIRE(!w.ExtraSubActive() && !add(6));
        w.AwayGoals=1;
        REQUIRE(w.ExtraSubActive() && w.WindowLimit()==4 && w.SubstitutionLimit()==6);
        REQUIRE(add(6) && w.ApplyPendingTeamSubs(t)==1 && w.Ref.Windows[t]==3);
        w.Half=3;
        REQUIRE(!add(7) && w.Ref.Windows[t]==3 && w.CompletedSubEvents.size()==6);
        w.Half=4;
        REQUIRE(!add(7) && w.SubstitutionLimit()==6);
    }
    for (bool bonus:{false,true})
    {
        auto w=scene();
        w.Config.bEnableAwaySubs=true;
        w.Config.ExtraTimeIfDraw=w.Config.ShootoutIfDraw=true;
        w.Config.bExtraTimeSubstitution=bonus;
        w.Config.RegulationSubstitutions=3;
        w.Config.RegulationWindows=2;
        w.Phase=M::SetPiece; ++w.RestartSerial;
        std::string err;
        auto add=[&](int t,int i){
            auto p=w.Players[11*t+i].Profile; p.Id=140000+20*t+i;
            return w.QueueTeamSubstitution(t,i,p,99,33+i,err);
        };
        for(int t:{0,1}) REQUIRE(add(t,1) && add(t,2));
        for(int t:{0,1}) REQUIRE(w.ApplyPendingTeamSubs(t)==2 && w.Ref.Windows[t]==1);
        ++w.RestartSerial;
        for(int t:{0,1}) REQUIRE(add(t,3) && w.ApplyPendingTeamSubs(t)==1 && w.Ref.Windows[t]==2);
        ++w.RestartSerial;
        w.Half=2;
        REQUIRE(!add(0,4) && !add(1,4));
        w.Half=3;
        for (int t:{0,1}) {
            REQUIRE(add(t,4)==bonus);
            REQUIRE(w.ApplyPendingTeamSubs(t)==int(bonus) && w.Ref.Windows[t]==2+int(bonus));
        }
        w.Half=4;
        w.Phase=M::HalfTime;
        w.Periods[3].Whistle=EPeriodWhistle::DeadBall;
        REQUIRE(w.ShootoutDue() && !w.WindowAvailable(0) && !w.WindowAvailable(1));
        w.Phase=M::FullTime;
        REQUIRE(!w.WindowAvailable(0) && !w.WindowAvailable(1));
    }
}
int main(int argc,char** argv)
{
    if (argc!=2) return 2;
    SquadsIn=load(argv[1]);
    deliveryFraming();
    labels();
    for (int d:{1,-1})
    {
        auto w=scene(d);
        w.Config.bHumanControlsHome=true;
        FPlayerInputCmd cmd;
        cmd.bPassPressed=cmd.bLobPressed=cmd.bShootPressed=cmd.bTacklePressed=true;
        cmd.bSkillPressed=cmd.bThroughPressed=cmd.bSwitchPressed=true;
        cmd.ChargeRatio=.91f;
        w.Step(SimFixedDt*.5f,cmd);
        REQUIRE(w.LatchedInput.bShootPressed && w.LatchedInput.bLobPressed);
        const auto step=w.WorldStep();
        const auto touch=w.BallEventSerial();
        const auto tick=w.Clock().Ticks;
        w.DiscardBufferedInput();
        REQUIRE(!w.LatchedInput.bPassPressed && !w.LatchedInput.bLobPressed && !w.LatchedInput.bShootPressed);
        REQUIRE(!w.LatchedInput.bTacklePressed && !w.LatchedInput.bThroughPressed &&
                !w.LatchedInput.bSkillPressed && !w.LatchedInput.bSwitchPressed);
        REQUIRE(w.WorldStep()==step && w.BallEventSerial()==touch && w.Clock().Ticks==tick);
    }
    verifyPeriods();
    openingChoices();
    closingTransition();
    boardOverlap();
    for (int d:{1,-1})
    {
        releaseEvidence(d);
        delayed(d);
        keeperHandPlay(d);
        reboundCredit(d);
        interruptedAttack(d);
        closingRules(d);
        lateReview(d);
        offside(d);
        edges(d);
        discipline(d);
        advantage(d);
        linkedFouls(d); benefitQuality(d); latePlayRead(d);
        keeper(d); returnBall(d);
        following(d);
        fieldAssessment(d);
        offBallRuns(d);
        goalFrameMatrix(d);
        freeKickWall(d);
        restarts(d); delays(d);
        assistants(d); interference(d); offBall(d);
        penalties(d);
        morePenalties(d); restartPoses(d); penaltyImpact(d); viewingAngles(d);
        geometry(d); handGeometry(d); whistleMotion(d);
        fairness(d);
        selectedOrder(d);
        shootout(d);
    }
    windows();
    std::printf("%d referee assertions passed in both directions\n",Checks);
}
