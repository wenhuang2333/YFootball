// World coordinates for decisions. The three running lanes use team coordinates.
// Do not read a queued kick or add possession, contacts or attempts here.
namespace Tactics
{
    static bool BoxRun(ETask Job)
    {
        return Job == ETask::NearPost || Job == ETask::FarPost || Job == ETask::Cutback;
    }

    static bool InFinalLane(const Vec3& Spot, float Dir)
    {
        return Spot.X * Dir > 31.f && std::fabs(Spot.Y) < 20.16f;
    }

    // Leave the central carrier a corridor. As the carrier gets round the
    // outside, the near runner cuts in and the trailing man can come deeper.
    static void FillArea(Vec3* Targets, Vec3 Focus, float Side)
    {
        const float Outside = Unit((std::fabs(Focus.Y) - 4.f) / 9.f);
        const float Deep = Unit((Focus.X - 30.f) / 14.f);
        const float Near = 42.f + 4.7f * Deep;
        Targets[0] = {Near, Side * LerpF(6.7f, 3.2f, Outside), 0};
        Targets[1] = {Near - 1.45f, -Side * LerpF(6.f, 4.5f, Outside), 0};
        Targets[2] = {34.5f + Deep * 5.9f, Side * LerpF(-2.4f, 1.3f, Outside), 0};
        if ((Focus - Targets[0]).Len2D() < 5.f) Targets[0].Y = Side * 1.1f;
        if ((Focus - Targets[2]).Len2D() < 5.f)
        {
            Targets[2].X = Focus.X - 4.3f;
            Targets[2].Y = -Side * 2.9f;
        }
    }

    // Run across a marker's shoulder rather than just waiting at a fixed
    // coordinate. Prefer small changes and keep the other two lanes available.
    static Vec3 FindPocket(const FSimMatchWorld& W, const FSimPlayer& P, int Zone, Vec3 At,
                           float Dir, float Line, const FAssignment& Prior, const Vec3* Occupied)
    {
        At.X = std::min(At.X, Line - .36f);
        const Vec3 Origin = W.Ball.Pos;
        const float Skill = .57f * Ability(P.Profile.Positioning) + .43f * Awareness(P);
        const float Width = Zone == 2 ? 3.8f : 2.75f;
        float Best = -100.f;
        Vec3 Pick = At;
        for (const Vec3& Offset : {Vec3(), Vec3(0, Width, 0), Vec3(0, -Width, 0),
                                  Vec3(-2.9f, Width * .51f, 0), Vec3(-2.9f, -Width * .51f, 0)})
        {
            const Vec3 Candidate = At + Offset;
            if (Zone != 2 && Candidate.Y * At.Y < 0) continue;
            const Vec3 Aim = Candidate * Dir;
            const float D = (Aim - Origin).Len2D();
            if (D < 3.35f) continue;
            // The offside limit can compress all three depths into one line.
            // Test already assigned destinations in addition to current bodies.
            float Stack = 0.f;
            for (int K = 0; K < Zone; ++K)
                Stack = std::max(Stack, Unit((4.1f - (Aim - Occupied[K]).Len2D()) / 3.f));
            const float ETA = Arrival(P, Aim);
            const float Clear = Lane(W, P.Team, Origin, Aim, D / 16.f, .18f, false);
            const float SpaceToTurn = Unit((Space(W, P.Team, Aim, .36f) - 1.f) / 3.f);
            const float Stay = BoxRun(Prior.Job) ? Unit(1.f - (Aim - Prior.Target).Len2D() / 3.f) : 0.f;
            const float Value = (.45f * Clear + .38f * SpaceToTurn) * (.48f + .52f * Skill)
                              - .065f * ETA + .18f * Stay - .054f * Offset.Len2D() - .85f * Stack;
            if (Value > Best) { Best = Value; Pick = Candidate; }
        }
        return Pick;
    }

    static constexpr float OutjumpedCooldown = .35f;

