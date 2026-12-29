// Included in YSim after BallDecisions.inl. Evaluate the visible setup once.
// Choices are recorded before the kick. Neither ball contact nor a goal is guaranteed.
namespace SetPlay
{
static void Offer(FDecisionCollector &Collector, const FBallChoice &Choice, FBallChoice &Best, uint32_t &BestId,
                  float Flight, bool Legal = true)
{
    uint32_t Id = UINT32_MAX;
    if (Collector.bActive)
    {
        FPolicyCandidateView Item;
        Item.Action = Choice.Action;
        Item.Target = Choice.Target;
        Item.Receiver = Choice.Receiver;
        Item.Power = Choice.Power;
        Item.Safety = Item.LaneOpen = Choice.Safety;
        Item.LegacyScore = Choice.Score;
        Item.TravelSec = Flight;
        Item.bLegal = Legal;
        Id = Collector.Add(Item);
    }
    if (Legal && Choice.Score > Best.Score)
    {
        Best = Choice;
        BestId = Id;
    }
}
static float Precision(const FSimPlayerProfile &P)
{
    return Tactics::Unit((.42f * P.LongShot + .35f * P.Finishing + .23f * P.ShotPower - 44.f) / 65.f +
                         .10f * P.bHasCurveShot + .06f * P.bHasLongShot) *
           Tactics::Unit(P.ProficiencyMul);
}
static float FlightTime(float Range, float Power)
{
    return ClampF(Range / (19.f + 8.f * Power) + .17f, .74f, 1.41f);
}
static Vec3 Bend(const FSimPlayerProfile &P, const Vec3 &Axis)
{
    const float Spin = 8.f + 12.f * Precision(P);
    return {Axis.Y * 2.f, -Axis.X * 2.f, P.LeftFoot ? -Spin : Spin};
}
}

FBallChoice FSimMatchWorld::DirectAttempt(const FSimPlayer &P, float Dir, FDecisionCollector &Collector,
                                          uint32_t &BestId) const
{
    using namespace Tactics;
    FBallChoice Best;
    const auto &G = Players[11 * (1 - P.Team)];
    const float Skill = SetPlay::Precision(P.Profile);
    const float Depth = PitchHalfX - Ball.Pos.X * Dir;
    if (Depth < 1.f) return Best;
    const float Distance = std::hypot(Depth, Ball.Pos.Y);
    const float Opening = std::atan2(2.f * GoalHalfY * Depth, Distance * Distance - GoalHalfY * GoalHalfY);
    for (float Side : {-Dir, Dir})
    {
        for (bool High : {false, true})
        {
            const float Power = High ? .53f : .91f;
            const Vec3 Target(Dir * PitchHalfX, Side * (2.35f + .48f * Skill), High ? 1.78f : .65f);
            const Vec3 Delta = Target - Ball.Pos;
            const float Flight = SetPlay::FlightTime(Delta.Len2D(), Power);
            const Vec3 Spin = SetPlay::Bend(P.Profile, Delta.Norm2D());
            const Vec3 Launch = PlanFlight(Delta, Spin, Flight, 34.f);
            // Sample the same curved arc as the strike. A high ball clearing
            // the wall may still be reachable by a player on the far post.
            float Block = 0;
            Vec3 V = Launch, Location = Ball.Pos, S = Spin;
            const float H = Flight / 36.f;
            const float Decay = std::exp(-.55f * H);
            for (int K = 0; K < 36; ++K)
            {
                const Vec3 Mid = V + ComputeAccel(V, S) * (.5f * H);
                Location += Mid * H;
                V += ComputeAccel(Mid, S) * H;
                S = S * Decay;
                for (int I = 11 * (1 - P.Team) + 1; I < 11 * (2 - P.Team); ++I)
                {
                    const auto &Opp = Players[I];
                    if (Opp.Unavailable()) continue;
                    const float Head =
                        Opp.Profile.HeightM + (Opp.InRestartWall ? .18f : .35f) + .003f * Opp.Profile.Jumping;
                    const float Gap = (Opp.Pos - Location).Len2D();
                    Block = std::max(Block, Unit((1.14f - Gap) / .60f) * Unit((Head + .15f - Location.Z) / .42f));
                }
            }
            const float Room = G.Unavailable() ? 1.f : Unit(std::fabs(Target.Y - G.Pos.Y) / 3.9f);
            const float Score = .28f + .42f * Skill + .27f * Unit((31.f - Distance) / 9.f) +
                                .20f * Unit(Opening / .39f) + .18f * Room - .76f * Block -
                                .24f * Unit((std::fabs(Ball.Pos.Y) - 8.f) / 9.f) - (High ? .11f * (1.f - Skill) : .02f);
            SetPlay::Offer(Collector, {EChoice::Shoot, -1, Target, Score, 1.f - Block, Power}, Best, BestId, Flight);
        }
    }
    return Best;
}

