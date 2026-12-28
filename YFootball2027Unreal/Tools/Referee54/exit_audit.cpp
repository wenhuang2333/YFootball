// Re-run the exact batch from the first kick. Match the independent ball-event
// stream to every open-play whistle, including the two extra periods.
#include "Fixtures.h"
#include "WhistleTrace.h"
#include <cstdio>
#include <sstream>
#include <string>
using namespace YSim;
using K=EBallEventKind;
struct Expected {
    int steps,board,lost,routine,subs,goals,cards,target,kept;
    std::string reason;
};
int main(int argc,char** argv)
{
    assert(argc==3 || argc==4);
    std::ofstream trace;
    if(argc==4) { trace.open(argv[3]);assert(trace);WhistleTrace::header(trace); }
    const auto squads=load(argv[1]);
    const int clubs[]={100,101,173,109,108,102};
    std::map<int,std::map<int,Expected>> games;
    std::ifstream periods(argv[2]);
    std::string line;
    assert(std::getline(periods,line) && line.starts_with("seed,period,ticks,announced,"));
    while(std::getline(periods,line))
    {
        for(char& c:line) if(c==',')c=' ';
        int seed,h;
        Expected p;
        std::istringstream row(line);
        assert(row>>seed>>h>>p.steps>>p.board>>p.lost>>p.routine>>p.subs>>p.goals>>p.cards>>p.target>>p.kept>>p.reason);
        assert(games[seed].emplace(h,p).second);
    }
    assert(!games.empty());
    int live=0,dead=0,protectedStops=0;
    std::puts("seed,period,reason,waitTicks,protected,actor,releaseStep,endStep,launchX,whistleX,forwardSpeed,launchZ");
    for(const auto& [seed,ends]:games)
    {
        const int k=(seed-2027)/3343;
        assert(k>=0 && 2027+3343*k==seed && (ends.size()==2 || ends.size()==4));
        FSimMatchConfig c;
        c.RealDurationMinutes=10; c.DifficultyTier=2; c.RandomSeed=seed;
        c.Tactics[0].Style=EPlayStyle(k%4); c.Tactics[1].Style=EPlayStyle((k/4+1)%4);
        c.ExtraTimeIfDraw=c.ShootoutIfDraw=ends.size()==4;
        FSimMatchWorld w;
        start(w,c,squads.at({433,clubs[k%6]}),squads.at({433,clubs[(k%6)^1]}));
        FBallEvent kick{};
        WhistleTrace observed;
        uint64_t cursor=0;
        unsigned ended=0;
        for (int t=0;t<150000 && ended<ends.size();++t)
        {
            w.Step(SimFixedDt,{});
            if(argc==4)observed.record(trace,w,seed);
            bool whistle=false;
            while(cursor<w.BallEventSerial())
            {
                const auto* e=w.BallEventAt(++cursor);
                assert(e);
                if(e->Kind==K::KickPass || e->Kind==K::KickClear || e->Kind==K::KickHeader)kick=*e;
                if(e->Kind==K::Whistle)whistle=true;
            }
            w.AcknowledgeBallEvents(cursor);
            const auto& p=w.Clock();
            if(w.Half!=int(ended+1) || p.Whistle==EPeriodWhistle::None)continue;
            const auto& expected=ends.at(w.Half);
            assert(whistle && !w.IsClockRunning() && p.Ticks==expected.steps && p.Announced==expected.board);
            assert(p.Target==expected.target && p.Lost==expected.lost && p.AttacksKept==expected.kept);
            assert(expected.reason==w.WhistleReasonName(p.Whistle));
            const int wait=p.Ticks-(w.Half>2?6000:18000)-p.Target;
            assert(wait>=0);
            protectedStops+=p.AttacksKept;
            ++ended;
            if(p.Whistle==EPeriodWhistle::DeadBall)
            {
                ++dead;
                std::printf("%d,%d,dead_ball,%d,%d,,,%u,,,,\n",seed,w.Half,wait,p.AttacksKept,w.WorldStep());
                continue;
            }
            const bool keeper=p.Whistle==EPeriodWhistle::KeeperLong;
            assert(keeper || p.Whistle==EPeriodWhistle::Clearance);
            assert(kick.Half==w.Half && kick.Actor>=0 && kick.Actor==w.Ball.LastTouchPlayerIdx && w.Ball.OwnerIdx<0);
            const auto& player=w.Players[kick.Actor];
            const float dir=player.Team ? -float(w.HomeAttackDir) : float(w.HomeAttackDir);
            assert(keeper==player.Profile.bIsGK);
            if(keeper)assert(kick.PostVel.X*dir>=13.f && kick.PostVel.Len2D()>=16.f && kick.PostVel.Z>2.f);
            else assert(kick.Kind==K::KickClear);
            assert(std::abs(w.Ball.Pos.X)<PitchHalfX/3.f && w.Ball.Vel.X*dir>2.f);
            ++live;
            std::printf("%d,%d,%s,%d,%d,%d,%u,%u,%.3f,%.3f,%.3f,%.3f\n",seed,w.Half,expected.reason.c_str(),
                wait,p.AttacksKept,kick.Actor,kick.WorldStep,w.WorldStep(),kick.Position.X*dir,w.Ball.Pos.X*dir,
                w.Ball.Vel.X*dir,kick.PostVel.Z);
        }
        assert(ended==ends.size());
    }
    std::fprintf(stderr,"matched %zu fixtures: %d live exits in neutral third, %d dead balls, %d protected stops\n",
        games.size(),live,dead,protectedStops);
}
