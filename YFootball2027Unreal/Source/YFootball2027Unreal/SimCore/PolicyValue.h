#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

#include "SimCore/Pitch.h"
#include "SimCore/PolicyInterface.h"
#include "SimCore/PolicyModelLoader.h"
#include "SimCore/PolicyRanker.h"

// S2 Analytic Value Proxy, Calibrated P_execute Buckets, Top-K Q_2 Lookahead,
// and zero-allocation IPolicy adapters (FAnalyticValuePolicy, FHybridModelPolicy).
// Flat header + .inl in SimCore/ (zero .cpp, zero UE/Python/ONNX deps, zero RNG).
namespace YSim::PolicyValue
{
    constexpr std::size_t kXTGridX = 16u;
    constexpr std::size_t kXTGridY = 12u;
    constexpr std::size_t kActionFamilyCount = 7u;
    constexpr std::size_t kDistBins = 4u;
    constexpr std::size_t kPressureBins = 3u;
    constexpr std::size_t kWeatherBins = 3u;
    constexpr std::size_t kHybridInputDim = ObservationFeatureDimV1 + CandidateFeatureDimV1; // 727
    constexpr std::size_t kHybridMaxScratch = 256u;

    // Symmetric 16x12 half-pitch Expected Threat grid in canonical attacking frame:
    // x: -PitchHalfX (own goal, col 0) -> +PitchHalfX (opp goal, col 15)
    // y: -PitchHalfY (row 0) <-> +PitchHalfY (row 11), strictly symmetric about y = 0.
    extern const std::array<std::array<float, kXTGridY>, kXTGridX>& GetSymmetricXTGrid() noexcept;

    inline float SampleXT(float canonicalX, float canonicalY) noexcept;

    // Fixed-size Beta-smoothed calibration table: 7 families x 4 dist x 3 pressure x 3 weather.
    struct FCalibBucket
    {
        uint32_t Successes = 0u;
        uint32_t Attempts = 0u;
    };

    struct FCalibrationTable
    {
        std::array<
            std::array<
                std::array<
                    std::array<FCalibBucket, kWeatherBins>,
                    kPressureBins>,
                kDistBins>,
            kActionFamilyCount> Buckets{};
        float OverallBrier = 0.25f;
        float BaselineBrier = 0.25f;
        bool bCalibrated = false;

        void Reset() noexcept
        {
            Buckets = {};
            OverallBrier = 0.25f;
            BaselineBrier = 0.25f;
            bCalibrated = false;
        }

        void AddSample(EActionFamilyV1 family,
                       std::size_t distBin,
                       std::size_t pressureBin,
                       std::size_t weatherBin,
                       bool bSuccess) noexcept
        {
            const std::size_t fi = static_cast<std::size_t>(family);
            if (fi >= kActionFamilyCount || distBin >= kDistBins ||
                pressureBin >= kPressureBins || weatherBin >= kWeatherBins)
            {
                return;
            }
            FCalibBucket& b = Buckets[fi][distBin][pressureBin][weatherBin];
            ++b.Attempts;
            if (bSuccess)
            {
                ++b.Successes;
            }
        }
    };

    struct FAnalyticValueConfig
    {
        PolicyRanker::FRankWeights RankWeights{}; // CMax defaults to 0.0f until calibrated!
        float EtaPV = 0.35f;                      // Weight on DeltaPV(s) inside V_0(s)
        float AlphaWDL = 0.0f;                    // Blend with signed WDL value [0..1]; default 0 = pure goal diff
        bool bScaleAlphaByTime = false;           // Optional late-match ramp of AlphaWDL
        uint32_t TopK = 6u;                       // 1-step Q_2 lookahead width (always keeps >=1 Clear/Protect)
        bool bEnableQ2 = true;                    // Enable finite 1-step continuation lookahead
        float CoachBiasDefault = 0.0f;            // Bounded [-0.02, 0.02]
        const FCalibrationTable* Calibration = nullptr; // Non-owning optional bucket table
    };

    struct FHybridPolicyConfig
    {
        FAnalyticValueConfig Analytic{};
        std::string_view OutfieldHeadName = "outfield";
        std::string_view KeeperHeadName = "keeper";
        float ModelProbWeight = 0.50f;            // Blend weight between model sigmoid(logit) and analytic p_a
        float LearnedLogitScale = 1.0f;           // Temperature/scale on raw head logit
        uint32_t MaxModelEvalCandidates = 8u;     // Top-K cap for MLP forward (0 = all); always keeps >=1 Clear/Protect
        bool bRequireCalibrated = true;           // Reject uncalibrated model bundles by default
    };

