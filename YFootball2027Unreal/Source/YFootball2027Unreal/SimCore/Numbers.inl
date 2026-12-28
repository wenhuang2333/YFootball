namespace Tactics
{
// Temporary football duties for a team that has lost a player. The registered
// player, actual ability, position proficiency, anchor and substitution slot
// do not change. Re-evaluate on the same snapshot for both teams.
static void Reorganise(FSimMatchWorld &W, int Team, int Count)
{
    const int First = 11 * Team + 1, End = First + 10;
    if (Count == 11 || W.Players[Team * 11].Unavailable() || !W.Players[Team * 11].Profile.bIsGK) return;
    const int Margin = Team ? W.AwayGoals - W.HomeGoals : W.HomeGoals - W.AwayGoals;
    const auto &T = W.Config.Tactics[Team];
    const bool Chase = Margin < 0 && W.MatchMinutes >= (Margin < -1 ? 53.f : 70.f);
    int NativeCentre = 0, NativeWide = 0, NativeFront = 0;
    std::array<int, 10> Pool{};
    int N = 0;
    for (int I = First; I < End; ++I)
    {
        const auto &P = W.Players[I];
        if (P.Unavailable()) continue;
        NativeCentre += CentreBack(P);
        NativeWide += FullBack(P);
        NativeFront += Striker(P);
        Pool[N++] = I;
    }
    // Three at the back when the four would leave no compact midfield.
    // Keep a pair up when chasing late or when a two-striker side is level.
    const bool Three = Count <= 8 || (NativeCentre >= 2 && !NativeWide) || (Chase && (Count <= 9 || T.Mentality > 61));
    const int Backs = Three ? 3 : 4;
    const int High =
        Count >= 9 && (Chase || (Count == 10 && Margin == 0 && NativeFront >= 2 && T.Mentality >= 55)) ? 2 : 1;
    const int Middle = N - Backs - High;
    if (Middle < 2) return;
    if (N != Count - 1 || N > 9) return;
    std::array<FTemporaryPost, 9> Duties{};
    int Jobs = 0;
    auto take = [&](EStandIn Task, float x, float y) { Duties[Jobs++] = {Task, x, y}; };
    auto score = [&](const FSimPlayer &P, const FTemporaryPost &Post)
    {
        const float x = Post.X, y = Post.Y;
        const auto Task = Post.Job;
        const auto &A = P.Profile;
        const float Depth = 105.f * P.AnchorNormX, Across = 68.f * P.AnchorNormY;
        const float Pos = .17f * std::fabs(Across - y) + .115f * std::fabs(Depth - x);
        float Fit = 0;
        switch (Task)
        {
        case EStandIn::High:
            Fit = 10.f * Striker(P) + 3.f * Winger(P) + .052f * A.Positioning + .04f * A.BallControl +
                  (T.Style == EPlayStyle::LongBall ? .049f * A.Heading : .052f * A.Speed);
            break;
        case EStandIn::Centre:
            Fit = 14.f * CentreBack(P) + 10.f * Pivot(P) + 1.4f * FullBack(P) + .079f * A.DefAwareness +
                  .058f * A.Tackling + .046f * A.Heading + .028f * A.Strength;
            break;
        case EStandIn::Side:
            Fit = 11.f * FullBack(P) + 2.f * (std::fabs(Across) > 15.f) + 1.1f * Pivot(P) + .054f * A.DefAwareness +
                  .052f * A.Tackling + .054f * A.Speed;
            break;
        case EStandIn::Screen:
            Fit = 7.f * Pivot(P) + 3.f * CentreBack(P) + .051f * A.Interception + .052f * A.DefAwareness +
                  .037f * A.ShortPass;
            break;
        default:
            Fit = .052f * A.ShortPass + .032f * A.Vision + .02f * A.Speed;
            break;
        }
        return Fit - Pos;
    };
    take(EStandIn::High, 28.f, High == 1 ? 0.f : 7.f);
    if (High == 2) take(EStandIn::High, 28.f, -7.f);
    if (Three) take(EStandIn::Centre, -27.f, 0);
    const float Half = Three ? 13.f : 7.f;
    for (float Sign : {1.f, -1.f})
        take(EStandIn::Centre, -25.f, Sign * Half);
    if (!Three)
        for (float Sign : {1.f, -1.f})
            take(EStandIn::Side, -21.f, Sign * 21.f);
    const bool Pair = Middle % 2 == 0;
    take(EStandIn::Screen, -8.f, Pair ? 6.f : 0.f);
    if (Pair) take(EStandIn::Middle, -3.f, -6.f);
    if (Middle >= 4 && !Pair)
        for (float Sign : {1.f, -1.f})
            take(EStandIn::Middle, -1.f, Sign * 10.f);
    if (Middle >= 3)
        for (float Sign : {1.f, -1.f})
            take(EStandIn::Middle, 3.f, Sign * (Three ? 20.f : 17.f));
    // Assign the unit together. Choosing the first suitable full-back
    // greedily can pull the only natural right-back across to the left.
    // <=9 outfielders after a dismissal, hence at most 512 small subsets.
    if (Jobs != N) return;
    float Value[9][9];
    for (int J = 0; J < N; ++J)
        for (int I = 0; I < N; ++I)
            Value[J][I] = score(W.Players[Pool[I]], Duties[J]);
    const int All = (1 << N) - 1;
    float Best[512];
    uint8_t Pick[512];
    Best[0] = 0;
    for (int Mask = 1; Mask <= All; ++Mask)
    {
        int J = -1;
        for (int Bits = Mask; Bits; Bits &= Bits - 1)
            ++J;
        Best[Mask] = -1.e6f;
        Pick[Mask] = 0;
        for (int I = 0; I < N; ++I)
            if (Mask & (1 << I))
            {
                const float Sum = Best[Mask ^ (1 << I)] + Value[J][I];
                if (Sum > Best[Mask])
                {
                    Best[Mask] = Sum;
                    Pick[Mask] = uint8_t(I);
                }
            }
    }
    int Mask = All;
    for (int J = N - 1; J >= 0; --J)
    {
        const int I = Pick[Mask];
        W.Players[Pool[I]].StandIn = Duties[J];
        Mask ^= 1 << I;
    }
}

static void ReadNumbers(FSimMatchWorld &W, FTacticalState &State)
{
    int Count[2] = {11, 11};
    for (auto &P : W.Players)
    {
        P.StandIn = {};
        if (P.Unavailable() && unsigned(P.Team) < 2) --Count[P.Team];
    }
    // Partial practice fields are not eleven-a-side red-card situations.
    if (Count[0] < 7 || Count[1] < 7 || (Count[0] == 11 && Count[1] == 11))
    {
        for (auto &Side : State.Team)
        {
            Side.Available = 11;
            Side.Extra = 0;
        }
        return;
    }
    for (int I = 0; I < 2; I++)
    {
        auto &Plan = State.Team[I];
        Plan.Available = Count[I];
        Plan.Extra = Count[I] - Count[1 - I];
        Reorganise(W, I, Count[I]);
    }
}

static void UseNumbers(const FSimMatchWorld &W, int Team, FTeamPlan &Plan)
{
    if (!Plan.Extra && Plan.Available == 11) return;
    const int Lead = Team ? W.AwayGoals - W.HomeGoals : W.HomeGoals - W.AwayGoals;
    const float Chase = Lead < 0 ? Unit((W.MatchMinutes - 54.f) / 28.f) : 0.f;
    const float Deficit = Unit(-Plan.Extra * .72f);
    const bool Attack =
        W.Ball.OwnerIdx >= 0 ? W.Ball.OwnerIdx / 11 == Team : W.GetTacticalState().Control.Advantage == Team;
    if (Plan.Available < 11)
    {
        const float Caution = Unit(.19f * (11 - Plan.Available) + Deficit * .72f) * (1.f - .78f * Chase);
        Plan.Press = Unit(Plan.Press - .23f * Caution);
        Plan.Risk = ClampF(Plan.Risk - .24f * Caution, -1, 1);
        if (!Attack) Plan.Width = ClampF(Plan.Width - .13f * Caution, .68f, 1.36f);
    }
    if (Plan.Extra > 0 && Attack)
    {
        // Stretch a compact block and move the spare player away from the ball.
        // Pass and shot execution, including error, is unchanged.
        const float Spare = std::min(1.f, .76f * Plan.Extra);
        Plan.Width = ClampF(Plan.Width + .16f * Spare, .68f, 1.36f);
        Plan.Tempo = Unit(Plan.Tempo + Spare * (.035f + .05f * Chase));
    }
}
}
