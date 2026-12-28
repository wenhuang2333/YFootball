#pragma once

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <span>

namespace YSim::PolicyValue
{
    namespace Detail
    {
        inline float ClampF(float v, float lo, float hi) noexcept
        {
            if (!std::isfinite(v))
            {
                return lo;
            }
            return std::clamp(v, lo, hi);
        }

        inline float SigmoidStable(float x) noexcept
        {
            if (!std::isfinite(x))
            {
                return std::numeric_limits<float>::quiet_NaN();
            }
            if (x >= 0.f)
            {
                const float z = std::exp(-x);
                return 1.f / (1.f + z);
            }
            const float z = std::exp(x);
            return z / (1.f + z);
        }

        inline uint64_t FnvMixU64(uint64_t h, uint64_t val) noexcept
        {
            for (std::size_t b = 0; b < sizeof(uint64_t); ++b)
            {
                h ^= (val >> (b * 8u)) & 0xffu;
                h *= 1099511628211ull;
            }
            return h;
        }

        inline uint64_t FnvMixFloat(uint64_t h, float val) noexcept
        {
            const float clean = (val == 0.f) ? 0.f : val;
            uint32_t bits = 0u;
            std::memcpy(&bits, &clean, sizeof(uint32_t));
            return FnvMixU64(h, static_cast<uint64_t>(bits));
        }

        inline uint64_t FnvMixString(uint64_t h, std::string_view sv) noexcept
        {
            h = FnvMixU64(h, static_cast<uint64_t>(sv.size()));
            for (const char ch : sv)
            {
                h ^= static_cast<uint64_t>(static_cast<unsigned char>(ch));
                h *= 1099511628211ull;
            }
            return h;
        }

        inline uint64_t ComputeCalibrationTableHash(const FCalibrationTable* tbl) noexcept
        {
            if (tbl == nullptr)
            {
                return 0u;
            }
            uint64_t h = 14695981039346656037ull;
            h = FnvMixU64(h, tbl->bCalibrated ? 1u : 0u);
            h = FnvMixFloat(h, tbl->OverallBrier);
            h = FnvMixFloat(h, tbl->BaselineBrier);
            for (std::size_t fi = 0; fi < kActionFamilyCount; ++fi)
            {
                for (std::size_t di = 0; di < kDistBins; ++di)
                {
                    for (std::size_t pi = 0; pi < kPressureBins; ++pi)
                    {
                        for (std::size_t wi = 0; wi < kWeatherBins; ++wi)
                        {
                            const FCalibBucket& b = tbl->Buckets[fi][di][pi][wi];
                            if (b.Attempts != 0u || b.Successes != 0u)
                            {
                                h = FnvMixU64(h, static_cast<uint64_t>((fi << 16) | (di << 8) | (pi << 4) | wi));
                                h = FnvMixU64(h, static_cast<uint64_t>(b.Successes));
                                h = FnvMixU64(h, static_cast<uint64_t>(b.Attempts));
                            }
                        }
                    }
                }
            }
            return h;
        }

        inline bool IsConservativeFallback(const FPolicyCandidateView& c) noexcept
        {
            return c.bIsEmergencyFallback ||
                   c.Action == EChoice::Clear ||
                   c.Action == EChoice::Protect;
        }

        inline bool IsContinuationPassAction(EChoice action) noexcept
        {
            return action == EChoice::Pass ||
                   action == EChoice::Layoff ||
                   action == EChoice::Cutback ||
                   action == EChoice::Through ||
                   action == EChoice::Switch ||
                   action == EChoice::Loft ||
                   action == EChoice::Cross;
        }

        inline float EstimateActorSkillNorm(const FObservationV1& obs,
                                            EActionFamilyV1 family) noexcept
        {
            const int32_t slot = obs.ActorSlot;
            if (slot < 0 || slot >= 11)
            {
                return 0.5f;
            }
            const FPlayerObsV1& actor = obs.Players[static_cast<std::size_t>(slot)];
            if (!actor.bOwnDetailed)
            {
                return ClampF(actor.CoarseAbilityBucket, 0.f, 1.f);
            }
            float rawStat = 70.f;
            switch (family)
            {
                case EActionFamilyV1::Shot:
                    rawStat = 0.55f * actor.Finishing + 0.25f * actor.ShotPower + 0.20f * actor.LongShot;
                    break;
                case EActionFamilyV1::GroundPass:
                    rawStat = 0.65f * actor.ShortPass + 0.20f * actor.Vision + 0.15f * actor.BallControl;
                    break;
                case EActionFamilyV1::Through:
                    rawStat = 0.50f * actor.ThroughPass + 0.30f * actor.Vision + 0.20f * actor.ShortPass;
                    break;
                case EActionFamilyV1::LoftCross:
                    rawStat = 0.45f * actor.LongPass + 0.35f * actor.Crossing + 0.20f * actor.Vision;
                    break;
                case EActionFamilyV1::Carry:
                    rawStat = 0.45f * actor.Dribbling + 0.35f * actor.BallControl + 0.20f * actor.Speed;
                    break;
                case EActionFamilyV1::Clear:
                    rawStat = 0.50f * actor.LongPass + 0.30f * actor.Strength + 0.20f * actor.FootPower;
                    break;
                case EActionFamilyV1::KeeperDist:
                    rawStat = 0.40f * actor.GKCatching + 0.35f * actor.LongPass + 0.25f * actor.ShortPass;
                    break;
            }
            const float prof = ClampF(actor.ProficiencyMul, 0.7f, 1.05f);
            return ClampF(((rawStat * prof) - 38.f) / 57.f, 0.f, 1.f);
        }

        inline float EstimateActorStaminaFactor(const FObservationV1& obs) noexcept
        {
            const int32_t slot = obs.ActorSlot;
            if (slot < 0 || slot >= 11)
            {
                return 0.95f;
            }
            const float stam = ClampF(obs.Players[static_cast<std::size_t>(slot)].Stamina / 100.f, 0.f, 1.f);
            return 0.80f + 0.20f * stam;
        }

        inline Vec3 ActorCanonicalPos(const FObservationV1& obs) noexcept
        {
            const int32_t slot = obs.ActorSlot;
            if (slot >= 0 && slot < 11)
            {
                const FPlayerObsV1& actor = obs.Players[static_cast<std::size_t>(slot)];
                return {actor.PosX, actor.PosY, 0.f};
            }
            return obs.BallPos;
        }

        inline float ShotGeometryXG(float px, float py) noexcept
        {
            const float dx = std::max(0.5f, PitchHalfX - px);
            const float absY = std::fabs(py);
            const float dist = std::sqrt(dx * dx + absY * absY);
            const float angleFactor = ClampF(std::atan2(GoalHalfY * 2.f, dist) / 0.8f, 0.10f, 1.0f);
            const float distDecay = std::exp(-0.105f * std::max(0.f, dist - 4.0f));
            return ClampF(0.02f + 0.78f * distDecay * angleFactor, 0.01f, 0.92f);
        }
    } // namespace Detail

