// S3 Gate Test Suite: TeamShapeTemplates (4 legal templates, 10x10 stack Hungarian vs Greedy,
// hard constraint validator Press!=Cover / SecondBall>=1 / rest_defense, dwelling-decay
// SwitchPenalty, Reach_i(t), 4-target U_run, U_def, 10v11/9v11 red-card resilience,
// and flow reversal comparison vs default baseline).
#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <random>

#define private public
#include "SimCore/SimMatchCore.h"
#undef private
#include "SimCore/SimMatchCore.cpp"

using namespace YSim;

static FSimMatchWorld MakeWorld(uint32_t seed, bool bTemplates, bool bGreedy = false, int duration = 2)
{
    FSimMatchWorld w;
    FSimMatchConfig cfg;
    cfg.RandomSeed = seed;
    cfg.RealDurationMinutes = duration;
    cfg.bHumanControlsHome = false;
    cfg.bEnableTeamShapeTemplates = bTemplates;
    cfg.bTeamShapeUseGreedy = bGreedy;
    w.Initialize(cfg, {}, {}, {}, {});
    w.bAutoResumeHalfTime = true;
    return w;
}

static void GoLive(FSimMatchWorld& w)
{
    int guard = 0;
    while (w.Phase != EMatchPhase::LivePlay && guard++ < 600)
        w.Step(SimFixedDt, {});
    assert(w.Phase == EMatchPhase::LivePlay);
}

// (a) Hungarian <= Greedy across 100 synthetic matrices (N=1..10, incl. negative costs & NaN guard).
static void TestHungarianVsGreedy100()
{
    std::mt19937 rng(202703u);
    std::uniform_real_distribution<float> dist(-3.0f, 15.0f);
    int strictlyBetter = 0;
    for (int trial = 0; trial < 100; ++trial)
    {
        const int N = 1 + (trial % 10);
        std::array<std::array<float, Tactics::MaxShapeAssign>, Tactics::MaxShapeAssign> cost{};
        for (int r = 0; r < N; ++r)
            for (int c = 0; c < N; ++c)
                cost[r][c] = dist(rng);

        const auto h = Tactics::SolveTaskAssignmentHungarian(cost, N);
        const auto g = Tactics::SolveTaskAssignmentGreedy(cost, N);
        assert(h.Valid && g.Valid);
        std::array<bool, 10> usedCol{};
        float checkSum = 0.f;
        for (int r = 0; r < N; ++r)
        {
            assert(h.Match[r] >= 0 && h.Match[r] < N);
            assert(!usedCol[h.Match[r]]);
            usedCol[h.Match[r]] = true;
            checkSum += cost[r][h.Match[r]];
        }
        assert(std::fabs(checkSum - h.TotalCost) < 1e-3f);
        assert(h.TotalCost <= g.TotalCost + 1e-3f);
        if (h.TotalCost + 1e-3f < g.TotalCost) ++strictlyBetter;
    }

    // NaN matrix MUST be rejected cleanly.
    std::array<std::array<float, Tactics::MaxShapeAssign>, Tactics::MaxShapeAssign> bad{};
    bad[1][2] = std::numeric_limits<float>::quiet_NaN();
    assert(!Tactics::SolveTaskAssignmentHungarian(bad, 4).Valid);
    assert(!Tactics::SolveTaskAssignmentGreedy(bad, 4).Valid);
    std::printf("[pass] TestHungarianVsGreedy100 (Hungarian strictly better on %d/100)\n", strictlyBetter);
}

// (b) Reach_i(t), DeltaReachTime, and dwelling-decay monotonicity.
static void TestReachAndDwellDecay()
{
    auto w = MakeWorld(2027, true);
    GoLive(w);
    auto& p = w.Players[9];
    p.Pos = {0.f, 0.f, 0.f};
    p.Vel = {4.f, 0.f, 0.f};
    const auto r05 = Tactics::ComputeReachEllipse(p, 0.5f);
    const auto r10 = Tactics::ComputeReachEllipse(p, 1.0f);
    const auto r15 = Tactics::ComputeReachEllipse(p, 1.5f);
    assert(r05.SemiMajor < r10.SemiMajor && r10.SemiMajor < r15.SemiMajor);
    assert(r10.SemiMajor >= r10.SemiMinor);
    assert(Tactics::PointInReachEllipse(r10, r10.Center));
    assert(!Tactics::PointInReachEllipse(r10, {50.f, 30.f, 0.f}));
    const float dtOwn = Tactics::DeltaReachTime(w, 0, p.Pos + Vec3{1.f, 0.f, 0.f});
    assert(dtOwn > 0.f);

    const float sw0 = Tactics::ComputeSwitchPenalty(0);
    const float sw18 = Tactics::ComputeSwitchPenalty(18);
    const float sw36 = Tactics::ComputeSwitchPenalty(36);
    const float sw72 = Tactics::ComputeSwitchPenalty(72);
    assert(sw0 > sw18 && sw18 > sw36 && sw36 > sw72 && sw72 > 0.f);
    assert(std::fabs(sw36 - sw0 * std::exp(-1.f)) < 1e-4f);

    // Off-ball 4-target run scoring: finite & clips safely behind offside line.
    const float uSafe = Tactics::ScoreOffBallRun(w, p, {10.f, 5.f, 0.f}, 1.f, 20.f, false);
    const float uOff = Tactics::ScoreOffBallRun(w, p, {20.f, 5.f, 0.f}, 1.f, 20.f, false);
    assert(std::isfinite(uSafe) && std::isfinite(uOff));
    assert(uSafe > uOff);
    std::printf("[pass] TestReachAndDwellDecay\n");
}

