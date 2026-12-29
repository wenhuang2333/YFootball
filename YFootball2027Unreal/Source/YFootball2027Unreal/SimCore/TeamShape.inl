// Compiled in YSim. All orders use metres. The shape is constructed from one
// pre-movement snapshot, in coordinates pointing to the team's attacking end.
namespace Tactics
{
    inline bool IsRestDefenseOrder(const FAssignment& Ord, const Vec3& OwnGoal, float Dir);
    static float Unit(float V)
    {
        return ClampF(V, 0.f, 1.f);
    }
    static float Ability(float Stat)
    {
        return Unit((Stat - 38.f) / 55.f);
    }
    static float TechniqueLevel(float Stat)
    {
        // Preserve the top of the training scale instead of saturating at 93.
        return Unit(Stat <= 78.f ? (Stat - 38.f) * .0175f : .70f + (Stat - 78.f) * .009375f);
    }

    static float Awareness(const FSimPlayer& P)
    {
        const auto& A = P.Profile;
        return Unit(TechniqueLevel(.58f * A.Vision + .26f * A.FirstTouch + .16f * A.Positioning) *
                    A.ProficiencyMul * (.78f + .22f * Unit(P.Stamina * .01f)));
    }

    static float Sign(float V)
    {
        return V < 0 ? -1.f : 1.f;
    }
    static Vec3 Inside(Vec3 A, float Padding = .9f)
    {
        return {ClampF(A.X, -PitchHalfX + Padding, PitchHalfX - Padding),
                ClampF(A.Y, -PitchHalfY + Padding, PitchHalfY - Padding), 0.f};
    }
    static float TopSpeed(const FSimPlayer& P)
    {
        return (5.3f + .034f * P.Profile.Speed) * (.78f + .0022f * P.Stamina);
    }
    static float Arrival(const FSimPlayer& P, const Vec3& Spot, float Reach = .7f)
    {
        const Vec3 Delta = Spot - P.Pos;
        const float Range = Delta.Len2D();
        if (Range <= Reach) return P.StunTimer;
        const float Distance = Range - Reach;
        const float Speed = TopSpeed(P);
        const float Toward = ClampF(Vec3::Dot2D(Delta, P.Vel) / Range, -Speed, Speed);
        const float Accel = 4.2f + .037f * P.Profile.Burst;
        // Time to recover adverse momentum, accelerate and finally cruise.
        const float Accelerating = (Speed - Toward) / Accel;
        const float Ramp = (Toward + Speed) * .5f * Accelerating;
        const float Travel = Distance > Ramp
                                 ? Accelerating + (Distance - Ramp) / Speed
                                 : (std::sqrt(Toward * Toward + 2.f * Accel * Distance) - Toward) / Accel;
        return std::max(P.TouchCooldown, P.StunTimer + Travel);
    }
    static bool CentreBack(const FSimPlayer& P)
    {
        if (P.StandIn.Active()) return P.StandIn.Job == EStandIn::Centre;
        return P.Profile.Pos == "CB";
    }
    static bool FullBack(const FSimPlayer& P)
    {
        if (P.StandIn.Active()) return P.StandIn.Job == EStandIn::Side;
        return P.Profile.Pos == "LB" || P.Profile.Pos == "RB";
    }
    static bool Pivot(const FSimPlayer& P)
    {
        if (P.StandIn.Active()) return P.StandIn.Job == EStandIn::Screen;
        return P.Profile.Pos == "DMF";
    }
    static bool Striker(const FSimPlayer& P)
    {
        if (P.StandIn.Active()) return P.StandIn.Job == EStandIn::High;
        return P.Profile.Pos == "CF" || P.Profile.Pos == "SS";
    }
    static bool Winger(const FSimPlayer& P)
    {
        if (P.StandIn.Active()) return false;
        return P.Profile.Pos == "LWF" || P.Profile.Pos == "RWF";
    }
    static bool Holding(const FSimPlayer& P)
    {
        if (P.StandIn.Active()) return CentreBack(P) || Pivot(P);
        return CentreBack(P) || P.Profile.RoleCode == 2 || (Pivot(P) && P.Profile.RoleCode != 1);
    }
    static float Space(const FSimMatchWorld& W, int Team, const Vec3& At, float Lead = 0)
    {
        float Sq = 40.f * 40.f;
        for (int I = (1 - Team) * 11; I < (2 - Team) * 11; ++I)
        {
            const auto& O = W.Players[I];
            if (O.Unavailable()) continue;
            const Vec3 D = O.Pos + O.Vel * Lead - At;
            Sq = std::min(Sq, Vec3::Dot2D(D, D));
        }
        return std::sqrt(Sq);
    }
    // For a rolling pass, predict the separation at the SAME time on both
    // paths. Until the momentum horizon the opponent moves along his current
    // velocity. Beyond it, reach is estimated from his projected position.
    static float PassMeetingFraction(Vec3 Offset, Vec3 Run, Vec3 Path, float Flight, float Prep, float Horizon)
    {
        // The time to reach fraction f of the rolling path is
        // Flight * f * (.81 + .19 f). Start with the secant of relative motion
        // and correct once along its tangent to account for deceleration.
        const Vec3 AtKick = Offset + Run * Prep;
        const Vec3 Segment = (Path - Run * (Flight * (.81f + .19f * Horizon))) * Horizon;
        float F = Horizon * Unit(Vec3::Dot2D(AtKick, Segment) / std::max(.0001f, Vec3::Dot2D(Segment, Segment)));
        const Vec3 Gap = AtKick + Run * (Flight * F * (.81f + .19f * F)) - Path * F;
        const Vec3 Tangent = Path - Run * (Flight * (.81f + .38f * F));
        return ClampF(F + Vec3::Dot2D(Gap, Tangent) / std::max(.0001f, Vec3::Dot2D(Tangent, Tangent)), 0.f, Horizon);
    }
    // Evaluate perpendicular arrival at the pass corridor, plus control at
    // its endpoint. A runner's speed *across* the lane and a defender's
    // reaction time matter more than raw distance to the endpoint.
    static float Lane(const FSimMatchWorld& W, int Team, Vec3 Start, Vec3 End, float TravelTime, float Prep,
                      bool Loft, bool Shot = false)
    {
        const Vec3 Path = End - Start;
        const float D = Path.Len2D();
        if (D < .3f) return 0.f;
        const Vec3 Axis = Path.Norm2D();
        constexpr float Momentum = .41f;
        const bool Ground = !Loft && !Shot;
        const float SpanTime = Unit((Momentum - Prep) / std::max(.001f, TravelTime));
        const float Horizon = Ground ? 2.f * SpanTime / (.81f + std::sqrt(.81f * .81f + .76f * SpanTime)) : 0.f;

        float Danger = 0;
        for (int I = (1 - Team) * 11; I < (2 - Team) * 11; ++I)
        {
            const auto& O = W.Players[I];
            if (O.Unavailable() || (Shot && O.Profile.bIsGK)) continue;
            const float Sense = Ability(O.Profile.Interception);
            const float Read = Shot ? .16f : .33f - .12f * Sense;
            const float Run = Vec3::Dot2D(O.Vel, Axis);
            const float Along = Vec3::Dot2D(O.Pos - Start, Axis);
            if (Along < -2.5f || Along > D + 5.f) continue;
            // A close press can be moving towards the passer at 7 m/s.
            // Projecting to the old intersection once can move him through
            // the ball and make a closed line look completely empty.
            const auto Exposure = [&](float Frac)
            {
                const float At = TravelTime * Frac * (1.f - .19f * (1 - Frac));
                if (Loft)
                {
                    const float Height = .11f + .5f * GravityZ * At * (TravelTime - At);
                    if (Height > O.Profile.HeightM + .42f + .005f * O.Profile.Jumping) return 0.f;
                }
                const Vec3 Pos = O.Pos + O.Vel * std::min(Momentum, Prep + At);
                const float Distance = (Pos - (Start + Path * Frac)).Len2D();
                const float Time = std::max(0.f, At - Read - O.StunTimer);
                const float Reach = (Shot ? .52f : .62f + .23f * Sense) +
                                    std::min(TopSpeed(O) * Time * .80f, Time * Time * 6.5f);
                const float Span = Shot ? .77f : 1.38f + .28f * At;
                float Threat = Unit(.58f + (Reach - Distance) / Span);
                if (Frac < .025f) Threat *= .42f;
                if (Loft && Frac > .80f) Threat *= .70f;
                return Threat;
            };
            if (Ground)
            {
                if (Horizon > 0 && Vec3::Dot2D(O.Vel, O.Vel) > .01f)
                    Danger = std::max(Danger, Exposure(PassMeetingFraction(O.Pos - Start, O.Vel, Path, TravelTime, Prep, Horizon)));
                const float AtRest = Unit((Along + Run * Momentum) / D);
                if (AtRest >= Horizon || Vec3::Dot2D(O.Vel, O.Vel) <= .01f)
                    Danger = std::max(Danger, Exposure(AtRest));
            }
            else
            {
                const float Frac = Unit((Along + Run * std::min(.45f, Prep + TravelTime * Unit(Along / D))) / D);
                Danger = std::max(Danger, Exposure(Frac));
            }
            if (Danger >= 1.f) break;
        }
        return 1.f - Danger;
    }

    static float Facing(const FSimPlayer& P, const Vec3& Dir)
    {
        return std::cos(P.FacingYawRad) * Dir.X + std::sin(P.FacingYawRad) * Dir.Y;
    }
    static void Face(FSimPlayer& P, Vec3 Direction, float Dt)
    {
        if (Direction.Len2D() < .05f) return;
        const float Turn = Dt * (6.4f + .064f * P.Profile.Agility);
        const float Delta = WrapAngle(std::atan2(Direction.Y, Direction.X) - P.FacingYawRad);
        P.FacingYawRad = WrapAngle(P.FacingYawRad + ClampF(Delta, -Turn, Turn));
    }
    static void Move(FSimPlayer& P, Vec3 Wanted, float Dt, float Grip)
    {
        Wanted.Z = 0;
        const Vec3 DV = Wanted - P.Vel;
        const bool Braking = Vec3::Dot2D(DV, P.Vel) < 0;
        const float Limit =
            (Braking ? 6.2f + .043f * P.Profile.Agility : 4.2f + .037f * P.Profile.Burst) * Dt * Grip;
        P.Vel += DV * (Limit / std::max(DV.Len2D(), Limit));
        P.Vel.Z = 0;
        P.Pos += P.Vel * Dt;
    }
}

#include "SimCore/Numbers.inl"
#include "SimCore/Scanning.inl"
#include "SimCore/LineMovement.inl"
#include "SimCore/AerialPlay.inl"
#include "SimCore/PenaltyArea.inl"
#include "SimCore/Possession.inl"