    inline const std::array<std::array<float, kXTGridY>, kXTGridX>& GetSymmetricXTGrid() noexcept
    {
        // First 6 columns (y edge -> center); columns 6..11 mirror columns 5..0 identically.
        static constexpr std::array<std::array<float, 6>, kXTGridX> kHalf = {{
            {{0.002f, 0.003f, 0.004f, 0.005f, 0.006f, 0.006f}}, // x=0  own goal line
            {{0.004f, 0.005f, 0.006f, 0.007f, 0.008f, 0.009f}},
            {{0.006f, 0.007f, 0.008f, 0.009f, 0.010f, 0.011f}},
            {{0.008f, 0.009f, 0.010f, 0.011f, 0.012f, 0.013f}},
            {{0.010f, 0.012f, 0.013f, 0.014f, 0.015f, 0.016f}},
            {{0.013f, 0.015f, 0.016f, 0.017f, 0.018f, 0.019f}},
            {{0.016f, 0.018f, 0.020f, 0.021f, 0.022f, 0.023f}},
            {{0.019f, 0.022f, 0.024f, 0.025f, 0.026f, 0.027f}}, // x=7  midfield
            {{0.023f, 0.026f, 0.029f, 0.031f, 0.032f, 0.033f}},
            {{0.028f, 0.032f, 0.036f, 0.039f, 0.041f, 0.042f}},
            {{0.033f, 0.039f, 0.045f, 0.050f, 0.053f, 0.055f}},
            {{0.038f, 0.047f, 0.057f, 0.066f, 0.073f, 0.077f}},
            {{0.043f, 0.056f, 0.073f, 0.092f, 0.107f, 0.114f}},
            {{0.046f, 0.066f, 0.094f, 0.128f, 0.157f, 0.171f}},
            {{0.044f, 0.071f, 0.115f, 0.168f, 0.214f, 0.236f}},
            {{0.038f, 0.065f, 0.120f, 0.188f, 0.242f, 0.265f}}  // x=15 opp goal line
        }};
        static const std::array<std::array<float, kXTGridY>, kXTGridX> kFull = []()
        {
            std::array<std::array<float, kXTGridY>, kXTGridX> g{};
            for (std::size_t ix = 0; ix < kXTGridX; ++ix)
            {
                for (std::size_t iy = 0; iy < 6u; ++iy)
                {
                    g[ix][iy] = kHalf[ix][iy];
                    g[ix][kXTGridY - 1u - iy] = kHalf[ix][iy];
                }
            }
            return g;
        }();
        return kFull;
    }

    inline float SampleXT(float canonicalX, float canonicalY) noexcept
    {
        const auto& grid = GetSymmetricXTGrid();
        const float u = Detail::ClampF((canonicalX + PitchHalfX) / (2.f * PitchHalfX), 0.f, 1.f);
        const float v = Detail::ClampF((std::fabs(canonicalY)) / PitchHalfY, 0.f, 1.f);
        // Map u in [0,1] -> [0, 15], |y|/PitchHalfY in [0,1] -> center bin 5.5 -> edge bin 0.
        const float fx = u * static_cast<float>(kXTGridX - 1u);
        const float fy = (1.f - v) * 5.5f;

        const std::size_t x0 = static_cast<std::size_t>(std::floor(fx));
        const std::size_t x1 = std::min(x0 + 1u, kXTGridX - 1u);
        const float tx = fx - static_cast<float>(x0);

        const std::size_t y0 = std::min(static_cast<std::size_t>(std::floor(fy)), std::size_t{5u});
        const std::size_t y1 = std::min(y0 + 1u, std::size_t{5u});
        const float ty = fy - static_cast<float>(y0);

        const float c00 = grid[x0][y0];
        const float c10 = grid[x1][y0];
        const float c01 = grid[x0][y1];
        const float c11 = grid[x1][y1];
        const float r0 = c00 + (c10 - c00) * tx;
        const float r1 = c01 + (c11 - c01) * tx;
        return r0 + (r1 - r0) * ty;
    }

    inline float ComputePlayerReachTime(const FPlayerObsV1& player,
                                        float targetX,
                                        float targetY,
                                        float water,
                                        float looseSnow) noexcept
    {
        if (player.bSentOff)
        {
            return 99.f;
        }
        const float dx = targetX - player.PosX;
        const float dy = targetY - player.PosY;
        const float dist = std::sqrt(dx * dx + dy * dy);
        if (dist < 0.25f)
        {
            return 0.f;
        }
        const float abilityNorm = player.bOwnDetailed
            ? Detail::ClampF((player.Speed - 40.f) / 60.f, 0.f, 1.f)
            : Detail::ClampF(player.CoarseAbilityBucket, 0.f, 1.f);
        const float stamNorm = Detail::ClampF(player.Stamina / 100.f, 0.f, 1.f);
        const float topSpeed = (5.4f + 2.9f * abilityNorm) * (0.82f + 0.18f * stamNorm);
        const float surfSlow = 1.f + 0.08f * Detail::ClampF(water, 0.f, 1.f)
                                   + 0.18f * Detail::ClampF(looseSnow, 0.f, 1.f);
        const float effSpeed = std::max(2.5f, topSpeed / surfSlow);

        // Velocity alignment reaction/turn delay.
        const float dirX = dx / dist;
        const float dirY = dy / dist;
        const float speedAlong = player.VelX * dirX + player.VelY * dirY;
        const float turnPenalty = (speedAlong < 0.f) ? 0.22f : std::max(0.f, 0.10f - 0.02f * speedAlong);
        return std::max(0.f, dist / effSpeed + turnPenalty);
    }

    inline float ComputeReachTimeDiff(const FObservationV1& obs,
                                      float targetX,
                                      float targetY) noexcept
    {
        float minOwn = 99.f;
        float minOpp = 99.f;
        for (std::size_t i = 0; i < 11u; ++i)
        {
            minOwn = std::min(minOwn, ComputePlayerReachTime(obs.Players[i], targetX, targetY, obs.Water, obs.LooseSnow));
        }
        for (std::size_t i = 11u; i < 22u; ++i)
        {
            minOpp = std::min(minOpp, ComputePlayerReachTime(obs.Players[i], targetX, targetY, obs.Water, obs.LooseSnow));
        }
        return minOpp - minOwn;
    }

    // Estimates best reachable shot xG for teamSide (0 = own attacking +X, 1 = opp attacking -X).
    // Strictly avoids HomeShareHeuristic and hidden opponent state.
    inline float ComputeBestShotXG(const FObservationV1& obs, int32_t teamSide) noexcept
    {
        const bool bOwn = (teamSide == 0);
        const std::size_t startIdx = bOwn ? 0u : 11u;
        const std::size_t oppStart = bOwn ? 11u : 0u;
        const float attSign = bOwn ? 1.f : -1.f;

        const float ballAttX = attSign * obs.BallPos.X;
        const float ballAttY = attSign * obs.BallPos.Y;
        const float baseBallXG = Detail::ShotGeometryXG(ballAttX, ballAttY);

        // Find fastest team member to ball and count opponents blocking shot corridor.
        float bestReach = 99.f;
        for (std::size_t i = startIdx; i < startIdx + 11u; ++i)
        {
            if (obs.Players[i].bSentOff)
            {
                continue;
            }
            const float reach = ComputePlayerReachTime(
                obs.Players[i], obs.BallPos.X, obs.BallPos.Y, obs.Water, obs.LooseSnow);
            bestReach = std::min(bestReach, reach);
        }

        int blockers = 0;
        const float goalX = attSign * PitchHalfX;
        const float segX = goalX - obs.BallPos.X;
        const float segY = -obs.BallPos.Y;
        const float segLenSq = std::max(1.f, segX * segX + segY * segY);
        for (std::size_t i = oppStart; i < oppStart + 11u; ++i)
        {
            const FPlayerObsV1& op = obs.Players[i];
            if (op.bSentOff)
            {
                continue;
            }
            const float t = ((op.PosX - obs.BallPos.X) * segX + (op.PosY - obs.BallPos.Y) * segY) / segLenSq;
            if (t <= 0.05f || t >= 0.98f)
            {
                continue;
            }
            const float projX = obs.BallPos.X + t * segX;
            const float projY = obs.BallPos.Y + t * segY;
            const float perpDist = std::hypot(op.PosX - projX, op.PosY - projY);
            const float blockRadius = op.bIsGK ? 2.4f : 1.35f;
            if (perpDist <= blockRadius)
            {
                blockers += op.bIsGK ? 2 : 1;
            }
        }

        // Control ownership bonus purely from visible BallHolderRel and reach-time delta.
        float ctrlFactor = std::exp(-0.55f * std::max(0.f, bestReach));
        if (obs.BallHolderRel >= 0)
        {
            const bool bTeamHolds = bOwn ? (obs.BallHolderRel < 11) : (obs.BallHolderRel >= 11);
            ctrlFactor = bTeamHolds ? std::min(1.0f, ctrlFactor * 1.15f + 0.15f) : (ctrlFactor * 0.45f);
        }
        const float occlusionMul = 1.f / (1.f + 0.22f * static_cast<float>(blockers));
        return Detail::ClampF(baseBallXG * ctrlFactor * occlusionMul, 0.f, 0.92f);
    }

