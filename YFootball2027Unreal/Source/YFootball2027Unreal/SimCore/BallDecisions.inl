// Compiled in YSim. A choice owns one destination from evaluation to contact.
// The ball is always free after release. Receivers can lose the race.
namespace Tactics
{
    static float GroundSpeed(const FSimPlayer& P, float Range, float Power, float Snow)
    {
        const float Strength = ClampF(.84f + .0028f * P.Profile.FootPower, .86f, 1.15f);
        const float Speed = 6.25f + .47f * Range + Power * 3.6f + .055f * Range * Snow;
        return ClampF(Speed * Strength, 6.f, 27.f);
    }
    static float AirTime(float Distance, float Power, bool Cross)
    {
        return ClampF((Cross ? .48f : .55f) + Distance * (Cross ? .036f : .042f) - Power * .12f, .72f, 2.95f);
    }
    static float Travel(const FSimMatchWorld& W, const FSimPlayer& P, const FBallChoice& C)
    {
        const float D = (C.Target - W.Ball.Pos).Len2D();
        if (C.Lofted()) return AirTime(D, C.Power, C.Action == EChoice::Cross);
        const float V = GroundSpeed(P, D, C.Power, W.LooseSnow);
        const float Decel = 2.45f - .56f * W.Water + 1.78f * W.LooseSnow + .0105f * V * V;
        const float Final = std::sqrt(std::max(3.f, V * V - 2.f * D * Decel));
        return 2.f * D / (V + Final);
    }

    static float Threat(Vec3 At, float Dir)
    {
        const float DX = std::max(.1f, PitchHalfX - At.X * Dir);
        const float Range = std::sqrt(DX * DX + At.Y * At.Y);
        const float Angle = std::atan2(GoalHalfY * 2.f * DX, Range * Range - GoalHalfY * GoalHalfY);
        const float Central = Unit(Angle / .58f);
        return .38f * Unit(1.f - DX / 105.f) + .62f * Central * Unit(1.f - Range / 38.f);
    }

    // An outlet blocked to the ball carrier can become a third-man pass.
    // Only consider the three best first passes and an unopposed next touch.
    static float Continuation(const FSimMatchWorld& W, const FSimPlayer& P, const FBallChoice& C, float Dir,
                              int* Outlet = nullptr)
    {
        const auto& R = W.Players[C.Receiver];
        const float Current = Threat(C.Target, Dir);
        float Best = 0;
        for (int I = P.Team * 11 + 1; I < P.Team * 11 + 11; ++I)
        {
            if (I == C.Receiver || I == P.Index || W.Players[I].bSentOff) continue;
            const auto& Third = W.Players[I];
            const Vec3 Spot = Third.Pos + Third.Vel * .53f;
            const float D = (Spot - C.Target).Len2D();
            if (D < 4.f || D > 22.f || Spot.X * Dir > W.GetTacticalState().Team[P.Team].Line + .3f) continue;
            const float Gain = Threat(Spot, Dir) - Current;
            if (Gain <= .015f) continue;
            const float Clear = Lane(W, P.Team, C.Target, Spot, D / 15.f, .12f, false);
            // A marginal lane is not an exit worth turning into before the ball arrives.
            if (Clear < .55f) continue;
            const float Score = Unit(Gain * 5.f + .13f) * Clear;
            if (Score > Best)
            {
                Best = Score;
                if (Outlet) *Outlet = I;
            }
        }
        return Best * (.05f + .10f * Ability(R.Profile.Vision));
    }

