// Observe live sequences. No replay steering and no reference to future RNG.
#include "Fixtures.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <deque>

namespace {
struct Instruction {
    int previous=-1, current=-1, changed=-1;
    Vec3 previousSpot, currentSpot;
    bool revisit(const FAssignment& task,int tick) {
        const int goal=int(task.Job)*24+task.Opponent+1;
        if (goal==current) {
            currentSpot=task.Target;
            return false;
        }
        const bool flicker=previous==goal && tick-changed<=30 &&
            (currentSpot-previousSpot).Len2D()>2.f && (currentSpot-task.Target).Len2D()>2.f;
        previous=current;
        previousSpot=currentSpot;
        current=goal;
        currentSpot=task.Target;
        changed=tick;
        return flicker;
    }
};
struct Flight {
    int from=-1, to=-1, start=0;
    float x=0;
    bool scanned=false, exit=false, ready=false;
};
struct ReturnPass { int from,to,when; float start, x; };
struct Game {
    int live=0, active=0, reversals=0, largeTurns=0, races=0, noChase=0, confirmed=0;
    int eligible=0, prepared=0, options=0, finalScan=0, lost=0, next=-1, since=0;
    int completed[2]={}, previousOwner=-1, previousTeam=-1;
    int cycles=0, firstCycle=-1, longest=0;
    int firstFlip=-1, flipPlayer=-1;
    ETeamPhase prior[2]{};
    std::array<Instruction,22> jobs{};
    Flight flight;
    std::vector<int> decisionLag;
    std::deque<ReturnPass> chain;

