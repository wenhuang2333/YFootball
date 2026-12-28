#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include "SimCore/Pitch.h"

namespace YSim
{
    // Kept on a pass event to preserve the existing event stream for
    // possession observers while distinguishing the two keeper deliveries.
    enum class EHandDelivery : uint8_t { None, Roll, Throw };

    enum class EBallEventKind : uint8_t
    {
        None = 0,
        KickPass, KickClear, KickShot, KickChip, KickHeader,
        ThrowInRelease, CornerRelease, FreeKickRelease, PenaltyRelease,
        GroundTouch, ControlledCatch, BlockDeflect, DuelSqueeze,
        KeeperBlunder, KeeperCatch, KeeperParryWide, KeeperSpill, KeeperClaim, KeeperPunch,
        PostOrBar, GroundBounce, GoalLineCross, BoundaryOut, Whistle, Foul, Offside, Official,
        HeadTouch // Cushioned touch into space. No pass or guarantee of subsequent control.
    };

    enum class EKeeperContactClass : uint8_t
    {
        None = 0,
        ClearCatch,    // Clean secure catch and hold
        Deflection,    // Clear redirection (parry / fingertip / punch)
        Slight,        // Slight deflection (small angle / high speed retention)
        Rebound,       // Spilled / parried back into dangerous area
        OwnGoal        // Deliberate or non-shot deflection into own goal
    };

    struct FBallEvent
    {
        uint64_t EventId = 0;        // Strictly monotonic 1-based serial within a match
        uint64_t CauseId = 0;        // Upstream EventId that triggered this event
        uint32_t ShotId = 0;         // Non-zero when part of a shot lifecycle
        int32_t Tick = 0;            // Period Clock().Ticks
        int32_t Half = 1;
        uint32_t WorldStep = 0;      // Monotonic FixedTick counter since Initialize()
        EBallEventKind Kind = EBallEventKind::None;
        EKeeperContactClass KeeperClass = EKeeperContactClass::None;
        int32_t Actor = -1;          // 0..21 or -1 (frame / boundary / whistle)
        int32_t LastTouch = -1;      // Read-only Ball.LastTouchPlayerIdx
        int32_t PossessionTeam = -1; // Read-only AI.Possession
        Vec3 PreVel{};
        Vec3 PostVel{};
        Vec3 Position{};
        EHandDelivery Hand = EHandDelivery::None;
    };

    struct FImpactEntry
    {
        uint64_t EventId = 0;
        int32_t Actor = -1;
        EBallEventKind Kind = EBallEventKind::None;
        EKeeperContactClass KeeperClass = EKeeperContactClass::None;
        int32_t Tick = 0;
        Vec3 PreVel{};
        Vec3 PostVel{};
    };

    struct FShotChain
    {
        static constexpr std::size_t MaxImpacts = 12;
        uint32_t ShotId = 0;
        int32_t OriginalShooter = -1;
        int32_t ShootingTeam = -1;
        int32_t LaunchTick = 0;
        uint32_t LaunchStep = 0;
        uint64_t LaunchEventId = 0;
        int32_t GoalPlaneCrossTick = -1;
        float XG = 0.f;
        bool bPenalty = false;
        bool bVoided = false; // The kick happened but the attempt was annulled.
        bool bClosed = false;
        uint8_t ImpactCount = 0;
        bool bImpactTruncated = false;
        std::array<FImpactEntry, MaxImpacts> Impacts{};
        // Diagnostic / S4 attribution fields; never overwrite Ball.LastTouchTeam in S0.
        int32_t CreditedScorer = -1;
        bool bOwnGoal = false;
        bool bKeeperDeflectionGoal = false;
        // A loose parry can still cross the line before anyone gains control.
        // Retain a provisional save on this attempt only, never on a rebound shot.
        // A shot already going wide can be turned into the net by an
        // opponent. Keep the responsible touch separate from the last one.
        bool bLaunchOnTarget = true;
        int32_t RedirectedBy = -1;
        bool bTargetCounted = false;
        int32_t SavedByStat = -1;
        // Freeze the final pass at release. A rebound is a new attempt.
        int32_t Creator = -1, CreatorStat = -1;
    };

    enum class EAnomalyFlags : uint32_t
    {
        None                = 0,
        ExtraPlayRunaway    = 1u << 0, // 5 match minutes waiting after credited time or a legacy test limit
        RapidShotBurst      = 1u << 1, // >= 3 shots within 2.5s (150 ticks)
        KeeperTouchGoal     = 1u << 2, // Defending GK was last touch before goal (diagnostic split)
        BallStaticUnclaimed = 1u << 3, // Live ball stationary > 0.8s (48 ticks) with no owner
        InfiniteBackPass    = 1u << 4, // >= 8 consecutive completed passes without >= 5m net advance
        KeeperNearLoss      = 1u << 5, // Loss of possession in own 23m zone within 4s of GK release
        DecisionFallback    = 1u << 6, // Reserved for S1 policy fallback / circuit break
        EventRingOverrun    = 1u << 7  // Consumer fell >= Capacity behind BallEvents ring
    };

    struct FAnomalyRecord
    {
        uint32_t Flags = 0;
        uint32_t WorldStep = 0;
        int32_t Half = 1;
        int32_t ClockTicks = 0;
        uint64_t TriggerEventId = 0;
        uint32_t ShotId = 0;
        int32_t Detail = 0;
    };

    // Fixed-size, zero-heap-allocation ring buffer preserved across ResetPlay().
    template <typename T, std::size_t Cap>
    struct TRingBuffer
    {
        std::array<T, Cap> Data{};
        uint64_t HeadSerial = 0; // 1-based monotonic serial

        static constexpr std::size_t Capacity() { return Cap; }

        void Clear()
        {
            HeadSerial = 0;
            Data = {};
        }

        uint64_t Push(const T& Item)
        {
            const uint64_t S = ++HeadSerial;
            Data[S % Cap] = Item;
            return S;
        }

        const T* At(uint64_t Serial) const
        {
            if (Serial == 0 || Serial > HeadSerial || HeadSerial - Serial >= Cap) return nullptr;
            return &Data[Serial % Cap];
        }

        T* MutableAt(uint64_t Serial)
        {
            if (Serial == 0 || Serial > HeadSerial || HeadSerial - Serial >= Cap) return nullptr;
            return &Data[Serial % Cap];
        }
    };
}