    static FBallChoice Finish(const FSimMatchWorld& W, const FSimPlayer& P, float Dir, float Pressure, float Risk)
    {
        const auto& A = P.Profile;
        FBallChoice C;
        const Vec3 Spot = W.Ball.Pos;
        const float DX = PitchHalfX - Spot.X * Dir;
        const float D = std::hypot(DX, Spot.Y);
        const float Range =
            23.5f + Ability(A.LongShot) * 3.5f + (A.bHasLongShot ? 3.4f : 0.f) + (A.Traits.PowerShot ? 2.f : 0.f);
        if (DX < .25f || D > Range || std::fabs(Spot.Y) > 21.f) return C;
        const float Opening = std::atan2(GoalHalfY * 2.f * DX, D * D - GoalHalfY * GoalHalfY);
        const float GoodAngle = Unit(Opening / .6f);
        const auto& Keeper = W.Players[(1 - P.Team) * 11];
        const float Speed = 19.f + .12f * A.ShotPower;
        const float Long = Unit((D - 14.f) / 11.f);
        const float Quality = Ability(LerpF(A.Finishing, A.LongShot, Long));
        for (float Y : {-2.72f, 2.72f, -1.32f, 1.32f, 0.f})
        {
            const Vec3 Goal(PitchHalfX * Dir, Y * Dir, 0);
            const Vec3 Ray = (Goal - Spot).Norm2D();
            const float Clear = Lane(W, P.Team, Spot, Goal, D / Speed, .21f, false, true);
            const float Along = std::max(0.f, (Keeper.Pos.X - Spot.X) * Dir);
            const float KeeperY = Keeper.Pos.Y + Keeper.Vel.Y * std::min(.25f, Along / Speed);
            const float Offset = std::fabs(Spot.Y + (Goal.Y - Spot.Y) * Unit(Along / DX) - KeeperY);
            const float Room = Keeper.bSentOff ? 1.f : Unit((Offset - .35f) / 2.6f);
            const float GoalBias = (A.RoleDetail == ERoleDetail::BoxFinisher ? (D < 14.f ? .16f : -.04f)
                                                                             : (A.RoleCode == 1 ? .064f : 0.f)) +
                                   (A.Traits.PowerShot ? .10f * Long : 0.f);
            float Score = .34f + .35f * GoodAngle + .39f * Unit((28.f - D) / 17.f) + .15f * Quality + .13f * Room +
                          .11f * Pressure + .055f * Risk + GoalBias - .55f * (1.f - Clear) -
                          .14f * Unit((.42f - Clear) / .42f) - .10f * Unit(.55f - Facing(P, Ray)) -
                          .13f * Unit((std::fabs(Spot.Y) - 8.f) / 8.f);
            if (D < 7.f && std::fabs(Spot.Y) < 4.f) Score += .22f;
            if (D > 20.f) Score -= (.12f - .08f * Quality) * Unit((D - 20.f) / 6.f);
            if (Score > C.Score)
            {
                C = {EChoice::Shoot, -1, Goal, Score, Clear, ClampF(.31f + .023f * D + .08f * Long, .4f, .96f)};
                C.Target.Z = LerpF(Room > .7f ? .48f : 1.16f, 1.52f, Long);
                // Only try to lift it if the keeper has left his line, closes
                // the low angle, and no covering defender can retreat in time.
                if (!Keeper.bSentOff && DX - Along > 6.f && Along > 3.f && Along < 10.f &&
                    std::fabs(Spot.Y) < 10.f && D < 24.f && Offset < 1.8f && Quality > .40f &&
                    Ability(A.Vision) > .38f && Pressure < .52f && Clear > .64f && Spot.Z < .45f)
                {
                    const float Hang = ClampF(1.32f + .017f * D, 1.43f, 1.75f);
                    Vec3 Lift = C.Target;
                    Lift.Y *= .57f;
                    Lift.Z = 1.04f;
                    const float At = Hang * Along / DX;
                    const float Height =
                        Spot.Z + (Lift.Z - Spot.Z) * (Along / DX) + .5f * GravityZ * At * (Hang - At);
                    if (Height > Keeper.Profile.HeightM + .61f &&
                        Lane(W, P.Team, Spot, Lift, Hang, .20f, true, true) > .60f)
                    {
                        C.Chip = true;
                        C.Target = Lift;
                        C.Score += .12f * Quality;
                    }
                }
            }
        }
        return C;
    }

    // The jump contest determines who can reach the ball. The winner's
    // direction, pressure and outlets determine what to do with it.
    static FBallChoice Header(const FSimMatchWorld& W, const FSimPlayer& P, bool Duel, float Line)
    {
        const float Dir = P.Team ? -float(W.HomeAttackDir) : float(W.HomeAttackDir);
        const Vec3 Spot = W.Ball.Pos;
        const float X = Spot.X * Dir;
        const auto& A = P.Profile;
        const float Accuracy = Ability(A.Heading);
        const bool Danger = X < -31.f && std::fabs(Spot.Y) < 19.f;
        const float Pressure = Unit((3.7f - Space(W, P.Team, Spot, .05f)) * .33f);
        const auto& Plan = W.GetTacticalState().Team[P.Team];
        Vec3 Out =
            Inside(Spot + Vec3(Dir * (13.f + 7.f * Accuracy), Sign(Spot.Y) * (Danger ? 12.f : 5.f), 0), .4f);
        Out.Z = .38f;
        FBallChoice Pick{EChoice::Clear, -1,  Out, .17f + .34f * Danger + .17f * Pressure + .12f * Duel,
                         .36f,           .86f};
        const float Distance = (Spot - Vec3(PitchHalfX * Dir, 0, 0)).Len2D();
        if (Distance < 13.8f + 4.4f * Accuracy && X < PitchHalfX - .3f)
        {
            auto Shot = Finish(W, P, Dir, Pressure, Plan.Risk);
            if (Shot.Action == EChoice::Shoot)
            {
                Shot.Score += .20f * Accuracy - .30f * Unit((Distance - 7.f) / 9.f) -
                              .36f * Unit((std::fabs(Spot.Y) - 3.f) / 8.f);
                Shot.Target.Z = .78f;
                if (Shot.Score > Pick.Score) Pick = Shot;
            }
        }
        for (int I = 11 * P.Team + 1; I < 11 * P.Team + 11; ++I)
        {
            const auto& M = W.Players[I];
            if (I == P.Index || M.bSentOff || M.StunTimer > .22f || M.Pos.X * Dir > Line + .001f) continue;
            const float D = (M.Pos - Spot).Len2D();
            if (D < 2.f || D > 12.f + 6.f * Accuracy) continue;
            const float T = ClampF(D / 11.5f, .38f, 1.35f);
            Vec3 At = Inside(M.Pos + M.Vel * (.54f * T));
            At.Z = .39f;
            const float Gain = (At.X - Spot.X) * Dir;
            if (Danger && (Gain < 3.f || std::fabs(At.Y) < 9.f)) continue;
            const float Clear = Lane(W, P.Team, Spot, At, T, 0, false);
            const float Room = Unit((Space(W, P.Team, At, .32f) - 1.f) * .25f);
            if (Clear < .36f || Room < .12f) continue;
            const float Score = .22f + .38f * Clear + .20f * Room - .034f * std::fabs(D - 7.f) +
                                (.013f + .007f * Plan.Direct) * Gain +
                                .48f * (Threat(At, Dir) - Threat(Spot, Dir)) + .09f * (Plan.Second == I) -
                                .17f * Danger + .10f * Ability(A.Vision);
            if (Score > Pick.Score) Pick = {EChoice::Layoff, I, At, Score, Clear, .42f};
        }
        return Pick;
    }
}

