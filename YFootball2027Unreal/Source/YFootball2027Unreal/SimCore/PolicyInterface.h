#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include "SimCore/MatchTactics.h"
#include "SimCore/Pitch.h"

namespace YSim
{
    enum class EPolicyMode : uint8_t
    {
        Off     = 0, // Original legacy path; zero candidate capture, zero overhead
        Shadow  = 1, // Single-pass capture + IPolicy::Choose logged, execution forced to LegacySelected
        Enabled = 2  // Adopts valid non-truncated proposal (OpenPlay in S1); any error falls back to LegacySelected
    };

    enum class EFallbackReason : uint8_t
    {
        None = 0,
        PolicyOff,
        ShadowMode,
        NullPolicy,
        NulloptReturned,
        CandidatesTruncated,
        LegacyMissingInList,
        UnknownCandidateId,
        CandidateIllegal,
        NonFiniteValue,
        BudgetExceeded,
        SchemaMismatch,
        AutoCircuitBreak,    // Consecutive hard errors tripped circuit breaker to Off for remainder of match
        UnsupportedContext   // S1 enables OpenPlay only; Restart/Header/Keeper fall back until S4
    };

    static constexpr std::size_t MaxPolicyCandidates = 64;
    static constexpr std::size_t ObservationFeatureDimV1 = 707;
    static constexpr std::size_t CandidateFeatureDimV1 = 20;
    static constexpr uint32_t ObservationSchemaV1 = 1;
    // Locked FNV-1a 64 hash matching Tools/MatchAI/train/schema.py::OBSERVATION_SCHEMA_V1_HASH.
    static constexpr uint64_t ObservationSchemaV1Hash = 0xC9B32526DDF9A1A1ull;

    enum class ERuleRejectCode : uint8_t
    {
        Legal = 0,
        Offside = 1,
        Range = 2,
        KeeperBackpass = 3,
        Eta = 4,
        FilterOrBounds = 5,
        Count = 6
    };

    enum class EActionFamilyV1 : uint8_t
    {
        Shot = 0,
        GroundPass = 1,
        Through = 2,
        LoftCross = 3,
        Carry = 4,
        Clear = 5,
        KeeperDist = 6
    };

    inline EActionFamilyV1 MapActionFamilyV1(EChoice Action, EDecisionContext Context = EDecisionContext::OpenPlay)
    {
        if (Context == EDecisionContext::Keeper && Action != EChoice::Clear)
            return EActionFamilyV1::KeeperDist;
        switch (Action)
        {
        case EChoice::Shoot:
            return EActionFamilyV1::Shot;
        case EChoice::Pass:
        case EChoice::Layoff:
        case EChoice::Cutback:
            return EActionFamilyV1::GroundPass;
        case EChoice::Through:
            return EActionFamilyV1::Through;
        case EChoice::Switch:
        case EChoice::Loft:
        case EChoice::Cross:
            return EActionFamilyV1::LoftCross;
        case EChoice::Carry:
        case EChoice::Protect:
        case EChoice::TakeOn:
        case EChoice::Wait:
            return EActionFamilyV1::Carry;
        case EChoice::Clear:
            return EActionFamilyV1::Clear;
        }
        return EActionFamilyV1::Carry;
    }

    struct FPolicyCandidateView
    {
        uint32_t Id = 0;                 // Deterministic 0-based generation serial inside decision
        EChoice Action = EChoice::Wait;
        int32_t Receiver = -1;           // World player index (0..21) or -1
        int32_t ReceiverRel = -1;        // Canonical index (0..10 own, 11..21 opp) or -1
        Vec3 Target{};                   // World coordinate (kept intact for DeliverChoice)
        Vec3 CanonicalTarget{};          // Canonical attacking-frame coordinate (used by features)
        float Power = 0.f;
        float Safety = 0.f;
        float LegacyScore = -100.f;
        float TravelSec = 0.f;
        float LaneOpen = 0.f;
        float ReceiverGap = 0.f;
        float DefenderMargin = 0.f;
        float ContinuationDelta = 0.f;
        uint8_t Skill = 0;
        uint8_t Variant = 0;             // 0=Pass/Layoff/Cutback, 1=Through, 2=Lob/Switch/Cross
        bool bChip = false;
        bool bLegal = true;
        bool bIsEmergencyFallback = false;
        bool bIsLegacySelected = false;
        bool bPostProcessed = false;
        bool bHasContinuation = false;
        uint8_t RuleRejectCode = 0;
    };

