// Whistle first. Leave the ball and the players where the decision happened.
// Placement, selection of the new taker and roster changes are one cut.
void FSimMatchWorld::AwardSetPiece(ESetPieceType Type,int Team,const Vec3& Spot,bool Penalty,Laws::Reason Reason)
{
    if (Ref.Abandoned || ResolveFlag()) return;
    if (Ref.Advantage())
    {
        // The ball going dead before the benefit is secured restores the
        // original free kick. A subsequent goal is handled before this path.
        if (Reason!=Laws::Reason::None || Type!=ESetPieceType::CornerKick ||
            Team==Players[Ref.Pending.Offender].Team || Ref.Pending.Penalty ||
            (Ref.Pending.GoalDistance>0.f && Ref.Pending.GoalDistance<24.f && !Laws::Indirect(Ref.Pending.Why)))
        {
            ClearBenefit(Laws::BenefitEnd::Out);
            return;
        }
        ClearBenefit(Laws::BenefitEnd::Corner);
    }
    FlushCards();
    if (Ref.Abandoned) return;
    Ref.Indirect=!Penalty && Type==ESetPieceType::FreeKick && Laws::Indirect(Reason);
    Ref.LastReason=Reason; Ref.LastStop=WorldStepCounter;
    Ref.DelaySteps=0; Ref.RestartObstructed=false;
    Vec3 Location=Spot;
    // An attacking indirect kick in the goal area goes on the 5.5 m line.
    if (Ref.Indirect && Location.X*Attack(Team)>PitchHalfX-5.5f &&
        std::fabs(Location.Y)<=GoalHalfY+5.5f)
        Location.X=Attack(Team)*(PitchHalfX-5.5f);
    // Preserve the state of an attack before clearing tactical history.
    const float X=Spot.X*(Team ? -HomeAttackDir : HomeAttackDir);
    ProtectedRestart=Penalty || Type==ESetPieceType::CornerKick ||
        ((Type==ESetPieceType::ThrowIn || Type==ESetPieceType::FreeKick || Type==ESetPieceType::DroppedBall) &&
         (X>=PitchHalfX/3.f || ActiveCounter(Team)));
    ResetPlay();
    Phase = EMatchPhase::SetPiece;
    SetPieceType = Type;
    SetPieceTeam = Team;
    SetPieceSpot = Location;
    bIsPenaltyKick = Penalty;
    Ball.OwnerIdx = -1;
    StartReaction();
    SignalRestart();
}

void FSimMatchWorld::StartReaction()
{
    DeadTicks = SubDelay = AssessmentTicks = 0;
    StoppageChecked=false;
    WaitingPenalty = false;
    RestartStage = ERestartStage::Reaction;
    RestartTicks = std::max(150,18+73*int(Ref.CardSignals.size()));
    PhaseTimer = RestartTicks*SimFixedDt;
    Ref.SignalStep=WorldStepCounter;
    // Routine retrieval is part of play. Only time beyond this allowance
    // is returned. Sanctions, goals and substitutions occupy the same clock.
    AllowanceTicks = SetPieceType==ESetPieceType::KickOff ? 0 : bIsPenaltyKick ? 45 :
        SetPieceType==ESetPieceType::FreeKick ? 120 :
        SetPieceType==ESetPieceType::CornerKick ? 165 : 192;
    if (Phase!=EMatchPhase::GoalScored)
    {
        AfterWhistle::Begin(*this);
        return;
    }
    for (auto& P:Players)
    {
        P.WindTicks=P.StrikeType=P.WindLength=0;
        P.SkillTimer=P.SkillMiss=P.HoldTime=P.StunTimer=P.AnimTimer=0;
        P.PendingStrike={};
        P.bInCornerBoxReady=P.InRestartWall=false;
        P.AnimState=EActionAnim::Idle;
    }
}

float FSimMatchWorld::Blackout() const
{
    if (Ref.CloseAfterSignal) return 0.f; // stay on the field for the end whistle
    if (RestartStage==ERestartStage::FadeOut) return 1.f-RestartTicks/24.f;
    if (RestartStage==ERestartStage::Black) return 1.f;
    if (RestartStage==ERestartStage::FadeIn) return RestartTicks/27.f;
    return 0.f;
}

