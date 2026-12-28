// In team coordinates. Moving the line forward is safe only when the passer
// cannot play forward immediately. An unpressured passer facing the line is
// a cue to protect the space behind it.
namespace Tactics
{
#include "SimCore/Challenges.inl"
// The ball is visibly falling from the keeper's grasp. This is different
// from receiving a back-pass at his feet. AI forwards screen a receiver
// through this movement instead of chasing an untouchable ball.
static bool DroppingToKick(const FSimPlayer &G)
{
    return G.Profile.bIsGK && G.WindTicks > 0 && G.ContactBall.Z > .68f && G.AnimState == EActionAnim::KickPass &&
           G.StrikeRestart == ESetPieceType::None;
}

// The keeper's body and support foot reveal the chosen release. A teammate
// in the first few metres can make space for a clearance, even if the
// intended long receiver is still moving. Never drag that receiver away.
static bool ClearKickLane(const FSimMatchWorld &W, const FSimPlayer &P, const FTeamPlan &Plan, Vec3 &Target)
{
    if (W.Ball.OwnerIdx != 11 * P.Team || Plan.Receiver == P.Index || P.WindTicks || P.StunTimer > 0) return false;
    const auto &G = W.Players[W.Ball.OwnerIdx];
    if (!DroppingToKick(G) || Plan.Passer != G.Index || (Plan.Destination - G.Pos).Len2D() < 9.f) return false;
    const auto Forward = (Plan.Destination - G.Pos).Norm2D();
    const Vec3 Lateral(-Forward.Y, Forward.X, 0);
    const Vec3 Offset = P.Pos - W.Ball.Pos;
    const float Depth = Vec3::Dot2D(Offset, Forward);
    if (Depth < -.2f || Depth > 6.7f) return false;
    const float Across = Vec3::Dot2D(Offset, Lateral);
    const float End = Vec3::Dot2D(Target - W.Ball.Pos, Lateral);
    const float Speed = Vec3::Dot2D(P.Vel, Lateral);
    const float Soon = Across + .37f * Speed;
    if (std::fabs(Across) > 2.15f && std::fabs(Soon) > 1.6f && Across * Soon > 0.f && End * Across > 0.f) return false;
    const float Side = std::fabs(Across) > .85f ? Sign(Across) : std::fabs(Speed) > 1.f ? Sign(Speed) : Sign(End);
    const float Separation = Side * std::max(2.65f, std::fabs(Across) + .9f);
    Target = Inside(P.Pos + Lateral * (Separation - Across) + Forward * .65f, .8f);
    return true;
}

// An uncertain touch in midfield can briefly reverse a far-side runner's
// next assignment. Let the runner shorten the stride and watch the ball for
// one glance. A threat, a settled touch or an active assignment wins now.
// Never alter the holder, the pursuit race or either side's possession read.
static bool CheckDistantTurn(const FSimMatchWorld &W, FTacticalState &State, const FSimPlayer &P, Vec3 &Aim)
{
    const auto &Read = State.Control;
    const auto &Plan = State.Team[P.Team];
    const auto &Task = State.Orders[P.Index];
    auto &Until = State.CheckRunUntil[P.Index];
    const auto Now = W.WorldStep();
    const float Dir = P.Team ? -float(W.HomeAttackDir) : float(W.HomeAttackDir);
    const bool Engaged = Plan.Chaser == P.Index || Plan.Second == P.Index || Plan.Presser == P.Index ||
                         Plan.Cover == P.Index || Plan.Sprinter == P.Index || Plan.Link == P.Index ||
                         Plan.Receiver == P.Index || Task.Opponent >= 0 || Task.Job == ETask::Receive ||
                         Task.Job == ETask::Chase || Task.Job == ETask::SecondBall || Task.Job == ETask::Press ||
                         Task.Job == ETask::Intercept;
    const bool Flight = Read.Kind == EBallSituation::GroundPass || Read.Kind == EBallSituation::Aerial;
    const bool Loose = Read.Kind == EBallSituation::Loose || Read.Kind == EBallSituation::BodyDuel;
    const float Depth = std::min(W.Ball.Pos.X * Dir, Read.Point.X * Dir);
    const bool Danger =
        Depth < -23.f || (W.Ball.Vel.X * Dir < -7.f && Depth < -8.f) || Read.Kind == EBallSituation::Shot;
    const Vec3 Gap = W.Ball.Pos - P.Pos, Run = Aim - P.Pos;
    const auto Cancel = [&]()
    {
        Until = 0;
        return false;
    };
    if (Read.Stable || Engaged || (!Flight && !Loose) || Danger || Plan.StepUntil > Now || P.Unavailable() || P.WindTicks ||
        P.StunTimer > 0 || W.Phase != EMatchPhase::LivePlay || Vec3::Dot2D(Gap, Gap) < 196.f ||
        (Read.Point - P.Pos).Len2D() < 10.f || (W.Ball.OwnerIdx == P.Index))
        return Cancel();
    // Never drift upfield past the last defender, or wait to track a runner
    // entering the space behind our last line.
    if ((P.Vel.X * Dir > 0 && P.Pos.X * Dir > Plan.Line - 3.f) || (P.Pos.X * Dir < -25.f && Run.X * Dir < 0) ||
        State.ReboundTime > 0 || Vec3::Dot2D(P.Vel, Run) >= 0.f)
        return Cancel();
    const float Speed = P.Vel.Len2D();
    if (Until <= Now)
    {
        if (Until && Now - Until < 15u) return false;
        const Vec3 Previous = P.CachedAITarget - P.Pos;
        if (Speed < 1.45f || Run.Len2D() < 2.5f || Previous.Len2D() < 2.5f ||
            Vec3::Dot2D(Previous, P.Vel) < .25f * Speed * Previous.Len2D() ||
            Vec3::Dot2D(Previous.Norm2D(), Run.Norm2D()) > -.55f)
            return false;
        const float Skill =
            TechniqueLevel(.54f * P.Profile.Vision + .46f * P.Profile.Positioning) * P.Profile.ProficiencyMul;
        const float Certainty = std::fabs(Read.HomeShare - .5f) * 2.f;
        const float Delay = .173f - .073f * Skill - .046f * Certainty;
        Until = Now + uint32_t(std::max(3.f, std::round(Delay / SimFixedDt)));
    }
    // Steering still goes through Move, fatigue, turning and surface grip.
    Aim = Inside(P.Pos + P.Vel * .19f);
    return true;
}

// Recompute the second-last opponent, accounting for defenders crossing each
// other. Only for planning. OffsideAtRelease remains the actual decision.
static float ReleaseLine(const FSimMatchWorld &W, int Team, float Dir, float Seconds)
{
    float First = -100.f, Second = -100.f;
    for (int J = (1 - Team) * 11; J < (2 - Team) * 11; ++J)
    {
        const auto &Opp = W.Players[J];
        if (Opp.Unavailable()) continue;
        const float X = (Opp.Pos.X + Opp.Vel.X * Seconds) * Dir;
        Second = std::max(Second, std::min(First, X));
        First = std::max(First, X);
    }
    return std::max(0.f, std::max(W.Ball.Pos.X * Dir, Second));
}

// Shared by the passer and the runner. Both can see the ball, the moving
// defensive line and their own side's kick preparation. Neither can see a
// later offside decision. A late change in the line can still beat the run.
static float RunTiming(const FSimPlayer &R)
{
    const auto &A = R.Profile;
    return Unit(TechniqueLevel(.71f * A.Positioning + .29f * A.Vision) * A.ProficiencyMul *
                (.84f + .16f * Unit(R.Stamina * .01f)));
}

// The runner looks over a shoulder between strides. Remember two public
// observations, so that one fast step by the defender can beat a late scan.
// The law still uses the actual second-last player at foot contact.
static void ObserveLine(const FSimMatchWorld &W, int Team, float Dir, FTeamPlan &Plan)
{
    if (!W.WorldStep() || (Plan.SawLine && W.WorldStep() - Plan.ScanAt < 9u)) return;
    Plan.PreviousLine = Plan.SeenLine;
    Plan.PreviousSpeed = Plan.SeenSpeed;
    Plan.PreviousScan = Plan.ScanAt;
    Plan.SeenLine = Plan.Line;
    Plan.SeenSpeed = (ReleaseLine(W, Team, Dir, .16f) - Plan.Line) / .16f;
    Plan.PreviousRuns = Plan.SeenRuns;
    for (int N = 0; N < 11; ++N)
    {
        const auto& Mate = W.Players[Team * 11 + N];
        Plan.SeenRuns[N] = {Mate.Pos.X * Dir, Mate.Vel.X * Dir};
    }
    Plan.ScanAt = W.WorldStep();
    Plan.SawLine = true;
}

static float SeenAtKick(const FSimMatchWorld &W, int Team, float Current, float Delay, float Read)
{
    const auto &Plan = W.GetTacticalState().Team[Team];
    if (!Plan.PreviousScan || W.WorldStep() < Plan.PreviousScan) return Current;
    const float Age = (W.WorldStep() - Plan.PreviousScan) * SimFixedDt;
    if (Age > .35f || Plan.PreviousLine < 1.f) return Current;
    const float FromLastLook = Plan.PreviousLine + Plan.PreviousSpeed * (Age + Delay);
    const float Slip = ClampF(FromLastLook - Current, -1.6f, 1.6f);
    return Current + Slip * (.84f - .68f * Read);
}

static float KickLine(const FSimMatchWorld &W, const FSimPlayer &R, float Current, float Dir, float Delay, float Read)
{
    const float Future = ReleaseLine(W, R.Team, Dir, std::min(.38f, Delay));
    return SeenAtKick(W, R.Team, LerpF(Current, Future, .44f + .48f * Read), Delay, Read);
}

// Estimate the player's position at the kick, without snapping to the line.
// An attacker coming back from an offside position has to make up the full
// gap, allowing for slowing down as the pass is struck.
static float RunAtKick(const FSimPlayer &R, float Dir, float Delay)
{
    const float Speed = R.Vel.X * Dir;
    const float Brake = 6.2f + .043f * R.Profile.Agility;
    const float T = std::min(Delay, std::fabs(Speed) / Brake);
    const float Change = Brake * T * (Delay - .5f * T);
    const float Timing = RunTiming(R);
    return R.Pos.X * Dir + Speed * Delay + (Speed < 0 ? Change : -.56f * Change * Timing);
}

// A midfielder scans the runner and the last defender together, then looks
// down to plant the foot. Under pressure the older observation carries more
// weight. Project both with the same reaction delay, never the referee's
// mask or the taker's actual future contact tick. A runner coming back
// across the line must still cover the full gap.
static float ReadRunGap(const FSimMatchWorld &W, const FSimPlayer &R, const FTeamPlan &Plan,
                        float Dir, float Delay, float Read, float Pressure, float View)
{
    const auto Now = W.WorldStep();
    const float Focus = Unit(Read * (1.f - .45f * Pressure - .45f * View));
    const float Look = .22f - .14f * Focus;
    const float Recent = (Now - Plan.ScanAt) * SimFixedDt;
    const float Old = (Now - Plan.PreviousScan) * SimFixedDt;
    const float Weight = Plan.PreviousScan && Old > Recent && Old < .48f ?
        Unit((Look - Recent) / (Old - Recent)) : 0.f;
    const auto Estimate = [&](const FTeamPlan::FRunRead &Mate, float Line, float Speed, float Age)
    {
        // A diagonal runner may shorten the last stride. Allow for a
        // perceived check or early release in proportion to the closing rate.
        const float Closing = Mate.Speed - Speed;
        const float Check = ClampF(.048f + .105f * (1.f - Focus), 0.f, Delay);
        return Line - Mate.Depth - Closing * (Age + Delay) + std::max(0.f, Closing) * Check;
    };
    const int N = R.Index % 11;
    const float Margin = LerpF(Estimate(Plan.SeenRuns[N], Plan.SeenLine, Plan.SeenSpeed, Recent),
                               Estimate(Plan.PreviousRuns[N], Plan.PreviousLine, Plan.PreviousSpeed, Old), Weight);
    // A sudden turn back or a high-speed return is visible between scans.
    const float Live = Plan.Line - RunAtKick(R, Dir, Delay);
    if (R.Vel.X * Dir < -.8f || !Plan.SawLine || Recent > .33f) return Live;
    return Margin;
}

// The passer is planting. Stop running parallel to the line as soon as
// there is room to accelerate without crossing it before foot contact.
static bool TimeReceiver(const FSimMatchWorld &W, const FSimPlayer &R, float Dir, const FTeamPlan &Plan, float &Gate,
                         float &Horizon)
{
    if (Plan.Receiver != R.Index || Plan.Passer < 0 || Plan.Passer != W.Ball.OwnerIdx || Plan.Line < 1.f ||
        Plan.Destination.X * Dir < Plan.Line - .8f || R.Pos.X * Dir < Plan.Line - 6.f)
        return false;
    const auto &P = W.Players[Plan.Passer];
    if (P.WindTicks <= 0 || P.Team != R.Team) return false;
    const float Timing = RunTiming(R);
    Horizon = std::max(SimFixedDt, P.WindTicks * SimFixedDt);
    if (Plan.SawLine && P.WindLength > 0)
    {
        // Read the plant and swing, which vary with the kick. Once the
        // runner sees the forward swing he commits the last stride.
        const float Glance = Unit(.5f - .5f * Facing(R, (P.Pos - R.Pos).Norm2D()));
        const float Cue = P.StrikeType == 2 ? .24f : .18f;
        const float React = .045f + .045f * Glance + .055f * (1.f - Timing);
        Horizon = std::max(SimFixedDt, Cue - Plan.PassAge - React);
    }
    Gate = KickLine(W, R, Plan.Line, Dir, Horizon, Timing) - .035f - .40f * (1.f - Timing);
    return true;
}

// Start across the shoulder while the next passer is preparing to receive.
// The runner sees the flight and the open body, never a pending pass choice.
// The supporting player and the far-side guard keep their existing jobs.
static int BendRun(const FSimMatchWorld &W, FTacticalState &State, int Team, float Dir, int Previous)
{
    const auto &Read = State.Control;
    auto &Plan = State.Team[Team];
    const auto &Claim = Read.Claim[Team];
    if (W.Ball.OwnerIdx >= 0 || Plan.Receiver < 0 || W.Ball.LastTouchTeam != Team) Plan.ChannelRunner = -1;
    if (W.Ball.OwnerIdx >= 0 || Read.Kind != EBallSituation::GroundPass || Read.Contested || Read.Advantage != Team ||
        Claim.Player < 0 || Claim.High || Claim.ClosingOnly || Claim.ContactSec > .66f || Plan.Line < 8.f ||
        Plan.Line > 41.f || Plan.Scanning != Claim.Player || Plan.Receiver != Claim.Player || Claim.Player / 11 != Team)
        return -1;
    const auto &Next = W.Players[Claim.Player];
    const float X = Claim.Point.X * Dir;
    if (Next.Unavailable() || Next.Profile.bIsGK || Next.StunTimer > .01f || Next.BraceTime > .01f || X < -12.f ||
        X > 31.f || Plan.Line - X < 6.f || Plan.Line - X > 30.f ||
        std::max(Facing(Next, {Dir, 0, 0}), Plan.Opening.X * Dir) < .30f ||
        Space(W, Team, Claim.Point, Claim.ContactSec) < 2.7f)
        return -1;
    const float Wait = Claim.ContactSec + .22f + .17f * (1.f - Awareness(Next));
    float Best = .29f;
    int Who = -1;
    Vec3 Target{};
    for (int I = Team * 11 + 1; I < Team * 11 + 11; ++I)
    {
        const auto &Order = State.Orders[I];
        const auto &Q = W.Players[I];
        if (Plan.ChannelRunner >= 0 && I != Plan.ChannelRunner) continue;
        if (Order.Job != ETask::RunBehind || I == Claim.Player || I == Plan.Passer || I == Plan.Link || Q.Unavailable() ||
            Q.StunTimer > 0.f || Q.BraceTime > 0.f || Q.WindTicks || Q.SkillTimer > 0 || Q.Stamina < 15.f ||
            Q.Pos.X * Dir < X + 2.f || (Q.Pos - Claim.Point).Len2D() > 31.f)
            continue;
        const float Gap = Plan.Line - Q.Pos.X * Dir;
        if (Gap < .25f || Gap > 9.5f) continue;
        const float Timing = RunTiming(Q);
        if (I != Previous && Claim.ContactSec < .275f - .115f * Timing) continue;
        const float Line = KickLine(W, Q, Plan.Line, Dir, Wait, Timing);
        const float Brake = std::max(0.f, Q.Vel.X * Dir);
        const float Buffer = .46f + (1.f - Timing) * .85f + .28f * Brake + Claim.ContactSec * 1.15f;
        const float Depth = std::min(Plan.Line - .28f, Line - Buffer);
        if (Depth < Q.Pos.X * Dir - 1.7f) continue;
        const float Across = Q.Pos.Y * Dir;
        const float Width = std::clamp(1.65f + Wait * 2.8f, .9f, 4.2f);
        for (float Side : {-1.f, 1.f})
        {
            if (Plan.ChannelRunner >= 0 && Side > 0) break;
            const float Y = Plan.ChannelRunner >= 0 ? Plan.ChannelY * Dir : Across + Side * Width;
            if (std::fabs(Y) > 27.f) continue;
            const Vec3 Arc{Depth * Dir, Y * Dir, 0};
            const Vec3 End = Inside({(Line + 4.4f) * Dir, (Y + Side * .85f) * Dir, 0.f}, 2.f);
            const float Run = Arrival(Q, End);
            const float Kick = Wait + (End - Claim.Point).Len2D() / 17.f;
            const auto &Keeper = W.Players[11 * (1 - Team)];
            if (!Keeper.Unavailable() && Keeper.Profile.bIsGK && Arrival(Keeper, End, 1.4f) + .16f < std::max(Run, Kick))
                continue;
            bool Crowded = false;
            for (int J = 11 * Team + 1; J < 11 * Team + 11; ++J)
            {
                const auto &Ally = W.Players[J];
                if (J == I || Ally.Unavailable()) continue;
                const Vec3 GapAtTurn = Ally.Pos + Ally.Vel * std::min(.48f, Wait) - Arc;
                if (Vec3::Dot2D(GapAtTurn, GapAtTurn) < 4.f)
                {
                    Crowded = true;
                    break;
                }
            }
            if (Crowded) continue;
            const float SpaceAtTurn = Space(W, Team, Arc, std::min(.45f, Wait));
            const float Free = Space(W, Team, End, .55f);
            if (SpaceAtTurn < 1.42f || Free < 2.2f) continue;
            const float Path = Lane(W, Team, Claim.Point, End, Kick - Wait, Wait, false);
            const float Continue = Vec3::Dot2D(Q.Vel, (Arc - Q.Pos).Norm2D());
            const float AcrossGoal = Unit((std::fabs(Across) - std::fabs(Y)) * .27f);
            const float Score = .23f * Unit((SpaceAtTurn - 1.4f) / 4.f) + .20f * Unit((Free - 2.2f) / 5.f) +
                                .19f * Path + .14f * Timing + .08f * AcrossGoal + .12f * Unit(Continue / 5.f) +
                                .055f * (I == Previous) - .21f * Unit((Run - Kick - .12f) / .78f) -
                                .11f * Unit((std::fabs(Y) - 14.f) / 9.f);
            if (Score > Best)
            {
                Best = Score;
                Who = I;
                Target = Arc;
            }
        }
    }
    if (Who >= 0)
    {
        Plan.ChannelRunner = Who;
        Plan.ChannelY = Target.Y;
        auto &Order = State.Orders[Who];
        Order.Target = Target;
        Order.Effort = .91f;
    }
    return Who;
}

// Send at most one player early. The cue is the carrier opening up
// towards goal. An unserved run will check back or bend into a channel.
static void BreakForward(const FSimMatchWorld &W, FTacticalState &State, int Team, float Dir)
{
    auto &Plan = State.Team[Team];
    const uint32_t Now = W.WorldStep();
    const int Prev = Plan.Sprinter;
    Plan.Sprinter = -1;
    const int Ready = Plan.Bending;
    Plan.Bending = W.Phase == EMatchPhase::LivePlay ? BendRun(W, State, Team, Dir, Ready) : -1;
    if (W.Ball.OwnerIdx < 0 || W.Phase != EMatchPhase::LivePlay || State.Control.Contested || Plan.Line < 5.f ||
        Plan.Line > 43.f)
        return;
    const auto &P = W.Players[W.Ball.OwnerIdx];
    if (P.Profile.bIsGK || P.Team != Team || P.WindTicks > 0 || P.StunTimer > 0.f || P.Pos.X * Dir < -12.f ||
        P.Pos.X * Dir > 32.f || Plan.Line - P.Pos.X * Dir < 4.8f)
        return;
    const float Open = Facing(P, Vec3(Dir, 0, 0));
    const float Room = Space(W, Team, W.Ball.Pos, .16f);
    if (Open < .34f || Room < 1.65f || State.OnBall > .92f) return;
    const bool Continuing = Prev >= 0 && Now - Plan.SpringStart < 31u;
    if (!Continuing && Now < Plan.SpringAgain) return;
    int Best = -1;
    float Score = -100.f;
    Vec3 Target;
    for (int I = Team * 11 + 1; I < Team * 11 + 11; ++I)
    {
        const auto &Q = W.Players[I];
        const auto &A = State.Orders[I];
        if ((Continuing && I != Prev) || I == P.Index || Q.Unavailable() || Q.StunTimer > .1f || Q.WindTicks ||
            Q.Stamina < 12.f ||
            (A.Job != ETask::RunBehind && A.Job != ETask::GiveAndGo && A.Job != ETask::Overlap &&
             A.Job != ETask::Underlap))
            continue;
        const float Depth = Q.Pos.X * Dir;
        const float Gap = Plan.Line - Depth;
        const float Range = (Q.Pos - P.Pos).Len2D();
        if (Gap < -.1f || Gap > 8.f || Depth - P.Pos.X * Dir < 1.f || Range > 30.f || Q.Vel.X * Dir < -.8f) continue;
        const float Timing = RunTiming(Q);
        const float Line = KickLine(W, Q, Plan.Line, Dir, .34f, Timing);
        const float Stride = RunAtKick(Q, Dir, .28f);
        const float Slack = Line - Stride;
        // Better readers wait longer on an advancing line.
        if (Slack < -.57f + .59f * Timing) continue;
        const float AimY = ClampF(A.Target.Y, Q.Pos.Y - 4.8f, Q.Pos.Y + 4.8f);
        const Vec3 End = Inside({Dir * (Line + 4.4f), AimY, 0.f}, 2.f);
        const float Free = Space(W, Team, End, .62f);
        const float LaneSpace = Space(W, Team, (Q.Pos + End) * .5f, .32f);
        if (Free < 1.6f || LaneSpace < .95f) continue;
        const float Chance = .41f * Unit((Free - 1.4f) / 5.f) + .22f * Unit((LaneSpace - .95f) / 3.f) + .16f * Timing +
                             .16f * Unit(Q.Vel.X * Dir / 5.f) + .11f * Q.Profile.Traits.Speedster +
                             .08f * (Ready == I) - .09f * Unit((std::fabs(AimY) - 12.f) / 11.f) -
                             .06f * Unit((Range - 18.f) / 9.f);
        if (Chance > Score)
        {
            Score = Chance;
            Best = I;
            Target = End;
        }
    }
    if (Best < 0 || (!Continuing && Score < .48f - .08f * Plan.Direct - .075f * Plan.Tempo)) return;
    if (!Continuing)
    {
        Plan.SpringStart = Now;
        Plan.SpringAgain = Now + 73;
    }
    Plan.Sprinter = Best;
    State.Orders[Best].Target = Target;
    State.Orders[Best].Effort = 1.f;
}

struct FLineRead
{
    float Depth = -PitchHalfX;
    float Advance = 0;
    float Drop = 0;
    float Cover = 0;
};

static FLineRead BackLine(const FSimMatchWorld &W, int Team, const FTeamPlan &Plan, float Dir)
{
    FLineRead R;
    const auto &B = W.Ball;
    if (B.OwnerIdx < 0 || W.Players[B.OwnerIdx].Team == Team || B.Pos.X * Dir < -32.f || B.Pos.X * Dir > 16.f) return R;
    const auto &Passer = W.Players[B.OwnerIdx];
    if (Passer.Profile.bIsGK || Passer.HoldTime > 0) return R;
    int Count = 0;
    float High = -100.f, Low = 100.f;
    for (int I = Team * 11 + 1; I < Team * 11 + 11; ++I)
    {
        const auto &P = W.Players[I];
        if (P.Unavailable() || P.StunTimer > .12f || (!CentreBack(P) && !FullBack(P))) continue;
        const float X = P.Pos.X * Dir;
        if (X > B.Pos.X * Dir - 1.8f) continue;
        ++Count;
        High = std::max(High, X);
        Low = std::min(Low, X);
    }
    if (Count < 2 || Low < -41.f) return R;
    R.Depth = Low;
    R.Cover = Unit((float(Count) - 1.f) / 2.f);
    const float Level = Unit((8.f - High + Low) / 5.f);
    float Danger = 0;
    for (int J = (1 - Team) * 11 + 1; J < (2 - Team) * 11; ++J)
    {
        const auto &M = W.Players[J];
        if (M.Unavailable() || J == B.OwnerIdx || M.StunTimer > .3f) continue;
        const float Along = M.Pos.X * Dir - Low;
        if (Along < -1.f || Along > 8.f) continue;
        const float Run = .38f + .62f * Unit(-M.Vel.X * Dir / 5.f);
        Danger = std::max(Danger, Run * Unit((9.f - Along) / 5.f) * Unit((28.f - std::fabs(M.Pos.Y)) / 11.f));
    }
    const float SpaceNow = Space(W, 1 - Team, B.Pos, .14f);
    const float Pressed = Unit((3.6f - SpaceNow) / 2.35f);
    const float FacingGoal = Unit(.47f + .58f * Facing(Passer, Vec3(-Dir, 0, 0)));
    const float Back = Unit((Passer.Vel.X * Dir - .6f) / 3.7f);
    const float Shape = Level * R.Cover;
    R.Advance = Shape * Pressed * (.48f + .52f * Plan.Press) * Unit((1.f - FacingGoal) * .90f + Back * .62f);
    R.Drop = Danger * (.34f + .66f * FacingGoal) * (1.f - .83f * Pressed) * (1.f - .65f * Back);
    return R;
}

// A centre-back calls one short step out. Preserve the depth call while
// the ball travels backwards. Abandon it as soon as pressure is beaten.
// Only the longitudinal target changes. Press, cover and ball contests
// retain their original players and the same acceleration limits.
static void StepTogether(const FSimMatchWorld &W, FTacticalState &State, int Team, float Dir)
{
    auto &Plan = State.Team[Team];
    const auto &B = W.Ball;
    const uint32_t Now = W.WorldStep();
    const bool Flight = B.OwnerIdx < 0;
    const bool Backward = Flight && B.LastTouchTeam == 1 - Team && B.Vel.X * Dir > 2.65f &&
                          State.Control.Kind == EBallSituation::GroundPass && !State.Control.Contested;
    if (W.Phase != EMatchPhase::LivePlay || B.Pos.X * Dir < -32.f || B.Pos.X * Dir > 21.f ||
        (Flight ? !Backward : W.Players[B.OwnerIdx].Team == Team))
    {
        Plan.StepUntil = 0;
        return;
    }
    const FLineRead Line = Flight ? FLineRead{} : BackLine(W, Team, Plan, Dir);
    if (!Flight && (Line.Cover < .49f || Line.Drop > .29f || Line.Advance < .10f || Plan.DelayCounter))
    {
        Plan.StepUntil = 0;
        return;
    }

    float First = PitchHalfX, Second = PitchHalfX, Last = -PitchHalfX;
    float Guide = 0;
    int Ready = 0;
    for (int I = 11 * Team + 1; I < 11 * Team + 11; ++I)
    {
        const auto &P = W.Players[I];
        if (P.Unavailable()) continue;
        const float Depth = P.Pos.X * Dir;
        First = std::min(First, Depth);
        if ((!CentreBack(P) && !FullBack(P)) || P.StunTimer > .1f || P.WindTicks || P.AirLeapTimer > .15f ||
            Depth > B.Pos.X * Dir - 3.f)
            continue;
        Second = std::min(Second, Depth);
        Last = std::max(Last, Depth);
        ++Ready;
        if (CentreBack(P)) Guide = std::max(Guide, TechniqueLevel(P.Profile.DefAwareness) * P.Profile.ProficiencyMul);
    }
    // A split line, a trailing midfielder or no cover invalidates the call.
    if (Ready < 3 || Second - First > .85f || Guide < .27f || Last - Second > 6.2f || First < -39.f || First > -6.f ||
        B.Pos.X * Dir - First < 6.f)
    {
        Plan.StepUntil = 0;
        return;
    }
    if (Now >= Plan.StepUntil)
    {
        Plan.StepUntil = 0;
        if (Now < Plan.NextStep) return;
        const float Retreat = Backward ? Unit((B.Vel.X * Dir - 4.f) / 8.f) : 0.f;
        const float Call = std::max(Line.Advance, Retreat * .79f);
        if (Call < .57f - .21f * Guide - .14f * Plan.Press) return;
        Plan.StepUntil = Now + 40;
        Plan.NextStep = Now + 75;
        Plan.StepDepth = std::min({-3.f, B.Pos.X * Dir - 4.f, First + 2.2f + 1.3f * Call + .8f * Plan.Press});
    }
    const float Limit = std::min(B.Pos.X * Dir - 3.f, Plan.StepDepth);
    for (int I = 11 * Team + 1; I < 11 * Team + 11; ++I)
    {
        const auto &P = W.Players[I];
        auto &A = State.Orders[I];
        if (P.Unavailable() || P.StunTimer > .1f || P.WindTicks || (!CentreBack(P) && !FullBack(P)) ||
            (A.Job != ETask::Shape && A.Job != ETask::Mark && A.Job != ETask::Guard))
            continue;
        const float Depth = P.Pos.X * Dir;
        if (Depth > Limit + 3.5f) continue;
        const float Read = TechniqueLevel(P.Profile.DefAwareness) * P.Profile.ProficiencyMul;
        const float Timing = Unit(.46f * Guide + .54f * Read);
        const float At = Limit - (1.f - Timing) * 1.25f;
        const float Along = A.Target.X * Dir;
        if (Along < At)
        {
            A.Target.X = Dir * LerpF(Along, At, .71f + .29f * Timing);
            A.Effort = std::max(A.Effort, .78f + .17f * Timing);
        }
    }
}

// Use a stable priority order. A free near-post runner cannot lose his
// marker to a harmless outlet just because the latter has an earlier slot.
static std::array<int, 10> ThreatOrder(const FSimMatchWorld &W, int Team, float Dir, Vec3 Focus)
{
    std::array<int, 10> Players{};
    std::array<float, 10> Rank{};
    for (int K = 0; K < 10; ++K)
    {
        const int I = 11 * (1 - Team) + 1 + K;
        const auto &P = W.Players[I];
        const Vec3 R = (P.Pos + P.Vel * .36f) * Dir;
        const float Dist = (R - Vec3(-PitchHalfX, 0, 0)).Len2D();
        const float Box = Unit((23.f - Dist) / 13.f);
        const float Cut =
            Focus.X < -35.f && std::fabs(Focus.Y) > 8.f && R.X >= Focus.X ? Unit((14.f - std::fabs(R.Y)) / 8.f) : 0.f;
        const float Score =
            W.HistoricalReplay() || P.Unavailable() || I == W.Ball.OwnerIdx
                ? -100.f
                : .42f * Unit((40.f - Dist) / 32.f) + .31f * Box + .17f * Cut + .18f * Unit(-P.Vel.X * Dir / 6.f) +
                      .12f * Unit((22.f - (Focus - R).Len2D()) / 15.f) + .08f * Ability(P.Profile.Positioning);
        int J = K;
        while (J > 0 && Score > Rank[J - 1])
        {
            Rank[J] = Rank[J - 1];
            Players[J] = Players[J - 1];
            --J;
        }
        Rank[J] = Score;
        Players[J] = I;
    }
    return Players;
}
}