void FSimMatchWorld::ScanReception(int Team)
{
    using namespace Tactics;
    auto& Plan = AI.Team[Team];
    if (Ball.OwnerIdx >= 0)
    {
        if (Ball.OwnerIdx != Plan.Scanning || AI.OnBall > .48f) Plan.Scanning = Plan.Outlet = -1;
        return;
    }
    Plan.Scanning = Plan.Outlet = -1;
    if (!ActivePass.bActive || ActivePass.Team != Team || Plan.Receiver < 0 || Plan.Passer < 0) return;
    const auto& Claim = AI.Control.Claim[Team];
    if (Claim.ClosingOnly || Claim.Player != Plan.Receiver || (OffsideMask & (1u << Plan.Receiver))) return;
    const auto& P = Players[Claim.Player];
    if (P.bSentOff || P.Profile.bIsGK || (Claim.High && Claim.ContactSec < .32f)) return;
    const float Dir = Team ? -float(HomeAttackDir) : float(HomeAttackDir);
    const Vec3 Forward(Dir, 0, 0);
    const float Read = Ability(P.Profile.Vision) * P.Profile.ProficiencyMul;
    // Decide how to open up and where a next pass might be available.
    // Heading or losing the ball cancels the offer before any pass can be made.
    FBallChoice Provisional;
    Provisional.Receiver = Claim.Player;
    Provisional.Target = Claim.Point;
    Plan.Scanning = Claim.Player;
    Continuation(*this, Players[Plan.Passer], Provisional, Dir, &Plan.Outlet);
    const Vec3 Exit = Plan.Outlet >= 0 ? (Players[Plan.Outlet].Pos - Claim.Point).Norm2D() : Forward;
    const auto& Opp = AI.Control.Claim[1 - Team];
    Vec3 Avoid{};
    if (Opp.Player >= 0 && Opp.ControlSec < Claim.ControlSec + .51f)
        Avoid = (Claim.Point - Players[Opp.Player].Pos).Norm2D();
    Plan.Opening = (Forward * .40f + Exit * (.26f + .49f * Read) + Avoid * .78f).Norm2D();
}

