// S0 Gate Test Suite: MatchEvents ring buffers, ShotChain causal tracking,
// configurable stoppage SoftLimit/HardLimit/MaxFinish, anomaly detectors,
// ResetPlay preservation, and bTraceBallEvents zero-RNG determinism.
#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#define YF_TEST_LEGACY_LIMITS 1 // offline regression only
#define private public
#include "SimCore/SimMatchCore.h"
#undef private
#include "SimCore/SimMatchCore.cpp"
#include "SimCore/TacticalSample.h"

using namespace YSim;

static uint64_t HashMix(uint64_t h, uint64_t v)
{
    h ^= v;
    h *= 1099511628211ull;
    return h;
}

static uint64_t HashFloat(uint64_t h, float f)
{
    uint32_t u = 0;
    std::memcpy(&u, &f, sizeof(u));
    return HashMix(h, u);
}

static uint64_t WorldHash(const FSimMatchWorld& w)
{
    uint64_t h = 14695981039346656037ull;
    h = HashMix(h, w.RngState);
    h = HashMix(h, static_cast<uint64_t>(w.Half));
    h = HashMix(h, static_cast<uint64_t>(w.Phase));
    h = HashMix(h, static_cast<uint64_t>(w.Clock().Ticks));
    h = HashMix(h, static_cast<uint64_t>(w.HomeGoals));
    h = HashMix(h, static_cast<uint64_t>(w.AwayGoals));
    h = HashMix(h, static_cast<uint64_t>(w.Ball.OwnerIdx + 2));
    h = HashMix(h, static_cast<uint64_t>(w.Ball.LastTouchPlayerIdx + 2));
    h = HashMix(h, static_cast<uint64_t>(w.Ball.LastTouchTeam + 2));
    h = HashFloat(h, w.Ball.Pos.X);
    h = HashFloat(h, w.Ball.Pos.Y);
    h = HashFloat(h, w.Ball.Pos.Z);
    h = HashFloat(h, w.Ball.Vel.X);
    h = HashFloat(h, w.Ball.Vel.Y);
    h = HashFloat(h, w.Ball.Vel.Z);
    h = HashMix(h, w.GetTacticalState().DecisionSerial);
    return h;
}

static FSimMatchWorld MakeWorld(uint32_t seed, int duration = 2, bool extraTime = false)
{
    FSimMatchWorld w;
    FSimMatchConfig cfg;
    cfg.RandomSeed = seed;
    cfg.RealDurationMinutes = duration;
    cfg.bHumanControlsHome = false;
    cfg.ExtraTimeIfDraw = extraTime;
    w.Initialize(cfg, {}, {}, {}, {});
    w.bAutoResumeHalfTime = true;
    return w;
}

static void AdvanceToLivePlay(FSimMatchWorld& w)
{
    int guard = 0;
    while (w.Phase != EMatchPhase::LivePlay && guard++ < 600)
        w.Step(SimFixedDt, {});
    assert(w.Phase == EMatchPhase::LivePlay);
}

static int CountSampleColumns(const std::string& row)
{
    if (row.empty()) return 0;
    int commas = 0;
    for (char ch : row)
        if (ch == ',') ++commas;
    return commas + 1;
}

