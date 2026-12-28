// Inside YSim::Tactics. Deciding to challenge, touching the ball and
// securing it are three separate questions. All inputs precede contact.
struct FChallenge
{
    float Standing = 1.f;
    float Slide = 1.f;
};

static FChallenge ChallengeRisk(const FSimMatchWorld &W, const FSimPlayer &P, const FSimPlayer &Carrier,
                                const FTeamPlan &Plan)
{
    const float Dir = P.Team ? -float(W.HomeAttackDir) : float(W.HomeAttackDir);
    const float Depth = PitchHalfX + Carrier.Pos.X * Dir;
    const bool Box = Depth < 16.5f && std::fabs(Carrier.Pos.Y) < 20.16f;
    const auto &A = P.Profile;
    const float Read = TechniqueLevel(A.DefAwareness) * A.ProficiencyMul;
    const bool Caution =
        P.StatIdx >= 0 && P.StatIdx < int(W.PlayerStats.size()) && W.PlayerStats[P.StatIdx].YellowCards > 0;
    const Vec3 ToCarrier = (Carrier.Pos - P.Pos).Norm2D();
    const float Behind = Unit((Facing(Carrier, ToCarrier) + .05f) / .88f);
    const float Closing = Vec3::Dot2D(P.Vel - Carrier.Vel, ToCarrier);
    const float Speed = Unit((Closing - 3.8f) / 4.6f);
    const float Exposed = Unit(((W.Ball.Pos - Carrier.Pos).Len2D() - .61f) / .52f);
    const float CutOff = Unit((2.1f - (P.Pos - W.Ball.Pos).Len2D()) / .75f);
    const float Warning = Unit(.52f * Caution + .31f * Box + .27f * Behind + .25f * Speed + .16f * Plan.DelayCounter);
    const float Care = Warning * (.54f + .46f * Read) * (1.f - .38f * Exposed);
    const float Safe = (1.f - Behind) * Exposed * CutOff;
    return {ClampF(1.f - .51f * Care + .35f * Safe + .14f * Plan.PressTrigger, .44f, 1.45f),
            ClampF(1.f - .94f * Care - .38f * Caution - .27f * Box - .14f * Behind + .34f * Safe, .025f, 1.28f)};
}

struct FWonContact
{
    Vec3 Out{};
    float Settle = 0;
    bool Loose = false;
};

// A stretched toe can interrupt a dribble without getting the ball under
// control. Redirect with the tackler's approach and the incoming momentum.
// Prefer a clearance towards the nearer touchline close to one's own box.
static FWonContact WinContact(const FSimMatchWorld &W, const FSimPlayer &P, Vec3 Aim, float Gap, bool Slide)
{
    const auto &B = W.Ball;
    const auto &A = P.Profile;
    const auto &H = W.Players[B.OwnerIdx];
    const float Skill = Unit(TechniqueLevel(.42f * A.Tackling + .30f * A.Balance + .28f * A.FirstTouch) *
                             A.ProficiencyMul * (.81f + .19f * Unit(P.Stamina * .01f)));
    const float Face = Facing(P, Aim);
    const float Closing = Vec3::Dot2D(P.Vel - H.Vel, Aim);
    const float Speed = Unit((Closing - 2.55f) / 6.f);
    const float Height = Unit((B.Pos.Z - BallRadius) / .60f);
    const float Extend = Unit((Gap - .58f) / .54f);
    const float Turn = Unit((.65f - Face) / .93f);
    const float Difficulty =
        .43f * Extend + .31f * Speed + .21f * Turn + .35f * Height + .17f * Unit((B.Vel - P.Vel).Len2D() / 10.f);
    const float Margin = .25f + .45f * Skill - Difficulty;
    if (!Slide && Margin >= 0.f)
        return {Aim * (2.25f + 1.25f * Extend) + Vec3(0, 0, .18f), .06f + .12f * (1.f - Skill) + .045f * Speed, false};
    const float Dir = P.Team ? -float(W.HomeAttackDir) : float(W.HomeAttackDir);
    const float Near = Unit((-B.Pos.X * Dir - 20.f) / 15.f);
    const float Out = std::fabs(B.Pos.Y) > 1.f ? Sign(B.Pos.Y) : Sign(Aim.Y);
    const Vec3 Wide = Vec3(.43f * Dir, Out, 0).Norm2D();
    const float Intent = Near * (.24f + .29f * Skill);
    Vec3 Course = Aim * (1.f - Intent) + Wide * Intent;
    const float Kick = Slide ? 6.35f + 1.75f * Speed : 3.9f + 1.85f * Extend + 1.1f * Speed;
    Course = Course.Norm2D() * Kick + B.Vel * .23f + P.Vel * .12f;
    if (Course.Len2D() < 2.9f) Course = Aim * 2.9f;
    Course.Z = (Slide ? .73f : .28f) + .68f * Height + .34f * Speed;
    return {Course, Slide ? .34f : .135f + .060f * Extend, true};
}