    // Visible player observation (strictly causal: opponents expose NO detailed stats or assigned task).
    struct FPlayerObsV1
    {
        int32_t Index = -1;
        int32_t Team = 0;       // 0 = own, 1 = opponent
        int32_t Slot = 0;
        bool bIsGK = false;
        bool bSentOff = false;
        bool bLeftFoot = false; // Inverted by MirrorObservationY
        int32_t RoleCode = 0;
        ERoleDetail RoleDetail = ERoleDetail::Default;
        float PosX = 0.f, PosY = 0.f, VelX = 0.f, VelY = 0.f;
        float FacingX = 1.f, FacingY = 0.f;
        float Stamina = 100.f;
        bool bOwnDetailed = false;
        float ProficiencyMul = 1.f;
        // Exact OWN_STATS_ORDER (30 stats) matching Tools/MatchAI/train/schema.py:
        float Speed = 0.f, Burst = 0.f, Strength = 0.f, Balance = 0.f, Agility = 0.f;
        float Dribbling = 0.f, BallControl = 0.f, FirstTouch = 0.f;
        float ShortPass = 0.f, LongPass = 0.f, ThroughPass = 0.f, Crossing = 0.f;
        float Finishing = 0.f, LongShot = 0.f, ShotPower = 0.f, FootPower = 0.f;
        float Heading = 0.f, Jumping = 0.f, Vision = 0.f, Positioning = 0.f;
        float Tackling = 0.f, Interception = 0.f, Marking = 0.f, DefAwareness = 0.f, DefEngagement = 0.f;
        float GKAwareness = 0.f, GKCatching = 0.f, GKReflexes = 0.f, GKReach = 0.f, GKSaving = 0.f;
        int32_t AssignedTask = -1;       // Always -1 for opponents
        float CoarseAbilityBucket = 0.5f; // Public coarse 0.2-step tier in [0, 1]
    };

    // Observation Schema v1: strictly zero RNG, zero PendingShot.bHitTarget, zero opponent hidden plan.
    struct FObservationV1
    {
        uint32_t SchemaVersion = ObservationSchemaV1;
        uint64_t SchemaHash = ObservationSchemaV1Hash;
        bool bMirroredY = false;
        // Match context (13 features)
        int32_t Half = 1;
        int32_t ClockTicks = 0;
        int32_t AddedSeconds = 0;
        float MatchMinutes = 0.f;
        int32_t OwnGoals = 0, OppGoals = 0;
        int32_t OwnSentOff = 0, OppSentOff = 0;
        float Water = 0.f, LooseSnow = 0.f;
        int32_t DifficultyTier = 2;
        bool bOfficial = false;
        // Actor & decision context (9 features)
        int32_t Actor = -1;
        int32_t ActorSlot = -1;
        int32_t ActorTeam = 0;
        EDecisionContext Context = EDecisionContext::OpenPlay;
        ESetPieceType Restart = ESetPieceType::None;
        float OnBallSec = 0.f;
        float NearestOppDist = 40.f;
        float Pressure = 0.f;
        float OffsideLineX = 0.f;
        bool bPreScannedForActor = false;
        // Own team tactics snapshot (10 features; NEVER opponent plan)
        ETeamPhase OwnPhase = ETeamPhase::Block;
        EPlayStyle OwnStyle = EPlayStyle::Balanced;
        float OwnMentality = 55.f, OwnPressing = 58.f, OwnTempo = 52.f, OwnWidth = 54.f;
        float OwnRisk = 0.f, OwnDirect = 0.f, OwnWide = 0.f;
        int32_t OwnRecycles = 0;
        // Ball state (15 features; HomeShareHeuristic is explicitly NOT a calibrated probability)
        Vec3 BallPos{};
        Vec3 BallVel{};
        Vec3 BallSpin{};
        EBallSituation BallSituation = EBallSituation::Dead;
        int32_t BallHolder = -1;     // World index
        int32_t BallHolderRel = -1;  // Canonical index (0..10 own, 11..21 opp, -1 dead)
        int32_t BallAdvantage = -1;  // 0 = own, 1 = opp, -1 = unknown
        float HomeShareHeuristic = 0.5f;
        bool bBallContested = false;
        bool bBallStable = false;
        // 22 players: [0..10] own, [11..21] opponent
        std::array<FPlayerObsV1, 22> Players{};
        // Diagnostic-only context (never emitted into model feature vector or multiplied again)
        float KickoffChemBonusPctDiag = 0.f;
    };

