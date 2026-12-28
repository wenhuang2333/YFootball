// Same source and fixed tick as the game. Controlled restarts are separate from unforced matches.
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#define private public
#include "SimCore/SimMatchCore.h"
#undef private
#include "SimCore/SimMatchCore.cpp"
#include "SimCore/MatchView.h"
#include "SimCore/PeriodPresentation.h"

using namespace YSim;
using Phase=EMatchPhase;
using Stage=ERestartStage;
using Kind=ESetPieceType;

FSimMatchWorld world(int seed=2027,bool extra=false)
{
    FSimMatchWorld w;
    FSimMatchConfig c;
    c.RandomSeed=seed;
    c.bHumanControlsHome=false;
    c.ExtraTimeIfDraw=extra;
    w.Initialize(c,{},{},{},{});
    w.bAutoResumeHalfTime=true;
    return w;
}

void step(FSimMatchWorld& w,int n=1)
{
    for(int i=0;i<n;i++) w.Step(SimFixedDt,{});
}

void timing()
{
    auto w=world(73,true);
    w.bAutoResumeHalfTime=false;
    for(int period=1;period<=4;++period)
    {
        const int start[]={0,0,45,90,105};
        assert(w.Half==period && w.MatchMinutes==start[period] && w.AddedSeconds()==0);
        assert(w.HomeAttackDir==(period%2?1:-1));
        while (w.Phase!=Phase::LivePlay) step(w);
        const int total=period<=2?18000:6000;
        assert(!w.Clock().Ticks);
        // No dead time: exactly 300 / 100 s. Model a one-minute board in
        // each period, then another 1.5 seconds lost after it was shown.
        for (int i=1;i<total;++i) w.AdvanceClock();
        auto& t=w.Periods[period-1];
        t.Lost=270;
        w.AdvanceClock();
        assert(t.Announced==1 && t.Target==400 && w.AddedSeconds()==0);
        w.RestartStage=Stage::Black;
        w.AllowanceTicks=0;
        for (int i=0;i<90;++i) w.AdvanceClock();
        assert(t.Target==490 && t.Announced==1 && t.Lost==360);
        w.RestartStage=Stage::None;
        for(int i=0;i<399;++i) w.AdvanceClock();
        if (period==3) w.AwayGoals=1;
        w.AdvanceClock();
        w.CheckPeriodWhistle();
        assert(w.Phase==Phase::LivePlay); // minimum alone is never a whistle
        w.AwardSetPiece(Kind::GoalKick,1,{47,3,BallRadius});
        w.CheckPeriodWhistle();
        assert(t.Whistle==EPeriodWhistle::DeadBall);
        assert(t.Ticks==total+490 && w.AddedSeconds()==73);
        printf("period %d started %d ended %.0f + %ds ticks=%d announced=%d target=%d\n",
            period,start[period],w.MatchMinutes,w.AddedSeconds(),t.Ticks,t.Announced,t.Target);
        if (period==4) break;
        assert(w.Phase==Phase::HalfTime);
        const int interval=period==1?3600:period==2?900:600;
        assert(w.IntervalTicks==interval);
        w.ResumeSecondHalf();
        step(w,interval-1);
        assert(w.Half==period && w.Phase==Phase::HalfTime);
        step(w);
        assert(w.Half==period+1 && w.Blackout()==1);
    }
    assert(w.Phase==Phase::FullTime && w.MatchMinutes==120 && w.PlayerStats[0].PlayedTicks==48000+4*490 && w.PlayerStats[0].Minutes==125);
    for (bool extra:{false,true})
    {
        w=world(73,extra);
        w.Half=2; w.Periods[1].Ticks=17999; w.HomeGoals=extra?1:0;
        w.Phase=Phase::LivePlay;
        w.ClockRunning=true;
        w.AdvanceClock();
        w.AwardSetPiece(Kind::GoalKick,0,{47,3,BallRadius});
        w.CheckPeriodWhistle();
        assert(w.Phase==Phase::FullTime);
    }
    auto p=world();
    p.Phase=Phase::LivePlay; p.ClockRunning=true; p.Periods[0].Ticks=17999;
    p.AwardSetPiece(Kind::FreeKick,0,{41.5f,0,BallRadius},true);
    int i=0;
    while (p.Phase!=Phase::HalfTime && i++<18000) step(p);
    assert(p.HomeShots==1 && p.Phase==Phase::HalfTime);
    printf("last-tick penalty played before break, elapsed %d ticks\n",i);
}

