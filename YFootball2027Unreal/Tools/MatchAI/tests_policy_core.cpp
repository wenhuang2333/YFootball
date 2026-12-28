#include "SimCore/PolicyModelLoader.h"
#include "SimCore/PolicyRanker.h"

#include <array>
#include <cassert>
#include <clocale>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace
{
    int gTestsRun = 0;

    void Check(bool cond, const char* msg)
    {
        ++gTestsRun;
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

    struct FTensorInput
    {
        std::string Name;
        std::array<uint32_t, 4> Dims{1u, 1u, 1u, 1u};
        std::vector<float> Data;
    };

    std::vector<uint8_t> BuildYfmw(const std::vector<FTensorInput>& tensors,
                                   uint32_t version = 1u,
                                   uint32_t endian = 0x01020304u)
    {
        std::vector<uint8_t> buf;
        buf.push_back('Y');
        buf.push_back('F');
        buf.push_back('M');
        buf.push_back('W');
        AppendU32LE(buf, version);
        AppendU32LE(buf, endian);
        AppendU32LE(buf, static_cast<uint32_t>(tensors.size()));

        size_t headerSize = 16u;
        for (const auto& t : tensors)
        {
            headerSize += 4u + t.Name.size() + 16u + 16u;
        }
        // 4-byte align data section start.
        const size_t dataStart = (headerSize + 3u) & ~size_t{3u};
        uint64_t offset = static_cast<uint64_t>(dataStart);
        for (const auto& t : tensors)
        {
            AppendU32LE(buf, static_cast<uint32_t>(t.Name.size()));
            buf.insert(buf.end(), t.Name.begin(), t.Name.end());
            for (const uint32_t d : t.Dims)
            {
                AppendU32LE(buf, d);
            }
            const uint64_t byteLen = static_cast<uint64_t>(t.Data.size()) * 4u;
            AppendU64LE(buf, offset);
            AppendU64LE(buf, byteLen);
            offset += byteLen;
        }
        while (buf.size() < dataStart)
        {
            buf.push_back(0u);
        }
        for (const auto& t : tensors)
        {
            for (const float v : t.Data)
            {
                AppendF32LE(buf, v);
            }
        }
        return buf;
    }

    std::string BuildValidSchemaJson(const std::string& weightsSha,
                                     uint64_t schemaHash,
                                     bool calibrated = true)
    {
        char hashBuf[32];
        std::snprintf(hashBuf, sizeof(hashBuf), "0x%016llx",
                      static_cast<unsigned long long>(schemaHash));
        std::string json = "{\n";
        json += "  \"version\": 1,\n";
        json += "  \"sim_version\": \"34a0a74\",\n";
        json += "  \"observation_schema_hash\": \"";
        json += hashBuf;
        json += "\",\n";
        json += "  \"feature_names\": [\"f0\", \"f1\", \"f2\"],\n";
        json += "  \"norm_mean\": [1.0, -0.5, 0.0],\n";
        json += "  \"norm_std\": [2.0, 0.5, 4.0],\n";
        json += "  \"legacy_score_mean\": 10.0,\n";
        json += "  \"legacy_score_std\": 5.0,\n";
        json += "  \"weights_sha256\": \"" + weightsSha + "\",\n";
        json += "  \"calibration_brier\": 0.14,\n";
        json += std::string("  \"calibrated\": ") + (calibrated ? "true" : "false") + ",\n";
        json += "  \"confidence_table\": [0.0, 0.35, 0.7, 1.0],\n";
        json += "  \"heads\": [\n";
        json += "    {\n";
        json += "      \"name\": \"outfield\",\n";
        json += "      \"input_dim\": 3,\n";
        json += "      \"output_dim\": 2,\n";
        json += "      \"layers\": [\n";
        json += "        {\"weight\": \"of.w0\", \"bias\": \"of.b0\", \"input_dim\": 3, \"output_dim\": 2, \"activation\": \"relu\"},\n";
        json += "        {\"weight\": \"of.w1\", \"bias\": \"of.b1\", \"input_dim\": 2, \"output_dim\": 2, \"activation\": \"tanh\"}\n";
        json += "      ]\n";
        json += "    },\n";
        json += "    {\n";
        json += "      \"name\": \"keeper\",\n";
        json += "      \"input_dim\": 3,\n";
        json += "      \"output_dim\": 1,\n";
        json += "      \"layers\": [\n";
        json += "        {\"weight\": \"gk.w0\", \"bias\": \"gk.b0\", \"input_dim\": 3, \"output_dim\": 1, \"activation\": \"sigmoid\"}\n";
        json += "      ]\n";
        json += "    }\n";
        json += "  ]\n";
        json += "}\n";
        return json;
    }

    std::vector<FTensorInput> BuildValidTensors()
    {
        return {
            // outfield layer0: 2x3
            {"of.w0", {2u, 3u, 1u, 1u}, {1.0f, -2.0f, 0.5f, -1.0f, 0.5f, 2.0f}},
            {"of.b0", {2u, 1u, 1u, 1u}, {0.1f, -0.2f}},
            // outfield layer1: 2x2
            {"of.w1", {2u, 2u, 1u, 1u}, {0.5f, -0.25f, -0.4f, 0.8f}},
            {"of.b1", {2u, 1u, 1u, 1u}, {0.0f, 0.1f}},
            // keeper linear: 1x3
            {"gk.w0", {1u, 3u, 1u, 1u}, {0.2f, -0.3f, 0.7f}},
            {"gk.b0", {1u, 1u, 1u, 1u}, {-0.15f}}
        };
    }

    void TestAutoMatchReference()
    {
        // All 7 assertions from doc §10 PolicyRanker_test.cpp.
        using namespace AutoMatch;
        std::array<Candidate, 3> c{{
            {8u, true, 0.8f, 0.22f, -0.1f, 0.1f, 0.f, 0.f},
            {4u, true, 0.9f, 0.15f, -0.3f, 0.f, 0.f, 0.f},
            {1u, false, 1.f, 1.f, 1.f, 0.f, 0.f, 0.f}
        }};
        const auto r1 = Rank(c, 0.f);
        Check(r1.has_value() && r1->id == 8u, "AutoMatch: chooses id 8");

        c[0].legal = false;
        const auto r2 = Rank(c, 0.f);
        Check(r2.has_value() && r2->id == 4u, "AutoMatch: falls back to id 4 when 8 illegal");

        c[1].execute = std::numeric_limits<float>::quiet_NaN();
        Check(!Rank(c, 0.f).has_value(), "AutoMatch: NaN execute rejected");

        c[0] = {8u, true, 0.5f, 0.2f, -0.2f, 0.f, 0.f, 0.f};
        c[1] = {4u, true, 0.5f, 0.2f, -0.2f, 0.f, 0.f, 0.f};
        const auto r3 = Rank(c, 0.f);
        Check(r3.has_value() && r3->id == 4u, "AutoMatch: tie breaks to smallest id");

        Check(!Rank(c, 2.f).has_value(), "AutoMatch: out-of-range currentValue rejected");

        std::array<Candidate, 0> empty{};
        Check(!Rank(empty, 0.f).has_value(), "AutoMatch: empty list returns nullopt");

        std::swap(c[0], c[1]);
        const auto r4 = Rank(c, 0.f);
        Check(r4.has_value() && r4->id == 4u, "AutoMatch: permutation invariant");

        c[0].legal = false;
        c[1].legal = false;
        Check(!Rank(c, 0.f).has_value(), "AutoMatch: all illegal returns nullopt");

        // CoachBias boundary check in reference API.
        c[0] = {7u, true, 0.5f, 0.2f, -0.1f, 0.f, 0.f, 0.021f};
        Check(!Rank(c, 0.f).has_value(), "AutoMatch: coachBias > 0.02 rejected");
    }

    void TestProductionRanker()
    {
        using namespace YSim::PolicyRanker;

        // CoachBias strict bounds.
        FCandidateEval ok{};
        ok.Id = 1u;
        ok.bLegal = true;
        ok.ExecuteProb = 0.7f;
        ok.ValueSuccess = 0.3f;
        ok.ValueFailure = -0.1f;
        ok.CoachBias = 0.02f;
        Check(ValidEval(ok), "Ranker: CoachBias == +0.02 valid");
        ok.CoachBias = -0.02f;
        Check(ValidEval(ok), "Ranker: CoachBias == -0.02 valid");
        ok.CoachBias = 0.0201f;
        Check(!ValidEval(ok), "Ranker: CoachBias > +0.02 rejected");
        ok.CoachBias = -0.0201f;
        Check(!ValidEval(ok), "Ranker: CoachBias < -0.02 rejected");
        ok.CoachBias = std::numeric_limits<float>::infinity();
        Check(!ValidEval(ok), "Ranker: CoachBias Inf rejected");
        Check(ApproxEq(ClampCoachBias(0.5f), 0.02f), "Ranker: ClampCoachBias upper");
        Check(ApproxEq(ClampCoachBias(-0.5f), -0.02f), "Ranker: ClampCoachBias lower");
        Check(ApproxEq(ClampCoachBias(std::numeric_limits<float>::quiet_NaN()), 0.f),
              "Ranker: ClampCoachBias NaN -> 0");

        // Discount exp(-dt / 6.0f).
        Check(ApproxEq(DiscountFactor(0.f), 1.f), "Ranker: discount dt=0 -> 1");
        Check(ApproxEq(DiscountFactor(6.f), std::exp(-1.f)), "Ranker: discount dt=6 -> 1/e");
        Check(ApproxEq(DiscountFactor(3.f), std::exp(-0.5f)), "Ranker: discount dt=3 -> e^-0.5");
        Check(std::isnan(DiscountFactor(-0.1f)), "Ranker: discount negative dt -> NaN");

        // Q_2 formula check.
        const float q2 = ComputeQ2(0.05f, 6.f, 0.6f, 0.25f, -0.15f);
        const float expectedQ2 = 0.05f + std::exp(-1.f) * (0.6f * 0.25f + 0.4f * (-0.15f));
        Check(ApproxEq(q2, expectedQ2), "Ranker: ComputeQ2 exact formula");

        // Back-23m risk penalty keeps legal high ball legal while penalizing risky exit.
        FRankWeights w{};
        w.Fatigue = 0.01f;
        w.Foul = 0.04f;
        w.Offside = 0.03f;
        w.Back23mThreshold = 0.06f;
        w.Back23mWeight = 1.0f;
        w.CMax = 1.0f;
        w.LegacyScoreMean = 0.f;
        w.LegacyScoreStd = 1.f;

        FCandidateEval riskyHighBall{};
        riskyHighBall.Id = 10u;
        riskyHighBall.bLegal = true;
        riskyHighBall.bIsEmergencyFallback = true;
        riskyHighBall.ExecuteProb = 0.7f;
        riskyHighBall.ValueSuccess = 0.15f;
        riskyHighBall.ValueFailure = -0.10f;
        riskyHighBall.OwnGoalDistM = 18.0f;
        riskyHighBall.ConcedeProb4s = 0.16f; // 0.10 above threshold -> penalty 0.10

        FCandidateEval safeClear{};
        safeClear.Id = 20u;
        safeClear.bLegal = true;
        safeClear.bIsEmergencyFallback = true;
        safeClear.ExecuteProb = 0.85f;
        safeClear.ValueSuccess = 0.05f;
        safeClear.ValueFailure = -0.05f;
        safeClear.OwnGoalDistM = 18.0f;
        safeClear.ConcedeProb4s = 0.05f; // below threshold -> no penalty

        Check(ValidEval(riskyHighBall), "Ranker: risky high ball remains legal");
        FActionValueBreakdown bdRisky{};
        Check(ComputeQ1(riskyHighBall, 0.f, w, bdRisky), "Ranker: ComputeQ1 risky");
        Check(bdRisky.bBack23mPenaltyApplied, "Ranker: back-23m penalty triggered");
        Check(ApproxEq(bdRisky.Back23mPenalty, 0.10f), "Ranker: back-23m penalty magnitude");

        // Outside 23m should not trigger penalty.
        FCandidateEval farBall = riskyHighBall;
        farBall.OwnGoalDistM = 23.5f;
        FActionValueBreakdown bdFar{};
        Check(ComputeQ1(farBall, 0.f, w, bdFar) && !bdFar.bBack23mPenaltyApplied,
              "Ranker: outside 23m no penalty");

        std::array<FCandidateEval, 2> backBatch{{riskyHighBall, safeClear}};
        std::array<FActionValueBreakdown, 2> bds{};
        const auto pickBack = RankBatch(backBatch, 0.f, w, bds);
        Check(pickBack.has_value() && pickBack->Id == 20u,
              "Ranker: safe clear beats penalized high ball inside 23m");
        Check(bds[0].bValid && bds[0].bBack23mPenaltyApplied,
              "Ranker: penalized high ball still scored & valid");

        // Offside penalty check.
        FCandidateEval offsideCand = safeClear;
        offsideCand.Id = 30u;
        offsideCand.OffsideRisk = 1.0f;
        FActionValueBreakdown bdOff{};
        Check(ComputeQ1(offsideCand, 0.f, w, bdOff) && ApproxEq(bdOff.OffsidePenalty, 0.03f),
              "Ranker: offside penalty applied");

        // Q_mix blending check (c_max=0 uses pure legacy Z, c_max=0.6 blends with confidence & brier).
        FRankWeights wMix = w;
        wMix.CMax = 0.0f;
        wMix.LegacyScoreMean = 10.f;
        wMix.LegacyScoreStd = 5.f;
        float legZ = 0.f;
        float cVal = -1.f;
        const float mixLegacy = ComputeQMix(15.f, -0.5f, 1.f, 0.f, wMix, &legZ, &cVal);
        Check(ApproxEq(legZ, 1.f) && ApproxEq(cVal, 0.f) && ApproxEq(mixLegacy, 1.f),
              "Ranker: Q_mix c_max=0 returns pure legacy z-score");

        wMix.CMax = 0.6f;
        const float mixBlend = ComputeQMix(15.f, 0.2f, 0.5f, 0.2f, wMix, &legZ, &cVal);
        const float expectedC = 0.6f * 0.5f * (1.f - 0.2f);
        Check(ApproxEq(cVal, expectedC) &&
              ApproxEq(mixBlend, (1.f - expectedC) * 1.f + expectedC * 0.2f),
              "Ranker: Q_mix blends with visit confidence & brier ratio");

        const float mixBadBrier = ComputeQMix(15.f, 0.2f, 1.f, 1.5f, wMix, &legZ, &cVal);
        Check(ApproxEq(cVal, 0.f) && ApproxEq(mixBadBrier, 1.f),
              "Ranker: BrierRatio >= 1 clamps c to 0");

        // Empty / NaN / Inf / tie-break / permutation invariance.
        std::array<FCandidateEval, 0> emptyBatch{};
        Check(!RankBatch(emptyBatch, 0.f, w).has_value(), "Ranker: empty batch -> nullopt");

        FCandidateEval t1 = safeClear;
        t1.Id = 9u;
        t1.LegacyScore = 10.f;
        FCandidateEval t2 = safeClear;
        t2.Id = 3u;
        t2.LegacyScore = 10.f;
        std::array<FCandidateEval, 2> tieA{{t1, t2}};
        std::array<FCandidateEval, 2> tieB{{t2, t1}};
        const auto pickA = RankBatch(tieA, 0.f, w);
        const auto pickB = RankBatch(tieB, 0.f, w);
        Check(pickA.has_value() && pickA->Id == 3u && pickB.has_value() && pickB->Id == 3u,
              "Ranker: tie-break smallest Id & permutation invariant");

        // NaN legacy score or Inf value rejected without failing valid peer.
        FCandidateEval bad = safeClear;
        bad.Id = 1u;
        bad.LegacyScore = std::numeric_limits<float>::quiet_NaN();
        std::array<FCandidateEval, 2> mixed{{bad, t1}};
        const auto pickMixed = RankBatch(mixed, 0.f, w);
        Check(pickMixed.has_value() && pickMixed->Id == 9u,
              "Ranker: skips NaN candidate and keeps valid peer");

        // Invalid weights (std <= 0) return nullopt.
        FRankWeights badW = w;
        badW.LegacyScoreStd = 0.f;
        Check(!RankBatch(tieA, 0.f, badW).has_value(), "Ranker: LegacyScoreStd==0 -> nullopt");
        badW = w;
        badW.CMax = 1.1f;
        Check(!RankBatch(tieA, 0.f, badW).has_value(), "Ranker: CMax>1 -> nullopt");

        // Q_2 mode check in RankBatch.
        FCandidateEval contLow = safeClear;
        contLow.Id = 11u;
        contLow.bHasContinuation = true;
        contLow.ImmediateReward = 0.f;
        contLow.StepDtSec = 2.f;
        contLow.ContinuationBestQ1 = 0.4f;
        FCandidateEval contHigh = contLow;
        contHigh.Id = 12u;
        contHigh.ContinuationBestQ1 = 0.6f;
        std::array<FCandidateEval, 2> contBatch{{contLow, contHigh}};
        const auto pickQ2 = RankBatch(contBatch, 0.f, w, {}, true);
        Check(pickQ2.has_value() && pickQ2->Id == 12u && pickQ2->Breakdown.bUsedContinuation,
              "Ranker: RankBatch Q2 mode selects stronger continuation");
    }

    void TestSha256AndFnv()
    {
        using namespace YSim::PolicyModelLoader;

        // FIPS 180-4 / NIST vectors.
        const auto hEmpty = Sha256Hex(reinterpret_cast<const uint8_t*>(""), 0u);
        Check(hEmpty == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",
              "SHA-256 empty vector");

        const char* abc = "abc";
        const auto hAbc = Sha256Hex(reinterpret_cast<const uint8_t*>(abc), 3u);
        Check(hAbc == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
              "SHA-256 'abc' vector");

        const char* multiBlock = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
        const auto hMulti = Sha256Hex(reinterpret_cast<const uint8_t*>(multiBlock), std::strlen(multiBlock));
        Check(hMulti == "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1",
              "SHA-256 448-bit multi-block vector");

        // 1,000,000 'a' bytes vector (exercises streaming Update across many blocks).
        FSha256 stream;
        std::array<uint8_t, 1000> chunk{};
        chunk.fill(static_cast<uint8_t>('a'));
        for (int i = 0; i < 1000; ++i)
        {
            stream.Update(chunk.data(), chunk.size());
        }
        const auto digest = stream.Finalize();
        static constexpr char kHex[] = "0123456789abcdef";
        std::string millionHex(64u, '0');
        for (size_t i = 0; i < 32u; ++i)
        {
            millionHex[i * 2u + 0u] = kHex[(digest[i] >> 4) & 0x0fu];
            millionHex[i * 2u + 1u] = kHex[digest[i] & 0x0fu];
        }
        Check(millionHex == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0",
              "SHA-256 1,000,000 'a' vector");

        // FNV-1a 64 known standard vectors.
        Check(ComputeFNV1a64("", 0u) == 0xcbf29ce484222325ull, "FNV-1a empty");
        Check(ComputeFNV1a64("a", 1u) == 0xaf63dc4c8601ec8cull, "FNV-1a 'a'");
        Check(ComputeFNV1a64("foobar", 6u) == 0x85944171f73967e8ull, "FNV-1a 'foobar'");
        static_assert(ComputeFNV1a64("foobar") == 0x85944171f73967e8ull);
    }

    void TestModelLoaderRoundtripAndNegatives()
    {
        using namespace YSim::PolicyModelLoader;

        const uint64_t expectedHash = ComputeFNV1a64("ObservationSchemaV1_Test");
        const auto tensors = BuildValidTensors();
        const std::vector<uint8_t> weights = BuildYfmw(tensors);
        const std::string sha = Sha256Hex(weights);
        const std::string schema = BuildValidSchemaJson(sha, expectedHash, true);

        // 1. Valid in-memory roundtrip + MLP/linear numerical accuracy check.
        FPolicyModel model;
        std::string err;
        Check(model.LoadFromMemory(schema, weights, sha, expectedHash, {}, &err),
              ("Loader valid roundtrip failed: " + err).c_str());
        Check(model.IsLoaded() && model.IsCalibrated(), "Loader reports loaded & calibrated");
        Check(model.Schema().ObservationSchemaHash == expectedHash, "Loader schema hash matches");
        Check(model.Schema().SimVersion == "34a0a74", "Loader sim_version matches");
        Check(model.FindHead("outfield") == 0 && model.FindHead("keeper") == 1, "Loader head indices");
        Check(model.RequiredScratchFloats(0u) == 2u && model.RequiredScratchFloats(1u) == 0u,
              "Loader scratch float counts");

        // NormalizeFeatures check.
        std::array<float, 3> rawIn{{3.0f, 0.5f, -4.0f}};
        std::array<float, 3> normIn{};
        Check(model.NormalizeFeatures(rawIn, normIn), "Loader NormalizeFeatures ok");
        Check(ApproxEq(normIn[0], 1.f) && ApproxEq(normIn[1], 2.f) && ApproxEq(normIn[2], -1.f),
              "Loader NormalizeFeatures exact values");

        // Outfield 2-layer MLP: ReLU -> Tanh.
        std::array<float, 2> outOf{};
        std::array<float, 2> scratch{};
        Check(model.ForwardHead(0u, normIn, outOf, scratch), "Loader ForwardHead outfield ok");
        const float h0 = std::max(0.f, 1.0f * normIn[0] - 2.0f * normIn[1] + 0.5f * normIn[2] + 0.1f);
        const float h1 = std::max(0.f, -1.0f * normIn[0] + 0.5f * normIn[1] + 2.0f * normIn[2] - 0.2f);
        const float expO0 = std::tanh(0.5f * h0 - 0.25f * h1 + 0.0f);
        const float expO1 = std::tanh(-0.4f * h0 + 0.8f * h1 + 0.1f);
        Check(ApproxEq(outOf[0], expO0, 1e-6f) && ApproxEq(outOf[1], expO1, 1e-6f),
              "Loader MLP numerical accuracy");

        // Keeper 1-layer linear + sigmoid (including extreme magnitude stability).
        std::array<float, 1> outGk{};
        Check(model.ForwardHead(1u, normIn, outGk), "Loader ForwardHead keeper ok");
        const float logit = 0.2f * normIn[0] - 0.3f * normIn[1] + 0.7f * normIn[2] - 0.15f;
        const float expGk = 1.f / (1.f + std::exp(-logit));
        Check(ApproxEq(outGk[0], expGk, 1e-6f), "Loader linear sigmoid numerical accuracy");

        std::array<float, 3> bigNeg{{-10000.f, 10000.f, -10000.f}};
        Check(model.ForwardHead(1u, bigNeg, outGk) && ApproxEq(outGk[0], 0.f, 1e-6f),
              "Loader sigmoid handles large negative logits without NaN");

        // NaN / Inf input rejection.
        std::array<float, 3> nanIn{{std::numeric_limits<float>::quiet_NaN(), 0.f, 0.f}};
        Check(!model.ForwardHead(0u, nanIn, outOf, scratch), "Loader rejects NaN input");
        std::array<float, 3> infIn{{0.f, std::numeric_limits<float>::infinity(), 0.f}};
        Check(!model.ForwardHead(1u, infIn, outGk), "Loader rejects Inf input");
        Check(!model.ForwardHead(0u, normIn, outOf, {}), "Loader rejects undersized scratch");

        // 2. calibrated=false metadata exposure + bRequireCalibrated gate.
        const std::string uncalSchema = BuildValidSchemaJson(sha, expectedHash, false);
        Check(model.LoadFromMemory(uncalSchema, weights, sha, expectedHash, {}, &err),
              "Loader accepts uncalibrated model when gate off");
        Check(!model.IsCalibrated() && !model.Schema().bCalibrated,
              "Loader exposes calibrated=false metadata");
        FLoadOptions reqCal{};
        reqCal.bRequireCalibrated = true;
        Check(!model.LoadFromMemory(uncalSchema, weights, sha, expectedHash, reqCal, &err),
              "Loader rejects calibrated=false when bRequireCalibrated=true");

        // 3. Disk roundtrip via LoadFromDirectory (portable temp_directory_path).
        const std::filesystem::path dir = std::filesystem::temp_directory_path() / "yf_policy_loader_test";
        std::filesystem::remove_all(dir);
        Check(std::filesystem::create_directories(dir), "Create temp dir for bundle roundtrip");
        {
            std::ofstream fSchema(dir / "schema.json", std::ios::binary);
            fSchema.write(schema.data(), static_cast<std::streamsize>(schema.size()));
            std::ofstream fWeights(dir / "weights.bin", std::ios::binary);
            fWeights.write(reinterpret_cast<const char*>(weights.data()),
                           static_cast<std::streamsize>(weights.size()));
            std::ofstream fSha(dir / "weights.sha256", std::ios::binary);
            fSha << sha << "  weights.bin\n";
        }
        Check(model.LoadFromDirectory(dir.string(), expectedHash, reqCal, &err),
              ("LoadFromDirectory failed: " + err).c_str());

        // Disk roundtrip + TensorData/GetLayerWeightsView + locale-independent ParseFloat.
        {
            const std::string savedLocale = std::setlocale(LC_NUMERIC, nullptr) ? std::setlocale(LC_NUMERIC, nullptr) : "C";
            // If a comma-decimal locale is installed on the host, verify ParseFloat still parses JSON '.' strictly.
            const char* setRes = std::setlocale(LC_NUMERIC, "de_DE.UTF-8");
            if (setRes != nullptr)
            {
                FPolicyModel locModel;
                Check(locModel.LoadFromMemory(schema, weights, sha, expectedHash, reqCal, &err),
                      ("Locale-independent ParseFloat failed: " + err).c_str());
                Check(ApproxEq(locModel.Schema().NormMean[1], -0.5f), "Locale-independent norm_mean");
                std::setlocale(LC_NUMERIC, savedLocale.c_str());
            }
            FLayerWeightsView lv0{};
            FLayerWeightsView lv1{};
            Check(model.GetLayerWeightsView(0u, 0u, lv0) && lv0.InputDim == 3u && lv0.OutputDim == 2u &&
                  lv0.Weights.size() == 6u && lv0.Biases.size() == 2u && lv0.Activation == EActivation::Relu,
                  "GetLayerWeightsView outfield layer0");
            Check(model.GetLayerWeightsView(0u, 1u, lv1) && lv1.InputDim == 2u && lv1.OutputDim == 2u &&
                  ApproxEq(lv1.Biases[1], 0.1f),
                  "GetLayerWeightsView outfield layer1");
            Check(!model.GetLayerWeightsView(0u, 2u, lv1), "GetLayerWeightsView rejects out-of-range layer");
            Check(model.TensorData(0u).size() == 6u && model.TensorData(999u).empty(),
                  "TensorData bounds check");
            Check(ApproxEq(ApplyActivation(-2.0f, EActivation::Relu), 0.f) &&
                  ApproxEq(ApplyActivation(0.f, EActivation::Sigmoid), 0.5f),
                  "Public ApplyActivation helper");
        }

        // Uppercase SHA-256 accepted cleanly via case-insensitive normalization.
        std::string shaUpper = sha;
        for (char& ch : shaUpper)
        {
            if (ch >= 'a' && ch <= 'f') { ch = static_cast<char>(ch - ('a' - 'A')); }
        }
        Check(model.LoadFromMemory(BuildValidSchemaJson(shaUpper, expectedHash), weights, shaUpper, expectedHash, reqCal, &err),
              "Loader accepts uppercase SHA-256 hex");

        // 4. Negative tests.
        {
            // Bad magic.
            std::vector<uint8_t> badMagic = weights;
            badMagic[0] = 'X';
            const std::string badMagicSha = Sha256Hex(badMagic);
            const std::string badMagicSchema = BuildValidSchemaJson(badMagicSha, expectedHash);
            Check(!model.LoadFromMemory(badMagicSchema, badMagic, badMagicSha, expectedHash, {}, &err),
                  "Loader rejects bad magic");
            Check(!model.IsLoaded(), "Loader clears state on failure");
        }
        {
            // Bad endian.
            std::vector<uint8_t> badEndian = BuildYfmw(tensors, 1u, 0x04030201u);
            const std::string badEndianSha = Sha256Hex(badEndian);
            const std::string badEndianSchema = BuildValidSchemaJson(badEndianSha, expectedHash);
            Check(!model.LoadFromMemory(badEndianSchema, badEndian, badEndianSha, expectedHash, {}, &err),
                  "Loader rejects bad endian");
        }
        {
            // Tampered SHA-256 (vs weights.sha256 AND vs schema.json).
            std::vector<uint8_t> tampered = weights;
            tampered.back() ^= 0x01u;
            Check(!model.LoadFromMemory(schema, tampered, sha, expectedHash, {}, &err),
                  "Loader rejects tampered weights vs SHA-256");
            const std::string tamperedSha = Sha256Hex(tampered);
            Check(!model.LoadFromMemory(schema, tampered, tamperedSha, expectedHash, {}, &err),
                  "Loader rejects mismatch vs schema.json weights_sha256");
        }
        {
            // Wrong expected schema hash.
            Check(!model.LoadFromMemory(schema, weights, sha, expectedHash ^ 1ull, {}, &err),
                  "Loader rejects wrong schema hash");
        }
        {
            // NaN weight inside tensor payload.
            auto nanTensors = tensors;
            nanTensors[0].Data[0] = std::numeric_limits<float>::quiet_NaN();
            const std::vector<uint8_t> nanWeights = BuildYfmw(nanTensors);
            const std::string nanSha = Sha256Hex(nanWeights);
            const std::string nanSchema = BuildValidSchemaJson(nanSha, expectedHash);
            Check(!model.LoadFromMemory(nanSchema, nanWeights, nanSha, expectedHash, {}, &err),
                  "Loader rejects NaN weight");
        }
        {
            // Truncated file.
            std::vector<uint8_t> trunc(weights.begin(), weights.end() - 5);
            const std::string truncSha = Sha256Hex(trunc);
            const std::string truncSchema = BuildValidSchemaJson(truncSha, expectedHash);
            Check(!model.LoadFromMemory(truncSchema, trunc, truncSha, expectedHash, {}, &err),
                  "Loader rejects truncated file");
        }
        {
            // Oversized dimension product overflow.
            std::vector<uint8_t> ovf;
            ovf.push_back('Y');
            ovf.push_back('F');
            ovf.push_back('M');
            ovf.push_back('W');
            AppendU32LE(ovf, 1u);
            AppendU32LE(ovf, 0x01020304u);
            AppendU32LE(ovf, 1u);
            AppendU32LE(ovf, 1u); // name_len=1
            ovf.push_back('t');
            AppendU32LE(ovf, 0x10000000u);
            AppendU32LE(ovf, 0x10000000u);
            AppendU32LE(ovf, 0x10u);
            AppendU32LE(ovf, 1u);
            AppendU64LE(ovf, 52u);
            AppendU64LE(ovf, 0u);
            const std::string ovfSha = Sha256Hex(ovf);
            const std::string ovfSchema = BuildValidSchemaJson(ovfSha, expectedHash);
            Check(!model.LoadFromMemory(ovfSchema, ovf, ovfSha, expectedHash, {}, &err),
                  "Loader rejects oversized dimension overflow");
        }
        {
            // Malformed JSON variants.
            Check(!model.LoadFromMemory("{bad json", weights, sha, expectedHash, {}, &err),
                  "Loader rejects malformed JSON syntax");
            std::string trailingComma = schema;
            const size_t pos = trailingComma.rfind("]\n}");
            Check(pos != std::string::npos, "Locate end of schema JSON");
            trailingComma.insert(pos + 1u, ",");
            Check(!model.LoadFromMemory(trailingComma, weights, sha, expectedHash, {}, &err),
                  "Loader rejects trailing comma JSON");
        }
        {
            // Overlapping tensor payload rejected.
            std::vector<uint8_t> overlap = weights;
            // Overwrite second tensor byte_offset to match first tensor byte_offset.
            const size_t firstOffsetPos = 16u + 4u + tensors[0].Name.size() + 16u;
            const size_t secondOffsetPos = firstOffsetPos + 16u + 4u + tensors[1].Name.size() + 16u;
            std::memcpy(overlap.data() + secondOffsetPos, overlap.data() + firstOffsetPos, 8u);
            const std::string ovSha = Sha256Hex(overlap);
            const std::string ovSchema = BuildValidSchemaJson(ovSha, expectedHash);
            Check(!model.LoadFromMemory(ovSchema, overlap, ovSha, expectedHash, {}, &err),
                  "Loader rejects overlapping tensor offsets");
        }

        {
            // Non-4-byte aligned tensor offset rejected.
            std::vector<uint8_t> unaligned = weights;
            const size_t firstOffsetPos = 16u + 4u + tensors[0].Name.size() + 16u;
            uint64_t badOff = 0u;
            std::memcpy(&badOff, unaligned.data() + firstOffsetPos, 8u);
            badOff += 1u;
            std::memcpy(unaligned.data() + firstOffsetPos, &badOff, 8u);
            const std::string uaSha = Sha256Hex(unaligned);
            const std::string uaSchema = BuildValidSchemaJson(uaSha, expectedHash);
            Check(!model.LoadFromMemory(uaSchema, unaligned, uaSha, expectedHash, {}, &err),
                  "Loader rejects non-4-byte aligned byte_offset");
        }
        {
            // Zero norm_std rejected.
            std::string zeroStd = schema;
            const size_t pos = zeroStd.find("0.5, 4.0");
            Check(pos != std::string::npos, "Locate norm_std");
            zeroStd.replace(pos, 8u, "0.0, 4.0");
            Check(!model.LoadFromMemory(zeroStd, weights, sha, expectedHash, {}, &err),
                  "Loader rejects norm_std == 0");
        }
        {
            // Duplicate JSON key rejected.
            std::string dupKey = schema;
            const size_t pos = dupKey.find("\"version\": 1,");
            Check(pos != std::string::npos, "Locate version key");
            dupKey.insert(pos, "\"version\": 1, ");
            Check(!model.LoadFromMemory(dupKey, weights, sha, expectedHash, {}, &err),
                  "Loader rejects duplicate JSON key");
        }
        {
            // More than 2 MLP layers rejected.
            std::string threeLayers = schema;
            const std::string needle = "{\"weight\": \"gk.w0\", \"bias\": \"gk.b0\", \"input_dim\": 3, \"output_dim\": 1, \"activation\": \"sigmoid\"}";
            const size_t pos = threeLayers.find(needle);
            Check(pos != std::string::npos, "Locate keeper layer");
            const std::string repl =
                "{\"weight\": \"gk.w0\", \"bias\": \"gk.b0\", \"input_dim\": 3, \"output_dim\": 1, \"activation\": \"relu\"}, "
                "{\"weight\": \"gk.w0\", \"bias\": \"gk.b0\", \"input_dim\": 1, \"output_dim\": 1, \"activation\": \"relu\"}, "
                "{\"weight\": \"gk.w0\", \"bias\": \"gk.b0\", \"input_dim\": 1, \"output_dim\": 1, \"activation\": \"sigmoid\"}";
            threeLayers.replace(pos, needle.size(), repl);
            Check(!model.LoadFromMemory(threeLayers, weights, sha, expectedHash, {}, &err),
                  "Loader rejects >2 MLP layers");
        }

        // Clean up temp test bundle dir.
        std::filesystem::remove_all(dir);
    }
} // namespace

int main()
{
    TestAutoMatchReference();
    TestProductionRanker();
    TestSha256AndFnv();
    TestModelLoaderRoundtripAndNegatives();
    std::printf("PASS: tests_policy_core (%d checks, 0 failed)\n", gTestsRun);
    return 0;
}
