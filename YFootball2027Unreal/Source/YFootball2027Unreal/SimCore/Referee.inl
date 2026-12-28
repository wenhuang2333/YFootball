// Included in namespace YSim. No draw from the team's random stream. The
// attempted action may miss; its danger and the resulting sanction are assessed
// from the actual positions, relative velocities and the players still in cover.
const char* Laws::Description(Reason Why)
{
    switch (Why)
    {
    case Reason::Trip: return "绊人";
    case Reason::Impeding: return "无接触阻挡对手行进";
    case Reason::Blocking: return "横移阻挡并撞上接应队员";
    case Reason::KeeperRush: return "门将出击撞人";
    case Reason::Slide: return "铲抢犯规";
    case Reason::Late: return "出球后撞人";
    case Reason::Charge: return "非法冲撞";
    case Reason::KeeperChallenge: return "冲撞已抱球的门将";
    case Reason::Handling: return "手球";
    case Reason::KeeperOutside: return "门将禁区外手球";
    case Reason::KeeperRepeat: return "门将放球后再次用手";
    case Reason::BackPass: return "门将手接队友脚下回传";
    case Reason::ThrowToKeeper: return "门将手接队友界外球";
    case Reason::KeeperDelay: return "门将持球超过八秒";
    case Reason::SecondTouch: return "开球后连续触球";
    case Reason::Wall: return "进攻方距人墙不足一米";
    case Reason::Encroachment: return "提前进入并干扰罚球";
    case Reason::OffsideTouch: return "越位触球";
    case Reason::OffsideDuel: return "越位干扰争球";
    case Reason::OffsideScreen: return "越位遮挡门将视线";
    case Reason::OfficialContact: return "球触裁判后影响比赛";
    case Reason::NoDirectGoal: return "此种重开球不能直接得分";
    case Reason::Dropped: return "坠球恢复比赛";
    case Reason::Countdown: return "拖延重开球";
    case Reason::Reentry: return "应罚下球员再次参与";
    case Reason::KeeperLine: return "门将提前离开球门线";
    case Reason::DangerousPlay: return "危险动作";
    case Reason::ThrowFault: return "掷界外球违例";
    case Reason::ThrowNotIn: return "掷球未入场";
    case Reason::EarlyEntry: return "点球提前进入并影响比赛";
    case Reason::IllegalFeint: return "助跑结束后佯踢";
    case Reason::BadPenalty: return "罚球违例";
    case Reason::DoublePenalty: return "罚点球意外连触";
    case Reason::FalseTaker: return "非指定球员主罚";
    case Reason::HandlingGoal: return "手臂触球后直接得分";
    case Reason::Assessment: return "碰撞后暂停评估";
    case Reason::HighKick: return "抬脚过高踢中对手";
    default: return "比赛恢复";
    }
}

void FSimMatchWorld::LogDecision(const Laws::Incident& F,Laws::Call Call)
{
    const int Stat=F.Offender>=0 ? Players[F.Offender].StatIdx : -1;
    Ref.Log.push_back({F,Call,WorldStepCounter,Half,Clock().Ticks,Stat});
}

void FSimMatchWorld::Discipline(const Laws::Incident& F,bool Benefit,bool Goal)
{
    const auto Penalty=Laws::Sanction(F,Benefit,Goal);
    if (Penalty==Laws::Card::None) return;
    auto& Offender=Players[F.Offender];
    if (Offender.bSentOff) return;
    const bool Direct=Penalty==Laws::Card::Red;
    IssueCard(Offender,Direct);
    LogDecision(F,Offender.bSentOff?Laws::Call::Dismissal:Laws::Call::Booking);
    if (!Timeline.empty() && Timeline.back().Type=="CARD")
    {
        std::string Cause=F.Serious?"严重犯规":F.Reckless?"鲁莽犯规":F.Obvious?"破坏明显得分机会":
            F.Persistent?"持续犯规":F.Promising?"破坏有希望的进攻":Laws::Description(F.Why);
        if (Benefit) Cause="有利后补牌 · "+Cause;
        Timeline.back().Commentary+=" · "+Cause;
        Banner.Subtitle+=" · "+Cause;
    }
}

void FSimMatchWorld::FlushCards(int GoalFor)
{
    for (const auto& F:Ref.ToBook)
        Discipline(F,true,!F.ChanceEnded && GoalFor==1-Players[F.Offender].Team);
    Ref.ToBook.clear();
}

int FSimMatchWorld::CardsDue(int Player) const
{
    if (Player<0 || Player>=22) return 0;
    const int Stat=Players[Player].StatIdx;
    int Count=Stat>=0 && Stat<int(PlayerStats.size()) ? PlayerStats[Stat].YellowCards : 0;
    for (const auto& Earlier:Ref.ToBook)
    {
        if (Earlier.Offender!=Player) continue;
        const auto Due=Laws::Sanction(Earlier,true);
        if (Due==Laws::Card::Red) return 2;
        if (Due==Laws::Card::Caution) ++Count;
    }
    return Count;
}