    // At a header the ball starts well above the turf. Evaluate the flight
    // from that height. A player who has just lost the same jump still has
    // to land, but can intercept the latter part of a long knock-down.
    static float HeadLane(const FSimMatchWorld& W, int Team, Vec3 End, float Flight, int Outjumped)
    {
        const Vec3 From = W.Ball.Pos;
        const Vec3 Path = End - From;
        float Risk = 0;
        const int Samples = std::max(4, int(std::ceil(Path.Len2D() / .92f)));
        const float Dir = Team ? -float(W.HomeAttackDir) : float(W.HomeAttackDir);
        for (int I = 11 * (1-Team); I < 11 * (2-Team); ++I)
        {
            const auto& O = W.Players[I];
            if (O.Unavailable()) continue;
            const float Ready = std::max({O.StunTimer, O.TouchCooldown, I == Outjumped ? OutjumpedCooldown : 0.f});
            if (Ready > Flight) continue;
            const float Sense = TechniqueLevel(O.Profile.Interception);
            const float Notice = std::max(Ready, .30f - .13f * Sense);
            for (int K = 1; K <= Samples; ++K)
            {
                const float F = float(K) / Samples;
                const float T = F * Flight;
                if (T < Ready) continue;
                Vec3 B = From + Path * F;
                B.Z += .5f * GravityZ * T * (Flight - T);
                const bool Hands = O.Profile.bIsGK && B.X * Dir >= PitchHalfX - 16.5f &&
                                   std::fabs(B.Y) <= GoalHalfY + 16.5f;
                if (B.Z > AirHeight(O, Hands) + .08f) continue;
                const float Width = B.Z > 1.28f || Hands ? AirWidth(O, B.Z, Hands) : .61f + .21f * Sense;
                const float Chase = std::max(0.f, T - Notice);
                const float Reach = std::min(TopSpeed(O) * .78f * Chase, (3.3f + Sense) * Chase * Chase);
                const float Gap = (O.Pos + O.Vel * std::min(.40f, T) - B).Len2D();
                Risk = std::max(Risk, Unit(.60f + (Width + Reach - Gap) / 1.20f));
                if (Risk >= 1.f) return 0.f;
            }
        }
        return 1.f - Risk;
    }

    // A free attacker can bring the ball down with the next stride. Near
    // goal retain the option of an immediate central header. Defenders in
    // their own area and a keeper making a claim keep priority.
    static bool WaitForDrop(const FSimPlayer& P, const Vec3& Spot, float Dir)
    {
        if (Spot.X * Dir < 0) return false;
        const float Depth = PitchHalfX - Spot.X * Dir;
        const float Range = std::hypot(Depth, Spot.Y);
        return Depth > 1.6f && (Range > 11.f + 2.8f * Ability(P.Profile.Heading) ||
               (std::fabs(Spot.Y) > 6.f && Depth < std::fabs(Spot.Y)));
    }

    // A ball passing above the running player can be cushioned into the
    // next stride even if it would carry beyond his feet unaided. Require
    // balance, time after landing, a reachable second touch and a free lane.
    static FBallChoice HeadToStride(const FSimMatchWorld& W, const FSimPlayer& P, float Dir, float Gap)
    {
        FBallChoice Best;
        const Vec3 Spot = W.Ball.Pos;
        const auto& A = P.Profile;
        if (Spot.X * Dir < 8.f || Spot.X * Dir > 49.5f || Gap < 2.25f || W.Ball.Vel.Len() > 23.f ||
            W.Ball.LastTouchTeam != P.Team || W.Ball.LastTouchPlayerIdx == P.Index ||
            W.GetTacticalState().Control.Kind == EBallSituation::Shot) return Best;
        const float Skill = TechniqueLevel(.45f * A.Heading + .33f * A.FirstTouch + .22f * A.Balance);
        const float Stretch = Unit((Spot.Z - A.HeightM - .18f) / .58f);
        const float Incoming = Unit((W.Ball.Vel.Len() - 10.f) / 12.f);
        const float Ease = Skill - .24f * Stretch - .19f * Incoming;
        if (Ease < -.04f) return Best;
        const Vec3 Axis = (Vec3(Dir * PitchHalfX, 0, 0) - Spot).Norm2D();
        const Vec3 Course = (Axis * 1.2f + P.Vel * .24f + W.Ball.Vel.Norm2D() * .32f).Norm2D();
        const Vec3 Across(-Course.Y, Course.X, 0);
        const float Step = ClampF(1.62f + .30f * Vec3::Dot2D(P.Vel, Course), 1.45f, 3.25f);
        for (float Bend : {0.f, -.57f, .57f})
        {
            Vec3 Target = Spot + (Course + Across * Bend).Norm2D() * Step;
            if (std::fabs(Target.X) > PitchHalfX - 1.85f || std::fabs(Target.Y) > PitchHalfY - 1.25f) continue;
            Target.Z = BallRadius;
            const float ETA = std::max(.53f, Arrival(P, Target));
            if (ETA > .92f) continue;
            float Opp = 20.f;
            for (int J = 11 * (1 - P.Team); J < 11 * (2 - P.Team); ++J)
            {
                const auto& M = W.Players[J];
                if (!M.Unavailable()) Opp = std::min(Opp, Arrival(M, Target, M.Profile.bIsGK ? 1.3f : .75f));
            }
            if (Opp < ETA + .07f) continue;
            const float Margin = Unit((Opp - ETA) / .85f);
            const float Score = .37f + .22f * Ease + .24f * Margin - .11f * std::fabs(Bend);
            if (Score > Best.Score) Best = {EChoice::Carry, -1, Target, Score, Margin, .24f};
        }
        return Best;
    }

