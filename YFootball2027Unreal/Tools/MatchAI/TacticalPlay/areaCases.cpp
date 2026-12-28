// Controlled situations only. No edits to the clock, random stream or match rules.
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <cstdio>
#include <string>
#include <vector>
#define private public
#include "SimCore/SimMatchCore.h"
#undef private
#include "SimCore/SimMatchCore.cpp"
#include "Fixtures.h"

namespace
{
int checks = 0, errors = 0;
#define TEST(x) do { ++checks; if (!(x)) { ++errors; \
    std::printf("FAIL %s:%d team %d end %.0f  %s\n", __func__, __LINE__, f.team, f.dir, #x); } } while(false)

struct Situation
{
    int team;
    float dir;
    FSimMatchWorld w;
    Situation(const Squads& sides, int t, float d): team(t), dir(d)
    {
        FSimMatchConfig cfg;
        cfg.RandomSeed = 284719;
        cfg.DifficultyTier = 4;
        start(w,cfg,sides.at({433,100}),sides.at({4213,101}));
        w.Phase = EMatchPhase::LivePlay;
        w.SetPieceType = ESetPieceType::None;
        w.HomeAttackDir = int(team ? -dir : dir);
        w.AI.Possession = team;
        for(auto& p:w.Players) p.bSentOff=true;
    }
    Vec3 at(float x, float y=0, float z=0) const { return {dir*x,dir*y,z}; }
    FSimPlayer& put(int n,float x,float y=0,bool rival=false)
    {
        auto& p=w.Players[11*(rival?1-team:team)+n];
        p.bSentOff=false;
        p.Pos=at(x,y);
        p.Vel={};
        p.StunTimer=p.TouchCooldown=p.DecisionTimer=p.SettleTime=0;
        p.FacingYawRad=((dir>0)!=rival)?0:PI_F;
        p.Profile.ProficiencyMul=1;
        p.Stamina=95;
        return p;
    }
    void own(FSimPlayer& p)
    {
        w.Ball.OwnerIdx=w.Ball.LastTouchPlayerIdx=p.Index;
        w.Ball.LastTouchTeam=p.Team;
        w.Ball.Pos=p.Pos;
        w.Ball.Pos.Z=BallRadius;
        w.Ball.Vel={};
        w.AI.ShapeIn=0;
        w.PlanTeams(0);
    }
};

void support(Situation& f)
{
    auto& w=f.w;
    auto& passer=f.put(6,31.8f);
    for(int k=7;k<=10;++k)
    {
        auto& p=f.put(k,k==9?37:33,float((k%2?1:-1)*(k-6)*2));
        p.Profile.Pos=k==9?"CF":k==7?"AMF":k==8?"LWF":"RWF";
        p.Profile.RoleCode=1;
    }
    auto& pivot=f.put(5,23,5);
    pivot.Profile.Pos="DMF";pivot.Profile.RoleCode=2;
    f.put(0,50,0,true); f.put(2,42,2,true); f.put(3,41,-6,true); f.put(4,38,9,true);
    f.put(6,32.6f,1.8f,true); f.put(7,36,-2,true);
    f.own(passer);
    const auto& a=w.AI;
    const auto& def=a.Team[1-f.team];
    int n=0, far=0, cut=0;
    unsigned marked=0;
    Vec3 near{},away{};
    for(const auto& p:w.Players)
    {
        const auto& o=a.Orders[p.Index];
        if (!p.bSentOff && p.Team==f.team && Tactics::BoxRun(o.Job))
        {
            n+=o.Job==ETask::NearPost;far+=o.Job==ETask::FarPost;cut+=o.Job==ETask::Cutback;
            if(o.Job==ETask::NearPost) near=o.Target;
            if(o.Job==ETask::FarPost) away=o.Target;
            TEST(p.Index!=passer.Index && p.Index!=pivot.Index && !p.Profile.bIsGK);
            TEST(o.Target.X*f.dir < 42.1f);
        }
        if (!p.bSentOff && p.Team!=f.team && o.Job==ETask::Mark)
        {
            TEST(o.Opponent>=0 && o.Opponent!=passer.Index && o.Opponent<22);
            if(o.Opponent>=0 && o.Opponent<22)
            {
                TEST(!(marked & (1u<<o.Opponent)));
                marked|=1u<<o.Opponent;
            }
        }
    }
    TEST(n==1 && far==1 && cut==1);
    TEST(near.Y*away.Y<0 && (near-away).Len2D()>5);
    TEST(def.Presser>=0 && def.Cover>=0 && def.Presser!=def.Cover);
    TEST(marked!=0);
    if(def.Cover>=0) TEST(a.Orders[def.Cover].Target.X*f.dir > 32.f);
    const Vec3 projected=Tactics::InsideCover({-45.f,-14.f,0});
    TEST(projected.X>-45.f && projected.X<-40.f && projected.Y<0 && projected.Y>-7);
    w.Config.bContextualPlay=false;
    f.own(passer);
    int old=0;
    for(int i=f.team*11+1;i<(f.team+1)*11;++i)old+=Tactics::BoxRun(w.AI.Orders[i].Job);
    TEST(old==0);
}

void selection(Situation& f)
{
    auto& w=f.w;
    auto& shooter=f.put(9,32);
    auto& keeper=f.put(0,50.5f,0,true);
    shooter.Profile.bHasLongShot=false;
    shooter.Profile.Traits.PowerShot=false;
    shooter.Profile.LongShot=60;
    shooter.Profile.Dribbling=91;
    shooter.Profile.Finishing=90;
    f.own(shooter);
    auto choice=[&](){return w.ReadPlay(shooter,w.GetDifficultyParams(4));};
    const auto drive=choice();
    TEST(drive.Action==EChoice::Carry && drive.Target.X*f.dir>34.f);
    const float wait=Tactics::ShotPatience(shooter,21,.96f,.94f,.1f,.2f,.85f);
    shooter.Profile.bHasLongShot=true; shooter.Profile.LongShot=94;
    TEST(Tactics::ShotPatience(shooter,21,.96f,.94f,.1f,.2f,.85f)<wait);
    TEST(Tactics::ShotPatience(shooter,21,.96f,.32f,.1f,.2f,.85f)>wait);
    keeper.Pos=f.at(29,11);
    f.own(shooter);
    TEST(choice().Action==EChoice::Shoot);
    keeper.Pos=f.at(50.3f);
    shooter.Pos=f.at(46.3f,1.1f);
    f.put(8,39,-6);
    f.own(shooter);
    TEST(choice().Action==EChoice::Shoot);
    shooter.Pos=f.at(45.5f,11.6f);
    auto& free=f.put(8,41.7f,1.6f);
    shooter.Profile.Vision=95;
    const auto dir=free.Pos-shooter.Pos;
    shooter.FacingYawRad=std::atan2(dir.Y,dir.X);
    auto& back=f.put(2,48,-6,true);
    f.own(shooter);
    const auto square=choice();
    TEST(square.Receiver==free.Index && square.Action==EChoice::Cutback);
    back.Pos=(free.Pos+shooter.Pos)*.5f;
    f.own(shooter);
    const auto shut=choice();
    TEST(shut.Receiver!=free.Index || shut.Safety<square.Safety-.22f);
    free.Pos=f.at(49.8f,1.8f);
    f.own(shooter);
    TEST(choice().Receiver!=free.Index);
    std::printf("choice %d %.0f drive=%d square=%d/%.2f shut=%d/%.2f\n",f.team,f.dir,int(drive.Action),
        int(square.Action),square.Safety,int(shut.Action),shut.Safety);
}

void defend(Situation& f)
{
    auto& w=f.w;
    auto& shooter=f.put(9,40,-.1f);
    auto& block=f.put(2,42.1f,1.1f,true);
    auto& other=f.put(3,45,-2,true);
    f.put(0,51,0,true);
    f.own(shooter);
    shooter.AnimState=EActionAnim::KickShoot;
    FAssignment o{other.Pos,ETask::Press,1,-1};
    Tactics::ReactToShot(w,block,w.AI.Team[1-f.team],o,false,true);
    TEST(std::fabs(o.Target.Y)<.32f && o.Target.X*f.dir>41.f);
    block.Pos=f.at(38.9f,-.1f);
    const auto chase=f.at(6.2f);
    const auto slow=Tactics::ApproachBox(block,shooter,w.Ball.Pos,chase,-f.dir,.90f,false);
    TEST(Vec3::Dot2D(slow,chase)<Vec3::Dot2D(chase,chase)*.45f);
    w.Ball.OwnerIdx=-1;
    w.Ball.Pos=f.at(40,0,.45f);
    w.Ball.Vel=f.at(24);
    w.OnShotReleased(shooter,w.Ball.Vel,false);
    const auto id=w.ActiveShotId();
    block.Pos=f.at(42.1f,1.65f);
    w.Ball.Pos=f.at(42.1f,0,.45f);
    TEST(!w.BlockShot());
    block.Pos=f.at(42.1f,.05f);
    TEST(w.BlockShot());
    TEST(w.Ball.OwnerIdx<0 && w.Ball.LastTouchPlayerIdx==block.Index && w.Ball.Vel.X*f.dir<0);
    TEST(w.ActiveShotId()==id && w.TeamStats[f.team].Shots==1);
    w.PlanTeams(SimFixedDt);
    TEST(w.AI.Control.Kind==EBallSituation::Rebound && !w.AI.Control.Stable && w.AI.Control.Holder<0);
}

void angleSave(Situation& f)
{
    auto& w=f.w;
    auto& attacker=f.put(9,48.3f,9.f);
    auto& g=f.put(0,50.4f,3.f,true);
    attacker.Vel=f.at(4,-3);
    f.own(attacker);
    Vec3 set=Keeping::SetPosition(w,g,-f.dir);
    // At this depth the post-side keeper must still be between the two
    // rays. Test both flanks, both attacking teams and both attacking ends.
    const auto within=[&](Vec3 p){
        const float fraction=(p.X-w.Ball.Pos.X)/(PitchHalfX*f.dir-w.Ball.Pos.X);
        return fraction>0 && fraction<1 && std::fabs(p.Y-(1.f-fraction)*w.Ball.Pos.Y)<fraction*GoalHalfY;
    };
    TEST(within(set));
    attacker.Pos.Y*=-1; attacker.Vel.Y*=-1;
    f.own(attacker);
    const Vec3 other=Keeping::SetPosition(w,g,-f.dir);
    TEST(within(other));
    TEST(std::fabs(set.X-other.X)<.01f && std::fabs(set.Y+other.Y)<.01f);
    auto& b=w.Ball;
    b.OwnerIdx=-1;
    b.Pos=f.at(51.5f,3.7f,.45f);
    b.Vel=f.at(5.f,-20.f);
    const Vec3 axis=b.Vel.Norm2D();
    g.Pos=b.Pos+axis*.28f;g.Pos.Z=0;
    g.FacingYawRad=std::atan2(-axis.Y,-axis.X);
    w.OnShotReleased(attacker,b.Vel,false);
    auto id=w.ActiveShotId();
    TEST(id>0 && w.TeamStats[f.team].Shots==1);
    w.UpdateGoalkeeperAI(g,SimFixedDt,w.GetDifficultyParams(4));
    TEST(b.LastTouchPlayerIdx==g.Index && g.TouchCooldown>0.f);
    TEST(w.TeamStats[f.team].Shots==1);
}
void angleLimits(Situation& f)
{
    auto& w=f.w;
    auto& striker=f.put(9,50,8);
    auto& g=f.put(0,51.4f,3.5f,true);
    auto& b=w.Ball;
    b.OwnerIdx=-1;
    b.LastTouchTeam=f.team;
    b.LastTouchPlayerIdx=striker.Index;
    b.Vel=f.at(5.f,-20.f);
    b.Pos=f.at(51.f,3.7f,.45f);
    const Vec3 ray=b.Vel.Norm2D();
    g.FacingYawRad=std::atan2(-ray.Y,-ray.X);
    auto plane=[&](){return Keeping::ReadAngle(b,g,-f.dir,.3f);};
    TEST(plane().Angled);
    b.Vel=f.at(-5,-20);
    TEST(!plane().Angled);
    b.Vel=f.at(4,-4);
    TEST(!plane().Angled);
    b.Vel=f.at(18,-2);
    TEST(!plane().Angled);
    b.Vel=f.at(5,-20);
    g.FacingYawRad+=PI_F;
    TEST(!plane().Angled);
    g.FacingYawRad-=PI_F;
    w.OnShotReleased(striker,b.Vel,false);
    const Vec3 side(-ray.Y,ray.X,0);
    g.Pos=b.Pos+ray*.28f-side*2.15f;
    g.Pos.Z=0;
    w.UpdateGoalkeeperAI(g,SimFixedDt,w.GetDifficultyParams(4));
    TEST(g.TouchCooldown<=0 && b.LastTouchPlayerIdx==striker.Index && b.OwnerIdx<0);
    g.Pos=b.Pos+ray*.28f;
    g.Pos.Z=0;
    b.Pos.Z=3.1f;
    w.UpdateGoalkeeperAI(g,SimFixedDt,w.GetDifficultyParams(4));
    TEST(g.TouchCooldown<=0 && b.LastTouchPlayerIdx==striker.Index && b.OwnerIdx<0);
    b.Pos.Z=.35f;
    g.TouchCooldown=.2f;
    w.UpdateGoalkeeperAI(g,SimFixedDt,w.GetDifficultyParams(4));
    TEST(b.LastTouchPlayerIdx==striker.Index && b.OwnerIdx<0);
}
void closeLine(Situation& f)
{
    auto& w=f.w;
    auto& holder=f.put(9,39);
    auto& cover=f.put(2,42,2,true);
    auto& keeper=f.put(0,51,1,true);
    f.own(holder);
    const auto goal=f.at(52.5f);
    const auto request=f.at(39.05f,.08f);
    auto screen=[&](float skill)
    {
        return Tactics::ScreenFirst(cover,holder,w.Ball.Pos,goal,skill,.16f,request);
    };
    TEST((screen(.9f)-holder.Pos).Len2D()>(screen(.1f)-holder.Pos).Len2D()+.5f);
    TEST(screen(1).X*f.dir<cover.Pos.X*f.dir && std::fabs(screen(1).Y)<.12f);
    // Step into the challenge if the ball is exposed.
    w.Ball.Pos=f.at(40.1f);
    TEST((screen(1)-request).Len2D()<.001f);
    w.Ball.Pos=f.at(39);
    cover.Pos=f.at(37,1);
    TEST((screen(1)-request).Len2D()<.001f);
    cover.Pos=f.at(42,.61f);
    holder.AnimState=EActionAnim::KickShoot;
    auto& plan=w.AI.Team[1-f.team];
    plan.Presser=cover.Index;
    const Vec3 before=cover.Pos;
    const auto diff=w.GetDifficultyParams(4);
    for(int tick=0;tick<11;++tick)w.MoveToTask(cover,SimFixedDt,diff);
    TEST(std::fabs(cover.Pos.Y)<.535f && std::fabs(cover.Pos.X-before.X)<.04f);
    TEST(cover.Vel.Len2D()<1.8f && w.Ball.OwnerIdx==holder.Index);
    const auto oldTeam=holder.Team;
    w.Ball.OwnerIdx=-1;
    w.Ball.Vel=f.at(23,0,.35f);
    w.OnShotReleased(holder,w.Ball.Vel,false);
    w.AI.Control.Kind=EBallSituation::Shot;
    plan.Chaser=keeper.Index;
    bool touched=false;
    for(int tick=0;tick<10&&!touched;++tick)
    {
        w.MoveToTask(cover,SimFixedDt,diff);
        w.Ball.Pos+=w.Ball.Vel*SimFixedDt;
        touched=w.BlockShot();
    }
    TEST(touched && w.Ball.LastTouchPlayerIdx==cover.Index && w.Ball.OwnerIdx<0);
    TEST(w.TeamStats[oldTeam].Shots==1 && plan.Chaser==keeper.Index);
}
void across(Situation& f)
{
    auto& w=f.w;
    auto& holder=f.put(10,47,14);
    auto& runner=f.put(9,40.5f,6.5f);
    runner.Profile.Pos="CF";
    runner.Profile.RoleCode=1;
    runner.Vel=f.at(4.1f,-3.3f);
    auto& keeper=f.put(0,51,0,true);
    auto& cover=f.put(2,49,-7,true);
    f.own(holder);
    Vec3 target;
    auto meet=[&]() {
        return Tactics::MeetAcross(w,holder,runner,ETask::NearPost,f.dir,
            (runner.Pos-w.Ball.Pos).Len2D(),.8f,target);
    };
    TEST(meet());
    TEST(target.X*f.dir>42.f && target.X*f.dir<=48.8f && std::fabs(target.Y)<6.5f);
    auto lane=[&](){return Tactics::Lane(w,f.team,w.Ball.Pos,target,.75f,.14f,false);};
    TEST(lane()>.42f);
    cover.Pos=(target+w.Ball.Pos)*.5f;
    TEST(lane()<.42f);
    cover.bSentOff=true;
    keeper.Pos=target;
    TEST(lane()<.42f);
    runner.Vel={};
    TEST(!meet());
    runner.Vel=f.at(-4,3);
    TEST(!meet());
    runner.Vel=f.at(4.1f,-3.3f);
    runner.Profile.RoleCode=2;
    TEST(!meet());
    runner.Profile.RoleCode=1;
    w.Ball.Pos=f.at(47,4);
    TEST(!meet());
}
void lanes(Situation& f)
{
    auto& w=f.w;
    auto& holder=f.put(10,46,12);
    auto& runner=f.put(8,41,2);
    f.put(0,51,0,true);
    f.own(holder);
    const Vec3 focus(-46,-12,0);
    const auto basic=Tactics::InsideCover(focus);
    auto help=[&](){return Tactics::CutbackCover(w,1-f.team,focus,-f.dir);};
    const Vec3 target=help();
    const Vec3 lane=(runner.Pos*(-f.dir)-focus).Norm2D();
    auto off=[&](Vec3 p){return (p-focus-lane*Vec3::Dot2D(p-focus,lane)).Len2D();};
    TEST(off(target)<off(basic));
    TEST((target-focus).Len2D()>3.f && (target-focus).Len2D()<7.f);
    runner.bSentOff=true;
    TEST((help()-basic).Len2D()<.02f);
    runner.bSentOff=false;
    const Vec3 occupied[]={f.at(40,5),f.at(40,-4)};
    const auto offer=Tactics::FindPocket(w,runner,2,{40,-4,0},f.dir,40.36f,{},occupied)*f.dir;
    TEST((offer-occupied[1]).Len2D()>2.5f && offer.X*f.dir<=40.02f);
}
void closeShot(Situation& f)
{
    auto& w=f.w;
    auto& watch=f.put(2,45,.42f,true);
    auto& keeper=f.put(0,51,0,true);
    auto& striker=f.put(9,39);
    auto& plan=w.AI.Team[1-f.team];
    plan.Presser=plan.Cover=-1;
    plan.Chaser=keeper.Index;
    w.Ball.LastTouchPlayerIdx=striker.Index;
    w.Ball.OwnerIdx=-1;
    w.Ball.Pos=f.at(39.3f,0,.3f);
    w.Ball.Vel=f.at(23,0,1);
    w.AI.Control.Kind=EBallSituation::Shot;
    FAssignment task{f.at(42,-4),ETask::Mark,.85f,striker.Index};
    auto tries=[&]()
    {
        auto request=task;
        bool ok=Tactics::ReactToShot(w,watch,plan,request,false,false);
        if(ok) TEST(std::fabs(request.Target.Y)<.05f && request.Effort>.98f);
        else TEST((request.Target-task.Target).Len2D()<.01f);
        return ok;
    };
    TEST(tries());
    watch.Pos=f.at(45,2.8f);
    TEST(!tries());
    watch.Pos=f.at(45,.42f);
    w.Ball.Vel.Z=14.f;
    TEST(!tries());
    w.Ball.Vel=f.at(-23);
    TEST(!tries());
    w.AI.Control.Kind=EBallSituation::Rebound;
    w.Ball.Vel=f.at(23);
    TEST(!tries());
    TEST(w.Ball.OwnerIdx<0 && plan.Chaser==keeper.Index && w.Ball.LastTouchPlayerIdx==striker.Index);
}
void scramble(Situation& f)
{
    auto& w=f.w;
    auto& striker=f.put(9,44,-1.1f);
    f.put(10,42.6f,1.55f);f.put(8,40,-4);
    f.put(0,51,0,true); f.put(2,45.9f,1.15f,true); f.put(3,47.5f,-2.f,true); f.put(7,43.8f,3.f,true);
    auto& ball=w.Ball;
    ball.Pos=f.at(45,0,.13f);
    ball.Vel=f.at(-.12f);
    ball.OwnerIdx=-1;
    ball.LastTouchPlayerIdx=11*(1-f.team);
    ball.LastTouchTeam=1-f.team;
    w.AI.ReboundTime=1.f;
    w.PlanTeams(SimFixedDt);
    TEST(w.AI.Control.Kind==EBallSituation::Rebound && !w.AI.Control.Stable);
    for(int t=0;t<2;++t)
    {
        const auto& plan=w.AI.Team[t];
        TEST(plan.Chaser>=0 && plan.Second>=0 && plan.Chaser!=plan.Second);
        if(plan.Second>=0)
        {
            const auto& o=w.AI.Orders[plan.Second];
            TEST(o.Job==ETask::SecondBall);
            TEST((o.Target-w.AI.Control.Point).Len2D()<3.65f);
        }
    }
    int old=w.AI.Team[f.team].Chaser;
    if(old>=0)w.Players[old].bSentOff=true;
    ball.Vel=f.at(-1.5f,5.f,.4f);
    ball.LastTouchPlayerIdx=11*(1-f.team)+2;
    w.PlanTeams(SimFixedDt);
    TEST(w.AI.Team[f.team].Chaser!=old && w.AI.Team[f.team].Second!=old);
    striker.bSentOff=false;
    f.own(striker);
    TEST(w.AI.Team[f.team].Chaser==-1 && w.AI.Control.Holder==striker.Index);
}

void anticipate(Situation& f)
{
    auto& w=f.w;
    auto& ball=w.Ball;
    auto& attacker=f.put(9,44.5f);
    auto& back=f.put(3,45.5f,0,true);
    auto& keeper=f.put(0,50.4f,-1,true);
    ball.Pos=f.at(45,0,.16f);
    ball.Vel=f.at(-.08f);
    ball.OwnerIdx=-1;
    ball.LastTouchPlayerIdx=keeper.Index;
    ball.LastTouchTeam=keeper.Team;
    w.AI.ReboundTime=1.f;
    w.PlanTeams(0);
    for (auto* p:{&attacker,&back})
    {
        TEST(w.AI.Team[p->Team].Chaser==p->Index);
        TEST(w.AI.Team[p->Team].ReboundRead==0);
        w.BeginReception(*p,false);
    }
    const float firstA=attacker.DecisionTimer,firstD=back.DecisionTimer;
    for(int k=0;k<20;++k) w.PlanTeams(SimFixedDt);
    const uint64_t seq=w.BallEventSerial();
    for (auto* p:{&attacker,&back})
    {
        auto& plan=w.AI.Team[p->Team];
        TEST(plan.ReboundRead>.30f);
        const float initial=p==&attacker ? firstA:firstD;
        w.BeginReception(*p,false);
        TEST(p->DecisionTimer<initial && p->DecisionTimer>=.025f);
        TEST(w.AI.PreScannedPlayer==-1 && w.AI.Choices[p->Index].Receiver==-1);
        const float face=p->FacingYawRad;
        p->FacingYawRad=face+PI_F;
        w.BeginReception(*p,false);
        TEST(p->DecisionTimer==initial);
        p->FacingYawRad=face;
        const Vec3 point=plan.ChasePoint;
        plan.ChasePoint+=f.at(0,3);
        w.BeginReception(*p,false);
        TEST(p->DecisionTimer==initial);
        plan.ChasePoint=point;
    }
    TEST(ball.OwnerIdx==-1 && seq==w.BallEventSerial() && !w.AI.Control.Stable);
    // An event between the most recent scan and actual contact cancels
    // preparation even if the same player is still nearest.
    w.RecordBallEvent(EBallEventKind::BlockDeflect,back.Index,ball.Vel,ball.Vel,ball.Pos);
    w.BeginReception(attacker,false);
    TEST(attacker.DecisionTimer==firstA);
    w.PlanTeams(0);
    TEST(w.AI.Team[f.team].ReboundRead==0 && w.AI.Team[1-f.team].ReboundRead==0);
    const int home=f.team==0?attacker.Index:back.Index;
    w.Config.bHumanControlsHome=true;
    w.Players[home].DecisionTimer=.86f;
    w.BeginReception(w.Players[home],false);
    TEST(w.Players[home].DecisionTimer==.86f);
}
void lanesAfterShot(Situation& f)
{
    auto& w=f.w;
    auto& first=f.put(9,40,2);
    auto& second=f.put(8,41,4);
    auto& extra=f.put(7,37,6);
    auto& keeper=f.put(0,51,0,true);
    auto& cover=f.put(3,48,-1,true);
    w.Ball.Pos=f.at(41,0,.4f);
    w.Ball.Vel=f.at(20,0,1);
    w.Ball.OwnerIdx=-1;
    auto& read=w.AI.Control;
    read.Kind=EBallSituation::Shot;
    auto& plan=w.AI.Team[f.team];
    plan.Second=extra.Index;
    FAssignment nearRun{f.at(44,4),ETask::NearPost,.85f,-1};
    FAssignment farRun{f.at(44,-4),ETask::FarPost,.85f,-1};
    FAssignment follow{f.at(46,-1.9f),ETask::SecondBall,.85f,-1};
    Tactics::ReactToShot(w,first,plan,nearRun,false,false);
    Tactics::ReactToShot(w,second,plan,farRun,false,false);
    Tactics::ReactToShot(w,extra,plan,follow,false,false);
    TEST(nearRun.Target.Y*f.dir>2 && farRun.Target.Y*f.dir<-2);
    TEST((follow.Target-f.at(46,-1.9f)).Len2D()<.01f && follow.Effort>.99f);
    // A defender first guards the line, then covers the side of a loose
    // rebound when both teams have a chance of getting there.
    auto& defend=w.AI.Team[1-f.team];
    defend.Chaser=keeper.Index;
    read.Claim[1-f.team].Player=keeper.Index;
    read.Point=f.at(45.5f);
    read.Kind=EBallSituation::Rebound;
    read.Contested=true;
    w.Config.bEnableTeamShapeTemplates=false;
    w.AssignContest(1-f.team);
    TEST(defend.Second==cover.Index && w.AI.Orders[cover.Index].Target.X*f.dir>50.f);
    w.Ball.Vel=f.at(-3);
    w.AssignContest(1-f.team);
    TEST(defend.Second==cover.Index && w.AI.Orders[cover.Index].Target.X*f.dir<49.f);
    TEST(w.AI.Orders[cover.Index].Target.X*f.dir>read.Point.X*f.dir);
    TEST(w.Ball.OwnerIdx==-1 && defend.Chaser==keeper.Index);
}
void ricochet(Situation& f)
{
    // Same position and same available players. Only the ball changes
    // direction, inside a normal nine-step shape interval.
    auto& w=f.w;
    auto& ball=w.Ball;
    int front[2]={f.put(8,43.2f,-4.f).Index,f.put(10,43.2f,4.f).Index};
    int backs[2]={f.put(2,44.9f,-4.f,true).Index,f.put(3,44.9f,4.f,true).Index};
    f.put(9,37,0); f.put(5,36.7f,1,true); f.put(0,51.9f,0,true);
    ball.Pos=f.at(44,0,.32f);
    ball.OwnerIdx=-1;
    ball.LastTouchPlayerIdx=backs[0];
    ball.LastTouchTeam=1-f.team;
    w.AI.ReboundTime=.9f;
    const auto turns=w.AI.Turnovers;
    for(int k:{0,1})
    {
        const float side=k==0?-1.f:1.f;
        ball.Vel=f.at(0,6.6f*side,.1f);
        w.PlanTeams(SimFixedDt);
        const auto& c=w.AI.Control;
        TEST(c.Kind==EBallSituation::Rebound && c.Holder==-1 && !c.Stable);
        TEST(w.AI.Team[f.team].Chaser==front[k]);
        TEST(w.AI.Team[1-f.team].Chaser==backs[k]);
        for(int team:{0,1})
        {
            const auto& p=w.AI.Team[team];
            TEST(p.ChasePoint.Y*f.dir*side>1.f && p.Chaser!=p.Second);
            TEST(c.Claim[team].Player==p.Chaser);
        }
        TEST(ball.OwnerIdx==-1 && ball.LastTouchPlayerIdx==backs[0] && w.AI.Turnovers==turns);
    }
}
void highBall(Situation& f)
{
    auto& w=f.w;
    auto& target=f.put(9,29.6f,-.2f);
    auto& mate=f.put(6,8,8);
    auto& rival=f.put(3,38,7,true);
    f.put(0,51,0,true);
    auto& b=w.Ball;
    b.OwnerIdx=-1; b.LastTouchPlayerIdx=mate.Index; b.LastTouchTeam=f.team;
    b.Pos=f.at(29.64f,-.21f,2.10f);
    b.Vel=f.at(14.f,0,-2.55f);
    target.Vel=f.at(3);
    target.Profile.FirstTouch=target.Profile.Heading=target.Profile.Balance=90;
    w.PlanTeams(0);
    const auto free=Tactics::Header(w,target,false,42);
    TEST(free.Action==EChoice::Carry && free.Receiver==-1);
    TEST((free.Target-b.Pos).Len2D()<3.5f && free.Target.X*f.dir>30);
    const Vec3 start=b.Pos;
    TEST(Tactics::Header(w,target,true,42).Action!=EChoice::Carry);
    rival.Pos=f.at(31.4f,0);
    TEST(Tactics::Header(w,target,false,42).Action!=EChoice::Carry);
    rival.Pos=f.at(34.f,.05f);
    rival.Vel=f.at(-6.f);
    TEST(Tactics::Header(w,target,false,42).Action!=EChoice::Carry);
    rival.Pos=f.at(39,8);
    rival.Vel={};
    w.Config.bContextualPlay=false;
    TEST(Tactics::Header(w,target,false,42).Action==EChoice::Clear);
    w.Config.bContextualPlay=true;
    b.Pos=f.at(-46,0,2.f);
    TEST(Tactics::Header(w,target,false,42).Action==EChoice::Clear);
    b.Pos=f.at(50.7f,4,2.f);
    TEST(Tactics::Header(w,target,false,51).Action!=EChoice::Carry);
    b.Pos=start;
    const int passes=w.TeamStats[f.team].PassesAttempted;
    const auto serial=w.BallEventSerial();
    w.StepAllPlayers(SimFixedDt,{});
    TEST(w.BallEventSerial()>serial);
    if(w.BallEventSerial()>serial)TEST(w.BallEventAt(serial+1)->Kind==EBallEventKind::HeadTouch);
    TEST(w.TeamStats[f.team].PassesAttempted==passes && w.TeamStats[f.team].Clearances==0);
    TEST(b.OwnerIdx<0 && b.LastTouchPlayerIdx==target.Index && !w.ActivePass.bActive);
    TEST(b.Vel.Len2D()>1.f && b.Vel.Len2D()<9.f);
    TEST(Tactics::WaitForDrop(target,f.at(36.4f,8.8f),f.dir));
    TEST(!Tactics::WaitForDrop(target,f.at(46.4f),f.dir));
    TEST(!Tactics::WaitForDrop(rival,f.at(36.4f,8.8f),-f.dir));
}

void knockDown(Situation& f)
{
    auto& w=f.w;
    auto& winner=f.put(9,29);
    auto& mate=f.put(7,36.8f);
    auto& beaten=f.put(2,29.86f,0,true);
    auto& waiting=f.put(4,33.23f,0,true);
    waiting.bSentOff=true;
    f.put(0,51,0,true);
    w.Ball.OwnerIdx=-1;
    w.Ball.LastTouchPlayerIdx=mate.Index;
    w.Ball.LastTouchTeam=f.team;
    w.Ball.Pos=f.at(29,0,2.04f);
    w.Ball.Vel=f.at(12,0,-3);
    w.AI.Control.Kind=EBallSituation::Aerial;
    auto pick=[&](){return Tactics::Header(w,winner,true,39,nullptr,nullptr,nullptr,nullptr,beaten.Index);};
    const Vec3 at=f.at(36.8f,0,.39f);
    auto lane=[&](int j){return Tactics::HeadLane(w,f.team,at,.68f,j);};
    TEST(lane(beaten.Index)>.8f && lane(-1)<.36f);
    const auto open=pick();
    TEST(open.Action==EChoice::Layoff && open.Receiver==mate.Index);
    waiting.bSentOff=false;
    TEST(lane(beaten.Index)<.36f && pick().Receiver!=mate.Index);
    // The same player who lost the duel is able to play a later ball.
    waiting.bSentOff=true;
    beaten.Pos=f.at(34.2f);
    TEST(lane(beaten.Index)<.36f && pick().Receiver!=mate.Index);
    beaten.Pos=f.at(29.86f);
    w.Config.bContextualPlay=false;
    TEST(pick().Action==EChoice::Clear);
    w.Config.bContextualPlay=true;
    mate.Pos=f.at(40.5f);
    TEST(pick().Receiver!=mate.Index);
    TEST(w.Ball.OwnerIdx<0 && w.TeamStats[f.team].PassesAttempted==0);
}
void exitRisk(Situation& f)
{
    auto& w=f.w;
    auto& back=f.put(3,-39,3);
    auto& target=f.put(8,-3,3);
    auto& rival=f.put(9,-35.5f,3,true);
    f.put(0,-49,-1);
    f.own(back);
    const FBallChoice chip{EChoice::Loft,target.Index,target.Pos,0,0,.94f};
    const float time=Tactics::AirTime(36.f,chip.Power,false);
    auto block=[&](){return Tactics::BuildLane(w,back,chip,time,.18f,f.dir).Block;};
    const float risk=block();
    TEST(risk>.75f);
    rival.Pos=f.at(-35.5f,11);
    TEST(block()<.1f);
    rival.Pos=f.at(-20,3);
    TEST(block()<risk*.5f);
}
void manual(Situation& f)
{
    auto& w=f.w;
    auto& target=f.put(9,39,1.1f);
    f.put(0,51,0,true);
    w.Config.bHumanControlsHome=f.team==0;
    w.HumanControlledIdx=target.Index;
    f.own(target);
    target.DecisionTimer=.81f;
    w.BeginReception(target,true);
    if(f.team==0)
    {
        TEST(target.DecisionTimer==.81f);
        w.StepAllPlayers(SimFixedDt,{});
        TEST(!target.WindTicks && w.TeamStats[0].Shots==0 && w.Ball.OwnerIdx==target.Index);
    }
    else TEST(target.DecisionTimer<.81f);
}
}
int main(int argc,char** argv)
{
    if(argc!=2)return 2;
    auto sides=load(argv[1]);
    for(int t:{0,1}) for(float d:{-1.f,1.f})
        for(auto test:{support,selection,defend,angleSave,angleLimits,across,lanes,closeLine,closeShot,scramble,anticipate,lanesAfterShot,ricochet,highBall,knockDown,exitRisk,manual})
        {
            auto f=std::make_unique<Situation>(sides,t,d);
            test(*f);
        }
    std::printf("Penalty area: %d checks, %d failures\n",checks,errors);
    return errors?1:0;
}