FBallChoice FSimMatchWorld::ReadPlay(const FSimPlayer& P, const FDifficultyParams& Diff, ESetPieceType Restart)
{
    using namespace Tactics;
    const auto& A = P.Profile;
    const auto& Plan = AI.Team[P.Team];
    const auto Style = Config.Tactics[P.Team].Style;
    const float Dir = P.Team ? -float(HomeAttackDir) : float(HomeAttackDir);
    const float X = P.Pos.X * Dir, Y = P.Pos.Y * Dir;
    const float Nearest = Space(*this, P.Team, Ball.Pos, .11f);
    const float Threatened =
        AI.Control.Holder == P.Index && AI.Control.Contested ? Unit(1.f - AI.Control.Share(P.Team)) : 0.f;
    const float Pressure = Unit((5.3f - Nearest) / 4.6f + .34f * Threatened);
    const float Read = Unit((.65f * Ability(A.Vision) + .35f * Ability(A.Positioning)) * A.ProficiencyMul *
                            (.77f + .0023f * P.Stamina));
    const bool Open = Restart == ESetPieceType::None && !A.bIsGK;
    const bool Counter = Plan.Phase == ETeamPhase::Counter;
    const bool Short = Style == EPlayStyle::Possession;
    const bool Direct = Style == EPlayStyle::LongBall;
    const float Line = OffsideLine(P.Team);
    const float Risk = Plan.Risk;
    const float Recycle = Unit(float(Plan.Recycles) / 3.f);
    const float StartValue = Threat(P.Pos, Dir);
    const float Variance = Diff.DecisionTemp * (.42f - .22f * Read);
    const float RangeToGoal = std::hypot(PitchHalfX - X, Y);
    const float RunTime = AI.Owner == P.Index ? AI.OnBall : 0.f;
    const float Hold = Unit((RunTime - .5f) / 1.6f);
    const bool Exempt = Restart == ESetPieceType::GoalKick || Restart == ESetPieceType::ThrowIn ||
                        Restart == ESetPieceType::CornerKick;
    FBallChoice Best;
    if (Open) Best = Finish(*this, P, Dir, Pressure, Risk);
    // Keep the best three distinct receivers for a bounded second look.
    std::array<FBallChoice, 3> Options{};
    for (int I = 11 * P.Team; I < 11 * P.Team + 11; ++I)
    {
        const auto& M = Players[I];
        if (I == P.Index || M.bSentOff || M.StunTimer > .35f) continue;
        const auto& B = M.Profile;
        const Vec3 Delta = M.Pos - Ball.Pos;
        const float D = Delta.Len2D();
        if (D < 2.7f || D > 55.f || (B.bIsGK && X > -10.f)) continue;
        const float FaceOfPass = Facing(P, Delta.Norm2D());
        const float View = Unit((.42f - FaceOfPass) * .56f);
        if (Open && D > 25.f + 30.f * Read + 7.f * (A.Traits.LongBall || Direct) - 10.f * View) continue;
        if (!Exempt && M.Pos.X * Dir > Line + .001f) continue;
        const float Advance = Delta.X * Dir;
        const bool Switch = std::fabs(Delta.Y) > 23.f && P.Pos.Y * M.Pos.Y < 0 && std::fabs(P.Pos.Y) > 8;
        const bool Box = std::fabs(Y) > 12.f && X > 21.f && M.Pos.X * Dir > 30.f && std::fabs(M.Pos.Y) < 13.f;
        const bool Cut = Box && X > 36.f && Advance < 1.f && std::fabs(M.Pos.Y) < 10.f;
        const auto Job = AI.Orders[I].Job;
        const bool Sprint = Job == ETask::RunBehind || Job == ETask::GiveAndGo || Job == ETask::Overlap ||
                            Job == ETask::Underlap || M.Vel.X * Dir > 2.6f;
        const float Talent = Ability(B.Positioning);
        FBallChoice ForMate;
        for (int Variant = 0; Variant < 3; ++Variant)
        {
            const bool Lead = Variant == 1;
            const bool Lob = Variant == 2;
            if (Lead && (B.bIsGK || !Sprint || Advance < -3.f || Holding(M) || X > 36.f || M.Pos.X * Dir > 43 ||
                         D > 30 || D < 5 || Cut))
                continue;
            if (Lob && (B.bIsGK || D < (Box ? 10.f : 17.f) || Cut || Restart == ESetPieceType::ThrowIn)) continue;
            if (!Lob && D > 31.f) continue;
            if (Restart == ESetPieceType::ThrowIn && D > 21.f) continue;
            if (Restart == ESetPieceType::KickOff && (Advance > -.4f || D > 19 || Lob || Lead)) continue;
            FBallChoice C;
            C.Action = Lob    ? (Box      ? EChoice::Cross
                                 : Switch ? EChoice::Switch
                                          : EChoice::Loft)
                       : Lead ? EChoice::Through
                       : Cut  ? EChoice::Cutback
                       : (Advance < -1.5f || (I == Plan.LastPasser && Plan.LastReceiver == P.Index))
                           ? EChoice::Layoff
                           : EChoice::Pass;
            C.Receiver = I;
            C.Power = ClampF(.28f + .22f * Plan.Tempo + .008f * D + .07f * Lead + .06f * Pressure, .36f, .91f);
            const float Prep = A.bIsGK && Ball.Pos.Z > .65f ? .50f : Lob ? .30f : .17f;
            const Vec3 Move = M.Vel * ClampF(D * .018f + .16f, .2f, .72f);
            Vec3 Target = M.Pos + Move;
            if (Lead)
            {
                // Pass into a channel that the runner can reach before the cover.
                const float Extra = ClampF(2.8f + .095f * D + 1.5f * Talent, .5f, 6.8f);
                const Vec3 Aim = AI.Orders[I].Target - M.Pos;
                Target += Vec3(Dir * Extra, Aim.Y * .22f, 0);
            }
            else if (Box && (Job == ETask::NearPost || Job == ETask::FarPost || Job == ETask::Cutback))
            {
                const Vec3 Adjust = AI.Orders[I].Target - Target;
                Target += Adjust * (.64f * std::min(1.f, 6.f / std::max(.1f, Adjust.Len2D())));
            }
            else if (!Lob && D < 19.f)
            {
                Target += Delta.Norm2D() * (-.36f - .65f * Pressure);
            }
            if (!Exempt && M.Pos.X * Dir + std::max(0.f, M.Vel.X * Dir) * Prep > Line + .10f) continue;
            C.Target = Inside(Target, 1.18f);
            const float Distance = (C.Target - Ball.Pos).Len2D();
            if (Distance < 2.35f || (Lob && Distance > 53.f) || (!Lob && Distance > 33.f)) continue;
            const float Time = Travel(*this, P, C);
            const float ETA = Arrival(M, C.Target);
            if (ETA > Time + Prep + .26f) continue;
            const float LaneOpen = Lane(*this, P.Team, Ball.Pos, C.Target, Time, Prep, Lob);
            if (A.bIsGK && !Lob && X < -30.f)
            {
                // A save in hand can wait for a clear ground lane. Behind
                // the back line a failed square pass is almost an open goal.
                if (LaneOpen < .76f || C.Target.X * Dir < X - 2.f ||
                    (C.Target.X * Dir < -36.f && std::fabs(C.Target.Y) < 6.f)) continue;
            }
            const float Gap = Space(*this, P.Team, C.Target, ClampF(Time * .50f, .14f, .52f));
            float Defender = 100;
            for (int J = (1 - P.Team) * 11; J < (2 - P.Team) * 11; ++J)
            {
                const auto& O = Players[J];
                if (O.bSentOff) continue;
                const Vec3 Rel = O.Pos - C.Target;
                if (Vec3::Dot2D(Rel, Rel) > 32.f * 32.f) continue;
                const float Notice = .34f - .15f * Ability(O.Profile.Interception);
                Defender = std::min(Defender, Arrival(O, C.Target) + Notice);
            }
            const float Margin = Defender - std::max(Time, ETA - .10f);
            const float Control = Unit(.60f + .66f * Margin + .065f * (Gap - 2.f));
            const bool Duel = Lob && (Striker(M) || Box);
            const float AirPower =
                Unit((B.Heading + B.Jumping + B.Strength - 135.f) / 120.f + .15f * B.bHasHeadingSkill);
            const float Contest = Duel ? (.18f + .29f * AirPower) : 0;
            const float Technique = Ability(C.Action == EChoice::Cross ? A.Crossing
                                            : Lob                      ? A.LongPass
                                            : Lead                     ? A.ThroughPass
                                                                       : A.ShortPass);
            C.Safety = Unit((.34f + .66f * LaneOpen) * (.32f + .68f * std::max(Control, Contest)) -
                            .07f * Unit((Distance - 10.f) / 20.f) * (1.f - Technique));
            const float Gain = C.Target.X * Dir - X;
            const float Progress = ClampF(Gain / 19.f, -.73f, 1.f);
            const float Value = Threat(C.Target, Dir) - StartValue;
            const float Capacity = Unit(.57f * Ability(B.FirstTouch) + .43f * Ability(B.BallControl));
            const float WhenCaught = Unit((-X + 5.f) / 40.f);
            const float LongCost = Unit((Distance - 16.f) / 29.f);
            const float Vertical = Plan.Direct + .35f * Counter;
            float Score =
                .13f + .52f * C.Safety + .10f * Technique + .045f * Capacity +
                (.145f + .08f * Vertical) * Progress + .75f * ClampF(Value, -.28f, .45f) +
                .10f * Unit((Gap - 1.f) / 6.f) + .115f * Pressure + .07f * Hold + .03f * (A.RoleCode == 3) -
                (.15f - .075f * Vertical) * LongCost - .07f * Unit((6.f - Distance) / 3.f) -
                (.24f + .19f * WhenCaught - .10f * Risk) * (1.f - LaneOpen) - .10f * View * (1.f - Read) -
                .06f * View * (1.f - Pressure) - .09f * Unit((.34f - C.Safety) * 3.f);
            if (!Lob && !Lead && Distance < 21.f)
                Score += Short * (.042f + .076f * Progress) * (1.f - .54f * Recycle);
            // A central receiver with an open shot may be worth the square
            // ball even if the current carrier is a little closer to goal.
            const Vec3 Goal(Dir * PitchHalfX, 0, 0);
            const float Range = (Goal - C.Target).Len2D();
            if (Range < 22.f && C.Safety > .45f && !B.bIsGK)
            {
                const float Free = Lane(*this, P.Team, C.Target, Goal, Range / 27.f, .18f, false, true);
                const float Angle = Unit((Goal - C.Target).Norm2D().X * Dir);
                const float FinishValue = (.15f + .13f * Ability(B.Finishing)) * Free * Angle;
                const float Blocked = Best.Action == EChoice::Shoot ? 1.f - Best.Safety : 0.f;
                Score += FinishValue * C.Safety * Unit((22.f - Range) / 8.f) * (.64f + .90f * Blocked);
            }
            if (!Lob && !Lead && Advance > 0 && Advance < 15) Score += .029f;
            if (Open && Pressure <= .53f && Hold <= .5f)
            {
                Score -= .086f * Unit((.63f - RunTime) / .48f) * (1.f - Plan.Tempo);
                if (Gain < 2) Score -= .096f;
            }
            if (Threatened > 0.f) Score += Threatened * (.24f * C.Safety - .13f * LongCost - .13f * Lob);
            if (Open && Gain > 4.f && C.Safety > .52f && X < 26.f)
            {
                // Count opponents bypassed in this channel, not bodies
                // on the far side of the field. Reward a receiver with an
                // open first touch, especially after a lateral recycle.
                int Passed = 0;
                for (int J = (1 - P.Team) * 11; J < (2 - P.Team) * 11; ++J)
                {
                    const auto& O = Players[J];
                    const float Ahead = (O.Pos.X - Ball.Pos.X) * Dir;
                    if (O.bSentOff || Ahead < .4f || Ahead > Gain - .4f) continue;
                    const float Offset = O.Pos.Y - LerpF(Ball.Pos.Y, C.Target.Y, Ahead / Gain);
                    Passed += std::fabs(Offset) < 8.5f;
                }
                const float Exit = Unit((Gap - 1.3f) / 4.6f) * C.Safety;
                Score += (.083f + .06f * Recycle) * Exit * std::min(2, Passed);
                if (Job == ETask::BetweenLines) Score += .105f * Exit * Read;
            }
            if (B.bIsGK) Score -= .18f - .13f * Pressure;
            if (Lead) Score += .100f * Talent + .056f * Counter + .056f * Read - .145f;
            if (Job == ETask::GiveAndGo && Gain > 2) Score += .15f;
            if (AI.PreScannedPlayer == P.Index && Plan.Scanning == P.Index && Plan.Outlet == I && C.Safety > .68f && Gain > 1.f)
                Score += .105f * Read * C.Safety * Unit(1.f - RunTime / .55f);
            if (Lead && A.RoleDetail == ERoleDetail::ClassicTen) Score += .09f * Read;
            if (Switch && A.RoleDetail == ERoleDetail::DeepBuilder) Score += .13f * Read;
            if (A.RoleCode == 5 && Striker(P) && !Lob && Advance < 3.f) Score += .10f * Pressure * C.Safety;
            if (A.RoleCode == 5 && CentreBack(P) && !Lob && Advance > 1.f) Score += .045f * C.Safety;
            if (Plan.LastPasser == I && Plan.CombinationLeft > 0)
            {
                if (Gain < 3.f) Score -= .11f + .12f * Plan.ExchangeCount;
                if (Plan.ExchangeCount >= 1) Score -= .19f * Plan.ExchangeCount;
            }
            if (C.Action == EChoice::Cutback)
                Score += (.24f + .08f * Ability(A.Crossing)) * (.45f + .55f * C.Safety);
            if (Switch && Gain > -5)
                Score += .10f * Unit((Gap - 2.f) / 6.f) + .07f * Plan.Wide + .08f * A.Traits.LongBall;
            if (Lob)
            {
                Score -= .15f + .12f * (1.f - Technique);
                Score += .19f * Direct + .056f * A.bHasPinpointLong + .084f * A.Traits.LongBall;
                if (Box)
                    Score += .15f + .175f * Plan.Wide + .09f * AirPower + .08f * A.Traits.EarlyCross +
                             .06f * A.bHasPinpointCross;
                if (Duel) Score += .09f * AirPower;
            }
            if (Plan.Wide && std::fabs(C.Target.Y) > 15 && Gain > 0 && !Box)
                Score += .13f * Unit((31.f - X) / 16.f);
            if (Short && Gain < -2.f && Pressure > .5f) Score += .045f;
            if (Open)
            {
                const float Centre = ClampF((std::fabs(Y) - std::fabs(C.Target.Y)) / 13.f, -1.f, 1.f);
                Score += .077f * Centre + .043f * Progress;
                if (X > 15.f && Centre > 0) Score += .069f * Centre;
                if (Gain < 1.f && !Cut && X < 32.f) Score -= (.23f * Recycle + .036f) * (1.f - .58f * Pressure);
                if (Gain > 3.f && !Lob)
                {
                    // Reward breaking a line with a safe progressive pass
                    // more than carrying straight into the opposing block.
                    const float SpaceAhead = Unit((Gap - 1.5f) / 4.f);
                    Score += .074f * C.Safety * SpaceAhead * Unit((Gain - 3.f) / 7.f);
                }
                if (Gain > 5.f) Score += .056f * Recycle;
                if (Lob && !Box) Score -= .056f + .05f * (1.f - Technique);
                if (Switch && Gap > 7.f && Gain > 0.f) Score += .12f * Read * C.Safety + .08f * Recycle;
                if (Lob && !Box && !Switch && Margin < 0.f) Score -= .085f;
                if (X > 17.f && Gain < 1.f && Centre < 0 && Best.Action == EChoice::Shoot)
                    Score += .13f * C.Safety * (1.f - Best.Safety);
            }
            if (A.bIsGK && !Lob && D < 23.f) Score += .15f - .17f * Direct;
            if (!Open && Restart == ESetPieceType::KickOff) Score += .12f * Unit(1.f - D / 19.f);
            C.Score = Score + RandRange(-Variance, Variance);
            if (C.Score > ForMate.Score) ForMate = C;
        }
        for (auto& Item : Options)
            if (ForMate.Score > Item.Score) std::swap(Item, ForMate);
    }
    for (auto C : Options)
    {
        if (C.Receiver < 0) continue;
        if (Diff.ReactionSec < .31f && C.Safety > .46f)
            C.Score += Read * C.Safety * Continuation(*this, P, C, Dir);
        if (C.Score > Best.Score) Best = C;
    }

    // A goal kick is a deliberate distribution, not an automatic clearance.
    if ((!Open && Best.Receiver < 0) ||
        (X < -31 && Nearest < 3.75f && (Best.Receiver < 0 || Best.Safety < .53f || Best.Score < .64f)))
    {
        const float Side = Sign(Y);
        Vec3 Out = Inside(P.Pos + Vec3(Dir * 40.f, Side * Dir * 20.f, 0));
        if (A.bIsGK)
        {
            float Safest = -1.f;
            for (float Flank : {Side, -Side})
            {
                const Vec3 Exit = Inside(P.Pos + Vec3(Dir * 40.f, Flank * Dir * 21.f, 0), 2.f);
                const float Flight = AirTime((Exit - Ball.Pos).Len2D(), .94f, false);
                const float Clear = Lane(*this, P.Team, Ball.Pos, Exit, Flight, .35f, true) +
                                    .02f * std::min(6.f, Space(*this, P.Team, Exit, .42f));
                if (Clear > Safest)
                {
                    Safest = Clear;
                    Out = Exit;
                }
            }
        }
        if (Restart == ESetPieceType::ThrowIn || Restart == ESetPieceType::KickOff)
            return {EChoice::Pass, -1, Inside(P.Pos + Vec3(-Dir * 8.f, -Dir * Side * 6.f, 0)), .6f, .5f, .4f};
        return {EChoice::Clear, -1, Out, 1.f, .6f, .94f};
    }
    if (!Open) return Best;

    const Vec3 Forward = (Vec3(Dir * PitchHalfX, 0, 0) - P.Pos).Norm2D();
    const Vec3 Right(-Forward.Y, Forward.X, 0);
    const float Technique = .52f * Ability(A.Dribbling) + .28f * Ability(A.BallControl) + .2f * Ability(A.Agility);
    const float Pace = P.Vel.Len2D();
    const bool Wide = Winger(P) || A.RoleCode == 4 || std::fabs(Y) > 15.f;
    const float Flair = .045f * A.Traits.TakeOn + .034f * A.Traits.Flair + .026f * A.Traits.Speedster;
    // Compare a small fan of feasible exits. Penalise reversing a committed
    // touch, running into support, and carrying out of play.
    FBallChoice Run;
    for (float Angle : {0.f, -.43f, .43f, -.89f, .89f, -1.45f, 1.45f})
    {
        const Vec3 Axis = Forward * std::cos(Angle) + Right * std::sin(Angle);
        const float Horizon = ClampF(3.8f + .38f * Pace, 3.8f, 6.4f);
        const Vec3 Target = Inside(P.Pos + Axis * Horizon, 1.25f);
        if ((Target - P.Pos).Len2D() < Horizon * .69f) continue;
        const float Far = Space(*this, P.Team, Target, .48f);
        const float Near = Space(*this, P.Team, P.Pos + Axis * 2.3f, .23f);
        const float Clear = Unit((Near - .78f) / 2.8f) * .49f + Unit((Far - 1.1f) / 4.5f) * .51f;
        float Crowd = 0;
        for (int I = P.Team * 11 + 1; I < P.Team * 11 + 11; ++I)
        {
            if (I != P.Index && !Players[I].bSentOff)
                Crowd = std::max(Crowd, Unit(1.f - (Target - Players[I].Pos).Len2D() / 4.4f));
        }
        const float Inward = Unit((std::fabs(Y) - std::fabs(Target.Y)) / Horizon);
        const float Bend = Pace > .7f ? Unit(.75f - Vec3::Dot2D(Axis, P.Vel.Norm2D())) : 0;
        const float Bias = Wide ? (.09f * (A.Traits.CutInside || A.RoleCode == 1) * Inward +
                                   .046f * Plan.Wide * (std::fabs(Target.Y) > 17.f))
                                : 0;
        // In a clear break, close the range before taking a speculative
        // long shot. The goalkeeper coming out or a recovering defender
        // cutting off the next touch removes that incentive.
        const float Drive = Unit((Axis.X * Dir - .42f) / .47f) * Unit((Clear - .54f) / .38f) *
                            Unit((RangeToGoal - 13.f) / 6.f) * Unit((36.f - RangeToGoal) / 8.f) *
                            (1.f - Pressure) * (Best.Chip ? 0.f : 1.f);
        const float Score = .45f + .32f * Clear + .20f * Drive + .13f * Technique + .118f * Axis.X * Dir + .090f * Recycle +
                            .41f * (Threat(Target, Dir) - StartValue) + Flair + Bias + .043f * Risk -
                            .21f * Pressure - .112f * Crowd - .076f * Bend - .105f * Hold - .014f * Short -
                            .058f * (A.RoleCode == 3) - .06f * (X < -18) - .056f * Unit((10 - RangeToGoal) / 5.f);
        if (Score > Run.Score) Run = {EChoice::Carry, -1, Target, Score, Clear, .56f + .34f * Clear + .09f * Drive};
    }
    const float Protect = .41f * Ability(A.Strength) + .34f * Ability(A.Balance) + .25f * Ability(A.BallControl);
    if (Pressure > .38f && RunTime < 1.6f && X > -35)
    {
        Vec3 Away{};
        for (const auto& O : Players)
        {
            if (O.bSentOff || O.Team == P.Team) continue;
            Vec3 Gap = P.Pos - O.Pos;
            const float D = Gap.Len2D();
            if (D < 5.f) Away += Gap.Norm2D() * ((5.f - D) / std::max(.5f, D));
        }
        const float Value = .39f + .22f * Protect + .12f * Pressure + .07f * (A.RoleCode == 5) - .12f * Hold;
        if (Value > Run.Score)
            Run = {EChoice::Protect, -1, Inside(P.Pos + Away.Norm2D() * 2.2f), Value, .42f, .32f};
    }
    if (Run.Score + RandRange(-Variance, Variance) > Best.Score) Best = Run;

    // A skill requires a real marker in the selected channel. A covering
    // defender, a better shooting opportunity or a poor plant can veto it.
    if (Best.Action != EChoice::Shoot && RangeToGoal > 12.f && X > -19.f && Nearest > 1.28f && P.SkillMiss <= 0 &&
        P.BraceTime <= 0 && P.Stamina > 15 && Ball.Pos.Z < .32f && (Ball.Pos - P.Pos).Len2D() < 1.04f &&
        RunTime < 3.3f)
    {
        int Cover = 0;
        float Along = 100, Across = 0, Closing = 0, LeftRoom = 10, RightRoom = 10;
        for (const auto& D : Players)
        {
            if (D.bSentOff || D.Team == P.Team || D.Profile.bIsGK) continue;
            const Vec3 Rel = D.Pos - P.Pos;
            const float Depth = Vec3::Dot2D(Rel, Forward);
            if (Depth < .22f || Depth > 7.8f + .36f * Pace) continue;
            const Vec3 Future = Rel + D.Vel * .19f;
            const float Side = Vec3::Dot2D(Future, Right);
            if (std::fabs(Side) > 4.1f) continue;
            if (Depth < 5.5f + .38f * Pace) ++Cover;
            const Vec3 Exit = Future - Forward * (2.f + .25f * Pace);
            LeftRoom = std::min(LeftRoom, (Exit + Right * 1.65f).Len2D());
            RightRoom = std::min(RightRoom, (Exit - Right * 1.65f).Len2D());
            if (std::fabs(Side) < 2.55f && Depth < Along)
            {
                Along = Depth;
                Across = Side;
                Closing = Vec3::Dot2D(P.Vel - D.Vel, Forward);
            }
        }
        const float Reach = ClampF(.57f * Closing + 1.25f, 4.2f + .46f * Pace, 7.2f + .46f * Pace);
        const float Room = Unit((std::max(LeftRoom, RightRoom) - .52f) / 1.5f);
        const float Avoid = Cover > 1 ? .23f : 1.f;
        const float Opportunity = Best.Receiver >= 0 ? Unit((Best.Score - .78f) * 2.f) : 0.f;
        const bool QuickRelease =
            Best.Receiver >= 0 && Best.Safety > .64f &&
            (Best.Action == EChoice::Cutback || (Best.Action == EChoice::Switch && Read > .64f) ||
             (Pressure > .55f && (Best.Target.X * Dir - X) > 9.f));
        const float Close = Unit((2.3f + .32f * Pace + .12f * Closing - Along) / 1.6f);
        const float Will = ClampF((.055f + .25f * Technique + .45f * Diff.SkillMoveChance + .092f * Wide + Flair +
                                   .101f * A.bHasDoubleTouch) *
                                      Avoid * Room * (1.f - .75f * Opportunity) * (.58f + .85f * Close),
                                  0.f, .9f);
        if (!QuickRelease && Along > std::max(1.35f, .26f * Closing) && Along < Reach && Rand01() < Will)
        {
            uint8_t Id = 1;
            if (Wide && std::fabs(Y) > 30.f && Along < 3.f && Pace < 3.f)
                Id = 5;
            else if (A.bHasRainbowFlick && Along > 4.2f && std::fabs(Across) < .5f && Pace < 3.f)
                Id = 3;
            else if (A.bHasMarseilleTurn && std::fabs(Across) > .6f && Pace < 3.6f)
                Id = 2;
            else if (!A.bHasDoubleTouch && Wide && Along > 3.6f && Pace < 4.f)
                Id = 4;
            const float Drift =
                ClampF(Vec3::Dot2D((P.Vel + Ball.Vel) * .5f, Right) / std::max(2.f, Pace), -.6f, .6f);
            const float ExitSide = ClampF((RightRoom - LeftRoom) * .13f, -.22f, .22f);
            const float Angle = Id == 1 ? Drift + (A.LeftFoot ? .16f : -.16f) + ExitSide : ExitSide;
            const Vec3 Target = P.Pos + Forward * 4.f + Right * (Angle * 4.f);
            Best = {EChoice::TakeOn, -1, Target, Best.Score, Room, .7f, Id};
        }
        else if (Best.Action == EChoice::Carry && Along < Reach && Options[0].Receiver >= 0 &&
                 Options[0].Safety > .76f && Options[0].Score > .15f &&
                 Rand01() < (Cover > 1 ? .68f : .17f) * (1.f - .45f * Technique))
        {
            // If both shoulders are occupied, use a safe release even when
            // the free man is level with or behind the ball.
            Best = Options[0];
        }
    }
    return Best;
}

