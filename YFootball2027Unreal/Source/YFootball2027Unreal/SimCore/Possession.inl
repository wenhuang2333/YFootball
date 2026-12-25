// Called in YSim after the movement helpers. Estimates never write OwnerIdx,
// LastTouch*, velocities, pass results or the referee's offside snapshot.
namespace Tactics
{
    static void Advantage(FControlRead& R, float Home)
    {
        R.HomeShare = Unit(Home);
        R.Advantage = R.HomeShare > .60f ? 0 : R.HomeShare < .40f ? 1 : -1;
    }
    // A soft contact can still be the last touch before a restart. Until the
    // player's settling timer permits a second touch, follow the observable
    // ball through the same substeps as live play, including a possible post.
    static bool ExitsWhileSettling(const FSimBall& Ball, float Settle, float Water, float Snow)
    {
        if (Settle <= SimFixedDt) return false;
        const float X = PitchHalfX + BallRadius, Y = PitchHalfY + BallRadius;
        const float Margin = std::min(X - std::fabs(Ball.Pos.X), Y - std::fabs(Ball.Pos.Y));
        if (Margin > .20f + Ball.Vel.Len() * Settle) return false;
        auto Path = Ball;
        for (; Settle > SimFixedDt; Settle -= SimFixedDt)
        {
            for (int I = 0; I < 2; ++I) AdvanceBall(Path, SimFixedDt * .5f, Water, Snow);
            if (std::fabs(Path.Pos.X) > X || std::fabs(Path.Pos.Y) > Y) return true;
        }
        return false;
    }
    static bool BetweenBallAndTackler(const FSimPlayer& Holder, const FSimPlayer& Marker, Vec3 BallPosition)
    {
        const Vec3 Line = BallPosition - Marker.Pos;
        const Vec3 D = Holder.Pos - Marker.Pos;
        const float Range = Line.Len2D();
        if (Range < .1f) return false;
        const float Along = Vec3::Dot2D(D, Line) / Range;
        return Along > .05f && Along < Range - .08f && std::fabs(D.X * Line.Y - D.Y * Line.X) < .41f * Range;
    }
    static float ChallengeDelay(const FSimPlayer& P, const FDifficultyParams& Difficulty)
    {
        return Difficulty.ReactionSec * (1.02f - .39f * Ability(P.Profile.DefAwareness));
    }
    // A dribbler may have touched the ball last yet have exposed it on the
    // challenger's side. A defender running past it or still recovering
    // cannot make the same step as one who can actually put a foot in.
    static float InsideStep(const FSimPlayer& Carrier, const FSimPlayer& Rival, const FSimBall& Ball,
                            float Reach, float Delay)
    {
        const Vec3 ToBall = Ball.Pos - Rival.Pos;
        const float Gap = ToBall.Len2D();
        const float Lead = Reach - Gap;
        if (Lead <= .05f || Gap >= 1.10f || Ball.Pos.Z >= .85f || Rival.Profile.bIsGK) return 0;
        const float Wait = std::max({Rival.TackleCooldown, Rival.TouchCooldown, Rival.StunTimer, Delay});
        const float Ready = Unit(1.f - Wait / .13f);
        const float Aligned = Gap < .10f ? 1.f : Unit(.55f + .69f * Facing(Rival, ToBall.Norm2D()));
        const float Ahead = (Ball.Pos - Carrier.Pos + (Ball.Vel - Carrier.Vel) * .08f).Len2D() -
                            (ToBall + (Ball.Vel - Rival.Vel) * .08f).Len2D();
        const float Exposure = Unit((Lead - .05f) / .45f) * Unit((1.10f - Gap) / .38f);
        return Exposure * Ready * (.48f + .52f * Aligned) * (.53f + .47f * Unit((Ahead + .05f) / .36f));
    }
    static float ControlCost(const FSimPlayer& P, Vec3 ToBall, Vec3 Velocity, bool High, bool Hands)
    {
        const auto& A = P.Profile;
        float Skill =
            High ? .44f * Ability(A.Jumping) + .36f * Ability(A.Heading) + .20f * Ability(A.Strength)
                 : .38f * Ability(A.FirstTouch) + .30f * Ability(A.BallControl) + .32f * Ability(A.Interception);
        if (Hands) Skill = .55f * Ability(A.GKCatching) + .45f * Ability(A.GKAwareness);
        const float Open = ToBall.Len2D() > .12f ? Facing(P, ToBall.Norm2D()) : 1.f;
        const float Turn = Unit(.5f - .5f * Open);
        const float Impact = Unit((Velocity - P.Vel).Len() / 20.f);
        const float Stagger = Unit(P.BraceTime * 2.f) * P.ImpactLoad;
        return (.08f + .12f * Impact) * (1.f - Skill * A.ProficiencyMul) +
               .10f * Turn * (1.35f - .65f * Ability(A.Agility)) + .11f * Stagger +
               .05f * (1.f - P.Stamina * .01f);
    }
}