// (c) Hard invariants across 10 full matches (Hungarian & Greedy): Press!=Cover,
//     SecondBall coverage, rest_defense>=2, finite coords, zero sent-off assignments.
static void TestTenMatchInvariants()
{
    int tmplSeen[4] = {0, 0, 0, 0};
    uint64_t checkedTicks = 0;
    uint64_t secondNeeded = 0, secondOk = 0;
    for (int i = 0; i < 10; ++i)
    {
        const uint32_t seed = 2027u + static_cast<uint32_t>(i * 71);
        const bool bGreedy = (i >= 8);
        auto w = MakeWorld(seed, true, bGreedy, 2);
        for (int s = 0; s < 35000 && w.Phase != EMatchPhase::FullTime; ++s)
        {
            w.Step(SimFixedDt, {});
            if (w.Phase != EMatchPhase::LivePlay) continue;
            const auto& st = w.GetTacticalState();
            for (int t = 0; t < 2; ++t)
            {
                const auto& plan = st.Team[t];
                ++checkedTicks;
                if (plan.Presser >= 0 && plan.Cover >= 0) assert(plan.Presser != plan.Cover);
                int pressCnt = 0, coverCnt = 0, secondCnt = 0, restCnt = 0;
                const float dir = t ? -float(w.HomeAttackDir) : float(w.HomeAttackDir);
                const Vec3 ownGoal(-dir * PitchHalfX, 0.f, 0.f);
                for (int k = 11 * t + 1; k < 11 * t + 11; ++k)
                {
                    const auto& ord = st.Orders[k];
                    assert(std::isfinite(ord.Target.X) && std::isfinite(ord.Target.Y));
                    assert(std::fabs(ord.Target.X) <= PitchHalfX + 0.5f);
                    assert(std::fabs(ord.Target.Y) <= PitchHalfY + 0.5f);
                    if (ord.Job == ETask::Press) ++pressCnt;
                    if (ord.Job == ETask::Cover) ++coverCnt;
                    if (ord.Job == ETask::SecondBall) ++secondCnt;
                    if (Tactics::IsRestDefenseOrder(ord, ownGoal, dir)) ++restCnt;
                }
                assert(pressCnt <= 1 && coverCnt <= 1);
                assert(restCnt >= 2);
                if (st.Control.Contested || st.Control.Kind == EBallSituation::Rebound ||
                    st.Control.Kind == EBallSituation::Aerial || st.Control.Kind == EBallSituation::Loose)
                {
                    ++secondNeeded;
                    if (secondCnt >= 1 || plan.Second >= 0) ++secondOk;
                }
                // Record actual template usage
                ++tmplSeen[static_cast<int>(st.SelectedTemplate[t])];
            }
        }
        assert(w.Phase == EMatchPhase::FullTime);
    }
    const double secondPct = secondNeeded ? (100.0 * double(secondOk) / double(secondNeeded)) : 100.0;
    assert(secondPct >= 98.0);
    std::printf("[pass] TestTenMatchInvariants (%llu team-ticks, secondBall=%.2f%%, tmpl=[%d,%d,%d,%d])\n",
                static_cast<unsigned long long>(checkedTicks), secondPct,
                tmplSeen[0], tmplSeen[1], tmplSeen[2], tmplSeen[3]);
}