float FSimMatchWorld::OffsideLine(int Team) const
{
    const float Dir = Team ? -float(HomeAttackDir) : float(HomeAttackDir);
    float First = -100.f, Second = -100.f;
    for (int I = (1 - Team) * 11; I < (2 - Team) * 11; ++I)
    {
        if (Players[I].Unavailable()) continue;
        const float X = Players[I].Pos.X * Dir;
        Second = std::max(Second, std::min(First, X));
        First = std::max(First, X);
    }
    return std::max(0.f, std::max(Ball.Pos.X * Dir, Second));
}

void FSimMatchWorld::RecordDecision(int Actor, const FBallChoice& Proposed, EDecisionContext Context)
{
    const unsigned Serial = ++AI.DecisionSerial;
    AI.DecisionHistory[Serial % AI.DecisionHistory.size()] =
        {Serial, Actor, Half, Clock().Ticks, Context, Ball.Pos, Proposed};
    if (bHasPendingDecisionTrace)
    {
        PendingDecisionTrace.Serial = Serial;
        PendingDecisionTrace.Context = Context;
        PendingDecisionTrace.FinalSelected = Proposed;
        DecisionTraces.Push(PendingDecisionTrace);
        bHasPendingDecisionTrace = false;
    }
}

void FSimMatchWorld::ResetPlay()
{
    DiscardBufferedInput();
    KeeperSafePassStreak = {};
    // Clear stale plans, delayed assist credit and offside snapshots at stoppages.
    const auto Sequence = AI.DecisionSerial;
    const auto Turnovers = AI.Turnovers;
    const auto History = AI.DecisionHistory;
    AI = {};
    AI.DecisionHistory = History;
    AI.DecisionSerial = Sequence;
    AI.Turnovers = Turnovers;
    // Preserve BallEvents / ShotChains / Anomalies / DecisionTraces rings, policy circuit breaker,
    // and monotonic IDs across ResetPlay().
    CloseActiveShotChain();
    bHasPendingDecisionTrace = false;
    StaticBallTicks = 0;
    BackPassTeam = -1;
    BackPassStreak = 0;
    BackPassAnchorX = 0.f;
    bBackPassFlagged = false;
    KeeperDistTeam = -1;
    KeeperDistStep = 0;
    KeeperDistEventId = 0;
    bKeeperDistFlagged = false;
    LatchedInput = {};
    ActivePass = {};
    OffsideMask = 0;
    Ref.CloseReceipt={}; Ref.DirectArm=false; Ref.SlideUntil=0; Ref.Arm={};
    Ref.DelayedFlag=Ref.FlagShot=Ref.FlagPassed=Ref.DisallowedGoal=false;
    Ref.Lines={}; Ref.Delivery={}; Ref.Penalty={}; Ref.Nominated=-1; Ref.Aimed=false;
    Ref.ContactTurn=false; Ref.ContactRole=-1;
    Ref.ContactTeam=Ref.ContactLast=Ref.Holding=Ref.Rehandle=Ref.HandsRestricted=Ref.LastArm=-1;
    Ref.Restriction=Laws::Reason::None; Ref.Source={}; Ref.Throwing=-1;
    Ref.HesitateTicks=0; Ref.Feinted=Ref.FakeAfterPlant=false;
    Ref.FromHand=-1;
    Ref.HoldSteps=Ref.WallSteps=0; Ref.CollisionLock=0; Ref.ContactA=Ref.ContactB=-1;
    PendingShot = {};
    PassRecipient = PrevPasserIdx = PrevPasserStatIdx = -1;
    PrevPassTimestamp = -10.f;
    for (auto& P : Players)
    {
        P.Distribution={};
        P.StrikeRestart = ESetPieceType::None;
        P.Clearance = P.PenaltyStrike = false;
        P.CachedAITarget = {};
        P.NextTap = P.SettleTime = 0;
        P.WallFrame=-1;
    }
}

void FSimMatchWorld::BeginReception(FSimPlayer& P, bool Expected)
{
    if (ControlsPlayer() && P.Team == 0) return;
    const auto& A = P.Profile;
    const float Reading = !HistoricalReplay() ? Tactics::Awareness(P) :
        Tactics::Unit((.57f * Tactics::Ability(A.Vision) + .43f * Tactics::Ability(A.FirstTouch)) *
                      A.ProficiencyMul * (.78f + .0022f * P.Stamina));
    const auto Diff = GetDifficultyParams(Config.DifficultyTier);
    const float Tempo = AI.Team[P.Team].Tempo;
    // Read the flight before the first touch. Unexpected turnovers need a new scan.
    const auto& Route = AI.Team[P.Team];
    const bool Open = !HistoricalReplay() && Route.Scanning == P.Index && Route.Outlet >= 0;
    // Only a player who has actually arrived benefits. Keep the full
    // first-touch physics, settling time and strike preparation. A rushed
    // recovery, an unexpected ricochet or a ball behind the player needs
    // a fresh look. No pass ticket or pre-selected action is manufactured.
    float Ready = Expected ? (A.Traits.OneTouch ? .28f : .51f) * (Open ? 1.f - .24f * Reading : 1.f) : 1.f;
    if (!Expected && !HistoricalReplay() && !A.bIsGK && AI.Control.Kind == EBallSituation::Rebound &&
        Route.Chaser == P.Index && Route.ReboundRead > .08f && AI.ControlEvent == BallEventSerial() &&
        std::fabs(Ball.Pos.X) >= 36.f && std::fabs(Ball.Pos.Y) <= 20.16f)
    {
        using namespace Tactics;
        const bool Forward = Ball.Pos.X * Attack(P.Team) > 0;
        const float Skill = TechniqueLevel(.47f * A.FirstTouch + .53f * (Forward ? A.Positioning : A.DefAwareness));
        const float Time = Unit((Route.ReboundRead - .08f) / (.32f - .15f * Reading));
        const float Close = Unit((1.35f - (Route.ChasePoint - Ball.Pos).Len2D()) / 1.1f);
        const float Sight = Unit((Facing(P, (Ball.Pos - P.Pos).Norm2D()) + .12f) * 1.22f);
        const float Height = Unit((.94f - Ball.Pos.Z) / .52f);
        Ready -= (.34f + .22f * Skill + .08f * A.Traits.OneTouch) * Time * Close * Sight * Height;
    }
    P.DecisionTimer =
        std::max(.025f, Diff.ReactionSec * (1.38f - .69f * Reading) * Ready * (1.28f - .53f * Tempo));
    AI.PreScannedPlayer = Expected ? P.Index : -1;
    AI.Choices[P.Index] = {};
}