bool FSimMatchWorld::StepTransition(float Dt)
{
    using Stage=ERestartStage;
    if (RestartStage==Stage::None || RestartStage==Stage::Ready) return false;
    const bool Celebration=Phase==EMatchPhase::GoalScored;
    if (Reacting())
    {
        if (Celebration) StepBall120Hz(Dt);
        else
        {
            // Do not let a disallowed shot coast straight through the net.
            // Only ball physics continues. There is no second scoring check.
            if (Ref.DisallowedGoal && GoalNet.End) StepBall120Hz(Dt);
            else
            {
                Ball.Vel=Ball.Vel*std::exp(-3.8f*Dt);
                Ball.Vel.Z-=GravityZ*Dt;
                Ball.Pos+=Ball.Vel*Dt;
                if (Ball.Pos.Z<BallRadius) { Ball.Pos.Z=BallRadius; Ball.Vel.Z=0; }
                Ball.Spin=Ball.Spin*std::exp(-3.8f*Dt);
            }
            const float Age = float(WorldStepCounter-Ref.SignalStep)*Dt;
            AfterWhistle::Respond(*this,Age,Dt);
            if (AssessmentTicks)
                for (auto& P:Players)
                    if (P.Care.Checking()) { P.Vel={}; P.Relaxed=1.f; P.AnimState=EActionAnim::Idle; }
        }
        PhaseTimer=std::max(0.f,PhaseTimer-Dt);
    }
    if (--RestartTicks>0) return true;
    switch (RestartStage)
    {
    case Stage::Reaction:
        RestartStage=Stage::FadeOut; RestartTicks=24; break;
    case Stage::FadeOut:
    {
        if (Ref.CloseAfterSignal) { ClosePeriod(); return true; }
        if (Shootout.InProgress()) { PrepareShootoutKick(); break; }
        const int Subs=CoachStoppage();
        if (AssessmentTicks || AtLineCount) ExitForAssessment();
        if (Celebration || SetPieceType==ESetPieceType::KickOff) SetupKickOff(SetPieceTeam);
        else SetupSetPiece(SetPieceType,SetPieceTeam,SetPieceSpot,bIsPenaltyKick);
        ++RestartSerial;
        if (Subs>0) SetFlag(1,Laws::Signal::FlagSub,{0,0,0},118);
        RestartStage=Stage::Black;
        SubDelay=Subs>0?36+12*(Subs-1):0;
        RestartTicks=18+SubDelay;
        // Keep the original allowance. The extra black frames already
        // extend the window by exactly the substitution delay.
        PenaltyViewTicks=0;
        break;
    }
    case Stage::Black:
        // The visible preparation takes real seconds but no match seconds.
        // Freeze before the first visible frame, even during added time.
        ClockRunning=false;
        RestartStage=Stage::FadeIn; RestartTicks=27; break;
    case Stage::FadeIn:
        RestartStage=Stage::Ready; break;
    default: break;
    }
    return true;
}

