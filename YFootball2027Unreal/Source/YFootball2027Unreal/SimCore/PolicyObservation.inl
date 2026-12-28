// Included inside namespace YSim in SimMatchCore.cpp.
// Strictly read-only, zero RNG, zero heap allocation, zero hidden-state leakage:
// NEVER reads RngState, PendingShot.bHitTarget, opponent FTeamPlan::{Destination,Outlet,Opening,Scanning},
// or opponent AI.Orders.

static float QuantizeCoarseAbilityBucket(int32_t OVR)
{
    const float Norm = ClampF((static_cast<float>(OVR) - 40.f) / 60.f, 0.f, 1.f);
    return std::round(Norm * 5.f) * 0.2f;
}

static bool IsHardPolicyError(EFallbackReason Reason)
{
    switch (Reason)
    {
    case EFallbackReason::NulloptReturned:
    case EFallbackReason::UnknownCandidateId:
    case EFallbackReason::CandidateIllegal:
    case EFallbackReason::NonFiniteValue:
    case EFallbackReason::BudgetExceeded:
    case EFallbackReason::SchemaMismatch:
        return true;
    default:
        return false;
    }
}

FObservationV1 FSimMatchWorld::BuildObservationV1(const FSimPlayer& Actor,
                                                    EDecisionContext Context,
                                                    ESetPieceType Restart,
                                                    float NearestOppDist,
                                                    float Pressure,
                                                    bool bMirrorY) const
{
    FObservationV1 Obs;
    Obs.SchemaVersion = ObservationSchemaV1;
    Obs.SchemaHash = ObservationSchemaV1Hash;
    Obs.bMirroredY = bMirrorY;

    const int32_t Team = Actor.Team;
    const float Dir = Team ? -static_cast<float>(HomeAttackDir) : static_cast<float>(HomeAttackDir);
    const float MY = bMirrorY ? -1.f : 1.f;
    const auto& OwnPlan = AI.Team[Team];
    const auto& OwnTac = Config.Tactics[Team];
    const auto& Ctrl = AI.Control;

    // Match context (13)
    Obs.Half = Half;
    Obs.ClockTicks = Clock().Ticks;
    Obs.AddedSeconds = AddedSeconds();
    Obs.MatchMinutes = MatchMinutes;
    Obs.OwnGoals = (Team == 0) ? HomeGoals : AwayGoals;
    Obs.OppGoals = (Team == 0) ? AwayGoals : HomeGoals;
    int32_t OwnRed = 0, OppRed = 0;
    for (const auto& Pl : Players)
    {
        if (!Pl.Unavailable()) continue;
        if (Pl.Team == Team) ++OwnRed;
        else ++OppRed;
    }
    Obs.OwnSentOff = OwnRed;
    Obs.OppSentOff = OppRed;
    Obs.Water = Water;
    Obs.LooseSnow = LooseSnow;
    Obs.DifficultyTier = Config.DifficultyTier;
    Obs.bOfficial = (Config.RealDurationMinutes == FSimMatchConfig::StandardMinutes);

    // Actor & decision context (9)
    Obs.Actor = Actor.Index;
    Obs.ActorSlot = Actor.Slot;
    Obs.ActorTeam = Team;
    Obs.Context = Context;
    Obs.Restart = Restart;
    Obs.OnBallSec = (AI.Owner == Actor.Index) ? AI.OnBall : 0.f;
    Obs.NearestOppDist = NearestOppDist;
    Obs.Pressure = Pressure;
    Obs.OffsideLineX = OffsideLine(Team);
    Obs.bPreScannedForActor = (AI.PreScannedPlayer == Actor.Index);

    // Own tactics snapshot (10; NEVER reads AI.Team[1 - Team])
    Obs.OwnPhase = OwnPlan.Phase;
    Obs.OwnStyle = OwnTac.Style;
    Obs.OwnMentality = OwnTac.Mentality;
    Obs.OwnPressing = OwnTac.Pressing;
    Obs.OwnTempo = OwnTac.Tempo;
    Obs.OwnWidth = OwnTac.Width;
    Obs.OwnRisk = OwnPlan.Risk;
    Obs.OwnDirect = OwnPlan.Direct;
    Obs.OwnWide = OwnPlan.Wide;
    Obs.OwnRecycles = OwnPlan.Recycles;

    // Ball state (15; HomeShareHeuristic is explicitly heuristic, NOT probability)
    Obs.BallPos = {Dir * Ball.Pos.X, Dir * MY * Ball.Pos.Y, Ball.Pos.Z};
    Obs.BallVel = {Dir * Ball.Vel.X, Dir * MY * Ball.Vel.Y, Ball.Vel.Z};
    // Axial vector under 180° Z rotation (Dir) and Y reflection (MY):
    Obs.BallSpin = {Dir * MY * Ball.Spin.X, Dir * Ball.Spin.Y, MY * Ball.Spin.Z};
    Obs.BallSituation = Ctrl.Kind;
    Obs.BallHolder = Ctrl.Holder;
    Obs.BallHolderRel = (Ctrl.Holder >= 0 && Ctrl.Holder < 22)
        ? ((Players[Ctrl.Holder].Team == Team) ? Players[Ctrl.Holder].Slot : (11 + Players[Ctrl.Holder].Slot))
        : -1;
    Obs.BallAdvantage = (Ctrl.Advantage < 0) ? -1 : ((Ctrl.Advantage == Team) ? 0 : 1);
    Obs.HomeShareHeuristic = Ctrl.Share(Team);
    Obs.bBallContested = Ctrl.Contested;
    Obs.bBallStable = Ctrl.Stable;

    // 22 players: [0..10] own detailed, [11..21] opponent visible-only
    for (int32_t Side = 0; Side < 2; ++Side)
    {
        const int32_t WorldTeam = (Side == 0) ? Team : (1 - Team);
        for (int32_t Slot = 0; Slot < 11; ++Slot)
        {
            const auto& Src = Players[WorldTeam * 11 + Slot];
            auto& Dst = Obs.Players[static_cast<std::size_t>(Side * 11 + Slot)];
            Dst.Index = Src.Index;
            Dst.Team = Side;
            Dst.Slot = Src.Slot;
            Dst.bIsGK = Src.Profile.bIsGK;
            Dst.bSentOff = Src.Unavailable();
            Dst.bLeftFoot = bMirrorY ? !Src.Profile.LeftFoot : Src.Profile.LeftFoot;
            Dst.RoleCode = Src.Profile.RoleCode;
            Dst.RoleDetail = Src.Profile.RoleDetail;
            Dst.PosX = Dir * Src.Pos.X;
            Dst.PosY = Dir * MY * Src.Pos.Y;
            Dst.VelX = Dir * Src.Vel.X;
            Dst.VelY = Dir * MY * Src.Vel.Y;
            Dst.FacingX = Dir * std::cos(Src.FacingYawRad);
            Dst.FacingY = Dir * MY * std::sin(Src.FacingYawRad);
            Dst.Stamina = Src.Stamina;
            Dst.CoarseAbilityBucket = QuantizeCoarseAbilityBucket(Src.Profile.OVR);

            if (Side == 0)
            {
                const auto& A = Src.Profile;
                Dst.bOwnDetailed = true;
                Dst.ProficiencyMul = A.ProficiencyMul;
                Dst.Speed = A.Speed;
                Dst.Burst = A.Burst;
                Dst.Strength = A.Strength;
                Dst.Balance = A.Balance;
                Dst.Agility = A.Agility;
                Dst.Dribbling = A.Dribbling;
                Dst.BallControl = A.BallControl;
                Dst.FirstTouch = A.FirstTouch;
                Dst.ShortPass = A.ShortPass;
                Dst.LongPass = A.LongPass;
                Dst.ThroughPass = A.ThroughPass;
                Dst.Crossing = A.Crossing;
                Dst.Finishing = A.Finishing;
                Dst.LongShot = A.LongShot;
                Dst.ShotPower = A.ShotPower;
                Dst.FootPower = A.FootPower;
                Dst.Heading = A.Heading;
                Dst.Jumping = A.Jumping;
                Dst.Vision = A.Vision;
                Dst.Positioning = A.Positioning;
                Dst.Tackling = A.Tackling;
                Dst.Interception = A.Interception;
                Dst.Marking = A.Marking;
                Dst.DefAwareness = A.DefAwareness;
                Dst.DefEngagement = A.DefEngagement;
                Dst.GKAwareness = A.GKAwareness;
                Dst.GKCatching = A.GKCatching;
                Dst.GKReflexes = A.GKReflexes;
                Dst.GKReach = A.GKReach;
                Dst.GKSaving = A.GKSaving;
                Dst.AssignedTask = static_cast<int32_t>(AI.Orders[Src.Index].Job);
            }
            else
            {
                Dst.bOwnDetailed = false;
                Dst.AssignedTask = -1;
            }
        }
    }

    // Diagnostic-only; never included in ExtractObservationFeaturesV1.
    Obs.KickoffChemBonusPctDiag = 0.f;
    return Obs;
}

