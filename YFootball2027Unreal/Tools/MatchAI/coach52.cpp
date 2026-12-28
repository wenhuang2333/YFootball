// External match observer. Compare complete possession sequences, not frame counts.
#include "ForecastFixture.h"
#include <algorithm>
#include <cstdio>
#include <memory>
#include <cmath>

struct Totals {
    int attacks=0, box=0, blank=0, dry=0, dryRuns=0, pressed=0, highLoss=0;
    int wide[2]{}, trapped[2]{}, below=0;
    float fatigue=0;
};
struct Sequence {
    int team=-1, flank=-1, press=-1;
    bool advanced=false, box=false, escaped=false;
    void finish(Totals *stats,bool turnover) {
        if(team<0) return;
        auto &s=stats[team];
        if(advanced){
            ++s.attacks;
            if(box){ ++s.box; s.dry=0; }
            else { ++s.blank; if(++s.dry==3) ++s.dryRuns; }
        }
        if(flank>=0) ++s.wide[flank];
        if(press>=0){
            ++s.pressed;
            if(turnover && !escaped) {++s.highLoss; ++s.trapped[press];}
        }
        *this={};
    }
    void sample(const FSimMatchWorld &w,Totals *s){
        if(w.Phase!=EMatchPhase::LivePlay){finish(s,false);return;}
        auto &r=w.GetTacticalState().Control;
        if(!r.Stable || r.Holder<0) return;
        const auto &p=w.Players[r.Holder];
        if(p.Team!=team){finish(s,true);team=p.Team;}
        const float dir=team?-w.HomeAttackDir:w.HomeAttackDir;
        const float x=w.Ball.Pos.X*dir,y=w.Ball.Pos.Y*dir;
        advanced |= x>18;
        box |= x>36 && std::abs(y)<20.16f;
        if(x>26 && std::abs(y)>15 && flank<0) flank=y>0;
        if(press>=0 && x>-20) escaped=true;
        if(x<-30 && !p.Profile.bIsGK && press<0)
            for(const auto &o:w.Players)
                if(o.Team!=team && !o.bSentOff && (o.Pos-w.Ball.Pos).Len2D()<3) {press=y>0;break;}
    }
};
// Start both arms on the first post-decision tick. Keep the other coach,
// score management and the RNG state. Only withdraw this team's directive.
static void compare(FILE* file,const FSimMatchWorld& start,const FCoachEvent& e,int key,int tick,int formation){
    auto w=std::make_unique<FSimMatchWorld>(start);
    const int t=e.Team;
    for(int active : {0,1}){
        *w=start;
        if(!active){
            auto& c=w->Coaches[t];
            c.Move=ECoachMove::Base;
            c.Cooldown=100000;
        }
        Totals stats[2]{};
        Sequence seq;
        int n=0;
        while(w->Phase!=EMatchPhase::FullTime && w->MatchMinutes<e.Minute+19 && ++n<100000){
            w->Step(SimFixedDt,{});
            seq.sample(*w,stats);
        }
        assert(n<100000);
        const auto& a=stats[t];
        const auto& b=stats[1-t];
        std::fprintf(file,"%d,%d,%d,%d,%d,%d,%.2f,%.2f,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%.3f,%.3f\n",
            key,tick,t,int(e.Move),e.Side,active,e.Minute,w->MatchMinutes,a.pressed,a.highLoss,
            a.trapped[e.Side>0],b.wide[e.Side<0],a.attacks,a.box,w->TeamStats[t].Shots-start.TeamStats[t].Shots,
            w->TeamStats[1-t].Shots-start.TeamStats[1-t].Shots,int(w->Config.Tactics[t].Style),formation,
            w->TeamStats[t].XG-start.TeamStats[t].XG, w->TeamStats[1-t].XG-start.TeamStats[1-t].XG);
    }
}