void FSimMatchWorld::DeliverChoice(FSimPlayer& P, const FBallChoice& Choice, float NoiseDeg, ESetPieceType Restart)
{
    const auto Direction = (Choice.Target - Ball.Pos).Norm2D();
    if (Choice.Action == EChoice::Shoot)
        ExecuteShot(P, Direction, Choice.Power, NoiseDeg, false, &Choice);
    else
        ExecutePass(P, Direction, Choice.Action == EChoice::Through, Choice.Lofted(), Choice.Power, NoiseDeg,
                    Restart, &Choice);
}

void FSimMatchWorld::PlanRestart(FSimPlayer& P, ESetPieceType Restart)
{
    const auto Choice = ReadPlay(P, GetDifficultyParams(Config.DifficultyTier), Restart);
    AI.Choices[P.Index] = Choice;
    RecordDecision(P.Index, Choice, EDecisionContext::Restart);
    DeliverChoice(P, Choice, Restart == ESetPieceType::KickOff ? 1.f : 2.2f, Restart);
}

void FSimMatchWorld::UpdateAIPlayer(FSimPlayer& P, float Dt, const FDifficultyParams& Diff)
{
    using namespace Tactics;
    if (Ball.OwnerIdx != P.Index)
    {
        MoveToTask(P, Dt, Diff);
        return;
    }
    auto& Choice = AI.Choices[P.Index];
    const auto& Plan = AI.Team[P.Team];
    P.DecisionTimer -= Dt;
    const float Distance = (Ball.Pos - P.Pos).Len2D();
    if (P.SettleTime <= 0 && Ball.Pos.Z < .48f && Distance < 1.23f && P.DecisionTimer <= 0 && P.AirLeapTimer <= 0)
    {
        const float Tempo = (1.32f - .60f * Plan.Tempo);
        const float Read = Ability(P.Profile.Vision) * P.Profile.ProficiencyMul;
        P.DecisionTimer = Diff.ReactionSec * Tempo * (1.25f - .40f * Read) * RandRange(.84f, 1.17f);
        Choice = ReadPlay(P, Diff);
        RecordDecision(P.Index, Choice, EDecisionContext::OpenPlay);
        if (Choice.Action == EChoice::TakeOn)
        {
            ExecuteSkillMove(P, Choice.Skill, (Choice.Target - P.Pos).Norm2D());
            if (P.SkillTimer > 0) return;
        }
        else if (Choice.Action != EChoice::Carry && Choice.Action != EChoice::Protect &&
                 Choice.Action != EChoice::Wait)
        {
            DeliverChoice(P, Choice, Diff.AimNoiseDeg);
            return;
        }
    }
    const Vec3 Forward(P.Team ? -float(HomeAttackDir) : float(HomeAttackDir), 0, 0);
    const bool Chosen = Choice.Action == EChoice::Carry || Choice.Action == EChoice::Protect;
    const bool Protecting = Choice.Action == EChoice::Protect;
    const bool Recover = Distance > .91f;
    Vec3 Wanted = Chosen ? (Choice.Target - P.Pos).Norm2D() : Forward;
    if (!Chosen && P.Vel.Len2D() > 1.f) Wanted = (Forward * .58f + P.Vel.Norm2D() * .42f).Norm2D();
    if (Recover) Wanted = (Ball.Pos + Ball.Vel * .11f - P.Pos).Norm2D();
    const float Speed = TopSpeed(P) * (Chosen ? Choice.Power : .51f) * (.85f + .00135f * P.Profile.Dribbling);
    const bool Sprint = !Protecting && Chosen && Choice.Safety > .83f;
    Move(P, Wanted * (Recover ? TopSpeed(P) : Speed), Dt, 1.f - .15f * Water - .18f * LooseSnow);
    Face(P, Wanted, Dt);
    ApplyTouchImpulseDribble(P, Wanted, Sprint, Dt);
}
