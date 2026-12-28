#include "SimCore/SimMatchCore.h"
#include "SimCore/PolicyValue.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

using namespace YSim;
using namespace YSim::PolicyValue;

namespace
{
    bool IsSanitizedBuild() noexcept
    {
#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_UNDEFINED__)
        return true;
#elif defined(__has_feature)
        return __has_feature(address_sanitizer) || __has_feature(undefined_behavior_sanitizer);
#else
        return false;
#endif
    }

    int gChecks = 0;

    void Check(bool cond, const char* msg)
    {
        ++gChecks;
        if (!cond)
        {
            std::fprintf(stderr, "FAIL: %s\n", msg);
            std::exit(1);
        }
    }

    bool ApproxEq(float a, float b, float eps = 1e-5f)
    {
        return std::isfinite(a) && std::isfinite(b) && std::fabs(a - b) <= eps;
    }

    FObservationV1 MakeTestObs()
    {
        FObservationV1 obs;
        obs.SchemaVersion = ObservationSchemaV1;
        obs.SchemaHash = ObservationSchemaV1Hash;
        obs.Half = 1;
        obs.ClockTicks = 1200;
        obs.MatchMinutes = 25.f;
        obs.OwnGoals = 0;
        obs.OppGoals = 0;
        obs.Water = 0.f;
        obs.LooseSnow = 0.f;
        obs.Actor = 8;
        obs.ActorSlot = 8;
        obs.ActorTeam = 0;
        obs.Context = EDecisionContext::OpenPlay;
        obs.Restart = ESetPieceType::None;
        obs.Pressure = 0.3f;
        obs.OffsideLineX = 28.f;
        obs.BallPos = {10.f, 6.f, BallRadius};
        obs.BallHolderRel = 8;
        obs.BallSituation = EBallSituation::Controlled;
        obs.HomeShareHeuristic = 0.50f;

        for (int i = 0; i < 11; ++i)
        {
            auto& p = obs.Players[static_cast<std::size_t>(i)];
            p.Index = i;
            p.Team = 0;
            p.Slot = i;
            p.bIsGK = (i == 0);
            p.bOwnDetailed = true;
            p.PosX = -48.f + static_cast<float>(i) * 7.5f;
            p.PosY = (i % 2 == 0) ? -10.f : 10.f;
            p.Stamina = 90.f;
            p.ProficiencyMul = 1.0f;
            p.Speed = 76.f;
            p.Dribbling = 78.f;
            p.BallControl = 80.f;
            p.ShortPass = 80.f;
            p.LongPass = 76.f;
            p.ThroughPass = 79.f;
            p.Crossing = 74.f;
            p.Finishing = 77.f;
            p.LongShot = 73.f;
            p.ShotPower = 78.f;
            p.FootPower = 78.f;
            p.Vision = 81.f;
            p.Strength = 72.f;
            p.GKCatching = 75.f;
            p.CoarseAbilityBucket = 0.6f;
        }
        obs.Players[8].PosX = 10.f;
        obs.Players[8].PosY = 6.f;
        obs.Players[9].PosX = 24.f;
        obs.Players[9].PosY = 4.f;

        for (int i = 0; i < 11; ++i)
        {
            auto& p = obs.Players[static_cast<std::size_t>(11 + i)];
            p.Index = 11 + i;
            p.Team = 1;
            p.Slot = i;
            p.bIsGK = (i == 0);
            p.bOwnDetailed = false;
            p.PosX = 48.f - static_cast<float>(i) * 7.0f;
            p.PosY = (i % 2 == 0) ? 10.f : -10.f;
            p.Stamina = 90.f;
            p.CoarseAbilityBucket = 0.6f;
            p.AssignedTask = -1;
        }
        return obs;
    }

    FPolicyCandidateView MakeCand(uint32_t id,
                                  EChoice action,
                                  int32_t receiverRel,
                                  Vec3 target,
                                  float legacyScore,
                                  float lane = 0.7f,
                                  float safety = 0.7f,
                                  float travelSec = 0.8f,
                                  bool emergency = false)
    {
        FPolicyCandidateView c;
        c.Id = id;
        c.Action = action;
        c.Receiver = receiverRel;
        c.ReceiverRel = receiverRel;
        c.Target = target;
        c.CanonicalTarget = target;
        c.LegacyScore = legacyScore;
        c.LaneOpen = lane;
        c.Safety = safety;
        c.TravelSec = travelSec;
        c.DefenderMargin = 2.5f;
        c.bLegal = true;
        c.bIsEmergencyFallback = emergency;
        return c;
    }

    void AppendU32LE(std::vector<uint8_t>& buf, uint32_t v)
    {
        buf.push_back(static_cast<uint8_t>(v & 0xffu));
        buf.push_back(static_cast<uint8_t>((v >> 8) & 0xffu));
        buf.push_back(static_cast<uint8_t>((v >> 16) & 0xffu));
        buf.push_back(static_cast<uint8_t>((v >> 24) & 0xffu));
    }

    void AppendU64LE(std::vector<uint8_t>& buf, uint64_t v)
    {
        AppendU32LE(buf, static_cast<uint32_t>(v & 0xffffffffu));
        AppendU32LE(buf, static_cast<uint32_t>((v >> 32) & 0xffffffffu));
    }

    void AppendF32LE(std::vector<uint8_t>& buf, float v)
    {
        uint32_t bits = 0u;
        std::memcpy(&bits, &v, sizeof(float));
        AppendU32LE(buf, bits);
    }

