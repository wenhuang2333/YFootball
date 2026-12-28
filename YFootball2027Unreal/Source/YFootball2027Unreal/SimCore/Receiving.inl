// Included inside YSim::Tactics. Position, movement and estimates of visible
// opponents are inputs. No read of an opponent's orders or future contacts.
// Check the next two strides as well as the passing lane. A front-foot
// reception can open the pitch. On a blind-side press the safe first
// contact can instead be across the marker, away from the touchline.
static Vec3 OpenBody(const FSimMatchWorld &W, const FSimPlayer &P, const Vec3 &Point, float Seconds, float Dir,
                     int &Outlet)
{
    const auto &A = P.Profile;
    const float Read = Awareness(P);
    const float Horizon = std::min(.46f, Seconds + .16f * Read);
    const Vec3 Face(std::cos(P.FacingYawRad), std::sin(P.FacingYawRad), 0);
    const Vec3 Forward(Dir, 0, 0);
    const Vec3 Goal(PitchHalfX * Dir, 0, 0);
    const Vec3 Flow = P.Vel.Len2D() > .8f ? P.Vel.Norm2D() : Forward;
    const Vec3 In = W.Ball.Vel.Norm2D();
    const Vec3 Front = ((Goal - Point).Norm2D() * .72f + Forward * .28f).Norm2D();
    const bool Target = Striker(P) && A.RoleCode == 5;
    const bool OwnBox = Point.X * Dir < -29.f;
    Vec3 Away{};
    float Press = 0;
    for (int J = 11 * (1 - P.Team); J < 11 * (2 - P.Team); ++J)
    {
        const auto &Opp = W.Players[J];
        if (Opp.Unavailable() || Opp.StunTimer > Seconds + .25f) continue;
        const Vec3 Diff = Point - (Opp.Pos + Opp.Vel * Horizon);
        const float Gap = Diff.Len2D();
        if (Gap > 5.5f) continue;
        const float Seen = Unit((1.f - Vec3::Dot2D(Face, Diff.Norm2D())) * .72f + Read);
        const float Threat = Unit((5.25f - Gap) / 4.5f) * (.36f + .64f * Seen);
        Away += Diff.Norm2D() * Threat;
        Press = std::max(Press, Threat);
    }
    Vec3 Link = Front;
    if (Outlet >= 0)
    {
        const auto &Next = W.Players[Outlet];
        const Vec3 Spot = Next.Pos + Next.Vel * Horizon;
        const float D = (Spot - Point).Len2D();
        if (Next.Unavailable() || Next.StunTimer > Seconds + .10f || D < 2.f ||
            Spot.X * Dir > W.GetTacticalState().Team[P.Team].Line + .35f ||
            Lane(W, P.Team, Point, Spot, D / 15.f, .12f, false) < .48f || Space(W, P.Team, Spot, .27f) < 1.20f)
            Outlet = -1;
        else
            Link = (Spot - Point).Norm2D();
    }
    const Vec3 Shoulder(-Front.Y, Front.X, 0);
    const Vec3 Keep = Away.Norm2D();
    const float Foot = A.LeftFoot ? -1.f : 1.f;
    const float Run = Unit(P.Vel.Len2D() / 6.f);
    const float Release = Outlet >= 0 ? (.16f + .27f * Read + .09f * A.Traits.OneTouch) : 0.f;
    const float Carry = (Striker(P) || Winger(P)) && !Target ? .32f : .21f;
    const float Shield = Press * (.29f + .19f * Read + .12f * Target);
    Vec3 Best = Front;
    float Value = -100.f;
    for (Vec3 Axis : {Front, Link, Flow, Front * .50f + Shoulder * Foot, Front * .50f - Shoulder * Foot,
                      Keep + Link * .24f, Link + Keep * Press + Flow * (.35f * Run)})
    {
        if (Axis.Len2D() < .25f) continue;
        Axis = Axis.Norm2D();
        const Vec3 Reach = Point + Axis * (1.55f + .58f * Run);
        const float SpaceThere = Space(W, P.Team, Reach, Horizon + .15f);
        const float Door = Unit((SpaceThere - .65f) / 3.f);
        const float Sideline = Unit((std::fabs(Reach.Y) - PitchHalfY + 1.3f) / 1.3f);
        const float End = Unit((std::fabs(Reach.X) - PitchHalfX + 1.5f) / 1.5f);
        const float Hard = Unit((-Vec3::Dot2D(In, Axis) - .16f) * 1.2f);
        const float Score = (.22f + .29f * Read) * Door + Shield * Vec3::Dot2D(Keep, Axis) +
                            Release * Vec3::Dot2D(Link, Axis) + Carry * Vec3::Dot2D(Front, Axis) +
                            .18f * Run * Vec3::Dot2D(Flow, Axis) + .055f * Vec3::Dot2D(Face, Axis) +
                            .035f * Foot * Vec3::Dot2D(Shoulder, Axis) - .17f * Hard * (1.f - Read) -
                            .72f * (Sideline + End) - (OwnBox ? .38f * Unit(-Axis.X * Dir) : 0.f);
        if (Score > Value)
        {
            Value = Score;
            Best = Axis;
        }
    }
    return Best;
}