    // Pure analytic helpers (strictly read FObservationV1; NEVER read HomeShareHeuristic or hidden state).
    inline float ComputePlayerReachTime(const FPlayerObsV1& player,
                                        float targetX,
                                        float targetY,
                                        float water,
                                        float looseSnow) noexcept;
    inline float ComputeReachTimeDiff(const FObservationV1& obs,
                                      float targetX,
                                      float targetY) noexcept;
    inline float ComputeBestShotXG(const FObservationV1& obs,
                                   int32_t teamSide) noexcept;
    inline float ComputeDeltaPV(const FObservationV1& obs) noexcept;
    inline float ComputeWDLProbProxy(const FObservationV1& obs, float vGoal) noexcept;
    inline float ComputeAnalyticValueV0(const FObservationV1& obs,
                                        const FAnalyticValueConfig& cfg = {}) noexcept;

    inline std::size_t BucketDistance(float distM) noexcept;
    inline std::size_t BucketPressure(float pressure) noexcept;
    inline std::size_t BucketWeather(float water, float looseSnow) noexcept;

    inline float EstimateExecuteProbAnalytic(const FObservationV1& obs,
                                             const FPolicyCandidateView& cand) noexcept;
    inline float EstimateExecuteProb(const FObservationV1& obs,
                                     const FPolicyCandidateView& cand,
                                     const FAnalyticValueConfig& cfg,
                                     float* outVisitConf = nullptr,
                                     float* outBrierRatio = nullptr) noexcept;
    inline float EstimateConcedeProb4s(const FObservationV1& obs,
                                       const FPolicyCandidateView& cand) noexcept;
    inline float EstimateFatigueCost(const FObservationV1& obs,
                                     const FPolicyCandidateView& cand) noexcept;
    inline float EstimateFoulRisk(const FObservationV1& obs,
                                  const FPolicyCandidateView& cand) noexcept;
    inline float EstimateOffsideRisk(const FObservationV1& obs,
                                     const FPolicyCandidateView& cand) noexcept;

    // Shared evaluation pipeline (stack-only, zero heap alloc, zero RNG).
    inline bool EvaluateCandidates(const FObservationV1& obs,
                                   const FPolicyCandidateView* candidates,
                                   std::size_t count,
                                   const FAnalyticValueConfig& cfg,
                                   std::span<const float> overrideExecProbs,
                                   std::span<PolicyRanker::FCandidateEval> outEvals,
                                   float& outCurrentV0) noexcept;

    // Pure analytic IPolicy implementation (V_0 + p_a + Top-K Q_2 + PolicyRanker).
    class FAnalyticValuePolicy final : public IPolicy
    {
    public:
        explicit FAnalyticValuePolicy(const FAnalyticValueConfig& cfg = {}) noexcept
            : Config_(cfg), PolicyHash_(ComputeConfigHash(cfg))
        {
        }

        const FAnalyticValueConfig& Config() const noexcept { return Config_; }

        uint64_t PolicyHash() const override { return PolicyHash_; }
        uint64_t ExpectedSchemaHash() const override { return ObservationSchemaV1Hash; }

        bool Choose(const FObservationV1& obs,
                    const FPolicyCandidateView* candidates,
                    std::size_t count,
                    FPolicyProposal& out) const override;

        static uint64_t ComputeConfigHash(const FAnalyticValueConfig& cfg) noexcept;

    private:
        FAnalyticValueConfig Config_{};
        uint64_t PolicyHash_ = 0u;
    };

    // Hybrid IPolicy adapter wrapping PolicyModelLoader::FPolicyModel.
    // Enforces exact head input_dim == 727 (707 normalized obs + 20 raw candidate features).
    class FHybridModelPolicy final : public IPolicy
    {
    public:
        FHybridModelPolicy(const PolicyModelLoader::FPolicyModel* model,
                           const FHybridPolicyConfig& cfg = {}) noexcept;

        bool IsValid() const noexcept { return bValid_; }
        const char* ValidationError() const noexcept { return ValidationError_; }
        int32_t OutfieldHeadIndex() const noexcept { return OutfieldHeadIdx_; }
        int32_t KeeperHeadIndex() const noexcept { return KeeperHeadIdx_; }

        uint64_t PolicyHash() const override { return PolicyHash_; }
        uint64_t ExpectedSchemaHash() const override { return ObservationSchemaV1Hash; }

        bool Choose(const FObservationV1& obs,
                    const FPolicyCandidateView* candidates,
                    std::size_t count,
                    FPolicyProposal& out) const override;

    private:
        const PolicyModelLoader::FPolicyModel* Model_ = nullptr;
        FHybridPolicyConfig Config_{};
        int32_t OutfieldHeadIdx_ = -1;
        int32_t KeeperHeadIdx_ = -1;
        bool bValid_ = false;
        const char* ValidationError_ = "uninitialized";
        uint64_t PolicyHash_ = 0u;
    };
} // namespace YSim::PolicyValue

#include "SimCore/PolicyValue.inl"
