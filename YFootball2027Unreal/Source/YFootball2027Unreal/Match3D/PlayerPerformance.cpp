#include "PlayerPerformance.h"

void FPlayerPresentation::Observe(const YSim::FSimMatchWorld& W,int32 I,float Dt,const FVector& Display)
{
    if(I<0 || I>=int32(W.Players.size()))return;
    const auto& P=W.Players[I];
    using PhaseType=YSim::EMatchPhase;
    const YSim::Vec3 Prior(float(Display.X*.01),float(Display.Y*.01),float(Display.Z*.01));
    Air.Observe(W,P,Dt,Display.IsNearlyZero()?nullptr:&Prior);
    Receipt.Observe(W,P,Dt);
    Corner.Observe(W,P,Dt);
    Jostle.Read(W,P,Dt);
    const bool Entering=!Observed || Phase!=W.Phase;
    const int32 LastOwner=Owner;
    PhaseAge=Entering?0:PhaseAge+Dt;
    Observed=true;
    Phase=W.Phase;
    Owner=W.Ball.OwnerIdx;
    KeeperIncoming=P.Profile.bIsGK && Owner<0 && W.Ball.LastTouchTeam!=P.Team;
    Deflection=P.Profile.bIsGK && W.Ball.LastTouchPlayerIdx==I &&
        W.Ball.OwnerIdx<0 && W.Phase==PhaseType::LivePlay && !W.GoalNet.End;
    Time=W.MatchMinutes;
    Remaining=W.PhaseTimer;
    Defending=Owner>=0 && Owner<int32(W.Players.size()) && W.Players[Owner].Team!=P.Team;
    TeamOnBall=Owner>=0 && !Defending;
    InBox=P.bInCornerBoxReady;
    Water=W.Water; Snow=W.LooseSnow;
    BallVelocity=FVector(W.Ball.Vel.X,W.Ball.Vel.Y,W.Ball.Vel.Z);
    Pressure=100.f;
    if(Owner==I || P.BraceTime>0){
        for(const auto& D:W.Players)if(D.Team!=P.Team && !D.bSentOff)
            Pressure=FMath::Min(Pressure,(D.Pos-P.Pos).Len2D());
    }
    // Sample the height before the simulation has settled a receipt to the ground.
    if(Owner==I && LastOwner!=I){
        IncomingHeight=FMath::Max(LastBallZ,W.Ball.Pos.Z);
        IncomingVZ=IncomingVelocity.Z;
    }
    LastBallZ=(P.Pos-W.Ball.Pos).Len2D()<2.8f?W.Ball.Pos.Z:0.f;
    IncomingVelocity=BallVelocity;
    Scorer=W.Ball.LastTouchPlayerIdx;
    if(Phase!=PhaseType::GoalScored)GoalPair.Active=false;
    if(Phase==PhaseType::GoalScored){
        if(Entering){
            GoalPair.Plan(W,I);
            if(GoalPair.Active){
                const auto& Takes=FPlayerMotionBank::Get();
                if(!Takes.Find(TEXT("CheerHug")) || !Takes.Find(TEXT("CheerHug_2")) ||
                   !Takes.Find(TEXT("CheerRun")) || !Takes.Find(TEXT("StrideWalk0")))GoalPair.Active=false;
            }
        }
        if(GoalPair.Scorer>=0)Scorer=GoalPair.Scorer;
        if(GoalPair.Active){
            const auto& Takes=FPlayerMotionBank::Get();
            const float PairSample=FMath::Max(0.f,(PhaseAge-GoalPair.Delay-GoalPair.TravelTime)*60.f);
            const FVector Other=Takes.At(*Takes.Find(TEXT("CheerHug_2")),PairSample).Root;
            GoalPair.Advance(PhaseAge,float(Other.X),float(Other.Y));
        }
        const bool HomeScored=W.SetPieceTeam==1;
        ScoringSide=HomeScored==(P.Team==0);
        WinningGoal=Time>80 && FMath::Abs(W.HomeGoals-W.AwayGoals)==1;
        if(Entering){
            GoalCount=W.HomeGoals+W.AwayGoals;
            const int Seed=(I*47+GoalCount*53+P.Slot*19)%113;
            GoalDelay=(Scorer==I?.025f:.08f+float(Seed%23)*.018f);
            static const FName Finish[]={TEXT("CheerFist"),TEXT("CheerSky"),TEXT("CheerHeart"),
                TEXT("CheerLift"),TEXT("CheerEar"),TEXT("CheerKiss"),TEXT("CheerSpin"),TEXT("CheerSweep")};
            static const FName Friends[]={TEXT("CheerLift"),TEXT("CheerFist"),TEXT("CheerSweep"),
                TEXT("CheerSky"),TEXT("Celebrate"),TEXT("CheerHeart")};
            GoalGesture=Scorer==I?(WinningGoal?FName(TEXT("CheerSpin")):Finish[Seed%UE_ARRAY_COUNT(Finish)]):
                Friends[Seed%UE_ARRAY_COUNT(Friends)];
        }
    }
    using RT=YSim::ESetPieceType;
    if (W.Reacting()){
        Restart=RT::None; RecentRestart=0; InWall=Penalty=false;
    }else if(Phase==PhaseType::SetPiece || Phase==PhaseType::KickOffWait){
        Restart=W.SetPieceType;
        Penalty=W.bIsPenaltyKick;
        RunningThrow=P.Profile.Strength>77.f && Restart==RT::ThrowIn;
        WallReact=false;WallGesture=NAME_None;

        LeftCorner=(W.SetPieceSpot.Y<0);
        RecentRestart=(Owner==I || (Restart==RT::KickOff && W.SetPieceTeam==P.Team && P.Slot==9))?.62f:0.f;
        RestartTime=0;
        InWall=P.InRestartWall;
    }else{
        RestartTime+=Dt;
        RecentRestart=FMath::Max(0.f,RecentRestart-Dt);
        if(InWall && !WallReact && BallVelocity.Size2D()>2.){
            const FVector Delta(P.Pos.X-W.Ball.Pos.X,P.Pos.Y-W.Ball.Pos.Y,0);
            const double ETA=FVector::DotProduct(Delta,BallVelocity)/BallVelocity.SizeSquared2D();
            const FVector Difference=Delta-BallVelocity*ETA;
            const double Height=W.Ball.Pos.Z+BallVelocity.Z*ETA-4.905*ETA*ETA;
            WallGesture=Difference.Size2D()<.52 && ETA>0 && ETA<.62 ?
                (Height>1.6?TEXT("WallJump"):Height>.7?TEXT("WallHit"):TEXT("WallCharge")):
                (P.Index%2?TEXT("WallBreak"):TEXT("WallDuck"));
            WallReact=true;
        }
        if(RestartTime>1.f)InWall=false;
    }
}

