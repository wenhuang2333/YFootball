#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>

// Standalone C++20 reference ranker from implementation spec §10.
// Zero UE, Python, ONNX, RNG, or heap allocation dependencies.
namespace AutoMatch
{
    struct Candidate
    {
        uint32_t id = 0;       // Stable only within this decision's candidate list.
        bool legal = false;
        float execute = 0.f;      // P(success | observation, attributes), [0,1].
        float valueSuccess = 0.f; // Expected net-goal value after success, [-1,1].
        float valueFailure = 0.f; // Expected net-goal value after failure, [-1,1].
        float fatigueCost = 0.f;  // Normalized stamina consumed, [0,1].
        float foulRisk = 0.f;     // Probability of foul/offside (action dependent), [0,1].
        float coachBias = 0.f;    // Bounded net-goal utility, [-0.02,0.02].
    };

    struct Weights
    {
        float fatigue = 0.01f;
        float rule = 0.04f;
    };

    struct Choice
    {
        uint32_t id = 0;
        float score = 0.f;
    };

    inline bool Valid(const Candidate& c)
    {
        const auto bounded = [](float v, float lo, float hi)
        {
            return std::isfinite(v) && v >= lo && v <= hi;
        };
        return c.legal &&
            bounded(c.execute, 0.f, 1.f) &&
            bounded(c.valueSuccess, -1.f, 1.f) &&
            bounded(c.valueFailure, -1.f, 1.f) &&
            bounded(c.fatigueCost, 0.f, 1.f) &&
            bounded(c.foulRisk, 0.f, 1.f) &&
            bounded(c.coachBias, -0.02f, 0.02f);
    }

    inline std::optional<Choice> Rank(std::span<const Candidate> candidates,
                                      float currentValue,
                                      Weights w = {})
    {
        if (!std::isfinite(currentValue) || currentValue < -1.f || currentValue > 1.f ||
            !std::isfinite(w.fatigue) || !std::isfinite(w.rule) ||
            w.fatigue < 0.f || w.rule < 0.f)
        {
            return std::nullopt;
        }
        std::optional<Choice> best;
        for (const auto& c : candidates)
        {
            if (!Valid(c))
            {
                continue;
            }
            const float next = c.execute * c.valueSuccess +
                               (1.f - c.execute) * c.valueFailure;
            const float score = next - currentValue - w.fatigue * c.fatigueCost -
                                w.rule * c.foulRisk + c.coachBias;
            if (!std::isfinite(score))
            {
                continue;
            }
            if (!best || score > best->score + 1e-7f ||
                (std::fabs(score - best->score) <= 1e-7f && c.id < best->id))
            {
                best = Choice{c.id, score};
            }
        }
        return best; // nullopt means call legacy decision path.
    }
} // namespace AutoMatch

// Production S2 ranking extensions (zero heap allocation, zero RNG, zero UE deps).
namespace YSim::PolicyRanker
{
    constexpr float kCoachBiasLimit = 0.02f;
    constexpr float kTieEpsilon = 1e-7f;
    constexpr float kDiscountTauSec = 6.0f;
    constexpr float kBack23mDistance = 23.0f;

    struct FCandidateEval
    {
        uint32_t Id = 0;
        bool bLegal = false;
        bool bIsEmergencyFallback = false;
        float ExecuteProb = 0.f;          // Calibrated p_a in [0, 1]
        float ValueSuccess = 0.f;         // V(s_a^+) in [-1, 1]
        float ValueFailure = 0.f;         // V(s_a^-) in [-1, 1]
        float FatigueCost = 0.f;          // Normalized delta E_a in [0, 1]
        float FoulRisk = 0.f;             // P(foul) in [0, 1]
        float OffsideRisk = 0.f;          // P(offside) in [0, 1]
        float CoachBias = 0.f;            // Strictly in [-0.02, 0.02]; out-of-range rejected
        float ConcedeProb4s = 0.f;        // P(concede within 4s | failure) in [0, 1]
        float OwnGoalDistM = 100.f;       // Distance from ball to own goal in meters (>= 0)
        float LegacyScore = 0.f;          // Legacy ReadPlay score for Q_mix blending
        float VisitConfidence = 1.f;      // Sample coverage confidence in [0, 1]
        float BrierRatio = 0.f;           // Calibration error ratio (>= 0; >= 1 forces c = 0)
        float StepDtSec = 0.f;            // Physical simulated seconds to continuation (>= 0)
        float ImmediateReward = 0.f;      // r(s,a) used when bHasContinuation is true
        float ContinuationBestQ1 = 0.f;   // max_b Q_1(s_a^+, b) when bHasContinuation is true
        bool bHasContinuation = false;
    };

