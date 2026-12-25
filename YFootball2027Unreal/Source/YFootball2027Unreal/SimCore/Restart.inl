// Whistle first. Leave the ball and the players where the decision happened.
// Placement, selection of the new taker and roster changes are one cut.
void FSimMatchWorld::AwardSetPiece(ESetPieceType Type,int Team,const Vec3& Spot,bool Penalty)
{
    // Preserve the state of an attack before clearing tactical history.
    const float X=Spot.X*(Team ? -HomeAttackDir : HomeAttackDir);
    ProtectedRestart=Penalty || Type==ESetPieceType::CornerKick ||
        ((Type==ESetPieceType::ThrowIn || Type==ESetPieceType::FreeKick) &&
         (X>=PitchHalfX/3.f || IsBreakaway(Team)));
    ResetPlay();
    Phase = EMatchPhase::SetPiece;
    SetPieceType = Type;
    SetPieceTeam = Team;
    SetPieceSpot = Spot;
    bIsPenaltyKick = Penalty;
    Ball.OwnerIdx = -1;
    StartReaction();
}

void FSimMatchWorld::StartReaction()
{
    DeadTicks = SubDelay = 0;
    WaitingPenalty = false;
    RestartStage = ERestartStage::Reaction;
    RestartTicks = 150;
    PhaseTimer = 2.5f;
    // Routine retrieval is part of play. Only time beyond this allowance
    // is returned. Sanctions, goals and substitutions occupy the same clock.
    AllowanceTicks = SetPieceType==ESetPieceType::KickOff ? 0 : bIsPenaltyKick ? 45 :
        SetPieceType==ESetPieceType::FreeKick ? 120 :
        SetPieceType==ESetPieceType::CornerKick ? 165 : 192;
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
            // A dead ball can coast but may not score, change possession or trigger a second whistle.
            Ball.Vel=Ball.Vel*std::exp(-3.8f*Dt);
            Ball.Vel.Z-=GravityZ*Dt;
            Ball.Pos+=Ball.Vel*Dt;
            if (Ball.Pos.Z<BallRadius) { Ball.Pos.Z=BallRadius; Ball.Vel.Z=0; }
            Ball.Spin=Ball.Spin*std::exp(-3.8f*Dt);
            const float Age = RestartStage==Stage::Reaction ? (151-RestartTicks)*Dt : 2.5f;
            for (auto& P:Players)
            {
                if (P.bSentOff) continue;
                const float U=ClampF((Age-.05f*(P.Index%5))/.62f,0.f,1.f);
                P.Relaxed=U*(.48f+.12f*((P.Index*7)%5));
                const float Speed=P.Index%5==0?.06f:.72f+.11f*(P.Index%6);
                const float Heading=P.FacingYawRad;
                const Vec3 Walk(std::cos(Heading)*Speed,std::sin(Heading)*Speed,0);
                P.Vel+=(Walk-P.Vel)*(1.f-std::exp(-5.2f*U*Dt));
                P.Pos+=P.Vel*Dt;
                P.Pos.X=ClampF(P.Pos.X,-PitchHalfX-1.3f,PitchHalfX+1.3f);
                P.Pos.Y=ClampF(P.Pos.Y,-PitchHalfY-1.3f,PitchHalfY+1.3f);
                P.Pos.Z=std::max(0.f,P.Pos.Z-Dt*3.2f);
                P.AirLeapTimer=0;
                P.StridePhase+=P.Vel.Len2D()*Dt*2.25f;
                P.AnimState=P.Vel.Len2D()>.35f?EActionAnim::Jog:EActionAnim::Idle;
            }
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
        const int Subs=ApplyPendingHomeSubs();
        if (Celebration) SetupKickOff(SetPieceTeam);
        else SetupSetPiece(SetPieceType,SetPieceTeam,SetPieceSpot,bIsPenaltyKick);
        ++RestartSerial;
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
    const int WallCount=(SetPieceSpot-Goal).Len2D()<=34.f?4:2;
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
        P.StunTimer=P.AnimTimer=P.Relaxed=P.TouchCooldown=P.TackleCooldown=P.ImpactLoad=0;
        P.InRestartWall=false;
        if (P.Index==Taker || P.bSentOff) continue;
        const bool Def=P.Team!=SetPieceTeam;
        const float Dir=Def?-D:D;
        const int I=P.Slot ? N[Def]++ : -1;
        if (Corner) continue; // Shared attacking / zonal + individual defending slots.
        if (P.Slot==0)
        {
            P.Pos={-Dir*(Def && bIsPenaltyKick?PitchHalfX:Def && !Throw?51.3f:48.f),0,0};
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
            const float X=Def?-5.f-P.AnchorNormX*82.f:-17.f+P.AnchorNormX*85.f;
            P.Pos={D*X,Dir*P.AnchorNormY*66.f,0};
        }
        else if (Throw)
        {
            if (I<3)
            {
                const float Toward=SetPieceSpot.X>0?-1.f:1.f;
                const float Along=I==0?6.f:I==1?12.f:3.f;
                P.Pos={SetPieceSpot.X+Toward*(Along+(Def?1.45f:0.f)),
                       S*(PitchHalfY-(I==0?3.8f:I==1?8.4f:13.f)-(Def?1.5f:0.f)),0};
            }
            else
                P.Pos={SetPieceSpot.X*.58f+Dir*(P.AnchorNormX*69.f-7.f),Dir*P.AnchorNormY*52.f+S*6.f,0};
        }
        else if (Def && I<WallCount)
        {
            P.InRestartWall=true;
            P.Pos=SetPieceSpot+F*9.55f+R*((I-.5f*(WallCount-1))*.76f);
        }
        else
        {
            P.Pos={SetPieceSpot.X*.61f+Dir*(P.AnchorNormX*74.f-10.f),Dir*P.AnchorNormY*60.f+SetPieceSpot.Y*.22f,0};
        }
        P.Pos.Z=0;
    }
    // Resolve coincident marks and sideline clamping without moving the taker,
    // the keeper on his line, or a legal wall. Red cards leave an empty slot.
    std::array<Vec3,22> Placed{};
    int Count=0;
    Placed[Count++]=K.Pos;
    for (int Priority=0;Priority<3;++Priority) for (auto& P:Players)
    {
        if (P.Index==Taker || P.bSentOff || (P.InRestartWall?0:P.Slot?2:1)!=Priority) continue;
        const bool Def=P.Team!=SetPieceTeam;
        const float Space=P.InRestartWall?.71f:SetPieceType==Kind::FreeKick?1.18f:.9f;
        const auto Legal=[&](const Vec3& V)
        {
            if (Def && Throw && (V-SetPieceSpot).Len2D()<2.1f) return false;
            if (Def && Corner && (V-Vec3(D*PitchHalfX,S*PitchHalfY,0)).Len2D()<10.16f) return false;
            if (Def && GoalKick && V.X*D< -35.6f && std::fabs(V.Y)<20.5f) return false;
            if (bIsPenaltyKick && P.Slot && (V.X*D>35.5f || (V-SetPieceSpot).Len2D()<9.4f)) return false;
            if (!bIsPenaltyKick && SetPieceType==Kind::FreeKick && Def && (V-SetPieceSpot).Len2D()<9.2f)
                return !P.Slot && std::fabs(V.Y)<GoalHalfY && D*V.X>=PitchHalfX-.01f;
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
                Candidate.X=ClampF(Candidate.X,-PitchHalfX+.35f,PitchHalfX-.35f);
                Candidate.Y=ClampF(Candidate.Y,-PitchHalfY+.35f,PitchHalfY-.35f);
                Candidate.Z=0;
                if (Legal(Candidate)) { P.Pos=Candidate; break; }
            }
        }
        Placed[Count++]=P.Pos;
        P.FacingYawRad=std::atan2(SetPieceSpot.Y-P.Pos.Y,SetPieceSpot.X-P.Pos.X);
    }
}