    inline float ComputeDeltaPV(const FObservationV1& obs) noexcept
    {
        const float xtOwn = SampleXT(obs.BallPos.X, obs.BallPos.Y);
        const float xtOpp = SampleXT(-obs.BallPos.X, -obs.BallPos.Y);

        // Ownership likelihood strictly from reach-time difference + visible holder (NEVER HomeShareHeuristic).
        const float deltaT = ComputeReachTimeDiff(obs, obs.BallPos.X, obs.BallPos.Y);
        float pOwnCtrl = Detail::SigmoidStable(deltaT / 0.65f);
        if (obs.BallHolderRel >= 0)
        {
            pOwnCtrl = (obs.BallHolderRel < 11) ? std::max(pOwnCtrl, 0.85f) : std::min(pOwnCtrl, 0.15f);
        }
        const float ballPV = pOwnCtrl * xtOwn - (1.f - pOwnCtrl) * xtOpp;

        // Forward space-control probe 10m ahead of ball.
        const float fwdX = Detail::ClampF(obs.BallPos.X + 10.f, -PitchHalfX, PitchHalfX);
        const float fwdDt = ComputeReachTimeDiff(obs, fwdX, obs.BallPos.Y);
        const float spaceTerm = 0.08f * (Detail::SigmoidStable(fwdDt / 1.1f) - 0.5f);
        return Detail::ClampF(ballPV * 2.5f + spaceTerm, -1.f, 1.f);
    }

    // V_win proxy in [0, 1] = P(win) + 0.5 * P(draw).
    inline float ComputeWDLProbProxy(const FObservationV1& obs, float vGoal) noexcept
    {
        const float goalDiff = static_cast<float>(obs.OwnGoals - obs.OppGoals) + Detail::ClampF(vGoal, -1.f, 1.f);
        const float progress = Detail::ClampF(obs.MatchMinutes / 90.f, 0.f, 1.f);
        const float sharpness = 0.70f + 0.85f * progress;
        return Detail::ClampF(0.5f + 0.5f * std::tanh(sharpness * goalDiff), 0.f, 1.f);
    }

    inline float ComputeAnalyticValueV0(const FObservationV1& obs,
                                        const FAnalyticValueConfig& cfg) noexcept
    {
        const float xgOwn = ComputeBestShotXG(obs, 0);
        const float xgOpp = ComputeBestShotXG(obs, 1);
        const float deltaPV = ComputeDeltaPV(obs);
        const float vGoal = Detail::ClampF(xgOwn - xgOpp + cfg.EtaPV * deltaPV, -1.f, 1.f);

        float alpha = Detail::ClampF(cfg.AlphaWDL, 0.f, 1.f);
        if (cfg.bScaleAlphaByTime && alpha > 0.f)
        {
            const float progress = Detail::ClampF(obs.MatchMinutes / 90.f, 0.f, 1.f);
            alpha = Detail::ClampF(alpha * (0.25f + 0.75f * progress * progress), 0.f, 1.f);
        }
        if (alpha <= 0.f)
        {
            return vGoal;
        }
        // Map V_win in [0, 1] linearly to [-1, 1] so units align with V_goal in [-1, 1].
        const float vWinSigned = 2.f * ComputeWDLProbProxy(obs, vGoal) - 1.f;
        return Detail::ClampF((1.f - alpha) * vGoal + alpha * vWinSigned, -1.f, 1.f);
    }

    inline std::size_t BucketDistance(float distM) noexcept
    {
        if (distM < 10.f) return 0u;
        if (distM < 20.f) return 1u;
        if (distM < 32.f) return 2u;
        return 3u;
    }

    inline std::size_t BucketPressure(float pressure) noexcept
    {
        if (pressure < 0.25f) return 0u;
        if (pressure < 0.60f) return 1u;
        return 2u;
    }

    inline std::size_t BucketWeather(float water, float looseSnow) noexcept
    {
        if (looseSnow >= 0.25f) return 2u;
        if (water >= 0.25f) return 1u;
        return 0u;
    }

    // Analytic calibrated-style P_execute fallback (strictly zero HomeShareHeuristic dependence).
    inline float EstimateExecuteProbAnalytic(const FObservationV1& obs,
                                             const FPolicyCandidateView& cand) noexcept
    {
        const EActionFamilyV1 family = MapActionFamilyV1(cand.Action, obs.Context);
        const Vec3 actorPos = Detail::ActorCanonicalPos(obs);
        const float dist = std::hypot(cand.CanonicalTarget.X - actorPos.X,
                                      cand.CanonicalTarget.Y - actorPos.Y);
        const float skill = Detail::EstimateActorSkillNorm(obs, family);
        const float stam = Detail::EstimateActorStaminaFactor(obs);
        const float pressure = Detail::ClampF(obs.Pressure, 0.f, 1.f);
        const float water = Detail::ClampF(obs.Water, 0.f, 1.f);
        const float snow = Detail::ClampF(obs.LooseSnow, 0.f, 1.f);
        const float lane = Detail::ClampF(cand.LaneOpen, 0.f, 1.f);
        const float safety = Detail::ClampF(cand.Safety, 0.f, 1.f);
        const float margin = Detail::ClampF(cand.DefenderMargin / 6.f, -1.f, 1.f);
        const float travel = std::max(0.f, cand.TravelSec);

        float logit = 0.f;
        float surfacePenalty = 0.f;
        switch (family)
        {
            case EActionFamilyV1::Shot:
            {
                const float xgBase = Detail::ShotGeometryXG(actorPos.X, actorPos.Y);
                const float chipMod = cand.bChip ? -0.15f : 0.f;
                const float pRaw = xgBase * (0.65f + 0.50f * skill) * stam *
                                   (0.75f + 0.35f * lane) * (1.f - 0.18f * pressure) *
                                   (1.f - 0.08f * water - 0.12f * snow) + chipMod * 0.10f;
                return Detail::ClampF(pRaw, 0.01f, 0.95f);
            }
            case EActionFamilyV1::GroundPass:
                surfacePenalty = 0.35f * water + 0.65f * snow;
                logit = 0.85f + 1.40f * lane + 0.70f * safety + 0.90f * skill + 0.45f * margin
                      - 0.032f * dist - 0.75f * pressure - 0.25f * travel - surfacePenalty;
                break;
            case EActionFamilyV1::Through:
                surfacePenalty = 0.48f * water + 0.75f * snow;
                logit = 0.05f + 1.55f * lane + 0.65f * safety + 1.15f * skill + 0.55f * margin
                      - 0.038f * dist - 0.85f * pressure - 0.35f * travel - surfacePenalty;
                break;
            case EActionFamilyV1::LoftCross:
                surfacePenalty = 0.38f * water + 0.55f * snow;
                logit = -0.15f + 1.05f * lane + 0.60f * safety + 1.10f * skill + 0.40f * margin
                      - 0.022f * dist - 0.65f * pressure - 0.20f * travel - surfacePenalty;
                break;
            case EActionFamilyV1::Carry:
                surfacePenalty = 0.28f * water + 0.70f * snow;
                logit = 0.70f + 1.25f * safety + 0.65f * lane + 0.95f * skill
                      - 0.95f * pressure - surfacePenalty;
                if (cand.Action == EChoice::Protect) logit += 0.55f;
                if (cand.Action == EChoice::TakeOn) logit -= 0.45f;
                break;
            case EActionFamilyV1::Clear:
                surfacePenalty = 0.15f * water + 0.30f * snow;
                logit = 1.15f + 0.70f * safety + 0.45f * skill - 0.35f * pressure - surfacePenalty;
                break;
            case EActionFamilyV1::KeeperDist:
                surfacePenalty = 0.25f * water + 0.45f * snow;
                logit = 0.75f + 1.15f * lane + 0.70f * safety + 0.85f * skill
                      - 0.025f * dist - 0.65f * pressure - surfacePenalty;
                break;
        }
        logit *= (0.78f + 0.22f * stam);
        return Detail::ClampF(Detail::SigmoidStable(logit), 0.01f, 0.99f);
    }