    inline float NegateZeroSafe(float V)
    {
        return V == 0.f ? 0.f : -V;
    }

    inline FObservationV1 MirrorObservationY(const FObservationV1& Src)
    {
        FObservationV1 Out = Src;
        Out.bMirroredY = !Src.bMirroredY;
        Out.BallPos.Y = NegateZeroSafe(Out.BallPos.Y);
        Out.BallVel.Y = NegateZeroSafe(Out.BallVel.Y);
        Out.BallSpin.X = NegateZeroSafe(Out.BallSpin.X);
        Out.BallSpin.Z = NegateZeroSafe(Out.BallSpin.Z);
        for (auto& P : Out.Players)
        {
            P.PosY = NegateZeroSafe(P.PosY);
            P.VelY = NegateZeroSafe(P.VelY);
            P.FacingY = NegateZeroSafe(P.FacingY);
            P.bLeftFoot = !P.bLeftFoot;
        }
        return Out;
    }

    inline void ExtractObservationFeaturesV1(const FObservationV1& Obs, std::span<float, ObservationFeatureDimV1> Out)
    {
        std::size_t K = 0;
        auto Put = [&](float V) { Out[K++] = (V == 0.f) ? 0.f : V; };
        auto PutI = [&](int32_t V) { Out[K++] = static_cast<float>(V); };
        auto PutB = [&](bool V) { Out[K++] = V ? 1.f : 0.f; };

        // Match context (13)
        PutB(Obs.bMirroredY);
        PutI(Obs.Half);
        PutI(Obs.ClockTicks);
        PutI(Obs.AddedSeconds);
        Put(Obs.MatchMinutes);
        PutI(Obs.OwnGoals);
        PutI(Obs.OppGoals);
        PutI(Obs.OwnSentOff);
        PutI(Obs.OppSentOff);
        Put(Obs.Water);
        Put(Obs.LooseSnow);
        PutI(Obs.DifficultyTier);
        PutB(Obs.bOfficial);

        // Actor & decision context (9)
        PutI(Obs.ActorSlot);
        PutI(Obs.ActorTeam);
        PutI(static_cast<int32_t>(Obs.Context));
        PutI(static_cast<int32_t>(Obs.Restart));
        Put(Obs.OnBallSec);
        Put(Obs.NearestOppDist);
        Put(Obs.Pressure);
        Put(Obs.OffsideLineX);
        PutB(Obs.bPreScannedForActor);

        // Own tactics (10)
        PutI(static_cast<int32_t>(Obs.OwnPhase));
        PutI(static_cast<int32_t>(Obs.OwnStyle));
        Put(Obs.OwnMentality);
        Put(Obs.OwnPressing);
        Put(Obs.OwnTempo);
        Put(Obs.OwnWidth);
        Put(Obs.OwnRisk);
        Put(Obs.OwnDirect);
        Put(Obs.OwnWide);
        PutI(Obs.OwnRecycles);

        // Ball state (15)
        Put(Obs.BallPos.X);
        Put(Obs.BallPos.Y);
        Put(Obs.BallPos.Z);
        Put(Obs.BallVel.X);
        Put(Obs.BallVel.Y);
        Put(Obs.BallVel.Z);
        Put(Obs.BallSpin.X);
        Put(Obs.BallSpin.Y);
        Put(Obs.BallSpin.Z);
        PutI(static_cast<int32_t>(Obs.BallSituation));
        PutI(Obs.BallHolderRel);
        PutI(Obs.BallAdvantage);
        Put(Obs.HomeShareHeuristic);
        PutB(Obs.bBallContested);
        PutB(Obs.bBallStable);

        // 22 players: [0..10] own (46 each), [11..21] opponent (14 each)
        for (std::size_t I = 0; I < 22; ++I)
        {
            const auto& P = Obs.Players[I];
            PutI(P.Slot);
            PutB(P.bIsGK);
            PutB(P.bSentOff);
            PutB(P.bLeftFoot);
            PutI(P.RoleCode);
            PutI(static_cast<int32_t>(P.RoleDetail));
            Put(P.PosX);
            Put(P.PosY);
            Put(P.VelX);
            Put(P.VelY);
            Put(P.FacingX);
            Put(P.FacingY);
            Put(P.Stamina);
            if (I < 11)
            {
                Put(P.ProficiencyMul);
                Put(P.Speed);
                Put(P.Burst);
                Put(P.Strength);
                Put(P.Balance);
                Put(P.Agility);
                Put(P.Dribbling);
                Put(P.BallControl);
                Put(P.FirstTouch);
                Put(P.ShortPass);
                Put(P.LongPass);
                Put(P.ThroughPass);
                Put(P.Crossing);
                Put(P.Finishing);
                Put(P.LongShot);
                Put(P.ShotPower);
                Put(P.FootPower);
                Put(P.Heading);
                Put(P.Jumping);
                Put(P.Vision);
                Put(P.Positioning);
                Put(P.Tackling);
                Put(P.Interception);
                Put(P.Marking);
                Put(P.DefAwareness);
                Put(P.DefEngagement);
                Put(P.GKAwareness);
                Put(P.GKCatching);
                Put(P.GKReflexes);
                Put(P.GKReach);
                Put(P.GKSaving);
                PutI(P.AssignedTask);
            }
            Put(P.CoarseAbilityBucket);
        }
    }