void FSimMatchWorld::StepRunUp(FSimPlayer& K,float Dt)
{
    if (SetPieceType==ESetPieceType::ThrowIn) return; // Hands follow the throw clip.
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
    }
    Phase=EMatchPhase::LivePlay;
    RestartStage=ERestartStage::None;
    SetPieceType=ESetPieceType::None;
    ClockRunning=true;
    PlanTeams(0);
}

static Vec3 PlanFlight(Vec3 Delta,Vec3 Spin,float Seconds,float Limit);

void FSimMatchWorld::ReleaseThrow(FSimPlayer& P)
{
    // Select an actual outlet, with a short two-handed flight from above head height.
    auto Choice=ReadPlay(P,GetDifficultyParams(Config.DifficultyTier),ESetPieceType::ThrowIn);
    RecordDecision(P.Index,Choice,EDecisionContext::Restart);
    int Target=-1;
    float Best=1e6f;
    for (const auto& A:Players)
    {
        if (A.Team!=P.Team || !A.Slot || A.bSentOff || A.Index==P.Index) continue;
        const float Dist=(A.Pos-SetPieceSpot).Len2D();
        if (Dist<3.f || Dist>21.f) continue;
        const float Score=Dist-(A.Index==Choice.Receiver?25.f:0.f);
        if (Score<Best) { Target=A.Index; Best=Score; }
    }
    const float S=SetPieceSpot.Y<0?-1.f:1.f;
    const Vec3 To=Target>=0?Players[Target].Pos:Vec3(SetPieceSpot.X,SetPieceSpot.Y-S*7.f,0);
    Ball.Pos={SetPieceSpot.X,S*(PitchHalfY-.2f),P.Profile.HeightM+.20f};
    const float Time=.62f+.042f*(To-Ball.Pos).Len2D();
    Ball.Spin={1.3f*S,0,0};
    Ball.Vel=PlanFlight(To+Vec3(0,0,.55f)-Ball.Pos,Ball.Spin,Time,19.f);
    Ball.LastTouchPlayerIdx=P.Index; Ball.LastTouchTeam=P.Team; Ball.OwnerIdx=-1;
    P.ContactBall=Ball.Pos; ++P.StrikeSerial; P.AnimTimer=.31f; P.TouchCooldown=.42f;
    P.AnimState=EActionAnim::KickPass;
    auto& Plan=AI.Team[P.Team];
    Plan.Passer=P.Index; Plan.Receiver=Target; Plan.Destination=To; Plan.Flight=Time; Plan.PassAge=0;
    OnPassReleased(P,Ball.Vel,false,ESetPieceType::ThrowIn);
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
    if(--P.WindTicks==0)
    {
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
