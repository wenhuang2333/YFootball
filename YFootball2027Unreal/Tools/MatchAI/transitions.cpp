// These checks observe the two tactical plans *after* each fixed step.
// No trajectory, input, AI choice, random draw or clock in the world is modified.
#include "Fixtures.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>

using Clock = std::chrono::steady_clock;
using Phase = ETeamPhase;

struct Times {
    std::vector<double> us;
    void report(const char* label) {
        assert(!us.empty());
        std::sort(us.begin(), us.end());
        auto centile=[&](double p) { return us[size_t(std::ceil(p*us.size()))-1]; };
        std::fprintf(stderr,"%s samples=%zu median=%.3f p95=%.3f p99=%.3f max=%.3f us\n",
                     label,us.size(),centile(.5),centile(.95),centile(.99),us.back());
    }
};

int main(int argc, char** argv) {
    if(argc<2) return 2;
    const auto clubs=load(argv[1]);
    const int ids[]={100,101,173,109,108,102};
    const int boards[]={433,4123,4213,4231,4222,442,352,343,532};
    Times live,contest,change;
    const int pairs=argc>2?std::atoi(argv[2]):100;
    const int minutes=argc>3?std::atoi(argv[3]):8;
    if(pairs<1 || (minutes!=8 && minutes!=10)) return 2;
    const unsigned firstSeed=minutes==10?15723817u:2713409u;
    const auto started=Clock::now();
    unsigned long steps=0;
    puts("seed,flip,home,away,homeGoals,awayGoals,live,contested,bothCover,touchChanges,turnovers,changesInContest,restarts,press,recover,other,subTick,homeShots,awayShots,homePass,awayPass,homeXG,awayXG,homeChanges,awayChanges,homeLast,awayLast");
    for(int k=0;k<pairs;++k) for(int flip=0;flip<2;++flip){
        FSimMatchConfig cfg;
        cfg.RealDurationMinutes=minutes;
        cfg.RandomSeed=firstSeed+16699u*k;
        cfg.DifficultyTier=k%7;
        cfg.Tactics[flip].Style=EPlayStyle(k%4);
        cfg.Tactics[1-flip].Style=EPlayStyle((k+2)%4);
        const int team[2]={ids[k%6],ids[(k+3)%6]};
        const int shape[2]={boards[k%9],boards[(k+4)%9]};
        FSimMatchWorld w;
        start(w,cfg,clubs.at({shape[flip],team[flip]}),clubs.at({shape[1-flip],team[1-flip]}));
        w.SetSurface(k%3==1?.8f:0,k%3==2?.7f:0);
        int ticks=0, inPlay=0, alerts=0, both=0, restarts=0, touches=0, disputed=0;
        int press=0,recover=0,other=0,subTick=0;
        int taken[2]={},lastBy[2]={};
        while(w.Phase!=EMatchPhase::FullTime && ++ticks<minutes*7000+10000){
            bool active=w.Phase==EMatchPhase::LivePlay;
            const auto& state=w.GetTacticalState();
            const int prior=state.Possession, toucher=w.Ball.LastTouchTeam;
            const auto previous=state.Turnovers;
            const float allocated[2]={w.TeamStats[0].PossessionSec,w.TeamStats[1].PossessionSec};
            auto t0=Clock::now();
            w.Step(SimFixedDt,{});
            double elapsed=std::chrono::duration<double,std::micro>(Clock::now()-t0).count();
            const auto& r=state.Control;
            bool changed=state.Turnovers!=previous;
            if(w.Phase!=EMatchPhase::LivePlay){
                assert(!changed);
                continue;
            }
            ++inPlay;
            live.us.push_back(elapsed);
            assert(r.Holder==w.Ball.OwnerIdx);
            if(!active){
                assert(!changed);
                ++restarts;
            }
            else if(toucher>=0 && w.Ball.LastTouchTeam>=0 && toucher!=w.Ball.LastTouchTeam){
                ++touches;
                ++lastBy[w.Ball.LastTouchTeam];
                disputed+=r.Contested;
            }
            if(r.Contested){
                ++alerts;
                contest.us.push_back(elapsed);
                assert(!r.Stable);
                bool backed=true;
                for(int t:{0,1}){
                    const auto& plan=state.Team[t];
                    assert(plan.Phase==Phase::Contest);
                    if(r.Holder<0)assert(plan.Chaser==r.Claim[t].Player);
                    if(plan.Second<0)backed=false;
                    else assert(plan.Second/11==t && plan.Second!=r.Claim[t].Player &&
                                plan.Second!=plan.Chaser && plan.Second!=plan.Presser &&
                                plan.Second!=r.Holder && !w.Players[plan.Second].bSentOff);
                }
                both+=backed;
            }
            if(r.Stable)assert(r.Holder>=0 && r.Holder/11==state.Possession);
            if(active && prior>=0)assert(changed==(prior!=state.Possession));
            if(!changed)continue;
            change.us.push_back(elapsed);
            ++taken[state.Possession];
            assert(active && prior>=0 && state.Possession==1-prior && state.Turnovers==previous+1);
            assert(state.Transition>=3.6f-SimFixedDt-.001f && state.Transition<=3.6f);
            // The first read establishes control before movement. A subsequent
            // contact can already be under pressure on the read after movement.
            if(!r.Stable){
                assert(w.TeamStats[state.Possession].PossessionSec>allocated[state.Possession]);
                ++subTick;
            }
            const auto defence=state.Team[prior].Phase;
            if(defence==Phase::CounterPress)++press;
            else if(defence==Phase::Recover)++recover;
            else {
                assert(defence==Phase::Contest);
                ++other;
            }
        }
        assert(w.Phase==EMatchPhase::FullTime && w.MatchMinutes==90 && restarts>=2);
        steps+=ticks;
        const auto& h=w.TeamStats[0];
        const auto& a=w.TeamStats[1];
        const auto changes=w.GetTacticalState().Turnovers;
        assert(int(changes)==press+recover+other);
        std::printf("%u,%d,%d,%d,%d,%d,%d,%d,%d,%d,%u,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%.4f,%.4f,%d,%d,%d,%d\n",
                    cfg.RandomSeed,flip,team[flip],team[1-flip],w.HomeGoals,w.AwayGoals,
                    inPlay,alerts,both,touches,changes,disputed,restarts,press,recover,other,subTick,h.Shots,a.Shots,h.PassesAttempted,a.PassesAttempted,
                    h.XG,a.XG,taken[0],taken[1],lastBy[0],lastBy[1]);
        std::fflush(stdout);
    }
    const double seconds=std::chrono::duration<double>(Clock::now()-started).count();
    std::fprintf(stderr,"matches=%d steps=%lu seconds=%.3f single_thread_steps_per_second=%.1f\n",
                 pairs*2,steps,seconds,steps/seconds);
    live.report("live");
    contest.report("contested");
    change.report("turnover");
}
