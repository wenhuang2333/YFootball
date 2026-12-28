#pragma once
#include "SimCore/SimMatchCore.h"
#include <cassert>
#include <ostream>

// Use only public observations. Compare all four independent loss counters
// before/after each tick. Preserve exact steps rather than adding rounded seconds.
struct ClockAudit
{
    struct Observation {
        int half,phase,stage,kind,serial;
        bool running,penalty,decider;
        YSim::FPeriodTime clock;
        static Observation read(const YSim::FSimMatchWorld& w)
        {
            return {w.Half,int(w.Phase),int(w.RestartStage),int(w.SetPieceType),w.RestartSerial,
                    w.IsClockRunning(),w.bIsPenaltyKick,w.Shootout.Started,w.Clock()};
        }
    };
    // Old snapshots have a single routine delay counter.
    template<class Period> static int care(const Period& p)
    {
        if constexpr (requires { p.Assessment; }) return p.Assessment;
        else return 0;
    }
    static void header(std::ostream& out)
    {
        out<<"seed,half,phase,stage,kind,serial,running,penalty,decider,first,steps,tick0,tick1,"
            "lost,routine,discipline,substitutions,goals,board0,board1,target0,target1,later,assessment\n";
    }
    Observation start{};
    YSim::FPeriodTime last{};
    int first=0, count=0, later=0, total=0;
    void write(std::ostream& out,unsigned seed)
    {
        if (!count) return;
        const auto& c=start.clock;
        out<<seed<<','<<start.half<<','<<start.phase<<','<<start.stage<<','<<start.kind<<','<<start.serial<<','
           <<start.running<<','<<start.penalty<<','<<start.decider<<','<<first<<','<<count<<','
           <<c.Ticks<<','<<last.Ticks<<','<<last.Lost-c.Lost<<','<<last.Routine-c.Routine-care(last)+care(c)<<','
           <<last.Discipline-c.Discipline<<','<<last.Substitutions-c.Substitutions<<','<<last.Goals-c.Goals<<','
           <<c.Announced<<','<<last.Announced<<','<<c.Target<<','<<last.Target<<','<<later<<','<<care(last)-care(c)<<'\n';
        count=later=0;
    }
    void record(std::ostream& out,unsigned seed,int step,const Observation& p,const YSim::FSimMatchWorld& w)
    {
        const auto& x=p.clock;
        const auto& c=w.Periods[p.half-1];
        const int lost=c.Lost-x.Lost, tick=c.Ticks-x.Ticks;
        ++total;
        assert(step==total);
        assert(tick==int(p.running && !p.decider));
        assert(lost>=0 && lost<=tick && c.Lost==c.Routine+c.Discipline+c.Substitutions+c.Goals);
        assert(care(c)>=care(x) && care(c)-care(x)<=c.Routine-x.Routine);
        assert(c.Routine>=x.Routine && c.Discipline>=x.Discipline && c.Goals>=x.Goals &&
               c.Substitutions>=x.Substitutions);
        if (p.stage==int(YSim::ERestartStage::Ready) || p.stage==int(YSim::ERestartStage::FadeIn))
            assert(!tick && !lost);
        if (x.Announced>=0)
            assert(c.Announced==x.Announced && c.Target==x.Target+lost);
        else if (c.Announced>=0)
        {
            const int t=w.TicksPerMinute();
            assert(c.Ticks==t*(p.half<=2?45:15));
            assert(c.Announced==(c.Lost+t-1)/t && c.Target==c.Announced*t);
        }
        if (count && (p.phase!=start.phase || p.half!=start.half || p.kind!=start.kind ||
            p.penalty!=start.penalty || p.stage!=start.stage || p.running!=start.running ||
            p.serial!=start.serial || p.decider!=start.decider || x.Announced!=start.clock.Announced))
            write(out,seed);
        if (!count) { first=step; start=p; }
        last=c;
        if (x.Announced>=0) later+=lost;
        ++count;
    }
};