// 1) bTraceBallEvents on vs off: bit-for-bit identical world state across 20 matches,
//    plus TacticalSample [144..146] gated cleanly by bTraceBallEvents.
static void TestDeterminismAndTraceFlag()
{
    for (uint32_t i = 0; i < 20; ++i)
    {
        const uint32_t seed = 2027u + i * 37u;
        FSimMatchConfig cOff;
        cOff.RandomSeed = seed;
        cOff.RealDurationMinutes = 2;
        cOff.bHumanControlsHome = false;
        cOff.bTraceBallEvents = false;

        FSimMatchConfig cOn = cOff;
        cOn.bTraceBallEvents = true;

        FSimMatchWorld wOff, wOn;
        wOff.Initialize(cOff, {}, {}, {}, {});
        wOn.Initialize(cOn, {}, {}, {}, {});
        wOff.bAutoResumeHalfTime = true;
        wOn.bAutoResumeHalfTime = true;

        uint64_t hOff = 0, hOn = 0;
        int steps = 0;
        while ((wOff.Phase != EMatchPhase::FullTime || wOn.Phase != EMatchPhase::FullTime) && steps < 40000)
        {
            wOff.Step(SimFixedDt, {});
            wOn.Step(SimFixedDt, {});
            ++steps;
            hOff = HashMix(hOff, WorldHash(wOff));
            hOn = HashMix(hOn, WorldHash(wOn));
            if (steps % 200 == 0)
            {
                assert(CountSampleColumns(Observer::Sample(wOff)) == 144);
                assert(CountSampleColumns(Observer::Sample(wOn)) == 147);
            }
        }
        assert(wOff.Phase == EMatchPhase::FullTime && wOn.Phase == EMatchPhase::FullTime);
        assert(hOff == hOn);
        assert(wOff.RngState == wOn.RngState);
        assert(wOff.BallEventSerial() == wOn.BallEventSerial());
        assert(wOff.BallEventSerial() > 0);
        // Check strictly monotonic EventId inside retained ring window.
        const uint64_t head = wOn.BallEventSerial();
        const uint64_t start = head > 256 ? head - 255 : 1;
        uint64_t prevId = 0;
        for (uint64_t s = start; s <= head; ++s)
        {
            const auto* ev = wOn.BallEventAt(s);
            assert(ev != nullptr);
            assert(ev->EventId == s);
            assert(ev->EventId > prevId);
            prevId = ev->EventId;
        }
    }
    std::printf("[pass] TestDeterminismAndTraceFlag (20 matches)\n");
}