void receptionScanOwnership()
{
    auto w=world();
    auto& first=w.Players[1];
    auto& second=w.Players[2];
    w.AI.Team[0].Scanning=first.Index;
    w.AI.Team[0].Outlet=second.Index;
    w.BeginReception(first,true);
    assert(w.GetTacticalState().PreScannedPlayer==first.Index);
    // A subsequent unexpected touch must not inherit the first player's early scan.
    w.BeginReception(second,false);
    assert(w.GetTacticalState().PreScannedPlayer==-1);
    w.BeginReception(second,true);
    assert(w.GetTacticalState().PreScannedPlayer==second.Index);
    w.AI.Owner=second.Index; // A controlled touch is released.
    w.Ball.OwnerIdx=-1;
    w.PlanTeams(SimFixedDt);
    assert(w.GetTacticalState().PreScannedPlayer==-1);
    w.BeginReception(first,true);
    w.ResetPlay();
    assert(w.GetTacticalState().PreScannedPlayer==-1);
    printf("reception scan ownership: expected receiver only; clears on loss/reset\n");
}

void decisionHistory()
{
    auto observed=world(1043);
    auto control=observed;
    unsigned last=0;
    int events=0;
    for(int tick=0;tick<2000;++tick)
    {
        observed.Step(SimFixedDt,{});
        control.Step(SimFixedDt,{});
        const auto serial=observed.GetTacticalState().DecisionSerial;
        assert(serial==control.GetTacticalState().DecisionSerial);
        assert(observed.RngState==control.RngState);
        assert(observed.Ball.Pos.X==control.Ball.Pos.X && observed.Ball.Pos.Y==control.Ball.Pos.Y);
        while(last<serial)
        {
            const auto* event=observed.DecisionAt(++last);
            assert(event && event->Serial==last && event->Actor>=0 && event->Actor<22);
            assert(event->Half==observed.Half && event->ClockTicks<=observed.Clock().Ticks);
            assert(event->Proposed.Action<=EChoice::Shoot);
            ++events;
        }
    }
    assert(events>0);
    assert(!observed.DecisionAt(0));
    assert(!observed.DecisionAt(last+1));
    const auto latest=*observed.DecisionAt(last);
    observed.ResetPlay();
    assert(observed.DecisionAt(last)->Serial==latest.Serial);
    if(last>64) assert(!observed.DecisionAt(last-64));
    auto throwIn=world(2027);
    throwIn.SetPieceSpot={0,PitchHalfY-.2f,BallRadius};
    const unsigned before=throwIn.GetTacticalState().DecisionSerial;
    throwIn.ReleaseThrow(throwIn.Players[8]);
    const auto* released=throwIn.DecisionAt(before+1);
    assert(released && released->Actor==8 && released->Context==EDecisionContext::Restart);
    assert(released->Proposed.Action<=EChoice::Shoot);
    printf("decision history: %d ordered events, identical seeded replay\n",events);
}

