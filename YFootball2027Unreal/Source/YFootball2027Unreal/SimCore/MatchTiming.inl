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

void FSimMatchWorld::DecideOpening(int Index)
{
    auto& O=Openings[Index];
    if (!Config.bDrawEnds || O.Winner!=-1) return;
    // Independent from the play RNG. The winner picks ends or the kick,
    // the other side receives the remaining choice.
    uint32_t Seed=Config.RandomSeed ^ (Index ? 0x9e3779b9u : 0u);
    for (int Pass=0; Pass<2; ++Pass) Seed=1664525u*Seed+1013904223u;
    O.Winner=int((Seed>>29)&1u);
    O.TookKick=(Seed&(1u<<30))!=0;
    O.Kicking=O.TookKick?O.Winner:1-O.Winner;
    O.HomeDirection=(Seed&(1u<<31))?-1:1;
}

std::string FSimMatchWorld::OpeningLabel() const
{
    const auto& O=Openings[(Half-1)/2];
    std::string Text;
    if (Half%2 && O.Winner>=0)
    {
        Text=O.Winner?"客队赢得挑边":"主队赢得挑边";
        if (O.TookKick) return Text+"，选择开球";
        Text+="，选择场地";
    }
    else Text=Half==2?"下半场易边":"加时下半场易边";
    Text+=PeriodKicker(Half-1)?" · 客队开球":" · 主队开球";
    return Text;
}

void FSimMatchWorld::StartPeriod()
{
    CheckPermission(true);
    if (ShootoutDue()) { StartShootout(); return; }
    ++Half;
    WhistleRead={};
    MatchMinutes = float(PeriodStart());
    LastWholeMinute = PeriodStart();
    if (Half==3) DecideOpening(1);
    HomeAttackDir = PeriodDirection(Half-1);
    ResumeRequested = ClockRunning = WaitingPenalty = false;
    PenaltyViewTicks = 0;
    CoachStoppage();
    SetupKickOff(PeriodKicker(Half-1));
    // Mask the cut to the new half even when there are no changes to the XI.
    RestartStage = ERestartStage::Black;
    RestartTicks = 18;
    ++RestartSerial;
    ShowBanner(Half==2?"SECOND HALF":"EXTRA TIME",
        Config.bDrawEnds ? OpeningLabel() : Half==2?"下半场易边再战":Half==3?"加时赛上半场":"加时赛下半场", 2.6f);
}

