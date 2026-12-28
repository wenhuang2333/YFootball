// S4 Gate Test Suite: Keeper 5-class contact attribution & shot-chain goal fix,
// LastTouch invariance, keeper 4s safe exit risk + anti-loop + opt-in keeper head,
// set-piece legal extensions (direct FK, 5-bucket penalty, 4-bucket corner),
// optional dual-team / away auto-subs + home API regression, and UnsupportedContext fix.
#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#define private public
#include "SimCore/SimMatchCore.h"
#undef private
#include "SimCore/SimMatchCore.cpp"

using namespace YSim;

struct FKeeperTestPolicy final : IPolicy
{
    mutable int KeeperCalls = 0;
    uint64_t PolicyHash() const override { return 0x5400000000000001ull; }
    uint64_t ExpectedSchemaHash() const override { return ObservationSchemaV1Hash; }
    bool Choose(const FObservationV1& Obs,
                const FPolicyCandidateView* Candidates,
                std::size_t Count,
                FPolicyProposal& Out) const override
    {
        if (Count == 0) return false;
        if (Obs.Context == EDecisionContext::Keeper) ++KeeperCalls;
        Out = {Candidates[0].Id, 0.7f, 0.2f, 0.9f, 2.f};
        return true;
    }
};

static FSimMatchWorld MakeWorld(uint32_t seed, int duration = 2)
{
    FSimMatchWorld w;
    FSimMatchConfig cfg;
    cfg.RandomSeed = seed;
    cfg.RealDurationMinutes = duration;
    cfg.bHumanControlsHome = false;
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

// (a) 5 keeper contact classes + shot-chain goal attribution after ResolveSave + LastTouch invariance.
static void TestKeeperAttributionAndFixtures()
{
    const Vec3 ownGoalNormal{1.f, 0.f, 0.f}; // Away GK defending +X goal
    assert(KeeperAttr::ClassifyKeeperContact({20.f, 0.f, 0.f}, {0.f, 0.f, 0.f}, ownGoalNormal, true, false)
           == EKeeperContactClass::ClearCatch);
    assert(KeeperAttr::ClassifyKeeperContact({-2.f, 0.f, 0.f}, {5.f, 0.f, 0.f}, ownGoalNormal, false, false)
           == EKeeperContactClass::OwnGoal);
    assert(KeeperAttr::ClassifyKeeperContact({20.f, 0.f, 0.f}, {4.f, 3.f, 1.f}, ownGoalNormal, false, true)
           == EKeeperContactClass::Rebound);
    // >= 12 deg deflection or speed ratio <= 0.72 -> Deflection
    assert(KeeperAttr::ClassifyKeeperContact({20.f, 0.f, 0.f}, {12.f, 0.f, 0.f}, ownGoalNormal, false, false)
           == EKeeperContactClass::Deflection);
    assert(KeeperAttr::ClassifyKeeperContact({20.f, 0.f, 0.f}, {18.f, 6.f, 0.f}, ownGoalNormal, false, false)
           == EKeeperContactClass::Deflection);
    // < 12 deg AND speed ratio > 0.72 -> Slight
    assert(KeeperAttr::ClassifyKeeperContact({20.f, 0.f, 0.f}, {18.f, 1.0f, 0.2f}, ownGoalNormal, false, false)
           == EKeeperContactClass::Slight);

    // Compare false vs true on v3 s=3418..3428-style shot -> GK parry (clears PendingShot!) -> goal cross:
    for (bool bAttr : {false, true})
    {
        auto w = MakeWorld(2027, 2);
        w.Config.bEnableShotChainAttribution = bAttr;
        GoLive(w);
        w.Players[9].Profile.Name = "StrikerNine";
        w.Players[9].Profile.Id = 9009;
        w.Players[11].Profile.Name = "AwayGK";
        w.Players[11].Profile.Id = 9011;

        w.Ball.OwnerIdx = -1;
        w.Ball.LastTouchPlayerIdx = 9;
        w.Ball.LastTouchTeam = 0;
        w.Ball.Pos = {43.f, 0.f, 0.5f};
        w.Ball.Vel = {24.f, 0.f, 0.2f};
        w.OnShotReleased(w.Players[9], w.Ball.Vel, false);
        const uint32_t shotId = w.ActiveShotId();
        assert(shotId > 0);

        // Simulate GK fingertip spill + ResolveSave (which clears PendingShot.bActive!)
        const Vec3 pre{24.f, 0.f, 0.2f};
        const Vec3 post{19.f, 0.8f, 0.2f};
        const EKeeperContactClass kc = KeeperAttr::ClassifyKeeperContact(pre, post, {1.f, 0.f, 0.f}, false, false);
        assert(kc == EKeeperContactClass::Slight);
        const uint64_t evId = w.RecordBallEvent(EBallEventKind::KeeperBlunder, 11, pre, post,
            {51.2f, 0.4f, 0.5f}, 0, shotId, kc);
        w.AppendShotImpact(shotId, evId, 11, EBallEventKind::KeeperBlunder, kc, pre, post);
        w.Ball.LastTouchPlayerIdx = 11;
        w.Ball.LastTouchTeam = 1;
        w.ResolveSave(w.Players[11]); // Clears PendingShot!
        assert(!w.PendingShot.bActive);

        // Ball crosses goal line with defending GK as LastTouch.
        w.Ball.Pos = {PitchHalfX + BallRadius + 0.25f, 0.4f, 0.6f};
        w.Ball.Vel = post;
        w.HandleBallBoundariesAndGoals();

        // LastTouch MUST remain untouched in BOTH modes!
        assert(w.Ball.LastTouchPlayerIdx == 11 && w.Ball.LastTouchTeam == 1);
        assert(w.HomeGoals == 1);
        assert((w.AnomalyMask() & static_cast<uint32_t>(EAnomalyFlags::KeeperTouchGoal)) != 0u);
        if (!bAttr)
        {
            // Legacy falsely leaves defending GK as Timeline PlayerId and misses OriginalShooter credit.
            assert(w.Timeline.back().PlayerId == 9011);
            assert(w.Players[9].GoalsScored == 0);
        }
        else
        {
            // Shot-chain attribution preserves OriginalShooter!
            assert(w.LastGoalCreditedScorer() == 9);
            assert(!w.LastGoalWasOwnGoal());
            assert(w.LastGoalWasKeeperDeflection());
            assert(w.Timeline.back().PlayerId == 9009);
            assert(w.Players[9].GoalsScored == 1);
            const auto* ch = w.ShotChainAt(shotId);
            assert(ch && ch->bClosed && ch->CreditedScorer == 9 && ch->bKeeperDeflectionGoal && !ch->bOwnGoal);
        }
    }

    // True own-goal fixture (no attacking shot chain; defending GK kicks ball into own goal).
    {
        auto w = MakeWorld(2027, 2);
        w.Config.bEnableShotChainAttribution = true;
        GoLive(w);
        w.Players[11].Profile.Name = "OwnGoalGK";
        w.Players[11].Profile.Id = 8011;
        w.Ball.LastTouchPlayerIdx = 11;
        w.Ball.LastTouchTeam = 1;
        w.Ball.Pos = {PitchHalfX + BallRadius + 0.2f, 0.f, 0.4f};
        w.Ball.Vel = {6.f, 0.f, 0.f};
        w.HandleBallBoundariesAndGoals();
        assert(w.HomeGoals == 1);
        assert(w.LastGoalCreditedScorer() == 11);
        assert(w.LastGoalWasOwnGoal());
        assert(w.LastGoalWasKeeperDeflection());
        assert(w.Ball.LastTouchPlayerIdx == 11 && w.Ball.LastTouchTeam == 1);
    }

    // Cross-whistle fixture: keeper deflection + shot chain stays closed cleanly on ResetPlay.
    {
        auto w = MakeWorld(2027, 2);
        w.Config.bEnableShotChainAttribution = true;
        GoLive(w);
        w.OnShotReleased(w.Players[9], {20.f, 0.f, 0.f}, false);
        const uint32_t sid = w.ActiveShotId();
        w.AwardSetPiece(ESetPieceType::CornerKick, 0, {51.9f, 33.4f, BallRadius}, false);
        assert(w.ActiveShotId() == 0);
        assert(w.ShotChainAt(sid)->bClosed);
    }
    std::printf("[pass] TestKeeperAttributionAndFixtures\n");
}

// (b) Keeper 4s exit risk, anti-loop penalty (without always long-ball), and opt-in keeper head.
static void TestKeeperSafeExitAndPolicyHead()
{
    auto w = MakeWorld(2027, 2);
    GoLive(w);
    const auto& gk = w.Players[0];
    const float riskyCentral = KeeperAttr::EstimateKeeperExitLossRisk4s(
        gk, 1.f, {-40.f, 1.f, 0.f}, false, 0.35f, 1.2f, -0.3f, 10.f, 3.0f);
    const float safeWide = KeeperAttr::EstimateKeeperExitLossRisk4s(
        gk, 1.f, {-26.f, 22.f, 0.f}, false, 0.92f, 7.5f, 2.2f, 28.f, 10.f);
    const float blockedLong = KeeperAttr::EstimateKeeperExitLossRisk4s(
        gk, 1.f, {-32.f, 0.f, 0.f}, true, 0.25f, 1.0f, -0.2f, 20.f, 3.0f);
    assert(riskyCentral > safeWide);
    assert(blockedLong > safeWide); // Does NOT trivially force long-ball over a safe wide outlet!

    const float p0 = KeeperAttr::ComputeKeeperExitPenalty(riskyCentral, 0, false, true, 12.f);
    const float p3 = KeeperAttr::ComputeKeeperExitPenalty(riskyCentral, 3, false, true, 12.f);
    assert(p3 > p0 + 0.25f); // Anti-loop penalty activates at streak >= 3

    // Opt-in keeper policy head vs default UnsupportedContext (zero DecisionFallback anomaly noise!).
    {
        FKeeperTestPolicy pol;
        w.Config.PolicyMode = EPolicyMode::Enabled;
        w.Config.Policy = &pol;
        w.Config.bTraceDecisions = true;
        w.Config.bEnableKeeperPolicyHead = false;
        w.ActivePolicyMode = EPolicyMode::Enabled;

        FDecisionCollector col;
        col.Reset(true, 1.f, 0);
        FPolicyCandidateView cv;
        cv.Action = EChoice::Pass; cv.Receiver = 2; cv.Target = {-35.f, 12.f, 0.f}; cv.LegacyScore = 0.7f;
        const uint32_t id = col.Add(cv);
        const FBallChoice leg{EChoice::Pass, 2, cv.Target, 0.7f, 0.8f, 0.5f};
        w.FinalizeDecisionCollector(w.Players[0], EDecisionContext::Keeper, ESetPieceType::None,
                                    col, leg, id, w.RngState, w.RngState, 10.f, 0.1f);
        w.RecordDecision(0, leg, EDecisionContext::Keeper);
        assert(pol.KeeperCalls == 0);
        assert(w.DecisionTraceAt(w.DecisionTraceSerial())->Fallback == EFallbackReason::UnsupportedContext);
        assert((w.AnomalyMask() & static_cast<uint32_t>(EAnomalyFlags::DecisionFallback)) == 0u); // #25 fixed!

        // Now opt in keeper head -> policy IS called for Keeper context!
        w.Config.bEnableKeeperPolicyHead = true;
        w.FinalizeDecisionCollector(w.Players[0], EDecisionContext::Keeper, ESetPieceType::None,
                                    col, leg, id, w.RngState, w.RngState, 10.f, 0.1f);
        w.RecordDecision(0, leg, EDecisionContext::Keeper);
        assert(pol.KeeperCalls == 1);
        assert(w.DecisionTraceAt(w.DecisionTraceSerial())->Fallback == EFallbackReason::None);
    }
    std::printf("[pass] TestKeeperSafeExitAndPolicyHead\n");
}

// (c) Direct free kick shot candidate, structured 5-bucket penalty, structured 4-bucket corner.
static void TestSetPieceExtensions()
{
    // Direct FK <= 32m emits Shoot candidates only when bEnableDirectFreeKick=true.
    for (bool bDirect : {false, true})
    {
        auto w = MakeWorld(2027, 2);
        w.Config.bEnableDirectFreeKick = bDirect;
        w.Config.bTraceDecisions = true;
        GoLive(w);
        w.Ball.Pos = {28.f, 0.f, BallRadius}; // 24.5m from +X goal
        w.Players[9].Pos = {27.5f, 0.f, 0.f};
        w.Players[11].Pos = {51.5f, 0.f, 0.f};
        const auto ch = w.ReadPlay(w.Players[9], FSimMatchWorld::GetDifficultyParams(2), ESetPieceType::FreeKick);
        w.RecordDecision(9, ch, EDecisionContext::Restart);
        const auto* tr = w.DecisionTraceAt(w.DecisionTraceSerial());
        assert(tr != nullptr);
        bool sawShoot = false;
        for (uint8_t k = 0; k < tr->Count; ++k)
            if (tr->Choices[k].Action == EChoice::Shoot) sawShoot = true;
        assert(sawShoot == bDirect);
    }

    // Structured 5-bucket penalty logs Restart decision with 5 Shoot candidates.
    {
        auto w = MakeWorld(2027, 2);
        w.Config.bEnableStructuredPenalty = true;
        w.Config.bTraceDecisions = true;
        w.SetupSetPiece(ESetPieceType::FreeKick, 0, {41.5f, 0.f, BallRadius}, true);
        w.Phase = EMatchPhase::SetPiece;
        w.RestartStage = ERestartStage::None;
        w.PhaseTimer = 0.f;
        const unsigned decBefore = w.GetTacticalState().DecisionSerial;
        w.FixedTick(SimFixedDt, {});
        assert(w.GetTacticalState().DecisionSerial > decBefore);
        const auto* tr = w.DecisionTraceAt(w.DecisionTraceSerial());
        assert(tr && tr->Context == EDecisionContext::Restart && tr->Count == 5);
        for (uint8_t k = 0; k < tr->Count; ++k) assert(tr->Choices[k].Action == EChoice::Shoot);
    }

    // Structured 4-bucket corner logs Restart decision with 4 candidates (3 Cross + 1 Pass).
    {
        auto w = MakeWorld(2027, 2);
        w.Config.bEnableStructuredCorner = true;
        w.Config.bTraceDecisions = true;
        w.SetupSetPiece(ESetPieceType::CornerKick, 0, {51.9f, 33.4f, BallRadius}, false);
        w.Phase = EMatchPhase::SetPiece;
        w.RestartStage = ERestartStage::None;
        w.PhaseTimer = 0.f;
        const unsigned decBefore = w.GetTacticalState().DecisionSerial;
        w.FixedTick(SimFixedDt, {});
        assert(w.GetTacticalState().DecisionSerial > decBefore);
        const auto* tr = w.DecisionTraceAt(w.DecisionTraceSerial());
        assert(tr && tr->Context == EDecisionContext::Restart && tr->Count == 4);
    }
    std::printf("[pass] TestSetPieceExtensions\n");
}

// (d) Optional away subs (queue/cancel/auto-sub/max-5 cap/timeline) + home API untouched.
static void TestAwaySubsAndHomeRegression()
{
    auto w = MakeWorld(2027, 2);
    w.Config.bEnableAwaySubs = true;
    GoLive(w);

    // Home API regression check: queue -> cancel -> queue -> apply.
    FSimPlayerProfile hSub;
    hSub.Id = 7001; hSub.Name = "HomeSub"; hSub.Pos = "CMF"; hSub.OVR = 80;
    std::string err;
    assert(w.QueueHomeSubstitution(6, hSub, 95.f, 0, err));
    assert(w.IsSlotQueuedForSub(6));
    assert(w.CancelHomeSubstitution(6));
    assert(!w.IsSlotQueuedForSub(6));
    assert(w.QueueHomeSubstitution(6, hSub, 95.f, 0, err));
    assert(w.ApplyPendingHomeSubs() == 1);
    assert(w.HomeSubsUsed == 1 && w.Players[6].Profile.Id == 7001);

    // Away bench & manual queue/cancel + max-5 cap.
    std::vector<FSimPlayerProfile> bench;
    for (int i = 0; i < 6; ++i)
    {
        FSimPlayerProfile b;
        b.Id = 8100 + i;
        b.Name = "AwaySub" + std::to_string(i);
        b.Pos = (i == 0) ? "CMF" : "CB";
        b.OVR = 78 + i;
        bench.push_back(b);
    }
    w.SetAwayBench(bench, {96.f, 95.f, 94.f, 93.f, 92.f, 91.f});
    assert(w.QueueTeamSubstitution(1, 6, bench[0], 96.f, 0, err));
    assert(w.CancelTeamSubstitution(1, 6));
    // Tire 6 away outfielders -> QueueAutoAwaySubs MUST cap at MaxSubstitutions (5).
    for (int s = 1; s <= 6; ++s) w.Players[11 + s].Stamina = 30.f;
    assert(w.QueueAutoAwaySubs(45.f) == 5);
    assert(w.ApplyPendingTeamSubs(1) == 5);
    assert(w.TeamSubsUsed[1] == 5);
    assert(w.QueueAutoAwaySubs(45.f) == 0); // Capped at 5
    int awaySubEvents = 0;
    for (const auto& ev : w.Timeline)
        if (ev.Type == "SUB" && ev.Team == 1) ++awaySubEvents;
    assert(awaySubEvents == 5);
    // Home counter completely isolated from away subs!
    assert(w.HomeSubsUsed == 1);
    std::printf("[pass] TestAwaySubsAndHomeRegression\n");
}

int main()
{
    TestKeeperAttributionAndFixtures();
    TestKeeperSafeExitAndPolicyHead();
    TestSetPieceExtensions();
    TestAwaySubsAndHomeRegression();
    std::printf("tests_s4: all 4 suites passed\n");
    return 0;
}
