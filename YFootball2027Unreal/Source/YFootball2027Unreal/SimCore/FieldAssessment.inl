// Only a real stoppage for an assessment or a delayed restart starts
// this protocol. No injury roll, medical diagnosis or season-side sanction.
int FSimMatchWorld::PenaltyCandidate(int Team) const
{
    int Best=Team*11;
    float Score=-1e9f;
    for (int I=Team*11+1;I<Team*11+11;++I)
    {
        const auto& P=Players[I];
        if (P.Unavailable()) continue;
        const auto& A=P.Profile;
        const float Value=A.Finishing+.25f*A.ShotPower+(A.bHasPenaltySpec?18.f:0.f);
        if (Value>Score) { Best=I; Score=Value; }
    }
    return Best;
}

void FSimMatchWorld::RequestAssessment(int Index,bool Exempt)
{
    if (Index<0 || Index>=22 || RestartStage!=ERestartStage::Reaction ||
        Ref.Abandoned || Shootout.Started || HistoricalReplay()) return;
    auto& P=Players[Index];
    if (P.Unavailable() || P.Care.Checking()) return;
    P.Care.Stage=FFieldAssessment::EStage::Check;
    P.Care.Stay=Exempt || P.Profile.bIsGK;
    P.Vel={};
    ++TeamStats[P.Team].Assessments;
    // Two players checked together share a single elapsed interval. The
    // ordinary post-whistle reaction and any cards retain their own timing.
    if (!AssessmentTicks)
    {
        AssessmentTicks=96;
        RestartTicks+=AssessmentTicks;
        PhaseTimer=RestartTicks*SimFixedDt;
    }
    RecordTimelineEvent("ASSESS",P.Team,P.Profile.Id,P.Profile.Name,-1,"",0,"",55,
        P.Profile.Name+" 碰撞后接受场内评估");
}

void FSimMatchWorld::AssessChallenge(const Laws::Incident& F)
{
    using R=Laws::Reason;
    if (F.Victim<0 || F.Victim>=22 || F.Offender<0 || F.Offender>=22 ||
        WorldStepCounter-F.Step>120 || (F.Why!=R::Trip && F.Why!=R::Slide &&
        F.Why!=R::Charge && F.Why!=R::Late && F.Why!=R::Blocking &&
        F.Why!=R::HighKick && F.Why!=R::KeeperChallenge && F.Why!=R::KeeperRush)) return;
    const auto& V=Players[F.Victim];
    const auto& Q=Players[F.Offender];
    // High normal closing speed and mass imbalance make the contact
    // appreciably harder for the receiver. A mere card is not a trigger.
    const float Load=F.Closing*std::max(40.f,Q.Profile.WeightKg)/
        std::max(80.f,Q.Profile.WeightKg+V.Profile.WeightKg);
    if (!F.Serious && (Load<4.1f || F.Closing<7.2f)) return;
    if (F.Why==R::HighKick && !F.Serious) return;
    RequestAssessment(F.Victim,Laws::Sanction(F,false)!=Laws::Card::None);
}

void FSimMatchWorld::CheckImpact(const FSimPlayer& A,const FSimPlayer& B,float Closing)
{
    // An unusually hard, simultaneous challenge for a loose ball. Do not
    // turn an ongoing advantage, a shot, a flag or a foul into a dropped ball.
    if (Phase!=EMatchPhase::LivePlay || HistoricalReplay() || Shootout.Started ||
        Closing<=10.6f || Ref.Advantage() || Ref.DelayedFlag || PendingShot.bActive ||
        Ref.ContactTeam>=0 || Ball.OwnerIdx>=0 || Ref.Throwing>=0 || Ref.Penalty.NeedsRuling() ||
        A.BraceTime>0 || B.BraceTime>0 || A.StunTimer>0 || B.StunTimer>0 ||
        A.WindTicks || B.WindTicks || A.Unavailable() || B.Unavailable() ||
        A.AnimState==EActionAnim::SlideTackle || B.AnimState==EActionAnim::SlideTackle ||
        std::fabs(Ball.Pos.X)>PitchHalfX || std::fabs(Ball.Pos.Y)>PitchHalfY ||
        Ball.Pos.Z>2.f || (Ball.Pos-A.Pos).Len2D()>1.48f || (Ball.Pos-B.Pos).Len2D()>1.48f) return;
    const auto Axis=(B.Pos-A.Pos).Norm2D();
    if (Vec3::Dot2D(A.Vel,Axis)<4.4f || Vec3::Dot2D(B.Vel,Axis)>-4.4f) return;
    Vec3 Spot=Ball.Pos;
    Spot.Z=BallRadius;
    const bool Box=Laws::Box(Spot,1.f,BallRadius) || Laws::Box(Spot,-1.f,BallRadius);
    int Award=Box?(Spot.X*HomeAttackDir>0?1:0):PossessionBeforeContact(*this,Spot,Ball.Vel);
    if (Award<0 || Award>1) return;
    AwardSetPiece(ESetPieceType::DroppedBall,Award,Spot,false,Laws::Reason::Assessment);
    if (Ref.Abandoned || Ref.LastReason!=Laws::Reason::Assessment) return;
    LogDecision({Laws::Reason::Assessment,-1,-1,Spot},Laws::Call::Stop);
    ++TeamStats[Award].Drops;
    RecordTimelineEvent("DROP",Award,-1,"",-1,"",0,"",55,"双方争球相撞，暂停评估后坠球");
    const bool Together=A.Profile.bIsGK || B.Profile.bIsGK || A.Team==B.Team;
    RequestAssessment(A.Index,Together);
    RequestAssessment(B.Index,Together);
    if (!Together)
    {
        Players[A.Index].Care.CounterpartStat=B.StatIdx;
        Players[B.Index].Care.CounterpartStat=A.StatIdx;
    }
    ShowBanner("裁判暂停比赛","检查碰撞双方 · 坠球恢复",3.8f);
}