void FSimMatchWorld::AdvanceClock()
{
    auto& C = Periods[Half-1];
    const int T = TicksPerMinute();
    const int End = (PeriodEnd()-PeriodStart())*T;
    // Count each lost tick once, including a delay straddling the board.
    const bool Medical=AssessmentTicks>0 && RestartStage==ERestartStage::Reaction && RestartTicks<=AssessmentTicks;
    if (Medical || (RestartStage!=ERestartStage::None && ++DeadTicks > AllowanceTicks))
    {
        ++C.Lost;
        if (Medical) { ++C.Routine; ++C.Assessment; }
        else if (SubDelay>0) { ++C.Substitutions; --SubDelay; }
        else if (SetPieceType==ESetPieceType::KickOff) ++C.Goals;
        else if (SetPieceType==ESetPieceType::FreeKick) ++C.Discipline;
        else ++C.Routine;
        if (C.Announced>=0) ++C.Target;
    }
    ++C.Ticks;
    MatchMinutes = PeriodStart() + float(std::min(C.Ticks,End))/T;
    const int Whole = PeriodStart()+std::min(C.Ticks,End)/T;
    LastWholeMinute = Whole;
    for (auto& S:PlayerStats)
        if (S.bOnPitch && !S.bSentOff && !S.bAwaitingPermission)
        {
            ++S.PlayedTicks;
            S.Minutes=(S.PlayedTicks+T-1)/T;
        }
    if (AtLineCount>0) CheckPermission();
    if (C.Ticks < End) return;
    if (C.Announced<0)
    {
        C.Announced = (C.Lost+T-1)/T;
        C.Target = C.Announced*T;
        if (C.Announced)
        {
            auto& Fourth=Ref.Crew[3];
            Fourth.BoardOut=0; Fourth.BoardIn=C.Announced;
            Fourth.Show(Laws::Signal::Board,258,{});
            RecordTimelineEvent("ADDED_TIME",-1,-1,"",-1,"",0,"",60,
                "本节至少补时 "+std::to_string(C.Announced)+" 分钟");
        }
    }
    if (Config.ExtraPlaySoftLimitTicks > 0)
        C.SoftLimitTicks = std::max(C.Target, Config.ExtraPlaySoftLimitTicks);
    if (Config.ExtraPlayHardLimitTicks > 0)
        C.HardLimitTicks = std::max(C.Announced * T, Config.ExtraPlayHardLimitTicks);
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

// Tactical transition persists for several seconds. For an end whistle
// also require current movement or a forward delivery with a live receiver.
bool FSimMatchWorld::ActiveCounter(int Team) const
{
    const float D=Team ? -float(HomeAttackDir) : float(HomeAttackDir);
    const auto& Plan=AI.Team[Team];
    const bool Transition=Plan.Phase==ETeamPhase::Counter || (AI.Possession==Team && AI.Transition>0);
    if (Ball.OwnerIdx>=0)
    {
        const auto& P=Players[Ball.OwnerIdx];
        if (P.Team!=Team) return false;
        const float Speed=P.Vel.X*D;
        if (Speed>=5.5f || (Transition && Speed>=3.2f)) return true;
    }
    if (Plan.Passer<0 || Plan.Receiver<0 || Plan.PassAge>Plan.Flight+.2f) return false;
    // A past pass can linger while team shape catches up with a turnover.
    // Only use the intended runner if this player made the actual delivery.
    if (Ball.OwnerIdx<0 ? Plan.Passer!=Ball.LastTouchPlayerIdx :
        (Plan.Passer!=Ball.OwnerIdx || !Players[Ball.OwnerIdx].WindTicks)) return false;
    const auto& Target=Players[Plan.Receiver];
    if (Target.Unavailable() || Target.Team!=Team) return false;
    if (Ball.OwnerIdx<0 && (Ball.LastTouchTeam!=Team || Ball.Vel.X*D<2.f)) return false;
    return Plan.Destination.X*D>0 && (Target.Vel.X*D>3.5f ||
        (Transition && (Plan.Destination.X-Ball.Pos.X)*D>8.f && AI.Control.Advantage==Team));
}

void FSimMatchWorld::CheckPeriodWhistle()
{
    auto& C=Periods[Half-1];
    const int T=TicksPerMinute();
    const int End=(PeriodEnd()-PeriodStart())*T;
    if (Ref.Abandoned || !ClockRunning || C.Announced<0 || C.Ticks<End+C.Target) return;
    using Gate=EEndPlay;
    WhistleRead={Gate::InPlay,WorldStepCounter};
    auto& Read=WhistleRead;
    if (Ref.DelayedFlag) { Read.Reason=Gate::Flag; return; }
    if (Ref.Advantage())
    {
        Read.Reason=Gate::Advantage; Read.Team=1-Players[Ref.Pending.Offender].Team;
        return;
    }

    const int ExtraTicks = C.Ticks - End;
    // A five-minute announcement can be entirely justified. Track time
    // spent looking for a legal ending separately from all credited losses.
    const int Waiting=ExtraTicks-C.Target;
    if (Waiting >= 5 * T)
    {
        const uint8_t HalfBit = uint8_t(1u << std::clamp(Half - 1, 0, 3));
        if (!(ExtraPlayRunawayHalfMask & HalfBit))
        {
            ExtraPlayRunawayHalfMask |= HalfBit;
            RecordAnomaly(EAnomalyFlags::ExtraPlayRunaway, LastBallEventId, CurrentShotId, Waiting);
        }
    }

    bool bSoftTriggered = false;
    // Only the legacy S0 fixture explicitly compiles the old timeout paths.
#if defined(YF_TEST_LEGACY_LIMITS) && YF_TEST_LEGACY_LIMITS
    if (Config.ExtraPlayHardLimitTicks > 0)
    {
        const int HardCap = std::max(C.Announced * T, Config.ExtraPlayHardLimitTicks);
        C.HardLimitTicks = HardCap;
        if (C.Ticks >= End + HardCap)
        {
            const int MaxFinish = Config.ExtraPlayMaxFinishTicks > 0 ? Config.ExtraPlayMaxFinishTicks : 180;
            const bool bActiveFinish = PendingShot.bActive || WaitingPenalty || bIsPenaltyKick ||
                (Phase == EMatchPhase::LivePlay && GoalNet.End != 0);
            if (bActiveFinish && C.HardLimitFinishTicks < MaxFinish)
            {
                C.bHardLimitPending = true;
                ++C.HardLimitFinishTicks;
                return;
            }
            C.bHardLimitPending = false;
            C.Whistle = EPeriodWhistle::HardLimit;
            const uint8_t HalfBit = uint8_t(1u << std::clamp(Half - 1, 0, 3));
            if (!(ExtraPlayRunawayHalfMask & HalfBit))
            {
                ExtraPlayRunawayHalfMask |= HalfBit;
                RecordAnomaly(EAnomalyFlags::ExtraPlayRunaway, LastBallEventId, CurrentShotId, Waiting);
            }
            FlushCards();
            if (Ref.Abandoned) return;
            Ref.SignalStep=WorldStepCounter;
            Ref.Crew[0].Show(Laws::Signal::End,120,{});
            RecordBallEvent(EBallEventKind::Whistle, -1, Ball.Vel, Vec3{}, Ball.Pos);
            RestartStage=ERestartStage::None;
            RestartTicks=PenaltyViewTicks=0;
            SetPieceType=ESetPieceType::None;
            WaitingPenalty=ProtectedRestart=false;
            ClockRunning = false;
            ResetPlay();
            const bool Break = Half==1 || Half==3 || ShootoutDue() ||
                (Half==2 && Config.ExtraTimeIfDraw && HomeGoals==AwayGoals);
            Phase = Break ? EMatchPhase::HalfTime : EMatchPhase::FullTime;
            IntervalTicks = !Break ? 0 : Half==1 ? 360*std::max(1,Config.RealDurationMinutes) :
                Half==2 ? 15*60 : ShootoutDue() && Config.bOfferShootoutOrder ? 27*60 : 10*60;
            PhaseTimer = IntervalTicks/60.f;
            const std::string Label = std::string(!Break ? (Half==4?"加时赛结束":"全场比赛结束") :
                Half==4 ? "加时战平，准备点球决胜" : Half==1 ? "上半场结束" : Half==2 ? "常规时间战平，准备加时" : "加时赛上半场结束")
                + " [whistle_reason=" + WhistleReasonName(C.Whistle) + "]";
            RecordTimelineEvent(Break?"HALF_TIME":"FULL_TIME",-1,-1,"",-1,"",0,"",Break?90:100,Label);
            ShowBanner(Break?"INTERVAL":"FULL TIME",Label,3.f);
            return;
        }
    }

    if (Config.ExtraPlaySoftLimitTicks > 0)
    {
        const int SoftCap = std::max(C.Target, Config.ExtraPlaySoftLimitTicks);
        C.SoftLimitTicks = SoftCap;
        if (C.Ticks >= End + SoftCap && !bIsPenaltyKick && !WaitingPenalty && !PendingShot.bActive &&
            AI.ReboundTime <= 0.f && !(Phase == EMatchPhase::LivePlay && GoalNet.End != 0))
        {
            if (Phase == EMatchPhase::SetPiece || Phase == EMatchPhase::GoalScored)
            {
                C.Whistle = EPeriodWhistle::SoftLimit;
                bSoftTriggered = true;
            }
            else if (Phase == EMatchPhase::LivePlay)
            {
                const int AttTeam = (Ball.OwnerIdx >= 0) ? Players[Ball.OwnerIdx].Team
                    : (AI.Possession == 0 || AI.Possession == 1) ? AI.Possession
                    : (Ball.LastTouchTeam == 0 || Ball.LastTouchTeam == 1) ? Ball.LastTouchTeam : -1;
                const bool bThreatening = (AttTeam >= 0) &&
                    (IsBreakaway(AttTeam) ||
                     Ball.Pos.X * (AttTeam ? -float(HomeAttackDir) : float(HomeAttackDir)) >= 22.f);
                if (!bThreatening)
                {
                    C.Whistle = EPeriodWhistle::SoftLimit;
                    bSoftTriggered = true;
                }
            }
        }
    }

#endif
    if (C.PenaltyOnly && ExtendedKeeper>=0 && Phase==EMatchPhase::LivePlay)
    {
        Read.Reason=Gate::Penalty;
        if (Ball.OwnerIdx<0 && (Ball.Vel.Len()>=.14f || Ball.Pos.Z>BallRadius+.012f)) return;
        if (Ref.Penalty.NeedsRuling() && CheckPenalty(Ball.OwnerIdx)) return;
        C.Whistle=EPeriodWhistle::DeadBall;
        ClosePeriod();
        return;
    }
    if (!bSoftTriggered && (Phase==EMatchPhase::SetPiece || Phase==EMatchPhase::GoalScored))
    {
        // A new dead ball includes its first second of reaction. Never
        // cut the blackout, approach or actual strike. Count a decision once.
        Read.Age=DeadTicks; Read.Team=SetPieceTeam;
        Read.Reason=Gate::OldRestart;
        if (RestartStage!=ERestartStage::Reaction || StoppageChecked) return;
        if (DeadTicks>60 && !bIsPenaltyKick && !C.PenaltyOnly) return;
        StoppageChecked=true;
        if (Phase==EMatchPhase::SetPiece && (bIsPenaltyKick || (ProtectedRestart && !C.PenaltyOnly)))
        {
            ++C.AttacksKept;
            if (bIsPenaltyKick) { C.PenaltyOnly=true; ++C.ProtectedPenalty; Read.Reason=Gate::Penalty; }
            else if (SetPieceType==ESetPieceType::CornerKick || SetPieceSpot.X*Attack(SetPieceTeam)>=PitchHalfX/3.f)
            { ++C.ProtectedArea; Read.Reason=Gate::InArea; }
            else { ++C.ProtectedCounter; Read.Reason=Gate::Counter; }
            return;
        }
        Read.Reason=Gate::AtStop;
        if (Phase==EMatchPhase::GoalScored || Laws::OffsideReason(Ref.LastReason) ||
            Laws::ReviewableFoul(Ref.LastReason) || !Ref.CardSignals.empty())
        {
            // The ball is dead. Seal time now, show the decision and finish
            // the match at this same stoppage. Never form a redundant restart.
            ClockRunning=false;
            Ref.CloseAfterSignal=true;
            return;
        }
        C.Whistle=EPeriodWhistle::DeadBall;
    }
    else if (!bSoftTriggered)
    {
        // Only an untouched, outgoing clearance or a long kick can close
        // open play. No timeout fallback, including in either extra period.
        if (Phase!=EMatchPhase::LivePlay) return;
        if (bIsPenaltyKick || WaitingPenalty) { Read.Reason=Gate::Penalty; return; }
        if (Ref.ContactTeam>=0) { Read.Reason=Gate::Official; return; }
        if (PendingShot.bActive) { Read.Reason=Gate::Shot; return; }
        if (AI.ReboundTime>0) { Read.Reason=Gate::Rebound; return; }
        if (Ball.OwnerIdx>=0 || !ActivePass.bActive || ActivePass.Exit==EPeriodWhistle::None ||
            ActivePass.PasserIdx!=Ball.LastTouchPlayerIdx)
        {
            const int Possessor=Ball.OwnerIdx>=0 ? Players[Ball.OwnerIdx].Team : Ball.LastTouchTeam;
            if (Possessor==0 || Possessor==1)
            {
                Read.Team=Possessor;
                if (ActiveCounter(Possessor)) Read.Reason=Gate::Counter;
                else if (Ball.Pos.X*Attack(Possessor)>=PitchHalfX/3.f) Read.Reason=Gate::InArea;
            }
            return;
        }
        const int Team=ActivePass.Team;
        const float D=Attack(Team);
        Read.Team=Team; Read.Candidate=ActivePass.Exit; Read.Release=ActivePass.ExitStep;
        if (Ball.Vel.X*D<=2.f || Ball.Pos.X*D>=PitchHalfX/3.f)
        {
            Read.Reason=Gate::Reversed;
            ++C.ExitReversal;
            ActivePass.Exit=EPeriodWhistle::None;
            return;
        }
        if (ActiveCounter(Team) || ActiveCounter(1-Team))
        {
            Read.Reason=Gate::Counter; Read.Receiver=AI.Team[Team].Receiver;
            ++C.ExitCounter;
            ActivePass.Exit=EPeriodWhistle::None;
            return;
        }
        // Do not stop in either dangerous third, or with an unresolved
        // deflection off an official, even if the ball is already travelling out.
        if (Ball.Pos.X*D<=-PitchHalfX/3.f) { Read.Reason=Gate::UnsafeEnd; return; }
        const auto& Next=AI.Control.Claim[Team];
        const auto& Second=AI.Control.Claim[1-Team];
        const bool RunOn=Next.Player>=0 && !Next.ClosingOnly && !Players[Next.Player].Unavailable() &&
            AI.Control.Advantage==Team && (Next.Point.X*D>=PitchHalfX/3.f ||
            (Next.Point.X*D>0.f && Players[Next.Player].Vel.X*D>3.5f));
        const bool ReturnThreat=Second.Player>=0 && !Second.ClosingOnly && !Players[Second.Player].Unavailable() &&
            Second.Point.X*D<=-PitchHalfX/3.f && AI.Control.Advantage!=Team;
        if (RunOn || ReturnThreat)
        {
            const auto& Threat=RunOn?Next:Second;
            Read.Reason=RunOn?Gate::RunOn:Gate::SecondBall;
            Read.Receiver=Threat.Player;
            if (!ActivePass.Watching) ++C.ExitThreat;
            ActivePass.Watching=true;
            ActivePass.ThreatStep=WorldStepCounter;
            // A live run, imminent duel or real return chance ends this
            // opportunity permanently. A distant projection can change as the
            // ball flies, and must be rechecked against the next control reads.
            if (Threat.ContactSec<=.65f || AI.Control.Contested ||
                (RunOn && Players[Next.Player].Vel.X*D>3.5f))
                ActivePass.Exit=EPeriodWhistle::None;
            return;
        }
        if (ActivePass.Watching)
        {
            Read.Reason=Gate::ConfirmClear;
            // Require fresh neutral possession forecasts for at least two
            // tenths of a second. Never revive a touched or a blocked kick.
            if (WorldStepCounter-ActivePass.ThreatStep<12 || AI.Control.Contested ||
                AI.Control.NearReception || std::min(Next.ContactSec,Second.ContactSec)<.42f) return;
        }
        Read.Reason=ActivePass.Exit==EPeriodWhistle::KeeperLong?Gate::AtPunt:Gate::AtClearance;
        C.Whistle=ActivePass.Exit;
        // The first safe ball can be a punt with sanctions still to show.
        // Stop play here, at the observed ball position. Finish showing
        // every card before the separate end-of-period signal.
        if (!Ref.ToBook.empty())
        {
            FlushCards();
            if (Ref.Abandoned) return;
            if (!Ref.CardSignals.empty())
            {
                ClockRunning=false; Ref.CloseAfterSignal=true;
                RecordBallEvent(EBallEventKind::Whistle,-1,Ball.Vel,Vec3{},Ball.Pos);
                Phase=EMatchPhase::SetPiece;
                SetPieceType=ESetPieceType::None;
                SetPieceSpot=Ball.Pos; SetPieceTeam=Team;
                Ref.LastReason=Laws::Reason::None; Ref.LastStop=WorldStepCounter;
                Ref.Indirect=false;
                StartReaction();
                Ref.Crew[0].Show(Laws::Signal::Whistle,16,Ball.Pos);
                return;
            }
        }
    }

    ClosePeriod();
}

void FSimMatchWorld::ClosePeriod()
{
    ExtendedKeeper=-1;
    auto& C=Periods[Half-1];
    const bool StoppedLive=Ref.CloseAfterSignal && C.Whistle!=EPeriodWhistle::None;
    if (Ref.CloseAfterSignal)
    {
        Ref.CloseAfterSignal=false;
        Ref.CardSignals.clear(); // those sanctions were already shown before the whistle
        if (!StoppedLive) C.Whistle=EPeriodWhistle::DeadBall;
    }
    FlushCards();
    if (Ref.Abandoned) return;
    Ref.SignalStep=WorldStepCounter;
    Ref.Crew[0].Show(Laws::Signal::End,120,{});
    if (!StoppedLive) RecordBallEvent(EBallEventKind::Whistle, -1, Ball.Vel, Vec3{}, Ball.Pos);
    RestartStage=ERestartStage::None;
    RestartTicks=PenaltyViewTicks=0;
    SetPieceType=ESetPieceType::None;
    WaitingPenalty=ProtectedRestart=false;
    ClockRunning = false;
    ResetPlay();
    const bool Break = Half==1 || Half==3 || ShootoutDue() ||
        (Half==2 && Config.ExtraTimeIfDraw && HomeGoals==AwayGoals);
    Phase = Break ? EMatchPhase::HalfTime : EMatchPhase::FullTime;
    IntervalTicks = !Break ? 0 : Half==1 ? 360*std::max(1,Config.RealDurationMinutes) :
        Half==2 ? 15*60 : ShootoutDue() && Config.bOfferShootoutOrder ? 27*60 : 10*60;
    PhaseTimer = IntervalTicks/60.f;
    const char* BaseLabel = !Break ? (Half==4?"加时赛结束":"全场比赛结束") :
        Half==4 ? "加时战平，准备点球决胜" : Half==1 ? "上半场结束" : Half==2 ? "常规时间战平，准备加时" : "加时赛上半场结束";
    if (C.Whistle == EPeriodWhistle::SoftLimit)
    {
        const std::string Label = std::string(BaseLabel) + " [whistle_reason=" + WhistleReasonName(C.Whistle) + "]";
        RecordTimelineEvent(Break?"HALF_TIME":"FULL_TIME",-1,-1,"",-1,"",0,"",Break?90:100,Label);
        ShowBanner(Break?"INTERVAL":"FULL TIME",Label,3.f);
    }
    else
    {
        RecordTimelineEvent(Break?"HALF_TIME":"FULL_TIME",-1,-1,"",-1,"",0,"",Break?90:100,BaseLabel);
        ShowBanner(Break?"INTERVAL":"FULL TIME",BaseLabel,3.f);
    }
}
