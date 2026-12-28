// Observe the same league fixtures and fixed steps as MatchAI/benchmark.cpp.
// No forced incidents. Separate match, decision and release records.
#include "Fixtures.h"
#include "Match3D/ReplayLens.h"
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <fstream>
#include <string>
using namespace YSim;
using namespace YSim::Laws;
// Inspect a rolling window without writing a single pose or image. Verify the
// entire goal approach, not just the final shot, on different aspect ratios.
struct GoalCoverage
{
    std::array<Vec3,200> Ball{};
    int Cut=-1,Available=0,Goals=0,Tested=0;
    float Maximum=0;
    void Watch(const FSimMatchWorld& w)
    {
        const auto Step=w.WorldStep();
        if (Cut!=w.RestartSerial) { Cut=w.RestartSerial; Available=0; }
        Ball[Step%Ball.size()]=w.Ball.Pos;
        Available=std::min(Available+1,197);
        if (!(w.Phase==EMatchPhase::GoalScored || w.Ref.DisallowedGoal) || w.Ref.SignalStep!=Step) return;
        ++Goals;
        const int End=w.Ball.Pos.X<0?-1:1;
        const auto First=Step+1-Available;
        for(float Aspect:{4.f/3,16.f/9,21.f/9})
        {
            const float Length=(Step-First+53.f)/(60.f*.77f)+.50f+(w.Ref.GoalChecked?2.72f:0.f);
            const auto Progress=[&](uint32_t At){return (.16f+(At-First)/(60.f*.77f))/Length;};
            ReplayLens::GoalAngles Options;
            for (uint32_t j=First;j<=Step;j+=2) Options.Add(Ball[j%Ball.size()],End,Progress(j),Aspect);
            const int Side=Options.Choose();
            for (uint32_t j=First;j<=Step;++j)
            {
                const auto Position=Ball[j%Ball.size()];
                const auto Shot=ReplayLens::Goal(Position,End,Side,Progress(j),Aspect);
                const auto At=ReplayLens::Project(Shot,Position,Aspect);
                assert(std::isfinite(At.X) && std::isfinite(At.Y) && At.Z>.01f);
                Maximum=std::max(Maximum,std::max(std::fabs(At.X),std::fabs(At.Y)));
                ++Tested;
            }
        }
    }
};
// Observe every visible run-up and both sides of the clock transition.
// One application step is exactly one simulation tick in this harness.
static void advance(FSimMatchWorld& w)
{
    const int half=w.Half;
    const int clock=w.Clock().Ticks;
    const bool preparing=w.RestartStage==ERestartStage::Ready || w.RestartStage==ERestartStage::FadeIn;
    if(preparing) assert(!w.IsClockRunning());
    w.Step(SimFixedDt,{});
    if(preparing && w.Half==half) assert(w.Clock().Ticks==clock);
}
template<class P> static int assessmentTicks(const P& p)
{
    if constexpr (requires { p.Assessment; }) return p.Assessment;
    else return 0;
}
static void periods(std::ofstream& file,const FSimMatchWorld& w,int first)
{
    for(int i=first;i<w.Half;++i)
    {
        const auto& p=w.Periods[i];
        assert(p.Lost==p.Goals+p.Substitutions+p.Discipline+p.Routine);
        assert(p.Announced>=0 && p.Target>=p.Announced*400);
        assert(p.Target>=p.Lost && p.Target-p.Lost<400);
        assert(p.Ticks>=(i<2?18000:6000)+p.Target);
        assert(p.Whistle==EPeriodWhistle::DeadBall || p.Whistle==EPeriodWhistle::KeeperLong ||
               p.Whistle==EPeriodWhistle::Clearance);
        file<<w.Config.RandomSeed<<','<<(i+1)<<','<<p.Ticks<<','<<p.Announced<<','<<p.Lost<<','
            <<(p.Routine-assessmentTicks(p))<<','<<p.Substitutions<<','<<p.Goals<<','<<p.Discipline<<','<<p.Target<<','
            <<p.AttacksKept<<','<<w.WhistleReasonName(p.Whistle)<<','<<assessmentTicks(p)<<'\n';
    }
}
// Replay the drawn regulation fixtures from kickoff with a winner required.
// No score injection, time skipping, scripted penalties or manipulated AI.
static void cup(std::ofstream& file,std::ofstream& clockFile,const FSimMatchWorld& league,FSimMatchConfig cfg,
                const Lineup& home,const Lineup& away)
{
    cfg.ExtraTimeIfDraw=cfg.ShootoutIfDraw=true;
    FSimMatchWorld w;
    start(w,cfg,home,away);
    int ticks=0,decider=-1,matchShots=-1,matchGoals=-1;
    uint64_t previous=0;
    while(w.Phase!=EMatchPhase::FullTime && ticks<150000)
    {
        const auto half=w.Half;
        advance(w);
        ++ticks;
        if (w.Half!=half)
        {
            assert(w.Half==half+1 && w.MatchMinutes==w.PeriodStart() && !w.IsClockRunning());
            assert(w.PeriodStart()==(w.Half==2?45:w.Half==3?90:105));
            if (w.Half==3)
            {
                assert(w.HomeGoals==league.HomeGoals && w.AwayGoals==league.AwayGoals);
                for(int i:{0,1})
                    assert(w.Periods[i].Ticks==league.Periods[i].Ticks && w.Periods[i].Lost==league.Periods[i].Lost);
            }
        }
        if(w.Shootout.Started)
        {
            if(decider<0)
            {
                decider=w.Clock().Ticks;
                matchShots=w.HomeShots+w.AwayShots;
                matchGoals=w.HomeGoals;
            }
            assert(w.Half==4 && w.MatchMinutes==120 && !w.IsClockRunning() && w.Clock().Ticks==decider);
            assert(w.HomeGoals==w.AwayGoals && w.AwayGoals==matchGoals && w.HomeShots+w.AwayShots==matchShots);
        }
        previous=w.BallEventSerial();
        w.AcknowledgeBallEvents(previous);
    }
    assert(w.Phase==EMatchPhase::FullTime && w.Half==4 && w.MatchMinutes==120 && !w.Ref.Abandoned);
    assert(ticks>=60*(800+60+15+10));
    periods(clockFile,w,2);
    for (int i=0;i<4;++i)
    {
        const auto& period=w.Periods[i];
        assert(period.Ticks>=(i<2?18000:6000)+period.Target);
        assert(period.Announced>=0 && period.Target>=period.Announced*400);
        assert(period.Whistle==EPeriodWhistle::DeadBall || period.Whistle==EPeriodWhistle::KeeperLong ||
               period.Whistle==EPeriodWhistle::Clearance);
    }
    const auto& tie=w.Shootout;
    const auto& series=tie.Series;
    assert(tie.Started==(w.HomeGoals==w.AwayGoals));
    if(tie.Started)
    {
        assert(series.Winner>=0 && series.Winner==int(series.Goals[1]>series.Goals[0]));
        assert(series.Goals[0]!=series.Goals[1] && tie.History.size()>=6);
        int goals[2]{},kicks[2]{},team=series.First;
        for(const auto& taken:tie.History)
        {
            assert(taken.Player/11==team);
            if(taken.Outcome==Shootout27::Result::Retake) continue;
            goals[team]+=taken.Outcome==Shootout27::Result::Goal;
            ++kicks[team]; team=1-team;
        }
        for (int t:{0,1}) assert(goals[t]==series.Goals[t] && kicks[t]==series.Kicks[t]);
    }
    const int winner=tie.Started?series.Winner:int(w.AwayGoals>w.HomeGoals);
    file<<cfg.RandomSeed<<','<<league.HomeGoals<<','<<league.AwayGoals<<','<<w.HomeGoals<<','<<w.AwayGoals<<','
        <<tie.Started<<','<<series.Goals[0]<<','<<series.Goals[1]<<','<<tie.History.size()<<','<<winner<<','<<ticks/60.;
    for(auto& e:w.Periods)
        file<<','<<e.Ticks<<','<<e.Announced<<','<<e.Target<<','<<w.WhistleReasonName(e.Whistle);
    file<<'\n';
    file.flush();
    const auto attempts=tie.History.size(), entries=w.Timeline.size(), stats=w.PlayerStats.size();
    w.ReleasePlaybackData();
    assert(tie.History.size()==attempts && w.Timeline.size()==entries && w.PlayerStats.size()==stats);
    assert(!w.BallEventSerial() && w.GoalNet.Points.empty() && w.Ref.Log.empty());
}