FControlRead FSimMatchWorld::ReadControl() const
{
    using namespace Tactics;
    FControlRead R;
    R.Holder = Ball.OwnerIdx;
    R.Point = Ball.Pos;
    if (Ball.OwnerIdx < 0)
    {
        const bool Rebound = Players[0].ReboundWindow > 0 || Players[11].ReboundWindow > 0;
        R.Kind = AI.ReboundTime > 0                               ? EBallSituation::Rebound
                 : PendingShot.bActive                            ? EBallSituation::Shot
                 : Rebound && !ActivePass.bActive                 ? EBallSituation::Rebound
                 : Ball.Pos.Z > 1.24f || Ball.Vel.Z > 3.5f        ? EBallSituation::Aerial
                 : ActivePass.bActive && !ActivePass.bIsClearance ? EBallSituation::GroundPass
                                                                  : EBallSituation::Loose;
        ForecastClaims(R);
        const auto& H = R.Claim[0];
        const auto& V = R.Claim[1];
        const float Gap = V.ControlSec - H.ControlSec;
        const bool High = R.Kind == EBallSituation::Aerial || H.High || V.High;
        // A long flight, a jump and a fast moving ball all widen the band
        // in which both sides should act on a genuinely uncertain outcome.
        const float First = std::min(H.ContactSec, V.ContactSec);
        const float Band = .20f + .11f * High + .09f * Unit(First / 1.7f) + .045f * Unit(Ball.Vel.Len() / 18.f);
        if ((H.ClosingOnly || H.Player < 0) && (V.ClosingOnly || V.Player < 0))
        {
            // The ball can already be on its way out with neither team
            // able to touch it. Do not invent an advantage from late arrivals.
            R.Contested = true;
            return R;
        }
        Advantage(R, .5f + .5f * std::tanh(Gap / Band));
        R.Contested = std::fabs(Gap) < Band * .70f;
        if (H.Player >= 0 || V.Player >= 0)
        {
            R.Point = H.ControlSec < V.ControlSec ? H.Point : V.Point;
            if (R.Contested) R.Point = H.Point * R.HomeShare + V.Point * (1.f - R.HomeShare);
        }
        return R;
    }

    const auto& P = Players[Ball.OwnerIdx];
    const int T = P.Team;
    const auto& A = P.Profile;
    R.Claim[T] = {P.Index, Ball.Pos, 0, 0, false};
    R.Stable = true;
    R.Kind = EBallSituation::Controlled;
    Advantage(R, T ? 0.f : 1.f);
    if (A.bIsGK && P.HoldTime > 0)
    {
        R.Kind = EBallSituation::KeeperHands;
        return R;
    }
    if (!P.WindTicks && ExitsWhileSettling(Ball, P.SettleTime, Water, LooseSnow))
    {
        // Preserve the actual foot, last touch and restart. No team has
        // acquired playable possession and the referee has not whistled yet.
        R.Stable = false;
        R.Kind = EBallSituation::Loose;
        R.Claim[T].ControlSec = P.SettleTime;
        Advantage(R, .5f);
        return R;
    }
    // During a controlled restart or a committed strike, separate feet
    // still have to win the ball physically. The kick can be interrupted.
    const float Reach = (P.Pos - Ball.Pos).Len2D();
    const float Relative = (Ball.Vel - P.Vel).Len2D();
    const auto& Other = R.Claim[1 - T];
    for (int I = (1 - T) * 11; I < (2 - T) * 11; ++I)
    {
        const auto& O = Players[I];
        if (O.bSentOff || O.StunTimer > .18f || O.WindTicks > 0 || O.TackleCooldown > .25f) continue;
        const Vec3 D = Ball.Pos - O.Pos;
        if (Vec3::Dot2D(D, D) > 3.1f * 3.1f) continue;
        const bool Shield = BetweenBallAndTackler(P, O, Ball.Pos);
        const float ETA = Arrival(O, Ball.Pos + Ball.Vel * .09f, .82f);
        const float Effort =
            std::max(ETA, O.TackleCooldown) + .12f * Shield + .055f * (1.f - Ability(O.Profile.Tackling));
        if (Effort < Other.ControlSec) R.Claim[1 - T] = {I, Ball.Pos, ETA, Effort, false};
    }
    const bool Impact = P.BraceTime > .10f && P.ImpactLoad > .26f;
    const bool Heavy = Reach > 1.11f || Relative > 5.8f || P.StunTimer > .04f || Ball.Pos.Z > .80f;
    if (Other.Player < 0 || (Other.ControlSec > .32f && !Impact && !Heavy))
    {
        R.Stable = P.WindTicks > 0 || (!Heavy && P.SettleTime < .07f);
        if (!R.Stable)
        {
            R.Kind = EBallSituation::Loose;
            Advantage(R, T ? .21f : .79f);
        }
        return R;
    }
    const auto& O = Players[Other.Player];
    const bool Shield = BetweenBallAndTackler(P, O, Ball.Pos);
    const float Force = Ability(.37f * A.Strength + .32f * A.Balance + .31f * A.BallControl) * A.ProficiencyMul;
    const float Challenge =
        Ability(.48f * O.Profile.Tackling + .32f * O.Profile.Strength + .20f * O.Profile.Agility);
    const float Touch = Unit((Reach - .54f) / .98f);
    const float Loose = Unit((Relative - 1.f) / 6.f);
    const float Contact = Unit(P.BraceTime * 2.5f) * P.ImpactLoad;
    const bool OnHumanSide = Config.bHumanControlsHome && O.Team == 0;
    const auto Diff = GetDifficultyParams(OnHumanSide ? std::max(3, Config.DifficultyTier) : Config.DifficultyTier);
    const float Held = AI.Owner == P.Index ? AI.OnBall : 0.f;
    const float Delay = OnHumanSide && O.Index == HumanControlledIdx ? 0.f : ChallengeDelay(O, Diff) - Held;
    const float Exposed = Shield ? 0.f : InsideStep(P, O, Ball, Reach, Delay);
    const float Keep = ClampF(
        .66f + .20f * (Force - Challenge) + .15f * Shield + .21f * Unit(Other.ControlSec / .32f) - .23f * Touch -
            .105f * Loose - .34f * Exposed - .14f * Contact - .12f * Unit(P.SettleTime / .14f) -
            .23f * Unit(P.StunTimer / .14f),
        .08f, .97f);
    R.Claim[T].ControlSec = std::max(P.SettleTime, P.StunTimer) + .12f * Touch + .08f * Loose;
    R.Kind = EBallSituation::BodyDuel;
    R.Contested = Keep < .73f || Impact || Heavy;
    R.Stable = !R.Contested && P.SettleTime < .07f;
    Advantage(R, T ? 1.f - Keep : Keep);
    return R;
}