// Look for a lane beyond the shoulder, not just a point in front of a shirt.
// Find a reachable contact time from the pass speed, current stride and burst.
// The last check compares recoveries from both sides of the running lane.
static Vec3 LeadRunner(const FSimMatchWorld &W, const FSimPlayer &P, const FSimPlayer &R, Vec3 Route, float Prep,
                       float Dir, float Skill, float Power, float Line)
{
    const Vec3 Run = R.Vel;
    const float Out = R.Pos.Y * Dir;
    const float Gain = (R.Pos.X - P.Pos.X) * Dir;
    const float Long = Unit(Gain / 14.f);
    const float Depth = R.Pos.X * Dir;
    const float Outside = Unit((std::fabs(Out) - 7.f) / 16.f);
    const bool Break = Line - Depth < 7.f && Depth > 0.f;
    const float Across = ClampF((Route.Y - R.Pos.Y) * .18f + Run.Y * .09f, -.83f, .83f);
    const Vec3 RouteAxis = Vec3(Dir, Across, 0).Norm2D();
    const float Read = Awareness(P);
    const float Top = TopSpeed(R);
    const float Burst = 4.2f + .037f * R.Profile.Burst;
    const float Near = (R.Pos - W.Ball.Pos).Len2D();
    const float Lead = Unit(.36f * Read + .24f * Skill + .40f * TechniqueLevel(P.Profile.ThroughPass));
    const float Length = ClampF(.41f + .048f * Near, .46f, 1.72f) + Prep;
    float Best = -1.e4f;
    Vec3 Spot = R.Pos;
    const float Width = .34f + .36f * Lead;
    for (float Bend : {0.f, -Width, Width})
    {
        const Vec3 Axis = (RouteAxis + Vec3(0, Dir * Bend, 0)).Norm2D();
        const float Toward = ClampF(Vec3::Dot2D(Run, Axis), -Top, Top);
        const float Ramp = std::min(Length, (Top - Toward) / Burst);
        const float Reach = Toward * Ramp + .5f * Burst * Ramp * Ramp + (Length - Ramp) * Top;
        const float Limit = std::min(11.5f, 4.8f + Near * .18f);
        const float FreeRun = ClampF(Reach * (.64f + .19f * Lead + .10f * Break), 1.45f, Limit);
        Vec3 Point = Inside(R.Pos + Axis * FreeRun + (Run - Axis * Toward) * .16f, 1.4f);
        const float Distance = (Point - W.Ball.Pos).Len2D();
        const FBallChoice C{EChoice::Through, R.Index, Point, 0, 0, Power};
        const float Flight = Travel(W, P, C);
        const float ETA = Arrival(R, Point);
        const float Room = Space(W, P.Team, Point, .43f);
        const float Path = Lane(W, P.Team, W.Ball.Pos, Point, Flight, Prep, false);
        const float Advance = Point.X * Dir - Depth;
        const float IntoBox = Unit((std::fabs(Out) - std::fabs(Point.Y)) * .36f);
        const float Safety = Unit((Room - 1.f) / 4.f);
        const float Stretch = std::max(0.f, ETA - Flight - Prep);
        const float Score = Path * (.55f + .31f * Read) + .37f * Safety - 1.5f * Stretch +
                            (.055f + .12f * Long) * Unit(Advance / 6.f) + .12f * Outside * IntoBox -
                            .095f * std::fabs(Bend) - .33f * Unit((Distance - 32.f) / 2.f);
        if (Score > Best)
        {
            Best = Score;
            Spot = Point;
        }
    }
    return Spot;
}