// Move one of the edge players towards the corner before enforcing all legal
// distances. Keep the aerial targets, a collector and at least one covering player.
void FSimMatchWorld::PrepareCornerSupport(int Taker)
{
    const float Dir = SetPieceTeam ? -float(HomeAttackDir) : float(HomeAttackDir);
    const float Side = Tactics::Sign(Ball.Pos.Y);
    float Best = -1e6f;
    int Short = -1, Available = 0;
    for (auto &P : Players)
    {
        if (P.Team != SetPieceTeam || !P.Slot || P.Index == Taker || P.Unavailable() || P.bInCornerBoxReady) continue;
        ++Available;
        if (P.Pos.X * Dir < 24.f) continue;
        const float Fit = .42f * P.Profile.BallControl + .34f * P.Profile.Crossing + .24f * P.Profile.Vision +
                          2.f * Side * P.ShapeY() * Dir;
        if (Fit > Best)
        {
            Best = Fit;
            Short = P.Index;
        }
    }
    if (Available < 3 || Short < 0) return;
    Players[Short].Pos = {42.6f * Dir, 28.4f * Side, 0};
    // A short option can draw one opponent out of the box. A low block can
    // instead stay compact, leaving the initial pass but denying the return.
    if (Config.Tactics[1 - SetPieceTeam].Pressing < 53.f) return;
    int Marker = -1;
    for (const auto &P : Players)
        if (P.Team != SetPieceTeam && P.Slot && !P.Unavailable() && !P.bInCornerBoxReady &&
            (Marker < 0 || P.Pos.Y * Side > Players[Marker].Pos.Y * Side))
            Marker = P.Index;
    if (Marker >= 0) Players[Marker].Pos = {43.8f * Dir, 24.6f * Side, 0};
}

