// Included inside namespace YSim in SimMatchCore.cpp right after TeamShape.inl.
// Zero heap allocation, zero RNG, strictly gated by Config.bEnableTeamShapeTemplates.
// Operates on existing 8 phases / 19 tasks / formation anchors (never 22 free coordinates).
namespace Tactics
{
    static constexpr int MaxShapeAssign = 10;

    struct FReachEllipse
    {
        Vec3 Center{};
        float SemiMajor = 0.7f;
        float SemiMinor = 0.7f;
        Vec3 Axis{1.f, 0.f, 0.f};
    };

    inline FReachEllipse ComputeReachEllipse(const FSimPlayer& P, float T)
    {
        FReachEllipse E;
        const float Horizon = std::max(0.f, T);
        const float Speed = TopSpeed(P);
        const float Accel = 4.2f + .037f * P.Profile.Burst;
        const float V = P.Vel.Len2D();
        E.Axis = (V > 0.25f) ? P.Vel.Norm2D() : Vec3(std::cos(P.FacingYawRad), std::sin(P.FacingYawRad), 0.f);
        E.Center = P.Pos + P.Vel * (0.55f * Horizon);
        const float CruiseLimit = Speed * Horizon;
        const float RawTravel = V * Horizon + 0.5f * Accel * Horizon * Horizon;
        E.SemiMajor = std::max(0.7f, std::min(RawTravel, CruiseLimit + 0.7f));
        E.SemiMinor = std::max(0.7f, 0.72f * E.SemiMajor);
        return E;
    }

    inline bool PointInReachEllipse(const FReachEllipse& E, const Vec3& Pt)
    {
        const Vec3 Rel = Pt - E.Center;
        const Vec3 Perp(-E.Axis.Y, E.Axis.X, 0.f);
        const float U = Vec3::Dot2D(Rel, E.Axis) / std::max(0.01f, E.SemiMajor);
        const float V = Vec3::Dot2D(Rel, Perp) / std::max(0.01f, E.SemiMinor);
        return (U * U + V * V) <= 1.0f;
    }

    // DeltaT(x) = min_opp T_opp(x) - min_own T_own(x) (positive => own team reaches first).
    inline float DeltaReachTime(const FSimMatchWorld& W, int OwnTeam, const Vec3& Spot)
    {
        float BestOwn = 99.f;
        float BestOpp = 99.f;
        for (int I = 0; I < 22; ++I)
        {
            const auto& P = W.Players[I];
            if (P.Unavailable()) continue;
            const float Arr = Arrival(P, Spot);
            if (P.Team == OwnTeam) BestOwn = std::min(BestOwn, Arr);
            else BestOpp = std::min(BestOpp, Arr);
        }
        return BestOpp - BestOwn;
    }

    inline float ComputeSwitchPenalty(int32_t DwellTicks, float BaseSwitch = 1.6f)
    {
        const float DwellSec = static_cast<float>(std::max(0, DwellTicks)) * SimFixedDt;
        return BaseSwitch * std::exp(-DwellSec / 0.6f);
    }

    struct FAssignResult
    {
        std::array<int, MaxShapeAssign> Match{};
        float TotalCost = 0.f;
        bool Valid = true;
    };