    inline void ExtractCandidateFeaturesV1(const FPolicyCandidateView& C,
                                           std::span<float, CandidateFeatureDimV1> Out,
                                           EDecisionContext Context = EDecisionContext::OpenPlay)
    {
        auto Z = [](float V) { return (V == 0.f) ? 0.f : V; };
        Out[0]  = static_cast<float>(static_cast<int32_t>(C.Action));
        Out[1]  = static_cast<float>(static_cast<int32_t>(MapActionFamilyV1(C.Action, Context)));
        Out[2]  = static_cast<float>(C.ReceiverRel >= 0 ? C.ReceiverRel : -1);
        Out[3]  = Z(C.CanonicalTarget.X);
        Out[4]  = Z(C.CanonicalTarget.Y);
        Out[5]  = Z(C.CanonicalTarget.Z);
        Out[6]  = Z(C.Power);
        Out[7]  = Z(C.Safety);
        Out[8]  = Z(C.LegacyScore);
        Out[9]  = Z(C.TravelSec);
        Out[10] = Z(C.LaneOpen);
        Out[11] = Z(C.ReceiverGap);
        Out[12] = Z(C.DefenderMargin);
        Out[13] = Z(C.ContinuationDelta);
        Out[14] = C.bHasContinuation ? 1.f : 0.f;
        Out[15] = static_cast<float>(C.Skill);
        Out[16] = static_cast<float>(C.Variant);
        Out[17] = C.bChip ? 1.f : 0.f;
        Out[18] = C.bIsEmergencyFallback ? 1.f : 0.f;
        Out[19] = C.bPostProcessed ? 1.f : 0.f;
    }

    inline uint64_t HashFloatSpanFNV1a64(std::span<const float> Values)
    {
        uint64_t H = 0xCBF29CE484222325ull;
        for (float Raw : Values)
        {
            const float Clean = (Raw == 0.f) ? 0.f : Raw;
            const auto* Bytes = reinterpret_cast<const uint8_t*>(&Clean);
            for (std::size_t B = 0; B < sizeof(float); ++B)
            {
                H ^= static_cast<uint64_t>(Bytes[B]);
                H *= 0x100000001B3ull;
            }
        }
        return H;
    }

    inline uint64_t ComputeObservationHashV1(const FObservationV1& Obs)
    {
        std::array<float, ObservationFeatureDimV1> Feats{};
        ExtractObservationFeaturesV1(Obs, Feats);
        return HashFloatSpanFNV1a64(Feats);
    }