void FSimMatchWorld::ChooseCorner(FSimPlayer &P)
{
    using namespace Tactics;
    const float Dir = P.Team ? -float(HomeAttackDir) : float(HomeAttackDir);
    const float S = Sign(Ball.Pos.Y);
    const auto &A = P.Profile;
    const auto Style = Config.Tactics[P.Team].Style;
    const float Cross = Unit((A.Crossing - 40.f) / 70.f + .13f * A.bHasPinpointCross);
    const uint32_t Before = RngState;
    FDecisionCollector Offers;
    Offers.Reset(Config.bTraceDecisions || ActivePolicyMode != EPolicyMode::Off, Dir, P.Team);
    FBallChoice Best;
    uint32_t BestId = UINT32_MAX;
    const Vec3 Spots[] = {{46.8f * Dir, 3.8f * S, 1.85f},
                          {43.2f * Dir, .2f * S, 1.85f},
                          {46.6f * Dir, -5.2f * S, 1.85f},
                          {42.6f * Dir, 28.4f * S, 0.f}};
    for (int K = 0; K < 4; ++K)
    {
        const bool Short = K == 3;
        Vec3 Point = Spots[K];
        int Target = -1;
        float Strength = -2.f, Defence = 0.f;
        for (const auto &M : Players)
        {
            if (M.Index == P.Index || !M.Slot || M.Unavailable()) continue;
            const float D = (M.Pos - Point).Len2D();
            if (D > 5.f) continue;
            const auto &B = M.Profile;
            const float Skill = Short ? Unit((B.BallControl + B.Crossing + B.Vision - 120.f) / 185.f)
                                      : Unit((B.Heading + B.Jumping + B.Strength - 135.f) / 164.f +
                                             (B.HeightM - 1.8f) * 1.1f + .12f * B.bHasHeadingSkill);
            if (M.Team != P.Team)
                Defence += Unit((5.f - D) / 4.f) * (.48f + .52f * Skill);
            else if (Skill - .25f * D > Strength)
            {
                Strength = Skill - .25f * D;
                Target = M.Index;
            }
        }
        if (Target >= 0 && Short) Point = Players[Target].Pos;
        const float D = (Point - Ball.Pos).Len2D();
        const float Time = Short ? D / GroundSpeed(P, D, .42f, LooseSnow) : 1.f + .016f * D;
        const float Gap = Space(*this, P.Team, Point);
        const float Clear = Short ? Lane(*this, P.Team, Ball.Pos, Point, Time, 0, false) : Unit(1.f - .24f * Defence);
        const float Air = .62f + .18f * Cross + .14f * Strength - .105f * Defence +
                          .06f * (Style == EPlayStyle::WingPlay || Style == EPlayStyle::LongBall);
        const float Keep = .34f + .13f * Strength + .12f * (1.f - Cross) + .17f * Unit((Gap - 2.f) / 4.f) +
                           .10f * Clear + .23f * (Style == EPlayStyle::Possession);
        const float Score = (Short ? Keep : Air) + RandRange(-.10f, .10f);
        SetPlay::Offer(Offers,
                       {Short ? EChoice::Pass : EChoice::Cross, Target, Point, Score, Clear, Short ? .42f : .78f}, Best,
                       BestId, Time, Target >= 0 && (!Short || (Clear > .65f && Gap > 2.4f)));
    }
    if (Best.Action == EChoice::Wait) Best = {EChoice::Cross, -1, Spots[1], .1f, .1f, .76f};
    if (Offers.bActive)
        Best = FinalizeDecisionCollector(P, EDecisionContext::Restart, ESetPieceType::CornerKick, Offers, Best, BestId,
                                         Before, RngState, 10.f, .1f);
    AI.Choices[P.Index] = Best;
    RecordDecision(P.Index, Best, EDecisionContext::Restart);
    // The actual contact is the final frame of the authored corner run-up.
    const bool Short = Best.Action == EChoice::Pass;
    const Vec3 Delta = Best.Target - Ball.Pos;
    float Time;
    if (Short)
    {
        const float Drift = RandRange(-1.f, 1.f) * (.5f - .34f * Unit((A.ShortPass - 40.f) / 67.f));
        Vec3 Aim = Delta;
        Aim.Y += Drift * S;
        Ball.Vel = Aim.Norm2D() * GroundSpeed(P, Aim.Len2D(), Best.Power, LooseSnow);
        Ball.Vel.Z = .24f;
        Ball.Spin = {0, 0, 0};
        Time = Delta.Len2D() / Ball.Vel.Len2D();
    }
    else
    {
        const bool Left = Ball.Pos.Y < 0;
        const Vec3 Local = YDrill::CornerSpotWorld(Left, 1.f);
        const Vec3 End(Dir * Best.Target.X, Best.Target.Y, BallRadius);
        std::vector<Vec3> Stroke;
        Stroke.reserve(9);
        for (int K = 0; K <= 8; ++K)
        {
            const float U = K / 8.f;
            auto At = Local * (1.f - U) + End * U;
            At.X += std::sin(U * PI_F) * (A.LeftFoot == (S * Dir < 0) ? -2.2f : 2.8f);
            Stroke.push_back(At);
        }
        YDrill::FRng Random(RngState ^ 0xC091E5u);
        const auto Delivery = YDrill::BuildCornerDeliveryPlan(A, Left, Stroke, 1.6f, Random);
        RngState = Random.State;
        Ball.Vel = {Dir * Delivery.ActualLaunchVel.X, Delivery.ActualLaunchVel.Y, Delivery.ActualLaunchVel.Z};
        Ball.Spin = {0, -2.5f * Dir, Dir * Delivery.ActualSpinZ};
        Time = Delivery.StandardFlightSec;
    }
    auto &Plan = AI.Team[P.Team];
    Plan.Directed=false;
    Plan.Passer = P.Index;
    Plan.Receiver = Best.Receiver;
    Plan.PassAge = 0;
    Plan.Flight = Time;
    Plan.Destination = Best.Target;
    Ball.OwnerIdx = -1;
    Ball.LastTouchPlayerIdx = P.Index;
    Ball.LastTouchTeam = P.Team;
    P.TouchCooldown = .45f;
    P.AnimState = EActionAnim::KickPass;
    P.AnimTimer = .35f;
    for (auto &M : Players)
        M.bInCornerBoxReady = false;
    OnPassReleased(P, Ball.Vel, false, ESetPieceType::CornerKick);
}

