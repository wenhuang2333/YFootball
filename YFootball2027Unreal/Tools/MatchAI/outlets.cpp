// Assess a pass in the game that actually unfolds after its release.
// Last touch, a first interception, and the next stable side are separate.
#include "Fixtures.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {
struct ExitWatch {
    int tick=-1;
    bool touched=false, trusted=false;
    int attempts=0, quickCuts=0, strong=0, strongCuts=0, played=0;
    int deep=0, cleared=0, shortExit=0, retained=0, danger=0, dead=0;
    bool back=false, shortBall=false;
    void read(const FSimMatchWorld& w,int team,int now) {
        if(tick<0)return;
        auto& r=w.GetTacticalState().Control;
        if(w.Phase!=EMatchPhase::LivePlay || now-tick>120){
            if(back && w.Phase!=EMatchPhase::LivePlay)++dead;
            tick=-1;
            return;
        }
        if(r.Holder>=0 && !touched){
            touched=true;
            if(shortBall && r.Holder/11!=team && now-tick<=27){
                ++quickCuts;
                strongCuts+=trusted;
            }
        }
        if(!r.Stable)return;
        assert(r.Holder>=0);
        if(back){
            if(r.Holder/11==team)++retained;
            else {
                const auto b=w.Ball.Pos;
                const float d=std::hypot(PitchHalfX+b.X*(team?-w.HomeAttackDir:w.HomeAttackDir),b.Y);
                danger+=d<23.f;
            }
        }
        tick=-1;
    }
    void startPass(int now,const FBallChoice& c,bool deepField,bool clear){
        ++played;
        tick=now;
        touched=false;
        back=deepField;
        shortBall=!clear && c.Receiver>=0 && !c.Lofted();
        trusted=shortBall && c.Safety>=.70f;
        attempts+=shortBall;
        strong+=trusted;
        if(back){
            ++deep;
            cleared+=clear;
            shortExit+=shortBall;
        }
    }
};
}

int main(int argc,char** argv) {
    if(argc<2)return 2;
    const auto clubs=load(argv[1]);
    const int ids[]={100,101,173,109,108,102};
    const int boards[]={433,4123,4213,4231,4222,442,352,343,532};
    const int pairs=argc>2?std::atoi(argv[2]):48;
    puts("seed,flip,team,style,passes,completed,shots,goals,livePass,ground,earlyCut,highSafety,highSafetyCut,deep,cleared,groundExit,retained,danger,dead");
    for(int k=0;k<pairs;++k) for(int flip=0;flip<2;++flip){
        FSimMatchConfig cfg;
        cfg.RealDurationMinutes=6;
        cfg.RandomSeed=5177191u+31727u*k;
        cfg.DifficultyTier=2;
        cfg.Tactics[flip].Style=EPlayStyle(k%4);
        cfg.Tactics[1-flip].Style=EPlayStyle((k/4+1)%4);
        const int team[2]={ids[k%6],ids[(k+3)%6]};
        const int shape[2]={boards[k%9],boards[(k+5)%9]};
        FSimMatchWorld w;
        start(w,cfg,clubs.at({shape[flip],team[flip]}),clubs.at({shape[1-flip],team[1-flip]}));
        w.SetSurface(k%3==1?.8f:0,k%3==2?.7f:0);
        int steps=0;
        ExitWatch watch[2];
        while(w.Phase!=EMatchPhase::FullTime && ++steps<cfg.RealDurationMinutes*7000+10000){
            const int i=w.Ball.OwnerIdx;
            const auto& p=w.Players[i<0?0:i];
            bool eligible=w.Phase==EMatchPhase::LivePlay && i>=0 && !p.Profile.bIsGK &&
                          p.WindTicks>0 && p.StrikeType!=3 && p.StrikeRestart==ESetPieceType::None;
            unsigned before=p.StrikeSerial;
            const auto choice=w.GetTacticalState().Choices[p.Index];
            const bool clear=p.Clearance;
            bool deep=w.Ball.Pos.X*(p.Team?-w.HomeAttackDir:w.HomeAttackDir)<-30.f;
            w.Step(SimFixedDt,{});
            if(eligible && p.StrikeSerial!=before)
                watch[p.Team].startPass(steps,choice,deep,clear);
            for(int side:{0,1})watch[side].read(w,side,steps);
        }
        assert(w.Phase==EMatchPhase::FullTime && w.MatchMinutes==90);
        for(int t:{0,1}){
            const auto& m=watch[t];
            const auto& s=w.TeamStats[t];
            assert(m.strongCuts<=m.quickCuts && m.retained+m.danger+m.dead<=m.deep);
            printf("%u,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d\n",
                   cfg.RandomSeed,flip,t,int(cfg.Tactics[t].Style),s.PassesAttempted,s.PassesCompleted,
                   s.Shots,t?w.AwayGoals:w.HomeGoals,m.played,m.attempts,m.quickCuts,m.strong,
                   m.strongCuts,m.deep,m.cleared,m.shortExit,m.retained,m.danger,m.dead);
        }
        std::fflush(stdout);
    }
}
