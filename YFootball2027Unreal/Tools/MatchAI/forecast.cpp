// Observe first impressions without feeding any information back to the solver.
// One observation per category until either side settles the ball or play stops.
#include "Fixtures.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace {
struct Record {
    int seed=0;
    const char* type="";
    int opened=-1, last=-1, edge=-1, signal=-1, call=-1, holder=-1, lastAtCall=-1;
    void read(const FSimMatchWorld& w,int tick,bool relevant){
        auto& control=w.GetTacticalState().Control;
        if(opened>=0 && (w.Phase!=EMatchPhase::LivePlay || control.Stable)){
            int winner=w.Phase==EMatchPhase::LivePlay ? control.Holder/11 : -1;
            std::printf("%d,%s,%d,%d,%d,%d,%d,%d,%d,%d,%d\n",
                        seed,type,opened,holder,last,edge,signal,call,tick,winner,lastAtCall);
            opened=-1;
        }
        if(w.Phase!=EMatchPhase::LivePlay || control.Stable)return;
        if(opened<0 && relevant && w.Ball.LastTouchTeam>=0){
            opened=tick;
            last=w.Ball.LastTouchTeam;
            holder=w.Ball.OwnerIdx;
            edge=control.Advantage;
            signal=call=lastAtCall=-1;
        }
        if(opened>=0 && signal<0 && control.Advantage>=0){
            signal=tick;
            call=control.Advantage;
            lastAtCall=w.Ball.LastTouchTeam;
        }
    }
};
}
int main(int argc,char** argv){
    assert(argc>=2);
    const auto teams=load(argv[1]);
    const int clubs[]={100,101,173,109,108,102};
    const int boards[]={433,4123,4213,4231,4222,442,352,343,532};
    int games=argc>2?std::atoi(argv[2]):108;
    puts("seed,kind,opened,holder,last,edge,signal,call,closed,winner,lastAtCall");
    for(int i=0;i<games;++i){
        const int seed=821917+i*13649;
        FSimMatchConfig cfg;
        cfg.RandomSeed=seed;
        cfg.RealDurationMinutes=6;
        cfg.DifficultyTier=(i/3)%7;
        cfg.Tactics[0].Style=EPlayStyle(i%4);
        cfg.Tactics[1].Style=EPlayStyle((i/4+1)%4);
        FSimMatchWorld w;
        start(w,cfg,teams.at({boards[i%9],clubs[i%6]}),
                    teams.at({boards[(i/9+i+3)%9],clubs[(i%6+3)%6]}));
        const int weather=(i/9)%3;
        w.SetSurface(weather==1?.8f:0,weather==2?.7f:0);
        Record freeBall{seed,"free"},ground{seed,"ground"},duel{seed,"duel"},air{seed,"air"},
               rebound{seed,"rebound"},level{seed,"level"},challenger{seed,"challenger"};
        int tick=0;
        while(w.Phase!=EMatchPhase::FullTime && ++tick<50000){
            w.Step(SimFixedDt,{});
            const auto& a=w.GetTacticalState();
            const auto& r=a.Control;
            using Kind=EBallSituation;
            if(w.Phase==EMatchPhase::LivePlay){
                for(int team:{0,1}){
                    const auto& p=a.Team[team];
                    assert(p.Second<0 || (p.Second!=r.Claim[team].Player && p.Second!=p.Chaser &&
                                          p.Second!=w.Ball.OwnerIdx && p.Second!=p.Presser));
                }
                assert(!r.Stable || (r.Holder>=0 && a.Possession==r.Holder/11 && !r.Contested));
            }
            bool loose=w.Ball.OwnerIdx<0;
            freeBall.read(w,tick,loose);
            ground.read(w,tick,loose && r.Contested && (r.Kind==Kind::Loose || r.Kind==Kind::GroundPass));
            duel.read(w,tick,r.Contested && r.Kind==Kind::BodyDuel);
            // Record only the first such warning per unsettled possession,
            // never each successive frame of the same tackle.
            challenger.read(w,tick,r.Contested && r.Kind==Kind::BodyDuel && r.Holder>=0 &&
                            r.Advantage==1-r.Holder/11);
            air.read(w,tick,r.Kind==Kind::Aerial && r.Contested);
            rebound.read(w,tick,r.Kind==Kind::Rebound);
            level.read(w,tick,loose && r.Contested && r.Advantage<0 &&
                       r.Claim[0].Player>=0 && r.Claim[1].Player>=0 &&
                       !r.Claim[0].ClosingOnly && !r.Claim[1].ClosingOnly);
        }
        assert(w.Phase==EMatchPhase::FullTime && w.MatchMinutes==90);
    }
}
