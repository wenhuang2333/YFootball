#include "PlayerPerformance.h"
#include "SimCore/WhistleMotion.h"
#include "SimCore/RestartPose.h"
#include "PlayerContactStage.inl"

void FPlayerPresentation::Observe(const YSim::FSimMatchWorld& W,int32 I,float Dt,const FVector& Display,const FPlayerContactTrack* Contacts)
{
    if(I<0 || I>=int32(W.Players.size()))return;
    const auto& P=W.Players[I];
    using PhaseType=YSim::EMatchPhase;
    const YSim::Vec3 Prior(float(Display.X*.01),float(Display.Y*.01),float(Display.Z*.01));
    Air.Observe(W,P,Dt,Display.IsNearlyZero()?nullptr:&Prior);
    Receipt.Observe(W,P,Dt);
    Corner.Observe(W,P,Dt);
    SharedContact=Contacts!=nullptr;
    Contest=Contacts?*Contacts:FPlayerContactTrack{};
    if(SharedContact)Jostle={};
    else Jostle.Read(W,P,Dt);
    const bool Entering=!Observed || Phase!=W.Phase;
    const int32 LastOwner=Owner;
    PhaseAge=Entering?0:PhaseAge+Dt;
    Observed=true;
    Phase=W.Phase;
    TimeSinceWhistle=-1.f;
    if (Phase==PhaseType::SetPiece && W.Reacting())
    {
        TimeSinceWhistle=float(W.WorldStep()-W.Ref.SignalStep)*YSim::SimFixedDt;
        const bool Participant=P.WhistleRole==YSim::EWhistleRole::Challenger ||
            P.WhistleRole==YSim::EWhistleRole::Fouled;
        const auto Spot=Participant?W.Ref.Crew[0].Pos:W.SetPieceSpot;
        DecisionLook=FVector(Spot.X*100.f,Spot.Y*100.f,Participant?160.f:30.f);
    }
    Owner=W.Ball.OwnerIdx;
    ReadingPlay=false;
    GlanceSide=0;
    if(Phase==PhaseType::LivePlay && !P.Profile.bIsGK && !P.Unavailable() && P.Team>=0 && P.Team<2 &&
       !(W.Config.bHumanControlsHome && W.HumanControlledIdx==I)){
        const auto& Look=W.GetTacticalState().Team[P.Team].Look;
        ReadingPlay=Look.Viewer==I && Look.Active==W.WorldStep()+1u;
        if(ReadingPlay)GlanceSide=Look.GlanceSide(I,W.WorldStep());
    }
    KeeperIncoming=P.Profile.bIsGK && Owner<0 && W.Ball.LastTouchTeam!=P.Team;
    Deflection=P.Profile.bIsGK && W.Ball.LastTouchPlayerIdx==I &&
        W.Ball.OwnerIdx<0 && W.Phase==PhaseType::LivePlay && !W.GoalNet.End;
    Time=W.MatchMinutes;
    Remaining=W.PhaseTimer;
    if(W.bIsPenaltyKick && Phase==PhaseType::SetPiece && P.Profile.bIsGK &&
       Owner>=0 && Owner<int32(W.Players.size()) && W.Players[Owner].Team!=P.Team)
        Remaining=YSim::RestartPose::UntilPenalty(W.Players[Owner],Remaining);
    Defending=Owner>=0 && Owner<int32(W.Players.size()) && W.Players[Owner].Team!=P.Team;
    TeamOnBall=Owner>=0 && !Defending;
    InBox=P.bInCornerBoxReady;
    Water=W.Water; Snow=W.LooseSnow;
    BallVelocity=FVector(W.Ball.Vel.X,W.Ball.Vel.Y,W.Ball.Vel.Z);
    Pressure=100.f;
    if(Owner==I || P.BraceTime>0){
        for(const auto& D:W.Players)if(D.Team!=P.Team && !D.Unavailable())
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
                (Height>.7?TEXT("WallHit"):TEXT("WallCharge")):
                (P.Index%2?TEXT("WallBreak"):TEXT("WallDuck"));
            WallReact=true;
        }
        if (P.WallFrame>=0 && P.InRestartWall)
        {
            InWall=WallReact=true;
            WallGesture=TEXT("WallJump");
            RestartTime=P.WallFrame/60.f;
        }
        else if (WallGesture==TEXT("WallJump") || RestartTime>1.f) InWall=false;
    }
    if(SharedContact){
        if(P.InRestartWall || Line.Active())Line.Read(W,P,Dt);
        InWall=Line.Active();
    }else Line={};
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
    const auto& Bank=FPlayerMotionBank::Get();
    bool Applied=false;
    if(Clip){
        const auto Pose=Bank.At(*Clip,Override>=0?Override:Frame,MirrorSample());
        Applied=Binding.Apply(Pose,B,KeepYaw,Weight,UpperOnly,IsStride && Override<0 ? &Strides:nullptr);
    }
    if(WallChosen && Override<0.f && Applied){
        if(Line.Guard>.001f && Line.Slot>=0 && Line.Slot<4){
            static const FName Protect[]={TEXT("WallFree_2"),TEXT("WallFree_3"),TEXT("WallFree_4"),TEXT("WallFree_5")};
            if(const auto* Layer=Bank.Find(Protect[Line.Slot]))
                Binding.Apply(Bank.At(*Layer,Line.GuardFrame,false),B,false,Line.Guard,true);
        }
        if(Line.Recoil>.001f){
            if(const auto* Layer=Bank.Find(TEXT("WallHit")))
                Binding.Apply(Bank.At(*Layer,Line.RecoilFrame,Line.Mirror),B,false,Line.Recoil,true);
        }else if(Line.Hush>.001f){
            if(const auto* Layer=Bank.Find(TEXT("WallDuck")))
                Binding.Apply(Bank.At(*Layer,18.f+Line.Since*35.f,Line.Mirror),B,false,.35f*Line.Hush,true);
        }
    }else if(OverlayContact && !OnCue && !Throwing && !Trapping && !Rising && Override<0.f){
        if(const auto* Layer=Bank.Find(Contest.Take)){
            const auto Sample=Bank.At(*Layer,Contest.Frame,Contest.Mirror);
            Binding.Apply(Sample,B,false,Contest.Weight,true);
        }
    }
    // Only a full base take is eligible for authored ground and ball fitting.
    return Applied;
}