void FSimMatchWorld::ChoosePenalty(FSimPlayer &P)
{
    using namespace Tactics;
    const auto &A = P.Profile;
    const float Dir = P.Team ? -float(HomeAttackDir) : float(HomeAttackDir);
    const float Foot = Dir * (A.LeftFoot ? -1.f : 1.f);
    const auto &Keeper = Players[(1 - P.Team) * 11];
    const float Skill = Unit((.7f * A.Finishing + .3f * A.BallControl - 40.f) / 65.f + .14f * A.bHasPenaltySpec);
    const uint32_t Before = RngState;
    FDecisionCollector Offers;
    Offers.Reset(Config.bTraceDecisions || ActivePolicyMode != EPolicyMode::Off, Dir, P.Team);
    FBallChoice Best;
    uint32_t BestId = UINT32_MAX;
    // Visible starting position, foot and technique inform the taker. The
    // goalkeeper's independent commitment is sampled only at contact.
    const float Lean = Keeper.Unavailable() ? 0.f : Keeper.Pos.Y + Keeper.Vel.Y * .1f;
    for (int K = 0; K < 5; ++K)
    {
        const bool High = K == 1 || K == 4;
        const bool Centre = K == 2;
        const float Side = K < 2 ? -Foot : Foot;
        const float Y = Centre ? 0.f : Side * (2.50f + .40f * Skill - (High ? .23f : 0.f));
        const float Z = Centre ? 1.31f : High ? 1.72f : .54f;
        const float Power = Centre ? .92f : High ? .82f : .74f + .12f * A.Traits.PowerShot;
        const float Gap = Unit(std::fabs(Y - Lean) / 3.2f);
        const float Score = .56f + .17f * Gap + .05f * (Side == -Foot && !Centre) +
                            (Centre ? .15f * Skill
                             : High ? .047f - .18f * (1.f - Skill)
                                    : 0.f) +
                            RandRange(-.22f, .22f);
        SetPlay::Offer(Offers, {EChoice::Shoot, -1, {Dir * PitchHalfX, Y, Z}, Score, .6f + .26f * Gap, Power}, Best,
                       BestId, .4f);
    }
    if (Offers.bActive)
        Best = FinalizeDecisionCollector(P, EDecisionContext::Restart, ESetPieceType::FreeKick, Offers, Best, BestId,
                                         Before, RngState, 11.f, 0.f);
    AI.Choices[P.Index] = Best;
    RecordDecision(P.Index, Best, EDecisionContext::Restart);
    ExecuteShot(P, (Best.Target - Ball.Pos).Norm2D(), Best.Power, 2.2f, true, &Best);
}

// Give a direct free kick two credible alternatives. The nearest / far-post
// targets wait onside beside their markers. Leave an edge player for the
// second ball and at least two outfielders behind the attack.
void FSimMatchWorld::PrepareFreeKick(int Taker)
{
    using namespace Tactics;
    const float Dir = SetPieceTeam ? -float(HomeAttackDir) : float(HomeAttackDir);
    const float Side = Sign(SetPieceSpot.Y);
    const float X = SetPieceSpot.X * Dir;
    if (X < 14.f || X > 43.f) return;
    const float Depth = ClampF(38.f + .14f * X, 39.f, 44.f);
    const float Central = Unit((10.f - std::fabs(SetPieceSpot.Y)) / 8.f);
    const float SideY = 4.f + 2.4f * Central;
    const float Edge = std::min(36.5f, X + 8.f);
    const Vec3 Aim[] = {{Dir * Depth, -Side * SideY, 0},
                        {Dir * (Depth - 1.1f), Side * SideY, 0},
                        {Dir * (X - .75f), SetPieceSpot.Y - Side * 6.8f, 0},
                        {Dir * Edge, -Side * 1.4f, 0}};
    uint32_t Selected = 1u << Taker;
    int Available = 0;
    for (const auto &P : Players)
        Available += !P.Unavailable() && P.Team == SetPieceTeam && P.Slot && P.Index != Taker;
    for (int K = 0; K < 4 && Available > 2; ++K)
    {
        int Receiver = -1, Marker = -1;
        float Best = -100, Cover = -100;
        for (const auto &M : Players)
        {
            if (!M.Slot || M.Unavailable() || (Selected & (1u << M.Index)) || M.InRestartWall) continue;
            const auto &A = M.Profile;
            if (M.Team == SetPieceTeam)
            {
                const float Fit =
                    K <= 1 ? .42f * A.Heading + .24f * A.Jumping + .34f * A.Positioning + 5.f * A.bHasHeadingSkill
                           : .31f * A.BallControl + .32f * A.ShortPass + .20f * A.Vision + .17f * A.LongShot;
                const float Score = Fit + 27.f * M.ShapeX() - (Holding(M) ? 6.f : 0.f);
                if (Score > Best)
                {
                    Best = Score;
                    Receiver = M.Index;
                }
            }
            else
            {
                const float Score =
                    .40f * A.Marking + .34f * A.DefAwareness + .26f * A.Jumping - .22f * (M.Pos - Aim[K]).Len2D();
                if (Score > Cover)
                {
                    Cover = Score;
                    Marker = M.Index;
                }
            }
        }
        if (Receiver < 0) break;
        Selected |= 1u << Receiver;
        --Available;
        Players[Receiver].Pos = Aim[K];
        if (K > 1 || Marker < 0) continue;
        auto &Mark = Players[Marker];
        const float Distance = 1.40f + .61f * (1.f - Ability(Mark.Profile.Marking));
        Mark.Pos = Aim[K] + Vec3(Dir * Distance, -.52f * Sign(Aim[K].Y), 0);
        Selected |= 1u << Marker;
    }
}

