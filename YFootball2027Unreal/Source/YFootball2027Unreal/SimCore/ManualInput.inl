// A change of control cannot authorize an outstanding AI delivery. A
// released ball is already in play and is never recalled.
void FSimMatchWorld::TakeOverPossession()
{
    const int I=Ball.OwnerIdx;
    if (I<0 || I>=11) return;
    auto& P=Players[I];
    if (P.Distribution.Holding() && P.Distribution.ManualPower<0)
    {
        Ball.Pos=P.ContactBall=P.Distribution.Chest;
        P.Distribution={};
        P.HoldTime=.1f;
        Ball.Vel=Ball.Spin={};
    }
    if (!P.WindTicks || P.ManualStrike) return;
    P.WindTicks=P.WindLength=P.StrikeType=0;
    P.AnimTimer=0; P.AnimState=EActionAnim::Idle;
    P.PendingStrike={}; P.Vel={};
    P.Clearance=P.WideCross=P.PenaltyStrike=false;
    P.StrikeRestart=ESetPieceType::None;
    Ref.Aimed=Ref.FakeAfterPlant=false;
    AI.Choices[I]={};
    AI.ShapeIn=0;
}

// Runs on the 60 Hz simulation clock. The coach preference never changes
// during an override, so the team's tactical plan survives a short intervention.
void FSimMatchWorld::ReadControls(const FPlayerInputCmd& Cmd)
{
    const bool Moving=Cmd.MoveX*Cmd.MoveX+Cmd.MoveY*Cmd.MoveY>.01f;
    const bool Input=Moving || Cmd.Kick() || Cmd.bCharging || Cmd.bSwitchPressed ||
        Cmd.bSkillPressed || Cmd.bTacklePressed || Cmd.bSprint;
    if (Input)
    {
        if (!ControlsPlayer())
        {
            AI.ManualLock=0;
            TakeOverPossession();
            // A new intervention starts from the current play, never the
            // last defender selected on a previous intervention.
            if (Ball.OwnerIdx<0 && ActivePass.bActive && ActivePass.Team==0 && AI.Team[0].Receiver>=0)
                HumanControlledIdx=AI.Team[0].Receiver;
        }
        OverrideTicks=8;
    }
    else if (OverrideTicks>0 && !--OverrideTicks && !Config.bHumanControlsHome)
    {
        AI.ShapeIn=0;
        MoveTicks=0;
        if (HumanControlledIdx>=0 && HumanControlledIdx<11 && !Players[HumanControlledIdx].WindTicks)
        {
            Players[HumanControlledIdx].DecisionTimer=0;
            AI.Choices[HumanControlledIdx]={};
        }
    }
    ReadHeader(Cmd);
    // Bind releases to one taker. An input while cushioning a hard pass
    // may wait briefly, but must never be inherited by the next owner.
    if (QueuedOwner!=InputOwner() || (QueuedTicks>0 && !--QueuedTicks)) QueuedOwner=-1;
    if (InputOwner()<0 || InputOwner()>=11 || !Cmd.Kick() || (bIsPenaltyKick && !Cmd.bShootPressed)) return;
    if (Phase!=EMatchPhase::LivePlay &&
        ((RestartStage!=ERestartStage::None && RestartStage!=ERestartStage::Ready) ||
         SetPieceTeam!=0 || QueuedOwner>=0)) return;
    const auto& P=Players[InputOwner()];
    if (P.WindTicks || P.Distribution.Holding() || P.Unavailable()) return;
    if (Phase==EMatchPhase::LivePlay || Phase==EMatchPhase::SetPiece || Phase==EMatchPhase::KickOffWait)
    {
        QueuedOwner=P.Index;
        QueuedKick=Cmd;
        QueuedTicks=Phase!=EMatchPhase::LivePlay?240:P.Profile.bIsGK?105:14;
    }
}

static Vec3 FacingAim(const FSimPlayer& P,const FPlayerInputCmd& Cmd,float Allowance=.24f)
{
    float Yaw=P.FacingYawRad;
    if (Cmd.MoveX*Cmd.MoveX+Cmd.MoveY*Cmd.MoveY>.0225f)
        Yaw+=ClampF(WrapAngle(std::atan2(Cmd.MoveY,Cmd.MoveX)-Yaw),-Allowance,Allowance);
    return {std::cos(Yaw),std::sin(Yaw),0};
}

int FSimMatchWorld::HandTarget(const FSimPlayer& P,const Vec3& Aim,float Power,bool Touchline) const
{
    const float Max=Touchline?21.f:27.f;
    const float Reach=ClampF((.8f+.003f*P.Profile.Strength)*Power,0.f,1.f);
    const float Wanted=LerpF(Touchline?4.f:7.f,Max,Reach);
    float Best=1e6f;
    int Result=-1;
    for (const auto& Mate:Players)
    {
        if (Mate.Team!=P.Team || !Mate.Slot || Mate.Index==P.Index || Mate.Unavailable()) continue;
        const Vec3 Lane=Mate.Pos-P.Pos;
        const float D=Lane.Len2D(), Dot=Vec3::Dot2D(Aim,Lane.Norm2D());
        if (D<(Touchline?3.f:6.5f) || D>Max || Dot<.60f) continue;
        const float Score=std::fabs(D-Wanted)+28.f*(1.f-Dot);
        if (Score<Best) {Best=Score; Result=Mate.Index;}
    }
    return Result;
}