    // Fixed-stack O(N^3) Hungarian algorithm for N <= 10 (zero heap allocation, exact global min).
    inline FAssignResult SolveTaskAssignmentHungarian(
        const std::array<std::array<float, MaxShapeAssign>, MaxShapeAssign>& Cost, int N)
    {
        FAssignResult Res;
        Res.Match.fill(-1);
        if (N <= 0 || N > MaxShapeAssign) { Res.Valid = (N == 0); return Res; }
        for (int R = 0; R < N; ++R)
            for (int C = 0; C < N; ++C)
                if (!std::isfinite(Cost[R][C])) { Res.Valid = false; return Res; }

        constexpr int Dim = MaxShapeAssign + 1;
        constexpr double Inf = 1e30;
        std::array<double, Dim> U{};
        std::array<double, Dim> V{};
        std::array<int, Dim> P{};
        std::array<int, Dim> Way{};

        for (int I = 1; I <= N; ++I)
        {
            P[0] = I;
            int J0 = 0;
            std::array<double, Dim> MinV{};
            std::array<bool, Dim> Used{};
            MinV.fill(Inf);
            do
            {
                Used[J0] = true;
                const int I0 = P[J0];
                double Delta = Inf;
                int J1 = 0;
                for (int J = 1; J <= N; ++J)
                {
                    if (Used[J]) continue;
                    const double Cur = static_cast<double>(Cost[I0 - 1][J - 1]) - U[I0] - V[J];
                    if (Cur < MinV[J])
                    {
                        MinV[J] = Cur;
                        Way[J] = J0;
                    }
                    if (MinV[J] < Delta)
                    {
                        Delta = MinV[J];
                        J1 = J;
                    }
                }
                for (int J = 0; J <= N; ++J)
                {
                    if (Used[J])
                    {
                        U[P[J]] += Delta;
                        V[J] -= Delta;
                    }
                    else
                    {
                        MinV[J] -= Delta;
                    }
                }
                J0 = J1;
            } while (P[J0] != 0);

            do
            {
                const int J1 = Way[J0];
                P[J0] = P[J1];
                J0 = J1;
            } while (J0 != 0);
        }

        double Total = 0.0;
        for (int J = 1; J <= N; ++J)
        {
            if (P[J] >= 1 && P[J] <= N)
            {
                Res.Match[P[J] - 1] = J - 1;
                Total += static_cast<double>(Cost[P[J] - 1][J - 1]);
            }
        }
        Res.TotalCost = static_cast<float>(Total);
        return Res;
    }

    // Deterministic O(N^2) greedy assignment baseline for A/B comparison.
    inline FAssignResult SolveTaskAssignmentGreedy(
        const std::array<std::array<float, MaxShapeAssign>, MaxShapeAssign>& Cost, int N)
    {
        FAssignResult Res;
        Res.Match.fill(-1);
        if (N <= 0 || N > MaxShapeAssign) { Res.Valid = (N == 0); return Res; }
        for (int R = 0; R < N; ++R)
            for (int C = 0; C < N; ++C)
                if (!std::isfinite(Cost[R][C])) { Res.Valid = false; return Res; }

        std::array<bool, MaxShapeAssign> RowUsed{};
        std::array<bool, MaxShapeAssign> ColUsed{};
        float Total = 0.f;
        for (int Step = 0; Step < N; ++Step)
        {
            int BestR = -1, BestC = -1;
            float BestVal = 1e30f;
            for (int R = 0; R < N; ++R)
            {
                if (RowUsed[R]) continue;
                for (int C = 0; C < N; ++C)
                {
                    if (ColUsed[C]) continue;
                    if (Cost[R][C] < BestVal)
                    {
                        BestVal = Cost[R][C];
                        BestR = R;
                        BestC = C;
                    }
                }
            }
            if (BestR < 0 || BestC < 0) { Res.Valid = false; return Res; }
            RowUsed[BestR] = true;
            ColUsed[BestC] = true;
            Res.Match[BestR] = BestC;
            Total += BestVal;
        }
        Res.TotalCost = Total;
        return Res;
    }

