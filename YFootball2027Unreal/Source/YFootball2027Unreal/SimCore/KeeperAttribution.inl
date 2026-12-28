// Included inside namespace YSim in SimMatchCore.cpp.
// Zero UE deps, zero heap allocation, zero RNG. Never mutates Ball.LastTouch*.
namespace KeeperAttr
{
    inline float Dot3(const Vec3& A, const Vec3& B)
    {
        return A.X * B.X + A.Y * B.Y + A.Z * B.Z;
    }

    // 5-class keeper contact classification:
    //   ClearCatch, OwnGoal, Rebound, Deflection (>=12 deg or speed ratio <= 0.72), Slight (<12 deg & >0.72).
    inline EKeeperContactClass ClassifyKeeperContact(const Vec3& PreVel,
                                                     const Vec3& PostVel,
                                                     const Vec3& OwnGoalNormal,
                                                     bool bOwnerIsGK,
                                                     bool bReboundWindow)
    {
        if (bOwnerIsGK) return EKeeperContactClass::ClearCatch;
        const float PreGoal = Dot3(PreVel, OwnGoalNormal);
        const float PostGoal = Dot3(PostVel, OwnGoalNormal);
        if (PreGoal < 0.5f && PostGoal > 2.0f) return EKeeperContactClass::OwnGoal;
        if (bReboundWindow) return EKeeperContactClass::Rebound;

        const float PreSpd = PreVel.Len();
        const float PostSpd = PostVel.Len();
        if (PreSpd <= 0.1f) return EKeeperContactClass::Deflection;

        const float SpeedRatio = PostSpd / PreSpd;
        const float CosAng = (PostSpd > 0.01f)
            ? ClampF(Dot3(PreVel, PostVel) / (PreSpd * PostSpd), -1.f, 1.f)
            : -1.f;
        const float AngleDeg = std::acos(CosAng) * (180.f / PI_F);
        if (AngleDeg >= 12.f || SpeedRatio <= 0.72f)
            return EKeeperContactClass::Deflection;
        return EKeeperContactClass::Slight;
    }

    // Resolve shot-chain goal attribution without mutating Ball.LastTouchTeam or LastTouchPlayerIdx.
    inline void ResolveShotChainGoalAttribution(const std::array<FSimPlayer, 22>& WorldPlayers,
                                                FShotChain* Chain,
                                                int32_t ScoringTeam,
                                                int32_t LastTouchIdx,
                                                int32_t& OutScorerIdx,
                                                bool& OutOwnGoal,
                                                bool& OutKeeperDeflectionGoal)
    {
        OutScorerIdx = LastTouchIdx;
        OutOwnGoal = false;
        OutKeeperDeflectionGoal = false;

        if (Chain && Chain->ShootingTeam == ScoringTeam &&
            Chain->OriginalShooter >= 0 && Chain->OriginalShooter < 22)
        {
            bool bHadKeeperContact = false;
            EKeeperContactClass LastKeeperClass = EKeeperContactClass::None;
            for (uint8_t I = 0; I < Chain->ImpactCount; ++I)
            {
                const auto& Imp = Chain->Impacts[I];
                if (Imp.Actor >= 0 && Imp.Actor < 22 &&
                    WorldPlayers[Imp.Actor].Team == (1 - ScoringTeam) &&
                    WorldPlayers[Imp.Actor].Profile.bIsGK &&
                    Imp.KeeperClass != EKeeperContactClass::None)
                {
                    bHadKeeperContact = true;
                    LastKeeperClass = Imp.KeeperClass;
                }
            }
            if (Chain->RedirectedBy >= 0 && Chain->RedirectedBy < 22 &&
                WorldPlayers[Chain->RedirectedBy].Team != ScoringTeam)
            {
                OutScorerIdx = Chain->RedirectedBy;
                OutOwnGoal = true;
                OutKeeperDeflectionGoal = bHadKeeperContact;
            }
            else if (LastKeeperClass == EKeeperContactClass::OwnGoal)
            {
                OutScorerIdx = LastTouchIdx;
                OutOwnGoal = true;
                OutKeeperDeflectionGoal = false;
            }
            else
            {
                OutScorerIdx = Chain->OriginalShooter;
                OutOwnGoal = false;
                OutKeeperDeflectionGoal = bHadKeeperContact;
            }
            Chain->CreditedScorer = OutScorerIdx;
            Chain->bOwnGoal = OutOwnGoal;
            Chain->bKeeperDeflectionGoal = OutKeeperDeflectionGoal;
            return;
        }

        if (LastTouchIdx >= 0 && LastTouchIdx < 22)
        {
            if (WorldPlayers[LastTouchIdx].Team == ScoringTeam)
            {
                OutScorerIdx = LastTouchIdx;
                OutOwnGoal = false;
                OutKeeperDeflectionGoal = false;
            }
            else
            {
                OutScorerIdx = LastTouchIdx;
                OutOwnGoal = true;
                OutKeeperDeflectionGoal = WorldPlayers[LastTouchIdx].Profile.bIsGK;
            }
        }
        if (Chain)
        {
            Chain->CreditedScorer = OutScorerIdx;
            Chain->bOwnGoal = OutOwnGoal;
            Chain->bKeeperDeflectionGoal = OutKeeperDeflectionGoal;
        }
    }

