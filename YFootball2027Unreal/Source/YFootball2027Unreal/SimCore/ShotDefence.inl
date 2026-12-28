// The normal aerial contest assumes time to judge, jump and direct a header.
// On a fast shot there's only time to block. Test the actual ball, not the
// attacker's target. A glancing impact keeps more of the incident velocity.
bool FSimMatchWorld::BlockShot()
{
    using namespace Tactics;
    const Vec3 In = Ball.Vel;
    const Vec3 Axis = In.Norm2D();
    const Vec3 Lateral(-Axis.Y, Axis.X, 0);
    int Body = -1;
    float First = 1.e5f, Side = 0, Height = 0;
    for (const auto &P : Players)
    {
        if (P.Unavailable() || P.Profile.bIsGK || P.TouchCooldown > 0 || P.Index == Ball.LastTouchPlayerIdx) continue;
        // During a free kick Officials checks the swept segment against
        // the actual wall jump. Do not add a second stationary collider.
        if (P.InRestartWall && Ref.WallSteps > 0) continue;
        const Vec3 Offset = P.Pos - Ball.Pos;
        const float Ahead = Vec3::Dot2D(Offset, Axis);
        if (Ahead < -.23f || Ahead > .60f) continue;
        const float Z = Ball.Pos.Z - P.Pos.Z;
        const float Top = P.Profile.HeightM + BallRadius;
        if (Z > Top || Z < -.08f) continue;
        const float Sense = Ability(P.Profile.Interception);
        const bool Low = Z < .69f;
        const float Width = Low ? .40f + .16f * Sense : Z < Top - .30f ? .37f : .245f;
        const float Across = -Vec3::Dot2D(Offset, Lateral) / Width;
        const float Depth = Ahead / (Low ? .47f : .34f);
        if (Across * Across + Depth * Depth > 1.f) continue;
        const float Edge = Ahead - .3f * std::sqrt(1.f - Across * Across);
        if (Edge >= First) continue;
        Body = P.Index;
        First = Edge;
        Side = Across;
        Height = Z;
    }
    if (Body < 0) return false;
    auto &P = Players[Body];
    const float Glance = Side * Side;
    const float Vertical = Height > 1.3f ? -.12f : .14f;
    const float Speed = In.Len();
    Ball.Vel = In * (-.30f + .94f * Glance) + Lateral * (.58f * Side * Speed) +
               Vec3(0, 0, Vertical * Speed * (1.f - .45f * Glance));
    Ball.Spin = Ball.Spin * .38f + Vec3(0, 0, Side * Speed * .45f);
    P.TouchCooldown = .26f;
    Ball.LastTouchPlayerIdx = Body;
    Ball.LastTouchTeam = P.Team;
    const auto Ev = RecordBallEvent(EBallEventKind::BlockDeflect, Body, In, Ball.Vel, Ball.Pos);
    if (CurrentShotId)
        AppendShotImpact(CurrentShotId, Ev, Body, EBallEventKind::BlockDeflect, EKeeperContactClass::None, In,
                         Ball.Vel);
    PendingShot.CommitSec = 0.f;
    RecordTouch(Body, false,ReadIntervention(P,In,false,false));
    return true;
}