    // 4-target safe off-ball run score U_run(i, x).
    inline float ScoreOffBallRun(const FSimMatchWorld& W, const FSimPlayer& P,
                                 const Vec3& WorldSpot, float Dir, float OffsideLineX,
                                 bool bIsAnchor)
    {
        const float LocalX = WorldSpot.X * Dir;
        const float Gap = Space(W, P.Team, WorldSpot, 0.35f);
        const float DtAdvantage = ClampF(DeltaReachTime(W, P.Team, WorldSpot), -2.f, 2.f);
        const float PassLane = Lane(W, P.Team, W.Ball.Pos, WorldSpot,
                                    std::max(0.15f, (WorldSpot - W.Ball.Pos).Len2D() / 16.f), 0.18f, false);
        const float DeltaPVPass = 0.45f * PassLane + 0.35f * Unit((Gap - 1.2f) / 4.5f) + 0.20f * Unit((DtAdvantage + 1.f) / 2.f);
        const float DX = std::max(0.1f, PitchHalfX - LocalX);
        const float Range = std::sqrt(DX * DX + WorldSpot.Y * WorldSpot.Y);
        const float DeltaPVThird = 0.55f * Unit(1.f - Range / 48.f) + 0.45f * Unit((LocalX + 10.f) / 55.f);
        const Vec3 BallToSpot = (WorldSpot - W.Ball.Pos).Norm2D();
        const Vec3 GoalDir = (Vec3(Dir * PitchHalfX, 0.f, 0.f) - W.Ball.Pos).Norm2D();
        const float Align = std::fabs(Vec3::Dot2D(BallToSpot, GoalDir));
        const float BlockLane = (Align > 0.94f && (WorldSpot - W.Ball.Pos).Len2D() < 12.f) ? -0.35f : 0.20f * Unit(Gap / 5.f);
        const float OffsideRisk = Unit((LocalX - (OffsideLineX - 2.2f)) / 2.0f);
        float SpacingPenalty = 0.f;
        for (int I = P.Team * 11 + 1; I < P.Team * 11 + 11; ++I)
        {
            if (I == P.Index || W.Players[I].Unavailable()) continue;
            const float DistMate = (W.Players[I].Pos - WorldSpot).Len2D();
            if (DistMate < 6.0f) SpacingPenalty = std::max(SpacingPenalty, Unit((6.0f - DistMate) / 4.0f));
        }
        const float RunDist = (WorldSpot - P.Pos).Len2D();
        const float Fatigue = 1.f - Unit((P.Stamina - 20.f) / 80.f);
        const float StaminaCost = Unit(RunDist / 18.f) * (0.4f + 0.6f * Fatigue);
        // Momentum & anchor continuity prevent ping-pong reversals across 9-tick refreshes.
        const float Speed = P.Vel.Len2D();
        const float Momentum = (Speed > 1.0f && RunDist > 0.5f)
            ? 0.18f * std::max(0.f, Vec3::Dot2D(P.Vel.Norm2D(), (WorldSpot - P.Pos).Norm2D())) : 0.f;
        const float AnchorBonus = bIsAnchor ? 0.25f : 0.f;
        return 0.42f * DeltaPVPass + 0.28f * DeltaPVThird + 0.16f * BlockLane
             - 0.34f * OffsideRisk - 0.30f * SpacingPenalty - 0.18f * StaminaCost
             + Momentum + AnchorBonus;
    }

    // Defensive local task value U_def(i, task). Pressing slider adjusts threshold/weight only.
    inline float ScoreDefensiveTask(const FSimMatchWorld& /*W*/, const FSimPlayer& P,
                                    ETask Job, const Vec3& Target, float PressSlider)
    {
        const float Arr = Arrival(P, Target);
        const float Engage = Ability(P.Profile.DefEngagement);
        const float Aware = Ability(P.Profile.DefAwareness);
        const float Tack = Ability(P.Profile.Tackling);
        const float PRegain = Unit(1.f - Arr / 3.5f) * (0.5f + 0.5f * Engage);
        const float DeltaVRegain = (Job == ETask::Press) ? (0.45f + 0.35f * PressSlider)
            : (Job == ETask::Cover) ? 0.36f : (Job == ETask::SecondBall) ? 0.32f : 0.24f;
        const float PBypass = (Job == ETask::Press) ? Unit(Arr / 2.8f) * (1.f - 0.4f * Aware) : 0.18f;
        const float DeltaVBreak = CentreBack(P) ? 0.65f : 0.40f;
        const float PFoul = (Job == ETask::Press) ? (0.06f + 0.08f * (1.f - Tack)) : 0.01f;
        const float DeltaE = (Job == ETask::Press ? 0.22f : 0.10f) * (1.5f - 0.5f * Unit(P.Stamina / 100.f));
        return PRegain * DeltaVRegain - PBypass * DeltaVBreak - 0.45f * PFoul - 0.25f * DeltaE;
    }

    struct FShapeTemplateCandidate
    {
        EShapeTemplate Kind = EShapeTemplate::BaseOriginal;
        std::array<FAssignment, MaxShapeAssign> Orders{}; // Indexed 0..9 -> slot 1..10
        int Presser = -1;
        int Cover = -1;
        float Score = -1e9f;
        bool Valid = false;
    };

    inline bool IsRestDefenseOrder(const FAssignment& Ord, const Vec3& OwnGoal, float Dir)
    {
        if (Ord.Job == ETask::Guard || Ord.Job == ETask::Cover) return true;
        const float OwnDepth = (Ord.Target.X - OwnGoal.X) * Dir;
        // Align rest-defense threshold with AssignShape's CB ceiling (Local.X <= +8.0m).
        return OwnDepth <= PitchHalfX + 8.0f;
    }

