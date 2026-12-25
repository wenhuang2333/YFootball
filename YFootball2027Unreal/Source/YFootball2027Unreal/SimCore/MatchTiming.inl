// Included inside namespace YSim. Match time and the movement timestep are independent.
int FSimMatchWorld::TicksPerMinute() const
{
    return 40 * std::max(1, Config.RealDurationMinutes);
}

int FSimMatchWorld::AddedSeconds() const
{
    const int T = TicksPerMinute();
    return std::max(0, Clock().Ticks - (PeriodEnd()-PeriodStart())*T) * 60 / T;
}

void FSimMatchWorld::ResumeSecondHalf()
{
    if (Phase != EMatchPhase::HalfTime) return;
    ResumeRequested = true;
    if (!IntervalTicks) StartPeriod();
}

void FSimMatchWorld::StartPeriod()
{
    ++Half;
    MatchMinutes = float(PeriodStart());
    LastWholeMinute = PeriodStart();
    HomeAttackDir = Half % 2 ? 1 : -1;
    ResumeRequested = ClockRunning = WaitingPenalty = false;
    PenaltyViewTicks = 0;
    ApplyPendingHomeSubs();
    SetupKickOff((Half-1)%2);
    // Mask the cut to the new half even when there are no changes to the XI.
    RestartStage = ERestartStage::Black;
    RestartTicks = 18;
    ++RestartSerial;
    ShowBanner(Half==2?"SECOND HALF":"EXTRA TIME",
        Half==2?"下半场易边再战":Half==3?"加时赛上半场":"加时赛下半场", 2.6f);
}

void FSimMatchWorld::AdvanceClock()
{
    auto& C = Periods[Half-1];
    const int T = TicksPerMinute();
    const int End = (PeriodEnd()-PeriodStart())*T;
    // Count each lost tick once, including a delay straddling the board.
    if (RestartStage!=ERestartStage::None && ++DeadTicks > AllowanceTicks)
    {
        ++C.Lost;
        if (SubDelay>0) { ++C.Substitutions; --SubDelay; }
        else if (SetPieceType==ESetPieceType::KickOff) ++C.Goals;
        else if (SetPieceType==ESetPieceType::FreeKick) ++C.Discipline;
        else ++C.Routine;
        if (C.Announced>=0) ++C.Target;
    }
    ++C.Ticks;
    MatchMinutes = PeriodStart() + float(std::min(C.Ticks,End))/T;
    const int Whole = PeriodStart()+std::min(C.Ticks,End)/T;
    while (LastWholeMinute < Whole)
    {
        ++LastWholeMinute;
        for (auto& S:PlayerStats)
            if (S.bOnPitch && !S.bSentOff) ++S.Minutes;
    }
    if (C.Ticks < End) return;
    if (C.Announced<0)
    {
        C.Announced = (C.Lost+T-1)/T;
        C.Target = C.Announced*T;
        if (C.Announced)
            RecordTimelineEvent("ADDED_TIME",-1,-1,"",-1,"",0,"",60,
                "本节至少补时 "+std::to_string(C.Announced)+" 分钟");
    }
}

// Possession can change before the tactical assignment refreshes. A fast
// carrier or a runner into space after a turnover still has the advantage.
bool FSimMatchWorld::IsBreakaway(int Team) const
{
    const auto& Plan=AI.Team[Team];
    if (Plan.Phase==ETeamPhase::Counter) return true;
    const float D=Team ? -float(HomeAttackDir) : float(HomeAttackDir);
    const int Carrier=Ball.OwnerIdx;
    if (Carrier>=0 && Players[Carrier].Team==Team && Players[Carrier].Vel.X*D>=4.5f)
        return true;
    if (Plan.Receiver>=0 && Plan.Passer>=0 && Plan.PassAge<=Plan.Flight+.2f &&
        Plan.Destination.X*D>0 && Players[Plan.Receiver].Vel.X*D>3.5f)
        return true;
    return AI.Possession==Team && AI.Transition>0 && Ball.Pos.X*D>-27.f;
}

void FSimMatchWorld::CheckPeriodWhistle()
{
    auto& C=Periods[Half-1];
    const int End=(PeriodEnd()-PeriodStart())*TicksPerMinute();
    if (!ClockRunning || C.Announced<0 || C.Ticks<End+C.Target) return;

    if (Phase==EMatchPhase::SetPiece || Phase==EMatchPhase::GoalScored)
    {
        // The instant the ball becomes dead, before any time is charged
        // to the next restart. An attacking restart is still an opportunity.
        if (RestartStage!=ERestartStage::Reaction || DeadTicks!=0) return;
        if (Phase==EMatchPhase::SetPiece && (ProtectedRestart || bIsPenaltyKick))
        {
            ++C.AttacksKept;
            return;
        }
        C.Whistle=EPeriodWhistle::DeadBall;
    }
    else
    {
        // Only an untouched, outgoing clearance or a long kick can close
        // open play. No timeout fallback, including in either extra period.
        if (Phase!=EMatchPhase::LivePlay || Ball.OwnerIdx>=0 || !ActivePass.bActive ||
            ActivePass.Exit==EPeriodWhistle::None || ActivePass.PasserIdx!=Ball.LastTouchPlayerIdx ||
            bIsPenaltyKick || WaitingPenalty || PendingShot.bActive || AI.ReboundTime>0) return;
        const int Team=ActivePass.Team;
        const float D=Team ? -float(HomeAttackDir) : float(HomeAttackDir);
        if (Ball.Vel.X*D<=2.f || Ball.Pos.X*D>=PitchHalfX/3.f ||
            IsBreakaway(Team) || (AI.Possession==1-Team && IsBreakaway(1-Team)))
        {
            // A counter or a redirected delivery cannot turn into a safe
            // clearance later merely because its transition timer expires.
            ActivePass.Exit=EPeriodWhistle::None;
            return;
        }
        // A weak clearance still in the attacking third can be picked up
        // for a second shot. Wait until it actually reaches neutral ground.
        if (Ball.Pos.X*D<=-PitchHalfX/3.f) return;
        const auto& Next=AI.Control.Claim[Team];
        if (Next.Player>=0 && !Next.ClosingOnly && Next.Point.X*D>=PitchHalfX/3.f &&
            AI.Control.Advantage==Team)
        {
            ActivePass.Exit=EPeriodWhistle::None;
            return;
        }
        C.Whistle=ActivePass.Exit;
    }

    RestartStage=ERestartStage::None;
    RestartTicks=PenaltyViewTicks=0;
    SetPieceType=ESetPieceType::None;
    WaitingPenalty=ProtectedRestart=false;
    ClockRunning = false;
    ResetPlay();
    const bool Break = Half==1 || Half==3 ||
        (Half==2 && Config.ExtraTimeIfDraw && HomeGoals==AwayGoals);
    Phase = Break ? EMatchPhase::HalfTime : EMatchPhase::FullTime;
    IntervalTicks = !Break ? 0 : Half==1 ? 360*std::max(1,Config.RealDurationMinutes) :
        Half==2 ? 15*60 : 10*60;
    PhaseTimer = IntervalTicks/60.f;
    const char* Label = !Break ? (Half==4?"加时赛结束":"全场比赛结束") :
        Half==1 ? "上半场结束" : Half==2 ? "常规时间战平，准备加时" : "加时赛上半场结束";
    RecordTimelineEvent(Break?"HALF_TIME":"FULL_TIME",-1,-1,"",-1,"",0,"",Break?90:100,Label);
    ShowBanner(Break?"INTERVAL":"FULL TIME",Label,3.f);
}