    struct FTensorData
    {
        std::string Name;
        std::array<uint32_t, 4> Dims{1u, 1u, 1u, 1u};
        std::vector<float> Data;
    };

    std::vector<uint8_t> PackYfmw(const std::vector<FTensorData>& tensors)
    {
        std::vector<uint8_t> buf{'Y', 'F', 'M', 'W'};
        AppendU32LE(buf, 1u);
        AppendU32LE(buf, 0x01020304u);
        AppendU32LE(buf, static_cast<uint32_t>(tensors.size()));
        size_t hdr = 16u;
        for (const auto& t : tensors) hdr += 4u + t.Name.size() + 32u;
        const size_t dataStart = (hdr + 3u) & ~size_t{3u};
        uint64_t offset = static_cast<uint64_t>(dataStart);
        for (const auto& t : tensors)
        {
            AppendU32LE(buf, static_cast<uint32_t>(t.Name.size()));
            buf.insert(buf.end(), t.Name.begin(), t.Name.end());
            for (const uint32_t d : t.Dims) AppendU32LE(buf, d);
            const uint64_t blen = static_cast<uint64_t>(t.Data.size()) * 4u;
            AppendU64LE(buf, offset);
            AppendU64LE(buf, blen);
            offset += blen;
        }
        while (buf.size() < dataStart) buf.push_back(0u);
        for (const auto& t : tensors)
        {
            for (const float v : t.Data) AppendF32LE(buf, v);
        }
        return buf;
    }

    std::string BuildSchemaForHybrid(const std::string& sha,
                                     uint32_t inputDim,
                                     bool calibrated = true)
    {
        std::string names = "[";
        std::string means = "[";
        std::string stds = "[";
        for (std::size_t i = 0; i < ObservationFeatureDimV1; ++i)
        {
            if (i > 0u) { names += ","; means += ","; stds += ","; }
            names += "\"f" + std::to_string(i) + "\"";
            means += "0.0";
            stds += "1.0";
        }
        names += "]";
        means += "]";
        stds += "]";

        char hashBuf[32];
        std::snprintf(hashBuf, sizeof(hashBuf), "0x%016llx",
                      static_cast<unsigned long long>(ObservationSchemaV1Hash));
        std::string json = "{";
        json += "\"version\":1,";
        json += "\"sim_version\":\"s2-test\",";
        json += "\"observation_schema_hash\":\"" + std::string(hashBuf) + "\",";
        json += "\"feature_names\":" + names + ",";
        json += "\"norm_mean\":" + means + ",";
        json += "\"norm_std\":" + stds + ",";
        json += "\"legacy_score_mean\":0.0,";
        json += "\"legacy_score_std\":1.0,";
        json += "\"weights_sha256\":\"" + sha + "\",";
        json += "\"calibration_brier\":0.14,";
        json += std::string("\"calibrated\":") + (calibrated ? "true" : "false") + ",";
        json += "\"confidence_table\":[0.0,0.5,1.0],";
        json += "\"heads\":[";
        json += "{\"name\":\"outfield\",\"input_dim\":" + std::to_string(inputDim) +
                ",\"output_dim\":1,\"layers\":["
                "{\"weight\":\"of.w0\",\"bias\":\"of.b0\",\"input_dim\":" + std::to_string(inputDim) +
                ",\"output_dim\":8,\"activation\":\"relu\"},"
                "{\"weight\":\"of.w1\",\"bias\":\"of.b1\",\"input_dim\":8,\"output_dim\":1,\"activation\":\"none\"}"
                "]},";
        json += "{\"name\":\"keeper\",\"input_dim\":" + std::to_string(inputDim) +
                ",\"output_dim\":1,\"layers\":["
                "{\"weight\":\"gk.w0\",\"bias\":\"gk.b0\",\"input_dim\":" + std::to_string(inputDim) +
                ",\"output_dim\":1,\"activation\":\"none\"}"
                "]}]}";
        return json;
    }

    uint64_t HashWorldState(const FSimMatchWorld& w)
    {
        uint64_t h = 14695981039346656037ull;
        auto mixU32 = [&](uint32_t v)
        {
            for (int b = 0; b < 4; ++b)
            {
                h ^= (v >> (b * 8)) & 0xffu;
                h *= 1099511628211ull;
            }
        };
        auto mixF = [&](float f)
        {
            uint32_t bits = 0u;
            std::memcpy(&bits, &f, 4u);
            mixU32(bits);
        };
        mixU32(static_cast<uint32_t>(w.Half));
        mixU32(static_cast<uint32_t>(w.Clock().Ticks));
        mixU32(static_cast<uint32_t>(w.HomeGoals));
        mixU32(static_cast<uint32_t>(w.AwayGoals));
        mixU32(w.GetTacticalState().DecisionSerial);
        mixF(w.Ball.Pos.X);
        mixF(w.Ball.Pos.Y);
        mixF(w.Ball.Pos.Z);
        mixF(w.Ball.Vel.X);
        mixF(w.Ball.Vel.Y);
        mixF(w.Ball.Vel.Z);
        mixU32(static_cast<uint32_t>(w.Ball.OwnerIdx));
        mixU32(static_cast<uint32_t>(w.Ball.LastTouchPlayerIdx));
        return h;
    }

