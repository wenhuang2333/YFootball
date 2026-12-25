// Compile the identical observer against the archived and live cores. No scripted input.
#include "Fixtures.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
struct Watch {
    int ticks=0,free=0,stationary=0,held=0,receives=0,high=0,spells=0,chain=0,longest=0,three=0;
    int lob=0,cross=0,back=0,side=0,release=0,carry=0,skill=0,longShot=0,wide=0,crowd=0;
    int last=-1,done=0,settled=0,ownerTicks=0,restarts=0,maxIdle=0,idle=0;
    int aerial=0,duel=0,loose=0,rebound=0,contested=0,even=0,support=0,alert=0,lostChase=0;
    int passing=0,predicted=0,turnovers=0,earlyReads=0,preScan=0,advances=0;
    double stable=0,unsettled=0,retained=0;
    float shotDist=0,width=0;
    unsigned serial[22]={};
    int regains=0,lastSide=-1,regainHigh=0,through=0,switches=0,cutbacks=0;
    int immediateReturns=0,prevPlayer=-1,prevPrev=-1,thirdMan=0,passCount=0;
    float regainX=0,passDistance=0;
    Vec3 from;
    bool tracking=false;
    void goalward(const FSimMatchWorld& w,int team){
        const auto& p=w.Players[w.Ball.OwnerIdx];
        float dir=team?-w.HomeAttackDir:w.HomeAttackDir;
        held++;
        high+=p.Pos.X*dir>17.5f;
        wide+=std::abs(p.Pos.Y)>16;
        int cluster=0;
        float l=100,r=-100;
        for(const auto& m:w.Players) if(m.Team==team && !m.bSentOff && !m.Profile.bIsGK) {
            if((m.Pos-p.Pos).Len2D()<4)++cluster;
            l=std::min(l,m.Pos.Y);r=std::max(r,m.Pos.Y);
        }
        width+=r-l;
        crowd+=cluster>=3;
    }
    void tick(const FSimMatchWorld& w,int team){
        int now=w.TeamStats[team].PassesCompleted;
        if(now>done){chain+=now-done;longest=std::max(chain,longest);three+=chain==3;done=now;}
        if(w.Phase!=EMatchPhase::LivePlay){
            ownerTicks=idle=chain=0;last=lastSide=prevPlayer=prevPrev=-1;tracking=false;return;
        }
        ++ticks;
        const auto& b=w.Ball;
        if(b.LastTouchTeam!=team)chain=0;
#ifndef YF_BASELINE
        const auto& state=w.GetTacticalState();
        const auto& read=state.Control;
        const auto& plan=state.Team[team];
        const auto& claim=read.Claim[team];
        if(read.Holder!=b.OwnerIdx || !(read.HomeShare>=0 && read.HomeShare<=1 && read.Point.Len()<250))
            fprintf(stderr,"seed %d minute %.4f team %d ticks %d owner %d / %d (AI %d) share %.3f point %g / %g / %g kind %d touch %d, restart %d, ball %g %g %g\n",
                int(w.Config.RandomSeed),w.MatchMinutes,team,ticks,read.Holder,b.OwnerIdx,state.Owner,read.HomeShare,
                read.Point.X,read.Point.Y,read.Point.Z,int(read.Kind),b.LastTouchPlayerIdx,int(w.SetPieceType),
                b.Pos.X,b.Pos.Y,b.Pos.Z);
        assert(read.Holder==b.OwnerIdx && read.HomeShare>=0 && read.HomeShare<=1 && read.Point.Len()<250);
        assert(!read.Stable || (b.OwnerIdx>=0 && read.Advantage==w.Players[b.OwnerIdx].Team && !read.Contested));
        assert(!read.Contested || !read.Stable);
        if (claim.Player>=0) {
            assert(claim.Player/11==team && !w.Players[claim.Player].bSentOff);
            assert(claim.ContactSec>=0 && claim.ControlSec>=0 && claim.Point.Len()<250);
        }
        if(plan.Second>=0){
            assert(plan.Second/11==team && !w.Players[plan.Second].bSentOff);
            assert(plan.Second!=claim.Player);
            assert(plan.Second!=plan.Chaser && plan.Second!=b.OwnerIdx && plan.Second!=plan.Presser);
        }
        if(b.OwnerIdx<0){
            assert(plan.Chaser==claim.Player);
            lostChase+=plan.Chaser<0;
            predicted+=read.Advantage==team;
            if(plan.Scanning>=0){
                ++preScan;
                earlyReads+=plan.Outlet>=0;
            }
        }
        aerial+=read.Kind==EBallSituation::Aerial;
        duel+=read.Kind==EBallSituation::BodyDuel;
        loose+=read.Kind==EBallSituation::Loose;
        rebound+=read.Kind==EBallSituation::Rebound;
        contested+=read.Contested;
        even+=read.Advantage<0;
        passing+=read.Kind==EBallSituation::GroundPass;
        if(read.Contested || read.Kind==EBallSituation::Aerial || read.Kind==EBallSituation::Rebound || read.Kind==EBallSituation::Loose){
            ++alert;
            support+=plan.Second>=0;
        }
        if(read.Stable && w.Players[read.Holder].Team==team)stable+=SimFixedDt;
        if(plan.Phase==ETeamPhase::CounterPress)++advances;
#endif
        if(b.OwnerIdx<0){
            free++;
            if(b.Vel.Len()<.5f){stationary++;maxIdle=std::max(maxIdle,++idle);} else idle=0;
        }else idle=0;
        if(b.OwnerIdx>=0){
            const auto& player=w.Players[b.OwnerIdx];
            if(tracking){
                passDistance+=(b.Pos-from).Len2D();passCount++;tracking=false;
            }
            if(player.Team==team && lastSide==1-team){
                const float x=b.Pos.X*(team?-w.HomeAttackDir:w.HomeAttackDir);
                regainX+=x;regainHigh+=x>17.5f;regains++;
            }
            if(player.Team!=team){prevPlayer=prevPrev=-1;}
            else if(prevPlayer!=b.OwnerIdx){
                if(prevPrev>=0){
                    immediateReturns+=prevPrev==b.OwnerIdx;
                    thirdMan+=prevPrev!=b.OwnerIdx;
                }
                prevPrev=prevPlayer;prevPlayer=b.OwnerIdx;
            }
            lastSide=player.Team;
        }
        if(b.OwnerIdx>=0 && w.Players[b.OwnerIdx].Team==team){
            if(last!=b.OwnerIdx){receives++;ownerTicks=0;}
            carry+=++ownerTicks==61;
            goalward(w,team);
        }
        last=b.OwnerIdx;
        for(int i=team*11;i<team*11+11;++i){
            const auto& p=w.Players[i];
            if(p.StrikeSerial==serial[i])continue;
            serial[i]=p.StrikeSerial;
            tracking=false;
            if(p.StrikeType==3){
                const float range=(p.ContactBall-Vec3((team?-1:1)*w.HomeAttackDir*PitchHalfX,0,0)).Len2D();
                shotDist+=range;longShot+=range>24;spells++;
            }else{
                if(p.LastStrikeContext.SettledRestart){restarts++;continue;}
                tracking=true;from=p.ContactBall;
#ifndef YF_BASELINE
                const auto& c=w.GetTacticalState().Choices[i];
                through+=c.Action==EChoice::Through;
                switches+=c.Action==EChoice::Switch;
                cutbacks+=c.Action==EChoice::Cutback;
#endif
                lob+=p.StrikeType==2;cross+=p.WideCross;
                const float progress=p.ExitVelocity.Norm2D().X*(team?-w.HomeAttackDir:w.HomeAttackDir);
                back+=progress<-.2f;side+=std::abs(progress)<=.2f;release++;
            }
        }
    }
    void print(const FSimMatchWorld& w,int team){
        const auto& s=w.TeamStats[team];
        for(const auto& p:w.Players)if(p.Team==team)skill+=p.SkillStarts;
#ifndef YF_BASELINE
        turnovers=w.GetTacticalState().Turnovers;
        unsettled=w.UnsettledSec;
        retained=s.PossessionSec;
        assert(std::fabs(s.PossessionSec-(team?w.AwayPossessionSec:w.HomePossessionSec))<.001f);
#endif
        printf(",%d,%d,%d,%d,%d,%.2f,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%.3f,%.3f,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%.2f,%d,%d,%d,%d,%d,%d,%.2f",
            s.PassesAttempted,s.PassesCompleted,s.Shots,s.ShotsOnTarget,team?w.AwayGoals:w.HomeGoals,s.XG,
            s.Tackles,s.Interceptions,s.Fouls,s.Offsides,release,lob,cross,back,side,receives,carry,skill,
            longest,three,held,high,wide,ticks,free,stationary,shotDist,width,spells,longShot,crowd,maxIdle,
            s.Corners,s.Clearances,s.RedCards,restarts,regains,regainHigh,regainX,through,switches,cutbacks,
            immediateReturns,thirdMan,passCount,passDistance);
        printf(",%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%.3f,%.3f,%.3f",
               aerial,duel,loose,rebound,contested,even,support,alert,lostChase,passing,predicted,turnovers,
               earlyReads,preScan,advances,stable,unsettled,retained);
    }
};
int main(int argc,char** argv){
    assert(argc>=3);
    auto squads=load(argv[1]);
    const std::string mode=argv[2];
    const int n=argc>3?std::atoi(argv[3]):12;
    const int duration=argc>4?std::atoi(argv[4]):6;
    const int boards[]={433,4123,4213,4231,4222,442,352,343,532};
    const int clubs[]={100,101,173,109,108,102};
    const int variants=mode=="styles"?4:mode=="matrix"?9:mode=="levels"?7:mode=="knobs"?8:1;
    puts("seed,mins,variant,board,club,team,passes,complete,shots,sot,goals,xg,tackles,intercepts,fouls,offsides,releases,lob,cross,back,side,receives,carry1s,skills,longest,chains3,held,high,wide,ticks,free,idle,shotDistance,widthSum,footShots,longShot,crowd,maxIdle,corners,clear,reds,restarts,regains,highRegains,regainX,through,switches,cutbacks,returns,third,passCount,passDistance,aerial,body,loose,spill,contested,even,support,alert,noChaser,passing,advantage,turnovers,scannedOptions,preScan,counterPress,stableSec,unsettledSec,retainedSec,clockTicks,deadOnClock");
    const auto began=std::chrono::steady_clock::now();
    long long ticks=0;
    for(int k=0;k<n;++k)for(int v=0;v<variants;++v){
        FSimMatchConfig cfg;
        cfg.RealDurationMinutes=duration; cfg.RandomSeed=2027u+3343u*k;
        cfg.DifficultyTier=mode=="levels"?v:2;
        int board[]={mode=="matrix"?boards[v]:433,mode=="matrix"?boards[(v+4)%9]:433};
        int club[]={clubs[k%6],clubs[(k%6)^1]};
#ifndef YF_BASELINE
        if(mode=="styles")cfg.Tactics[0].Style=EPlayStyle(v);
        if(mode=="matrix" || mode=="levels" || mode=="league"){
            cfg.Tactics[0].Style=EPlayStyle((k+v)%4);
            cfg.Tactics[1].Style=EPlayStyle((k/4+v+1)%4);
        }
        if(mode=="knobs"){
            auto& f=cfg.Tactics[0];
            float* params[]={&f.Mentality,&f.Pressing,&f.Tempo,&f.Width};
            *params[v/2]=v%2?95.f:10.f;
        }
#endif
        FSimMatchWorld w;
        start(w,cfg,squads.at({board[0],club[0]}),squads.at({board[1],club[1]}));
        if(mode=="matrix")w.SetSurface(k%3==1?.8f:0,k%3==2?.7f:0);
        Watch watch[2];
        int frame=0, deadOnClock=0, clockTicks=0;
        while(w.Phase!=EMatchPhase::FullTime && frame++<duration*7000+10000){
#ifndef YF_BASELINE
            const int period=w.Half-1;
            const int at=w.Periods[period].Ticks;
            const bool playing=w.Phase==EMatchPhase::LivePlay;
#endif
            w.Step(SimFixedDt,{});
#ifndef YF_BASELINE
            const int advanced=w.Periods[period].Ticks-at;
            assert((advanced==1 || advanced==0) && (!playing || advanced));
            clockTicks+=advanced;
            if(!playing)deadOnClock+=advanced;
#endif
            assert(std::isfinite(w.Ball.Pos.Len()+w.Ball.Vel.Len()));
            assert(w.Ball.OwnerIdx<22 && (w.Ball.OwnerIdx<0 || !w.Players[w.Ball.OwnerIdx].bSentOff));
            for(const auto& p:w.Players)assert(std::isfinite(p.Pos.Len()+p.Vel.Len()+p.Stamina));
            for(int team=0;team<2;++team)watch[team].tick(w,team);
        }
        assert(w.Phase==EMatchPhase::FullTime && w.MatchMinutes==90 && w.Half==2);
#ifndef YF_BASELINE
        for(int i=0;i<2;++i){
            const auto& s=w.TeamStats[i];
            assert(s.PassesAttempted>=s.PassesCompleted && s.ShotsOnTarget<=s.Shots);
            assert(s.Shots==(i?w.AwayShots:w.HomeShots) && s.PassesAttempted==(i?w.AwayPasses:w.HomePasses));
            int attempts=0,completed=0,goals=0;
            for(const auto& p:w.PlayerStats)if(p.Team==i){
                assert(p.ShotsOnTarget<=p.Shots);
                attempts+=p.PassesAttempted;completed+=p.PassesCompleted;goals+=p.Goals;
            }
            assert(attempts==s.PassesAttempted && completed==s.PassesCompleted && goals<=(i?w.AwayGoals:w.HomeGoals));
        }
#endif
#ifndef YF_BASELINE
        // The clock also advances during restarts. Verify the exact split,
        // including announced time and a final penalty or shot in flight.
        assert(clockTicks==watch[0].ticks+deadOnClock);
        for(int i=0;i<2;++i){
            const auto& period=w.Periods[i];
            assert(period.Lost==period.Routine+period.Discipline+period.Substitutions+period.Goals);
            assert(period.Announced>=0 && period.Target>=period.Lost);
            assert(period.Ticks>=duration*1800+period.Target);
        }
#endif
        ticks+=frame;
        for(int team=0;team<2;++team){
            printf("%u,%d,%d,%d,%d,%d",cfg.RandomSeed,duration,v,board[team],club[team],team);
            watch[team].print(w,team);
            printf(",%d,%d\n",clockTicks,deadOnClock);
        }
        fflush(stdout);
    }
    const double elapsed=std::chrono::duration<double>(std::chrono::steady_clock::now()-began).count();
    fprintf(stderr,"%d matches / %lld steps / %.3f seconds / %.2f us per step (includes observer)\n",
            n*variants,ticks,elapsed,elapsed*1e6/ticks);
}
