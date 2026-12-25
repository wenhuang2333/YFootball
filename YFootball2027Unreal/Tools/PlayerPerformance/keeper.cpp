// Check visual timing independently of any AI choice or rendering frequency.
#include "Match3D/PlayerKeeperGather.h"
#include <cassert>
#include <cstdio>
#include <cmath>
#include <algorithm>
using namespace YSim;
static void scenario(int Hz, float Ground, float Tall)
{
    FPlayerKeeperGather Grip{};
    FSimPlayer P{};
    P.Index=0;P.Team=0;
    P.Profile.bIsGK=true;P.Profile.HeightM=Tall;P.ContactBall.Z=Ground;
    const bool Retry=Ground<.6f;
    float Last=-1,Fastest=0;
    int Samples=0;
    for(int i=-Hz;i<=2*Hz;i++){
        const float Dt=1.f/Hz;
        const float T=i*Dt;
        const float H=1.21f*Tall/1.8f;
        const float Up=FPlayerKeeperGather::Sat(T/.52f);
        const float Lower=std::max(0.f,T-1.15f);
        const float Z=std::max(.11f,Ground+(H-Ground)*Up*Up*(3.f-2.f*Up)-4.905f*Lower*Lower);
        const float To=std::max(0.f,-T)*3.58f+.59f;
        P.ScoopTime=T>=0.f && Retry?std::max(0.f,.46f-T):0.f;
        P.HoldTime=T>=0.f?std::max(0.f,1.15f-T):0.f;
        Grip.Observe(P,Z,To,Dt,i>=0,i<0&&Retry&&To<1.8f,true);
        assert(Grip.Grip>=0 && Grip.Grip<=1);
        if(!Grip.Tracking){
            assert((i<0 && (!Retry || To>=1.8f)) || T>1.70f);
            continue;
        }
        if(i<0)assert(Grip.Frame<FPlayerKeeperGather::Lift(Ground)+.001f);
        if(i==0)assert(std::abs(Grip.Frame-FPlayerKeeperGather::Lift(Ground))<.01f);
        if(P.HoldTime>0)assert(Grip.Frame>=20.f && Grip.Frame<=71.f && Grip.Grip==1.f);
        if(Lower>.32f)assert(Grip.Grip==0);
        if(Last>=0)Fastest=std::max(Fastest,(Grip.Frame-Last)*Hz);
        assert(Grip.Frame>=Last-.01f && Grip.Frame<=108.1f);
        Last=Grip.Frame;
        ++Samples;
    }
    // Emergency loss, send-off, a new phase and a back pass all cancel the hands.
    P.HoldTime=1.15f;Grip.Observe(P,.2f,.6f,.01f,true,false,true);
    assert(Grip.Holding);
    Grip.Observe(P,.2f,.6f,.01f,false,false,true);assert(!Grip.Tracking && !Grip.Holding);
    Grip.Observe(P,.2f,.6f,.01f,true,false,false);assert(!Grip.Tracking);
    P.HoldTime=0.f;Grip.Observe(P,.2f,.6f,.01f,true,false,true);assert(!Grip.Tracking);
    P.HoldTime=1.f;P.bSentOff=true;Grip.Observe(P,.2f,.6f,.01f,true,false,true);assert(!Grip.Tracking);
    assert(Samples>0 && Fastest<=154.f);
    printf("%d %.3f %.3f %d %.3f\n",Hz,Ground,Tall,Samples,Fastest);
}
static void prepare(int Hz,float Height){
    FPlayerKeeperGather Grip{};
    FSimPlayer P{};P.Profile.bIsGK=true;
    const float Dt=1.f/Hz;
    float Weight=0;
    for(int i=Hz;i>0;--i){
        const float Distance=.46f+4.94f*i*Dt;
        Grip.Observe(P,Height,Distance,Dt,false,false,true,true);
        assert(!Grip.Holding && Grip.Grip<=.55f);
        if(!Grip.Tracking)continue;
        assert(Grip.Frame>23.f && Grip.Blend>=Weight && Grip.Blend<=1.f);
        Weight=Grip.Blend;
    }
    assert(Weight>.94f);
    Grip.Observe(P,Height,.52f,Dt,false,false,true,false);
    assert(!Grip.Holding && !Grip.Tracking && Grip.Grip==0);
    for(int i=0;i<5;++i){
        Grip.Observe(P,Height,.6f+.1f*i,Dt,false,false,true,true);
        assert(!Grip.Tracking);
    }
    P.HoldTime=1.15f;P.ContactBall.Z=0;
    Grip.Observe(P,Height,.46f,Dt,true,false,true);
    assert(Grip.Holding && Grip.Frame==FPlayerKeeperGather::Lift(Height));
    Grip.Observe(P,Height,.46f,Dt,true,false,false);
    assert(!Grip.Holding && !Grip.Tracking);
}
int main()
{
    for(int Hz:{24,30,60,120})for(float Z:{.83f,1.21f,1.68f})prepare(Hz,Z);
    puts("hz height_m stature_m samples fastest_pose_samples_per_second");
    for(int Hz:{24,30,60,120})for(float Height:{.15f,.38f,.82f,1.27f})
        for(float Stature:{1.71f,1.8f,1.98f})scenario(Hz,Height,Stature);
}