void FSimMatchWorld::ArrangeRestart(int Taker)
{
    if (!HistoricalReplay()) Tactics::ReadNumbers(*this, AI);
    using Kind=ESetPieceType;
    const float D=float(SetPieceTeam ? -HomeAttackDir : HomeAttackDir);
    const float S=SetPieceSpot.Y<0?-1.f:1.f;
    const bool Throw=SetPieceType==Kind::ThrowIn, Corner=SetPieceType==Kind::CornerKick;
    const bool GoalKick=SetPieceType==Kind::GoalKick;
    const Vec3 Goal(D*PitchHalfX,0,0);
    if (Throw)
    {
        SetPieceSpot.Y=S*PitchHalfY;
        Ball.Pos={SetPieceSpot.X,S*(PitchHalfY+.05f),Players[Taker].Profile.HeightM+.21f};
    }
    const Vec3 F=(Goal-SetPieceSpot).Norm2D();
    const Vec3 R(-F.Y,F.X,0);
    const bool DirectThreat=SetPieceType==Kind::FreeKick && !bIsPenaltyKick && !Ref.Indirect && Config.bEnableDirectFreeKick &&
                            !HistoricalReplay() && (SetPieceSpot-Goal).Len2D()<=32.f;
    // Cover one side with the wall. The goalkeeper can watch through the other.
    const float WallSide=DirectThreat ? .86f*S*D : 0.f;
    const float Range=(SetPieceSpot-Goal).Len2D();
    // A central shot needs extra cover. A wider or longer delivery
    // leaves a defender available to track the receiver at the back post.
    const bool Narrow=std::fabs(SetPieceSpot.Y)>12.f && std::fabs(SetPieceSpot.Y)>.45f*Range;
    const int WallCount=Range<=27.f && !Narrow ? 4 : Range<=34.f ? 3 : Range<=42.f ? 2 : 0;
    auto& K=Players[Taker];
    if (!Corner)
    {
        K.Pos=Throw?Vec3(SetPieceSpot.X,S*(PitchHalfY+.34f),0):
            SetPieceSpot-(GoalKick?Vec3(D,0,0):F)*.60f;
        K.Pos.Z=0;
        K.FacingYawRad=Throw?-S*PI_F*.5f:std::atan2(SetPieceSpot.Y-K.Pos.Y,SetPieceSpot.X-K.Pos.X);
    }
    RunPlant=K.Pos;
    if (!Throw)
    {
        const Vec3 Forward=Corner?Vec3(-D*.25f,-S,0).Norm2D():GoalKick?Vec3(D,0,0):F;
        RunPlant=SetPieceSpot-Forward*(Corner?.47f:.60f);
        RunPlant.Z=0;
        K.FacingYawRad=std::atan2(Forward.Y,Forward.X);
        K.Pos=RunPlant-Forward*(bIsPenaltyKick?3.35f:GoalKick?2.75f:Corner?1.72f:2.2f);
        K.Pos.X=ClampF(K.Pos.X,-PitchHalfX-1.6f,PitchHalfX+1.6f);
        K.Pos.Y=ClampF(K.Pos.Y,-PitchHalfY-1.8f,PitchHalfY+1.8f);
    }
    RunStart=K.Pos;
    int N[2]={};
    for (auto& P:Players)
    {
        P.Vel={}; P.AnimState=EActionAnim::Idle;
        P.WhistleRole=EWhistleRole::None;
        P.StunTimer=P.AnimTimer=P.Relaxed=P.TouchCooldown=P.TackleCooldown=P.ImpactLoad=0;
        P.InRestartWall=false;
        if (P.Index==Taker || P.Unavailable()) continue;
        const bool Def=P.Team!=SetPieceTeam;
        const float Dir=Def?-D:D;
        const int I=P.Slot ? N[Def]++ : -1;
        if (Corner) continue; // Shared attacking / zonal + individual defending slots.
        if (P.Slot==0)
        {
            P.Pos={-Dir*(Def && bIsPenaltyKick?PitchHalfX:Def && !Throw?51.3f:48.f),0,0};
            if (Def && DirectThreat)
                P.Pos.Y=ClampF(SetPieceSpot.Y*1.2f/std::max(1.f,PitchHalfX-SetPieceSpot.X*D)-.88f*S,-2.5f,2.5f);
        }
        else if (bIsPenaltyKick)
        {
            // Keep the central channel clear behind the kicker, including the D.
            const float Y=(I%2?1.f:-1.f)*(3.3f+3.35f*(I/2)+(Def?0.f:1.4f));
            P.Pos={D*(std::fabs(Y)<8.f?31.15f:35.1f)-(Def?0.f:D*1.7f),Y,0};
        }
        else if (GoalKick)
        {
            // Short build-up, clear 16.5 m area for the opposing press.
            const float X=Def?-5.f-P.ShapeX()*82.f:-17.f+P.ShapeX()*85.f;
            P.Pos={D*X,Dir*P.ShapeY()*66.f,0};
        }
        else if (Throw)
        {
            if (HistoricalReplay() && I<3)
            {
                const float Toward=SetPieceSpot.X>0?-1.f:1.f;
                const float Along=I==0?6.f:I==1?12.f:3.f;
                P.Pos={SetPieceSpot.X+Toward*(Along+(Def?1.45f:0.f)),
                       S*(PitchHalfY-(I==0?3.8f:I==1?8.4f:13.f)-(Def?1.5f:0.f)),0};
            }
            else
                P.Pos={SetPieceSpot.X*.58f+Dir*(P.ShapeX()*69.f-7.f),Dir*P.ShapeY()*52.f+S*6.f,0};
        }
        else if (Def && I<WallCount)
        {
            P.InRestartWall=true;
            P.Pos=SetPieceSpot+F*9.55f+R*(WallSide+(I-.5f*(WallCount-1))*.76f);
            if (P.Pos.X*D>PitchHalfX-.35f && std::fabs(SetPieceSpot.Y)<GoalHalfY+1.f)
                P.Pos={D*PitchHalfX,(I-.5f*(WallCount-1))*.83f+(SetPieceSpot.Y<0?-1.f:1.f)*.30f,0};
        }
        else
        {
            P.Pos={SetPieceSpot.X*.61f+Dir*(P.ShapeX()*74.f-10.f),Dir*P.ShapeY()*60.f+SetPieceSpot.Y*.22f,0};
        }
        P.Pos.Z=0;
    }
    if (SetPieceType == Kind::FreeKick && !bIsPenaltyKick && Config.bEnableDirectFreeKick && !HistoricalReplay())
        PrepareFreeKick(Taker);
    if (!HistoricalReplay() && Throw) PrepareTouchline(Taker);
    if (!HistoricalReplay() && GoalKick) PrepareGoalKick(Taker);
    // Resolve coincident marks and sideline clamping without moving the taker,
    // the keeper on his line, or a legal wall. Red cards leave an empty slot.
    std::array<Vec3,22> Placed{};
    int Count=0;
    Placed[Count++]=K.Pos;
    for (int Priority=0;Priority<3;++Priority) for (auto& P:Players)
    {
        if (P.Index==Taker || P.Unavailable() || (P.InRestartWall?0:P.Slot?2:1)!=Priority) continue;
        const bool Def=P.Team!=SetPieceTeam;
        const float Space=P.InRestartWall?.71f:SetPieceType==Kind::FreeKick?1.18f:.9f;
        const auto Legal=[&](const Vec3& V)
        {
            if (Def && Throw && (V-SetPieceSpot).Len2D()<2.1f) return false;
            if (Def && Corner && (V-Vec3(D*PitchHalfX,S*PitchHalfY,0)).Len2D()<10.16f) return false;
            if (Def && GoalKick && V.X*D< -35.6f && std::fabs(V.Y)<20.5f) return false;
            if (bIsPenaltyKick && P.Slot && (V.X*D>35.5f || (V-SetPieceSpot).Len2D()<9.4f)) return false;
            if (!bIsPenaltyKick && SetPieceType==Kind::FreeKick && Def && (V-SetPieceSpot).Len2D()<9.2f)
                if (std::fabs(V.Y)>=GoalHalfY || D*V.X<PitchHalfX-.01f) return false;
            if (Def && SetPieceType==Kind::FreeKick && Laws::Box(SetPieceSpot,-D) && Laws::Box(V,-D,.22f)) return false;
            for (int J=0;J<Count;++J) if ((V-Placed[J]).Len2D()<Space) return false;
            return true;
        };
        if (Def && !P.Slot && SetPieceType==Kind::FreeKick && (P.Pos-SetPieceSpot).Len2D()<9.2f)
            P.Pos=Goal;
        if (!(bIsPenaltyKick && Def && !P.Slot))
        {
            const Vec3 Origin=P.Pos;
            for (int Try=0;Try<700;++Try)
            {
                float A=Try*2.39996323f, Radius=.73f*std::sqrt(float(Try));
                Vec3 Candidate=Origin+Vec3(std::cos(A),std::sin(A),0)*Radius;
                if (Def && SetPieceType==Kind::FreeKick && Origin.X*D>=PitchHalfX-.01f &&
                    std::fabs(Candidate.Y)<GoalHalfY && Try<60) Candidate.X=PitchHalfX*D;
                else Candidate.X=ClampF(Candidate.X,-PitchHalfX+.35f,PitchHalfX-.35f);
                Candidate.Y=ClampF(Candidate.Y,-PitchHalfY+.35f,PitchHalfY-.35f);
                Candidate.Z=0;
                if (Legal(Candidate)) { P.Pos=Candidate; break; }
            }
        }
        Placed[Count++]=P.Pos;
        P.FacingYawRad=std::atan2(SetPieceSpot.Y-P.Pos.Y,SetPieceSpot.X-P.Pos.X);
    }
    DesignRuns(Taker);
}