// A switch can be intercepted well before the landing point. Compare the
// earliest reachable high ball and the following control, including the time
// a marker spends turning. A point outside the receiver is useful if it lets
// them play forward, but carries a real cost near the touchline.
struct FSwitchOption
{
    Vec3 Aim{};
    float Room = 0.f;
    float Access = 0.f;
};

static FSwitchOption SwitchTarget(const FSimMatchWorld &W, const FSimPlayer &P, const FSimPlayer &R, float Prep,
                                  float Dir, float Power)
{
    const Vec3 Start = W.Ball.Pos;
    const float Wide = Sign(R.Pos.Y);
    const float Scan = Awareness(P);
    const float Range = (R.Pos - Start).Len2D();
    const float Read = .53f * Scan + .47f * TechniqueLevel(P.Profile.LongPass);
    const Vec3 Run = R.Pos + R.Vel * ClampF(.019f * Range, .46f, .82f);
    const float Stretch = Unit((Range - 22.f) / 17.f);
    float Best = -100.f;
    FSwitchOption Result;
    const float Gain = ClampF(R.Vel.X * Dir * .38f, -.90f, 2.2f);
    const float Push = 2.5f + 2.1f * Stretch + 1.6f * Read;
    for (const Vec3 &Offset : {Vec3{}, Vec3(Gain, Push, 0), Vec3(5.1f, Push + .95f, 0), Vec3(-4.7f, Push + .65f, 0),
                               Vec3(4.f, .55f, 0), Vec3(-1.f, Push + 3.f, 0)})
    {
        const Vec3 Target = Inside(Run + Vec3(Dir * Offset.X, Wide * Offset.Y, 0), 2.85f);
        const Vec3 Path = Target - Start;
        const float D = Path.Len2D();
        if (D > 53.f || D < 18.f) continue;
        const float Flight = AirTime(D, Power, false);
        // Descending through about 2.45 m and 1.05 m respectively. Estimate
        // the final horizontal speed after drag without simulating a kick.
        const float Drop = .46f * GravityZ * Flight;
        const float High = ClampF(2.40f / Drop, .17f, .45f);
        const float Low = .90f / Drop;
        const Vec3 Exit = Path * (.84f / Flight);
        const Vec3 First = Target - Exit * High;
        const Vec3 Trap = Target - Exit * Low;
        const float Receiver = Arrival(R, Trap, .58f);
        const float Slack = Flight + Prep - Low - Receiver;
        if (Slack < -.13f) continue;
        float Margin = 5.f;
        for (int J = 11 * (1 - P.Team); J < 11 * (2 - P.Team); ++J)
        {
            const auto &O = W.Players[J];
            if (O.Unavailable() || (O.Pos - First).Len2D() > 31.f) continue;
            const float Reaction = .35f - .16f * Ability(O.Profile.Interception);
            const float Window = Reaction - Flight - Prep * .5f;
            const float Air = Arrival(O, First, .70f) + High;
            const float At = Arrival(O, Trap, .84f) + Low;
            Margin = std::min(Margin, Window + std::min(At, Air));
        }
        const float Room = Unit(.54f + Margin * .83f);
        const float Accessible = Unit(.44f + Slack * 1.25f);
        const float Advance = (Trap.X - R.Pos.X) * Dir;
        const float Open = Space(W, P.Team, Trap, .58f);
        const float Channel = Lane(W, P.Team, Start, Target, Flight, Prep, true);
        const float Sideline = Unit((std::fabs(Target.Y) - 27.2f) / 4.f);
        const float Score = (.44f + .31f * Read) * Room + .24f * Accessible + .28f * Channel +
                            .17f * Unit((Open - 1.f) / 7.f) + .16f * Unit((Advance + 5.f) / 11.f) -
                            (.11f + .12f * (1.f - Read)) * Sideline - .04f * Unit((D - 40.f) / 11.f);
        if (Score > Best)
        {
            Result = {Target, Room, Accessible};
            Best = Score;
        }
    }
    if (Best < -50.f) Result.Aim = Inside(Run, 2.f);
    return Result;
}

// Outlet from the keeper, or the defender's first action after receiving it.
// A forward may cover several metres while the keeper drops the ball. Evaluate
// the actual planting delay, then the race to intermediate points on the lane.
struct FBuildLane
{
    float Block = 0, Trap = 0, Relief = 0;
};