bool FSimMatchWorld::CheckDismissal(int Player)
{
    // With a red card or a second caution still to show, even challenging
    // without touching the ball ends play. An actual new foul takes priority.
    if (Ref.ToBook.empty() || CardsDue(Player)<2 || Players[Player].bSentOff) return false;
    if (Ref.Advantage()) ClearBenefit(Laws::BenefitEnd::Reentry);
    else
    {
        Laws::Incident F{Laws::Reason::Reentry,Player,-1,Players[Player].Pos};
        F.Step=WorldStepCounter;
        LogDecision(F,Laws::Call::Stop);
        AwardSetPiece(ESetPieceType::FreeKick,1-Players[Player].Team,F.At,false,F.Why);
    }
    return true;
}

void FSimMatchWorld::OfferBenefit(const Laws::Incident& F)
{
    const auto& Offender=Players[F.Offender];
    const int Team=1-Offender.Team;
    const std::string Why=Laws::Description(F.Why);
    Ref.Pending=F;
    Ref.ControlledTicks=0; Ref.ControlledBy=-1;
    Ref.AdvantageEvent=int(Timeline.size());
    ++TeamStats[Team].Advantages;
    LogDecision(F,Laws::Call::Advantage);
    Ref.Crew[0].Show(Laws::Signal::Advantage,107,F.At+Vec3(Attack(Team)*25.f,0,0));
    RecordTimelineEvent("ADVANTAGE",Team,-1,"",-1,"",0,"",48,Why+" · 允许继续进攻");
    ShowBanner("进攻有利",Offender.Profile.Name+" · "+Why,1.55f);
}

void FSimMatchWorld::ClearBenefit(Laws::BenefitEnd How,int GoalFor)
{
    if (!Ref.Advantage()) return;
    auto F=Ref.Pending;
    F.Benefit=How;
    const bool Recall=!Laws::Realised(How);
    if (Ref.AdvantageEvent>=0 && Ref.AdvantageEvent<int(Timeline.size()))
    {
        auto& Event=Timeline[Ref.AdvantageEvent];
        if (Event.Type=="ADVANTAGE")
            Event.Commentary+=std::string(Recall?" · 回吹，":" · 兑现，")+Laws::BenefitName(How);
    }
    Ref.Pending={};
    Ref.ControlledTicks=0; Ref.ControlledBy=Ref.AdvantageEvent=-1;
    auto& Beneficiary=TeamStats[1-Players[F.Offender].Team];
    if (Recall)
    {
        ++Beneficiary.AdvantagesRecalled;
        Penalise(F,true);
        return;
    }
    ++Beneficiary.AdvantagesPlayed;
    LogDecision(F,Laws::Call::Realised);
    if (Laws::Sanction(F,true,GoalFor==1-Players[F.Offender].Team)!=Laws::Card::None)
        Ref.ToBook.push_back(F);
}

void FSimMatchWorld::Penalise(const Laws::Incident& F,bool Recall)
{
    const auto& P=Players[F.Offender];
    const int Team=1-P.Team;
    const float D=Attack(Team);
    const Vec3 Spot=F.Penalty?Vec3(D*(PitchHalfX-11.f),0,BallRadius):F.At;
    LogDecision(F,Recall?Laws::Call::Recall:Laws::Call::Stop);
    const std::string Reason=Laws::Description(F.Why);
    if (Recall)
        RecordTimelineEvent("RECALL",P.Team,P.Profile.Id,P.Profile.Name,-1,"",0,"",65,std::string(Laws::BenefitName(F.Benefit))+"，回判"+Reason);
    if (F.Penalty)
    {
        ++TeamStats[Team].PenaltiesWon;
        const auto* Player=F.Victim>=0?&Players[F.Victim]:nullptr;
        RecordTimelineEvent("PENALTY",Team,Player?Player->Profile.Id:-1,Player?Player->Profile.Name:"",-1,"",.76f,"",95,
            P.Profile.Name+" · "+Reason+"，判罚点球");
    }
    AwardSetPiece(ESetPieceType::FreeKick,Team,Spot,F.Penalty,F.Why);
    if (Ref.Abandoned) return;
    if (F.RetakeFreeKick)
    {
        Ref.Indirect=F.WasIndirect;
        LogDecision(F,Laws::Call::Retake);
    }
    const char* Label=F.Penalty?"点球":Ref.Indirect?"间接任意球":"直接任意球";
    if (Ref.CardSignals.empty())
        ShowBanner(Recall?"有利未形成 · 回吹":Label,P.Profile.Name+" · "+Reason+(Recall?std::string(" · ")+Label:""),2.45f);
    Discipline(F,false);
    if (!Ref.Abandoned && Reacting()) AssessChallenge(F);
}

