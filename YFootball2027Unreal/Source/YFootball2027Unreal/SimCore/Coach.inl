// Only completed possessions feed the coach. Coordinates follow the attacking
// team, so an opponent's positive flank is our negative flank after either kick-off.
void FSimMatchWorld::ObserveCoach()
{
    auto& S = CoachSequence;
    const auto& R = AI.Control;
    const bool Live = Phase == EMatchPhase::LivePlay;
    const int Holder = Live && R.Stable ? R.Holder : -1;
    const int Team = Holder < 0 ? -1 : Players[Holder].Team;
    if (S.Team >= 0 && (!Live || (Team >= 0 && S.Team != Team)))
    {
        S.Lost = Live;
        S.Chance = TeamStats[S.Team].XG - S.InitialXG >= .12f;
        for (int T = 0; T < 2; ++T)
            if (CoachActive(T)) ReviewSequence(T, S);
        S = {};
    }
    if (Team < 0) return;
    // A newly activated coach waits for the first settled possession.
    // Changing control mode mid-duel must not replace a running press.
    for (int T = 0; T < 2; ++T)
        if (CoachActive(T) && S.Team == Team) Coaches[T].HasControlRead = true;
    if (S.Team < 0) S.InitialXG = TeamStats[Team].XG;
    S.Team = Team;
    const float Dir = Team ? -HomeAttackDir : HomeAttackDir;
    const float X = Ball.Pos.X * Dir, Y = Ball.Pos.Y * Dir;
    S.Advanced |= X > 18.f;
    S.Box |= X > 36.f && std::fabs(Y) < 20.16f;
    if (!S.Wing && X > 26.f && std::fabs(Y) > 15.f) S.Wing = Y > 0 ? 1 : -1;
    if (S.PressSide && X > -20.f) S.Escaped = true;
    if (!S.PressSide && X < -30.f && !Players[Holder].Profile.bIsGK)
        for (const auto& P : Players)
            if (P.Team != Team && !P.Unavailable() && (P.Pos - Ball.Pos).Len2D() < 3.f)
            {
                S.PressSide = Y > 0 ? 1 : -1;
                break;
            }
}

void FSimMatchWorld::ReviewSequence(int T, const FCoachSequence& S)
{
    auto& C = Coaches[T];
    const int Margin = T ? AwayGoals - HomeGoals : HomeGoals - AwayGoals;
    using Move = ECoachMove;
    using Event = FCoachEvent;
    auto Log = [&](Event::EResult Result) {
        CoachHistory.push_back({T,C.Side,C.Before,C.Samples,C.Failures,C.Trials,MatchMinutes,C.Move,Result});
        const char* Action = C.Move == Move::Escape ? "受压接应" : C.Move == Move::Shield ? "边路保护" : "禁区接应";
        const char* Status = Result == Event::Start ? "调整" : Result == Event::Revise ? "改用备选" :
                             Result == Event::Improved ? "改善后恢复" : Result == Event::Expired ? "观察到期" :
                             Result == Event::Safety ? "保护性撤回" : "撤回";
        char Text[140];
        std::snprintf(Text,sizeof(Text),"%s %s教练 %s%s%s",EventLabel().c_str(),T?"客队":"主队",
                      Status,C.Side>0?"左侧":C.Side<0?"右侧":"",Action);
        EventLog.emplace_back(Text);
        // Preserve the current press until the next regular shape update.
        if (AI.Possession == T && AI.Control.Stable) AI.ShapeIn = 0;
    };
    auto Reset = [&] {
        const float Last = C.LastSub;
        C = {};
        C.Cooldown = 2;
        C.LastSub = Last;
        C.HasControlRead = true;
    };
    if (C.Move != Move::Base)
    {
        const bool Own = S.Team == T;
        // A high-quality chance conceded inside the box takes priority over
        // progress on a single flank, especially after a risky adjustment.
        if ((!Own && S.Box && S.Chance) ||
            (C.Move == Move::Create && (Margin >= 2 || (Margin > 0 && MatchMinutes >= 75))))
        {
            Log(Event::Safety);
            Reset();
            return;
        }
        const bool Relevant = C.Move == Move::Shield ? !Own :
                              Own && (C.Move == Move::Escape ? S.PressSide != 0 : S.Advanced);
        if (Relevant)
        {
            ++C.Trials;
            C.Failures += C.Move == Move::Shield ? S.Wing == -C.Side :
                          C.Move == Move::Escape ? S.Lost && !S.Escaped : !S.Box && !S.Chance;
        }
        // A repeated failed exit is actionable earlier than a single
        // successful one. No low-sample observation can earn "improved".
        const bool RepeatLoss = C.Move == Move::Escape && C.Trials == 1 &&
            C.Failures == 1 && ElapsedMinutes() - C.Start >= 9.f;
        const int Required = C.Move == Move::Shield ? 4 : 2;
        if (C.Trials >= Required || RepeatLoss)
        {
            if (C.Failures * C.Samples < C.Before * C.Trials)
            {
                Log(Event::Improved);
                Reset();
            }
            else if (!C.Alternative)
            {
                Log(Event::Revise);
                C.Alternative = true;
                C.Start = ElapsedMinutes();
                C.Before = C.Failures;
                C.Samples = C.Trials;
                C.Failures = C.Trials = 0;
            }
            else { Log(Event::Restore); Reset(); }
        }
        else if (ElapsedMinutes() - C.Start >= 19.f) { Log(Event::Expired); Reset(); }
        return;
    }
    if (C.Cooldown > 0) { --C.Cooldown; return; }
    C.Recent[C.Cursor++ % C.Recent.size()] = S;
    int Pressure[2]{}, Loss[2]{}, Wing[2]{}, Opp = 0, Advanced = 0, Entries = 0;
    for (const auto& A : C.Recent)
    {
        if (A.Team < 0) continue;
        if (A.Team == T)
        {
            if (A.PressSide)
            {
                ++Pressure[A.PressSide > 0];
                Loss[A.PressSide > 0] += A.Lost && !A.Escaped;
            }
            Advanced += A.Advanced;
            Entries += A.Box || (A.Advanced && A.Chance);
        }
        else { ++Opp; if (A.Wing) ++Wing[A.Wing < 0]; }
    }
    auto Begin = [&](Move M, int Side, int Failures, int Count) {
        C.Move = M;
        C.Side = Side;
        C.Before = Failures;
        C.Samples = Count;
        C.Start = ElapsedMinutes();
        Log(Event::Start);
    };
    for (int I : {0,1})
        if (Loss[I] >= 2 && 2 * Loss[I] >= Pressure[I])
            return Begin(Move::Escape,2*I-1,Loss[0]+Loss[1],Pressure[0]+Pressure[1]);
    for (int I : {0,1})
        if (Wing[I] >= 2 && 2 * Wing[I] >= Opp)
            return Begin(Move::Shield,2*I-1,Wing[I],Opp);
    if (Advanced >= 3 && !Entries && Margin < 2 && !(Margin > 0 && MatchMinutes >= 75))
        Begin(Move::Create,0,Advanced,Advanced);
}

