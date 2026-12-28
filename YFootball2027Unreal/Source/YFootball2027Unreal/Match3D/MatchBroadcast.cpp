#include "Match3D/MatchBroadcast.h"
#include "Match3D/FootballMatchManager.h"
#include "Match3D/FootballPlayerActor.h"
#include "Match3D/FootballBallActor.h"
#include "Match3D/MatchPoseMesh.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "ProceduralMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"

namespace FieldBroadcast
{
    FVector World(const YSim::Vec3& At) { return FVector(At.X,At.Y,At.Z)*100.; }
    YSim::Vec3 Metres(FVector At) { return {float(At.X*.01),float(At.Y*.01),float(At.Z*.01)}; }
    FTransform Mix(const FTransform3f& A,const FTransform3f& B,float Alpha)
    {
        FTransform3f C;
        C.Blend(A,B,Alpha);
        return FTransform(C);
    }
}

void AFootballPlayerActor::CaptureBody(FFootballReplayBody& Body,bool Visible) const
{
    Body.Shown=Visible && Athlete && Detail>=0;
    if (!Body.Shown) return;
    Body.Root=FTransform3f(GetActorTransform());
    Body.Mesh=FTransform3f(Athlete->GetRelativeTransform());
    // Component space includes the actual solved foot plants, palms and dive.
    const auto& Pose=Athlete->GetComponentSpaceTransforms();
    Body.Bones.SetNumUninitialized(Pose.Num(),EAllowShrinking::No);
    for (int32 I=0; I<Pose.Num(); ++I) Body.Bones[I]=FTransform3f(Pose[I]);
    const bool HandProp=OfficialRole!=INDEX_NONE && HeldItem && HeldItem->IsVisible();
    Body.PropMotion=HandProp?Performance.MotionName:NAME_None;
    Body.PropSample=HandProp?Performance.Frame:0;
    Body.Gear.SetNum(OfficialKit.Num()+int32(HandProp),EAllowShrinking::No);
    if (HandProp) Body.Gear.Last()=FTransform3f(HeldItem->GetRelativeTransform());
    Body.VisibleGear=0;
    for (int32 I=0; I<OfficialKit.Num(); ++I)
    {
        Body.Gear[I]=FTransform3f(OfficialKit[I]->GetRelativeTransform());
        if (OfficialKit[I]->IsVisible()) Body.VisibleGear|=uint8(1u<<I);
    }
}

void AFootballPlayerActor::PresentBody(const FFootballReplayBody& A,const FFootballReplayBody& B,
    float Weight,const FVector* LockedRoot)
{
    const auto& Near=Weight<.5f?A:B;
    SetActorHiddenInGame(!Near.Shown);
    if (!Near.Shown || !Athlete) return;
    const bool Both=A.Shown && B.Shown;
    FTransform Root=Both?FieldBroadcast::Mix(A.Root,B.Root,Weight):FTransform(Near.Root);
    if (LockedRoot) Root.SetLocation(*LockedRoot);
    SetActorTransform(Root);
    Athlete->SetRelativeTransform(Both?FieldBroadcast::Mix(A.Mesh,B.Mesh,Weight):FTransform(Near.Mesh));
    SelectionRingComp->SetVisibility(false);
    if (Near.PropMotion.IsNone() && HeldItem) HeldItem->SetVisibility(false);
    auto* Skin=CastChecked<UMatchPoseMesh>(Athlete);
    Skin->Adjust=[&](TArray<FTransform>& Bones)
    {
        if (Near.Bones.Num()!=Bones.Num()) return;
        const bool Blend=Both && A.Bones.Num()==B.Bones.Num();
        for (int32 I=0; I<Bones.Num(); ++I)
            Bones[I]=Blend?FieldBroadcast::Mix(A.Bones[I],B.Bones[I],Weight):FTransform(Near.Bones[I]);
    };
    Skin->TickAnimation(0,false);
    Skin->RefreshBoneTransforms();
    Skin->Adjust=nullptr;
    // Restore the actual equipment and grip, even when the live cue has
    // advanced from a yellow to a red card in the meantime.
    if (!Near.PropMotion.IsNone() && Near.Gear.Num()>OfficialKit.Num())
    {
        ShowProp(Near.PropMotion,Near.PropSample);
        if (HeldItem) HeldItem->SetRelativeTransform(Both && A.PropMotion==B.PropMotion ?
            FieldBroadcast::Mix(A.Gear.Last(),B.Gear.Last(),Weight):FTransform(Near.Gear.Last()));
    }
    for (int32 I=0; I<OfficialKit.Num(); ++I)
    {
        const bool Show=Near.Gear.IsValidIndex(I) && (Near.VisibleGear & (1u<<I));
        OfficialKit[I]->SetVisibility(Show);
        if (Show) OfficialKit[I]->SetRelativeTransform(Both && A.Gear.IsValidIndex(I) && B.Gear.IsValidIndex(I)?
            FieldBroadcast::Mix(A.Gear[I],B.Gear[I],Weight):FTransform(Near.Gear[I]));
    }
}

void FFieldBroadcast::ResetHistory(int32 Serial)
{
    Cut=Serial;
    Next=Size=0;
    PlaybackNet.Reset();
    LastSignal=ReleaseStep=MAX_uint32;
    Graphic={};
}

FFieldBroadcast::FFrame& FFieldBroadcast::Push(uint32 Step)
{
    if (Ring.IsEmpty()) Ring.SetNum(Capacity);
    FFrame& Out=Ring[Next];
    Out.Step=Step;
    Next=(Next+1)%Capacity;
    Size=FMath::Min(Size+1,Capacity);
    return Out;
}

const FFieldBroadcast::FFrame& FFieldBroadcast::Frame(int32 Logical) const
{
    return Ring[(Next-Size+Logical+Capacity)%Capacity];
}