// A forward can decelerate during the keeper's drop and head the rising
// ball straight back at goal. Sample only the climb, with a neutral strike.
// Test continuation and braking separately. A runner sprinting across the
// path cannot change direction as quickly as a stationary screen.
static float RisingTraffic(const FSimMatchWorld &W, const FSimPlayer &G, Vec3 Aim, float Flight, float Prep,
                           int Receiver, float Power)
{
    FSimBall B = W.Ball;
    B.OwnerIdx = -1;
    B.Pos.Z = BallRadius;
    const Vec3 Axis = (Aim - B.Pos).Norm2D();
    Aim.Z = .27f;
    B.Spin = Vec3(Axis.Y * 10.f, -Axis.X * 10.f, 0.f) * ClampF(.72f + .0055f * G.Profile.FootPower, .75f, 1.32f);
    const float Limit = ClampF(.84f + .0028f * G.Profile.FootPower, .86f, 1.15f) * (28.f + 6.f * Power);
    B.Vel = PlanFlight(Aim - B.Pos, B.Spin, Flight, Limit);
    float Risk = 0.f;
    constexpr float Step = 1.f / 40.f;
    for (int K = 1; K <= 32 && Step * K < Flight * .55f; ++K)
    {
        AdvanceFreeBall(B, Step, W.Water, W.LooseSnow);
        if (B.Pos.Z > 3.18f || B.Vel.Z < -.01f) break;
        const float Time = Prep + K * Step;
        for (const auto &O : W.Players)
        {
            if (O.Unavailable() || O.Index == Receiver || O.Index == G.Index || O.StunTimer > Time + .06f) continue;
            const Vec3 Gap = B.Pos - O.Pos;
            const float Window = 2.7f + 9.f * Time;
            if (Vec3::Dot2D(Gap, Gap) > Window * Window) continue;
            const float Height = AirHeight(O, false);
            if (B.Pos.Z > Height + .22f) continue;
            const bool Ally = O.Team == G.Team;
            const float Move = std::max(0.f, Time - O.StunTimer);
            const float V = O.Vel.Len2D();
            const float Stop = V / (4.6f + .039f * O.Profile.Burst);
            const float Brake = ClampF(Move - .12f, 0.f, Stop);
            const float Drift = std::min(Move, .12f) + Brake * (1.f - .5f * Brake / std::max(.01f, Stop));
            const float Distance = std::min((Gap - O.Vel * Move).Len2D(), (Gap - O.Vel * Drift).Len2D());
            // A stationary guard needs time to read the planted foot.
            const float Notice = .30f - .12f * TechniqueLevel(O.Profile.Interception);
            const float Free = std::max(0.f, Move - Notice - .54f * Stop);
            const float StepIn = Ally ? 0.f : std::min(.95f, 2.5f * Free * Free);
            const float Width = AirWidth(O, B.Pos.Z, false) + StepIn;
            const float Air = Unit((Height + .22f - B.Pos.Z) / .39f);
            const float Close = Unit((Width + .85f - Distance) / .95f);
            Risk = std::max(Risk, Close * Air * (Ally ? .94f : 1.f));
        }
        if (Risk >= .999f) break;
    }
    return Risk;
}

