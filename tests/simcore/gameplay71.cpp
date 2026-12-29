// Run without graphics, assets, accounts or network.
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include "Data/ClubEconomy.h"
#define private public
#include "SimCore/SimMatchCore.h"
#undef private
#include "SimCore/SimMatchCore.cpp"
using namespace YSim;

static float contact(int dir,bool shoot,float power,float y)
{
    FSimMatchWorld w;
    FSimMatchConfig cfg;
    cfg.RandomSeed=71; cfg.bHumanControlsHome=true;
    w.Initialize(cfg,{},{},{},{});
    w.Phase=EMatchPhase::LivePlay;
    w.RestartStage=ERestartStage::None;
    w.SetPieceType=ESetPieceType::None;
    w.HomeAttackDir=dir;
    for(auto& p:w.Players)
    {
        p.Pos={p.Team?-30.f:-18.f,24.f,0};
        p.DecisionTimer=2;
        p.Vel={};
    }
    w.HumanControlledIdx=9;
    auto& p=w.Players[9];
    p.Pos={35.f*dir,0,0};
    p.FacingYawRad=dir==1?0:PI_F;
    w.Ball.OwnerIdx=-1;w.Ball.LastTouchTeam=0;w.Ball.LastTouchPlayerIdx=8;
    w.Ball.Pos={35.f*dir,.15f,2.12f};w.Ball.Vel={3.f*dir,0,-1.8f};
    FPlayerInputCmd cmd;
    cmd.bCharging=true;cmd.ChargingAction=shoot?2:0;
    cmd.ChargeRatio=power;cmd.MoveX=dir;cmd.MoveY=y;
    for (int i=0;i<18;++i) w.ReadControls(cmd);
    assert(w.HeaderInput.Owner==9 && w.HeaderInput.Timing(9)>.1f);
    cmd.bCharging=false;cmd.bShootPressed=shoot;cmd.bPassPressed=!shoot;
    w.ReadControls(cmd);
    w.ReadControls({});
    assert(w.HeaderInput.Cmd.ChargeRatio==power);
    w.StepAllPlayers(SimFixedDt,{});
    assert(p.AnimState==EActionAnim::Header && w.HeaderInput.Owner<0);
    assert(w.HomeShots==int(shoot));
    assert(w.Ball.Vel.X*dir>0 && w.Ball.Vel.Y*y>0);
    return w.Ball.Vel.Len();
}
int main()
{
    for(int d:{1,-1}) for(bool shot:{false,true})
    {
        float slow=contact(d,shot,.1f,-1);
        float fast=contact(d,shot,.98f,1);
        printf("dir %d, %s %.2f -> %.2f\n",d,shot?"header shot":"header pass",slow,fast);
        assert(slow<fast);
    }
    FSimMatchWorld w;
    w.Initialize({},{},{},{},{});
    for(int i:{9,6,2,0})
    {
        auto& p=w.Players[i];
        auto& s=p.Profile;
        s.Finishing=s.ShortPass=s.Tackling=s.GKReflexes=100;
        p.Stamina=50;
        for(int n=0;n<2000;++n) p.ApplyFatigue();
        assert(std::abs(s.Finishing-(i==9?84:93))<.001f);
        assert(std::abs(s.ShortPass-(i==6?84:93))<.001f);
        assert(std::abs(s.Tackling-(i==2?84:93))<.001f);
        assert(std::abs(s.GKReflexes-(i==0?84:93))<.001f);
        p.Stamina=100;p.ApplyFatigue();assert(s.Finishing==100);
    }
    auto& starter=w.Players[9];
    starter.Profile.Id=9;
    starter.Profile.EnglishName="Morgan";
    starter.Stamina=10;
    starter.ApplyFatigue();
    FSimPlayerProfile sub;
    sub.EnglishName="Taylor";
    sub.Id=23;
    sub.Finishing=90.f;
    std::string error;
    assert(w.QueueHomeSubstitution(9,sub,100,15,error));
    assert(w.ApplyPendingHomeSubs()==1);
    assert(w.CompletedSubEvents.back().OutEnglish=="Morgan" && w.CompletedSubEvents.back().InEnglish=="Taylor");
    starter.ApplyFatigue();
    assert(starter.Profile.Finishing==90.f);
    w.HomeGoals=4;w.AwayGoals=1;
    w.Forfeit(); w.Forfeit();
    assert(w.HomeGoals==0 && w.AwayGoals==3 && w.Forfeited && w.Phase==EMatchPhase::FullTime);
    using namespace ClubEconomy;
    auto g=Forecast(8000,24,42,342,0);
    assert(g.Crowd()==7040 && Forecast(8000,24,42,342,8).Crowd()>g.Crowd());
    assert(Forecast(8000,24,0,0,0).Count[1]==0 && Forecast(8000,10,1,1,12).Crowd()<=8000);
    for(int i=0;i<6;i++) for(int months:{3,12,36})
    {
        const int low=Opening(i,months),max=MaxAsk(i,months),cap=Ceiling(i,months,31);
        assert(cap>=low && cap<=max && Counter(low,max,cap)<=cap && Counter(low,low,cap)==low);
    }
    for(int n:{120000,360000,800000})
    {
        int left=n;
        for(int k=0;k<12;++k){assert(left>0);left-=PrincipalDue(n,left);}
        assert(!left);
    }
    puts("gameplay71 OK");
}