// Three different offers at a throw, selected from the actual board. Near the
// corner flag the line runner checks back inside, leaving a way out as well.
void FSimMatchWorld::PrepareTouchline(int Taker)
{
    using namespace Tactics;
    const float Dir = SetPieceTeam ? -float(HomeAttackDir) : float(HomeAttackDir);
    const float Side = Sign(SetPieceSpot.Y);
    const float X = SetPieceSpot.X * Dir;
    const auto Style = Config.Tactics[SetPieceTeam].Style;
    const float Pressure = Unit((Config.Tactics[1 - SetPieceTeam].Pressing - 25.f) / 60.f);
    const bool Forward = X < 38.f;
    const float Width = Unit((Config.Tactics[SetPieceTeam].Width - 25.f) / 60.f);
    const int Lead = SetPieceTeam ? AwayGoals - HomeGoals : HomeGoals - AwayGoals;
    const float Push = Unit((MatchMinutes - 63.f) / 23.f) * (Lead > 0 ? 1.f : Lead < 0 ? -1.f : 0.f);
    const float Heat = Unit(.60f * Pressure + .21f * Unit((-X + 18.f) / 40.f) + .18f * Push +
                            .14f * (Config.Tactics[1 - SetPieceTeam].Style == EPlayStyle::QuickCounter));
    const bool Trap = Heat > .45f || Pressure > .77f;
    const float Run = Style == EPlayStyle::LongBall ? 15.f : Style == EPlayStyle::Possession ? 9.f : 12.f;
    const Vec3 Shapes[] = {{Dir * (X + (Forward ? 5.3f : -5.3f)), Side * (27.f + 1.8f * Width), 0},
                           {Dir * (X + (Forward ? Run : -1.f)), Side * (Forward ? 26.5f : 20.f), 0},
                           {Dir * (X + (X < -42.f ? 1.f : -9.f)), Side * 23.1f, 0}};
    uint32_t Assigned = 1u << Taker;
    for (int K = 0; K < 3; ++K)
    {
        const Vec3 At = Inside(Shapes[K], 1.5f);
        const int SideCount = K == 2 && Heat < .36f ? 1 : 2;
        const Vec3 FromThrow = (At - SetPieceSpot).Norm2D();
        const Vec3 Across = Vec3(-FromThrow.Y, FromThrow.X, 0) * (Dir * Side);
        const Vec3 Offer = K == 0   ? At - FromThrow * (1.05f + .85f * Width)
                           : K == 1 ? At + Vec3(Dir * (Forward ? 2.6f : -.7f), -Side * 1.36f, 0)
                                    : At + Vec3(-Dir * 1.7f, Side * 1.36f, 0);
        int Receiver = -1;
        for (int Role = 0; Role < SideCount; ++Role)
        {
            const int Team = Role ? 1 - SetPieceTeam : SetPieceTeam;
            int Best = -1;
            float Cost = 1.e4f;
            for (int I = 11 * Team + 1; I < 11 * Team + 11; ++I)
            {
                const auto &P = Players[I];
                const auto &A = P.Profile;
                if (P.Unavailable() || (Assigned & (1u << I))) continue;
                const float Fit = Role     ? .60f * A.Marking + .40f * A.Interception
                                  : K == 1 ? .35f * A.Speed + .35f * A.Positioning + .30f * A.BallControl
                                           : .36f * A.FirstTouch + .34f * A.ShortPass + .30f * A.Vision;
                const float Protect = CentreBack(P) && X > -26.f && !Role ? 19.f : 0;
                const float Value =
                    (P.Pos - At).Len2D() - .125f * Fit + Protect - (K == 1 && (Winger(P) || Striker(P)) ? 3.4f : 0.f);
                if (Value < Cost)
                {
                    Cost = Value;
                    Best = I;
                }
            }
            if (Best < 0) continue;
            Assigned |= 1u << Best;
            auto &Chosen = Players[Best];
            if (!Role)
            {
                Chosen.Pos = At;
                Chosen.CachedAITarget = Inside(Offer, 1.6f);
                Receiver = Best;
                continue;
            }
            const auto &A = Chosen.Profile;
            const float Track = TechniqueLevel(.41f * A.Marking + .38f * A.Interception + .21f * A.DefAwareness);
            const float Jump = Unit(Heat + .28f * Track);
            // A pressing side can take away the first throw into feet. A
            // deeper block stays goal-side and channels the ball inside.
            const bool Front = (K == 0 && Trap) || (K == 1 && Jump > .80f);
            const Vec3 Shade = Front ? FromThrow * (-1.31f) + Across * (1.10f - .42f * Track)
                                     : Vec3(Dir * .76f, -Side * .84f, 0) * (2.62f - 1.53f * Jump);
            Chosen.Pos = Inside(At + Shade, 1.f);
            const Vec3 LeadRun = Players[Receiver].CachedAITarget - At;
            Chosen.CachedAITarget = Inside(Chosen.Pos + LeadRun * (.44f + .54f * Track) -
                                               (Front ? Across * .24f : FromThrow * (.87f * Jump)),
                                           1.f);
        }
    }
}