    inline float EstimateExecuteProb(const FObservationV1& obs,
                                     const FPolicyCandidateView& cand,
                                     const FAnalyticValueConfig& cfg,
                                     float* outVisitConf,
                                     float* outBrierRatio) noexcept
    {
        const float pAnalytic = EstimateExecuteProbAnalytic(obs, cand);
        const Vec3 actorPos = Detail::ActorCanonicalPos(obs);
        const float dist = std::hypot(cand.CanonicalTarget.X - actorPos.X,
                                      cand.CanonicalTarget.Y - actorPos.Y);
        const EActionFamilyV1 family = MapActionFamilyV1(cand.Action, obs.Context);

        float visitConf = 0.5f;
        float brierRatio = 0.f;
        float pOut = pAnalytic;

        if (cfg.Calibration != nullptr)
        {
            const std::size_t fi = static_cast<std::size_t>(family);
            const std::size_t di = BucketDistance(dist);
            const std::size_t pi = BucketPressure(obs.Pressure);
            const std::size_t wi = BucketWeather(obs.Water, obs.LooseSnow);
            const FCalibBucket& b = cfg.Calibration->Buckets[fi][di][pi][wi];
            if (b.Attempts > 0u)
            {
                // Beta(1, 1) Laplace smoothing: (s + 1) / (n + 2)
                const float pBucket = static_cast<float>(b.Successes + 1u) /
                                      static_cast<float>(b.Attempts + 2u);
                const float wTbl = static_cast<float>(b.Attempts) /
                                   (static_cast<float>(b.Attempts) + 12.f);
                pOut = wTbl * pBucket + (1.f - wTbl) * pAnalytic;
                visitConf = Detail::ClampF(
                    static_cast<float>(b.Attempts) / (static_cast<float>(b.Attempts) + 20.f), 0.f, 1.f);
            }
            else
            {
                visitConf = 0.25f;
            }
            if (cfg.Calibration->BaselineBrier > 1e-6f && std::isfinite(cfg.Calibration->OverallBrier))
            {
                brierRatio = cfg.Calibration->bCalibrated
                    ? Detail::ClampF(cfg.Calibration->OverallBrier / cfg.Calibration->BaselineBrier, 0.f, 1.f)
                    : 1.0f;
            }
        }

        if (outVisitConf != nullptr) *outVisitConf = visitConf;
        if (outBrierRatio != nullptr) *outBrierRatio = brierRatio;
        return Detail::ClampF(pOut, 0.01f, 0.99f);
    }

    inline float EstimateConcedeProb4s(const FObservationV1& obs,
                                       const FPolicyCandidateView& cand) noexcept
    {
        const Vec3 actorPos = Detail::ActorCanonicalPos(obs);
        float failX = actorPos.X;
        float failY = actorPos.Y;
        if (cand.Action == EChoice::Clear)
        {
            // Clear pushes danger away from own goal toward midpoint of target & actor.
            failX = 0.45f * actorPos.X + 0.55f * cand.CanonicalTarget.X;
            failY = 0.45f * actorPos.Y + 0.55f * cand.CanonicalTarget.Y;
        }
        else if (Detail::IsContinuationPassAction(cand.Action))
        {
            failX = 0.55f * actorPos.X + 0.45f * cand.CanonicalTarget.X;
            failY = 0.55f * actorPos.Y + 0.45f * cand.CanonicalTarget.Y;
        }
        failX = Detail::ClampF(failX, -PitchHalfX, PitchHalfX);
        failY = Detail::ClampF(failY, -PitchHalfY, PitchHalfY);

        const float ownGoalDist = std::hypot(failX + PitchHalfX, failY);
        const float proxRisk = std::exp(-ownGoalDist / 14.0f);

        // Count nearby opponents threatening the turnover spot and own defenders behind the ball.
        float oppThreat = 0.f;
        int ownBehind = 0;
        for (std::size_t i = 0; i < 11u; ++i)
        {
            if (!obs.Players[i].bSentOff && obs.Players[i].PosX < failX - 1.5f)
            {
                ++ownBehind;
            }
        }
        for (std::size_t i = 11u; i < 22u; ++i)
        {
            if (obs.Players[i].bSentOff)
            {
                continue;
            }
            const float d = std::hypot(obs.Players[i].PosX - failX, obs.Players[i].PosY - failY);
            if (d < 14.f)
            {
                oppThreat += std::exp(-d / 7.5f);
            }
        }
        const float restDefFactor = (ownBehind >= 3) ? 0.72f : ((ownBehind == 2) ? 0.90f : 1.25f);
        const float actionMul = (cand.Action == EChoice::Clear) ? 0.42f
                              : (cand.Action == EChoice::Loft || cand.Action == EChoice::Switch) ? 0.95f
                              : (cand.Action == EChoice::Protect) ? 0.65f
                              : 1.0f;
        const float rawRisk = 0.24f * proxRisk * (0.45f + 0.35f * oppThreat) *
                              (0.75f + 0.45f * Detail::ClampF(obs.Pressure, 0.f, 1.f)) *
                              restDefFactor * actionMul;
        return Detail::ClampF(rawRisk, 0.f, 1.f);
    }