// 2) Stoppage SoftLimit, HardLimit, MaxFinish (preserving in-flight shot goal), and Half 3/4 extra time.
static void TestStoppageLimitsAndExtraTime()
{
    // 2a) HardLimit=0 (default): v1/v3-style live possession keeps running past 2000+ extra ticks.
    {
        auto w = MakeWorld(2027, 6);
        AdvanceToLivePlay(w);
        const int end = (w.PeriodEnd() - w.PeriodStart()) * w.TicksPerMinute();
        w.Periods[0].Ticks = end + 2600;
        w.Periods[0].Announced = 1;
        w.Periods[0].Target = w.TicksPerMinute();
        w.ActivePass.bActive = false;
        w.Ball.OwnerIdx = 9;
        w.Ball.Pos = {10.f, 0.f, BallRadius};
        w.CheckPeriodWhistle();
        assert(w.Phase == EMatchPhase::LivePlay);
        assert(w.Clock().Whistle == EPeriodWhistle::None);
    }

    // 2b) SoftLimit triggers on non-threatening live play and dead ball, defers on threatening attack.
    {
        auto w = MakeWorld(2027, 6);
        AdvanceToLivePlay(w);
        const int end = (w.PeriodEnd() - w.PeriodStart()) * w.TicksPerMinute();
        w.Config.ExtraPlaySoftLimitTicks = 1200;
        w.Periods[0].Announced = 1;
        w.Periods[0].Target = w.TicksPerMinute();
        w.Periods[0].Ticks = end + 1200;
        w.ActivePass.bActive = false;
        w.PendingShot.bActive = false;
        w.AI.ReboundTime = 0.f;
        w.AI.Team[0].Phase = ETeamPhase::Counter;
        w.Ball.OwnerIdx = 9;
        w.Ball.Pos = {30.f, 0.f, BallRadius};
        w.Players[9].Pos = {30.f, 0.f, 0.f};
        w.CheckPeriodWhistle();
        assert(w.Phase == EMatchPhase::LivePlay); // Threatening attack protected past SoftLimit

        w.AI.Team[0].Phase = ETeamPhase::BuildUp;
        w.Ball.Pos = {-10.f, 0.f, BallRadius};
        w.Players[9].Pos = {-10.f, 0.f, 0.f};
        w.Players[9].Vel = {0.f, 0.f, 0.f};
        w.CheckPeriodWhistle();
        assert(w.Phase == EMatchPhase::HalfTime);
        assert(w.Clock().Whistle == EPeriodWhistle::SoftLimit);
        assert(std::strcmp(w.WhistleReasonName(w.Clock().Whistle), "soft_limit") == 0);
        assert(!w.Timeline.empty() &&
               w.Timeline.back().Commentary.find("whistle_reason=soft_limit") != std::string::npos);

        // Dead ball past SoftLimit also blows SoftLimit (non-penalty).
        auto wd = MakeWorld(2027, 6);
        AdvanceToLivePlay(wd);
        wd.Config.ExtraPlaySoftLimitTicks = 1200;
        wd.Periods[0].Announced = 1;
        wd.Periods[0].Target = wd.TicksPerMinute();
        wd.Periods[0].Ticks = end + 1200;
        wd.AwardSetPiece(ESetPieceType::CornerKick, 0, {51.9f, 33.4f, BallRadius}, false);
        wd.CheckPeriodWhistle();
        assert(wd.Phase == EMatchPhase::HalfTime);
        assert(wd.Clock().Whistle == EPeriodWhistle::SoftLimit);
    }

    // 2c) HardLimit with no shot blows immediately at boundary; with in-flight shot lets goal score within MaxFinish.
    {
        auto w = MakeWorld(2027, 6);
        AdvanceToLivePlay(w);
        const int end = (w.PeriodEnd() - w.PeriodStart()) * w.TicksPerMinute();
        w.Config.ExtraPlayHardLimitTicks = 2000;
        w.Periods[0].Announced = 1;
        w.Periods[0].Target = w.TicksPerMinute();
        w.Periods[0].Ticks = end + 2000;
        w.PendingShot.bActive = false;
        w.GoalNet.Reset();
        w.WaitingPenalty = false;
        w.bIsPenaltyKick = false;
        w.Ball.OwnerIdx = 9;
        w.Ball.Pos = {28.f, 0.f, BallRadius};
        w.CheckPeriodWhistle();
        assert(w.Phase == EMatchPhase::HalfTime);
        assert(w.Clock().Whistle == EPeriodWhistle::HardLimit);
        assert(std::strcmp(w.WhistleReasonName(w.Clock().Whistle), "hard_limit") == 0);
        assert((w.AnomalyMask() & static_cast<uint32_t>(EAnomalyFlags::ExtraPlayRunaway)) != 0u);
        assert(!w.Timeline.empty() &&
               w.Timeline.back().Commentary.find("whistle_reason=hard_limit") != std::string::npos);

        // In-flight shot scoring within 180 ticks MUST still count before HardLimit ends the half.
        auto ws = MakeWorld(2027, 6);
        AdvanceToLivePlay(ws);
        ws.Config.ExtraPlayHardLimitTicks = 2000;
        ws.Config.ExtraPlayMaxFinishTicks = 180;
        ws.Periods[0].Announced = 1;
        ws.Periods[0].Target = ws.TicksPerMinute();
        ws.Periods[0].Ticks = end + 2000;
        ws.Ball.OwnerIdx = -1;
        ws.Ball.LastTouchPlayerIdx = 9;
        ws.Ball.LastTouchTeam = 0;
        ws.Ball.Pos = {48.f, 0.f, 0.8f};
        ws.Ball.Vel = {22.f, 0.f, 0.5f};
        ws.Ball.Spin = {0.f, 0.f, 0.f};
        ws.Players[11].Pos = {-50.f, 20.f, 0.f}; // Away GK out of the way
        ws.Players[11].Vel = {0.f, 0.f, 0.f};
        for (int idx = 0; idx < 22; ++idx)
            if (idx != 9 && idx != 11) ws.Players[idx].Pos = {0.f, -20.f + idx * 1.5f, 0.f};
        ws.Players[9].Pos = {46.f, 0.f, 0.f};
        ws.OnShotReleased(ws.Players[9], ws.Ball.Vel, false);
        const int prevGoals = ws.HomeGoals;
        int ticksRun = 0;
        while (ws.Phase == EMatchPhase::LivePlay && ticksRun < 30)
        {
            ws.Step(SimFixedDt, {});
            ++ticksRun;
        }
        assert(ws.HomeGoals == prevGoals + 1);
        assert(ws.Phase == EMatchPhase::HalfTime);
        assert(ws.Clock().Whistle == EPeriodWhistle::HardLimit);
        assert(ws.Clock().HardLimitFinishTicks >= 1 && ws.Clock().HardLimitFinishTicks <= 180);

        // Bounded MaxFinish: persistent pending shot MUST still terminate after MaxFinish ticks.
        auto wb = MakeWorld(2027, 6);
        AdvanceToLivePlay(wb);
        wb.Config.ExtraPlayHardLimitTicks = 2000;
        wb.Config.ExtraPlayMaxFinishTicks = 10;
        wb.Periods[0].Announced = 1;
        wb.Periods[0].Target = wb.TicksPerMinute();
        wb.Periods[0].Ticks = end + 2000;
        wb.PendingShot.bActive = true;
        wb.PendingShot.TimerSec = 5.0f;
        for (int k = 0; k < 10; ++k)
        {
            wb.CheckPeriodWhistle();
            assert(wb.Phase == EMatchPhase::LivePlay);
            assert(wb.Clock().bHardLimitPending);
        }
        wb.CheckPeriodWhistle();
        assert(wb.Phase == EMatchPhase::HalfTime);
        assert(wb.Clock().Whistle == EPeriodWhistle::HardLimit);
        assert(!wb.Clock().bHardLimitPending);
    }

    // 2d) Extra-time periods (Half == 3 and Half == 4) use identical HardLimit logic.
    for (int half : {3, 4})
    {
        auto w = MakeWorld(2027, 6, true);
        w.Half = half;
        w.HomeAttackDir = (half % 2) ? 1 : -1;
        w.Phase = EMatchPhase::LivePlay;
        w.ClockRunning = true;
        w.Config.ExtraPlayHardLimitTicks = 2000;
        const int end = (w.PeriodEnd() - w.PeriodStart()) * w.TicksPerMinute();
        w.Periods[half - 1].Announced = 1;
        w.Periods[half - 1].Target = w.TicksPerMinute();
        w.Periods[half - 1].Ticks = end + 2000;
        w.Periods[half - 1].Routine = 100;
        w.Periods[half - 1].Lost = 100; // Single-count invariant untouched
        w.CheckPeriodWhistle();
        assert(w.Phase == (half == 3 ? EMatchPhase::HalfTime : EMatchPhase::FullTime));
        assert(w.Periods[half - 1].Whistle == EPeriodWhistle::HardLimit);
        assert(w.Periods[half - 1].Lost ==
               w.Periods[half - 1].Routine + w.Periods[half - 1].Substitutions +
               w.Periods[half - 1].Goals + w.Periods[half - 1].Discipline);
    }

    // 2e) An AI change can produce an earlier natural whistle on seed 83.
    // Keep that fixture and require a real overrun in the paired live suite.
    bool exercisedHardLimit = false;
    for (unsigned fixture = 0; fixture <= 64 && (fixture <= 6 || !exercisedHardLimit); ++fixture)
    {
        const unsigned seed = fixture == 0 ? 83u : fixture;
        FSimMatchConfig c0, c1;
        c0.RandomSeed = seed;
        c0.RealDurationMinutes = 6;
        c0.bHumanControlsHome = false;
        c1 = c0;
        c1.ExtraPlayHardLimitTicks = 2000;
        FSimMatchWorld w0, w1;
        w0.Initialize(c0, {}, {}, {}, {});
        w1.Initialize(c1, {}, {}, {}, {});
        w0.bAutoResumeHalfTime = true;
        w1.bAutoResumeHalfTime = true;
        for (int s = 0; s < 60000 && w0.Phase != EMatchPhase::FullTime; ++s) w0.Step(SimFixedDt, {});
        for (int s = 0; s < 60000 && w1.Phase != EMatchPhase::FullTime; ++s) w1.Step(SimFixedDt, {});
        assert(w0.Phase == EMatchPhase::FullTime && w1.Phase == EMatchPhase::FullTime);
        const int end1 = 45 * w1.TicksPerMinute();
        std::printf("live extra ticks seed=%u uncapped=%d capped=%d\n", seed,
                    w0.Periods[0].Ticks - end1, w1.Periods[0].Ticks - end1);
        if (w0.Periods[0].Ticks < end1 + 2000)
        {
            assert(w1.Periods[0].Ticks == w0.Periods[0].Ticks);
            assert(w1.Periods[0].Whistle == w0.Periods[0].Whistle);
            continue;
        }
        exercisedHardLimit |= w0.Periods[0].Ticks > end1 + 2000;
        assert(w1.Periods[0].Ticks <= end1 + 2000 + 185);
        assert(w1.Periods[0].Whistle == EPeriodWhistle::HardLimit);
    }
    assert(exercisedHardLimit);
    std::printf("[pass] TestStoppageLimitsAndExtraTime\n");
}

