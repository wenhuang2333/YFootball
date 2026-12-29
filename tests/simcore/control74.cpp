// Exercise the actual match clock, possession, restart and strike code without a viewport.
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
using namespace YSim;
using K=ESetPieceType;
using M=EMatchPhase;
using Stage=ERestartStage;
using Cmd=FPlayerInputCmd;
using World=FSimMatchWorld;

static void init(World& w,int d,bool manual=true)
{
    FSimMatchConfig cfg; cfg.RandomSeed=74; cfg.bHumanControlsHome=manual;
    w.Initialize(cfg,{},{},{},{});
    w.HomeAttackDir=d;w.SetupKickOff(0);
    w.Phase=M::LivePlay; w.RestartStage=Stage::None; w.SetPieceType=K::None;
    w.ClockRunning=true;
}
static void run(World& w,int n,Cmd c={})
{
    for(int i=0;i<n;++i) w.Step(SimFixedDt,c);
}
static void keeper(World& w,int d)
{
    init(w,d);
    auto& g=w.Players[0];
    g.Pos={-46.f*d,0,0};g.FacingYawRad=d>0?0:PI_F;
    w.Ball.OwnerIdx=w.Ball.LastTouchPlayerIdx=0;w.Ball.LastTouchTeam=0;
    w.Ball.Pos=g.ContactBall=g.Pos+Vec3(.32f*d,0,1.21f);
    w.KeeperControl(g);
}
static void restart(World& w,int d,int which,int team=0)
{
    init(w,d);
    float x=team?-d:d;
    switch(which)
    {
        case 0: w.ClockRunning=false;w.SetupKickOff(team);return;
        case 1: w.AwardSetPiece(K::CornerKick,team,{52.5f*x,34.f*d,BallRadius});break;
        case 2: w.AwardSetPiece(K::FreeKick,team,{28.f*x,1,BallRadius});break;
        case 3: w.AwardSetPiece(K::FreeKick,team,{26.f*x,6,BallRadius},false,Laws::Reason::BackPass);break;
        case 4: w.AwardSetPiece(K::FreeKick,team,{41.5f*x,0,BallRadius},true);break;
        case 5: w.AwardSetPiece(K::GoalKick,team,{-47.f*x,3,BallRadius});break;
        case 6: w.AwardSetPiece(K::ThrowIn,team,{7,34.f*d,BallRadius});break;
        case 7: w.StartShootout();w.Shootout.Series.First=team;w.PrepareShootoutKick();break;
    }
    for(int i=0;i<400 && w.RestartStage!=Stage::Ready;++i) run(w,1);
    assert(w.RestartStage==Stage::Ready && w.SetPieceTeam==team);
}
static void reproduce()
{
    World w;keeper(w,1); Cmd move;move.MoveY=1;
    run(w,60,move);
    printf("keeper y after one second of movement %.2f m\n",w.Players[0].Pos.Y);
    run(w,170);
    printf("keeper holding at 3.83 s: %d\n",w.Ball.OwnerIdx==0 && w.Players[0].HoldTime>0);
    for (int k=0;k<8;k++){
        restart(w,1,k);int ticks=0;
        while(ticks<300 && w.Phase!=M::LivePlay) {run(w,1);++ticks;}
        printf("restart %d entered live play without input: %d (%d ticks)\n",k,w.Phase==M::LivePlay,ticks);
    }
}
static Cmd release(int which)
{
    Cmd c;
    c.bShootPressed=which==4 || which==7;
    c.bPassPressed=!c.bShootPressed;
    c.MoveY=-.6f;c.ChargeRatio=.72f;
    return c;
}
static void expectLive(World& w)
{
    for(int t=0;t<300 && w.Phase!=M::LivePlay;++t) run(w,1);
    assert(w.Phase==M::LivePlay && w.Ball.OwnerIdx<0 && w.Ball.Vel.Len()>1);
}
static void restarts(int d,int k)
{
    World w;
    restart(w,d,k);
    const auto spot=w.Ball.Pos;
    const int i=w.InputOwner(),time=w.Clock().Ticks;
    assert(w.ChargeTarget()==i && i>=0 && i<11);
    const auto start=w.Players[i].Pos;
    Cmd c; c.MoveX=d;c.MoveY=.6f;c.bSprint=true;c.bSkillPressed=true;c.bSwitchPressed=true;
    run(w,200);
    run(w,50,c);
    c={};c.bCharging=true;c.ChargingAction=2;c.ChargeRatio=1;
    run(w,190,c);
    w.DiscardBufferedInput(); // focus loss / pause
    run(w,60);
    if (k==4 || k==7) run(w,1,release(1)); // pass is not a penalty shot
    assert(w.Clock().Ticks==time && w.AwaitingRestartInput());
    assert(w.ChargeTarget()==i && !w.Players[i].WindTicks && !w.Ref.Aimed);
    assert((start-w.Players[i].Pos).Len()<.001f && (spot-w.Ball.Pos).Len()<.001f);
    assert(!w.Players[i].StrikeSerial && !w.HomeShots);
    if (k!=5 && k!=6) run(w,900); // no release timeout on untimed restarts
    assert(w.AwaitingRestartInput());
    w.Step(.5f*SimFixedDt,release(k));
    w.Step(.5f*SimFixedDt,{});
    expectLive(w);
    assert(w.Ball.LastTouchPlayerIdx==i && w.QueuedOwner<0);
    if(k==4 || k==7) assert(w.Ref.Aimed && w.Ref.Power==.72f && w.Ref.Aim==-.6f);
    if(k==5 || k==6)
    {
        restart(w,d,k);
        for(int j=0;j<800 && w.SetPieceTeam==0;++j) run(w,1);
        assert(w.SetPieceTeam==1 && w.Ref.LastReason==Laws::Reason::Countdown);
        assert(w.SetPieceType==(k==5?K::CornerKick:K::ThrowIn));
        assert(!w.Players[i].StrikeSerial);
    }
    restart(w,d,k);
    run(w,1,release(k));
    run(w,2);
    w.DiscardBufferedInput();
    run(w,180);
    assert(w.AwaitingRestartInput() && !w.Ref.Aimed);
    w.SetHumanControl(false);expectLive(w);
    restart(w,d,k,1);expectLive(w); // opponent unaffected
    restart(w,d,k);w.SetHumanControl(false);
    run(w,60);
    run(w,180,c); // temporary human override holds a full charge
    assert(w.AwaitingRestartInput());
    run(w,1,release(k));expectLive(w);
    restart(w,d,k);w.SetHumanControl(false);
    for(int j=0;j<200 && w.PhaseTimer>.1f;++j)run(w,1);
    w.SetHumanControl(true);run(w,100);
    assert(w.AwaitingRestartInput());
    run(w,1,release(k));expectLive(w);
    printf("direction %d restart %d OK\n",d,k);
}
static void hands(int d)
{
    World w;
    keeper(w,d);
    auto& g=w.Players[0];
    const auto start=g.Pos;
    run(w,240);
    assert(w.Ball.OwnerIdx==0 && g.HoldTime>0 && !g.Distribution.Visible());
    assert((g.Pos-start).Len()<.001f && !g.WindTicks);
    Cmd move; move.MoveX=d; move.bSprint=true;
    run(w,200,move);
    assert(g.Pos.X*d>-37 && Laws::Box(w.Ball.Pos,-float(d)));
    auto stop=g.Pos;
    run(w,40);
    assert((stop-g.Pos).Len()<.001f && w.Ref.HoldSteps==480 && !g.WindTicks);
    run(w,1);
    assert(w.SetPieceType==K::CornerKick && w.SetPieceTeam==1 && w.Ref.LastReason==Laws::Reason::KeeperDelay);
    keeper(w,d);move.MoveX=0;move.MoveY=d;
    run(w,330,move);
    assert(g.Pos.Y*d>18.f && Laws::Box(w.Ball.Pos,-float(d)) && w.Ref.Holding==0);
    Cmd lob;lob.bLobPressed=true;
    run(w,1,lob);
    for(int t=0;t<90 && w.Ball.OwnerIdx==0;t++)run(w,1);
    assert(w.Ball.OwnerIdx<0 && w.Ball.LastTouchPlayerIdx==0 && w.Ball.Vel.Len()>4);
    keeper(w,d);
    g.HoldTime=0;w.Ball.Pos=g.Pos+Vec3(.3f*d,0,BallRadius);
    run(w,160);
    assert(w.Ball.OwnerIdx==0 && !g.WindTicks && !g.Distribution.Visible());
    run(w,20,move);
    assert(g.Pos.Y*d>.15f && w.Ball.OwnerIdx==0);
    keeper(w,d);
    w.Ball.OwnerIdx=-1;w.Ball.LastTouchPlayerIdx=13;w.Ball.LastTouchTeam=1;
    w.Ball.Pos=g.Pos+Vec3(.35f*d,0,.22f);g.HoldTime=0;
    run(w,1);
    assert(w.Ball.OwnerIdx==0 && g.ScoopTime>0);
    run(w,60,move);
    assert(g.Pos.Y*d>.5f && w.HumanControlledIdx==0);
    run(w,180);
    assert(w.Ball.OwnerIdx==0 && g.HoldTime>0 && !g.Distribution.Holding());
    w.SetHumanControl(false);
    for(int j=0;j<160 && w.Ball.OwnerIdx==0;++j)run(w,1);
    assert(w.Ball.OwnerIdx!=0);
    keeper(w,d);w.SetHumanControl(false);
    g.Distribution.Kind=EHandDelivery::Throw;
    g.Distribution.Chest=w.Ball.Pos;
    g.Distribution.Frame=g.Distribution.Marker()-1;
    w.SetHumanControl(true);run(w,60);
    assert(w.Ball.OwnerIdx==0 && !g.Distribution.Visible() && g.HoldTime>0);
    // After a real charge, a hand pass is released only at its contact marker.
    for (int gap:{10,20})
    {
        keeper(w,d);
        Cmd charge;charge.bCharging=true;charge.ChargingAction=0;charge.ChargeRatio=gap==10?.2f:.8f;
        run(w,170,charge);
        assert(w.Ref.Holding==0 && !g.Distribution.Holding() && !g.WindTicks);
        for (auto& mate:w.Players)
        {
            if (!mate.Index) continue;
            mate.Pos={float(d)*(mate.Team?32.f:-10.f),float(18+mate.Slot),0};
            mate.Vel={};
        }
        w.Players[2].Pos=g.Pos+Vec3(float(gap*d),0,0);
        Cmd pass;pass.bPassPressed=true;pass.ChargeRatio=charge.ChargeRatio;
        run(w,1,pass);
        const auto& hand=g.Distribution;
        assert(hand.Holding() && hand.Receiver==2 && hand.ManualPower==pass.ChargeRatio);
        assert(hand.Kind==(gap==10?EHandDelivery::Roll:EHandDelivery::Throw));
        for(int t=0;t<80 && !hand.Released;t++)
        {
            assert(w.Ball.OwnerIdx==0 && w.HomePasses==0);
            run(w,1);
        }
        assert(hand.Released && w.Ball.OwnerIdx<0 && w.HomePasses==1);
    }
    printf("direction %d goalkeeper OK\n",d);
}
static void controlChanges(int d)
{
    World w;
    // Returning to a player during their own strike should not erase it.
    restart(w,d,4);
    w.SetHumanControl(false);
    run(w,1,release(4));
    const int i=w.InputOwner();
    for(int t=0;t<120 && !w.Players[i].WindTicks;t++)run(w,1);
    assert(w.Players[i].WindTicks && w.Ref.Aimed);
    w.SetHumanControl(true);
    expectLive(w);
    // Conversely, stop a pending AI penalty before contact.
    restart(w,d,4);
    w.SetHumanControl(false);
    for(int t=0;t<220 && w.InputOwner()>=0 && !w.Players[w.InputOwner()].WindTicks;t++)run(w,1);
    assert(w.InputOwner()>=0 && w.Players[w.InputOwner()].WindTicks);
    w.SetHumanControl(true);
    run(w,200);
    assert(w.AwaitingRestartInput() && !w.HomeShots);
    run(w,1,release(4));expectLive(w);
    // Stationary first touch versus a high ball without a header command.
    for(bool high:{false,true})
    {
        init(w,d);
        auto& p=w.Players[9];
        p.Pos={31.f*d,0,0};w.HumanControlledIdx=9;
        w.Ball.OwnerIdx=-1;w.Ball.LastTouchTeam=0;w.Ball.LastTouchPlayerIdx=7;
        w.Ball.Pos=p.Pos+Vec3(0,.1f,high?2.1f:BallRadius);
        w.Ball.Vel={2.f*d,0,high?-1.1f:0.f};
        run(w,1);
        assert(!w.HomePasses && !w.HomeShots && !p.WindTicks && !p.AirLeapTimer);
        if(high)assert(w.Ball.OwnerIdx<0 && w.Ball.LastTouchPlayerIdx==7);
        else assert(w.Ball.OwnerIdx==9);
    }
    // Clear a charge between the whistle and the new taker's setup.
    init(w,d);w.Ball.OwnerIdx=9;
    const auto before=w.InputEpoch;
    w.AwardSetPiece(K::FreeKick,0,{20.f*d,0,BallRadius});
    assert(before!=w.InputEpoch && w.ChargeTarget()<0);
    while(w.RestartStage!=Stage::Ready)
    {
        assert(w.ChargeTarget()<0);
        run(w,1,release(2));
    }
    run(w,200);
    assert(w.AwaitingRestartInput());
}
int main()
{
    reproduce();
    for(int d:{1,-1})
    {
        hands(d);controlChanges(d);
        for(int k=0;k<8;k++)restarts(d,k);
    }
    puts("control74 OK");
}
