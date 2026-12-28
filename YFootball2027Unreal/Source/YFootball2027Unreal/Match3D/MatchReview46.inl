#include "EngineUtils.h"
#include "Match3D/FootballGoal.h"
#include "Misc/App.h"
#include "HAL/IConsoleManager.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#include "Match3D/BernabeuCapture.h"
#include "Match3D/RefereeReview.inl"
#include "Match3D/MatchReuse60.inl"

void AFootballMatchManager::RestorePacing60()
{
    if (PacingOriginal60<0) return;
    if (auto* Var=IConsoleManager::Get().FindConsoleVariable(TEXT("r.OneFrameThreadLag")))
        Var->SetWithCurrentPriority(PacingOriginal60);
    PacingOriginal60=-1;
    PacingWindow60=-1;
}

// Editor-only, offline, read-only game audit. No changes to a save or map.
void AFootballMatchManager::ReviewMatch46()
{
    using namespace YSim;
    const auto& W=SimWorld;
    const auto Stage=W.RestartStage;
    const int Frame=++Match46Frame;
    const bool Pilot=FParse::Param(FCommandLine::Get(),TEXT("Views46"));
    static const bool TimingOnly=FParse::Param(FCommandLine::Get(),TEXT("NoMatchScreens59"));
    auto Shot=[&](FString Name) {
        if (TimingOnly && !Pilot) return;
        UE_LOG(LogTemp,Display,TEXT("View46 %s frame=%d half=%d time=%.3f added=%d mode=%d cut=%d stage=%d opacity=%.2f eye=%s aim=%s fov=%.2f"),
            *Name, Frame,W.Half,W.MatchMinutes,W.AddedSeconds(),LastCamera,W.RestartSerial,int(Stage),GetSubFadeAlpha(),
            *SmoothCamLoc.ToCompactString(),*SmoothCamLook.ToCompactString(),MainCameraActor->GetCameraComponent()->FieldOfView);
        BernabeuCapture::Request(FString(TEXT("M46_"))+Name);
    };
    if (Frame==1)
    {
        Match46Start=FPlatformTime::Seconds();
        // Measure the long painted strips in the actual level, independently
        // of the simulation constants or the size of the grass beyond the lines.
        for (TActorIterator<AStaticMeshActor> It(GetWorld());It;++It)
        {
            auto* Component=It->GetStaticMeshComponent();
            UStaticMesh* Surface=Component->GetStaticMesh();
            if (!Surface || Surface->GetFName()!=TEXT("MatchPitch")) continue;
            if (FMeshDescription* Source=Surface->GetMeshDescription(0))
            {
                const auto Slots=FStaticMeshAttributes(*Source).GetPolygonGroupMaterialSlotNames();
                FBox Lines(ForceInit);
                for (FTriangleID ID:Source->Triangles().GetElementIDs())
                {
                    if (Slots[Source->GetTrianglePolygonGroup(ID)]!=TEXT("pitch_line_white")) continue;
                    FBox Strip(ForceInit);
                    for (auto Vertex:Source->GetTriangleVertices(ID))
                        Strip+=Component->GetComponentTransform().TransformPosition(FVector(Source->GetVertexPosition(Vertex)));
                    if (Strip.GetSize().X>8000 || Strip.GetSize().Y>6000) Lines+=Strip.GetCenter();
                }
                UE_LOG(LogTemp,Display,TEXT("Size46 lines_cm=%.2fx%.2f centre=%s"),
                       Lines.GetSize().X,Lines.GetSize().Y,*Lines.GetCenter().ToString());
            }
        }
        for (TActorIterator<AFootballGoal> G(GetWorld());G;++G)
            UE_LOG(LogTemp,Display,TEXT("Size46 goal=%s scale=%s"),*G->GetActorLocation().ToString(),*G->GetActorScale3D().ToString());
        for (TActorIterator<AFootballPitchActor> A(GetWorld());A;++A)
            UE_LOG(LogTemp,Display,TEXT("Size46 pitch=%s scale=%s"),*A->GetActorLocation().ToString(),*A->GetActorScale3D().ToString());
    }
    if (Frame%150==1 || (W.Phase==EMatchPhase::FullTime && Frame%10==0))
        UE_LOG(LogTemp,Display,TEXT("Time46 frame=%d phase=%d half=%d time=%.4f added=%d ticks=%d lost=%d board=%d target=%d cut=%d wall=%.3f"),
            Frame,int(W.Phase),W.Half,W.MatchMinutes,W.AddedSeconds(),W.Clock().Ticks,W.Clock().Lost,W.Clock().Announced,
            W.Clock().Target,W.RestartSerial,FPlatformTime::Seconds()-Match46Start);
    if (Pilot && FParse::Param(FCommandLine::Get(),TEXT("Officials54")))
    {
        if (WalkOn>0) { Match46Frame=1; return; }
        ReviewOfficials(Frame);
        return;
    }
    if (Pilot)
    {
        if (WalkOn>0)
        {
            if (WalkOn>1.97f && WalkOn<2.01f) Shot(TEXT("opening"));
            Match46Frame=1;
            return;
        }
        const int Cycle=Frame/36;
        const int Modes[]={0,1,2,3,14,19};
        if (Cycle<6)
        {
            if (Frame%36==0) SetCameraMode(Modes[Cycle]);
            if (Frame%36==30) Shot(FString::Printf(TEXT("camera%d"),Modes[Cycle]));
        }
        if (Frame==216) { SetCameraMode(0); SetPaused(true); }
        if (Frame==232) Shot(TEXT("pause"));
        if (Frame==245) SetPaused(false);
        if (Frame>=251 && Frame<465)
        {
            static int LastName=-1, Labels=0, Previous=-1;
            const auto Pair=MatchNamePair(W);
            if (Pair[0]>=0 && Pair[1]>=0 && Labels<5 &&
                (Pair[0]!=Previous || Frame>LastName+55) && Frame>LastName+12)
            {
                Previous=Pair[0];
                LastName=Frame;
                UE_LOG(LogTemp,Display,TEXT("Names46 take=%d owner=%d nearest=%d holder=%s marker=%s"),
                    Labels,Pair[0],Pair[1],UTF8_TO_TCHAR(W.Players[Pair[0]].Profile.Name.c_str()),
                    UTF8_TO_TCHAR(W.Players[Pair[1]].Profile.Name.c_str()));
                Shot(FString::Printf(TEXT("names%d"),Labels++));
            }
        }
        // Only the review shortens the time between these two sequences.
        // The signal, six-second hold, player animation and HUD are production code.
        const int Closing=Frame-(465+6*216);
        if (Closing>=0)
        {
            if (Closing==0) SetCameraMode(0);
            const bool Final=Closing>=390;
            const int N=Closing-(Final?390:30);
            if (N==0)
            {
                SimWorld.ReviewPeriodEnd();
                PeriodPresentation.Update(W,0,{-42,38,0});
            }
            if (N==6 || N==72 || N==121 || N==170 || N==179 || N==186 || N==195 || N==201 || N==225)
            {
                const FString Key=FString::Printf(TEXT("close%d_%03d"),W.Half,N);
                int Walkers=0,Salutes=0;
                for (const auto& P:PeriodPresentation.Actors)
                {
                    if (P.bSentOff || !PlayerActors.IsValidIndex(P.Index) || !PlayerActors[P.Index]) continue;
                    const auto Pose=PlayerActors[P.Index]->CurrentPresentation();
                    if (Pose==TEXT("StrideWalk0")) ++Walkers;
                    if (Pose==TEXT("CheerHeart") || Pose==TEXT("CheerSweep")) ++Salutes;
                }
                UE_LOG(LogTemp,Display,TEXT("Closing46 half=%d frame=%d age=%.3f clock=%d fade=%.3f waiting=%d walk=%d salute=%d"),
                    W.Half,N,PeriodPresentation.Age,W.Clock().Ticks,GetSubFadeAlpha(),int(WaitingForPeriodPanel()),Walkers,Salutes);
                Shot(Key);
            }
            if (N==238)
            {
                if (Final) { FPlatformMisc::RequestExit(false); return; }
                SimWorld.IntervalTicks=0;
                SimWorld.ResumeSecondHalf();
            }
            return;
        }
        if (Frame>=465)
        {
            const int Case=(Frame-465)/216;
            const int N=(Frame-465)%216;
            // One additional run with the selectable tracking camera, so the
            // post-whistle walk and the thrower's hands are readable up close.
            if (Case==4 && N==208) SetCameraMode(14);
            if (Case==5 && N==91 && W.Ball.OwnerIdx>=0) SetCameraMode(5+W.Ball.OwnerIdx);
            if (N==0)
            {
                if (Case==0)
                {
                    FString Error;
                    for (const auto Bench:LiveBenchOwnedIdx)
                        if (QueueHomeSub(6,Bench,Error)) break;
                    UE_LOG(LogTemp,Display,TEXT("Sub46 queued=%d last=%s"),int(W.HasPendingSubs()),*Error);
                }
                static const ESetPieceType Types[]={ESetPieceType::ThrowIn,ESetPieceType::CornerKick,
                    ESetPieceType::FreeKick,ESetPieceType::FreeKick,ESetPieceType::GoalKick,ESetPieceType::ThrowIn};
                static const Vec3 Spots[]={{13,34,BallRadius},{51.9f,33.4f,BallRadius},{28,5,BallRadius},
                    {41.5f,0,BallRadius},{-47,3.5f,BallRadius},{-6,-34,BallRadius}};
                SimWorld.ReviewDecision(Types[Case],0,Spots[Case],Case==3);
            }
            if (N==36 || N==94 || N==128 || N==152 || N==176 || N==186 || N==205 || (Case==5 && (N==63 || N==181 || N==191)))
            {
                Shot(FString::Printf(TEXT("case%d_%03d"),Case,N));
                const int Holder=W.Ball.OwnerIdx;
                const auto* Actor=PlayerActors.IsValidIndex(Holder)?PlayerActors[Holder].Get():nullptr;
                UE_LOG(LogTemp,Display,TEXT("Ready46 case=%d sample=%d ticks=%d owner=%d phase=%d ball=%.2f,%.2f,%.2f pose=%s"),
                    Case,N,W.Clock().Ticks,Holder,int(W.Phase),W.Ball.Pos.X,W.Ball.Pos.Y,W.Ball.Pos.Z,
                    Actor?*Actor->CurrentPresentation().ToString():TEXT("released"));
            }
        }
        return;
    }
    // In an explicitly requested, screenshot-free standalone trial only.
    // Balance both order and time trend. Never use frame count to time a
    // window, as a slow configuration would then receive more exposure.
    static const bool Trial=TimingOnly && FParse::Param(FCommandLine::Get(),TEXT("MatchPacing60"));
    if (Trial && W.Phase!=EMatchPhase::FullTime)
    {
        const double Seconds=FPlatformTime::Seconds()-Match46Start;
        const int Window=Seconds<6.?-1:int((Seconds-6.)/16.);
        if (PacingWindow60!=Window)
        {
            static constexpr int Order[]={0,1,1,0,1,0,0,1};
            auto* Lag=IConsoleManager::Get().FindConsoleVariable(TEXT("r.OneFrameThreadLag"));
            auto* Sync=IConsoleManager::Get().FindConsoleVariable(TEXT("r.GTSyncType"));
            if (Lag && Window>=0)
            {
                if (PacingOriginal60<0) PacingOriginal60=Lag->GetInt();
                const int Requested=Order[Window%8];
                if (Lag->GetInt()!=Requested) Lag->SetWithCurrentPriority(Requested);
                UE_LOG(LogTemp,Display,TEXT("Pacing60 frame=%d window=%d requested=%d actual=%d sync=%d previous=%d wall=%.3f"),
                    Frame,Window,Requested,Lag->GetInt(),Sync?Sync->GetInt():-1,PacingOriginal60,Seconds);
                PacingWindow60=Window;
            }
        }
    }
    else if (PacingOriginal60>=0)
    {
        UE_LOG(LogTemp,Display,TEXT("PacingEnd60 frame=%d wall=%.3f"),Frame,FPlatformTime::Seconds()-Match46Start);
        RestorePacing60();
    }
    UE_LOG(LogTemp,Display,TEXT("Sample46 %d %.3f"),Frame,FApp::GetDeltaTime()*1000.);
#if CSV_PROFILER
    // Correlate actual match IDs with the engine's frame and thread timers.
    // The engine log counter wraps, and the number of frames varies by game.
    if (FParse::Param(FCommandLine::Get(),TEXT("MatchProfile60")))
    {
        CSV_CUSTOM_STAT_GLOBAL(YFMatchFrame,Frame,ECsvCustomStatOp::Set);
        CSV_CUSTOM_STAT_GLOBAL(YFMatchPhase,int32(W.Phase),ECsvCustomStatOp::Set);
        CSV_CUSTOM_STAT_GLOBAL(YFPacingWindow,PacingWindow60,ECsvCustomStatOp::Set);
        CSV_CUSTOM_STAT_GLOBAL(YFReview,int32(ReviewGraphic()!=nullptr),ECsvCustomStatOp::Set);
        if (W.Phase==EMatchPhase::FullTime && FCsvProfiler::IsCapturing())
        {
            static bool Ending=false;
            if (!Ending && PeriodPresentation.Age>1.)
            {
                Ending=true;
                FCsvProfiler::Get()->EndCapture();
                UE_LOG(LogTemp,Display,TEXT("Profile60 stop=%d"),Frame);
            }
        }
    }
#endif
    const auto& Clock=W.Clock();
    if (Frame==245)
    {
        UE_LOG(LogTemp,Display,TEXT("Timing59 screenshots=%d seed=%u"),int(!TimingOnly),unsigned(W.Config.RandomSeed));
        const TCHAR* Vars[]={TEXT("r.ScreenPercentage"),TEXT("t.MaxFPS"),
            TEXT("r.Lumen.HardwareRayTracing"),TEXT("r.Shadow.Virtual.Enable"),
            TEXT("r.OneFrameThreadLag"),TEXT("r.GTSyncType")};
        for (const TCHAR* Name:Vars)
            if (auto* Var=IConsoleManager::Get().FindConsoleVariable(Name))
                UE_LOG(LogTemp,Display,TEXT("Live46 %s=%s"),Name,*Var->GetString());
    }
    static int PrevStage=-1;
    if (PrevStage!=int(Stage))
    {
        UE_LOG(LogTemp,Display,TEXT("Stage46 frame=%d stage=%d kind=%d penalty=%d cut=%d ticks=%d lost=%d running=%d wall=%.3f"),
            Frame,int(Stage),int(W.SetPieceType),int(W.bIsPenaltyKick),W.RestartSerial,Clock.Ticks,
            Clock.Lost,int(W.IsClockRunning()),FPlatformTime::Seconds()-Match46Start);
        PrevStage=int(Stage);
    }
    static int PrevPhase=-1;
    if (PrevPhase!=int(W.Phase))
    {
        UE_LOG(LogTemp,Display,TEXT("Phase46 frame=%d phase=%d half=%d ticks=%d board=%d target=%d cut=%d wall=%.3f"),
            Frame,int(W.Phase),W.Half,Clock.Ticks,Clock.Announced,Clock.Target,W.RestartSerial,FPlatformTime::Seconds()-Match46Start);
        PrevPhase=int(W.Phase);
    }
    static int LastPeriod=0, LastSerial=-1, AfterEnd=0, IntervalFrames=0;
    static bool Board=false;
    if (LastPeriod!=W.Half && W.Blackout()==0 && (W.Half==1 || Stage==ERestartStage::Ready))
    {
        LastPeriod=W.Half; Board=false; IntervalFrames=0;
        Shot(FString::Printf(TEXT("period%d"),W.Half));
    }
    if (!Board && W.Clock().Announced>0 && W.AddedSeconds()>=4 && W.Blackout()==0)
    {
        Board=true;
        Shot(FString::Printf(TEXT("added%d"),W.Half));
    }
    if (Frame==245) Shot(TEXT("play"));
    // A bounded sample from unscripted play, independent of the fixed-step
    // director. Read the existing replay only. Never inject a foul or a goal.
    if (FParse::Param(FCommandLine::Get(),TEXT("Report54")) && Frame!=245)
    {
        if (const auto* Review=ReviewGraphic(); Review && Review->Fade<.005f)
        {
            static uint8 Seen=0;
            const bool IsFoul=Review->Kind==EFieldReview::Foul;
            const bool IsGoal=Review->Kind==EFieldReview::Goal || Review->Cancelled;
            const int32 Kind=Review->DrawLines?(Review->Onside?3:2):IsFoul?0:IsGoal?1:-1;
            if (Kind>=0 && !(Seen&(1<<Kind)) && Broadcast &&
                (Review->DrawLines || double(Broadcast->First)+(Broadcast->Age-.16)*60.*Broadcast->Speed>=double(Broadcast->Key)-6.))
            {
                Seen|=1<<Kind;
                static const TCHAR* Names[]={TEXT("liveFoul"),TEXT("liveGoal"),TEXT("liveOffside"),TEXT("liveOnside")};
                Shot(Names[Kind]);
            }
        }
    }
    if (Stage==ERestartStage::Ready && LastSerial!=W.RestartSerial && W.SetPieceType!=ESetPieceType::KickOff)
    {
        LastSerial=W.RestartSerial;
        Shot(FString::Printf(TEXT("restart%02d_%d"),LastSerial,int(W.SetPieceType)));
    }
    if (W.Phase==EMatchPhase::HalfTime && PeriodPresentation.Age>=FPeriodPresentation::Finish && ++IntervalFrames==8) Shot(TEXT("interval"));
    if (W.Phase==EMatchPhase::FullTime && PeriodPresentation.Age>=FPeriodPresentation::Finish)
    {
        if (++AfterEnd==8) Shot(TEXT("fulltime"));
        if (AfterEnd==28)
        {
            for (int32 I=0;I<W.Half;++I)
            {
                const auto& P=W.Periods[I];
                UE_LOG(LogTemp,Display,TEXT("Period60 period=%d ticks=%d board=%d target=%d lost=%d reason=%s kick=%d dir=%d"),
                    I+1,P.Ticks,P.Announced,P.Target,P.Lost,UTF8_TO_TCHAR(W.WhistleReasonName(P.Whistle)),
                    W.PeriodKicker(I),W.PeriodDirection(I));
            }
            UE_LOG(LogTemp,Display,TEXT("End46 frame=%d time=%.3f seconds=%.2f ticks=%d,%d lost=%d,%d score=%d-%d"),
                Frame,W.MatchMinutes,FPlatformTime::Seconds()-Match46Start,W.Periods[0].Ticks,W.Periods[1].Ticks,
                W.Periods[0].Lost,W.Periods[1].Lost,W.HomeGoals,W.AwayGoals);
            FPlatformMisc::RequestExit(false);
        }
    }
}
