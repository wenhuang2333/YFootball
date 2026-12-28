#pragma once
#include "SimCore/SimMatchCore.h"

// Same calculation for the scoreboard and the compact result file. Work from
// cumulative endpoints so rounding on the three displayed intervals telescopes.
namespace YSim
{
    struct FPeriodBreakdown
    {
        int Announced = 0, Added = 0, LaterDelays = 0, AwaitingWhistle = 0;
        int RoutineMs = 0, SubstitutionsMs = 0, GoalsMs = 0, DisciplineMs = 0, AssessmentMs = 0;
        explicit FPeriodBreakdown(const FSimMatchWorld& W, int Index)
        {
            if (Index<0 || Index>=W.Half || Index>=int(W.Periods.size())) return;
            const auto& P=W.Periods[Index];
            const int Rate=W.TicksPerMinute();
            const auto Millis=[Rate](int Ticks) { return int(int64_t(Ticks)*60000/Rate); };
            Announced=std::max(0,P.Announced);
            const int Target=Millis(P.Target)/1000;
            Added=std::max(0,W.PeriodSeconds(Index)-(Index<2?2700:900));
            LaterDelays=std::max(0,Target-60*Announced);
            AwaitingWhistle=std::max(0,Added-Target);
            RoutineMs=Millis(P.Routine-P.Assessment);
            SubstitutionsMs=Millis(P.Substitutions);
            GoalsMs=Millis(P.Goals);
            DisciplineMs=Millis(P.Discipline);
            AssessmentMs=Millis(P.Assessment);
        }
    };
}