// Split first line, supporting pivot and a high outlet. An aggressive opponent
// can start close to the area, a passive one keeps its midfield screen.
void FSimMatchWorld::PrepareGoalKick(int Taker)
{
    using namespace Tactics;
    const float Dir = SetPieceTeam ? -float(HomeAttackDir) : float(HomeAttackDir);
    const auto Style = Config.Tactics[SetPieceTeam].Style;
    const float Stretch = Style == EPlayStyle::LongBall ? 1.f : Style == EPlayStyle::QuickCounter ? .55f : 0.f;
    const auto &Opp = Config.Tactics[1 - SetPieceTeam];
    const float Pressure = Unit((Opp.Pressing - 30.f) / 51.f + .14f * (Opp.Style == EPlayStyle::QuickCounter));
    for (auto &P : Players)
    {
        if (!P.Slot || P.Unavailable() || P.Index == Taker) continue;
        if (P.Team == SetPieceTeam)
        {
            const float BoardY = P.ShapeY() * 68.f;
            const float Side = Sign(BoardY);
            if (CentreBack(P))
            {
                const float Y = std::fabs(BoardY) < 1.3f ? -Sign(SetPieceSpot.Y * Dir) * 4.5f
                                                         : Side * (9.7f + .25f * std::fabs(BoardY));
                P.Pos = Vec3(-42.2f + 5.6f * Stretch, Y, 0) * Dir;
            }
            else if (FullBack(P))
                P.Pos = Vec3(-29.2f + 5.f * Stretch, Side * 26.4f, 0) * Dir;
            else if (Pivot(P))
                P.Pos = Vec3(-29.f + 4.f * Stretch, BoardY * .78f - Sign(SetPieceSpot.Y * Dir) * 2.f, 0) * Dir;
            else
                P.Pos.X += Dir * Stretch * (Striker(P) ? 12.f : 8.f);
        }
        else if (Striker(P) || Winger(P) || P.Profile.Pos == "AMF")
        {
            const float Offset = P.ShapeY() * 49.f;
            const float X = LerpF(-21.f, -35.1f, Pressure) + (Winger(P) ? 2.9f : Striker(P) ? 0.f : 5.f);
            P.Pos = Vec3(X, -Offset + Sign(SetPieceSpot.Y * Dir) * 2.f, 0) * Dir;
        }
    }
}