    struct FPolicyProposal
    {
        uint32_t CandidateId = 0;
        float EstimatedExecuteProb = 0.f;
        float EstimatedQ = 0.f;
        float Confidence = 0.f;
        float ElapsedUs = 0.f;
    };

    class IPolicy
    {
    public:
        virtual ~IPolicy() = default;
        virtual uint64_t PolicyHash() const = 0;
        virtual uint64_t ExpectedSchemaHash() const = 0;
        // Pure, const, zero-RNG, zero-heap-allocation, thread-safe selector.
        virtual bool Choose(const FObservationV1& Obs,
                            const FPolicyCandidateView* Candidates,
                            std::size_t Count,
                            FPolicyProposal& Out) const = 0;
    };

    struct FChoiceTrace
    {
        uint32_t Id = 0;
        EChoice Action = EChoice::Wait;
        int32_t Receiver = -1;
        Vec3 Target{};
        float Power = 0.f;
        float Safety = 0.f;
        float LegacyScore = -100.f;
        float ContinuationDelta = 0.f;
        uint8_t Skill = 0;
        uint8_t Variant = 0;
        bool Chip = false;
        bool Legal = true;
        bool PostProcessed = false;
        bool IsFallback = false;
        bool HasContinuation = false;
    };

    struct FDecisionTrace
    {
        uint32_t Serial = 0;
        uint32_t WorldStep = 0;
        int32_t Half = 1;
        int32_t ClockTicks = 0;
        int32_t Actor = -1;
        int32_t ActorTeam = 0;
        EDecisionContext Context = EDecisionContext::OpenPlay;
        ESetPieceType Restart = ESetPieceType::None;
        uint32_t RandomStateBefore = 0;
        uint32_t RandomStateAfter = 0;
        Vec3 BallPosition{};
        FBallChoice LegacySelected{};
        FBallChoice FinalSelected{};
        uint32_t LegacyCandidateId = UINT32_MAX;
        uint32_t SelectedCandidateId = UINT32_MAX;
        uint32_t ProposedCandidateId = UINT32_MAX;
        int32_t ActualReceiver = -1;
        bool bSkillExecuted = false;
        EFallbackReason Fallback = EFallbackReason::PolicyOff;
        float ProposedQ = 0.f;
        float ProposedExecProb = 0.f;
        float ElapsedUs = 0.f;
        uint64_t ObsHash = 0;
        uint64_t PolicyHash = 0;
        std::array<FChoiceTrace, MaxPolicyCandidates> Choices{};
        std::array<uint32_t, static_cast<std::size_t>(ERuleRejectCode::Count)> RejectCounts{};
        uint8_t Count = 0;
        bool Truncated = false;
    };

    // Fixed-size stack collector for single-pass candidate capture inside ReadPlay / Header.
    struct FDecisionCollector
    {
        bool bActive = false;
        bool bTruncated = false;
        uint32_t NextId = 0;
        uint8_t Count = 0;
        float AttackDir = 1.f;
        int32_t ActorTeam = 0;
        std::array<FPolicyCandidateView, MaxPolicyCandidates> Items{};
        std::array<uint32_t, static_cast<std::size_t>(ERuleRejectCode::Count)> RejectCounts{};

        void Reset(bool bEnable, float InAttackDir, int32_t InActorTeam)
        {
            bActive = bEnable;
            bTruncated = false;
            NextId = 0;
            Count = 0;
            AttackDir = InAttackDir;
            ActorTeam = InActorTeam;
            RejectCounts = {};
        }

        void RecordReject(ERuleRejectCode Code)
        {
            if (!bActive) return;
            const auto Idx = static_cast<std::size_t>(Code);
            if (Idx < RejectCounts.size()) ++RejectCounts[Idx];
        }

        static int KeepPriority(const FPolicyCandidateView& X)
        {
            if (X.bIsLegacySelected) return 4;
            if (X.bIsEmergencyFallback) return 3;
            if (X.bPostProcessed) return 2;
            return 1;
        }

