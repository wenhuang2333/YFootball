// Law 10. At the end of extra time the match clock and ordinary score are
// sealed. Reuse the real pitch, plant step, shot, keeper and net, with no
// second attacker or rebound attempt. Training mini-games remain separate.
void FSimMatchWorld::PlacePenalty(FSimPlayer& Taker)
{
    // Choose an intention in the goal, not an outcome. ReleaseAccuracy and
    // the real ball / post contacts decide whether that intention succeeds.
    const uint32_t RandomBefore=RngState;
    const float D=Attack(Taker.Team);
    const float Ability=ClampF((Taker.Profile.Finishing-32.f)/66.f,0.f,1.f);
    const float Side=Rand01()<.5f?1.f:-1.f;
    const float Y=Ref.Aimed?Ref.Aim*3.1f:Rand01()<.135f?RandRange(-.68f,.68f):
        Side*RandRange(1.55f,3.32f);
    const float Z=Ref.Aimed?.31f+Ref.Power*1.65f:Rand01()<.68f?RandRange(.27f,.83f):RandRange(1.22f,2.19f);
    const float Power=Ref.Aimed?.36f+.62f*Ref.Power:RandRange(.59f,.94f);
    const Vec3 Goal(D*PitchHalfX,Y,Z);
    FBallChoice Choice{EChoice::Shoot,-1,Goal,.81f,.80f,Power};
    if (Config.bTraceDecisions || ActivePolicyMode!=EPolicyMode::Off)
    {
        // This path has one actual target (including manual shots). Record
        // the intention without sampling again or allowing a policy override.
        FDecisionCollector Pen;
        Pen.Reset(true,D,Taker.Team);
        FPolicyCandidateView Option;
        Option.Action=Choice.Action; Option.Target=Goal;
        Option.Power=Power; Option.Safety=.80f; Option.LegacyScore=.81f; Option.bLegal=true;
        const uint32_t Id=Pen.Add(Option);
        Choice=FinalizeDecisionCollector(Taker,EDecisionContext::Restart,ESetPieceType::FreeKick,
                                         Pen,Choice,Id,RandomBefore,RngState,11.f,.1f);
    }
    AI.Choices[Taker.Index]=Choice;
    RecordDecision(Taker.Index,Choice,EDecisionContext::Restart);
    ExecuteShot(Taker,(Goal-Ball.Pos).Norm2D(),Power,1.3f+(1.f-Ability)*1.65f,true,&Choice);
}

std::array<int,11> FSimMatchWorld::ShootoutQueue(int Team,bool IncludeSelected) const
{
    std::array<int,11> Order;
    Order.fill(-1);
    if (Team<0 || Team>1) return Order;
    int Count=0, Opponents=0;
    for (const auto& P:Players)
    {
        if (P.bSentOff) continue;
        if (P.Team==Team) Order[Count++]=P.Index;
        else ++Opponents;
    }
    auto Aptitude=[&](int Id)
    {
        const auto& P=Players[Id];
        return P.Profile.Finishing+.22f*P.Profile.ShotPower+12.f*P.Profile.bHasPenaltySpec+
            .07f*P.Stamina-28.f*P.Profile.bIsGK;
    };
    std::stable_sort(Order.begin(),Order.begin()+Count,[&](int A,int B){return Aptitude(A)>Aptitude(B);});
    const int N=std::min(Count,Opponents);
    // Reduce to equate before a coach can pick anyone. Never re-insert a dismissed keeper.
    if (N>0 && !Players[11*Team].bSentOff &&
        std::find(Order.begin(),Order.begin()+N,11*Team)==Order.begin()+N) Order[N-1]=11*Team;
    std::fill(Order.begin()+N,Order.end(),-1);
    if (!Team && IncludeSelected)
    {
        auto Insert=Order.begin();
        const auto End=Order.begin()+N;
        for(int Id:Shootout.Selections)
        {
            const auto It=std::find_if(Insert,End,[&](int I){return Players[I].Profile.Id==Id;});
            if (It==End) continue;
            std::rotate(Insert,It,It+1);
            ++Insert;
        }
    }
    return Order;
}