void advantage()
{
    using Cause=EPeriodWhistle;
    int cases=0;
    for(int half:{1,2,3,4}) for(int team:{0,1})
    {
        auto base=world(2027,true);
        base.Half=half;
        base.HomeAttackDir=(half%2?1:-1);
        base.Phase=Phase::LivePlay;
        base.ClockRunning=true;
        auto& c=base.Periods[half-1];
        c.Announced=1; c.Target=410; c.Ticks=(half<3?18000:6000)+409;
        base.AdvanceClock();
        const int id=11*team+6;
        const float dir=team?-base.HomeAttackDir:base.HomeAttackDir;
        const auto active=[](const FSimMatchWorld& a) {
            assert(a.Phase!=Phase::FullTime && a.Phase!=Phase::HalfTime && a.Clock().Whistle==Cause::None);
        };
        const auto ends=[](const FSimMatchWorld& a,Cause why) {
            assert((a.Phase==Phase::FullTime || a.Phase==Phase::HalfTime) && a.Clock().Whistle==why);
            assert(!a.IsClockRunning() && a.Blackout()==0 && a.RestartStage==Stage::None);
        };
        auto w=base;
        w.Ball.OwnerIdx=id;
        for(float x:{39.f,18.f,0.f,-40.f})
        {
            w.Ball.Pos=w.Players[id].Pos={dir*x,0,0};
            for(int j=0;j<900;j++) {w.AdvanceClock();w.CheckPeriodWhistle();}
            active(w);
        }
        w.AwardSetPiece(Kind::ThrowIn,1-team,{dir*30,34,BallRadius});
        w.CheckPeriodWhistle();
        ends(w,Cause::DeadBall);
        for (int k=0;k<6;k++)
        {
            w=base;
            if (k==4)
            {
                w.AI.Team[team].Phase=ETeamPhase::Counter;
                w.Ball.OwnerIdx=id;
                w.Players[id].Vel={dir*3.8f,0,0};
            }
            if (k==5) { w.Ball.OwnerIdx=id; w.Players[id].Vel={dir*6,0,0}; }
            w.AwardSetPiece(k==1 ? Kind::CornerKick : k==2 ? Kind::ThrowIn : Kind::FreeKick,team,
                {(k>3 ? -4.f : k==3 ? 41.5f : 17.5f)*dir,0,BallRadius},k==3);
            w.CheckPeriodWhistle();
            assert(w.Clock().AttacksKept==1);
            active(w); ++cases;
        }
        // A transition tag alone is not a counter. First second of a new,
        // safe dead ball is eligible, an already established restart is not.
        for (int age : {0,1,60,61})
        {
            w=base;
            w.Config.ExtraPlayHardLimitTicks=1;
            w.Config.ExtraPlaySoftLimitTicks=1;
            w.AI.Team[team].Phase=ETeamPhase::Counter;
            w.AI.Possession=team; w.AI.Transition=2.5f;
            w.Ball.OwnerIdx=id; w.Players[id].Vel={dir*1.f,0,0};
            w.CheckPeriodWhistle(); active(w);
            w.Periods[half-1].Ticks-=age;
            w.AwardSetPiece(Kind::ThrowIn,team,{0,34,BallRadius});
            w.CheckPeriodWhistle();
            if (age) step(w,age);
            if (age<=60) ends(w,Cause::DeadBall);
            else active(w);
            ++cases;
        }
        w=base; w.Periods[half-1].Ticks-=61;
        w.AwardSetPiece(Kind::ThrowIn,team,{0,34,BallRadius});
        w.CheckPeriodWhistle();
        step(w,360);
        active(w); assert(w.Phase==Phase::SetPiece);
        step(w,3); active(w); assert(w.Phase==Phase::LivePlay);
        for (int k=0;k<15;k++)
        {
            w=base;
            bool keeper=k==1 || k==2;
            auto& p=w.Players[keeper?11*team:id];
            p.Profile.bIsGK=keeper; p.StrikeType=k==2?1:2;
            w.Ball.LastTouchPlayerIdx=p.Index;
            w.Ball.LastTouchTeam=team;
            w.Ball.Pos={-dir*40,0,1};
            w.Ball.Vel={dir*21,0,8};
            w.OnPassReleased(p,w.Ball.Vel,k!=3 && !keeper);
            w.CheckPeriodWhistle(); active(w);
            w.Ball.Pos.X=-12*dir;
            if (k==4) w.PendingShot.bActive=true;
            if (k==5)
            {
                auto& plan=w.AI.Team[team];
                plan.Phase=ETeamPhase::Counter;
                plan.Passer=id; plan.Receiver=id+1; plan.PassAge=.2f; plan.Flight=1.f;
                plan.Destination={dir*24,0,0};
                w.Players[id+1].Vel={dir*4,0,0};
            }
            if (k==6) w.Ball.OwnerIdx=id;
            if (k==7) w.Ball.LastTouchPlayerIdx=id+1;
            if (k==8) w.Ball.Pos.X=18*dir;
            if (k==9) w.AI.ReboundTime=.65f;
            if (k==10 || k==11)
            {
                auto& read=w.AI.Control;
                read.Advantage=k==10?team:1-team;
                auto& claim=read.Claim[read.Advantage];
                claim.Player=read.Advantage*11+8;
                claim.Point={dir*(k==10?8.f:-19.f),3.f,0};
                w.Players[claim.Player].Vel={dir*4.5f,0,0};
            }
            if (k==12) w.Ball.Pos.X=-17.5f*dir;
            if (k==13) w.Ref.DelayedFlag=true;
            if (k==14) w.Ball.Pos.X=dir*17.5f;
            w.CheckPeriodWhistle();
            if (k==0 || k==1) ends(w,k?Cause::KeeperLong:Cause::Clearance);
            else active(w);
            ++cases;
        }
        w=base;
        w.Ball.Pos={dir*(PitchHalfX+.2f),.5f,.8f};
        w.Ball.LastTouchTeam=team;
        w.HandleBallBoundariesAndGoals();
        w.CheckPeriodWhistle();
        // A final goal locks the clock at the dead ball, shows the reaction
        // and gives the broadcaster a replay slot before the closing whistle.
        // Neither a kickoff nor a premature curtain can break the shot.
        const int sealed=w.Clock().Ticks;
        const auto cut=w.RestartSerial;
        assert(w.Phase==Phase::GoalScored && w.Ref.CloseAfterSignal);
        for (int j=0;j<174;++j)
        {
            active(w);
            assert(!w.IsClockRunning() && w.Clock().Ticks==sealed && w.Blackout()==0);
            assert(w.RestartStage==(j<150?Stage::Reaction:Stage::FadeOut));
            step(w);
        }
        assert(!w.Ref.CloseAfterSignal && w.RestartSerial==cut && w.Clock().Ticks==sealed);
        ends(w,Cause::DeadBall);
        assert(w.HomeGoals+w.AwayGoals==1);
        if(half==2)assert(w.Phase==Phase::FullTime);
        cases+=3;
    }
    printf("period whistle: %d checks across both teams and all four periods passed\n",cases);
}

