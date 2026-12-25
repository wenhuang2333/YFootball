#include "Match3D/PlayerKeeperStop.h"
#include <array>
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iostream>
int main(int argc,char** argv)
{
    assert(argc==2);
    std::ifstream file(argv[1]);
    std::array<float,41> row{};
    int cases=0,firsts=0,doubles=0,ext=0;
    FPlayerKeeperStop stop;
    for(;file>>row[0];){
        for(int i=1;i<41;++i)assert(file>>row[i]);
        auto v=[&](int i){return YSim::Vec3(row[i],row[i+1],row[i+2]);};
        auto t=int(row[1]);auto first=int(row[2]);
        YSim::FSimPlayer p;p.Profile.bIsGK=true;p.Profile.GKReach=83.f;p.Profile.HeightM=row[7];
        p.Pos=v(9);p.Vel=v(12);p.DiveTarget=v(15);p.AnimState=YSim::EActionAnim(int(row[30]));
        p.LowSave=row[31];p.FacingYawRad=row[32];p.DiveLead=row[33];p.AnimTimer=row[34];
        p.TouchCooldown=row[35];p.ReboundWindow=row[36];p.RecoverTime=row[37];p.HoldTime=row[38];p.ScoopTime=row[39];
        if(!t){stop={};++cases;}
        const auto before=stop;
        stop.Observe(p,row[27]==0,1.f/60.f,v(21),false,v(24));
        if(t==first){
            assert(stop.Marker && stop.Diving && stop.Touched && stop.Grasp()>.999f);
            assert(stop.Cradling==(row[27]==0));
            assert(stop.Side==row[5]);
            const auto span=std::abs(row[22]-p.Pos.Y);
            assert(std::abs(stop.Expected-span)<.02f);
            assert(!before.Diving || std::abs(before.Expected-span)<.025f);
            assert((span>.8f)==stop.Broad());
            printf("%d %d %d %.3f %+.3f %.3f\n",int(row[0]),t,int(stop.Form),span,span-before.Expected,stop.Lift);
            printf("depth %.3f, residual %.3f\n",stop.Depth,stop.Depth-before.Depth);
            assert(std::fabs(stop.Depth-before.Depth)<.025f);
            ++firsts;
            ext+=stop.Broad();
        }
        if(t<first)assert(!stop.Cradling && !stop.Touched);
        if(t>first && row[27]!=0)assert(!stop.Cradling);
        if(row[3]==t){assert(!stop.Diving && !stop.Cradling);++doubles;}
        if(t && before.Diving && stop.Diving)assert(before.Form==stop.Form);
    }
    printf("%d tracks, %d primary, %d long, %d retries\n",cases,firsts,ext,doubles);
    // When a render straddles the touch, show the previous contact, then
    // release it exactly once. Replaying at 24-120 Hz must not alter the ball.
    for(int rate:{24,30,60,120})for(float elapsed:{.0f,.011f,.024f}){
        FPlayerKeeperStop s;
        YSim::FSimPlayer p;p.Profile.bIsGK=true;p.AnimState=YSim::EActionAnim::GKDiveLeft;
        p.DiveLead=.2f;p.AnimTimer=.52f;p.DiveTarget={.32f,-1.4f,1.5f};
        const auto contact=p.DiveTarget;
        s.Observe(p,false,1.f/rate);
        YSim::Vec3 read=contact;
        assert(!s.Marker && !s.Show(read));
        auto physical=contact+YSim::Vec3(2.f,-12.f,4.f)*elapsed;
        p.TouchCooldown=.35f-elapsed;p.AnimTimer=.32f-elapsed;
        s.Observe(p,false,1.f/rate,physical,true);
        assert(s.Marker && s.Beat==0.f && s.Touched);
        read=physical;
        assert(s.Show(read) && (read-contact).Len()<.0001f);
        auto cancelled=s;
        cancelled.Observe(p,false,1.f/rate,physical,false);
        assert(!cancelled.Show(read));
        float previous=1.f;
        for(int i=0;i<=rate/7;++i){
            read=physical;p.AnimTimer-=1.f/rate;
            s.Observe(p,false,1.f/rate,physical,true);
            assert(!s.Marker);
            const bool pending=s.Show(read);
            assert(i<rate*.10f || !pending);
            assert((read-physical).Len()<=previous+.00001f);
            previous=(read-physical).Len();
        }
        assert(previous<.0001f && (p.DiveTarget-contact).Len()==0.f);
    }
    for(int rate:{24,30,60,120}){
        float turn=-63.f;
        for(int i=0;i<rate/2;++i){
            const auto advance=FPlayerKeeperStop::RecoveryTurn(.46f-i/float(rate),turn,1.f/rate);
            assert(std::abs(advance)<=321.f/rate+.0001f && advance<=0);
            turn-=advance;
        }
        assert(std::abs(turn)<.01f);
    }
    assert(cases==firsts);
}
