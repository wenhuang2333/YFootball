// Symmetric football situations for the fixed-step match. Each pair only
// changes the variable named by the test. Assertions apply to the live solver.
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
int checked = 0, failed = 0;
#define CHECK(condition)                                                                                               \
    do                                                                                                                 \
    {                                                                                                                  \
        ++checked;                                                                                                     \
        if (!(condition))                                                                                              \
        {                                                                                                              \
            ++failed;                                                                                                  \
            std::fprintf(stderr, "FAIL %d %s\n", __LINE__, #condition);                                                \
        }                                                                                                              \
    } while (0)

struct Field
{
    FSimMatchWorld w;
    const int team;
    const float dir;
    Field(const Squads &sides, int side, int direction) : team(side), dir(direction)
    {
        FSimMatchConfig cfg;
        cfg.RandomSeed = 1193721;
        start(w, cfg, sides.at({433, 100}), sides.at({4231, 101}));
        w.HomeAttackDir = int(team ? -dir : dir);
        w.SetPieceType = ESetPieceType::None;
        w.Phase = EMatchPhase::LivePlay;
        for (auto &p : w.Players)
            p.bSentOff = true;
    }
    Vec3 spot(float x, float y = 0, float z = 0) const { return {x * dir, y * dir, z}; }
    FSimPlayer &player(int slot, float x, float y, bool opponent = false)
    {
        auto &p = w.Players[11 * (opponent ? 1 - team : team) + slot];
        p.bSentOff = false;
        p.Pos = spot(x, y);
        p.Vel = {};
        p.StunTimer = p.TouchCooldown = p.DecisionTimer = 0;
        p.FacingYawRad = ((dir > 0) ^ opponent) ? 0 : PI_F;
        return p;
    }
    void owner(FSimPlayer &p)
    {
        w.Ball.OwnerIdx = w.Ball.LastTouchPlayerIdx = p.Index;
        w.Ball.LastTouchTeam = p.Team;
        w.Ball.Pos = p.Pos;
        w.Ball.Pos.Z = BallRadius;
        w.Ball.Vel = {};
        w.AI.ShapeIn = 0;
        w.PlanTeams(0);
    }
};

void shotReport(Field f)
{
    auto &w = f.w;
    auto centre = f.spot(37.5f, 0, BallRadius);
    auto angle = f.spot(43.5f, 12, BallRadius);
    const auto estimate = [&](const Vec3 &p) { return w.ComputeShotXG(p, f.team, false); };
    const float open = estimate(centre);
    auto &g = f.player(0, 51, 0, true);
    const float straight = estimate(centre);
    g.Pos = f.spot(51, 2.f);
    const float narrow = estimate(angle);
    g.Pos = f.spot(51);
    f.player(2, 40, 0, true);
    f.player(3, 40, .85f, true);
    f.player(4, 40, -.85f, true);
    const float wall = estimate(centre);
    CHECK(open > straight && straight > narrow && straight > wall);
    CHECK(w.ComputeShotXG(centre, f.team, true) == .76f);
    CHECK(w.ComputeShotXG(centre, f.team, false, true) < wall);
    std::printf("same 15m team %d end %.0f  empty %.4f central %.4f narrow %.4f screened %.4f\n", f.team, f.dir, open,
                straight, narrow, wall);
}

void goalChain(Field f)
{
    auto &w = f.w;
    auto &nine = f.player(9, 42, 0);
    auto &g = f.player(0, 51, 0, true);
    w.Ball.LastTouchTeam = f.team;
    w.Ball.LastTouchPlayerIdx = nine.Index;
    w.Ball.OwnerIdx = -1;
    w.Ball.Pos = f.spot(42, 0, .5f);
    w.Ball.Vel = f.spot(24, 0, 2);
    w.OnShotReleased(nine, w.Ball.Vel, false);
    const auto id = w.ActiveShotId();
    CHECK(id && w.PendingShot.bHitTarget);
    const auto v = w.Ball.Vel;
    w.Ball.Vel = f.spot(18, 1, 1);
    w.Ball.Pos = f.spot(51, 0, 1);
    w.Ball.LastTouchPlayerIdx = g.Index;
    w.Ball.LastTouchTeam = g.Team;
    const auto event = w.RecordBallEvent(EBallEventKind::KeeperBlunder, g.Index, v, w.Ball.Vel, w.Ball.Pos, 0, id,
                                         EKeeperContactClass::Slight);
    w.AppendShotImpact(id, event, g.Index, EBallEventKind::KeeperBlunder, EKeeperContactClass::Slight, v, w.Ball.Vel);
    w.ResolveSave(g);
    CHECK(w.TeamStats[f.team].ShotsOnTarget == 1 && w.PlayerStats[g.StatIdx].Saves == 1);
    auto later = w;
    w.Ball.Pos = f.spot(53, .3f, .6f);
    w.HandleBallBoundariesAndGoals();
    CHECK(w.LastGoalCreditedScorer() == nine.Index && w.LastGoalWasKeeperDeflection() && !w.LastGoalWasOwnGoal());
    CHECK(w.TeamStats[f.team].ShotsOnTarget == 1 && w.TeamStats[f.team].Shots == 1);
    CHECK(w.PlayerStats[g.StatIdx].Saves == 0 && w.PlayerStats[nine.StatIdx].Goals == 1);
    CHECK(w.PlayerStats[nine.StatIdx].ShotsOnTarget == 1);
    CHECK(w.Ball.LastTouchPlayerIdx == g.Index);
    later.CloseActiveShotChain();
    later.Ball.Pos = f.spot(53, .3f, .6f);
    later.HandleBallBoundariesAndGoals();
    CHECK(later.LastGoalWasOwnGoal() && later.LastGoalCreditedScorer() == g.Index);
    CHECK(later.PlayerStats[nine.StatIdx].Goals == 0 && later.PlayerStats[g.StatIdx].Saves == 1);
}

void deflectedMiss(Field f)
{
    auto &w = f.w;
    auto &nine = f.player(9, 39, 0);
    auto &back = f.player(2, 42, 1.5f, true);
    auto &keeper = f.player(0, 51, 0, true);
    auto &maker = f.player(7, 23, 0);
    w.PrevPasserIdx = maker.Index;
    w.PrevPasserStatIdx = maker.StatIdx;
    w.PrevPassTimestamp = w.MatchMinutes;
    auto &b = w.Ball;
    b.OwnerIdx = -1;
    b.LastTouchTeam = f.team;
    b.LastTouchPlayerIdx = nine.Index;
    b.Pos = f.spot(39, 0, .53f);
    b.Vel = f.spot(22, 12, 1);
    w.OnShotReleased(nine, b.Vel, false);
    const auto id = w.ActiveShotId();
    CHECK(id && !w.PendingShot.bHitTarget);
    const Vec3 flight = b.Vel;
    b.Pos = f.spot(42, 1.5f, .58f);
    b.Vel = f.spot(17, -2, 2);
    b.LastTouchTeam = back.Team;
    b.LastTouchPlayerIdx = back.Index;
    auto ev = w.RecordBallEvent(EBallEventKind::BlockDeflect, back.Index, flight, b.Vel, b.Pos);
    w.AppendShotImpact(id, ev, back.Index, EBallEventKind::BlockDeflect, EKeeperContactClass::None, flight, b.Vel);
    CHECK(w.ShotChainAt(id)->RedirectedBy == back.Index);
    const Vec3 redirected = b.Vel;
    b.Pos = f.spot(51, .3f, .4f);
    b.Vel = f.spot(12, 0, .2f);
    b.LastTouchPlayerIdx = keeper.Index;
    auto parry = w.RecordBallEvent(EBallEventKind::KeeperBlunder, keeper.Index, redirected, b.Vel, b.Pos);
    w.AppendShotImpact(id, parry, keeper.Index, EBallEventKind::KeeperBlunder, EKeeperContactClass::Slight, redirected,
                       b.Vel);
    w.ResolveSave(keeper);
    b.Pos = f.spot(53, .3f, .35f);
    w.HandleBallBoundariesAndGoals();
    CHECK(w.LastGoalWasOwnGoal() && w.LastGoalCreditedScorer() == back.Index && w.LastGoalWasKeeperDeflection());
    CHECK(b.LastTouchPlayerIdx == keeper.Index && w.TeamStats[f.team].Shots == 1 &&
          w.TeamStats[f.team].ShotsOnTarget == 0);
    CHECK(w.PlayerStats[keeper.StatIdx].Saves == 0 && w.PlayerStats[nine.StatIdx].Goals == 0);
    CHECK(!w.PlayerStats[maker.StatIdx].Assists && w.ShotChainAt(id)->bClosed);
}

void reading(Field f)
{
    auto &w = f.w;
    auto &g = f.player(0, 50, 0, true);
    auto &nine = f.player(9, 38, 0);
    f.owner(nine);
    nine.Vel = f.spot(5);
    float tidy = Keeping::SetPosition(w, g, -f.dir).X * f.dir;
    w.Ball.Pos = f.spot(39.25f, 0, BallRadius);
    float heavy = Keeping::SetPosition(w, g, -f.dir).X * f.dir;
    f.player(2, 41.7f, .2f, true);
    float covered = Keeping::SetPosition(w, g, -f.dir).X * f.dir;
    CHECK(heavy < tidy && tidy < covered);
    // A forecast or a nearby keeper cannot win an attached, unexposed ball.
    nine.Pos = f.spot(49.15f);
    f.owner(nine);
    w.Ball.Pos = f.spot(49.4f, 0, BallRadius);
    CHECK(!w.CollectLowBall() && w.Ball.OwnerIdx == nine.Index);
    nine.Pos = f.spot(48.3f);
    w.Ref.HandsRestricted = g.Index;
    CHECK(!w.CollectLowBall() && w.Ball.OwnerIdx == nine.Index);
    w.Ref.HandsRestricted = -1;
    w.Ref.Rehandle = g.Index;
    CHECK(!w.CollectLowBall() && w.Ball.OwnerIdx == nine.Index);
    w.Ref.Rehandle = -1;
    w.Ref.Delivery.Taker = g.Index;
    CHECK(!w.CollectLowBall() && w.Ball.OwnerIdx == nine.Index);
    w.Ref.Delivery.Taker = -1;
    g.ControlDuration = 5.1f;
    CHECK(w.CollectLowBall() && w.Ball.OwnerIdx == g.Index && g.HoldTime > 0);
    w.PlanTeams(0);
    CHECK(w.AI.Control.Kind == EBallSituation::KeeperHands && w.AI.Control.Stable);
    CHECK(g.ControlDuration == g.HoldTime && g.GripAge() == 0 && g.ControlDuration != 5.1f);
    CHECK(w.AI.Possession == g.Team);
    for (bool own : {false, true})
    {
        auto test = f;
        auto &k = test.w.Players[g.Index];
        k.HoldTime = k.TouchCooldown = k.RecoverTime = k.ScoopTime = 0;
        k.Pos = f.spot(own ? 47.f : 35.f);
        auto &b = test.w.Ball;
        b.OwnerIdx = -1;
        b.LastTouchTeam = own ? g.Team : f.team;
        b.LastTouchPlayerIdx = own ? 11 * g.Team + 2 : nine.Index;
        b.Pos = k.Pos + f.spot(-.38f, 0, BallRadius);
        b.Vel = f.spot(5);
        CHECK(!test.w.CollectLowBall() && b.OwnerIdx < 0);
    }
}

void blindCross(Field f)
{
    auto &w = f.w;
    auto &wide = f.player(10, 46, 19);
    auto &g = f.player(0, 51, 1, true);
    f.player(9, 46.7f, 0);
    f.player(8, 43.2f, -5);
    f.player(3, 47.6f, .8f, true);
    f.player(2, 47, -5, true);
    f.player(6, 42, -2, true);
    f.player(4, 44, 2, true);
    auto &b = w.Ball;
    b.OwnerIdx = -1;
    b.LastTouchTeam = f.team;
    b.LastTouchPlayerIdx = wide.Index;
    b.Pos = f.spot(46, 16, 2.1f);
    b.Vel = f.spot(2, -15, 4.3f);
    w.OnPassReleased(wide, b.Vel, false);
    auto other = w;
    for (auto *m : {&w, &other})
    {
        auto &r = m->AI.Team[f.team];
        r.Passer = wide.Index;
        r.Receiver = 11 * f.team + (m == &w ? 8 : 9);
        r.Destination = f.spot(47, m == &w ? -6.f : 4.f, 2.2f);
        r.Flight = 1.4f;
        m->AI.ShapeIn = 0;
        m->PlanTeams(0);
    }
    Vec3 drop;
    float eta = 0;
    CHECK(Tactics::BoxFlight(w, drop, eta) && eta > .55f && eta < 1.4f);
    CHECK(w.AI.Control.Kind == EBallSituation::Aerial && !w.AI.Control.Stable);
    for (int i = 11 * g.Team; i < 11 * (g.Team + 1); ++i)
    {
        if (w.Players[i].bSentOff) continue;
        CHECK(w.AI.Orders[i].Job == other.AI.Orders[i].Job);
        CHECK((w.AI.Orders[i].Target - other.AI.Orders[i].Target).Len2D() < .0001f);
    }
    for (int tick = 0; tick < 9; ++tick)
    {
        w.Step(SimFixedDt, {});
        other.Step(SimFixedDt, {});
        CHECK((g.Pos - other.Players[g.Index].Pos).Len2D() < .0001f);
    }
}

template <class World> uint32_t offsideAt(const World &w, const FSimPlayer &p)
{
    if constexpr (requires { w.OffsideAtRelease(p); })
        return w.OffsideAtRelease(p);
    else
    {
        auto copy = w;
        copy.CaptureLine(copy.Players[p.Index]);
        return copy.OffsideMask;
    }
}

void launch(Field f)
{
    auto &w = f.w;
    auto &maker = f.player(7, 13, 0);
    auto &striker = f.player(9, 28.5f, 4.1f);
    auto &back = f.player(2, 29.2f, 11, true);
    auto &back2 = f.player(3, 29.2f, -9, true);
    f.player(0, 51, 0, true);
    maker.Profile.Vision = maker.Profile.Positioning = maker.Profile.ThroughPass = 95;
    striker.Vel = f.spot(5.1f);
    striker.Profile.Positioning = 90;
    f.owner(maker);
    const float Current = w.OffsideLine(f.team);
    back.Vel = back2.Vel = f.spot(5);
    const float Retreat = Tactics::ReleaseLine(w, f.team, f.dir, .20f);
    const auto offer = w.ReadPlay(maker, w.GetDifficultyParams(4));
    CHECK(Retreat > Current + .8f && (offsideAt(w, maker) & (1u << striker.Index)) == 0);
    back.Vel = back2.Vel = f.spot(-5);
    const float Step = Tactics::ReleaseLine(w, f.team, f.dir, .20f);
    const auto closed = w.ReadPlay(maker, w.GetDifficultyParams(4));
    CHECK(Step < Current - .8f && w.OffsideLine(f.team) == Current);
    CHECK(offer.Receiver == striker.Index && closed.Receiver != striker.Index);
    CHECK(offer.Target.X * f.dir > Current && offer.Action == EChoice::Through);
    back.Pos += back.Vel * .20f;
    back2.Pos += back2.Vel * .20f;
    CHECK((offsideAt(w, maker) & (1u << striker.Index)) != 0);
    std::printf("line team %d end %.0f  %.2f -> %.2f/%.2f  action %d/%d  receiver %d/%d\n", f.team, f.dir, Current,
                Retreat, Step, int(offer.Action), int(closed.Action), offer.Receiver, closed.Receiver);
}

void press(Field f)
{
    auto &w = f.w;
    auto &p = f.player(7, 17, 0);
    p.Profile.Vision = p.Profile.FirstTouch = p.Profile.Positioning = 95;
    auto &a = f.player(8, 26, 5);
    auto &press = f.player(4, 18, 1.3f, true);
    f.player(0, 51, 0, true);
    f.player(3, 34, -6, true);
    w.AI.Team[f.team].Line = 33.f;
    w.Ball.Vel = f.spot(12, 0, 0);
    int outlet = a.Index;
    auto first = Tactics::OpenBody(w, p, p.Pos, 0, f.dir, outlet);
    press.Pos = f.spot(18, -1.3f);
    a.Pos = f.spot(26, -5);
    outlet = a.Index;
    auto second = Tactics::OpenBody(w, p, p.Pos, 0, f.dir, outlet);
    CHECK(first.Y * f.dir < -.05f && second.Y * f.dir > .05f);
    press.Pos = f.spot(21.5f, -2.5f);
    outlet = a.Index;
    Tactics::OpenBody(w, p, p.Pos, 0, f.dir, outlet);
    CHECK(outlet < 0);
    float prior = 0, timer = 100;
    w.Config.DifficultyTier = 1;
    p.Stamina = 93;
    p.Profile.ProficiencyMul = 1.f;
    p.Profile.Traits.OneTouch = false;
    for (float rating : {85.f, 93.f, 100.f, 110.f})
    {
        p.Profile.Vision = p.Profile.FirstTouch = p.Profile.Positioning = rating;
        const float read = Tactics::Awareness(p);
        CHECK(read > prior);
        prior = read;
        w.BeginReception(p, true);
        CHECK(p.DecisionTimer < timer);
        timer = p.DecisionTimer;
    }
    p.Stamina = 40;
    CHECK(Tactics::Awareness(p) < prior);
    std::printf("shoulder team %d end %.0f opening %.3f/%.3f\n", f.team, f.dir, first.Y * f.dir, second.Y * f.dir);
}

void lineRead(Field f)
{
    auto &w = f.w;
    auto &p = f.player(8, 15, 0);
    auto &q = f.player(9, 27, 4);
    q.Vel = f.spot(6.f);
    for (int i = 1; i <= 4; i++)
        f.player(i, 28.f, 7.f * i - 17.f, true);
    auto &near = f.player(6, 22, 0, true);
    f.owner(p);
    const auto &plan = w.AI.Team[1 - f.team];
    auto drop = Tactics::BackLine(w, 1 - f.team, plan, -f.dir);
    p.FacingYawRad += PI_F;
    near.Pos = f.spot(15.6f);
    auto squeeze = Tactics::BackLine(w, 1 - f.team, plan, -f.dir);
    CHECK(drop.Drop > .7f && drop.Advance < .05f && squeeze.Advance > .5f && squeeze.Drop < .2f);
    auto &decoy = f.player(1, 16, 22);
    const auto order = Tactics::ThreatOrder(w, 1 - f.team, -f.dir, f.spot(15) * (-f.dir));
    CHECK(order[0] == q.Index && order[0] != decoy.Index);
}

void stepOut(Field f)
{
    auto &w = f.w;
    auto &passer = f.player(7, 12, 0);
    auto &runner = f.player(9, 26, 3);
    runner.Vel = f.spot(4.9f);
    for (int i = 1; i <= 4; ++i)
    {
        auto &q = f.player(i, 27.f, 6.f * i - 15.f, true);
        q.Profile.DefAwareness = 94;
        q.Profile.ProficiencyMul = 1;
    }
    auto &cover = f.player(6, 12.65f, 0, true);
    f.player(0, 51, 0, true);
    f.owner(passer);
    const int back = 1 - f.team;
    auto &plan = w.AI.Team[back];
    CHECK(!plan.StepUntil);
    passer.FacingYawRad += PI_F;
    f.owner(passer);
    const auto call = plan.StepUntil;
    CHECK(call > w.WorldStep() && plan.StepDepth > -26 && plan.StepDepth < -21);
    CHECK(w.Players[11 * back + 2].Pos.X * f.dir == 27.f);
    auto &order = w.AI.Orders[11 * back + 2];
    order = {f.spot(29, -3), ETask::Mark, .75f, runner.Index};
    Tactics::StepTogether(w, w.AI, back, -f.dir);
    CHECK(order.Target.X * f.dir < 25.f && order.Target.Y * f.dir == -3 && order.Opponent == runner.Index);
    order = {f.spot(28, 6), ETask::SecondBall, .75f, -1};
    Tactics::StepTogether(w, w.AI, back, -f.dir);
    CHECK(order.Target.X * f.dir == 28 && order.Job == ETask::SecondBall);
    // The press is beaten. The next order must not preserve the call.
    cover.Pos = f.spot(19, -10);
    passer.FacingYawRad -= PI_F;
    f.owner(passer);
    CHECK(!plan.StepUntil);
    cover.Pos = f.spot(12.65f);
    passer.FacingYawRad += PI_F;
    plan.NextStep = 0;
    auto &lagging = f.player(5, 30, 0, true);
    f.owner(passer);
    CHECK(!plan.StepUntil);
    lagging.bSentOff = true;
    w.Ball.OwnerIdx = -1;
    w.Ball.LastTouchTeam = f.team;
    w.Ball.Vel = f.spot(-13);
    w.AI.Control.Kind = EBallSituation::GroundPass;
    w.AI.Control.Contested = false;
    Tactics::StepTogether(w, w.AI, back, -f.dir);
    CHECK(plan.StepUntil > w.WorldStep());
    w.Ball.Vel = f.spot(13);
    Tactics::StepTogether(w, w.AI, back, -f.dir);
    CHECK(!plan.StepUntil);
}

void dropping(Field f)
{
    auto &w = f.w;
    auto &source = f.player(3, -4, -21);
    auto &far = f.player(7, 4, 19);
    f.owner(source);
    auto wide = Tactics::SwitchTarget(w, source, far, .27f, f.dir, .79f);
    CHECK(wide.Aim.Y * f.dir > 19.f && wide.Aim.Y * f.dir < 32.f && wide.Room > .8f);
    auto &marker = f.player(4, wide.Aim.X * f.dir, wide.Aim.Y * f.dir - 3.f, true);
    auto second = Tactics::SwitchTarget(w, source, far, .27f, f.dir, .79f);
    CHECK(second.Room < wide.Room || (second.Aim - wide.Aim).Len2D() > 1.f);
    marker.bSentOff = true;
    auto &b = w.Ball;
    b.OwnerIdx = -1;
    b.Pos = f.spot(4, 17.38f, 2.f);
    b.Vel = f.spot(0, 14, -7.4f);
    CHECK(Tactics::CanBringDown(far, b));
    b.Vel.Y = -b.Vel.Y;
    CHECK(!Tactics::CanBringDown(far, b));
    b.Vel.Y = -b.Vel.Y;
    b.Pos = f.spot(4, 6.f, 4.2f);
    b.Vel = f.spot(0, 15, .45f);
    b.Spin = {};
    w.OnPassReleased(source, b.Vel, false);
    auto free = w.ReadControl();
    auto &offer = free.Claim[f.team];
    CHECK(offer.Player == far.Index && !offer.ClosingOnly && !offer.High && offer.Point.Z < 1.35f);
    CHECK(free.Advantage == f.team && !free.Stable && b.OwnerIdx == -1);
    marker.bSentOff = false;
    marker.Pos = f.spot(4.2f, 15.6f);
    auto duel = w.ReadControl();
    const auto &opp = duel.Claim[1 - f.team];
    CHECK(opp.Player == marker.Index && opp.High && !opp.ClosingOnly);
    CHECK(!duel.Stable && b.OwnerIdx == -1 && duel.Kind == EBallSituation::Aerial);
    CHECK(duel.Share(f.team) < free.Share(f.team));
}

void balance(Field f)
{
    auto &w = f.w;
    auto &passer = f.player(5, 25, 18);
    auto &near = f.player(2, 5, 7);
    auto &far = f.player(3, 7, -9);
    auto &holder = f.player(6, 12, 1);
    auto &forward = f.player(1, 23, 22);
    auto &outlet = f.player(10, 15, -12);
    auto &danger = f.player(8, 2, -7, true);
    f.player(1, 24, 18, true);
    f.player(4, 20, 12, true);
    f.player(5, 26, 10, true);
    f.player(3, 36, 9, true);
    f.player(0, 51, 0, true);
    near.Profile.Pos = far.Profile.Pos = "CB";
    holder.Profile.Pos = "DMF";
    forward.Profile.Pos = "LB";
    forward.AnchorNormY = .3f;
    outlet.Profile.Pos = "RWF";
    outlet.AnchorNormY = -.34f;
    danger.Profile.Pos = "CF";
    f.owner(passer);
    w.AI.Possession = f.team;
    w.AI.Control.Stable = true;
    auto &team = w.AI.Team[f.team];
    team.Line = 36;
    team.Width = 1.18f;
    team.Phase = ETeamPhase::FinalThird;
    team.Link = team.Chaser = team.Receiver = -1;
    auto &orders = w.AI.Orders;
    orders[forward.Index] = {f.spot(33, 28), ETask::Overlap, .99f, -1};
    orders[near.Index] = {f.spot(8, 7), ETask::Guard, .7f, -1};
    orders[far.Index] = {f.spot(7, -9), ETask::Guard, .7f, -1};
    orders[holder.Index] = {f.spot(16, 4), ETask::Support, .7f, -1};
    orders[outlet.Index] = {f.spot(29, -11), ETask::RunBehind, .8f, -1};
    const Vec3 focus(25, 18, 0);
    Tactics::OfferWidth(w, w.AI, f.team, focus, f.dir);
    CHECK(orders[outlet.Index].Target.Y * f.dir < -22.f);
    auto clean = w.AI;
    Tactics::ProtectTransition(w, w.AI, f.team, focus, f.dir);
    CHECK(orders[near.Index].Target.X * f.dir < danger.Pos.X * f.dir);
    CHECK(orders[far.Index].Opponent == danger.Index && orders[far.Index].Job == ETask::Guard);
    CHECK(orders[far.Index].Target.X * f.dir < danger.Pos.X * f.dir);
    CHECK(orders[holder.Index].Job == ETask::Guard && orders[holder.Index].Target.X * f.dir < 15.f);
    CHECK(orders[forward.Index].Job == ETask::Overlap);
    CHECK(orders[outlet.Index].Job == ETask::RunBehind);
    clean.Team[f.team].Chaser = far.Index;
    clean.Team[f.team].Receiver = holder.Index;
    clean.Control.Contested = true;
    Tactics::ProtectTransition(w, clean, f.team, focus, f.dir);
    CHECK(clean.Orders[far.Index].Target.X * f.dir == 7);
    CHECK(clean.Orders[holder.Index].Job == ETask::Support);
    danger.bSentOff = true;
    clean.Team[f.team].Chaser = -1;
    Tactics::ProtectTransition(w, clean, f.team, focus, f.dir);
    CHECK(clean.Orders[far.Index].Opponent == -1);
}

void controlPress(Field f)
{
    auto &w = f.w;
    auto &ball = f.player(7, 6, 3, true);
    auto &guard = f.player(4, 1, 1);
    f.player(6, -6, 8, true);
    f.player(9, -2, -5, true);
    ball.Vel = f.spot(-3.5f);
    f.owner(ball);
    auto &plan = w.AI.Team[f.team];
    plan.Press = .82f;
    const auto alone = Tactics::ReadPress(w, f.team, f.dir, plan);
    CHECK(alone.Delay && !alone.Trigger);
    w.AI.Transition = 3.5f;
    w.AI.ShapeIn = 0;
    w.PlanTeams(0);
    CHECK(plan.Phase == ETeamPhase::Recover && plan.DelayCounter);
    auto &cover = f.player(5, 3.5f, -.1f);
    f.player(3, -3, 0);
    ball.FacingYawRad += PI_F;
    ball.Vel = f.spot(1.8f);
    const auto trap = Tactics::ReadPress(w, f.team, f.dir, plan);
    CHECK(trap.Trigger && !trap.Delay);
    w.AI.ShapeIn = 0;
    w.PlanTeams(0);
    CHECK(plan.Phase == ETeamPhase::CounterPress && plan.PressTrigger);
    CHECK(plan.Presser != plan.Cover && plan.Presser >= 0 && plan.Cover >= 0);
    cover.bSentOff = true;
    guard.Pos = f.spot(4, 3);
    w.Ball.Pos = f.spot(4.9f, 3, BallRadius);
    const auto heavy = Tactics::ReadPress(w, f.team, f.dir, plan);
    CHECK(heavy.Trigger && !heavy.Delay);
}

void restartTempo(Field f)
{
    auto &w = f.w;
    auto &keeper = f.player(0, -50, 0);
    auto &wing = f.player(10, -27, 15);
    wing.Vel = f.spot(5);
    f.owner(keeper);
    w.MatchMinutes = 87;
    w.Config.Tactics[f.team].Style = EPlayStyle::QuickCounter;
    w.AI.Team[f.team].Tempo = .65f;
    w.HomeGoals = f.team ? 1 : 0;
    w.AwayGoals = f.team ? 0 : 1;
    const float chase = Keeping::DistributionPace(w, keeper, f.dir);
    std::swap(w.HomeGoals, w.AwayGoals);
    const float calm = Keeping::DistributionPace(w, keeper, f.dir);
    wing.bSentOff = true;
    const float blocked = Keeping::DistributionPace(w, keeper, f.dir);
    CHECK(chase > calm && calm > blocked && blocked >= .28f);
    auto &back = f.player(2, -36, 12);
    f.owner(back);
    auto free = Keeping::SetPosition(w, keeper, f.dir);
    auto &marker = f.player(8, -43, 5.4f, true);
    auto angle = Keeping::SetPosition(w, keeper, f.dir);
    CHECK((angle - free).Len2D() > 1.f && angle.X * f.dir < back.Pos.X * f.dir - 4.f);
    CHECK((angle - marker.Pos).Len2D() > 4.f);
    std::printf("tempo %.2f %.2f %.2f return lane %.1f to %.1f\n", chase, calm, blocked, free.Y * f.dir,
                angle.Y * f.dir);
}

void duel(Field f)
{
    auto &w = f.w;
    auto &nine = f.player(9, 15, 7);
    auto &rival = f.player(4, 18.4f, 7, true);
    nine.Profile.Dribbling = nine.Profile.Agility = nine.Profile.BallControl = 96;
    nine.Profile.Strength = 99;
    nine.Profile.RoleCode = 5;
    nine.Vel = f.spot(2.f);
    f.owner(nine);
    const Vec3 forward = f.spot(1);
    auto read = [&](float t = .1f) { return Tactics::ReadDuel(w, nine, forward, f.dir, t); };
    auto flank = [&](int side, float level)
    { return Tactics::CarryLane(w, nine, read(), f.spot(.65f, .76f * side), level); };
    CHECK(read().Marker == rival.Index && read().Pause > .72f && read(1.2f).Pause == 0);
    const float stillRisk = Tactics::CarryLane(w, nine, read(), forward, .95f).Risk;
    CHECK(stillRisk > .5f);
    for (int side : {-1, 1})
    {
        rival.Vel = f.spot(0, 4.4f * side);
        CHECK(read().Commitment > .99f && read().Pause < .01f);
        const auto open = flank(-side, .88f), closed = flank(side, .88f);
        CHECK(open.Escape > .70f && closed.Escape == 0);
        CHECK(open.Risk < .05f);
        auto &cover = f.player(3, 16.5f, 7 - 1.4f * side, true);
        CHECK(read().Near == 2 && read().Shield == 0);
        CHECK(flank(-side, .88f).Risk > .65f && flank(-side, .88f).Escape == 0);
        cover.bSentOff = true;
    }
    rival.Vel = {};
    nine.Vel = {};
    rival.Pos = f.spot(16.35f, 7);
    const float front = read().Shield;
    nine.FacingYawRad += PI_F;
    CHECK(read().Shield > front + .62f && read(1.2f).Shield == 0);
    auto keep = w.ReadPlay(nine, w.GetDifficultyParams(w.Config.DifficultyTier));
    CHECK(keep.Action == EChoice::Protect && (keep.Target.X - nine.Pos.X) * f.dir < -1.f);
    auto &cover = f.player(3, 14.6f, 5.5f, true);
    auto &outlet = f.player(7, 11.f, 13.5f);
    f.owner(nine);
    auto release = w.ReadPlay(nine, w.GetDifficultyParams(w.Config.DifficultyTier));
    CHECK(read().Near == 2 && read().Shield == 0 && release.Receiver == outlet.Index);
    cover.bSentOff = true;
    rival.Pos = f.spot(44, 28);
    nine.Pos = f.spot(46, 29);
    w.MatchMinutes = 89;
    CHECK(read().ProtectLead == 0);
    int &scored = f.team ? w.AwayGoals : w.HomeGoals;
    scored = 1;
    CHECK(read().ProtectLead > .9f);
    w.MatchMinutes = 42;
    CHECK(read().ProtectLead == 0);
    std::printf("duel side %d dir %g risk %.2f shield %d release %d/%d\n", f.team, f.dir, stillRisk, int(keep.Action),
                int(release.Action), release.Receiver);
}

void coverOnCross(Field f)
{
    auto &w = f.w;
    auto &s = w.AI;
    auto &taker = f.player(8, 46, 28);
    auto &first = f.player(7, 42, -3);
    auto &near = f.player(6, 43, 4);
    auto &far = f.player(4, 43, -10);
    auto &cb = f.player(2, 37, 2);
    auto &other = f.player(3, 41, 5);
    auto &sweep = f.player(10, 7, 0);
    auto &second = f.player(5, 41, -3);
    w.Ball.LastTouchTeam = f.team;
    w.Ball.LastTouchPlayerIdx = taker.Index;
    w.Ball.OwnerIdx = -1;
    w.Ball.Pos = f.spot(46, 28, 2.15);
    auto &plan = s.Team[f.team];
    plan.Chaser = first.Index;
    plan.Second = second.Index;
    plan.Receiver = far.Index;
    const auto goal = f.spot(-PitchHalfX);
    for (const bool templates : {false, true})
    {
        w.Config.bEnableTeamShapeTemplates = templates;
        auto &orders = s.Orders;
        orders[cb.Index] = {f.spot(-3, 1), ETask::Guard, .9f, -1};
        orders[other.Index] = {f.spot(6, -2), templates ? ETask::Shape : ETask::Cover, .9f, -1};
        orders[sweep.Index] = {f.spot(1, -6), ETask::Guard, .9f, -1};
        orders[near.Index] = {f.spot(43, 2), ETask::Support, .8f, -1};
        orders[second.Index] = {f.spot(39, 3), ETask::SecondBall, .95f, -1};
        orders[first.Index] = {f.spot(46, -2), ETask::Chase, 1.f, -1};
        orders[far.Index] = {f.spot(44, -13), ETask::Receive, 1.f, -1};
        Tactics::GuardCross(w, s, f.team, f.spot(45, -2), .81f);
        for (int i : {cb.Index, other.Index, sweep.Index})
            CHECK(Tactics::IsRestDefenseOrder(orders[i], goal, f.dir));
        CHECK(orders[first.Index].Job == ETask::Chase && orders[far.Index].Job == ETask::Receive);
        CHECK(orders[second.Index].Job == ETask::SecondBall);
        CHECK(orders[near.Index].Job == ETask::NearPost);
        CHECK(orders[near.Index].Target.X * f.dir > 43.f);
    }
}

void shoulder(Field f)
{
    using namespace Tactics;
    auto &w = f.w;
    auto &p = f.player(6, 0, 0);
    auto &link = f.player(7, 14, -10);
    auto &far = f.player(8, 14, 10);
    auto &near = f.player(9, 5, 0);
    auto &feed = f.player(3, -9, 1);
    f.player(0, 50, 0, true);
    f.player(2, 42, 0, true);
    p.FacingYawRad = f.dir > 0 ? PI_F : 0.f;
    p.Profile.LeftFoot = false;
    p.Profile.Vision = p.Profile.Positioning = p.Profile.FirstTouch = 93.f;
    p.Profile.ProficiencyMul = 1.f;
    p.Stamina = 100.f;
    p.SettleTime = 0;
    w.WorldStepCounter = 300;
    auto &t = w.AI.Team[f.team];
    t.Passer = feed.Index;
    t.Receiver = p.Index;
    t.Line = 43;
    w.Ball.OwnerIdx = -1;
    const auto random = w.RngState;
    auto locate = [&](const FSimPlayer &q)
    {
        const Vec3 Delta = q.Pos - p.Pos;
        return LocateOutlet(w, p, q, Facing(p, Delta.Norm2D()), Delta.Len2D(), Awareness(p));
    };
    auto &look = t.Look;
    CheckShoulder(w, look, p.Index, .55f);
    CHECK(look.Viewer == p.Index && look.Shoulder == 0);
    CHECK(look.Visible(feed.Index, w.WorldStep()) && !look.Visible(link.Index, w.WorldStep()));
    CHECK(!locate(link).CanLocate && locate(near).CanLocate && locate(feed).CanLocate);
    auto hurried = look;
    auto late = look;
    auto low = p;
    low.Profile.Vision = low.Profile.FirstTouch = low.Profile.Positioning = 47.f;
    low.Profile.ProficiencyMul = .76f;
    low.Stamina = 27;
    FFieldScan novice;
    std::swap(p, low);
    CheckShoulder(w, novice, p.Index, .55f);
    std::swap(p, low);
    CHECK(novice.Check > look.Check);
    bool glanced = false;
    for (int k = 1; k <= 12; k++)
    {
        ++w.WorldStepCounter;
        CheckShoulder(w, look, p.Index, .55f - k * SimFixedDt);
        if (look.Checking && !glanced)
        {
            glanced = true;
            const uint32_t step = w.WorldStep();
            CHECK(look.GlanceSide(p.Index, step) == look.Shoulder && look.Shoulder);
            CHECK(!look.GlanceSide(feed.Index, step) && !look.GlanceSide(p.Index, step + 1u));
            auto contact = look, braced = look;
            ++w.WorldStepCounter;
            CheckShoulder(w, contact, p.Index, .04f);
            p.BraceTime = .18f;
            CheckShoulder(w, braced, p.Index, .50f);
            p.BraceTime = 0;
            CHECK(!contact.Checking && !braced.Checking && contact.Visible(link.Index, step + 1u));
            CHECK(!braced.GlanceSide(p.Index, step + 1u) && !contact.GlanceSide(p.Index, step + 1u));
            --w.WorldStepCounter;
        }
        CheckShoulder(w, hurried, p.Index, .06f);
        std::swap(p, low);
        CheckShoulder(w, novice, p.Index, .55f - k * SimFixedDt);
        std::swap(p, low);
    }
    CHECK(glanced);
    CHECK(look.Visible(link.Index, w.WorldStep()) && !look.Visible(far.Index, w.WorldStep()));
    CHECK(!hurried.Visible(link.Index, w.WorldStep()) && !novice.Visible(link.Index, w.WorldStep()));
    CHECK(locate(link).CanLocate && locate(link).Noticed && !locate(far).CanLocate);
    CHECK(locate(link).Value(.8f, 16.f, .3f, true) > 0.f);
    CHECK(w.RngState == random && w.Ball.OwnerIdx == -1);
    // ReadPlay must also drop the unseen runner, including passes into space.
    w.Ball.OwnerIdx = p.Index;
    w.Ball.Pos = p.Pos;
    w.Ball.Pos.Z = BallRadius;
    w.Ball.Vel = {};
    w.AI.Owner = p.Index;
    w.AI.Possession = f.team;
    t.Passer = t.Receiver = -1;
    t.LastReceiver = p.Index;
    t.LastPasser = far.Index;
    t.CombinationLeft = 2.8f;
    CHECK(locate(far).CanLocate);
    t.LastPasser = feed.Index;
    t.CombinationLeft = 0;
    feed.bSentOff = near.bSentOff = far.bSentOff = true;
    auto inspect = [&](FFieldScan memory)
    {
        auto copy = std::make_unique<FSimMatchWorld>(w);
        copy->AI.Team[f.team].Look = memory;
        return copy->ReadPlay(copy->Players[p.Index], copy->GetDifficultyParams(4));
    };
    const auto blind = inspect(hurried);
    const auto open = inspect(look);
    CHECK(blind.Receiver != link.Index);
    CHECK(open.Receiver == link.Index);
    w.WorldStepCounter += 50;
    link.Vel = {};
    const float slow = locate(link).Known;
    link.Vel = f.spot(7, 0);
    CHECK(slow > locate(link).Known);
    w.WorldStepCounter += 24;
    CHECK(!locate(link).CanLocate);
    CheckShoulder(w, late, link.Index, .40f);
    CHECK(late.Viewer == link.Index && !late.Visible(far.Index, w.WorldStep()));
    w.Ball.OwnerIdx = 11 * (1 - f.team) + 2;
    CheckShoulder(w, look, -1, 0.f);
    CHECK(look.Viewer == -1 && !look.Visible(link.Index, w.WorldStep()));
    w.ResetPlay();
    CHECK(w.AI.Team[f.team].Look.Viewer == -1);
}

void lastStep(Field f)
{
    auto &w = f.w;
    auto &passer = f.player(7, -9, 9);
    auto &target = f.player(8, .404f, -1.751f);
    auto &late = f.player(5, 7, -11);
    target.Vel = f.spot(-2.68f, 2.16f);
    target.Profile.Interception = 63.f;
    target.Profile.DefEngagement = 61.f;
    target.Profile.Burst = 78.f;
    auto &b = w.Ball;
    b.OwnerIdx = -1;
    b.LastTouchTeam = f.team;
    b.LastTouchPlayerIdx = passer.Index;
    b.Pos = f.spot(0, 0, BallRadius);
    b.Vel = f.spot(6.2f, -8.57f);
    b.Spin = {};
    b.FreeKickGraceTimer = 0;
    w.ActivePass.bActive = true;
    w.ActivePass.Team = f.team;
    w.ActivePass.PasserIdx = passer.Index;
    auto &plan = w.AI.Team[f.team];
    plan.Receiver = late.Index;
    const auto initial = w.RngState;
    FControlRead read;
    auto evaluate = [&]()
    {
        read = {};
        read.Kind = EBallSituation::GroundPass;
        read.Claim[f.team] = {late.Index, late.Pos, 1.6f, 1.8f, false};
        w.ReadLastStride(read);
        return read.Claim[f.team].Player;
    };
    CHECK(evaluate() == target.Index);
    const float at = read.Claim[f.team].ContactSec;
    CHECK(at > 0.f && at <= 10.f * SimFixedDt && read.Claim[f.team].ControlSec >= at);
    plan.Receiver = target.Index;
    plan.Destination = f.spot(-40, -6);
    CHECK(evaluate() == target.Index && read.Claim[f.team].ContactSec == at);
    CHECK(w.ReadControl().Claim[f.team].Player == target.Index);
    CHECK(w.RngState == initial && b.OwnerIdx == -1 && b.LastTouchPlayerIdx == passer.Index);
    target.TouchCooldown = .34f;
    CHECK(evaluate() == late.Index);
    target.TouchCooldown = 0;
    target.StunTimer = .22f;
    CHECK(evaluate() == late.Index);
    target.StunTimer = 0;
    target.bSentOff = true;
    CHECK(evaluate() == late.Index);
    target.bSentOff = false;
    target.InRestartWall = true;
    w.Ref.WallSteps = 6;
    CHECK(evaluate() == late.Index);
    w.Ref.WallSteps = 0;
    target.InRestartWall = false;
    target.Pos = f.spot(-.54f, 0);
    target.Vel = {};
    b.Vel = f.spot(13.f, 0);
    CHECK(evaluate() == late.Index);
    target.Pos = f.spot(1.1f, 0);
    b.FreeKickGraceTimer = .33f;
    CHECK(evaluate() == late.Index);
    b.FreeKickGraceTimer = 0;
    b.Pos.Z = 1.9f;
    CHECK(evaluate() == late.Index);
    b.Pos.Z = BallRadius;
    b.Vel = f.spot(23.f, 0);
    CHECK(evaluate() == late.Index);
    b.Vel = f.spot(14.f, 0);
    auto &opp = f.player(6, 1.1f, .24f, true);
    CHECK(evaluate() == target.Index && read.Claim[1 - f.team].Player == opp.Index);
    CHECK(!read.Stable && read.Holder == -1);
    opp.Pos = f.spot(1.1f, .77f);
    opp.Profile.Interception = 68;
    CHECK(evaluate() == target.Index && read.Claim[1 - f.team].Player == -1);
    b.Pos = f.spot(0, 33.91f, BallRadius);
    b.Vel = f.spot(8, 10);
    target.Pos = f.spot(1.55f, 34.0f);
    CHECK(evaluate() == late.Index);
    CHECK(b.OwnerIdx == -1 && w.RngState == initial);
}

void checkRun(Field f)
{
    auto &w = f.w;
    auto &p = f.player(1, -1, -22);
    auto &plan = w.AI.Team[f.team];
    auto &r = w.AI.Control;
    auto &order = w.AI.Orders[p.Index];
    auto &until = w.AI.CheckRunUntil[p.Index];
    plan = {};
    plan.Line = 22.f;
    order = {f.spot(6, -19), ETask::Shape, .91f, -1};
    p.Vel = f.spot(-4);
    p.CachedAITarget = f.spot(-18, -23);
    w.Ball.OwnerIdx = -1;
    w.Ball.Pos = f.spot(4, 2);
    w.Ball.Vel = f.spot(8, 0);
    r = {};
    r.Point = f.spot(1);
    r.Kind = EBallSituation::GroundPass;
    r.Stable = false;
    r.Contested = true;
    r.HomeShare = .57f;
    r.Advantage = 0;
    Vec3 aim;
    auto evaluate = [&]()
    {
        aim = order.Target;
        return Tactics::CheckDistantTurn(w, w.AI, p, aim);
    };
    const auto step = w.WorldStep();
    const auto previous = w.AI.Turnovers;
    CHECK(evaluate() && (aim - p.Pos).Len2D() < 1.f && aim.X * f.dir < -1.f);
    CHECK(until - step >= 3u && until - step <= 11u && r.HomeShare == .57f && w.AI.Turnovers == previous);
    const auto deadline = until;
    for (w.WorldStepCounter = step + 1; w.WorldStep() < deadline; ++w.WorldStepCounter)
        CHECK(evaluate() && until == deadline);
    CHECK(!evaluate() && aim.X == order.Target.X);
    w.WorldStepCounter = step;
    until = 0;
    CHECK(evaluate());
    plan.Chaser = p.Index;
    CHECK(!evaluate() && until == 0);
    plan.Chaser = -1;
    plan.Second = p.Index;
    CHECK(!evaluate());
    plan.Second = -1;
    plan.Presser = p.Index;
    CHECK(!evaluate());
    plan.Presser = -1;
    plan.Receiver = p.Index;
    CHECK(!evaluate());
    plan.Receiver = -1;
    plan.Cover = p.Index;
    CHECK(!evaluate());
    plan.Cover = -1;
    order.Opponent = 11 * (1 - f.team) + 9;
    CHECK(!evaluate());
    order.Opponent = -1;
    CHECK(evaluate());
    r.Stable = true;
    CHECK(!evaluate() && until == 0);
    r.Stable = false;
    r.Kind = EBallSituation::Rebound;
    CHECK(!evaluate());
    r.Kind = EBallSituation::Aerial;
    r.Point = f.spot(-25);
    CHECK(!evaluate());
    r.Point = p.Pos;
    CHECK(!evaluate());
    r.Point = f.spot(1);
    w.Ball.Pos = f.spot(2, -15);
    CHECK(!evaluate());
    w.Ball.Pos = f.spot(2, 0);
    order.Target = f.spot(-9, -13);
    CHECK(!evaluate());
    order.Target = f.spot(7, -21);
    p.Profile.Vision = p.Profile.Positioning = 49;
    CHECK(evaluate());
    const auto slow = until;
    until = 0;
    p.Profile.Vision = p.Profile.Positioning = 106;
    CHECK(evaluate() && until < slow);
}

void keeperTraffic(Field f)
{
    auto &w = f.w;
    auto &g = f.player(0, -50.f, 0);
    auto &other = f.player(9, -43.1f, -.4f, true);
    f.owner(g);
    w.Ball.Pos.Z = 1.3f;
    other.Vel = f.spot(-5.8f, 1.1f);
    const auto high = [&](float width, float time = .52f)
    { return Tactics::KickTraffic(w, g, f.spot(-15.f, width), 1.95f, time, true, -1); };
    CHECK(high(1) > .8f && high(-26.f) < .2f);
    other.Vel = f.spot(0, 6.f);
    CHECK(high(0) < .10f);
    // Real example. The forward can stop drifting while the keeper
    // drops the ball and meet the rising pass 6 m from the boot.
    other.Pos = f.spot(-43.7f, 3.1f);
    other.Vel = f.spot(-.4f, 1.1f);
    other.Profile.HeightM = 1.88f;
    other.Profile.Jumping = 84.f;
    CHECK(Tactics::KickTraffic(w, g, f.spot(-18.8f, 14.2f), 1.84f, .52f, true, -1) > .76f);
    CHECK(Tactics::KickTraffic(w, g, f.spot(-18.8f, -14.2f), 1.84f, .52f, true, -1) < .15f);
    other.Pos = f.spot(-36.f, 0.f);
    other.Vel = {};
    CHECK(high(0) < .1f);
    other.bSentOff = true;
    auto &mate = f.player(2, -47.f, 0);
    CHECK(high(0) > .81f && high(-26.f) < .3f);
    mate.Pos = f.spot(-42.f, 9.1f);
    auto grounded = [&]() { return Tactics::KickTraffic(w, g, f.spot(-29.5f, 22.9f), 1.37f, .17f, false, -1); };
    CHECK(grounded() > .75f);
    mate.Pos.Y += 3.1f * f.dir;
    CHECK(grounded() == 0.f);
    mate.Pos = f.spot(-47.f, 0);
    CHECK(Tactics::KickTraffic(w, g, f.spot(-15.f, 0), 1.95f, .52f, true, mate.Index) == 0);
    g.WindTicks = 31;
    g.AnimState = EActionAnim::KickPass;
    g.ContactBall = w.Ball.Pos;
    CHECK(Tactics::DroppingToKick(g));
    auto &plan = w.AI.Team[f.team];
    plan.Passer = g.Index;
    plan.Receiver = -1;
    plan.Destination = f.spot(-15.f);
    Vec3 space = f.spot(-40.f, 9.f);
    CHECK(Tactics::ClearKickLane(w, mate, plan, space));
    CHECK(space.Y * f.dir > 2.4f);
    plan.Receiver = mate.Index;
    CHECK(!Tactics::ClearKickLane(w, mate, plan, space));
    g.ContactBall.Z = BallRadius;
    CHECK(!Tactics::DroppingToKick(g));
    g.ContactBall.Z = 1.3f;
    g.WindTicks = 0;
    CHECK(!Tactics::DroppingToKick(g));
}

void keeperExit(Field f)
{
    auto &w = f.w;
    auto &g = f.player(0, -48.f, 0);
    auto &left = f.player(2, -38.f, 11.f);
    auto &right = f.player(3, -38.f, -11.f);
    auto &nine = f.player(9, -44.f, 7.85f, true);
    f.owner(g);
    nine.Vel = f.spot(0, -5.8f);
    w.Ball.Pos.Z = 1.23f;
    FBallChoice a{EChoice::Pass, left.Index, left.Pos, .84f, .82f, .5f};
    FBallChoice b{EChoice::Pass, right.Index, right.Pos, .84f, .82f, .5f};
    const auto rushed = Tactics::BuildLane(w, g, a, .85f, .51f, f.dir);
    const auto open = Tactics::BuildLane(w, g, b, .85f, .51f, f.dir);
    nine.Vel = f.spot(0, 5.8f);
    const auto away = Tactics::BuildLane(w, g, a, .85f, .51f, f.dir);
    CHECK(rushed.Block > away.Block + .5f && rushed.Block > open.Block + .6f);
    CHECK(open.Relief > rushed.Relief && open.Trap < .1f);
    nine.Vel = f.spot(0, -5.8f);
    auto pass = w.ReadPlay(g, w.GetDifficultyParams(w.Config.DifficultyTier));
    CHECK(pass.Receiver == right.Index);
    nine.Pos = f.spot(-35.f, 11.7f);
    nine.Vel = f.spot(-3);
    const auto trap = Tactics::BuildLane(w, g, a, .85f, .51f, f.dir);
    CHECK(trap.Trap > .85f && trap.Relief < open.Relief * .3f);
    nine.bSentOff = true;
    const auto free = Tactics::BuildLane(w, g, a, .85f, .51f, f.dir);
    CHECK(free.Trap == 0 && free.Block == 0 && free.Relief > .5f);
    std::printf("keeper side %d drop race %.2f opposite %.2f away %.2f trap %.2f receiver %d\n", f.team, rushed.Block,
                open.Block, away.Block, trap.Trap, pass.Receiver);
}

void synchronise(Field f)
{
    auto &w = f.w;
    auto &passer = f.player(7, 15, 0);
    auto &striker = f.player(9, 29.4f, 4.f);
    auto &cb = f.player(3, 29.f, 10.f, true);
    f.player(2, 27, -9, true);
    f.player(0, 50, 0, true);
    passer.Profile.ThroughPass = passer.Profile.Vision = passer.Profile.Positioning = 105;
    striker.Profile.Positioning = 99;
    f.owner(passer);
    auto &plan = w.AI.Team[f.team];
    auto tryPass = [&]() { return w.ReadPlay(passer, w.GetDifficultyParams(4)); };
    CHECK(offsideAt(w, passer) & (1u << striker.Index));
    CHECK(tryPass().Receiver != striker.Index);
    striker.Vel = f.spot(-5.4f);
    auto choice = tryPass();
    CHECK(choice.Receiver == striker.Index);
    cb.Vel = f.spot(-6.f);
    CHECK(tryPass().Receiver != striker.Index);
    striker.Pos = f.spot(28.f, 4.f);
    striker.Vel = f.spot(4.f);
    plan.Receiver = striker.Index;
    plan.Passer = passer.Index;
    plan.Destination = f.spot(35.f, 5.f);
    float step = 0, retreat = 0, delay = 0;
    CHECK(!Tactics::TimeReceiver(w, striker, f.dir, plan, step, delay));
    passer.WindTicks = 12;
    CHECK(Tactics::TimeReceiver(w, striker, f.dir, plan, step, delay));
    cb.Vel = f.spot(5.f);
    CHECK(Tactics::TimeReceiver(w, striker, f.dir, plan, retreat, delay));
    CHECK(retreat > step + 1.45f && std::fabs(delay - .20f) < .0001f);
    CHECK((offsideAt(w, passer) & (1u << striker.Index)) == 0);
    plan.Receiver = -1;
    CHECK(!Tactics::TimeReceiver(w, striker, f.dir, plan, step, delay));
    std::printf("line return team %d back %d wind-up %.3f step %.2f retreat %.2f\n", f.team, choice.Receiver, delay,
                step, retreat);
}

void liftTest(Field f)
{
    using namespace Tactics;
    auto &w = f.w;
    auto &maker = f.player(7, 3, 0);
    auto &runner = f.player(9, 22.5f, 1);
    auto &back = f.player(3, 26, 11, true);
    auto &block = f.player(5, 15, 0, true);
    auto &g = f.player(0, 50, 0, true);
    g.Profile.bIsGK = true;
    maker.Profile.Positioning = maker.Profile.Vision = maker.Profile.LongPass = 96.f;
    maker.Profile.ProficiencyMul = 1.f;
    runner.Vel = f.spot(5.8f);
    runner.Profile.Speed = runner.Profile.Burst = runner.Profile.Positioning = 91.f;
    maker.Stamina = runner.Stamina = 100.f;
    f.owner(maker);
    auto &team = w.AI.Team[f.team];
    auto &order = w.AI.Orders[runner.Index];
    order = {f.spot(31.f, 1.f), ETask::RunBehind, 1.f, -1};
    team.Line = 26;
    team.Sprinter = runner.Index;
    team.Direct = .86f;
    team.Tempo = .7f;
    const auto random = w.RngState;
    auto lift = [&]() { return OverLine(w, maker, runner, f.dir, .30f, .68f, team.Line, order.Target); };
    const auto read = lift();
    CHECK(read.Opening > 0 && read.Access > .46f && read.Target.X * f.dir > 28.6f);
    CHECK(w.RngState == random && w.Ball.OwnerIdx == maker.Index);
    const auto plan = w.ReadPlay(maker, w.GetDifficultyParams(4));
    std::printf("over %.2f %.2f %.2f %.2f planned %d %.2f %.2f\n", read.Opening, read.Access, read.Target.X * f.dir,
                read.Target.Y * f.dir, int(plan.Action), plan.Target.X * f.dir, plan.Safety);
    CHECK(plan.Action == EChoice::Loft && plan.Receiver == runner.Index && plan.Target.X * f.dir > 29.f &&
          plan.Safety <= .86f);
    const Vec3 target = f.spot(34.5f, 1);
    const float flight = AirTime((target - w.Ball.Pos).Len2D(), .68f, false);
    auto clear = [&]() { return ArcRace(w, maker, runner, target, flight, .3f, f.dir, .68f, 26.f); };
    const float race = clear();
    CHECK(race > .46f);
    block.Pos = f.spot(8, .13f);
    CHECK(clear() < race * .2f);
    block.Pos = f.spot(4.3f);
    CHECK(lift().Opening == 0);
    block.Pos = f.spot(15);
    g.Pos = f.spot(30, 1);
    w.RngState = random;
    const auto retained = w.ReadPlay(maker, w.GetDifficultyParams(4));
    CHECK(clear() < race && lift().Opening == 0);
    CHECK(retained.Action == EChoice::Carry && retained.Receiver < 0);
    g.Pos = f.spot(50, 0);
    block.bSentOff = true;
    // The other side of the channel may still allow a floated pass.
    // A clear ground pass to the same runner must win the comparison.
    w.RngState = random;
    const auto roll = w.ReadPlay(maker, w.GetDifficultyParams(4));
    CHECK(roll.Action == EChoice::Through && roll.Receiver == runner.Index && roll.Target.X * f.dir > 26.f);
    CHECK(!roll.Lofted() && roll.Safety > plan.Safety);
    block.bSentOff = false;
    runner.Vel = f.spot(-2);
    CHECK(lift().Opening == 0);
    runner.Vel = f.spot(6);
    back.Pos = f.spot(21, 7);
    team.Line = 21;
    CHECK(lift().Opening == 0);
    auto changed = w.ReadPlay(maker, w.GetDifficultyParams(4));
    CHECK(changed.Receiver != runner.Index);
}

void preRun(Field f)
{
    auto &w = f.w;
    auto &linking = f.player(7, 12, -2);
    auto &carrier = f.player(4, 3, 0);
    auto &attack = f.player(9, 23, 6);
    auto &spare = f.player(10, 20, -5);
    auto &opponent = f.player(2, 28, -11, true);
    f.player(3, 28, 13, true);
    auto &keeper = f.player(0, 50, 1, true);
    auto &t = w.AI;
    auto &side = t.Team[f.team];
    auto &c = t.Control;
    auto &reach = c.Claim[f.team];
    side.Line = 28.f;
    side.Receiver = side.Scanning = linking.Index;
    side.Passer = carrier.Index;
    side.Opening = f.spot(1);
    w.Ball.Pos = f.spot(5, 0, .11f);
    w.Ball.Vel = f.spot(14, -2.f, 0);
    w.Ball.LastTouchTeam = f.team;
    w.Ball.OwnerIdx = -1;
    c.Kind = EBallSituation::GroundPass;
    c.Advantage = f.team;
    c.Contested = false;
    reach.Player = linking.Index;
    reach.ContactSec = .46f;
    reach.Point = f.spot(12, -1);
    attack.Vel = f.spot(3, -.4f);
    const FAssignment route{f.spot(27, 6), ETask::RunBehind, .85f, -1};
    auto &step = t.Orders[attack.Index];
    auto &block = t.Orders[spare.Index];
    block = {spare.Pos, ETask::Support, .76f, -1};
    keeper.Profile.bIsGK = true;
    auto read = [&]()
    {
        step = route;
        Tactics::BreakForward(w, t, f.team, f.dir);
        return side.Bending;
    };
    auto random = w.RngState;
    CHECK(read() == attack.Index);
    CHECK(step.Target.X * f.dir < 28.f && step.Target.X * f.dir > 23.f);
    CHECK((step.Target - route.Target).Len2D() > 2.f && std::fabs(step.Target.Y - attack.Pos.Y) > 1.f);
    CHECK(block.Job == ETask::Support && block.Target.Y == spare.Pos.Y && side.Sprinter < 0);
    const float lane = step.Target.Y;
    attack.Pos.Y += .34f * f.dir;
    reach.ContactSec = .12f;
    CHECK(read() == attack.Index && step.Target.Y == lane);
    attack.Pos.Y = f.spot(0, 6).Y;
    reach.ContactSec = .46f;
    block.Job = ETask::RunBehind;
    attack.StunTimer = .08f;
    CHECK(read() < 0 && side.ChannelRunner == attack.Index);
    attack.StunTimer = 0;
    block.Job = ETask::Support;
    reach.ContactSec = .08f;
    CHECK(read() < 0);
    reach.ContactSec = .46f;
    w.Ball.OwnerIdx = linking.Index;
    CHECK(read() < 0 && side.ChannelRunner < 0);
    w.Ball.OwnerIdx = -1;
    CHECK(read() == attack.Index);
    c.Contested = true;
    CHECK(read() < 0 && step.Effort == route.Effort);
    c.Contested = false;
    c.Advantage = 1 - f.team;
    CHECK(read() < 0);
    c.Advantage = f.team;
    reach.ClosingOnly = true;
    CHECK(read() < 0);
    reach.ClosingOnly = false;
    c.Kind = EBallSituation::Aerial;
    CHECK(read() < 0);
    c.Kind = EBallSituation::GroundPass;
    linking.FacingYawRad += PI_F;
    side.Opening = f.spot(-1);
    CHECK(read() < 0);
    side.Opening = f.spot(1);
    CHECK(read() == attack.Index);
    opponent.Pos = reach.Point + f.spot(.6f);
    CHECK(read() < 0);
    opponent.Pos = f.spot(28, -11);
    keeper.Pos = f.spot(32, 6);
    CHECK(read() < 0);
    keeper.Pos = f.spot(50, 1);
    CHECK(read() == attack.Index);
    attack.StunTimer = .17f;
    CHECK(read() < 0);
    attack.StunTimer = 0;
    reach.ContactSec = .97f;
    CHECK(read() < 0);
    CHECK(w.Ball.OwnerIdx == -1 && w.RngState == random && attack.Pos.X == 23.f * f.dir);
}

void offTheShoulder(Field f)
{
    auto &w = f.w;
    auto &passer = f.player(7, 12, 0);
    auto &nine = f.player(9, 25, 5);
    auto &outlet = f.player(6, 18, -7);
    auto &back = f.player(2, 28, -9, true);
    f.player(3, 28, -16, true);
    f.player(0, 51, 0, true);
    nine.Vel = f.spot(4.6f);
    nine.Profile.Positioning = 92;
    f.owner(passer);
    auto &state = w.AI;
    auto &plan = state.Team[f.team];
    plan.Sprinter = -1;
    plan.SpringAgain = 0;
    auto &run = state.Orders[nine.Index];
    run = {f.spot(27.4f, 5), ETask::RunBehind, .88f, -1};
    auto &support = state.Orders[outlet.Index];
    support = {f.spot(20, -7), ETask::Support, .77f, -1};
    auto call = [&]() { Tactics::BreakForward(w, state, f.team, f.dir); };
    call();
    CHECK(plan.Sprinter == nine.Index && run.Target.X * f.dir > 31.f && run.Effort == 1.f);
    CHECK(support.Target.Y * f.dir == -7.f && support.Job == ETask::Support);
    passer.FacingYawRad += PI_F;
    call();
    CHECK(plan.Sprinter < 0);
    plan.SpringAgain = 0;
    passer.FacingYawRad -= PI_F;
    state.Control.Contested = true;
    call();
    CHECK(plan.Sprinter < 0);
    state.Control.Contested = false;
    state.OnBall = 1.4f;
    call();
    CHECK(plan.Sprinter < 0);
    state.OnBall = .20f;
    auto &marker = f.player(5, 12.94f, 0, true);
    call();
    CHECK(plan.Sprinter < 0);
    marker.bSentOff = true;
    w.WorldStepCounter = 11;
    Tactics::ObserveLine(w, f.team, f.dir, plan);
    w.WorldStepCounter = 20;
    back.Pos = f.spot(26, -9);
    w.Players[11 * (1 - f.team) + 3].Pos = f.spot(26, -16);
    plan.Line = w.OffsideLine(f.team);
    Tactics::ObserveLine(w, f.team, f.dir, plan);
    const float early = Tactics::SeenAtKick(w, f.team, plan.Line, .23f, .2f);
    const float clear = Tactics::SeenAtKick(w, f.team, plan.Line, .23f, .93f);
    CHECK(plan.Line == 26.f && early > clear + .6f && clear > 26.f);
    CHECK((offsideAt(w, passer) & (1u << nine.Index)) == 0);
    nine.Pos = f.spot(26.45f, 5);
    CHECK((offsideAt(w, passer) & (1u << nine.Index)) != 0);
    w.WorldStepCounter = 50;
    CHECK(Tactics::SeenAtKick(w, f.team, plan.Line, .23f, .35f) == plan.Line);
}

void cleanContact(Field f)
{
    auto &w = f.w;
    auto &carrier = f.player(9, 12, 0);
    auto &defender = f.player(2, 13.13f, 0, true);
    auto &support = f.player(6, 8, 0);
    auto &anchor = f.player(3, 18, 4, true);
    carrier.Vel = {};
    defender.Profile.Tackling = defender.Profile.Balance = defender.Profile.FirstTouch = 91;
    defender.Profile.DefAwareness = 90;
    defender.Profile.ProficiencyMul = 1.f;
    f.owner(carrier);
    w.RngState = 1;
    w.Ball.Pos = f.spot(12.55f, 0, BallRadius);
    const Vec3 aim = f.spot(-1);
    const int other = 1 - f.team;
    const auto near = Tactics::WinContact(w, defender, aim, .58f, false);
    CHECK(!near.Loose && near.Settle > 0.f);
    const auto standing = Tactics::ChallengeRisk(w, defender, carrier, w.AI.Team[other]);
    w.PlayerStats[defender.StatIdx].YellowCards = 1;
    const auto warned = Tactics::ChallengeRisk(w, defender, carrier, w.AI.Team[other]);
    CHECK(warned.Slide < standing.Slide * .6f && warned.Standing < standing.Standing);
    auto secure = w;
    auto &winner = secure.Players[defender.Index];
    secure.ExecuteTackle(winner, false);
    CHECK(secure.Ball.OwnerIdx == winner.Index && winner.SettleTime > 0.f && secure.TeamStats[other].Tackles == 1);
    const auto *event = secure.BallEventAt(secure.BallEventSerial());
    CHECK(event && event->Actor == winner.Index && event->Kind == EBallEventKind::GroundTouch);
    defender.Pos = f.spot(13.60f, 0);
    defender.Vel = f.spot(-5.2f);
    carrier.Vel = f.spot(5.5f);
    w.Ball.Vel = f.spot(4.6f);
    auto fast = Tactics::WinContact(w, defender, aim, 1.05f, false);
    CHECK(fast.Loose && fast.Out.Len2D() > 3.f && fast.Out.X * f.dir < 0);
    auto slide = w;
    slide.ExecuteTackle(slide.Players[defender.Index], true);
    CHECK(slide.Ball.OwnerIdx < 0 && slide.Players[defender.Index].TouchCooldown > .30f);
    unsigned changes = w.AI.Turnovers;
    w.ExecuteTackle(defender, false);
    CHECK(w.Ball.OwnerIdx < 0 && w.Ball.LastTouchTeam == other && defender.TouchCooldown > .1f);
    event = w.BallEventAt(w.BallEventSerial());
    CHECK(event && event->Kind == EBallEventKind::DuelSqueeze && event->Actor == defender.Index);
    CHECK(w.TeamStats[other].Tackles == 1 && w.Ball.Vel.X * f.dir < 0);
    w.PlanTeams(0);
    CHECK(w.AI.Possession == f.team && w.AI.Turnovers == changes);
    CHECK(!w.AI.Control.Stable && w.AI.Control.Holder < 0 && w.AI.Control.Kind == EBallSituation::Loose);
    CHECK(w.AI.Team[f.team].Chaser >= 0 && w.AI.Team[other].Chaser >= 0);
    w.Ball.Pos = support.Pos;
    w.Ball.Pos.Z = BallRadius;
    w.Ball.Vel = {};
    f.owner(support);
    CHECK(w.AI.Possession == f.team && w.AI.Turnovers == changes);
    f.owner(anchor);
    CHECK(w.AI.Possession == other && w.AI.Turnovers == changes + 1);
}

void lineupLock(Field f)
{
    auto &w = f.w;
    const int side = f.team;
    for (auto &p : w.Players)
        p.bSentOff = false;
    w.Config.bAdaptiveCoach = true;
    w.Config.bCoachSubstitutions = false;
    w.Config.bEnableAwaySubs = true;
    w.MatchMinutes = 66;
    auto &p = w.Players[side * 11 + 4];
    p.Stamina = 24.f;
    auto fresh = p.Profile;
    fresh.Id = 903425;
    fresh.InitialStamina = 96.f;
    w.Reserves[side].push_back({4, 903425, p.Profile.Pos, fresh});
    CHECK(w.CoachActive(side) && w.RecommendSub(side) == 0);
    CHECK(w.CoachStoppage() == 0 && p.Profile.Id != fresh.Id);
    std::string reason;
    CHECK(w.QueueTeamSubstitution(side, 4, fresh, 94.f, 903425, reason));
    CHECK(w.CoachStoppage() == 1 && p.Profile.Id == fresh.Id);
    CHECK(w.CoachStoppage() == 0);
    w.SetHumanControl(true);
    CHECK(!w.CoachActive(0) && w.CoachActive(1));
}

void pursuit(Field f)
{
    auto &w = f.w;
    auto &a = f.player(6, 10, 4);
    auto &b = f.player(7, 10, -4.1f);
    b.Profile = a.Profile;
    b.Stamina = a.Stamina;
    b.FacingYawRad = a.FacingYawRad;
    auto &o = f.player(4, 16, 1, true);
    auto &ball = w.Ball;
    ball.OwnerIdx = -1;
    ball.LastTouchPlayerIdx = o.Index;
    ball.LastTouchTeam = o.Team;
    ball.Pos = f.spot(10, 0, BallRadius);
    ball.Vel = ball.Spin = {};
    w.PlanTeams(0);
    auto read = [&]() { return w.ReadControl().Claim[f.team]; };
    CHECK(read().Player == a.Index && w.AI.Team[f.team].Chaser == a.Index);
    b.Pos = f.spot(10, -3.96f);
    auto hold = read();
    CHECK(hold.Player == a.Index && !hold.ClosingOnly);
    auto after = w;
    after.RecordBallEvent(EBallEventKind::GroundBounce, -1, {}, {}, ball.Pos);
    CHECK(after.ReadControl().Claim[f.team].Player == b.Index);
    a.StunTimer = 1.f;
    CHECK(read().Player == b.Index);
    a.StunTimer = 0.f;
    a.bSentOff = true;
    CHECK(read().Player == b.Index);
    a.bSentOff = false;
    b.Pos = f.spot(10, -1.f);
    CHECK(read().Player == b.Index);
    b.Pos = f.spot(10, -.72f);
    a.Pos = f.spot(10, .82f);
    CHECK(read().Player == b.Index);
    w.PlanTeams(0);
    CHECK(w.AI.Team[f.team].Chaser == b.Index && !w.AI.Control.Stable && w.AI.Possession < 0);
    auto &claim = w.AI.Control.Claim[f.team];
    CHECK(claim.ControlSec < hold.ControlSec - .18f && claim.ControlSec >= claim.ContactSec);
}

void shorthanded(const Squads &sides)
{
    // All nine shapes, home/away and both ends. Remove each outfielder in
    // turn, including close games, late deficits and multiple dismissals.
    auto game = std::make_unique<FSimMatchWorld>();
    auto &w = *game;
    for (int team : {0, 1})
        for (int sign : {-1, 1})
            for (int shape : {433, 442, 4231, 4213, 4123, 4222, 352, 343, 532})
            {
                FSimMatchConfig cfg;
                cfg.RandomSeed = 190622;
                const auto &line = sides.at({shape, 100});
                start(w, cfg, line, line);
                w.HomeAttackDir = sign;
                w.SetPieceType = ESetPieceType::None;
                w.Phase = EMatchPhase::LivePlay;
                int first = team * 11;
                for (int gone = 1; gone <= 10; ++gone)
                    for (int reds = 1; reds <= 4; ++reds)
                    {
                        for (auto &p : w.Players)
                            p.bSentOff = false;
                        for (int j = 0; j < reds; ++j)
                            w.Players[first + 1 + (gone - 1 + j) % 10].bSentOff = true;
                        for (int behind : {0, 1})
                        {
                            w.MatchMinutes = 81.f;
                            w.HomeGoals = team == behind;
                            w.AwayGoals = team != behind;
                            Tactics::ReadNumbers(w, w.AI);
                            const auto &plan = w.AI.Team[team];
                            int backs = 0, screen = 0, high = 0, mid = 0;
                            bool identity = true, valid = true;
                            for (auto &p : w.Players)
                            {
                                const auto &r = p.StandIn;
                                const int i = p.Index - first;
                                const bool expected = p.Team == team && !p.Profile.bIsGK && !p.bSentOff;
                                valid = valid && r.Active() == expected;
                                if (!expected) continue;
                                identity =
                                    identity && p.Slot == i && p.Profile.Pos == line.players[i].Pos &&
                                    p.Profile.Id == line.players[i].Id && p.Profile.Speed == line.players[i].Speed &&
                                    p.AnchorNormX == line.board[i].first && p.AnchorNormY == line.board[i].second;
                                backs += Tactics::CentreBack(p) || Tactics::FullBack(p);
                                high += Tactics::Striker(p);
                                screen += Tactics::Pivot(p);
                                mid += r.Job == EStandIn::Middle;
                                for (int j = 1; j < i; ++j)
                                {
                                    const auto &other = w.Players[first + j].StandIn;
                                    if (other.Active() && std::fabs(r.X - other.X) < 1.f &&
                                        std::fabs(r.Y - other.Y) < 1.f)
                                        valid = false;
                                }
                            }
                            CHECK(identity && valid);
                            CHECK(plan.Available == 11 - reds && plan.Extra == -reds &&
                                  w.AI.Team[1 - team].Extra == reds);
                            CHECK((backs == 3 || backs == 4) && (backs + mid + screen + high == 10 - reds) &&
                                  screen == 1 && mid >= 1);
                            CHECK(high == (behind && reds <= 2 ? 2 : 1));
                            if (shape == 433 && reds == 1 && !behind)
                            {
                                if (gone == 2 || gone == 3) CHECK(Tactics::CentreBack(w.Players[first + 5]));
                                if (gone == 1 || gone == 4)
                                {
                                    const auto &remaining = w.Players[first + 5 - gone];
                                    CHECK(Tactics::FullBack(remaining) &&
                                          remaining.StandIn.Y * remaining.AnchorNormY > 0);
                                }
                            }
                        }
                    }
                for (auto &p : w.Players)
                    p.bSentOff = false;
                w.HomeGoals = w.AwayGoals = 0;
                w.MatchMinutes = 15;
                w.Ball.OwnerIdx = (1 - team) * 11 + 8;
                w.Ball.Pos = w.Players[w.Ball.OwnerIdx].Pos;
                w.AI.ShapeIn = 0;
                w.PlanTeams(0);
                const auto initial = w.AI.Team[team], extra = w.AI.Team[1 - team];
                w.Players[first + 2].bSentOff = true;
                w.AI.ShapeIn = 0;
                w.PlanTeams(0);
                CHECK(w.AI.Team[team].Available == 10 && w.AI.Team[team].Risk < initial.Risk &&
                      w.AI.Team[team].Width < initial.Width);
                CHECK(w.AI.Team[1 - team].Width > extra.Width && w.AI.Team[1 - team].Tempo > extra.Tempo);
                w.Players[(1 - team) * 11 + 4].bSentOff = true;
                w.AI.ShapeIn = 0;
                w.PlanTeams(0);
                CHECK(w.AI.Team[0].Extra == 0 && w.AI.Team[1].Extra == 0 && w.Players[8].StandIn.Active() &&
                      w.Players[19].StandIn.Active());
                for (auto &p : w.Players)
                    p.bSentOff = false;
                w.AI.ShapeIn = 0;
                w.PlanTeams(0);
                CHECK(w.AI.Team[team].Available == 11 && !w.Players[first + 5].StandIn.Active());
            }
}

void redKeeper(const Squads &sides)
{
    auto game = std::make_unique<FSimMatchWorld>();
    auto &w = *game;
    for (int team : {0, 1})
        for (int sign : {-1, 1})
        {
            FSimMatchConfig cfg;
            cfg.RandomSeed = 360781;
            start(w, cfg, sides.at({433, 100}), sides.at({352, 101}));
            w.HomeAttackDir = sign;
            const int g = team * 11;
            const int goneId = w.Players[g].Profile.Id;
            w.Players[g].bSentOff = true;
            w.CompleteDismissals();
            const int away = w.Ref.SlotSwaps[team];
            CHECK(away > g && away < g + 11 && w.Players[away].bSentOff && w.Players[away].Profile.Id == goneId);
            const int keptId = w.Players[g].Profile.Id;
            const int keptStat = w.Players[g].StatIdx;
            CHECK(!w.Players[g].bSentOff && keptId != goneId && w.Players[g].Profile.bIsGK);
            w.SetupKickOff(1 - team);
            for (int j = g; j < g + 11; ++j)
            {
                const auto &p = w.Players[j];
                CHECK(p.StandIn.Active() == (j != g && j != away));
                CHECK(p.bSentOff || p.Pos.X * (p.Team ? -sign : sign) <= 0.f);
            }
            w.SetPieceType = ESetPieceType::GoalKick;
            w.SetPieceTeam = team;
            w.SetPieceSpot = {-47.f * (team ? -sign : sign), -5.f, BallRadius};
            w.ArrangeRestart(g);
            CHECK(w.AI.Team[team].Available == 10 && w.Players[g].StatIdx == keptStat);
            CHECK(w.Players[g].Profile.Id == keptId && w.Players[g].Profile.bIsGK && !w.Players[g].StandIn.Active());
            CHECK(w.Players[away].bSentOff && !w.Players[away].StandIn.Active());
            w.SetPieceType = ESetPieceType::None;
            w.Phase = EMatchPhase::LivePlay;
            w.Ball.OwnerIdx = g;
            w.Ball.Pos = w.Players[g].Pos;
            w.Ball.Pos.Z = BallRadius;
            w.AI.ShapeIn = 0;
            w.PlanTeams(0);
            CHECK(w.AI.Team[team].Available == 10 && w.AI.Team[team].Receiver != away &&
                  w.AI.Team[team].Chaser != away);
        }
}

void blocks(Field f)
{
    auto &w = f.w;
    auto &p = f.player(9, 24, 0);
    auto &wall = f.player(2, 34, 0, true);
    wall.InRestartWall = true;
    auto &ball = w.Ball;
    ball.OwnerIdx = -1;
    ball.LastTouchTeam = f.team;
    ball.LastTouchPlayerIdx = p.Index;
    ball.Pos = f.spot(34, 0, wall.Profile.HeightM + .58f);
    ball.Vel = f.spot(26);
    w.OnShotReleased(p, ball.Vel, false);
    CHECK(!w.BlockShot() && ball.LastTouchPlayerIdx == p.Index);
    ball.Pos.Z = wall.Profile.HeightM - .32f;
    w.Ref.WallSteps = 15;
    CHECK(!w.BlockShot() && ball.LastTouchPlayerIdx == p.Index);
    w.Ref.WallSteps = 0;
    CHECK(w.BlockShot() && ball.LastTouchPlayerIdx == wall.Index && ball.OwnerIdx < 0);
    CHECK(ball.Vel.X * f.dir < 0 && w.ActiveShotId());
    w.PlanTeams(0);
    CHECK(w.AI.Control.Kind == EBallSituation::Rebound && !w.AI.Control.Stable);
}
}

int main(int argc, char **argv)
{
    if (argc != 2) return 2;
    auto sides = load(argv[1]);
    shorthanded(sides);
    redKeeper(sides);
    for (int team : {0, 1})
        for (int sign : {-1, 1})
        {
            Field f(sides, team, sign);
            // One reusable call site. At -O0, Darwin reserves a separate
            // world-sized temporary for every by-value call in this scope.
            for (const auto scenario :
                 {shotReport,  goalChain,      deflectedMiss, reading,  blindCross,   launch,        press,
                  lineRead,    stepOut,        blocks,        dropping, balance,      controlPress,  restartTempo,
                  duel,        coverOnCross,   checkRun,      lastStep, shoulder,     keeperTraffic, keeperExit,
                  synchronise, offTheShoulder, liftTest,      preRun,   cleanContact, lineupLock,    pursuit})
                scenario(f);
        }
    std::printf("%d principle checks, %d failed\n", checked, failed);
    return failed != 0;
}