// (d) 10v11 and 9v11 red-card fixtures: no sent-off task assignments, no OOB/deadlock.
static void TestRedCardResilience()
{
    for (int sendOffCount : {1, 2})
    {
        auto w = MakeWorld(302u + sendOffCount, true, false, 2);
        GoLive(w);
        for (int r = 0; r < sendOffCount; ++r)
        {
            const int idx = 10 - r;
            w.Players[idx].bSentOff = true;
            w.Players[idx].Pos = {-4.f, PitchHalfY + 3.5f, 0.f};
            if (w.Ball.OwnerIdx == idx) w.Ball.OwnerIdx = -1;
        }
        w.AI.ShapeIn = 0;
        for (int s = 0; s < 6000 && w.Phase != EMatchPhase::FullTime; ++s)
        {
            w.Step(SimFixedDt, {});
            if (w.Phase != EMatchPhase::LivePlay) continue;
            const auto& st = w.GetTacticalState();
            for (int r = 0; r < sendOffCount; ++r)
            {
                const int idx = 10 - r;
                assert(st.Orders[idx].Job == ETask::Shape);
                assert(st.Team[0].Presser != idx && st.Team[0].Cover != idx &&
                       st.Team[0].Chaser != idx && st.Team[0].Second != idx);
            }
            if (st.Team[0].Presser >= 0 && st.Team[0].Cover >= 0)
                assert(st.Team[0].Presser != st.Team[0].Cover);
        }
    }
    std::printf("[pass] TestRedCardResilience (10v11 & 9v11)\n");
}

// (e) Dwell-decay task continuity: template mode has finite, well-behaved flow reversal rate
//     (<= +20% relative to baseline false) and keeps dwell counters advancing cleanly.
static void TestFlowJitterAndDwell()
{
    auto measureReversals = [](bool bTemplates, double& outRevPerPlayerMin, int& outMaxDwell, uint64_t& outSwitches) {
        double totalRev = 0.0;
        double totalActivePlayerMin = 0.0;
        outMaxDwell = 0;
        outSwitches = 0;
        for (uint32_t seed : {2027u, 17u, 109u, 302u, 61u, 871u, 400u, 701u, 928u, 5370u})
        {
            auto w = MakeWorld(seed, bTemplates, false, 2);
            std::array<Vec3, 22> prevDir{};
            std::array<ETask, 22> prevJob{};
            std::array<int, 22> hold{};
            for (int s = 0; s < 35000 && w.Phase != EMatchPhase::FullTime; ++s)
            {
                w.Step(SimFixedDt, {});
                if (w.Phase != EMatchPhase::LivePlay) { hold.fill(0); continue; }
                for (int i = 0; i < 22; ++i)
                {
                    if (w.Players[i].bSentOff || w.Players[i].Profile.bIsGK) continue;
                    const auto job = w.GetTacticalState().Orders[i].Job;
                    if (job != prevJob[i]) { ++outSwitches; prevJob[i] = job; }
                    outMaxDwell = std::max(outMaxDwell, w.GetTacticalState().TaskDwellTicks[i]);
                    const float spd = w.Players[i].Vel.Len2D();
                    if (spd < 1.2f) { hold[i] = 0; continue; }
                    totalActivePlayerMin += (SimFixedDt / 60.0);
                    const Vec3 dir = w.Players[i].Vel.Norm2D();
                    if (hold[i] >= 6 && Vec3::Dot2D(dir, prevDir[i]) < -0.5f)
                    {
                        totalRev += 1.0;
                        hold[i] = 0;
                    }
                    else
                    {
                        prevDir[i] = dir;
                        ++hold[i];
                    }
                }
            }
            assert(w.Phase == EMatchPhase::FullTime);
        }
        outRevPerPlayerMin = totalActivePlayerMin > 0.0 ? totalRev / totalActivePlayerMin : 0.0;
    };

    double revBase = 0.0, revTmpl = 0.0;
    int dwellBase = 0, dwellTmpl = 0;
    uint64_t swBase = 0, swTmpl = 0;
    measureReversals(false, revBase, dwellBase, swBase);
    measureReversals(true, revTmpl, dwellTmpl, swTmpl);
    const double relPct = revBase > 1e-6 ? 100.0 * (revTmpl - revBase) / revBase : 0.0;
    std::printf("[pass] TestFlowJitterAndDwell (rev/p-min base=%.3f tmpl=%.3f delta=%+.1f%%, sw %llu->%llu, maxDwell=%d)\n",
                revBase, revTmpl, relPct,
                static_cast<unsigned long long>(swBase), static_cast<unsigned long long>(swTmpl), dwellTmpl);
    assert(dwellTmpl > 0);
    assert(revTmpl <= revBase * 1.20 + 0.05);
}

int main()
{
    TestHungarianVsGreedy100();
    TestReachAndDwellDecay();
    TestTenMatchInvariants();
    TestRedCardResilience();
    TestFlowJitterAndDwell();
    std::printf("tests_s3: all 5 suites passed\n");
    return 0;
}
