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
    auto drop=[](float spin,float wet,float snow,float y){
        FSimMatchWorld w;
        w.SetSurface(wet,snow);
        auto& b=w.Ball;
        b.Pos={0,y,BallRadius};
        b.Vel={6,0,-5};
        b.Spin={0,spin,0};
        w.StepBall120Hz(SimFixedDt);
        assert(b.LandingSerial==1 && b.LandingPos.Z==BallRadius && b.LandingVel.Z<-4.9f);
        assert(b.Vel.Z>0 && b.Vel.Z<5);
        w.StepBall120Hz(SimFixedDt);
        assert(b.LandingSerial==1);
        return b.Vel;
    };
    const auto back=drop(-20,0,0,0),top=drop(40,0,0,0);
    const auto wet=drop(0,1,0,-.75),pool=drop(0,1,0,.75);
    assert(top.X>back.X && wet.Z>pool.Z && wet.X>pool.X);
    printf("spin exit %.3f vs %.3f; wet %.3f vs pool %.3f\n",back.X,top.X,wet.Z,pool.Z);
    for(int dir:{-1,1}) for(bool left:{false,true}){
        FSimMatchWorld w;
        for(int i=0;i<22;++i){
            auto& a=w.Players[i];a.Index=i;a.Team=i/11;a.Pos={float(i+10),20.f,0.f};a.DecisionTimer=3.f;
        }
        auto& p=w.Players[1];p.Profile.LeftFoot=left;p.Pos={};
        w.Ball.OwnerIdx=1;w.Ball.Vel={float(dir)*12,0,0};
        assert(PrepareStrike(p,w.Ball,1));
        for(int n=0;n<30 && !p.StrikeSerial;n++)w.StepAllPlayers(SimFixedDt,{});
        assert(p.StrikeSerial==1 && std::abs(p.Pos.Y-dir*(left?.16f:-.16f))<.001f);
        assert(std::abs(p.Pos.X+.44f*dir)<.001f);
    }
    // Sweep incidence, topspin and surface state. Compare translation + thin shell rotation.
    int trials=0;
    for(float wet:{0.f,.5f,1.f}) for(float snow:{0.f,1.f})
    for(float speed:{0.f,3.f,12.f,29.f}) for(float down:{1.f,4.f,9.f,15.f})
    for(float spin:{-90.f,-30.f,0.f,40.f,90.f}) for(int dir:{-1,1}){
        FSimMatchWorld w; w.SetSurface(wet,snow);
        auto& b=w.Ball;
        b.Pos={0,.75f,BallRadius};
        b.Vel={dir*speed,dir*speed*.2f,-down};
        b.Spin={-dir*spin*.2f,dir*spin,0};
        auto kinetic=[&](){
            return b.Vel.Len()*b.Vel.Len()+2.f/3.f*BallRadius*BallRadius*b.Spin.Len()*b.Spin.Len();
        };
        const auto before=kinetic();
        w.StepBall120Hz(SimFixedDt);
        assert(b.LandingSerial==1 && b.Pos.Z>=BallRadius);
        assert(std::isfinite(kinetic()) && kinetic()<before);
        ++trials;
    }
    printf("%d impact checks passed\n",trials);
}