void positions()
{
    int n=0;
    for(int team:{0,1}) for(int dir:{-1,1}) for(int side:{-1,1}) for(int k=0;k<5;k++)
    {
        auto w=world(); w.HomeAttackDir=dir;
        const float d=team?-dir:dir;
        const float s=side;
        const Kind types[]={Kind::ThrowIn,Kind::CornerKick,Kind::FreeKick,Kind::FreeKick,Kind::GoalKick};
        const Vec3 spots[]={{-50*d,34*s,BallRadius},{51.9f*d,33.4f*s,BallRadius},{29*d,7*s,BallRadius},
                            {41.5f*d,0,BallRadius},{-47*d,3.5f*s,BallRadius}};
        w.Phase=Phase::LivePlay;
        w.ClockRunning=true;
        w.Players[8].bSentOff=w.Players[19].bSentOff=true;
        w.Ball.Pos={4,-7,.11f};
        w.Players[7].Vel={3.5f,0,0};
        const auto previous=w.Players[7].Pos;
        w.AwardSetPiece(types[k],team,spots[k],k==3);
        FSimPlayerProfile sub;
        sub.Id=701;
        sub.Name="Test";
        std::string err;
        assert(w.QueueHomeSubstitution(6,sub,90.f,37,err));
        step(w,149);
        assert(w.Blackout()==0 && w.Players[7].Relaxed>.4f && w.Players[7].Vel.Len2D()<1.4f);
        assert((w.Players[7].Pos-previous).Len2D()>.6f && w.Ball.Pos.X==4);
        assert(w.HomeSubsUsed==0);
        step(w,24);
        assert(w.Blackout()>.94f && w.HomeSubsUsed==0);
        step(w);
        assert(w.Blackout()==1 && w.HomeSubsUsed==1 && w.CompletedSubEvents.size()==1);
        assert(w.Players[6].Profile.Id==701 && w.CompletedSubEvents[0].BenchOwnedIdx==37);
        const int taker=w.Ball.OwnerIdx;
        assert(taker>=0 && taker/11==team && !w.Players[taker].bSentOff);
        int wall=0,box=0;
        for (const auto& a:w.Players)
        {
            if (a.bSentOff || a.Index==taker) continue;
            const auto v=a.Pos; const float gap=(v-w.SetPieceSpot).Len2D();
            assert(v.Z==0 && a.Vel.Len2D()==0 && a.Relaxed==0);
            if(k==3 && a.Slot) assert(v.X*d<=35.5f && gap>=9.15f);
            if(k==3 && a.Team!=team && !a.Slot) assert(v.X*d==PitchHalfX && !v.Y);
            if(k==0 && a.Team!=team) assert(gap>=2.f);
            if(k==1 && a.Team!=team) assert((v-Vec3(d*PitchHalfX,s*PitchHalfY,0)).Len2D()>=10.15f);
            if(k==2 && a.Team!=team) assert(gap>=9.15f);
            if(k==4 && a.Team!=team) assert(v.X*d>=-36.f || std::fabs(v.Y)>20.16f);
            if (a.InRestartWall) ++wall;
            if (a.bInCornerBoxReady && a.Team==team) ++box;
        }
        if(k==0) assert(w.Players[taker].Pos.Y*s>=PitchHalfY && w.Ball.Pos.Z>1.6f);
        if(k==1) assert(box>=5 && (w.Players[taker].Pos-w.Ball.Pos).Len2D()<2.5f);
        if(k==2) assert(wall==4);
        if(k==3) assert(MatchView(w,-2,16.f/9).Eye.X*d<41.5f);
        step(w,81);
        assert(w.RestartStage==Stage::Ready && w.Blackout()==0 && w.Ball.OwnerIdx==taker);
        const auto start=w.Players[taker].Pos, spot=w.Ball.Pos;
        const auto frozen=w.Clock();
        int ticks=0;
        while (w.Phase!=Phase::LivePlay && ++ticks<200)
        {
            assert(!w.ClockRunning && w.Ball.OwnerIdx==taker && w.Ball.Vel.Len()==0);
            assert((w.Ball.Pos-spot).Len()<.0001f);
            step(w);
            assert(w.Clock().Ticks==frozen.Ticks && w.Clock().Lost==frozen.Lost);
            assert(w.Clock().Target==frozen.Target);
        }
        assert(w.ClockRunning && w.Ball.OwnerIdx<0 && w.Ball.Vel.Len()>1.f);
        const int baseLoss[]={0,27,72,147,0};
        assert(w.Clock().Substitutions==36 && w.Clock().Lost==36+baseLoss[k]);
        assert(ticks>=120 && ticks<=180);
        assert(k==0 || (w.Players[taker].Pos-start).Len2D()>1.35f);
        if (n<5) printf("restart %d: ready %d ticks, match time held until release, run-up %.2fm\n",
            k,ticks,(w.Players[taker].Pos-start).Len2D());
        if(k==0) assert(w.Ball.Pos.Z>1.6f && w.Ball.Vel.Y*s<0 && w.Ball.Vel.Z>0 && w.Ball.OwnerIdx==-1);
        if(k==3) assert(w.PenaltyViewTicks>0);
        step(w);
        assert(w.Clock().Ticks==frozen.Ticks+1);
        step(w,33);
        assert(w.HomeSubsUsed==1 && w.Timeline[0].Type=="SUB");
        if(k==3) assert(w.TeamStats[team].Shots==1);
        ++n;
    }
    printf("blackout, walk-off, roster change, restart, launch: %d mirrored cases passed\n",n);
}