void FFieldBroadcast::Sample(double Step,const FFrame*& A,const FFrame*& B,float& Weight) const
{
    int32 Lo=0,Hi=Size-1;
    while (Hi-Lo>1)
    {
        const int32 Middle=(Lo+Hi)/2;
        if (Frame(Middle).Step<=Step) Lo=Middle;
        else Hi=Middle;
    }
    A=&Frame(Lo);
    B=&Frame(Hi);
    Weight=B->Step>A->Step?float(FMath::Clamp((Step-A->Step)/double(B->Step-A->Step),0.,1.)):0.f;
}

SIZE_T FFieldBroadcast::Storage() const
{
    SIZE_T Bytes=Ring.GetAllocatedSize();
    auto CountFrame=[&](const FFrame& F)
    {
        Bytes+=F.Net.capacity()*sizeof(YSim::Vec3);
        for (const auto& A:F.Body) Bytes+=A.Gear.GetAllocatedSize()+A.Bones.GetAllocatedSize();
    };
    for (const auto& F:Ring) CountFrame(F);
    CountFrame(AtRelease);
    Bytes+=PlaybackNet.Points.capacity()*sizeof(YSim::Vec3);
    return Bytes+sizeof(FFieldBroadcast);
}

const FReviewGraphic* AFootballMatchManager::ReviewGraphic() const
{
    return ShowingReview()?&Broadcast->Graphic:nullptr;
}

float AFootballMatchManager::GetSubFadeAlpha() const
{
    if (const auto* Review=ReviewGraphic()) return Review->Fade;
    return PeriodPresentation.Active()?PeriodPresentation.Fade():SimWorld.Blackout();
}

bool AFootballMatchManager::ShowingReview() const
{
    return Broadcast.IsValid() && Broadcast->Active;
}

void AFootballMatchManager::SkipReview()
{
    if (ShowingReview()) Broadcast->Skip=true;
}

void FFieldBroadcast::Remember(const YSim::FSimMatchWorld& W)
{
    TimeAtStop=W.Clock().Ticks;
    StepAtStop=W.WorldStep();
    EventsAtStop=W.BallEventSerial();
    HomeAtStop=W.HomeGoals;
    AwayAtStop=W.AwayGoals;
    HolderAtStop=W.Ball.OwnerIdx;
    TouchAtStop=W.Ball.LastTouchPlayerIdx;
    for (int32 I=0;I<2;++I)
    {
        CardsAtStop[I][0]=W.TeamStats[I].YellowCards;
        CardsAtStop[I][1]=W.TeamStats[I].RedCards;
    }
}

bool FFieldBroadcast::Unchanged(const YSim::FSimMatchWorld& W) const
{
    for (int32 I=0;I<2;++I)
        if (CardsAtStop[I][0]!=W.TeamStats[I].YellowCards || CardsAtStop[I][1]!=W.TeamStats[I].RedCards)
            return false;
    return TimeAtStop==W.Clock().Ticks && StepAtStop==W.WorldStep() &&
        EventsAtStop==W.BallEventSerial() && HomeAtStop==W.HomeGoals && AwayAtStop==W.AwayGoals &&
        HolderAtStop==W.Ball.OwnerIdx && TouchAtStop==W.Ball.LastTouchPlayerIdx;
}

void FFieldBroadcast::RestoreCaption()
{
    Graphic.Title=InitialTitle;
    Graphic.Angle=InitialAngle;
    Graphic.Description=InitialDescription;
    Graphic.DrawLines=Graphic.Verdict=Graphic.Onside=false;
}

float FFieldBroadcast::StepTime() const
{
    if (VerdictAt>0 && Age>=VerdictAt) return 1.f/30.f;
    if (FreezeAt>0 && Age>=FreezeAt) return .16f;
    return 1.f/(30.f*Speed);
}

void AFootballMatchManager::SetReviewView(int32 Role)
{
    if (!ShowingReview() || !Broadcast->Graphic.Switchable() || Role< -1 || Role>=4) return;
    // Do not change CameraMode. The original live seat is restored on exit.
    Broadcast->ChosenView=Role;
    Broadcast->Graphic.Official=Role;
}

void AFootballMatchManager::HoldReview()
{
    if (ShowingReview()) Broadcast->Graphic.Held=!Broadcast->Graphic.Held;
}

void AFootballMatchManager::RepeatReview()
{
    if (!ShowingReview()) return;
    auto& B=*Broadcast;
    B.Age=.16f;
    B.Graphic.Held=false;
    B.RestoreCaption();
}

void AFootballMatchManager::NudgeReview(int32 Direction)
{
    if (!ShowingReview() || !Direction) return;
    auto& B=*Broadcast;
    B.Graphic.Held=true;
    B.Age=FMath::Clamp(B.Age+B.StepTime()*(Direction>0?1.f:-1.f),.16f,B.Duration-.16f);
    B.RestoreCaption();
}

void AFootballMatchManager::ToggleReplays()
{
    ReplaysEnabled=!ReplaysEnabled;
    if (ReplaysEnabled) return;
    // A paused match never reaches RecordBroadcast. Drop its cache here.
    // Let an active clip restore the live camera before discarding its data.
    if (ShowingReview()) SkipReview();
    else ReleaseBroadcast();
}

void FFieldBroadcast::RestoreCamera(ACameraActor* Camera) const
{
    if (!IsValid(Camera)) return;
    Camera->SetActorTransform(LiveCamera);
    auto* Lens=Camera->GetCameraComponent();
    Lens->SetFieldOfView(LiveFov);
    Lens->PostProcessSettings.bOverride_MotionBlurAmount=OverrideLiveBlur;
    Lens->PostProcessSettings.MotionBlurAmount=LiveMotionBlur;
}

