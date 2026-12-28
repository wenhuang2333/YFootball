#include "Match3D/CampNouDirector.h"
#if WITH_EDITOR
#include "Match3D/CampNouStreet.h"
#include "Match3D/CampNouFans.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "UnrealClient.h"
#include "Match3D/FootballMatchManager.h"
#include "Match3D/FootballGoal.h"
#include "EngineUtils.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "Components/DirectionalLightComponent.h"

void ACampNouDirector::PrepareAudit()
{
    FString SavePrefix;
    const TCHAR* Args=FCommandLine::Get();
    // Only the dedicated QA map, editor executable and a separate starter session can run a fixture.
    bFixtureAudit=bSharedHost && !bAcademy && GetWorld()->GetMapName().EndsWith(TEXT("L_CampNouMatch"))
        && FParse::Param(Args,TEXT("CNFixture")) && FParse::Param(Args,TEXT("YFUseStarterDB"))
        && FParse::Value(Args,TEXT("saveddirsuffix="),SavePrefix) && SavePrefix.StartsWith(TEXT("CNLive"));
    FString Route;
    if(!FParse::Value(FCommandLine::Get(),TEXT("CNShots="),Route))return;
    // Only the editor audit requests screenshots. No gameplay save writes or camera tracks.
    bFollowMatchWeather=false;
    TArray<FString> Lines;
    checkf(FFileHelper::LoadFileToStringArray(Lines,*Route),TEXT("CNLive missing shot list"));
    AuditFolder=FPaths::GetPath(Route);
    for(const FString& L:Lines)
    {
        if(L.IsEmpty()||L.StartsWith(TEXT("#")))continue;
        TArray<FString> F;
        L.ParseIntoArray(F,TEXT(","),false);
        checkf(F.Num()==8,TEXT("CNLive invalid shot %s"),*L);
        FCapture S;
        S.Frame=FCString::Atoi(*F[0]);S.Camera=F[1];
        S.Hour=FCString::Atoi(*F[2]);S.Sky=FCString::Atoi(*F[3]);
        S.FadeFrames=FCString::Atoi(*F[4]);S.Cue=F[5];S.Seek=FCString::Atof(*F[6]);
        S.Name=F[7];S.bSnap=!S.Name.IsEmpty();
        check(S.Frame>0 && S.Frame>=Finish && !S.Name.Contains(TEXT("/")) && !S.Name.Contains(TEXT("..")));
        Finish=S.Frame;Shots.Add(S);
    }
    Finish+=15;
    UE_LOG(LogTemp,Display,TEXT("CNLive capture %d entries, %d frames"),Shots.Num(),Finish);
}
void ACampNouDirector::AdvanceFixture()
{
    ++FixtureFrame;
    if(FixtureFrame==45)
    {
        if(!Match.IsValid())
            if(TActorIterator<AFootballMatchManager> It(GetWorld());It)Match=*It;
        check(Match.IsValid());
        Match->StartLiveMatch(false);
        int32 Goals=0;
        for(TActorIterator<AFootballGoal> It(GetWorld());It;++It)++Goals;
        const bool IsLive=Match->GetViewMode()==EAppViewMode::Live3DMatch && !Match->IsTrainingSandbox();
        UE_LOG(LogTemp,Display,TEXT("CNLive fixture live=%d goals=%d frame=%d"),IsLive,Goals,FixtureFrame);
    }
    if(FixtureFrame%90==0 && Match.IsValid())
    {
        const auto& Sim=Match->GetSimWorld();
        UE_LOG(LogTemp,Display,TEXT("CNLive fixture frame=%d clock=%.3f score=%d-%d"),FixtureFrame,double(Sim.MatchMinutes),int32(Sim.HomeGoals),int32(Sim.AwayGoals));
    }
}
void ACampNouDirector::AdvanceAudit()
{
    ++FrameNumber;
    while(ShotCount<Shots.Num() && Shots[ShotCount].Frame==FrameNumber)
    {
        const FCapture& S=Shots[ShotCount++];
        if(!S.Camera.IsEmpty())
        {
            int32 Index=Views.IndexOfByPredicate([&](const FPhoto& P){return P.Name==S.Camera;});
            checkf(Index>=0,TEXT("CNLive missing view %s"),*S.Camera);
            SelectView(Index);
        }
        if(S.Hour>=0)
            SetConditions(ECNHour(S.Hour),ECNSky(S.Sky),float(S.FadeFrames)/30.f);
        if(S.Cue==TEXT("opening"))StartOpening();
        else if(S.Cue==TEXT("goal"))GoalCelebration();
        else if(S.Cue==TEXT("trophy"))PresentTrophy();
        else if(S.Cue==TEXT("stop"))StopShow();
        else if(S.Cue==TEXT("score0")){bImportantFixture=true;SetMatchScore(0,0,1834);}
        else if(S.Cue==TEXT("score1"))SetMatchScore(1,0,1835);
        else if(S.Cue==TEXT("normal")){bImportantFixture=false;SetMatchScore(2,0,2251);}
        // This branch only runs in a transient editor game with a supplied
        // shot list. No saved level or system-wide rendering flag changes.
        if(S.Cue.StartsWith(TEXT("shadow-")) && !bSharedHost && !bAcademy)
        {
            int32 PitchCount=0;
            for(TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
            {
                if(It->GetLevel()!=GetLevel())continue;
                const FString Name=It->GetActorLabel();
                auto* C=It->GetStaticMeshComponent();
                if(Name==TEXT("CN_Pitch"))
                {
                    C->SetCastShadow(S.Cue==TEXT("shadow-pitch"));
                    ++PitchCount;
                }
                else if(Name==TEXT("CN_CableRoof")||Name==TEXT("CN_Scoreboards")||Name==TEXT("CNL_Luminaires"))
                    C->SetCastShadow(S.Cue!=TEXT("shadow-canopy"));
            }
            if(SunLight.IsValid())SunLight->SetCastShadows(S.Cue!=TEXT("shadow-sun"));
            UE_LOG(LogTemp,Display,TEXT("CNLive test %s pitch=%d"),*S.Cue,PitchCount);
        }
        if(S.Seek>=0.f && Show.IsValid())Show->SeekShow(S.Seek);
        if(S.bSnap)
        {
            FScreenshotRequest::RequestScreenshot(AuditFolder/(S.Name+TEXT(".png")),false,false);
            UE_LOG(LogTemp,Display,TEXT("CNLive photo %s frame=%d period=%d sky=%d wet=%.3f pack=%.3f sun=%.3f night=%.3f fire=%d count=%d flags=%d"),
                *S.Name,FrameNumber,int32(Hour),int32(Weather),State.Wet,State.Pack,State.Lux,State.Night,Show.IsValid()&&Show->IsPlaying(),
                Fans.IsValid()?Fans->OccupiedSeats:0,Fans.IsValid()?Fans->ActiveFlags:0);
        }
    }
    if(FrameNumber==Finish)
    {
        UE_LOG(LogTemp,Display,TEXT("CNLive DONE %d entries"),ShotCount);
        FPlatformMisc::RequestExit(false);
    }
}
#endif