    inline bool ValidateShapeTemplate(const FSimMatchWorld& W, int Team,
                                      const FShapeTemplateCandidate& Cand,
                                      const std::array<bool, MaxShapeAssign>& Fixed,
                                      bool bNeedSecondBall, int RestDefMin, int ActiveOutfield,
                                      int ChaserIdx, int ReceiverIdx)
    {
        const int Begin = 11 * Team + 1;
        const float Dir = Team ? -float(W.HomeAttackDir) : float(W.HomeAttackDir);
        const Vec3 OwnGoal(-Dir * PitchHalfX, 0.f, 0.f);
        int PressCount = 0, CoverCount = 0, SecondCount = 0, RestCount = 0;
        int PressIdx = -1, CoverIdx = -1;
        int EligibleSecondPool = 0;

        for (int S = 0; S < MaxShapeAssign; ++S)
        {
            const int Idx = Begin + S;
            const auto& P = W.Players[Idx];
            if (P.Unavailable()) continue;
            const auto& Ord = Cand.Orders[S];
            if (!std::isfinite(Ord.Target.X) || !std::isfinite(Ord.Target.Y) ||
                std::fabs(Ord.Target.X) > PitchHalfX + 0.5f ||
                std::fabs(Ord.Target.Y) > PitchHalfY + 0.5f)
                return false;
            if (static_cast<int>(Ord.Job) < 0 || static_cast<int>(Ord.Job) > static_cast<int>(ETask::BetweenLines))
                return false;
            if (Ord.Job == ETask::Press) { ++PressCount; PressIdx = Idx; }
            if (Ord.Job == ETask::Cover) { ++CoverCount; CoverIdx = Idx; }
            if (Ord.Job == ETask::SecondBall) ++SecondCount;
            if (IsRestDefenseOrder(Ord, OwnGoal, Dir)) ++RestCount;
            if (!Fixed[S] && Idx != ChaserIdx && Idx != ReceiverIdx &&
                Ord.Job != ETask::Press && Ord.Job != ETask::Cover)
                ++EligibleSecondPool;
        }
        if (PressCount > 1 || CoverCount > 1) return false;
        if (PressIdx >= 0 && CoverIdx >= 0 && PressIdx == CoverIdx) return false;
        if (bNeedSecondBall && EligibleSecondPool > 0 && SecondCount < 1) return false;
        const int RequiredRest = std::min(RestDefMin, std::max(0, ActiveOutfield - 1));
        if (RestCount < RequiredRest) return false;
        return true;
    }
}