void FSimMatchWorld::CancelAssessment(FSimPlayer& P)
{
    if (P.Care.Outside())
    {
        --AtLineCount;
        if (P.StatIdx>=0 && P.StatIdx<int(PlayerStats.size()))
            PlayerStats[P.StatIdx].bAwaitingPermission=false;
    }
    P.Care={};
}

// Substitutions and replacement of a dismissed keeper precede this decision.
// The player who will actually take a penalty can remain on the pitch.
void FSimMatchWorld::ExitForAssessment()
{
    const int Kicker=bIsPenaltyKick?PenaltyCandidate(SetPieceTeam):-1;
    for (auto& P:Players)
    {
        // When opponents were assessed together, substitution of one at
        // this stoppage releases the other from the same absence.
        const int Partner=P.Care.CounterpartStat;
        if (Partner>=0 && Partner<int(PlayerStats.size()) && PlayerStats[Partner].SubOutMinute>=0)
        {
            if (P.Care.Outside()) AllowReturn(P,false,true);
            else CancelAssessment(P);
            continue;
        }
        if (!P.Care.Checking()) continue;
        if (P.bSentOff || P.Profile.bIsGK || P.Care.Stay || P.Index==Kicker)
        {
            CancelAssessment(P);
            continue;
        }
        P.Care.Stage=FFieldAssessment::EStage::AtLine;
        P.Care.TicksLeft=TicksPerMinute();
        P.Care.Entry={float(P.Team?1:-1)*(3.6f+.42f*P.Slot),PitchHalfY+.56f,0};
        P.Pos=P.Care.Entry;
        P.Vel={};
        P.AnimState=EActionAnim::Idle;
        P.FacingYawRad=-PI_F*.5f;
        P.Relaxed=0;
        P.WhistleRole=EWhistleRole::None;
        P.InRestartWall=P.bInCornerBoxReady=false;
        ++AtLineCount;
        ++TeamStats[P.Team].TemporaryExits;
        if (P.StatIdx>=0 && P.StatIdx<int(PlayerStats.size()))
            PlayerStats[P.StatIdx].bAwaitingPermission=true;
        RecordTimelineEvent("TREATMENT",P.Team,P.Profile.Id,P.Profile.Name,-1,"",0,"",48,
            P.Profile.Name+" 到场边评估，复赛一分钟后可申请回场");
        if (HumanControlledIdx==P.Index)
            for (int I=10;I>=0;--I)
                if (!Players[I].Unavailable()) { HumanControlledIdx=I; break; }
    }
    AssessmentTicks=0;
    AI.ShapeIn=0;
}

void FSimMatchWorld::AllowReturn(FSimPlayer& P,bool AtBreak,bool PairedSub)
{
    if (!AtBreak && !PairedSub)
    {
        // Walk across the line from the actual waiting point. No teleport
        // into a duel, the defensive line or a goal-scoring position.
        P.Pos=P.Care.Entry;
        P.Pos.Y=PitchHalfY;
        P.FacingYawRad=-PI_F*.5f;
        P.Vel={0,-1.4f,0};
        P.TouchCooldown=.30f;
        P.DecisionTimer=P.StunTimer=P.BraceTime=P.HoldTime=P.RecoverTime=0;
        P.CachedAITarget=P.Pos;
        AI.ShapeIn=0;
        Ref.Crew[0].Show(Laws::Signal::Beckon,42,P.Pos);
    }
    ++TeamStats[P.Team].ClearedReturns;
    CancelAssessment(P);
    RecordTimelineEvent("REENTER",P.Team,P.Profile.Id,P.Profile.Name,-1,"",0,"",42,
        P.Profile.Name+(PairedSub?" 另一名受检对手被换下，获准一同回场":
            AtBreak?" 休息后恢复出场":" 获主裁许可，从边线回场"));
}

void FSimMatchWorld::CheckPermission(bool AtBreak)
{
    const bool Live=Phase==EMatchPhase::LivePlay && RestartStage==ERestartStage::None;
    for (auto& P:Players)
    {
        if (AtBreak && P.Care.Checking()) { CancelAssessment(P); continue; }
        if (!P.Care.Outside()) continue;
        if (P.bSentOff) { CancelAssessment(P); continue; }
        if (AtBreak) { AllowReturn(P,true); continue; }
        if (!P.Care.Restarted && !Live) continue;
        P.Care.Restarted=true;
        if (P.Care.TicksLeft>0) --P.Care.TicksLeft;
        if (P.Care.TicksLeft || !Live || Ref.DelayedFlag || Ref.Advantage() ||
            Ref.Crew[0].Hold>0 || (Ball.Pos-P.Care.Entry).Len2D()<7.f) continue;
        bool Clear=true;
        for (const auto& Q:Players)
            if (!Q.Unavailable() && (Q.Pos-P.Care.Entry).Len2D()<1.7f) { Clear=false; break; }
        if (Clear) AllowReturn(P,false);
    }
}