// Sample only observed position, speed and spin. No use of the passer's
// chosen receiver, pending strike or future random draws in this estimate.
void FSimMatchWorld::ForecastClaims(FControlRead& R) const
{
    using namespace Tactics;
    auto Path = Ball;
    const auto& B = Path.Pos;
    const auto& V = Path.Vel;
    float At = 0;
    // A near miss does not beat a teammate who can actually meet the
    // moving ball later. If nobody gets there, aim to close the receiver
    // or the last playable point before the ball rolls out.
    std::array<FBallClaim, 2> Late{};
    float Closest[2] = {99.f, 99.f};
    for (int Step = 0; Step <= 54; ++Step)
    {
        if (Step > 0)
        {
            const float H = Step < 13 ? 1.f / 30.f : 1.f / 15.f;
            At += H;
            AdvanceBall(Path, H, Water, LooseSnow);
        }
        const float First = std::min(R.Claim[0].ContactSec, R.Claim[1].ContactSec);
        if (At > First + .38f || At > std::max(R.Claim[0].ControlSec, R.Claim[1].ControlSec) + .04f) break;
        const bool Out = std::fabs(B.X) > PitchHalfX + BallRadius || std::fabs(B.Y) > PitchHalfY + BallRadius;
        if (Out) break;
        if (B.Z > 3.05f) continue;
        const bool High = B.Z >= 1.35f;
        const float Speed = V.Len2D();
        const bool Stopped = B.Z <= BallRadius && Speed < .12f && V.Z <= 0;
        const float Grace = Step < 13 ? .019f : .036f;
        for (int T = 0; T < 2; ++T)
        {
            auto& Best = R.Claim[T];
            if (At > Best.ControlSec + .10f) continue;
            const float Dir = T ? -float(HomeAttackDir) : float(HomeAttackDir);
            for (int I = T * 11; I < T * 11 + 11; ++I)
            {
                const auto& P = Players[I];
                if (P.bSentOff || (OffsideMask & (1u << I)) || P.WindTicks || P.SkillTimer > 0) continue;
                const auto& A = P.Profile;
                const bool Keeper = A.bIsGK;
                const bool Box = B.X * Dir < -PitchHalfX + 16.5f && std::fabs(B.Y) < 20.16f;
                // Hands are unavailable outside the area and for a deliberate
                // return. A sweeper may still get to a through ball on foot.
                const bool Hands = Keeper && Box && !(ActivePass.bActive && ActivePass.Team == T);
                if (Keeper && !Box && (A.RoleCode != 7 || B.X * Dir > -30.f || std::fabs(B.Y) > 17.f)) continue;
                if (Keeper && R.Kind == EBallSituation::Shot && B.X * Dir > P.Pos.X * Dir + 1.3f) continue;
                if (High)
                {
                    const float Height =
                        A.HeightM + (Hands ? .73f + .005f * A.GKReach : .55f + .0065f * A.Jumping);
                    if (B.Z > Height || P.AirLeapTimer > At || (V.Z > 2.3f && T == Ball.LastTouchTeam)) continue;
                }
                const Vec3 D = B - P.Pos;
                const float DistanceSq = Vec3::Dot2D(D, D);
                const float Range = 1.7f + 9.f * Best.ControlSec;
                if (Best.Player >= 0 && DistanceSq > Range * Range) continue;
                float Reach = Hands ? (High ? 1.65f : 1.05f) : High ? 1.04f : .65f;
                const float Skill = Ability(High ? A.Jumping : A.Interception);
                if (!High && Speed > 8.f && !Hands) Reach = .42f + .25f * Skill;
                float ETA = Arrival(P, B, Reach);
                const float Cool = Keeper ? std::max(P.RecoverTime, P.TouchCooldown) : P.TouchCooldown;
                ETA = std::max(Cool, ETA + .075f * (1.f - Skill) * Unit((DistanceSq - .5f) / 6.f));
                if (I == Ball.LastTouchPlayerIdx && At < Cool && Speed > 5.f) continue;
                const float Lag = std::max(0.f, ETA - At);
                const float Contact = std::max(ETA, At);
                if (!Stopped && Lag > Grace)
                {
                    if (Best.Player >= 0) continue;
                    const float Miss = Lag + .10f * At;
                    if (Miss < Closest[T])
                    {
                        Closest[T] = Miss;
                        Late[T] = {I, B, Contact, Contact + .65f * Lag + ControlCost(P, D, V, High, Hands), High};
                    }
                    continue;
                }
                if (Contact > Best.ControlSec) continue;
                // A ball already past a trailing foot is not catchable.
                if (Step == 0 && !High && Speed > 4.f && DistanceSq > .08f && Vec3::Dot2D(D, V) > .07f * Speed)
                    continue;
                const float Control = Contact + ControlCost(P, D, V, High, Hands);
                if (Control < Best.ControlSec) Best = {I, B, Contact, Control, High};
            }
        }
        if (Stopped) break;
    }
    const bool Reached[2] = {R.Claim[0].Player >= 0, R.Claim[1].Player >= 0};
    for (int T = 0; T < 2; ++T)
    {
        if (Reached[T]) continue;
        auto& Fallback = Late[T];
        if (Fallback.Player >= 0 && Reached[1 - T])
        {
            const auto& Winner = R.Claim[1 - T];
            Fallback.ControlSec = std::max(Fallback.ControlSec, Winner.ControlSec + .12f);
        }
        Fallback.ClosingOnly = Fallback.Player >= 0;
        R.Claim[T] = Fallback;
    }
}

