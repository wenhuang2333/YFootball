// S1 Gate Test Suite: PolicyInterface, ObservationV1 (707 features, schema hash lock,
// zero leakage, Y-mirror involution), single-pass candidate capture across all 5 entry
// points, deterministic 64-cap truncation, Off/Shadow determinism, Enabled overrides,
// fallback reasons, AutoCircuitBreak (8 consecutive hard errors), and human protection.
#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>

#define private public
#include "SimCore/SimMatchCore.h"
#undef private
#include "SimCore/SimMatchCore.cpp"

using namespace YSim;

static uint64_t Mix64(uint64_t h, uint64_t v)
{
    h ^= v;
    h *= 1099511628211ull;
    return h;
}

static uint64_t MixF(uint64_t h, float f)
{
    uint32_t u = 0;
    std::memcpy(&u, &f, sizeof(u));
    return Mix64(h, u);
}

static uint64_t HashWorldState(const FSimMatchWorld& w)
{
    uint64_t h = 14695981039346656037ull;
    h = Mix64(h, w.RngState);
    h = Mix64(h, static_cast<uint64_t>(w.Half));
    h = Mix64(h, static_cast<uint64_t>(w.Phase));
    h = Mix64(h, static_cast<uint64_t>(w.Clock().Ticks));
    h = Mix64(h, static_cast<uint64_t>(w.HomeGoals));
    h = Mix64(h, static_cast<uint64_t>(w.AwayGoals));
    h = Mix64(h, static_cast<uint64_t>(w.Ball.OwnerIdx + 2));
    h = Mix64(h, static_cast<uint64_t>(w.Ball.LastTouchPlayerIdx + 2));
    h = Mix64(h, static_cast<uint64_t>(w.Ball.LastTouchTeam + 2));
    h = MixF(h, w.Ball.Pos.X);
    h = MixF(h, w.Ball.Pos.Y);
    h = MixF(h, w.Ball.Pos.Z);
    h = MixF(h, w.Ball.Vel.X);
    h = MixF(h, w.Ball.Vel.Y);
    h = MixF(h, w.Ball.Vel.Z);
    h = Mix64(h, w.GetTacticalState().DecisionSerial);
    return h;
}

struct FDummyPolicy final : IPolicy
{
    enum class EBehavior
    {
        PickFirst,
        PickLast,
        PickNaN,
        PickInf,
        PickUnknownId,
        PickIllegalId,
        ReturnFalse,
        SlowBudget,
        BadSchema
    };

    EBehavior Behavior = EBehavior::PickFirst;
    mutable int Calls = 0;

    uint64_t PolicyHash() const override { return 0xDEADBEEF00000001ull + static_cast<uint64_t>(Behavior); }
    uint64_t ExpectedSchemaHash() const override
    {
        return Behavior == EBehavior::BadSchema ? 0x1111222233334444ull : ObservationSchemaV1Hash;
    }
    bool Choose(const FObservationV1& /*Obs*/,
                const FPolicyCandidateView* Candidates,
                std::size_t Count,
                FPolicyProposal& Out) const override
    {
        ++Calls;
        if (Count == 0) return false;
        switch (Behavior)
        {
        case EBehavior::ReturnFalse:
            return false;
        case EBehavior::PickNaN:
            Out = {Candidates[0].Id, std::numeric_limits<float>::quiet_NaN(), 0.f, 1.f, 1.f};
            return true;
        case EBehavior::PickInf:
            Out = {Candidates[0].Id, 0.5f, std::numeric_limits<float>::infinity(), 1.f, 1.f};
            return true;
        case EBehavior::PickUnknownId:
            Out = {99999u, 0.5f, 0.1f, 1.f, 1.f};
            return true;
        case EBehavior::PickIllegalId:
            Out = {Candidates[0].Id, 0.5f, 0.1f, 1.f, 1.f};
            return true;
        case EBehavior::SlowBudget:
            Out = {Candidates[0].Id, 0.5f, 0.1f, 1.f, 500.f};
            return true;
        case EBehavior::PickLast:
            Out = {Candidates[Count - 1].Id, 0.7f, 0.2f, 0.9f, 2.f};
            return true;
        case EBehavior::PickFirst:
        case EBehavior::BadSchema:
        default:
            Out = {Candidates[0].Id, 0.6f, 0.15f, 0.8f, 2.f};
            return true;
        }
    }
};

