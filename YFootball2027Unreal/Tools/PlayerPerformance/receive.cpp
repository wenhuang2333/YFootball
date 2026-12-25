#include "Match3D/PlayerFirstTouch.h"
#include "SimCore/SimMatchCore.cpp"
#include <array>
#include <cmath>
#include <cstdio>
#include <cassert>
#include <algorithm>
using namespace YSim;
using Probe=FPlayerFirstTouch;
using Part=Probe::EPart;
void Verify(Part technique,int rate,bool left,float start,float side,float z,float speed,float zdot,float approach=0.f){
    FSimMatchWorld W;
    auto& P=W.Players[9];auto& B=W.Ball;
    W.Phase=EMatchPhase::LivePlay;P.Index=9;P.Team=0;
    P.Profile.LeftFoot=left;P.Profile.HeightM=1.80f;
    P.Pos={0.f,0.f,0.f};P.FacingYawRad=0.f;
    B.LastTouchTeam=int(technique==Part::Intercept);
    B.LastTouchPlayerIdx=B.LastTouchTeam?13:7;
    const int count=rate;
    const float dt=1.f/rate;
    Probe Inspect;
    int entries=0,predicted=0;
    float first=0.f;
    for(int t=-count/2;t<=count/2;t++){
        const float time=t*dt;
        const float flight=std::min(0.f,time),stay=std::max(0.f,time);
        P.Pos.X=approach*time;P.Vel.X=approach;
        B.Pos={start-flight*speed+approach*stay,(left?-1.f:1.f)*side,std::max(.11f,z+zdot*flight-4.905f*flight*flight-stay*1.71f)};
        B.Vel={t>=0?0.f:-speed,0,t>=0?-1.71f:(B.Pos.Z>.1101f?zdot-9.81f*flight:0.f)};
        P.SettleTime=t>=0?std::max(0.f,.16f-time):0.f;
        P.TackleCooldown=technique==Part::Intercept?.6f:0.f;
        if(t>=0){B.OwnerIdx=P.Index;B.LastTouchPlayerIdx=9;}
        Inspect.Observe(W,P,dt);
        assert(Inspect.Weight>=0.f && Inspect.Weight<=1.f && Inspect.Grip()>=0.f && Inspect.Grip()<=1.f);
        if(Inspect.Primed){assert(t<0);predicted++;first=std::min(first,time);}
        if(t==-1 && approach>0.f){
            assert(Inspect.Primed && Inspect.Part==Part::Thigh && Inspect.Left==left);
            const Vec3 reach=Inspect.Intercept-P.Pos;
            assert(std::abs(reach.X-start)<.055f && std::abs(reach.Z-z)<.03f);
        }
        if(Inspect.Marker){
            assert(Inspect.Active && !Inspect.Primed && t==0);
            entries++;
            assert(Inspect.Part==technique);
            if(side>.084f)assert(Inspect.Left==left);
            assert(Inspect.Grip()==1.f && Inspect.FrameDelta()==0.f);
            auto temp=Inspect;
            B.OwnerIdx=17;temp.Observe(W,P,dt);assert(!temp.Active && !temp.Primed);
            B.OwnerIdx=9;P.WindTicks=8;temp=Inspect;temp.Observe(W,P,dt);assert(!temp.Active);
            P.WindTicks=0;
        }
        if(Inspect.Active)assert(t>=0 && B.OwnerIdx==9);
    }
    assert(entries==1 && predicted>0 && first<-.075f && !Inspect.Active && !Inspect.Primed);
    Inspect.Observe(W,P,2.f);assert(Inspect.Weight==0.f);
}
void Season(int HZ,int total){
    int changed=0,wrongSide=0,swaps=0,strong=0;
    int count=0,armed=0,markers=0,aborts=0,possible=0,unprimed=0;
    std::array<int,8> types{};
    std::array<int,8> lead{};
    for(int j=0;j<total;++j){
        FSimMatchWorld W;
        FSimMatchConfig cfg;cfg.bHumanControlsHome=false;cfg.RandomSeed=83271+1027*j;
        cfg.RealDurationMinutes=2;cfg.DifficultyTier=2;
        W.Initialize(cfg,{},{},{},{});W.bAutoResumeHalfTime=true;
        std::array<Probe,22> observe{};
        std::array<int,22> buildup{};
        float dt=1.f/HZ;
        for(int t=0;t<420*HZ && W.Phase!=EMatchPhase::FullTime;++t){
            W.Step(dt,{});
            int n=0;
            for(const auto& P:W.Players){
                auto &Q=observe[P.Index];auto& T=buildup[P.Index];
                bool before=Q.Owned;
                if(W.Ball.OwnerIdx==P.Index && !before && P.SettleTime>0.f && !P.Profile.bIsGK)possible++;
                bool ready=Q.Primed;Part prior=Q.Part;bool left=Q.Left;float w0=Q.Weight;
                Q.Observe(W,P,dt);
                if(Q.Primed && !ready){T=0;armed++;}
                if(Q.Primed)T++;
                if(ready && Q.Primed && Q.Part!=prior && w0>.37f)swaps++;
                if(ready && Q.Part==Part::None && w0>.73f)strong++;
                if(Q.Marker){
                    assert(!before && Q.Active && Q.Owned && W.Ball.LastTouchPlayerIdx==P.Index);
                    assert(W.Phase==EMatchPhase::LivePlay && !P.Profile.bIsGK && !P.bSentOff);
                    if(T>0){
                        changed+=Q.Part!=prior;wrongSide+=Q.Left!=left;
                    }
                    n++;count+=T;types[int(Q.Part)]++;lead[int(Q.Part)]+=int(T>0);
                    if(!T)unprimed++;
                    markers++;
                }else if(ready && !Q.Primed && T*dt>=.05f)aborts++;
                if(!Q.Primed)T=0;
            }
            assert(n<=1);
        }
        assert(W.Phase==EMatchPhase::FullTime);
    }
    printf("%d Hz %d matches %d possible settled receipts %d markers %d lead-ins %d ready %d canceled_50ms avg %.1f ms, by part prepared/total",HZ,total,possible,markers,markers-unprimed,armed,aborts,1000.f*count/std::max(1,markers)/HZ);
    for(int j=1;j<8;j++)printf(" %d/%d",lead[j],types[j]);
    printf(" endchange %d side %d switches %d deep_aborts %d\n",changed,wrongSide,swaps,strong);
    assert(markers>0 && markers<=possible && unprimed<markers);
}
int main(int argc,char** argv){
    int total=argc>1?std::atoi(argv[1]):12;
    for(int hz:{24,30,60,120}){
        for(bool left:{false,true}){
            Verify(Part::Inside,hz,left,.44f,.165f,.11f,8.f,0.f);
            Verify(Part::Through,hz,left,.78f,.215f,.11f,14.f,0.f);
            Verify(Part::Sole,hz,left,.40f,.18f,.132f,6.8f,-3.85f);
            Verify(Part::Thigh,hz,left,.305f,.126f,.946f,10.3f,-2.35f);
            Verify(Part::Thigh,hz,left,.695f,.177f,.733f,14.13f,-3.02f,5.31f);
            Verify(Part::Thigh,hz,left,.505f,.252f,.964f,8.46f,-2.91f,3.45f);
            Verify(Part::Chest,hz,left,.255f,-.042f,1.291f,11.8f,-1.9f);
            Verify(Part::Turn,hz,left,.22f,.33f,1.278f,10.2f,-1.75f);
            Verify(Part::Intercept,hz,left,.716f,.353f,.11f,13.2f,0.f);
        }
        Season(hz,total);
    }
}