// 3) Shot -> post -> keeper spill -> goal-line cross causal chain (diagnostic only; LastTouch untouched).
static void TestShotPostKeeperGoalChain()
{
    auto w = MakeWorld(2027, 2);
    AdvanceToLivePlay(w);
    w.Ball.OwnerIdx = -1;
    w.Ball.LastTouchPlayerIdx = 9;
    w.Ball.LastTouchTeam = 0;
    w.Ball.Pos = {42.f, 0.f, 0.5f};
    w.Ball.Vel = {26.f, 0.f, 0.3f};
    w.OnShotReleased(w.Players[9], w.Ball.Vel, false);
    const uint32_t shotId = w.ActiveShotId();
    assert(shotId >= 1);
    const uint64_t launchEvId = w.ShotChainAt(shotId)->LaunchEventId;
    assert(launchEvId >= 1);

    // Move ball onto the right goalpost and step 120Hz physics to trigger PostOrBar.
    w.Ball.Pos = {PitchHalfX - 0.14f, Goal::PostY - 0.02f, 1.0f};
    w.Ball.Vel = {18.f, 0.f, 0.f};
    w.Ball.Spin = {0.f, 0.f, 0.f};
    w.StepBall120Hz(SimFixedDt);
    const auto* afterPost = w.ShotChainAt(shotId);
    assert(afterPost != nullptr);
    assert(afterPost->ImpactCount >= 1);
    assert(afterPost->Impacts[0].Kind == EBallEventKind::PostOrBar);
    assert(afterPost->Impacts[0].PreVel.X > 10.f);
    assert(afterPost->Impacts[0].PostVel.X < 0.f);

    // Simulate keeper deflection/spill event directly on active shot chain.
    const Vec3 gkPre{20.f, 0.5f, 0.5f};
    const Vec3 gkPost{16.8f, 1.2f, 0.4f};
    const uint64_t gkEvId = w.RecordBallEvent(EBallEventKind::KeeperBlunder, 11, gkPre, gkPost,
        {PitchHalfX - 1.2f, 0.5f, 0.5f}, 0, shotId, EKeeperContactClass::Deflection);
    w.AppendShotImpact(shotId, gkEvId, 11, EBallEventKind::KeeperBlunder,
        EKeeperContactClass::Deflection, gkPre, gkPost);

    // Defending GK last touch crosses goal line -> KeeperTouchGoal flagged, LastTouch unchanged.
    w.Ball.LastTouchPlayerIdx = 11;
    w.Ball.LastTouchTeam = 1;
    w.Ball.Pos = {PitchHalfX + BallRadius + 0.2f, 0.2f, 0.8f};
    w.Ball.Vel = gkPost;
    w.HandleBallBoundariesAndGoals();

    const auto* closed = w.ShotChainAt(shotId);
    assert(closed != nullptr);
    assert(closed->bClosed);
    assert(closed->ShotId == shotId);
    assert(closed->OriginalShooter == 9);
    assert(closed->GoalPlaneCrossTick >= 0);
    assert(closed->ImpactCount == 3);
    assert(closed->Impacts[0].Kind == EBallEventKind::PostOrBar);
    assert(closed->Impacts[1].Kind == EBallEventKind::KeeperBlunder);
    assert(closed->Impacts[1].Actor == 11);
    assert(closed->Impacts[2].Kind == EBallEventKind::GoalLineCross);
    assert(closed->Impacts[0].EventId < closed->Impacts[1].EventId);
    assert(closed->Impacts[1].EventId < closed->Impacts[2].EventId);
    assert(w.Ball.LastTouchPlayerIdx == 11 && w.Ball.LastTouchTeam == 1);
    assert((w.AnomalyMask() & static_cast<uint32_t>(EAnomalyFlags::KeeperTouchGoal)) != 0u);
    assert(w.HomeGoals == 1);
    std::printf("[pass] TestShotPostKeeperGoalChain\n");
}