namespace Keeping
{
static bool InArea(const Vec3 &Ball, float Out)
{
    return Laws::Box(Ball, -Out, BallRadius);
}

// Once the ball is gathered at chest height, choose the tempo of the
// release from the visible outlets. The catch and rise keep their normal
// duration. Hands, outlet selection and foot contact remain separate.
static float DistributionPace(const FSimMatchWorld &W, const FSimPlayer &G, float Dir)
{
    using namespace Tactics;
    const auto &Plan = W.GetTacticalState().Team[G.Team];
    const auto &Style = W.Config.Tactics[G.Team].Style;
    const int Margin = G.Team ? W.AwayGoals - W.HomeGoals : W.HomeGoals - W.AwayGoals;
    const float Late = Unit((W.MatchMinutes - 70.f) / 18.f);
    const float Read = TechniqueLevel(.52f * G.Profile.GKAwareness + .48f * G.Profile.Vision);
    float Chance = 0;
    for (int I = 11 * G.Team + 1; I < 11 * G.Team + 11; ++I)
    {
        const auto &P = W.Players[I];
        if (P.Unavailable() || P.StunTimer > .2f) continue;
        const Vec3 Point = P.Pos + P.Vel * .56f;
        const Vec3 Line = Point - G.Pos;
        const float Range = Line.Len2D();
        if (Line.X * Dir < 5.f || Range > 35.f) continue;
        const float Room = Space(W, G.Team, Point, .40f);
        if (Room < 3.f) continue;
        const float Progress = Unit((Line.X * Dir - 6.f) / 19.f);
        const float Sprint = Unit(P.Vel.X * Dir / 5.f);
        const float Clear = Lane(W, G.Team, G.Pos, Point, Range / 17.f, .42f, Range > 25.f);
        const float Value = Unit((Room - 2.f) / 6.f) * Clear * (.33f + .46f * Progress + .21f * Sprint);
        Chance = std::max(Value, Chance);
    }
    const float Rush = .24f * (Style == EPlayStyle::QuickCounter) + .12f * Plan.Direct + .41f * Plan.Tempo;
    return ClampF(.58f + Rush + Chance * (.32f + .55f * Read) +
                      Late * (Margin < 0   ? .54f
                              : Margin > 0 ? -.74f
                                           : 0.f),
                  .29f, 2.25f);
}

// Offer behind a centre-back to one side of the goal, so a square
// return has an angle and a missed reception is less likely to run in.
static Vec3 ReturnLane(const FSimMatchWorld &W, const FSimPlayer &G, float Dir, float Depth)
{
    using namespace Tactics;
    const Vec3 At = W.Ball.Pos;
    float Best = -100.f;
    Vec3 Spot = G.Pos;
    const float Pace = (G.Profile.RoleCode == 7 ? .27f : .19f);
    const float X = ClampF(Pace * Depth + .68f, 2.f, std::min(8.2f, Depth - 3.f));
    for (float Y : {0.f, 4.65f, -4.65f, 7.8f, -7.8f})
    {
        const Vec3 Option((-PitchHalfX + X) * Dir, Y * Dir, 0);
        const float D = (Option - At).Len2D();
        const float Free = Unit((Space(W, G.Team, Option, .31f) - 2.f) / 8.f);
        const float Clear = Lane(W, G.Team, At, Option, D / 16.f, .2f, false);
        const float Across = std::fabs(At.Y - Option.Y);
        const float Angle = Unit((Across - 2.f) / 6.f);
        const float Side = std::fabs(Y) > 4.f ? .12f : 0.f;
        const float Value = .55f * Clear + .32f * Free + Angle * .14f + Side - .021f * (Option - G.Pos).Len2D() -
                            .019f * D - .031f * std::fabs(Y) - .12f * Unit((D - 20.f) / 6.f);
        if (Value > Best)
        {
            Best = Value;
            Spot = Option;
        }
    }
    return Spot;
}

// A set keeper presents a larger target than one running across goal.
// Assess cover from the current locations, not the opponent's pass/shot choice.
static Vec3 SetPosition(const FSimMatchWorld &W, const FSimPlayer &G, float Out)
{
    using namespace Tactics;
    const auto &B = W.Ball;
    const float Line = -Out * PitchHalfX;
    const float Depth = std::max(.1f, (B.Pos.X - Line) * Out);
    if (B.OwnerIdx >= 0 && W.Players[B.OwnerIdx].Team == G.Team && G.Index != B.OwnerIdx &&
        W.GetTacticalState().Control.Stable && Depth > 8.f && Depth < 29.f)
        return ReturnLane(W, G, Out, Depth);
    const bool Sweep = G.Profile.RoleCode == 7;
    const float Read = Unit((G.Profile.GKAwareness - 40.f) / 65.f);
    const float Wide = Unit((std::fabs(B.Pos.Y) - 6.f) / 11.f);
    float Step =
        ClampF(1.2f + .038f * Depth + std::max(0.f, Depth - 15.f) * (Sweep ? .16f : .062f), 1.3f, Sweep ? 12.5f : 8.f);
    Vec3 See = B.Pos;
    if (B.OwnerIdx >= 0 && W.Players[B.OwnerIdx].Team != G.Team && Depth < 27.f)
    {
        const auto &Runner = W.Players[B.OwnerIdx];
        const Vec3 Goal(Line, 0, 0);
        const Vec3 ShotAxis = (Goal - B.Pos).Norm2D();
        float Covered = 0;
        for (int I = G.Team * 11 + 1; I < G.Team * 11 + 11; ++I)
        {
            const auto &Mate = W.Players[I];
            if (Mate.Unavailable() || Mate.StunTimer > .25f) continue;
            const Vec3 R = Mate.Pos + Mate.Vel * .20f - B.Pos;
            const float Ahead = Vec3::Dot2D(R, ShotAxis);
            if (Ahead < -.25f || Ahead > Depth) continue;
            Covered =
                std::max(Covered, Unit((4.f - (R - ShotAxis * Ahead).Len2D()) / 2.6f) * Unit((Ahead + .25f) / 1.25f));
        }
        const float Gap = (B.Pos - Runner.Pos).Len2D();
        const float Heavy = Unit((Gap - .64f) / .65f);
        const float Approach = Unit((1.5f + Vec3::Dot2D(Runner.Vel, ShotAxis)) / 6.5f);
        const float Break = Unit((26.f - Depth) / 9.f) * (1.f - Covered) * (1.f - Wide);
        // Brake on a tidy touch. On a long touch, move past the normal
        // angle bisector towards the loose ball, leaving the chip available.
        const float Take = .38f + .16f * Sweep + .26f * Read + .22f * Approach;
        const float Close = std::min(Depth - .68f, 2.8f + Take * (3.1f + Heavy * 3.9f));
        Step = LerpF(Step, std::max(1.f, Close), Unit(Break * Take));
        See += Runner.Vel * (.09f * Read * Approach);
    }
    Vec3 Fall;
    float Time = 0;
    if (B.OwnerIdx < 0 && B.LastTouchTeam != G.Team && BoxFlight(W, Fall, Time))
    {
        const float Anticipate = Unit(.56f + .37f * Read - .12f * Time);
        const float Zone = PitchHalfX + Fall.X * Out;
        const float Reach = AirWidth(G, 2.38f, true);
        const float ETA = Arrival(G, Fall, Reach);
        const float Close = (Fall - G.Pos).Len2D();
        if (Zone < 7.75f && std::fabs(Fall.Y) < 6.8f && G.AirLeapTimer <= 0 && ETA <= Time + .12f * Read &&
            Close < 5.4f + 1.65f * Read)
            return Fall;
        // When the ball is out of reach, prepare for the next header.
        // Orient towards where it can be played, not the corner flag.
        See = Fall * Anticipate + B.Pos * (1.f - Anticipate);
        Step = 1.04f + .50f * Unit(Zone / 8.f);
    }
    else if (B.OwnerIdx < 0 && !W.GetTacticalState().Control.Stable && Depth < 20.f && B.Pos.Z > .75f &&
             std::fabs(B.Vel.Y) > 5.f)
    {
        // Track a cross across the face of goal as it travels. Never inspect
        // an intended receiver on the other team.
        See += B.Vel * (.06f + .12f * Read);
    }
    Step = std::max(.68f, std::min(Step, Depth * .80f + .45f));
    const float Front = std::max(.45f, (See.X - Line) * Out);
    const float Top = std::atan2(See.Y + GoalHalfY, Front);
    const float Base = std::atan2(See.Y - GoalHalfY, Front);
    const float Slope = std::tan(.5f * (Top + Base));
    const float Post = GoalHalfY - (.34f + .27f * (1.f - Read));
    // Advancing too far while pinned to the posts leaves both corners on
    // the same side of the keeper against a cut-in from near the byline.
    // Find where the bisector still intersects the reachable near-post lane.
    const float Tight = Unit((std::fabs(See.Y) - 3.f) / 4.f) * Unit((16.f - Front) / 7.f);
    const float Rail = Post + Tight * (.48f + .28f * Read);
    if (Tight > 0 && std::fabs(Slope) > .05f && B.LastTouchTeam != G.Team)
    {
        const float Limit = Front - (std::fabs(See.Y) - Rail) / std::fabs(Slope);
        Step = std::min(Step, std::max(.42f, Limit));
    }
    const float Across = See.Y - std::max(0.f, Front - Step) * Slope;
    return {Line + Out * Step, ClampF(Across * (.85f + .18f * Read), -Rail, Rail), 0};
}

// A low cross and an acute shot can have the same velocity along the
// goal line. Use only a released attempt and the keeper's current stance.
// At a sharp angle his chest is not parallel to the goal. Rotate the
// existing contact envelope, without granting extra reach or a new dive.
struct FShotPlane
{
    bool Angled = false;
    Vec3 Facing{}, Side{};
    float ETA = 0;
    Vec3 Meet{};
};
static FShotPlane ReadAngle(const FSimBall& B, const FSimPlayer& G, float Out, float Until)
{
    FShotPlane R;
    const float Toward = -B.Vel.X * Out;
    const float Speed = B.Vel.Len2D();
    if (Toward < .5f || Speed < 7.5f || std::fabs(B.Vel.Y) < Toward * .80f ||
        Until > 1.35f || PitchHalfX + Out * B.Pos.X > 14.f || std::fabs(B.Pos.Y) > 20.16f) return R;
    R.Facing = {std::cos(G.FacingYawRad), std::sin(G.FacingYawRad), 0};
    R.Side = {-R.Facing.Y, R.Facing.X, 0};
    const float Nearing = -Vec3::Dot2D(B.Vel, R.Facing);
    if (Nearing < .48f * Speed || R.Facing.X * Out < -.1f) return R;
    R.Angled = true;
    const float Distance = Vec3::Dot2D(B.Pos - G.Pos, R.Facing);
    R.ETA = ClampF((Distance - .31f) / Nearing, 0.f, std::max(0.f, Until));
    const Vec3 Aim = B.Pos + B.Vel * R.ETA + ComputeAccel(B.Vel,B.Spin) * (.5f * R.ETA * R.ETA);
    R.Meet = G.Pos + R.Side * ClampF(Vec3::Dot2D(Aim-G.Pos, R.Side), -3.9f, 3.9f);
    R.Meet.X = Out * std::max(-PitchHalfX + .12f, R.Meet.X * Out);
    R.Meet.Y = ClampF(R.Meet.Y, -GoalHalfY - 1.2f, GoalHalfY + 1.2f);
    return R;
}

// Keep the residual momentum of a stretched hand. A well-set save can
// push play towards the flank; when extended, steer it past the near post.
static Vec3 Parry(const FSimPlayer &G, const FSimBall &B, float Out, float Side, float Stretch, float Angle,
                  float Speed, float Up)
{
    using namespace Tactics;
    const float FromLine = std::max(.08f, PitchHalfX + Out * B.Pos.X);
    const float PastPost = GoalHalfY + BallRadius + .42f - Side * B.Pos.Y;
    const float Heat = Unit((B.Vel.Len() - 17.f) / 11.f);
    const float Tall = Unit((B.Pos.Z - 1.33f) / .8f);
    const float Outward = Unit((B.Vel.Y * Side + .5f) / 5.f);
    const float Control = Unit((G.Profile.GKSaving - 40.f) / 65.f);
    const float AngleRisk = Unit(.14f + .42f * Stretch + .31f * Heat + .24f * Tall + .19f * Outward - .13f * Control);
    const float Pace = std::min(.84f * B.Vel.Len(), (8.7f + Speed * 3.8f) * (.74f + .36f * Heat));
    const float Tip = ClampF(.77f * FromLine / std::max(.55f, PastPost), .045f, .84f);
    const float Longitudinal = Angle < AngleRisk ? -Tip : .15f + .39f * (1.f - Stretch) * Control;
    const float Rise = .10f + .20f * Up + .16f * Tall;
    const Vec3 Flight(Out * Longitudinal, Side, Rise);
    return Flight * (Pace / Flight.Len());
}
}