    inline float EstimateFatigueCost(const FObservationV1& obs,
                                     const FPolicyCandidateView& cand) noexcept
    {
        const Vec3 actorPos = Detail::ActorCanonicalPos(obs);
        const float dist = std::hypot(cand.CanonicalTarget.X - actorPos.X,
                                      cand.CanonicalTarget.Y - actorPos.Y);
        switch (cand.Action)
        {
            case EChoice::Carry:    return Detail::ClampF(0.06f + 0.015f * dist, 0.f, 1.f);
            case EChoice::TakeOn:   return 0.14f;
            case EChoice::Protect:  return 0.05f;
            case EChoice::Shoot:    return 0.08f;
            case EChoice::Clear:    return 0.06f;
            case EChoice::Loft:
            case EChoice::Switch:
            case EChoice::Cross:    return Detail::ClampF(0.04f + 0.002f * dist, 0.f, 1.f);
            default:                return Detail::ClampF(0.02f + 0.001f * dist, 0.f, 1.f);
        }
    }

    inline float EstimateFoulRisk(const FObservationV1& obs,
                                  const FPolicyCandidateView& cand) noexcept
    {
        const float p = Detail::ClampF(obs.Pressure, 0.f, 1.f);
        if (cand.Action == EChoice::TakeOn) return Detail::ClampF(0.02f + 0.05f * p, 0.f, 1.f);
        if (cand.Action == EChoice::Protect) return Detail::ClampF(0.015f + 0.03f * p, 0.f, 1.f);
        if (cand.Action == EChoice::Carry) return Detail::ClampF(0.01f + 0.025f * p, 0.f, 1.f);
        return 0.005f;
    }

    inline float EstimateOffsideRisk(const FObservationV1& obs,
                                     const FPolicyCandidateView& cand) noexcept
    {
        if (!Detail::IsContinuationPassAction(cand.Action))
        {
            return 0.f;
        }
        const float marginPast = cand.CanonicalTarget.X - obs.OffsideLineX;
        if (marginPast <= -0.5f || cand.CanonicalTarget.X <= 0.f)
        {
            return 0.f;
        }
        return Detail::ClampF((marginPast + 0.5f) / 3.5f, 0.f, 0.65f);
    }

