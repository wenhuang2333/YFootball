// Standalone fixture, compiled separately from Unreal.
#include <array>
#include <cassert>
#include <cmath>
#include <string>
#include <vector>
#include <cstdio>
#include "SimCore/SimMatchCore.h"
#include "SimCore/SimMatchCore.cpp"
using namespace YSim;
int main(){

    FSimMatchWorld w; FSimMatchConfig c;c.RandomSeed=4;w.Initialize(c,{},{},{},{});w.Phase=EMatchPhase::LivePlay;w.Config.bHumanControlsHome=false;

    for(int i=0;i<22;i++){auto& p=w.Players[i];p.Index=i;p.Team=i/11;p.Pos={float(i),22,0};p.StunTimer=6;}
    auto& g=w.Players[0];g.Profile.bIsGK=true;g.Pos={-51.f,0,0};g.StunTimer=0;g.Profile.GKSaving=72;g.Profile.GKReflexes=83;
    w.Ball.Pos={-44.f,2.2f,1.14f};w.Ball.Vel={-21,0,1.1f};

    int spill=-1,save=-1;
    for(int f=0;f<170;f++){
        const float gap=(w.Ball.Pos-g.Pos).Len2D();
        w.Step(SimFixedDt,{});
        if(spill<0 && g.ReboundWindow>0){
            spill=f;
            auto stolen=w;
            auto& attacker=stolen.Players[12];
            attacker.StunTimer=0;
            attacker.Pos=stolen.Ball.Pos;attacker.Pos.Z=0;
            stolen.Ball.Pos.Z=BallRadius;
            stolen.Ball.Vel={};stolen.Ball.OwnerIdx=12;
            stolen.Step(SimFixedDt,{});
            assert(stolen.Players[0].ReboundWindow==0 && stolen.Players[0].SecondSaves==0);
        }
        if(save<0 && g.SecondSaves){
            assert(gap<.8 && w.Ball.OwnerIdx==0 && g.ScoopTime>0 && w.Ball.LastTouchPlayerIdx==0);
            save=f;
        }
        if(spill>=0 && save<0) assert(w.Ball.OwnerIdx<0);
        if(save>=0) assert(w.Ball.OwnerIdx==0 && g.SecondSaves==1);
    }
    assert(spill>=0 && save>spill);
    FSimPlayer a{},b{};
    a.Team=0;b.Team=1;a.Profile.WeightKg=69;b.Profile.WeightKg=88;
    a.Vel={3.6f,1.9f,0};b.Vel={3.6f,-1.9f,0};b.Pos.Y=.53f;
    w.ResolveContact(a,b);
    assert(a.BodyContacts==1 && b.BodyContacts==1 && a.ShoulderSide*b.ShoulderSide<0);
    assert(std::abs(a.Vel.Y*69+b.Vel.Y*88+19*1.9f)<.001 && a.Vel.X==3.6f && a.Vel.Y<b.Vel.Y);
    assert(a.ImpactLoad>b.ImpactLoad);
    b.Pos.Y=.44f;
    const auto v=a.Vel;
    w.ResolveContact(a,b);
    assert(a.Vel.Y==v.Y && b.BodyContacts==1);
    a.HoldTime=1;b.Pos.Y=.42f;
    const auto p=a.Pos;
    w.ResolveContact(a,b);
    assert(a.Pos.Y==p.Y);
    b.bSentOff=true;
    b.Pos.Y=.34f;
    w.ResolveContact(a,b);
    assert(b.Pos.Y==.34f);
    printf("spill=%d secure=%d impulse, separation, possession OK\n",spill,save);
}
