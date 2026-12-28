// Same paired fixtures and offset as deep-law51. No timeout in the match.
// The outer bound fails this test if the world has not reached full time.
#include "ForecastFixture.h"
#include <cstdio>
int main(int argc,char** argv)
{
    assert(argc==3);
    FILE* reasons=std::fopen(argv[2],"w");
    assert(reasons);
    std::fprintf(reasons,"key,period,step,waitTicks,decision,ballX,ballY,ownerBefore,speedXBefore,transitionBefore,awardedTeam,kind\n");
    const auto teams=load(argv[1]);
    std::puts("key,half,goals,ticks,board,target,wait,whistle,area,counter,penalty,exitReversal,exitCounter,exitThreat");
    for(int game=0;game<40;++game)
    {
        FSimMatchWorld w;
        int key=forecastFixture(w,teams,game,true,nullptr,8300000);
        for(int step=0;step<150000 && w.Phase!=EMatchPhase::FullTime;++step)
        {
            const auto old=w.Clock();
            const int period=w.Half,owner=w.Ball.OwnerIdx;
            const auto velocity=owner>=0?w.Players[owner].Vel:w.Ball.Vel;
            const float transition=w.GetTacticalState().Transition;
            w.Step(SimFixedDt,{});
            if (period!=w.Half) continue;
            const auto& c=w.Clock();
            if (c.Announced<0 || c.Ticks<18000+c.Target) continue;
            const char* decision=nullptr;
            if (c.Whistle!=old.Whistle) decision=w.WhistleReasonName(c.Whistle);
            else if (c.ProtectedArea!=old.ProtectedArea) decision="keep_area";
            else if (c.ProtectedPenalty!=old.ProtectedPenalty) decision="keep_penalty";
            else if (c.ProtectedCounter!=old.ProtectedCounter) decision="keep_counter";
            else if (c.ExitReversal!=old.ExitReversal) decision="direction_or_third";
            else if (c.ExitCounter!=old.ExitCounter) decision="counter_outlet";
            else if (c.ExitThreat!=old.ExitThreat) decision="threat_at_landing";
            if (decision)
                std::fprintf(reasons,"%d,%d,%u,%d,%s,%.2f,%.2f,%d,%.2f,%.2f,%d,%d\n",
                    key,period,w.WorldStep(),c.Ticks-18000-c.Target,decision,w.Ball.Pos.X,w.Ball.Pos.Y,
                    owner,velocity.X,transition,w.Phase==EMatchPhase::SetPiece?w.SetPieceTeam:-1,int(w.SetPieceType));
        }
        assert(w.Phase==EMatchPhase::FullTime && w.Half==2 && w.WorldStep()>=39600);
        for(int i=0;i<2;++i)
        {
            const auto& c=w.Periods[i];
            assert(c.Ticks>=18000+c.Target && c.Target>=400*c.Announced);
            assert(c.Whistle==EPeriodWhistle::Clearance || c.Whistle==EPeriodWhistle::KeeperLong || c.Whistle==EPeriodWhistle::DeadBall);
            assert(c.AttacksKept==c.ProtectedArea+c.ProtectedCounter+c.ProtectedPenalty);
            std::printf("%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d\n",key,i+1,w.HomeGoals+w.AwayGoals,c.Ticks,c.Announced,c.Target,
                c.Ticks-18000-c.Target,int(c.Whistle),c.ProtectedArea,c.ProtectedCounter,c.ProtectedPenalty,c.ExitReversal,c.ExitCounter,c.ExitThreat);
        }
        std::fflush(stdout);
    }
    std::fclose(reasons);
}