    // A narrow angle invites a pass back across goal. From a central position
    // the cover defender screens the shot and leaves the tackle to the presser.
    static Vec3 InsideCover(Vec3 Focus)
    {
        const Vec3 Goal(-PitchHalfX, 0, 0);
        const float Offset = std::fabs(Focus.Y);
        const Vec3 Screen = Focus + (Goal - Focus) * ClampF(3.3f / std::max(1.f,(Goal-Focus).Len2D()), .17f, .53f);
        const Vec3 Cut(ClampF(Focus.X + 1.2f, -46.7f, -39.2f), Sign(Focus.Y) * 4.5f, 0);
        const float Wide = Unit((Offset - 4.f) / 7.f) * Unit((-Focus.X - 31.f) / 9.f);
        return Screen + (Cut - Screen) * Wide;
    }

    // A supporting defender can screen a cutback without following a decoy
    // all the way to the penalty spot. Use a visible run and keep a short
    // path back to the near post if the winger carries on towards goal.
    static Vec3 CutbackCover(const FSimMatchWorld& W, int Team, Vec3 Focus, float Dir)
    {
        const Vec3 Base = InsideCover(Focus);
        const float Wide = Unit((std::fabs(Focus.Y) - 5.5f) / 5.f) * Unit((-Focus.X - 37.f) / 5.f);
        if (Wide <= 0) return Base;
        float Best = 0;
        Vec3 Pick = Base;
        for (int J = (1-Team)*11+1; J < (2-Team)*11; ++J)
        {
            const auto& R = W.Players[J];
            if (R.Unavailable() || J == W.Ball.OwnerIdx || R.StunTimer > .2f) continue;
            const Vec3 At = (R.Pos + R.Vel * .34f) * Dir;
            const Vec3 Route = At - Focus;
            if (At.X > -35.5f || At.X < -48.5f || std::fabs(At.Y) > 9.f ||
                std::fabs(At.Y) > std::fabs(Focus.Y) - 2.f || Route.X > 10.5f) continue;
            const float D = Route.Len2D();
            const float Angle = Unit((9.5f - std::fabs(At.Y)) / 7.f);
            const float Central = Unit((10.f - std::fabs(At.X + 42.5f)) / 7.f);
            const float Score = Angle * Central * Unit((19.f - D) / 8.f);
            if (Score > Best)
            {
                Best = Score;
                Pick = Focus + Route * ClampF(4.15f / D, .25f, .76f);
            }
        }
        return Base + (Pick - Base) * (.78f * Wide * Best);
    }

