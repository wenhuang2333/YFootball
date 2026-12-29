// Standalone deterministic fixtures, using the gameplay code and no renderer.
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#define private public
#include "SimCore/SimMatchCore.h"
#undef private
#include "SimCore/SimMatchCore.cpp"
#include "SimCore/PeriodPresentation.h"
using namespace YSim;

static void field(FSimMatchWorld& w,int dir=1)
{
    FSimMatchConfig c;
    c.bHumanControlsHome=false;
    c.RandomSeed=70;
    w.Initialize(c,{},{},{},{});
    w.Phase=EMatchPhase::LivePlay;
    w.RestartStage=ERestartStage::None;
    w.SetPieceType=ESetPieceType::None;
    w.HomeAttackDir=dir;
    for (auto& p:w.Players)
    {
        p.Pos={dir*(p.Team?41.f:-41.f),float(2*p.Slot+7),0};
        p.Vel={};
        p.DecisionTimer=2.f;
    }
    auto& p=w.Players[9];
    p.Pos={0,0,0}; p.FacingYawRad=dir==1?0:PI_F;
    w.Ball.OwnerIdx=9; w.Ball.Pos={.39f*dir,0,BallRadius};
    w.Players[8].Pos={dir*8.f,0,0};
    w.Players[7].Pos={dir*27.f,0,0};
    w.Players[6].Pos={dir*-8.f,0,0};
}
static float strike(float power,float stat,bool shot)
{
    FSimMatchWorld w; field(w);
    auto& p=w.Players[9];
    p.Profile.FootPower=p.Profile.ShotPower=stat;
    if (shot) w.ExecuteShot(p,{1,0,0},power,0);
    else w.ExecutePass(p,{1,0,0},false,false,power,0);
    return p.ExitVelocity.Len2D();
}
static float trap(float pace)
{
    FSimMatchWorld w; field(w);
    w.SetHumanControl(true);
    w.Ball.OwnerIdx=-1;
    w.Ball.Pos={26.8f,0,BallRadius};
    w.Ball.Vel={pace,0,0};
    w.Ball.LastTouchTeam=0; w.Ball.LastTouchPlayerIdx=9;
    w.ActivePass.bActive=true; w.ActivePass.Team=0;
    w.StepAllPlayers(SimFixedDt,{});
    assert(w.Ball.OwnerIdx==7);
    return w.Players[7].SettleTime;
}
static float hand(float charge)
{
    FSimMatchWorld w; field(w);
    auto& g=w.Players[0];
    g.Pos={-46,0,0}; g.FacingYawRad=0;
    w.Ball.Pos=g.ContactBall={-45.7f,0,1.25f};
    w.Players[8].Pos={-26,0,0};
    w.Ball.OwnerIdx=w.Ref.Holding=0;
    g.ControlDuration=1.8f; g.HoldTime=.5f;
    FPlayerInputCmd pass; pass.bPassPressed=true; pass.ChargeRatio=charge;
    w.ReadControls(pass);
    w.UpdateGoalkeeperAI(g,SimFixedDt,w.GetDifficultyParams(3),false);
    assert(g.Distribution.Holding() && g.Distribution.ManualPower==charge);
    for (int i=0;i<75 && g.Distribution.Holding();++i) w.AdvanceHandDelivery(g,0);
    assert(g.Distribution.Released && w.Ball.OwnerIdx<0);
    return w.Ball.Vel.Len2D();
}
int main()
{
    for (int dir:{1,-1})
    {
        FSimMatchWorld w; field(w,dir);
        auto& p=w.Players[9];
        FPlayerInputCmd key;
        key.MoveX=-float(dir);
        const Vec3 aim=FacingAim(p,key);
        assert(aim.X*dir>.95f);
        for (int mode:{0,1,2})
        {
            float score;
            assert(w.FindBestPassTarget(p,aim,mode==1,score,.12f,mode==2)==8);
            assert(w.FindBestPassTarget(p,aim,mode==1,score,.95f,mode==2)==7);
        }
        assert(w.HandTarget(p,aim,.05f,false)==8 && w.HandTarget(p,aim,1.f,false)==7);
        key={}; key.bCharging=true;
        w.Step(SimFixedDt,key);
        assert(w.ControlsPlayer() && !w.Config.bHumanControlsHome && w.HumanControlledIdx==9);
        key={}; key.bPassPressed=true; key.ChargeRatio=.95f;
        w.Step(SimFixedDt,key);
        assert(w.AI.Team[0].Receiver==7 && p.ExitVelocity.X*dir>15);
        for(int i=0;i<8;i++) w.Step(SimFixedDt,{});
        assert(!w.ControlsPlayer());
        for (int i=0;i<160 && (w.Ball.OwnerIdx<0 || w.Ball.OwnerIdx==9);++i) w.Step(SimFixedDt,{});
        assert(w.Ball.OwnerIdx==7);
    }
    for (float power:{.1f,.95f}) for (bool manual:{true,false})
    {
        FSimMatchWorld game; field(game); game.SetHumanControl(manual);
        FPlayerInputCmd cmd; cmd.bPassPressed=true; cmd.ChargeRatio=power;
        game.Step(SimFixedDt,cmd);
        for (int i=0;i<180 && (game.Ball.OwnerIdx<0 || game.Ball.OwnerIdx==9);++i) game.Step(SimFixedDt,{});
        assert(game.Ball.OwnerIdx==(power>.5f?7:8));
    }
    {
        FSimMatchWorld game; field(game);
        auto& owner=game.Players[9];
        owner.WindTicks=owner.WindLength=18;
        FPlayerInputCmd cmd; cmd.bCharging=true;
        game.Step(SimFixedDt,cmd);
        assert(!owner.WindTicks && game.ControlsPlayer());
        game.DiscardBufferedInput();
        assert(!game.ControlsPlayer());
    }
    for(bool shot:{false,true})
    {
        const float soft=strike(.1f,70,shot), hard=strike(.95f,70,shot);
        assert(hard>soft && strike(.5f,95,shot)>strike(.5f,40,shot));
        printf("%s %.2f -> %.2f m/s\n",shot?"shot":"pass",soft,hard);
    }
    assert(trap(17)>trap(7));
    const float slow=hand(.2f),fast=hand(.9f);
    printf("keeper %.2f -> %.2f m/s\n",slow,fast);
    assert(fast>slow);
    FSimMatchWorld w; field(w);
    w.SetHumanControl(true);
    auto& p=w.Players[9];
    w.Ball.Vel={1,0,0};
    w.UpdateHumanPlayer(p,SimFixedDt,{});
    assert(w.Ball.Vel.X<.25f);
    FPlayerInputCmd move; move.MoveX=1;
    w.Step(.005f,move); w.Step(.012f,{});
    assert(w.MoveTicks==1 && p.Vel.X>0);
    w.Step(SimFixedDt,{});
    assert(!w.MoveTicks);
    for(int i=0;i<21;++i) w.Step(SimFixedDt,move);
    assert(w.MoveTicks>15 && w.Ball.OwnerIdx==9 && p.Vel.X>2.f);
    double deadline=0.;
    assert(BreakTicks(deadline,423.)==3600 && BreakTicks(deadline,482.)==60);
    assert(BreakTicks(deadline,483.2)==0);
    w.Half=1; w.Phase=EMatchPhase::HalfTime; w.IntervalTicks=0;
    w.ResumeSecondHalf();
    assert(w.Half==2 && w.Phase==EMatchPhase::KickOffWait);
    puts("gameplay70 OK");
}