// Evaluate the play the foul prevented. A stationary defender behind
// the runner, a recovering centre-back and a keeper guarding the goal
// have different chances to intercept the next action.
static void ReadScoringChance(const FSimMatchWorld& W,Laws::Incident& F,
                              const FSimPlayer& Carrier,int Team,float Direction,bool Counter)
{
    const auto& B=W.Ball;
    const Vec3 Goal(PitchHalfX*Direction,0,0);
    const auto Axis=(Goal-F.At).Norm2D();
    const float Dist=F.GoalDistance;
    const float Pace=Vec3::Dot2D(Carrier.Vel,Axis);
    const auto ToBall=B.Pos-Carrier.Pos;
    const float Touch=ToBall.Len2D();
    const bool Own=B.OwnerIdx==Carrier.Index;
    const bool Shot=Carrier.WindTicks>0 && Carrier.StrikeType==3;
    const bool Loose=B.OwnerIdx<0 && Touch<2.65f && B.Pos.Z<1.08f &&
        (B.Vel-Carrier.Vel).Len2D()<6.2f && Vec3::Dot2D(Carrier.Vel,ToBall.Norm2D())>1.1f &&
        !(W.Ref.Lines[Team].Candidates&(1u<<Carrier.Index));
    const auto& Reading=W.GetTacticalState();
    const auto& Claim=Reading.Control.Claim[Team];
    const bool FirstToPass=(F.Why==Laws::Reason::Impeding || F.Why==Laws::Reason::Blocking) &&
        Claim.Player==Carrier.Index && !Claim.ClosingOnly && Claim.ContactSec<.77f &&
        Claim.ContactSec+.24f<Reading.Control.Claim[1-Team].ContactSec && Reading.Control.Advantage==Team &&
        !(W.Ref.Lines[Team].Candidates&(1u<<Carrier.Index));
    const bool Likely=(Own && Touch<1.65f) || Loose || FirstToPass;
    const bool Forward=Pace>1.25f || (Shot && Dist<19.f);
    F.CanPlay=Likely;
    F.Approach=Pace;
    if (!Likely || !Forward) return;
    const float Run=ClampF(Pace+.85f,3.1f,8.f);
    const float Finish=Shot?.23f:ClampF((Dist-15.5f)/Run+.32f,.36f,1.55f);
    const auto Heading=Carrier.Vel.Len2D()>1.f ? (Carrier.Vel.Norm2D()*.56f+Axis*.44f).Norm2D():Axis;
    int Cover=0;
    for (const auto& Q:W.Players)
    {
        if (Q.Unavailable() || Q.Team==Team || Q.Index==F.Offender || Q.Profile.bIsGK ||
            Q.StunTimer>=Finish || Q.RecoverTime>=Finish) continue;
        const Vec3 Gap=Q.Pos-F.At;
        const float Along=Vec3::Dot2D(Gap,Axis);
        if (Along<-4.5f || Along>Dist+1.f) continue;
        const auto ToAction=(Carrier.Pos-Q.Pos).Norm2D();
        const float View=Vec3::Dot2D({std::cos(Q.FacingYawRad),std::sin(Q.FacingYawRad),0},ToAction);
        const float Lag=std::max(Q.StunTimer,Q.RecoverTime)+.13f+.13f*(1.f-View);
        bool CanRecover=false;
        for (float Fraction:{.28f,.60f,1.f})
        {
            const float T=Finish*Fraction;
            const auto Point=F.At+Heading*std::min(Dist,Run*T);
            const auto Projected=Q.Pos+Q.Vel*std::min(T,Lag+.24f);
            const float Move=std::max(0.f,T-Lag);
            const float Reach=.94f+std::min((5.9f+.022f*Q.Profile.Speed)*Move,
                4.2f*Move*Move+Move*std::max(0.f,Vec3::Dot2D(Q.Vel,ToAction))*.44f);
            if (T>Q.StunTimer && (Projected-Point).Len2D()<=Reach) { CanRecover=true; break; }
        }
        // Someone directly in the path of the finish can block it even
        // without time to close down the ball carrier.
        const auto AtKick=Gap+Q.Vel*std::min(.35f,Finish);
        const float Ahead=Vec3::Dot2D(AtKick,Axis);
        const float Side=(AtKick-Axis*Ahead).Len2D();
        const bool CanBlock=Ahead>.25f && Ahead<Dist-.2f && Side<.92f+.13f*Ahead;
        if (CanRecover || CanBlock) ++Cover;
    }
    F.Cover=Cover;
    const float Depth=PitchHalfX-Direction*F.At.X;
    const bool Angle=Depth>0 && std::fabs(F.At.Y)<.59f*Depth+4.1f;
    const float GoalRange=23.f+ClampF(Pace,0.f,7.f)*1.7f;
    F.Obvious|=Cover==0 && Angle && Dist<GoalRange && (Own || Touch<1.65f || FirstToPass);
    F.Promising|=Cover<=2 && Direction*F.At.X>-6.f && (Pace>3.4f || Dist<21.f) &&
        (Counter || (Direction*F.At.X>12 && Cover<=1));
}