    // A defender already between goal and ball can close diagonally.
    // First take away the shot, then step onto an exposed touch. If beaten,
    // leave recovery to the normal chase and the goal-side cover player.
    static Vec3 ScreenFirst(const FSimPlayer& P, const FSimPlayer& Owner, Vec3 At, Vec3 Goal,
                            float Read, float Anticipate, Vec3 Request)
    {
        const Vec3 Axis = (Goal - At).Norm2D();
        const float Along = Vec3::Dot2D(P.Pos - At, Axis);
        const float Across = (P.Pos - At - Axis * Along).Len2D();
        if (Along < .6f || Along > 5.8f || Across < .22f || Across > 3.8f ||
            (At - Owner.Pos).Len2D() > .86f) return Request;
        // Current momentum is visible. A turn or a feint after this read
        // can still take the ball away before the next observation.
        const Vec3 Next = At + Owner.Vel * Anticipate;
        const float Depth = ClampF(.66f * Along, .75f, 2.5f);
        const Vec3 Guard = Next + (Goal - Next).Norm2D() * Depth;
        const float Urgency = Unit((Across - .22f) / 1.3f) * Unit((Along - .6f) / .8f);
        return Request + (Guard - Request) * (Urgency * (.46f + .48f * Read));
    }

    // Close to the shooting foot, not through the carrier. Use the available
    // stopping distance and the visible striking motion, including follow-through.
    // Only the steering request changes. The motor still has to brake on the turf.
    static Vec3 ApproachBox(const FSimPlayer& P, const FSimPlayer& Carrier, const Vec3& Ball,
                            Vec3 Wanted, float Dir, float Grip, bool Released)
    {
        const Vec3 Delta = Carrier.Pos - P.Pos;
        const float Distance = Delta.Len2D();
        if (Distance > 6.f || Distance < .05f) return Wanted;
        const Vec3 Axis = Delta.Norm2D();
        const float Forward = Vec3::Dot2D(Wanted, Axis);
        if (Forward <= 0) return Wanted;
        const bool Striking = Carrier.AnimState == EActionAnim::KickShoot ||
                              Carrier.AnimState == EActionAnim::KickPass;
        const float Behind = Unit((Facing(Carrier, Axis) + .06f) * 1.6f);
        const Vec3 Touch = Ball - Carrier.Pos;
        const bool Exposed = !Released && Vec3::Dot2D(Touch, Axis) < -.36f && Touch.Len2D() > .59f;
        const float Read = TechniqueLevel(P.Profile.DefAwareness) * P.Profile.ProficiencyMul;
        const float Brake = (6.2f + .043f * P.Profile.Agility) * Grip * (.70f + .24f * Read);
        const float Buffer = Exposed ? .70f : Striking ? 1.18f : .81f + .30f * Behind;
        const float Closing = std::max(0.f, Vec3::Dot2D(P.Vel - Carrier.Vel, Axis));
        const float Spare = Distance - Buffer - Closing * (.14f - .075f * Read);
        const float Cruise = std::sqrt(2.f * Brake * std::max(.0f, Spare));
        const float Cap = Cruise + (Exposed ? .95f : .28f);
        if (Forward <= Cap) return Wanted;
        Wanted = Wanted - Axis * (Forward - Cap);
        // Round the shoulder when chasing from behind. If already goal-side,
        // stay between ball and net and leave the tackle available.
        if (!Exposed && !Released && Behind > .25f)
        {
            const Vec3 Side(-Axis.Y, Axis.X, 0);
            const Vec3 InsidePath = Vec3(-PitchHalfX * Dir, 0, 0) - Carrier.Pos;
            const float Turn = Vec3::Dot2D(Side, InsidePath.Norm2D() + Touch * .55f);
            const float Round = Sign(Turn) * Behind * std::min(2.8f, (Forward - Cap) * .78f);
            Wanted += Side * Round;
            if (Wanted.Len2D() > TopSpeed(P)) Wanted = Wanted.Norm2D() * TopSpeed(P);
        }
        return Wanted;
    }

