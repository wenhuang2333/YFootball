// Post-decision events only. This observer never calls ReadPlay or advances RNG.
#include "SimCore/SimMatchCore.h"
#include <cstdio>
#include <cstdlib>
#include <cerrno>
#include <climits>

using namespace YSim;

static bool ParseInt(const char* text, int& value)
{
    errno=0;
    char* end=nullptr;
    const long parsed=std::strtol(text,&end,10);
    if(errno || end==text || *end || parsed<0 || parsed>INT_MAX) return false;
    value=int(parsed);
    return true;
}

static bool ParseSeed(const char* text, uint32_t& value)
{
    if(*text<'0' || *text>'9') return false;
    errno=0;
    char* end=nullptr;
    const unsigned long parsed=std::strtoul(text,&end,10);
    if(errno || end==text || *end || parsed>UINT32_MAX) return false;
    value=uint32_t(parsed);
    return true;
}

int main(int argc,char** argv)
{
    uint32_t seed=2027;
    int duration=2, limit=60000;
    if(argc!=4 || !ParseSeed(argv[1],seed) || !ParseInt(argv[2],duration) ||
       !ParseInt(argv[3],limit) || duration<1 || duration>10 || limit<1)
    {
        std::fprintf(stderr,"usage: decision_trace SEED REAL_DURATION_MINUTES MAX_STEPS\n");
        return 2;
    }
    FSimMatchConfig config;
    config.RandomSeed=seed;
    config.RealDurationMinutes=duration;
    config.bHumanControlsHome=false;
    FSimMatchWorld world;
    // Empty lineups use SimCore's own defaults; no missing Content/roster dependency.
    world.Initialize(config,{},{},{},{});
    world.bAutoResumeHalfTime=true;
    unsigned cursor=world.GetTacticalState().DecisionSerial;
    std::printf("{\"kind\":\"header\",\"schema\":1,\"seed\":%u,\"real_duration_minutes\":%d,\"lineups\":\"simcore_defaults\"}\n",seed,duration);
    int steps=0;
    while(world.Phase!=EMatchPhase::FullTime && steps<limit)
    {
        world.Step(SimFixedDt,{});
        ++steps;
        const auto next=world.GetTacticalState().DecisionSerial;
        for(;cursor<next;)
        {
            const auto* event=world.DecisionAt(++cursor);
            if(!event)
            {
                std::fprintf(stderr,"decision history overrun or reset at serial %u\n",cursor);
                return 3;
            }
            const auto& c=event->Proposed;
            std::printf("{\"kind\":\"decision\",\"serial\":%u,\"step\":%d,\"half\":%d,\"clock_ticks\":%d,\"actor\":%d,\"context\":%d,\"action\":%d,\"receiver\":%d,\"score\":%.6f,\"safety\":%.6f,\"power\":%.6f,\"skill\":%u,\"chip\":%s,\"target\":[%.6f,%.6f,%.6f],\"ball\":[%.6f,%.6f,%.6f]}\n",
                event->Serial,steps,event->Half,event->ClockTicks,event->Actor,int(event->Context),
                int(c.Action),c.Receiver,c.Score,c.Safety,c.Power,unsigned(c.Skill),c.Chip?"true":"false",c.Target.X,c.Target.Y,c.Target.Z,
                event->BallPosition.X,event->BallPosition.Y,event->BallPosition.Z);
        }
    }
    std::printf("{\"kind\":\"result\",\"complete\":%s,\"steps\":%d,\"home_goals\":%d,\"away_goals\":%d,\"decisions\":%u}\n",
                world.Phase==EMatchPhase::FullTime?"true":"false",steps,world.HomeGoals,world.AwayGoals,cursor);
    return world.Phase==EMatchPhase::FullTime?0:4;
}