void FSimMatchWorld::PlanTeams(float Dt)
{
    using namespace Tactics;
    const int Owner = Ball.OwnerIdx;
    AI.ReboundTime = Owner >= 0 ? 0.f : std::max(0.f, AI.ReboundTime - Dt);
    const auto Before = AI.Control;
    const bool SameBall = AI.ControlEvent == BallEventSerial();
    AI.Control = ReadControl();
    AI.ControlEvent = BallEventSerial();
    const auto& R = AI.Control;
    const bool NewTouch = AI.LastTouch != Ball.LastTouchPlayerIdx || Owner != AI.Owner;
    const bool Confirmed = R.Stable && Owner >= 0;
    const int HolderTeam = Owner >= 0 ? Players[Owner].Team : -1;
    const bool Change = Confirmed && HolderTeam != AI.Possession;
    if (Change) KeeperSafePassStreak = {};
    else if (Confirmed && Ball.Pos.X * (HolderTeam ? -HomeAttackDir : HomeAttackDir) > -24.f)
        KeeperSafePassStreak[HolderTeam] = 0;
    if (Change)
    {
        if (AI.Possession >= 0)
        {
            ++AI.Turnovers;
            AI.Transition = 3.6f;
        }
        AI.Possession = HolderTeam;
        for (auto& Plan : AI.Team)
        {
            Plan.CombinationLeft = 0;
            Plan.LastPasser = Plan.LastReceiver = -1;
            Plan.ExchangeCount = Plan.Recycles = 0;
            Plan.HighWater = -PitchHalfX;
        }
    }
    // A contested contact can require immediate local cover even while
    // the last established team and the counter-press clock remain unchanged.
    const bool Alert = R.Contested || R.Kind == EBallSituation::Rebound || R.Kind == EBallSituation::Aerial ||
                       R.Kind == EBallSituation::Loose;
    const int Team = Owner >= 0 ? HolderTeam : AI.Possession;
    if (Before.Kind != R.Kind || Before.Advantage != R.Advantage || Before.Contested != R.Contested ||
        Before.NearReception != R.NearReception ||
        Before.Stable != R.Stable)
        AI.ShapeIn = 0;
    for (int T = 0; T < 2; ++T)
    {
        auto& Plan = AI.Team[T];
        const int Old = Plan.Chaser;
        const auto& C = R.Claim[T];
        Plan.Chaser = Owner < 0 ? C.Player : -1;
        // Both teams can read the same rebound without owning it. A new
        // contact, a changed chaser or a shift in the reachable point
        // invalidates that preparation, also on a zero-time replan.
        const bool Tracking = R.Kind == EBallSituation::Rebound && Before.Kind == R.Kind &&
                              SameBall && !NewTouch && !HistoricalReplay() && Old >= 0 &&
                              Old == Plan.Chaser && !C.ClosingOnly && !Before.Claim[T].ClosingOnly &&
                              std::fabs(C.Point.X) >= 36.f && std::fabs(C.Point.Y) <= 20.16f &&
                              (Before.Claim[T].Point - C.Point).Len2D() < 1.f;
        Plan.ReboundRead = Tracking ? std::min(.50f, Plan.ReboundRead + Dt) : 0.f;
        Plan.ChasePoint = Inside(C.Point, .16f);
        if (Old != Plan.Chaser || (Owner >= 0 && Before.Claim[T].Player != C.Player))
            AI.ShapeIn = 0;
    }
    if (AI.Transition > 0 && AI.Transition <= Dt) AI.ShapeIn = 0;
    AI.Transition = std::max(0.f, AI.Transition - Dt);
    if (NewTouch || Change)
    {
        for (auto& Plan : AI.Team)
        {
            Plan.ReadIn = 0;
            Plan.ChannelRunner = -1;
        }
        AI.ShapeIn = 0;
        AI.Owner = Owner;
        AI.LastTouch = Ball.LastTouchPlayerIdx;
        AI.OnBall = 0;
        if (Owner < 0) AI.PreScannedPlayer = -1;
    }
    if (Owner >= 0) AI.OnBall += Dt;
    for (auto& Plan : AI.Team)
    {
        Plan.CombinationLeft = std::max(0.f, Plan.CombinationLeft - Dt);
        if (Plan.Passer < 0) continue;
        Plan.PassAge += Dt;
        const int I = Plan.Passer;
        const bool Wind = Owner == I && Players[I].WindTicks > 0;
        const bool InFlight = Owner < 0 && Ball.LastTouchPlayerIdx == I && ActivePass.bActive;
        if ((!Wind && !InFlight) || Plan.PassAge > Plan.Flight + 1.8f ||
            (Plan.Receiver >= 0 && Players[Plan.Receiver].Unavailable()))
        {
            Plan.Passer = Plan.Receiver = -1;
            Plan.Directed=false;
            AI.ShapeIn = 0;
        }
    }
    if (!HistoricalReplay() && Phase == EMatchPhase::LivePlay)
        for (int T = 0; T < 2; ++T)
        {
            auto& Plan = AI.Team[T];
            const auto& Claim = R.Claim[T];
            const bool Incoming = Owner < 0 && ActivePass.bActive && ActivePass.Team == T &&
                                  Plan.Receiver >= 0 && Plan.Receiver == Claim.Player && !Claim.ClosingOnly;
            const int Viewer = Incoming ? Plan.Receiver : (HolderTeam == T ? Owner : -1);
            CheckShoulder(*this,Plan.Look,Viewer,Claim.ContactSec);
        }
    if (--AI.ShapeIn <= 0)
    {
        AI.ShapeIn = 9;
        Vec3 Fall;
        float ArrivalSec = 0;
        if (!HistoricalReplay()) ReadNumbers(*this, AI);
        const bool Cross = !HistoricalReplay() && Tactics::BoxFlight(*this, Fall, ArrivalSec);
        for (int T = 0; T < 2; ++T)
        {
            auto& Plan = AI.Team[T];
            const auto& Setting = Config.Tactics[T];
            const bool Quick = Setting.Style == EPlayStyle::QuickCounter;
            const bool Long = Setting.Style == EPlayStyle::LongBall;
            const bool Wide = Setting.Style == EPlayStyle::WingPlay;
            const bool Short = Setting.Style == EPlayStyle::Possession;
            const int Margin = T ? AwayGoals - HomeGoals : HomeGoals - AwayGoals;
            const float Late = Unit((MatchMinutes - 61.f) / 26.f);
            const float Stale = Unit(float(Plan.Recycles) / 4.f);
            const float Chase = ClampF(-float(Margin), -1.f, 1.f) * Late;
            const float X = Ball.Pos.X * (T ? -HomeAttackDir : HomeAttackDir);
            const bool Counter = AI.Transition > 0 && X > -27.f && AI.Possession == Team;
            Plan.Risk = ClampF((Setting.Mentality - 55.f) * .017f + Chase * .57f, -1.f, 1.f);
            Plan.Press = Unit((Setting.Pressing - 10.f) / 85.f + .14f * Quick - .18f * Long + .13f * Chase);
            Plan.Tempo = Unit((Setting.Tempo - 10.f) / 85.f + .16f * Quick - .085f * Short + .1f * Chase);
            Plan.Width = ClampF(.99f + .006f * (Setting.Width - 54.f) + .17f * Wide - .065f * Short, .68f, 1.36f);
            Plan.Direct = ClampF(.82f * Long + .44f * Quick + .45f * (Quick && Counter) - .43f * Short +
                                     .35f * Plan.Risk + .51f * Stale,
                                 -1.f, 1.1f);
            Plan.Wide = Wide ? 1.f : 0.f;
            if (CoachActive(T)) ApplyCoach(T, Plan);
            if (!HistoricalReplay()) UseNumbers(*this, T, Plan);
            Plan.Line = OffsideLine(T);
            if (R.Contested || Team < 0 || (Owner < 0 && R.Advantage != Team && R.Kind != EBallSituation::Shot) ||
                (Owner >= 0 && HolderTeam != AI.Possession && !Confirmed))
                Plan.Phase = ETeamPhase::Contest;
            else if (Team == T)
                Plan.Phase = Counter   ? ETeamPhase::Counter
                             : X < -15 ? ETeamPhase::BuildUp
                             : X > 22  ? ETeamPhase::FinalThird
                                       : ETeamPhase::Advance;
            else
                Plan.Phase = AI.Transition <= 0 ? ETeamPhase::Block
                             : AI.Transition > 2.7f - 1.5f * Plan.Press && Plan.Press > .36f && X > -22
                                 ? ETeamPhase::CounterPress
                                 : ETeamPhase::Recover;
            if (!HistoricalReplay())
            {
                const float Dir = T ? -float(HomeAttackDir) : float(HomeAttackDir);
                ObserveLine(*this,T,Dir,Plan);
                const auto Cues = ReadPress(*this, T, Dir, Plan);
                if (Plan.DelayCounter != Cues.Delay || Plan.PressTrigger != Cues.Trigger) Plan.ReadIn = 0.f;
                Plan.DelayCounter = Cues.Delay;
                Plan.PressTrigger = Cues.Trigger;
                if (Cues.Delay && Plan.Phase == ETeamPhase::CounterPress)
                    Plan.Phase = ETeamPhase::Recover;
            }
            AssignShape(T);
            ScanReception(T);
            if (Alert || Plan.Phase == ETeamPhase::Contest || R.Kind == EBallSituation::Shot)
                AssignContest(T);
            else
                Plan.Second = -1;
            if (!HistoricalReplay())
            {
                const float Dir=T ? -float(HomeAttackDir) : float(HomeAttackDir);
                BreakForward(*this,AI,T,Dir);
                if (!Cross) StepTogether(*this, AI, T, Dir);
            }
            if (Cross) Tactics::GuardCross(*this, AI, T, Fall, ArrivalSec);
        }
    }
}

