// One real shot per seed. Stop at the referee's decision, before celebration.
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
using namespace YSim;
int main(int argc,char** argv)
{
    if (argc<2) return 2;
    const auto squads=load(argv[1]);
    const int n=argc>2?std::atoi(argv[2]):128;
    const int clubs[]={100,101,173,109,108,102};
    int results[5]{};
    std::puts("seed,team,end,player,result,predicted,face,high,velocity,scored,touched");
    for (int k=0;k<n;++k)
    {
        FSimMatchConfig cfg;
        cfg.RandomSeed=2027u+3343u*k;
        cfg.ExtraTimeIfDraw=cfg.ShootoutIfDraw=true;
        FSimMatchWorld w;
        start(w,cfg,squads.at({433,clubs[k%6]}),squads.at({433,clubs[(k%6)^1]}));
        w.Half=4; w.MatchMinutes=120; w.StartShootout();
        auto& tie=w.Shootout;
        // Rotate the starter, including the keeper and the lower rated takers.
        std::swap(tie.Order[tie.Series.First][0],tie.Order[tie.Series.First][k%11]);
        w.PrepareShootoutKick();
        float face=0,high=0,velocity=0;
        bool predicted=false;
        for(int j=0;j<5000 && tie.History.empty();++j)
        {
            w.Step(SimFixedDt,{});
            if (velocity==0 && w.Phase==EMatchPhase::LivePlay)
            {
                predicted=w.PendingShot.bHitTarget;
                velocity=w.Ball.Vel.Len();
                auto projected=w.Ball;
                for (int i=0;i<120 && tie.End*projected.Pos.X<PitchHalfX;++i)
                    AdvanceBall(projected,SimFixedDt*.5f,w.Water,w.LooseSnow);
                face=projected.Pos.Y;high=projected.Pos.Z;
            }
        }
        assert(tie.History.size()==1);
        assert(!w.HomeShots && !w.AwayShots && !w.HomeGoals && !w.AwayGoals && !w.IsClockRunning());
        const auto& kick=tie.History.front();
        const int outcome=int(kick.Outcome);
        results[outcome]++;
        std::printf("%d,%d,%d,%d,%d,%d,%.4f,%.4f,%.4f,%d,%d\n",cfg.RandomSeed,kick.Player/11,
                    tie.End,kick.Player,outcome,int(predicted),face,high,velocity,int(outcome==0),w.Ball.LastTouchPlayerIdx==tie.Keeper);
    }
    std::fprintf(stderr,"attempts=%d goals=%d wide=%d saved=%d retake=%d fault=%d\n",n,
                 results[0],results[1],results[2],results[3],results[4]);
}