// For a long kick the first obstruction can be a teammate or an
// onrushing forward before the ball has even climbed above head height.
// Estimate the approach to that low segment from positions and velocities
// visible now, including the fall to the boot. No release RNG or later state.
static float KickTraffic(const FSimMatchWorld &W, const FSimPlayer &G, Vec3 Target, float Flight, float Prep, bool High,
                         int Receiver, float Power = .94f)
{
    const Vec3 Course = Target - W.Ball.Pos;
    const float Range = Course.Len2D();
    if (Range < 2.5f || Flight <= 0) return 0;
    if (High && G.Profile.bIsGK) return RisingTraffic(W, G, Target, Flight, Prep, Receiver, Power);
    const Vec3 Axis = Course.Norm2D();
    const float Speed = High ? ClampF(1.16f * Range / Flight, 12.f, 34.f) : ClampF(1.10f * Range / Flight, 7.f, 26.f);
    const float Up = High ? GravityZ * Flight * .47f : 0.f;
    float Risk = 0;
    for (const auto &Other : W.Players)
    {
        if (Other.Index == G.Index || Other.Index == Receiver || Other.Unavailable()) continue;
        const Vec3 Offset = Other.Pos - W.Ball.Pos;
        const float Horizon = High ? 7.9f : std::min(Range - 1.1f, 17.f);
        if (Vec3::Dot2D(Offset, Offset) > (Horizon + 5.f) * (Horizon + 5.f)) continue;
        const bool Ally = Other.Team == G.Team;
        // Consider both current position and likely continuation. The
        // opposition may brake to meet the ball, but cannot teleport.
        const Vec3 AtKick = Offset + Other.Vel * std::min(Prep, .51f);
        const Vec3 Relative = Axis * Speed - Other.Vel;
        const float Delta = ClampF(Vec3::Dot2D(AtKick, Relative) / std::max(1.f, Vec3::Dot2D(Relative, Relative)), 0.f,
                                   std::min(Flight, High ? .52f : .77f));
        const float RangeAt = Speed * Delta;
        if (RangeAt > Horizon || Vec3::Dot2D(AtKick, Axis) < -.52f) continue;
        const float Gap = (AtKick - Relative * Delta).Len2D();
        const float Height = BallRadius + Delta * (Up - .5f * GravityZ * Delta);
        const float Reach = Other.Profile.HeightM + (Ally ? .07f : .23f);
        const float Clear = High ? Unit((Reach + .3f - Height) / .57f) : 1.f;
        const float Ready = Ally ? 1.f : Unit((Prep + Delta - Other.StunTimer + .16f) / .16f);
        const float Lane = Unit(((Ally ? 1.31f : 1.92f) - Gap) / (Ally ? .78f : 1.12f));
        Risk = std::max(Risk, Lane * Clear * Ready * (Ally ? .95f : 1.f));
    }
    return Risk;
}

// Test a proposed arc using the same free-flight model as live play, with
// neutral side spin. Never inspect the random strike error or a future order.
// A runner must be able to play the ball beyond the line, not just reach
// its projected landing point after an earlier interception.
static float ArcRace(const FSimMatchWorld &W, const FSimPlayer &P, const FSimPlayer &R, Vec3 Aim, float Time,
                     float Prep, float Dir, float Power, float Line)
{
    FSimBall B = W.Ball;
    B.OwnerIdx = -1;
    const Vec3 Axis = (Aim - B.Pos).Norm2D();
    B.Spin = Vec3(Axis.Y * 10.f, -Axis.X * 10.f, 0.f) * ClampF(.72f + .0055f * P.Profile.FootPower, .75f, 1.32f);
    Aim.Z = .27f;
    const float Limit = ClampF(.84f + .0028f * P.Profile.FootPower, .86f, 1.15f) * (28.f + 6.f * Power);
    B.Vel = PlanFlight(Aim - B.Pos, B.Spin, Time, Limit);
    // As in AdvanceStrike, a bouncing ball must settle before contact.
    B.Pos.Z = BallRadius;
    const int Count = std::max(14, int(std::ceil(Time * 21.f)));
    const float Step = Time / Count;
    float Earliest = 5.f;
    float Control = 0.f;
    bool Reachable = false;
    for (int K = 1; K <= Count; ++K)
    {
        AdvanceFreeBall(B, Step, W.Water, W.LooseSnow);
        if (B.Pos.Z > 3.25f) continue;
        const float At = Step * K;
        const bool High = B.Pos.Z >= 1.35f;
        const float Reach = High ? AirWidth(R, B.Pos.Z, false) : .56f;
        const float Gap = Prep + At - Arrival(R, B.Pos, Reach);
        const bool CanReach = B.Vel.Z <= 2.3f && B.Pos.Z <= AirHeight(R, false) && Gap >= -.025f;
        const float Depth = B.Pos.X * Dir - Line;
        if (CanReach && !Reachable)
        {
            if (Depth < -.8f) return 0.f;
            Reachable = true;
        }
        for (int I = (1 - P.Team) * 11; I < (2 - P.Team) * 11; ++I)
        {
            const auto &D = W.Players[I];
            if (D.Unavailable()) continue;
            const Vec3 Delta = B.Pos - D.Pos;
            const float Radius = 2.f + 9.6f * (At + Prep);
            if (Vec3::Dot2D(Delta, Delta) > Radius * Radius) continue;
            const bool Hands = D.Profile.bIsGK && B.Pos.X * Dir >= PitchHalfX - 16.5f && std::fabs(B.Pos.Y) < 20.16f;
            if (B.Pos.Z > AirHeight(D, Hands)) continue;
            const float Width = High ? AirWidth(D, B.Pos.Z, Hands) : Hands ? 1.05f : .66f;
            const float Notice = (Hands ? .22f : .30f) - .12f * TechniqueLevel(D.Profile.Interception);
            const float Closing = Unit(Vec3::Dot2D(D.Vel, Delta.Norm2D()) * .23f);
            const float ETA = Arrival(D, B.Pos, Width) + Notice * (1.f - .63f * Closing);
            Earliest = std::min(Earliest, ETA - At - Prep * .38f);
        }
        if (Earliest < -.12f) break;
        if (!CanReach) continue;
        const float Race = Unit((Earliest + .12f) / .43f);
        const float Behind = Unit((Depth + .75f) / 3.5f);
        const float Touch = High ? .52f + .18f * TechniqueLevel(R.Profile.Heading) : 1.f;
        Control = std::max(Control, Race * Behind * Touch * Unit((Gap + .20f) / .35f));
    }
    return Control;
}