void dimensions()
{
    static_assert(PitchHalfX*2==105 && PitchHalfY*2==68 && BallRadius==.11f);
    assert(std::fabs(Goal::PostY-Goal::PostRadius-3.66f)<1e-6f);
    assert(std::fabs(Goal::BarZ-Goal::PostRadius-2.44f)<1e-6f);
    for (int D:{-1,1}) for (int S:{-1,1}) for (int Bar:{0,1}) for (int Block:{0,1})
    {
        FSimBall B;
        B.Pos={D*52.25f,Bar?0.f:S*(Block?3.60f:3.54f),Bar?(Block?2.38f:2.32f):1.f};
        B.Vel={25.f*D,0,0};
        bool Hit=false;
        for (int k=0;k<3;++k) Hit|=AdvanceBall(B,1.f/120,0,0);
        assert(Hit==bool(Block));
        if (!Block) assert(D*B.Pos.X>PitchHalfX+BallRadius && InsideGoalMouth(B.Pos));
    }
    puts("16 edge shots, both posts, underside of bar and whole-ball crossing passed");
}

void cameras()
{
    auto w=world();
    int n=0;
    for(float aspect:{4.f/3,16.f/10,16.f/9,21.f/9}) for(int i=-52;i<=52;i++)
    for(int j=-34;j<=34;j+=2)
    {
        w.Ball.Pos={float(i),float(j),.11f};
        for(int mode:{0,1})
        {
            const auto v=MatchView(w,mode,aspect);
            if(mode) assert(v.Eye.X==0 && v.Aim.X==0);
            else
            {
                assert(std::fabs(v.Eye.Z-16.5f)<.01f);
                if (!i && !j)
                {
                    // At 1280x720 the previous 6.5 m lens projected a
                    // standing 1.80 m player to 41.7 pixels at the centre.
                    assert(v.Fov>57.f && v.Fov<59.f);
                    const float tilt=std::atan2(v.Eye.Z-v.Aim.Z,v.Eye.Y-v.Aim.Y);
                    assert(tilt>.46f && tilt<.50f);
                    auto pixelY=[&](float z) {
                        return 640.f*std::tan(tilt-std::atan2(v.Eye.Z-z,v.Eye.Y))
                            /std::tan(v.Fov*.00872664626f);
                    };
                    const float projected=pixelY(1.8f)-pixelY(0);
                    assert(projected>48.f && projected<52.f);
                    if (aspect==16.f/9)
                        printf("broadcast: eye %.2f m, tilt %.2f deg, FOV %.2f deg, player %.2f px at 1280 wide\n",
                            v.Eye.Z,tilt*57.29578f,v.Fov,projected);
                }
            }
            const Vec3 f=(v.Aim-v.Eye)*(1.f/(v.Aim-v.Eye).Len());
            const Vec3 right=Vec3(-f.Y,f.X,0).Norm2D(), up=Vec3::Cross(f,right);
            const float h=std::tan(v.Fov*.00872664626f);
            auto fits=[&](Vec3 pt) {
                const Vec3 p=pt-v.Eye;
                const float depth=Goal::Dot(p,f);
                if (!(depth>0 && std::fabs(Goal::Dot(p,right))<depth*h &&
                    std::fabs(Goal::Dot(p,up))<depth*h/aspect)){
                    printf("bad view %d %.2f ball=%d,%d check %.2f %.2f %.2f ndc %.2f %.2f\n",mode,aspect,i,j,
                        pt.X,pt.Y,pt.Z,Goal::Dot(p,right)/(depth*h),Goal::Dot(p,up)*aspect/(depth*h));
                    assert(false);
                }
                ++n;
            };
            fits(w.Ball.Pos);
            fits({float(i),float(j),2.24f});
            if (mode)
                for(float end:{1.f,-1.f}) for(float side:{1.f,-1.f}) fits({PitchHalfX*end,PitchHalfY*side,0});
            else
            {
                fits({float(i),float(j),5.f});
                if (j<=16)
                    for(float sign:{1.f,-1.f})
                    {
                        fits({v.Eye.X+sign*21.f,.40f*j,0});
                        fits({v.Eye.X,j*(1.f-12.f/PitchHalfY)+sign*12.f,0});
                    }
                if (j==34)
                    for(float z:{0.f,2.65f}) fits({float(i),35.3f,z});
                const float d=i>0?1.f:-1.f;
                if(std::abs(i)==52 && j==34) fits({d*52.5f,35.6f,0});
                // Free-kick corridor, both penalty areas and all four corners.
                if (std::abs(i)>=36 || (std::abs(i)>=28 && std::abs(j)<=8))
                    for(float y:{-3.78f,3.78f}) for(float z:{0.f,2.56f})
                        fits({d*PitchHalfX,y,z});
            }
        }
    }
    for(int d:{-1,1})
    {
        w.HomeAttackDir=d;
        assert(MatchView(w,2,1.78f).Eye.X*d< -PitchHalfX);
        assert(MatchView(w,3,1.78f).Eye.X*d>PitchHalfX);
        for(int i=0;i<22;++i)
        {
            const auto v=MatchView(w,5+i,1.78f);
            assert((v.Eye.X-w.Players[i].Pos.X)*d*(i<11?1:-1)<0);
        }
    }
    // Require headroom and a visible plant foot from the start of the
    // penalty. Check both goals, both orientations and four screen shapes.
    for (float aspect:{4.f/3,16.f/10,16.f/9,21.f/9}) for(float side:{-1.f,1.f})
    {
        w.HomeAttackDir=int(side); w.SetPieceTeam=0; w.Ball.Pos={0,0,.11f};
        auto fits=[&](int mode,Vec3 pt)
        {
            const auto v=MatchView(w,mode,aspect);
            const auto aim=v.Aim-v.Eye;
            const auto f=aim*(1.f/aim.Len()),right=Vec3(-f.Y,f.X,0).Norm2D();
            const auto up=Vec3::Cross(f,right);
            const float tangent=std::tan(v.Fov*.00872664626f);
            auto dot=[&](Vec3 axis){return Goal::Dot(pt-v.Eye,axis);};
            assert(dot(f)>0);
            assert(std::fabs(dot(right))<dot(f)*tangent);
            assert(std::fabs(dot(up))*aspect<dot(f)*tangent);
        };
        for (float y:{-3.78f,3.78f})
        {
            fits(-2,{side*52.5f,y,2.56f});
            fits(2,{-side*52.5f,y,2.56f});
            fits(3,{side*52.5f,y,2.56f});
        }
        for(float z:{0.f,2.10f}) for(float x:{37.3f,41.5f}) fits(-2,{x*side,0,z});
    }
    // Test the camera itself, not just the points inside its projection.
    for (float x:{-54.f,0.f,54.f}) for (float y:{-35.f,0.f,35.f})
    {
        w.Ball.Pos={x,y,3.5f};
        for(auto& a:w.Players) { a.Pos={x,y,0}; a.Vel={x*.18f,y*.13f,0}; }
        for (int mode=-2;mode<27;mode++)
        {
            const auto v=MatchView(w,mode,1.78f);
            assert(std::fabs(v.Eye.X)<=56.1f && std::fabs(v.Eye.Y)<=36.5f);
        }
    }
    printf("%d points projected, 16.5m rail, corners, both goals and 22 tracking targets\n",n);
    w.Phase=Phase::LivePlay;
    w.Ball.Pos={0,0,.11f};
    for(int holder=0;holder<22;++holder)
    {
        const int other=(holder+11)%22, next=(other/11)*11+(other+1)%11;
        w.Ball.OwnerIdx=holder;
        for(auto& p:w.Players) { p.bSentOff=false; p.Pos={22,14,0}; }
        w.Players[holder].Pos={2,0,0};
        w.Players[other].Pos={-1,0,0};
        w.Players[next].Pos={1.3f,0,0};
        auto pair=MatchNamePair(w);
        assert(pair[0]==holder && pair[1]==other);
        w.Players[other].bSentOff=true;
        assert(MatchNamePair(w)[1]==next);
        w.Ball.OwnerIdx=-1;
        assert(MatchNamePair(w)[0]==-1);
        w.Phase=Phase::SetPiece; w.Ball.OwnerIdx=holder;
        assert(MatchNamePair(w)[0]==-1);
        w.Phase=Phase::LivePlay;
    }
    puts("22 owners, opponent closest to ball, dismissal and no owner passed");
}