    // Estimate probability of losing possession inside own 23m zone within 4s of GK release.
    // Strictly observable, zero RNG, never forces unconditional long-ball.
    inline float EstimateKeeperExitLossRisk4s(const FSimPlayer& GK,
                                              float AttackDir,
                                              const Vec3& Target,
                                              bool bLofted,
                                              float LaneOpen,
                                              float ReceiverGap,
                                              float DefenderMargin,
                                              float Distance,
                                              float NearestOppToGK)
    {
        const float OwnGoalX = -AttackDir * PitchHalfX;
        const float TargetOwnDist = std::fabs(Target.X - OwnGoalX);
        const bool bTargetInDanger23m = (TargetOwnDist <= 23.f);
        const bool bCentral = (std::fabs(Target.Y) < 12.f);
        const float VisionNorm = Tactics::Ability(GK.Profile.Vision);
        const float StamFactor = 1.f - ClampF(GK.Stamina / 100.f, 0.f, 1.f);

        if (bLofted)
        {
            // Moderate air-duel turnover risk; avoids trivially making hoof-ball zero-risk.
            const float LongPassNorm = Tactics::Ability(GK.Profile.LongPass);
            const float Base = bTargetInDanger23m ? 0.34f : 0.14f;
            const float Risk = Base + 0.12f * (1.f - LongPassNorm) + 0.10f * (1.f - LaneOpen)
                + 0.08f * ClampF((2.5f - ReceiverGap) / 2.5f, 0.f, 1.f)
                + 0.04f * StamFactor;
            return ClampF(Risk, 0.02f, 0.95f);
        }

        const float PassNorm = Tactics::Ability(GK.Profile.ShortPass);
        const float LaneRisk = 1.f - ClampF(LaneOpen, 0.f, 1.f);
        const float GapRisk = ClampF((4.5f - ReceiverGap) / 4.5f, 0.f, 1.f);
        const float MarginRisk = ClampF((1.1f - DefenderMargin) / 2.0f, 0.f, 1.f);
        const float PressRisk = ClampF((6.0f - NearestOppToGK) / 5.0f, 0.f, 1.f);
        const float ZoneMul = bTargetInDanger23m ? (bCentral ? 1.28f : 0.95f) : 0.42f;
        const float Risk = (0.04f + 0.34f * LaneRisk + 0.24f * GapRisk + 0.20f * MarginRisk
                            + 0.12f * PressRisk + 0.06f * (1.f - 0.5f * PassNorm - 0.5f * VisionNorm)
                            + 0.04f * StamFactor + (Distance < 8.f && bCentral ? 0.06f : 0.f)) * ZoneMul;
        return ClampF(Risk, 0.01f, 0.98f);
    }

    inline float ComputeKeeperExitPenalty(float LossRisk4s,
                                          int32_t SafePassStreak,
                                          bool bLofted,
                                          bool bInDanger23m,
                                          float Distance)
    {
        float Penalty = 0.55f * LossRisk4s;
        if (SafePassStreak >= 3 && !bLofted && bInDanger23m && Distance < 20.f)
            Penalty += 0.28f; // Discourage endless horizontal passes inside own 23m
        return Penalty;
    }
}