void FSimMatchWorld::AssignShape(int Team)
{
    using namespace Tactics;
    auto& Plan = AI.Team[Team];
    const int Begin = 11 * Team + 1, End = Begin + 10;
    const float Dir = Team ? -float(HomeAttackDir) : float(HomeAttackDir);
    const bool Fight = Plan.Phase == ETeamPhase::Contest;
    const float Edge = AI.Control.Share(Team);
    // After a direction-changing header the old team should already protect
    // depth, even though no player has secured the next touch yet.
    const int Preparing =
        Fight && !AI.Control.Contested && AI.Control.Advantage >= 0 ? AI.Control.Advantage : AI.Possession;
    const bool Attack = Ball.OwnerIdx >= 0 ? Players[Ball.OwnerIdx].Team == Team : Preparing == Team;
    const bool FromKeeper = Ball.OwnerIdx >= 0 && Players[Ball.OwnerIdx].Profile.bIsGK;
    const bool Counter = Plan.Phase == ETeamPhase::Counter;
    const bool Hunt = Plan.Phase == ETeamPhase::CounterPress;
    const bool Dropping = Plan.Phase == ETeamPhase::Recover;
    // Compare with the orders that were actually running, before rebuilding
    // the shape. Close calls favour continuity, but a new carrier or a fight
    // must be able to reassign every player on this very observation.
    const auto Previous = AI.Orders;
    const bool ContinueRun = !Fight && AI.Control.Stable && AI.OnBall > SimFixedDt;
    const auto Was = [&](int I, ETask Job) { return ContinueRun && Previous[I].Job == Job; };
    const int PrevCover = Plan.Cover;
    const int PrevPress = Plan.Presser;
    const int PrevLink = Plan.Link;
    Plan.Link = -1;
    Plan.Presser = Plan.Cover = -1;
    if (Ball.OwnerIdx >= 0) Plan.Chaser = -1;
    Vec3 Focus = Inside(Ball.Pos + Ball.Vel * (Ball.OwnerIdx >= 0 ? .12f : .34f)) * Dir;
    if (Ball.OwnerIdx < 0 && (Fight || AI.Control.Kind == EBallSituation::Aerial))
        Focus = Focus * .48f + Inside(AI.Control.Point) * (.52f * Dir);
    const float X = Focus.X, Y = Focus.Y;
    // Give a central dribbler space to shift the ball from foot to foot
    // without exchanging the two full-backs' duties on every touch.
    if (!ContinueRun || std::fabs(Y) > 1.65f || Plan.NearSide == 0.f) Plan.NearSide = Sign(Y);
    const float Side = Plan.NearSide;
    const bool Flank = std::fabs(Y) > 11.f;
    int Screens = 0;
    if (CoachActive(Team) && Coaches[Team].Move == ECoachMove::Create && Attack && X > 18.f)
        for (int I = Begin; I < End; ++I)
        {
            const auto& P = Players[I];
            if (!P.Unavailable() && P.Pos.X * Dir < X - 8.f && std::fabs(P.Pos.Y) < 18.f) ++Screens;
        }
    const bool PushBox = Screens >= 3 &&
                         (MatchMinutes < 75.f || (Team ? AwayGoals <= HomeGoals : HomeGoals <= AwayGoals));
    // Start the far-post and cutback runs earlier when recent attacks have stalled.
    // In central build-up, keep the wide route and give-and-go alive until
    // the carrier can realistically connect with the box on the next action.
    const float Approach = Flank ? 25.f : PushBox ? 24.f : 29.f + 1.6f * Plan.Wide - 1.5f * Plan.Direct;
    const bool Entry = !HistoricalReplay() && Attack && X > Approach && !FromKeeper &&
                       (Ball.OwnerIdx >= 0 || !Fight || Edge > .47f);
    const bool Box = Entry || (X > 25.f && Flank && (!Fight || Edge > .47f)) ||
                     (PushBox && Attack && !Fight && X > 21.f && std::fabs(Y) > 7.f);
    const auto Free = [&](int I)
    {
        const auto& P = Players[I];
        return !P.Unavailable() && P.StunTimer <= .15f && I != Ball.OwnerIdx && !P.WindTicks;
    };
    auto Assign = [&](int I, ETask Job, Vec3 Local, float Effort, int Mark = -1)
    {
        // At launch only the passer's current team can anticipate a specific pass.
        // Once released, a receiver can run beyond the previous line.
        const auto& P = Players[I];
        if (Attack && Job != ETask::Receive && Job != ETask::Carry)
        {
            const float Pace = std::max(0.f, P.Vel.X * Dir);
            float Buffer = .38f + 1.04f * (1.f - Ability(P.Profile.Positioning)) + .13f * Pace;
            if (!HistoricalReplay() && !Fight && Ball.OwnerIdx >= 0 && Plan.Line > 0 &&
                (Job == ETask::RunBehind || Job == ETask::GiveAndGo || Job == ETask::Overlap ||
                 Job == ETask::Underlap || BoxRun(Job)))
            {
                const float Timing = RunTiming(P);
                // A well-timed run can stay level before the kick. Braking
                // and offside at the actual foot contact are still physical.
                Buffer = .11f + .83f * (1.f - Timing) + Pace * (.17f - .11f * Timing);
                // Attack the space on the blind side as the passer opens
                // his body. A retreating back line should carry the run
                // forward, not leave every striker jogging a metre behind.
                const auto& Feeder = Players[Ball.OwnerIdx];
                if (Feeder.Team == Team && Plan.Line > 5.f && Plan.Line < 44.f &&
                    Local.X > Plan.Line - 2.4f && P.Pos.X * Dir > Plan.Line - 6.f &&
                    Feeder.Pos.X * Dir < Plan.Line - 3.8f && Facing(Feeder, {Dir, 0, 0}) > .22f &&
                    !Feeder.Profile.bIsGK && !Feeder.WindTicks && AI.OnBall < 1.25f)
                {
                    const float Closing = std::max(0.f, Pace - Plan.SeenSpeed);
                    const float Cushion = .06f + .24f * (1.f - Timing) + .09f * Closing;
                    const float Move = ClampF(Plan.SeenSpeed * .21f, -.7f, 1.4f);
                    Buffer = Cushion - Move;
                    Local.X = std::max(Local.X, Plan.Line - Buffer);
                }
            }
            Local.X = std::min(Local.X, std::max(-.5f, Plan.Line - Buffer));
        }
        AI.Orders[I] = {Inside(Local * Dir, 1.1f), Job, Effort, Mark};
    };
    int Central = 0, SteppingCB = -1;
    for (int I = Begin; I < End; ++I)
    {
        if (Players[I].Unavailable() || !CentreBack(Players[I])) continue;
        ++Central;
        if (Players[I].Profile.RoleCode == 1) SteppingCB = I;
    }
    // Compress the original board around the play, retaining user spacing,
    // asymmetries and the number of defenders instead of assigning by slot number.
    const float Urgency = Plan.Press + .19f * Hunt - .24f * Dropping;
    float Base = Attack ? ClampF(.59f * X + 3.f + 4.8f * Plan.Risk, -30, 25)
                        : ClampF(.59f * X - 11.f + 11.f * Urgency + 4.f * Plan.Risk, -34, 14);
    if (Fight)
    {
        const float Neutral = ClampF(.6f * X - 4.2f + (Edge - .5f) * 10.f, -32.f, 20.f);
        Base = LerpF(Base, Neutral, Attack ? .62f : .48f);
    }
    const float Depth = Attack ? .66f : .52f;
    const FLineRead Line = !HistoricalReplay() && !Attack && !Fight ? BackLine(*this, Team, Plan, Dir) : FLineRead{};
    for (int I = Begin; I < End; ++I)
    {
        auto& P = Players[I];
        auto& Order = AI.Orders[I];
        Order = {};
        if (P.Unavailable()) continue;
        const float Ax = P.StandIn.Active() ? P.StandIn.X : P.AnchorNormX * 105.f;
        const float Ay = P.ShapeY() * 68.f;
        const bool BallSide = Ay * Side > 0;
        const bool Reassigned = P.StandIn.Active() &&
            !((CentreBack(P) && P.Profile.Pos == "CB") ||
              (Striker(P) && (P.Profile.Pos == "CF" || P.Profile.Pos == "SS")) ||
              (FullBack(P) && (P.Profile.Pos == "LB" || P.Profile.Pos == "RB")) ||
              (Pivot(P) && P.Profile.Pos == "DMF"));
        const int Role = Reassigned ? (CentreBack(P) || FullBack(P) || Pivot(P) ? 2 : 0) : P.Profile.RoleCode;
        const auto Detail = Reassigned ? ERoleDetail::Default : P.Profile.RoleDetail;
        float TX = Base + Ax * Depth, TY = Ay;
        float Effort = .67f;
        ETask Job = ETask::Shape;
        if (Attack)
        {
            TY = Ay * Plan.Width + Y * (std::fabs(Ay) > 16.f ? .09f : .18f);
            TX += Role == 1 ? 3.5f : Role == 2 ? -2.3f : Role == 3 ? -1.f : 0.f;
            if (CentreBack(P))
            {
                TX = std::min(TX, X > 0 ? 8.f : X + 1.2f);
                TY = Ay * (X < -10 ? 1.37f : .86f) + .20f * Y;
                Job = ETask::Guard;
                if (FromKeeper && X < -30.f)
                {
                    // Split across the box. Do not follow a goalkeeper who
                    // has just made a save all the way back to the goal line.
                    TX = ClampF(X + 9.5f, -39.f, -27.f);
                    TY = ClampF(Ay * 1.62f, -15.5f, 15.5f) + .15f * Y;
                    if (Central >= 3 && std::fabs(Ay) < 4.f) TX += 5.f;
                    Effort = .89f;
                }
                if (I == SteppingCB && X > 9.f && (Central >= 3 || Plan.Risk > .45f))
                {
                    TX = std::min(20.f, X - 7.f);
                    TY = Ay * .67f + .18f * Y;
                    Job = ETask::Support;
                }
            }
            else if (Pivot(P))
            {
                TX = ClampF(TX, X - 24.f, std::max(X - 10.f, -19.f));
                TY = Ay * .82f + .28f * Y;
                if (Detail == ERoleDetail::DeepBuilder)
                {
                    TX = std::max(-36.f, X - 8.f);
                    TY -= Side * 5.f;
                }
                Job = ETask::Guard;
            }
            else if (FullBack(P))
            {
                const bool Join = Role != 2 && (!Fight || Edge > .58f) && BallSide && X > -13.f &&
                                  (Central >= 2 || Plan.Risk > .5f);
                if (Role == 3)
                {
                    TY = Ay * .45f + Y * .15f;
                    TX += 5.5f;
                }
                else if (Join)
                {
                    TX = std::max(TX, X - 5.f);
                    if (Flank && X < 38.f && Plan.Risk > -.55f)
                    {
                        const bool InsideRun = std::fabs(Y) > 23.f;
                        TX = X + 8.f + 3.f * Plan.Wide;
                        TY = Side * (InsideRun ? 15.5f : 28.5f);
                        Job = InsideRun ? ETask::Underlap : ETask::Overlap;
                        Effort = .96f;
                    }
                }
                else
                {
                    TY = Ay * .66f + Y * .22f;
                    Job = ETask::Guard;
                }
            }
            else if (Winger(P) || std::fabs(Ay) > 19.f)
            {
                const bool Invert = Winger(P) && (Role == 1 || P.Profile.Traits.CutInside);
                const float Pinch = Unit((X + 7.f) / 38.f) * (BallSide ? 5.f : 8.f);
                TY = Sign(Ay) * ClampF(std::fabs(Ay) * Plan.Width + (Invert ? -6.f : 1.0f) - Pinch, 8.f, 29.f);
                TX += BallSide ? 1.f : 3.f;
                if (Central >= 3 && !Winger(P) && X < 0) TX -= 3.f;
                if (Detail == ERoleDetail::RoamingWing)
                {
                    TY = Sign(Ay) * LerpF(std::fabs(TY), 10.f, BallSide ? .63f : .83f);
                    TX -= BallSide ? 4.5f : 0.f;
                }
            }
            // Do not send both number eights to the last line at once.
            if (Detail == ERoleDetail::DeepBuilder && !Pivot(P)) TX = std::min(TX, X - 4.5f);
            if (Detail == ERoleDetail::ClassicTen)
            {
                TX = std::min(TX, X + 6.f);
                TY *= .68f;
            }
            if (Detail == ERoleDetail::LateArrival)
            {
                TX = X < 21.f ? std::min(TX, X + 1.5f) : std::max(TX, 33.f);
            }
            const bool LateRun = Role == 1 && !CentreBack(P) && !FullBack(P) &&
                                 Detail != ERoleDetail::LateArrival &&
                                 (!BallSide || X > 23.f || (Counter && Plan.Direct > .35f));
            const bool Runner = Striker(P) || Winger(P) || LateRun;
            if (Runner)
            {
                const bool Check =
                    Role == 5 || Role == 3 || (Detail == ERoleDetail::RoamingWing && BallSide && !Counter);
                TX = Check ? LerpF(TX, X + 8.f, .46f)
                           : std::max(TX, std::min(Plan.Line, X + 14.f + 4.f * Plan.Direct + 4.f * Counter));
                if (!Check && (!Fight || Edge > .42f) && (Counter || X > 0 || Plan.Line < TX + 4.f))
                {
                    Job = ETask::RunBehind;
                    Effort = .89f + .09f * Counter;
                    if (Striker(P) && std::fabs(Ay) < 5.f)
                    {
                        // Move to the less occupied shoulder of the last defender.
                        const float DepthX = std::min(TX, Plan.Line - 1.4f);
                        const float A = Space(*this, Team, Vec3(DepthX, 5, 0) * Dir, .22f);
                        const float B = Space(*this, Team, Vec3(DepthX, -5, 0) * Dir, .22f);
                        TY = Flank ? Side * 3.f
                                   : (std::fabs(A - B) < 1.4f ? Sign(P.Pos.Y * Dir) : Sign(A - B)) * 5.f;
                    }
                }
            }
            if (Detail == ERoleDetail::BoxFinisher && X > 18.f)
            {
                TX = std::max(TX, 43.f);
                TY = ClampF(TY, -3.5f, 3.5f);
            }
            if (Plan.Recycles >= 2 && Detail != ERoleDetail::DeepBuilder && Detail != ERoleDetail::ClassicTen &&
                !Holding(P) && !FullBack(P) && !Runner && P.ShapeY() * Side < 0.f)
            {
                TX = std::max(TX, X + 12.f);
                TY = -Side * 9.f;
                Job = ETask::RunBehind;
                Effort = .94f;
            }
            if (TX > 46.f) TX = 46.f;
            // Check off a marker into a nearby pocket between lines. Compare
            // both sides of the assigned channel to avoid pulling a winger
            // through the centre or abandoning the rest defence.
            if (!Holding(P) && !FullBack(P) && (Job == ETask::Shape || Job == ETask::RunBehind))
            {
                const float Shoulder = std::min(Plan.Line - .8f, TX);
                const Vec3 Origin(Shoulder, TY, 0);
                const float Marked = Space(*this, Team, Origin * Dir, .32f);
                if (Marked < 5.5f)
                {
                    float Best = Marked + .85f;
                    for (float Offset : {-3.6f, 3.6f})
                    {
                        const Vec3 Test =
                            Inside(Origin + Vec3(Job == ETask::Shape ? -1.8f : 0.f, Offset, 0), 2.3f);
                        const float Opening = Space(*this, Team, Test * Dir, .32f);
                        const float Toward = Vec3::Dot2D(P.Vel, (Test * Dir - P.Pos).Norm2D());
                        float Value = std::min(6.f, Opening) + .10f * Toward;
                        if (std::fabs(Test.Y) > 23.f) Value -= .8f * (1.f - Plan.Wide);
                        if (Value > Best)
                        {
                            Best = Value;
                            TX = Test.X;
                            TY = Test.Y;
                        }
                    }
                }
            }
        }
        else
        {
            const float Read = Ability(P.Profile.DefAwareness);
            // The far side narrows before the line drops. Do not leave a
            // five-back's wing-backs on the touchline when the box is threatened.
            TY = Ay * (.76f - .14f * Unit(-X / 38.f)) * ClampF(Plan.Width, .87f, 1.12f) + Y * (.23f + .11f * Read);
            if (CentreBack(P) || FullBack(P))
            {
                TX = std::max(-46.f, TX);
                if (Dropping) TX -= 1.8f * Read;
                if (Line.Cover > 0)
                {
                    const float React = (.58f + .42f * Read) * P.Profile.ProficiencyMul;
                    const float Up = std::min(X - 3.2f, Line.Depth + 3.2f);
                    const float Back = std::max(-45.5f, Line.Depth - 3.6f);
                    TX = LerpF(TX, std::max(TX, Up), Line.Advance * React);
                    TX = LerpF(TX, std::min(TX, Back), Line.Drop * React);
                }
                if (!BallSide) TY *= .83f;
            }
            else if (Ax > 0)
                TX -= 2.f * Read;
            Effort = (TX + 2.f < P.Pos.X * Dir ? .86f : .65f) + .07f * Read;
            if (Dropping || (P.Pos.X * Dir > X + 4 && X < 0)) Effort = .98f;
        }
        const auto& Coach = Coaches[Team];
        if (!Fight && CoachActive(Team))
        {
            if (Coach.Move == ECoachMove::Shield && Ay * Coach.Side > 0 && FullBack(P))
            {
                // Protect the exposed channel in both phases. Leave the far outlet intact.
                if (Attack && X > -20.f) {
                    TX = std::min(TX, std::max(-41.f, X - 7.f));
                    Job = ETask::Guard;
                    Effort = .73f;
                } else if (!Attack) {
                    TX = std::max(-47.f, TX - (Coach.Alternative ? 4.f : 2.f));
                    // Recover goal-side first. Do not follow a wide
                    // runner away from the box on an inside cut.
                    if (Y * Coach.Side > 15.f && X > -30.f)
                        TY += Coach.Side * (Coach.Alternative ? 1.f : 2.f);
                    else if (X < -25.f)
                        TY = ClampF(TY, -14.f, 14.f);
                }
            }
            if (Coach.Move == ECoachMove::Escape && Attack && X < -22 && Side == Coach.Side)
            {
                if (Pivot(P) && std::fabs(Ay) < 12 && !Coach.Alternative)
                {
                    TY = ClampF(TY + Side * 3.f, -9.f, 9.f);
                    TX = std::max(TX, X + 5.f);
                }
                if (Winger(P) && !BallSide) TY = Sign(Ay) * std::max(19.f, std::fabs(TY));
                if (FullBack(P) && !BallSide) {
                    TX = ClampF(X + 7.f,-34.f,-12.f);
                    TY = Sign(Ay) * (Coach.Alternative ? 24.f : 18.f);
                }
            }
            if (PushBox && Attack && X > 18.f && !BallSide &&
                (Winger(P) || Detail == ERoleDetail::LateArrival) && !Pivot(P))
            {
                TX += 3.f;
                TY *= .82f;
            }
        }
        if (Reassigned && P.StandIn.Job == EStandIn::Middle && !Attack)
        {
            // Protect the channel in front of the back line instead of
            // leaving a winger marooned beyond midfield after a turnover.
            TX = std::min(TX, Base + 6.2f);
            if (X < -6.f) Effort = std::max(Effort, .84f);
        }
        Assign(I, Job, {TX, TY, 0}, Effort);
    }

    if (Attack)
    {
        const int Owner = Ball.OwnerIdx;
        if (Owner >= Begin && Owner < End) Assign(Owner, ETask::Carry, Focus, 1);
        if (Plan.Receiver >= Begin && Plan.Receiver < End && Free(Plan.Receiver) &&
            (Ball.OwnerIdx >= 0 || Plan.Chaser == Plan.Receiver || Edge > .38f))
        {
            Vec3 To = Plan.Destination * Dir;
            if (Owner >= 0)
            {
                auto& M=Players[Plan.Receiver];
                float Gate=0, Until=0;
                if (!HistoricalReplay() && TimeReceiver(*this,M,Dir,Plan,Gate,Until))
                {
                    // Aim beyond the line, but the steering limit below still
                    // constrains the approach to the visible release instant.
                    To.X = std::min(To.X,Gate+std::min(3.4f,TopSpeed(M)*.42f));
                }
                else To.X = std::min(To.X, Plan.Line - .42f);
            }
            Assign(Plan.Receiver, ETask::Receive, To, 1);
        }
        // Fill the near, far and cutback lanes once each. Match on actual
        // arrival cost and finishing role; never promote a holding player.
        if (Box)
        {
            const ETask Jobs[] = {ETask::NearPost, ETask::FarPost, ETask::Cutback};
            Vec3 Targets[] = {{44.f, Side * 4.f, 0}, {43.f, -Side * 5.3f, 0}, {36.f, Side * 1.6f, 0}};
            if (Entry) FillArea(Targets, Focus, Side);
            Vec3 Occupied[3]{};
            // Do not make a deep playmaker or a second winger sprint all the
            // way across the pitch to occupy the same lane as the receiver.
            const bool KeepWidth = Entry && !Flank && X < 35.5f && !PushBox && Plan.Wide > .5f;
            for (int Zone = 0; Zone < 3; ++Zone)
            {
                int Winner = -1;
                float Best = 100;
                for (int I = Begin; I < End; ++I)
                {
                    const auto& P = Players[I];
                    if (!Free(I) || Holding(P) || FullBack(P) || I == Plan.Receiver) continue;
                    const auto Job = AI.Orders[I].Job;
                    if (Job == ETask::NearPost || Job == ETask::FarPost) continue;
                    float Cost = (P.Pos - Targets[Zone] * Dir).Len2D() - .055f * P.Profile.Positioning;
                    if (Entry)
                    {
                        if (KeepWidth && Winger(P) && P.ShapeY() * Side > 0.f) continue;
                        if (Zone == 2 && (P.Pos - Focus * Dir).Len2D() > 22.f) continue;
                        if (Zone != 2 && P.Profile.RoleDetail == ERoleDetail::DeepBuilder) continue;
                        const float Skill = Zone == 2 ? P.Profile.FirstTouch : P.Profile.Finishing;
                        Cost += .65f * Arrival(P, Targets[Zone] * Dir) - 2.4f * TechniqueLevel(Skill);
                    }
                    if (Was(I, Jobs[Zone])) Cost -= 2.f;
                    if (Zone == 0 && Striker(P)) Cost -= 6.f;
                    if (PushBox)
                    {
                        const auto& A = P.Profile;
                        const float Fit = Zone == 2 ? (A.ShortPass + A.BallControl) * .5f :
                            Plan.Wide ? .5f * (A.Heading + A.Jumping) : .5f * (A.Finishing + A.Positioning);
                        Cost -= .09f * (Fit - 65.f);
                    }
                    if (Zone == 0 && P.Profile.RoleDetail == ERoleDetail::BoxFinisher) Cost -= 4.f;
                    if (Zone == 2 && P.Profile.RoleDetail == ERoleDetail::LateArrival) Cost -= 5.f;
                    if (Zone == 1 && P.ShapeY() * Side < 0) Cost -= 4.f;
                    if (Zone == 2 && !Striker(P)) Cost -= 4.f;
                    if (Cost < Best)
                    {
                        Winner = I;
                        Best = Cost;
                    }
                }
                if (Winner >= 0)
                {
                    Vec3 At = Targets[Zone];
                    if (Entry && Owner >= 0)
                        At = FindPocket(*this, Players[Winner], Zone, At, Dir, Plan.Line, Previous[Winner], Occupied);
                    Assign(Winner, Jobs[Zone], At, .98f);
                    Occupied[Zone] = AI.Orders[Winner].Target;
                }
            }
        }
        if (Owner >= 0 && !Players[Owner].Profile.bIsGK && Plan.CombinationLeft > 0 &&
            Owner == Plan.LastReceiver && Plan.LastPasser >= Begin && Plan.LastPasser < End)
        {
            const int I = Plan.LastPasser;
            const auto& P = Players[I];
            if (Free(I) && !Holding(P) && !FullBack(P) && !(Entry && BoxRun(AI.Orders[I].Job) && X > 31) &&
                X < 33 && X > -23 &&
                P.Profile.RoleDetail != ERoleDetail::DeepBuilder &&
                P.Profile.RoleDetail != ERoleDetail::ClassicTen && (P.Pos - Ball.Pos).Len2D() < 19 &&
                Plan.ExchangeCount < 2)
            {
                Vec3 Run = P.Pos * Dir;
                Run.X = std::max(Run.X + 7.f, X + 4.5f);
                Run.Y += Sign(Run.Y - Y) * 2.6f;
                if (Space(*this, Team, Run * Dir, .32f) > (Was(I, ETask::GiveAndGo) ? 1.85f : 2.4f))
                    Assign(I, ETask::GiveAndGo, Run, .95f);
            }
        }
        // A single midfielder or near winger checks into a visible pocket
        // beyond the first press. Leave the striker to pin the last line.
        // Keep the same runner if two offers are of comparable quality.
        if (!Box && !Fight && !FromKeeper && X > -33.f && X < 23.f && Plan.Line > X + 7.f)
        {
            Vec3 Spot;
            float Best = .32f;
            const auto Eligible = [&](int I)
            {
                const auto& P = Players[I];
                return Free(I) && I != Plan.Receiver && I != Plan.Chaser && !Holding(P) && !FullBack(P) &&
                       !Striker(P) && AI.Orders[I].Job != ETask::GiveAndGo &&
                       !(Winger(P) && (Plan.Wide || P.ShapeY() * Side < 0));
            };
            // Check the existing offer itself, not just a new grid centred
            // on the moving ball. Discard it as soon as the lane closes.
            if (PrevLink >= Begin && PrevLink < End && Was(PrevLink, ETask::BetweenLines) &&
                Eligible(PrevLink))
            {
                const auto Here = Previous[PrevLink].Target;
                const Vec3 At = Here * Dir;
                const float Ahead = At.X - X;
                const float Range = (At - Focus).Len2D();
                const float Time = Arrival(Players[PrevLink], Here);
                if (Ahead > 5.f && Ahead < 17.f && At.X < Plan.Line - .65f && Time < 2.1f &&
                    Range < 19.f && Space(*this, Team, Here, .4f) > 2.f &&
                    Lane(*this, Team, Ball.Pos, Here, Range / 16.f, .19f, false) > .45f)
                {
                    Plan.Link = PrevLink;
                    Spot = At;
                    Best = .67f - .11f * Time;
                }
            }
            for (float Gain : {9.f, 14.f})
                for (float Across : {-10.f, -4.8f, 4.8f, 10.f})
                {
                    const Vec3 At(std::min(Plan.Line - 1.65f, X + Gain), Y + Across, 0);
                    if (std::fabs(At.Y) > 20.f) continue;
                    const Vec3 World = At * Dir;
                    const float Gap = Space(*this, Team, World, .4f);
                    if (Gap < 2.3f) continue;
                    const float Clear = Lane(*this, Team, Ball.Pos, World, (At - Focus).Len2D() / 16.f, .19f, false);
                    if (Clear < .55f) continue;
                    const float Open = .39f * Clear + .31f * Unit((Gap - 2.f) / 5.f) + .016f * (At.X - X);
                    for (int I = Begin; I < End; ++I)
                    {
                        const auto& P = Players[I];
                        if (!Eligible(I)) continue;
                        const float Time = Arrival(P, World);
                        if (Time > (Was(I, ETask::BetweenLines) ? 2.10f : 1.85f)) continue;
                        const float Pull = (World - AI.Orders[I].Target).Len2D();
                        const float Value = Open - .22f * Time - .012f * Pull + .14f * (I == PrevLink) +
                                            .10f * Ability(P.Profile.Positioning);
                        if (Value > Best)
                        {
                            Best = Value;
                            Plan.Link = I;
                            Spot = At;
                        }
                    }
                }
            if (Plan.Link >= 0) Assign(Plan.Link, ETask::BetweenLines, Spot, .91f);
        }
        // Offer a staggered pair of outlets. A passer holding an open channel
        // can also attract a marker to release the player in the next lane.
        if (!Box)
        {
            const bool Pressed = BuildoutReview >= 2 && Owner >= Begin && Owner < End &&
                Ball.Pos.X * Dir < -30.f && Space(*this, Team, Ball.Pos, .11f) < 4.f;
            // Start to open the next triangle while our pass is still on
            // its way. Only the receiving team can use its own pass ticket.
            const bool Incoming = BuildoutReview >= 2 && Owner < 0 && Plan.Receiver >= Begin &&
                Plan.Receiver < End && Plan.Passer >= Begin && AI.Control.Kind == EBallSituation::GroundPass &&
                AI.Control.Claim[Team].Player == Plan.Receiver && !AI.Control.Claim[Team].ClosingOnly &&
                Plan.Destination.X * Dir < -30.f && Space(*this, Team, Plan.Destination, .28f) < 4.f;
            const Vec3 Origin = Incoming ? Plan.Destination : Ball.Pos;
            const Vec3 Anchor = Origin * Dir;
            for (int SideIdx = 0; SideIdx < 2; ++SideIdx)
            {
                const float Wing = SideIdx ? -Side : Side;
                int Winner = -1;
                float Best = 23.f;
                Vec3 Spot;
                for (int I = Begin; I < End; ++I)
                {
                    const auto& P = Players[I];
                    if (!Free(I) || I == Plan.Receiver || CentreBack(P) || Striker(P) ||
                        (AI.Orders[I].Job != ETask::Shape && !(Pivot(P) && AI.Orders[I].Job == ETask::Guard)))
                        continue;
                    const auto& A = P.Profile;
                    const float Gap = 7.4f + 2.4f * Plan.Direct;
                    const float SX = Pivot(P) || A.RoleDetail == ERoleDetail::DeepBuilder ? -6.f
                                     : SideIdx                                            ? 8.f
                                                                                          : 3.f;
                    Vec3 At = Inside({X + SX, Y + Wing * Gap, 0}, 2.f);
                    if (std::fabs(At.Y - Y) < 3.f) continue;
                    At = At * .70f + AI.Orders[I].Target * (Dir * .30f);
                    if (Pressed || Incoming)
                    {
                        // Open a diagonal on either side. Never move a pivot
                        // out of the last central screen to chase a wide pass.
                        if (Pivot(P) && std::fabs(Anchor.Y) > 15.f && std::fabs(P.Pos.Y) < 9.f) continue;
                        float BestSpot = -100.f;
                        for (float OffsetX : {3.5f, 9.f, -3.f})
                        {
                            Vec3 Test = Inside({Anchor.X + OffsetX, Anchor.Y + Wing * (OffsetX > 6.f ? 6.f : 8.f), 0}, 2.f);
                            if (std::fabs(Test.Y - Anchor.Y) < 3.f || (OffsetX < 0 && std::fabs(Test.Y) < 14.f)) continue;
                            const float D = (Test * Dir - Origin).Len2D();
                            const float Clear = Lane(*this, Team, Origin, Test * Dir, D / 15.f, .16f, false);
                            const float Value = 5.f * Clear + std::min(5.f, Space(*this, Team, Test * Dir, .32f))
                                - .32f * (Test * Dir - P.Pos).Len2D() + .09f * OffsetX;
                            if (Value > BestSpot) { BestSpot = Value; At = Test; }
                        }
                        if (BestSpot < -90.f) continue;
                    }
                    const float D = (At - P.Pos * Dir).Len2D();
                    const float Merit = D - .034f * A.Vision + (A.RoleCode == 3 ? -2.f : 0.f) -
                                        .56f * std::min(6.f, Space(*this, Team, At * Dir, .24f)) +
                                        std::fabs(AI.Orders[I].Target.Y * Dir - At.Y) * .42f -
                                        (Was(I, ETask::Support) && (Previous[I].Target - At * Dir).Len2D() < 6.f
                                             ? 2.1f : 0.f);
                    if (Merit < Best)
                    {
                        Winner = I;
                        Spot = At;
                        Best = Merit;
                    }
                }
                if (Winner >= 0) Assign(Winner, ETask::Support, Spot, (Pressed || Incoming) ? .97f : .81f);
            }
        }
        // A brief local contest should not cancel a remote run already in
        // motion. Assign rechecks the offside line. Contest helpers and the
        // optional tactical template still have the final say.
#ifdef YF_TRANSITION_REVIEW
        if (TransitionReview >= 2)
#endif
        if (AI.Control.NearReception && AI.Control.Advantage == Team)
        {
            for (int I = Begin; I < End; ++I)
            {
                const auto& P = Players[I];
                const auto& Old = Previous[I];
                const auto Job = AI.Orders[I].Job;
                if (!Free(I) || I == Plan.Chaser || I == Plan.Receiver || I == Plan.Link ||
                    (P.Pos - AI.Control.Point).Len2D() < 12.f || (P.Pos - Ball.Pos).Len2D() < 12.f ||
                    (Job != ETask::Shape && Job != ETask::RunBehind))
                    continue;
                if (Old.Job != ETask::RunBehind && Old.Job != ETask::Overlap && Old.Job != ETask::Underlap &&
                    Old.Job != ETask::BetweenLines && Old.Job != ETask::Support)
                    continue;
                if (Vec3::Dot2D(P.Vel, Old.Target - P.Pos) > 0.f)
                    Assign(I, Old.Job, Old.Target * Dir, Old.Effort);
            }
        }
        // Keep one defender between the carrier and goal. Do not pull
        // the intended receiver or a midfielder out of a build-up triangle.
        if (CoachActive(Team) && Coaches[Team].Move != ECoachMove::Base && ContinueRun &&
            !FromKeeper && X < -25.f)
        {
            const Vec3 Screen(std::max(-48.f, X - 3.f), Flank ? Side * 2.f : -Side * 6.f, 0);
            int Guard = -1;
            float Cost = 100.f;
            for (int I = Begin; I < End; ++I)
            {
                const auto& P = Players[I];
                if (!Free(I) || I == Plan.Receiver || I == Plan.Chaser || !CentreBack(P) ||
                    AI.Orders[I].Job != ETask::Guard) continue;
                const float D = Arrival(P, Screen * Dir);
                if (D < Cost) { Cost = D; Guard = I; }
            }
            if (Guard >= 0) Assign(Guard, ETask::Guard, Screen, .94f);
        }
        if (!HistoricalReplay() && !FromKeeper)
        {
            OfferWidth(*this, AI, Team, Focus, Dir);
            ProtectTransition(*this, AI, Team, Focus, Dir);
        }
        if (Config.bEnableTeamShapeTemplates) ApplyTeamShapeTemplates(Team);
        return;
    }

    // Pressure, cover and marking are exclusive. A defender forced out of the
    // line hands the inside lane to a different player.
    if (Ball.OwnerIdx >= 0)
    {
        int Primary = -1, Second = -1;
        float Best = 100;
        const auto& Holder = Players[Ball.OwnerIdx];
        const Vec3 Meet = Inside(Ball.Pos + Holder.Vel * .26f);
        const auto& Challenge = AI.Control.Claim[Team];
        // A cover player may arrive before the original presser when the
        // ball spills across the duel. Hand the press over on this tick.
        for (int I = Begin; I < End; ++I)
        {
            const auto& P = Players[I];
            if (!Free(I)) continue;
            if (I == Challenge.Player && (Challenge.ControlSec <= .32f || AI.Control.Contested ||
                                          AI.Control.Kind == EBallSituation::Loose))
            {
                Primary = I;
                break;
            }
            float Cost = Arrival(P, Meet) - .23f * Ability(P.Profile.DefEngagement) -
                         (P.Profile.RoleCode == 6 ? .17f : 0.f) - (PrevPress == I ? .31f : 0.f);
            if (CentreBack(P) && X > -20) Cost += .38f;
            if (Cost < Best)
            {
                Best = Cost;
                Primary = I;
            }
        }
        if (Primary >= 0)
        {
            Plan.Presser = Primary;
            if (PrevPress != Primary) Plan.ReadIn = 0;
            const float Range = (Players[Primary].Pos - Ball.Pos).Len2D();
            const bool Jump = Hunt || X < -16.f || Range < 6.f + 7.f * Plan.Press ||
                              (Flank && Plan.Press > .42f) || Plan.Press > .73f || X < 10;
            Vec3 Close = Meet * Dir;
            if (Holder.HoldTime > 0 || (!HistoricalReplay() && DroppingToKick(Holder)))
            {
                // While a save is held, screen a passing lane. Close the
                // keeper himself only once the ball comes back into play.
                const auto Homeward = (Vec3(-PitchHalfX, 0, 0) - Close).Norm2D();
                Close += Homeward * (8.4f - 3.1f * Plan.Press);
            }
            else if (Plan.DelayCounter)
            {
                const Vec3 Goal(-PitchHalfX, 0, 0);
                Close += (Goal - Close).Norm2D() * ClampF(.48f * Range, 2.1f, 5.8f);
            }
            else if (Plan.PressTrigger && Range > 3.4f)
                Close.Y -= Side * ClampF(.14f * Range, .58f, 1.80f);
            else if (!Jump)
                Close.X -= std::min(7.f, .46f * Range);
            else if (Range > 3.f)
                Close.Y -= Side * std::min(1.4f, Range * .11f);
            Assign(Primary, ETask::Press, Close, Jump ? .87f + .12f * Plan.Press : .68f, Ball.OwnerIdx);
            Vec3 Cover = Focus + (Vec3(-PitchHalfX, 0, 0) - Focus).Norm2D() * (Hunt ? 3.8f : 5.8f);
            // Screen the most dangerous short forward outlet instead of also tackling.
            float Danger = 0;
            int Opp = -1;
            for (int J = (1 - Team) * 11 + 1; J < (2 - Team) * 11; ++J)
            {
                const auto& M = Players[J];
                if (M.Unavailable() || J == Ball.OwnerIdx) continue;
                const Vec3 R = M.Pos * Dir - Focus;
                const float D = R.Len2D();
                const bool Screened = PrevCover >= 0 && Was(PrevCover, ETask::Cover) &&
                                      Previous[PrevCover].Opponent == J;
                if (D < (Screened ? 2.6f : 3.f) || D > (Screened ? 20.f : 19.f) || R.X > (Screened ? 3.f : 2.f))
                    continue;
                const float Score = 1.8f - D * .045f - std::fabs(M.Pos.Y) * .025f -
                                    R.X * .032f + .09f * Screened;
                if (Score > Danger)
                {
                    Cover = Focus + R * ClampF((Hunt ? 3.9f : 6.4f) / D, .30f, .80f);
                    Danger = Score;
                    Opp = J;
                }
            }
            if (BuildoutReview >= 2 && AI.Transition > 0 && X < -27.f)
            {
                // The first defender still closes. Keep the second inside
                // the ball until the central route is screened.
                const Vec3 Goal(-PitchHalfX, 0, 0);
                const Vec3 Screen = Focus + (Goal - Focus) * .36f;
                Cover.X = std::max(-49.f, std::min(Cover.X, Screen.X));
                Cover.Y = ClampF(Cover.Y, -6.f, 6.f);
                if (Opp >= 0 && (Cover - Players[Opp].Pos * Dir).Len2D() > 8.f) Opp = -1;
            }
            // During a turnover on the flank, keep the central screen
            // until the ball can enter the area. An early chase to the
            // corner here would undo the protection assigned just above.
            const bool RecoverInside = BuildoutReview >= 2 && AI.Transition > 0 && X >= -36.f;
            if (!HistoricalReplay() && !RecoverInside && X < -30.f && std::fabs(Y) < 21.f && !FromKeeper)
            {
                Cover = CutbackCover(*this, Team, Focus, Dir);
                Opp = -1;
            }
            Best = 100;
            for (int I = Begin; I < End; ++I)
            {
                if (!Free(I) || I == Primary) continue;
                const auto& P = Players[I];
                const float Cost = Arrival(P, Cover * Dir) - Ability(P.Profile.DefAwareness) * .29f +
                                   (CentreBack(P) && X > -15 ? .36f : 0.f) -
                                   (Was(I, ETask::Cover) ? .28f : 0.f);
                if (Cost < Best)
                {
                    Best = Cost;
                    Second = I;
                }
            }
            if (Second >= 0)
            {
                Plan.Cover = Second;
                Assign(Second, ETask::Cover, Cover, .89f, Opp);
            }
        }
    }

    // Track high-value runs goal-side without dragging several defenders to
    // one man. Unmatched players keep the line and close the weak half-space.
    // A player crossing a zonal boundary by centimetres should not
    // repeatedly exchange markers. Allow one running stride at the seam.
    uint32_t Followed = 0;
    for (int I = Begin; I < End; ++I)
        if (Was(I, ETask::Mark) && Previous[I].Opponent >= 0 && Previous[I].Opponent < 22 && Free(I) &&
            I != Plan.Presser && I != Plan.Cover)
            Followed |= 1u << Previous[I].Opponent;
    uint32_t Taken = 0;
    for (int J : Tactics::ThreatOrder(*this, Team, Dir, Focus))
    {
        const auto& M = Players[J];
        if (M.Unavailable() || J == Ball.OwnerIdx) continue;
        Vec3 Runner = (M.Pos + M.Vel * .37f) * Dir;
        const float Seam = (Followed & (1u << J)) ? 1.6f : 0.f;
        if (Runner.X > std::min(5.f, X + 10.f) + Seam || std::fabs(Runner.Y) > 28.f + Seam) continue;
        float Best = 17.f;
        int Mark = -1;
        Vec3 GoalSide = Runner + (Vec3(-PitchHalfX, 0, 0) - Runner).Norm2D() * (Runner.X < -31 ? 1.65f : 2.65f);
        if (!HistoricalReplay() && Runner.X < -34.f && X < -29.f && std::fabs(Runner.Y) < 15.f)
        {
            const Vec3 InsideGoal = (Vec3(-PitchHalfX, 0, 0) - Runner).Norm2D();
            const Vec3 Between = Focus - Runner;
            const float Shield = Unit((std::fabs(Y) - 3.f) / 8.f);
            GoalSide = Runner + InsideGoal * (1.26f - .52f * Shield);
            if (Between.Len2D() > 2.f) GoalSide += Between.Norm2D() * (.81f * Shield);
        }
        for (int I = Begin; I < End; ++I)
        {
            if (!Free(I) || I == Plan.Presser || I == Plan.Cover || (Taken & (1u << I))) continue;
            const auto& P = Players[I];
            const bool Same = Was(I, ETask::Mark) && Previous[I].Opponent == J;
            const float SwitchCost = Same ? -2.2f : Was(I, ETask::Mark) ? .8f : 0.f;
            const bool Outside = !HistoricalReplay() && CentreBack(P) && std::fabs(Runner.Y) > 15.f &&
                                 std::fabs(P.Pos.Y) < 10.f && Runner.X < -18.f;
            const float Cost = (Outside ? 4.f : 0.f) + .52f * (AI.Orders[I].Target - GoalSide * Dir).Len2D() +
                               .48f * (P.Pos - GoalSide * Dir).Len2D() - Ability(P.Profile.Marking) * 2.2f +
                               SwitchCost;
            if (Cost < Best)
            {
                Best = Cost;
                Mark = I;
            }
        }
        if (Mark >= 0)
        {
            const auto& A = Players[Mark].Profile;
            float Weight = (Runner.X < -30 ? .67f : .38f) + .24f * Ability(A.Marking) * A.ProficiencyMul;
            Vec3 Spot = GoalSide * Weight + AI.Orders[Mark].Target * (Dir * (1.f - Weight));
            if (CentreBack(Players[Mark]) || FullBack(Players[Mark]))
            {
                const float Sync = .50f + .50f * Ability(A.DefAwareness);
                Spot.X = LerpF(Spot.X, std::max(Spot.X, Line.Depth + 2.8f), Line.Advance * Sync);
                Spot.X -= 1.4f * Line.Drop * Sync;
            }
            Assign(Mark, ETask::Mark, Spot, Runner.X < -30 ? .98f : .84f, J);
            Taken |= 1u << Mark;
        }
    }
    // If the primary and cover have both been bypassed, the nearest
    // unassigned defender drops into the shooting lane during recovery.
    if (!Fight && AI.Transition > 0 && X < -27.f && CoachActive(Team) && Coaches[Team].HasControlRead)
    {
        const Vec3 Screen(std::max(-49.f, X - 4.f), ClampF(Y * .35f, -5.f, 5.f), 0);
        float Best = 100.f;
        int Backup = -1;
        for (int I = Begin; I < End; ++I)
        {
            const auto& P = Players[I];
            if (P.Unavailable()) continue;
            if (P.Pos.X * Dir < X - 1.f && std::fabs(P.Pos.Y) < 8.f)
            {
                Backup = -1;
                break;
            }
            if (!Free(I) || I == Plan.Presser || I == Plan.Cover || (Taken & (1u << I))) continue;
            const float D = Arrival(P, Screen * Dir);
            if (D < Best) { Best = D; Backup = I; }
        }
        // Leave the central runner on his current recovery line when
        // he is already goal-side or protecting the inside of a wide cutback.
        if (Backup >= 0)
        {
            const auto At = Players[Backup].Pos * Dir;
            if (std::fabs(At.Y) > 9.f || (At.X > X && std::fabs(Y) < 16.f))
                Assign(Backup, ETask::Guard, Screen, 1.f);
        }
    }
    if (Config.bEnableTeamShapeTemplates) ApplyTeamShapeTemplates(Team);
}

