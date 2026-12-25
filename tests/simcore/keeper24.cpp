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
    for(int dir:{-1,1}) for(int sign:{-1,1}) for(float height:{.55f,2.f}){
        FSimMatchWorld w;
        w.HomeAttackDir=dir;
        auto& g=w.Players[0];g.Profile.bIsGK=true;g.Pos={-51.f*dir,0,0};
        w.Ball.Pos={-46.f*dir,float(sign)*2,height};
        w.Ball.Vel={-20.f*dir,0,1};
        for(int i=1;i<22;i++){w.Players[i].Index=i;w.Players[i].Pos={float(i),15,0};w.Players[i].DecisionTimer=3;}
        w.StepAllPlayers(SimFixedDt,{});
        assert(g.AnimState==(dir*sign<0?EActionAnim::GKDiveLeft:EActionAnim::GKDiveRight));
        assert(g.LowSave==(height<1));
        const float duration=g.AnimTimer;
        for(int i=0;i<6;++i){w.StepBall120Hz(SimFixedDt);w.StepAllPlayers(SimFixedDt,{});}
        assert(g.AnimTimer<duration-.09f);
        w.Ball.Pos=g.Pos+Vec3(.32f*dir,0,1.1f);w.Ball.Vel={-22.f*dir,0,0};
        w.StepAllPlayers(SimFixedDt,{});
        assert(g.TouchCooldown>0 && w.Ball.LastTouchPlayerIdx==0);
        w.Ball.OwnerIdx=0;g.HoldTime=1.15f;w.Ball.Pos.Z=height;g.ContactBall=w.Ball.Pos;w.Ball.Vel={};
        for(int i=0;i<50;i++){w.StepAllPlayers(SimFixedDt,{});w.StepBall120Hz(SimFixedDt);}
        assert(w.Ball.OwnerIdx==0 && w.Ball.Pos.Z>1 && w.Ball.Vel.Len()==0);
    }
    puts("8 keeper cases: sides, heights, monotonic dive, contact and hold passed");
}