    inline bool EvaluateCandidates(const FObservationV1& obs,
                                   const FPolicyCandidateView* candidates,
                                   std::size_t count,
                                   const FAnalyticValueConfig& cfg,
                                   std::span<const float> overrideExecProbs,
                                   std::span<PolicyRanker::FCandidateEval> outEvals,
                                   float& outCurrentV0) noexcept
    {
        if (candidates == nullptr || count == 0u || count > MaxPolicyCandidates || outEvals.size() < count)
        {
            return false;
        }
        if (obs.SchemaHash != ObservationSchemaV1Hash ||
            !PolicyRanker::ValidWeights(cfg.RankWeights))
        {
            return false;
        }

        const float v0 = ComputeAnalyticValueV0(obs, cfg);
        if (!std::isfinite(v0))
        {
            return false;
        }
        outCurrentV0 = v0;

        const Vec3 actorPos = Detail::ActorCanonicalPos(obs);
        const float ballOwnGoalDist = std::hypot(obs.BallPos.X + PitchHalfX, obs.BallPos.Y);
        const float coachBias = PolicyRanker::ClampCoachBias(cfg.CoachBiasDefault);

        // Pass 1: build FCandidateEval & compute base Q_1.
        std::array<float, MaxPolicyCandidates> q1Scores{};
        std::array<bool, MaxPolicyCandidates> q1Valid{};
        for (std::size_t i = 0; i < count; ++i)
        {
            const FPolicyCandidateView& c = candidates[i];
            PolicyRanker::FCandidateEval ev{};
            ev.Id = c.Id;
            ev.bLegal = c.bLegal;
            ev.bIsEmergencyFallback = Detail::IsConservativeFallback(c);
            ev.LegacyScore = c.LegacyScore;
            ev.OwnGoalDistM = ballOwnGoalDist;
            ev.CoachBias = coachBias;
            ev.StepDtSec = (std::isfinite(c.TravelSec) && c.TravelSec >= 0.f) ? c.TravelSec : 0.f;
            ev.FatigueCost = EstimateFatigueCost(obs, c);
            ev.FoulRisk = EstimateFoulRisk(obs, c);
            ev.OffsideRisk = EstimateOffsideRisk(obs, c);
            ev.ConcedeProb4s = EstimateConcedeProb4s(obs, c);

            float visitConf = 0.5f;
            float brierRatio = 0.f;
            if (!overrideExecProbs.empty() && i < overrideExecProbs.size())
            {
                ev.ExecuteProb = Detail::ClampF(overrideExecProbs[i], 0.01f, 0.99f);
                // Pull visitConf/brierRatio from calibration table metadata.
                (void)EstimateExecuteProb(obs, c, cfg, &visitConf, &brierRatio);
            }
            else
            {
                ev.ExecuteProb = EstimateExecuteProb(obs, c, cfg, &visitConf, &brierRatio);
            }
            ev.VisitConfidence = visitConf;
            ev.BrierRatio = brierRatio;

            // Success / failure successor state values in [-1, 1] (zero RNG, stack copy only).
            if (c.Action == EChoice::Shoot)
            {
                ev.ValueSuccess = 1.0f; // Goal scored (+1 net goal)
                ev.ValueFailure = Detail::ClampF(-0.18f * (1.f - 0.5f * c.Safety) - 0.04f, -1.f, 1.f);
            }
            else if (c.Action == EChoice::Clear)
            {
                const float clearX = Detail::ClampF(c.CanonicalTarget.X, -PitchHalfX, PitchHalfX);
                const float clearY = Detail::ClampF(c.CanonicalTarget.Y, -PitchHalfY, PitchHalfY);
                const float clearXt = SampleXT(clearX, clearY);
                const float oppXt = SampleXT(-clearX, -clearY);
                ev.ValueSuccess = Detail::ClampF(0.35f * (clearXt - oppXt) + 0.04f * c.Safety, -1.f, 1.f);
                ev.ValueFailure = Detail::ClampF(-0.65f * ev.ConcedeProb4s - 0.08f, -1.f, 1.f);
            }
            else
            {
                FObservationV1 nextObs = obs;
                nextObs.BallPos.X = Detail::ClampF(c.CanonicalTarget.X, -PitchHalfX, PitchHalfX);
                nextObs.BallPos.Y = Detail::ClampF(c.CanonicalTarget.Y, -PitchHalfY, PitchHalfY);
                nextObs.BallPos.Z = std::max(BallRadius, c.CanonicalTarget.Z);
                if (c.ReceiverRel >= 0 && c.ReceiverRel < 11)
                {
                    nextObs.BallHolderRel = c.ReceiverRel;
                    nextObs.Players[static_cast<std::size_t>(c.ReceiverRel)].PosX = nextObs.BallPos.X;
                    nextObs.Players[static_cast<std::size_t>(c.ReceiverRel)].PosY = nextObs.BallPos.Y;
                }
                ev.ValueSuccess = ComputeAnalyticValueV0(nextObs, cfg);

                FObservationV1 failObs = obs;
                const float failX = Detail::ClampF(
                    0.5f * actorPos.X + 0.5f * c.CanonicalTarget.X, -PitchHalfX, PitchHalfX);
                const float failY = Detail::ClampF(
                    0.5f * actorPos.Y + 0.5f * c.CanonicalTarget.Y, -PitchHalfY, PitchHalfY);
                failObs.BallPos.X = failX;
                failObs.BallPos.Y = failY;
                failObs.BallHolderRel = 11; // Assume opponent regains on failure.
                const float vFailRaw = ComputeAnalyticValueV0(failObs, cfg);
                ev.ValueFailure = Detail::ClampF(
                    std::min(vFailRaw, -0.55f * ev.ConcedeProb4s), -1.f, 1.f);
            }

            outEvals[i] = ev;
            PolicyRanker::FActionValueBreakdown bd{};
            if (PolicyRanker::ComputeQ1(ev, v0, cfg.RankWeights, bd))
            {
                q1Scores[i] = bd.Q1;
                q1Valid[i] = true;
            }
        }

        // Pass 2: finite 1-step Top-K Q_2 lookahead (disabled on Dead/Restart).
        const bool bCanLookahead = cfg.bEnableQ2 &&
                                   obs.Context == EDecisionContext::OpenPlay &&
                                   obs.Restart == ESetPieceType::None &&
                                   obs.BallSituation != EBallSituation::Dead;
        if (!bCanLookahead)
        {
            return true;
        }

        const std::size_t kLimit = std::clamp<std::size_t>(cfg.TopK, 1u, count);
        std::array<std::size_t, MaxPolicyCandidates> topIdx{};
        std::array<bool, MaxPolicyCandidates> selected{};
        std::size_t topCount = 0u;

        // Always reserve 1 slot inside Top-K for the best conservative Clear/Protect fallback if present.
        std::size_t bestFallbackIdx = count;
        for (std::size_t i = 0; i < count; ++i)
        {
            if (q1Valid[i] && outEvals[i].bIsEmergencyFallback)
            {
                if (bestFallbackIdx == count || q1Scores[i] > q1Scores[bestFallbackIdx] + PolicyRanker::kTieEpsilon ||
                    (std::fabs(q1Scores[i] - q1Scores[bestFallbackIdx]) <= PolicyRanker::kTieEpsilon &&
                     outEvals[i].Id < outEvals[bestFallbackIdx].Id))
                {
                    bestFallbackIdx = i;
                }
            }
        }
        if (bestFallbackIdx < count)
        {
            topIdx[topCount++] = bestFallbackIdx;
            selected[bestFallbackIdx] = true;
        }

        while (topCount < kLimit)
        {
            std::size_t bestIdx = count;
            for (std::size_t i = 0; i < count; ++i)
            {
                if (selected[i] || !q1Valid[i])
                {
                    continue;
                }
                if (bestIdx == count || q1Scores[i] > q1Scores[bestIdx] + PolicyRanker::kTieEpsilon ||
                    (std::fabs(q1Scores[i] - q1Scores[bestIdx]) <= PolicyRanker::kTieEpsilon &&
                     outEvals[i].Id < outEvals[bestIdx].Id))
                {
                    bestIdx = i;
                }
            }
            if (bestIdx == count)
            {
                break;
            }
            topIdx[topCount++] = bestIdx;
            selected[bestIdx] = true;
        }

        for (std::size_t ti = 0; ti < topCount; ++ti)
        {
            const std::size_t i = topIdx[ti];
            const FPolicyCandidateView& c = candidates[i];
            PolicyRanker::FCandidateEval& ev = outEvals[i];
            if (!Detail::IsContinuationPassAction(c.Action) ||
                c.ReceiverRel < 0 || c.ReceiverRel >= 11)
            {
                continue;
            }

            FObservationV1 nextObs = obs;
            nextObs.BallPos.X = Detail::ClampF(c.CanonicalTarget.X, -PitchHalfX, PitchHalfX);
            nextObs.BallPos.Y = Detail::ClampF(c.CanonicalTarget.Y, -PitchHalfY, PitchHalfY);
            nextObs.BallPos.Z = BallRadius;
            nextObs.BallHolderRel = c.ReceiverRel;
            nextObs.ActorSlot = c.ReceiverRel;
            nextObs.ClockTicks += static_cast<int32_t>(std::round(ev.StepDtSec * 60.f));
            nextObs.Players[static_cast<std::size_t>(c.ReceiverRel)].PosX = nextObs.BallPos.X;
            nextObs.Players[static_cast<std::size_t>(c.ReceiverRel)].PosY = nextObs.BallPos.Y;

            const float vSucc = ComputeAnalyticValueV0(nextObs, cfg);
            if (!std::isfinite(vSucc))
            {
                continue;
            }

            // Simple 3-branch read-only continuation gain: shoot, drive forward 6m, or hold.
            float bestFollowGain = 0.f;
            const float shotXg = Detail::ShotGeometryXG(nextObs.BallPos.X, nextObs.BallPos.Y);
            bestFollowGain = std::max(bestFollowGain, shotXg * (1.0f - vSucc) - 0.04f);

            FObservationV1 carryObs = nextObs;
            carryObs.BallPos.X = Detail::ClampF(nextObs.BallPos.X + 6.f, -PitchHalfX, PitchHalfX);
            carryObs.Players[static_cast<std::size_t>(c.ReceiverRel)].PosX = carryObs.BallPos.X;
            const float vCarry = ComputeAnalyticValueV0(carryObs, cfg);
            if (std::isfinite(vCarry))
            {
                bestFollowGain = std::max(bestFollowGain, 0.55f * (vCarry - vSucc));
            }
            if (!std::isfinite(bestFollowGain))
            {
                continue;
            }

            const float gamma = PolicyRanker::DiscountFactor(ev.StepDtSec);
            if (!std::isfinite(gamma))
            {
                continue;
            }
            const float pen = cfg.RankWeights.Fatigue * ev.FatigueCost +
                              cfg.RankWeights.Foul * ev.FoulRisk +
                              cfg.RankWeights.Offside * ev.OffsideRisk +
                              PolicyRanker::ComputeBack23mPenalty(
                                  ev.OwnGoalDistM, ev.ConcedeProb4s, cfg.RankWeights) -
                              ev.CoachBias;
            if (!std::isfinite(pen))
            {
                continue;
            }
            // Keeps Q_2 aligned with Q_1 zero-point: neutral move (V+=V-=V0, gain=0) yields -pen.
            ev.ImmediateReward = -gamma * v0 - pen;
            ev.ContinuationBestQ1 = vSucc + bestFollowGain;
            ev.bHasContinuation = true;
        }
        return true;
    }

    inline uint64_t FAnalyticValuePolicy::ComputeConfigHash(const FAnalyticValueConfig& cfg) noexcept
    {
        uint64_t h = 14695981039346656037ull;
        h = Detail::FnvMixFloat(h, cfg.EtaPV);
        h = Detail::FnvMixFloat(h, cfg.AlphaWDL);
        h = Detail::FnvMixU64(h, cfg.bScaleAlphaByTime ? 1u : 0u);
        h = Detail::FnvMixU64(h, static_cast<uint64_t>(cfg.TopK));
        h = Detail::FnvMixU64(h, cfg.bEnableQ2 ? 1u : 0u);
        h = Detail::FnvMixFloat(h, cfg.CoachBiasDefault);
        h = Detail::FnvMixFloat(h, cfg.RankWeights.Fatigue);
        h = Detail::FnvMixFloat(h, cfg.RankWeights.Foul);
        h = Detail::FnvMixFloat(h, cfg.RankWeights.Offside);
        h = Detail::FnvMixFloat(h, cfg.RankWeights.Back23mThreshold);
        h = Detail::FnvMixFloat(h, cfg.RankWeights.Back23mWeight);
        h = Detail::FnvMixFloat(h, cfg.RankWeights.CMax);
        h = Detail::FnvMixFloat(h, cfg.RankWeights.LegacyScoreMean);
        h = Detail::FnvMixFloat(h, cfg.RankWeights.LegacyScoreStd);
        h = Detail::FnvMixFloat(h, cfg.RankWeights.LearnedQMean);
        h = Detail::FnvMixFloat(h, cfg.RankWeights.LearnedQStd);
        h = Detail::FnvMixU64(h, Detail::ComputeCalibrationTableHash(cfg.Calibration));
        return h;
    }