// 4) Anomaly detectors: BallStaticUnclaimed (48 ticks), RapidShotBurst (3 in <=150),
//    InfiniteBackPass (8 passes <5m net), KeeperNearLoss (<=4s in 23m), EventRingOverrun.
static void TestAnomalyDetectors()
{
    // 4a) BallStaticUnclaimed
    {
        auto w = MakeWorld(2027, 2);
        AdvanceToLivePlay(w);
        w.Ball.OwnerIdx = -1;
        w.Ball.Pos = {0.f, 0.f, BallRadius};
        w.Ball.Vel = {0.f, 0.f, 0.f};
        for (int i = 0; i < 22; ++i)
        {
            w.Players[i].Pos = {-30.f + (i / 11) * 60.f, -20.f + (i % 11) * 4.f, 0.f};
            w.Players[i].Vel = {0.f, 0.f, 0.f};
            w.Players[i].TouchCooldown = 2.f;
        }
        for (int t = 0; t < 47; ++t)
        {
            w.Step(SimFixedDt, {});
            assert((w.AnomalyMask() & static_cast<uint32_t>(EAnomalyFlags::BallStaticUnclaimed)) == 0u);
        }
        w.Step(SimFixedDt, {});
        assert((w.AnomalyMask() & static_cast<uint32_t>(EAnomalyFlags::BallStaticUnclaimed)) != 0u);
    }

    // 4b) RapidShotBurst (3 shots within 150 ticks)
    {
        auto w = MakeWorld(2027, 2);
        AdvanceToLivePlay(w);
        w.OnShotReleased(w.Players[9], {20.f, 0.f, 1.f}, false);
        w.WorldStepCounter += 50;
        w.OnShotReleased(w.Players[9], {20.f, 0.f, 1.f}, false);
        assert((w.AnomalyMask() & static_cast<uint32_t>(EAnomalyFlags::RapidShotBurst)) == 0u);
        w.WorldStepCounter += 60;
        w.OnShotReleased(w.Players[9], {20.f, 0.f, 1.f}, false);
        assert((w.AnomalyMask() & static_cast<uint32_t>(EAnomalyFlags::RapidShotBurst)) != 0u);
    }

    // 4c) InfiniteBackPass (8 consecutive completed passes without >=5m net advance)
    {
        auto w = MakeWorld(2027, 2);
        AdvanceToLivePlay(w);
        w.Players[2].Pos = {-20.f, -5.f, 0.f};
        w.Players[3].Pos = {-18.f, 5.f, 0.f};
        for (int k = 0; k < 7; ++k)
        {
            const int from = (k % 2 == 0) ? 2 : 3;
            const int to = (k % 2 == 0) ? 3 : 2;
            w.OnPassReleased(w.Players[from], {1.f, 1.f, 0.f}, false);
            w.RecordTouch(to, true);
            assert((w.AnomalyMask() & static_cast<uint32_t>(EAnomalyFlags::InfiniteBackPass)) == 0u);
        }
        w.OnPassReleased(w.Players[3], {1.f, -1.f, 0.f}, false);
        w.RecordTouch(2, true);
        assert((w.AnomalyMask() & static_cast<uint32_t>(EAnomalyFlags::InfiniteBackPass)) != 0u);
    }

    // 4d) KeeperNearLoss (loss in own 23m zone within 4s of GK release)
    {
        auto w = MakeWorld(2027, 2);
        AdvanceToLivePlay(w);
        w.Ball.Pos = {-40.f, 2.f, BallRadius}; // 12.5m from own goal (-52.5)
        w.OnPassReleased(w.Players[0], {10.f, 0.f, 0.5f}, false);
        w.WorldStepCounter += 120; // 2.0s <= 4.0s
        w.RecordTouch(20, true);   // Away player intercepts inside 23m
        assert((w.AnomalyMask() & static_cast<uint32_t>(EAnomalyFlags::KeeperNearLoss)) != 0u);
    }

    // 4e) EventRingOverrun (Cap=256: event 1 stays readable through push 256, evicted on push 257)
    {
        auto w = MakeWorld(2027, 2);
        w.AcknowledgeBallEvents(0);
        for (int i = 0; i < 256; ++i)
            w.RecordBallEvent(EBallEventKind::GroundTouch, 1, {}, {}, {});
        assert((w.AnomalyMask() & static_cast<uint32_t>(EAnomalyFlags::EventRingOverrun)) == 0u);
        assert(!w.CheckBallEventOverrun(0));
        assert(w.BallEventAt(1) != nullptr);
        w.RecordBallEvent(EBallEventKind::GroundTouch, 1, {}, {}, {});
        assert((w.AnomalyMask() & static_cast<uint32_t>(EAnomalyFlags::EventRingOverrun)) != 0u);
        assert(w.CheckBallEventOverrun(0));
        assert(w.BallEventDroppedCount() == 1);
        assert(w.BallEventAt(1) == nullptr);
        assert(w.BallEventAt(2) != nullptr);
        assert(w.BallEventAt(257) != nullptr);
    }
    std::printf("[pass] TestAnomalyDetectors\n");
}