bool FSimMatchWorld::SelectShootoutTaker(int PlayerId)
{
    if (!Config.bOfferShootoutOrder || Phase!=EMatchPhase::HalfTime || !ShootoutDue() || ResumeRequested) return false;
    auto& Picks=Shootout.Selections;
    if (PlayerId==-1) { Picks.clear(); return true; }
    const auto Queue=ShootoutQueue(0);
    if (std::none_of(Queue.begin(),Queue.end(),[&](int I){return I>=0 && Players[I].Profile.Id==PlayerId;})) return false;
    const auto Previous=std::find(Picks.begin(),Picks.end(),PlayerId);
    if (Previous!=Picks.end()) Picks.erase(Previous);
    else Picks.push_back(PlayerId);
    return true;
}

void FSimMatchWorld::StartShootout()
{
    CompleteDismissals();
    PendingHomeSubs.clear(); PendingAwaySubs.clear();
    const auto Home=ShootoutQueue(0), Away=ShootoutQueue(1);
    Shootout={};
    auto& Tie=Shootout;
    Tie.Started=true;
    Tie.OriginalDirection=HomeAttackDir;
    // The coin tosses are deterministic for a replay with the same seed.
    Tie.End=Rand01()<.5f?1:-1;
    Tie.Series.First=Rand01()<.5f?0:1;
    Tie.Order={Home,Away};
    Tie.Series.Eligible=int(std::find(Home.begin(),Home.end(),-1)-Home.begin());
    IntervalTicks=0;
    ResumeRequested=false;
    RecordTimelineEvent("SHOOTOUT",-1,-1,"",-1,"",0,"",90,
        std::string("点球决胜 · ")+(Tie.Series.First?"客队":"主队")+"先罚 · 双方各 "+
        std::to_string(Tie.Series.Eligible)+" 人有资格主罚");
    PrepareShootoutKick();
}

void FSimMatchWorld::ShootoutSanction(int Offender,Laws::Reason Why)
{
    using namespace Laws;
    auto& P=Players[Offender];
    if (P.bSentOff || !Shootout.InProgress()) return;
    const bool Warning=Why==Reason::KeeperLine && ++Shootout.Warnings[P.Team]==1;
    const bool Red=!Warning && ++Shootout.Cautions[Offender]>=2;
    if (!Warning) Ref.CardSignals.push_back(Offender+1);
    if (Red)
    {
        // The match has already ended. Do not change the match red-card
        // count, season minutes or abandon a tie-break if fewer than seven remain.
        P.bSentOff=true;
        Ref.SentThisStop|=1<<Offender;
        Ref.CardSignals.push_back(-Offender-1);
    }
    Laws::Incident F{Why,Offender,-1,P.Pos};
    F.Step=WorldStepCounter;
    LogDecision(F,Warning?Call::Warning:Red?Call::Dismissal:Call::Booking);
    RecordTimelineEvent(Warning?"TIE_WARNING":"TIE_CARD",P.Team,P.Profile.Id,P.Profile.Name,-1,"",0,
        Warning?"":Red?"YELLOW_RED":"YELLOW",85,P.Profile.Name+" · "+Description(Why)+
        (Warning?"，首次警告":Red?"，点球决胜两黄罚下":"，点球决胜黄牌"));
}