void FPlayerPresentation::StartCue(FName Name,bool Mirror,float Rate,float Start)
{
    Cue=Name;
    CueFrame=FMath::Max(Start,0.f);
    CueMirror=Mirror;
    CueRate=FMath::Clamp(Rate,.25f,2.f);
}

bool FPlayerPresentation::Apply(TArray<FTransform>& B,float Override) const
{
    if(!Clip)return false;
    auto Pose=FPlayerMotionBank::Get().At(*Clip,Override>=0?Override:Frame,Mirrored);
    return Binding.Apply(Pose,B,KeepYaw,Weight,UpperOnly,IsStride && Override<0 ? &Strides:nullptr);
}

void FPlayerPresentation::Choose(const YSim::FSimPlayer& P,const FVector& Ball,const FTransform& Body,
    bool Keeper,bool Carry,bool Strike,bool Hit,float Cycle,float Brake,float Cut,
    float ContactAge,float RecoveryLoad,float PreviousTap,float Dt,float Recovery,int32 Section)
{
    using Action=YSim::EActionAnim;
    using RT=YSim::ESetPieceType;
    using State=YSim::EMatchPhase;
    const auto& Bank=FPlayerMotionBank::Get();
    PreviousName=MotionName;
    WasStride=IsStride;IsStride=false;
    PreviousMirror=Mirrored;
    MotionName=NAME_None;
    Clip=nullptr;UpperOnly=KeepYaw=Mirrored=Throwing=OnCue=false;Grounded=true;Weight=1.f;
    Rising=Trapping=false;RunIn=0;
    Clock+=Dt;
    const float Speed=P.Vel.Len2D();
    const bool Left=P.Profile.LeftFoot;
    const int32 Role=P.Profile.RoleCode;
    const FVector LocalBall=Body.InverseTransformPosition(Ball);
    const FVector LocalRun=Body.InverseTransformVectorNoScale(FVector(P.Vel.X,P.Vel.Y,0.f));
    const float BallDist=LocalBall.Size2D()*.01f;
    const float Side=LocalBall.Y;
    if(Keeper)Stop.Observe(P,Carry,Dt,{float(Ball.X*.01),float(Ball.Y*.01),float(Ball.Z*.01)},Deflection,{float(BallVelocity.X),float(BallVelocity.Y),float(BallVelocity.Z)});
    if(Keeper)Gather.Observe(P,float(Ball.Z*.01),BallDist,Dt,Carry,Section==4,
        !Observed || Phase==State::LivePlay,
        (!Observed || KeeperIncoming) && !Air.Active && LocalBall.X>20.f && FMath::Abs(Side)<58.f);
    const bool Touched=Carry && P.NextTap>PreviousTap+.025f;
    TouchAge=Touched?0.f:TouchAge+Dt;
    const float TravelYaw=Body.Rotator().Yaw;
    const float YawDelta=HasFacing?FMath::FindDeltaAngleDegrees(LastFacing,TravelYaw):0.f;
    if(Speed<.72f && LastSpeed<.72f && FMath::Abs(YawDelta)>Dt*98.f && PivotAge>.42f){
        Pivot=YawDelta<0?-1.f:1.f;
        PivotAge=0.f;
    }
    if(Speed>.76f && LastSpeed<=.76f && (Speed-LastSpeed)>Dt*2.4f)LaunchAge=0;
    if(Speed<.38f)LaunchAge=10;
    if(Speed>1.4f)PivotAge=10;
    LastSpeed=Speed;LastFacing=TravelYaw;HasFacing=true;
    LaunchAge+=Dt;PivotAge+=Dt;
    Flinch=FMath::Max(RecoveryLoad,FMath::Max(0.f,Flinch-Dt*2.9f));
    const float OldFatigue=Fatigue;
    Fatigue=FMath::FInterpTo(OldFatigue,1.f-FMath::SmoothStep(23.f,76.f,P.Stamina),Dt,3.f);
    const float GazeScale=Strike || P.SkillTimer>0 || P.AirLeapTimer>0?.4f:1.f;
    if(!Ball.IsNearlyZero()){
        // Track the ball with the eyes/neck first. Brief shoulder checks when receiving.
        const float Scan=Carry && !Strike && P.SkillTimer<=0 ? 16.f*FMath::Sin(Clock*3.15f+P.Index)*FMath::SmoothStep(.5f,3.f,Speed):0.f;
        const float AimYaw=FMath::Clamp(float(LocalBall.Rotation().Yaw),-62.f,62.f);
        const float AimPitch=FMath::Clamp(float((LocalBall-FVector(0,0,150)).Rotation().Pitch),-32.f,22.f);
        GazeYaw=FMath::FInterpConstantTo(GazeYaw,(AimYaw*.56f+Scan)*GazeScale,Dt,185.f);
        GazePitch=FMath::FInterpConstantTo(GazePitch,AimPitch*GazeScale,Dt,132.f);
    }
    if(Bank.Count()==0)return;
    auto Select=[&](FName Key,float T,bool Mirror=false,float Gain=1.f,bool Upper=false){
        Clip=Bank.Find(Key);
        if(!Clip)return;
        MotionName=Key;
        Mirrored=Mirror;
        Frame=FMath::Clamp(T,0.f,float(Clip->Frames-1));
        UpperOnly=Upper;
        Weight=FMath::Clamp(Gain,0.f,1.f);
    };
    if(Observed && (Phase==State::HalfTime || Phase==State::FullTime)){
        GazeYaw=FMath::FInterpTo(GazeYaw,0.f,Dt,4.f);
        GazePitch=FMath::FInterpTo(GazePitch,0.f,Dt,4.f);
        if (Speed>.3f) {
            if (const auto* Walk=Bank.Find(TEXT("StrideWalk0")))
                Select(TEXT("StrideWalk0"),Cycle*(Walk->Frames-1),Left);
        } else if (Phase==State::FullTime && P.Index%3!=0) {
            // Stagger the salute. Use the original 60 Hz upper body take over planted feet.
            const float Sample=(PhaseAge-2.78f-.32f*((P.Index*5)%6))*60.f;
            const FName Salute=P.Index%2?TEXT("CheerSweep"):TEXT("CheerHeart");
            if (const auto* Take=Bank.Find(Salute); Take && Sample>=0 && Sample<Take->Frames)
                Select(Salute,Sample,Left,1.f,true);
        }
        return;
    }
    if(P.Relaxed>0 && Observed && Phase==State::SetPiece){
        if (Speed>.35f) {
            if (const auto* Walk=Bank.Find(TEXT("StrideWalk0"))) Select(TEXT("StrideWalk0"),Cycle*(Walk->Frames-1),Left);
        }
        return;
    }
    if(!Cue.IsNone()){
        Select(Cue,CueFrame,CueMirror);
        CueFrame+=Dt*60.f*CueRate;
        if(!Clip || CueFrame>=Clip->Frames)Cue=NAME_None;
        if(Clip){OnCue=true;Grounded=false;KeepYaw=true;return;}
    }
    // A finish on the turf can outlast KickShoot by more than a second. Keep the
    // support and get-up portion unless a real touch or collision needs the body.
    if(!Keeper && !Strike && !Carry && P.SkillTimer<=0 && P.AirLeapTimer<=0 && P.BraceTime<=0 &&
       P.SettleTime<=0 && P.AnimState!=Action::SlideTackle && !PreviousName.IsNone() &&
       (!Observed || Phase==State::LivePlay || Phase==State::GoalScored) &&
       FPlayerStrikePlant::GroundFall(P.LastAccuracy.Style)){
        const FName FinishKey(UTF8_TO_TCHAR(YSim::StrikePose(P.LastAccuracy.Style).Name));
        if(PreviousName==FinishKey){
            if(const auto* Finishing=Bank.Find(FinishKey)){
                const float Continuation=FPlayerStrikePlant::NextFloorSample(Frame,Dt,Speed);
                if(Frame>=Finishing->Marker() && Continuation<Finishing->Frames){
                    Select(FinishKey,Continuation,PreviousMirror);
                    Grounded=false;Rising=true;
                    return;
                }
            }
        }
    }
    if(Observed && Phase==State::GoalScored && GoalPair.Active){
        if(GoalPair.Close()){
            Select(GoalPair.Partner?TEXT("CheerHug_2"):TEXT("CheerHug"),GoalPair.Frame);
            // The partner's orientation is already in the displayed heading. Preserve
            // the paired shoulder contact through the wrap, pat and arm withdrawal.
            Grounded=false;OnCue=true;
        }else{
            const float Metres=(GoalPair.Actor-GoalPair.From).Len2D();
            const bool Walk=(GoalPair.Middle-GoalPair.From).Len2D()<1.64f;
            const FName Approach(Walk?TEXT("StrideWalk0"):TEXT("CheerRun"));
            const auto* Entry=Bank.Find(Approach);
            const float CycleLength=Walk?1.36f:2.08f;
            Select(Approach,FMath::Frac(Metres/CycleLength)*(Entry->Frames-1),GoalPair.Partner);
        }
        return;
    }
    if(P.AnimState==Action::Celebrate || (Observed && Phase==State::GoalScored)){
        const bool Score=P.AnimState==Action::Celebrate || ScoringSide;
        // The gameplay root freezes for the goal replay. Use gestures that resolve in place.
        const float Elapsed=Observed?FMath::Max(0.f,PhaseAge-GoalDelay):Clock;
        FName Name=Score?(GoalGesture.IsNone()?FName(TEXT("Celebrate")):GoalGesture):FName(TEXT("Concede"));
        if(!Score && P.Index%3==0 && Elapsed>.37f)Name=TEXT("Protest");
        if(const auto* G=Bank.Find(Name)){
            const float Rate=G->Frames/(1.64f+float(P.Index%6)*.085f);
            Select(Name,Elapsed*Rate,Left);
            KeepYaw=Name==TEXT("CheerSpin");
            Grounded=!KeepYaw;
        }else Select(Score?TEXT("Celebrate"):TEXT("Concede"),Elapsed*46.f,Left);
        return;
    }
    if(Observed && Restart==RT::ThrowIn && RecentRestart>0 && (Phase==State::SetPiece || Strike || RestartTime<.47f)){
        const FName Name=RunningThrow?TEXT("RunThrow"):TEXT("ThrowIn");
        if(const auto* C=Bank.Find(Name)){
            const float Lead=P.WindTicks>0?-float(P.WindTicks):Hit?0.f:Strike?(.31f-P.AnimTimer)*60.f:
                Phase==State::SetPiece?-Remaining*60.f:RestartTime*60.f;
            Select(Name,C->Marker()+Lead,false);
            Throwing=true;
            if(RunningThrow)RunIn=FMath::Min(0.f,Bank.At(*Clip,Frame).Root.Y-Bank.At(*C,C->Marker()).Root.Y);
            return;
        }
    }
    if(Observed && RecentRestart>0 && Phase==State::SetPiece && !Strike && Restart!=RT::CornerKick){
        // The live run now moves the player in world space. A short free-kick
        // animation only covers the plant, so join it to the regular jogging cycle.
        if(Restart==RT::FreeKick && !Penalty && Speed>.28f && Remaining>.18f){
            const FName Stride=Speed<1.55f?TEXT("StrideWalk0"):TEXT("StrideJog0");
            if(const auto* Step=Bank.Find(Stride)) Select(Stride,Cycle*(Step->Frames-1),Left);
            return;
        }
        const FName Key=Penalty?TEXT("SpotPower"):Restart==RT::GoalKick?TEXT("GoalKick"):TEXT("FreeShort");
        if(const auto* C=Bank.Find(Key)){
            const float Ahead=Penalty?13.f:Restart==RT::GoalKick?18.f:10.f;
            Select(Key,C->Marker()-Ahead-Remaining*60.f,Left);
        }
        return;
    }
    if(Air.Ready>.015f && !Carry && !Strike && Recovery<=0.f && P.SkillTimer<=0.f &&
       P.AnimState!=Action::SlideTackle && P.AnimState!=Action::GKDiveLeft && P.AnimState!=Action::GKDiveRight){
        // Shared countermovement. The outcome selects the final hands or forehead
        // track. Until then the player may still see the ball sail over the head.
        const FName Preparing(Keeper?TEXT("Claim"):TEXT("HeadDuel"));
        if(const auto* C=Bank.Find(Preparing)){
            const float Anticipation=FMath::Clamp(Air.Arrival*60.f,3.3f,25.f);
            Select(Preparing,C->Marker()-Anticipation,!Keeper && Left,Air.Ready);
            Grounded=Air.Ready<.42f;
            return;
        }
    }
    if(Air.Active && P.AirLeapTimer>0 && (!Strike || !Hit)){
        const auto& Pose=YSim::StrikePose(P.LastAccuracy.Style);
        const FName Header=Keeper?FName(Air.Punch?TEXT("PunchBoth"):TEXT("Claim")):
            !Air.Winner?FName(TEXT("HeadDuel")):
            P.bAirClearPose?FName(TEXT("HeadClear")):
            Pose.Family==YSim::EStrikeFamily::Heading?FName(UTF8_TO_TCHAR(Pose.Name)):FName(TEXT("HeadGoal"));
        if(const auto* C=Bank.Find(Header)){
            const float T=Air.Position();
            const float Lead=Air.LeadFrames();
            const float Finish=FMath::Max(0.f,T)/(P.AirLeapDuration-Air.ContactTime);
            Select(Header,C->Marker()-Lead+Finish*(C->Frames-C->Marker()-1),!Keeper && Left);
            Grounded=false;
            return;
        }
    }
    if(Strike){
        const float T=Hit?0.f:P.WindTicks?-float(P.WindTicks):(.31f-P.AnimTimer)*60.f;
        if(P.WindTicks>0 && StrikeAge>.4f)SelectedStrike=NAME_None;
        StrikeAge=0;
        // The same marker selects the authored pose and the simulation's accuracy profile.
        // The fallback covers the legacy manually staged contacts with no wind-up data.
        const auto Style=P.WindTicks>0?P.PendingStrike.Style:P.LastAccuracy.Style;
        if(Style!=YSim::EStrikeTechnique::Auto){
            SelectedStrike=FName(UTF8_TO_TCHAR(YSim::StrikePose(Style).Name));
        }else if(SelectedStrike.IsNone()){
            SelectedStrike=P.StrikeType==1?TEXT("Inside"):P.StrikeType==2?TEXT("SwitchPlay"):TEXT("Drive");
        }
        if(const auto* C=Bank.Find(SelectedStrike)){
            float PoseTime=C->Marker()+T;
            if(Style==YSim::EStrikeTechnique::SlideShot && T<0.f && P.WindLength>0){
                // Include the initial knee fold. Starting halfway down the slide puts
                // the boot on the far side of a ball that has yet to be struck.
                PoseTime=C->Marker()*FPlayerStrikePlant::Ease(1.f+T/float(P.WindLength));
            }
            Select(SelectedStrike,PoseTime,Left);
        }
        return;
    }
    StrikeAge+=Dt;
    SelectedStrike=NAME_None;
    if(P.SkillTimer>0){
        // The spin is already present in the simulated yaw. Only reapply local rotations.
        switch(P.ActiveSkillType){
            case 2:Select(TEXT("Roulette"),P.SkillFrame);break;
            case 3:Select(TEXT("Rainbow"),P.SkillFrame);break;
            case 4:Select(TEXT("StepOver"),P.SkillFrame);break;
            case 5:Select(TEXT("Cruyff"),P.SkillFrame);break;
            default:Select(Role==4?TEXT("CutIn"):TEXT("Chain"),P.SkillFrame+82.f,Left);break;
        }
        return;
    }
    if(Observed && RecentRestart>0 && (Phase==State::SetPiece || RestartTime<.39f)){
        const float Until=Phase==State::SetPiece?-Remaining:RestartTime;
        if(Restart==RT::CornerKick){
            FName Name=LeftCorner==Left?TEXT("CornerOut"):TEXT("CornerIn");
            if(auto* C=Bank.Find(Name)) Select(Name,C->Marker()+Until*60.f,Left);
        }
        if(Clip)return;
    }
    if(P.AirLeapTimer>0 && P.AnimState==Action::Header && !Keeper){
        const float PhaseInAir=1.f-P.AirLeapTimer/FMath::Max(.1f,P.AirLeapDuration);
        const bool IsHeader=Scorer==P.Index && !P.bAirClearPose && YSim::StrikePose(P.LastAccuracy.Style).Family==YSim::EStrikeFamily::Heading;
        const FName Header=IsHeader ? FName(UTF8_TO_TCHAR(YSim::StrikePose(P.LastAccuracy.Style).Name)) :
            FName(P.bAirClearPose?TEXT("HeadClear"):Role==5?TEXT("HeadLay"):TEXT("HeadGoal"));
        if(const auto* C=Bank.Find(Header))
            Select(Header,C->Marker()+(PhaseInAir-.47f)*42.f,Left);
        Grounded=false;
        return;
    }
    if(P.AnimState==Action::SlideTackle){
        if(SelectedSlide.IsNone()){
            SlideMirror=Side<0;
            SelectedSlide=FMath::Abs(Side)>75?TEXT("SlideAcross"):BallVelocity.Size2D()>13?TEXT("SlideBlock"):TEXT("SlideTrail");
        }
        Select(SelectedSlide,12.f+(.46f-P.AnimTimer)*68.f,SlideMirror);
        Grounded=false;
        return;
    }
    if(Recovery>0 && !SelectedSlide.IsNone()){
        Select(SelectedSlide,43.f+(1.f-Recovery/.55f)*78.f,SlideMirror);
        Grounded=false;
        return;
    }
    SelectedSlide=NAME_None;
    if(Keeper && Stop.Diving && !(Stop.Cradling && Stop.Beat>.042f)){
        using Form=FPlayerKeeperStop::EForm;
        DiveMirror=Stop.Side<0;
        SelectedDive=Stop.Form==Form::StretchHigh?TEXT("HighDive"):
            Stop.Form==Form::StretchLow?TEXT("LowDive"):
            Stop.Form==Form::Low?TEXT("LowCatch"):
            Stop.Form==Form::Above?TEXT("HighCatch"):
            Stop.Form==Form::Bounce?TEXT("Bounce"):TEXT("Reaction");
        if(const auto* C=Bank.Find(SelectedDive)){
            Select(SelectedDive,C->Marker()+60.f*Stop.Beat,DiveMirror);
            DiveAge=Frame/60.f;Grounded=false;
            return;
        }
    }
    if(Keeper && !Stop.Diving && (P.AnimState==Action::GKDiveLeft || P.AnimState==Action::GKDiveRight)){
        DiveMirror=P.AnimState==Action::GKDiveLeft;
        SelectedDive=P.LowSave?TEXT("LowDive"):TEXT("HighDive");
        const float ToHit=P.DiveLead>0?.32f-P.AnimTimer:-P.AnimTimer;
        Select(SelectedDive,40.f+60.f*ToHit,DiveMirror);
        DiveAge=Frame/60.f;Grounded=false;
        return;
    }
    if(Keeper && Gather.Tracking && (Recovery<=0 || Section==4 || Stop.Cradling)){
        Select(TEXT("KeeperGather"),Gather.Frame,false,Gather.Blend);
        if(Clip){
            SelectedDive=NAME_None;
            Grounded=false;
            return;
        }
    }
    if(Keeper && Section==4){
        SelectedDive=NAME_None;
        const float Approach=FMath::Clamp((BallDist-.62f)/1.18f,0.f,1.f);
        Select(TEXT("Rebound"),P.ScoopTime>0?144.f+(.46f-P.ScoopTime)*53.f:143.f-21.f*Approach,Side<0);
        Grounded=false;
        return;
    }
    if(Keeper && Recovery>0 && !SelectedDive.IsNone()){
        DiveAge+=Dt;
        const float U=1.f-Recovery/.55f;
        Select(SelectedDive,FMath::Lerp(FMath::Min(65.f,DiveAge*60.f),126.f,U),DiveMirror);
        Grounded=false;
        return;
    }
    SelectedDive=NAME_None;
    if(!Keeper && Recovery<=0.f && !Strike && !OnCue &&
       (Receipt.Active || (Receipt.Primed && Receipt.Weight>.025f))){
        using Site=FPlayerFirstTouch::EPart;
        const FName ReceiveName(Receipt.Part==Site::Thigh?TEXT("Thigh"):
            Receipt.Part==Site::Chest?TEXT("Chest"):Receipt.Part==Site::Turn?TEXT("ChestTurn"):
            Receipt.Part==Site::Intercept?TEXT("InterceptGo"):Receipt.Part==Site::Through?TEXT("ReceiveLong"):
            Receipt.Part==Site::Sole?TEXT("SoleTrap"):TEXT("Receive"));
        if(const auto* C=Bank.Find(ReceiveName)){
            SelectedReceive=NAME_None;
            Select(ReceiveName,C->Marker()+Receipt.FrameDelta(),Receipt.Left,Receipt.Weight);
            Trapping=true;
            return;
        }
    }
    if(Carry && P.SettleTime>0){
        if(SelectedReceive.IsNone()){
            const float Height=FMath::Max(float(LocalBall.Z),IncomingHeight*100.f);
            if(Keeper)SelectedReceive=Height<58?TEXT("LowCatch"):Height>166?TEXT("HighCatch"):TEXT("Basket");
            else SelectedReceive=Height>111?(FMath::Abs(Side)>48.f?TEXT("ChestTurn"):TEXT("Chest")):
                Height>59?TEXT("Thigh"):IncomingVZ< -2.7f && Height>19.f?TEXT("SoleTrap"):
                P.TackleCooldown>.45f?TEXT("InterceptGo"):BallDist>.86f?TEXT("ReceiveLong"):TEXT("Receive");
            SupportAge=0;
        }
        if(auto* C=Bank.Find(SelectedReceive))
            Select(SelectedReceive,C->Marker()+SupportAge*60.f,!Keeper && Left);
        SupportAge+=Dt;
        return;
    }
    SelectedReceive=NAME_None;
    if(Recovery>0 || Section==4)return;
    if(Keeper && P.HoldTime>0){
        // Keep the arms curved around a caught ball through the hold interval.
        Select(TEXT("Basket"),FMath::Clamp(26.f+6.f*FMath::Cos(Clock*2.5f),21.f,32.f),false,.73f,true);
        return;
    }
    if(P.BraceTime>0 && RecoveryLoad<.18f && !Keeper){
        const FName Press=Carry?(Role==5?TEXT("PivotHold"):TEXT("Shield")):
            Speed>4?TEXT("Pursuit"):P.ImpactLoad>.57f?TEXT("Bump"):TEXT("Seal");
        Select(Press,35+ContactAge*60.f,P.ShoulderSide<0,.58f,true);
        return;
    }
    if(Section==7)return;
    if(InWall && Speed<1.3f){
        if(!WallReact)Select(TEXT("WallSet"),FMath::Min(40.f,PhaseAge*60.f));
        else Select(WallGesture,RestartTime*60.f,false);
        Grounded=!WallReact || WallGesture!=TEXT("WallJump");
        if(Clip)return;
    }
    if(!Keeper && Carry && Speed>.2f && P.BraceTime<=0 && Brake<.3f){
        if(FMath::Abs(Cut)>.42f && Speed<6.35f){
            const float Degree=FMath::Abs(Cut);
            const bool Inside=(Cut<0)!=Left;
            const FName K=Inside?(Degree>.84f?TEXT("CutIn90"):Degree>.68f?TEXT("CutIn60"):TEXT("CutIn30")):
                                  (Degree>.84f?TEXT("CutOut90"):Degree>.68f?TEXT("CutOut60"):TEXT("CutOut30"));
            Select(K,47.f+60.f*FMath::Clamp(TouchAge,0.f,.3f),Left,.64f);
        }else{
            const FName K=Speed>5.65f?TEXT("CarrySprint"):Speed>2.25f?TEXT("CarryPush"):TEXT("CarrySlow");
            if(const auto* C=Bank.Find(K);C && C->Contacts.Num()>=2){
                // Match the nearest given contact, without resetting the gait on every touch.
                const float Interval=C->Contacts[1]-C->Marker();
                const float Expected=FMath::Frac(1.f+C->Marker()/Interval);
                const float Anticipate=1.f-FMath::SmoothStep(.0f,.075f,P.NextTap);
                const float Blend=FMath::Max(Anticipate,1.f-FMath::SmoothStep(0.f,.11f,TouchAge));
                const float Error=FMath::UnwindRadians((Expected-Cycle)*2.f*PI)/(2.f*PI);
                const float U=FMath::Frac(1.f+Cycle+Blend*FMath::Clamp(Error,-.105f,.105f));
                Select(K,Interval*(1.f+U),Left);
            }
        }
        if(Clip)return;
    }
    if(Observed && !Keeper && !Carry && P.TackleCooldown>0 && P.AnimState==Action::KickPass && P.AnimTimer>0){
        Select(P.ImpactLoad>.28f?TEXT("Tackling"):TEXT("Probe"),20.f+(.2f-P.AnimTimer)*60.f,Side<0);
        if(Clip)return;
    }
    if(Observed && Keeper && Penalty && Defending && Phase==State::SetPiece && BallDist<14.f){
        // Read the taker's actual preparation, with neither a chosen dive nor a moved root.
        // Sideways travel plays a gather, a stationary keeper stays square until release.
        const bool AnticipatingSideStep=FMath::Abs(LocalRun.Y)>.35f;
        const float T=AnticipatingSideStep?30.f:31.f;
        Select(AnticipatingSideStep?TEXT("KeeperAnticipate"):TEXT("KeeperStay"),
               FMath::Max(0.f,T-Remaining*23.f),AnticipatingSideStep && LocalRun.Y<0.f);
        if(Clip)return;
    }
    if(Keeper && Speed<5.2f){
        const float SideSpeed=FMath::Abs(LocalRun.Y);
        const bool Threat=Defending && BallDist<3.05f && LocalBall.Z<52.f && Speed<3.3f;
        KeeperRead=FMath::FInterpConstantTo(KeeperRead,Threat?1.f:0.f,Dt,Threat?5.8f:3.1f);
        if(KeeperRead>.01f){
            Select(TEXT("KeeperKBlock"),24.f*KeeperRead,Side<0);
            Grounded=false;
        }else{
            const FName K=Speed<.36f?TEXT("Set"):SideSpeed>3.1f?TEXT("CrossGK"):SideSpeed>1.0f?
                TEXT("ShuffleGK"):BallDist<10.f && Speed<1.42f?TEXT("KeeperSteps"):TEXT("Rush");
            if(const auto* C=Bank.Find(K))
                Select(K,(Speed<.36f?FMath::Frac(Clock*.84f+P.Index*.12f):Cycle)*(C->Frames-1),LocalRun.Y>0.f);
        }
    }else if(Defending && !Carry && BallDist<12.f && Speed<4.6f && !InBox && Brake<.22f){
        const float SideSpeed=FMath::Abs(LocalRun.Y);
        const FName K=Speed<.40f?(Role==2?TEXT("BackCover"):Role==4?TEXT("WideGuard"):TEXT("Guard")):
            LocalRun.X<-.9?TEXT("Retreat"):SideSpeed>2.1?TEXT("CrossStep"):SideSpeed>.74?TEXT("Shuffle"):TEXT("");
        if(const auto* C=Bank.Find(K))
            Select(K,(Speed<.4f?FMath::Frac(Clock*.67f+P.Index*.07f):Cycle)*(C->Frames-1),LocalRun.Y>0.f);
    }
    if(Clip || (!Observed && P.Index!=22) || Keeper || Carry || Section==7 || InBox)return;
    if(LaunchAge<.37f && Speed<4.7f && Brake<.24f){
        Select(TEXT("StartDrive"),LaunchAge*60.f,false,.62f*(1.f-FMath::SmoothStep(.18f,.37f,LaunchAge)));
    }else if(PivotAge<.44f && Speed<.82f){
        Select(TEXT("PlantPivot"),PivotAge*60.f,Pivot<0,.65f);
    }else if(Brake>.37f && Speed<5.8f){
        const FName K=Water>.43f?TEXT("WetStop"):Snow>.18f?TEXT("SnowStep"):TEXT("BrakeSteps");
        Select(K,27.f+Cycle*33.f,Cut<0,FMath::Min(.54f,Brake*.63f),true);
    }else if(Speed<.36f){
        Select(TEXT("Breathe"),FMath::Frac(Clock*.42f+P.Index*.072f)*120.f);
    }else if(Strides.IsValid()){
        IsStride=true;
        Strides.Phase=Cycle;
        const auto* C=Strides.Clips[0];
        Select(C->Name,Cycle*(C->Frames-1));
    }
}
