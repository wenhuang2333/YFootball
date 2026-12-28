// Pre-shot opportunity estimate for the match report. No shot direction,
// target, random roll, result or post-shot information is an input.
float FSimMatchWorld::ComputeShotXG(const Vec3 &FromPos, int32_t Team, bool bPenalty, bool Header) const
{
    if (bPenalty) return .76f;
    const float Dir = Team ? -float(HomeAttackDir) : float(HomeAttackDir);
    const float X = std::max(.05f, PitchHalfX - Dir * FromPos.X);
    const float Range = std::hypot(X, FromPos.Y);
    if (HistoricalReplay())
    {
        const Vec3 Goal(Dir * PitchHalfX, 0, 0);
        const float D = (Goal - FromPos).Len2D();
        const float Dx = std::max(.5f, std::fabs(Goal.X - FromPos.X));
        const float LegacyAngle =
            ClampF(std::atan2(GoalHalfY * 2.f, std::sqrt(Dx * Dx + FromPos.Y * FromPos.Y)) / .8f, .1f, 1.f);
        const float LegacyDecay = std::exp(-.105f * std::max(0.f, D - 4.f));
        return ClampF(.02f + .78f * LegacyDecay * LegacyAngle, .01f, .92f);
    }
    const auto Unit = [](float V) { return ClampF(V, 0.f, 1.f); };
    const float Aperture = std::atan2(GoalHalfY * 2.f * X, Range * Range - GoalHalfY * GoalHalfY);
    const float FaceOn = 2.f * std::atan2(GoalHalfY, Range);
    const float Angle = Unit(Aperture / FaceOn);
    const Vec3 Centre(PitchHalfX * Dir, 0, 0);
    const Vec3 Forward = (Centre - FromPos).Norm2D();
    const auto &G = Players[11 * (1 - Team)];

    // Average the visible part of the goal over seven rays. Two defenders
    // in the same lane cover one opening, not two independent fractions.
    float Screen = 0, Press = 0;
    for (int K = -3; K <= 3; ++K)
    {
        const Vec3 Ray = Centre + Vec3(0, float(K) * 1.01f, 0) - FromPos;
        const float Denom = std::max(.001f, Vec3::Dot2D(Ray, Ray));
        float Block = 0;
        for (int J = 11 * (1 - Team) + 1; J < 11 * (2 - Team); ++J)
        {
            const auto &Opp = Players[J];
            if (Opp.Unavailable() || Opp.StunTimer > .18f) continue;
            const Vec3 Off = Opp.Pos - FromPos;
            const float Along = Vec3::Dot2D(Off, Ray) / Denom;
            if (!K) Press = std::max(Press, Unit((3.1f - Off.Len2D()) / 2.65f));
            if (Along <= 0 || Along >= 1.f) continue;
            const float Miss = (Off - Ray * Along).Len2D();
            Block = std::max(Block, Unit((.90f - Miss) / .56f));
        }
        Screen += Block / 7.f;
    }

    const Vec3 ToKeeper = G.Pos - FromPos;
    const float Along = Vec3::Dot2D(ToKeeper, Forward);
    const float Miss = (ToKeeper - Forward * Along).Len2D();
    const float Depth = PitchHalfX - G.Pos.X * Dir;
    const float Gap = G.Unavailable() || Along < 0 ? 1.f : Unit((Miss - .28f) / 3.6f + Unit((Depth - 6.8f) / 7.f) * .34f);
    const float Close = G.Unavailable() || Along < 0 ? 0.f : Unit((5.8f - Along) / 4.8f) * Unit((2.5f - Miss) / 2.f);
    const float Prior = .031f + .79f / (1.f + std::exp(.36f * (Range - 10.75f)));
    const float Empty = (.23f + .53f * Unit((34.f - Range) / 26.f)) * Gap * Gap;
    const float Open = (Prior + (1.f - Prior) * Empty) * (.18f + .82f * Angle);
    const float Clean = (1.f - .53f * Screen) * (1.f - .16f * Press) * (1.f - .36f * Close);
    const bool Free = Phase == EMatchPhase::SetPiece && SetPieceType == ESetPieceType::FreeKick;
    const float Hit = Header ? .56f : 1.f;
    const float Stationary = Free ? .118f * Unit((33.f - Range) / 13.f) * Angle : 0.f;
    return ClampF((Open + Stationary) * Clean * Hit, .01f, .92f);
}