// Play over a closing line into the runner's path. The launch corridor,
// first playable descending ball and the goalkeeper's advance are separate
// races. Keep the ordinary pass and the ground through ball in contention.
struct FOverLine
{
    Vec3 Target{};
    float Opening = 0.f, Access = 0.f;
};
static FOverLine OverLine(const FSimMatchWorld &W, const FSimPlayer &P, const FSimPlayer &R, float Dir, float Prep,
                          float Power, float Line, Vec3 Route)
{
    FOverLine Out;
    const Vec3 From = W.Ball.Pos;
    const float Gap = Line - R.Pos.X * Dir;
    const float D = (R.Pos - From).Len2D();
    if (Line < 9.f || Line > 39.f || Gap > 7.8f || Gap < -.1f || R.Pos.X * Dir < From.X * Dir + 7.f || D > 31.f ||
        D < 12.f || std::fabs(R.Pos.Y) > 21.f || R.Vel.X * Dir < -.7f || R.Stamina < 13.f || R.StunTimer > 0 ||
        R.BraceTime > 0.f || P.Profile.bIsGK)
        return Out;
    const float Read = Awareness(P);
    const float Touch = TechniqueLevel(P.Profile.LongPass);
    const float Across = ClampF(.44f * (Route.Y - R.Pos.Y) + .35f * R.Vel.Y, -3.7f, 3.7f);
    const float Pace = Unit(R.Vel.X * Dir / 5.f);
    for (float Bend : {0.f, 2.9f, -2.9f})
        for (float Yard : {4.9f, 8.6f})
        {
            const float Depth = std::min(Line + Yard, R.Pos.X * Dir + 7.4f + 4.2f * Pace + 1.9f * Read);
            if (Depth < Line + 2.6f || Depth > 45.5f) continue;
            const Vec3 Aim{Dir * Depth, R.Pos.Y + Across + Dir * Bend, 0};
            const Vec3 Axis = Aim - From;
            const float Length = Axis.Len2D();
            if (Length < 18.5f || Length > 41.f || std::fabs(Aim.Y) > 23.5f) continue;
            const float Time = AirTime(Length, Power, false);
            const Vec3 Exit = Axis * (.84f / Time);
            const float Falling = .46f * GravityZ * Time;
            const float Low = .88f / Falling;
            const Vec3 Trap = Aim - Exit * Low;
            if (Trap.X * Dir < Line + .95f) continue;
            const float Slack = Time + Prep - Low - Arrival(R, Trap, .64f);
            if (Slack < -.10f) continue;
            const float Launch = KickTraffic(W, P, Aim, Time, Prep, true, R.Index);
            if (Launch > .5f) continue;
            const float Through = Lane(W, P.Team, From, Aim, Time, Prep, true);
            if (Through < .40f) continue;
            const auto Roll = FBallChoice{EChoice::Through, R.Index, Trap, 0, 0, Power};
            const float Floor = Lane(W, P.Team, From, Trap, Travel(W, P, Roll), Prep, false);
            const float Beats = Unit((Through - Floor + .02f) / .55f);
            if (Floor > .71f && Beats < .25f) continue;
            const float Ideal = ArcRace(W, P, R, Aim, Time, Prep, Dir, Power, Line);
            if (Ideal < .44f) continue;
            // Require some tolerance for placement. Do not use the actual
            // motor error, including when two formations share the seed.
            const float Error = (.026f + .052f * (1.f - Touch) + .018f * (1.f - P.Profile.ProficiencyMul));
            const Vec3 Side = Vec3(-Axis.Y, Axis.X, 0) * Error;
            const float Left = ArcRace(W, P, R, Aim + Side, Time, Prep, Dir, Power, Line);
            const float Right = ArcRace(W, P, R, Aim - Side, Time, Prep, Dir, Power, Line);
            const float Chance = Ideal * .52f + (Left + Right) * .24f;
            if (Chance < .47f) continue;
            const float Score = .28f * Chance + .18f * Unit(Slack + .32f) + .27f * Through + .19f * Beats +
                                .14f * Unit((Trap.X * Dir - Line) / 6.f) - .13f * Launch -
                                .11f * Unit((std::fabs(Aim.Y) - 7.f) / 14.f) -
                                .10f * Unit((Length - 28.f) / 12.f) * (1.f - Touch);
            if (Score > .54f + .12f * (1.f - Read) && Score > Out.Opening)
            {
                Out.Target = Aim;
                Out.Opening = Score;
                Out.Access = Chance;
            }
        }
    return Out;
}