void FSimMatchWorld::ApplyTeamShapeTemplates(int Team)
{
    using namespace Tactics;
    const int Begin = 11 * Team + 1;
    const float Dir = Team ? -float(HomeAttackDir) : float(HomeAttackDir);
    auto& Plan = AI.Team[Team];
    const auto& Ctrl = AI.Control;
    const bool bAttack = Ball.OwnerIdx >= 0 ? Players[Ball.OwnerIdx].Team == Team
        : (Plan.Phase == ETeamPhase::Contest && !Ctrl.Contested && Ctrl.Advantage >= 0
               ? Ctrl.Advantage == Team : AI.Possession == Team);
    const bool bNeedSecondBall = Ctrl.Contested || Ctrl.Kind == EBallSituation::Rebound ||
        Ctrl.Kind == EBallSituation::Aerial || Ctrl.Kind == EBallSituation::Loose ||
        Plan.Phase == ETeamPhase::Contest || (ActivePass.bActive && ActivePass.bIsClearance);
    const Vec3 OwnGoal(-Dir * PitchHalfX, 0.f, 0.f);

    // Track dwelling ticks since last AssignShape refresh (reset on team turnover).
    if (AI.LastShapeTurnovers[Team] != AI.Turnovers)
    {
        for (int S = 0; S < MaxShapeAssign; ++S) AI.TaskDwellTicks[Begin + S] = 0;
        AI.LastShapeTurnovers[Team] = AI.Turnovers;
    }
    const int32_t DeltaTicks = (WorldStepCounter > AI.LastShapeStep[Team])
        ? std::min<int32_t>(60, static_cast<int32_t>(WorldStepCounter - AI.LastShapeStep[Team])) : 1;
    AI.LastShapeStep[Team] = WorldStepCounter;

    // Identify fixed (non-reassignable) outfielders: sent-off, stunned, wind-up, ball owner, receiver.
    std::array<bool, MaxShapeAssign> Fixed{};
    std::array<int, MaxShapeAssign> FreeSlots{};
    int FreeCount = 0;
    int ActiveOutfield = 0;
    for (int S = 0; S < MaxShapeAssign; ++S)
    {
        const int Idx = Begin + S;
        const auto& P = Players[Idx];
        if (P.Unavailable()) { Fixed[S] = true; continue; }
        ++ActiveOutfield;
        const auto Job = AI.Orders[Idx].Job;
        if (P.StunTimer > 0.15f || P.WindTicks > 0 || Idx == Ball.OwnerIdx ||
            Job == ETask::Carry || Job == ETask::Receive || Idx == Plan.Receiver)
            Fixed[S] = true;
        else
            FreeSlots[FreeCount++] = S;
    }

    int CentralCBs = 0;
    for (int S = 0; S < MaxShapeAssign; ++S)
        if (!Players[Begin + S].Unavailable() && CentreBack(Players[Begin + S])) ++CentralCBs;
    const int RestDefMin = (CentralCBs >= 3) ? 3 : 2;

    // Build BaseOriginal candidate directly from legacy AssignShape output.
    std::array<FShapeTemplateCandidate, 4> Candidates{};
    FShapeTemplateCandidate& Base = Candidates[0];
    Base.Kind = EShapeTemplate::BaseOriginal;
    Base.Presser = Plan.Presser;
    Base.Cover = Plan.Cover;
    for (int S = 0; S < MaxShapeAssign; ++S) Base.Orders[S] = AI.Orders[Begin + S];
    Base.Valid = true;

    // Helper: optimize FreeSlots assignment over candidate template orders using Hungarian (or Greedy).
    auto SolveForTemplate = [&](EShapeTemplate Kind, FShapeTemplateCandidate& Out)
    {
        Out = Base;
        Out.Kind = Kind;
        Out.Valid = false;
        if (FreeCount <= 0)
        {
            Out.Valid = ValidateShapeTemplate(*this, Team, Out, Fixed, bNeedSecondBall,
                                              RestDefMin, ActiveOutfield, Plan.Chaser, Plan.Receiver);
            return;
        }

        // Start from Base role targets with minimal, legal template adjustments.
        std::array<FAssignment, MaxShapeAssign> TargetPool = Base.Orders;
        const Vec3 FocusWorld = Inside(Ball.Pos + Ball.Vel * (Ball.OwnerIdx >= 0 ? 0.12f : 0.30f), 1.2f);
        const Vec3 FocusLocal = FocusWorld * Dir;

        if (Kind == EShapeTemplate::HighPress && !bAttack)
        {
            for (int K = 0; K < FreeCount; ++K)
            {
                const int S = FreeSlots[K];
                auto& Ord = TargetPool[S];
                if (Ord.Job == ETask::Press || Ord.Job == ETask::Cover)
                {
                    Vec3 Local = Ord.Target * Dir;
                    Local.X = std::min(FocusLocal.X + 1.5f, Local.X + 2.8f);
                    Ord.Target = Inside(Local * Dir, 1.1f);
                    Ord.Effort = std::max(Ord.Effort, 0.90f);
                }
                else if (Ord.Job != ETask::Guard && (Ord.Target.X * Dir) > -20.f)
                {
                    Vec3 Local = Ord.Target * Dir;
                    Local.X = std::min(FocusLocal.X + 4.f, Local.X + 3.2f);
                    Ord.Target = Inside(Local * Dir, 1.1f);
                }
            }
        }
        else if (Kind == EShapeTemplate::DelayedCover)
        {
            for (int K = 0; K < FreeCount; ++K)
            {
                const int S = FreeSlots[K];
                auto& Ord = TargetPool[S];
                if (Ord.Job == ETask::Press) continue;
                Vec3 Local = Ord.Target * Dir;
                Local.X = std::max(-45.f, Local.X - 2.8f);
                Ord.Target = Inside(Local * Dir, 1.1f);
                if (Ord.Job == ETask::Shape && Local.X < -10.f) Ord.Job = ETask::Guard;
            }
        }
        else if (Kind == EShapeTemplate::WeakSideSwitch && bAttack)
        {
            const float BallSide = Plan.NearSide == 0.f ? Sign(FocusLocal.Y) : Plan.NearSide;
            for (int K = 0; K < FreeCount; ++K)
            {
                const int S = FreeSlots[K];
                auto& Ord = TargetPool[S];
                if (Ord.Job == ETask::Guard) continue;
                Vec3 Local = Ord.Target * Dir;
                if (Local.Y * BallSide < 0.f && (Ord.Job == ETask::Shape || Ord.Job == ETask::RunBehind))
                {
                    const float Buffer = 0.6f + 0.9f * (1.f - Ability(Players[Begin + S].Profile.Positioning));
                    Local.X = std::min(Plan.Line - Buffer, Local.X + 3.5f);
                    Local.Y = -BallSide * ClampF(std::fabs(Local.Y) + 3.2f, 12.f, 29.f);
                    Ord.Target = Inside(Local * Dir, 1.1f);
                }
            }
        }

        // Guarantee at least 1 SecondBall slot in contested/unsettled/clearance phases.
        if (bNeedSecondBall)
        {
            bool HasSecond = false;
            int SecondCandSlot = -1;
            float BestDist = 1e9f;
            for (int K = 0; K < FreeCount; ++K)
            {
                const int S = FreeSlots[K];
                const int Idx = Begin + S;
                const auto Job = TargetPool[S].Job;
                if (Job == ETask::SecondBall) { HasSecond = true; break; }
                if (Job == ETask::Press || Job == ETask::Cover || Idx == Plan.Chaser || Idx == Plan.Receiver)
                    continue;
                const float D = (Players[Idx].Pos - FocusWorld).Len2D() + (CentreBack(Players[Idx]) ? 8.f : 0.f);
                if (D < BestDist) { BestDist = D; SecondCandSlot = S; }
            }
            if (!HasSecond && SecondCandSlot >= 0)
            {
                const Vec3 BackDir = (OwnGoal - FocusWorld).Norm2D();
                const Vec3 SideDir(-BackDir.Y, BackDir.X, 0.f);
                const float SideSign = (Players[Begin + SecondCandSlot].Pos.Y >= FocusWorld.Y) ? 1.f : -1.f;
                TargetPool[SecondCandSlot].Job = ETask::SecondBall;
                TargetPool[SecondCandSlot].Target = Inside(FocusWorld + BackDir * 4.2f + SideDir * (SideSign * 2.8f), 1.2f);
                TargetPool[SecondCandSlot].Effort = 0.94f;
            }
        }

        // Enforce rest-defense minimum (e.g. when a CB carries forward or high block pushes line up).
        if (Kind != EShapeTemplate::BaseOriginal)
        {
            const int TargetRest = std::min(RestDefMin, std::max(0, ActiveOutfield - 1));
            for (int GuardPass = 0; GuardPass < TargetRest; ++GuardPass)
            {
                int CurRest = 0;
                for (int S = 0; S < MaxShapeAssign; ++S)
                    if (!Players[Begin + S].Unavailable() && IsRestDefenseOrder(TargetPool[S], OwnGoal, Dir))
                        ++CurRest;
                if (CurRest >= TargetRest) break;
                int DeepestSlot = -1;
                float MinX = 1e9f;
                for (int K = 0; K < FreeCount; ++K)
                {
                    const int S = FreeSlots[K];
                    const auto& Ord = TargetPool[S];
                    if (IsRestDefenseOrder(Ord, OwnGoal, Dir) || Ord.Job == ETask::Press ||
                        Ord.Job == ETask::Cover || Ord.Job == ETask::SecondBall)
                        continue;
                    const float LX = Players[Begin + S].Pos.X * Dir;
                    if (LX < MinX) { MinX = LX; DeepestSlot = S; }
                }
                if (DeepestSlot < 0) break;
                TargetPool[DeepestSlot].Job = ETask::Guard;
                Vec3 Local = TargetPool[DeepestSlot].Target * Dir;
                Local.X = std::min(Local.X, std::min(0.f, FocusLocal.X - 6.f));
                TargetPool[DeepestSlot].Target = Inside(Local * Dir, 1.2f);
            }
        }

        // For attacking templates, score 4 safe off-ball run targets per free non-guard role.
        if (bAttack && Kind != EShapeTemplate::BaseOriginal)
        {
            for (int K = 0; K < FreeCount; ++K)
            {
                const int S = FreeSlots[K];
                auto& Ord = TargetPool[S];
                if (Ord.Job != ETask::Shape && Ord.Job != ETask::RunBehind && Ord.Job != ETask::Support)
                    continue;
                const auto& Pl = Players[Begin + S];
                if (Holding(Pl)) continue;
                const float Buffer = 0.5f + 1.0f * (1.f - Ability(Pl.Profile.Positioning));
                const Vec3 AnchorLocal = Ord.Target * Dir;
                const std::array<Vec3, 4> RunLocals{{
                    AnchorLocal,
                    {std::min(Plan.Line - Buffer, AnchorLocal.X + 1.5f), AnchorLocal.Y * 0.65f, 0.f},
                    {std::min(Plan.Line - Buffer, AnchorLocal.X + 1.0f),
                     AnchorLocal.Y + Sign(AnchorLocal.Y) * 3.6f, 0.f},
                    {std::min(Plan.Line - Buffer, AnchorLocal.X + 4.5f), AnchorLocal.Y, 0.f}
                }};
                Vec3 BestWorld = Ord.Target;
                float BestU = -1e9f;
                for (int TIdx = 0; TIdx < 4; ++TIdx)
                {
                    Vec3 CandLocal = RunLocals[TIdx];
                    CandLocal.X = std::min(CandLocal.X, std::max(-0.5f, Plan.Line - Buffer));
                    const Vec3 CandWorld = Inside(CandLocal * Dir, 1.1f);
                    const float U = ScoreOffBallRun(*this, Pl, CandWorld, Dir, Plan.Line, TIdx == 0);
                    if (U > BestU) { BestU = U; BestWorld = CandWorld; }
                }
                Ord.Target = BestWorld;
            }
        }

        // Build N x N assignment cost matrix over FreeSlots.
        std::array<std::array<float, MaxShapeAssign>, MaxShapeAssign> Cost{};
        for (int R = 0; R < FreeCount; ++R)
        {
            const int PlayerSlot = FreeSlots[R];
            const auto& P = Players[Begin + PlayerSlot];
            const float Fatigue = 1.f - Unit((P.Stamina - 20.f) / 80.f);
            const FReachEllipse Reach = ComputeReachEllipse(P, 1.0f);
            const float SwitchPen = ComputeSwitchPenalty(AI.TaskDwellTicks[Begin + PlayerSlot], 1.6f);

            for (int C = 0; C < FreeCount; ++C)
            {
                const int TaskSlot = FreeSlots[C];
                const auto& Ord = TargetPool[TaskSlot];
                const float TArr = Arrival(P, Ord.Target);
                const float SpaceLoss = PointInReachEllipse(Reach, Ord.Target) ? 0.f : 0.65f;
                const float StaminaCost = Unit((Ord.Target - P.Pos).Len2D() / 22.f) * (0.4f + 0.6f * Fatigue);
                float RolePen = 0.f;
                if (Ord.Job == ETask::Guard && Striker(P)) RolePen += 1.8f;
                else if (Ord.Job == ETask::Press && CentreBack(P) && FocusLocal.X > -18.f) RolePen += 1.4f;
                else if (Ord.Job == ETask::Cover && Striker(P)) RolePen += 1.2f;
                else if (Ord.Job == ETask::RunBehind && Holding(P)) RolePen += 1.5f;
                else if (PlayerSlot != TaskSlot && Ord.Target.Y * P.ShapeY() < 0.f && std::fabs(P.ShapeY()) > 0.2f)
                    RolePen += 0.35f;
                const float Sw = (Ord.Job != AI.LastAssignedTask[Begin + PlayerSlot]) ? SwitchPen : 0.f;
                Cost[R][C] = 1.0f * TArr + 0.45f * SpaceLoss + 0.30f * StaminaCost + 0.85f * RolePen + 0.55f * Sw;
            }
        }

        const FAssignResult Assigned = Config.bTeamShapeUseGreedy
            ? SolveTaskAssignmentGreedy(Cost, FreeCount)
            : SolveTaskAssignmentHungarian(Cost, FreeCount);
        if (!Assigned.Valid) return;

        Out.Presser = -1;
        Out.Cover = -1;
        for (int S = 0; S < MaxShapeAssign; ++S)
        {
            if (Fixed[S])
            {
                Out.Orders[S] = Base.Orders[S];
                if (Out.Orders[S].Job == ETask::Press) Out.Presser = Begin + S;
                if (Out.Orders[S].Job == ETask::Cover) Out.Cover = Begin + S;
            }
        }
        for (int R = 0; R < FreeCount; ++R)
        {
            const int PlayerSlot = FreeSlots[R];
            const int ChosenCol = Assigned.Match[R];
            if (ChosenCol < 0 || ChosenCol >= FreeCount) return;
            const int TaskSlot = FreeSlots[ChosenCol];
            Out.Orders[PlayerSlot] = TargetPool[TaskSlot];
            if (Out.Orders[PlayerSlot].Job == ETask::Press) Out.Presser = Begin + PlayerSlot;
            if (Out.Orders[PlayerSlot].Job == ETask::Cover) Out.Cover = Begin + PlayerSlot;
        }

        Out.Valid = ValidateShapeTemplate(*this, Team, Out, Fixed, bNeedSecondBall,
                                          RestDefMin, ActiveOutfield, Plan.Chaser, Plan.Receiver);
    };

    // Always preserve untouched BaseOriginal, plus solve candidate templates.
    Base.Valid = ValidateShapeTemplate(*this, Team, Base, Fixed, false,
                                       RestDefMin, ActiveOutfield, Plan.Chaser, Plan.Receiver);
    if (!bAttack)
    {
        SolveForTemplate(EShapeTemplate::HighPress, Candidates[1]);
        SolveForTemplate(EShapeTemplate::DelayedCover, Candidates[2]);
    }
    else
    {
        SolveForTemplate(EShapeTemplate::DelayedCover, Candidates[2]);
        SolveForTemplate(EShapeTemplate::WeakSideSwitch, Candidates[3]);
    }

    // Score valid templates with defensive U_def or attacking U_run + template continuity bias.
    const EShapeTemplate PrevTmpl = AI.SelectedTemplate[Team];
    int BestIdx = -1;
    float BestScore = -1e9f;
    for (int TIdx = 0; TIdx < 4; ++TIdx)
    {
        auto& C = Candidates[TIdx];
        if (!C.Valid) continue;
        float Score = (C.Kind == PrevTmpl) ? 0.08f : 0.f;
        for (int S = 0; S < MaxShapeAssign; ++S)
        {
            const auto& P = Players[Begin + S];
            if (P.Unavailable()) continue;
            if (bAttack)
                Score += ScoreOffBallRun(*this, P, C.Orders[S].Target, Dir, Plan.Line, false);
            else
                Score += ScoreDefensiveTask(*this, P, C.Orders[S].Job, C.Orders[S].Target, Plan.Press);
        }
        // Pressing slider softly biases HighPress vs DelayedCover without touching physics.
        if (!bAttack && C.Kind == EShapeTemplate::HighPress) Score += 0.35f * (Plan.Press - 0.5f);
        if (!bAttack && C.Kind == EShapeTemplate::DelayedCover) Score += 0.35f * (0.5f - Plan.Press);
        if (bAttack && C.Kind == EShapeTemplate::WeakSideSwitch) Score += 0.25f * Plan.Wide;
        C.Score = Score;
        if (Score > BestScore) { BestScore = Score; BestIdx = TIdx; }
    }

    if (BestIdx >= 0)
    {
        const auto& Win = Candidates[BestIdx];
        for (int S = 0; S < MaxShapeAssign; ++S) AI.Orders[Begin + S] = Win.Orders[S];
        Plan.Presser = Win.Presser;
        Plan.Cover = Win.Cover;
        AI.SelectedTemplate[Team] = Win.Kind;
    }
    else
    {
        // Hard fallback to legacy BaseOriginal (guaranteed untouched).
        AI.SelectedTemplate[Team] = EShapeTemplate::BaseOriginal;
    }

    // Update per-player dwelling counters (exact 60Hz tick delta).
    for (int S = 0; S < MaxShapeAssign; ++S)
    {
        const int Idx = Begin + S;
        if (Players[Idx].Unavailable())
        {
            AI.TaskDwellTicks[Idx] = 0;
            continue;
        }
        const ETask Job = AI.Orders[Idx].Job;
        if (Job == AI.LastAssignedTask[Idx])
            AI.TaskDwellTicks[Idx] += DeltaTicks;
        else
        {
            AI.TaskDwellTicks[Idx] = 0;
            AI.LastAssignedTask[Idx] = Job;
        }
    }
}
