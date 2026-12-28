// Compiled with the editor QA path only. Restore an entire competition
// checkpoint and run the same football simulation, including the real ball.
// The camera and logging do not write to the player or modify decisions.
#include "../../../Tools/PlayerContact/episodes.h"

static void ReviewPlayableContact(UWorld* World,ACameraActor* Camera,
    const TArray<TWeakObjectPtr<AFootballPlayerActor>>& Models,int32 Index)
{
    namespace Episode=YContactEpisodes;
    static TUniquePtr<Episode::Archive> Archive;
    static TUniquePtr<YSim::FSimMatchWorld> Fixture;
    static TUniquePtr<FPlayerContactStage> Stage;
    static TUniquePtr<FArchive> Trace;
    static TWeakObjectPtr<AFootballBallActor> Ball;
    static TArray<TWeakObjectPtr<AFootballPlayerActor>> Team;
    static Episode::Window Shot;
    static int32 Shots=0,Records=0,Missing=0;
    static const bool Legacy=FParse::Param(FCommandLine::Get(),TEXT("DuelOriginal"));
    static const bool Numeric=FParse::Param(FCommandLine::Get(),TEXT("DuelMeasure"));
    static const bool Far=FParse::Param(FCommandLine::Get(),TEXT("DuelFarSide"));
    const int32 Cut=Index/Episode::Frames,Frame=Index%Episode::Frames;
    if(Index==0){
        int32 Seed=0;
        FParse::Value(FCommandLine::Get(),TEXT("DuelSeed="),Seed);
        FParse::Value(FCommandLine::Get(),TEXT("DuelCount="),Shots);
        FString File;
        if(!FParse::Value(FCommandLine::Get(),TEXT("PerformanceList="),File) ||
            !FPaths::FileExists(File) || Shots<1 || Shots>80 || Seed<0 || Seed>5000){
            UE_LOG(LogTemp,Error,TEXT("Invalid fixture request"));return;
        }
        Records=Missing=0;
        Fixture=MakeUnique<YSim::FSimMatchWorld>();
        Archive=MakeUnique<Episode::Archive>(TCHAR_TO_UTF8(*File),Seed);
        Trace.Reset(IFileManager::Get().CreateFileWriter(*(FPaths::ProjectSavedDir()/TEXT("ContactField.bin"))));
        for(TActorIterator<AFootballBallActor> It(World);It;++It){
            It->SetActorHiddenInGame(true);
            if(!Ball.IsValid())Ball=*It;
        }
        if(!Ball.IsValid())Ball=World->SpawnActor<AFootballBallActor>();
        if(Ball.IsValid())Ball->SetActorHiddenInGame(false);
        Team=Models;
        while(Team.Num()<22)Team.Add(World->SpawnActor<AFootballPlayerActor>());
    }
    if(Cut>=Shots){
        if(!Frame && Cut==Shots && Trace){
            Trace->Close();Trace.Reset();
            UE_LOG(LogTemp,Display,TEXT("ContactField end records=%d missed=%d frames=%d"),Records,Missing,Index);
            Archive.Reset();Fixture.Reset();Stage.Reset();
        }
        return;
    }
    if(!Trace || !Archive || !Fixture)return;
    auto& W=*Fixture;
    if(!Frame){
        if(!Archive->Next(W,Shot)){
            UE_LOG(LogTemp,Error,TEXT("Contact replay lacked enough incidents"));Trace.Reset();return;
        }
        Stage=MakeUnique<FPlayerContactStage>();
        for(int I=0;I<22;++I){
            auto* Person=Team[I].Get();
            if(!Person){UE_LOG(LogTemp,Error,TEXT("Missing story subject %d"),I);Trace.Reset();return;}
            const auto& P=W.Players[I];
            Person->SetActorHiddenInGame(P.Unavailable());
            if(P.Unavailable())continue;
            const FLinearColor Shirt=P.Team?FLinearColor(.88,.87,.83):FLinearColor(.58,.009,.016);
            Person->ConfigureAppearance(P.Team,P.Profile.bIsGK,P.Profile.HeightM,P.Profile.WeightKg,
                Shirt,FLinearColor(.02,.025,.048));
            Person->SetActorLocationAndRotation(FVector(P.Pos.X,P.Pos.Y,P.Pos.Z)*100.,
                FRotator(0,FMath::RadiansToDegrees(P.FacingYawRad),0));
        }
    }else Episode::Archive::Advance(W);
    if(Frame==Episode::Lead){
        if(!Shot.Match(W)){UE_LOG(LogTemp,Error,TEXT("Different state at moment %d"),Cut);return;}
        UE_LOG(LogTemp,Display,TEXT("ContactMoment %d seed=%u tick=%d step=%u type=%d reason=%d slots=%d,%d,%d gap=%.4f"),
            Cut,W.Config.RandomSeed,Shot.Tick,Shot.Beat,int(Shot.Scene),int(Shot.Reason),Shot.Owner,Shot.Other,Shot.Third,Shot.Range);
    }
    FPlayerContactStage::Lineup Cast{};
    for(int I=0;I<22;++I){
        const bool Visible=!W.Players[I].Unavailable() || W.ShowingDismissal(I);
        Team[I]->SetActorHiddenInGame(!Visible);
        if(Visible)Cast[I]=Team[I].Get();
    }
    constexpr float Dt=YSim::SimFixedDt;
    if(!Legacy)Stage->Gather(W,Dt,Cast);
    if(Ball.IsValid() && !Frame)Ball->SetActorLocation(FVector(W.Ball.Pos.X,W.Ball.Pos.Y,W.Ball.Pos.Z)*100.);
    const FVector Previous=Ball.IsValid()?Ball->GetActorLocation():FVector::ZeroVector;
    if(Ball.IsValid())Ball->SyncFromSim(W.Ball,Dt);
    for(int I=0;I<22;++I)if(auto* A=Cast[I]){
        A->ObserveMatch(W,I,Dt,Previous,Legacy?nullptr:&Stage->Actors[I]);
        A->LiveBall=FVector(W.Ball.Pos.X,W.Ball.Pos.Y,W.Ball.Pos.Z)*100.;
        A->SyncFromSim(W.Players[I],false,I==W.Ball.OwnerIdx,Dt);
        FVector At;
        if(Ball.IsValid() && A->PresentationBall(At))Ball->SetActorLocation(At);
    }
    const FVector Left=Team[Shot.Owner]->GetActorLocation(),Right=Team[Shot.Other]->GetActorLocation();
    FVector Centre=(Left+Right)*.5;
    if(Shot.Third>=0)Centre=(Centre*2.+Team[Shot.Third]->GetActorLocation())/3.;
    double Span=FVector::Dist2D(Left,Right);
    if(Frame>Episode::Lead+36 && Span>480.){
        const double Ratio=FMath::SmoothStep(480.,910.,Span);
        Centre=FMath::Lerp(Centre,Left,Ratio);
        Span=FMath::Min(Span,625.);
    }
    Centre.Z=Shot.Scene==Episode::Kind::Header?128.:95.;
    const FVector Direction(Shot.Axis.X,Shot.Axis.Y,0.);
    const FVector Cross(-Direction.Y,Direction.X,0.);
    // Keep the two opponents on opposite sides of the view at the contact.
    const FVector D(Shot.Peer.X-Shot.Pos.X,Shot.Peer.Y-Shot.Pos.Y,0.);
    const FVector Bearing=FMath::Abs(FVector::DotProduct(D.GetSafeNormal2D(),Direction))>.60?
        Cross+Direction*.31:Direction-Cross*.26;
    const auto View=(Bearing*(Far?-1.:1.)+FVector(0,0,Far?.58:.28)).GetSafeNormal();
    const FVector Eye=Centre+View*FMath::Max(405.,Span*1.04+202.);
    Camera->SetActorLocationAndRotation(Eye,(Centre-Eye).Rotation());
    const bool Stopped=PlayerContact::VisiblePause(W);
    const auto BallAt=Ball.IsValid()?Ball->GetActorLocation():FVector::ZeroVector;
    const uint32 Tick=W.WorldStep();
    for(int I=0;I<22;++I)if(auto* Person=Cast[I]){
        const bool Principal=I==Shot.Owner || I==Shot.Other || I==Shot.Third;
        const auto Pos=Person->GetActorLocation();
        if(!Principal && FVector::DistSquared2D(Pos,Left)>258.*258. &&
           FVector::DistSquared2D(Pos,Right)>258.*258.)continue;
        const auto& P=W.Players[I];
        const int Slot=I+(P.Profile.bIsGK?32:0);
        if(Person->WriteContactPose(*Trace,Stopped?101:100,Index+1,Slot,Records==0))++Records;
        else ++Missing;
        if(Principal){
            const auto& Take=Stage->Actors[I];
            UE_LOG(LogTemp,Display,TEXT("ContactMomentPose %d %d %u %d %s %s %d %.5f %.5f %.5f %.5f %.3f %.3f %.3f %d %d"),
                Cut,Frame,Tick,I,*Person->ShownBodyAction().ToString(),*Take.Take.ToString(),W.Ball.OwnerIdx,
                P.Pos.X,P.Pos.Y,P.Vel.X,P.Vel.Y,BallAt.X,BallAt.Y,BallAt.Z,
                int(Take.Interaction.Event.Part),int(Take.Interaction.Event.Why));
        }
    }
    if(!Numeric && (Frame==37 || Frame==48 || Frame==53 || Frame==59 || Frame==68 || Frame==80 ||
        Frame==98 || Frame==120 || Frame==146)){
        const auto Name=FString::Printf(TEXT("Episode_%02d_%03d.png"),Cut,Frame);
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/Name,false,false);
    }
}
