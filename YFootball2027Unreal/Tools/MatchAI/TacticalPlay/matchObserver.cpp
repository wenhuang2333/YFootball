// Read only. Compile this exact observer against both snapshots. No time/candidate peeking by the AI.
#include "ForecastFixture.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <cstdlib>
#include <cstdio>
#include <cmath>
#include <string>
#include <vector>

using Kind = EBallEventKind;
using Action = EChoice;
using Set = ESetPieceType;
using Phase = EMatchPhase;

#include "Sequences.h"
#include "Pursuit.h"

// Old review inputs predate temporary treatment off the pitch.
template<class Player>
static bool absentFromPlay(const Player& p)
{
    if constexpr (requires { p.Unavailable(); }) return p.Unavailable();
    else return p.bSentOff;
}

namespace
{
struct Shot
{
    int tick = 0, team = 0, player = -1, kind = 0, tier = 0, goal = 0, gk = 0, block = 0, post = 0, glove = 0,
        parried = 0;
    unsigned id = 0;
    float x = 0, y = 0, z = 0, d = 0, angle = 0, keeper = 0, offset = 0, nearest = 0, speed = 0, xg = 0;
};
struct Team
{
    int actions[13]{}, release[13]{}, received[13]{}, ahead[13]{};
    int cornerShort = 0, fkDirect = 0, pen = 0, high = 0, box = 0;
    int keeper = 0, punt = 0, claims = 0, punches = 0, saves = 0, glances = 0;
    int finished[13]{}, toFoot[13]{}, ownFirst[13]{}, head[13]{}, blocked[13]{}, out[13]{};
    int quickTurns = 0, counters = 0, guarded = 0;
    int fast = 0, hold = 0, spells = 0, third = 0;
    int pre = 0, scan = 0, collect = 0;
    int duration = 0;
};
struct Pass
{
    int team = -1, idx = -1, to = -1, action = -1;
    float line = 0;
    int step = 0;
    Vec3 from{}, towards{};
    int stance = -1;
    float flight = 0;
};
static float lineAt(const FSimMatchWorld &w, int team, float dir, int actor)
{
    const auto &law = w.Ref.Lines[team];
    if (law.Step == w.WorldStep() && law.Passer == actor && law.Active) return law.Line;
    float hi = -100, lo = -100;
    for (auto &p : w.Players)
        if (p.Team != team && !absentFromPlay(p))
        {
            const float x = dir * p.Pos.X;
            lo = std::max(lo, std::min(hi, x));
            hi = std::max(x, hi);
        }
    return std::max(0.f, std::max(w.Ball.Pos.X * dir, lo));
}
static FILE *openCSV(const std::string &prefix, const char *file, const char *head)
{
    auto *f = std::fopen((prefix + "/" + file + ".csv").c_str(), "w");
    if (!f)
    {
        std::perror(file);
        std::exit(2);
    }
    std::fprintf(f, "%s\n", head);
    return f;
}
}