    inline bool FAnalyticValuePolicy::Choose(const FObservationV1& obs,
                                             const FPolicyCandidateView* candidates,
                                             std::size_t count,
                                             FPolicyProposal& out) const
    {
        const auto t0 = std::chrono::steady_clock::now();
        out = FPolicyProposal{};

        std::array<PolicyRanker::FCandidateEval, MaxPolicyCandidates> evals{};
        float currentV0 = 0.f;
        if (!EvaluateCandidates(obs, candidates, count, Config_, {}, evals, currentV0))
        {
            return false;
        }

        const auto choice = PolicyRanker::RankBatch(
            std::span<const PolicyRanker::FCandidateEval>(evals.data(), count),
            currentV0,
            Config_.RankWeights,
            {},
            Config_.bEnableQ2);
        if (!choice.has_value())
        {
            return false;
        }

        // Recover selected candidate's calibrated execute probability & confidence.
        float execProb = 0.f;
        float conf = 0.f;
        for (std::size_t i = 0; i < count; ++i)
        {
            if (evals[i].Id == choice->Id)
            {
                execProb = evals[i].ExecuteProb;
                conf = evals[i].VisitConfidence;
                break;
            }
        }
        const auto t1 = std::chrono::steady_clock::now();
        out.CandidateId = choice->Id;
        out.EstimatedExecuteProb = execProb;
        out.EstimatedQ = choice->Score;
        out.Confidence = conf;
        out.ElapsedUs = std::chrono::duration<float, std::micro>(t1 - t0).count();
        return std::isfinite(out.EstimatedExecuteProb) &&
               std::isfinite(out.EstimatedQ) &&
               std::isfinite(out.Confidence) &&
               std::isfinite(out.ElapsedUs);
    }

    inline FHybridModelPolicy::FHybridModelPolicy(const PolicyModelLoader::FPolicyModel* model,
                                                  const FHybridPolicyConfig& cfg) noexcept
        : Model_(model), Config_(cfg)
    {
        uint64_t h = 14695981039346656037ull;
        if (Model_ == nullptr || !Model_->IsLoaded())
        {
            ValidationError_ = "model is null or not loaded";
            return;
        }
        const auto& schema = Model_->Schema();
        if (schema.ObservationSchemaHash != ObservationSchemaV1Hash)
        {
            ValidationError_ = "observation_schema_hash mismatch";
            return;
        }
        if (schema.FeatureNames.size() != ObservationFeatureDimV1)
        {
            ValidationError_ = "schema feature_names dim != 707";
            return;
        }
        if (Config_.bRequireCalibrated && !Model_->IsCalibrated())
        {
            ValidationError_ = "model calibrated=false rejected";
            return;
        }
        OutfieldHeadIdx_ = Model_->FindHead(Config_.OutfieldHeadName);
        if (OutfieldHeadIdx_ < 0)
        {
            ValidationError_ = "missing outfield head";
            return;
        }
        const auto& ofHead = schema.Heads[static_cast<std::size_t>(OutfieldHeadIdx_)];
        if (ofHead.InputDim != kHybridInputDim || ofHead.OutputDim != 1u)
        {
            ValidationError_ = "outfield head dims must be input=727, output=1";
            return;
        }
        if (Model_->RequiredScratchFloats(static_cast<std::size_t>(OutfieldHeadIdx_)) > kHybridMaxScratch)
        {
            ValidationError_ = "outfield head scratch exceeds stack cap";
            return;
        }
        KeeperHeadIdx_ = Model_->FindHead(Config_.KeeperHeadName);
        if (KeeperHeadIdx_ >= 0)
        {
            const auto& gkHead = schema.Heads[static_cast<std::size_t>(KeeperHeadIdx_)];
            if (gkHead.InputDim != kHybridInputDim || gkHead.OutputDim != 1u)
            {
                ValidationError_ = "keeper head dims must be input=727, output=1";
                return;
            }
            if (Model_->RequiredScratchFloats(static_cast<std::size_t>(KeeperHeadIdx_)) > kHybridMaxScratch)
            {
                ValidationError_ = "keeper head scratch exceeds stack cap";
                return;
            }
        }
        if (!std::isfinite(Config_.ModelProbWeight) || Config_.ModelProbWeight < 0.f || Config_.ModelProbWeight > 1.f ||
            !std::isfinite(Config_.LearnedLogitScale) || Config_.LearnedLogitScale <= 0.f)
        {
            ValidationError_ = "invalid hybrid blend/scale parameter";
            return;
        }
        if (!PolicyRanker::ValidWeights(Config_.Analytic.RankWeights))
        {
            ValidationError_ = "invalid analytic rank weights";
            return;
        }

        const std::string& sha = Model_->WeightsSha256();
        h = Detail::FnvMixString(h, sha);
        h = Detail::FnvMixString(h, Config_.OutfieldHeadName);
        h = Detail::FnvMixString(h, Config_.KeeperHeadName);
        h = Detail::FnvMixFloat(h, Config_.ModelProbWeight);
        h = Detail::FnvMixFloat(h, Config_.LearnedLogitScale);
        h = Detail::FnvMixU64(h, static_cast<uint64_t>(Config_.MaxModelEvalCandidates));
        h = Detail::FnvMixU64(h, Config_.bRequireCalibrated ? 1u : 0u);
        h = Detail::FnvMixU64(h, FAnalyticValuePolicy::ComputeConfigHash(Config_.Analytic));
        PolicyHash_ = h;
        ValidationError_ = "";
        bValid_ = true;
    }

