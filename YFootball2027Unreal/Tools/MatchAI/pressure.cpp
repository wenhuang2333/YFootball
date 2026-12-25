// Outcome after a confirmed save. Keep actual contests in the sample, including
// interrupted kicks. No access to private passes, team selection or RNG.
#include "Fixtures.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string_view>

struct WatchRestart {
    bool watching=false, away=false, freed=false;
    float lastHeld=0;
    int footTicks=0, receiver=-1, action=0;
    int saves=0, released=0, arrived=0, dangerous=0, steps=0, held=0, failed=0, hoof=0;
    float farthest=105;
    void tick(const FSimMatchWorld& w,int team,std::FILE* trace){
        if(w.Phase!=EMatchPhase::LivePlay){watching=false;return;}
        const auto& state=w.GetTacticalState();
        const int keeper=team*11;
        const auto& b=w.Ball;
        const float dir=team?-w.HomeAttackDir:w.HomeAttackDir;
        const float depth=b.Pos.X*dir;
        const float danger=std::hypot(PitchHalfX+depth,b.Pos.Y);
        if(b.OwnerIdx>=0 && b.OwnerIdx/11==team && state.Control.Stable){
            ++held;
            farthest=std::min(farthest,std::hypot(PitchHalfX-depth,b.Pos.Y));
        }
        if(b.OwnerIdx==keeper && w.Players[keeper].HoldTime>0){
            if(!watching || away){watching=true;away=false;++saves;}
            steps=footTicks=action=0;
            receiver=-1;lastHeld=w.MatchMinutes;
            return;
        }
        if(!watching)return;
        if(!away && b.OwnerIdx==keeper){
            ++footTicks;
            action=int(state.Choices[keeper].Action);
            receiver=state.Choices[keeper].Receiver;
            return;
        }
        if(!away){
            away=true;
            freed=b.LastTouchPlayerIdx==keeper && b.OwnerIdx<0;
            if(freed){
                ++released;
                hoof+=state.Choices[keeper].Action==EChoice::Clear;
            }else ++failed;
        }
        if(b.OwnerIdx>=0){
            arrived+=b.OwnerIdx/11==team;
            const bool loss=b.OwnerIdx/11!=team && danger<23.f;
            dangerous+=loss;
            // Attach individual observations to the same run that reports
            // the totals. No second simulation with a potentially newer build.
            if(trace && (loss || !freed))
                std::fprintf(trace,"%u,%d,%d,%.4f,%.4f,%d,%d,%d,%d,%d,%d,%.3f,%d\n",
                             w.Config.RandomSeed,w.Config.RealDurationMinutes,team,lastHeld,w.MatchMinutes,
                             footTicks,action,receiver,int(freed),steps,b.OwnerIdx,danger,int(loss));
            watching=false;
        }else if(++steps>=120)watching=false;
    }
};

// Older comparison worlds do not expose period clocks. Never backfill a
// missing measurement from the newer clock.
template<class World> int added(const World& w) {
    if constexpr (requires { w.AddedSeconds(); }) return w.AddedSeconds();
    return -1;
}

int main(int argc, char** argv){
    assert(argc>=2);
    const auto teams=load(argv[1]);
    const int clubs[]={100,101,173,109,108,102};
    const int count=argc>2?std::atoi(argv[2]):96;
    const int minutes=argc>3?std::atoi(argv[3]):2;
    const bool vary=argc>4 && std::string_view(argv[4])=="mixed";
    auto* trace=argc>5?std::fopen(argv[5],"a"):nullptr;
    if(argc>5 && !trace)return 3;
    puts("seed,minutes,team,style,shots,goals,passes,complete,closest,saves,released,clearances,interrupted,ownFirst,danger,ticks,firstAddedSec,secondAddedSec");
    for(int k=0;k<count;++k){
        const bool flip=k%2;
        FSimMatchConfig cfg;
        cfg.RandomSeed=7043u+9929u*k;
        cfg.DifficultyTier=2;
        cfg.RealDurationMinutes=minutes;
        cfg.Tactics[flip].Style=vary?EPlayStyle(k%4):EPlayStyle::Possession;
        cfg.Tactics[!flip].Style=vary?EPlayStyle((k/4)%4):EPlayStyle::LongBall;
        FSimMatchWorld w;
        start(w,cfg,teams.at({flip?532:433,clubs[k%6]}),teams.at({flip?433:532,clubs[(k%6)^1]}));
        WatchRestart watch[2];
        // The minimum half duration shrinks in a two-minute audit. Play
        // after the board can still run to a natural stoppage at normal
        // ball speed. Bound the observer, never advance the whistle here.
        const int bound=std::max(50000,minutes*7000+10000);
        int n=0, extra[2]={-1,-1};
        while(w.Phase!=EMatchPhase::FullTime && n<bound){
            ++n;
            w.Step(SimFixedDt,{});
            if(w.Half==1||w.Half==2)
                extra[w.Half-1]=std::max(extra[w.Half-1],added(w));
            for(int t=0;t<2;++t)watch[t].tick(w,t,trace);
        }
        if(n>=minutes*7000+10000 || w.Phase!=EMatchPhase::FullTime)
            std::fprintf(stderr,"keeper run seed=%u minutes=%d ticks=%d firstAddedSec=%d secondAddedSec=%d finished=%d\n",
                cfg.RandomSeed,minutes,n,extra[0],extra[1],int(w.Phase==EMatchPhase::FullTime));
        assert(w.Phase==EMatchPhase::FullTime && w.MatchMinutes==90);
        if(w.Phase!=EMatchPhase::FullTime || w.MatchMinutes!=90)return 4;
        for(int t=0;t<2;++t){
            const auto& a=watch[t];
            const auto& s=w.TeamStats[t];
            assert(a.held && a.saves>=a.released+a.failed && a.dangerous+a.arrived<=a.released+a.failed);
            std::printf("%u,%d,%d,%d,%d,%d,%d,%d,%.2f,%d,%d,%d,%d,%d,%d,%d,%d,%d\n",cfg.RandomSeed,minutes,t,
                int(cfg.Tactics[t].Style),s.Shots,t?w.AwayGoals:w.HomeGoals,s.PassesAttempted,s.PassesCompleted,
                a.farthest,a.saves,a.released,a.hoof,a.failed,a.arrived,a.dangerous,n,extra[0],extra[1]);
        }
    }
    if(trace && std::fclose(trace)!=0)return 3;
}