    void observe(const FSimMatchWorld& w,int tick) {
        const auto& ai=w.GetTacticalState();
        const auto& c=ai.Control;
        const int who=w.Ball.OwnerIdx;
        if(w.Phase!=EMatchPhase::LivePlay) {
            chain.clear();
            jobs={};
            flight={};
            if(next>=0)++lost;
            next=previousOwner=previousTeam=-1;
            for(int t:{0,1})completed[t]=w.TeamStats[t].PassesCompleted;
            return;
        }
        ++live;
        const int team=w.Ball.LastTouchTeam;
        if(team!=previousTeam)chain.clear();
        previousTeam=team;
        if(who!=previousOwner || c.Contested || !c.Stable || ai.Team[0].Phase!=prior[0] ||
           ai.Team[1].Phase!=prior[1])jobs={};
        for(int t:{0,1})prior[t]=ai.Team[t].Phase;
        previousOwner=who;
        for(const auto& p:w.Players){
            if(p.bSentOff)continue;
            ++active;
            auto& task=jobs[p.Index];
            if(!c.Stable || p.Index==who || p.BraceTime>0 || p.StunTimer>0 ||
               p.AirLeapTimer>0 || p.SkillTimer>0 || p.WindTicks>0) {
                task={};
                continue;
            }
            if(task.revisit(ai.Orders[p.Index],tick)){
                ++reversals;
                largeTurns+=Vec3::Dot2D(task.previousSpot-p.Pos,task.currentSpot-p.Pos)<0.f;
                if(firstFlip<0){ firstFlip=tick;flipPlayer=p.Index; }
            }
        }

        // Contact and stable control are distinct. Count the time to the
        // actual first decision, including the physical settling interval.
        if(next>=0 && next!=who){ ++lost;next=-1; }
        for(int t:{0,1}){
            const auto& plan=ai.Team[t];
            if(who<0 && c.Claim[t].Player>=0 && !c.Claim[t].ClosingOnly) {
                ++races;
                noChase+=plan.Chaser!=c.Claim[t].Player;
            }
            if(w.TeamStats[t].PassesCompleted==completed[t])continue;
            completed[t]=w.TeamStats[t].PassesCompleted;
            const int a=plan.LastPasser,b=plan.LastReceiver;
            if(a<0 || b<0){chain.clear();continue;}
            ++confirmed;
            if(!chain.empty() && (chain.back().from!=b || chain.back().to!=a))chain.clear();
            const int dir=t?-w.HomeAttackDir:w.HomeAttackDir;
            chain.push_back({a,b,tick,flight.from==a?flight.x:w.Players[a].Pos.X*dir,w.Players[b].Pos.X*dir});
            while(!chain.empty() && tick-chain.front().when>600)chain.pop_front();
            longest=std::max(longest,int(chain.size()));
            if(chain.size()>=6 && chain.back().x-chain[chain.size()-6].start<5.f) {
                ++cycles;
                if(firstCycle<0)firstCycle=tick;
            }
            if(who!=b || flight.to!=b || flight.from!=a || tick-flight.start<21 || w.Players[b].Profile.bIsGK)continue;
            ++eligible;
            prepared+=flight.scanned;
            options+=flight.exit;
            finalScan+=flight.ready;
            next=b;
            since=tick;
        }
        if(next>=0 && ai.Choices[next].Action!=EChoice::Wait) {
            decisionLag.push_back(tick-since);
            next=-1;
        }
        if(who>=0 || team<0){
            flight={};
            return;
        }
        const auto& plan=ai.Team[team];
        if(plan.Passer<0 || plan.Passer!=w.Ball.LastTouchPlayerIdx || plan.Receiver<0 ||
           c.Kind==EBallSituation::Rebound || c.Kind==EBallSituation::Shot) {
            flight={};
            return;
        }
        if(plan.Passer!=flight.from || plan.Receiver!=flight.to)
            flight={plan.Passer,plan.Receiver,tick,w.Ball.Pos.X*(team?-w.HomeAttackDir:w.HomeAttackDir)};
        flight.ready=plan.Scanning==plan.Receiver;
        flight.scanned|=flight.ready;
        flight.exit|=flight.ready && plan.Outlet>=0;
    }
};
}
int main(int argc, char** argv) {
    if(argc<2)return 2;
    const auto clubs=load(argv[1]);
    const int ids[]={100,101,173,109,108,102};
    const int boards[]={433,4123,4213,4231,4222,442,352,343,532};
    const int pairs=argc>2?std::atoi(argv[2]):10;
    puts("seed,minutes,flip,live,active,reversals,firstFlip,player,races,noChase,completed,longest,cycles,firstCycle,eligible,prepared,outlets,finalScan,lost,delays,shots,goals,offsides,largeTurns");
    for(int k=0;k<pairs;++k)for(int minutes:{6,8,10,12,15})for(int flip=0;flip<2;++flip) {
        FSimMatchConfig cfg;
        cfg.RealDurationMinutes=minutes;
        cfg.RandomSeed=10177153u+19739u*k;
        cfg.DifficultyTier=(2+k)%7;
        cfg.Tactics[flip].Style=EPlayStyle(k%4);
        cfg.Tactics[1-flip].Style=EPlayStyle((k+1)%4);
        const int team[2]={ids[k%6],ids[(k+3)%6]};
        const int shape[2]={boards[k%9],boards[(k+4)%9]};
        FSimMatchWorld w;
        start(w,cfg,clubs.at({shape[flip],team[flip]}),clubs.at({shape[1-flip],team[1-flip]}));
        w.SetSurface(k%3==1?.8f:0,k%3==2?.7f:0);
        Game g;
        int tick=0;
        while(w.Phase!=EMatchPhase::FullTime && ++tick<minutes*7000+10000) {
            w.Step(SimFixedDt,{});
            g.observe(w,tick);
        }
        assert(w.Phase==EMatchPhase::FullTime && w.MatchMinutes==90);
        assert(g.noChase==0 && g.eligible==g.lost+int(g.decisionLag.size()));
        const auto& h=w.TeamStats[0];
        const auto& a=w.TeamStats[1];
        std::printf("%u,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,",
                    cfg.RandomSeed,minutes,flip,g.live,g.active,g.reversals,g.firstFlip,g.flipPlayer,
                    g.races,g.noChase,g.confirmed,g.longest,g.cycles,g.firstCycle,g.eligible,
                    g.prepared,g.options,g.finalScan,g.lost);
        bool first=true;
        for(int lag:g.decisionLag){ std::printf("%s%d",first?"":" ",lag);first=false; }
        std::printf(",%d,%d,%d,%d\n",h.Shots+a.Shots,w.HomeGoals+w.AwayGoals,h.Offsides+a.Offsides,g.largeTurns);
        std::fflush(stdout);
    }
}