    void TestValueAndSymmetry()
    {
        FObservationV1 obs = MakeTestObs();
        FObservationV1 mir = MirrorObservationY(obs);
        FAnalyticValueConfig cfg;
        cfg.EtaPV = 0.35f;

        // xT grid symmetry.
        Check(ApproxEq(SampleXT(25.f, 18.f), SampleXT(25.f, -18.f), 1e-6f), "xT Y-symmetry");
        Check(SampleXT(45.f, 0.f) > SampleXT(-40.f, 0.f), "xT increases toward opp goal");
        Check(SampleXT(48.f, 0.f) > SampleXT(48.f, 30.f), "xT higher centrally near goal");

        // V_0 mirror symmetry.
        const float v0 = ComputeAnalyticValueV0(obs, cfg);
        const float v0Mir = ComputeAnalyticValueV0(mir, cfg);
        Check(ApproxEq(v0, v0Mir, 1e-5f), "V_0 mirror symmetry");
        Check(v0 >= -1.f && v0 <= 1.f, "V_0 bounded [-1, 1]");

        // Attacking zone value > defending zone value.
        FObservationV1 att = obs;
        att.BallPos = {42.f, 0.f, BallRadius};
        att.Players[9].PosX = 41.f;
        att.Players[9].PosY = 0.f;
        att.BallHolderRel = 9;
        FObservationV1 def = obs;
        def.BallPos = {-42.f, 0.f, BallRadius};
        def.Players[11].PosX = -41.f;
        def.Players[11].PosY = 0.f;
        def.BallHolderRel = 11;
        Check(ComputeAnalyticValueV0(att, cfg) > ComputeAnalyticValueV0(def, cfg),
              "V_0 favors attacking possession over defending under pressure");

        // WDL blend.
        FAnalyticValueConfig wdlCfg = cfg;
        wdlCfg.AlphaWDL = 1.0f;
        FObservationV1 leading = obs;
        leading.OwnGoals = 3;
        leading.MatchMinutes = 85.f;
        FObservationV1 trailing = obs;
        trailing.OppGoals = 3;
        trailing.MatchMinutes = 85.f;
        Check(ComputeAnalyticValueV0(leading, wdlCfg) > 0.9f, "WDL leading +3 near end ~ +1");
        Check(ComputeAnalyticValueV0(trailing, wdlCfg) < -0.9f, "WDL trailing -3 near end ~ -1");
        Check(ApproxEq(ComputeAnalyticValueV0(leading, cfg), ComputeAnalyticValueV0(trailing, cfg), 1e-5f),
              "AlphaWDL=0 ignores scoreboard in pure V_goal mode");

        // HomeShareHeuristic strict invariance (V_0 AND p_a MUST ignore it completely!).
        FObservationV1 hsLow = obs;
        hsLow.HomeShareHeuristic = 0.05f;
        FObservationV1 hsHigh = obs;
        hsHigh.HomeShareHeuristic = 0.95f;
        const FPolicyCandidateView pass = MakeCand(1u, EChoice::Pass, 9, {22.f, 4.f, BallRadius}, 1.0f);
        Check(ApproxEq(ComputeAnalyticValueV0(hsLow, cfg), ComputeAnalyticValueV0(hsHigh, cfg), 0.f),
              "V_0 strictly invariant to HomeShareHeuristic");
        Check(ApproxEq(EstimateExecuteProb(hsLow, pass, cfg), EstimateExecuteProb(hsHigh, pass, cfg), 0.f),
              "p_a strictly invariant to HomeShareHeuristic");
        Check(ApproxEq(EstimateConcedeProb4s(hsLow, pass), EstimateConcedeProb4s(hsHigh, pass), 0.f),
              "P_concede_4s strictly invariant to HomeShareHeuristic");
    }