    // During the visible wind-up, protect the near lane and cover the centre.
    // Only a released ball supplies an actual direction. No use of StrikeTarget.
    static bool ReactToShot(const FSimMatchWorld& W, const FSimPlayer& P, const FTeamPlan& Plan,
                         FAssignment& Order, bool Chasing, bool Pressing)
    {
        const auto& Ball = W.Ball;
        const float Dir = P.Team ? -float(W.HomeAttackDir) : float(W.HomeAttackDir);
        const auto& Read = W.GetTacticalState().Control;
        const bool Flight = Ball.OwnerIdx < 0 && Read.Kind == EBallSituation::Shot;
        if (!Flight && (Ball.OwnerIdx < 0 || W.Players[Ball.OwnerIdx].AnimState != EActionAnim::KickShoot)) return false;
        if (std::fabs(Ball.Pos.X) < 25.f || std::fabs(Ball.Pos.Y) > 19.f) return false;
        const bool Attacking = Ball.Pos.X * Dir > 0;
        const Vec3 Goal((Attacking ? Dir : -Dir) * PitchHalfX, 0, 0);
        if (Flight && Vec3::Dot2D(Goal - Ball.Pos, Ball.Vel) <= 0) return false;
        if (Attacking)
        {
            if (P.Pos.X * Dir < 29.f || std::fabs(P.Pos.Y) > 17.f ||
                (Chasing && !Read.Claim[P.Team].ClosingOnly)) return false;
            if (!BoxRun(Order.Job) && Order.Job != ETask::SecondBall && !Chasing) return false;
            if (Holding(P) || Order.Job == ETask::Guard) return false;
            // Do not run all the way to the goal line behind an unreachable
            // drive. Arrive where a parry could stay live, either side of goal.
            const bool Trail = Order.Job == ETask::Cutback;
            // Keep the assigned posts distinct when the two forwards
            // start from the same half-space. A second-ball player already
            // has a reachable shoulder of the forecast contact. Do not
            // send him to a third copy of the near-post run.
            const bool Post = Order.Job == ETask::NearPost || Order.Job == ETask::FarPost;
            const float Side = Sign(Post && std::fabs(Order.Target.Y) > .4f ? Order.Target.Y :
                                    std::fabs(P.Pos.Y) > 1.f ? P.Pos.Y : Order.Target.Y);
            if (Flight && Order.Job == ETask::SecondBall && Plan.Second == P.Index &&
                Order.Target.X * Dir > 35.f && std::fabs(Order.Target.Y) < 13.f)
            {
                Order.Effort = 1.f;
                return false;
            }
            const float Depth = Trail ? 41.5f : 46.4f + 1.15f * Ability(P.Profile.Positioning);
            const float Gate = Flight ? Depth : std::min(Depth, Plan.Line - .55f);
            Order.Target = {Dir * Gate, Side * (Trail ? 1.85f : 3.5f), 0};
            Order.Effort = 1.f;
            return false;
        }
        if (P.Profile.bIsGK || P.StunTimer > .12f) return false;
        const Vec3 Axis = Flight ? Ball.Vel.Norm2D() : (Goal - Ball.Pos).Norm2D();
        const float Ahead = Vec3::Dot2D(P.Pos - Ball.Pos, Axis);
        if (Ahead < .15f || Ahead > (Flight ? 13.f : 9.f)) return false;
        const float Depth = ClampF(Ahead, Flight ? .15f : .91f, std::max(.95f, (Goal - Ball.Pos).Len2D() - .35f));
        const Vec3 Aim = Ball.Pos + Axis * Depth;
        const float Gap = (Aim - P.Pos).Len2D();
        if (Gap > 3.1f) return false;
        if (Flight)
        {
            // The keeper may be first to the predicted end of the shot.
            // A marker already across its path gets a separate chance en route.
            const float Time = Ahead / std::max(1.f, Ball.Vel.Len2D());
            const float Height = Ball.Pos.Z + Ball.Vel.Z * Time - .5f * GravityZ * Time * Time;
            const float ReadStep = .10f - .07f * TechniqueLevel(P.Profile.Interception);
            if (Time > .58f || Height > P.Profile.HeightM + .18f ||
                Arrival(P, Aim, .49f) + (Gap > .49f ? ReadStep : 0.f) > Time + .025f) return false;
        }
        else if (!Pressing && Plan.Cover != P.Index)
        {
            // Do not abandon an assignment on a feint. A nearby player who
            // is already between the ball and goal can set his stance there.
            if (Gap > .84f || Ahead > 5.f || P.TouchCooldown > .15f) return false;
        }
        Order.Target = Inside(Aim, .22f);
        Order.Effort = 1.f;
        return true;
    }

