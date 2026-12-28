// Shared reach envelope for the race forecast and actual contact. The head
// has a smaller horizontal reach near the apex, especially on a standing jump.
namespace Tactics
{
static float AirHeight(const FSimPlayer &P, bool Hands)
{
    const auto &A = P.Profile;
    if (Hands) return A.HeightM + .73f + .005f * A.GKReach;
    const float Fresh = .73f + .27f * Unit(P.Stamina * .01f);
    return A.HeightM + BallRadius + (.18f + .0052f * std::min(110.f, A.Jumping)) * Fresh;
}

static float AirWidth(const FSimPlayer &P, float Height, bool Hands)
{
    const auto &A = P.Profile;
    const float High = Unit((Height - A.HeightM) / .66f);
    if (Hands) return 1.12f + .004f * A.GKReach - .14f * High;
    const float Lunge = Unit(P.Vel.Len2D() / 6.f);
    return .63f + .14f * Ability(A.Heading) + .12f * Lunge - .14f * High;
}

static bool CanBringDown(const FSimPlayer &P, const FSimBall &Ball)
{
    if (Ball.Vel.Z >= 0.f || Ball.Pos.Z < 1.35f) return false;
    const float Height = Ball.Pos.Z - 1.18f;
    const float At = (std::sqrt(Ball.Vel.Z * Ball.Vel.Z + 2.f * GravityZ * Height) + Ball.Vel.Z) / GravityZ;
    const Vec3 Step = P.Pos + P.Vel * At;
    const Vec3 Drop = Ball.Pos + Ball.Vel * (At * .985f);
    const float Reach = .72f + .16f * Ability(P.Profile.FirstTouch) + 3.15f * At * At;
    return (Drop - Step).Len2D() < Reach;
}

// Integrate a short *observed* flight to the dropping point. Nobody
// receives the opposing team's cross ticket, power or destination.
static bool BoxFlight(const FSimMatchWorld &W, Vec3 &Drop, float &Time)
{
    FSimBall Flight = W.Ball;
    if (Flight.OwnerIdx >= 0 || Flight.LastTouchTeam < 0 || std::fabs(Flight.Pos.X) < 15.f ||
        W.GetTacticalState().Control.Kind != EBallSituation::Aerial)
        return false;
    const float Dir = Flight.LastTouchTeam ? -float(W.HomeAttackDir) : float(W.HomeAttackDir);
    if (Flight.Pos.X * Dir < 15.f) return false;
    for (int I = 0; I <= 39; ++I)
    {
        if (I > 0 && AdvanceBall(Flight, .06f, W.Water, W.LooseSnow)) return false;
        if (std::fabs(Flight.Pos.X) > PitchHalfX + BallRadius || std::fabs(Flight.Pos.Y) > PitchHalfY + BallRadius)
            return false;
        if (Flight.Pos.Z > 2.38f || Flight.Vel.Z > 0.f) continue;
        Drop = Flight.Pos;
        Drop.Z = 0;
        Time = I * .06f;
        return Drop.X * Dir > 35.5f && std::fabs(Drop.Y) < 17.f;
    }
    return false;
}

// The first contact and knock-down players keep their own assignments.
// Nobody jogs back to the midfield line while a corner is still arriving.
static void GuardCross(const FSimMatchWorld &W, FTacticalState &State, int Team, Vec3 Drop, float Time)
{
    const auto &Plan = State.Team[Team];
    const bool Attack = W.Ball.LastTouchTeam == Team;
    const float Dir = (Attack ? 1.f : -1.f) * (Team ? -float(W.HomeAttackDir) : float(W.HomeAttackDir));
    const float Side = Sign(W.Ball.Pos.Y);
    const Vec3 Goal(Dir * PitchHalfX, 0, 0);
    const auto Free = [&](int I)
    {
        const auto &P = W.Players[I];
        return !P.Unavailable() && P.Slot && P.StunTimer < .1f && P.Index != Plan.Chaser && I != Plan.Second &&
               !P.WindTicks && P.Pos.X * Dir > 32.f && std::fabs(P.Pos.Y) < 21.f;
    };
    if (Attack)
    {
        for (int I = Team * 11 + 1; I < Team * 11 + 11; ++I)
        {
            const auto &P = W.Players[I];
            if (!Free(I) || I == W.Ball.LastTouchPlayerIdx || I == Plan.Receiver) continue;
            // A corner can leave a centre back in the box after he has been
            // ordered to recover. Do not turn him back into a cutback option.
            const auto &Duty = State.Orders[I];
            if (Duty.Job == ETask::Guard || Duty.Job == ETask::Cover || Duty.Job == ETask::SecondBall ||
                (W.Config.bEnableTeamShapeTemplates && IsRestDefenseOrder(Duty, Vec3(-Dir * PitchHalfX, 0, 0), Dir)))
                continue;
            const Vec3 Base = P.Pos;
            const bool Far = Base.Y * Side < -.5f;
            const bool Edge = Base.X * Dir < 42.f;
            const Vec3 Lane(Dir * (Edge ? 39.f : Far ? 46.6f : 46.2f), Side * (Edge ? 1.5f : Far ? -4.8f : 4.2f), 0);
            const float Step = Unit(Time) * (Edge ? .46f : .70f);
            const Vec3 Aim = Base + (Lane - Base) * Step;
            State.Orders[I] = {Aim, Edge ? ETask::Cutback : Far ? ETask::FarPost : ETask::NearPost, .82f, -1};
        }
        return;
    }
    uint32_t Used = 0;
    // Order by proximity to the falling ball. Reserve the best placed
    // marker on the flight side, then allocate near-post and far-post cover.
    for (int N = 0; N < 6; ++N)
    {
        int Who = -1;
        float Rank = 20.f;
        for (int I = (1 - Team) * 11 + 1; I < (2 - Team) * 11; ++I)
        {
            const auto &Player = W.Players[I];
            if (Player.Unavailable() || (Used & (1u << I)) || I == W.Ball.LastTouchPlayerIdx || Player.Pos.X * Dir < 37.f ||
                std::fabs(Player.Pos.Y) > 15.f)
                continue;
            const float Value = (Drop - Player.Pos).Len2D() + .30f * (Goal - Player.Pos).Len2D() -
                                1.25f * Ability(Player.Profile.Heading);
            if (Value < Rank)
            {
                Who = I;
                Rank = Value;
            }
        }
        if (Who < 0) break;
        Used |= 1u << Who;
        const auto &Runner = W.Players[Who];
        const Vec3 Spot = Runner.Pos + Runner.Vel * std::min(.25f, .40f * Time);
        const Vec3 ToBall = (W.Ball.Pos - Spot).Norm2D();
        const Vec3 ToGoal = (Goal - Spot).Norm2D();
        const Vec3 At = Inside(Spot + ToBall * .42f + ToGoal * .48f, .57f);
        int Marker = -1;
        float Best = 8.f;
        for (int I = Team * 11 + 1; I < Team * 11 + 11; ++I)
        {
            const auto &P = W.Players[I];
            if (!Free(I) || (Used & (1u << I))) continue;
            const float Cost = (P.Pos - At).Len2D() - .63f * Ability(P.Profile.Marking) -
                               .35f * Ability(P.Profile.Jumping) - .59f * (State.Orders[I].Opponent == Who);
            if (Cost < Best)
            {
                Best = Cost;
                Marker = I;
            }
        }
        if (Marker >= 0)
        {
            State.Orders[Marker] = {At, ETask::Mark, .97f, Who};
            Used |= 1u << Marker;
        }
    }
    for (int I = Team * 11 + 1; I < Team * 11 + 11; ++I)
    {
        const auto &P = W.Players[I];
        if (!Free(I) || (Used & (1u << I))) continue;
        const bool Deep = P.Pos.X * Dir > 46.f;
        const Vec3 Lane(Dir * (Deep ? 49.7f : 41.5f), ClampF(P.Pos.Y, -5.1f, 5.1f), 0);
        State.Orders[I] = {Lane, ETask::Guard, .90f, -1};
    }
}
}