    void TestProbabilitiesAndBack23mAndTopK()
    {
        FObservationV1 obs = MakeTestObs();
        FAnalyticValueConfig cfg;

        // p_a monotonicity vs LaneOpen, Water, LooseSnow, Stamina.
        const auto cTight = MakeCand(1u, EChoice::Pass, 9, {24.f, 4.f, BallRadius}, 1.0f, 0.2f);
        const auto cOpen = MakeCand(2u, EChoice::Pass, 9, {24.f, 4.f, BallRadius}, 1.0f, 0.95f);
        Check(EstimateExecuteProbAnalytic(obs, cOpen) > EstimateExecuteProbAnalytic(obs, cTight),
              "p_a increases with LaneOpen");

        FObservationV1 wet = obs; wet.Water = 0.9f;
        FObservationV1 snow = obs; snow.LooseSnow = 0.85f;
        FObservationV1 tired = obs; tired.Players[8].Stamina = 25.f;
        Check(EstimateExecuteProbAnalytic(obs, cOpen) > EstimateExecuteProbAnalytic(wet, cOpen),
              "p_a drops on wet pitch");
        Check(EstimateExecuteProbAnalytic(obs, cOpen) > EstimateExecuteProbAnalytic(snow, cOpen),
              "p_a drops on snowy pitch");
        Check(EstimateExecuteProbAnalytic(obs, cOpen) > EstimateExecuteProbAnalytic(tired, cOpen),
              "p_a drops with lower stamina");

        // Calibration table Beta smoothing check.
        FCalibrationTable tbl;
        tbl.bCalibrated = true;
        tbl.OverallBrier = 0.12f;
        tbl.BaselineBrier = 0.25f;
        for (int i = 0; i < 40; ++i)
        {
            tbl.AddSample(EActionFamilyV1::GroundPass, BucketDistance(14.f), BucketPressure(0.3f), 0u, i < 38);
        }
        FAnalyticValueConfig calCfg = cfg;
        calCfg.Calibration = &tbl;
        float conf = 0.f;
        float brierRatio = 0.f;
        const float pCal = EstimateExecuteProb(obs, cOpen, calCfg, &conf, &brierRatio);
        Check(pCal > 0.80f && conf > 0.6f && ApproxEq(brierRatio, 0.48f, 1e-4f),
              "Calibration bucket Beta smoothing & BrierRatio");

        // Back-23m risk penalty preserves legal high ball while penalizing it.
        FObservationV1 backObs = MakeTestObs();
        backObs.BallPos = {-40.f, 0.f, BallRadius};
        backObs.ActorSlot = 2;
        backObs.Players[2].PosX = -40.f;
        backObs.Players[2].PosY = 0.f;
        backObs.Pressure = 0.85f;
        backObs.Players[19].PosX = -37.f;
        backObs.Players[19].PosY = 1.f;
        backObs.Players[20].PosX = -35.f;
        backObs.Players[20].PosY = -2.f;

        std::array<FPolicyCandidateView, 2> backCands{{
            MakeCand(1u, EChoice::Loft, 5, {-32.f, 2.f, 2.0f}, 1.0f, 0.5f, 0.5f, 1.1f, false),
            MakeCand(2u, EChoice::Clear, -1, {5.f, 24.f, 4.0f}, 0.8f, 0.8f, 0.9f, 1.2f, true)
        }};
        FAnalyticValueConfig backCfg;
        backCfg.RankWeights.CMax = 1.0f;
        backCfg.RankWeights.Back23mThreshold = 0.04f;
        backCfg.RankWeights.Back23mWeight = 1.0f;
        backCfg.Calibration = &tbl;
        std::array<PolicyRanker::FCandidateEval, 2> evals{};
        float v0Back = 0.f;
        Check(EvaluateCandidates(backObs, backCands.data(), 2u, backCfg, {}, evals, v0Back),
              "EvaluateCandidates back-23m ok");
        Check(evals[0].bLegal && evals[0].ConcedeProb4s > backCfg.RankWeights.Back23mThreshold,
              "High ball stays legal while exceeding back-23m risk threshold");
        Check(evals[1].ConcedeProb4s < evals[0].ConcedeProb4s,
              "Clear reduces 4s concede risk relative to central high ball");

        // Top-K Q_2 keeps conservative fallback inside Top-K even with 12 stronger attacking options.
        std::array<FPolicyCandidateView, 12> many{};
        for (std::size_t i = 0; i < 11u; ++i)
        {
            many[i] = MakeCand(static_cast<uint32_t>(i + 1u), EChoice::Pass, 9,
                               {20.f + static_cast<float>(i), 2.f, BallRadius}, 2.0f, 0.85f, 0.85f, 0.7f, false);
        }
        many[11] = MakeCand(99u, EChoice::Clear, -1, {0.f, 28.f, 4.0f}, -5.0f, 0.9f, 0.95f, 1.0f, true);
        FAnalyticValueConfig q2Cfg;
        q2Cfg.TopK = 4u;
        q2Cfg.bEnableQ2 = true;
        q2Cfg.RankWeights.CMax = 0.5f;
        std::array<PolicyRanker::FCandidateEval, 12> manyEvals{};
        float v0Many = 0.f;
        Check(EvaluateCandidates(obs, many.data(), many.size(), q2Cfg, {}, manyEvals, v0Many),
              "EvaluateCandidates Top-K 12 ok");
        std::size_t contCount = 0u;
        for (std::size_t i = 0; i < 12u; ++i)
        {
            if (manyEvals[i].bHasContinuation) ++contCount;
        }
        // 1 slot reserved for Clear (non-pass, skips continuation), 3 slots for top passes.
        Check(contCount == 3u, "Top-K=4 reserved 1 slot for Clear fallback and expanded 3 passes");

        // Dead/Restart aborts Q_2 continuation to Q_1.
        FObservationV1 restartObs = obs;
        restartObs.Context = EDecisionContext::Restart;
        restartObs.Restart = ESetPieceType::FreeKick;
        Check(EvaluateCandidates(restartObs, many.data(), many.size(), q2Cfg, {}, manyEvals, v0Many),
              "EvaluateCandidates restart ok");
        contCount = 0u;
        for (std::size_t i = 0; i < 12u; ++i)
        {
            if (manyEvals[i].bHasContinuation) ++contCount;
        }
        Check(contCount == 0u, "Restart aborts Q_2 lookahead back to Q_1");
    }

