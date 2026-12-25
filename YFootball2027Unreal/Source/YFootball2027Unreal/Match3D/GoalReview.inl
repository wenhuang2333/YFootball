// Controlled strikes on the loaded venue. The match world still adjudicates
// every crossing, and the production ball and net actors consume its results.
#include "EngineUtils.h"
#include "Engine/StaticMesh.h"
#include "Match3D/FootballGoal.h"
#include "UnrealClient.h"
void AFootballMatchManager::ReviewGoals()
{
    if(!MainCameraActor || !BallActor)return;
    struct FTest { const TCHAR* Name; int Side; YSim::Vec3 Position,Velocity,Spin; FVector Eye,Aim; float Fov; };
    static const FTest Tests[]={
        {TEXT("drive"),1,{51.15f,0,1.22f},{30,0,1},{0,7,4},{5590,-300,164},{5480,0,122},49},
        {TEXT("low"),-1,{51.3f,1.2f,.11f},{26,-1,0},{0,12,0},{5590,-165,69},{5480,100,39},53},
        {TEXT("side"),1,{51.75f,2.1f,1.32f},{16,15,0},{-4,2,14},{5670,445,166},{5370,364,120},55},
        {TEXT("roof"),-1,{51.5f,-.5f,1.75f},{18,2,6.5f},{0,-4,-14},{5590,-282,335},{5400,-23,214},50},
        {TEXT("corner"),1,{51.2f,2.34f,1.45f},{27,10,6},{-6,5,11},{5190,172,153},{5460,340,205},56},
        {TEXT("roll"),1,{52.1f,0,.11f},{5,0,0},{0,20,0},{5580,-148,45},{5460,0,29},54}
    };
    constexpr int Period=94;
    const int Test=NetReviewFrame/Period, F=NetReviewFrame++%Period;
    if(Test>=int(UE_ARRAY_COUNT(Tests)))
    {
        if(!F && Test==int(UE_ARRAY_COUNT(Tests)))UE_LOG(LogTemp,Display,TEXT("GOAL REVIEW COMPLETE"));
        return;
    }
    const auto& Q=Tests[Test];
    auto Local=[&](FVector P){return FVector(P.X*Q.Side,P.Y*Q.Side,P.Z);};
    MainCameraActor->SetActorLocationAndRotation(Local(Q.Eye),Local(Q.Aim-Q.Eye).Rotation());
    MainCameraActor->GetCameraComponent()->SetFieldOfView(Q.Fov);
    if(!F)
    {
        std::vector<YSim::FSimPlayerProfile> Squad(11);
        std::vector<std::pair<float,float>> Anchors(11);
        SimWorld.Initialize({},Squad,Squad,Anchors,Anchors);
        for(auto& Player:SimWorld.Players)Player.Pos={0,22,0};
        SimWorld.Phase=YSim::EMatchPhase::LivePlay;
        SimWorld.Ball={};
        SimWorld.Ball.Pos=YSim::Goal::Turn(Q.Position,Q.Side);
        SimWorld.Ball.Vel=YSim::Goal::Turn(Q.Velocity,Q.Side);
        SimWorld.Ball.Spin=YSim::Goal::Turn(Q.Spin,Q.Side);
        BallActor->SetActorHiddenInGame(false);
    }
    if(F>=22) SimWorld.Step(YSim::SimFixedDt,{});
    const auto& N=SimWorld.GoalNet;
    const auto& B=SimWorld.Ball;
    BallActor->SyncFromSim(B,YSim::SimFixedDt,&N);
    float Peak=0;
    for(size_t I=0;I<N.Points.size();++I)
        Peak=FMath::Max(Peak,(N.Points[I]-YSim::Goal::Model().Knots[I].Rest).Len());
    int Pairs=0,Active=0;
    for(TActorIterator<AFootballGoal> It(GetWorld());It;++It)
    {
        if(It->Frame->IsVisible() && It->Frame->GetStaticMesh())++Pairs;
        if(!It->Weave->IsVisible())++Active;
        if(!F && !Test)
            UE_LOG(LogTemp,Display,TEXT("GOAL KIT end=%d frame=%s weave=%s"),It->End(),
                *GetPathNameSafe(It->Frame->GetStaticMesh()),*GetPathNameSafe(It->Weave->GetStaticMesh()));
    }
    const int K=F-21;
    UE_LOG(LogTemp,Display,TEXT("GOAL SAMPLE %s %d score=%d end=%d n=%d active=%d xyz=%.4f,%.4f,%.4f speed=%.4f peak=%.4f"),
        Q.Name,K,SimWorld.HomeGoals+SimWorld.AwayGoals,N.End,Pairs,Active,B.Pos.X,B.Pos.Y,B.Pos.Z,B.Vel.Len(),Peak);
    const int Delay=Test==5?30:0;
    if(!FParse::Param(FCommandLine::Get(),TEXT("GoalTimings")) &&
       ((K>=3+Delay && K<=34+Delay) || K==29+Delay || K==40+Delay || K==66))
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/FString::Printf(TEXT("Goal_%s_%03d.png"),Q.Name,K),false,false);
}
