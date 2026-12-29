// Scale from the unfatigued match-day copy. Replacements and training
// overrides may change individual skills, never multiply last tick's value.
void FSimPlayer::ApplyFatigue()
{
    const float Lost=ClampF(1.f-Stamina*.01f,0.f,1.f);
    const auto& Role=Profile.Pos;
    const bool GK=Profile.bIsGK;
    const bool Back=!GK && (Role=="CB" || Role=="LB" || Role=="RB" || Role=="LWB" || Role=="RWB");
    const bool Front=!GK && (Role=="CF" || Role=="SS" || Role=="LWF" || Role=="RWF" || Role=="ST" || Role=="LW" || Role=="RW");
    const bool Mid=!GK && !Back && !Front;
    int I=0;
    auto Skill=[&](float& V,bool Primary=false)
    {
        if (!HasFresh || AppliedStats[I]!=V) FreshStats[I]=V;
        AppliedStats[I]=V=FreshStats[I]*(1.f-Lost*(Primary?.32f:.14f));
        ++I;
    };
    auto& S=Profile;
    Skill(S.Speed,Front); Skill(S.Burst,Front); Skill(S.StaminaStat); Skill(S.Strength,Back);
    Skill(S.Jumping,Back||GK); Skill(S.Heading,Front||Back); Skill(S.Balance); Skill(S.Positioning,Front);
    Skill(S.FootPower,Front); Skill(S.Agility,Front); Skill(S.Dribbling); Skill(S.BallControl,Mid);
    Skill(S.ShortPass,Mid); Skill(S.LongPass,Mid); Skill(S.ThroughPass,Mid); Skill(S.Crossing,Mid);
    Skill(S.Finishing,Front); Skill(S.ShotPower,Front); Skill(S.Tackling,Back); Skill(S.Interception,Back);
    Skill(S.DefAwareness,Back); Skill(S.DefEngagement,Back); Skill(S.Vision,Mid);
    Skill(S.GKAwareness,GK); Skill(S.GKCatching,GK); Skill(S.GKReflexes,GK); Skill(S.GKReach,GK); Skill(S.GKSaving,GK);
    Skill(S.FirstTouch,Mid); Skill(S.LongShot,Front); Skill(S.Marking,Back); Skill(S.Sliding,Back);
    HasFresh=true;
}

int FSimMatchWorld::ChargeTarget() const
{
    if (Phase==EMatchPhase::SetPiece || Phase==EMatchPhase::KickOffWait)
    {
        if (SetPieceTeam || SetPieceType==ESetPieceType::DroppedBall ||
            (RestartStage!=ERestartStage::Ready && RestartStage!=ERestartStage::None)) return -1;
        const int Taker=InputOwner();
        return Taker>=0 && Taker<11 && !Players[Taker].WindTicks && QueuedOwner<0 ? Taker : -1;
    }
    if (InputOwner()>=0 || Phase!=EMatchPhase::LivePlay ||
        (Ball.Pos.Z<.65f && Ball.Vel.Z<4.f)) return InputOwner();
    int I=HumanControlledIdx;
    if (HeaderInput.Owner>=0) I=HeaderInput.Owner;
    else if (AI.ManualLock<=0 && ActivePass.bActive && ActivePass.Team==0 && AI.Team[0].Receiver>0)
        I=AI.Team[0].Receiver;
    else if (!ControlsPlayer() && AI.Control.Claim[0].Player>0)
        I=AI.Control.Claim[0].Player;
    if (I<=0 || I>=11 || Players[I].Unavailable() || Players[I].Profile.bIsGK ||
        Players[I].AirLeapTimer>0.f || (Ball.LastTouchPlayerIdx==I && Players[I].TouchCooldown>0.f)) return -1;
    return I;
}

void FSimMatchWorld::ReadHeader(const FPlayerInputCmd& Cmd)
{
    auto& H=HeaderInput;
    if (H.Owner>=0 && H.Owner==Ball.OwnerIdx && !Cmd.bCharging && !Cmd.bSwitchPressed && Phase==EMatchPhase::LivePlay)
    {
        // A low delivery can arrive at the feet before the leap.
        QueuedKick=H.Cmd;
        QueuedOwner=H.Owner;
        QueuedTicks=24;
    }
    if (Cmd.bSwitchPressed || Phase!=EMatchPhase::LivePlay || Ball.OwnerIdx>=0 ||
        (H.Owner>=0 && (H.Source!=Ball.LastTouchPlayerIdx || H.Age>=180 || Players[H.Owner].Unavailable())))
    {
        H={}; return;
    }
    if (H.Owner>=0 && Ball.Pos.Z<.45f && Ball.Vel.Z<1.f) H={};
    const int I=ChargeTarget();
    if (I>0 && I<11 && (Cmd.Kick() || (Cmd.bCharging && Cmd.ChargingAction>=0)))
    {
        HumanControlledIdx=H.Owner=I;
        H.Source=Ball.LastTouchPlayerIdx;
        const auto Previous=H.Cmd;
        H.Cmd=Cmd;
        if (Cmd.MoveX*Cmd.MoveX+Cmd.MoveY*Cmd.MoveY<.01f)
        {
            H.Cmd.MoveX=Previous.MoveX;
            H.Cmd.MoveY=Previous.MoveY;
        }
        if (!Cmd.Kick())
        {
            H.Cmd.bPassPressed=Cmd.ChargingAction==0;
            H.Cmd.bThroughPressed=Cmd.ChargingAction==1;
            H.Cmd.bShootPressed=Cmd.ChargingAction==2;
            H.Cmd.bLobPressed=Cmd.ChargingAction==3;
        }
    }
    if (H.Owner>=0) ++H.Age;
}

void FSimMatchWorld::Forfeit()
{
    if (Phase==EMatchPhase::FullTime || Ref.Abandoned) return;
    Forfeited=true;
    HomeGoals=0; AwayGoals=3;
    Shootout={}; PendingShot={}; ActivePass={};
    DiscardBufferedInput();
    EventLog.push_back("弃赛 · 判负 0-3");
    Phase=EMatchPhase::FullTime;
}