// A tight lens can pass the static checks and still lose a diagonal ball
// while the camera catches up. Sample the live 120 Hz paths at 30 fps.
void movingCamera()
{
    auto w=world();
    constexpr float xs[]={-51,-36,-26,0,20,37,51}, ys[]={-33,-20,0,18,26,32};
    constexpr float dt=1.f/30;
    int passes=0,frames=0;
    float peak=0,edge=0;
    for(float aspect:{4.f/3,16.f/10,16.f/9,21.f/9})
    for(int kind:{0,1,2}) // ground, lofted, cross
    for(float ax:xs) for(float ay:ys) for(float bx:xs) for(float by:ys)
    {
        const bool cross=kind==2;
        const Vec3 start{ax,ay,BallRadius}, delta=Vec3(bx,by,cross?1.16f:.27f)-start;
        const float range=delta.Len2D();
        if (range<12.f || range>(kind==0?36.f:cross?44.f:70.f)) continue;
        auto& ball=w.Ball;
        ball={};
        ball.Pos=start;
        auto view=MatchView(w,0,aspect);
        const Vec3 dir=delta.Norm2D();
        ball.Spin={dir.Y*10.f,-dir.X*10.f,0};
        const float duration=kind==0?range/23.f:Tactics::AirTime(range,.95f,cross);
        ball.Vel=kind==0?dir*27.f:PlanFlight(delta,ball.Spin,duration,35.f);
        ++passes;
        for(int j=0;j<duration*30;++j)
        {
            for(int stepIndex=0;stepIndex<4;++stepIndex) AdvanceBall(ball,dt*.25f,0,0);
            if (std::fabs(ball.Pos.X)>PitchHalfX || std::fabs(ball.Pos.Y)>PitchHalfY) break;
            const auto target=MatchView(w,0,aspect);
            // Match the live damping in AFootballMatchManager::UpdateCamera.
            const float u=std::clamp((ball.Pos.Y-8.f)/25.f,0.f,1.f);
            const float speed=4.2f+5.8f*u*u*(3.f-2.f*u);
            const float a=1.f-std::exp(-dt*speed);
            view.Eye+=(target.Eye-view.Eye)*a;
            view.Aim+=(target.Aim-view.Aim)*a;
            view.Fov+=(target.Fov-view.Fov)*(1.f-std::exp(-dt*6.f));
            const Vec3 axis=view.Aim-view.Eye, f=axis*(1.f/axis.Len()), p=ball.Pos-view.Eye;
            const Vec3 right=Vec3(-f.Y,f.X,0).Norm2D(), up=Vec3::Cross(f,right);
            const float width=Goal::Dot(f,p)*std::tan(view.Fov*.00872664626f);
            const float offset=std::max(std::fabs(Goal::Dot(right,p)),std::fabs(Goal::Dot(up,p))*aspect);
            assert(width>0 && offset<.95f*width);
            peak=std::max(peak,ball.Pos.Z);
            edge=std::max(edge,offset/width);
            ++frames;
        }
    }
    assert(peak>9.f);
    printf("moving camera: %d routes, %d frames, peak %.2f m, max screen offset %.3f of half-frame\n",
        passes,frames,peak,edge);
}