void FSimMatchWorld::ApplyCoach(int T, FTeamPlan& Plan) const
{
    using namespace Tactics;
    const auto& C = Coaches[T];
    const auto Style = Config.Tactics[T].Style;
    const float X = Ball.Pos.X * (T ? -HomeAttackDir : HomeAttackDir);
    const int Margin = T ? AwayGoals - HomeGoals : HomeGoals - AwayGoals;
    const float Late = Unit((MatchMinutes - 57.f) / 30.f);
    const float Extra = Unit((std::abs(Margin) - 1.f) / 2.f);
    if (C.HasControlRead && Late > 0 && Margin)
    {
        // Delay the extra chase until the ball leaves our defensive third.
        const float Chase = Margin < 0 ? Unit((X + 27.f) / 12.f) : -1.f;
        const float Push = Chase * Late * (.19f * Extra);
        Plan.Risk = ClampF(Plan.Risk + Push, -1.f, 1.f);
        Plan.Tempo = Unit(Plan.Tempo + .65f * Push);
        Plan.Press = Unit(Plan.Press + .7f * Push);
    }
    // Possession instructions must not stretch a defending team.
    if (C.Move == ECoachMove::Base || C.Move == ECoachMove::Shield || AI.Possession != T) return;
    float Skill = 0, Aerial = 0, Service = 0;
    int Forwards = 0;
    int N = 0;
    for (int I = T*11+1; I < T*11+11; ++I)
    {
        const auto& P = Players[I];
        if (P.Unavailable()) continue;
        const auto& A = P.Profile;
        Skill += (A.ShortPass + A.Vision + A.BallControl) / 3.f;
        if (Striker(P))
        {
            ++Forwards;
            Aerial = std::max(Aerial, (A.Heading + A.Jumping) * .5f + (A.bHasHeadingSkill ? 4.f : 0.f));
        }
        if (Winger(P) || FullBack(P) || std::fabs(P.ShapeY()) > .2f)
            Service = std::max(Service, A.Crossing + (A.bHasPinpointCross ? 4.f : 0.f));
        ++N;
    }
    if (C.Move == ECoachMove::Escape && X < -20)
    {
        const bool Pass = (Style == EPlayStyle::Possession || (Skill > 66*N && Style != EPlayStyle::LongBall));
        Plan.Direct = ClampF(Plan.Direct + (Pass != C.Alternative ? -.19f : .23f), -1.f, 1.1f);
        Plan.Width = std::min(1.36f, Plan.Width + .09f);
    }
    if (C.Move == ECoachMove::Create && X > 10.f && !(Margin > 0 && Late > .6f))
    {
        // A wide route needs service and a target. Two forwards can
        // split the centre-backs, whereas a lone striker needs a clearer edge.
        const bool WideStyle = Style == EPlayStyle::WingPlay || Style == EPlayStyle::LongBall;
        const bool Cross = Service >= 60.f && Aerial >= 60.f &&
            .5f * (Service + Aerial) + (WideStyle ? 3.f : 0.f) + (Forwards > 1 ? 2.f : 0.f)
                >= Skill / std::max(N, 1) + 2.f;
        Plan.Wide = (C.Alternative ? !Cross && Service >= 60.f && Aerial >= 60.f : Cross) ? 1.f : 0.f;
        Plan.Width = ClampF(Plan.Width + (Plan.Wide ? .05f : -.05f),.68f,1.36f);
        Plan.Tempo = Unit(Plan.Tempo + (C.Alternative ? -.04f : .06f));
    }
}