static bool StrongerRestart(const Laws::Incident& First,const Laws::Incident& Next)
{
    if (First.Penalty) return false;
    if (Next.Penalty) return true;
    const bool Direct=!Laws::Indirect(First.Why), NewDirect=!Laws::Indirect(Next.Why);
    if (Direct && !NewDirect && First.GoalDistance<26.f) return false;
    if (!Direct && NewDirect && Next.GoalDistance<First.GoalDistance+1.f) return true;
    // A promising central free kick must not become a worse one near the
    // sideline merely because another foul was committed while waiting.
    const auto Distance=[](const Laws::Incident& F) { return F.GoalDistance+.26f*std::fabs(F.At.Y); };
    return Distance(Next)+.6f<Distance(First);
}

void FSimMatchWorld::Incident(Laws::Incident F,bool Offer)
{
    using namespace Laws;
    if (Phase!=EMatchPhase::LivePlay || F.Offender<0 || F.Offender>=22) return;
    auto& Offender=Players[F.Offender];
    if (Offender.bSentOff) return;
    const int Team=1-Offender.Team;
    if (Ref.DelayedFlag)
    {
        ResolveFlag();
        if (F.Reckless || F.Serious)
        {
            F.Obvious=F.Promising=F.Penalty=false;
            F.Step=WorldStepCounter;
            Discipline(F,false);
        }
        return;
    }
    const float D=Attack(Team);
    if (Ref.Advantage())
    {
        const auto& Old=Ref.Pending;
        const bool SameImpact=Old.Offender==F.Offender && Old.Victim==F.Victim && Old.Why==F.Why &&
            WorldStepCounter-Old.Step<=8 && (F.At-Old.At).Len2D()<.34f;
        if (SameImpact)
        {
            // An extended collision can escalate, but it remains one foul.
            Ref.Pending.Reckless|=F.Reckless;
            Ref.Pending.Serious|=F.Serious;
            if (F.Serious || (F.Reckless && CardsDue(F.Offender)>0))
                ClearBenefit(BenefitEnd::OriginalFoul);
            return;
        }
    }
    F.Step=WorldStepCounter;
    F.At.X=ClampF(F.At.X,-PitchHalfX,PitchHalfX);
    F.At.Y=ClampF(F.At.Y,-PitchHalfY,PitchHalfY);
    F.At.Z=BallRadius;
    F.Penalty=!Indirect(F.Why) && Box(F.At,D);
    const bool Contact=F.Why==Reason::Blocking || F.Why==Reason::KeeperRush || F.Why==Reason::Slide || F.Why==Reason::Trip || F.Why==Reason::Charge ||
        F.Why==Reason::Late || F.Why==Reason::HighKick || F.Why==Reason::KeeperChallenge;
    auto* Stat=Offender.StatIdx>=0?&PlayerStats[Offender.StatIdx]:nullptr;
    if (Contact || !Indirect(F.Why) || F.Why==Reason::DangerousPlay || F.Why==Reason::Impeding)
    {
        ++TeamStats[Offender.Team].Fouls;
        if (Stat)
        {
            ++Stat->Fouls;
            if (Stat->PreviousFoul && F.Step-Stat->PreviousFoul>uint32_t(22*TicksPerMinute()))
                Stat->InfractionsSinceCard=0;
            F.Persistent=++Stat->InfractionsSinceCard>=3;
            Stat->PreviousFoul=F.Step;
        }
    }
    const float Dist=(Vec3(D*PitchHalfX,0,0)-F.At).Len2D();
    F.GoalDistance=Dist;
    F.BallDistance=(Ball.Pos-F.At).Len2D();
    if (F.Victim>=0 && F.Victim<22 && (Contact || F.Why==Reason::Impeding) && F.Why!=Reason::KeeperChallenge)
        ReadScoringChance(*this,F,Players[F.Victim],Team,D,IsBreakaway(Team));
    const bool Going=F.Approach>1.25f || (F.Victim>=0 && F.Victim<22 &&
        Players[F.Victim].WindTicks && Players[F.Victim].StrikeType==3 && Dist<19.f);
    const bool Free=F.CanPlay && F.Cover==0;
    RecordBallEvent(EBallEventKind::Foul,F.Offender,Ball.Vel,Ball.Vel,F.At);
    const std::string Why=Description(F.Why);
    RecordTimelineEvent("FOUL",Offender.Team,Offender.Profile.Id,Offender.Profile.Name,
        F.Victim<0?-1:Players[F.Victim].Profile.Id,F.Victim<0?"":Players[F.Victim].Profile.Name,
        0,"",55,Offender.Profile.Name+" · "+Why);
    if (Ref.Advantage())
    {
        const auto Original=Ref.Pending;
        const bool SameTeam=Players[Original.Offender].Team==Offender.Team;
        if (!SameTeam || !StrongerRestart(Original,F))
        {
            // Return to the better location. The second incident remains
            // on the sheet and can still carry its own sanction.
            F.Promising=F.Obvious=false;
            LogDecision(F,Call::Additional);
            ClearBenefit(BenefitEnd::OriginalFoul);
            if (!Ref.Abandoned) Discipline(F,false);
            return;
        }
        ClearBenefit(BenefitEnd::BetterKick);
    }
    const bool Shot=PendingShot.bActive && PendingShot.Team==Team;
    const bool ClearChance=(Shot && PendingShot.bHitTarget) ||
        (Free && Going && Dist<=16.f && Ball.OwnerIdx==F.Victim && F.Victim>=0);
    const bool HasBall=Ball.OwnerIdx>=0 && Players[Ball.OwnerIdx].Team==Team;
    const bool Carries=HasBall && Players[Ball.OwnerIdx].StunTimer<=0 &&
        (Going || IsBreakaway(Team) || (Ball.OwnerIdx!=F.Victim && Ball.Pos.X*D>F.At.X*D-2.f) ||
         (F.At.X*D>12.f && Players[Ball.OwnerIdx].Vel.X*D>.6f));
    const auto& Plan=AI.Team[Team];
    const bool Runner=Plan.Receiver>=0 && Plan.Flight>.1f && !Players[Plan.Receiver].Unavailable() &&
        !(OffsideMask&(1u<<Plan.Receiver)) && Plan.PassAge<=Plan.Flight+.24f;
    const bool Through=Ball.OwnerIdx<0 && Ball.LastTouchTeam==Team && Ball.Vel.X*D>2 &&
        (AI.Control.Advantage==Team || Runner);
    const bool Second=CardsDue(F.Offender)>0 && Sanction(F,false)==Card::Caution;
    const bool NeedsChance=F.Serious || Second || F.Penalty || Sanction(F,false)==Card::Red;
    if (Offer && (ClearChance || (!NeedsChance && (Shot || Carries || Through))))
    {
        OfferBenefit(F);
        return;
    }
    Penalise(F);
}