void AFootballMatchManager::ReleaseBroadcast()
{
    if (!Broadcast) return;
    if (Broadcast->Active) Broadcast->RestoreCamera(MainCameraActor);
#if WITH_EDITOR
    if (FParse::Param(FCommandLine::Get(),TEXT("StadiumSeason")))
        UE_LOG(LogTemp,Display,TEXT("Release54 samples=%d bytes=%llu goals=%d fouls=%d lines=%d"),
            Broadcast->Size,(unsigned long long)Broadcast->Storage(),Broadcast->Count[1],Broadcast->Count[2],Broadcast->Count[3]);
#endif
    Broadcast.Reset();
}

void AFootballMatchManager::RecordBroadcast()
{
    using namespace YSim;
    using namespace FieldBroadcast;
    using K=EFieldReview;
    auto& W=SimWorld;
    if (!ReplaysEnabled || W.Shootout.Started || W.Phase==EMatchPhase::FullTime)
    {
        ReleaseBroadcast();
        return;
    }
    if (W.Phase==EMatchPhase::HalfTime || WalkOn>0.f || CastReleased || !BallActor ||
        !MainCameraActor || PlayerActors.Num()!=22 || MatchOfficials.Num()!=4) return;
#if WITH_EDITOR
    // Fixed-time test shots use their own frame schedule. Natural runs and
    // the dedicated replay check use this same production playback path.
    if (FParse::Param(FCommandLine::Get(),TEXT("Views46")) &&
        !FParse::Param(FCommandLine::Get(),TEXT("Director54"))) return;
#endif
    if (!Broadcast) Broadcast=MakeShared<FFieldBroadcast>();
    auto& B=*Broadcast;
    if (W.RestartSerial!=B.Cut) B.ResetHistory(W.RestartSerial);
    const uint32 Step=W.WorldStep();
    const uint32 Previous=B.Size?B.Frame(B.Size-1).Step:0;
    bool Release=false;
    for (const auto& L:W.Ref.Lines) Release|=L.Step>Previous && L.Passer>=0 && W.Ball.OwnerIdx<0;
    if (!B.Size || Step>=Previous+2 || (Step>Previous && (Release || W.Ref.SignalStep>Previous)))
    {
        auto& F=B.Push(Step);
        for (int32 I=0;I<22;++I)
            if (PlayerActors[I]) PlayerActors[I]->CaptureBody(F.Body[I],!PlayerActors[I]->IsHidden());
        for (int32 I=0;I<4;++I)
        {
            if (MatchOfficials[I]) MatchOfficials[I]->CaptureBody(F.Body[I+22],true);
            F.Gaze[I]=W.Ref.Crew[I].Observing?YSim::Sight::Facing(W.Ref.Crew[I]):YSim::Vec3{};
        }
        F.Ball=FTransform3f(BallActor->GetActorTransform());
        F.End=W.GoalNet.End;
        if (F.End && W.GoalNet.Touched) F.Net=W.GoalNet.Points;
        else F.Net.clear();
    }
    // Pin a release while it is inside the ring. The decision can be made
    // seconds later, after a deflection and a long run. Only the pose is
    // sampled from the render stream. Root positions, ball and lines are
    // always taken from the same immutable simulation step.
    const bool HasDecision=W.Ref.DelayedFlag || W.Ref.DisallowedGoal ||
        (W.Phase==EMatchPhase::SetPiece && Laws::OffsideReason(W.Ref.LastReason)) ||
        (W.Phase==EMatchPhase::GoalScored && W.Ref.GoalChecked);
    const auto* Evidence=HasDecision?&W.Ref.Review:&W.Ref.CloseReceipt;
    if (!HasDecision && Evidence->Involved<0 && W.Ball.OwnerIdx<0)
    {
        for (const auto& L:W.Ref.Lines)
        {
            if (L.Passer<0 || !L.Candidates) continue;
            // Keep the earlier play if an accidental contact creates two
            // sets of candidates. A deliberate intervention retires it.
            if (Evidence->Passer<0 || L.Step<Evidence->Step) Evidence=&L;
        }
    }
    if (Evidence->Passer>=0 && Evidence->Step!=B.ReleaseStep && B.Size &&
        Evidence->Step+4>=B.Frame(0).Step && Evidence->Step<=B.Frame(B.Size-1).Step)
    {
        float Weight=0;
        const FFieldBroadcast::FFrame *A,*Z;
        B.Sample(Evidence->Step,A,Z,Weight);
        B.AtRelease=Weight<.5f?*A:*Z;
        B.ReleaseStep=Evidence->Step;
    }
    if (W.RestartStage!=ERestartStage::FadeOut || W.RestartTicks>12 || B.LastSignal==W.Ref.SignalStep || B.Size<2)
        return;
    B.LastSignal=W.Ref.SignalStep;
    const auto Why=W.Ref.LastReason;
    const auto& Review=W.Ref.Review;
    const bool Checked=Laws::OffsideReason(Why) && Review.Involved>=0 && Review.Passer>=0;
    const bool Cancelled=Checked && W.Ref.DisallowedGoal;
    const bool Goal=W.Phase==EMatchPhase::GoalScored || Cancelled;
    const bool Line=Checked && !Cancelled;
    if (!Goal && !Line && !Laws::ReviewableFoul(Why)) return;
    B.Graphic={};
    auto& G=B.Graphic;
    G.Cancelled=Cancelled;
    G.Kind=Checked?K::Line:Goal?K::Goal:K::Foul;
    B.Key=Line?Review.Step:W.Ref.SignalStep;
    int32 Offender=-1, Victim=-1;
    bool MajorContact=false;
    if (Line)
    {
        G.Line=Review;
        G.Title=TEXT("越位回放   ·   助理裁判举旗");
        G.Angle=TEXT("出球瞬间");
        FString Detail=UTF8_TO_TCHAR(Laws::Description(Why));
        if (Review.Affected>=0)
            Detail+=FString(TEXT("，影响"))+UTF8_TO_TCHAR(W.Players[Review.Affected].Profile.Name.c_str());
        if (Review.ViaKind==Laws::Intervention::Save) Detail+=TEXT("，救球后仍越位");
        if (Review.ViaKind==Laws::Intervention::Deflection) Detail+=TEXT("，折射后仍越位");
        G.Description=FString::Printf(TEXT("%s   ·   %s   ·   站位估算"),
            UTF8_TO_TCHAR(W.Players[Review.Involved].Profile.Name.c_str()),*Detail);
        B.Anchor=World(Review.Players[Review.Involved]);
    }
    else if (Goal)
    {
        B.ScoringEnd=W.GoalNet.End?W.GoalNet.End:(W.SetPieceTeam==1?W.HomeAttackDir:-W.HomeAttackDir);
        B.Anchor=FVector(5250.*B.ScoringEnd,0,110.);
        G.Title=TEXT("进球回放");
        G.Angle=TEXT("门前机位");
        for (auto It=W.Timeline.rbegin();It!=W.Timeline.rend();++It)
            if (It->Type=="GOAL") { G.Description=UTF8_TO_TCHAR(It->Commentary.c_str()); break; }
    }
    else
    {
        G.Title=TEXT("犯规回放");
        G.Angle=TEXT("场边机位");
        G.Description=UTF8_TO_TCHAR(Laws::Description(Why));
        B.Anchor=World(W.SetPieceSpot);
        // A recalled foul belongs to the original contact, not the whistle.
        for (auto It=W.Ref.Log.rbegin(); It!=W.Ref.Log.rend(); ++It)
        {
            if (It->F.Why!=Why || It->Period!=W.Half ||
                (It->Outcome!=Laws::Call::Stop && It->Outcome!=Laws::Call::Recall)) continue;
            B.Key=It->F.Step;
            Offender=It->F.Offender;
            Victim=It->F.Victim;
            MajorContact=It->F.Penalty || It->F.Serious ||
                (Offender>=0 && (W.Ref.SentThisStop&(1<<Offender)));
            B.Anchor=World(It->F.At);
            if (It->F.Arm.Part!=Laws::ArmPart::None)
            {
                const auto& Arm=It->F.Arm;
                B.Anchor=World(Arm.Point);
                G.Description+=FString::Printf(TEXT("   ·   %s%s%s（估算）"),
                    Arm.Side>0?TEXT("右"):TEXT("左"),UTF8_TO_TCHAR(Laws::ArmName(Arm.Part)),
                    Arm.Enlarged?TEXT("外展"):TEXT("触球"));
            }
            if (It->Outcome==Laws::Call::Recall)
                G.Description+=FString(TEXT("   ·   回吹，"))+UTF8_TO_TCHAR(Laws::BenefitName(It->F.Benefit));
            if (It->F.Penalty) G.Title=TEXT("犯规回放   ·   点球");
            if (It->F.Offender>=0) G.Description=FString(UTF8_TO_TCHAR(W.Players[It->F.Offender].Profile.Name.c_str()))+
                TEXT("   ·   ")+G.Description;
            break;
        }
    }
    if (bKeyReplaysOnly && !Goal && !Line && !MajorContact) return;
    const uint32 Available=B.Frame(0).Step;
    // If the collision itself is absent, leave the actual whistle shot in
    // place. A late pose cannot stand in for the contact being reviewed.
    if (!Line && B.Key+4<Available) return;
    const bool HasPinned=B.ReleaseStep==Review.Step &&
        FMath::Abs(int64(B.AtRelease.Step)-int64(Review.Step))<=6;
    const bool HasSample=Review.Step>=Available && Review.Step<=B.Frame(B.Size-1).Step;
    G.Diagram=!HasPinned && !HasSample;
    G.ReleaseOnly=HasPinned && !HasSample;
    B.Key=FMath::Clamp(B.Key,B.Frame(0).Step,B.Frame(B.Size-1).Step);
    const uint32 Lead=Goal?196u:Line?77u:85u;
    B.First=FMath::Max(B.Frame(0).Step,B.Key>Lead?B.Key-Lead:0u);
    B.Last=FMath::Min(B.Frame(B.Size-1).Step,B.Key+(Line?0u:Goal?53u:36u));
    G.MissingLead=B.First==Available && B.Key-Available<Lead;
    if (Line && !HasSample)
        B.First=B.Last=B.Key=Review.Step;
    B.Speed=Line?.82f:Goal?.77f:.64f;
    B.Still=Line?2.85f:Goal?.18f:.22f;
    B.Duration=(B.Last-B.First)/(60.f*B.Speed)+B.Still+.32f;
    B.FreezeAt=B.VerdictAt=B.RefereeAt=0;
    B.ChosenView=-2; // no manual selection
    if (Cancelled || (Goal && W.Ref.GoalChecked && Review.Involved>=0 && Review.Passer>=0))
    {
        G.Line=Review;
        G.Title=Cancelled?TEXT("进球回放   ·   VAR 核查"):TEXT("进球回放   ·   站位核对");
        G.Description=FString(UTF8_TO_TCHAR(W.Players[Review.Involved].Profile.Name.c_str()))+
            TEXT("   ·   核对传球瞬间的站位");
        B.FreezeAt=B.Duration;
        B.Duration+=2.72f;
        // The decision shot uses the same measured on-field gesture that
        // followed the whistle. Choose a clear reverse angle once, so passing
        // players cannot cause a camera jump in the middle of the signal.
        if (Cancelled && W.Ref.CardSignals.empty() && B.Frame(B.Size-1).Step>=B.Key+143)
        {
            const auto& End=B.Frame(B.Size-1);
            const FTransform Referee(End.Body[22].Root);
            const auto Pivot=Referee.GetLocation();
            const auto Facing=Referee.GetRotation().RotateVector(FVector::ForwardVector).GetSafeNormal2D();
            double Best=-1.;
            for (double Angle:{12.,-12.,27.,-27.,43.,-43.,0.,61.,-61.})
            {
                const auto Offset=Facing.RotateAngleAxis(Angle,FVector::UpVector)*387.;
                const FVector Eye=Pivot+Offset;
                if (FMath::Abs(Eye.X)>5580. || FMath::Abs(Eye.Y)>3610.) continue;
                double Clear=100.-FMath::Abs(Angle)*.23;
                for (int32 I=0; I<22;++I)
                {
                    if (!End.Body[I].Shown) continue;
                    const FVector Gap=FVector(End.Body[I].Root.GetLocation())-Pivot;
                    const double Depth=FVector::DotProduct(Gap,Offset)/Offset.SizeSquared();
                    if (Depth<=0. || Depth>1.11) continue;
                    const double Distance=(Gap-Offset*Depth).Size2D();
                    Clear=FMath::Min(Clear,Distance+25.*Depth);
                }
                if (Clear>Best) { B.VerdictOffset=Offset; Best=Clear; }
            }
            if (Best>0. && End.Body[22].Shown)
            {
#if WITH_EDITOR
                if (FParse::Param(FCommandLine::Get(),TEXT("StadiumSeason")))
                {
                    int32 Samples=0,Complete=0;
                    for (int32 I=0;I<B.Size;++I)
                    {
                        const auto& Pose=B.Frame(I);
                        if (Pose.Step<B.Key+10 || Pose.Step>B.Key+143) continue;
                        ++Samples;
                        if ((Pose.Body[22].VisibleGear&7)==7) ++Complete;
                    }
                    UE_LOG(LogTemp,Display,TEXT("Verdict54 samples=%d fullyEquipped=%d"),Samples,Complete);
                }
#endif
                B.VerdictAt=B.Duration;
                B.Duration+=2.54f;
            }
        }
    }
    if (Goal)
    {
        ReplayLens::GoalAngles Options;
        int32 Width=0,Height=0;
        if (auto* PC=GetWorld()->GetFirstPlayerController()) PC->GetViewportSize(Width,Height);
        const float Aspect=Height>0 && Width>0?float(Width)/Height:16.f/9.f;
        for (int32 N=0; N<B.Size; ++N)
        {
            const auto& Sample=B.Frame(N);
            if (Sample.Step<B.First || Sample.Step>B.Key) continue;
            const float Progress=(.16f+(Sample.Step-B.First)/(60.f*B.Speed))/B.Duration;
            Options.Add(Metres(FVector(Sample.Ball.GetLocation())),B.ScoringEnd,Progress,Aspect);
        }
        B.GoalSide=Options.Choose();
    }
    else if (!Line)
    {
        const Vec3 Spot=Metres(B.Anchor);
        const auto Nearest=[&](uint32 Stamp)->const FFieldBroadcast::FFrame& {
            const FFieldBroadcast::FFrame *A,*Z;
            float Alpha=0;
            B.Sample(Stamp,A,Z,Alpha);
            return Alpha<.5f?*A:*Z;
        };
        // The physical step can precede the first rendered collision pose.
        // Read the visible shoulder separation just after the impact as
        // well as at the decision step. Keep this viewpoint through the cut.
        const auto& Hit=Nearest(FMath::Min(B.Key+4,B.Last));
        const auto PairAt=[&](const FFieldBroadcast::FFrame& Sample)
        {
            const auto Position=[&](int32 I,Vec3 Fallback)
            {
                return I>=0 && I<22 && Sample.Body[I].Shown?
                    Metres(FVector(Sample.Body[I].Root.GetLocation())):Fallback;
            };
            const Vec3 First=Position(Offender,Spot);
            return ReplayLens::Pair{First,Position(Victim,First)};
        };
        std::array<Vec3,26> Bodies{};
        uint32 Visible=0;
        for (int32 N=0;N<26;++N)
        {
            if (!Hit.Body[N].Shown) continue;
            Visible|=1u<<N;
            Bodies[N]=Metres(FVector(Hit.Body[N].Root.GetLocation()));
        }
        const auto Touch=PairAt(Hit);
        B.ContactLens=ReplayLens::Contact(Spot,PairAt(Nearest(B.First)),Touch,Bodies,Visible,Offender,Victim,
            PairAt(Nearest(B.Key)),PairAt(Nearest(FMath::Min(B.Key+8,B.Last))));
        // For a penalty or sending-off the audience can see the same contact
        // from the referee. Skip this cut if a third player screens the duel,
        // or the official is too near/far for it to be clear.
        if (MajorContact && B.Key>=B.First+24 && Victim>=0 && Offender>=0 && (Visible&(1u<<22)) &&
            Vec3::Dot2D(Hit.Gaze[0],(Touch.Mid()-Bodies[22]).Norm2D())>.87f &&
            ReplayLens::ClearSight(Bodies[22],Touch,Bodies,Visible,Offender,Victim))
        {
            B.RefereeAt=B.Duration;
            B.RefereeFirst=FMath::Max(B.First,B.Key-std::min(44u,B.Key));
            B.Duration+=.30f+float(B.Last-B.RefereeFirst)/(60.f*B.Speed);
        }
#if WITH_EDITOR
        if (FParse::Param(FCommandLine::Get(),TEXT("StadiumSeason")) && Victim>=0 && Offender>=0)
        {
            const auto Test=B.ContactLens.View(Spot,0.f,.58f,16.f/9.f);
            const auto Shoulder=[&](Vec3 P){ P.Z+=1.38f;return ReplayLens::Project(Test,P,16.f/9.f).X; };
            UE_LOG(LogTemp,Display,TEXT("Pair54 offender=%d victim=%d key=%u view=%u distance=%.3f separation=%.4f"),
                Offender,Victim,B.Key,Hit.Step,(Touch.Second-Touch.First).Len2D(),
                FMath::Abs(Shoulder(Touch.First)-Shoulder(Touch.Second)));
        }
#endif
    }
    B.InitialTitle=G.Title; B.InitialAngle=G.Angle; B.InitialDescription=G.Description;
#if WITH_EDITOR
    if (G.Line.Passer>=0 && FParse::Param(FCommandLine::Get(),TEXT("Report54")))
        UE_LOG(LogTemp,Display,TEXT("Evidence60 step=%u pinned=%u pose=%u contact=%u signal=%u actor=%d via=%d affected=%d"),
            G.Line.Step,B.ReleaseStep,B.AtRelease.Step,G.Line.InvolvedAt,W.Ref.SignalStep,
            G.Line.Involved,G.Line.Via,G.Line.Affected);
#endif
    B.Age=0; B.Skip=false; B.Active=true;
    G.Fade=1;
    B.LiveCamera=MainCameraActor->GetActorTransform();
    const auto* Lens=MainCameraActor->GetCameraComponent();
    B.LiveFov=Lens->FieldOfView;
    B.OverrideLiveBlur=Lens->PostProcessSettings.bOverride_MotionBlurAmount;
    B.LiveMotionBlur=Lens->PostProcessSettings.MotionBlurAmount;
    B.Remember(W);
    ++B.Count[static_cast<int32>(G.Kind)];
    DiscardMatchInput();
#if WITH_EDITOR
    if (FParse::Param(FCommandLine::Get(),TEXT("StadiumSeason")))
        UE_LOG(LogTemp,Display,TEXT("Review54 begin kind=%d cut=%d first=%u key=%u last=%u tick=%d world=%u seconds=%.2f samples=%d"),
            int(G.Kind),B.Cut,B.First,B.Key,B.Last,B.TimeAtStop,B.StepAtStop,B.Duration,B.Size);
#endif
}