namespace Tactics
{
// When play has drawn defenders to the near side, keep a credible
// diagonal outlet. Never take the original receiver, combination or a
// box run out of its assignment. Width varies with the starting board.
static void OfferWidth(const FSimMatchWorld &W, FTacticalState &State, int Team, Vec3 Focus, float Dir)
{
    const auto &Plan = State.Team[Team];
    if (!State.Control.Stable || W.Ball.OwnerIdx < 0 || Focus.X < -12.f || Focus.X > 30.f ||
        std::fabs(Focus.Y) < 9.5f || Plan.Phase == ETeamPhase::Counter)
        return;
    const float Side = -Sign(Focus.Y);
    int Drawn = 0, Far = 0;
    for (int I = (1 - Team) * 11 + 1; I < (2 - Team) * 11; ++I)
    {
        const auto &P = W.Players[I];
        if (P.Unavailable()) continue;
        const Vec3 Spot = (P.Pos + P.Vel * .22f) * Dir;
        Drawn += Spot.Y * Side < -4.f && std::fabs(Spot.X - Focus.X) < 19.f;
        Far += Spot.Y * Side > 15.f && std::fabs(Spot.X - Focus.X) < 19.f;
    }
    if (Drawn < 3 || Far >= 2) return;
    int Outlet = -1;
    float Best = -1.f;
    for (int I = Team * 11 + 1; I < Team * 11 + 11; ++I)
    {
        const auto &P = W.Players[I];
        const auto &O = State.Orders[I];
        const float Board = 68.f * P.ShapeY() * Side;
        if (P.Unavailable() || P.StunTimer > .14f || I == W.Ball.OwnerIdx || I == Plan.Link || P.WindTicks ||
            I == Plan.Receiver || I == Plan.Chaser || Board < 8.f || P.Pos.Y * Dir * Side < 3.f ||
            (O.Job != ETask::Shape && O.Job != ETask::Support && O.Job != ETask::RunBehind))
            continue;
        const bool Mid = P.Profile.Pos == "LMF" || P.Profile.Pos == "RMF";
        if (!Mid && !Winger(P) && !FullBack(P)) continue;
        const float Score = .25f * Mid + .56f * Winger(P) + .3f * Unit(Board / 24.f) +
                            .14f * Ability(P.Profile.FirstTouch) - .32f * P.Profile.Traits.CutInside;
        if (Score > Best)
        {
            Best = Score;
            Outlet = I;
        }
    }
    if (Outlet < 0) return;
    const auto &Player = W.Players[Outlet];
    auto &Order = State.Orders[Outlet];
    const float Width =
        ClampF(16.f + 25.f * std::fabs(Player.ShapeY()) + 9.f * (Plan.Width - 1.f) + .8f * (Drawn - 3), 17.f, 28.4f);
    const float Check = W.Players[W.Ball.OwnerIdx].Profile.Traits.LongBall ? .77f : .52f;
    const float Height = std::min(Focus.X + 6.f, Plan.Line - 1.65f);
    Order.Target.Y = Dir * Side * std::max(std::fabs(Order.Target.Y), Width);
    Order.Target.X = Dir * LerpF(Order.Target.X * Dir, Height, Check);
    Order.Effort = std::max(.84f, Order.Effort);
}

// While attacking, assign goal-side cover relative to the opposition
// outlets. One screen steps into the passing lane, one remains deeper.
// The full-back on the ball side keeps a genuine overlap.
static void ProtectTransition(const FSimMatchWorld &W, FTacticalState &State, int Team, Vec3 Focus, float Dir)
{
    const auto &Plan = State.Team[Team];
    if (Focus.X < 10.f || State.Possession != Team || W.Phase != EMatchPhase::LivePlay) return;
    const bool Loose = State.Control.Contested || State.Control.Kind == EBallSituation::Aerial;
    const float Caution = Unit(.43f - .41f * Plan.Risk + .21f * Loose + .12f * (Plan.Direct < 0.f));
    const float Side = Sign(Focus.Y);
    Vec3 Outlet{};
    float Best = .03f;
    int Main = -1;
    for (int J = 11 * (1 - Team) + 1; J < 11 * (2 - Team); ++J)
    {
        const auto &Opp = W.Players[J];
        if (Opp.Unavailable() || Opp.StunTimer > .35f) continue;
        const Vec3 Spot = (Opp.Pos + Opp.Vel * .40f) * Dir;
        if (Spot.X >= Focus.X - 4.f || Spot.X > 16.f || Spot.X < -12.f || std::fabs(Spot.Y) > 24.f) continue;
        const float Risk = .39f * Unit((16.f - Spot.X) / 21.f) + .22f * Unit((26.f - std::fabs(Spot.Y)) / 19.f) +
                           .18f * Unit(-Opp.Vel.X * Dir / 5.f) + .11f * Ability(Opp.Profile.Speed) +
                           .10f * Striker(Opp);
        if (Risk > Best)
        {
            Main = J;
            Outlet = Spot;
            Best = Risk;
        }
    }
    if (Main < 0) return;
    const float X = ClampF(Outlet.X - .68f - 1.44f * Caution, -5.8f, std::min(8.f, Focus.X - 6.f));
    const float Y = ClampF(Outlet.Y * .76f, -12.6f, 12.6f);
    const Vec3 Lane = (Focus - Outlet).Norm2D();
    const Vec3 Goals[] = {
        Vec3(X, Y, 0), Vec3(X - .95f - Caution, ClampF(-.64f * Y + .12f * Focus.Y, -6.8f, 6.8f), 0),
        Vec3(ClampF(Outlet.X + 6.2f * Lane.X, 0.f, Focus.X - 5.f), ClampF(Outlet.Y + 6.2f * Lane.Y, -10.5f, 10.5f), 0)};
    uint32_t Used = 0;
    for (int K = 0; K < (Caution > .26f ? 3 : 2); ++K)
    {
        Vec3 At = Goals[K];
        if (K == 1 && std::fabs(At.Y - Y) < 4.7f) At.Y = Y - (std::fabs(Y) > .6f ? Sign(Y) : Side) * 5.7f;
        float Cost = 30.f;
        int Guard = -1;
        for (int I = 11 * Team + 1; I < 11 * Team + 11; ++I)
        {
            const auto &P = W.Players[I];
            const auto &Order = State.Orders[I];
            if (P.Unavailable() || P.StunTimer > .14f || (Used & (1u << I)) || P.WindTicks || I == Plan.Chaser ||
                I == Plan.Receiver || I == Plan.Link || I == W.Ball.OwnerIdx || P.Pos.X * Dir > Focus.X - 2.f ||
                (Order.Job != ETask::Guard && Order.Job != ETask::Shape && Order.Job != ETask::Support))
                continue;
            const bool Tuck = FullBack(P) && Side * P.ShapeY() < 0;
            if (!CentreBack(P) && !Pivot(P) && !Tuck && !(K == 2 && Holding(P))) continue;
            const float Fit = K == 2 ? 4.f * Pivot(P) + 2.f * Tuck : 4.f * CentreBack(P);
            const float Movement = (Order.Target * Dir - At).Len2D();
            const float D =
                .58f * (P.Pos * Dir - At).Len2D() + .42f * Movement - Fit - 1.75f * Ability(P.Profile.DefAwareness);
            if (D < Cost)
            {
                Guard = I;
                Cost = D;
            }
        }
        if (Guard < 0) continue;
        Used |= 1u << Guard;
        auto &Order = State.Orders[Guard];
        const float Read = TechniqueLevel(W.Players[Guard].Profile.DefAwareness);
        const float Move = .23f + .28f * Caution + .21f * Read + .12f * Loose;
        const Vec3 Prior = Order.Target * Dir;
        Vec3 Point = Prior + (At - Prior) * Move;
        // Keep an existing deeper screen. An opponent standing beyond
        // the line must not make the whole team abandon the halfway line.
        if (K < 2) Point.X = std::min(Point.X, std::min(Prior.X + .65f, X + .70f));
        Point.X = std::min(Point.X, Plan.Line - .8f);
        Order = {Inside(Point * Dir), ETask::Guard, std::max(Order.Effort, .77f + .16f * Loose), K == 0 ? Main : -1};
    }
}
}