        static bool IsBetterKeep(const FPolicyCandidateView& A, const FPolicyCandidateView& B)
        {
            const int PA = KeepPriority(A);
            const int PB = KeepPriority(B);
            if (PA != PB) return PA > PB;
            const bool FinA = std::isfinite(A.LegacyScore);
            const bool FinB = std::isfinite(B.LegacyScore);
            if (FinA != FinB) return FinA;
            if (FinA && A.LegacyScore != B.LegacyScore) return A.LegacyScore > B.LegacyScore;
            return A.Id < B.Id;
        }

        uint32_t Add(const FPolicyCandidateView& Raw)
        {
            if (!bActive) return UINT32_MAX;
            FPolicyCandidateView Cand = Raw;
            Cand.Id = NextId++;
            Cand.ReceiverRel = (Cand.Receiver >= 0 && Cand.Receiver < 22)
                ? ((Cand.Receiver / 11 == ActorTeam) ? (Cand.Receiver % 11) : (11 + (Cand.Receiver % 11)))
                : -1;
            Cand.CanonicalTarget = {AttackDir * Cand.Target.X, AttackDir * Cand.Target.Y, Cand.Target.Z};
            if (Count < MaxPolicyCandidates)
            {
                Items[Count++] = Cand;
                return Cand.Id;
            }
            bTruncated = true;
            std::size_t WorstIdx = 0;
            for (std::size_t I = 1; I < MaxPolicyCandidates; ++I)
            {
                if (IsBetterKeep(Items[WorstIdx], Items[I])) WorstIdx = I;
            }
            if (IsBetterKeep(Cand, Items[WorstIdx]))
            {
                Items[WorstIdx] = Cand;
                return Cand.Id;
            }
            return UINT32_MAX;
        }

        FPolicyCandidateView* FindMutableById(uint32_t Id)
        {
            if (!bActive || Id == UINT32_MAX) return nullptr;
            for (std::size_t I = 0; I < Count; ++I)
                if (Items[I].Id == Id) return &Items[I];
            return nullptr;
        }

        const FPolicyCandidateView* FindById(uint32_t Id) const
        {
            if (!bActive || Id == UINT32_MAX) return nullptr;
            for (std::size_t I = 0; I < Count; ++I)
                if (Items[I].Id == Id) return &Items[I];
            return nullptr;
        }

        static bool MatchesChoice(const FPolicyCandidateView& Cand, const FBallChoice& Choice)
        {
            return Cand.Action == Choice.Action &&
                   Cand.Receiver == Choice.Receiver &&
                   Cand.bChip == Choice.Chip &&
                   Cand.Skill == Choice.Skill &&
                   std::fabs(Cand.Target.X - Choice.Target.X) < 1e-3f &&
                   std::fabs(Cand.Target.Y - Choice.Target.Y) < 1e-3f &&
                   std::fabs(Cand.Target.Z - Choice.Target.Z) < 1e-3f;
        }

        uint32_t MarkLegacySelected(const FBallChoice& Legacy, uint32_t HintId)
        {
            if (!bActive) return UINT32_MAX;
            for (std::size_t I = 0; I < Count; ++I) Items[I].bIsLegacySelected = false;
            if (auto* Hit = FindMutableById(HintId))
            {
                if (MatchesChoice(*Hit, Legacy))
                {
                    Hit->bIsLegacySelected = true;
                    return Hit->Id;
                }
            }
            for (std::size_t I = 0; I < Count; ++I)
            {
                if (MatchesChoice(Items[I], Legacy))
                {
                    Items[I].bIsLegacySelected = true;
                    return Items[I].Id;
                }
            }
            // Legacy winner was evicted under >64 truncation or synthesized directly: force-preserve it.
            FPolicyCandidateView Fallback;
            Fallback.Action = Legacy.Action;
            Fallback.Receiver = Legacy.Receiver;
            Fallback.Target = Legacy.Target;
            Fallback.Power = Legacy.Power;
            Fallback.Safety = Legacy.Safety;
            Fallback.LegacyScore = Legacy.Score;
            Fallback.Skill = Legacy.Skill;
            Fallback.bChip = Legacy.Chip;
            Fallback.bLegal = true;
            Fallback.bIsEmergencyFallback = (Legacy.Action == EChoice::Clear || Legacy.Action == EChoice::Protect);
            Fallback.bIsLegacySelected = true;
            return Add(Fallback);
        }
    };
}