// The taker still chooses at release. Other players know their starting
// assignments and the ball position but not the future trajectory.
void FSimMatchWorld::DesignRuns(int Taker)
{
    using K=ESetPieceType;
    RestartRuns={};
    const bool Corner=SetPieceType==K::CornerKick;
    if (HistoricalReplay() || bIsPenaltyKick || (!Corner && SetPieceType!=K::FreeKick)) return;
    const float D=Attack(SetPieceTeam), Side=SetPieceSpot.Y<0?-1.f:1.f;
    if (!Corner && (SetPieceSpot.X*D<12.f || SetPieceSpot.X*D>43.f)) return;
    for(const auto& P:Players) RestartRuns[P.Index].Start=P.Pos;
    // The short option checks first, then the near and far posts attack
    // different depths. Pick from the actual reduced lineup, not slot IDs.
    auto Runner=[&](Vec3 Local,Vec3 Shift,float Lead,float Speed,float Range)
    {
        const Vec3 Spot(Local.X*D,Local.Y*Side,0);
        int Best=-1;
        for (const auto& P:Players)
        {
            if (P.Index==Taker || !P.Slot || P.Unavailable() || P.Team!=SetPieceTeam || RestartRuns[P.Index].Lead>0) continue;
            const float Dist=(P.Pos-Spot).Len2D();
            if (Dist<Range) { Range=Dist; Best=P.Index; }
        }
        if (Best<0) return;
        auto& R=RestartRuns[Best];
        R.Delta={D*Shift.X,Side*Shift.Y,0}; R.Lead=Lead; R.Pace=Speed;
        int Marker=-1;
        float Nearest=6.4f;
        for (const auto& P:Players)
        {
            if (P.Team==SetPieceTeam || !P.Slot || P.InRestartWall || P.Unavailable() || RestartRuns[P.Index].Lead>0) continue;
            const float Dist=(P.Pos-R.Start).Len2D();
            if (Dist<Nearest) { Nearest=Dist; Marker=P.Index; }
        }
        if (Marker<0) return;
        auto& M=RestartRuns[Marker];
        M.Mark=Best; M.Pace=Speed*.92f;
        const float Reading=ClampF((Players[Marker].Profile.Marking-38.f)/58.f,0.f,1.f);
        M.Lead=Lead-.31f+.13f*Reading;
    };
    if (Corner)
    {
        Runner({42.6f,28.4f,0},{1.52f,1.24f,0},1.55f,2.2f,2.4f);
        Runner({46.8f,3.8f,0},{1.2f,1.46f,0},.93f,3.45f,6.f);
        Runner({46.6f,-5.2f,0},{1.38f,-.76f,0},.71f,3.15f,6.f);
        Runner({43.2f,.2f,0},{1.46f,-.35f,0},.58f,2.85f,5.f);
    }
    else
    {
        const float Depth=ClampF(38.f+.14f*SetPieceSpot.X*D,39.f,44.f);
        Runner({SetPieceSpot.X*D-.75f,std::fabs(SetPieceSpot.Y)-6.8f,0},{-.55f,1.2f,0},1.36f,1.9f,2.8f);
        Runner({Depth-1.1f,5.1f,0},{1.48f,1.25f,0},.73f,2.9f,4.f);
        Runner({Depth,-5.1f,0},{1.1f,-1.41f,0},.64f,2.95f,4.f);
    }
}