    void TestWorldIntegrationShadowAndEnabled()
    {
        // Baseline Off vs Analytic Shadow determinism across 10 matches + Enabled smoke.
        FAnalyticValueConfig shadowCfg;
        shadowCfg.RankWeights.CMax = 0.5f;
        FAnalyticValuePolicy shadowPolicy(shadowCfg);

        uint64_t shadowDecisions = 0u;
        for (uint32_t seed = 2027u; seed < 2037u; ++seed)
        {
            FSimMatchConfig cfgOff;
            cfgOff.RandomSeed = seed;
            cfgOff.RealDurationMinutes = 1;
            cfgOff.bHumanControlsHome = false;
            cfgOff.PolicyMode = EPolicyMode::Off;

            FSimMatchWorld wOff;
            wOff.Initialize(cfgOff, {}, {}, {}, {});
            wOff.bAutoResumeHalfTime = true;

            FSimMatchConfig cfgShadow = cfgOff;
            cfgShadow.PolicyMode = EPolicyMode::Shadow;
            cfgShadow.Policy = &shadowPolicy;
            FSimMatchWorld wShadow;
            wShadow.Initialize(cfgShadow, {}, {}, {}, {});
            wShadow.bAutoResumeHalfTime = true;

            int steps = 0;
            while (wOff.Phase != EMatchPhase::FullTime && steps < 12000)
            {
                wOff.Step(SimFixedDt, {});
                wShadow.Step(SimFixedDt, {});
                Check(HashWorldState(wOff) == HashWorldState(wShadow),
                      "Shadow FAnalyticValuePolicy matches Off bit-for-bit every step");
                ++steps;
            }
            shadowDecisions += wShadow.DecisionTraceSerial();
        }
        Check(shadowDecisions > 100u, "Shadow mode exercised >100 decisions across 10 matches");

        // Enabled mode smoke (10 matches with CMax=0.5f) + P99 latency check (< 200 us).
        FAnalyticValueConfig enCfg;
        enCfg.RankWeights.CMax = 0.5f;
        enCfg.TopK = 6u;
        enCfg.bEnableQ2 = true;
        FAnalyticValuePolicy enPolicy(enCfg);

        std::vector<float> latenciesUs;
        latenciesUs.reserve(2000u);
        uint32_t enabledDecisions = 0u;
        for (uint32_t seed = 2027u; seed < 2037u; ++seed)
        {
            FSimMatchConfig cfgEn;
            cfgEn.RandomSeed = seed;
            cfgEn.RealDurationMinutes = 1;
            cfgEn.bHumanControlsHome = false;
            cfgEn.PolicyMode = EPolicyMode::Enabled;
            cfgEn.Policy = &enPolicy;
            FSimMatchWorld wEn;
            wEn.Initialize(cfgEn, {}, {}, {}, {});
            wEn.bAutoResumeHalfTime = true;

            uint64_t traceCursor = 0u;
            int steps = 0;
            while (wEn.Phase != EMatchPhase::FullTime && steps < 12000)
            {
                wEn.Step(SimFixedDt, {});
                ++steps;
                const uint64_t cur = wEn.DecisionTraceSerial();
                while (traceCursor < cur)
                {
                    const auto* tr = wEn.DecisionTraceAt(++traceCursor);
                    if (tr != nullptr && tr->Context == EDecisionContext::OpenPlay && tr->PolicyHash != 0u)
                    {
                        latenciesUs.push_back(tr->ElapsedUs);
                        ++enabledDecisions;
                    }
                }
            }
            Check(!wEn.IsPolicyCircuitBroken(), "Enabled FAnalyticValuePolicy did not circuit-break");
            Check(std::isfinite(wEn.Ball.Pos.X) && std::isfinite(wEn.Ball.Pos.Y),
                  "Enabled match ball stays finite");
        }
        Check(enabledDecisions > 100u && !latenciesUs.empty(), "Enabled mode ran >100 OpenPlay decisions");
        std::sort(latenciesUs.begin(), latenciesUs.end());
        const float p50 = latenciesUs[latenciesUs.size() / 2u];
        const float p99 = latenciesUs[(latenciesUs.size() * 99u) / 100u];
        std::printf("LATENCY FAnalyticValuePolicy: n=%zu p50=%.2fus p99=%.2fus max=%.2fus\n",
                    latenciesUs.size(), p50, p99, latenciesUs.back());
        if (!IsSanitizedBuild())
        {
            Check(p99 < 200.0f, "FAnalyticValuePolicy P99 < 0.20 ms (200 us)");
        }
    }

