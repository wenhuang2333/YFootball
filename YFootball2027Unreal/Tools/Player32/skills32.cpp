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
 for(int id=1;id<=5;id++)for(int mode=0;mode<5;mode++){
    FSimMatchWorld w;
    auto& p=w.Players[1];p.Index=1;p.Profile.LeftFoot=mode==1;
    p.Profile.HeightM=1.8f;
    w.Ball.Pos={.45f,.14f,BallRadius};w.Ball.OwnerIdx=1;
    w.ExecuteSkillMove(p,id,{1,0,0});
    assert(w.Ball.Pos.X==.45f && w.Ball.Vel.Len()==0);
    auto tr=SkillTrack(id);
    for(int i=1;i<=tr.End && p.SkillTimer>0;i++){
        if(mode==2 && i==tr.First)w.Ball.OwnerIdx=12;
        if(mode==3 && i==tr.First+1)w.Ball.OwnerIdx=12;
        if(mode==4 && i==tr.First)w.Ball.Pos.X+=3;
        Vec3 prev=w.Ball.Pos;
        unsigned n=p.SkillTouches;
        const float gap=(p.SkillExit-p.Vel).Len2D();
        w.AdvanceSkill(p);
        assert((prev-w.Ball.Pos).Len()==0);
        if(mode<2 && tr.Second && i>tr.Second && gap>.01f){
            assert((p.SkillExit-p.Vel).Len2D()<gap);
        }
        if(n!=p.SkillTouches)assert(i==tr.First || i==tr.Second);
        if(i<tr.First)assert(w.Ball.Vel.Len()==0);
        w.StepBall120Hz(SimFixedDt);
    }
    printf("id %d mode %d hits %d\n",id,mode,p.SkillTouches);
    assert(p.SkillTouches==(mode==2 || mode==4?0u:mode==3?1u:tr.Second?2u:1u));
 }

 for(int lane:{-1,1}){
    FSimMatchWorld w;
    auto& p=w.Players[1];p.Index=1;p.Profile.HeightM=1.8f;
    w.Ball.Pos={.45f,.14f,BallRadius};w.Ball.OwnerIdx=1;
    w.ExecuteSkillMove(p,1,{1,0,0});
    for(int i=1;i<=32;i++){
        if(i==20){
            auto& d=w.Players[12];d.Team=1;
            d.Pos={2.1f,lane*1.05f,0};
        }
        w.AdvanceSkill(p);
        w.StepBall120Hz(SimFixedDt);
    }
    assert(p.SkillTouches==2 && w.Ball.Vel.Y*lane<0);
 }
 puts("late defender on both sides passed");

 // Identical winger and passing outlet, one opponent versus a second covering defender.
 int attacks[2]={}, passes[2]={}, both=0;
 for(int cover=0;cover<2;++cover)for(unsigned seed=1;seed<=128;++seed){
    FSimMatchWorld w;
    w.RngState=seed*2654435761u;
    for(int i=0;i<22;++i){
        auto& q=w.Players[i];q.Team=i/11;q.Index=i;q.Pos={float(i),30,0};
    }
    auto& p=w.Players[1];p.Pos={14,0,0};p.Vel={2.4f,0,0};p.Profile.HeightM=1.8f;
    p.Profile.RoleCode=4;p.Profile.bHasDoubleTouch=true;p.Profile.Dribbling=84;
    w.Ball.OwnerIdx=1;w.Ball.Pos={14.48f,.18f,BallRadius};w.Ball.Vel={2.6f,0,0};
    w.Players[2].Pos={23,7,0};
    w.Players[12].Pos={17,.2f,0};
    if(cover)w.Players[13].Pos={17.5f,-1.6f,0};
    w.UpdateAIPlayer(p,SimFixedDt,w.GetDifficultyParams(4));
    if(p.SkillTimer>0){
        ++attacks[cover];
        for(int i=0;i<41 && p.SkillTimer>0;++i){
            w.AdvanceSkill(p);
            w.StepBall120Hz(SimFixedDt);
        }
        if(p.SkillTouches==2)++both;
    }else if(p.WindTicks>0 || w.Ball.OwnerIdx<0)++passes[cover];
 }
 printf("128 paired AI setups, single defender %d take-ons / %d passes, double cover %d take-ons / %d passes, %d two-touch completions\n",attacks[0],passes[0],attacks[1],passes[1],both);
 assert(attacks[0]>attacks[1] && passes[1]>passes[0] && attacks[1]>0 && passes[0]>0 && both>0);
}
