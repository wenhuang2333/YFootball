// Included inside Tactics. Interpret an opponent's current balance rather than
// looking up a future tackle, or moving the defender to make a trick work.
struct FDuelRead
{
    int Marker = -1, Near = 0;
    float Gap = 99.f, Closing = 0.f, Commitment = 0.f;
    float Pause = 0.f, Shield = 0.f, ProtectLead = 0.f;
    Vec3 Away{};
};

static FDuelRead ReadDuel(const FSimMatchWorld &W, const FSimPlayer &P, Vec3 Forward, float Dir, float Seconds)
{
    FDuelRead R;
    float Best = 0;
    for (int J = (1 - P.Team) * 11; J < (2 - P.Team) * 11; ++J)
    {
        const auto &D = W.Players[J];
        if (D.Unavailable() || D.StunTimer > .28f) continue;
        Vec3 Gap = D.Pos - P.Pos;
        const float Dist = Gap.Len2D();
        if (Dist > 7.5f) continue;
        const Vec3 Toward = Gap.Norm2D();
        const float Approach = Vec3::Dot2D(P.Vel - D.Vel, Toward);
        const float Next = (Gap + (D.Vel - P.Vel) * .28f).Len2D();
        R.Near += std::min(Next, Dist) < 3.55f;
        R.Away += Toward * -Unit((4.9f - .55f * Dist - .45f * Next) / 4.f);
        const float Urgency = 7.5f - Dist + .46f * (Dist - Next);
        if (Urgency <= Best) continue;
        Best = Urgency;
        R.Gap = Dist;
        R.Marker = J;
        R.Closing = Approach;
    }
    const int Margin = P.Team ? W.AwayGoals - W.HomeGoals : W.HomeGoals - W.AwayGoals;
    if (Margin == 1)
        R.ProtectLead = Unit((W.MatchMinutes - 82.f) / 6.f) * Unit((P.Pos.X * Dir - 35.f) / 9.f) *
                        Unit((std::fabs(P.Pos.Y) - 17.f) / 9.f);
    if (R.Marker < 0) return R;
    const auto &D = W.Players[R.Marker];
    const Vec3 ToDefender = (D.Pos - P.Pos).Norm2D();
    const float Across = std::fabs(D.Vel.X * ToDefender.Y - D.Vel.Y * ToDefender.X);
    R.Commitment = Unit((Across - 1.2f) / 3.f + Unit((-Vec3::Dot2D(D.Vel, ToDefender) - 1.3f) / 3.2f));
    const float Face = Unit((Vec3::Dot2D(Forward, ToDefender) - .48f) / .4f);
    const float Timing = Unit((R.Gap - 1.95f) / .95f) * Unit((5.1f - R.Gap) / 1.f);
    const float Early = Unit((.85f - Seconds) / .52f);
    const bool Single = R.Near <= 1 && !D.Profile.bIsGK;
    if (Single && P.Pos.X * Dir > 0 && !R.ProtectLead)
        R.Pause = Face * Timing * Early * (1.f - R.Commitment) * Unit((5.7f - R.Closing) / 3.5f);
    // A pivot receiving with his back to pressure can wait one support step.
    // No incentive to stand still as a second tackler arrives.
    if (Single && R.Near == 1 && P.Pos.X * Dir > -17.f)
    {
        const float Back = Unit((.30f - Facing(P, ToDefender)) / .85f);
        const float Slow = Unit((4.75f - P.Vel.Len2D()) / 3.f);
        const float Close = Unit((3.15f - R.Gap) / 1.6f);
        R.Shield = Slow * Close * Early * (.26f + .74f * Back);
    }
    return R;
}

struct FCarryLane
{
    float Risk = 0, Escape = 0;
};

// Estimate the closest encounter during the next two touches. Use relative
// movement, including the carrier's existing inertia, and cap extrapolation.
static FCarryLane CarryLane(const FSimMatchWorld &W, const FSimPlayer &P, const FDuelRead &Read, Vec3 Axis,
                            float Technique)
{
    FCarryLane Lane;
    if (Read.Marker < 0) return Lane;
    const float Pace = P.Vel.Len2D();
    const float Adjust = .43f + .32f * Technique;
    const Vec3 Drift = P.Vel * (1.f - Adjust) + Axis * (ClampF(Pace + 1.65f, 3.75f, 8.2f) * Adjust);
    const Vec3 Tap = P.Pos + Axis * (.48f + .043f * Pace);
    const Vec3 Course = Drift + (Tap - W.Ball.Pos) * 1.75f;
    float BestEscape = 0;
    for (int J = (1 - P.Team) * 11; J < (2 - P.Team) * 11; ++J)
    {
        const auto &D = W.Players[J];
        if (D.Unavailable() || D.StunTimer > .42f) continue;
        const Vec3 Gap = D.Pos - W.Ball.Pos;
        const float Start2 = Vec3::Dot2D(Gap, Gap);
        if (Start2 > 7.7f * 7.7f) continue;
        const Vec3 V = Course - D.Vel * .84f;
        const float T = ClampF(Vec3::Dot2D(Gap, V) / std::max(.01f, Vec3::Dot2D(V, V)), .11f, .52f);
        if (T < D.StunTimer) continue;
        const Vec3 Separation = Gap - V * T;
        const float Distance = Separation.Len2D();
        const float Reach = .70f + .22f * TechniqueLevel(D.Profile.Tackling) + .49f * T;
        const float Exposure = Unit((Reach + .62f - Distance) / .97f);
        const float Closing = Unit((std::sqrt(Start2) - Distance + .40f) / 1.f);
        const float Tackle = D.TackleCooldown > T ? .52f : 1.f;
        Lane.Risk = std::max(Lane.Risk, Exposure * Closing * Tackle);
        if (J == Read.Marker && Read.Near <= 1)
        {
            const float Opposite = Unit(-Vec3::Dot2D(Axis, D.Vel) / 3.4f);
            const float Space = Unit((Distance - Reach) / 1.3f);
            const float PassBy = Unit((Vec3::Dot2D(Axis, Gap.Norm2D()) + .12f) / .70f);
            BestEscape = Space * Opposite * PassBy * Read.Commitment;
        }
    }
    Lane.Escape = BestEscape * (1.f - Lane.Risk);
    return Lane;
}