namespace Tactics
{
struct FPressRead
{
    bool Delay = false, Trigger = false;
};

// Press only when the players who have just lost it can actually get
// there. A common clock alone cannot tell a local 3 v 1 from a 1 v 3.
static FPressRead ReadPress(const FSimMatchWorld &W, int Team, float Dir, const FTeamPlan &Plan)
{
    const auto &B = W.Ball;
    if (B.OwnerIdx < 0 || W.Players[B.OwnerIdx].Team == Team || W.Phase != EMatchPhase::LivePlay) return {};
    const auto &Carrier = W.Players[B.OwnerIdx];
    if (Carrier.HoldTime > 0.f || B.Pos.X * Dir < -35.f) return {};
    int Close = 0, Cover = 0, Outlets = 0;
    float Nearest = 99.f;
    for (const auto &P : W.Players)
    {
        if (!P.Slot || P.Index == B.OwnerIdx || P.Unavailable() || P.StunTimer > .22f || P.AirLeapTimer > .21f) continue;
        const Vec3 Off = (P.Pos + P.Vel * .27f - B.Pos) * Dir;
        const float D = Off.Len2D();
        if (P.Team == Team)
        {
            Nearest = std::min(Nearest, D);
            Close += D < 8.2f + 2.f * Plan.Press && P.Stamina > 18.f;
            Cover += D < 16.f && Off.X < -1.f && std::fabs(Off.Y) < 11.f;
        }
        else if (D > 2.f && D < 15.f && Off.X < 2.5f)
            ++Outlets;
    }
    const float Gap = (B.Pos - Carrier.Pos).Len2D();
    const bool Heavy = Gap > .91f && Nearest < 3.4f;
    const bool Open = Facing(Carrier, Vec3(-Dir, 0, 0)) > .44f || Carrier.Vel.X * Dir < -1.8f;
    const bool Trapped = std::fabs(B.Pos.Y) > 24.f || (Carrier.Vel.X * Dir > 1.25f && !Open);
    const bool Supported = Close >= 2 || (Close && Cover >= 2);
    const bool Delay = !Heavy && !Trapped && Nearest > 1.43f &&
                       (Close == 0 || (!Supported && Open && Outlets > 0) || (Outlets > Close && Cover <= 1 && Open));
    const bool Trigger = !Delay && (Heavy || (Supported && (!Open || Trapped) && Plan.Press > .29f));
    return {Delay, Trigger};
}
}