    // Is another touch likely to improve the angle or the range? Look for
    // grass on either shoulder as well as directly ahead. The keeper counts.
    static float NextTouchRoom(const FSimMatchWorld& W, const FSimPlayer& P, float Dir)
    {
        const Vec3 Spot = W.Ball.Pos;
        const Vec3 Axis = (Vec3(PitchHalfX * Dir, 0, 0) - Spot).Norm2D();
        const Vec3 Side(-Axis.Y, Axis.X, 0.f);
        float Best = 0.f;
        for (float Lateral : {0.f, -1.85f, 1.85f})
        {
            const Vec3 Next = Spot + Axis * 2.65f + Side * Lateral;
            const float Free = Unit((Space(W, P.Team, Next, .36f) - 1.3f) / 2.55f);
            const float Line = Unit((Space(W, P.Team, (Spot + Next) * .5f, .18f) - .85f) / 1.85f);
            Best = std::max(Best, Free * Line);
        }
        return Best;
    }

    static float ShotPatience(const FSimPlayer& P, float D, float Front, float Clear, float Pressure,
                              float Risk, float Room)
    {
        const auto& A = P.Profile;
        const float Specialist = Unit(.60f * TechniqueLevel(A.LongShot) + .24f * A.bHasLongShot +
                                      .16f * A.Traits.PowerShot);
        const float Range = Unit((D - 12.f) / 8.f);
        const float Quality = Front * Clear * Specialist;
        const float Block = Unit((.84f - Clear) * 1.65f);
        const float Delay = Room * (1.f - .66f * Pressure);
        return Range * (.16f + .37f * Delay + .22f * Block - .18f * Quality - .05f * Risk)
             + .17f * Block * Unit((D - 6.f) / 6.f);
    }

    // Compare the receiver's actual shooting angle and separation with ours.
    // The pass still has to pass the normal scan, offside, flight and ETA tests.
    static float FinalPass(const FSimPlayer& P, const FSimPlayer& M, const FBallChoice& C, float Dir,
                           float Read, float Gap, float Margin, float Pressure, float LaneOpen, float FinishLane)
    {
        const float DX = PitchHalfX - C.Target.X * Dir;
        const float Range = std::hypot(DX, C.Target.Y);
        const float Change = std::fabs(P.Pos.Y) - std::fabs(C.Target.Y);
        const float Gain = (C.Target.X - P.Pos.X) * Dir;
        const float Better = Unit(std::max(Gain, .87f * Change) / 4.f);
        const float Angle = Unit((DX / std::max(1.f, Range) - .25f) * 1.55f);
        const float Access = Unit((Margin + .24f) / .42f) * Unit((LaneOpen - .32f) / .54f);
        const float Ready = Unit((Gap - 1.f) / 2.f) * FinishLane * Angle;
        const float Skill = .48f * Read + .27f * TechniqueLevel(M.Profile.FirstTouch) +
                            .25f * TechniqueLevel(M.Profile.Finishing);
        const float Chance = Unit((21.f - Range) / 7.f);
        const float Open = Unit((Gap - .76f) / 1.56f);
        const float Break = Unit((Gain - 1.5f) / 3.5f) * Unit((C.Target.X * Dir - 31.f) / 5.f);
        const float Route = Unit((LaneOpen - .28f) / .55f);
        const float Slip = Break * Route * (.45f + .55f * Open) * Unit((Margin + .32f) / .42f);
        const float Narrow = Unit((std::fabs(P.Pos.Y) - (PitchHalfX - P.Pos.X * Dir) + 1.f) / 6.f);
        const float Square = Unit((Change - 1.8f) / 3.7f) * Narrow * Access * Chance * Ready;
        return (.14f + .22f * Skill) * Square * C.Safety +
               (.25f * Better + .34f * Ready + .22f * Pressure) * (.54f + .46f * Skill) *
               Access * Chance * C.Safety * (.4f + .6f * std::max(Better, Ready)) +
               (.18f + .24f * Skill + .10f * (C.Action == EChoice::Through)) * Slip * C.Safety;
    }
}