void closing()
{
    const Vec3 tunnel(-42,38,0);
    int cases=0;
    for(int fps:{24,30,60,120}) for(int half:{1,2,3,4}) for(bool extra:{false,true})
    {
        auto w=world(2027,extra);
        w.Half=half;
        w.HomeAttackDir=(half%2?1:-1);
        w.ClockRunning=true;
        w.Phase=Phase::LivePlay;
        auto& c=w.Periods[half-1];
        c.Ticks=(half<3?18000:6000)-1;
        w.AdvanceClock();
        w.Players[7].Vel={4.5f,0,0};
        w.Players[7].Pos={3,0,0};
        w.Players[3].bSentOff=true;
        w.AwardSetPiece(Kind::GoalKick,0,{-47,0,BallRadius});
        w.CheckPeriodWhistle();
        assert(w.Phase==((half==4 || (half==2 && !extra))?Phase::FullTime:Phase::HalfTime));
        FPeriodPresentation show;
        const float dt=1.f/fps;
        const int ticks=c.Ticks;
        const auto count=w.Timeline.size();
        show.Update(w,dt,tunnel);
        assert(show.Waiting() && show.Age==0);
        for(int n=1;n<=8*fps;n++)
        {
            w.Step(dt,{});
            show.Update(w,dt,tunnel);
            const double seconds=double(n)/fps;
            assert(c.Ticks==ticks && !w.IsClockRunning() && w.Timeline.size()==count);
            assert(show.Waiting()==(seconds<6.6));
            if (seconds<=6. || seconds>=7.2) assert(show.Fade()<.0001f);
            if (seconds>=6.4 && seconds<=6.8) assert(show.Fade()>.9999f);
            assert((w.Players[7].Pos-Vec3(3,0,0)).Len()==0);
            assert((show.Actors[3].Pos-w.Players[3].Pos).Len()==0);
            if (n==4*fps)
            {
                const auto& a=show.Actors[7];
                if (w.Phase==Phase::FullTime) assert(a.Vel.Len2D()<.1f);
                else assert(a.Vel.Len2D()>.7f && Vec3::Dot2D(a.Vel,tunnel-a.Pos)>0);
            }
        }
        if (w.Phase==Phase::HalfTime){
            w.IntervalTicks=0; w.ResumeSecondHalf(); show.Update(w,dt,tunnel);
            assert(!show.Active() && w.Blackout()==1.f);
        }
        ++cases;
    }
    printf("closing presentation: %d period / frame rate cases, clock frozen, 6 s hold, panel masked, cleared on restart\n",cases);
}

