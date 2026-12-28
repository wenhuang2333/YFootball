// Deterministic field problems. No animation, scripted outcomes or frame-rate assumptions.
// Like the contact fixtures, this translation unit can inspect the solver at a tick boundary.
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <limits>
#include <string>
#include <vector>
#define private public
#include "SimCore/SimMatchCore.h"
#undef private
#include "SimCore/SimMatchCore.cpp"
#include "SimCore/Lineup.h"
#include "Fixtures.h"

using namespace YSim;
namespace {
int checks=0,failed=0;
#define CHECK(x) do { ++checks; if(!(x)){++failed;std::fprintf(stderr,"FAIL line %d  %s\n",__LINE__,#x);} }while(0)
Squads teams;

FSimMatchWorld full(unsigned seed=2027,int board=433)
{
    FSimMatchWorld w;
    FSimMatchConfig c;
    c.RandomSeed=seed;
    start(w,c,teams.at({board,100}),teams.at({433,101}));
    w.Phase=EMatchPhase::LivePlay;
    w.SetPieceType=ESetPieceType::None;
    return w;
}
FSimPlayer& place(FSimMatchWorld& w,int i,float x,float y)
{
    auto& p=w.Players[i];
    p.bSentOff=false;
    p.Pos={x*w.HomeAttackDir,y*w.HomeAttackDir,0};
    p.FacingYawRad=((i<11)==(w.HomeAttackDir>0))?0.f:PI_F;
    return p;
}
void own(FSimMatchWorld& w,int i)
{
    w.Ball.OwnerIdx=w.Ball.LastTouchPlayerIdx=i;
    w.Ball.LastTouchTeam=i/11;
    w.Ball.Pos=w.Players[i].Pos;
    w.Ball.Pos.Z=BallRadius;
    w.Ball.Vel={};
    w.AI.ShapeIn=0;
    w.PlanTeams(0);
}
FSimMatchWorld isolated(int dir=1,unsigned seed=2027)
{
    auto w=full(seed);
    w.HomeAttackDir=dir;
    for(auto& p:w.Players)p.bSentOff=true;
    place(w,11,50,0);
    return w;
}
FBallChoice choose(FSimMatchWorld& w,int i,int difficulty=2)
{
    return w.ReadPlay(w.Players[i],w.GetDifficultyParams(difficulty));
}
void corridor()
{
    // doc/32 B01. Only one defender is displaced between paired trials.
    int frequency[2]{};
    float safety[2]{};
    for(int blocked=0;blocked<2;++blocked)for(int k=0;k<128;++k){
        auto w=isolated(1,317u+131071u*k);
        place(w,8,25,18);
        place(w,9,36,16);
        place(w,6,28,6);
        place(w,12,31,blocked?17:21);
        place(w,13,37,9);
        own(w,8);
        safety[blocked]=Tactics::Lane(w,0,w.Ball.Pos,w.Players[9].Pos,.8f,.17f,false);
        frequency[blocked]+=choose(w,8).Receiver==9;
    }
    printf("B01 corridor %.2f -> %.2f, passes to closed lane %d -> %d / 128\n",
        safety[0],safety[1],frequency[0],frequency[1]);
    CHECK(safety[0]>safety[1]+.45f);
    CHECK(frequency[0]>frequency[1]+15);
}
void box()
{
    for(int dir:{1,-1}){
        auto w=isolated(dir);
        place(w,8,40,20);
        place(w,6,35,0);
        place(w,9,46,3);
        place(w,10,36,-12);
        place(w,1,29,21);
        place(w,2,3,4);
        place(w,3,2,-8);
        place(w,5,22,6);
        place(w,13,46.7f,3);
        place(w,12,42,18);
        own(w,8);
        const auto& a=w.GetTacticalState();
        auto c=choose(w,8,5);
        printf("B03 direction %+d, choice %d to %d, target %.1f %.1f\n",dir,int(c.Action),c.Receiver,c.Target.X,c.Target.Y);
        CHECK(c.Action==EChoice::Cutback && c.Receiver==6);
        int count[int(ETask::BetweenLines)+1]={};
        for(int i=1;i<11;++i)if(!w.Players[i].bSentOff)++count[int(a.Orders[i].Job)];
        CHECK(count[int(ETask::NearPost)]==1 && count[int(ETask::FarPost)]==1);
        CHECK(count[int(ETask::Guard)]>=3 && count[int(ETask::Cutback)]==1);
        CHECK(a.Orders[2].Target.X*dir<16 && a.Orders[3].Target.X*dir<16);
        place(w,12,38,18);
        own(w,12);
        auto& def=a.Team[0];
        CHECK(def.Presser>0 && def.Cover>0 && def.Presser!=def.Cover);
        CHECK(a.Orders[def.Presser].Job==ETask::Press && a.Orders[def.Cover].Job==ETask::Cover);
        CHECK(def.Phase==ETeamPhase::CounterPress);
        for(int i=0;i<40;++i)w.PlanTeams(.1f);
        CHECK(def.Phase==ETeamPhase::Block);
    }
}
void finish()
{
    auto w=isolated();
    place(w,9,41,0);
    place(w,11,50,2);
    own(w,9);
    auto left=choose(w,9);
    place(w,11,50,-2);
    auto right=choose(w,9);
    printf("finish: keeper moves, aim %.2f -> %.2f\n",left.Target.Y,right.Target.Y);
    CHECK(left.Action==EChoice::Shoot && right.Action==EChoice::Shoot);
    CHECK(left.Target.Y<0 && right.Target.Y>0);
    place(w,13,44,0);
    place(w,14,44,-.9f);
    place(w,15,44,.9f);
    place(w,8,42,7);
    own(w,9);
    auto covered=choose(w,9);
    printf("finish: covered, action %d to %d\n",int(covered.Action),covered.Receiver);
    CHECK(covered.Action!=EChoice::Shoot);
}
void reading()
{
    auto w=isolated();
    auto& p=place(w,7,-7,-18);
    place(w,8,16,17);
    place(w,12,-5,-17);
    place(w,13,27,-9);
    p.Profile.Traits={};
    p.Profile.Traits.LongBall=true;
    p.Profile.Vision=42;
    own(w,7);
    auto old=choose(w,7,5);
    w.BeginReception(p,true);
    const float slow=p.DecisionTimer;
    p.Profile.Vision=99;
    auto vision=choose(w,7,5);
    w.BeginReception(p,true);
    const float quick=p.DecisionTimer;
    p.Profile.Traits.OneTouch=true;
    w.BeginReception(p,true);
    const float touch=p.DecisionTimer;
    w.BeginReception(p,false);
    printf("read: vision action %d -> %d, first decision %.3f -> %.3f -> %.3f s\n",
            int(old.Action),int(vision.Action),slow,quick,touch);
    CHECK(old.Receiver<0 && vision.Action==EChoice::Switch);
    CHECK(quick<slow && touch<quick && p.DecisionTimer>quick);
    p.Profile.ProficiencyMul=.75f;p.Stamina=19;
    w.BeginReception(p,true);
    CHECK(p.DecisionTimer>touch);
}
void offside()
{
    for(int dir:{-1,1})for(float gap:{-.10f,0.f,.10f}){
        auto w=isolated(dir);
        auto& p=place(w,6,20,0);
        place(w,9,35+gap,4);
        place(w,8,41,11); // deliberately offside but uninvolved
        place(w,12,35,-7);
        own(w,6);
        w.OnPassReleased(p,{12.f*dir,0,0},false);
        place(w,9,35-gap,4); // crossing after contact cannot rewrite the judgement
        w.RecordTouch(9);
        CHECK((w.TeamStats[0].Offsides==1)==(gap>0));
        CHECK(w.TeamStats[0].PassesCompleted==(gap<=0));
        if(gap>0)CHECK(w.Phase==EMatchPhase::SetPiece && w.SetPieceTeam==1);
        for(auto restart:{ESetPieceType::GoalKick,ESetPieceType::ThrowIn,ESetPieceType::CornerKick}){
            auto t=isolated(dir);
            place(t,6,21,4);place(t,9,42,2);place(t,13,23,6);own(t,6);
            t.OnPassReleased(t.Players[6],{},false,restart);
            t.RecordTouch(9);
            CHECK(!t.TeamStats[0].Offsides && t.TeamStats[0].PassesCompleted==1);
        }
    }
    puts("C01 +/- 10 cm, level and three exempt restarts in both directions");
}
void deflections()
{
    for(int dir:{-1,1})for(int kind=0;kind<3;++kind){
        auto w=isolated(dir);
        auto& p=place(w,7,30,5);
        place(w,9,42,3);
        place(w,13,39,1);
        own(w,7);
        if(kind==2)w.OnShotReleased(p,{28.f*dir,0,.7f},false);
        else w.OnPassReleased(p,{18.f*dir,0,0},false);
        w.RecordTouch(kind==2?11:13,kind==1);
        w.RecordTouch(9);
        CHECK((w.TeamStats[0].Offsides==1)==(kind!=1));
        CHECK(w.TeamStats[0].PassesCompleted==0 && w.TeamStats[1].Interceptions==(kind==1));
    }
    auto w=isolated();
    place(w,6,23,0);
    place(w,9,18,0);
    place(w,13,17,5);
    own(w,6);
    w.OnPassReleased(w.Players[6],{-8,0,0},false);
    w.RecordTouch(9);
    CHECK(w.TeamStats[0].PassesCompleted==1 && !w.TeamStats[0].Offsides);
    w.OnPassReleased(w.Players[9],{12,0,0},false);
    w.RecordTouch(9);
    CHECK(!w.ActivePass.bActive && w.TeamStats[0].PassesCompleted==1);
    puts("C01 deflection, deliberate control, save, backward pass and self-recovery");
}
void human()
{
    auto w=isolated();
    place(w,6,0,0);
    place(w,7,13,0);
    place(w,9,-12,0);
    place(w,12,29,0);
    own(w,6);
    w.SetHumanControl(true);
    FPlayerInputCmd cmd;
    cmd.MoveX=-1;cmd.bPassPressed=true;
    w.Step(.5f*SimFixedDt,cmd);
    CHECK(w.Players[6].WindTicks==0);
    w.Step(.5f*SimFixedDt,{});
    CHECK(w.Players[6].WindTicks>0 && w.AI.Team[0].Receiver==9);
    for(int i=0;i<20 && w.Ball.OwnerIdx==6;++i)w.Step(SimFixedDt,{});
    CHECK(w.Ball.Vel.X<0 && w.HomePasses==1 && w.HumanControlledIdx==6);
    w.SetHumanControl(false);
    CHECK(w.AI.Team[0].Receiver==9);
    auto d=isolated();
    place(d,6,7,0);place(d,7,-13,0); // isolate manual choice from an automatic switch on winning possession
    place(d,15,0,0);
    own(d,15);
    d.SetHumanControl(true);
    d.HumanControlledIdx=6;
    cmd={};cmd.bSwitchPressed=true;
    d.Step(3*SimFixedDt,cmd);
    CHECK(d.HumanControlledIdx==7);
    for(int k=0;k<14;++k)d.Step(SimFixedDt,{});
    CHECK(d.HumanControlledIdx==7);
    auto race=isolated();
    place(race,5,-2.f,0);
    place(race,8,10.f,0);
    race.Ball.Pos={0,0,BallRadius};race.Ball.Vel={10.f,0,0};
    race.PlanTeams(0);
    race.HumanControlledIdx=5;
    race.SetHumanControl(true);
    CHECK(race.HumanControlledIdx==8 && race.AI.Team[0].Chaser==8);
    race.AutoSwitchHumanPlayer(true);
    race.AutoSwitchHumanPlayer(false);
    CHECK(race.HumanControlledIdx==5 && race.AI.ManualLock>0);
    puts("manual direction, single switch over 3 ticks, a tap between 120 Hz frames, selection by arrival");
}
void goalkeeper()
{
    auto w=isolated();
    auto& g=place(w,0,-48,0);
    auto& p=place(w,2,-31,0);
    place(w,3,-32,-18);
    place(w,14,-25,15);
    own(w,2);
    w.DeliverChoice(p,{EChoice::Layoff,0,{-48,0,0},1,1,.75f},0);
    for(int k=0;k<160 && w.Ball.OwnerIdx!=0;++k)w.Step(SimFixedDt,{});
    CHECK(w.Ball.OwnerIdx==0 && g.HoldTime==0 && w.TeamStats[0].PassesCompleted==1);
    CHECK(g.AnimState!=EActionAnim::GKDiveLeft && g.AnimState!=EActionAnim::GKDiveRight);
    for(int k=0;k<80 && w.Ball.OwnerIdx==0;++k)w.Step(SimFixedDt,{});
    CHECK(w.Ball.Vel.X>0 && w.HomePasses==2 && w.HomeShots==0);
    auto t=isolated();
    auto& keeper=place(t,0,-48,0);
    place(t,2,-39,8);place(t,3,-39,-8);
    place(t,13,-12,11);
    own(t,0);
    auto calm=choose(t,0);
    place(t,14,-46,0);
    place(t,15,-39,8);place(t,16,-39,-8);
    own(t,0);
    auto trapped=choose(t,0);
    CHECK(calm.Receiver>=0 && !calm.Lofted());
    CHECK(trapped.Action==EChoice::Clear && trapped.Target.X>keeper.Pos.X+27);
    puts("back-pass to feet, distribution under pressure and secure outlet");
}
void handOver()
{
    for (int dir : {-1,1}) {
        auto w=isolated(dir);
        place(w,8,3,4);
        place(w,15,4.5f,4);
        place(w,18,1.5f,4);
        own(w,8);
        w.Players[8].BraceTime=.44f;
        w.Players[8].ImpactLoad=.8f;
        for (int side : {-1,1,-1}) {
            const int near=side<0 ? 18 : 15;
            const int far=side<0 ? 15 : 18;
            w.Ball.Pos=w.Players[8].Pos+Vec3(.8f*dir*side,0,BallRadius);
            w.PlanTeams(SimFixedDt);
            auto& r=w.AI.Control;
            const auto& def=w.AI.Team[1];
            CHECK(r.Contested && r.Claim[1].Player==near && def.Presser==near);
            CHECK(def.Second==far && def.Cover==far && def.Second!=r.Claim[1].Player);
            CHECK(w.AI.Turnovers==0 && w.AI.Possession==0 && w.Ball.OwnerIdx==8);
        }
    }
    puts("same duel, nearest challenger changes twice, cover hands over, no phantom turnover");
}
void releaseAndRead()
{
    for(int dir:{-1,1}){
        for(int team:{0,1}){
            auto w=isolated(dir);
            int k=team*11, j=(1-team)*11, sign=team?-1:1;
            auto& g=place(w,k,-51*sign,0);
            place(w,j,51*sign,0);
            place(w,k+2,-38*sign,11*sign);
            place(w,k+3,-38*sign,-11*sign);
            place(w,k+5,-29*sign,0);
            auto& attacker=place(w,j+9,-49*sign,0);
            attacker.Vel={-2.f*dir*sign,0,0};
            g.HoldTime=1.15f;
            own(w,k);
            g.ContactBall=w.Ball.Pos;
            CHECK(w.AI.Control.Kind==EBallSituation::KeeperHands);
            CHECK(w.AI.Orders[k+2].Target.X*dir*sign>=-41 && w.AI.Orders[k+3].Target.X*dir*sign>=-41);
            CHECK(w.AI.Team[1-team].Presser==j+9 && (w.AI.Orders[j+9].Target-g.Pos).Len2D()>4.f);
#if __has_include("SimCore/KeeperHandTrack.h")
            // Play the same catch twice. A throw keeps possession through
            // the backswing, while a kick needs a drop and a foot wind-up.
            auto throwPlay=w;
            auto& thrower=throwPlay.Players[k];
            const auto& hand=thrower.Distribution;
            bool prepared=false, secure=true;
            for(int step=0;step<130 && !hand.Released;++step){
                throwPlay.Step(SimFixedDt,{});
                if(hand.Released)break;
                prepared |= hand.Holding() && hand.Frame==hand.Marker()-1;
                const auto& control=throwPlay.AI.Control;
                secure &= throwPlay.Ball.OwnerIdx==k && thrower.HoldTime>0 &&
                    control.Kind==EBallSituation::KeeperHands && control.Stable && !control.Contested &&
                    !throwPlay.ActivePass.bActive && throwPlay.TeamStats[team].PassesAttempted==0;
            }
            CHECK(prepared && secure && hand.Contact() && thrower.WindTicks==0);
            CHECK(thrower.HoldTime==0 && throwPlay.AI.Control.Kind!=EBallSituation::KeeperHands &&
                throwPlay.AI.Control.Holder<0 && throwPlay.Ball.OwnerIdx<0 && throwPlay.Ball.LastTouchPlayerIdx==k);
            CHECK((hand.Receiver==k+2 || hand.Receiver==k+3) && throwPlay.AI.Team[team].Receiver==hand.Receiver);
            CHECK(throwPlay.ActivePass.bActive && throwPlay.Ball.Vel.X*dir*sign>4.f &&
                throwPlay.TeamStats[team].PassesAttempted==1);
            // The original kick scenario starts from a declined hand outlet.
            g.Distribution.Declined=true;
#endif
            bool guarded=true, dropped=false, delivered=false;
            for(int step=0;step<130;++step){
                w.Step(SimFixedDt,{});
                if(g.HoldTime>0){
                    guarded &= w.Ball.OwnerIdx==k && w.AI.Control.Stable && !w.AI.Control.Contested;
                }else if(!dropped){
                    dropped=true;
                    CHECK(g.WindTicks>0 && w.AI.Control.Kind!=EBallSituation::KeeperHands);
                    auto c=w.AI.Choices[k];
                    printf("Keeper %+d %d outlet %d action %d safety %.3f angle %.1f %.1f defender %.1f %.1f GK %.1f %.1f\n",dir,team,c.Receiver,int(c.Action),c.Safety,c.Target.X,c.Target.Y,attacker.Pos.X,attacker.Pos.Y,g.Pos.X,g.Pos.Y);
                    CHECK(w.AI.Team[team].Receiver==k+2 || w.AI.Team[team].Receiver==k+3);
                }
                if(w.Ball.OwnerIdx<0 && w.Ball.LastTouchPlayerIdx==k){
                    delivered=true;
                    CHECK(w.ActivePass.bActive && w.Ball.Vel.X*dir*sign>4.f && w.AI.Control.Holder<0);
                    break;
                }
            }
            CHECK(guarded && dropped && delivered && w.TeamStats[team].PassesAttempted==1);
        }
        auto watch=[dir](int skill,bool screen){
            auto w=isolated(dir);
            auto& shooter=place(w,9,35,0);
            auto& keeper=place(w,11,50,0);
            keeper.Profile.GKAwareness=keeper.Profile.GKReflexes=float(skill);
            if(screen)place(w,13,42,0);
            own(w,9);
            w.Ball.OwnerIdx=-1;
            w.Ball.Vel={27.f*dir,4.3f*dir,3.f};
            w.OnShotReleased(shooter,w.Ball.Vel,false);
            const float delay=w.PendingShot.KeeperReadSec;
            w.UpdateGoalkeeperAI(keeper,SimFixedDt,w.GetDifficultyParams(2));
            CHECK(keeper.Pos.Y==0);
            w.PendingShot.KeeperReadSec=0;
            w.UpdateGoalkeeperAI(keeper,SimFixedDt,w.GetDifficultyParams(2));
            CHECK(keeper.Pos.Y*dir>0);
            return delay;
        };
        float clear=watch(72,false),blocked=watch(72,true);
        CHECK(clear>watch(95,false) && blocked>clear && blocked<watch(40,true));
        printf("keeper read %+d clear %.3f screened %.3f s, secure catch, split centre backs, screened outlet\n",
               dir,clear,blocked);
    }
}
void breakLines()
{
    for(int dir:{-1,1}){
        auto w=isolated(dir);
        place(w,5,-12,0);
        place(w,6,-4,6);place(w,7,-3,-6);
        place(w,9,14,1);
        place(w,13,17,2);place(w,17,-6,0);
        own(w,5);
        const int link=w.AI.Team[0].Link;
        CHECK(link==6 || link==7);
        if(link>=0){
            const auto& job=w.AI.Orders[link];
            CHECK(job.Job==ETask::BetweenLines && job.Target.X*dir>-6 && std::abs(job.Target.Y)>3);
            CHECK(w.AI.Orders[9].Target.X*dir>job.Target.X*dir);
            const Vec3 offer=job.Target;
            w.PlanTeams(.12f);
            place(w,5,-11.95f,.04f);
            own(w,5);
            CHECK(w.AI.Team[0].Link==link && (job.Target-offer).Len2D()<.5f);
            auto& blocker=w.Players[17];
            blocker.Pos=(w.Ball.Pos+job.Target)*.5f;
            const auto old=job.Target;
            w.PlanTeams(.01f);
            w.AI.ShapeIn=0;w.PlanTeams(0);
            const int other=w.AI.Team[0].Link;
            CHECK(other>=0 && (w.AI.Orders[other].Target-old).Len2D()>3);
        }
        auto q=isolated(dir);
        place(q,9,28,0);place(q,11,51,0);own(q,9);
        auto through=choose(q,9,6);
        printf("Drive %+d %d score %.3f safety %.3f x %.1f %.1f\n",dir,int(through.Action),through.Score,through.Safety,through.Target.X,through.Target.Y);
        CHECK(through.Action==EChoice::Carry && through.Target.X*dir>31.f && through.Power>.85f);
        place(q,9,41,0);own(q,9);
        CHECK(choose(q,9,6).Action==EChoice::Shoot);
    }
    puts("central offer moves across the marker, forward carries in open space, finishes in the box");
}
void transition()
{
    auto w=full();
    auto& p=place(w,7,0,0);
    place(w,9,22,4);
    auto& a=w.AI;
    own(w,7);
    const float balanced=a.Team[0].Risk;
    w.MatchMinutes=88;
    w.AwayGoals=1;
    own(w,7);
    CHECK(a.Team[0].Risk>balanced+.5f && a.Team[1].Risk<balanced-.5f);
    w.HomeGoals=2;own(w,7);
    CHECK(a.Team[0].Risk<balanced-.5f);
    w.Config.Tactics[0].Style=EPlayStyle::Possession;own(w,7);
    auto t=a.Team[0];
    w.Config.Tactics[0].Style=EPlayStyle::WingPlay;own(w,7);
    CHECK(a.Team[0].Width>t.Width && a.Team[0].Tempo>t.Tempo);
    w.Config.Tactics[0].Style=EPlayStyle::QuickCounter;own(w,7);
    CHECK(a.Team[0].Direct>t.Direct && a.Team[0].Press>t.Press);
    auto early=full();
    place(early,8,16,17);own(early,8);
    CHECK(early.AI.Orders[1].Job==ETask::Overlap);
    early.Players[1].Profile.RoleCode=2;
    own(early,8);
    CHECK(early.AI.Orders[1].Job==ETask::Guard);
    w.SetHumanControl(true);
    CHECK(w.HumanControlledIdx==p.Index && w.Config.bHumanControlsHome);
    w.SetHumanControl(false);
    CHECK(!w.Config.bHumanControlsHome && p.DecisionTimer==0);
    puts("late score, coach, position role, pressure and human takeover");
}
void formation()
{
    std::vector<FSlotFit> scores(13);
    for(int i=0;i<11;++i)scores[i][i]=80;
    scores[2][1]=89; // choosing the best first costs the only good CB
    scores[11][5]=95;
    auto best=FitXI(scores);
    CHECK(best.Value==895 && best.Player[1]==1 && best.Player[2]==2 && best.Player[5]==11);
    CHECK(FitXI(std::vector<FSlotFit>(10)).Player[0]==-1);
    auto w=full();
    auto& a=w.Players[6];
    const int old=a.StatIdx;
    auto replacement=teams.at({442,109}).players[6];
    replacement.Id=900076;
    std::string error;
    w.Phase=EMatchPhase::HalfTime;
    CHECK(w.QueueHomeSubstitution(6,replacement,87.f,98,error));
    CHECK(w.ApplyPendingHomeSubs()==1 && a.Profile.Id==replacement.Id && a.Stamina==87);
    CHECK(a.StatIdx!=old && !w.PlayerStats[old].bOnPitch && w.PlayerStats[a.StatIdx].bOnPitch);
    w.IssueCard(w.Players[9],true);
    CHECK(!w.QueueHomeSubstitution(9,replacement,90,99,error));
    auto& layout=teams.at({352,100});
    std::vector<std::string> roles;
    for(const auto& f:layout.players)roles.push_back(f.Pos);
    w.UpdateHomeAnchors(layout.board,roles);
    CHECK(w.Players[9].bSentOff && w.KickOffTaker(0)!=9 && a.Profile.Id==replacement.Id);
    CHECK(a.Profile.Pos==roles[6] && a.AnchorNormX==layout.board[6].first && a.Stamina==87);
    w.SetupKickOff(0);
    for(int i=0;i<220;++i){
        w.Step(SimFixedDt,{});
        if(w.Ball.OwnerIdx==9 || w.AI.Team[0].Receiver==9 || w.AI.Team[0].Chaser==9){
            CHECK(false);break;
        }
    }
    puts("XI optimization, preservation of substitute, fatigue and red card after a change of shape");
}
void timing()
{
    auto w=isolated();
    auto& p=place(w,6,0,0);
    place(w,7,11,0);
    place(w,8,-7,8);
    place(w,12,20,5);
    own(w,6);
    FBallChoice pass{EChoice::Through,7,{15,0,0},1,1,.7f};
    w.DeliverChoice(p,pass,0);
    CHECK(p.WindTicks>0 && w.AI.Team[0].Receiver==7 && w.HomePasses==0);
    auto fake=w;
    fake.AI.Team[0].Destination={-28,28,0};
    fake.AI.Team[0].Receiver=8;
    w.PlanTeams(SimFixedDt);
    fake.PlanTeams(SimFixedDt);
    for(int j=12;j<22;++j)CHECK((fake.AI.Orders[j].Target-w.AI.Orders[j].Target).Len2D()==0);
    for(int k=0;k<60 && p.StrikeSerial==0;++k)w.Step(SimFixedDt,{});
    CHECK(p.StrikeSerial==1 && w.HomePasses==1 && w.Ball.Vel.X>8);
    place(w,12,w.Ball.Pos.X+.41f,w.Ball.Pos.Y);
    w.Step(SimFixedDt,{});
    CHECK(w.AI.Team[0].Receiver<0 && w.TeamStats[0].PassesCompleted==0);
    auto z=isolated();
    place(z,7,-4,0).Vel={-6,0,0};
    place(z,6,5,0).Vel={-6,0,0};
    z.Ball.Pos={0,0,BallRadius};
    z.PlanTeams(0);
    CHECK(z.AI.Team[0].Chaser==6);
    puts("intent through contact, independent defence, cancellation and race by arrival time");
}
void restarts()
{
    for (int side:{0,1}) for (int sign:{-1,1}) {
        auto w=full();
        const float dir=(side?-1:1)*w.HomeAttackDir;
        w.SetupSetPiece(ESetPieceType::CornerKick,side,{dir*51.9f,sign*33.4f,BallRadius});
        const int taker=w.Ball.OwnerIdx;
        CHECK(taker>=0 && taker/11==side && w.AI.Control.Kind==EBallSituation::Dead);
        w.PhaseTimer=.001f;
        w.Step(SimFixedDt,{});
        CHECK(w.Phase==EMatchPhase::LivePlay && w.Ball.LastTouchPlayerIdx==taker);
        CHECK(w.Ball.OwnerIdx<0 && w.AI.Control.Holder<0 && !w.AI.Control.Stable);
        CHECK(w.AI.Control.Kind==EBallSituation::Aerial && !w.OffsideMask);
        for(int t:{0,1})CHECK(w.AI.Team[t].Chaser>=0 && w.AI.Team[t].Chaser!=w.AI.Team[t].Second);
    }
    puts("both teams, both corners, aerial challenge on the release tick");
}
void scanning()
{
    auto w=isolated();
    auto& p=place(w,6,0,0);
    place(w,7,11,0);
    place(w,8,20,7);
    place(w,12,28,-1);
    own(w,6);
    w.DeliverChoice(p,{EChoice::Pass,7,{11,0,0},1,1,.7f},0);
    for(int n=0;n<50 && w.Ball.OwnerIdx>=0;++n)w.Step(SimFixedDt,{});
    auto& plan=w.AI.Team[0];
    CHECK(w.AI.Control.Kind==EBallSituation::GroundPass && w.AI.Control.Advantage==0);
    CHECK(plan.Receiver==7 && plan.Scanning==7 && plan.Outlet==8);
    CHECK(w.AI.Team[1].Scanning<0 && w.AI.Team[1].Outlet<0);
    const auto before=w.HomePossessionSec;
    w.CountControl(.1f);
    CHECK(w.HomePossessionSec>=before+.09f);
    auto marked=w;
    place(marked,12,15.5f,3.5f);
    marked.ScanReception(0);
    CHECK(marked.AI.Team[0].Outlet<0);
    w.Ball.Vel={0,-10,0};
    w.Ball.LastTouchPlayerIdx=12;
    w.Ball.LastTouchTeam=1;
    w.RecordTouch(12,false);
    w.PlanTeams(0);
    CHECK(plan.Scanning<0 && plan.Receiver<0 && plan.Outlet<0 && !w.ActivePass.bActive);
    CHECK(w.HomePasses==1 && !w.TeamStats[0].PassesCompleted && w.AI.Turnovers==0);
    puts("pre-scan, marked exit and deflection, no invented possession or completed pass");
}
void possession()
{
    for (int dir : {-1,1}) {
        auto w=isolated(dir);
        auto& home=place(w,6,-3,0);
        auto& away=place(w,17,3,0);
        away.Profile=home.Profile;
        place(w,5,-6,5);
        place(w,16,6,-5);
        own(w,6);
        const auto& a=w.GetTacticalState();
        CHECK(a.Possession==0 && a.Control.Stable && a.Control.Holder==6);
        w.Ball.OwnerIdx=-1;
        w.Ball.Pos={0,0,BallRadius};
        w.PlanTeams(SimFixedDt);
        CHECK(a.Control.Kind==EBallSituation::Loose && a.Control.Advantage<0 && a.Control.Contested);
        CHECK(std::fabs(a.Control.HomeShare-.5f)<.001f);
        CHECK(a.Team[0].Chaser==6 && a.Team[1].Chaser==17);
        CHECK(a.Team[0].Second==5 && a.Team[1].Second==16);
        CHECK(a.Orders[5].Job==ETask::SecondBall && a.Orders[16].Job==ETask::SecondBall);
        CHECK(a.Team[0].Phase==ETeamPhase::Contest && a.Team[1].Phase==ETeamPhase::Contest);
        w.CountControl(.5f);
        CHECK(w.HomePossessionSec==0 && w.AwayPossessionSec==0 && w.UnsettledSec==.5f);
        // A deflection changes last touch. The projected balance must still
        // be symmetric. Repeated contacts must not spawn extra turnovers.
        w.Ball.LastTouchTeam=1;
        w.Ball.LastTouchPlayerIdx=17;
        w.PlanTeams(SimFixedDt);
        CHECK(a.Turnovers==0 && a.Possession==0 && a.Control.Advantage<0);
        w.Ball.Vel={-6.f*dir,0,0};
        w.PlanTeams(SimFixedDt);
        auto h=a.Control;
        CHECK(h.Advantage==0 && h.Claim[0].ContactSec<h.Claim[1].ContactSec);
        w.Ball.Vel={6.f*dir,0,0};
        w.PlanTeams(SimFixedDt);
        CHECK(a.Control.Advantage==1 && a.Possession==0 && !a.Turnovers);
        CHECK(a.Control.Claim[1].Point.X*dir>1 && a.Control.Point.X*dir>1);
        printf("ground %+d: equal .50, same last touch, velocity reversed %.2f -> %.2f\n",
               dir,h.HomeShare,a.Control.HomeShare);
        // A held ball at exactly the same position is less secure with the
        // other player on the ball side rather than screened by the body.
        place(w,6,0,0);place(w,17,-.60f,0);
        w.Ball.OwnerIdx=6;
        w.Ball.Pos={.45f*dir,0,BallRadius};w.Ball.Vel={};
        w.PlanTeams(SimFixedDt);
        const float shield=a.Control.HomeShare;
        place(w,17,1.10f,0);
        home.BraceTime=.43f;home.ImpactLoad=.86f;
        w.PlanTeams(SimFixedDt);
        CHECK(a.Control.Kind==EBallSituation::BodyDuel && a.Control.Holder==6);
        CHECK(!a.Control.Stable && a.Control.Contested && a.Control.HomeShare+.16f<shield);
        CHECK(a.Possession==0 && !a.Turnovers && a.Team[1].Presser==17);
        printf("contact %+d: same holder, shielded %.2f -> challenged %.2f\n",dir,shield,a.Control.HomeShare);
        // A briefly contested first touch is not the same as controlling
        // the ball. Once settled, begin exactly one counter-press.
        away.BraceTime=.41f;away.ImpactLoad=.78f;away.SettleTime=.12f;
        own(w,17);
        CHECK(a.Control.Holder==17 && a.Possession==0 && !a.Turnovers);
        place(w,17,9,0);
        away.BraceTime=away.ImpactLoad=away.SettleTime=0;
        own(w,17);
        CHECK(a.Control.Stable && a.Possession==1 && a.Turnovers==1 && a.Transition>3.f);
        const float t=a.Transition;
        for(int i=0;i<30;++i)w.PlanTeams(SimFixedDt);
        CHECK(a.Turnovers==1 && a.Transition<t-.47f);
        w.CountControl(.25f);
        CHECK(w.AwayPossessionSec==.25f && w.TeamStats[1].PossessionSec==.25f);
        w.SetupSetPiece(ESetPieceType::ThrowIn,0,{15,33,0});
        CHECK(a.Control.Kind==EBallSituation::Dead && a.Team[0].Chaser<0 && a.Team[1].Second<0);
    }
}
void highBall()
{
    auto w=isolated();
    auto& target=place(w,9,-.45f,0);
    auto& marker=place(w,13,.45f,0);
    for(int i:{9,13}){
        auto& p=w.Players[i];
        p.Profile=target.Profile;
        p.Profile.HeightM=1.98f;p.Profile.Jumping=p.Profile.Heading=96;
    }
    w.Ball.LastTouchTeam=0;
    w.Ball.LastTouchPlayerIdx=2;
    w.Ball.Pos={0,0,3.03f};
    w.Ball.Vel={0,0,-.35f};
    w.PlanTeams(SimFixedDt);
    const auto& a=w.GetTacticalState();
    CHECK(a.Control.Kind==EBallSituation::Aerial && a.Control.Contested && a.Control.Advantage<0);
    CHECK(a.Control.Claim[0].High && a.Control.Claim[1].High);
    auto small=target.Profile;
    small.HeightM=1.61f;small.Jumping=35;small.Heading=40;
    auto big=target.Profile;
    marker.Profile=small;
    w.PlanTeams(SimFixedDt);
    const auto first=a.Control;
    CHECK(first.Advantage==0 && first.Claim[1].ContactSec>first.Claim[0].ContactSec+.2f);
    target.Profile=small;marker.Profile=big;w.PlanTeams(SimFixedDt);
    CHECK(a.Control.Advantage==1 && a.Control.Claim[0].ContactSec>a.Control.Claim[1].ContactSec+.2f);
    printf("air: swap height and heading, home share %.2f -> %.2f\n",first.HomeShare,a.Control.HomeShare);
    // Rebound ownership can be lost before the goalkeeper gets up.
    auto z=isolated();
    auto& keeper=place(z,0,-49,0);
    auto& attacker=place(z,20,-45,1);
    place(z,2,-39,3);place(z,21,-36,-7);
    keeper.ReboundWindow=1.6f;keeper.RecoverTime=.75f;
    z.Ball.LastTouchTeam=0;z.Ball.LastTouchPlayerIdx=0;
    z.Ball.Pos={-46,1,BallRadius};
    z.PlanTeams(SimFixedDt);
    CHECK(z.AI.Control.Kind==EBallSituation::Rebound && z.AI.Control.Advantage==1);
    CHECK(z.AI.Team[1].Chaser==attacker.Index);
    keeper.RecoverTime=0;keeper.ReboundWindow=0;keeper.HoldTime=.6f;
    own(z,0);
    CHECK(z.AI.Control.Kind==EBallSituation::KeeperHands && z.AI.Control.Stable && z.AI.Possession==0);
    puts("keeper spill, second ball, secure catch");
}
void shooting()
{
    for (int dir:{-1,1}){
        auto w=isolated(dir);
        auto& p=place(w,9,35,0);
        p.Profile.Finishing=p.Profile.Vision=95;
        auto& g=place(w,11,41,0);
        own(w,9);
        const auto chip=choose(w,9);
        CHECK(chip.Action==EChoice::Shoot && chip.Chip);
        auto lift=w;
        lift.DeliverChoice(lift.Players[9],chip,0);
        CHECK(lift.Players[9].ExitVelocity.Z>5.f);
        place(w,11,50,0);
        CHECK(!choose(w,9).Chip);
        w.Ball.Spin={};
        const Vec3 wide={23.f*dir,10.f,3.4f}, centre={23.f*dir,0,3.4f};
        w.OnShotReleased(p,wide,false);
        CHECK(!w.PendingShot.bHitTarget);
        w.ResolveSave(g);
        CHECK(w.TeamStats[0].ShotsOnTarget==0 && w.PlayerStats[g.StatIdx].Saves==0);
        w.OnShotReleased(p,centre,false);
        CHECK(w.PendingShot.bHitTarget);
        w.ResolveSave(g);w.ResolveSave(g);
        CHECK(w.TeamStats[0].Shots==2 && w.TeamStats[0].ShotsOnTarget==1 && w.PlayerStats[g.StatIdx].Saves==1);
    }
    int targets[3]={};
    for(int k=0;k<128;++k) for(int trial=0;trial<3;++trial){
        auto w=isolated(1, 477u+97637u*k);
        auto& p=place(w,9,28,0);
        p.Profile.LongShot=p.Profile.Finishing=trial==0?42:96;
        if(trial==2){
            place(w,15,28,1);
            p.FacingYawRad=-1.95f;p.Vel={0,5.5f,0};p.Stamina=49.f;
        }
        own(w,9);
        w.DeliverChoice(p,{EChoice::Shoot,-1,{PitchHalfX,1.32f,1.3f},1,1,.90f},5.5f);
        w.Ball.Spin=p.ExitSpin;
        targets[trial]+=w.DoesShotHitTarget(w.Ball.Pos,p.ExitVelocity,1);
    }
    printf("24.5m, 128 seeds on target low skill %d, high %d, high turning under pressure %d\n",
           targets[0],targets[1],targets[2]);
    CHECK(targets[1]>targets[0]+12 && targets[1]>targets[2]+5);
}
void secondChance()
{
    for(int dir:{1,-1})for(bool bar:{false,true}){
        auto w=isolated(dir);
        w.Players[11].bSentOff=true;
        auto& p=place(w,9,41,0);
        place(w,8,43,7);
        place(w,12,45,4);place(w,13,41,-1);
        own(w,9);
        w.Ball.OwnerIdx=-1;
        w.Ball.Pos={(PitchHalfX-.245f)*dir,bar?0.f:GoalHalfY,bar?GoalHeightZ:.67f};
        w.Ball.Vel={18.f*dir,0,.1f};
        w.OnShotReleased(p,w.Ball.Vel,false);
        w.PlanTeams(0);
        CHECK(w.AI.Control.Kind==EBallSituation::Shot);
        unsigned mask=w.OffsideMask;
        w.Step(SimFixedDt,{});
        CHECK(w.Phase==EMatchPhase::LivePlay && w.Ball.Vel.X*dir<0);
        CHECK(w.Ball.LastTouchPlayerIdx==9 && w.AI.Control.Kind==EBallSituation::Rebound);
        CHECK(w.OffsideMask==mask && !w.AI.Turnovers && w.PendingShot.bActive);
        CHECK(w.AI.Team[0].Chaser>=0 && w.AI.Team[1].Chaser>=0);
    }
    auto z=isolated();
    place(z,7,13,-11);place(z,19,30,14);
    z.Ball.Pos={18,33.91f,.11f};z.Ball.Vel={0,15,0};
    z.PlanTeams(0);
    const auto& r=z.AI.Control;
    CHECK(r.Advantage==-1 && r.Claim[0].ClosingOnly && r.Claim[1].ClosingOnly);
    puts("instant post and crossbar rebound, shot credit, offside, nobody reaches a ball going out");
}
void headingDecision()
{
    // The winner intercepts the other team's airborne delivery. Identical
    // reach, three locations, both teams and both ends of the pitch.
    for (int dir:{1,-1}) for(int team:{0,1}) for (int zone:{-1,0,1}) {
        auto w=isolated(dir);
        const int i=team*11+9;
        const int outlet=team*11+7;
        const float side=team?-1.f:1.f;
        auto& p=place(w,i,43.f*zone*side,0);
        auto& marker=place(w,(1-team)*11+3,49.f*side,-2);
        auto& g=place(w,(1-team)*11,51.f*side,0);
        if(zone==-1)place(w,team*11,-50.f*side,1);
        if(!zone)place(w,outlet,6*side,5);
        w.Ball.Pos={p.Pos.X,p.Pos.Y,2.26f};
        w.Ball.Vel={-3.f*side*dir,0,.15f};
        w.Ball.LastTouchPlayerIdx=marker.Index;
        w.Ball.LastTouchTeam=1-team;
        w.PlanTeams(0);
        CHECK(w.AI.Control.Claim[team].Player==i && w.AI.Control.Advantage==team);
        w.Step(SimFixedDt,{});
        const auto& pick=w.AI.Choices[i];
        CHECK(w.Ball.OwnerIdx<0 && w.Ball.LastTouchPlayerIdx==i && w.Ball.LastTouchTeam==team);
        CHECK(w.Ball.Vel.X*side*dir>0 && w.AI.Control.Holder<0 && !w.AI.Control.Stable);
        if (zone==1){
            CHECK(pick.Action==EChoice::Shoot && w.TeamStats[team].Shots==1 && g.HoldTime<=0);
        }else if(zone==0){
            CHECK(pick.Action==EChoice::Layoff && w.AI.Team[team].Receiver==outlet && !w.TeamStats[team].Clearances);
        }else{
            CHECK(pick.Action==EChoice::Clear && w.TeamStats[team].Clearances==1 && std::fabs(w.Ball.Vel.Y)>2.f);
        }
    }
    puts("intercepted headers: own box clearance, midfield layoff, opponent box finish, both teams and directions");
}
void simultaneous()
{
    int home=0;
    for(int k=0;k<96;++k){
        auto w=isolated(1,1011+7777*k);
        auto& p=place(w,6,-.51f,0);
        auto& q=place(w,17,.51f,0);
        q.Profile=p.Profile;
        w.Ball.Pos={0,0,BallRadius};
        if(k==0){
            p.Vel={3,0,0};q.Vel={-3,0,0};
            w.Step(SimFixedDt,{});
            CHECK(w.Ball.OwnerIdx<0 && w.Ball.Vel.Len2D()>1.5f && p.TouchCooldown>0 && q.TouchCooldown>0);
            CHECK(!w.TeamStats[0].PassesCompleted && !w.TeamStats[1].PassesCompleted);
            continue;
        }
        w.Step(SimFixedDt,{});
        home+=w.Ball.OwnerIdx==6;
    }
    CHECK(home>27 && home<68);
    printf("equal reach: %d/95 to home, opposed running feet left ball free\n",home);
}
void oncomingPress()
{
    // Rounded sample geometry from the two right-back outlets at 02:25 and
    // 03:20 in the eight-minute season match. Speeds are controlled sweeps,
    // not a claim to recover exact velocities from the 10 Hz samples.
    for(int dir:{-1,1})for(int team:{0,1}){
        auto w=isolated(dir);
        for(auto& p:w.Players)p.bSentOff=true;
        auto& back=w.Players[team*11+5];
        auto& runner=w.Players[(1-team)*11+6];
        back.Profile.FootPower=76;
        runner.bSentOff=false;
        runner.Profile.Interception=80;
        const float s=(team?1.f:-1.f)*dir;
        auto point=[&](float x,float y){return Vec3(x*s,y*s,0);};
        FBallChoice option;
        option.Action=EChoice::Pass;
        option.Power=.5f;
        auto openness=[&](float vx,float vy){
            runner.Vel=point(vx,vy);
            return Tactics::Lane(w,team,w.Ball.Pos,option.Target,Tactics::Travel(w,back,option),.17f,false);
        };
        w.Ball.Pos=point(46.4f,19.2f);
        w.Ball.Pos.Z=BallRadius;
        option.Target=point(35.6f,19.f);
        runner.Pos=point(42.1f,18.35f);
        for(float v:{2.f,4.f,6.f,7.6f})CHECK(openness(v,1.2f)<.32f);
        // Only the lateral run changes. The player can now leave the lane
        // before the ball passes him.
        CHECK(openness(1.f,-6.f)>.80f);
        w.Ball.Pos=point(43.5f,12.9f);
        w.Ball.Pos.Z=BallRadius;
        option.Target=point(36.1f,17.5f);
        runner.Pos=point(39.2f,14.5f);
        const float incoming=openness(6.f,.35f);
        const float leaving=openness(-6.f,.35f);
        CHECK(incoming<.28f && leaving>.65f);
        CHECK(leaving-incoming>.5f);
        runner.bSentOff=true;
        CHECK(openness(6.f,.35f)==1.f);
    }
    puts("moving interception: pressing along the corridor, crossing, leaving, both teams and ends");
}
void lineControl()
{
    // Seed 3999232, 57.575': a recovering defender reaches the ball with only
    // 12 mm of it on the line. The final touch decides the restart, not a change
    // of possession. Mirror both teams and ends, then turn the ball back in.
    for(int dir:{1,-1})for(int team:{0,1})for(int line:{0,1,2})for(float settle:{.062f,0.f}){
        auto w=full();
        w.HomeAttackDir=dir;
        const int index=team*11+4;
        const float end=(team?1.f:-1.f)*(line==2?-1.f:1.f)*dir;
        const bool side=line==1;
        const Vec3 out=side?Vec3(0,end,0):Vec3(end,0,0);
        auto& p=w.Players[index];
        auto& b=w.Ball;
        b.OwnerIdx=b.LastTouchPlayerIdx=index;
        b.LastTouchTeam=team;
        b.Pos=side?Vec3(8.f,end*(PitchHalfY+BallRadius-.012f),BallRadius)
                  :Vec3(end*(PitchHalfX+BallRadius-.012f),15.35f,BallRadius);
        b.Vel=out*3.08f;
        p.Pos=b.Pos-out*.77f;
        p.Pos.Z=0;
        p.Vel=out*3.54f;
        p.SettleTime=settle;
        w.AI.Possession=1-team;
        auto rescued=w;
        const auto before=b.Pos;
        w.PlanTeams(SimFixedDt);
        w.CountControl(SimFixedDt);
        const auto& r=w.AI.Control;
        CHECK((before-b.Pos).Len()==0 && b.OwnerIdx==index && r.Holder==index && b.LastTouchTeam==team);
        CHECK(!r.Stable && r.Advantage<0 && !w.AI.Turnovers && w.AI.Possession==1-team);
        CHECK(w.TeamStats[team].PossessionSec==0 && w.UnsettledSec>=SimFixedDt);
        w.StepBall120Hz(SimFixedDt);
        w.HandleBallBoundariesAndGoals();
        CHECK(w.Phase==EMatchPhase::SetPiece && w.SetPieceTeam==1-team);
        CHECK(w.SetPieceType==(side?ESetPieceType::ThrowIn:line==2?ESetPieceType::GoalKick:ESetPieceType::CornerKick));
        CHECK(!w.AI.Turnovers && w.AI.Possession<0);
        rescued.Ball.Vel=out*(-3.08f);
        rescued.Players[index].Vel=out*(-3.54f);
        rescued.PlanTeams(SimFixedDt);
        CHECK(rescued.AI.Control.Stable && rescued.AI.Turnovers==1 && rescued.AI.Possession==team);
        rescued.StepBall120Hz(SimFixedDt);
        rescued.HandleBallBoundariesAndGoals();
        CHECK(rescued.Phase==EMatchPhase::LivePlay && rescued.Ball.OwnerIdx==index);
    }
    puts("both teams and directions: touchline, corner, goal kick, same location rescued infield");
}
void continuity()
{
    for (int dir : {-1,1}) for (int t : {0,1}) {
        auto w=isolated(dir);
        const int a=11*t, b=11*(1-t);
        const float side=t?-1.f:1.f;
        place(w,a+5,-8*side,.40f*side);
        place(w,a+6,-12*side,-7*side);
        place(w,a+7,-4*side,6*side);
        place(w,b+5,-4*side,1*side);
        place(w,b+6,-1*side,5*side);
        place(w,b+7,1*side,-5*side);
        own(w,a+5);
        w.PlanTeams(.12f);
        CHECK(w.AI.Team[t].NearSide>0);
        place(w,a+5,-8*side,-.38f*side);
        own(w,a+5);
        CHECK(w.AI.Team[t].NearSide>0);
        place(w,a+5,-8*side,-3*side);
        own(w,a+5);
        CHECK(w.AI.Team[t].NearSide<0);
        place(w,a+6,-7*side,.24f*side);
        own(w,a+6);
        CHECK(w.AI.Team[t].NearSide>0);
        const int old=w.AI.Team[1-t].Presser;
        CHECK(old>=b+5 && old<=b+7);
        if (old>=0) {
            w.Players[old].bSentOff=true;
            w.PlanTeams(.2f);
            own(w,a+6);
            const auto& defenders=w.AI.Team[1-t];
            CHECK(defenders.Presser>=0 && defenders.Presser!=old && defenders.Cover!=old);
        }
        const int gain=old==b+6?b+5:b+6;
        own(w,gain);
        CHECK(w.AI.Possession==1-t && w.AI.Team[1-t].NearSide<0);
    }
    puts("continuity: central touches, clear switch of flank, new carrier, dismissal, turnover");
}

void exposedTouch()
{
    // The player who made the last touch still owns the dribble. Keep his
    // position, the ball and the opponent's distance unchanged. Reverse only
    // the opponent's run and check that the second line reacts immediately.
    for(int dir:{1,-1})for(int side:{0,1}){
        auto w=isolated(dir);
        int t=side?17:6,o=side?6:17;
        const float sign=side?-1.f:1.f;
        auto& p=place(w,t,0,0);
        auto& d=place(w,o,sign*4.f,0);
        place(w,5,side?3.f:-3.f,2);
        place(w,16,side?-3.f:3.f,2);
        own(w,t);
        auto& a=w.AI;
        CHECK(a.Possession==side && a.Control.Stable && a.Turnovers==0);
        w.Ball.Pos={.96f*dir*sign,0,BallRadius};
        const float towards=-dir*sign;
        place(w,o,sign*1.31f,0);
        d.Vel={5.9f*towards,0,0};
        p.Vel={};w.Ball.Vel={};
        w.Config.DifficultyTier=0;
        w.PlanTeams(SimFixedDt);
        const auto reacting=a.Control;
        if(side==1){
            w.Config.bHumanControlsHome=true;
            w.HumanControlledIdx=o;
            CHECK(w.ReadControl().Advantage==0);
            CHECK(w.Ball.OwnerIdx==t && a.Possession==side && !a.Turnovers);
            w.Config.bHumanControlsHome=false;
        }
        a.OnBall=.55f;
        w.PlanTeams(SimFixedDt);
        const auto exposed=a.Control;
        CHECK(reacting.Share(side)>exposed.Share(side)+.21f);
        CHECK(exposed.Advantage==1-side && !exposed.Stable && exposed.Contested);
        CHECK(a.Team[side].Phase==ETeamPhase::Contest && a.Team[1-side].Presser==o);
        CHECK(a.Team[0].Second>=0 && a.Team[1].Second>=0);
        CHECK(w.Ball.OwnerIdx==t && w.Ball.LastTouchPlayerIdx==t && a.Possession==side && !a.Turnovers);
        d.Vel=d.Vel*(-1);
        d.FacingYawRad+=PI_F;
        w.PlanTeams(SimFixedDt);
        const auto leaving=a.Control;
        CHECK(leaving.Share(side)>exposed.Share(side)+.15f);
        d.FacingYawRad-=PI_F;
        d.Vel=d.Vel*(-1);
        d.TouchCooldown=.20f;
        w.PlanTeams(SimFixedDt);
        const auto delayed=a.Control;
        CHECK(delayed.Share(side)>exposed.Share(side)+.21f);
        CHECK(a.Possession==side && !a.Turnovers);
        printf("body %+d side %d: challenger facing %.2f past %.2f recovering %.2f\n",
               dir,side,exposed.Share(side),leaving.Share(side),delayed.Share(side));
        d.TouchCooldown=0;
        place(w,o,sign*5.f,0);
        w.Ball.Pos=p.Pos;w.Ball.Pos.Z=BallRadius;
        w.PlanTeams(SimFixedDt);
        CHECK(a.Control.Stable && a.Possession==side && !a.Turnovers);
    }
}

void nearReception()
{
    for (float dir : {-1.f, 1.f}) {
        FSimPlayer p{};
        p.Profile.Interception=p.Profile.DefEngagement=60;
        p.Pos={dir*1.8f,0,0};
        FSimBall ball{};
        ball.Vel={dir*12.f,0,0};
        auto meets=[&](float limit=.24f){return Tactics::CanMeetLowPass(p,ball,0,0,limit);};
        CHECK(meets());
        CHECK(!meets(.06f));
        CHECK(ball.Pos.X==0 && ball.Vel.X==dir*12.f);
        p.TouchCooldown=.25f;
        CHECK(!meets());
        p.TouchCooldown=0;
        p.Pos.Y=.85f;
        CHECK(!meets());
        p.Pos.Y=0;
        p.Pos.X=-dir*.5f;
        CHECK(!meets());
        p.Pos.X=dir*1.8f;
        ball.FreeKickGraceTimer=.25f;
        CHECK(!meets());
        ball.FreeKickGraceTimer=0;
        ball.Pos.Z=2;
        CHECK(!meets());
        ball.Pos.Z=BallRadius;
        ball.Vel.X=dir*22.f;
        CHECK(!meets());
        ball.Vel.X=dir*12.f;
        p.Profile.bIsGK=true;
        CHECK(!meets());
    }
}

void coach53()
{
    using M = ECoachMove;
    using E = FCoachEvent;
    for (int t : {0, 1}) for (int sign : {-1, 1})
    {
        auto w = full();
        w.HomeAttackDir = sign;
        auto& c = w.Coaches[t];
        c.LastSub = 18;
        FCoachSequence attempt;
        attempt.Team = t;
        attempt.Advanced = true;
        w.MatchMinutes = 26;
        (t ? w.AwayGoals : w.HomeGoals) = 2;
        for (int j=0;j<3;++j) w.ReviewSequence(t, attempt);
        CHECK(c.Move == M::Base);
        (t ? w.AwayGoals : w.HomeGoals) = 0;
        w.ReviewSequence(t, attempt);
        CHECK(c.Move == M::Create);
        w.Config.Tactics[t].Style = EPlayStyle::LongBall;
        w.Ball.Pos.X = 24.f * (t ? -sign : sign);
        auto plan = [&] {
            FTeamPlan p;
            w.ApplyCoach(t,p);
            return p;
        };
        for (int i=11*t+1;i<11*t+11;++i) {
            auto& a=w.Players[i].Profile;
            a.Crossing=91; a.Heading=a.Jumping=94;
        }
        w.AI.Possession=1-t;
        CHECK(plan().Width == 1.f && plan().Tempo == .5f);
        w.AI.Possession=t;
        CHECK(plan().Wide == 1.f);
        for (int i=11*t+1;i<11*t+11;++i) w.Players[i].Profile.Crossing=37;
        CHECK(plan().Wide == 0.f);
        c.Alternative=true;
        CHECK(plan().Wide == 0.f);
        FCoachSequence threat;
        threat.Team=1-t; threat.Chance=true;
        w.ReviewSequence(t,threat);
        CHECK(c.Move==M::Create);
        threat.Box=true;
        w.ReviewSequence(t,threat);
        CHECK(c.Move==M::Base && c.LastSub==18 && w.CoachHistory.back().Result==E::Safety);
        c={};
        FCoachSequence press;
        press.Team=t; press.PressSide=sign; press.Lost=true;
        for (int j=0;j<3;++j) w.ReviewSequence(t,press);
        CHECK(c.Trials==1 && !c.Alternative);
        w.MatchMinutes+=9;
        threat={}; threat.Team=1-t;
        w.ReviewSequence(t,threat);
        CHECK(c.Alternative && c.Trials==0 && w.CoachHistory.back().Result==E::Revise);
        press.Escaped=true;
        w.MatchMinutes+=10;
        w.ReviewSequence(t,press);
        CHECK(c.Trials==1 && c.Move==M::Escape);
        w.MatchMinutes+=10;
        w.ReviewSequence(t,threat);
        CHECK(c.Move==M::Base && w.CoachHistory.back().Result==E::Expired);
        // A deep loss can add exactly one recovery run without cancelling
        // pressure, cover or marking. Mirror the same geometry four ways.
        auto back = isolated(sign);
        const int side = t ? -1 : 1;
        const int first = 11*t + 1;
        const int carrier = 11*(1-t) + 9;
        place(back,carrier,-34*side,12*side);
        for (int i=0;i<4;++i) place(back,first+i,(-31+i)*side,(12-3*i)*side);
        back.Ball.Pos=back.Players[carrier].Pos;
        back.Ball.OwnerIdx=carrier;
        back.AI.Possession=1-t;
        back.AI.Transition=3;
        auto& line=back.AI.Team[t];
        line.Phase=ETeamPhase::Recover;
        auto guards = [&] {
            back.AssignShape(t);
            int n=0;
            for (int i=first;i<first+4;++i) {
                const auto& o=back.AI.Orders[i];
                if (o.Job==ETask::Guard && o.Target.X*sign*side < -36 && std::abs(o.Target.Y)<6) ++n;
            }
            return n;
        };
        CHECK(guards()==0);
        back.Coaches[t].HasControlRead=true;
        CHECK(guards()==1);
        CHECK(line.Presser>=first && line.Cover>=first && line.Presser!=line.Cover);
        CHECK(line.Presser>=0 && line.Cover>=0 && back.AI.Orders[line.Presser].Job==ETask::Press &&
              back.AI.Orders[line.Cover].Job==ETask::Cover);
        place(back,first+3,-41*side,2*side);
        CHECK(guards()==0);
        place(back,first+3,-28*side,3*side);
        back.AI.Transition=0;
        CHECK(guards()==0);
        back.AI.Transition=3;
        line.Phase=ETeamPhase::Contest;
        CHECK(guards()==0);
        // Keep the inside recovery route on a wide cutback. The
        // unassigned player is already central, but still ahead of the ball.
        line.Phase=ETeamPhase::Recover;
        back.Ball.Pos=place(back,carrier,-34*side,21*side).Pos;
        for (int i=0;i<4;++i) place(back,first+i,(-31+i)*side,(8-i)*side);
        CHECK(guards()==0);
        for (int i=0;i<4;++i) place(back,first+i,(-31+i)*side,(21-i)*side);
        CHECK(guards()==1);
    }
}

void coach52()
{
    using M=ECoachMove;
    using E=FCoachEvent;
    for (int t:{0,1}) for(int sign:{-1,1}) {
        auto w=full();
        w.HomeAttackDir=sign;
        const int side=t ? -1 : 1;
        auto &c=w.Coaches[t];
        FCoachSequence s;
        s.Team=t; s.Lost=true; s.PressSide=side;
        w.ReviewSequence(t,s);
        CHECK(c.Move==M::Base);
        w.ReviewSequence(t,s);
        CHECK(c.Move==M::Escape && c.Side==side);
        s.Escaped=true;
        w.ReviewSequence(t,s);
        CHECK(c.Move==M::Escape);
        w.ReviewSequence(t,s);
        CHECK(c.Move==M::Base && w.CoachHistory.back().Result==E::Improved);
        s={}; s.Team=1-t; s.Wing=-side;
        for(int j=0;j<4;++j) w.ReviewSequence(t,s);
        CHECK(c.Move==M::Shield && c.Side==side);
        for(int j=0;j<4;++j) w.ReviewSequence(t,s);
        CHECK(c.Move==M::Shield && c.Alternative && w.CoachHistory.back().Result==E::Revise);
        for(int j=0;j<4;++j) w.ReviewSequence(t,s);
        CHECK(c.Move==M::Base && w.CoachHistory.back().Result==E::Restore);
        c={}; s={}; s.Team=t; s.Advanced=true; s.Chance=true;
        for(int j=0;j<3;++j) w.ReviewSequence(t,s);
        CHECK(c.Move==M::Base);
        c={}; s.Chance=false;
        for(int j=0;j<3;++j) w.ReviewSequence(t,s);
        CHECK(c.Move==M::Create);
        w.MatchMinutes=20;
        w.ReviewSequence(t,s);
        CHECK(c.Move==M::Base && w.CoachHistory.back().Result==E::Expired);
        w.MatchMinutes=84;
        auto score=[&](int margin){
            w.HomeGoals=3+(t?-margin:margin); w.AwayGoals=3;
            w.AI.ShapeIn=0;
            w.PlanTeams(0);
            return w.AI.Team[t];
        };
        // No extra management instruction during a mid-contest handover.
        c.HasControlRead=false;
        auto waiting=score(3);
        CHECK(waiting.Press==score(1).Press);
        w.AI.Control.Stable=true;
        w.AI.Control.Holder=t*11+4;
        w.ObserveCoach();
        CHECK(!c.HasControlRead);
        w.ObserveCoach();
        CHECK(c.HasControlRead);
        auto small=score(1),large=score(3),chase=score(-3),behind=score(-1);
        CHECK(large.Press<small.Press && large.Risk<small.Risk && large.Tempo<small.Tempo);
        CHECK(chase.Risk>behind.Risk && chase.Tempo>behind.Tempo);
        CHECK(w.Coaches[1-t].Move==M::Base);
    }
    for(int t:{0,1}){
        auto w=full();
        w.Config.bEnableAwaySubs=true;
        auto& out=w.Players[11*t+4];
        out.Stamina=35;
        w.MatchMinutes=68;
        auto fresh=out.Profile;
        fresh.Id=92001;
        fresh.InitialStamina=96;
        auto tired=fresh; tired.Id=92002; tired.OVR=99; tired.InitialStamina=37;
        auto keeper=fresh; keeper.Id=92003; keeper.bIsGK=true;
        auto add=[&](FSimPlayerProfile p){w.Reserves[t].push_back({4,p.Id,p.Pos,p});};
        add(keeper);add(tired);add(out.Profile);
        CHECK(w.RecommendSub(t)==-1);
        add(fresh);
        CHECK(w.RecommendSub(t)==3);
        out.bSentOff=true;
        CHECK(w.RecommendSub(t)==-1);
        out.bSentOff=false;
        if(!t){
            w.SetHumanControl(true);
            CHECK(!w.CoachActive(0) && w.CoachActive(1));
            CHECK(w.CoachStoppage()==0);
            w.SetHumanControl(false);
        }
        std::string err;
        CHECK(w.QueueTeamSubstitution(t,4,fresh,88,0,err));
        CHECK(w.RecommendSub(t)==-1);
        CHECK(w.CancelTeamSubstitution(t,4));
        CHECK(w.CoachStoppage()==0);
        w.MatchMinutes+=8;
        const int old=out.StatIdx;
        CHECK(w.CoachStoppage()==1 && out.Profile.Id==fresh.Id && out.Stamina==96);
        CHECK(w.CompletedSubEvents.size()==1 && w.CompletedSubEvents[0].Team==t);
        CHECK(!w.PlayerStats[old].bOnPitch && w.PlayerStats[out.StatIdx].SubInMinute==76);
        CHECK(w.HomeSubsUsed==1-t && w.TeamSubsUsed[1]==t);
        CHECK(w.CoachStoppage()==0);
        w.MatchMinutes=89;
        CHECK(w.RecommendSub(t)==-1);
    }
}

void buildoutProfiles()
{
    using namespace Tactics;
    FSimPlayer p{};
    p.Stamina=100;
    p.Profile.ProficiencyMul=1;
    auto skill=[&](float rating){
        p.Profile.ShortPass=p.Profile.Vision=p.Profile.BallControl=rating;
        return BuildSkill(p);
    };
    const float low=skill(55), normal=skill(70), high=skill(93), elite=skill(100), top=skill(110);
    CHECK(low<normal && normal<high && high<elite && elite<top && top<=1.f);
    p.Stamina=20;
    CHECK(BuildSkill(p)<top);
    p.Stamina=100;
    p.Profile.ProficiencyMul=.75f;
    CHECK(BuildSkill(p)<top);
    auto fit=[](EPlayStyle style,float gain,float range,float width){
        return ExitFit(style,gain,range,width);
    };
    CHECK(fit(EPlayStyle::Possession,4,9,9)>fit(EPlayStyle::Possession,4,23,9));
    CHECK(fit(EPlayStyle::LongBall,18,20,9)>fit(EPlayStyle::LongBall,4,9,9));
    CHECK(fit(EPlayStyle::QuickCounter,10,15,9)>fit(EPlayStyle::QuickCounter,2,15,9));
    CHECK(fit(EPlayStyle::WingPlay,6,12,23)>fit(EPlayStyle::WingPlay,6,12,5));
    CHECK(fit(EPlayStyle::Balanced,6,12,19)==.5f);
    for (float talent : {low,normal,elite}) for(float match : {0.f,1.f}) {
        CHECK(GroundExit(9,12,18,.96f,5,.3f,.08f,.91f,talent,match));
        CHECK(!GroundExit(9,12,18,.96f,5,.3f,1,.91f,talent,match));
        CHECK(!GroundExit(-3,12,6,.96f,5,.3f,.08f,.91f,talent,match));
        CHECK(!GroundExit(9,12,18,.96f,1,.3f,.08f,.91f,talent,match));
        CHECK(!GroundExit(9,12,18,.96f,5,-.5f,.08f,.91f,talent,match));
        CHECK(!GroundExit(9,12,18,.2f,5,.3f,.08f,.91f,talent,match));
    }
    CHECK(!GroundExit(9,22,18,.96f,5,.3f,.08f,.91f,low,0));
    CHECK(GroundExit(9,22,18,.96f,5,.3f,.08f,.91f,elite,0));
    CHECK(!GroundExit(9,22,18,.96f,5,.3f,.08f,.91f,normal,0));
    CHECK(GroundExit(9,22,18,.96f,5,.3f,.08f,.91f,normal,1));
}

void pressedBuildout()
{
    for (int dir : {-1,1}) for (int team : {0,1}) {
        auto w=isolated(dir);
        const int a=team*11,b=11-a;
        const float sign=team?-1.f:1.f;
        place(w,a+3,-39*sign,12*sign);
        place(w,a+5,-34*sign,4*sign);
        place(w,a+7,-25*sign,8*sign);
        auto& marker=place(w,b+9,-37.7f*sign,12*sign);
        own(w,a+3);
        const float attack=dir*sign;
        Vec3 ahead(-26*attack,12*attack,0),side(-39*attack,2*attack,0);
        CHECK(Tactics::LaunchBlock(w,team,ahead,.17f)>.8f);
        CHECK(Tactics::LaunchBlock(w,team,side,.17f)<.1f);
        marker.StunTimer=.5f;
        CHECK(Tactics::LaunchBlock(w,team,ahead,.17f)==0);
        marker.StunTimer=0;
        marker.bSentOff=true;
        CHECK(Tactics::LaunchBlock(w,team,ahead,.17f)==0);
        marker.bSentOff=false;
        w.AI.Team[team].Line=35;
        FBallChoice c{EChoice::Pass,a+5,w.Players[a+5].Pos};
        int outlet=-1;
        CHECK(Tactics::Continuation(w,w.Players[a+3],c,attack,&outlet)>0 && outlet==a+7);
        place(w,b+8,-25*sign,8*sign);
        outlet=-1;
        CHECK(Tactics::Continuation(w,w.Players[a+3],c,attack,&outlet)==0 && outlet==-1);
        // Change sides on the flank. The second defender shades the middle.
        place(w,b+9,-35*sign,19*sign);
        place(w,a+3,-33*sign,18*sign);
        w.AI.Possession=team;
        own(w,b+9);
        auto& plan=w.AI.Team[team];
        CHECK(w.AI.Possession==1-team && w.AI.Transition>0);
        CHECK(plan.Cover>=0 && plan.Presser>=0 && plan.Cover!=plan.Presser);
        if(plan.Cover>=0){
            auto& order=w.AI.Orders[plan.Cover];
            CHECK(order.Job==ETask::Cover && std::abs(order.Target.Y)<=6.01f);
            CHECK(order.Target.X*attack<-35.f);
        }
    }
}

void deterministic()
{
    auto a=full(),b=a,c=a;
    for(auto w:{&a,&b,&c})w->SetupKickOff(0);
    for(int k=0;k<2400;++k){
        a.Step(SimFixedDt,{});
        if(k%2)b.Step(2*SimFixedDt,{});
        c.Step(.5f*SimFixedDt,{});c.Step(.5f*SimFixedDt,{});
    }
    for(const auto* w:{&b,&c}){
        CHECK(a.AI.DecisionSerial>0 && a.AI.DecisionSerial==w->AI.DecisionSerial);
        CHECK(a.RngState==w->RngState && a.MatchMinutes==w->MatchMinutes && a.Ball.OwnerIdx==w->Ball.OwnerIdx);
        CHECK((w->Ball.Pos-a.Ball.Pos).Len()==0);
        for(int i=0;i<22;++i)CHECK((w->Players[i].Pos-a.Players[i].Pos).Len()==0);
    }
    puts("same 40 seconds of play at 30, 60 and 120 Hz input");
}
}
int main(int argc,char** argv)
{
    if(argc!=2)return 2;
    teams=load(argv[1]);
    corridor();box();finish();reading();offside();deflections();human();goalkeeper();handOver();releaseAndRead();breakLines();transition();formation();timing();restarts();scanning();possession();highBall();shooting();secondChance();headingDecision();simultaneous();oncomingPress();lineControl();continuity();exposedTouch();nearReception();coach52();coach53();buildoutProfiles();pressedBuildout();deterministic();
    printf("%d checks, %d failed\n",checks,failed);
    return failed?1:0;
}
