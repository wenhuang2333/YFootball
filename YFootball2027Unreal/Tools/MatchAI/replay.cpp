// This is exactly the same initial configuration and clock as benchmark.cpp.
#include "Fixtures.h"
#include "SimCore/TacticalSample.h"
#include <cstdio>
#include <cstdlib>

int main(int argc,char** argv)
{
    if(argc!=4 && argc!=5)return 2;
    auto squads=load(argv[1]);
    FSimMatchConfig cfg;
    cfg.RealDurationMinutes=6;
    cfg.RandomSeed=unsigned(std::atoi(argv[2]));
    cfg.DifficultyTier=2;
#ifndef YF_BASELINE
    cfg.Tactics[0].Style=EPlayStyle(std::atoi(argv[3]));
#endif
    FSimMatchWorld w;
    start(w,cfg,squads.at({433,100}),squads.at({433,101}));
#ifndef YF_BASELINE
    if(argc==5){
        auto* profiles=std::fopen(argv[4],"w");
        if(!profiles)return 3;
        for(const auto& p:w.Players)
            std::fprintf(profiles,"%s\n",Observer::Attributes(p.Profile).c_str());
        if(std::fclose(profiles)!=0)return 3;
    }
#endif
    for(int f=0;f<50000;++f){
        if(f%6==0 || w.Phase==EMatchPhase::FullTime)
            std::puts(Observer::Sample(w).c_str());
        if(w.Phase==EMatchPhase::FullTime)return 0;
        w.Step(SimFixedDt,{});
    }
    return 1;
}