static FSimMatchWorld MakeWorld(uint32_t seed, int duration = 2, int tier = 2)
{
    FSimMatchWorld w;
    FSimMatchConfig cfg;
    cfg.RandomSeed = seed;
    cfg.RealDurationMinutes = duration;
    cfg.DifficultyTier = tier;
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

// 1) Off vs Shadow (with dummy policy + bTraceDecisions) across 10 mixed matches.
static void TestOffShadowBaselineDeterminism()
{
    struct FCase { uint32_t seed; int dur; int tier; float wet; float snow; };
    const FCase cases[10] = {
        {2027, 2, 2, 0.0f, 0.0f}, {17, 2, 1, 0.8f, 0.0f}, {109, 2, 5, 0.0f, 0.7f},
        {302, 2, 2, 0.3f, 0.2f},  {61, 2, 0, 0.0f, 0.0f}, {871, 2, 4, 0.6f, 0.0f},
        {400, 2, 3, 0.0f, 0.5f},  {701, 2, 6, 0.0f, 0.0f}, {928, 2, 2, 0.5f, 0.3f},
        {5370, 2, 2, 0.0f, 0.0f}
    };
    FDummyPolicy dummy;
    dummy.Behavior = FDummyPolicy::EBehavior::PickLast;

    for (const auto& tc : cases)
    {
        FSimMatchConfig cOff;
        cOff.RandomSeed = tc.seed;
        cOff.RealDurationMinutes = tc.dur;
        cOff.DifficultyTier = tc.tier;
        cOff.bHumanControlsHome = false;
        cOff.PolicyMode = EPolicyMode::Off;
        cOff.bTraceDecisions = false;

        FSimMatchConfig cSh = cOff;
        cSh.PolicyMode = EPolicyMode::Shadow;
        cSh.Policy = &dummy;
        cSh.bTraceDecisions = true;

        FSimMatchWorld wOff, wSh;
        wOff.Initialize(cOff, {}, {}, {}, {});
        wSh.Initialize(cSh, {}, {}, {}, {});
        wOff.SetSurface(tc.wet, tc.snow);
        wSh.SetSurface(tc.wet, tc.snow);
        wOff.bAutoResumeHalfTime = true;
        wSh.bAutoResumeHalfTime = true;

        uint64_t hOff = 0, hSh = 0;
        int steps = 0;
        uint64_t seenTrace = 0;
        while ((wOff.Phase != EMatchPhase::FullTime || wSh.Phase != EMatchPhase::FullTime) && steps < 40000)
        {
            wOff.Step(SimFixedDt, {});
            wSh.Step(SimFixedDt, {});
            ++steps;
            hOff = Mix64(hOff, HashWorldState(wOff));
            hSh = Mix64(hSh, HashWorldState(wSh));
            while (seenTrace < wSh.DecisionTraceSerial())
            {
                const auto* tr = wSh.DecisionTraceAt(++seenTrace);
                assert(tr != nullptr);
                assert(tr->Count > 0);
                assert(tr->SelectedCandidateId == tr->LegacyCandidateId);
                assert(tr->Fallback == EFallbackReason::ShadowMode);
                assert(tr->PolicyHash == dummy.PolicyHash());
                assert(tr->ObsHash != 0);
                assert(tr->ProposedCandidateId != UINT32_MAX);
                bool foundLegacy = false;
                for (uint8_t k = 0; k < tr->Count; ++k)
                    if (tr->Choices[k].Id == tr->LegacyCandidateId) foundLegacy = true;
                assert(foundLegacy);
            }
        }
        assert(wOff.Phase == EMatchPhase::FullTime && wSh.Phase == EMatchPhase::FullTime);
        assert(hOff == hSh);
        assert(wOff.RngState == wSh.RngState);
        assert(wOff.HomeGoals == wSh.HomeGoals && wOff.AwayGoals == wSh.AwayGoals);
        assert(wOff.GetTacticalState().DecisionSerial == wSh.GetTacticalState().DecisionSerial);
        assert(wSh.DecisionTraceSerial() == wSh.GetTacticalState().DecisionSerial);
        assert(wSh.DecisionTraceSerial() > 0);
    }
    assert(dummy.Calls > 0);
    std::printf("[pass] TestOffShadowBaselineDeterminism (10 matches, %d shadow calls)\n", dummy.Calls);
}

// 2) All 13 EChoice values + Chip, all 5 entry points, PreScannedPlayer, and ExecuteSkillMove flag.
static void TestAllChoiceTypesAndEntryPoints()
{
    for (int a = 0; a <= 12; ++a)
    {
        FPolicyCandidateView cv;
        cv.Action = static_cast<EChoice>(a);
        cv.Receiver = (a >= 4 && a <= 10) ? 9 : -1;
        cv.ReceiverRel = cv.Receiver;
        cv.Target = {10.f, -2.f, 0.5f};
        cv.CanonicalTarget = cv.Target;
        cv.bChip = (cv.Action == EChoice::Shoot);
        cv.Power = 0.6f;
        cv.Safety = 0.8f;
        cv.LegacyScore = 0.9f;
        std::array<float, CandidateFeatureDimV1> cf{};
        ExtractCandidateFeaturesV1(cv, cf, EDecisionContext::OpenPlay);
        for (float v : cf) assert(std::isfinite(v));
        assert(cf[0] == static_cast<float>(a));
        assert(cf[17] == (cv.bChip ? 1.f : 0.f));
    }

    // Exercise live matches with bTraceDecisions=true to hit OpenPlay, Restart, Header, Keeper.
    bool sawCtx[4] = {false, false, false, false};
    bool sawThrowActual = false;
    uint64_t totalTraces = 0;
    // A short match can finish without a single keeper distribution.
    // Keep all five short fixtures and repeat them at normal match length.
    // Check the real traces in both groups, including the legacy candidate.
    int keeperTraces[2] = {};
    for (int duration : {2, 10})
    for (uint32_t seed : {2027u, 17u, 109u, 302u, 400u})
    {
        FSimMatchConfig cfg;
        cfg.RandomSeed = seed;
        cfg.RealDurationMinutes = duration;
        cfg.bHumanControlsHome = false;
        cfg.bTraceDecisions = true;
        FSimMatchWorld w;
        w.Initialize(cfg, {}, {}, {}, {});
        w.bAutoResumeHalfTime = true;
        uint64_t cur = 0;
        for (int s = 0; s < (duration==2 ? 35000 : 120000) && w.Phase != EMatchPhase::FullTime; ++s)
        {
            w.Step(SimFixedDt, {});
            while (cur < w.DecisionTraceSerial())
            {
                const auto* tr = w.DecisionTraceAt(++cur);
                assert(tr != nullptr);
                assert(tr->Count > 0);
                assert(static_cast<int>(tr->Context) >= 0 && static_cast<int>(tr->Context) < 4);
                sawCtx[static_cast<int>(tr->Context)] = true;
                if (tr->Context == EDecisionContext::Keeper) ++keeperTraces[duration==10];
                if (tr->Restart == ESetPieceType::ThrowIn && tr->ActualReceiver >= 0)
                    sawThrowActual = true;
                bool legacyInList = false;
                for (uint8_t k = 0; k < tr->Count; ++k)
                    if (tr->Choices[k].Id == tr->LegacyCandidateId) legacyInList = true;
                assert(legacyInList);
                ++totalTraces;
            }
        }
        assert(w.Phase == EMatchPhase::FullTime);
    }
    std::printf("Keeper decision traces: 2-minute fixtures %d, 10-minute fixtures %d\n",
                keeperTraces[0], keeperTraces[1]);
    assert(sawCtx[static_cast<int>(EDecisionContext::OpenPlay)]);
    assert(sawCtx[static_cast<int>(EDecisionContext::Restart)]);
    assert(sawCtx[static_cast<int>(EDecisionContext::Header)]);
    assert(sawCtx[static_cast<int>(EDecisionContext::Keeper)]);
    assert(sawThrowActual);

    // ExecuteSkillMove actual-launch check (grounded vs high ball silent fail).
    {
        auto w = MakeWorld(2027, 2);
        GoLive(w);
        auto& p = w.Players[9];
        w.Ball.OwnerIdx = 9;
        p.Pos = {0.f, 0.f, 0.f};
        p.Vel = {2.f, 0.f, 0.f};
        p.SkillTimer = p.SkillMiss = p.StunTimer = p.SettleTime = 0.f;
        p.WindTicks = 0;
        w.Ball.Pos = {0.5f, 0.f, BallRadius};
        w.ExecuteSkillMove(p, 1, {1.f, 0.f, 0.f});
        assert(p.SkillTimer > 0.f);
        p.SkillTimer = 0.f;
        w.Ball.Pos = {0.5f, 0.f, 0.45f}; // Above 0.32m -> silent return in ExecuteSkillMove
        w.ExecuteSkillMove(p, 1, {1.f, 0.f, 0.f});
        assert(p.SkillTimer == 0.f);
    }

    // PreScannedPlayer preservation check.
    {
        auto w = MakeWorld(2027, 2);
        w.BeginReception(w.Players[2], true);
        assert(w.GetTacticalState().PreScannedPlayer == 2);
        w.BeginReception(w.Players[3], false);
        assert(w.GetTacticalState().PreScannedPlayer == -1);
    }
    std::printf("[pass] TestAllChoiceTypesAndEntryPoints (%llu traces, all 4 contexts + throw actual)\n",
                static_cast<unsigned long long>(totalTraces));
}

// 3) >64 candidates deterministic truncation preserves LegacySelected, Clear/Protect, and TakeOn.
static void TestTruncationOver64()
{
    FDecisionCollector col;
    col.Reset(true, 1.f, 0);

    // Emergency Clear & Protect added early
    FPolicyCandidateView clearCand;
    clearCand.Action = EChoice::Clear;
    clearCand.Target = {-10.f, 15.f, 0.f};
    clearCand.LegacyScore = -5.f;
    clearCand.bIsEmergencyFallback = true;
    const uint32_t clearId = col.Add(clearCand);

    FPolicyCandidateView takeOnCand;
    takeOnCand.Action = EChoice::TakeOn;
    takeOnCand.Target = {5.f, 1.f, 0.f};
    takeOnCand.LegacyScore = -4.f;
    takeOnCand.Skill = 1;
    takeOnCand.bPostProcessed = true;
    const uint32_t takeOnId = col.Add(takeOnCand);

    // Add 70 ordinary Carry candidates with higher scores
    for (int i = 0; i < 70; ++i)
    {
        FPolicyCandidateView c;
        c.Action = EChoice::Carry;
        c.Target = {static_cast<float>(i), 0.f, 0.f};
        c.LegacyScore = 1.0f + (i < 5 ? 10.f : static_cast<float>(i) * 0.01f);
        col.Add(c);
    }
    assert(col.bTruncated);
    assert(col.Count == MaxPolicyCandidates);
    assert(col.FindById(clearId) != nullptr);  // Emergency fallback preserved!
    assert(col.FindById(takeOnId) != nullptr); // Post-processed TakeOn preserved!

    // Also ensure MarkLegacySelected force-preserves an evicted legacy winner.
    FBallChoice evicted{EChoice::Pass, 5, {99.f, 99.f, 0.f}, -50.f, 0.5f, 0.5f};
    const uint32_t legId = col.MarkLegacySelected(evicted, UINT32_MAX);
    assert(col.FindById(legId) != nullptr && col.FindById(legId)->bIsLegacySelected);
    assert(col.FindById(clearId) != nullptr); // Still preserved!

    // Enabled mode MUST reject truncated list and fall back to LegacySelected.
    FDummyPolicy dummy;
    dummy.Behavior = FDummyPolicy::EBehavior::PickFirst;
    auto w = MakeWorld(2027, 2);
    GoLive(w);
    w.Config.PolicyMode = EPolicyMode::Enabled;
    w.Config.Policy = &dummy;
    w.ActivePolicyMode = EPolicyMode::Enabled;
    const FBallChoice out = w.FinalizeDecisionCollector(
        w.Players[9], EDecisionContext::OpenPlay, ESetPieceType::None,
        col, evicted, legId, w.RngState, w.RngState, 5.f, 0.2f);
    w.RecordDecision(9, out, EDecisionContext::OpenPlay);
    assert(out.Action == evicted.Action && out.Receiver == evicted.Receiver);
    const auto* tr = w.DecisionTraceAt(w.DecisionTraceSerial());
    assert(tr != nullptr && tr->Truncated && tr->Fallback == EFallbackReason::CandidatesTruncated);
    std::printf("[pass] TestTruncationOver64\n");
}

// 4) Fallback reasons, Enabled override + streak reset, UnsupportedContext, and 8-error AutoCircuitBreak.
static void TestFallbackAndCircuitBreaker()
{
    auto runOne = [](FDummyPolicy::EBehavior beh, EDecisionContext ctx, bool markIllegal = false) {
        FDummyPolicy p;
        p.Behavior = beh;
        auto w = MakeWorld(2027, 2);
        GoLive(w);
        w.Config.PolicyMode = EPolicyMode::Enabled;
        w.Config.Policy = &p;
        w.Config.PolicyBudgetUs = 200.f;
        w.ActivePolicyMode = EPolicyMode::Enabled;
        FDecisionCollector col;
        col.Reset(true, 1.f, 0);
        FPolicyCandidateView c0, c1;
        c0.Action = EChoice::Carry; c0.Target = {5.f, 0.f, 0.f}; c0.LegacyScore = 0.5f; c0.bLegal = !markIllegal;
        c1.Action = EChoice::Clear; c1.Target = {30.f, 0.f, 0.f}; c1.LegacyScore = 0.9f; c1.bIsEmergencyFallback = true;
        col.Add(c0);
        const uint32_t id1 = col.Add(c1);
        const FBallChoice legacy{EChoice::Clear, -1, c1.Target, 0.9f, 0.f, 0.f};
        const FBallChoice chosen = w.FinalizeDecisionCollector(
            w.Players[9], ctx, ESetPieceType::None, col, legacy, id1, w.RngState, w.RngState, 4.f, 0.3f);
        w.RecordDecision(9, chosen, ctx);
        return std::pair<FBallChoice, EFallbackReason>{chosen, w.DecisionTraceAt(w.DecisionTraceSerial())->Fallback};
    };

    assert(runOne(FDummyPolicy::EBehavior::PickNaN, EDecisionContext::OpenPlay).second == EFallbackReason::NonFiniteValue);
    assert(runOne(FDummyPolicy::EBehavior::PickInf, EDecisionContext::OpenPlay).second == EFallbackReason::NonFiniteValue);
    assert(runOne(FDummyPolicy::EBehavior::PickUnknownId, EDecisionContext::OpenPlay).second == EFallbackReason::UnknownCandidateId);
    assert(runOne(FDummyPolicy::EBehavior::PickIllegalId, EDecisionContext::OpenPlay, true).second == EFallbackReason::CandidateIllegal);
    assert(runOne(FDummyPolicy::EBehavior::ReturnFalse, EDecisionContext::OpenPlay).second == EFallbackReason::NulloptReturned);
    assert(runOne(FDummyPolicy::EBehavior::SlowBudget, EDecisionContext::OpenPlay).second == EFallbackReason::BudgetExceeded);
    assert(runOne(FDummyPolicy::EBehavior::BadSchema, EDecisionContext::OpenPlay).second == EFallbackReason::SchemaMismatch);
    assert(runOne(FDummyPolicy::EBehavior::PickFirst, EDecisionContext::Restart).second == EFallbackReason::UnsupportedContext);
    assert(runOne(FDummyPolicy::EBehavior::PickFirst, EDecisionContext::Keeper).second == EFallbackReason::UnsupportedContext);
    assert(runOne(FDummyPolicy::EBehavior::PickFirst, EDecisionContext::Header).second == EFallbackReason::UnsupportedContext);

    // Valid OpenPlay override succeeds!
    {
        auto res = runOne(FDummyPolicy::EBehavior::PickFirst, EDecisionContext::OpenPlay);
        assert(res.second == EFallbackReason::None);
        assert(res.first.Action == EChoice::Carry);
    }

    // 8 consecutive hard errors trip AutoCircuitBreak and survive ResetPlay(); Config stays Enabled.
    {
        FDummyPolicy bad;
        bad.Behavior = FDummyPolicy::EBehavior::PickNaN;
        auto w = MakeWorld(2027, 2);
        GoLive(w);
        w.Config.PolicyMode = EPolicyMode::Enabled;
        w.Config.Policy = &bad;
        w.Config.PolicyFallbackLimit = 8;
        w.ActivePolicyMode = EPolicyMode::Enabled;
        for (int k = 0; k < 8; ++k)
        {
            FDecisionCollector col;
            col.Reset(true, 1.f, 0);
            FPolicyCandidateView c0;
            c0.Action = EChoice::Clear; c0.Target = {20.f, 0.f, 0.f}; c0.LegacyScore = 0.5f;
            const uint32_t id0 = col.Add(c0);
            const FBallChoice legacy{EChoice::Clear, -1, c0.Target, 0.5f, 0.f, 0.f};
            w.FinalizeDecisionCollector(w.Players[9], EDecisionContext::OpenPlay, ESetPieceType::None,
                                        col, legacy, id0, w.RngState, w.RngState, 5.f, 0.2f);
            w.RecordDecision(9, legacy, EDecisionContext::OpenPlay);
            if (k < 7) assert(!w.IsPolicyCircuitBroken() && w.EffectivePolicyMode() == EPolicyMode::Enabled);
        }
        assert(w.IsPolicyCircuitBroken());
        assert(w.EffectivePolicyMode() == EPolicyMode::Off);
        assert(w.Config.PolicyMode == EPolicyMode::Enabled); // Saved config untouched
        assert((w.AnomalyMask() & static_cast<uint32_t>(EAnomalyFlags::DecisionFallback)) != 0u);
        assert(w.DecisionTraceAt(w.DecisionTraceSerial())->Fallback == EFallbackReason::AutoCircuitBreak);
        w.ResetPlay();
        assert(w.IsPolicyCircuitBroken() && w.EffectivePolicyMode() == EPolicyMode::Off);
    }
    std::printf("[pass] TestFallbackAndCircuitBreaker\n");
}

// 5) Schema hash lock, 707 finite features, zero hidden-state leakage, and MirrorObservationY involution.
static void TestObservationLeakageAndMirrorAndSchema()
{
    static_assert(ObservationSchemaV1 == 1);
    static_assert(ObservationSchemaV1Hash == 0xC9B32526DDF9A1A1ull);
    static_assert(ObservationFeatureDimV1 == 707);
    static_assert(CandidateFeatureDimV1 == 20);

    auto w = MakeWorld(2027, 2);
    GoLive(w);
    const FObservationV1 baseObs = w.BuildObservationV1(w.Players[9], EDecisionContext::OpenPlay,
                                                        ESetPieceType::None, 4.2f, 0.35f, false);
    std::array<float, ObservationFeatureDimV1> feats{};
    ExtractObservationFeaturesV1(baseObs, feats);
    for (float v : feats) assert(std::isfinite(v));

    // Check opponents expose NO detailed stats or assigned tasks.
    for (std::size_t i = 0; i < 11; ++i) assert(baseObs.Players[i].bOwnDetailed);
    for (std::size_t i = 11; i < 22; ++i)
    {
        assert(!baseObs.Players[i].bOwnDetailed);
        assert(baseObs.Players[i].AssignedTask == -1);
        assert(baseObs.Players[i].ShortPass == 0.f && baseObs.Players[i].Finishing == 0.f &&
               baseObs.Players[i].GKSaving == 0.f && baseObs.Players[i].DefEngagement == 0.f);
    }
    const uint64_t hBase = ComputeObservationHashV1(baseObs);

    // Perturb forbidden hidden state -> ObsHash MUST stay bit-for-bit identical!
    w.RngState ^= 0xCAFEBABEu;
    w.PendingShot.bHitTarget = !w.PendingShot.bHitTarget;
    w.AI.Team[1].Destination = {41.f, -19.f, 0.f};
    w.AI.Team[1].Outlet = 19;
    w.AI.Team[1].Opening = {-0.7f, 0.7f, 0.f};
    w.AI.Team[1].Scanning = 18;
    w.AI.Orders[15].Job = ETask::RunBehind;
    const FObservationV1 afterObs = w.BuildObservationV1(w.Players[9], EDecisionContext::OpenPlay,
                                                         ESetPieceType::None, 4.2f, 0.35f, false);
    assert(ComputeObservationHashV1(afterObs) == hBase);

    // MirrorObservationY involution + bLeftFoot flip + spin reflection.
    FObservationV1 testObs = baseObs;
    testObs.BallPos = {10.f, 7.5f, 0.4f};
    testObs.BallVel = {5.f, -3.2f, 1.1f};
    testObs.BallSpin = {1.5f, 2.0f, -4.5f};
    testObs.Players[0].PosY = 12.f;
    testObs.Players[0].VelY = -2.5f;
    testObs.Players[0].FacingY = 0.6f;
    testObs.Players[0].bLeftFoot = true;
    const FObservationV1 m1 = MirrorObservationY(testObs);
    assert(m1.bMirroredY != testObs.bMirroredY);
    assert(m1.BallPos.Y == -7.5f && m1.BallVel.Y == 3.2f);
    assert(m1.BallSpin.X == -1.5f && m1.BallSpin.Y == 2.0f && m1.BallSpin.Z == 4.5f);
    assert(m1.Players[0].PosY == -12.f && m1.Players[0].VelY == 2.5f && m1.Players[0].FacingY == -0.6f);
    assert(!m1.Players[0].bLeftFoot);
    const FObservationV1 m2 = MirrorObservationY(m1);
    std::array<float, 707> f0{}, f2{};
    ExtractObservationFeaturesV1(testObs, f0);
    ExtractObservationFeaturesV1(m2, f2);
    for (std::size_t i = 0; i < 707; ++i) assert(f0[i] == f2[i]);

    // Also verify BuildObservationV1(..., bMirrorY=true) matches MirrorObservationY(Build(..., false)).
    const FObservationV1 mBuild = w.BuildObservationV1(w.Players[9], EDecisionContext::OpenPlay,
                                                       ESetPieceType::None, 4.2f, 0.35f, true);
    const FObservationV1 mPost = MirrorObservationY(afterObs);
    std::array<float, 707> fb{}, fp{};
    ExtractObservationFeaturesV1(mBuild, fb);
    ExtractObservationFeaturesV1(mPost, fp);
    for (std::size_t i = 0; i < 707; ++i) assert(fb[i] == fp[i]);

    std::printf("[pass] TestObservationLeakageAndMirrorAndSchema (hash=0x%016llX, dim=707)\n",
                static_cast<unsigned long long>(ObservationSchemaV1Hash));
}

// 6) Human-controlled player is NEVER overridden by Enabled policy.
static void TestHumanControlProtection()
{
    FDummyPolicy dummy;
    dummy.Behavior = FDummyPolicy::EBehavior::PickFirst;
    FSimMatchConfig cfg;
    cfg.RandomSeed = 2027;
    cfg.RealDurationMinutes = 2;
    cfg.bHumanControlsHome = true;
    cfg.PolicyMode = EPolicyMode::Enabled;
    cfg.Policy = &dummy;
    FSimMatchWorld w;
    w.Initialize(cfg, {}, {}, {}, {});
    w.bAutoResumeHalfTime = true;
    GoLive(w);
    w.HumanControlledIdx = 9;

    FDecisionCollector col;
    col.Reset(true, 1.f, 0);
    FPolicyCandidateView c0, c1;
    c0.Action = EChoice::Carry; c0.Target = {5.f, 0.f, 0.f}; c0.LegacyScore = 0.2f;
    c1.Action = EChoice::Clear; c1.Target = {30.f, 0.f, 0.f}; c1.LegacyScore = 0.9f;
    col.Add(c0);
    const uint32_t id1 = col.Add(c1);
    const FBallChoice legacy{EChoice::Clear, -1, c1.Target, 0.9f, 0.f, 0.f};
    const int callsBefore = dummy.Calls;
    const FBallChoice chosen = w.FinalizeDecisionCollector(
        w.Players[9], EDecisionContext::OpenPlay, ESetPieceType::None,
        col, legacy, id1, w.RngState, w.RngState, 5.f, 0.2f);
    w.RecordDecision(9, chosen, EDecisionContext::OpenPlay);
    assert(dummy.Calls == callsBefore); // Policy never invoked for human-controlled player
    assert(chosen.Action == EChoice::Clear);
    assert(w.DecisionTraceAt(w.DecisionTraceSerial())->Fallback == EFallbackReason::PolicyOff);
    std::printf("[pass] TestHumanControlProtection\n");
}

int main()
{
    TestOffShadowBaselineDeterminism();
    TestAllChoiceTypesAndEntryPoints();
    TestTruncationOver64();
    TestFallbackAndCircuitBreaker();
    TestObservationLeakageAndMirrorAndSchema();
    TestHumanControlProtection();
    std::printf("tests_s1: all 6 suites passed\n");
    return 0;
}