// Do not mistake a brief loose ball, a sideways recovery or the first touch
// after a collision for a successful advantage. A shot commits the decision.
void FSimMatchWorld::AssessBenefit()
{
    if (!Ref.Advantage() || Phase!=EMatchPhase::LivePlay) return;
    using Laws::BenefitEnd;
    auto& F=Ref.Pending;
    const int Team=1-Players[F.Offender].Team;
    const int Age=int(WorldStepCounter-F.Step);
    const int Holder=Ball.OwnerIdx;
    if (Holder>=0 && Players[Holder].Team!=Team)
    {
        ClearBenefit(BenefitEnd::Turnover);
        return;
    }
    const float D=Attack(Team);
    const float Gain=(Ball.Pos.X-F.At.X)*D;
    const bool HighStakes=F.Penalty || F.Serious || F.Obvious ||
        (CardsDue(F.Offender)>0 && Laws::Sanction(F,false)==Laws::Card::Caution);
    if (Holder!=Ref.ControlledBy) { Ref.ControlledTicks=0; Ref.ControlledBy=Holder; }
    if (Holder>=0)
    {
        // Check both the receiving touch and where the following stride
        // will take it. Transferring possession never transfers settled time.
        const auto& P=Players[Holder];
        float Room=30.f;
        for (const auto& Q:Players)
        {
            if (Q.Team==Team || Q.Unavailable() || Q.StunTimer>.24f || Q.RecoverTime>.24f) continue;
            const auto Gap=Q.Pos-Ball.Pos;
            const auto Next=Gap+(Q.Vel-P.Vel)*.22f;
            Room=std::min(Room,std::min(Gap.Len2D(),Next.Len2D()));
        }
        F.Room=Room;
        F.Receiver=Holder;
        const bool Safe=P.StunTimer<=0 && !AI.Control.Contested && Room>1.23f &&
            (P.Pos-Ball.Pos).Len2D()<=1.65f && Ball.Pos.Z<1.15f;
        if (Safe) ++Ref.ControlledTicks;
        else Ref.ControlledTicks=0;
        const bool Ahead=P.Vel.X*D>1.1f;
        const bool Central=std::fabs(Ball.Pos.Y)<std::fabs(F.At.Y)-2.f && Ball.Pos.X*D>24.f;
        const bool Run=(Gain>2.8f && Ref.ControlledTicks>=12 && (Ahead || Room>2.15f)) ||
            (Gain>1.f && Ref.ControlledTicks>=35 && Ahead && Room>1.85f);
        const bool FreeReceiver=Holder!=F.Victim && Ref.ControlledTicks>=18 &&
            ((Gain>-.5f && (Ahead || Room>2.7f)) || (Central && Gain>-2.f));
        // Possession alone is not worth giving up a penalty or a clear
        // opportunity. For these fouls wait for the actual finish.
        if (!HighStakes && (Run || FreeReceiver))
        {
            ClearBenefit(Holder==F.Victim?BenefitEnd::OpenRun:BenefitEnd::OpenReceiver);
            return;
        }
        if (Age>18 && Gain< -4.f && !Central && !Ahead)
        {
            ClearBenefit(BenefitEnd::MovingBack);
            return;
        }
    }
    // A shot already in flight at the foul is not a new benefit. Allow
    // its outcome, a committed strike or the delivery to a runner to finish.
    if (Age<150) return;
    const auto& Plan=AI.Team[Team];
    const bool Incoming=ActivePass.bActive && ActivePass.Team==Team && !ActivePass.bIsClearance &&
        Plan.Receiver>=0 && Plan.PassAge<Plan.Flight+.25f && Gain>0.f && !HighStakes;
    const bool Winding=Holder>=0 && Players[Holder].WindTicks && Players[Holder].StrikeType==3;
    if ((PendingShot.bActive && PendingShot.Team==Team) ||
        (Age<210 && (Incoming || Winding || (Ref.ControlledTicks>0 && Gain>1.f && !HighStakes)))) return;
    ClearBenefit(F.Receiver>=0 && (F.Room<1.24f || AI.Control.Contested) ?
        BenefitEnd::UnderPressure:BenefitEnd::NoOpening);
}

