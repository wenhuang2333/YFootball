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
    for (int sign:{-1,1}) for (int type=0;type<4;++type){
        FSimMatchWorld w;
        w.HomeAttackDir=sign;
        auto& player=w.Players[1];player.Index=1;
        const float f=sign;
        Vec3 from=type==2?Vec3(32*f,26*f,0):type==3?Vec3(30*f,4*f,0):Vec3(-9*f,-20*f,0);
        Vec3 to=type==2?Vec3(42*f,1*f,0):type==3?Vec3(52.5f*f,0,0):from+(type?Vec3(14*f,44*f,0):Vec3(18*f,0,0));
        for(auto& p:w.Players) p.Pos=from;
        w.Players[2].Pos=to;
        w.Ball.Pos=from+Vec3(0,0,BallRadius);
        Vec3 dir=(to-from).Norm2D();
        if(type==3) w.ExecuteShot(player,dir,.78f,0);
        else w.ExecutePass(player,dir,false,true,.78f,0);
        float peak=0,curve=0;
        int i=0;
        for(;i<500;++i){
            w.StepBall120Hz(1.f/120);
            const auto v=w.Ball.Pos-from;
            peak=std::max(peak,v.Z);
            curve=std::max(curve,std::abs(dir.X*v.Y-dir.Y*v.X));
            if(type==3?w.Ball.Pos.X*f>=52.25:Vec3::Dot2D(v,dir)>=(to-from).Len2D())break;
        }
        const auto end=w.Ball.Pos;
        printf("dir %d type %d sec %.3f peak %.3f height %.3f bend %.3f\n",sign,type,(i+1)/120.,peak,end.Z,curve);
        assert(i<490 && end.Z>=BallRadius && peak<13);
        if(type==2) assert(end.Z>.65f && end.Z<1.5f && curve>.15f);
        if(type==3) assert(end.Z>.35f && end.Z<2.44f);
        if(type<2) assert(end.Z<.6f && peak>1.f);
    }
    FSimMatchWorld w;
    auto& p=w.Players[0];w.Ball.OwnerIdx=0;p.Vel={4,0,0};
    w.ApplyTouchImpulseDribble(p,{1,0,0},false,.016f);
    const float vx=w.Ball.Vel.X;
    w.ApplyTouchImpulseDribble(p,{-1,0,0},false,.016f);
    assert(vx>0 && w.Ball.Vel.X==vx);
    auto control=[](float skill){
        FSimMatchWorld match;
        match.Ball.Pos={0,0,.88f}; match.Ball.Vel={12,0,-3};
        match.Config.bHumanControlsHome=true;
        for(int i=0;i<22;++i){
            auto& a=match.Players[i];a.Index=i;a.Team=i/11;a.Pos={float(i+10),20.f,0.f};
            a.DecisionTimer=1.f;
        }
        auto& receiver=match.Players[1];receiver.Pos={.18f,0.f,0.f};receiver.Profile.BallControl=skill;
        match.StepAllPlayers(SimFixedDt,FPlayerInputCmd{});
        assert(match.Ball.OwnerIdx==1 && match.Ball.Vel.Z<0 && receiver.SettleTime>0);
        return match.Ball.Vel.X;
    };
    float good=control(92),poor=control(48);
    assert(good>0 && good<poor && poor<12.f);
    printf("trap 12 m/s control 92 => %.2f m/s control 48 => %.2f m/s\n",good,poor);
}
