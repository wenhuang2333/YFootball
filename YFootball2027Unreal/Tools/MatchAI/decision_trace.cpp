// Post-decision events only. This observer never calls ReadPlay or advances RNG.
#include "SimCore/SimMatchCore.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cerrno>
#include <climits>
#include <cinttypes>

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
    bool bCandidates=false;
    if((argc!=4 && argc!=5) || !ParseSeed(argv[1],seed) || !ParseInt(argv[2],duration) ||
       !ParseInt(argv[3],limit) || duration<1 || duration>10 || limit<1)
    {
        std::fprintf(stderr,"usage: decision_trace SEED REAL_DURATION_MINUTES MAX_STEPS [--candidates]\n");
        return 2;
    }
    if(argc==5)
    {
        if(std::strcmp(argv[4],"--candidates")!=0)
        {
            std::fprintf(stderr,"usage: decision_trace SEED REAL_DURATION_MINUTES MAX_STEPS [--candidates]\n");
            return 2;
        }
        bCandidates=true;
    }
    FSimMatchConfig config;
    config.RandomSeed=seed;
    config.RealDurationMinutes=duration;
    config.bHumanControlsHome=false;
    config.bTraceDecisions=bCandidates;
    FSimMatchWorld world;
    // Empty lineups use SimCore's own defaults; no missing Content/roster dependency.
    world.Initialize(config,{},{},{},{});
    world.bAutoResumeHalfTime=true;
    unsigned cursor=world.GetTacticalState().DecisionSerial;
    if(!bCandidates)
    {
        std::printf("{\"kind\":\"header\",\"schema\":1,\"seed\":%u,\"real_duration_minutes\":%d,\"lineups\":\"simcore_defaults\"}\n",seed,duration);
    }
    else
    {
        std::printf("{\"kind\":\"header\",\"schema\":1,\"obs_schema_hash\":\"0x%016" PRIX64 "\",\"seed\":%u,\"real_duration_minutes\":%d,\"lineups\":\"simcore_defaults\",\"candidates\":true}\n",
                    ObservationSchemaV1Hash,seed,duration);
    }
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
            if(!bCandidates)
            {
                std::printf("{\"kind\":\"decision\",\"serial\":%u,\"step\":%d,\"half\":%d,\"clock_ticks\":%d,\"actor\":%d,\"context\":%d,\"action\":%d,\"receiver\":%d,\"score\":%.6f,\"safety\":%.6f,\"power\":%.6f,\"skill\":%u,\"chip\":%s,\"target\":[%.6f,%.6f,%.6f],\"ball\":[%.6f,%.6f,%.6f]}\n",
                    event->Serial,steps,event->Half,event->ClockTicks,event->Actor,int(event->Context),
                    int(c.Action),c.Receiver,c.Score,c.Safety,c.Power,unsigned(c.Skill),c.Chip?"true":"false",c.Target.X,c.Target.Y,c.Target.Z,
                    event->BallPosition.X,event->BallPosition.Y,event->BallPosition.Z);
            }
            else
            {
                const auto* tr=world.DecisionTraceAt(event->Serial);
                if(!tr)
                {
                    std::fprintf(stderr,"decision trace missing or overrun at serial %u\n",event->Serial);
                    return 3;
                }
                std::printf("{\"kind\":\"decision\",\"serial\":%u,\"step\":%d,\"half\":%d,\"clock_ticks\":%d,\"actor\":%d,\"context\":%d,\"action\":%d,\"receiver\":%d,\"score\":%.6f,\"safety\":%.6f,\"power\":%.6f,\"skill\":%u,\"chip\":%s,\"target\":[%.6f,%.6f,%.6f],\"ball\":[%.6f,%.6f,%.6f],\"rng_before\":%u,\"rng_after\":%u,\"obs_hash\":\"0x%016" PRIX64 "\",\"truncated\":%s,\"legacy_id\":%u,\"selected_id\":%u,\"fallback\":%u,\"actual_receiver\":%d,\"skill_executed\":%s,\"reject_counts\":[%u,%u,%u,%u,%u,%u],\"candidates\":[",
                    event->Serial,steps,event->Half,event->ClockTicks,event->Actor,int(event->Context),
                    int(c.Action),c.Receiver,c.Score,c.Safety,c.Power,unsigned(c.Skill),c.Chip?"true":"false",c.Target.X,c.Target.Y,c.Target.Z,
                    event->BallPosition.X,event->BallPosition.Y,event->BallPosition.Z,
                    tr->RandomStateBefore,tr->RandomStateAfter,tr->ObsHash,tr->Truncated?"true":"false",
                    tr->LegacyCandidateId,tr->SelectedCandidateId,unsigned(tr->Fallback),tr->ActualReceiver,
                    tr->bSkillExecuted?"true":"false",
                    tr->RejectCounts[0],tr->RejectCounts[1],tr->RejectCounts[2],tr->RejectCounts[3],
                    tr->RejectCounts[4],tr->RejectCounts[5]);
                for(uint8_t i=0;i<tr->Count;++i)
                {
                    const auto& ch=tr->Choices[i];
                    if(i) std::putchar(',');
                    std::printf("{\"id\":%u,\"action\":%d,\"receiver\":%d,\"target\":[%.6f,%.6f,%.6f],\"power\":%.6f,\"safety\":%.6f,\"legacy_score\":%.6f,\"cont_delta\":%.6f,\"has_cont\":%s,\"skill\":%u,\"variant\":%u,\"chip\":%s,\"legal\":%s,\"post_processed\":%s,\"is_fallback\":%s}",
                        ch.Id,int(ch.Action),ch.Receiver,ch.Target.X,ch.Target.Y,ch.Target.Z,ch.Power,ch.Safety,ch.LegacyScore,
                        ch.ContinuationDelta,ch.HasContinuation?"true":"false",unsigned(ch.Skill),unsigned(ch.Variant),
                        ch.Chip?"true":"false",ch.Legal?"true":"false",ch.PostProcessed?"true":"false",ch.IsFallback?"true":"false");
                }
                std::printf("]}\n");
            }
        }
    }
    std::printf("{\"kind\":\"result\",\"complete\":%s,\"steps\":%d,\"home_goals\":%d,\"away_goals\":%d,\"decisions\":%u}\n",
                world.Phase==EMatchPhase::FullTime?"true":"false",steps,world.HomeGoals,world.AwayGoals,cursor);
    return world.Phase==EMatchPhase::FullTime?0:4;
}