// Off the ball the player already occupying a line is entitled to stay
// there. Only a late move across the path of an actual receiver, well
// outside playing distance, can force a check of stride or cause a block.
bool FSimMatchWorld::ReviewObstruction(FSimPlayer& A,FSimPlayer& B,bool Contact)
{
    if (Phase!=EMatchPhase::LivePlay || ActivePass.bIsClearance || ActivePass.Team<0 ||
        A.BraceTime>0 || B.BraceTime>0 || A.Unavailable() || B.Unavailable() ||
        A.WindTicks || B.WindTicks || A.Team==B.Team) return false;
    const auto& Route=AI.Team[ActivePass.Team];
    if (Route.Receiver!=A.Index && Route.Receiver!=B.Index) return false;
    auto& H=Route.Receiver==A.Index?A:B;
    const auto& Q=Route.Receiver==A.Index?B:A;
    if (H.Team!=ActivePass.Team || H.StunTimer>0 || Q.StunTimer>0 || Q.Profile.bIsGK ||
        Q.AnimState==EActionAnim::SlideTackle || Route.Passer!=ActivePass.PasserIdx ||
        Route.PassAge>Route.Flight+.18f || H.Vel.Len2D()<3.4f || Q.Vel.Len2D()<2.2f) return false;
    if (Ref.CollisionLock>WorldStepCounter && (Ref.ContactA<0 ||
        (Ref.ContactA==Q.Index && Ref.ContactB==H.Index))) return false;
    const auto Gap=Q.Pos-H.Pos;
    const auto Path=H.Vel.Norm2D();
    const float Ahead=Vec3::Dot2D(Path,Gap);
    const auto Side=Gap-Path*Ahead;
    const auto Relative=H.Vel-Q.Vel;
    const float Lateral=Vec3::Dot2D(Relative,Side.Norm2D());
    const float Closing=Vec3::Dot2D(Relative,Gap.Norm2D());
    if (Ahead<.18f || Lateral<2.1f || Side.Len2D()<.12f || Closing<3.2f ||
        Vec3::Dot2D(Path,Route.Destination-H.Pos)<.4f ||
        Vec3::Dot2D(Q.Vel,(Ball.Pos-Q.Pos).Norm2D())>1.4f) return false;
    const float Range=(Ball.Pos-H.Pos).Len2D();
    if (Range<1.6f || Range>13.f || (Ball.Pos-Q.Pos).Len2D()<1.6f) return false;
    const float Time=Vec3::Dot2D(Relative,Gap)/std::max(1.f,Vec3::Dot2D(Relative,Relative));
    // If enough space remains, the run can simply continue. A no-contact
    // offence requires the runner actually checking the stride to avoid impact.
    if (!Contact && (Time<.085f || Time>.21f || (Gap-Relative*Time).Len2D()>.27f)) return false;
    Laws::Incident F{Contact?Laws::Reason::Blocking:Laws::Reason::Impeding,Q.Index,H.Index,
        Contact?H.Pos+Gap*.5f:Q.Pos};
    F.Closing=Closing;
    F.Reckless=Contact && Closing>7.3f && Lateral>4.2f;
    Ref.ContactA=Q.Index; Ref.ContactB=H.Index; Ref.CollisionLock=WorldStepCounter+24;
    Incident(F);
    if (!Contact) H.Vel=H.Vel*.38f;
    return true;
}

