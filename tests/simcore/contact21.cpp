// Standalone fixture, compiled separately from Unreal.
#include <array>
#include <cassert>
#include <cmath>
#include <string>
#include <vector>
#include <cstdio>
#define private public
#include "SimCore/SimMatchCore.h"
#undef private
#include "SimCore/SimMatchCore.cpp"
using namespace YSim;
int main(){
    for(int k=1;k<=4;k++){
        FSimMatchWorld w;
        for(int i=0;i<22;i++){
            auto& a=w.Players[i]; a.Index=i;a.Team=i/11;a.Pos={float(i+10),20.f,0.f};
            a.DecisionTimer=2.f;
        }
        auto& p=w.Players[1];p.Pos={.32f,-.21f,0};w.Ball.OwnerIdx=1;
        if(k==3) w.ExecuteShot(p,{1,0,0},.8f,0);
        else w.ExecutePass(p,{1,0,0},false,k==2,.7f,0);
        int n=p.WindTicks;
        assert(n>=10 && w.Ball.OwnerIdx==1 && w.Ball.Vel.Len()==0);
        if(k==4){
            p.StunTimer=.25f;
            w.StepAllPlayers(SimFixedDt,{});
            assert(!p.WindTicks && !p.StrikeSerial && !w.HomePasses);
            continue;
        }
        for(int i=0;i<n;++i){
            assert(!p.StrikeSerial && w.Ball.OwnerIdx==1);
            w.StepAllPlayers(SimFixedDt,{});
        }
        assert(p.StrikeSerial==1 && w.Ball.OwnerIdx==-1 && w.Ball.Vel.Len()>1);
        assert(w.HomeShots+w.HomePasses==1);
        printf("strike %d released at tick %d speed %.3f\n",k,n,w.Ball.Vel.Len());
    }
    // A floating reception must reach playable height before the ground kick.
    for(float height:{.11f,.19f,.35f,.47f,.72f,1.20f}){
        FSimMatchWorld w;
        for(int i=0;i<22;i++){
            auto& a=w.Players[i];a.Index=i;a.Team=i/11;a.Pos={float(i+10),20.f,0.f};a.DecisionTimer=3.f;
        }
        auto& p=w.Players[1]; p.Pos={-.44f,-.16f,0};
        w.Ball.OwnerIdx=1;w.Ball.Pos.Z=height;
        w.ExecutePass(p,{1,0,0},false,false,.7f,0);
        int n=0;
        while(!p.StrikeSerial && n<42){
            w.StepAllPlayers(SimFixedDt,{});++n;
            if(!p.StrikeSerial) w.StepBall120Hz(SimFixedDt);
        }
        printf("received %.3f m released %.3f m tick %d\n",height,p.ContactBall.Z,n);
        assert(p.StrikeSerial==1 && p.ContactBall.Z<=.15f);
    }
    auto trial=[](float rain,float snow,float y,bool drop){
        FSimMatchWorld w;w.SetSurface(rain,snow);
        w.Ball.Pos={0,y,BallRadius};w.Ball.Vel={6,0,drop?-5.f:0.f};
        w.StepBall120Hz(SimFixedDt);
        return drop?w.Ball.Vel.Z:w.Ball.Vel.X;
    };
    for(bool bounce:{false,true}){
        float dry=trial(0,0,0,bounce),wet=trial(1,0,-.75,bounce),pool=trial(1,0,.75,bounce),snow=trial(0,1,0,bounce);
        printf("%s m/s dry %.3f wet %.3f puddle %.3f snow %.3f\n",bounce?"rebound":"roll",dry,wet,pool,snow);
        if(bounce) assert(dry>wet && wet>snow);
        else assert(wet>dry && dry>pool && dry>snow);
    }
}