void FSimMatchWorld::StepRestartRuns(float Dt)
{
    using K=ESetPieceType;
    const bool Corner=SetPieceType==K::CornerKick;
    if ((!Corner && SetPieceType!=K::FreeKick) || bIsPenaltyKick || HistoricalReplay() ||
        PhaseTimer>1.6f || Ball.OwnerIdx<0) return;
    const float D=Attack(SetPieceTeam);
    const float Line=Corner?PitchHalfX-.35f:OffsideLine(SetPieceTeam)-.45f;
    const Vec3 Flag(D*PitchHalfX,SetPieceSpot.Y<0?-PitchHalfY:PitchHalfY,0);
    std::array<Vec3,22> Seen;
    for (int I=0;I<22;++I) Seen[I]=Players[I].Pos;
    const float Until=Players[Ball.OwnerIdx].WindTicks>0?0.f:PhaseTimer;
    for(auto& P:Players)
    {
        const auto& R=RestartRuns[P.Index];
        if (R.Lead<=0 || R.Lead<Until || P.Unavailable() || P.Index==Ball.OwnerIdx || P.InRestartWall) continue;
        Vec3 Aim=R.Start+R.Delta;
        if (R.Mark>=0)
        {
            if (Players[R.Mark].Unavailable()) continue;
            // Hold the initial goal-side offset. React to observed movement
            // rather than matching the attacker's planned destination.
            Aim=R.Start+(Seen[R.Mark]-RestartRuns[R.Mark].Start)*.87f;
        }
        else if (!Corner) Aim.X=D*std::min(Aim.X*D,Line);
        const auto Gap=Aim-P.Pos;
        const float Travel=Gap.Len2D();
        const auto Wanted=Travel>.035f?Gap.Norm2D()*std::min(R.Pace,std::sqrt(8.6f*Travel)):Vec3{};
        const auto Change=Wanted-P.Vel;
        const float Accel=4.75f+1.05f*ClampF(P.Stamina/100.f,0,1);
        auto Move=P.Vel+Change*std::min(1.f,Accel*Dt/std::max(.001f,Change.Len2D()));
        auto At=P.Pos+Move*Dt;
        bool Legal=std::fabs(At.X)<=PitchHalfX-.25f && std::fabs(At.Y)<=PitchHalfY-.25f;
        if (P.Team!=SetPieceTeam)
            Legal&=Corner?(At-Flag).Len2D()>=10.16f:(At-SetPieceSpot).Len2D()>=9.2f;
        else if (!Corner && At.X*D>Line && Move.X*D>0.f) Legal=false;
        if (Legal) for(const auto& Q:Players)
        {
            if (Q.Index==P.Index || Q.Unavailable()) continue;
            if ((At-Q.Pos).Len2D()<(Q.InRestartWall?1.06f:.83f)) { Legal=false; break; }
        }
        P.Vel=Legal?Move:Vec3{};
        if (Legal) P.Pos=At;
        const float Speed=P.Vel.Len2D();
        P.StridePhase+=Speed*Dt*2.25f;
        P.AnimState=Speed>.35f?EActionAnim::Jog:EActionAnim::Idle;
        const auto Look=(SetPieceSpot-P.Pos).Norm2D()+P.Vel*.76f;
        const float Turn=std::remainder(std::atan2(Look.Y,Look.X)-P.FacingYawRad,6.28318531f);
        P.FacingYawRad+=std::clamp(Turn,-4.2f*Dt,4.2f*Dt);
    }
}

