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

    // A ball played across goal meets the run, even if the receiver is
    // level with or behind the passer. Keep the pass to feet as a separate
    // option. No destination change after the regular lane and timing checks.
    static bool MeetAcross(const FSimMatchWorld& W, const FSimPlayer& P, const FSimPlayer& M,
                           ETask Job, float Dir, float Distance, float Read, Vec3& Meet)
    {
        const Vec3 Ball = W.Ball.Pos;
        const float X = Ball.X * Dir;
        const float Depth = M.Pos.X * Dir;
        if (X < 36.f || std::fabs(Ball.Y) < 6.8f || std::fabs(Ball.Y) > 23.f ||
            Depth < 35.f || Depth > 48.6f || std::fabs(M.Pos.Y) > 10.5f ||
            std::fabs(Ball.Y) - std::fabs(M.Pos.Y) < 2.6f || Distance < 4.3f || Distance > 21.f ||
            M.Profile.bIsGK || Holding(M) || (Job != ETask::NearPost && Job != ETask::FarPost &&
            Job != ETask::RunBehind && !Striker(M))) return false;
        const float Side = Sign(Ball.Y);
        const bool Far = Job == ETask::FarPost || M.Pos.Y * Side < -2.8f;
        const float DepthAim = ClampF(44.4f + .44f * (X - 37.f) - .72f * Far, 43.8f, 48.f);
        const Vec3 Aim(DepthAim * Dir, Side * (Far ? -3.42f : 2.12f), 0);
        const Vec3 Gap = Aim - M.Pos;
        const Vec3 Axis = Gap.Norm2D();
        const float Toward = Vec3::Dot2D(M.Vel, Axis);
        if (Gap.Len2D() < 1.42f || Toward < .95f) return false;
        // Allow time for the visible change of direction. Do not assume that
        // a player starting late or running away will suddenly be at a post.
        const float Pace = GroundSpeed(P, Distance, .61f, W.LooseSnow);
        const float Time = ClampF(.12f + 1.07f * Distance / Pace, .35f, 1.35f);
        const float Burst = 4.2f + .037f * M.Profile.Burst;
        const float Speed = TopSpeed(M);
        const float Ramp = ClampF((Speed - Toward) / Burst, 0.f, Time);
        const float Reach = Toward * Ramp + .5f * Burst * Ramp * Ramp + Speed * (Time - Ramp);
        const float Skill = .43f * Read + .30f * TechniqueLevel(P.Profile.Crossing) +
                            .27f * TechniqueLevel(M.Profile.Positioning);
        const float Shift = std::min(Gap.Len2D() + .32f, Reach * (.62f + .28f * Skill));
        if (Shift < 1.28f) return false;
        Meet = M.Pos + Axis * Shift + (M.Vel - Axis * Toward) * .19f;
        Meet.X = Dir * std::min(48.8f, Meet.X * Dir);
        Meet.Z = 0;
        return std::fabs(Meet.Y) < 8.2f && Meet.X * Dir > 37.5f;
    }

    static float Threat(Vec3 At, float Dir)
    {
        const float DX = std::max(.1f, PitchHalfX - At.X * Dir);
        const float Range = std::sqrt(DX * DX + At.Y * At.Y);
        const float Angle = std::atan2(GoalHalfY * 2.f * DX, Range * Range - GoalHalfY * GoalHalfY);
        const float Central = Unit(Angle / .58f);
        return .38f * Unit(1.f - DX / 105.f) + .62f * Central * Unit(1.f - Range / 38.f);
    }

    // Check the first strides separately: a loft can clear a second line
    // while still being smothered before it rises. Do not extrapolate a
    // closing player straight through the ball during the entire wind-up.
    static float LaunchBlock(const FSimMatchWorld& W, int Team, Vec3 End, float Prep)
    {
        const Vec3 Axis = (End - W.Ball.Pos).Norm2D();
        float Block = 0;
        for (int J = (1 - Team) * 11; J < (2 - Team) * 11; ++J)
        {
            const auto& O = W.Players[J];
            if (O.Unavailable() || O.StunTimer > Prep || O.TouchCooldown > Prep + .12f) continue;
            const Vec3 D = O.Pos - W.Ball.Pos;
            if (Vec3::Dot2D(D, D) > 25.f) continue;
            const Vec3 R = D + O.Vel * std::min(Prep, .15f);
            const float Along = Vec3::Dot2D(R, Axis);
            if (Along < -.35f || Along > 3.6f) continue;
            const float Side = (R - Axis * Along).Len2D();
            Block = std::max(Block, Unit((1.32f - Side) / .84f) * Unit((Along + .35f) / .78f) *
                                    Unit((3.6f - Along) / 1.8f));
        }
        return Block;
    }

    // Local scale preserves differences above 93. A tired or unfamiliar
    // passer needs a larger window; no style can override a blocked lane.
    static float BuildSkill(const FSimPlayer& P)
    {
        const auto& A = P.Profile;
        const float Touch = .42f * A.ShortPass + .32f * A.Vision + .26f * A.BallControl;
        return Unit((Touch - 45.f) / 66.f) * Unit(A.ProficiencyMul) * (.78f + .22f * Unit(P.Stamina / 100.f));
    }

    static float ExitFit(EPlayStyle Style, float Gain, float Range, float Width)
    {
        switch (Style)
        {
            case EPlayStyle::Possession: return Unit((23.f - Range) / 10.f);
            case EPlayStyle::LongBall: return Unit((Gain - 6.f) / 12.f);
            case EPlayStyle::QuickCounter: return Unit(Gain / 10.f);
            case EPlayStyle::WingPlay: return Unit((Width - 9.f) / 12.f);
            default: return .5f;
        }
    }

    static bool GroundExit(float Gain, float Distance, float Width, float LaneOpen, float Gap,
                           float Margin, float Block, float Safety, float Skill, float Fit)
    {
        const float Trust = .75f * Skill + .25f * Fit;
        return Gain > (Width < 14.f ? 4.f : -.75f) && Distance < 18.f + 10.f * Trust &&
               LaneOpen > .56f && Gap > 3.1f - Trust && Margin > -.05f - .18f * Trust &&
               Block < .69f + .30f * Trust && Safety > (Gain > 6.f && Width > 14.f ? .65f : .84f) - .12f * Trust;
    }

    // An outlet blocked to the ball carrier can become a third-man pass.
    // Only consider the three best first passes and an unopposed next touch.
    static float Continuation(const FSimMatchWorld& W, const FSimPlayer& P, const FBallChoice& C, float Dir,
                              int* Outlet = nullptr)
    {
        const auto& R = W.Players[C.Receiver];
        const float Current = Threat(C.Target, Dir);
        const bool DeepPress = W.BuildoutReview >= 1 && !P.Profile.bIsGK && P.Pos.X * Dir < -30.f &&
                               Space(W, P.Team, W.Ball.Pos, .10f) < 4.f;
        float Best = 0;
        for (int I = P.Team * 11 + 1; I < P.Team * 11 + 11; ++I)
        {
            if (I == C.Receiver || I == P.Index || W.Players[I].Unavailable()) continue;
            const auto& Third = W.Players[I];
            const Vec3 Spot = Third.Pos + Third.Vel * .53f;
            const float D = (Spot - C.Target).Len2D();
            if (D < 4.f || D > 22.f || Spot.X * Dir > W.GetTacticalState().Team[P.Team].Line + .3f) continue;
            const float Gain = Threat(Spot, Dir) - Current;
            if (Gain <= .015f) continue;
            const float Clear = Lane(W, P.Team, C.Target, Spot, D / 15.f, .12f, false);
            // A marginal lane is not an exit worth turning into before the ball arrives.
            if (Clear < .55f) continue;
            float Score = Unit(Gain * 5.f + .13f) * Clear;
            if (DeepPress)
            {
                const float Room = Space(W, P.Team, Spot, .38f);
                if (Room < 1.65f || Spot.X * Dir < C.Target.X * Dir + 2.f) continue;
                const Vec3 In = (C.Target - P.Pos).Norm2D();
                const float Turn = Vec3::Dot2D(In, (Spot - C.Target).Norm2D());
                Score *= Unit((Room - 1.f) / 3.f) * Unit(1.1f + Turn) * 2.4f;
            }
            if (Score > Best)
            {
                Best = Score;
                if (Outlet) *Outlet = I;
            }
        }
        return Best * (.05f + .10f * Ability(R.Profile.Vision));
    }

