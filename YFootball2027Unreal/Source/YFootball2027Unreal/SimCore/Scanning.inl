// A short visual memory, independent of defensive assignments and the
// tactical camera. A receiver can turn his head while a pass travels, but
// must watch the final contact. Later checks alternate shoulders.
namespace Tactics
{
static void CheckShoulder(const FSimMatchWorld &W, FFieldScan &Look, int Viewer, float ToContact)
{
    const uint32_t Now = W.WorldStep() + 1u;
    if (Viewer < 0 || W.Players[Viewer].Unavailable() || W.Players[Viewer].Profile.bIsGK)
    {
        if (Look.Viewer >= 0 && (W.Ball.OwnerIdx >= 0 || Now - Look.Active > 9)) Look = {};
        return;
    }
    const auto &P = W.Players[Viewer];
    const float Read = Awareness(P);
    if (Look.Viewer != Viewer || Now - Look.Active > 9u)
    {
        Look = {};
        Look.Viewer = Viewer;
        Look.Check = Now + uint32_t(std::round(13.f - 8.f * Read));
    }
    Look.Active = Now;
    // A glance can be cut short between two visual samples. Keep the
    // memory, but look back at the ball immediately on contact or impact.
    const bool Busy =
        P.StunTimer > 0.f || P.WindTicks > 0 || P.SkillTimer > 0.f || P.BraceTime > 0.f || P.AirLeapTimer > 0.f;
    const bool Receiving = W.Ball.OwnerIdx < 0;
    const bool Free =
        Receiving ? ToContact > .24f - .10f * Read : P.SettleTime <= 0.f && !W.GetTacticalState().Control.Contested;
    const float Dir = P.Team ? -float(W.HomeAttackDir) : float(W.HomeAttackDir);
    const Vec3 Face(std::cos(P.FacingYawRad), std::sin(P.FacingYawRad), 0.f);
    const Vec3 Side(-Face.Y, Face.X, 0.f);
    if (Look.Checking && (!Free || Busy || Now >= Look.GlanceEnd))
    {
        Look.Checking = false;
        Look.Direction = Face;
        Look.GlanceEnd = Now;
    }
    if (Busy || Now < Look.Next) return;
    Look.Next = Now + uint32_t(std::round(7.f - 4.f * Read));
    if (Now >= Look.Check && Free)
    {
        // Look towards the middle/attacking half first. Don't pick the
        // shoulder by asking which side has a better invisible teammate.
        const Vec3 InsideLane(Dir * 13.f, -P.Pos.Y, 0.f);
        const float In = Vec3::Dot2D(Side, InsideLane);
        const int First = std::fabs(In) > .35f ? (In > 0 ? 1 : -1) : (P.Profile.LeftFoot ? -1 : 1);
        Look.Shoulder = Look.Shoulder ? -Look.Shoulder : First;
        Look.GlanceEnd = Now + 7;
        Look.Check = Now + uint32_t(std::round(31.f - 14.f * Read));
    }
    const bool Check = Now < Look.GlanceEnd && Free;
    const Vec3 Axis = Check ? (Face * (.49f - .30f * Read) + Side * float(Look.Shoulder)).Norm2D() : Face;
    const float Cone = .08f - .22f * Read;
    Look.Direction = Axis;
    Look.Cosine = Cone;
    Look.Checking = Check;
    for (int I = P.Team * 11; I < P.Team * 11 + 11; ++I)
    {
        const auto &M = W.Players[I];
        if (I == Viewer || M.Unavailable()) continue;
        const Vec3 Ray = (M.Pos - P.Pos).Norm2D();
        if (Vec3::Dot2D(Ray, Axis) < Cone) continue;
        const unsigned Slot = I % 11;
        Look.Seen[Slot] = Now;
        const uint16_t Flag = uint16_t(1u << Slot);
        if (Check && Vec3::Dot2D(Ray, Face) < -.12f)
            Look.Behind |= Flag;
        else
            Look.Behind &= uint16_t(~Flag);
    }
}

// A familiar layoff and a new pass to a runner sprinting away on the blind
// side require different amounts of information. Never change the physical
// lane, future ball position, accuracy of the kick or the offside decision.
struct FKnownOutlet
{
    float Blind = 0, Known = 1;
    bool Noticed = false, CanLocate = true;
    float Value(float Read, float Range, float Pressure, bool Lead) const
    {
        const float Cost = .12f + .10f * Pressure + .085f * Lead + .092f * Unit((Range - 15.f) / 13.f);
        return Blind * (.052f * Read * Known * Noticed - (1.f - Known) * Cost);
    }
};

static FKnownOutlet LocateOutlet(const FSimMatchWorld &W, const FSimPlayer &P, const FSimPlayer &Mate, float Cosine,
                                 float Range, float Read)
{
    FKnownOutlet R;
    if (Range <= 6.f || Cosine >= -.08f) return R;
    const auto &Plan = W.GetTacticalState().Team[P.Team];
    const auto &Look = Plan.Look;
    if (Look.Viewer != P.Index) return R;
    // A return ball follows the source of the pass. Nearby teammates can
    // also call for the ball. Neither justifies a long blind switch.
    const bool Return =
        (Plan.LastReceiver == P.Index && Plan.LastPasser == Mate.Index && Plan.CombinationLeft > 1.8f) ||
        (Plan.Receiver == P.Index && Plan.Passer == Mate.Index);
    if (Return && Range <= 19.f) return R;
    const float Age = Look.Age(Mate.Index, W.WorldStep()) * SimFixedDt;
    const float Motion = Unit(Mate.Vel.Len2D() / 7.f);
    const float Memory = .52f + .56f * Read - .22f * Motion;
    R.Known = Unit((Memory - Age) / .29f);
    R.Blind = Unit((-.08f - Cosine) * 1.96f) * Unit((Range - 6.f) / 6.f);
    R.Noticed = (Look.Behind & (1u << (Mate.Index % 11))) != 0;
    // An unobserved run well outside the current field of view has no
    // precise target yet. Wait for a scan, carry or find another outlet.
    R.CanLocate = R.Known >= .14f || Cosine > -.34f - .12f * Read || Range < 8.f + 4.f * Read;
    return R;
}
}