    struct FRankWeights
    {
        float Fatigue = 0.01f;            // lambda_E (>= 0)
        float Foul = 0.04f;               // lambda_R (>= 0)
        float Offside = 0.04f;            // lambda_O (>= 0)
        float Back23mThreshold = 0.06f;   // Risk threshold in [0, 1]
        float Back23mWeight = 0.50f;      // Penalty slope (>= 0)
        float CMax = 0.0f;                // Max blend factor in [0, 1] (default 0 until calibrated)
        float LegacyScoreMean = 0.0f;     // Offline mean for Z(Q_legacy)
        float LegacyScoreStd = 1.0f;      // Offline std for Z(Q_legacy) (> 0)
        float LearnedQMean = 0.0f;        // Optional learned Q alignment mean
        float LearnedQStd = 1.0f;         // Optional learned Q alignment std (> 0)
    };

    struct FActionValueBreakdown
    {
        uint32_t Id = 0;
        bool bValid = false;
        bool bBack23mPenaltyApplied = false;
        bool bUsedContinuation = false;
        float ExpectedNextValue = 0.f;
        float DeltaValue = 0.f;
        float FatiguePenalty = 0.f;
        float FoulPenalty = 0.f;
        float OffsidePenalty = 0.f;
        float Back23mPenalty = 0.f;
        float CoachBias = 0.f;
        float Q1 = 0.f;
        float DiscountGamma = 1.f;
        float Q2 = 0.f;
        float LegacyZ = 0.f;
        float BlendC = 0.f;
        float QMix = 0.f;
    };

    struct FRankChoice
    {
        uint32_t Id = 0;
        float Score = 0.f;
        FActionValueBreakdown Breakdown{};
    };

    inline bool IsBounded(float value, float lo, float hi)
    {
        return std::isfinite(value) && value >= lo && value <= hi;
    }

    inline float ClampCoachBias(float rawBias)
    {
        if (!std::isfinite(rawBias))
        {
            return 0.f;
        }
        return std::clamp(rawBias, -kCoachBiasLimit, kCoachBiasLimit);
    }

    // Physical-time continuation discount exp(-dt / 6.0s).
    inline float DiscountFactor(float dtSec)
    {
        if (!std::isfinite(dtSec) || dtSec < 0.f)
        {
            return std::numeric_limits<float>::quiet_NaN();
        }
        return std::exp(-dtSec / kDiscountTauSec);
    }

    inline bool ValidWeights(const FRankWeights& weights)
    {
        return std::isfinite(weights.Fatigue) && weights.Fatigue >= 0.f &&
            std::isfinite(weights.Foul) && weights.Foul >= 0.f &&
            std::isfinite(weights.Offside) && weights.Offside >= 0.f &&
            IsBounded(weights.Back23mThreshold, 0.f, 1.f) &&
            std::isfinite(weights.Back23mWeight) && weights.Back23mWeight >= 0.f &&
            IsBounded(weights.CMax, 0.f, 1.f) &&
            std::isfinite(weights.LegacyScoreMean) &&
            std::isfinite(weights.LegacyScoreStd) && weights.LegacyScoreStd > 0.f &&
            std::isfinite(weights.LearnedQMean) &&
            std::isfinite(weights.LearnedQStd) && weights.LearnedQStd > 0.f;
    }

    // Strict validation: rejects out-of-range CoachBias instead of silently clamping it.
    inline bool ValidEval(const FCandidateEval& candidate)
    {
        if (!candidate.bLegal)
        {
            return false;
        }
        if (!IsBounded(candidate.ExecuteProb, 0.f, 1.f) ||
            !IsBounded(candidate.ValueSuccess, -1.f, 1.f) ||
            !IsBounded(candidate.ValueFailure, -1.f, 1.f) ||
            !IsBounded(candidate.FatigueCost, 0.f, 1.f) ||
            !IsBounded(candidate.FoulRisk, 0.f, 1.f) ||
            !IsBounded(candidate.OffsideRisk, 0.f, 1.f) ||
            !IsBounded(candidate.CoachBias, -kCoachBiasLimit, kCoachBiasLimit) ||
            !IsBounded(candidate.ConcedeProb4s, 0.f, 1.f) ||
            !std::isfinite(candidate.OwnGoalDistM) || candidate.OwnGoalDistM < 0.f ||
            !std::isfinite(candidate.LegacyScore) ||
            !IsBounded(candidate.VisitConfidence, 0.f, 1.f) ||
            !std::isfinite(candidate.BrierRatio) || candidate.BrierRatio < 0.f ||
            !std::isfinite(candidate.StepDtSec) || candidate.StepDtSec < 0.f)
        {
            return false;
        }
        if (candidate.bHasContinuation &&
            (!std::isfinite(candidate.ImmediateReward) ||
             !std::isfinite(candidate.ContinuationBestQ1)))
        {
            return false;
        }
        return true;
    }

