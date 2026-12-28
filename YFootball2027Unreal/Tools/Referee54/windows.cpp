// Replay long waits. --tail also includes protected stops and extra time. Inspect
// public ball events without changing SimCore or requiring a special build.
#include "Fixtures.h"
#include <cstdio>
#include <sstream>
#include <string>
#include <set>
using namespace YSim;
using B=EBallEventKind;
int main(int argc,char** argv)
{
    const bool tail=argc==4 && std::string(argv[3])=="--tail";
    assert(argc==3 || tail);
    auto squads=load(argv[1]);
    std::ifstream waits(argv[2]);
    std::string line;
    assert(std::getline(waits,line) && line.starts_with("seed,period,boardTicks,laterTicks,waitTicks,addedTicks,protected,whistle"));
    const int clubs[]={100,101,173,109,108,102};
    std::set<std::pair<int,int>> visited;
    std::puts("seed,period,waitTicks,step,event,actor,keeper,directionalX,forwardSpeed,horizontalSpeed,heightSpeed");
    while(std::getline(waits,line))
    {
        for (char& c:line) if(c==',') c=' ';
        int seed,period,board,later,wait,added,kept;
        std::string reason;
        std::istringstream row(line);
        assert(row>>seed>>period>>board>>later>>wait>>added>>kept>>reason);
        if(tail ? wait<=2000 : (wait<=4000 || kept || period>2))continue;
        const int normal=period<=2 ? 18000 : 6000;
        assert(visited.emplace(seed,period).second);
        const int k=(seed-2027)/3343;
        assert(k>=0 && seed==2027+3343*k);
        FSimMatchConfig cfg;
        cfg.RealDurationMinutes=10;
        cfg.RandomSeed=seed;
        cfg.DifficultyTier=2;
        cfg.ExtraTimeIfDraw=cfg.ShootoutIfDraw=period>2;
        cfg.Tactics[0].Style=EPlayStyle(k%4);
        cfg.Tactics[1].Style=EPlayStyle((k/4+1)%4);
        FSimMatchWorld w;
        start(w,cfg,squads.at({433,clubs[k%6]}),squads.at({433,clubs[(k%6)^1]}));
        uint64_t cursor=0;
        int passes=0,clears=0,keepers=0,punts=0,stops=0;
        bool seen=false;
        for(int step=0;step<150000 && w.Periods[period-1].Whistle==EPeriodWhistle::None;++step)
        {
            const auto before=w.RestartStage;
            w.Step(SimFixedDt,{});
            const auto& clock=w.Clock();
            const int elapsed=clock.Ticks-normal-clock.Target;
            const bool due=w.Half==period && clock.Announced>=0 && elapsed>=0;
            if(due && (!seen || before!=ERestartStage::Reaction) && w.RestartStage==ERestartStage::Reaction)
            {
                ++stops;
                std::printf("%d,%d,%d,%u,reaction,-1,0,0,0,0,0\n",seed,period,elapsed,w.WorldStep());
            }
            // Include the kick immediately preceding expiry so a ball
            // already in flight is not silently omitted from inspection.
            if(due && !seen)
            {
                std::printf("%d,%d,%d,%u,at_target,%d,0,0,0,%.2f,%.2f\n",seed,period,elapsed,w.WorldStep(),
                    w.Ball.OwnerIdx,w.Ball.Vel.Len2D(),w.Ball.Vel.Z);
                seen=true;
            }
            while(cursor<w.BallEventSerial())
            {
                auto* e=w.BallEventAt(++cursor);
                assert(e);
                if(!due && !(w.Half==period && clock.Announced>=0 && elapsed>=-360))continue;
                const auto kind=e->Kind;
                const bool pass=kind==B::KickPass || kind==B::KickHeader || kind==B::KickClear;
                if(!pass && kind!=B::KickChip && kind!=B::KickShot && kind!=B::BoundaryOut &&
                   kind!=B::Whistle && kind!=B::Foul && kind!=B::Offside && kind!=B::GoalLineCross)continue;
                const auto& v=e->PostVel;
                const bool keeper=e->Actor>=0 && w.Players[e->Actor].Profile.bIsGK;
                const int dir=e->Actor<0?0:(e->Actor>=11?-1:1)*w.HomeAttackDir;
                const bool punt=pass && keeper && v.X*dir>=13.f && v.Len2D()>=16.f && v.Z>2.f;
                if(due)
                {
                    passes+=pass; clears+=kind==B::KickClear && !keeper; keepers+=pass && keeper; punts+=punt;
                }
                const char* label=kind==B::KickClear?"clear":kind==B::KickHeader?"header":kind==B::KickPass?"pass":
                    kind==B::KickChip?"chip":kind==B::KickShot?"shot":kind==B::Whistle?"whistle":
                    kind==B::BoundaryOut?"out":kind==B::Foul?"foul":kind==B::Offside?"offside":"goal_line";
                std::printf("%d,%d,%d,%u,%s,%d,%d,%.2f,%.2f,%.2f,%.2f\n",seed,period,elapsed,e->WorldStep,label,e->Actor,
                    int(keeper),e->Position.X*dir,v.X*dir,v.Len2D(),v.Z);
            }
            w.AcknowledgeBallEvents(cursor);
        }
        const auto& c=w.Periods[period-1];
        assert(seen && c.Ticks==normal+added && c.Target==board+later && added==c.Target+wait &&
            c.AttacksKept==kept && reason==w.WhistleReasonName(c.Whistle));
        std::fprintf(stderr,"%d H%d wait=%d deliveries=%d outfieldClears=%d keeperDeliveries=%d longKeeperCandidates=%d reactions=%d exitCancel=%d reason=%s\n",
            seed,period,wait,passes,clears,keepers,punts,stops,c.ExitCounter+c.ExitThreat+c.ExitReversal,reason.c_str());
    }
    if(tail)std::fprintf(stderr,"%zu reproduced periods over five additional minutes, including extra time\n",visited.size());
    else std::fprintf(stderr,"%zu reproduced regulation periods over ten additional minutes without a protected stoppage\n",visited.size());
}