static FBuildLane BuildLane(const FSimMatchWorld &W, const FSimPlayer &P, const FBallChoice &C, float TravelSec,
                            float Prep, float Dir)
{
    FBuildLane R;
    R.Block = LaunchBlock(W, P.Team, C.Target, Prep);
    // This evaluation is also used on the first pass after the goalkeeper's
    // outlet. A centre-back's attempted switch can meet the same press on the
    // rising arc. Rebuild from the real receiver and his current planting time.
    const float Traffic = C.Lofted() ? RisingTraffic(W, P, C.Target, TravelSec, Prep, C.Receiver, C.Power)
                                    : KickTraffic(W, P, C.Target, TravelSec, Prep, false, C.Receiver, C.Power);
    R.Block = std::max(R.Block, Traffic);
    if (C.Lofted()) return R;
    const Vec3 Path = C.Target - W.Ball.Pos;
    const float Range = Path.Len2D();
    if (Range < 1.f) return R;
    const Vec3 Axis = Path.Norm2D();
    const auto &M = W.Players[C.Receiver];
    const float Receive = .24f - .12f * TechniqueLevel(M.Profile.FirstTouch);
    for (int J = (1 - P.Team) * 11; J < (2 - P.Team) * 11; ++J)
    {
        const auto &O = W.Players[J];
        if (O.Unavailable() || (O.Pos - W.Ball.Pos).Len2D() > Range + 11.f) continue;
        const Vec3 Gap = O.Pos - W.Ball.Pos;
        const float Along = Vec3::Dot2D(Gap, Axis);
        if (Along < -3.f || Along > Range + 8.f) continue;
        const float Sense = TechniqueLevel(O.Profile.Interception);
        const float Read = .34f - .13f * Sense;
        const float Deadline = Prep + TravelSec;
        const float Press = Arrival(O, C.Target, 1.f) + Read;
        const float Race = std::max(Deadline, Arrival(M, C.Target)) + Receive - Press;
        R.Trap = std::max(R.Trap, Unit((.29f + Race) / .55f));
        const float Blend = (Along + Vec3::Dot2D(O.Vel, Axis) * std::min(.43f, Prep + TravelSec * .5f)) / Range;
        for (float Frac : {.18f, .40f, .68f, ClampF(Blend, .07f, .94f)})
        {
            const float At = TravelSec * Frac * (.81f + .19f * Frac);
            const Vec3 Point = W.Ball.Pos + Path * Frac;
            const float Time = Prep + At;
            const float Arrive = Arrival(O, Point, .72f + .21f * Sense);
            const float Close = Unit((Time - Read - Arrive + .096f) / .26f);
            const Vec3 Track = O.Pos + O.Vel * std::min(Time, .52f);
            const float Blocking = Unit((1.59f - (Point - Track).Len2D()) / .83f) *
                                   Unit((Time - std::max(O.StunTimer, O.TouchCooldown) + .10f) / .18f);
            R.Block = std::max(R.Block, std::max(Close, Blocking));
        }
    }
    const float Width = Unit((std::fabs(C.Target.Y) - 4.f) / 13.f);
    const float Advance = Unit(((C.Target.X - P.Pos.X) * Dir - 1.f) / 10.f);
    const float Escape = Unit((C.Target.X * Dir + 42.f) / 14.f);
    R.Relief = (1.f - R.Block) * (1.f - R.Trap) * (.41f * Width + .35f * Advance + .24f * Escape);
    return R;
}