    // Non-negative penalty magnitude when ball is within 23m of own goal and 4s risk exceeds threshold.
    inline float ComputeBack23mPenalty(float ownGoalDistM,
                                       float concedeProb4s,
                                       const FRankWeights& weights)
    {
        if (!std::isfinite(ownGoalDistM) || ownGoalDistM < 0.f ||
            !IsBounded(concedeProb4s, 0.f, 1.f) ||
            !IsBounded(weights.Back23mThreshold, 0.f, 1.f) ||
            !std::isfinite(weights.Back23mWeight) || weights.Back23mWeight < 0.f)
        {
            return std::numeric_limits<float>::quiet_NaN();
        }
        if (ownGoalDistM <= kBack23mDistance && concedeProb4s > weights.Back23mThreshold)
        {
            return weights.Back23mWeight * (concedeProb4s - weights.Back23mThreshold);
        }
        return 0.f;
    }

    // Penalizes score without removing or marking a legal high-ball exit illegal.
    inline float ApplyBack23mPenalty(float baseScore,
                                     float ownGoalDistM,
                                     float concedeProb4s,
                                     const FRankWeights& weights,
                                     bool* outApplied = nullptr)
    {
        const float penalty = ComputeBack23mPenalty(ownGoalDistM, concedeProb4s, weights);
        if (outApplied != nullptr)
        {
            *outApplied = std::isfinite(penalty) && penalty > 0.f;
        }
        if (!std::isfinite(baseScore) || !std::isfinite(penalty))
        {
            return std::numeric_limits<float>::quiet_NaN();
        }
        return baseScore - penalty;
    }

    // Q_2(s,a) = r(s,a) + exp(-dt / 6s) * [p_a * max_b Q_1(s_a^+, b) + (1 - p_a) * V(s_a^-)].
    inline float ComputeQ2(float immediateReward,
                           float dtSec,
                           float executeProb,
                           float bestNextQ1,
                           float valueFailure)
    {
        if (!std::isfinite(immediateReward) ||
            !IsBounded(executeProb, 0.f, 1.f) ||
            !std::isfinite(bestNextQ1) ||
            !IsBounded(valueFailure, -1.f, 1.f))
        {
            return std::numeric_limits<float>::quiet_NaN();
        }
        const float gamma = DiscountFactor(dtSec);
        if (!std::isfinite(gamma))
        {
            return std::numeric_limits<float>::quiet_NaN();
        }
        return immediateReward +
               gamma * (executeProb * bestNextQ1 + (1.f - executeProb) * valueFailure);
    }

    inline float ComputeBlendWeight(float visitConfidence,
                                    float brierRatio,
                                    const FRankWeights& weights)
    {
        if (!IsBounded(visitConfidence, 0.f, 1.f) ||
            !std::isfinite(brierRatio) || brierRatio < 0.f ||
            !IsBounded(weights.CMax, 0.f, 1.f) ||
            weights.CMax <= 0.f)
        {
            return 0.f;
        }
        const float raw = weights.CMax * visitConfidence * (1.f - brierRatio);
        return std::clamp(raw, 0.f, weights.CMax);
    }

    // Q_mix(s,a) = (1 - c) * Z(Q_legacy) + c * Z_align(Q_learned).
    inline float ComputeQMix(float legacyScore,
                             float learnedQ,
                             float visitConfidence,
                             float brierRatio,
                             const FRankWeights& weights,
                             float* outLegacyZ = nullptr,
                             float* outBlendC = nullptr)
    {
        if (!std::isfinite(legacyScore) || !std::isfinite(learnedQ) ||
            !ValidWeights(weights) ||
            !IsBounded(visitConfidence, 0.f, 1.f) ||
            !std::isfinite(brierRatio) || brierRatio < 0.f)
        {
            if (outLegacyZ != nullptr)
            {
                *outLegacyZ = std::numeric_limits<float>::quiet_NaN();
            }
            if (outBlendC != nullptr)
            {
                *outBlendC = 0.f;
            }
            return std::numeric_limits<float>::quiet_NaN();
        }
        const float legacyZ = (legacyScore - weights.LegacyScoreMean) / weights.LegacyScoreStd;
        const float learnedNorm = (learnedQ - weights.LearnedQMean) / weights.LearnedQStd;
        const float blendC = ComputeBlendWeight(visitConfidence, brierRatio, weights);
        const float qMix = (1.f - blendC) * legacyZ + blendC * learnedNorm;
        if (outLegacyZ != nullptr)
        {
            *outLegacyZ = legacyZ;
        }
        if (outBlendC != nullptr)
        {
            *outBlendC = blendC;
        }
        return qMix;
    }