#include "SimCore/Receiving.inl"
#include "SimCore/Dribbling.inl"

    static FBallChoice Finish(const FSimMatchWorld& W, const FSimPlayer& P, float Dir, float Pressure, float Risk,
                              FDecisionCollector* Collector = nullptr, uint32_t* OutBestCid = nullptr, bool OnFoot = false)
    {
        const auto& A = P.Profile;
        FBallChoice C;
        if (OutBestCid) *OutBestCid = UINT32_MAX;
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
        const float Rating = LerpF(A.Finishing, A.LongShot, Long);
        const float Quality = W.HistoricalReplay() ? Ability(Rating) : TechniqueLevel(Rating);
        const float Front = Unit(Opening / (2.f * std::atan2(GoalHalfY, D)));
        const float AbilityToWait = (1.f - Pressure) * Unit((D - 14.f) / 7.f) *
                                    Unit((Space(W, P.Team, Spot + Vec3(Dir * 3.f, 0, 0), .35f) - 1.4f) / 4.4f);
        const bool WeighTouch = OnFoot && !W.HistoricalReplay() && D > 6.f;
        const float SpaceAhead = WeighTouch && D > 12.f ? NextTouchRoom(W, P, Dir) : 0.f;
        for (float Y : {-2.72f, 2.72f, -1.32f, 1.32f, 0.f})
        {
            const Vec3 Goal(PitchHalfX * Dir, Y * Dir, 0);
            const Vec3 Ray = (Goal - Spot).Norm2D();
            const float Clear = Lane(W, P.Team, Spot, Goal, D / Speed, .21f, false, true);
            const float Along = std::max(0.f, (Keeper.Pos.X - Spot.X) * Dir);
            const float KeeperY = Keeper.Pos.Y + Keeper.Vel.Y * std::min(.25f, Along / Speed);
            const float Offset = std::fabs(Spot.Y + (Goal.Y - Spot.Y) * Unit(Along / DX) - KeeperY);
            float Room = Keeper.Unavailable() ? 1.f : Unit((Offset - .35f) / 2.6f);
            // At an acute angle, a large difference in Y at the keeper's X
            // can still mean that the ball passes right by his boots.
            const float Tight = OnFoot && !W.HistoricalReplay() && !Keeper.Unavailable() && Along > 0
                ? Unit((std::fabs(Spot.Y) - DX + 1.f) / 6.f) * Unit((17.f - D) / 7.f) : 0.f;
            if (Tight > 0.f)
            {
                const Vec3 ToKeeper = Keeper.Pos - Spot;
                const float Depth = Vec3::Dot2D(ToKeeper, Ray);
                if (Depth > 0 && Depth < (Goal - Spot).Len2D())
                {
                    const Vec3 Closing = ToKeeper + Keeper.Vel * std::min(.20f, Depth / Speed);
                    const float Distance = (Closing - Ray * Vec3::Dot2D(Closing, Ray)).Len2D();
                    Room = LerpF(Room, Unit((Distance - .53f) / 1.72f), Tight);
                }
            }
            const float GoalBias = (A.RoleDetail == ERoleDetail::BoxFinisher ? (D < 14.f ? .16f : -.04f)
                                                                             : (A.RoleCode == 1 ? .064f : 0.f)) +
                                   (A.Traits.PowerShot ? .10f * Long : 0.f);
            float Score = .34f + .35f * GoodAngle + .39f * Unit((28.f - D) / 17.f) + .15f * Quality + .13f * Room +
                          .11f * Pressure + .055f * Risk + GoalBias - .55f * (1.f - Clear) -
                          .14f * Unit((.42f - Clear) / .42f) - .10f * Unit(.55f - Facing(P, Ray)) -
                          .13f * Unit((std::fabs(Spot.Y) - 8.f) / 8.f);
            if (D < 7.f && std::fabs(Spot.Y) < 4.f) Score += .22f;
            if (D > 20.f) Score -= (.12f - .08f * Quality) * Unit((D - 20.f) / 6.f);
            float WaitForBetterRange = 0.f;
            if (!W.HistoricalReplay())
            {
                const float GoalDepth = PitchHalfX - Keeper.Pos.X * Dir;
                const bool Vacant = Keeper.Unavailable() || GoalDepth > DX + .35f;
                const float Sweet = Unit((1.f - std::fabs(Y) / GoalHalfY) * 1.6f);
                const float Far = Spot.Y * Goal.Y < 0.f ? 1.f : 0.f;
                const float Weak = Unit((Ray.Y * Dir * (A.LeftFoot ? -1.f : 1.f) - .36f) * 1.7f);
                const float Specialist = .14f * A.bHasLongShot + .10f * A.bHasCurveShot;
                const float RangeCost = (.20f - .12f * Quality - .06f * Risk - .19f * Specialist) *
                                        Unit((D - 16.f) / 7.f);
                Score -= .21f * (1.f - Front) + .06f * Weak * (1.f - Quality) +
                         (.10f + .09f * (1.f - Quality)) * Unit((.68f - Clear) * 2.45f);
                if (Vacant)
                    Score += (.32f + .12f * Sweet) * Clear;
                else
                    Score += .035f * Far * Room - RangeCost - .12f * AbilityToWait -
                             .075f * (1.f - Room) * Unit((D - 12.f) / 8.f);
                if (!Vacant && WeighTouch)
                {
                    WaitForBetterRange = ShotPatience(P, D, Front, Clear, Pressure, Risk, SpaceAhead);
                    Score -= WaitForBetterRange + .19f * Tight * (1.f - Room) * (.46f + .54f * Quality);
                }
                Score += .068f * Unit((15.5f - D) / 5.f) * Clear;
            }
            const float ShotPower = ClampF(.31f + .023f * D + .08f * Long, .4f, .96f);
            Vec3 ShotTarget = Goal;
            ShotTarget.Z = LerpF(Room > .7f ? .48f : 1.16f, 1.52f, Long);
            if (!W.HistoricalReplay() && D < 17.f && Clear > .58f && Room > .38f)
                ShotTarget.Z = .32f + .38f * (1.f - Room) + .13f * Pressure;
            uint32_t ShotCid = UINT32_MAX;
            if (Collector && Collector->bActive)
            {
                FPolicyCandidateView Cand;
                Cand.Action = EChoice::Shoot;
                Cand.Receiver = -1;
                Cand.Target = ShotTarget;
                Cand.Power = ShotPower;
                Cand.Safety = Clear;
                Cand.LegacyScore = Score;
                Cand.TravelSec = D / Speed;
                Cand.LaneOpen = Clear;
                Cand.bLegal = true;
                ShotCid = Collector->Add(Cand);
            }
            if (Score > C.Score)
            {
                C = {EChoice::Shoot, -1, ShotTarget, Score, Clear, ShotPower};
                if (OutBestCid) *OutBestCid = ShotCid;
                // Only try to lift it if the keeper has left his line, closes
                // the low angle, and no covering defender can retreat in time.
                if (!Keeper.Unavailable() && DX - Along > 6.f && Along > 3.f && Along < 10.f &&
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
                        // With a clear arc over a keeper already off the line
                        // the window closes as we advance. The range penalty
                        // applies to a flat drive, not this checked lob.
                        C.Score += WaitForBetterRange + .12f * Quality;
                        if (Collector && Collector->bActive)
                        {
                            FPolicyCandidateView ChipCand;
                            ChipCand.Action = EChoice::Shoot;
                            ChipCand.Receiver = -1;
                            ChipCand.Target = Lift;
                            ChipCand.Power = ShotPower;
                            ChipCand.Safety = Clear;
                            ChipCand.LegacyScore = C.Score;
                            ChipCand.TravelSec = Hang;
                            ChipCand.LaneOpen = Clear;
                            ChipCand.bChip = true;
                            ChipCand.bLegal = true;
                            const uint32_t ChipCid = Collector->Add(ChipCand);
                            if (OutBestCid) *OutBestCid = ChipCid;
                        }
                    }
                }
            }
        }
        return C;
    }

    // The jump contest determines who can reach the ball. The winner's
    // direction, pressure and outlets determine what to do with it.
    static FBallChoice Header(const FSimMatchWorld& W, const FSimPlayer& P, bool Duel, float Line,
                              FDecisionCollector* Collector = nullptr, uint32_t* OutBestCid = nullptr,
                              float* OutNearest = nullptr, float* OutPressure = nullptr, int Outjumped = -1)
    {
        const float Dir = P.Team ? -float(W.HomeAttackDir) : float(W.HomeAttackDir);
        const Vec3 Spot = W.Ball.Pos;
        const float X = Spot.X * Dir;
        const auto& A = P.Profile;
        const float Accuracy = Ability(A.Heading);
        const bool Danger = X < -31.f && std::fabs(Spot.Y) < 19.f;
        const float Nearest = Space(W, P.Team, Spot, .05f);
        const float Pressure = Unit((3.7f - Nearest) * .33f);
        if (OutNearest) *OutNearest = Nearest;
        if (OutPressure) *OutPressure = Pressure;
        const auto& Plan = W.GetTacticalState().Team[P.Team];
        Vec3 Out =
            Inside(Spot + Vec3(Dir * (13.f + 7.f * Accuracy), Sign(Spot.Y) * (Danger ? 12.f : 5.f), 0), .4f);
        Out.Z = .38f;
        FBallChoice Pick{EChoice::Clear, -1,  Out, .17f + .34f * Danger + .17f * Pressure + .12f * Duel,
                         .36f,           .86f};
        uint32_t PickCid = UINT32_MAX;
        if (Collector && Collector->bActive)
        {
            FPolicyCandidateView Cand;
            Cand.Action = Pick.Action;
            Cand.Receiver = -1;
            Cand.Target = Pick.Target;
            Cand.Power = Pick.Power;
            Cand.Safety = Pick.Safety;
            Cand.LegacyScore = Pick.Score;
            Cand.bIsEmergencyFallback = true;
            Cand.bLegal = true;
            PickCid = Collector->Add(Cand);
        }
        if (!Duel && !W.HistoricalReplay())
        {
            const auto Cushion = HeadToStride(W, P, Dir, Nearest);
            if (Cushion.Score > Pick.Score)
            {
                Pick = Cushion;
                if (Collector && Collector->bActive)
                {
                    FPolicyCandidateView Cand;
                    Cand.Action = Pick.Action;
                    Cand.Receiver = -1;
                    Cand.Target = Pick.Target;
                    Cand.Power = Pick.Power;
                    Cand.Safety = Pick.Safety;
                    Cand.LegacyScore = Pick.Score;
                    Cand.TravelSec = .57f;
                    Cand.bLegal = true;
                    PickCid = Collector->Add(Cand);
                }
            }
        }
        const float Distance = (Spot - Vec3(PitchHalfX * Dir, 0, 0)).Len2D();
        if (Distance < 13.8f + 4.4f * Accuracy && X < PitchHalfX - .3f)
        {
            auto Shot = Finish(W, P, Dir, Pressure, Plan.Risk);
            if (Shot.Action == EChoice::Shoot)
            {
                Shot.Score += .20f * Accuracy - .30f * Unit((Distance - 7.f) / 9.f) -
                              .36f * Unit((std::fabs(Spot.Y) - 3.f) / 8.f);
                Shot.Target.Z = .78f;
                uint32_t ShotCid = UINT32_MAX;
                if (Collector && Collector->bActive)
                {
                    FPolicyCandidateView Cand;
                    Cand.Action = Shot.Action;
                    Cand.Receiver = -1;
                    Cand.Target = Shot.Target;
                    Cand.Power = Shot.Power;
                    Cand.Safety = Shot.Safety;
                    Cand.LegacyScore = Shot.Score;
                    Cand.bChip = Shot.Chip;
                    Cand.bLegal = true;
                    ShotCid = Collector->Add(Cand);
                }
                if (Shot.Score > Pick.Score) { Pick = Shot; PickCid = ShotCid; }
            }
        }
        for (int I = 11 * P.Team + 1; I < 11 * P.Team + 11; ++I)
        {
            const auto& M = W.Players[I];
            if (I == P.Index || M.Unavailable() || M.StunTimer > .22f || M.Pos.X * Dir > Line + .001f)
            {
                if (Collector && Collector->bActive && I != P.Index && !M.Unavailable() && M.StunTimer <= .22f)
                    Collector->RecordReject(ERuleRejectCode::Offside);
                continue;
            }
            const float D = (M.Pos - Spot).Len2D();
            if (D < 2.f || D > 12.f + 6.f * Accuracy)
            {
                if (Collector && Collector->bActive) Collector->RecordReject(ERuleRejectCode::Range);
                continue;
            }
            float T = ClampF(D / 11.5f, .38f, 1.35f);
            Vec3 At = Inside(M.Pos + M.Vel * (.54f * T));
            At.Z = .39f;
            const bool KnockDown = !W.HistoricalReplay() && X > 12.f && W.Ball.LastTouchTeam == P.Team &&
                                   W.GetTacticalState().Control.Kind != EBallSituation::Shot;
            if (KnockDown) T = ClampF((At - Spot).Len2D() / 11.5f, .26f, 1.45f);
            const float Gain = (At.X - Spot.X) * Dir;
            if (Danger && (Gain < 3.f || std::fabs(At.Y) < 9.f))
            {
                if (Collector && Collector->bActive) Collector->RecordReject(ERuleRejectCode::FilterOrBounds);
                continue;
            }
            const float Clear = KnockDown ? HeadLane(W, P.Team, At, T, Duel ? Outjumped : -1)
                                          : Lane(W, P.Team, Spot, At, T, 0, false);
            const float Room = Unit((Space(W, P.Team, At, .32f) - 1.f) * .25f);
            if (Clear < .36f || Room < .12f)
            {
                if (Collector && Collector->bActive) Collector->RecordReject(ERuleRejectCode::FilterOrBounds);
                continue;
            }
            const float Score = .22f + .38f * Clear + .20f * Room - .034f * std::fabs(D - 7.f) +
                                (.013f + .007f * Plan.Direct) * Gain +
                                .48f * (Threat(At, Dir) - Threat(Spot, Dir)) + .09f * (Plan.Second == I) -
                                .17f * Danger + .10f * Ability(A.Vision);
            uint32_t LayCid = UINT32_MAX;
            if (Collector && Collector->bActive)
            {
                FPolicyCandidateView Cand;
                Cand.Action = EChoice::Layoff;
                Cand.Receiver = I;
                Cand.Target = At;
                Cand.Power = .42f;
                Cand.Safety = Clear;
                Cand.LegacyScore = Score;
                Cand.TravelSec = T;
                Cand.LaneOpen = Clear;
                Cand.bLegal = true;
                LayCid = Collector->Add(Cand);
            }
            if (Score > Pick.Score) { Pick = {EChoice::Layoff, I, At, Score, Clear, .42f}; PickCid = LayCid; }
        }
        if (OutBestCid) *OutBestCid = PickCid;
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
    if (Claim.ClosingOnly || Claim.Player != Plan.Receiver || AvoidOffside(Plan.Receiver)) return;
    const auto& P = Players[Claim.Player];
    if (P.Unavailable() || P.Profile.bIsGK || (Claim.High && Claim.ContactSec < .32f)) return;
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
    if (!HistoricalReplay())
    {
        if (Plan.Outlet >= 0 && Claim.Point.X * Dir > -26.f)
        {
            const auto& M=Players[Plan.Outlet];
            const Vec3 Ray=M.Pos-P.Pos;
            if (!LocateOutlet(*this,P,M,Facing(P,Ray.Norm2D()),Ray.Len2D(),Awareness(P)).CanLocate)
                Plan.Outlet = -1;
        }
        Plan.Opening = OpenBody(*this, P, Claim.Point, Claim.ContactSec, Dir, Plan.Outlet);
        return;
    }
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
    const uint32_t RngBefore = RngState;
    const bool bCollect = Config.bTraceDecisions || ActivePolicyMode != EPolicyMode::Off;
    const EDecisionContext DecisionCtx = (Restart != ESetPieceType::None) ? EDecisionContext::Restart
        : P.Profile.bIsGK ? EDecisionContext::Keeper : EDecisionContext::OpenPlay;
    const auto& A = P.Profile;
    const auto& Plan = AI.Team[P.Team];
    const auto Style = Config.Tactics[P.Team].Style;
    const float Dir = P.Team ? -float(HomeAttackDir) : float(HomeAttackDir);
    FDecisionCollector Collector;
    Collector.Reset(bCollect, Dir, P.Team);
    const float X = P.Pos.X * Dir, Y = P.Pos.Y * Dir;
    const float Nearest = Space(*this, P.Team, Ball.Pos, .11f);
    const float Threatened =
        AI.Control.Holder == P.Index && AI.Control.Contested ? Unit(1.f - AI.Control.Share(P.Team)) : 0.f;
    const float Pressure = Unit((5.3f - Nearest) / 4.6f + .34f * Threatened);
    const float Read = !HistoricalReplay() && X > -12.f ? Awareness(P) :
                       Unit((.65f * Ability(A.Vision) + .35f * Ability(A.Positioning)) * A.ProficiencyMul *
                            (.77f + .0023f * P.Stamina));
    const bool Open = Restart == ESetPieceType::None && !A.bIsGK;
    const bool Counter = Plan.Phase == ETeamPhase::Counter;
    const bool Short = Style == EPlayStyle::Possession;
    const bool Direct = Style == EPlayStyle::LongBall;
    const float Line = OffsideLine(P.Team);
    const float Risk = Plan.Risk;
    const float Recycle = Unit(float(Plan.Recycles) / 3.f);
    const float StartValue = Threat(P.Pos, Dir);
    const bool Develop = !HistoricalReplay() && Open && X > -12.f;
    const float Variance = Diff.DecisionTemp * (.42f - .22f * Read);
    const float RangeToGoal = std::hypot(PitchHalfX - X, Y);
    const float RunTime = AI.Owner == P.Index ? AI.OnBall : 0.f;
    const float Hold = Unit((RunTime - .5f) / 1.6f);
    const bool Exempt = Restart == ESetPieceType::GoalKick || Restart == ESetPieceType::ThrowIn ||
                        Restart == ESetPieceType::CornerKick;
    FBallChoice Best;
    uint32_t BestCid = UINT32_MAX;
    const bool bDirectFreeKick = Config.bEnableDirectFreeKick && !HistoricalReplay() &&
        Restart == ESetPieceType::FreeKick && !Ref.Indirect && !bIsPenaltyKick && !A.bIsGK &&
        (Ball.Pos - Vec3(PitchHalfX*Dir,0,0)).Len2D() <= 32.f;
    if (bDirectFreeKick)
        Best = DirectAttempt(P, Dir, Collector, BestCid);
    else if (Open)
        Best = Finish(*this, P, Dir, Pressure, Risk, bCollect ? &Collector : nullptr, &BestCid, true);
    const bool DeepExit = BuildoutReview >= 3 && Open && X < -31.f && Nearest < 3.75f;
    const bool Link = BuildoutReview >= 4 && Open && X < -12.f && Plan.LastReceiver == P.Index &&
                      Plan.CombinationLeft > 2.4f && Plan.LastPasser >= 0 && !DeepExit &&
                      !Players[Plan.LastPasser].Profile.bIsGK && Players[Plan.LastPasser].Pos.X * Dir < -29.f &&
                      Space(*this, P.Team, Players[Plan.LastPasser].Pos, .1f) < 5.f;
    const bool FromKeeper = Open && Plan.LastReceiver==P.Index && Plan.CombinationLeft>1.85f &&
                            Plan.LastPasser>=0 && Players[Plan.LastPasser].Profile.bIsGK;
    const bool Outlet = !HistoricalReplay() && Config.bEnableKeeperSafeExit && X < -26.f &&
                        ((Restart == ESetPieceType::None && (A.bIsGK || FromKeeper)) ||
                         (Restart == ESetPieceType::GoalKick && A.bIsGK));
    const float Skill = (DeepExit || Link) ? BuildSkill(P) : 0.f;
    FBallChoice Relief;
    uint32_t ReliefCid = UINT32_MAX;
    // Keep the best three distinct receivers for a bounded second look.
    std::array<FBallChoice, 3> Options{};
    std::array<uint32_t, 3> OptionCids{UINT32_MAX, UINT32_MAX, UINT32_MAX};
    for (int I = 11 * P.Team; I < 11 * P.Team + 11; ++I)
    {
        const auto& M = Players[I];
        if (I == P.Index || M.Unavailable() || M.StunTimer > .35f) continue;
        const auto& B = M.Profile;
        const Vec3 Delta = M.Pos - Ball.Pos;
        const float D = Delta.Len2D();
        if (D < 2.7f || D > 55.f) { Collector.RecordReject(ERuleRejectCode::Range); continue; }
        if (B.bIsGK && X > -10.f) { Collector.RecordReject(ERuleRejectCode::KeeperBackpass); continue; }
        const float FaceOfPass = Facing(P, Delta.Norm2D());
        const float View = Unit((.42f - FaceOfPass) * .56f);
        const auto Seen = !HistoricalReplay() && Open && X > -26.f && !B.bIsGK ?
            LocateOutlet(*this, P, M, FaceOfPass, D, Read) : FKnownOutlet{};
        if (!Seen.CanLocate)
        {
            Collector.RecordReject(ERuleRejectCode::FilterOrBounds);
            continue;
        }
        if (Open && D > 25.f + 30.f * Read + 7.f * (A.Traits.LongBall || Direct) - 10.f * View)
        {
            Collector.RecordReject(ERuleRejectCode::Range);
            continue;
        }
        const bool Returning = Develop && M.Pos.X * Dir > Line && M.Pos.X * Dir < Line + 2.1f &&
                               M.Vel.X * Dir < -.8f && Read > .36f;
        const bool ScannedRun = Develop && Plan.SawLine && !Returning && !B.bIsGK &&
            WorldStep() - Plan.ScanAt < 20u && Line > 2.f && M.Pos.X * Dir > Line - 6.f &&
            M.Pos.X * Dir < Line + 1.25f && Delta.X * Dir > 2.f;
        if (!Exempt && !Returning && !ScannedRun && M.Pos.X * Dir > Line + .001f) { Collector.RecordReject(ERuleRejectCode::Offside); continue; }
        const float Advance = Delta.X * Dir;
        const bool Switch = std::fabs(Delta.Y) > 23.f && P.Pos.Y * M.Pos.Y < 0 && std::fabs(P.Pos.Y) > 8;
        const bool Delivery = !HistoricalReplay() && Config.bEnableDirectFreeKick &&
                              Restart == ESetPieceType::FreeKick && X > 14.f && M.Pos.X * Dir > 37.f &&
                              std::fabs(M.Pos.Y) < 12.f;
        const bool Box = Delivery || (std::fabs(Y) > 12.f && X > 21.f && M.Pos.X * Dir > 30.f &&
                                      std::fabs(M.Pos.Y) < 13.f);
        const bool ShortBox = Develop && X > 21.f && D < 23.f && !B.bIsGK && InFinalLane(M.Pos, Dir);
        const bool Drop = ShortBox && X > 38.f && std::fabs(Y) > std::fabs(M.Pos.Y) + 3.f &&
                          Advance < -.65f && Advance > -11.f && std::fabs(M.Pos.Y) < 11.f;
        const bool Cut = Drop || (Box && X > 36.f && Advance < 1.f && std::fabs(M.Pos.Y) < 10.f);
        const auto Job = AI.Orders[I].Job;
        const bool Sprint = Job == ETask::RunBehind || Job == ETask::GiveAndGo || Job == ETask::Overlap ||
                            Job == ETask::Underlap || M.Vel.X * Dir > 2.6f;
        const bool Burst = Develop && Sprint && !Box && !Switch && !Cut && !Holding(M) &&
                           M.Pos.X*Dir>Line-7.8f && Advance>6.f && D>=12.f && D<=31.f &&
                           (Plan.Sprinter==I || Job==ETask::RunBehind || M.Vel.X*Dir>3.f);
        const float Talent = Ability(B.Positioning);
        FBallChoice ForMate;
        uint32_t ForMateCid = UINT32_MAX;
        for (int Variant = 0; Variant < 3; ++Variant)
        {
            const bool Lead = Variant == 1;
            const bool Lob = Variant == 2;
            const bool Slip = ShortBox && !Cut && BoxRun(Job) && Advance > -1.f && X < 42.f &&
                              M.Pos.X * Dir < 45.5f && M.Vel.X * Dir > .65f && !Holding(M) && D > 4.2f;
            Vec3 Meeting{};
            const bool SweptPass = Lead && ShortBox && !Slip && MeetAcross(*this, P, M, Job, Dir, D, Read, Meeting);
            if (Lead && !Slip && !SweptPass && (B.bIsGK || !Sprint || Advance < -3.f || Holding(M) || X > 36.f || M.Pos.X * Dir > 43 ||
                         D > 30 || D < 5 || Cut))
            {
                Collector.RecordReject(ERuleRejectCode::FilterOrBounds);
                continue;
            }
            if (Lob && (B.bIsGK || D < (Box ? 10.f : Burst ? 12.f : 17.f) || Cut || Restart == ESetPieceType::ThrowIn))
            {
                Collector.RecordReject(ERuleRejectCode::FilterOrBounds);
                continue;
            }
            if (!Lob && D > 31.f) { Collector.RecordReject(ERuleRejectCode::Range); continue; }
            if (Restart == ESetPieceType::ThrowIn && D > 21.f) { Collector.RecordReject(ERuleRejectCode::Range); continue; }
            if (Restart == ESetPieceType::KickOff && (Advance > -.4f || D > 19 || Lob || Lead))
            {
                Collector.RecordReject(ERuleRejectCode::FilterOrBounds);
                continue;
            }
            FBallChoice C;
            C.Action = Lob    ? (Box      ? EChoice::Cross
                                 : Switch ? EChoice::Switch
                                          : EChoice::Loft)
                       : SweptPass && (Meeting.X * Dir < X - .65f) ? EChoice::Cutback
                       : Lead ? EChoice::Through
                       : Cut  ? EChoice::Cutback
                       : (Advance < -1.5f || (I == Plan.LastPasser && Plan.LastReceiver == P.Index))
                           ? EChoice::Layoff
                           : EChoice::Pass;
            C.Receiver = I;
            C.Power = ClampF(.28f + .22f * Plan.Tempo + .008f * D + .07f * Lead + .06f * Pressure, .36f, .91f);
            float Prep = A.bIsGK && Ball.Pos.Z > .65f ? .50f : Lob ? .30f : .17f;
            if (Develop || Outlet)
                Prep = StrikeDelay(P, Ball, Lob ? 2 : 1, Delta.Norm2D()) * SimFixedDt;
            const Vec3 Move = M.Vel * ClampF(D * .018f + .16f, .2f, .72f);
            Vec3 Target = M.Pos + Move;
            const bool Diagonal = !HistoricalReplay() && C.Action == EChoice::Switch && Open && X > -31.f;
            FSwitchOption WideBall;
            FOverLine Deep;
            const bool Throw = !HistoricalReplay() && Restart == ESetPieceType::ThrowIn;
            const bool HighThrow = Throw && D > 10.f && Advance > 3.f &&
                ((Direct && B.Heading > 52.f) || (D > 15.f && B.Strength > 74.f));
            if (Throw)
            {
                // A short restart is delivered in front of the receiving
                // foot, away from a marker. A target player can contest a
                // longer throw down the line and lay it off with the head.
                Vec3 FreeSide{};
                for (int J = (1 - P.Team) * 11 + 1; J < (2 - P.Team) * 11; ++J)
                {
                    const auto& Marker = Players[J];
                    if (Marker.Unavailable()) continue;
                    const Vec3 Out = M.Pos - Marker.Pos;
                    FreeSide += Out.Norm2D() * Unit((4.f - Out.Len2D()) / 3.f);
                }
                const Vec3 Run = M.Vel * ClampF(.30f+.009f*D,.30f,.49f);
                Target = M.Pos + Run + FreeSide.Norm2D() * (HighThrow ? .22f : .55f);
                Prep = 0.f;
            }
            else if (Burst && Lob)
            {
                Deep=OverLine(*this,P,M,Dir,Prep,C.Power,Line,AI.Orders[I].Target);
                if(Deep.Opening>0.f)Target=Deep.Target;
                else if(D<17.f){
                    Collector.RecordReject(ERuleRejectCode::Range);
                    continue;
                }
            }
            else if (Diagonal)
            {
                WideBall = SwitchTarget(*this, P, M, Prep, Dir, C.Power);
                Target = WideBall.Aim;
            }
            else if (Delivery && Lob)
            {
                Target += Vec3(Dir * 1.25f, -.95f * Sign(M.Pos.Y), 0);
            }
            else if (SweptPass)
            {
                Target = Meeting;
            }
            else if (ShortBox && !Lob && BoxRun(Job) && (!Lead || (Slip && (X > 36.f || D < 8.f))))
            {
                // Meet a short ball in stride. A lead variant aims just off
                // the runner's shoulder, not several metres through the keeper.
                const Vec3 GapToRun = AI.Orders[I].Target - M.Pos;
                const float LeadTime = ClampF(Prep + D * .034f, .23f, .75f);
                Target = M.Pos + M.Vel * (LeadTime * (Lead ? .88f : .50f));
                if (Lead && GapToRun.Len2D() > .3f)
                    Target += GapToRun.Norm2D() * std::min(1.16f, .55f * GapToRun.Len2D());
                Target.X = Dir * std::min(49.5f, Target.X * Dir);
            }
            else if (Lead && Develop)
                Target = LeadRunner(*this, P, M, AI.Orders[I].Target, Prep, Dir, Talent, C.Power, Line);
            else if (Lead)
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
            float Window = Line + .10f;
            float OnKick = M.Pos.X * Dir + std::max(0.f, M.Vel.X * Dir) * Prep;
            if (Develop && Line - M.Pos.X * Dir < 6.f)
            {
                Prep = StrikeDelay(P, Ball, Lob ? 2 : 1, (Target - Ball.Pos).Norm2D()) * SimFixedDt;
                if (ScannedRun)
                {
                    Window = ReadRunGap(*this, M, Plan, Dir, Prep, Read, Pressure, View);
                    OnKick = -.08f * (1.f - Read);
                }
                else
                {
                    Window = KickLine(*this,M,Line,Dir,Prep,Read) + (Returning ? -.095f : .18f * (1.f-Read));
                    OnKick = RunAtKick(M,Dir,Prep);
                }
            }
            if (!Exempt && OnKick > Window)
            {
                Collector.RecordReject(ERuleRejectCode::Offside);
                continue;
            }
            C.Target = Inside(Target, 1.18f);
            if (Throw) C.Target.Z = HighThrow ? 1.70f : .20f;
            const float Distance = (C.Target - Ball.Pos).Len2D();
            if (Distance < 2.35f || (Lob && Distance > 53.f) || (!Lob && Distance > 33.f))
            {
                Collector.RecordReject(ERuleRejectCode::Range);
                continue;
            }
            const float Time = Throw ? SetPlay::ThrowTime(Distance, C.Target.Z, A.Strength) : Travel(*this, P, C);
            const float ETA = Arrival(M, C.Target);
            if (ETA > Time + Prep + .26f) { Collector.RecordReject(ERuleRejectCode::Eta); continue; }
            const float LaneOpen = Lane(*this, P.Team, Ball.Pos, C.Target, Time, Prep, Lob);
            if (SweptPass && LaneOpen < .42f)
            {
                Collector.RecordReject(ERuleRejectCode::FilterOrBounds);
                continue;
            }
            if (A.bIsGK && !Lob && X < -30.f)
            {
                // A save in hand can wait for a clear ground lane. Behind
                // the back line a failed square pass is almost an open goal.
                if (LaneOpen < .76f || C.Target.X * Dir < X - 2.f ||
                    (C.Target.X * Dir < -36.f && std::fabs(C.Target.Y) < 6.f))
                {
                    Collector.RecordReject(ERuleRejectCode::KeeperBackpass);
                    continue;
                }
            }
            const float Gap = Space(*this, P.Team, C.Target, ClampF(Time * .50f, .14f, .52f));
            float Defender = 100;
            for (int J = (1 - P.Team) * 11; J < (2 - P.Team) * 11; ++J)
            {
                const auto& O = Players[J];
                if (O.Unavailable()) continue;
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
            const float Technique = Develop ? TechniqueLevel(C.Action == EChoice::Cross ? A.Crossing :
                Lob ? A.LongPass : Lead ? A.ThroughPass : A.ShortPass) :
                                        Ability(C.Action == EChoice::Cross ? A.Crossing
                                            : Lob                      ? A.LongPass
                                            : Lead                     ? A.ThroughPass
                                                                       : A.ShortPass);
            C.Safety = Unit((.34f + .66f * LaneOpen) * (.32f + .68f * std::max(Control, Contest)) -
                            .07f * Unit((Distance - 10.f) / 20.f) * (1.f - Technique));
            if (Deep.Opening>0.f)
                C.Safety = std::min(C.Safety, .36f+.49f*Deep.Access);
            if (Diagonal)
                C.Safety *= .49f + .35f * WideBall.Room + .16f * WideBall.Access;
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
            if (Seen.Blind > 0)
                Score += Seen.Value(Read, D, Pressure, Lead || Lob);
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
                if (Develop && !Lob && (ShortBox || (X > 19.f && InFinalLane(C.Target, Dir))))
                    Score += FinalPass(P, M, C, Dir, Read, Gap, Margin, Pressure, LaneOpen, Free);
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
                    if (O.Unavailable() || Ahead < .4f || Ahead > Gain - .4f) continue;
                    const float Offset = O.Pos.Y - LerpF(Ball.Pos.Y, C.Target.Y, Ahead / Gain);
                    Passed += std::fabs(Offset) < 8.5f;
                }
                const float Exit = Unit((Gap - 1.3f) / 4.6f) * C.Safety;
                Score += (.083f + .06f * Recycle) * Exit * std::min(2, Passed);
                if (Job == ETask::BetweenLines) Score += .105f * Exit * Read;
            }
            if (B.bIsGK) Score -= .18f - .13f * Pressure;
            if (!HistoricalReplay() && Plan.Extra>0 && Open && !B.bIsGK && X>-22.f && Gain>-4.f)
            {
                // Find the spare player, usually outside a narrowed block.
                // Width alone never beats a marker or an unsafe lane.
                const float FreeMate = Unit((Gap-3.f)/5.f)*Unit((Margin+.06f)/.52f);
                const float Stretch = Unit((std::fabs(C.Target.Y)-9.f)/12.f);
                Score += (.04f+.06f*Stretch)*FreeMate*C.Safety*Read;
            }
            if (Lead) Score += .100f * Talent + .056f * Counter + .056f * Read - .145f;
            if (Develop && Lead)
            {
                const float Behind = Unit((C.Target.X * Dir - Line + .3f) / 3.5f);
                const float Release = Unit((Gain - 2.f) / 7.f) * Unit((Gap - 1.25f) / 3.25f);
                const float Know = .43f * Read + .30f * Talent + .27f * TechniqueLevel(A.ThroughPass);
                const float Seam = Unit((C.Target.X * Dir - Line + 6.f) / 6.f);
                const bool Breaking = Job == ETask::RunBehind || Job == ETask::GiveAndGo ||
                                      Job == ETask::Overlap || Job == ETask::Underlap;
                Score += (.032f + .265f * Behind + .064f * Counter + .042f * Breaking) *
                         Know * Release * C.Safety;
                Score -= .115f * Unit((.52f - C.Safety) / .40f) +
                         .065f * (1.f - Seam) * (Breaking ? .34f : 1.f) * (Short ? 1.22f : .88f);
            }
            if (Deep.Opening>0.f)
                Score += (.14f+.14f*Plan.Direct+.08f*Counter+.18f*Read+.07f*A.Traits.LongBall) *
                         Deep.Opening * (.55f+.45f*Technique)*C.Safety;
            if (Burst && Plan.Sprinter==I && (Lead || Deep.Opening>0.f))
                Score += .21f*Read*Unit((C.Target.X*Dir-Line)/3.f)*Unit((Margin+.22f)/.5f)*C.Safety;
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
            if (Delivery && Lob)
                Score += .12f * AirPower + .09f * Ability(A.Crossing) - .12f * Unit((10.f - Distance) / 4.f);
            if (Throw)
            {
                const float DuelGap = Space(*this,P.Team,M.Pos,.12f);
                const float Marked = Unit((2.4f-DuelGap)/1.45f);
                Score -= Marked * (.21f+.10f*Read) * (HighThrow ? .35f : 1.f);
                if (HighThrow) Score += .15f + .24f * TechniqueLevel(.56f * B.Heading + .44f * B.Strength);
                else Score += .115f * TechniqueLevel(B.FirstTouch) * Unit((13.f - D) / 7.f);
                if (X < -25.f && Gain < -3.f) Score -= .20f;
            }
            if (Diagonal)
            {
                // The cross-field pass is worthwhile when it escapes a
                // concentration of opponents. A spare patch of grass near
                // the touchline alone does not warrant 2 seconds in flight.
                int Drawn = 0;
                for (int J = (1-P.Team)*11 + 1; J < (2-P.Team)*11; ++J)
                {
                    const auto& Opp = Players[J];
                    if (Opp.Unavailable()) continue;
                    Drawn += Opp.Pos.Y * Sign(P.Pos.Y) > 5.f && (Opp.Pos - Ball.Pos).Len2D() < 16.f;
                }
                const float Shift = Unit(.31f * (Drawn - 1) + .45f * Pressure + .18f * Recycle);
                const float Advantage = WideBall.Room * WideBall.Access;
                const float Stretch = Unit((Distance - 32.f) / 17.f);
                Score += .109f * Read * Shift * Advantage -
                         .11f * (1.f - WideBall.Room) - .075f * (1.f - Shift) -
                         .08f * Stretch * (1.28f - .51f * Technique);
                // An unmarked receiver who can advance past the pressure
                // is worth the flight even when only one marker has jumped.
                const float Escape = Unit((Gap - 6.f)/8.f) * Unit((Gain - 2.f)/10.f);
                Score += .145f * Pressure * Read * Escape * Advantage * C.Safety;
                if (Counter && Gain < 9.f) Score -= .08f;
            }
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
            // Recheck the actual channel. A tactical request cannot make a marked player safe.
            if (Open && CoachActive(P.Team) && !B.bIsGK && C.Safety > .74f && Margin > .02f && Gap > 2.5f)
            {
                const auto& Coach = Coaches[P.Team];
                if (Coach.Move == ECoachMove::Escape && X < -23.f && Y * Coach.Side > 0 && Gain > 1.f &&
                    LaunchBlock(*this,P.Team,C.Target,Prep) < .45f)
                {
                    const bool SwitchSide = C.Target.Y * Dir * Coach.Side < -4.f;
                    if ((SwitchSide || (!Lob && Distance < 16.f)) && LaneOpen > .78f && Margin > .09f)
                        Score += (.04f + .09f * Read) * (SwitchSide == Coach.Alternative ? 1.f : .55f);
                }
                if (Coach.Move == ECoachMove::Create && X > 14.f && Gain > 2.f &&
                    C.Target.X * Dir > 36.f && std::fabs(C.Target.Y) < 19.f &&
                    (MatchMinutes < 75.f || (P.Team ? AwayGoals <= HomeGoals : HomeGoals <= AwayGoals)))
                    Score += (.09f + .10f * Read) * C.Safety;
            }
            bool Release = false;
            if (Link && I != Plan.LastPasser && !B.bIsGK && !Lob && Gain > 2.f && Distance < 23.f &&
                C.Safety > .78f && Gap > 3.f && Margin > .05f && LaneOpen > .76f)
            {
                // Recheck the second leg after control, including a replacement
                // for a pre-scanned teammate who is now marked.
                const float Fit = ExitFit(Style, Gain, Distance, std::fabs(C.Target.Y));
                Score += (.08f + .18f * Skill + .08f * Fit) * C.Safety *
                         (1.f - LaunchBlock(*this, P.Team, C.Target, Prep)) * Unit((Gain + 1.f) / 8.f);
            }
            // The pressure can arrive during the wind-up, especially for
            // a square ball across the face of goal. Keep uncontested
            // returns to the keeper available.
            if (BuildoutReview >= 1 && Open && X < -27.f && C.Target.X * Dir < -32.f &&
                Gain < .5f && Nearest < 5.5f && !B.bIsGK)
            {
                const float InsideBox = Unit((16.f - std::fabs(C.Target.Y)) / 8.f);
                const float Across = Unit((std::fabs(Ball.Pos.Y - C.Target.Y) - 9.f) / 10.f);
                const float Retreat = Unit((-Gain - 2.f) / 4.f);
                const float Crowded = Unit((6.f - Gap) / 3.f);
                Score -= Unit((5.5f - Nearest) / 2.5f) * InsideBox *
                         (.28f * Across + .25f * Retreat * (.35f + Crowded));
            }
            if (BuildoutReview >= 1 && Open && X < -30.f && Nearest < 4.f)
            {
                const float Urgent = Unit((4.f - Nearest) / 2.4f);
                const float Block = LaunchBlock(*this, P.Team, C.Target, Prep);
                if (DeepExit && !B.bIsGK && !Lob)
                {
                    const float Fit = ExitFit(Style, Gain, Distance, std::fabs(C.Target.Y));
                    const float Pair = .65f * Skill + .35f * BuildSkill(M);
                    Release = GroundExit(Gain, Distance, std::fabs(C.Target.Y), LaneOpen, Gap, Margin,
                                         Block, C.Safety, Pair, Fit);
                    if (BuildoutReview >= 4 && Gain > 5.f && Gap > 3.f && Margin > .06f &&
                        LaneOpen > .74f && C.Safety > .8f && Block < .48f)
                        Score += Urgent * (.11f + .21f * Pair + .13f * Fit) * Unit((Gain - 4.f) / 6.f);
                }
                const float Trap = Unit((3.6f - Gap) / 2.6f - .4f * Margin);
                const float Central = Unit((18.f - std::fabs(C.Target.Y)) / 10.f);
                const float Back = Unit((2.f - Gain) / 5.f);
                // Retain a free recycling pass. Penalise an exposed square
                // ball across goal and a second touch facing a closed lane.
                Score -= Urgent * (.32f * Block + .17f * Trap +
                          Central * Back * (.07f + .50f * (1.f - LaneOpen) + .33f * Trap));
                if (Lob)
                    Score -= Urgent * (.035f + .12f * Block + .10f * Central * Unit((18.f - Gain) / 12.f));
                if (!B.bIsGK && Gain > 1.f)
                {
                    // A real route beyond the first line has value even
                    // when a closer lateral receiver is slightly freer.
                    const float Escape = Unit((Gain - 3.f) / 9.f);
                    const float Safe = C.Safety * Unit((Gap - 1.f) / 3.f) * (1.f - .72f * Block);
                    Score += Urgent * Safe * (Lob ? .13f * Escape : .04f + .19f * Escape);
                    if (Margin > .1f && C.Safety > .68f && Gain > 6.f)
                        Score += .10f * Urgent * Unit((LaneOpen - .5f) * 2.f) * (1.f - Trap);
                }
            }
            if (Outlet)
            {
                const auto Path = BuildLane(*this,P,C,Time,Prep,Dir);
                const float Central = Unit((16.f - std::fabs(C.Target.Y))/12.f);
                const float Behind = Unit((-C.Target.X*Dir - 25.f)/12.f);
                const float Exposure = Behind * (.60f + .40f * Central);
                const float Sight = A.bIsGK ? TechniqueLevel(.56f * A.GKAwareness + .44f * A.Vision) : Awareness(P);
                Score += (.46f + .54f * Sight) * (.14f * Path.Relief -
                    (.40f + .46f * Exposure) * Path.Block - (.22f + .23f * Exposure) * Path.Trap);
                if (A.bIsGK && (Path.Block > (Lob ? .76f : .82f) || (!Lob && Path.Trap > .86f && Exposure > .55f)))
                {
                    Collector.RecordReject(ERuleRejectCode::KeeperBackpass);
                    continue;
                }
            }
            if (A.bIsGK && !Lob && D < 23.f) Score += .15f - .17f * Direct;
            if (A.bIsGK && Config.bEnableKeeperSafeExit && !HistoricalReplay())
            {
                const float LossRisk4s = KeeperAttr::EstimateKeeperExitLossRisk4s(
                    P, Dir, C.Target, Lob, LaneOpen, Gap, Margin, Distance, Nearest);
                const bool bInDanger23m = std::fabs(C.Target.X - (-Dir * PitchHalfX)) <= 23.f;
                Score -= KeeperAttr::ComputeKeeperExitPenalty(
                    LossRisk4s, KeeperSafePassStreak[P.Team], Lob, bInDanger23m, Distance);
            }
            if (!Open && Restart == ESetPieceType::KickOff) Score += .12f * Unit(1.f - D / 19.f);
            C.Score = Score + RandRange(-Variance, Variance);
            uint32_t CandCid = UINT32_MAX;
            if (Collector.bActive)
            {
                FPolicyCandidateView Cand;
                Cand.Action = C.Action;
                Cand.Receiver = C.Receiver;
                Cand.Target = C.Target;
                Cand.Power = C.Power;
                Cand.Safety = C.Safety;
                Cand.LegacyScore = C.Score;
                Cand.TravelSec = Time;
                Cand.LaneOpen = LaneOpen;
                Cand.ReceiverGap = Gap;
                Cand.DefenderMargin = Margin;
                Cand.Variant = static_cast<uint8_t>(Variant);
                Cand.bLegal = true;
                CandCid = Collector.Add(Cand);
            }
            if (Release && C.Score > Relief.Score) { Relief = C; ReliefCid = CandCid; }
            if (C.Score > ForMate.Score) { ForMate = C; ForMateCid = CandCid; }
        }
        for (std::size_t OptIdx = 0; OptIdx < Options.size(); ++OptIdx)
        {
            if (ForMate.Score > Options[OptIdx].Score)
            {
                std::swap(Options[OptIdx], ForMate);
                std::swap(OptionCids[OptIdx], ForMateCid);
            }
        }
    }
    for (std::size_t OptIdx = 0; OptIdx < Options.size(); ++OptIdx)
    {
        auto C = Options[OptIdx];
        if (C.Receiver < 0) continue;
        if (Diff.ReactionSec < .31f && C.Safety > .46f)
        {
            float ContDelta = Read * C.Safety * Continuation(*this, P, C, Dir);
            if (BuildoutReview >= 4 && DeepExit && !C.Lofted() && C.Safety > .82f &&
                (C.Target.X - P.Pos.X) * Dir > 1.f && LaunchBlock(*this, P.Team, C.Target, .17f) < .4f)
                ContDelta *= 1.f + Skill + BuildSkill(Players[C.Receiver]);
            C.Score += ContDelta;
            if (auto* Entry = Collector.FindMutableById(OptionCids[OptIdx]))
            {
                Entry->LegacyScore += ContDelta;
                Entry->ContinuationDelta = ContDelta;
                Entry->bHasContinuation = true;
            }
        }
        if (C.Score > Best.Score) { Best = C; BestCid = OptionCids[OptIdx]; }
    }

    // Last minutes: an isolated defender and a keeper facing a high
    // block weigh the risk of another pass across their own goal. Use
    // the score and visible pressure, never the hidden referee target.
    bool ProtectBox=false;
    const bool GoalRestart=A.bIsGK && Restart==ESetPieceType::GoalKick;
    if (!HistoricalReplay() && Clock().Announced>=0 && (Restart==ESetPieceType::None || GoalRestart) &&
        X < -PitchHalfX/3.f && (Ball.OwnerIdx==P.Index || GoalRestart) && !Ref.Advantage() &&
        !Ref.DelayedFlag && !ActiveCounter(P.Team) && !PendingShot.bActive)
    {
        const int Margin=P.Team?AwayGoals-HomeGoals:HomeGoals-AwayGoals;
        const bool Chase=Margin<0 && (Half==2 || Half==4);
        const float Gain=(Best.Target.X-P.Pos.X)*Dir;
        const bool ForwardLane=Best.Receiver>=0 && Best.Safety>.68f && Gain>12.f &&
            (Best.Target.X*Dir>-15.f || (Counter && Players[Best.Receiver].Vel.X*Dir>3.f));
        const bool Cornered=Nearest<3.6f || (X<-34.f && Nearest<6.f);
        const bool RecycleDeep=Best.Receiver<0 || Best.Target.X*Dir < -26.f || Gain<3.f;
        const bool Trapped=Cornered && (RecycleDeep || Best.Safety<.72f || Nearest<2.f);
        const bool Lead=Margin>0 && (Half==2 || Half==4);
        const bool ShortOut=Best.Receiver>=0 && Gain<20.f && Best.Target.X*Dir<-16.f;
        int Pressers=0;
        for (const auto& Q:Players)
            if (Q.Team!=P.Team && !Q.Unavailable() && Q.Pos.X*Dir<-19.f &&
                std::fabs(Q.Pos.Y-Ball.Pos.Y)<26.f && Q.StunTimer<.35f) ++Pressers;
        const bool Marked=ShortOut && (Best.Safety<.72f ||
            Space(*this,P.Team,Best.Target,.45f)<(Lead?4.5f:3.2f));
        const bool PressedExit=A.bIsGK && Pressers>=(Lead?2:3) && Marked;
        const bool AcrossGoal=ShortOut && X<-21.f && Best.Target.X*Dir<-21.f && Gain<6.f &&
            Best.Target.Y*P.Pos.Y<0.f && (Marked || Nearest<4.6f);
        const bool Tight=ShortOut && Marked && Pressers>=2 && (Nearest<3.7f ||
            (Nearest<5.75f && Plan.Recycles>=2 && Gain<5.f));
        ProtectBox=!ForwardLane && (Trapped || AcrossGoal || Tight || PressedExit ||
            (A.bIsGK && RecycleDeep && !Chase && (!GoalRestart || Marked || Best.Receiver<0))) &&
            (!Chase || (Nearest<2.4f && Best.Safety<.55f));
    }

    // A goal kick is a deliberate distribution, not an automatic clearance.
    if (ProtectBox || (!Open && Best.Receiver < 0 && Best.Action != EChoice::Shoot) ||
        (X < -31 && Nearest < 3.75f && (Best.Receiver < 0 || Best.Safety < .53f || Best.Score < .64f)))
    {
        // Only substitute a vetted low pass for an emergency clearance.
        // Commit now: waiting for a dribble would close the passing window.
        if (!ProtectBox && Relief.Receiver >= 0 && Relief.Score > .27f - .14f * Skill)
            return Collector.bActive
                ? FinalizeDecisionCollector(P, DecisionCtx, Restart, Collector, Relief, ReliefCid,
                                            RngBefore, RngState, Nearest, Pressure)
                : Relief;
        const float Side = Sign(Y);
        Vec3 Out = Inside(P.Pos + Vec3(Dir * 40.f, Side * Dir * 20.f, 0));
        if ((ProtectBox || FromKeeper) && !A.bIsGK && !HistoricalReplay())
        {
            // Loft the ball along the near flank, never through our own
            // box. Avoid a charging opponent in the first metres.
            float Safest=-100.f;
            for (float Width : {31.f,24.f,16.f})
            {
                const Vec3 Exit=Inside(Vec3(P.Pos.X+Dir*37.f,Side*Dir*Width,0),1.f);
                const float Prep=StrikeDelay(P,Ball,2,(Exit-Ball.Pos).Norm2D())*SimFixedDt;
                const float Flight=AirTime((Exit-Ball.Pos).Len2D(), .94f, false);
                const float Traffic=RisingTraffic(*this,P,Exit,Flight,Prep,-1,.94f);
                const float RiskAtFoot=std::max(LaunchBlock(*this,P.Team,Exit,Prep),Traffic);
                const float Value=.012f*Width-RiskAtFoot+.04f*std::min(5.f,Space(*this,P.Team,Exit,.4f));
                if (Value>Safest) { Safest=Value; Out=Exit; }
            }
        }
        if (A.bIsGK)
        {
            float Safest = -10.f;
            // Start with the two traditional outlets. If someone can close
            // both, open the angle to the touchline or play over the press.
            for (int Route=0;Route<(Outlet?6:2);++Route)
            {
                const float Flank=Route%2 ? -Side : Side;
                // An emergency ball from the ground must also beat the
                // second line. With the ball in hand, the longer drop gives
                // an onrushing forward time to close a narrower angle.
                const float Depth=ProtectBox?(Route<2?46.f:Route<4?42.f:49.f):Route<2?40.f:Route<4?(Ball.Pos.Z>.68f?19.f:30.f):44.f;
                const float Width=Route<2?21.f:Route<4?31.f:6.f;
                const Vec3 Exit=Inside(P.Pos+Vec3(Dir*Depth,Flank*Dir*Width,0),2.f);
                const float Flight=AirTime((Exit-Ball.Pos).Len2D(),.94f,false);
                float Traffic=0.f;
                if(Outlet)
                {
                    const float Prep=StrikeDelay(P,Ball,2,(Exit-Ball.Pos).Norm2D())*SimFixedDt;
                    Traffic=std::max(LaunchBlock(*this,P.Team,Exit,Prep),KickTraffic(*this,P,Exit,Flight,Prep,true,-1));
                }
                const float Clear=Lane(*this,P.Team,Ball.Pos,Exit,Flight,.35f,true)+
                    .02f*std::min(6.f,Space(*this,P.Team,Exit,.42f))-1.5f*Traffic-(Route<2?0.f:Route<4?.14f:.21f);
                if (Clear>Safest)
                {
                    Safest=Clear;
                    Out=Exit;
                }
            }
        }
        FBallChoice Emerg = (Restart == ESetPieceType::ThrowIn || Restart == ESetPieceType::KickOff)
            ? FBallChoice{EChoice::Pass, -1, Inside(P.Pos + Vec3(-Dir * 8.f, -Dir * Side * 6.f, 0)), .6f, .5f, .4f}
            : FBallChoice{EChoice::Clear, -1, Out, 1.f, .6f, .94f};
        uint32_t EmergCid = UINT32_MAX;
        if (Collector.bActive)
        {
            FPolicyCandidateView Cand;
            Cand.Action = Emerg.Action;
            Cand.Receiver = Emerg.Receiver;
            Cand.Target = Emerg.Target;
            Cand.Power = Emerg.Power;
            Cand.Safety = Emerg.Safety;
            Cand.LegacyScore = Emerg.Score;
            Cand.bIsEmergencyFallback = true;
            Cand.bLegal = true;
            EmergCid = Collector.Add(Cand);
        }
        return Collector.bActive
            ? FinalizeDecisionCollector(P, DecisionCtx, Restart, Collector, Emerg, EmergCid,
                                        RngBefore, RngState, Nearest, Pressure)
            : Emerg;
    }
    if (!Open)
    {
        return Collector.bActive
            ? FinalizeDecisionCollector(P, DecisionCtx, Restart, Collector, Best, BestCid,
                                        RngBefore, RngState, Nearest, Pressure)
            : Best;
    }

    const Vec3 Forward = (Vec3(Dir * PitchHalfX, 0, 0) - P.Pos).Norm2D();
    const Vec3 Right(-Forward.Y, Forward.X, 0);
    const float Technique = Develop ? TechniqueLevel(.52f * A.Dribbling + .28f * A.BallControl + .2f * A.Agility)
                                  : .52f * Ability(A.Dribbling) + .28f * Ability(A.BallControl) + .2f * Ability(A.Agility);
    const float Pace = P.Vel.Len2D();
    const bool Wide = Winger(P) || A.RoleCode == 4 || std::fabs(Y) > 15.f;
    const float Flair = .045f * A.Traits.TakeOn + .034f * A.Traits.Flair + .026f * A.Traits.Speedster;
    const FDuelRead Duel = Develop ? ReadDuel(*this, P, Forward, Dir, RunTime) : FDuelRead{};
    // Grass beyond a beaten keeper is not a reason to delay an open finish.
    // A defender in the shooting lane can still make the carry preferable.
    const auto& OpposingKeeper = Players[(1 - P.Team) * 11];
    const bool OpenNet = Develop && Best.Action == EChoice::Shoot && Best.Safety > .60f &&
        (OpposingKeeper.Unavailable() || (Ball.Pos.X - OpposingKeeper.Pos.X) * Dir > .35f);
    // Compare a small fan of feasible exits. Penalise reversing a committed
    // touch, running into support, and carrying out of play.
    FBallChoice Run;
    uint32_t RunCid = UINT32_MAX;
    for (float Angle : {0.f, -.43f, .43f, -.89f, .89f, -1.45f, 1.45f})
    {
        const Vec3 Axis = Forward * std::cos(Angle) + Right * std::sin(Angle);
        const bool FinalTouch = Develop && X > 27.f && std::fabs(Y) < 22.f;
        // Shorten the stride near the box. In the open approach preserve
        // room to accelerate and scan the full route for a closing defender.
        const float FullStride = ClampF(3.8f + .38f * Pace, 3.8f, 6.4f);
        const float Horizon = FinalTouch ? LerpF(ClampF(2.6f + .27f * Pace, 2.6f, 4.5f),
                                                  FullStride, Unit((RangeToGoal - 20.5f) / 4.f)) : FullStride;
        const Vec3 Target = Inside(P.Pos + Axis * Horizon, 1.25f);
        if ((Target - P.Pos).Len2D() < Horizon * .69f)
        {
            Collector.RecordReject(ERuleRejectCode::FilterOrBounds);
            continue;
        }
        const float Far = Space(*this, P.Team, Target, .48f);
        const float Near = Space(*this, P.Team, P.Pos + Axis * 2.3f, .23f);
        const auto Path = CarryLane(*this, P, Duel, Axis, Technique);
        const float Raw = Unit((Near - .78f) / 2.8f) * .49f + Unit((Far - 1.1f) / 4.5f) * .51f;
        const float Clear = Raw * (1.f - .58f * Path.Risk);
        float Crowd = 0;
        for (int I = P.Team * 11 + 1; I < P.Team * 11 + 11; ++I)
        {
            if (I != P.Index && !Players[I].Unavailable())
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
                            (1.f - Pressure) * (Best.Chip || OpenNet ? 0.f : 1.f);
        const bool Penetrate = CoachActive(P.Team) && Coaches[P.Team].Move == ECoachMove::Create &&
                               X > 21.f && X < 36.f && std::fabs(Target.Y) < 19.f &&
                               (MatchMinutes < 75.f || (P.Team ? AwayGoals <= HomeGoals : HomeGoals <= AwayGoals));
        const float AdvanceBonus = Penetrate ? .23f * Drive * Technique * (1.f - Crowd) : 0.f;
        const float Score = .45f + .32f * Clear + AdvanceBonus + .20f * Drive + .13f * Technique + .118f * Axis.X * Dir + .090f * Recycle +
                            .41f * (Threat(Target, Dir) - StartValue) + Flair + Bias + .043f * Risk -
                            .21f * Pressure - .112f * Crowd - .076f * Bend - .105f * Hold - .014f * Short -
                            .058f * (A.RoleCode == 3) - .06f * (X < -18) - .056f * Unit((10 - RangeToGoal) / 5.f);
        const float CarryPower = ClampF(.56f + .34f * Clear + .09f * Drive + .16f * Path.Escape -
            .26f * Duel.Pause * Technique - .18f * Path.Risk - .22f * Duel.ProtectLead, .32f, 1.f);
        const float Closer = FinalTouch && !Best.Chip && !OpenNet ? Unit((RangeToGoal - 9.f) / 6.f) *
            Unit((RangeToGoal - std::hypot(PitchHalfX - Target.X * Dir, Target.Y)) / Horizon) * Unit((Near - .9f) / 1.95f) *
            Unit((Far - 1.1f) / 2.1f) * (1.f - Path.Risk) * (1.f - .62f * Crowd) : 0.f;
        // Release an onside runner at the right moment rather than carrying
        // until the lane closes. A marked option cannot suppress the dribble.
        const float OutletChance = FinalTouch && Best.Receiver >= 0 && InFinalLane(Best.Target, Dir)
            ? Unit((Best.Safety - .54f) / .31f) * Unit((Best.Target.X * Dir - X) / 4.f) * Read : 0.f;
        const float ExitScore = Score + (.11f + .135f * Technique) * Closer * (1.f - .89f * OutletChance)
            + .22f * Path.Escape * Technique + .042f * Duel.Pause * Technique -
            (.11f + .13f * Read) * Path.Risk + Duel.ProtectLead * (.095f * Axis.X * Dir - .11f * Inward);
        uint32_t CarryCid = UINT32_MAX;
        if (Collector.bActive)
        {
            FPolicyCandidateView Cand;
            Cand.Action = EChoice::Carry;
            Cand.Receiver = -1;
            Cand.Target = Target;
            Cand.Power = CarryPower;
            Cand.Safety = Clear;
            Cand.LegacyScore = ExitScore;
            Cand.LaneOpen = Clear;
            Cand.bLegal = true;
            CarryCid = Collector.Add(Cand);
        }
        if (ExitScore > Run.Score) { Run = {EChoice::Carry, -1, Target, ExitScore, Clear, CarryPower}; RunCid = CarryCid; }
    }
    const float Protect = .41f * Ability(A.Strength) + .34f * Ability(A.Balance) + .25f * Ability(A.BallControl);
    if (Pressure > .38f && RunTime < 1.6f && X > -35)
    {
        Vec3 Away{};
        for (const auto& O : Players)
        {
            if (O.Unavailable() || O.Team == P.Team) continue;
            Vec3 Gap = P.Pos - O.Pos;
            const float D = Gap.Len2D();
            if (D < 5.f) Away += Gap.Norm2D() * ((5.f - D) / std::max(.5f, D));
        }
        const float Protection = Duel.Shield * (.085f + .145f * TechniqueLevel(A.Strength) +
            .066f * (A.RoleCode == 5)) + .25f * Duel.ProtectLead - .14f * (Duel.Near > 1);
        const float Value = .39f + .22f * Protect + .12f * Pressure + .07f * (A.RoleCode == 5) -
                            .12f * Hold + Protection;
        if (Duel.Away.Len2D() > .28f) Away = Duel.Away;
        const Vec3 ProtTarget = Inside(P.Pos + Away.Norm2D() * 2.2f);
        uint32_t ProtCid = UINT32_MAX;
        if (Collector.bActive)
        {
            FPolicyCandidateView Cand;
            Cand.Action = EChoice::Protect;
            Cand.Receiver = -1;
            Cand.Target = ProtTarget;
            Cand.Power = .32f;
            Cand.Safety = .42f;
            Cand.LegacyScore = Value;
            Cand.bIsEmergencyFallback = true;
            Cand.bLegal = true;
            ProtCid = Collector.Add(Cand);
        }
        if (Value > Run.Score) { Run = {EChoice::Protect, -1, ProtTarget, Value, .42f, .32f}; RunCid = ProtCid; }
    }
    const float RunNoisyScore = Run.Score + RandRange(-Variance, Variance);
    if (auto* RunEntry = Collector.FindMutableById(RunCid)) RunEntry->LegacyScore = RunNoisyScore;
    if (RunNoisyScore > Best.Score) { Best = Run; BestCid = RunCid; }

    // A skill requires a real marker in the selected channel. A covering
    // defender, a better shooting opportunity or a poor plant can veto it.
    if (Best.Action != EChoice::Shoot && !(Develop && Best.Action == EChoice::Protect) &&
        Duel.ProtectLead < .52f && RangeToGoal > 12.f && X > -19.f && Nearest > 1.28f && P.SkillMiss <= 0 &&
        P.BraceTime <= 0 && P.Stamina > 15 && Ball.Pos.Z < .32f && (Ball.Pos - P.Pos).Len2D() < 1.04f &&
        RunTime < 3.3f)
    {
        int Cover = 0;
        float Along = 100, Across = 0, Closing = 0, LeftRoom = 10, RightRoom = 10;
        for (const auto& D : Players)
        {
            if (D.Unavailable() || D.Team == P.Team || D.Profile.bIsGK) continue;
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
        const float Avoid = Develop ? (Cover>1 || Duel.Near>1 ? .08f :
            (1.f - .64f*Duel.Pause + .21f*Duel.Commitment)) : (Cover > 1 ? .23f : 1.f);
        const float Opportunity = Best.Receiver >= 0 ? Unit((Best.Score - .78f) * 2.f) : 0.f;
        const bool QuickRelease =
            Best.Receiver >= 0 && Best.Safety > .64f &&
            (Best.Action == EChoice::Cutback || (Develop && X > 28.f && InFinalLane(Best.Target, Dir)) ||
             (Best.Action == EChoice::Switch && Read > .64f) ||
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
            const float Evade = Develop && Duel.Marker>=0 ? -.32f * Duel.Commitment *
                ClampF(Vec3::Dot2D(Players[Duel.Marker].Vel,Right)/3.8f,-1.f,1.f) : 0.f;
            Vec3 Target = P.Pos + Forward * 4.f + Right * ((Angle+Evade) * 4.f);
            if (Develop) Target = Inside(Target,1.05f);
            Best = {EChoice::TakeOn, -1, Target, Best.Score, Room, .7f, Id};
            if (Collector.bActive)
            {
                FPolicyCandidateView Cand;
                Cand.Action = EChoice::TakeOn;
                Cand.Receiver = -1;
                Cand.Target = Target;
                Cand.Power = .7f;
                Cand.Safety = Room;
                Cand.LegacyScore = Best.Score;
                Cand.Skill = Id;
                Cand.bPostProcessed = true;
                Cand.bLegal = true;
                BestCid = Collector.Add(Cand);
            }
        }
        else if (Best.Action == EChoice::Carry && Along < Reach && Options[0].Receiver >= 0 &&
                 Options[0].Safety > .76f && Options[0].Score > .15f &&
                 Rand01() < (Cover > 1 ? .68f : .17f) * (1.f - .45f * Technique))
        {
            // If both shoulders are occupied, use a safe release even when
            // the free man is level with or behind the ball.
            Best = Options[0];
            BestCid = OptionCids[0];
            if (auto* OptEntry = Collector.FindMutableById(OptionCids[0])) OptEntry->bPostProcessed = true;
        }
    }
    return Collector.bActive
        ? FinalizeDecisionCollector(P, DecisionCtx, Restart, Collector, Best, BestCid,
                                    RngBefore, RngState, Nearest, Pressure)
        : Best;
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
        const float Read = HistoricalReplay() ? Ability(P.Profile.Vision) * P.Profile.ProficiencyMul : Awareness(P);
        P.DecisionTimer = Diff.ReactionSec * Tempo * (1.25f - .40f * Read) * RandRange(.84f, 1.17f);
        Choice = ReadPlay(P, Diff);
        RecordDecision(P.Index, Choice, EDecisionContext::OpenPlay);
        if (Choice.Action == EChoice::TakeOn)
        {
            ExecuteSkillMove(P, Choice.Skill, (Choice.Target - P.Pos).Norm2D());
            if (auto* Tr = DecisionTraces.MutableAt(DecisionTraces.HeadSerial); Tr && Tr->Serial == AI.DecisionSerial)
                Tr->bSkillExecuted = (P.SkillTimer > 0.f);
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
    if (!HistoricalReplay() && !Chosen && AI.PreScannedPlayer == P.Index &&
        Plan.Scanning == P.Index && AI.OnBall < .35f)
        Wanted = Plan.Opening;
    if (Recover) Wanted = (Ball.Pos + Ball.Vel * .11f - P.Pos).Norm2D();
    const float Speed = TopSpeed(P) * (Chosen ? Choice.Power : .51f) * (.85f + .00135f * P.Profile.Dribbling);
    const bool Sprint = !Protecting && Chosen && Choice.Safety > .83f;
    Move(P, Wanted * (Recover ? TopSpeed(P) : Speed), Dt, 1.f - .15f * Water - .18f * LooseSnow);
    Face(P, Wanted, Dt);
    ApplyTouchImpulseDribble(P, Wanted, Sprint, Dt);
}