void FSimMatchWorld::MoveToTask(FSimPlayer& P, float Dt, const FDifficultyParams& Diff)
{
    using namespace Tactics;
    const auto& Plan = AI.Team[P.Team];
    auto Order = AI.Orders[P.Index];
    const bool Chase = Ball.OwnerIdx < 0 && Plan.Chaser == P.Index;
    const bool Defend = Ball.OwnerIdx >= 0 && Players[Ball.OwnerIdx].Team != P.Team;
    const bool Press = Defend && Plan.Presser == P.Index;
    const float Distance = (Ball.Pos - P.Pos).Len2D();
    const bool Screening = Defend && !HistoricalReplay() && DroppingToKick(Players[Ball.OwnerIdx]);
    if (!HistoricalReplay() && !Defend && !Chase && Distance<8.f && ClearKickLane(*this,P,Plan,Order.Target))
        Order.Effort=std::max(Order.Effort,.85f);
    if (Chase)
    {
        Order.Target = Plan.ChasePoint;
        Order.Effort = 1;
    }
    else if (Press && !Screening && Distance < 6.f && Players[Ball.OwnerIdx].HoldTime <= 0)
    {
        const auto& Owner = Players[Ball.OwnerIdx];
        const float Awareness = Ability(P.Profile.DefAwareness) * P.Profile.ProficiencyMul;
        const float Anticipate = Unit(Distance / 6.f) * (.09f + .16f * Awareness);
        const Vec3 Forward(P.Team ? -float(HomeAttackDir) : float(HomeAttackDir), 0, 0);
        const Vec3 Goal = Forward * (-PitchHalfX);
        const Vec3 ToGoal = (Goal - Owner.Pos).Norm2D();
        const float Side = Sign(Owner.Pos.Y);
        const float Touch = (Ball.Pos - Owner.Pos).Len2D();
        const float Threat = Vec3::Dot2D(Owner.Vel, ToGoal);
        const bool Exposed = Touch > .86f || (Threat > 4.9f && (Goal - Owner.Pos).Len2D() < 23.f);
        const bool Trap = std::fabs(Owner.Pos.Y) > 27.f || Plan.Phase == ETeamPhase::CounterPress;
        const bool Commit = Exposed || (!Plan.DelayCounter &&
            (AI.OnBall > 1.08f - .42f * Plan.Press || (Trap && AI.OnBall > .30f) ||
             (Plan.PressTrigger && AI.OnBall > .16f)));
        // Jockey goal-side while a receiver is taking a guarded touch. A
        // positive touch into space or a pressure trigger opens the tackle.
        Vec3 Screen = ToGoal + Vec3(0, -Side * .22f, 0);
        const float Cushion = Commit ? .08f : Plan.DelayCounter ? 2.45f : 1.8f + .40f * (1.f - Plan.Press);
        // A defender commits to a short step between observations.
        // Sudden changes of direction therefore buy real time. There is no
        // test for an attacker's ability flag or hidden intended action.
        auto& Track = AI.Team[P.Team];
        Track.ReadIn -= Dt;
        if (Track.ReadIn <= 0)
        {
            Track.ReadIn = ClampF((.065f + .64f * Diff.ReactionSec) * (1.18f - .52f * Awareness), .07f, .30f);
            Vec3 Request = Ball.Pos + Owner.Vel * Anticipate + Screen * Cushion;
            if (!HistoricalReplay() && Owner.Pos.X * Forward.X < -32.f && std::fabs(Owner.Pos.Y) < 16.f)
                Request = ScreenFirst(P, Owner, Ball.Pos, Goal, Awareness, Anticipate, Request);
            Track.PressPoint = Inside(Request, .08f);
        }
        Order.Target = Track.PressPoint;
        Order.Effort = Commit ? .99f : .80f;
    }
    const bool Blocking = !HistoricalReplay() && !AvoidOffside(P.Index) && std::fabs(P.Pos.X) > 23.f &&
                          Tactics::ReactToShot(*this, P, Plan, Order, Chase, Press);
    const bool Booked=P.StatIdx>=0 && PlayerStats[P.StatIdx].YellowCards>0;
    if (Defend && !Screening && Distance < 1.64f && P.TackleCooldown <= 0 && Ball.Pos.Z < .85f &&
        Players[Ball.OwnerIdx].HoldTime <= 0)
    {
        const Vec3 Toward = (Ball.Pos - P.Pos).Norm2D();
        const float Looking = Facing(P, Toward);
        const auto& Owner = Players[Ball.OwnerIdx];
        const bool Shield = BetweenBallAndTackler(Owner, P, Ball.Pos);
        const float Reach = ClampF(.72f + .0025f * P.Profile.Tackling + .14f * Looking, .68f, 1.19f);
        const float Reaction = ChallengeDelay(P, Diff);
        const auto Risk = HistoricalReplay() ? FChallenge{} : ChallengeRisk(*this,P,Owner,Plan);
        const float Will = Diff.PressAggression * (.065f + .0013f * P.Profile.DefEngagement) *
                           (.67f + .64f * Plan.Press) * (Press ? 1.f : .65f) * Risk.Standing;
        const bool Late = Distance > Reach && Press && Looking > .65f && P.Vel.Len2D() > 3.5f &&
            (!Booked || (Owner.Pos.X*Attack(P.Team)<-37.f && Owner.Vel.X*Attack(P.Team)<-3.f));
        if (!Shield && AI.OnBall > Reaction && P.TouchCooldown <= 0 &&
            ((Distance <= Reach && Looking > -.12f) || Late) && Rand01() < Will)
        {
            const bool Slide = Late && Rand01() < (.035f + .0014f * P.Profile.Sliding) * (.46f + Plan.Press) * Risk.Slide;
            if (Slide || !Late)
            {
                ExecuteTackle(P, Slide);
                return;
            }
        }
    }

    Vec3 Target = Order.Target;
    // Keep a defender stepping across the actual shot on the interception
    // line. Physical player collisions are still handled by the motor.
    if (!Chase && !Press && !Blocking && Order.Job != ETask::Receive)
    {
        for (int I = 11 * P.Team + 1; I < 11 * P.Team + 11; ++I)
        {
            if (I == P.Index || Players[I].Unavailable()) continue;
            const Vec3 D = P.Pos - Players[I].Pos;
            const float Range = D.Len2D();
            const bool BoxCrowd = !HistoricalReplay() && Ball.OwnerIdx < 0 &&
                                  AI.Control.Kind == EBallSituation::Aerial && std::fabs(P.Pos.X) > 36.f;
            const bool Close = !HistoricalReplay() && std::fabs(P.Pos.X) > 31.f && std::fabs(Ball.Pos.X) > 30.f &&
                               P.Pos.X * Ball.Pos.X > 0 && (BoxRun(Order.Job) || Order.Job == ETask::Mark ||
                               Order.Job == ETask::Cover || Order.Job == ETask::SecondBall);
            const float MinGap = BoxCrowd ? 1.05f : Close ? (I == Ball.OwnerIdx ? 3.1f : 2.15f)
                                 : I == Ball.OwnerIdx ? 5.7f : AI.Possession == P.Team ? 4.6f : 3.2f;
            if (Range < MinGap && Range > .01f) Target += D * ((MinGap - Range) * .86f / Range);
        }
        Target = Inside(Target);
    }
    if (!HistoricalReplay()) CheckDistantTurn(*this, AI, P, Target);
    P.CachedAITarget = Target;
    const Vec3 Gap = Target - P.Pos;
    const float Dist = Gap.Len2D();
    const float Cap = TopSpeed(P) * Order.Effort *
                      ((Chase || Press || Order.Job == ETask::Receive) ? 1.f : .54f + .46f * Diff.SupportSpeedMul);
    const float Pace =
        std::min(Cap, std::sqrt(std::max(0.f, 2.f * (10.f + .07f * P.Profile.Agility) * (Dist - .13f))));
    // A lateral block has a short deadline even when another player (often
    // the keeper) is first to the ball. Keep normal acceleration and grip.
    const float ClosingRate = Blocking ? 7.5f : Chase ? 6.5f : 3.1f;
    Vec3 Wanted = Gap.Norm2D() * std::min(Pace, Dist * ClosingRate);
    if (!HistoricalReplay() && Ball.OwnerIdx >= 0 && !Defend &&
        (Order.Job == ETask::RunBehind || Order.Job == ETask::GiveAndGo || Order.Job == ETask::Receive || BoxRun(Order.Job)))
    {
        const float Dir = P.Team ? -float(HomeAttackDir) : float(HomeAttackDir);
        const float GapX = Plan.Line - P.Pos.X * Dir;
        if (GapX < 4.2f && Plan.Line > 0 && Wanted.X * Dir > 0 && Plan.Sprinter != P.Index)
        {
            // Run across the shoulder until the ball leaves the foot.
            // Braking uses the normal acceleration limit, never a position clamp.
            const float Read = RunTiming(P);
            float Gate=0, Until=0;
            const bool Timing = Order.Job==ETask::Receive && TimeReceiver(*this,P,Dir,Plan,Gate,Until);
            const bool Committed = Timing && Until < .06f && Plan.SawLine &&
                                   P.Pos.X * Dir < Gate + .3f && Plan.Destination.X * Dir > Plan.Line + .4f;
            const float Brake = Committed ? Cap : Timing ? std::max(0.f,(Gate-P.Pos.X*Dir)/Until) :
                                std::max(0.f, Plan.SeenSpeed) +
                                std::sqrt(std::max(0.f, (13.f + 5.f * Read) * (GapX - .12f)));
            const float Spare = std::max(0.f, Wanted.X * Dir - Brake);
            Wanted.X -= Dir * Spare;
            if (Spare > .1f)
            {
                const float Shoulder = std::fabs(Gap.Y) > .5f ? Sign(Gap.Y) :
                                       std::fabs(P.Vel.Y) > .8f ? Sign(P.Vel.Y) : Sign(P.Pos.Y * Dir) * Dir;
                Wanted.Y += Shoulder * Spare * Read * .64f;
                if (Wanted.Len2D() > Cap) Wanted = Wanted.Norm2D() * Cap;
            }
        }
    }
    if (Chase && !HistoricalReplay() && AI.Control.Kind == EBallSituation::Aerial &&
        (std::fabs(Order.Target.X) < 33.f || std::fabs(Order.Target.Y) > 19.f))
    {
        // Match the last strides to the observed time of arrival. Sprinting
        // to the first playable point can leave a runner past it at contact.
        const auto& Claim = AI.Control.Claim[P.Team];
        const float Grip = 1.f - .10f * Water - .15f * LooseSnow;
        const float Decel = (6.2f + .043f * P.Profile.Agility) * Grip;
        const float Stop = std::sqrt(2.f * Decel * std::max(.04f, Dist - .16f));
        const float At = std::max(.05f, Claim.ContactSec);
        const float Required = Dist / At;
        const float Run = std::min(Stop + .42f, Required * 1.19f + .81f);
        if (!Claim.ClosingOnly && At > .14f && Wanted.Len2D() > Run)
            Wanted = Wanted.Norm2D() * Run;
    }
    if (Chase && !Blocking && Distance < 2.4f && Ball.Vel.Len2D() > 3.f && Dist < 1.3f)
        Wanted = Wanted * .63f + Ball.Vel.Norm2D() * std::min(1.9f, Ball.Vel.Len2D() * .16f);
    if (Booked && Defend && Distance<2.95f)
    {
        // A cautioned defender brakes before running into a shielded
        // opponent, but can still close down and win an exposed ball.
        const auto& Carrier=Players[Ball.OwnerIdx];
        const Vec3 Normal=(Carrier.Pos-P.Pos).Norm2D();
        const float Closing=Vec3::Dot2D(Wanted-Carrier.Vel,Normal);
        const float MaxClose=BetweenBallAndTackler(Carrier,P,Ball.Pos)?1.15f:3.35f;
        if (Closing>MaxClose) Wanted=Wanted-Normal*std::min(Closing-MaxClose,4.f);
    }
    const float GripFactor = 1.f - .10f * Water - .15f * LooseSnow;
    if (!HistoricalReplay() && P.Pos.X * Attack(P.Team) < -28.f && std::fabs(P.Pos.Y) < 24.f)
    {
        const int Other = Ball.OwnerIdx >= 0 ? Ball.OwnerIdx : Ball.LastTouchPlayerIdx;
        if (Other >= 0 && Players[Other].Team != P.Team && !Players[Other].Unavailable() &&
            (Defend || (Players[Other].AnimTimer > .15f &&
             (Players[Other].AnimState == EActionAnim::KickShoot || Players[Other].AnimState == EActionAnim::KickPass))))
            Wanted = ApproachBox(P, Players[Other], Ball.Pos, Wanted, Attack(P.Team), GripFactor, !Defend);
    }
    Move(P, Wanted, Dt, GripFactor);
    const Vec3 Look = (Ball.Pos - P.Pos).Norm2D();
    Vec3 Body = P.Vel.Len2D() > .65f ? P.Vel.Norm2D() : Look;
    if (Blocking)
        Body = Look;
    else if ((Chase || Order.Job == ETask::Receive) && Distance < 9.f)
    {
        const Vec3 Forward(P.Team ? -float(HomeAttackDir) : float(HomeAttackDir), 0, 0);
        const Vec3 Open = Plan.Scanning == P.Index ? Plan.Opening : Forward;
        Body = Look * .65f + Body * .24f + Open * (.3f + .24f * Ability(P.Profile.Vision));
    }
    else if (Dist < 2.f)
        Body = Look;
    Face(P, Body, Dt);
}