// A human can signal the taker to wait for support. While waiting, a
// nearby outlet checks into space and then settles. Keep the normal final
// burst, both restart exclusion zones and the taker's swing untouched.
void FSimMatchWorld::SearchForOutlet(float Dt)
{
    using namespace Tactics;
    const bool Touchline=SetPieceType==ESetPieceType::ThrowIn;
    for (auto& P:Players)
    {
        if (P.Index==Ball.OwnerIdx || P.Unavailable() || P.Profile.bIsGK) continue;
        const auto To=SetPieceSpot-P.Pos;
        const float Range=To.Len2D();
        if (Range>(Touchline?24.f:32.f)) continue;
        const bool Opponent=P.Team!=SetPieceTeam;
        if (Touchline && P.CachedAITarget.Len2D()<1.f) continue;
        const int Age=Ref.DelaySteps-(Opponent?18:0);
        if (Age<=0) continue;
        // The first run is towards the planned lane. On a goal kick a
        // centre-back can fan out a little to open an angle to the keeper.
        const auto Gap=Touchline?P.CachedAITarget-P.Pos:
            Vec3(-Attack(P.Team)*.5f, P.Pos.Y>0?1.f:-1.f,0.f);
        const float Pace=std::min({1.28f,Gap.Len2D()*.72f,std::max(0.f,(88-Age)/24.f)});
        const auto Old=P.Pos;
        Move(P,Gap.Norm2D()*Pace,Dt,1.f);
        bool Legal=std::fabs(P.Pos.X)<PitchHalfX-.35f && std::fabs(P.Pos.Y)<PitchHalfY-.35f;
        if (Opponent && (Touchline?(P.Pos-SetPieceSpot).Len2D()<2.1f:Laws::Box(P.Pos,-Attack(SetPieceTeam),.15f))) Legal=false;
        for (const auto& Other:Players)
            if (P.Index!=Other.Index && !Other.Unavailable() && (P.Pos-Other.Pos).Len2D()<.93f) Legal=false;
        if (!Legal) { P.Pos=Old; P.Vel={}; }
        const float Speed=P.Vel.Len2D();
        P.StridePhase+=Speed*Dt*2.25f;
        P.AnimState=Speed>.35f?EActionAnim::Jog:EActionAnim::Idle;
        Face(P,To.Norm2D(),Dt);
    }
}

// During the last part of the thrower's preparation the first option
// checks to the ball, the next runs up the line and the pivot drops away.
// Use ordinary acceleration, maintain the two-metre exclusion and leave the
// actual throw and interception to the normal ball and contest routines.
void FSimMatchWorld::MoveThrowOffers(float Dt)
{
    using namespace Tactics;
    for (auto &P : Players)
    {
        if (!P.Slot || P.Unavailable() || P.Index == Ball.OwnerIdx || P.CachedAITarget.Len2D() < 1.f) continue;
        const bool Defender = P.Team != SetPieceTeam;
        const float Read = TechniqueLevel(Defender ? P.Profile.Marking : P.Profile.Positioning);
        if (Defender && PhaseTimer > .53f + .27f * Read) continue;
        const Vec3 Gap = P.CachedAITarget - P.Pos;
        const float Pace = std::min(TopSpeed(P) * .76f, Gap.Len2D() * (3.1f + Read));
        const Vec3 Start = P.Pos;
        Move(P, Gap.Norm2D() * Pace, Dt, 1.f - .15f * Water - .18f * LooseSnow);
        bool Legal = (!Defender || (P.Pos - SetPieceSpot).Len2D() >= 2.1f) && std::fabs(P.Pos.X) < PitchHalfX - .34f &&
                     std::fabs(P.Pos.Y) < PitchHalfY - .34f;
        for (const auto &O : Players)
            if (!O.Unavailable() && O.Index != P.Index && (P.Pos - O.Pos).Len2D() < .88f) Legal = false;
        if (!Legal)
        {
            P.Pos = Start;
            P.Vel = {};
        }
        const float Speed = P.Vel.Len2D();
        P.StridePhase += Speed * Dt * 2.25f;
        P.AnimState = Speed > 6.4f ? EActionAnim::Sprint : Speed > .45f ? EActionAnim::Jog : EActionAnim::Idle;
        Face(P, ((SetPieceSpot - P.Pos).Norm2D() + P.Vel.Norm2D() * .44f).Norm2D(), Dt);
    }
}