void FSimMatchWorld::PrepareShootoutKick()
{
    auto& Tie=Shootout;
    const int Team=Tie.Series.Team();
    const float D=float(Tie.End);
    HomeAttackDir=Team?-Tie.End:Tie.End;
    // The camera and the round badge still belong to this taker until
    // the next blackout, even after Series.Record changes the turn.
    Tie.AttemptNumber=Tie.Series.Kicks[Team]+1;
    if (Ref.SentThisStop)
    {
        // Preserve the current taker on a retake and remove only those
        // who became ineligible. The keeper swap also updates the used mask.
        CompleteDismissals();
        for (int T=0;T<2;++T)
        {
            auto& List=Tie.Order[T];
            auto Last=std::remove_if(List.begin(),List.end(),[&](int I){return I<0 || Players[I].bSentOff;});
            Tie.Series.Eligible=std::min(Tie.Series.Eligible,int(Last-List.begin()));
            std::fill(Last,List.end(),-1);
        }
        for (int T=0;T<2;++T)
        {
            auto& List=Tie.Order[T];
            const int N=Tie.Series.Eligible;
            while (N>0 && N<11 && List[N]>=0)
            {
                int Exclude=N;
                while (Exclude>0 && (List[Exclude]==11*T ||
                        (List[Exclude]==Tie.Taker && !Tie.History.empty() && Tie.History.back().Outcome==Shootout27::Result::Retake))) --Exclude;
                const auto& Q=Players[List[Exclude]];
                RecordTimelineEvent("TIE_EXCLUDE",T,Q.Profile.Id,Q.Profile.Name,-1,"",0,"",56,
                    Q.Profile.Name+" · 双方减至相同人数");
                std::move(List.begin()+Exclude+1,List.end(),List.begin()+Exclude);
                List.back()=-1;
            }
        }
    }
    const auto& Queue=Tie.Order[Team];
    const auto Next=std::find_if(Queue.begin(),Queue.end(),[&](int I){return I>=0 && !(Tie.Used&(1u<<I));});
    if (Next==Queue.end()) Tie.Used&=~(0x7ffu<<(11*Team));
    Tie.Taker=Next==Queue.end()?Queue.front():*Next;
    Tie.Keeper=(1-Team)*11;
    Ref.Indirect=false; Ref.CardSignals.clear(); Ref.LastReason=Laws::Reason::None;
    Ref.Pending={}; Ref.ToBook.clear(); Ref.DelaySteps=0;
    WaitingPenalty=ClockRunning=false;
    SetupSetPiece(ESetPieceType::FreeKick,Team,{D*(PitchHalfX-11.f),0,BallRadius},true);
    int Number[2]{};
    for (auto& P:Players)
    {
        if (P.Index==Tie.Taker || P.Index==Tie.Keeper || P.bSentOff) continue;
        const auto& List=Tie.Order[P.Team];
        if (std::find(List.begin(),List.end(),P.Index)==List.end())
            P.Pos={-D*(3.f+P.Slot),PitchHalfY+1.15f,0};
        else if (P.Profile.bIsGK)
            P.Pos={D*PitchHalfX,-D*(GoalHalfY+16.8f),0};
        else
        {
            const int J=Number[P.Team]++;
            P.Pos={-3.35f+(J%5)*1.65f,(P.Team?1.f:-1.f)*(2.5f+(J/5)*2.04f+.19f*(J%3)),0};
        }
        P.FacingYawRad=std::atan2(-P.Pos.Y,D*41.5f-P.Pos.X);
    }
    ++RestartSerial;
    RestartStage=ERestartStage::Black; RestartTicks=18; PenaltyViewTicks=0;
    ShowBanner(Tie.Round()>5?"点球决胜 · 突然死亡":"点球决胜",
        std::string(Team?"客队":"主队")+"第 "+std::to_string(Tie.Series.Kicks[Team]+1)+" 罚  "+
        Players[Tie.Taker].Profile.Name,2.8f);
}

void FSimMatchWorld::ShootoutRelease(const FSimPlayer& Taker,const Vec3& Velocity)
{
    PendingShot={};
    PendingShot.bActive=true; PendingShot.bHitTarget=DoesShotHitTarget(Ball.Pos,Velocity,Shootout.End);
    PendingShot.Team=Taker.Team; PendingShot.ShooterIdx=Taker.Index;
    PendingShot.ShooterStatIdx=Taker.StatIdx;
    PendingShot.TimerSec=2.4f;
    const auto& GK=Players[Shootout.Keeper].Profile;
    PendingShot.KeeperReadSec=ClampF(.225f-.00148f*GK.GKReflexes,.069f,.19f);
    RecordBallEvent(EBallEventKind::PenaltyRelease,Taker.Index,{},Velocity,Ball.Pos);
}