// Simulate a goalkeeper reading the approach and the first steps towards
// a possible rebound. Players have no access to the taker's selected target
// or the resulting shot. The release itself samples the resulting positions.
void FSimMatchWorld::PreparePenaltyLine(float Dt,float Remaining)
{
    if (!bIsPenaltyKick || Ball.OwnerIdx<0 || HistoricalReplay() || Remaining>.72f) return;
    const auto& Shooter=Players[Ball.OwnerIdx];
    const float D=Attack(Shooter.Team);
    auto& Keeper=Players[(1-Shooter.Team)*11];
    const float Front=Shooter.Profile.LeftFoot?-D:D;
    const float Read=ClampF((Keeper.Profile.GKAwareness-38.f)/57.f,0.f,1.f);
    // Lateral weight transfer without committing to a save. The height
    // of the actual boot, rather than the pelvis, defines the line test.
    const float Transfer=ClampF((.72f-Remaining)/.72f,0.f,1.f);
    const float Side=Front*(.28f+.50f*Read);
    const float Last=Keeper.Pos.Y;
    const float Target=Side*Transfer*Transfer*(1.5f-Transfer);
    Keeper.Vel.Y+=std::clamp(7.f*(Target-Last)-Keeper.Vel.Y,-5.f*Dt,5.f*Dt);
    Keeper.Pos.Y+=Keeper.Vel.Y*Dt;
    Keeper.FacingYawRad=std::atan2(-Keeper.Pos.Y,-D*11.f);
    if (Shootout.InProgress()) return;

    for (auto& P:Players)
    {
        if (P.Index==Shooter.Index || P.Profile.bIsGK || P.Unavailable() || P.Pos.X*D<28.f ||
            std::fabs(P.Pos.Y)>14.8f) continue;
        const bool Defend=P.Team!=Shooter.Team;
        const float Anticipation=Defend?P.Profile.Interception:P.Profile.Positioning;
        const float Eager=ClampF((P.Profile.Burst+Anticipation-110.f)/75.f,0.f,1.f);
        const float Reaction=ClampF((P.Stamina+P.Profile.Balance)*.005f,0.f,1.f);
        // A less composed player may commit to the first plant. Later
        // arrivals are still behind the line when the ball is struck.
        const float Trigger=.155f+.22f*Eager+.23f*(1.f-Reaction);
        if (Remaining>Trigger) continue;
        const auto Goal=Vec3(46.f*D,P.Pos.Y<0?-3.2f:3.2f,0.f);
        const auto To=(Goal-P.Pos).Norm2D();
        const auto V=To*std::min(4.8f,P.Vel.Len2D()+Dt*(5.4f+Eager*2.f));
        const auto Next=P.Pos+V*Dt;
        bool Free=true;
        for (const auto& Other:Players)
            if (!Other.Unavailable() && Other.Index!=P.Index && (Next-Other.Pos).Len2D()<.82f)
            { Free=false; break; }
        if (!Free) { P.Vel={}; continue; }
        P.Pos=Next;
        P.Vel=V;
        P.StridePhase+=V.Len2D()*Dt*2.25f;
        P.AnimState=V.Len2D()>.35f?EActionAnim::Jog:EActionAnim::Idle;
        const float Turn=std::remainder(std::atan2(V.Y,V.X)-P.FacingYawRad,6.28318531f);
        P.FacingYawRad+=std::clamp(Turn,-4.f*Dt,4.f*Dt);
    }
}

void FSimMatchWorld::StepRunUp(FSimPlayer& K,float Dt)
{
    if (SetPieceType==ESetPieceType::ThrowIn)
    {
        if (!HistoricalReplay() && PhaseTimer<.84f) MoveThrowOffers(Dt);
        return; // The taker follows the throw clip.
    }
    // Ease into the approach after a short look up. Reach the plant spot
    // before the normal strike, without accelerating the animation clock.
    const float Duration=bIsPenaltyKick?1.47f:1.22f;
    const float U=ClampF(1.f-PhaseTimer/Duration,0.f,1.f);
    const Vec3 Next=RunStart+(RunPlant-RunStart)*(U*U*(3.f-2.f*U));
    K.Vel=(Next-K.Pos)*(1.f/Dt);
    K.Pos=Next;
    K.StridePhase+=K.Vel.Len2D()*Dt*2.25f;
    K.AnimState=K.Vel.Len2D()>.3f?EActionAnim::Jog:EActionAnim::Idle;
}