void match(int fps,int seed,bool extra)
{
    auto w=world(seed,extra);
    int frames=0;
    float maxSpeed=0;
    while (w.Phase!=Phase::FullTime && ++frames<fps*1500)
    {
        w.Step(1.f/fps,{});
        for(const auto& a:w.Players) maxSpeed=std::max(maxSpeed,a.Vel.Len2D());
    }
    assert(w.Phase==Phase::FullTime && frames>=660*fps);
    printf("match seed=%d fps=%d extra=%d end=%.0f score=%d-%d wall=%.3f cuts=%d top_speed=%.2f\n",
        seed,fps,extra,w.MatchMinutes,w.HomeGoals,w.AwayGoals,float(frames)/fps,w.RestartSerial,maxSpeed);
    for(int i=0;i<w.Half;i++)
    {
        const auto& t=w.Periods[i];
        assert(t.Whistle!=EPeriodWhistle::None);
        assert(t.Ticks>=(i<2?18000:6000)+t.Target);
        assert(t.Lost==t.Routine+t.Substitutions+t.Goals+t.Discipline);
        printf("  period=%d ticks=%d board=%d added_seconds=%d lost_ticks=%d routine=%d goals=%d foul=%d whistle=%d extension=%d protected=%d\n",
            i+1,t.Ticks,t.Announced,(t.Ticks-(i<2?18000:6000))*60/400,t.Lost,t.Routine,t.Goals,t.Discipline,int(t.Whistle),t.Ticks-(i<2?18000:6000)-t.Target,t.AttacksKept);
    }
}
int main()
{
    setbuf(stdout,nullptr);
    dimensions(); timing(); receptionScanOwnership(); decisionHistory(); advantage(); positions(); cameras(); movingCamera(); closing();
    for(int fps:{30,60,120}) match(fps,2027,false);
    for(int seed:{1,2,3,4,5,6,7,8,9,10,12,22,31,65,83,132,412}) match(60,seed,true);
}