    void TestHybridModelPolicy()
    {
        using namespace PolicyModelLoader;

        // 1. Valid 727-dim YFMW bundle roundtrip.
        const std::size_t inDim = kHybridInputDim;
        const std::vector<FTensorData> tensors = {
            {"of.w0", {8u, static_cast<uint32_t>(inDim), 1u, 1u}, std::vector<float>(8u * inDim, 0.001f)},
            {"of.b0", {8u, 1u, 1u, 1u}, std::vector<float>(8u, 0.05f)},
            {"of.w1", {1u, 8u, 1u, 1u}, std::vector<float>(8u, 0.25f)},
            {"of.b1", {1u, 1u, 1u, 1u}, {0.1f}},
            {"gk.w0", {1u, static_cast<uint32_t>(inDim), 1u, 1u}, std::vector<float>(inDim, 0.002f)},
            {"gk.b0", {1u, 1u, 1u, 1u}, {-0.05f}}
        };
        const std::vector<uint8_t> weights = PackYfmw(tensors);
        const std::string sha = Sha256Hex(weights);
        const std::string schema = BuildSchemaForHybrid(sha, static_cast<uint32_t>(inDim), true);

        FPolicyModel model;
        std::string err;
        Check(model.LoadFromMemory(schema, weights, sha, ObservationSchemaV1Hash, {}, &err),
              ("Hybrid YFMW load failed: " + err).c_str());

        FHybridPolicyConfig hCfg;
        hCfg.Analytic.RankWeights.CMax = 1.0f;
        hCfg.ModelProbWeight = 0.5f;
        hCfg.bRequireCalibrated = true;
        FHybridModelPolicy hybrid(&model, hCfg);
        Check(hybrid.IsValid(), hybrid.ValidationError());
        Check(hybrid.ExpectedSchemaHash() == ObservationSchemaV1Hash, "Hybrid schema hash matches");

        FObservationV1 obs = MakeTestObs();
        std::array<FPolicyCandidateView, 3> cands{{
            MakeCand(1u, EChoice::Pass, 9, {24.f, 4.f, BallRadius}, 1.0f, 0.8f),
            MakeCand(2u, EChoice::Carry, -1, {16.f, 6.f, BallRadius}, 0.5f, 0.7f),
            MakeCand(3u, EChoice::Clear, -1, {-5.f, 22.f, 3.0f}, -1.0f, 0.9f, 0.9f, 1.0f, true)
        }};
        FPolicyProposal prop{};
        Check(hybrid.Choose(obs, cands.data(), cands.size(), prop), "Hybrid Choose outfield ok");
        Check(prop.CandidateId >= 1u && prop.CandidateId <= 3u && std::isfinite(prop.EstimatedQ),
              "Hybrid proposal valid & finite");

        // Measure hybrid P99 over 200 decisions (zero heap alloc hot path).
        std::vector<float> hLat;
        hLat.reserve(200u);
        for (int i = 0; i < 200; ++i)
        {
            Check(hybrid.Choose(obs, cands.data(), cands.size(), prop), "Hybrid bench choose ok");
            hLat.push_back(prop.ElapsedUs);
        }
        std::sort(hLat.begin(), hLat.end());
        std::printf("LATENCY FHybridModelPolicy (3 cands, h=8): n=%zu p50=%.2fus p99=%.2fus max=%.2fus\n",
                    hLat.size(), hLat[hLat.size() / 2u], hLat[(hLat.size() * 99u) / 100u], hLat.back());
        if (!IsSanitizedBuild())
        {
            Check(hLat[(hLat.size() * 99u) / 100u] < 200.0f, "Hybrid P99 (3 cands, h=8) < 200 us");
        }

        // Also benchmark realistic 25-candidate, hidden=32 MLP matching train_bc.py defaults
        // with deterministic non-uniform weights and verify exact equivalence vs unfactored ForwardHead.
        std::vector<float> bigW0(32u * inDim);
        for (std::size_t i = 0; i < bigW0.size(); ++i)
        {
            bigW0[i] = static_cast<float>(static_cast<int>((i * 37u + 13u) % 23u) - 11) * 0.0007f;
        }
        std::vector<float> bigB0(32u);
        std::vector<float> bigW1(32u);
        for (std::size_t o = 0; o < 32u; ++o)
        {
            bigB0[o] = static_cast<float>(static_cast<int>(o % 7u) - 3) * 0.02f;
            bigW1[o] = static_cast<float>(static_cast<int>((o * 11u) % 9u) - 4) * 0.06f;
        }
        const std::vector<FTensorData> bigTensors = {
            {"of.w0", {32u, static_cast<uint32_t>(inDim), 1u, 1u}, bigW0},
            {"of.b0", {32u, 1u, 1u, 1u}, bigB0},
            {"of.w1", {1u, 32u, 1u, 1u}, bigW1},
            {"of.b1", {1u, 1u, 1u, 1u}, {0.03f}},
            {"gk.w0", {1u, static_cast<uint32_t>(inDim), 1u, 1u}, std::vector<float>(inDim, 0.001f)},
            {"gk.b0", {1u, 1u, 1u, 1u}, {0.0f}}
        };
        const std::vector<uint8_t> bigWeights = PackYfmw(bigTensors);
        const std::string bigSha = Sha256Hex(bigWeights);
        std::string bigSchema = BuildSchemaForHybrid(bigSha, static_cast<uint32_t>(inDim), true);
        const auto repPos = [&](const std::string& from, const std::string& to)
        {
            std::size_t p = 0u;
            while ((p = bigSchema.find(from, p)) != std::string::npos)
            {
                bigSchema.replace(p, from.size(), to);
                p += to.size();
            }
        };
        repPos("\"output_dim\":8", "\"output_dim\":32");
        repPos("\"input_dim\":8", "\"input_dim\":32");
        FPolicyModel bigModel;
        Check(bigModel.LoadFromMemory(bigSchema, bigWeights, bigSha, ObservationSchemaV1Hash, {}, &err),
              ("Big hybrid load failed: " + err).c_str());

        FHybridPolicyConfig hFullCfg = hCfg;
        hFullCfg.MaxModelEvalCandidates = 0u;
        FHybridModelPolicy bigFullHybrid(&bigModel, hFullCfg);
        FHybridModelPolicy bigTopKHybrid(&bigModel, hCfg); // Top-K=8
        Check(bigFullHybrid.IsValid() && bigTopKHybrid.IsValid(), "Big hybrid policies valid");

        // PolicyHash sensitivity check (MaxModelEvalCandidates, CMax, AlphaWDL, Calibration table).
        Check(bigFullHybrid.PolicyHash() != bigTopKHybrid.PolicyHash(),
              "PolicyHash changes with MaxModelEvalCandidates");
        FHybridPolicyConfig hDiffC = hCfg;
        hDiffC.Analytic.RankWeights.CMax = 0.5f;
        FHybridModelPolicy bigDiffC(&bigModel, hDiffC);
        Check(bigDiffC.PolicyHash() != bigTopKHybrid.PolicyHash(),
              "PolicyHash changes with CMax");
        FHybridPolicyConfig hDiffA = hCfg;
        hDiffA.Analytic.AlphaWDL = 0.25f;
        FHybridModelPolicy bigDiffA(&bigModel, hDiffA);
        Check(bigDiffA.PolicyHash() != bigTopKHybrid.PolicyHash(),
              "PolicyHash changes with AlphaWDL");
        FCalibrationTable hashTbl;
        hashTbl.bCalibrated = true;
        hashTbl.AddSample(EActionFamilyV1::GroundPass, 1u, 1u, 0u, true);
        FHybridPolicyConfig hDiffCal = hCfg;
        hDiffCal.Analytic.Calibration = &hashTbl;
        FHybridModelPolicy bigDiffCal(&bigModel, hDiffCal);
        Check(bigDiffCal.PolicyHash() != bigTopKHybrid.PolicyHash(),
              "PolicyHash changes with CalibrationTable");
        FAnalyticValuePolicy a0(hCfg.Analytic);
        FAnalyticValuePolicy a1(hDiffCal.Analytic);
        Check(a0.PolicyHash() != a1.PolicyHash(),
              "FAnalyticValuePolicy PolicyHash changes with CalibrationTable");

        std::array<FPolicyCandidateView, 25> cands25{};
        for (std::size_t i = 0; i < 25u; ++i)
        {
            cands25[i] = MakeCand(static_cast<uint32_t>(i + 1u), EChoice::Pass, 9,
                                  {18.f + static_cast<float>(i % 10), -10.f + static_cast<float>(i % 15), BallRadius},
                                  1.0f + static_cast<float>(i) * 0.01f, 0.75f);
        }

        // Exact numerical equivalence check between factored path and unfactored ForwardHead on all 25 cands.
        {
            std::array<float, ObservationFeatureDimV1> rawO{};
            std::array<float, kHybridInputDim> fullIn{};
            std::array<float, kHybridMaxScratch> scr{};
            std::array<float, 1> outUnf{};
            ExtractObservationFeaturesV1(obs, rawO);
            Check(bigModel.NormalizeFeatures(rawO, std::span<float>(fullIn.data(), ObservationFeatureDimV1)),
                  "NormalizeFeatures for equivalence check");
            FLayerWeightsView lv0{};
            FLayerWeightsView lv1{};
            Check(bigModel.GetLayerWeightsView(0u, 0u, lv0) && bigModel.GetLayerWeightsView(0u, 1u, lv1),
                  "Layer views for equivalence check");
            std::array<float, 32> obsBase{};
            for (std::size_t o = 0; o < 32u; ++o)
            {
                float acc = lv0.Biases[o];
                for (std::size_t k = 0; k < ObservationFeatureDimV1; ++k)
                {
                    acc += lv0.Weights[o * kHybridInputDim + k] * fullIn[k];
                }
                obsBase[o] = acc;
            }
            for (std::size_t i = 0; i < 25u; ++i)
            {
                const std::span<float, CandidateFeatureDimV1> cSlot(
                    fullIn.data() + ObservationFeatureDimV1, CandidateFeatureDimV1);
                ExtractCandidateFeaturesV1(cands25[i], cSlot, obs.Context);
                Check(bigModel.ForwardHead(0u, fullIn, outUnf, scr), "Unfactored ForwardHead ok");
                std::array<float, 32> hVec{};
                for (std::size_t o = 0; o < 32u; ++o)
                {
                    float acc = obsBase[o];
                    for (std::size_t k = 0; k < CandidateFeatureDimV1; ++k)
                    {
                        acc += lv0.Weights[o * kHybridInputDim + ObservationFeatureDimV1 + k] * cSlot[k];
                    }
                    hVec[o] = ApplyActivation(acc, lv0.Activation);
                }
                float acc1 = lv1.Biases[0];
                for (std::size_t o = 0; o < 32u; ++o) acc1 += lv1.Weights[o] * hVec[o];
                const float facLogit = ApplyActivation(acc1, lv1.Activation);
                Check(ApproxEq(facLogit, outUnf[0], 1e-6f), "Factored vs unfactored logit exact (<1e-6)");
            }
            // Verify full-batch policy matches direct ForwardHead probability on best candidate
            // (both clamped interior scale and default scale).
            FHybridPolicyConfig pureModelCfg = hFullCfg;
            pureModelCfg.ModelProbWeight = 1.0f;
            pureModelCfg.LearnedLogitScale = 0.05f;
            FHybridModelPolicy pureModel(&bigModel, pureModelCfg);
            Check(pureModel.Choose(obs, cands25.data(), cands25.size(), prop), "Factored pureModel Choose ok");
            const std::span<float, CandidateFeatureDimV1> cSlot(
                fullIn.data() + ObservationFeatureDimV1, CandidateFeatureDimV1);
            ExtractCandidateFeaturesV1(cands25[prop.CandidateId - 1u], cSlot, obs.Context);
            Check(bigModel.ForwardHead(0u, fullIn, outUnf, scr), "Unfactored match check ok");
            const float expectedProb = std::clamp(
                1.f / (1.f + std::exp(-outUnf[0] * pureModelCfg.LearnedLogitScale)), 0.01f, 0.99f);
            Check(ApproxEq(prop.EstimatedExecuteProb, expectedProb, 1e-5f),
                  "Factored FHybridModelPolicy matches unfactored ForwardHead probability (<1e-5)");
        }

        // Benchmark full-batch (MaxModelEvalCandidates=0, 25 cands, h=32) AND Top-K=8.
        std::vector<float> fullLat;
        fullLat.reserve(200u);
        for (int i = 0; i < 200; ++i)
        {
            Check(bigFullHybrid.Choose(obs, cands25.data(), cands25.size(), prop), "Full hybrid bench choose ok");
            fullLat.push_back(prop.ElapsedUs);
        }
        std::sort(fullLat.begin(), fullLat.end());
        std::printf("LATENCY FHybridModelPolicy (25 cands, h=32, FULL=25 factored): n=%zu p50=%.2fus p99=%.2fus max=%.2fus\n",
                    fullLat.size(), fullLat[fullLat.size() / 2u], fullLat[(fullLat.size() * 99u) / 100u], fullLat.back());

        std::vector<float> bigLat;
        bigLat.reserve(200u);
        for (int i = 0; i < 200; ++i)
        {
            Check(bigTopKHybrid.Choose(obs, cands25.data(), cands25.size(), prop), "TopK hybrid bench choose ok");
            bigLat.push_back(prop.ElapsedUs);
        }
        std::sort(bigLat.begin(), bigLat.end());
        std::printf("LATENCY FHybridModelPolicy (25 cands, h=32, Top-K=8 factored): n=%zu p50=%.2fus p99=%.2fus max=%.2fus\n",
                    bigLat.size(), bigLat[bigLat.size() / 2u], bigLat[(bigLat.size() * 99u) / 100u], bigLat.back());
        if (!IsSanitizedBuild())
        {
            Check(fullLat[(fullLat.size() * 99u) / 100u] < 200.0f, "Hybrid FULL=25 factored (h=32) P99 < 200 us");
            Check(bigLat[(bigLat.size() * 99u) / 100u] < 200.0f, "Hybrid Top-K=8 factored (25 cands, h=32) P99 < 200 us");
        }

        // Keeper head routing check.
        FObservationV1 gkObs = obs;
        gkObs.Context = EDecisionContext::Keeper;
        Check(hybrid.Choose(gkObs, cands.data(), cands.size(), prop), "Hybrid Choose keeper head ok");

        // NaN input candidate rejected cleanly (falls back via false return).
        auto badCands = cands;
        badCands[0].LegacyScore = std::numeric_limits<float>::quiet_NaN();
        Check(!hybrid.Choose(obs, badCands.data(), badCands.size(), prop),
              "Hybrid rejects NaN candidate feature");

        // 2. Wrong head input_dim (707 instead of 727) strictly rejected!
        const std::size_t badDim = ObservationFeatureDimV1;
        const std::vector<FTensorData> badTensors = {
            {"of.w0", {8u, static_cast<uint32_t>(badDim), 1u, 1u}, std::vector<float>(8u * badDim, 0.0f)},
            {"of.b0", {8u, 1u, 1u, 1u}, std::vector<float>(8u, 0.0f)},
            {"of.w1", {1u, 8u, 1u, 1u}, std::vector<float>(8u, 0.0f)},
            {"of.b1", {1u, 1u, 1u, 1u}, {0.0f}},
            {"gk.w0", {1u, static_cast<uint32_t>(badDim), 1u, 1u}, std::vector<float>(badDim, 0.0f)},
            {"gk.b0", {1u, 1u, 1u, 1u}, {0.0f}}
        };
        const std::vector<uint8_t> badWeights = PackYfmw(badTensors);
        const std::string badSha = Sha256Hex(badWeights);
        const std::string badSchema = BuildSchemaForHybrid(badSha, static_cast<uint32_t>(badDim), true);
        FPolicyModel badModel;
        Check(badModel.LoadFromMemory(badSchema, badWeights, badSha, ObservationSchemaV1Hash, {}, &err),
              "Load 707-dim model succeeds in loader");
        FHybridModelPolicy badHybrid(&badModel, hCfg);
        Check(!badHybrid.IsValid(), "FHybridModelPolicy rejects head.InputDim != 727");
        Check(!badHybrid.Choose(obs, cands.data(), cands.size(), prop),
              "Invalid FHybridModelPolicy returns false for legacy fallback");

        // 3. Uncalibrated model rejected when bRequireCalibrated=true.
        const std::string uncalSchema = BuildSchemaForHybrid(sha, static_cast<uint32_t>(inDim), false);
        FPolicyModel uncalModel;
        Check(uncalModel.LoadFromMemory(uncalSchema, weights, sha, ObservationSchemaV1Hash, {}, &err),
              "Load uncalibrated model succeeds when gate off");
        FHybridModelPolicy uncalHybrid(&uncalModel, hCfg);
        Check(!uncalHybrid.IsValid(), "FHybridModelPolicy rejects calibrated=false when required");
        FHybridPolicyConfig devCfg = hCfg;
        devCfg.bRequireCalibrated = false;
        FHybridModelPolicy devHybrid(&uncalModel, devCfg);
        Check(devHybrid.IsValid(), "FHybridModelPolicy allows calibrated=false when explicitly disabled");
    }
} // namespace

int main()
{
    TestValueAndSymmetry();
    TestProbabilitiesAndBack23mAndTopK();
    TestWorldIntegrationShadowAndEnabled();
    TestHybridModelPolicy();
    std::printf("PASS: tests_s2 (%d checks, 0 failed)\n", gChecks);
    return 0;
}
