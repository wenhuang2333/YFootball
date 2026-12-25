// Replay isolated, deterministic shot trajectories from the unmodified save solver.
// The review driver never assigns a catch or alters an incoming ball after launch.
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include <map>
#include <algorithm>
#define private public
#include "SimCore/SimMatchCore.h"
#undef private
#include "SimCore/SimMatchCore.cpp"
using namespace YSim;
using An=EActionAnim;
enum Kind{Miss,Catch,Parry,Fumble,Double};
struct Frame{
    FSimPlayer p;
    FSimBall b;
};
struct Take
{
    int first=-1,second=-1,entry=-1;
    float dx=0,dy=0,z=0;
    Kind result=Miss;
    std::vector<Frame> film;
};
static Take Run(int direction,int side,float height,float wide,float goalZ,float speed,float distance,int seed)
{
    FSimMatchWorld w;
    w.Phase=EMatchPhase::LivePlay;w.HomeAttackDir=direction;
    w.RngState=seed;w.Config.bHumanControlsHome=false;
    for(int i=0;i<22;++i){
        auto& p=w.Players[i];p.Index=i;p.Team=i/11;p.Slot=i%11;p.DecisionTimer=7;
        p.Profile.Id=i+1;p.Profile.bIsGK=p.Slot==0;p.Stamina=100;
        p.Pos={float(i),21.f,0.f};
    }
    auto& g=w.Players[0];g.Profile.HeightM=height;g.Profile.WeightKg=height*height*23.75f;
    g.Profile.GKSaving=72;g.Profile.GKReach=83;g.Profile.GKReflexes=87;g.Profile.GKCatching=74;
    g.Pos={-51.f*direction,0,0};g.FacingYawRad=direction>0?0.f:PI_F;
    auto& b=w.Ball;
    b.Pos=g.Pos+Vec3(direction*distance,wide*side*direction,std::max(.17f,goalZ-.22f));
    b.LastTouchTeam=1;b.LastTouchPlayerIdx=19;b.OwnerIdx=-1;
    float fly=(distance-.4f)/speed;
    b.Vel={-speed*direction,0.f,(goalZ-b.Pos.Z)/fly+4.905f*fly};
    Take a;
    for(int t=0;t<214;++t){
        w.StepAllPlayers(SimFixedDt,{});
        if(g.AnimState==An::GKDiveLeft || g.AnimState==An::GKDiveRight){
            if(a.entry<0)a.entry=t;
        }
        if(a.first<0 && b.LastTouchPlayerIdx==g.Index){
            a.first=t;a.dx=std::fabs(b.Pos.X-g.Pos.X)*100.f;a.dy=std::fabs(b.Pos.Y-g.Pos.Y)*100.f;a.z=b.Pos.Z*100.f;
            a.result=g.HoldTime>0?Catch:g.ReboundWindow>0?Fumble:b.Vel.X*direction>0?Parry:Miss;
            if(a.entry<0 || a.result==Miss)return a;
        }
        if(g.SecondSaves>0 && a.second<0 && g.ScoopTime>0){
            a.second=t;a.result=Double;
        }
        a.film.push_back({g,b});
        if(a.first<0 && t>52)break;
        if(a.first>=0 && ((a.result!=Fumble && t>=std::max(a.first+70,a.second+67)) ||
           (a.result==Fumble && t-a.first>114)))break;
        w.StepBall120Hz(SimFixedDt);
    }
    return a;
}
int main()
{
    struct Scenario {int dir,side;float height,wide,z,speed,dist;Kind target;};
    const Scenario entries[]={
        {1,1,1.87f,2.35f,.32f,21.8f,4.4f,Double},
        {1,-1,1.87f,2.35f,.32f,21.8f,4.4f,Double},
        {-1,1,1.98f,3.37f,1.97f,21.8f,6.5f,Parry},
        {-1,-1,1.98f,3.37f,1.97f,21.8f,6.5f,Parry},
        {-1,1,1.74f,1.35f,.17f,21.8f,6.5f,Catch},
        {-1,-1,1.74f,1.35f,.17f,21.8f,6.5f,Catch},
        {1,-1,1.91f,2.95f,1.48f,21.8f,6.5f,Catch},
        {1,1,1.91f,2.95f,1.48f,21.8f,6.5f,Catch},
        {1,1,1.84f,1.9f,1.28f,21.8f,8.7f,Double},
        {1,-1,1.84f,1.9f,1.28f,21.8f,8.7f,Double},
        {-1,1,1.82f,2.95f,.17f,21.8f,4.4f,Parry},
        {-1,-1,1.82f,2.95f,.17f,21.8f,4.4f,Parry}
    };
    int n=0;
    for(const auto& q:entries){
        Take a;
        int seed=11;
        for(;seed<200;++seed){
            a=Run(q.dir,q.side,q.height,q.wide,q.z,q.speed,q.dist,seed);
            if(a.result==q.target)break;
        }
        assert(seed<200 && a.entry>=0);
        fprintf(stderr,"case=%d seed=%d dir=%d side=%d type=%d t=%d/%d/%d x=%.2f y=%.2f z=%.2f\n",
            n,seed,q.dir,q.side,int(q.target),a.entry,a.first,a.second,a.dx,a.dy,a.z);
        auto xyz=[](const Vec3& p){printf(" %.7g %.7g %.7g",p.X,p.Y,p.Z);};
        for(int i=0;i<int(a.film.size());++i){
            const auto& p=a.film[i].p;const auto& b=a.film[i].b;
            printf("%d %d %d %d %d %d %d %.4f %.4f",n,i,a.first,a.second,q.dir,q.side,int(q.target),p.Profile.HeightM,p.Profile.WeightKg);
            xyz(p.Pos);xyz(p.Vel);xyz(p.DiveTarget);xyz(p.ContactBall);
            xyz(b.Pos);xyz(b.Vel);
            printf(" %d %d %d %d %d",b.OwnerIdx,b.LastTouchPlayerIdx,b.LastTouchTeam,int(p.AnimState),int(p.LowSave));
            for(float v:{p.FacingYawRad,p.DiveLead,p.AnimTimer,p.TouchCooldown,p.ReboundWindow,p.RecoverTime,p.HoldTime,p.ScoopTime})printf(" %.7g",v);
            printf(" %d\n",p.SecondSaves);
        }
        ++n;
    }
}