int main(int argc,char** argv)
{
    if (argc<4) return 2;
    const auto squads=load(argv[1]);
    const int clubs[]={100,101,173,109,108,102};
    const std::string out=argv[2];
    const int count=std::atoi(argv[3]), startIndex=argc>4?std::atoi(argv[4]):0;
    std::ofstream results(out+"/games.csv"), decisions(out+"/calls.csv"), balls(out+"/ball.csv");
    std::ofstream knockout(out+"/knockout.csv");
    std::ofstream clockFile(out+"/periods.csv");
    assert(results && decisions && balls && knockout && clockFile);
    clockFile<<"seed,period,ticks,announced,lost,routine,substitutions,goals,discipline,target,protected,whistle,assessment\n";
    knockout<<"seed,h90,a90,h120,a120,shootout,pHome,pAway,attempts,winner,seconds";
    for(int half=1;half<=4;++half)
        knockout<<",ticks"<<half<<",board"<<half<<",lost"<<half<<",whistle"<<half;
    knockout<<'\n';
    results<<"seed,seconds,goals,shots,passes,fouls,yellow,red,offside,corners,dead,pk,hold,candidates,target,close,collisions,distance,lead,miss,steps,delay1,delay2,when1,when2,flagDelay,disallowed,goalLineCheck,shotDelay,advantages,realised,recalled,refDrops,retakes,reviewedGoals,goalFrames,screenMax\n";
    decisions<<"seed,half,tick,step,incident,reason,decision,player,stat,x,y,closing,reckless,serious,obvious,spa,persistent,attempt,penalty\n";
    balls<<"seed,half,tick,step,type,x,y,z,vx,vy,vz,pre,actor\n";
    for (int k=startIndex;k<startIndex+count;++k)
    {
        FSimMatchConfig cfg;
        cfg.RealDurationMinutes=10;
        cfg.RandomSeed=2027u+3343u*k;
        cfg.DifficultyTier=2;
        cfg.Tactics[0].Style=EPlayStyle(k%4);
        cfg.Tactics[1].Style=EPlayStyle((k/4+1)%4);
        FSimMatchWorld w;
        start(w,cfg,squads.at({433,clubs[k%6]}),squads.at({433,clubs[(k%6)^1]}));
        GoalCoverage framing;
        int steps=0,candidates=0,target=0,delay=0,collisions=0,near=0,live=0,pk=0,miss=0;
        double distance=0,lead=0;
        int flagDelay=0,disallowed=0,goalLineCheck=0,shotDelay=0;
        bool flagged=false,checked=false,shot=false;
        uint64_t cursor=0;
        while(w.Phase!=EMatchPhase::FullTime && steps<108000)
        {
            ++steps;
            advance(w);
            framing.Watch(w);
            const auto& f=w.Ref;
            const auto& ai=w.GetTacticalState();
            flagDelay+=f.DelayedFlag && !flagged;
            flagged=f.DelayedFlag;
            goalLineCheck+=f.GoalChecked && !checked;
            checked=f.GoalChecked;
            shotDelay+=f.FlagShot && !shot;
            shot=f.FlagShot;
            for (int i:{1,2})
            {
                const auto& ar=f.Crew[i];
                const float s=i==1?1.f:-1.f;
                const bool GoalLine=ar.Pos.X*s>52.79f && ar.Pos.Y*s>=20.159f;
                assert(ar.Pos.X*s>=-.001f && ar.Pos.X*s<=52.801f && (ar.Pos.Y*s>=34.f || GoalLine) && ar.Pos.Y*s<=35.f);
                assert(std::isfinite(ar.Yaw) && std::isfinite(f.Crew[0].Yaw));
            }
            while(cursor<w.BallEventSerial())
            {
                const auto* e=w.BallEventAt(++cursor);
                assert(e);
                using B=EBallEventKind;
                if(e->Kind==B::KickPass || e->Kind==B::KickClear || e->Kind==B::KickHeader)
                {
                    const int team=e->Actor/11;
                    const auto mask=f.Lines[team].Candidates;
                    const int pick=ai.Team[team].Receiver;
                    candidates+=mask!=0;
                    target+=pick>=0 && (mask&(1u<<pick));
                    if (pick>=0 && ai.Team[team].Passer==e->Actor && f.Lines[team].Passer==e->Actor)
                        near+=std::fabs(f.Lines[team].Line-f.Lines[team].Edge[pick])<1.5f;
                    continue;
                }
                if (e->Kind==B::PenaltyRelease) ++pk;
                collisions+=e->Kind==B::Official;
                if (e->Kind==B::GroundBounce || e->Kind==B::GroundTouch || e->Kind==B::DuelSqueeze) continue;
                balls<<cfg.RandomSeed<<','<<e->Half<<','<<e->Tick<<','<<e->WorldStep<<','<<int(e->Kind)<<','
                     <<e->Position.X<<','<<e->Position.Y<<','<<e->Position.Z<<','<<e->PostVel.X<<','<<e->PostVel.Y<<','
                     <<e->PostVel.Z<<','<<e->PreVel.Len()<<','<<e->Actor<<'\n';
            }
            w.AcknowledgeBallEvents(cursor);
            if(w.Phase!=EMatchPhase::LivePlay) continue;
            ++live;
            delay=std::max(delay,f.HoldSteps);
            const auto& u=f.Crew[0];
            distance+=(u.Pos-w.Ball.Pos).Len2D();
            for(const auto& p:w.Players) if(!p.bSentOff && (p.Pos-u.Pos).Len2D()<.42f) ++miss;
            for(int i:{1,2})
            {
                float s=i==1?1.f:-1.f,first=-100.f,second=-100.f;
                for(const auto& p:w.Players) if(!p.bSentOff && p.Team==(w.HomeAttackDir==s))
                {
                    const float x=p.Pos.X*s;
                    second=std::max(second,std::min(first,x)); first=std::max(first,x);
                }
                lead+=std::fabs(std::max({0.f,second,w.Ball.Pos.X*s})-f.Crew[i].Pos.X*s);
            }
        }
        assert(w.Phase==EMatchPhase::FullTime && w.MatchMinutes==90 && w.Half==2 && !w.Ref.Abandoned);
        assert(!w.Ref.Advantage() && w.Ref.ToBook.empty());
        assert(steps>=660*60);
        const auto& h=w.TeamStats[0];
        const auto& a=w.TeamStats[1];
        const auto& t=w.Periods;
        for (const auto& e:w.Timeline) disallowed+=e.Type=="DISALLOWED";
        int advantages=0,realised=0,recalled=0,refDrops=0,retakes=0;
        for(const auto& item:w.Ref.Log)
        {
            advantages+=item.Outcome==Call::Advantage;
            realised+=item.Outcome==Call::Realised;
            recalled+=item.Outcome==Call::Recall;
            refDrops+=item.F.Why==Reason::OfficialContact && item.Outcome==Call::Stop;
            retakes+=item.Outcome==Call::Retake;
        }
        assert(flagDelay>=shotDelay);
        assert(advantages==realised+recalled);
        assert(advantages==h.Advantages+a.Advantages);
        assert(realised==h.AdvantagesPlayed+a.AdvantagesPlayed);
        assert(recalled==h.AdvantagesRecalled+a.AdvantagesRecalled);
        assert(refDrops==h.Drops+a.Drops);
        assert(disallowed==h.DisallowedGoals+a.DisallowedGoals);
        results<<cfg.RandomSeed<<','<<steps/60.<<','<<w.HomeGoals+w.AwayGoals<<','<<a.Shots+h.Shots<<','
           <<a.PassesAttempted+h.PassesAttempted<<','<<a.Fouls+h.Fouls<<','<<a.YellowCards+h.YellowCards<<','
           <<a.RedCards+h.RedCards<<','<<a.Offsides+h.Offsides<<','<<a.Corners+h.Corners<<','<<w.RestartSerial<<','
           <<pk<<','<<delay<<','<<candidates<<','<<target<<','<<near<<','<<collisions<<','<<distance/live<<','
           <<lead/(live*2)<<','<<miss<<','<<live<<','<<t[0].Announced<<','<<t[1].Announced<<','
           <<(t[0].Ticks-18000)/400.<<','<<(t[1].Ticks-18000)/400.<<','
           <<flagDelay<<','<<disallowed<<','<<goalLineCheck<<','<<shotDelay<<','<<advantages<<','
           <<realised<<','<<recalled<<','<<refDrops<<','<<retakes<<','<<framing.Goals<<','<<framing.Tested<<','<<framing.Maximum<<'\n';
        for(const auto& doc:w.Ref.Log)
        {
            const auto& f=doc.F;
            decisions<<cfg.RandomSeed<<','<<doc.Period<<','<<doc.Tick<<','<<doc.AtStep<<','<<f.Step<<','
              <<Description(f.Why)<<','<<int(doc.Outcome)<<','<<f.Offender<<','<<doc.Stat<<','<<f.At.X<<','
              <<f.At.Y<<','<<f.Closing<<','<<f.Reckless<<','<<f.Serious<<','<<f.Obvious<<','<<f.Promising<<','
              <<f.Persistent<<','<<f.PlayedBall<<','<<f.Penalty<<'\n';
        }
        periods(clockFile,w,0);
        results.flush(); decisions.flush(); balls.flush(); clockFile.flush();
        if(w.HomeGoals==w.AwayGoals)
            cup(knockout,clockFile,w,cfg,squads.at({433,clubs[k%6]}),squads.at({433,clubs[(k%6)^1]}));
    }
    std::printf("%d full-time matches from %d\n",count,startIndex);
}
