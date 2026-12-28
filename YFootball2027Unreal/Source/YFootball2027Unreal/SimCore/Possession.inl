// Called in YSim after the movement helpers. Estimates never write OwnerIdx,
// LastTouch*, velocities, pass results or the referee's offside snapshot.
namespace Tactics
{
    static float FootReach(const FSimPlayer& P)
    {
        const auto& A = P.Profile;
        return A.bIsGK ? 1.45f : .78f + (A.Interception - 60.f) * .0045f + (A.DefEngagement - 60.f) * .0028f;
    }

    // Check a possible near miss at actual capture instants. Extrapolate the
    // runner's current velocity only, without access to a private pass target.
    static bool CanMeetLowPass(const FSimPlayer& P, FSimBall Path, float Water, float Snow, float Until)
    {
        if (P.Profile.bIsGK || Path.Vel.Len() > 21.f) return false;
        const float Ready = std::max({P.TouchCooldown, P.StunTimer, Path.FreeKickGraceTimer});
        const float Reach = std::min(1.05f, FootReach(P));
        for (int Step = 0; Step <= 10; ++Step)
        {
            const float At = Step * SimFixedDt;
            if (At >= Until) break;
            if (Step > 0)
            {
                for (int Half = 0; Half < 2; ++Half)
                    if (AdvanceBall(Path, SimFixedDt * .5f, Water, Snow)) return false;
            }
            if (std::fabs(Path.Pos.X) > PitchHalfX + BallRadius ||
                std::fabs(Path.Pos.Y) > PitchHalfY + BallRadius) return false;
            if (At < Ready || Path.Pos.Z >= 1.35f) continue;
            const Vec3 Delta = P.Pos + P.Vel * At - Path.Pos;
            const float Distance = Delta.Len2D();
            if (Distance < Reach && (Distance <= .28f || Path.Vel.Len() <= 4.f ||
                                     Vec3::Dot2D(Delta, Path.Vel.Norm2D()) >= -.07f))
                return true;
        }
        return false;
    }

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

// The long flight scan prioritises interceptors who can *run* to the
// path. In the last stride the rolling ball may come to a boot instead.
// Test both teams at the capture instants using observable motion only.
// This is an intention to challenge. Only the live contact can win it.
void FSimMatchWorld::ReadLastStride(FControlRead& Read) const
{
    constexpr int Span = 10;
    constexpr float Horizon = Span * SimFixedDt;
    if (Read.Kind != EBallSituation::GroundPass || Ball.Pos.Z > .65f || Ball.Vel.Z > 2.f ||
        Ball.FreeKickGraceTimer > Horizon)
        return;
    const float Pace = Ball.Vel.Len2D();
    if (Pace < 4.f || Pace > 21.f) return;
    const float Range = 1.08f + (Pace + 10.f) * Horizon;
    std::array<int, 22> Close{};
    int Count = 0;
    for (const auto& P : Players)
    {
        const auto& Best = Read.Claim[P.Team];
        if (Best.Player >= 0 && !Best.ClosingOnly && Best.ContactSec < Horizon + .035f) continue;
        if (P.Profile.bIsGK || P.Unavailable() || P.StunTimer > Horizon || P.TouchCooldown > Horizon || P.WindTicks ||
            P.SkillTimer > 0 || P.Index == Ball.LastTouchPlayerIdx || (P.InRestartWall && Ref.WallSteps > 0))
            continue;
        const auto Gap = P.Pos - Ball.Pos;
        if (Vec3::Dot2D(Gap, Gap) > Range * Range || AvoidOffside(P.Index)) continue;
        Close[Count++] = P.Index;
    }
    if (!Count) return;
    const float Grip = 1.f - .15f * Water - .18f * LooseSnow;
    auto Path = Ball;
    for (int K = 0; K <= Span; ++K)
    {
        const float At = K * SimFixedDt;
        if (K)
            for (int Sub = 0; Sub < 2; ++Sub)
                if (AdvanceBall(Path, SimFixedDt * .5f, Water, LooseSnow)) return;
        if (std::fabs(Path.Pos.X) > PitchHalfX + BallRadius || std::fabs(Path.Pos.Y) > PitchHalfY + BallRadius)
            return;
        const float Speed = Path.Vel.Len();
        if (At < Ball.FreeKickGraceTimer || Path.Pos.Z >= 1.35f || Speed > 21.f) continue;
        const Vec3 Axis = Path.Vel.Norm2D();
        for (int N = 0; N < Count; ++N)
        {
            const auto& P = Players[Close[N]];
            auto& Best = Read.Claim[P.Team];
            if (At < std::max(P.TouchCooldown, P.StunTimer) || At > Best.ContactSec + SimFixedDt) continue;
            const Vec3 Gap = P.Pos + P.Vel * At - Path.Pos;
            const float Along = Vec3::Dot2D(Gap, Axis);
            const float D2 = Vec3::Dot2D(Gap, Gap);
            // Only the forecast allows for changing stride. The real boot
            // radius at contact is unchanged, even if we miss by a hair.
            const float Time = std::max(0.f, At - P.StunTimer);
            const float Adjust = .35f * (4.2f + .037f * P.Profile.Burst) * Grip * Time * Time;
            const float Reach = std::min(1.05f, Tactics::FootReach(P)) + Adjust;
            if (D2 >= Reach * Reach || (D2 > .28f * .28f && Along < -.07f)) continue;
            if (P.Team != Ball.LastTouchTeam && Speed > 8.f)
            {
                const float Lateral = .41f + .26f * Tactics::Ability(P.Profile.Interception);
                if (D2 - Along * Along > (Lateral + Adjust) * (Lateral + Adjust)) continue;
            }
            const float Control = At + Tactics::ControlCost(P, Gap * -1.f, Path.Vel, false, false);
            if (Control < Best.ControlSec) Best = {P.Index, Path.Pos, At, Control, false};
        }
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
        // A close miss is priced behind the later playable claim in ForecastClaims.
        // On a low pass the receiving foot has a wider capture radius than the
        // conservative flight probe. A near receiver may settle before that rival
        // even arrives. Keep the local contest and both pursuit points live.
#ifdef YF_TRANSITION_REVIEW
        if (TransitionReview >= 1)
#endif
        if (!High && R.Contested && R.Kind == EBallSituation::GroundPass && R.Advantage >= 0 &&
            AI.Possession == Ball.LastTouchTeam && AI.Possession == 1 - R.Advantage)
        {
            const auto& Near = R.Claim[AI.Possession];
            const auto& Rival = R.Claim[R.Advantage];
            if (Near.ClosingOnly && Near.ContactSec < .25f && Near.ContactSec + .08f < Rival.ContactSec &&
                CanMeetLowPass(Players[Near.Player], Ball, Water, LooseSnow, Rival.ContactSec))
            {
                R.NearReception = true;
                const float Lead = Unit((Rival.ContactSec - Near.ContactSec - .08f) / Band);
                const float Share = .61f + .12f * Lead;
                Advantage(R, AI.Possession == 0 ? Share : 1.f - Share);
            }
        }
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
    // Pressure may end after the settling timer has already expired. Before
    // crediting a new team, check the next physics tick even in that case.
    float Horizon = P.SettleTime;
#ifdef YF_TRANSITION_REVIEW
    if (TransitionReview >= 1)
#endif
    if (AI.Possession == 1 - T) Horizon = std::max(Horizon, 2.f * SimFixedDt);
    if (!P.WindTicks && ExitsWhileSettling(Ball, Horizon, Water, LooseSnow))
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
        if (O.Unavailable() || O.StunTimer > .18f || O.WindTicks > 0 || O.TackleCooldown > .25f) continue;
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
    std::array<FBallClaim, 2> Late{}, Low{}, Continuing{}, ContinuingLate{};
    const bool SameFlight = !HistoricalReplay() && AI.Control.Kind==R.Kind && AI.Owner<0 &&
        Ball.LastTouchPlayerIdx==AI.LastTouch && BallEventSerial()==AI.ControlEvent;
    float PreviousMiss[2]={99.f,99.f};
    uint32_t Tick=WorldStepCounter;
    const bool ReadDrop = !HistoricalReplay() && R.Kind == EBallSituation::Aerial;
    float Closest[2] = {99.f, 99.f};
    for (int Step = 0; Step <= 54; ++Step)
    {
        if (Step > 0)
        {
            // Sample the same instants on successive reads. Sliding a sparse
            // grid each frame moves an aerial interception from one player
            // to another even when the trajectory has not changed.
            const unsigned Span = Step<13 ? 2u : 4u;
            const unsigned Ticks = HistoricalReplay() ? Span : Span - (Tick % Span);
            Tick += Ticks;
            const float H = float(Ticks)*SimFixedDt;
            At += H;
            AdvanceBall(Path, H, Water, LooseSnow);
        }
        const float First = std::min(R.Claim[0].ContactSec, R.Claim[1].ContactSec);
        if (At > First + .38f || At > std::max(R.Claim[0].ControlSec, R.Claim[1].ControlSec) +
                                          (ReadDrop ? .24f : .04f)) break;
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
            const float Dir = T ? -float(HomeAttackDir) : float(HomeAttackDir);
            const bool CanSettle = ReadDrop && !High && V.Z < 0 && Best.High && B.Z < 1.23f &&
                (std::fabs(B.X) < 33.f || std::fabs(B.Y) > 19.f ||
                 (Best.Player >= 0 && T == Ball.LastTouchTeam && WaitForDrop(Players[Best.Player], B, Dir)));
            if (At > Best.ControlSec + (CanSettle ? .24f : .10f)) continue;
            for (int I = T * 11; I < T * 11 + 11; ++I)
            {
                const auto& P = Players[I];
                if (P.Unavailable() || AvoidOffside(I) || P.WindTicks || P.SkillTimer > 0) continue;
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
                        !HistoricalReplay() ? AirHeight(P, Hands) :
                        A.HeightM + (Hands ? .73f + .005f * A.GKReach : .55f + .0065f * A.Jumping);
                    if (B.Z > Height || P.AirLeapTimer > At || (V.Z > 2.3f && T == Ball.LastTouchTeam)) continue;
                }
                const Vec3 D = B - P.Pos;
                const float DistanceSq = Vec3::Dot2D(D, D);
                const float Range = 1.7f + 9.f * Best.ControlSec;
                if (Best.Player >= 0 && DistanceSq > Range * Range) continue;
                float Reach = Hands ? (High ? 1.65f : 1.05f) : High ? 1.04f : .65f;
                const float Skill = Ability(High ? A.Jumping : A.Interception);
                if (High && !HistoricalReplay()) Reach = AirWidth(P, B.Z, Hands);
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
                    if (SameFlight && I==AI.Control.Claim[T].Player && Miss<PreviousMiss[T])
                    {
                        PreviousMiss[T]=Miss;
                        ContinuingLate[T]={I,B,Contact,Contact+.65f*Lag+ControlCost(P,D,V,High,Hands),High};
                    }
                    if (Miss < Closest[T])
                    {
                        Closest[T] = Miss;
                        Late[T] = {I, B, Contact, Contact + .65f * Lag + ControlCost(P, D, V, High, Hands), High};
                    }
                    continue;
                }
                if (Contact > Best.ControlSec && !CanSettle) continue;
                // A ball already past a trailing foot is not catchable.
                if (Step == 0 && !High && Speed > 4.f && DistanceSq > .08f && Vec3::Dot2D(D, V) > .07f * Speed)
                    continue;
                const float Control = Contact + ControlCost(P, D, V, High, Hands);
                if (SameFlight && I==AI.Control.Claim[T].Player && Control<Continuing[T].ControlSec)
                    Continuing[T]={I,B,Contact,Control,High};
                if (CanSettle && !Keeper && I == Best.Player && Control < Low[T].ControlSec)
                    Low[T] = {I, B, Contact, Control, false};
                if (Control < Best.ControlSec) Best = {I, B, Contact, Control, High};
            }
        }
        if (Stopped) break;
    }
    // Continue an existing run only inside the uncertainty of a close
    // race. Both the point and actual time are those of the chosen player.
    // Losing reach, a deflection or an imminent touch overrides the tie.
    if (SameFlight)
    {
        for(int T=0;T<2;++T)
        {
            auto& Lead=R.Claim[T];
            const auto& Old=Continuing[T];
            const float Time=Unit((Lead.ContactSec-.14f)/.68f);
            const float Tie=(Lead.High?.067f:.043f)*Time;
            if (Lead.Player>=0 && Old.Player>=0 && Old.Player!=Lead.Player &&
                Old.ControlSec<=Lead.ControlSec+Tie && Old.ContactSec<=Lead.ContactSec+Tie &&
                Old.ContactSec>.14f &&
                (Old.Point-Lead.Point).Len2D()<2.25f)
                Lead=Old;
            const auto& Miss=ContinuingLate[T];
            if (Lead.Player<0 && Miss.Player>=0 && Miss.ContactSec>.22f &&
                PreviousMiss[T]<Closest[T]+.075f)
                Late[T]=Miss;
        }
    }
    // Prefer a controllable falling ball if the opponent cannot meet it
    // in the air. Compare both sides against the same unmodified forecast.
    if (ReadDrop)
    {
        const auto First = R.Claim;
        for (int T = 0; T < 2; ++T)
        {
            const auto& Drop = Low[T];
            if (Drop.Player < 0 || Drop.Player != First[T].Player || !First[T].High) continue;
            const auto& P = Players[Drop.Player];
            const float Lead = .17f - .09f * Ability(P.Profile.FirstTouch);
            if (First[1 - T].ContactSec > Drop.ContactSec + Lead) R.Claim[T] = Drop;
        }
    }
    if (!HistoricalReplay()) ReadLastStride(R);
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
    const bool Spill = !HistoricalReplay() && Ball.OwnerIdx < 0 && std::fabs(Point.X) > 35.f &&
                       std::fabs(Point.Y) < 16.f && (R.Kind == EBallSituation::Rebound ||
                       R.Kind == EBallSituation::Shot || R.Kind == EBallSituation::Loose);
    // If our keeper comes for a contested spill that is running away
    // from goal, screen the loose ball on the goal side. On a goal-bound
    // drive or a scramble on the line keep the goal-line safety player.
    const bool GuardSpill = Spill && ProtectGoal && R.Kind == EBallSituation::Rebound &&
                            R.Contested && (Point - Goal).Len2D() > 3.2f &&
                            Vec3::Dot2D(Ball.Vel, Back) < -.25f;
    // A turnover or a restart can request a second-ball helper after the
    // shape template was validated. Don't pull away its last covering pair.
    int Covering=0, Central=0;
    if (Config.bEnableTeamShapeTemplates)
        for (int I=11*Team+1;I<11*Team+11;++I)
        {
            if (Players[I].Unavailable()) continue;
            Covering+=IsRestDefenseOrder(AI.Orders[I],Goal,Dir);
            Central+=CentreBack(Players[I]);
        }
    float Best = 100.f;
    int Helper = -1;
    Vec3 Spot;
    for (int I = 11 * Team + 1; I < 11 * Team + 11; ++I)
    {
        const auto& P = Players[I];
        if (I == First || I == R.Claim[Team].Player || P.Unavailable() || P.StunTimer > .2f || P.WindTicks ||
            I == Plan.Receiver ||
            I == Ball.OwnerIdx || I == Plan.Presser || AvoidOffside(I))
            continue;
        if (Ball.OwnerIdx >= 0 && Players[Ball.OwnerIdx].Team != Team && Plan.Cover >= 0 && I != Plan.Cover)
            continue;
        for (float SignSide : {-1.f, 1.f})
        {
            Vec3 At = Point + Back * Depth + Side * (SignSide * 2.9f);
            if (ProtectGoal && !GuardSpill)
                At = Goal + Vec3(Dir * 1.2f, SignSide * 1.85f, 0);
            else if (Spill)
            {
                // Stay one playable touch off the first man. If attacking,
                // arrive behind the rebound, if defending, guard the goal side.
                const bool Forward = Point.X * Dir > 0;
                const float DepthStep = Forward ? 1.7f + .82f * (1.f - Chance) : 1.35f;
                At = Point + Back * DepthStep + Side * (SignSide * (Forward ? 1.92f : 1.55f));
                // The kick has already left the foot. AvoidOffside above
                // checks that release, even after a save. A retreating line
                // cannot put an eligible runner offside retroactively.
                if (Forward && R.Kind == EBallSituation::Loose)
                    At.X = Dir * std::min(At.X * Dir, Plan.Line - .4f);
            }
            else if (R.Kind == EBallSituation::Aerial && !R.Contested && Chance > .6f)
                At = Point + Back * 3.2f + Side * (SignSide * 5.5f);
            At = Inside(At, 1.25f);
            if (Config.bEnableTeamShapeTemplates && I!=Plan.Cover &&
                Covering<=(Central>=3?3:2) && IsRestDefenseOrder(AI.Orders[I],Goal,Dir) &&
                !IsRestDefenseOrder({At,ETask::SecondBall,.94f,-1},Goal,Dir)) continue;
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
        if (Helper != Plan.Cover || Spill) AI.Orders[Helper] = {Spot, ETask::SecondBall, Spill ? 1.f : .94f, -1};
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