void FSimMatchWorld::AssignContest(int Team)
{
    using namespace Tactics;
    auto& Plan = AI.Team[Team];
    const auto& R = AI.Control;
    const int First = Ball.OwnerIdx < 0                     ? Plan.Chaser
                      : Players[Ball.OwnerIdx].Team == Team ? Ball.OwnerIdx
                                                            : Plan.Presser;
    if (First < 0)
    {
        Plan.Second = -1;
        return;
    }
    const bool Keeper = Players[First].Profile.bIsGK;
    // The other side's ticket is never visible. Anticipate a knock-down,
    // a deflection or a spill from the observed contact, not a secret aim.
    const float Dir = Team ? -float(HomeAttackDir) : float(HomeAttackDir);
    const Vec3 Goal(-Dir * PitchHalfX, 0, 0);
    const Vec3 Point = Inside(R.Point);
    const Vec3 Back = (Goal - Point).Norm2D();
    const Vec3 Side(-Back.Y, Back.X, 0);
    const float Chance = R.Share(Team);
    const float Depth = 3.1f + 1.7f * (1.f - Plan.Press) + 1.2f * (1.f - Chance);
    const bool ProtectGoal = Keeper && (Point - Goal).Len2D() < 20.f;
    float Best = 100.f;
    int Helper = -1;
    Vec3 Spot;
    for (int I = 11 * Team + 1; I < 11 * Team + 11; ++I)
    {
        const auto& P = Players[I];
        if (I == First || I == R.Claim[Team].Player || P.bSentOff || P.StunTimer > .2f || P.WindTicks ||
            I == Plan.Receiver ||
            I == Ball.OwnerIdx || I == Plan.Presser || (OffsideMask & (1u << I)))
            continue;
        if (Ball.OwnerIdx >= 0 && Players[Ball.OwnerIdx].Team != Team && Plan.Cover >= 0 && I != Plan.Cover)
            continue;
        for (float SignSide : {-1.f, 1.f})
        {
            Vec3 At = Point + Back * Depth + Side * (SignSide * 2.9f);
            if (ProtectGoal)
                At = Goal + Vec3(Dir * 1.2f, SignSide * 1.85f, 0);
            else if (R.Kind == EBallSituation::Aerial && !R.Contested && Chance > .6f)
                At = Point + Back * 3.2f + Side * (SignSide * 5.5f);
            At = Inside(At, 1.25f);
            const float Pull = (AI.Orders[I].Target - At).Len2D();
            float Cost = Arrival(P, At) + .037f * Pull - .19f * Ability(P.Profile.Positioning) -
                         .035f * std::min(6.f, Space(*this, Team, At, .27f));
            if (CentreBack(P) && !ProtectGoal && Point.X * Dir > -18.f) Cost += .82f;
            if (I == Plan.Second) Cost -= .23f;
            if (Cost < Best)
            {
                Best = Cost;
                Helper = I;
                Spot = At;
            }
        }
    }
    Plan.Second = Helper;
    if (Helper >= 0)
    {
        // The normal cover defender already protects the short diagonal
        // when his opponent still has the ball at his feet.
        if (Helper != Plan.Cover) AI.Orders[Helper] = {Spot, ETask::SecondBall, .94f, -1};
    }
}

void FSimMatchWorld::CountControl(float Dt)
{
    const auto& R = AI.Control;
    int Team = -1;
    if (R.Stable && R.Holder >= 0)
        Team = Players[R.Holder].Team;
    else if (R.Holder < 0 && R.Kind != EBallSituation::Rebound && ActivePass.bActive && !ActivePass.bIsClearance &&
             !R.Contested && R.Advantage == ActivePass.Team && AI.Team[ActivePass.Team].Receiver >= 0)
        Team = ActivePass.Team;
    if (Team < 0)
    {
        UnsettledSec += Dt;
        return;
    }
    TeamStats[Team].PossessionSec += Dt;
    if (Team == 0)
        HomePossessionSec += Dt;
    else
        AwayPossessionSec += Dt;
}