// Shoulder-to-shoulder contact in playing distance is legal. Require a
// closing run into the opponent, not a stationary player being run into.
void FSimMatchWorld::ReviewCharge(const FSimPlayer& A,const FSimPlayer& B,float Closing,Vec3 Normal)
{
    using Laws::Reason;
    if (Phase!=EMatchPhase::LivePlay || A.Team==B.Team || Closing<3.35f ||
        A.BraceTime>0 || B.BraceTime>0) return;
    if (Ref.CollisionLock>WorldStepCounter && (Ref.ContactA<0 ||
        (Ref.ContactA==A.Index && Ref.ContactB==B.Index) ||
        (Ref.ContactA==B.Index && Ref.ContactB==A.Index))) return;
    const int Owner=Ball.OwnerIdx;
    const auto Try=[&](const FSimPlayer& Q,const FSimPlayer& H,Vec3 N) {
        if (Q.Index==Owner || Q.StunTimer>0 || Q.WindTicks>0 ||
            Q.AnimState==EActionAnim::SlideTackle) return false;
        const bool Released=Ball.LastTouchPlayerIdx==H.Index && H.StrikeType && H.AnimTimer>.18f &&
                            !H.WindTicks && Owner<0;
        if (Owner!=H.Index && !Released) return false;
        const float Speed=Vec3::Dot2D(Q.Vel,N);
        const float Behind=Vec3::Dot2D(N,{std::cos(H.FacingYawRad),std::sin(H.FacingYawRad),0});
        const bool Protected=H.Profile.bIsGK && H.HoldTime>0;
        const bool FromBack=Behind>.54f && (Ball.Pos-Q.Pos).Len2D()>(Ball.Pos-H.Pos).Len2D()+.13f;
        const auto ToBall=Ball.Pos-Q.Pos;
        const float Reach=ToBall.Len2D();
        const float BehindPlayer=Vec3::Dot2D(Ball.Pos-H.Pos,N);
        const bool Rush=Q.Profile.bIsGK && Q.HoldTime<=0 && Q.RecoverTime<=0 &&
            Q.DiveLead<=0 && Speed>=3.8f && Closing>4.4f &&
            (Released || BehindPlayer>.16f || (Reach>.76f && Vec3::Dot2D(Q.Vel.Norm2D(),ToBall.Norm2D())<.66f));
        if (Q.Profile.bIsGK && !Rush) return false;
        if (Speed<3.15f || (!Rush && !Protected && !FromBack && !(Released && Speed>4.7f && Closing>5.8f))) return false;
        Laws::Incident F;
        F.Why=Rush?Reason::KeeperRush:Protected?Reason::KeeperChallenge:Released?Reason::Late:Reason::Charge;
        F.PlayedBall=Rush && !Released && Reach<1.25f && Ball.Pos.Z<1.45f &&
            Vec3::Dot2D(Q.Vel.Norm2D(),ToBall.Norm2D())>.74f;
        F.At=H.Pos-N*.19f;
        F.Offender=Q.Index; F.Victim=H.Index; F.Closing=Closing;
        F.Serious=Closing>11.f && Speed>6.35f;
        // Closing speed also includes the victim's run. Require substantial
        // momentum into the player before escalating a careless collision.
        F.Reckless=(Closing>6.75f && Speed>5.15f) || (Released && Speed>5.8f && Closing>6.4f) || Protected;
        Ref.ContactA=Q.Index; Ref.ContactB=H.Index;
        Ref.CollisionLock=WorldStepCounter+24;
        Incident(F,!Protected);
        return true;
    };
    if (Try(A,B,Normal) || Try(B,A,Normal*(-1.f))) return;
    if (Owner==A.Index) CheckDismissal(B.Index);
    else if (Owner==B.Index) CheckDismissal(A.Index);
}