bool AFootballMatchManager::PresentBroadcast(float DeltaSeconds)
{
    using namespace FieldBroadcast;
    if (!ShowingReview()) return false;
    auto& B=*Broadcast;
    auto& G=B.Graphic;
    if (!G.Held) B.Age+=FMath::Max(0.f,DeltaSeconds);
    if (B.Skip || B.Age>=B.Duration || !MainCameraActor || !BallActor)
    {
#if WITH_EDITOR
        if (FParse::Param(FCommandLine::Get(),TEXT("StadiumSeason")))
            UE_LOG(LogTemp,Display,TEXT("Review54 end kind=%d skip=%d tick=%d world=%u stable=%d"),
                int(G.Kind),int(B.Skip),SimWorld.Clock().Ticks,SimWorld.WorldStep(),
                int(B.Unchanged(SimWorld)));
#endif
        B.RestoreCamera(MainCameraActor);
        B.Active=false;
        B.Graphic={};
        DiscardMatchInput();
        if (!ReplaysEnabled) ReleaseBroadcast();
        return false;
    }
    // The fixed-step game and its sound/event consumers do not run here.
    // Playback draws only the sampled cast, net and ball.
    const float Seconds=FMath::Max(0.f,B.Age-.16f);
    G.Verdict=B.VerdictAt>0 && B.Age>=B.VerdictAt;
    const bool Confirm=!G.Verdict && B.FreezeAt>0 && B.Age>=B.FreezeAt;
    if (G.Verdict && G.Angle!=TEXT("主裁判"))
    {
        G.Title=TEXT("越位　进球无效");
        G.Angle=TEXT("主裁判");
        G.Description=TEXT("取消进球　·　防守方间接任意球");
    }
    if (Confirm && !G.DrawLines)
    {
        G.Onside=!G.Cancelled;
        G.Title=G.Cancelled?TEXT("VAR   越位，进球无效"):TEXT("核查完成   ·   进球有效");
        G.Angle=TEXT("出球瞬间");
        const float Gap=FMath::Abs(G.Line.Line-G.Line.Edge[G.Line.Involved]);
        const FString Result=G.Cancelled?TEXT("越位"):TEXT("未越位");
        const FString Distance=Gap<.15f ? FString(TEXT("两线接近，位置为估算")) :
            FString::Printf(TEXT("估计相距 %.1f 米"),Gap);
        G.Description=FString::Printf(TEXT("%s   ·   %s   ·   %s"),
            UTF8_TO_TCHAR(SimWorld.Players[G.Line.Involved].Profile.Name.c_str()),*Result,*Distance);
    }
    const bool SecondAngle=B.RefereeAt>0 && B.Age>=B.RefereeAt;
    const double Step=SecondAngle?FMath::Min(double(B.Last),B.RefereeFirst+60.*B.Speed*
        FMath::Max(0.f,B.Age-B.RefereeAt-.15f)):
        G.Verdict?double(B.Key)+60.*(B.Age-B.VerdictAt):
        Confirm?double(G.Line.Step):FMath::Min(double(B.Last),B.First+double(Seconds)*60.*B.Speed);
    const bool Line=(G.Kind==EFieldReview::Line && !G.Cancelled) || Confirm;
    const bool Goal=G.Kind==EFieldReview::Goal || G.Cancelled;
    G.DrawLines=Confirm || (Line && Step>=double(B.Key)-.01);
    G.Official=G.Switchable() ? (B.ChosenView==-2?(SecondAngle?0:-1):B.ChosenView) : -1;
    G.SightBlocked=G.AwayFromAction=false;
    G.Progress=FMath::Clamp(B.Age/B.Duration,0.f,1.f);
    G.Fade=1.f-FMath::SmoothStep(0.f,.16f,FMath::Min(B.Age,B.Duration-B.Age));
    if (B.VerdictAt>0) G.Fade=FMath::Max(G.Fade,1.f-FMath::SmoothStep(0.f,.13f,FMath::Abs(B.Age-B.VerdictAt)));
    if (B.FreezeAt>0) G.Fade=FMath::Max(G.Fade,1.f-FMath::SmoothStep(0.f,.13f,FMath::Abs(B.Age-B.FreezeAt)));
    if (B.RefereeAt>0) G.Fade=FMath::Max(G.Fade,1.f-FMath::SmoothStep(0.f,.13f,FMath::Abs(B.Age-B.RefereeAt)));
    if (G.Held) G.Fade=0.f;
    const FFieldBroadcast::FFrame *A,*Z;
    float Alpha;
    if (G.DrawLines && !G.Diagram && B.ReleaseStep==G.Line.Step &&
        FMath::Abs(int64(B.AtRelease.Step)-int64(G.Line.Step))<=6)
    {
        A=Z=&B.AtRelease;
        Alpha=0;
    }
    else B.Sample(Step,A,Z,Alpha);
    for (int32 I=0; I<22; ++I)
    {
        if (!PlayerActors.IsValidIndex(I) || !PlayerActors[I]) continue;
        if (G.DrawLines && G.Diagram) { PlayerActors[I]->SetActorHiddenInGame(true); continue; }
        const FVector AnchorPosition=G.DrawLines?World(G.Line.Players[I]):FVector::ZeroVector;
        PlayerActors[I]->PresentBody(A->Body[I],Z->Body[I],Alpha,G.DrawLines?&AnchorPosition:nullptr);
        if (G.DrawLines && !(G.Line.Active&(1u<<I))) PlayerActors[I]->SetActorHiddenInGame(true);
    }
    for (int32 I=0; I<MatchOfficials.Num(); ++I)
        if (MatchOfficials[I])
        {
            if (G.DrawLines && G.Diagram) MatchOfficials[I]->SetActorHiddenInGame(true);
            else MatchOfficials[I]->PresentBody(A->Body[I+22],Z->Body[I+22],Alpha);
        }
    FTransform Football=Mix(A->Ball,Z->Ball,Alpha);
    if (G.DrawLines) Football.SetLocation(World(G.Line.Ball));
    const FVector At=Football.GetLocation();
    const auto& F=Alpha<.5f?*A:*Z;
    auto& Net=B.PlaybackNet;
    Net.Reset();
    Net.End=G.DrawLines?0:F.End; Net.Touched=Net.End && !F.Net.empty();
    if (Net.Touched)
    {
        if (A->End==Z->End && A->Net.size()==Z->Net.size())
        {
            Net.Points.resize(A->Net.size());
            for (size_t I=0; I<A->Net.size(); ++I) Net.Points[I]=A->Net[I]+(Z->Net[I]-A->Net[I])*Alpha;
        }
        else Net.Points=F.Net;
    }
    YSim::FSimBall Ball;
    Ball.Pos={float(.01*At.X),float(.01*At.Y),float(.01*At.Z)};
    BallActor->SyncFromSim(Ball,0,&Net);
    BallActor->SetActorTransform(Football);

    FVector Eye,Aim;
    float Fov=64.f;
    int32 W=0,H=0;
    if (auto* PC=GetWorld()->GetFirstPlayerController()) PC->GetViewportSize(W,H);
    const double Aspect=(W>0 && H>0)?double(W)/double(H):16./9.;
    if (G.Official>=0 && MatchOfficials.IsValidIndex(G.Official) && MatchOfficials[G.Official])
    {
        auto* Observer=MatchOfficials[G.Official].Get();
        Observer->SetActorHiddenInGame(true);
        // Replay the actual recorded look. Neither a late assistant nor a
        // blocked referee can be turned into a synthetic clear camera.
        const auto Root=Metres(Observer->GetActorLocation());
        const auto Axis=A->Gaze[G.Official]*(1.f-Alpha)+Z->Gaze[G.Official]*Alpha;
        const auto Action=Goal?Metres(At):Metres(B.Anchor);
        auto View=YSim::ReplayLens::FromOfficial(Root,G.Official,Action,float(Aspect),Goal);
        if (Axis.Len2D()>.2f)
        {
            const auto Face=Axis.Norm2D();
            View.Eye=Root+YSim::Vec3(0,0,YSim::Sight::EyeHeight(G.Official))+Face*.14f;
            View.Eye.X=FMath::Clamp(View.Eye.X,-56.1f,56.1f);
            View.Eye.Y=FMath::Clamp(View.Eye.Y,-36.5f,36.5f);
            View.Aim=View.Eye+Axis*9.f;
            View.Fov=YSim::ReplayLens::Widescreen(G.Official==0?91.f:84.f,float(Aspect));
            const auto Target=Goal?YSim::Sight::Focus(Action):Action+YSim::Vec3(0,0,.87f);
            const auto Screen=YSim::ReplayLens::Project(View,Target,float(Aspect));
            G.AwayFromAction=Screen.Z<=0.f || FMath::Abs(Screen.X)>1.f || FMath::Abs(Screen.Y)>1.f;
            const float Range=(Target-View.Eye).Len2D();
            const auto Ray=(Target-View.Eye)*(1.f/FMath::Max(.01f,Range));
            for (int32 J=0;J<22 && !G.AwayFromAction && !G.SightBlocked;++J)
            {
                if (!PlayerActors[J] || PlayerActors[J]->IsHidden()) continue;
                const auto Gap=Metres(PlayerActors[J]->GetActorLocation())-View.Eye;
                const float Along=YSim::Vec3::Dot2D(Gap,Ray);
                const float Height=Ray.Z*Along-Gap.Z;
                if (Along<.13f || Along>Range-1.05f || Height<0.f || Height>1.86f) continue;
                G.SightBlocked=(Gap-Ray*Along).Len2D()<(Height>1.58f?.17f:.28f);
            }
        }
        Eye=World(View.Eye);
        Aim=World(View.Aim);
        Fov=View.Fov;
    }
    else if (G.Verdict)
    {
        const auto Pivot=MatchOfficials[0]->GetActorLocation();
        Aim=Pivot+FVector(0,0,129.);
        Eye=Pivot+B.VerdictOffset+FVector(0,0,149.);
        Fov=float(FMath::RadiansToDegrees(2.*FMath::Atan(FMath::Max(.77,.435*Aspect)*.52)));
    }
    else if (Line)
    {
        const auto Survey=YSim::ReplayLens::Offside(G.Line,float(Aspect));
        Eye=World(Survey.View.Eye);
        Aim=World(Survey.View.Aim);
        Fov=Survey.View.Fov;
        G.FirstY=Survey.FirstY;
        G.LastY=Survey.LastY;
        G.Toward=Survey.Toward;
    }
    else
    {
        const float Before=float((double(B.Key)-Step)/FMath::Max(1u,B.Key-B.First));
        const auto View=Goal?YSim::ReplayLens::Goal(Metres(At),B.ScoringEnd,B.GoalSide,G.Progress,float(Aspect)):
            B.ContactLens.View(Metres(B.Anchor),Before,G.Progress,float(Aspect));
        Eye=World(View.Eye);
        Aim=World(View.Aim);
        Fov=View.Fov;
    }
    Eye.X=FMath::Clamp(Eye.X,-5610.,5610.);
    Eye.Y=FMath::Clamp(Eye.Y,-3650.,3650.);
    MainCameraActor->SetActorLocationAndRotation(Eye,(Aim-Eye).Rotation());
    auto* Lens=MainCameraActor->GetCameraComponent();
    Lens->SetFieldOfView(Fov);
    Lens->PostProcessSettings.bOverride_MotionBlurAmount=true;
    Lens->PostProcessSettings.MotionBlurAmount=G.DrawLines?0.f:.023f;
    return true;
}