// 5) ResetPlay() preserves BallEvents, ShotChains, Anomalies, DecisionSerial, and monotonic IDs.
static void TestResetPlayPreservesRings()
{
    auto w = MakeWorld(2027, 2);
    AdvanceToLivePlay(w);
    const uint64_t evBefore = w.RecordBallEvent(EBallEventKind::KickPass, 9, {}, {10.f, 0.f, 0.f}, {0.f, 0.f, 0.11f});
    w.OnShotReleased(w.Players[9], {20.f, 0.f, 0.5f}, false);
    const uint32_t shotBefore = w.ActiveShotId();
    w.RecordAnomaly(EAnomalyFlags::RapidShotBurst, evBefore, shotBefore, 42);
    const uint64_t anomBefore = w.AnomalySerial();
    const uint64_t evSerialBefore = w.BallEventSerial();
    const unsigned decBefore = w.GetTacticalState().DecisionSerial;

    w.ResetPlay();

    assert(w.ActiveShotId() == 0);
    assert(w.ShotChainAt(shotBefore) != nullptr && w.ShotChainAt(shotBefore)->bClosed);
    assert(w.BallEventSerial() == evSerialBefore);
    assert(w.BallEventAt(evBefore) != nullptr && w.BallEventAt(evBefore)->EventId == evBefore);
    assert(w.AnomalySerial() == anomBefore);
    assert(w.AnomalyAt(anomBefore) != nullptr && w.AnomalyAt(anomBefore)->Detail == 42);
    assert(w.GetTacticalState().DecisionSerial == decBefore);

    const uint64_t evAfter = w.RecordBallEvent(EBallEventKind::KickPass, 9, {}, {8.f, 0.f, 0.f}, {0.f, 0.f, 0.11f});
    assert(evAfter == evSerialBefore + 1);
    std::printf("[pass] TestResetPlayPreservesRings\n");
}

int main()
{
    TestDeterminismAndTraceFlag();
    TestStoppageLimitsAndExtraTime();
    TestShotPostKeeperGoalChain();
    TestAnomalyDetectors();
    TestResetPlayPreservesRings();
    std::printf("tests_s0: all 5 suites passed\n");
    return 0;
}