    inline bool ComputeQ1(const FCandidateEval& candidate,
                          float currentValue,
                          const FRankWeights& weights,
                          FActionValueBreakdown& outBreakdown)
    {
        outBreakdown = FActionValueBreakdown{};
        outBreakdown.Id = candidate.Id;
        if (!IsBounded(currentValue, -1.f, 1.f) ||
            !ValidWeights(weights) ||
            !ValidEval(candidate))
        {
            return false;
        }
        const float expectedNext = candidate.ExecuteProb * candidate.ValueSuccess +
                                   (1.f - candidate.ExecuteProb) * candidate.ValueFailure;
        const float deltaV = expectedNext - currentValue;
        const float fatiguePen = weights.Fatigue * candidate.FatigueCost;
        const float foulPen = weights.Foul * candidate.FoulRisk;
        const float offsidePen = weights.Offside * candidate.OffsideRisk;
        const float baseQ1 = deltaV - fatiguePen - foulPen - offsidePen + candidate.CoachBias;
        bool backApplied = false;
        const float q1 = ApplyBack23mPenalty(
            baseQ1, candidate.OwnGoalDistM, candidate.ConcedeProb4s, weights, &backApplied);
        const float backPen = baseQ1 - q1;
        const float gamma = DiscountFactor(candidate.StepDtSec);

        if (!std::isfinite(expectedNext) || !std::isfinite(deltaV) ||
            !std::isfinite(q1) || !std::isfinite(backPen) || !std::isfinite(gamma))
        {
            return false;
        }

        float q2 = q1;
        if (candidate.bHasContinuation)
        {
            q2 = ComputeQ2(candidate.ImmediateReward,
                           candidate.StepDtSec,
                           candidate.ExecuteProb,
                           candidate.ContinuationBestQ1,
                           candidate.ValueFailure);
            if (!std::isfinite(q2))
            {
                return false;
            }
        }

        outBreakdown.bValid = true;
        outBreakdown.bBack23mPenaltyApplied = backApplied;
        outBreakdown.bUsedContinuation = candidate.bHasContinuation;
        outBreakdown.ExpectedNextValue = expectedNext;
        outBreakdown.DeltaValue = deltaV;
        outBreakdown.FatiguePenalty = fatiguePen;
        outBreakdown.FoulPenalty = foulPen;
        outBreakdown.OffsidePenalty = offsidePen;
        outBreakdown.Back23mPenalty = backPen;
        outBreakdown.CoachBias = candidate.CoachBias;
        outBreakdown.Q1 = q1;
        outBreakdown.DiscountGamma = gamma;
        outBreakdown.Q2 = q2;
        return true;
    }

    // Ranks a candidate batch deterministically using tie-break epsilon 1e-7f and smallest Id.
    // Returns std::nullopt when inputs/weights are invalid or no legal finite candidate exists.
    inline std::optional<FRankChoice> RankBatch(std::span<const FCandidateEval> candidates,
                                                float currentValue,
                                                const FRankWeights& weights = {},
                                                std::span<FActionValueBreakdown> outBreakdowns = {},
                                                bool bUseQ2IfAvailable = false)
    {
        const size_t breakdownCount = std::min(candidates.size(), outBreakdowns.size());
        for (size_t i = 0; i < breakdownCount; ++i)
        {
            outBreakdowns[i] = FActionValueBreakdown{};
            outBreakdowns[i].Id = candidates[i].Id;
        }
        if (!IsBounded(currentValue, -1.f, 1.f) || !ValidWeights(weights))
        {
            return std::nullopt;
        }

        std::optional<FRankChoice> best;
        for (size_t i = 0; i < candidates.size(); ++i)
        {
            const FCandidateEval& candidate = candidates[i];
            FActionValueBreakdown bd{};
            if (!ComputeQ1(candidate, currentValue, weights, bd))
            {
                continue;
            }
            const float learnedQ = (bUseQ2IfAvailable && bd.bUsedContinuation) ? bd.Q2 : bd.Q1;
            float legacyZ = 0.f;
            float blendC = 0.f;
            const float qMix = ComputeQMix(candidate.LegacyScore,
                                           learnedQ,
                                           candidate.VisitConfidence,
                                           candidate.BrierRatio,
                                           weights,
                                           &legacyZ,
                                           &blendC);
            if (!std::isfinite(qMix))
            {
                continue;
            }
            bd.LegacyZ = legacyZ;
            bd.BlendC = blendC;
            bd.QMix = qMix;
            if (i < outBreakdowns.size())
            {
                outBreakdowns[i] = bd;
            }

            if (!best || qMix > best->Score + kTieEpsilon ||
                (std::fabs(qMix - best->Score) <= kTieEpsilon && candidate.Id < best->Id))
            {
                best = FRankChoice{candidate.Id, qMix, bd};
            }
        }
        return best;
    }
} // namespace YSim::PolicyRanker