FBallChoice FSimMatchWorld::FinalizeDecisionCollector(const FSimPlayer& Actor,
                                                      EDecisionContext Context,
                                                      ESetPieceType Restart,
                                                      FDecisionCollector& Collector,
                                                      const FBallChoice& LegacySelected,
                                                      uint32_t LegacyHintId,
                                                      uint32_t RngBefore,
                                                      uint32_t RngAfter,
                                                      float NearestOppDist,
                                                      float Pressure)
{
    if (!Collector.bActive)
    {
        bHasPendingDecisionTrace = false;
        return LegacySelected;
    }

    const uint32_t LegacyId = Collector.MarkLegacySelected(LegacySelected, LegacyHintId);
    const bool bLegacyFound = (Collector.FindById(LegacyId) != nullptr);

    FDecisionTrace Trace;
    Trace.WorldStep = WorldStepCounter;
    Trace.Half = Half;
    Trace.ClockTicks = Clock().Ticks;
    Trace.Actor = Actor.Index;
    Trace.ActorTeam = Actor.Team;
    Trace.Context = Context;
    Trace.Restart = Restart;
    Trace.RandomStateBefore = RngBefore;
    Trace.RandomStateAfter = RngAfter;
    Trace.BallPosition = Ball.Pos;
    Trace.LegacySelected = LegacySelected;
    Trace.FinalSelected = LegacySelected;
    Trace.LegacyCandidateId = LegacyId;
    Trace.SelectedCandidateId = LegacyId;
    Trace.Count = Collector.Count;
    Trace.Truncated = Collector.bTruncated;
    Trace.RejectCounts = Collector.RejectCounts;
    for (std::size_t I = 0; I < Collector.Count; ++I)
    {
        const auto& Src = Collector.Items[I];
        Trace.Choices[I] = {
            Src.Id, Src.Action, Src.Receiver, Src.Target, Src.Power, Src.Safety, Src.LegacyScore,
            Src.ContinuationDelta, Src.Skill, Src.Variant, Src.bChip, Src.bLegal, Src.bPostProcessed,
            Src.bIsEmergencyFallback, Src.bHasContinuation
        };
    }

    const EPolicyMode Mode = ActivePolicyMode;
    const bool bIsHumanActor = (Config.bHumanControlsHome && Actor.Team == 0 && Actor.Index == HumanControlledIdx);
    const bool bNeedObs = Config.bTraceDecisions || (Mode != EPolicyMode::Off && !bIsHumanActor);
    FObservationV1 Obs{};
    if (bNeedObs)
    {
        Obs = BuildObservationV1(Actor, Context, Restart, NearestOppDist, Pressure, false);
        Trace.ObsHash = ComputeObservationHashV1(Obs);
    }

    FBallChoice Chosen = LegacySelected;
    if (Mode == EPolicyMode::Off || bIsHumanActor)
    {
        Trace.Fallback = PolicyCircuitBroken ? EFallbackReason::AutoCircuitBreak : EFallbackReason::PolicyOff;
    }
    else if (!Config.Policy)
    {
        Trace.Fallback = EFallbackReason::NullPolicy;
        RecordAnomaly(EAnomalyFlags::DecisionFallback, LastBallEventId, CurrentShotId,
                      static_cast<int32_t>(Trace.Fallback));
    }
    else if (Config.Policy->ExpectedSchemaHash() != ObservationSchemaV1Hash)
    {
        Trace.PolicyHash = Config.Policy->PolicyHash();
        Trace.Fallback = EFallbackReason::SchemaMismatch;
        RecordAnomaly(EAnomalyFlags::DecisionFallback, LastBallEventId, CurrentShotId,
                      static_cast<int32_t>(Trace.Fallback));
    }
    else if (Mode == EPolicyMode::Enabled &&
             !(Context == EDecisionContext::OpenPlay ||
               (Context == EDecisionContext::Keeper && Config.bEnableKeeperPolicyHead)))
    {
        Trace.PolicyHash = Config.Policy->PolicyHash();
        Trace.Fallback = EFallbackReason::UnsupportedContext;
        // Expected OpenPlay-only mode restriction; do NOT raise DecisionFallback anomaly noise.
    }
    else
    {
        Trace.PolicyHash = Config.Policy->PolicyHash();
        FPolicyProposal Proposal;
        const auto T0 = std::chrono::steady_clock::now();
        const bool bOk = Config.Policy->Choose(Obs, Collector.Items.data(), Collector.Count, Proposal);
        const auto T1 = std::chrono::steady_clock::now();
        const float WallUs = std::chrono::duration<float, std::micro>(T1 - T0).count();
        Trace.ElapsedUs = std::isfinite(Proposal.ElapsedUs) && Proposal.ElapsedUs > WallUs
            ? Proposal.ElapsedUs : WallUs;
        Trace.ProposedQ = Proposal.EstimatedQ;
        Trace.ProposedExecProb = Proposal.EstimatedExecuteProb;
        if (bOk) Trace.ProposedCandidateId = Proposal.CandidateId;

        EFallbackReason Err = EFallbackReason::None;
        const FPolicyCandidateView* Found = nullptr;
        if (!bOk)
        {
            Err = EFallbackReason::NulloptReturned;
        }
        else if (!std::isfinite(Proposal.EstimatedExecuteProb) ||
                 !std::isfinite(Proposal.EstimatedQ) ||
                 !std::isfinite(Proposal.Confidence) ||
                 !std::isfinite(Trace.ElapsedUs))
        {
            Err = EFallbackReason::NonFiniteValue;
        }
        else if (Trace.ElapsedUs > Config.PolicyBudgetUs)
        {
            Err = EFallbackReason::BudgetExceeded;
        }
        else if (Collector.bTruncated)
        {
            Err = EFallbackReason::CandidatesTruncated;
        }
        else if (!bLegacyFound)
        {
            Err = EFallbackReason::LegacyMissingInList;
        }
        else
        {
            Found = Collector.FindById(Proposal.CandidateId);
            if (!Found) Err = EFallbackReason::UnknownCandidateId;
            else if (!Found->bLegal) Err = EFallbackReason::CandidateIllegal;
        }

        if (Mode == EPolicyMode::Shadow)
        {
            // Shadow mode NEVER mutates Chosen, RngState, or ActivePolicyMode.
            Trace.Fallback = (Err == EFallbackReason::None) ? EFallbackReason::ShadowMode : Err;
            Trace.SelectedCandidateId = LegacyId;
            if (Err != EFallbackReason::None)
            {
                ++PolicyFallbackTotal;
                RecordAnomaly(EAnomalyFlags::DecisionFallback, LastBallEventId, CurrentShotId,
                              static_cast<int32_t>(Err));
            }
        }
        else // EPolicyMode::Enabled && allowed context (OpenPlay, or opt-in Keeper head)
        {
            if (Err == EFallbackReason::None && Found)
            {
                PolicyFallbackStreak = 0;
                Trace.Fallback = EFallbackReason::None;
                Trace.SelectedCandidateId = Found->Id;
                Chosen = {Found->Action, Found->Receiver, Found->Target, Found->LegacyScore,
                          Found->Safety, Found->Power, Found->Skill, Found->bChip};
                Trace.FinalSelected = Chosen;
            }
            else
            {
                ++PolicyFallbackTotal;
                Trace.Fallback = Err;
                Trace.SelectedCandidateId = LegacyId;
                RecordAnomaly(EAnomalyFlags::DecisionFallback, LastBallEventId, CurrentShotId,
                              static_cast<int32_t>(Err));
                if (IsHardPolicyError(Err))
                {
                    ++PolicyFallbackStreak;
                    if (Config.PolicyFallbackLimit > 0 &&
                        PolicyFallbackStreak >= Config.PolicyFallbackLimit)
                    {
                        ActivePolicyMode = EPolicyMode::Off;
                        PolicyCircuitBroken = true;
                        Trace.Fallback = EFallbackReason::AutoCircuitBreak;
                        RecordAnomaly(EAnomalyFlags::DecisionFallback, LastBallEventId, CurrentShotId,
                                      static_cast<int32_t>(EFallbackReason::AutoCircuitBreak));
                    }
                }
            }
        }
    }

    if (Mode == EPolicyMode::Enabled && Trace.Fallback == EFallbackReason::SchemaMismatch &&
        Config.PolicyFallbackLimit > 0)
    {
        ++PolicyFallbackTotal;
        ++PolicyFallbackStreak;
        if (PolicyFallbackStreak >= Config.PolicyFallbackLimit)
        {
            ActivePolicyMode = EPolicyMode::Off;
            PolicyCircuitBroken = true;
            Trace.Fallback = EFallbackReason::AutoCircuitBreak;
            RecordAnomaly(EAnomalyFlags::DecisionFallback, LastBallEventId, CurrentShotId,
                          static_cast<int32_t>(EFallbackReason::AutoCircuitBreak));
        }
    }

    PendingDecisionTrace = Trace;
    bHasPendingDecisionTrace = true;
    return Chosen;
}
