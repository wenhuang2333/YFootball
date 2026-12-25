// A fixed set of complete 60 Hz matches. No injected skills, commands or goals.
#include "SimCore/SimMatchCore.cpp"
#include <cstdio>
#include <cassert>
using namespace YSim;
// Count an escape only after continued possession and progress past the
// original marker. A completed animation alone is not a successful take-on.
struct Challenge {
    unsigned starts=0,retained=0,serial=0;
    int defender=-1,deadline=-1;
    Vec3 forward,start;
    bool approached=false;
    bool observe(const FSimMatchWorld& world,const FSimPlayer& p,int tick,int& passed){
        if(starts!=p.SkillStarts){
            starts=p.SkillStarts;
            deadline=defender=-1;
            approached=false;
            start=p.Pos;
            forward=p.SkillDir;
            float best=11;
            for(const auto& q:world.Players){
                if(q.Team==p.Team || q.bSentOff || q.Profile.bIsGK)continue;
                const auto delta=q.Pos-start;
                const float depth=Vec3::Dot2D(delta,forward);
                if(depth<.25f || depth>=best || std::fabs(delta.X*forward.Y-delta.Y*forward.X)>3.f)continue;
                best=depth;
                defender=q.Index;
            }
        }
        if(p.SkillRetained!=retained){
            retained=p.SkillRetained;
            deadline=tick+24;
            serial=p.StrikeSerial;
        }
        if(world.Phase!=EMatchPhase::LivePlay ||
           (p.SkillTimer<=0 && deadline<0))defender=-1;
        if(defender<0)return false;
        const auto relative=p.Pos-world.Players[defender].Pos;
        approached|=relative.Len2D()<=2.5f;
        const bool ahead=approached && Vec3::Dot2D(p.Pos-start,forward)>1.f &&
                         Vec3::Dot2D(relative,forward)>.5f && (world.Ball.Pos-p.Pos).Len2D()<1.5f;
        if(world.Ball.OwnerIdx!=p.Index){
            if(ahead && tick<=deadline && serial!=p.StrikeSerial && world.Ball.LastTouchPlayerIdx==p.Index &&
               (p.StrikeType==1 || p.StrikeType==2))++passed;
            defender=-1;
            return false;
        }
        return tick==deadline && ahead;
    }
};
int main(){
 int escapes=0,passed=0;
 int byType[6]={};
 int starts=0,touches=0,retained=0,passes=0,shots=0,goals=0,games=0;
 for(unsigned seed:{2027,17,109,302,61,871,3447,1011,87,400,701,928}){
    FSimMatchWorld w;FSimMatchConfig cfg;
    cfg.bHumanControlsHome=false; cfg.RandomSeed=seed;
    cfg.RealDurationMinutes=2; cfg.DifficultyTier=2;
    w.Initialize(cfg,{},{},{},{});
    w.bAutoResumeHalfTime=true;
    int n=0,c=0,t=0;
    std::array<Challenge,22> seen{};
    for(int f=0;w.Phase!=EMatchPhase::FullTime && f<25000;++f){
        w.Step(SimFixedDt,{});
        for(const auto& p:w.Players){
            auto& watch=seen.at(p.Index);
            if(watch.starts!=p.SkillStarts)++byType[p.ActiveSkillType];
            if(watch.observe(w,p,f,passed))++escapes;
            assert(std::isfinite(p.Pos.X+p.Pos.Y+w.Ball.Pos.X+w.Ball.Pos.Y));
        }
    }
    assert(w.Phase==EMatchPhase::FullTime);
    for(const auto& p:w.Players){
        t+=p.SkillTouches;
        n+=p.SkillStarts;
        c+=p.SkillRetained;
    }
    assert(c<=n && t<=2*n);
    starts+=n;retained+=c;touches+=t;passes+=w.HomePasses+w.AwayPasses;shots+=w.HomeShots+w.AwayShots;goals+=w.HomeGoals+w.AwayGoals;games++;
    printf("%u starts=%d contacts=%d retained=%d shots=%d passes=%d score=%d-%d\n",seed,n,t,c,w.HomeShots+w.AwayShots,w.HomePasses+w.AwayPasses,w.HomeGoals,w.AwayGoals);
 }
 printf("through marker at +0.4s=%d, starts by skill=%d %d %d %d %d\n",escapes,byType[1],byType[2],byType[3],byType[4],byType[5]);
 printf("past original marker and released a pass within 0.4s=%d\n",passed);
 assert(escapes+passed<=retained && escapes+passed>0);
 printf("games=%d starts=%d contacts=%d retained=%d shots=%d passes=%d goals=%d\n",games,starts,touches,retained,shots,passes,goals);
 assert(games==12 && touches>0 && starts>0);
}