void AFootballMatchManager::ReleaseFieldCast()
{
    ReleaseBroadcast();
    if (CastReleased) return;
    CastReleased=true;
    ClearMatchSignals();
    for (auto& O:MatchOfficials) if (IsValid(O)) O->Destroy();
    MatchOfficials.Empty(); bOfficialsReady=false;
    for (auto& P:PlayerActors) if (IsValid(P)) P->Destroy();
    PlayerActors.Empty();
    if (IsValid(BallActor))
    {
        BallActor->RestNet();
        BallActor->Destroy();
    }
    BallActor=nullptr;
    PeriodPresentation.Actors={};
    PeriodPresentation.Actors.shrink_to_fit();
    PeriodPresentation.Flight={};
    ContactStage={};
    SurfaceSky.Reset();
    LastDecisionStep=LastWhistleCue=0;
    PenaltyCamera=false;
    // A player or official index belongs only to this fixture. Fixed
    // spectator positions and the replay preference can carry across.
    if (CameraMode>=5) CameraMode=0;
    CameraTarget.Select(SimWorld,-1);
    TrackingNotice.Reset();
    TrackingNoticeLeft=0;
    DiscardMatchInput();
    SubBannerQueue.Empty();
    LiveSlots.Empty();
    LiveBenchOwnedIdx.Empty();
    LiveSlotOwnedIdx.Empty();
    LiveSubbedOutOwnedIdx.Empty();
    for (auto& Seen:UsedNumbers) Seen.Empty();
    FMemory::Memzero(MatchNumbers,sizeof(MatchNumbers));
    LogPolicyMatchSummary(TEXT("field_release"));
    SimWorld.ReleasePlaybackData();
    ClearMatchPolicy();
#if WITH_EDITOR
    if (FParse::Param(FCommandLine::Get(),TEXT("Report54")) && SimWorld.Phase==YSim::EMatchPhase::FullTime)
        SaveFieldResult(true);
    if (FParse::Param(FCommandLine::Get(),TEXT("StadiumSeason")))
        UE_LOG(LogTemp,Display,TEXT("Cast54 officials=%d players=%d ball=%d tape=%d states=%d events=%llu timeline=%d stats=%d score=%d-%d rig=%d policy=%d shirts=%d"),
            MatchOfficials.Num(),PlayerActors.Num(),int(BallActor!=nullptr),int(Broadcast.IsValid()),
            int(PeriodPresentation.Actors.size()),(unsigned long long)SimWorld.BallEventSerial(),
            int(SimWorld.Timeline.size()),int(SimWorld.PlayerStats.size()),SimWorld.HomeGoals,SimWorld.AwayGoals,int(AFootballPlayerActor::HasOfficialRig()),
            int(PolicyModel || HybridPolicy || AnalyticPolicy || SimWorld.Config.Policy),
            UsedNumbers[0].Num()+UsedNumbers[1].Num());
#endif
}

void AFootballMatchManager::ResetFieldSession()
{
    if (CurrentMode==EAppViewMode::Live3DMatch) ReleaseFieldCast();
    ReleaseBroadcast();
    CastReleased=false; bOfficialsReady=false;
    PeriodPresentation={};
    BoardPresentation={};
    PenaltyCamera=false;
    LastDecisionStep=LastWhistleCue=0;
    LastCamera=LastCut=-1;
    DiscardMatchInput();
    for (int32 I=0;I<22;++I) RenderedStrike[I]=RenderedSkill[I]=0;
}