// Pick up a slow through ball or a genuinely exposed touch. Check both hands
// against the ball now. Winning a forecast alone never transfers possession.
bool FSimMatchWorld::CollectLowBall()
{
    if (Ball.Pos.Z > 1.27f || Ball.FreeKickGraceTimer > 0 || PendingShot.bActive ||
        std::fabs(Ball.Pos.X) < PitchHalfX - 16.5f || Ball.Vel.Len() > 17.5f)
        return false;
    const int T = Ball.Pos.X * HomeAttackDir > 0 ? 1 : 0;
    const float Out = T ? -float(HomeAttackDir) : float(HomeAttackDir);
    auto &K = Players[T * 11];
    if (!K.Profile.bIsGK || K.Unavailable() || K.TouchCooldown > 0 || K.StunTimer > 0 || K.RecoverTime > 0 ||
        K.ReboundWindow > 0 || K.AirLeapTimer > 0 || Ball.LastTouchTeam == T || Ball.LastTouchPlayerIdx < 0 ||
        !Keeping::InArea(Ball.Pos, Out) || (ActivePass.bActive && ActivePass.Team == T))
        return false;
    if (Ref.HandsRestricted == K.Index || Ref.Rehandle == K.Index || Ref.Delivery.Taker == K.Index) return false;
    const Vec3 Gap = Ball.Pos - K.Pos;
    const float Range = Gap.Len2D();
    const float Reach = Tactics::Unit((K.Profile.GKReach - 40.f) / 65.f);
    if (Gap.X * Out < -.15f || Range > .72f + .31f * Reach ||
        (Range > .38f && Vec3::Dot2D(Ball.Vel - K.Vel, Gap) > 1.3f))
        return false;
    if (Ball.OwnerIdx >= 0)
    {
        const auto &P = Players[Ball.OwnerIdx];
        const float Touch = (Ball.Pos - P.Pos).Len2D();
        if (P.Team == T || P.WindTicks || P.SkillTimer > 0 || Touch < .82f || Touch < Range + .18f ||
            (P.Pos - K.Pos).Len2D() + .13f < Touch)
            return false;
    }
    if (CheckHands(K)) return true;
    const Vec3 In = Ball.Vel;
    Ball.LastTouchTeam = T;
    Ball.OwnerIdx = Ball.LastTouchPlayerIdx = K.Index;
    K.ContactBall = Ball.Pos;
    KeeperControl(K);
    K.ScoopTime = .46f;
    K.TouchCooldown = .48f;
    K.Vel = Ball.Spin = Ball.Vel = {};
    K.AnimTimer = K.DecisionTimer = 0;
    K.AnimState = EActionAnim::Idle;
    RecordTouch(K.Index);
    if (Phase != EMatchPhase::LivePlay) return true;
    const auto Event = RecordBallEvent(EBallEventKind::KeeperClaim, K.Index, In, Ball.Vel, Ball.Pos, 0, 0,
                                       EKeeperContactClass::ClearCatch);
    if (CurrentShotId)
    {
        AppendShotImpact(CurrentShotId, Event, K.Index, EBallEventKind::KeeperClaim, EKeeperContactClass::ClearCatch,
                         In, Ball.Vel);
        CloseActiveShotChain();
    }
    return true;
}