void FSimMatchWorld::FinishRestart()
{
    if (bIsPenaltyKick)
    {
        bIsPenaltyKick=false;
        PenaltyViewTicks=100;
        WaitingPenalty=true;
        if (!Shootout.InProgress() && Clock().PenaltyOnly) ExtendedKeeper=(1-SetPieceTeam)*11;
    }
    if (SetPieceType==ESetPieceType::FreeKick && !HistoricalReplay())
        for(auto& M:Players) if(M.InRestartWall && !PendingShot.bActive) M.InRestartWall=false;
    Phase=EMatchPhase::LivePlay;
    RestartStage=ERestartStage::None;
    SetPieceType=ESetPieceType::None;
    ClockRunning=!Shootout.InProgress() && Ref.Throwing<0;
    PlanTeams(0);
}

static Vec3 PlanFlight(Vec3 Delta,Vec3 Spin,float Seconds,float Limit);
static bool AdvanceBall(FSimBall&,float,float,float,bool,FGoalNet*);

namespace SetPlay
{
    static float ThrowTime(float D, float Height, float Strength)
    {
        const float Pace = ClampF(14.1f + .024f * Strength, 14.5f, 16.8f);
        return (Height > 1.35f ? .39f : .15f) + D / Pace;
    }
}

void FSimMatchWorld::ReleaseThrow(FSimPlayer& P)
{
    // Select an actual outlet, with a short two-handed flight from above head height.
    auto Choice=ReadPlay(P,GetDifficultyParams(Config.DifficultyTier),ESetPieceType::ThrowIn);
    AI.Choices[P.Index] = Choice;
    RecordDecision(P.Index,Choice,EDecisionContext::Restart);
    int Target=-1;
    float Best=1e6f;
    for (const auto& A:Players)
    {
        if (A.Team!=P.Team || !A.Slot || A.Unavailable() || A.Index==P.Index) continue;
        const float Dist=(A.Pos-SetPieceSpot).Len2D();
        if (Dist<3.f || Dist>21.f) continue;
        const float Score=Dist-(A.Index==Choice.Receiver?25.f:0.f);
        if (Score<Best) { Target=A.Index; Best=Score; }
    }
    const bool Manual=QueuedOwner==P.Index;
    const Vec3 Aim=FacingAim(P,QueuedKick,.62f);
    const float Power=QueuedKick.ChargeRatio;
    if (Manual)
    {
        Target=HandTarget(P,Aim,Power,true);
        QueuedOwner=-1;
    }
    if (auto* Tr = DecisionTraces.MutableAt(DecisionTraces.HeadSerial); Tr && Tr->Serial == AI.DecisionSerial)
        Tr->ActualReceiver = Target;
    const float S=SetPieceSpot.Y<0?-1.f:1.f;
    Vec3 To = Target >= 0 ? Players[Target].Pos : Vec3(SetPieceSpot.X,SetPieceSpot.Y-S*7.f,0);
    if (Manual && Target<0) To=SetPieceSpot+Aim*(4.f+17.f*Power);
    Ball.Pos=HistoricalReplay()?Vec3(SetPieceSpot.X,S*(PitchHalfY-.2f),P.Profile.HeightM+.20f):
        RestartPose::AtTouchline(RestartPose::Frame(P)).Release.Ball;
    const bool Planned = !Manual && !HistoricalReplay() && Target >= 0 && Choice.Receiver == Target;
    if (Planned) To = Choice.Target;
    const float Height = Planned ? To.Z : HistoricalReplay() ? .55f : .23f;
    To.Z = 0;
    const float Range = (To - Ball.Pos).Len2D();
    const float Time = HistoricalReplay() ? .62f + .042f * Range :
        SetPlay::ThrowTime(Range, Height, P.Profile.Strength)*(Manual?1.24f-.41f*Power:1.f);
    Ball.Spin={1.3f*S,0,0};
    Vec3 Delivery = To + Vec3(0,0,Height) - Ball.Pos;
    if (!HistoricalReplay())
    {
        const Vec3 Axis = Delivery.Norm2D();
        const float Error = (.014f + .033f * ClampF((94.f-P.Profile.ShortPass) / 54.f, 0.f, 1.f)) * Range;
        Delivery += Vec3(-Axis.Y,Axis.X,0) * (Error * RandRange(-1.f,1.f));
        Delivery.Z += Error * RandRange(-.30f,.30f);
    }
    Ball.Vel = PlanFlight(Delivery, Ball.Spin, Time, Manual?10.f+7.5f*Power+.04f*P.Profile.Strength:19.f);
    Ball.LastTouchPlayerIdx=P.Index; Ball.LastTouchTeam=P.Team; Ball.OwnerIdx=-1;
    P.ContactBall=Ball.Pos; ++P.StrikeSerial; P.AnimTimer=.31f; P.TouchCooldown=.42f;
    P.AnimState=EActionAnim::KickPass;
    auto& Plan=AI.Team[P.Team];
    Plan.Directed=Manual;
    Plan.Passer=P.Index; Plan.Receiver=Target; Plan.Destination=To; Plan.Flight=Time; Plan.PassAge=0;
    if (RestartPose::Entered(Ball.Pos)) OnPassReleased(P,Ball.Vel,false,ESetPieceType::ThrowIn);
    else Ref.Throwing=P.Index;
}