void FSimMatchWorld::StepShootoutBall(float Dt)
{
    using R=Shootout27::Result;
    auto& Tie=Shootout;
    auto& GK=Players[Tie.Keeper];
    auto& Taker=Players[Tie.Taker];
    PenaltyViewTicks=100;
    Taker.AnimTimer=std::max(0.f,Taker.AnimTimer-Dt);
    GK.AnimTimer=std::max(0.f,GK.AnimTimer-Dt);
    GK.TouchCooldown=std::max(0.f,GK.TouchCooldown-Dt);
    GK.RecoverTime=std::max(0.f,GK.RecoverTime-Dt);
    GK.ReboundWindow=std::max(0.f,GK.ReboundWindow-Dt);
    PendingShot.KeeperReadSec=std::max(0.f,PendingShot.KeeperReadSec-Dt);
    if (Taker.AnimTimer<=0) Taker.AnimState=EActionAnim::Idle;
    if (GK.AnimTimer<=0) GK.AnimState=EActionAnim::Idle;
    UpdateGoalkeeperAI(GK,Dt,GetDifficultyParams(Config.DifficultyTier));
    if (!Tie.InProgress() || Phase!=EMatchPhase::LivePlay) return;
    StepBall120Hz(Dt);
    const bool Goal=GoalNet.End==Tie.End;
    const bool Out=GoalNet.End || std::fabs(Ball.Pos.X)>PitchHalfX+BallRadius ||
                   std::fabs(Ball.Pos.Y)>PitchHalfY+BallRadius;
    const bool Stopped=Ball.Pos.Z<=BallRadius+.012f && Ball.Vel.Len()<.14f;
    if (!(Out || Stopped || Ball.OwnerIdx==GK.Index)) return;
    const bool Saved=Ball.LastTouchPlayerIdx==GK.Index || Ball.OwnerIdx==GK.Index;
    if (Goal) RecordBallEvent(EBallEventKind::GoalLineCross,-1,Ball.Vel,Ball.Vel,Ball.Pos);
    if (Ref.Penalty.Double) EndShootoutKick(Goal?R::Retake:R::Offence);
    else if (!Goal && (Ref.Penalty.PreventedGoal || Ref.Penalty.InfluencedKicker) && Ref.Penalty.KeeperAdvanced)
    {
        ShootoutSanction(GK.Index,Laws::Reason::KeeperLine);
        EndShootoutKick(R::Retake);
    }
    else EndShootoutKick(Goal?R::Goal:Saved?R::Saved:R::Wide);
}

void FSimMatchWorld::EndShootoutKick(Shootout27::Result Outcome)
{
    using R=Shootout27::Result;
    auto& Tie=Shootout;
    const auto& P=Players[Tie.Taker];
    const int T=P.Team;
    const std::string Result=Outcome==R::Goal?"罚进":Outcome==R::Wide?"未进":
        Outcome==R::Saved?"被扑出":Outcome==R::Retake?"重罚":"主罚违例";
    const std::string Label=std::string(T?"客队":"主队")+"第 "+std::to_string(Tie.Series.Kicks[T]+1)+" 罚";
    Tie.History.push_back({Tie.Taker,Outcome,P.Profile.Id});
    if (Tie.Series.Record(Outcome)) Tie.Used|=1u<<P.Index;
    const std::string Score=std::to_string(Tie.Series.Goals[0])+" – "+std::to_string(Tie.Series.Goals[1]);
    RecordTimelineEvent("TIE_KICK",T,P.Profile.Id,P.Profile.Name,-1,"",0,"",82,
                        Label+"  "+P.Profile.Name+" · "+Result+"  "+Score);
    PendingShot.bActive=WaitingPenalty=ClockRunning=false;
    bIsPenaltyKick=false; Ball.OwnerIdx=-1;
    if (Tie.Series.Winner>=0)
    {
        Phase=EMatchPhase::FullTime;
        HomeAttackDir=Tie.OriginalDirection;
        RestartStage=ERestartStage::None; SetPieceType=ESetPieceType::None;
        PenaltyViewTicks=0;
        Ref.SignalStep=WorldStepCounter;
        Ref.Crew[0].Show(Laws::Signal::End,120,{});
        RecordBallEvent(EBallEventKind::Whistle,-1,Ball.Vel,{},Ball.Pos);
        const std::string Final=std::string(Tie.Series.Winner?"客队":"主队")+"点球胜出  "+Score;
        RecordTimelineEvent("FULL_TIME",-1,-1,"",-1,"",0,"",100,Final);
        ShowBanner("比赛结束",Final,4.5f);
        return;
    }
    Phase=Outcome==R::Goal?EMatchPhase::GoalScored:EMatchPhase::SetPiece;
    StartReaction();
    Ref.Crew[0].Show(Outcome==R::Goal?Laws::Signal::Goal:Laws::Signal::Whistle,87,{});
    ShowBanner(Label+" · "+Result,"点球  "+Score,2.35f);
}