void FPlayerPresentation::Choose(const YSim::FSimPlayer& P,const FVector& Ball,const FTransform& Body,
    bool Keeper,bool Carry,bool Strike,bool Hit,float Cycle,float Brake,float Cut,
    float ContactAge,float RecoveryLoad,float PreviousTap,float Dt,float Recovery,int32 Section)
{
    using Action=YSim::EActionAnim;
    using RT=YSim::ESetPieceType;
    using State=YSim::EMatchPhase;
    const auto& Bank=FPlayerMotionBank::Get();
    const FFootballClip* LastTake=Clip;
    const float PreviousSample=Frame;
    WallChosen=false;
    const bool HadLeftSource=BakedLeft;
    BakedLeft=false;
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
    const auto& ContactEvent=Contest.Interaction.Event;
    Flinch=FMath::Max(Flinch,ContactEvent.Blink());
    if(Line.Active())Flinch=FMath::Max(Flinch,FMath::Max(.96f*Line.Recoil,.43f*Line.Hush));
    OverlayContact=SharedContact && !Contest.Take.IsNone() && !Contest.Full &&
        Cue.IsNone() && !Strike && !Hit && !Air.Active && !Receipt.Marker && P.SkillTimer<=0.f &&
        (ContactEvent.Stopped() || (!Keeper && Recovery<=0.f && P.AirLeapTimer<=0.f && P.SettleTime<=0.f));
    const float OldFatigue=Fatigue;
    Fatigue=FMath::FInterpTo(OldFatigue,1.f-FMath::SmoothStep(23.f,76.f,P.Stamina),Dt,3.f);
    const float GazeScale=Strike || P.SkillTimer>0 || P.AirLeapTimer>0?.4f:1.f;
    if(!Ball.IsNearlyZero()){
        // Use the decision that the player actually made. Physical contact,
        // airborne actions and strike cues always get the eyes back on the ball.
        const bool Checking=GlanceSide && !Keeper && !Strike && !Hit && !Air.Active && !Receipt.Marker &&
            Cue.IsNone() && Recovery<=0 && P.BraceTime<=0 && P.AirLeapTimer<=0 && P.SkillTimer<=0 &&
            P.WindTicks<=0 && P.StunTimer<=0 && P.SettleTime<=0 && (Carry || BallDist>1.35f);
        const float Scan=!ReadingPlay && Carry && !Strike && P.SkillTimer<=0 ? 16.f*FMath::Sin(Clock*3.15f+P.Index)*FMath::SmoothStep(.5f,3.f,Speed):0.f;
        const float AimYaw=FMath::Clamp(float(LocalBall.Rotation().Yaw),-62.f,62.f);
        const float AimPitch=FMath::Clamp(float((LocalBall-FVector(0,0,150)).Rotation().Pitch),-32.f,22.f);
        const float HeadYaw=Checking?float(GlanceSide)*57.f:(AimYaw*.56f+Scan)*GazeScale;
        const float Rate=Checking?445.f:(ReadingPlay || FMath::Abs(GazeYaw)>36.f?365.f:185.f);
        const float OldYaw=GazeYaw;
        GazeYaw=FMath::FInterpConstantTo(OldYaw,HeadYaw,Dt,Rate);
        GazePitch=FMath::FInterpConstantTo(GazePitch,Checking?-3.f:AimPitch*GazeScale,Dt,ReadingPlay?215.f:132.f);
#if WITH_EDITOR
        if(Checking && OldYaw*GlanceSide<36.f && GazeYaw*GlanceSide>=36.f){
            static const bool LogGlance=FParse::Param(FCommandLine::Get(),TEXT("Tactics44"));
            if(LogGlance)UE_LOG(LogTemp,Display,TEXT("YFContext glance=%d side=%d yaw=%.1f carry=%d range=%.2f"),
                P.Index,GlanceSide,GazeYaw,int(Carry),BallDist);
        }
#endif
    }
    if(SharedContact && Contest.Look>.001f && !Strike && !Hit && !Air.Active){
        const auto& Spot=Contest.Attention;
        const FVector Focus=Body.InverseTransformPosition(FVector(Spot.X,Spot.Y,Spot.Z)*100.);
        const float TargetYaw=FMath::Clamp(float(Focus.Rotation().Yaw),-72.f,72.f);
        GazeYaw=FMath::FInterpConstantTo(GazeYaw,TargetYaw,Dt,365.f*Contest.Look);
        GazePitch=FMath::FInterpConstantTo(GazePitch,ContactEvent.Part==PlayerContact::Role::Witness?-18.f:-4.f,Dt,205.f*Contest.Look);
    }
    if(Bank.Count()==0)return;
    auto Select=[&](FName Key,float T,bool Mirror=false,float Gain=1.f,bool Upper=false){
        Clip=Bank.Find(Key);
        if(!Clip)return;
        MotionName=Key;
        Mirrored=Mirror;
        // Route once per gesture. A moving target must never alternate between takes
        // on successive evaluation frames. The semantic name drives the original IK.
        if(Cue.IsNone() && !Upper && !Clip->Loop){
            if(LastTake && Key==PreviousName && Mirror==PreviousMirror && T>=PreviousSample-4.f){
                Clip=LastTake;
                BakedLeft=HadLeftSource;
            }else{
                FName Source;
                bool IsLeft=false;
                const bool Long=Key==TEXT("ReceiveLong");
                if(Long || Key==TEXT("InterceptGo")){
                    const float Range=(Receipt.Primed || Receipt.Active)?Receipt.Relative.Len2D():BallDist;
                    if(Range>.79f)Source=Long?TEXT("ReceiveLong_Reach"):TEXT("InterceptGo_Reach");
                    else if(Range<.44f)Source=Long?TEXT("ReceiveLong_Close"):TEXT("InterceptGo_Close");
                    else if(Brake>.15f || LocalRun.X<-.32 || FMath::Abs(Side)>54.f)
                        Source=Long?TEXT("ReceiveLong_Check"):TEXT("InterceptGo_Check");
                    else if(Mirror){Source=Long?TEXT("ReceiveLong_Left"):TEXT("InterceptGo_Left");IsLeft=true;}
                }else if(Key==TEXT("Thigh") && (Receipt.Height>.84f || LocalBall.Z>84. || Speed>4.6f))
                    Source=TEXT("Thigh_HighStep");
                else if(Key==TEXT("Chain")){
                    if(Brake>.2f || RecoveryLoad>.27f)Source=TEXT("Chain_Check");
                    else if(BallDist<.47f)Source=TEXT("Chain_Close");
                    else if(BallDist>.74f)Source=TEXT("Chain_Reach");
                    else if(Mirror){Source=TEXT("Chain_Left");IsLeft=true;}
                }else if(Key==TEXT("CutIn") && Mirror){
                    Source=TEXT("CutIn_Left");IsLeft=true;
                }else if(Key==TEXT("HeadLay")){
                    Source=LocalRun.X<-.72?TEXT("HeadLay_Retreat"):Speed<.87f?TEXT("HeadLay_Stand"):
                        LocalRun.X>3.4?TEXT("HeadLay_Drive"):TEXT("HeadLay_Short");
                }else if(Key==TEXT("LowDive")){
                    const float Step=float(LocalRun.Y)*(Mirror?-1.f:1.f);
                    if(Step<-.48f)Source=TEXT("LowDive_ReversePush");
                    else if(Step>.59f)Source=TEXT("LowDive_SideStep");
                    else if(LocalBall.Z<31. && FMath::Abs(Side)>72.)Source=TEXT("LowDive_GroundReach");
                    else if(Mirror){ Source=TEXT("LowDive_DiveLeft");IsLeft=true; }
                }else if(Key==TEXT("Rebound")){
                    Source=Mirror?TEXT("Rebound_RecoverLeft"):TEXT("Rebound_RecoverClamp");
                    IsLeft=Mirror;
                }else if(Key==TEXT("CheerSpin"))Source=TEXT("CheerSpin_Blend");
                if(!Source.IsNone()){
                    const FFootballClip* Candidate=Bank.Find(Source);
                    if(Candidate && Candidate->Frames==Clip->Frames && Candidate->Contacts==Clip->Contacts){
                        Clip=Candidate;
                        BakedLeft=IsLeft;
#if WITH_EDITOR
                        UE_LOG(LogTemp,Verbose,TEXT("Body56 take=%s base=%s index=%d left=%d reflected=%d start=%.2f"),
                            *Source.ToString(),*Key.ToString(),P.Index,Mirror,MirrorSample(),T);
#endif
                    }
                }
            }
        }
        Frame=FMath::Clamp(T,0.f,float(Clip->Frames-1));
        UpperOnly=Upper;
        Weight=FMath::Clamp(Gain,0.f,1.f);
    };
    if(Keeper && P.Distribution.Visible() && (!Observed || Phase==State::LivePlay))
    {
        const auto& Hand=P.Distribution;
        const FName Delivery=Hand.Kind==YSim::EHandDelivery::Roll?TEXT("Underarm"):TEXT("KeeperThrow");
        const float Load=FMath::SmoothStep(-float(Hand.Blend()),0.f,float(Hand.Frame));
        const float Follow=1.f-FMath::SmoothStep(9.f,20.f,float(Hand.Frame-Hand.Marker()));
        Select(Delivery,float(Hand.Frame),Left,Load*Follow);
        if(Clip)
        {
            OnCue=true; Grounded=false; KeepYaw=true;
            return;
        }
    }
    const bool Closing=Observed && (Phase==State::HalfTime || Phase==State::FullTime);
    const bool Reaction=Observed && Phase==State::SetPiece && TimeSinceWhistle>=0.f;
    const bool FollowingThrough=YSim::AfterWhistle::InMotion(P) || Recovery>0.f ||
        (!PreviousName.IsNone() && FPlayerStrikePlant::GroundFall(P.LastAccuracy.Style) &&
         PreviousName==FName(UTF8_TO_TCHAR(YSim::StrikePose(P.LastAccuracy.Style).Name)) &&
         LastTake && PreviousSample+Dt*60.f<LastTake->Frames);
    if (Closing && !FollowingThrough)
    {
        GazeYaw=FMath::FInterpTo(GazeYaw,0.f,Dt,4.f);
        GazePitch=FMath::FInterpTo(GazePitch,P.WhistleRole==YSim::EWhistleRole::Salute?9.f:0.f,Dt,4.f);
        if (Speed>.3f)
        {
            const FName Stride=Speed<1.8f?TEXT("StrideWalk0"):TEXT("StrideJog0");
            if (const auto* Walk=Bank.Find(Stride)) Select(Stride,Cycle*(Walk->Frames-1),Left);
        }
        else if (Phase==State::FullTime && P.WhistleRole==YSim::EWhistleRole::Salute)
        {
            // Only acknowledge the stands once the walk and turn have settled.
            const float Sample=(PhaseAge-YSim::AfterWhistle::WaveAt(P))*60.f;
            const FName Salute=P.GoalsScored>0 || Keeper?TEXT("CheerHeart"):TEXT("CheerSweep");
            if (const auto* Take=Bank.Find(Salute); Take && Sample>=0 && Sample<Take->Frames)
                Select(Salute,Sample,Left,1.f,true);
        }
        return;
    }
    if(SharedContact && ContactEvent.Stopped() && Phase==State::SetPiece && Contest.Full && Cue.IsNone()){
        // Finish the same contact on both actors
        // before allowing their normal set-piece walk to take over.
        Select(Contest.Take,Contest.Frame,Contest.Mirror,Contest.Weight);
        if(Clip){
            OnCue=true; Grounded=false;KeepYaw=Contest.KeepYaw;
            return;
        }
    }
    if (P.Care.Outside())
    {
        GazeYaw=FMath::FInterpTo(GazeYaw,0.f,Dt,4.f);
        GazePitch=FMath::FInterpTo(GazePitch,P.Care.TicksLeft>0?-14.f:1.f,Dt,4.f);
        if (P.Care.TicksLeft>0)
            Select(TEXT("Fatigue"),FMath::Fmod(PhaseAge*39.f+P.Index*11.f,118.f),Left,.63f,true);
        return;
    }
    if (Reaction && P.Care.Checking() && !FollowingThrough && !OverlayContact && !Keeper)
    {
        GazePitch=FMath::FInterpTo(GazePitch,-15.f,Dt,5.f);
        // Let the collision itself play before the player reacts. Do not
        // cut a grounded player into a standing gesture between two falls.
        const bool Down=PreviousName==FName(TEXT("PainRoll"));
        const bool CanFall=TimeSinceWhistle<.32f && Cue.IsNone() &&
            (!SharedContact || (Contest.Take.IsNone() && !ContactEvent.Stopped()));
        if (Down || CanFall)
        {
            // PainRoll ends on one knee. Keep that support until the cut,
            // with no standing pose between the fall and the blackout.
            const float T=FMath::Max(0.f,TimeSinceWhistle-.04f)*60.f;
            Select(TEXT("PainRoll"),T,Down?PreviousMirror:Left);
            if (Clip) { Grounded=false; OnCue=true; KeepYaw=true; }
        }
        else Select(TEXT("Fatigue"),FMath::Min(114.f,TimeSinceWhistle*34.f),Left,.74f,true);
        return;
    }
    if(Reaction && !FollowingThrough)
    {
        // Prefer the shared contact track when a paired impact is still playing.
        if (!SharedContact || Contest.Look<.01f)
        {
            const auto Focus=Body.InverseTransformPosition(DecisionLook)-FVector(0,0,153);
            const auto Aim=Focus.Rotation();
            const float Look=1.f-FMath::SmoothStep(1.28f,2.38f,TimeSinceWhistle);
            GazeYaw=FMath::FInterpConstantTo(GazeYaw,FMath::Clamp(float(Aim.Yaw),-56.f,56.f)*Look,Dt,220.f);
            GazePitch=FMath::FInterpConstantTo(GazePitch,FMath::Clamp(float(Aim.Pitch),-19.f,11.f)*Look,Dt,140.f);
        }
        if (Speed>.35f)
        {
            const FName Stride=Speed<1.8f?TEXT("StrideWalk0"):TEXT("StrideJog0");
            if(const auto* Walk=Bank.Find(Stride)) Select(Stride,Cycle*(Walk->Frames-1),Left);
        }
        else if (P.WhistleRole==YSim::EWhistleRole::Challenger && !P.bSentOff &&
            !OverlayContact && !Keeper && TimeSinceWhistle>.57f)
        {
            const float Sample=(TimeSinceWhistle-.57f)*60.f;
            if (const auto* Take=Bank.Find(TEXT("Protest")); Take && Sample<Take->Frames)
                Select(TEXT("Protest"),Sample,Left,.62f,true);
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
       (!Observed || Phase==State::LivePlay || Phase==State::GoalScored || Closing || Reaction) &&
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
            const float Ahead=Penalty?float(YSim::RestartPose::StrikeTicks):Restart==RT::GoalKick?18.f:10.f;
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
        // Retain the walk/jog cycle below the waist while cradling the ball.
        const bool Walking=Carry && P.HoldTime>0 && Speed>.35f && P.GripAge()>=.40f;
        Select(TEXT("KeeperGather"),Gather.Frame,false,Gather.Blend,Walking);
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
    if(!OverlayContact && P.BraceTime>0 && RecoveryLoad<.18f && !Keeper){
        const FName Press=Carry?(Role==5?TEXT("PivotHold"):TEXT("Shield")):
            Speed>4?TEXT("Pursuit"):P.ImpactLoad>.57f?TEXT("Bump"):TEXT("Seal");
        Select(Press,35+ContactAge*60.f,P.ShoulderSide<0,.58f,true);
        return;
    }
    if(Section==7)return;
    if(InWall && Speed<1.3f && SharedContact && Line.Active() && !Strike && !Carry && !Keeper){
        using WallAction=PlayerContact::WallResponse::Action;
        const FName Hold=Line.Base==WallAction::Jump?TEXT("WallJump"):
            Line.Base==WallAction::Low?TEXT("WallCharge"):
            Line.Base==WallAction::Protect?TEXT("WallDuck"):
            Line.Base==WallAction::Scatter?TEXT("WallBreak"):TEXT("WallSet");
        Select(Hold,Line.Frame,Line.Mirror);
        if(Clip){
            WallChosen=true;
            Grounded=Line.Base!=WallAction::Jump;
            OverlayContact=false;
            return;
        }
    }
    if(InWall && Speed<1.3f && !SharedContact){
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
        // Use the same stance, step direction and strike time as the referee.
        // Sideways travel plays a gather, a stationary keeper stays square until release.
        const bool AnticipatingSideStep=YSim::RestartPose::Shuffling(P);
        const float T=AnticipatingSideStep?30.f:31.f;
        Select(AnticipatingSideStep?TEXT("KeeperAnticipate"):TEXT("KeeperStay"),
               FMath::Max(0.f,T-Remaining*60.f),AnticipatingSideStep && YSim::RestartPose::MirrorKeeper(P));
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
    }else if(Defending && !Carry && BallDist<12.f && Speed<4.6f && !InBox && Brake<.22f &&
             !(Contest.Interaction.RunningLane()>.08f && Speed>2.05f)){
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