int main(int argc,char **argv){
    assert(argc>=3);
    const auto teams=load(argv[1]);
    const bool hold=std::string(argv[2])=="hold";
    const int count=argc>3?std::atoi(argv[3]):hold?24:108;
    const bool bench = argc>4 && std::string(argv[4])=="bench";
    FILE* arms=argc>5 ? std::fopen(argv[5],"w") : nullptr;
    if(argc>5) assert(arms);
    if(arms) std::fprintf(arms,"key,tick,team,move,side,active,start,end,pressed,loss,sameLoss,wing,attacks,box,shots,against,style,formation,xg,xga\n");
    std::fprintf(stderr,"key,team,minute,move,sideOrSlot,result,beforeOrOut,samplesOrIn,failures,trials\n");
    puts("key,team,style,goals,shots,attacks,box,blank,dryRuns,wideL,wideR,pressed,highLoss,trappedL,trappedR,avgStamina,below45,subs");
    for(int g=0;g<count;++g){
        FSimMatchWorld w;
        int formations[2];
        int key=forecastFixture(w,teams,g,hold,formations);
        if (bench) {
            w.Config.bEnableAwaySubs=true;
            const int clubs[]={100,101,173,109,108,102};
            for(int t=0;t<2;++t){
                const int index=hold?g/2:g;
                const int club=clubs[(index+3*(t^(hold && (g%2))))%6];
                for(const auto& [id,xi]:teams) if(id.second==club)
                    for(const auto& p:xi.players) if(p.Pos!="GK")
                        for(int j=1;j<11;++j)
                            if(p.Pos==w.Players[t*11+j].Profile.Pos)
                                w.Reserves[t].push_back({j,p.Id,p.Pos,p});
            }
        }
        Totals stats[2]{};
        Sequence seq;
        int ticks=0;
        while(w.Phase!=EMatchPhase::FullTime && ++ticks<100000){
            const auto previous=w.CoachHistory.size();
            w.Step(SimFixedDt,{});
            if(arms) for(size_t i=previous;i<w.CoachHistory.size();++i)
                if(w.CoachHistory[i].Result==FCoachEvent::Start)
                    compare(arms,w,w.CoachHistory[i],key,ticks,formations[w.CoachHistory[i].Team]);
            seq.sample(w,stats);
        }
        assert(w.Phase==EMatchPhase::FullTime);
        assert(w.HomeSubsUsed<=5 && w.TeamSubsUsed[1]<=5);
        assert(int(w.CompletedSubEvents.size())==w.HomeSubsUsed+w.TeamSubsUsed[1]);
        for (const auto& e:w.CompletedSubEvents){
            assert(e.SlotIdx>0 && e.Minute>=45 && e.OutPlayerId!=e.InPlayerId);
            std::fprintf(stderr,"%d,%d,%d,4,%d,5,%d,%d,0,0\n",key,e.Team,e.Minute,e.SlotIdx,e.OutPlayerId,e.InPlayerId);
        }
        for (const auto& e:w.CoachHistory)
            std::fprintf(stderr,"%d,%d,%.2f,%d,%d,%d,%d,%d,%d,%d\n",key,e.Team,e.Minute,int(e.Move),e.Side,
                         int(e.Result),e.Before,e.Samples,e.Failures,e.Trials);
        for(int t=0;t<2;++t){
            auto &s=stats[t];
            for(int j=1;j<=10;++j){
                float v=w.Players[t*11+j].Stamina;
                s.fatigue+=v; s.below+=v<45;
            }
            printf("%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%.2f,%d,%d\n",
                key,t,int(w.Config.Tactics[t].Style),t?w.AwayGoals:w.HomeGoals,w.TeamStats[t].Shots,
                s.attacks,s.box,s.blank,s.dryRuns,s.wide[0],s.wide[1],s.pressed,s.highLoss,s.trapped[0],s.trapped[1],
                s.fatigue/10,s.below,t?w.TeamSubsUsed[1]:w.HomeSubsUsed);
        }
        fflush(stdout);
    }
    if(arms) std::fclose(arms);
}