int main(int argc, char **argv)
{
    if (argc < 6) return 2;
    const auto teams = load(argv[1]);
    const int pairs = std::atoi(argv[3]), offset = std::atoi(argv[4]), length = std::atoi(argv[5]);
    assert(pairs > 0 && (length == 10 || length == 6));
    FILE *voids = openCSV(argv[2], "voids", "key,step,team,actor,id,kind,voidAt");
    FILE *lines = openCSV(argv[2], "lines", "key,step,team,actor,signal,release,limit,edge");
    FILE *turns = openCSV(argv[2], "turns", "key,step,team,actor,kind,elapsed,distance,amount");
    FILE *matches = openCSV(argv[2], "teams",
                            "key,seed,team,tier,style,board,goals,shots,sot,xg,passes,complete,tackles,fouls,offsides,"
                            "corners,fk,pk,shortCorner,directFK,turnovers,stable,unsettled,build,box,scanned,offers,"
                            "receptions,quick,slow,episodes,linked,alarms,clock,late1,late2,whistle1,whistle2,gkPass,"
                            "punt,claim,punch,save,glances,contactTicks,counterTicks,guardTicks,heldTicks");
    FILE *choice =
        openCSV(argv[2], "choices",
                "key,team,style,action,proposals,passes,retained,behind,contacts,named,ownFirst,headed,blocked,out");
    FILE *attempts = openCSV(argv[2], "shots",
                             "key,step,team,actor,tier,id,kind,x,y,z,distance,angle,gkDepth,gkOffset,oppGap,speed,xg,"
                             "goal,keeperContact,blocked,post,glove,parried");
    FILE *goals = openCSV(argv[2], "goals",
                          "key,step,team,id,linked,addedShot,last,credit,ownGoal,deflection,prior,priorActor,priorAge");
    FILE *duels =
        openCSV(argv[2], "actions", "key,step,team,actor,action,x,y,gap,rival,near,pace,closing,side,safety,skill");
    FILE *wins = openCSV(argv[2], "wins", "key,step,team,actor,event,holder,x,y,stable,delay,dead");
    FILE *pursuit = openCSV(argv[2], "pursuit",
                            "key,step,team,kind,previous,old,current,oldSecond,second,closingOld,closing,elapsed,"
                            "reversal,contested,eta,move,oldGap,gap,distance");
    FILE *corners =
        openCSV(argv[2], "restart", "key,step,side,kind,owner,x,y,action,receiver,targetX,targetY,z,vx,vy,vz");
    FILE *routes =
        openCSV(argv[2], "routes",
                "key,step,team,choice,passer,to,line,x,y,targetX,targetY,flight,job,delay,event,actor,endX,endY,endZ");
    FILE *alerts =
        openCSV(argv[2], "alerts", "key,step,half,ticks,flag,detail,shot,x,y,z,owner,last,chaseH,chaseA,moving");
    FILE *passages =
        openCSV(argv[2], "passages",
                "key,step,team,restart,action,from,to,x,y,targetX,targetY,range,speed,up,pressure,room,guards,wide,"
                "event,actor,wait,stable,after,atX,atY,lostNear,shotAgainst,shotFor,goalAgainst,observed");
    FILE *stills = openCSV(argv[2], "stationary", "key,step,ticks,x,y,last,gap,chaserH,chaserA,owner,phase");
    FILE *bends = openCSV(argv[2], "bends", "key,step,team,actor,next,line,x,y,toX,toY,eta");
    FILE *views = openCSV(argv[2], "sight", "key,step,team,actor,to,action,x,angle,dist,gap,age,returning,seen,behind");
    auto began = std::chrono::steady_clock::now();
    long long steps = 0;
    for (int game = 0; game < 2 * pairs; game++)
    {
        FSimMatchWorld w;
        int boards[2]{};
        const int key = forecastFixture(w, teams, game, length == 10, boards, offset);
        Sequences tracking(passages, stills, key);
        Pursuit watchers;
        DistantRuns distant;
        Recoveries afterTackle;
        Team sides[2]{};
        std::vector<Shot> shots;
        shots.reserve(64);
        int revoked = 0;
        unsigned lastSignal[2]{};
        int previousBend[2]{-1, -1};
        Pass pass;
        int last = -1, first = -1, teamSpells = -1, chain = 0, stable = -1;
        int latest[22]{};
        unsigned decision = 0;
        uint64_t cursor = 0, alarms = 0;
        int previous = -1, assist = -1;
        int prior = 0, priorActor = -1, priorTick = 0;
        int holder = -1, acquired = 0;
        for (int tick = 1; w.Phase != Phase::FullTime && tick < 150000; tick++)
        {
            const auto restart = w.SetPieceType;
            const bool isPK = w.bIsPenaltyKick;
            const auto oldPhase = w.Phase;
            int before[2] = {w.TeamStats[0].Shots, w.TeamStats[1].Shots};
            const int beforeHolder = w.Ball.OwnerIdx;
            const float beforeYaw = beforeHolder < 0 ? 0.f : w.Players[beforeHolder].FacingYawRad;
            const int previousPasser = beforeHolder < 0 ? -1 : w.GetTacticalState().Team[beforeHolder / 11].LastPasser;
            if (holder != beforeHolder || beforeHolder < 0 || oldPhase != Phase::LivePlay)
            {
                holder = beforeHolder;
                acquired = tick;
            }
            w.Step(SimFixedDt, {});
            watchers.observe(w, pursuit, key, tick, cursor);
            distant.observe(w, turns, key, tick);
            afterTackle.observe(w, wins, key, tick, cursor);
            const auto &state = w.GetTacticalState();
            // StepUntil is absent in the control build. This branch never touches state.
            for (int team = 0; team < 2; ++team)
            {
                unsigned until = [](const auto &plan) -> unsigned
                {
                    if constexpr (requires { plan.StepUntil; }) return plan.StepUntil;
                    return 0;
                }(state.Team[team]);
                if (until && until != lastSignal[team])
                    std::fprintf(lines, "%d,%d,%d,-1,1,%u,0,0\n", key, tick, team, until);
                lastSignal[team] = until;
                [&](const auto &shape)
                {
                    if constexpr (requires { shape.Bending; })
                    {
                        const int slot = shape.Bending;
                        if (slot >= 0 && previousBend[team] != slot && w.Ball.OwnerIdx < 0 &&
                            state.Control.Kind == EBallSituation::GroundPass && !state.Control.Contested &&
                            shape.Scanning >= 0 && shape.Scanning == state.Control.Claim[team].Player &&
                            w.Phase == Phase::LivePlay)
                        {
                            const auto &p = w.Players[slot];
                            const auto &help = state.Orders[slot].Target;
                            const float ahead = team ? -w.HomeAttackDir : w.HomeAttackDir;
                            std::fprintf(bends, "%d,%d,%d,%d,%d,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f\n", key, tick, team, slot,
                                         shape.Scanning, shape.Line, p.Pos.X * ahead, p.Pos.Y * ahead, help.X * ahead,
                                         help.Y * ahead, state.Control.Claim[team].ContactSec);
                        }
                        previousBend[team] = slot;
                    }
                }(state.Team[team]);
            }
            while (alarms < w.AnomalySerial())
            {
                const auto *r = w.AnomalyAt(++alarms);
                assert(r);
                std::fprintf(alerts, "%d,%u,%d,%d,%u,%d,%u,%.3f,%.3f,%.3f,%d,%d,%d,%d,%.2f\n", key, r->WorldStep,
                             r->Half, r->ClockTicks, r->Flags, r->Detail, r->ShotId, w.Ball.Pos.X, w.Ball.Pos.Y,
                             w.Ball.Pos.Z, w.Ball.OwnerIdx, w.Ball.LastTouchPlayerIdx, state.Team[0].Chaser,
                             state.Team[1].Chaser, w.Ball.Vel.Len());
            }
            if (w.Phase == Phase::LivePlay)
                for (int t = 0; t < 2; ++t)
                {
                    const auto &own = state.Team[t];
                    sides[t].guarded += own.Phase == ETeamPhase::Recover || own.Phase == ETeamPhase::CounterPress;
                    sides[t].counters += own.Phase == ETeamPhase::Counter;
                    sides[t].quickTurns += state.Control.Contested && own.Second >= 0 && own.Chaser != own.Second;
                }
            while (decision < state.DecisionSerial)
            {
                auto *e = w.DecisionAt(++decision);
                assert(e && e->Actor >= 0);
                latest[e->Actor] = int(e->Proposed.Action);
                if (e->Context == EDecisionContext::OpenPlay)
                {
                    const int idx = e->Actor;
                    const auto &c = e->Proposed;
                    const auto &p = w.Players[idx];
                    if (idx == beforeHolder && c.Receiver >= 0 && c.Receiver < 22 && c.Action != Action::Clear)
                    {
                        const auto &q = w.Players[c.Receiver];
                        const Vec3 delta = q.Pos - e->BallPosition;
                        const Vec3 axis(std::cos(beforeYaw), std::sin(beforeYaw), 0.f);
                        const float angle =
                            std::acos(std::clamp(Vec3::Dot2D(axis, delta.Norm2D()), -1.f, 1.f)) * 57.29578f;
                        const float dir = p.Team ? -w.HomeAttackDir : w.HomeAttackDir;
                        float gap = 99.f;
                        for (const auto &o : w.Players)
                            if (o.Team != p.Team && !absentFromPlay(o)) gap = std::min(gap, (o.Pos - e->BallPosition).Len2D());
                        int age = -1, side = 0;
                        [&](const auto &plan)
                        {
                            if constexpr (requires { plan.Look; })
                            {
                                const auto &l = plan.Look;
                                if (l.Viewer != idx) return;
                                age = int(l.Age(c.Receiver, w.WorldStep()));
                                side = int((l.Behind & (1u << (c.Receiver % 11))) != 0);
                            }
                        }(state.Team[p.Team]);
                        const int returning = int(previousPasser == c.Receiver);
                        std::fprintf(views, "%d,%d,%d,%d,%d,%d,%.2f,%.2f,%.2f,%.2f,%d,%d,%d,%d\n", key, tick, p.Team,
                                     idx, c.Receiver, int(c.Action), dir * e->BallPosition.X, angle, delta.Len2D(), gap,
                                     tick - acquired, returning, age, side);
                    }
                    ++sides[idx / 11].actions[int(c.Action)];
                    if (c.Action == Action::Carry || c.Action == Action::Protect || c.Action == Action::TakeOn)
                    {
                        int nearest = -1, markers = 0;
                        float gap = 20, closing = 0, lateral = 0;
                        const float dir = p.Team ? -w.HomeAttackDir : w.HomeAttackDir;
                        for (const auto &o : w.Players)
                        {
                            if (absentFromPlay(o) || o.Team == p.Team) continue;
                            const Vec3 d = o.Pos - p.Pos;
                            const float toOpponent = d.Len2D();
                            markers += toOpponent < 3.55f;
                            if (toOpponent >= gap) continue;
                            nearest = o.Index;
                            gap = toOpponent;
                            const Vec3 axis = d.Norm2D();
                            closing = Vec3::Dot2D(p.Vel - o.Vel, axis);
                            lateral = axis.X * o.Vel.Y - axis.Y * o.Vel.X;
                        }
                        std::fprintf(duels, "%d,%d,%d,%d,%d,%.2f,%.2f,%.2f,%d,%d,%.2f,%.2f,%.2f,%.3f,%d\n", key, tick,
                                     p.Team, idx, int(c.Action), p.Pos.X * dir, p.Pos.Y * dir, gap, nearest, markers,
                                     p.Vel.Len2D(), closing, lateral, c.Safety, c.Skill);
                    }
                }
            }
            if (w.Phase == Phase::LivePlay)
            {
                if (state.Control.Stable && state.Control.Holder >= 0)
                {
                    int team = state.Control.Holder / 11;
                    if (stable != team)
                    {
                        stable = team;
                        ++sides[team].spells;
                        sides[team].high += w.Ball.Pos.X * (team ? -w.HomeAttackDir : w.HomeAttackDir) > 17.5f;
                    }
                    sides[team].box += w.Ball.Pos.X * (team ? -w.HomeAttackDir : w.HomeAttackDir) > 36.f &&
                                       std::fabs(w.Ball.Pos.Y) < 20.16f;
                }
                if (w.Ball.OwnerIdx != last)
                {
                    if (last >= 0)
                    {
                        int elapsed = tick - first;
                        sides[last / 11].fast += elapsed <= 24;
                        sides[last / 11].hold += elapsed > 90;
                        sides[last / 11].duration += elapsed;
                        ++sides[last / 11].collect;
                    }
                    first = tick;
                    last = w.Ball.OwnerIdx;
                    if (last >= 0 && state.PreScannedPlayer == last)
                    {
                        ++sides[last / 11].pre;
                        sides[last / 11].scan += state.Team[last / 11].Outlet >= 0;
                    }
                }
            }
            else
            {
                last = stable = -1;
                chain = 0;
                teamSpells = -1;
            }
            while (cursor < w.BallEventSerial())
            {
                auto *e = w.BallEventAt(++cursor);
                assert(e);
                int actor = e->Actor, t = actor >= 0 ? actor / 11 : -1;
                const float dir = t ? -float(w.HomeAttackDir) : float(w.HomeAttackDir);
                auto kind = e->Kind;
                if (kind == Kind::Offside)
                {
                    const auto &review = w.Ref.Review;
                    assert(actor >= 0 && actor < 22);
                    std::fprintf(lines, "%d,%d,%d,%d,2,%u,%.3f,%.3f\n", key, tick, t, actor, review.Step, review.Line,
                                 review.Edge[actor]);
                }
                const auto *chainShot = w.ShotChainAt(e->ShotId);
                const bool shot = chainShot && chainShot->LaunchEventId == cursor;
                const bool release = shot || kind == Kind::KickPass || kind == Kind::KickClear ||
                                     kind == Kind::KickHeader || kind == Kind::CornerRelease ||
                                     kind == Kind::ThrowInRelease || kind == Kind::FreeKickRelease;
                if (release) assert(actor >= 0 && actor < 22);
                tracking.ball(w, tick, *e, release, shot,
                              (oldPhase == Phase::SetPiece || oldPhase == Phase::KickOffWait) ? int(restart) : 0);
                if (release && oldPhase == Phase::SetPiece)
                {
                    auto &c = state.Choices[actor];
                    const bool shortCorner = kind == Kind::CornerRelease && e->PostVel.Z < 1.f;
                    sides[t].cornerShort += shortCorner;
                    sides[t].fkDirect += restart == Set::FreeKick && shot && !isPK;
                    sides[t].pen += isPK;
                    std::fprintf(corners, "%d,%d,%d,%d,%d,%.2f,%.2f,%d,%d,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f\n", key, tick,
                                 t, isPK ? 6 : int(restart), actor, dir * e->Position.X, e->Position.Y, int(c.Action),
                                 c.Receiver, dir * c.Target.X, c.Target.Y, c.Target.Z, dir * e->PostVel.X, e->PostVel.Y,
                                 e->PostVel.Z);
                }
                if (kind == Kind::KeeperClaim) ++sides[t].claims;
                if (kind == Kind::KeeperPunch) ++sides[t].punches;
                if (kind == Kind::KeeperBlunder) ++sides[t].glances;
                if (release && !shot && actor >= 0 && actor % 11 == 0)
                {
                    ++sides[t].keeper;
                    sides[t].punt += (e->PostVel.Len2D() > 16.f && e->PostVel.Z > 2.f);
                }
                if (pass.team >= 0 && kind != Kind::GroundBounce && kind != Kind::PostOrBar)
                {
                    auto &v = sides[pass.team];
                    const int a = pass.action;
                    float d = pass.team ? -float(w.HomeAttackDir) : float(w.HomeAttackDir);
                    ++v.finished[a];
                    // The tool must also compile against the archived pre-HeadTouch enum.
                    const bool cushion = []<class K>(K event) {
                        if constexpr (requires { K::HeadTouch; }) return event == K::HeadTouch;
                        else return false;
                    }(kind);
                    const bool controlled = cushion || kind == Kind::GroundTouch ||
                                            kind == Kind::KickHeader || kind == Kind::KickClear;
                    if (t == pass.team && actor != pass.idx && controlled)
                    {
                        ++v.ownFirst[a];
                        v.head[a] += cushion || kind == Kind::KickHeader || kind == Kind::KickClear;
                        if (kind == Kind::GroundTouch && w.Phase == Phase::LivePlay)
                        {
                            ++v.received[a];
                            v.toFoot[a] += (actor == pass.to);
                            v.ahead[a] += (actor == pass.to && d * e->Position.X > pass.line + .5f);
                            v.third += (teamSpells == t && chain >= 1 && previous == pass.idx && assist != actor);
                            chain = teamSpells == t ? chain + 1 : 1;
                            teamSpells = t;
                            assist = pass.idx;
                            previous = actor;
                        }
                        else
                        {
                            teamSpells = -1;
                            chain = 0;
                        }
                    }
                    else
                    {
                        teamSpells = -1;
                        chain = 0;
                    }
                    v.blocked[a] += kind == Kind::BlockDeflect;
                    v.out[a] += kind == Kind::BoundaryOut;
                    std::fprintf(routes, "%d,%d,%d,%d,%d,%d,%.2f,%.2f,%.2f,%.2f,%.2f,%.3f,%d,%d,%d,%d,%.2f,%.2f,%.2f\n",
                                 key, pass.step, pass.team, a, pass.idx, pass.to, pass.line, d * pass.from.X,
                                 d * pass.from.Y, d * pass.towards.X, d * pass.towards.Y, pass.flight, pass.stance,
                                 tick - pass.step, int(kind), actor, d * e->Position.X, d * e->Position.Y,
                                 e->Position.Z);
                    pass = {};
                }
                else if (pass.team < 0 && (shot || t != teamSpells || kind == Kind::BlockDeflect))
                {
                    teamSpells = -1;
                    chain = 0;
                }
                if (release && oldPhase == Phase::LivePlay && !shot && actor % 11 && kind != Kind::KickHeader &&
                    w.Players[actor].AnimState != EActionAnim::Header)
                {
                    const auto &c = state.Choices[actor];
                    if (c.Receiver >= 0 && latest[actor] == int(c.Action))
                    {
                        pass = {t,
                                actor,
                                c.Receiver,
                                int(c.Action),
                                lineAt(w, t, dir, actor),
                                tick,
                                e->Position,
                                c.Target,
                                int(state.Orders[c.Receiver].Job),
                                state.Team[t].Flight};
                        ++sides[t].release[pass.action];
                    }
                }
                if (kind == Kind::GoalLineCross)
                {
                    const int side = e->Position.X * w.HomeAttackDir > 0 ? 0 : 1;
                    const int linked = !w.LastGoalWasOwnGoal() && chainShot && chainShot->GoalPlaneCrossTick >= 0 &&
                                       !shots.empty() && shots.back().id == e->ShotId && shots.back().team == side;
                    const int added = w.TeamStats[side].Shots - before[side];
                    std::fprintf(goals, "%d,%d,%d,%u,%d,%d,%d,%d,%d,%d,%d,%d,%d\n", key, tick, side, e->ShotId, linked,
                                 added, w.Ball.LastTouchPlayerIdx, w.LastGoalCreditedScorer(), w.LastGoalWasOwnGoal(),
                                 w.LastGoalWasKeeperDeflection(), prior, priorActor, tick - priorTick);
                }
                if (actor >= 0)
                {
                    prior = int(kind);
                    priorActor = actor;
                    priorTick = tick;
                }
                if (shot)
                {
                    ++before[t];
                    Shot s;
                    s.tick = tick;
                    s.team = t;
                    s.player = actor;
                    s.tier = w.Config.DifficultyTier;
                    s.id = e->ShotId;
                    s.kind = chainShot->bPenalty           ? 3
                             : oldPhase == Phase::SetPiece ? 2
                             : kind == Kind::KickHeader    ? 1
                                                           : 0;
                    s.x = e->Position.X * dir;
                    s.y = e->Position.Y;
                    s.z = e->Position.Z;
                    float dx = PitchHalfX - s.x;
                    s.d = std::hypot(dx, s.y);
                    s.angle = std::atan2(2.f * GoalHalfY * dx, s.d * s.d - GoalHalfY * GoalHalfY);
                    const auto &g = w.Players[(1 - t) * 11];
                    s.keeper = PitchHalfX - g.Pos.X * dir;
                    s.offset = std::fabs(g.Pos.Y - s.y * s.keeper / std::max(.1f, dx));
                    s.nearest = 99;
                    for (auto &p : w.Players)
                        if (p.Team != t && p.Slot && !absentFromPlay(p))
                            s.nearest = std::min(s.nearest, (p.Pos - e->Position).Len2D());
                    s.speed = e->PostVel.Len();
                    s.xg = chainShot->XG;
                    shots.push_back(s);
                }
                else if (e->ShotId && !shots.empty() && shots.back().id == e->ShotId)
                {
                    auto &s = shots.back();
                    if (kind == Kind::GoalLineCross && chainShot && chainShot->GoalPlaneCrossTick >= 0)
                    {
                        s.goal = !w.LastGoalWasOwnGoal() && ((e->Position.X * w.HomeAttackDir > 0) == (s.team == 0));
                    }
                    if (kind >= Kind::KeeperBlunder && kind <= Kind::KeeperPunch && !s.gk)
                    {
                        s.gk = int(kind);
                        s.glove = int(e->KeeperClass);
                    }
                    if (kind == Kind::BlockDeflect) s.block = 1;
                    if (kind == Kind::PostOrBar) s.post = 1;
                }
            }
            // Annulled attempts stay in the physical event stream under their original id.
            // Check the official reversal after the tick, including same-tick recalls.
            for (int t = 0; t < 2; ++t)
                if (w.TeamStats[t].Shots < before[t])
                {
                    const int invalid = int(std::count_if(w.Timeline.begin(), w.Timeline.end(),
                                                          [](const auto &e) { return e.Type == "VOID_SHOT"; }));
                    assert(invalid == revoked + 1 && w.TeamStats[t].Shots + 1 == before[t] && !shots.empty());
                    ++revoked;
                    const auto &s = shots.back();
                    assert(s.team == t && s.kind == 3 && !s.goal);
                    std::fprintf(voids, "%d,%d,%d,%d,%u,%d,%d\n", key, s.tick, t, s.player, s.id, s.kind, tick);
                    shots.pop_back();
                }
            tracking.update(w, tick);
        }
        assert(w.Phase == Phase::FullTime && tracking.open.empty() && afterTackle.open.empty());
        steps += w.WorldStep();
        for (const auto &stats : w.PlayerStats)
            sides[stats.Team].saves += stats.Saves;
        for (auto &s : shots)
        {
            s.parried = (!s.goal && s.gk >= int(Kind::KeeperCatch) && s.gk <= int(Kind::KeeperSpill));
            std::fprintf(attempts,
                         "%d,%d,%d,%d,%d,%u,%d,%.3f,%.3f,%.3f,%.3f,%.4f,%.2f,%.2f,%.2f,%.2f,%.4f,%d,%d,%d,%d,%d,%d\n",
                         key, s.tick, s.team, s.player, s.tier, s.id, s.kind, s.x, s.y, s.z, s.d, s.angle, s.keeper,
                         s.offset, s.nearest, s.speed, s.xg, s.goal, s.gk, s.block, s.post, s.glove, s.parried);
        }
        for (int t = 0; t < 2; t++)
        {
            const auto &v = sides[t];
            const auto &stats = w.TeamStats[t];
            int style = int(w.Config.Tactics[t].Style);
            std::fprintf(
                matches,
                "%d,%u,%d,%d,%d,%d,%d,%d,%d,%.2f,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%u,%.2f,%.2f,%d,%d,%d,%d,%d,%d,%d,%d,%d,"
                "%u,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d\n",
                key, w.Config.RandomSeed, t, w.Config.DifficultyTier, style, boards[t], t ? w.AwayGoals : w.HomeGoals,
                stats.Shots, stats.ShotsOnTarget, stats.XG, stats.PassesAttempted, stats.PassesCompleted, stats.Tackles,
                stats.Fouls, stats.Offsides, stats.Corners, stats.FreeKicks, v.pen, v.cornerShort, v.fkDirect,
                w.GetTacticalState().Turnovers, stats.PossessionSec, w.UnsettledSec, v.high, v.box, v.pre, v.scan,
                v.collect, v.fast, v.hold, v.spells, v.third, w.AnomalyMask(), w.Periods[0].Ticks + w.Periods[1].Ticks,
                w.Periods[0].Ticks - w.Periods[0].Target - length * 1800,
                w.Periods[1].Ticks - w.Periods[1].Target - length * 1800, int(w.Periods[0].Whistle),
                int(w.Periods[1].Whistle), v.keeper, v.punt, v.claims, v.punches, v.saves, v.glances, v.quickTurns,
                v.counters, v.guarded, v.duration);
            for (int k = 0; k < 13; k++)
                std::fprintf(choice, "%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d\n", key, t, style, k, v.actions[k],
                             v.release[k], v.received[k], v.ahead[k], v.finished[k], v.toFoot[k], v.ownFirst[k],
                             v.head[k], v.blocked[k], v.out[k]);
        }
    }
    for (auto *f : {matches, attempts, choice, corners, alerts, routes, passages, stills, goals, duels, pursuit, wins,
                    voids, lines, views, bends})
        std::fclose(f);
    std::fclose(turns);
    double dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
    std::printf("%d games, %lld steps, %.2fs (%.3fus/step incl. observation)\n", 2 * pairs, steps, dt,
                dt * 1e6 / steps);
}