    inline bool FHybridModelPolicy::Choose(const FObservationV1& obs,
                                           const FPolicyCandidateView* candidates,
                                           std::size_t count,
                                           FPolicyProposal& out) const
    {
        const auto t0 = std::chrono::steady_clock::now();
        out = FPolicyProposal{};
        if (!bValid_ || Model_ == nullptr || candidates == nullptr ||
            count == 0u || count > MaxPolicyCandidates ||
            obs.SchemaHash != ObservationSchemaV1Hash)
        {
            return false;
        }

        const int32_t headIdx = (obs.Context == EDecisionContext::Keeper && KeeperHeadIdx_ >= 0)
            ? KeeperHeadIdx_
            : OutfieldHeadIdx_;

        // Zero-heap-allocation feature extraction & normalization.
        std::array<float, ObservationFeatureDimV1> rawObs{};
        std::array<float, kHybridInputDim> headIn{};
        std::array<float, kHybridMaxScratch> scratch{};
        std::array<float, 1> headOut{};
        std::array<float, MaxPolicyCandidates> blendedProbs{};
        std::array<bool, MaxPolicyCandidates> runModel{};

        // Decide which candidates execute the neural forward pass (Top-K by LegacyScore + >=1 fallback).
        if (Config_.MaxModelEvalCandidates == 0u || count <= Config_.MaxModelEvalCandidates)
        {
            for (std::size_t i = 0; i < count; ++i) runModel[i] = candidates[i].bLegal;
        }
        else
        {
            std::size_t selectedCount = 0u;
            std::size_t bestFb = count;
            for (std::size_t i = 0; i < count; ++i)
            {
                if (candidates[i].bLegal && Detail::IsConservativeFallback(candidates[i]))
                {
                    if (bestFb == count || candidates[i].LegacyScore > candidates[bestFb].LegacyScore)
                    {
                        bestFb = i;
                    }
                }
            }
            if (bestFb < count)
            {
                runModel[bestFb] = true;
                ++selectedCount;
            }
            while (selectedCount < Config_.MaxModelEvalCandidates)
            {
                std::size_t bestIdx = count;
                for (std::size_t i = 0; i < count; ++i)
                {
                    if (runModel[i] || !candidates[i].bLegal || !std::isfinite(candidates[i].LegacyScore))
                    {
                        continue;
                    }
                    if (bestIdx == count ||
                        candidates[i].LegacyScore > candidates[bestIdx].LegacyScore + PolicyRanker::kTieEpsilon ||
                        (std::fabs(candidates[i].LegacyScore - candidates[bestIdx].LegacyScore) <= PolicyRanker::kTieEpsilon &&
                         candidates[i].Id < candidates[bestIdx].Id))
                    {
                        bestIdx = i;
                    }
                }
                if (bestIdx == count) break;
                runModel[bestIdx] = true;
                ++selectedCount;
            }
        }

        ExtractObservationFeaturesV1(obs, rawObs);
        const std::span<float> normObs(headIn.data(), ObservationFeatureDimV1);
        if (!Model_->NormalizeFeatures(rawObs, normObs))
        {
            return false;
        }

        // Factor W0[:, :707] @ normObs + b0 ONCE per decision (exact IEEE-754 left-to-right sum).
        const auto& headSpec = Model_->Schema().Heads[static_cast<std::size_t>(headIdx)];
        PolicyModelLoader::FLayerWeightsView layer0{};
        PolicyModelLoader::FLayerWeightsView layer1{};
        const bool bTwoLayer = (headSpec.Layers.size() == 2u);
        const bool bFactored =
            Model_->GetLayerWeightsView(static_cast<std::size_t>(headIdx), 0u, layer0) &&
            layer0.InputDim == kHybridInputDim &&
            layer0.OutputDim <= kHybridMaxScratch &&
            (!bTwoLayer ||
             (Model_->GetLayerWeightsView(static_cast<std::size_t>(headIdx), 1u, layer1) &&
              layer1.InputDim == layer0.OutputDim &&
              layer1.OutputDim == 1u));

        std::array<float, kHybridMaxScratch> obsBase{};
        if (bFactored)
        {
            const std::size_t hDim = static_cast<std::size_t>(layer0.OutputDim);
            for (std::size_t o = 0; o < hDim; ++o)
            {
                const float* row = layer0.Weights.data() + o * kHybridInputDim;
                float acc = layer0.Biases[o];
                for (std::size_t k = 0; k < ObservationFeatureDimV1; ++k)
                {
                    acc += row[k] * normObs[k];
                }
                if (!std::isfinite(acc))
                {
                    return false;
                }
                obsBase[o] = acc;
            }
        }

        for (std::size_t i = 0; i < count; ++i)
        {
            const float analyticProb = EstimateExecuteProb(obs, candidates[i], Config_.Analytic, nullptr, nullptr);
            if (!runModel[i])
            {
                blendedProbs[i] = analyticProb;
                continue;
            }
            const std::span<float, CandidateFeatureDimV1> candSlot(
                headIn.data() + ObservationFeatureDimV1, CandidateFeatureDimV1);
            ExtractCandidateFeaturesV1(candidates[i], candSlot, obs.Context);

            float logit = 0.f;
            if (bFactored)
            {
                for (std::size_t k = 0; k < CandidateFeatureDimV1; ++k)
                {
                    if (!std::isfinite(candSlot[k]))
                    {
                        return false;
                    }
                }
                const std::size_t hDim = static_cast<std::size_t>(layer0.OutputDim);
                if (!bTwoLayer)
                {
                    const float* rowCand = layer0.Weights.data() + ObservationFeatureDimV1;
                    float acc = obsBase[0];
                    for (std::size_t k = 0; k < CandidateFeatureDimV1; ++k)
                    {
                        acc += rowCand[k] * candSlot[k];
                    }
                    if (!std::isfinite(acc))
                    {
                        return false;
                    }
                    logit = PolicyModelLoader::ApplyActivation(acc, layer0.Activation);
                }
                else
                {
                    for (std::size_t o = 0; o < hDim; ++o)
                    {
                        const float* rowCand = layer0.Weights.data() + o * kHybridInputDim + ObservationFeatureDimV1;
                        float acc = obsBase[o];
                        for (std::size_t k = 0; k < CandidateFeatureDimV1; ++k)
                        {
                            acc += rowCand[k] * candSlot[k];
                        }
                        if (!std::isfinite(acc))
                        {
                            return false;
                        }
                        scratch[o] = PolicyModelLoader::ApplyActivation(acc, layer0.Activation);
                        if (!std::isfinite(scratch[o]))
                        {
                            return false;
                        }
                    }
                    float acc1 = layer1.Biases[0];
                    for (std::size_t k = 0; k < hDim; ++k)
                    {
                        acc1 += layer1.Weights[k] * scratch[k];
                    }
                    if (!std::isfinite(acc1))
                    {
                        return false;
                    }
                    logit = PolicyModelLoader::ApplyActivation(acc1, layer1.Activation);
                }
            }
            else
            {
                if (!Model_->ForwardHead(static_cast<std::size_t>(headIdx),
                                         headIn,
                                         headOut,
                                         scratch))
                {
                    return false;
                }
                logit = headOut[0];
            }

            if (!std::isfinite(logit))
            {
                return false;
            }
            const float modelProb = Detail::SigmoidStable(logit * Config_.LearnedLogitScale);
            if (!std::isfinite(modelProb))
            {
                return false;
            }
            blendedProbs[i] = Detail::ClampF(
                Config_.ModelProbWeight * modelProb + (1.f - Config_.ModelProbWeight) * analyticProb,
                0.01f, 0.99f);
        }

        std::array<PolicyRanker::FCandidateEval, MaxPolicyCandidates> evals{};
        float currentV0 = 0.f;
        if (!EvaluateCandidates(obs,
                                candidates,
                                count,
                                Config_.Analytic,
                                std::span<const float>(blendedProbs.data(), count),
                                evals,
                                currentV0))
        {
            return false;
        }

        const auto choice = PolicyRanker::RankBatch(
            std::span<const PolicyRanker::FCandidateEval>(evals.data(), count),
            currentV0,
            Config_.Analytic.RankWeights,
            {},
            Config_.Analytic.bEnableQ2);
        if (!choice.has_value())
        {
            return false;
        }

        float execProb = 0.f;
        float conf = 0.f;
        for (std::size_t i = 0; i < count; ++i)
        {
            if (evals[i].Id == choice->Id)
            {
                execProb = evals[i].ExecuteProb;
                conf = evals[i].VisitConfidence;
                break;
            }
        }
        const auto t1 = std::chrono::steady_clock::now();
        out.CandidateId = choice->Id;
        out.EstimatedExecuteProb = execProb;
        out.EstimatedQ = choice->Score;
        out.Confidence = conf;
        out.ElapsedUs = std::chrono::duration<float, std::micro>(t1 - t0).count();
        return std::isfinite(out.EstimatedExecuteProb) &&
               std::isfinite(out.EstimatedQ) &&
               std::isfinite(out.Confidence) &&
               std::isfinite(out.ElapsedUs);
    }
} // namespace YSim::PolicyValue
