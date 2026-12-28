// Offline read-only observer for paired, full-length matches. No rule or RNG hooks.
#include "BoxFixture.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <string>

// Old review inputs predate temporary treatment off the pitch.
template<class Player>
static bool absentFromPlay(const Player& p)
{
    if constexpr (requires { p.Unavailable(); }) return p.Unavailable();
    else return p.bSentOff;
}

namespace
{
using Phase = EMatchPhase;
using Kind = EBallEventKind;
// areaReview.py reads these fields from both revisions, including releases
// predating the optional cushioned-touch event. Fail if enum numbering drifts.
static_assert(int(Kind::KickPass)==1 && int(Kind::KickClear)==2 && int(Kind::KickHeader)==5 &&
              int(Kind::GroundTouch)==10 && int(Kind::BlockDeflect)==12 && int(Kind::DuelSqueeze)==13 &&
              int(Kind::KeeperBlunder)==14 && int(Kind::KeeperParryWide)==16 && int(Kind::KeeperSpill)==17 &&
              int(Kind::KeeperPunch)==19 && int(Kind::PostOrBar)==20 && int(Kind::GoalLineCross)==22 &&
              int(Kind::BoundaryOut)==23 && int(Kind::Whistle)==24 && int(Kind::Offside)==26 &&
              int(ESetPieceType::GoalKick)==4);
static_assert([]<class Event>() {
    if constexpr(requires { Event::HeadTouch; }) return int(Event::HeadTouch)==28;
    else return true;
}.operator()<Kind>());

bool inside(Vec3 x)
{
    return x.X >= PitchHalfX-16.5f && x.X <= PitchHalfX && std::abs(x.Y) <= GoalHalfY+16.5f;
}

struct Stats
{
    int hold=0, support=0, crowded=0, contact=0, free=0, screen=0, second=0, bodies=0;
};

void observe(const Squads &sides, int game, int offset, bool grid, std::ostream &events, std::ostream &out)
{
    FSimMatchWorld w;
    const BoxFixture f(w,sides,game,offset,grid);
    const auto &a=w.GetTacticalState();
    uint64_t cursor=0;
    int seq=0,lastOwner=-1,lastStable=-1,active=0;
    Stats stats[2]{};
    bool wasInside=false;
    int lastStep=0;
    size_t calls=0;
    for(int tick=1;tick<150000 && w.Phase!=Phase::FullTime;++tick)
    {
        const bool live=w.Phase==Phase::LivePlay;
        const auto start=w.Phase;
        lastStep=tick;
        const auto oldOwner=w.Ball.OwnerIdx;
        const int attack=w.HomeAttackDir;
        const int set=start==Phase::SetPiece?int(w.SetPieceType):0;
        const auto shots=w.HomeShots+w.AwayShots;
        if (!live) { lastOwner=lastStable=-1; }
        w.Step(SimFixedDt,{});
        const auto &ball=w.Ball;
        const bool now=w.Phase==Phase::LivePlay;
        if(!live && now)++seq;
        const bool area=inside(ball.Pos * (ball.Pos.X>0 ? 1.f : -1.f));
        const int att=ball.Pos.X*attack>0?0:1;
        const int own=ball.OwnerIdx;
        const int held=own>=0 && a.Control.Holder==own && a.Control.Stable?own:-1;
        if (now) ++active;
        auto record=[&](Vec3 pos,int kind,int player,int shot,unsigned id,float xg,int extra=0)
        {
            const int team=pos.X*attack>0?0:1;
            const float sign=team?-float(attack):float(attack);
            // Z is always height above the turf, including in the second half.
            const Vec3 spot=pos*sign;
            int in=0,back=0,closeA=0,closeD=0,mark=0;
            for(const auto &p:w.Players)
            {
                if(absentFromPlay(p)||p.Profile.bIsGK)continue;
                const bool at=inside(p.Pos*sign), near=(p.Pos-pos).Len2D()<4.f;
                if(p.Team==team) {in+=at;closeA+=near;}
                else {back+=at;closeD+=near;mark+=at&&a.Orders[p.Index].Job==ETask::Mark;}
            }
            // Measure the angle which was available when the ball left the
            // foot. A nearby man recovering from behind does not screen it.
            const auto &keeper=w.Players[(1-team)*11];
            const Vec3 goal{sign*PitchHalfX,0,0};
            const Vec3 axis=(goal-pos).Norm2D();
            int line=0;
            float gap=25.f;
            if(shot)
                for(const auto& p:w.Players)
                {
                    if(absentFromPlay(p) || p.Team==team || p.Profile.bIsGK) continue;
                    const Vec3 offset=p.Pos-pos;
                    const float front=Vec3::Dot2D(offset,axis);
                    if(front<.1f || front>(goal-pos).Len2D()) continue;
                    const float side=(offset-axis*front).Len2D();
                    line+=side<=1.2f;
                    gap=std::min(gap,side);
                }
            events<<f.key<<','<<tick<<','<<seq<<','<<kind<<','<<player<<','<<team<<','<<set<<','<<spot.X<<','<<spot.Y
                  <<','<<pos.Z<<','<<shot<<','<<id<<','<<xg<<','<<in<<','<<back<<','<<closeA<<','<<closeD<<','<<mark
                  <<','<<(player<0?-1:int(a.Choices[player].Action))<<','<<int(a.Control.Kind)<<','<<extra<<','<<w.Half
                  <<','<<int(a.Control.Stable)<<','<<int(a.Control.Contested)<<','<<a.Control.Advantage
                  <<','<<(player<0?-1:a.Choices[player].Receiver)<<','<<w.HomeGoals<<','<<w.AwayGoals
                  <<','<<keeper.Pos.X*sign<<','<<keeper.Pos.Y*sign<<','<<keeper.Vel.Len2D()<<','<<keeper.RecoverTime
                  <<','<<keeper.ReboundWindow<<','<<int(absentFromPlay(keeper))<<','<<line<<','<<gap<<'\n';
        };
        int counted=shots;
        while(cursor<w.BallEventSerial())
        {
            const auto *e=w.BallEventAt(++cursor);assert(e);
            auto* chain=w.ShotChainAt(e->ShotId);
            const bool launch=chain && chain->LaunchEventId==cursor;
            const auto k=e->Kind;
            if(launch)++counted;
            if (k==Kind::GroundBounce)continue;
            assert(e->Actor>=-1 && e->Actor<22);
            int shot=!launch?0:chain->bPenalty?4:start==Phase::SetPiece?3:k==Kind::KickHeader?2:1;
            record(e->Position,int(k),e->Actor,shot,e->ShotId,launch?chain->XG:0,
                   k==Kind::GoalLineCross ? int(w.LastGoalWasOwnGoal()) : int(e->KeeperClass));
        }
        while(calls<w.Ref.Log.size())
        {
            const auto& x=w.Ref.Log[calls++];
            if(x.F.Penalty || (std::abs(x.F.At.X)>=35.f && std::abs(x.F.At.Y)<=21.f))
                record(x.F.At,-5,x.F.Offender,0,x.F.Step,0,int(x.F.Why)+100*int(x.Outcome)+(x.F.Penalty?1000:0));
        }
        // Scorekeepers can rescind an invalid penalty or add a score that had
        // no launch event. Keep physical contacts separate from official totals.
        const int adjustment=w.HomeShots+w.AwayShots-counted;
        if(adjustment)record(ball.Pos,-3,-1,0,0,0,adjustment);
        if(!live)wasInside=false;
        if(!now) continue;
        if (area && !wasInside && live && own>=0 && oldOwner==own && own/11==att)
            record(ball.Pos,-4,own,0,0,0);
        wasInside=area;
        if (own>=0 && own!=lastOwner) record(ball.Pos,-1,own,0,0,0);
        if (held>=0 && held!=lastStable) record(ball.Pos,-2,held,0,0,0);
        lastOwner=own;lastStable=held;
        if (!area)continue;
        auto &t=stats[att];
        const float dir=att?-float(attack):float(attack);
        const bool attacking=own>=0 && own/11==att;
        t.hold+=attacking;
        t.contact+=a.Control.Kind==EBallSituation::BodyDuel;
        t.free+=own<0 && (a.Control.Kind==EBallSituation::Rebound || a.Control.Kind==EBallSituation::Loose);
        int forwards=0,nearA=0,nearD=0,cover=0;
        for (const auto &p:w.Players)
        {
            if(absentFromPlay(p)||p.Profile.bIsGK)continue;
            const bool close=(p.Pos-ball.Pos).Len2D()<4.f;
            if (p.Team==att){forwards+=inside(p.Pos*dir);nearA+=close;}
            else {nearD+=close;cover+=inside(p.Pos*dir) && a.Orders[p.Index].Job==ETask::Mark;}
        }
        t.support+=attacking && forwards>=3;
        t.screen+=attacking && cover>=1;
        t.crowded+=attacking && nearD>=1;
        t.bodies+=attacking&&nearD>=2&&nearA>=2;
        t.second+=own<0 && nearA && nearD && (a.Control.Kind==EBallSituation::Rebound || a.Control.Kind==EBallSituation::Loose);
    }
    assert(w.Phase==Phase::FullTime && !w.Ref.Abandoned);
    for(int i=0;i<2;i++)
    {
        const auto &t=stats[i];const auto &k=w.TeamStats[i];
        out<<f.key<<','<<f.seed<<','<<i<<','<<f.clubs[i]<<','<<f.boards[i]<<','<<f.tier<<','<<f.field<<','<<int(w.Config.Tactics[i].Style)<<','<<active
           <<','<<(i?w.AwayGoals:w.HomeGoals)<<','<<k.Shots<<','<<k.ShotsOnTarget<<','<<k.XG<<','<<k.PassesAttempted<<','<<k.PassesCompleted
           <<','<<k.Fouls<<','<<k.Offsides<<','<<k.Corners<<','<<t.hold<<','<<t.support<<','<<t.crowded<<','<<t.contact<<','<<t.free
           <<','<<t.screen<<','<<t.second<<','<<t.bodies<<','<<w.AnomalyMask()<<','<<lastStep
           <<','<<k.Tackles<<','<<k.Clearances<<','<<k.PenaltiesWon<<','<<k.YellowCards<<','<<k.RedCards
           <<','<<k.DisallowedGoals<<'\n';
    }
}
}
int main(int argc,char **argv)
{
    if(argc!=6)return 2;
    const auto squads=load(argv[1]);
    const std::string folder=argv[2];
    const int pairs=std::atoi(argv[3]),offset=std::atoi(argv[4]);
    const std::string mode=argv[5];
    assert((mode=="grid"||mode=="dev") && pairs>0 && pairs<=500 && offset>0 && offset<900000000);
    std::ofstream out(folder+"/area.csv"),events(folder+"/events.csv");
    assert(out&&events);
    out<<"key,seed,team,club,board,tier,field,style,active,goals,shots,sot,xg,passes,complete,fouls,offsides,corners,hold,support,crowded,contact,free,screen,second,bodies,alarm,duration,tackles,clearances,penalties,yellow,red,disallowed\n";
    events<<"key,step,phase,kind,actor,att,set,x,y,z,shot,id,xg,attackers,defenders,nearA,nearD,marks,action,situation,detail,half,stable,contested,edge,receiver,home,away,gx,gy,gpace,grecover,gspill,gout,line,gap\n"<<std::fixed<<std::setprecision(5);
    for(int game=0;game<2*pairs;game++) observe(squads,game,offset,mode=="grid",events,out);
    assert(out&&events);
    std::printf("Finished %d matches %s\n",pairs*2,mode.c_str());
}