// A correctly delivered throw can still fail to enter the field. Do not
// run the match clock, start a contest or increment attempts before entry.
void FSimMatchWorld::WaitForEntry(float Dt)
{
    auto& P=Players[Ref.Throwing];
    P.AnimTimer=std::max(0.f,P.AnimTimer-Dt);
    if (!P.AnimTimer) P.AnimState=EActionAnim::Idle;
    for (int I=0;I<2;++I)
    {
        const auto Before=Ball.LandingSerial;
        AdvanceBall(Ball,Dt*.5f,Water,LooseSnow,false,nullptr);
        if (RestartPose::Entered(Ball.Pos))
        {
            Ref.Throwing=-1;
            OnPassReleased(P,Ball.Vel,false,ESetPieceType::ThrowIn);
            ClockRunning=true;
            PlanTeams(0);
            return;
        }
        if (Ball.LandingSerial!=Before || Ball.Pos.Z<=BallRadius+.001f)
        {
            Ref.Throwing=-1;
            const auto Spot=SetPieceSpot;
            Laws::Incident F{Laws::Reason::ThrowNotIn,P.Index,-1,Spot};
            F.Step=WorldStepCounter;
            LogDecision(F,Laws::Call::Retake);
            AwardSetPiece(ESetPieceType::ThrowIn,P.Team,Spot,false,F.Why);
            ShowBanner("重新掷球","球入场前落地，由原队重掷",2.5f);
            return;
        }
    }
}

// Open play and restarts use exactly the same plant, contact and release.
void FSimMatchWorld::AdvanceStrike(FSimPlayer& P,float Dt)
{
    // Take the plant step towards the ball, distributing it over the wind-up.
    const Vec3 Forward = P.ExitVelocity.Norm2D();
    // Turn during the approach without sliding the plant point.
    const float Yaw = std::atan2(Forward.Y, Forward.X);
    const float Turn = WrapAngle(Yaw - P.FacingYawRad);
    P.FacingYawRad = WrapAngle(P.FacingYawRad + Turn / std::max(1, P.WindTicks - 2));
    const Vec3 Right(-Forward.Y,Forward.X,0);
    Vec3 Plant=Ball.Pos-Forward*.44f-Right*(P.Profile.LeftFoot?-.16f:.16f);
    Plant.Z=0;
    const Vec3 Delta=Plant-P.Pos;
    P.Vel=Delta*(1.f/std::max(P.WindTicks*Dt,Delta.Len2D()/5.5f));
    P.Pos+=P.Vel*Dt;
    if(P.WindTicks==1 && Ball.Pos.Z>BallRadius+.04f)
    {
        P.AnimTimer=.31f+Dt;
        return;
    }
    if (bIsPenaltyKick && Ref.FakeAfterPlant && P.WindTicks==1)
    {
        // A second swing is stopped at the apparent contact. Keep the
        // ball on the spot and let the referee show the decision.
        P.WindTicks=0;
        PenaltyStrikeFault(P);
        return;
    }
    if(--P.WindTicks==0)
    {
        if (Phase==EMatchPhase::SetPiece ||
            (Phase==EMatchPhase::KickOffWait && P.StrikeRestart==ESetPieceType::KickOff))
        {
            if (CheckRelease() || (bIsPenaltyKick && PenaltyStrikeFault(P))) return;
        }
        else if (Phase==EMatchPhase::LivePlay && CheckHighBoot(P)) return;
        P.ContactBall=Ball.Pos; P.Vel={};
        ReleaseAccuracy(P,P.ContactBall,P.ExitVelocity,P.ExitSpin);
        Ball.Vel=P.ExitVelocity; Ball.Spin=P.ExitSpin; Ball.OwnerIdx=-1;
        Ball.LastTouchPlayerIdx=P.Index; Ball.LastTouchTeam=P.Team;
        ++P.StrikeSerial;
        P.AnimTimer=.31f; P.TouchCooldown=.25f;
        if (P.StrikeType == 3)
            OnShotReleased(P, Ball.Vel, P.PenaltyStrike);
        else
            OnPassReleased(P, Ball.Vel, P.Clearance, P.StrikeRestart);
        P.StrikeRestart = ESetPieceType::None;
        P.Clearance = P.PenaltyStrike = false;
    }
}