// Leave the dismissed player in shot until the cut. The game always uses
// slot zero for the goalkeeper, so exchange *players*, not their identities,
// during blackout. No substitute enters and the team still plays one short.
void FSimMatchWorld::CompleteDismissals()
{
    for (int Team=0;Team<2;++Team)
    {
        const int Base=Team*11;
        if (!Players[Base].bSentOff) continue;
        int Best=-1;
        float Value=-1e6f;
        for (int I=Base+1;I<Base+11;++I)
        {
            const auto& P=Players[I];
            if (P.Unavailable()) continue;
            const auto& List=Shootout.Order[Team];
            if (Shootout.InProgress() && std::find(List.begin(),List.end(),I)==List.end()) continue;
            const float Score=.6f*P.Profile.GKSaving+.4f*P.Profile.GKReach+22.f*P.Profile.HeightM;
            if (Score>Value) { Value=Score; Best=I; }
        }
        if (Best<0) continue;
        auto& K=Players[Base];
        auto& Out=Players[Best];
        std::swap(K,Out);
        std::swap(K.Index,Out.Index); std::swap(K.Slot,Out.Slot);
        std::swap(K.AnchorNormX,Out.AnchorNormX); std::swap(K.AnchorNormY,Out.AnchorNormY);
        K.Profile.bIsGK=true; K.Profile.Pos="GK";
        Out.Profile.bIsGK=false;
        // The original stat slot is the starting lineup key for energy accounting.
        if (Shootout.InProgress())
        {
            for (int& Id:Shootout.Order[Team])
            {
                if (Id==Base) Id=-1;
                else if (Id==Best) Id=Base;
            }
            Shootout.Warnings[Team]=0;
            std::swap(Shootout.Cautions[Base],Shootout.Cautions[Best]);
            const bool Taken=(Shootout.Used&(1u<<Best))!=0;
            Shootout.Used&=~((1u<<Best)|(1u<<Base));
            if (Taken) Shootout.Used|=1u<<Base;
        }
        else if (K.StatIdx>=0) PlayerStats[K.StatIdx].bIsGK=true;
        Ref.SlotSwaps[Team]=Best;
        if (!Team && HumanControlledIdx==Best) HumanControlledIdx=KickOffTaker(0);
        RecordTimelineEvent("KEEPER_CHANGE",Team,K.Profile.Id,K.Profile.Name,-1,"",0,"",82,
            K.Profile.Name+" 改任门将");
    }
    Ref.CardSignals.clear(); Ref.SentThisStop=0;
}

bool FSimMatchWorld::ExtraSubActive() const
{
    return Config.ExtraTimeIfDraw && Config.bExtraTimeSubstitution &&
        (Half>=3 || (Half==2 && Phase==EMatchPhase::HalfTime && HomeGoals==AwayGoals));
}

int FSimMatchWorld::SubstitutionLimit() const
{
    return std::clamp(Config.RegulationSubstitutions,0,int(MaxSubstitutions)) + int(ExtraSubActive());
}

int FSimMatchWorld::WindowLimit() const
{
    return std::clamp(Config.RegulationWindows,0,SubWindows) + int(ExtraSubActive());
}

bool FSimMatchWorld::WindowAvailable(int Team) const
{
    return Phase!=EMatchPhase::FullTime && !Ref.Abandoned && !Ref.CloseAfterSignal &&
        !Shootout.Started && !ShootoutDue() && Team>=0 && Team<2 && (Ref.Windows[Team]<WindowLimit() ||
        (IsDeadBallForSub() && Ref.LastWindow[Team]==RestartSerial) ||
        Phase==EMatchPhase::HalfTime || (Phase==EMatchPhase::KickOffWait && Clock().Ticks==0));
}

void FSimMatchWorld::WindowUsed(int Team)
{
    if (Phase==EMatchPhase::HalfTime || (Phase==EMatchPhase::KickOffWait && Clock().Ticks==0) ||
        Ref.LastWindow[Team]==RestartSerial) return;
    ++Ref.Windows[Team];
    Ref.LastWindow[Team]=RestartSerial;
}

void FSimMatchWorld::ReleasePlaybackData()
{
    for (auto& P:Players) { P.Care={}; P.Distribution={}; }
    PassRecipient=PrevPasserIdx=PrevPasserStatIdx=-1;
    AssessmentTicks=AtLineCount=0;
    BallEvents.Clear(); ShotChains.Clear(); DecisionTraces.Clear(); Anomalies.Clear();
    Ball={}; GoalNet={}; Banner={};
    const bool Abandoned=Ref.Abandoned;
    const auto Windows=Ref.Windows;
    Ref={}; Ref.Abandoned=Abandoned; Ref.Windows=Windows;
    ActivePass={}; PendingShot={}; LatchedInput={};
    PendingDecisionTrace={}; bHasPendingDecisionTrace=false;
    Config.Policy=nullptr; ActivePolicyMode=EPolicyMode::Off;
    AI={}; OffsideMask=0; Coaches={}; CoachSequence={};
    RestartRuns={}; RunStart=RunPlant={};
    Shootout.Order={}; Shootout.Taker=Shootout.Keeper=-1;
    const auto Release=[](auto& Values) { Values.clear(); Values.shrink_to_fit(); };
    Release(Shootout.Selections);
    Release(PendingHomeSubs); Release(PendingAwaySubs); Release(CompletedSubEvents);
    Release(SubbedOutPlayerIds); Release(AwaySubbedOutIds);
    Release(Reserves[0]); Release(Reserves[1]); Release(CoachHistory);
    for (auto& P:Players) P=FSimPlayer{};
}
