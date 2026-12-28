#include "WembleyReview.h"
#if !UE_BUILD_SHIPPING
#include "WembleyFrame.h"
#include "WembleyLife.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

namespace WembleyAudit
{
    bool SimpleName(const FString& S)
    {
        if(S.IsEmpty() || S.Len()>110)return false;
        for(TCHAR C:S)
            if(!FChar::IsAlnum(C) && C!=TEXT('_') && C!=TEXT('-'))return false;
        return true;
    }
}
void FWembleyReview::Init(AWembleyLife& Owner)
{
    FString Name;
    if(!FParse::Value(FCommandLine::Get(),TEXT("WemReview="),Name) || !WembleyAudit::SimpleName(Name))return;
    Folder=FPaths::ConvertRelativePathToFull(FPaths::ProjectDir()/TEXT("../model/studio/reports/ue_wembley/live")/Name);
    FPaths::CollapseRelativeDirectories(Folder);
    TArray<FString> Lines;
    if(FFileHelper::LoadFileToStringArray(Lines,*(Folder/TEXT("shots.csv"))))
    {
        for(const auto& Line:Lines)
        {
            TArray<FString> Col;
            Line.ParseIntoArray(Col,TEXT(","),false);
            if((Col.Num()!=16 && Col.Num()!=22) || !WembleyAudit::SimpleName(Col[0]))continue;
            auto Number=[&](int32 I){ return FCString::Atod(*Col[I]); };
            auto Place=[&](int32 I){ return FVector(Number(I),-Number(I+1),Number(I+2))*100.; };
            FTake Shot{Col[0],Place(1),Place(4),float(Number(7)),int32(Number(8)),int32(Number(9)),int32(Number(10)),
                int32(Number(11)),int32(Number(12)),int32(Number(13)),int32(Number(14)),int32(Number(15))};
            if(Col.Num()==22)
            {
                Shot.bMove=true;
                Shot.EndEye=Place(16);
                Shot.EndLook=Place(19);
            }
            // An uninterrupted look transition must not skip a frame or reset temporal history.
            const bool bHeld=Shot.Warmup==0 && !Takes.IsEmpty() && !Takes.Last().bMove &&
                !Shot.bMove && Shot.Eye==Takes.Last().Eye && Shot.Look==Takes.Last().Look && Shot.Lens==Takes.Last().Lens;
            if(Shot.Frames>=1 && Shot.Every>=1 && (bHeld || Shot.Warmup>=2) && Shot.Start>=0 && Shot.Lens>0) Takes.Add(Shot);
        }
    }
    if(!Takes.Num())
    {
        UE_LOG(LogTemp,Error,TEXT("WEM LIVE empty shot list %s"),*Folder);
        FPlatformMisc::RequestExit(false);
        return;
    }
    Camera=Owner.GetWorld()->SpawnActor<ACameraActor>();
    if(!Camera.IsValid()){FPlatformMisc::RequestExit(false);return;}
    Camera->GetCameraComponent()->bConstrainAspectRatio=false;
    Camera->GetCameraComponent()->PostProcessBlendWeight=0;
    bRunning=true;
    UE_LOG(LogTemp,Display,TEXT("WEM REVIEW INIT %s shots=%d"),*Folder,Takes.Num());
}

void FWembleyReview::Prepare(AWembleyLife& Owner,FWembleyFrame& State)
{
    if(!Takes.IsValidIndex(Index) || !Camera.IsValid())return;
    auto* P=Owner.GetWorld()->GetFirstPlayerController();
    if(!P)return;
    const FTake& Shot=Takes[Index];
    if(Frame==0)
    {
        Camera->SetActorLocationAndRotation(Shot.Eye,(Shot.Look-Shot.Eye).Rotation());
        Camera->GetCameraComponent()->SetFieldOfView(FMath::RadiansToDegrees(2.f*FMath::Atan(18.f/Shot.Lens)));
        if(Shot.Warmup>0 && P->PlayerCameraManager)P->PlayerCameraManager->SetGameCameraCutThisFrame();
        if(Shot.Cue>=0) Owner.StopCelebration();
        Owner.SetConditions(EWembleyPeriod(Shot.Period),EWembleySky(Shot.Weather),float(Shot.Fade)/30.f);
        UE_LOG(LogTemp,Display,TEXT("WEM REVIEW TAKE %s period=%d weather=%d cue=%d at=%.4f"),*Shot.Name,Shot.Period,Shot.Weather,Shot.Cue,State.Time);
    }
    if(P->GetViewTarget()!=Camera.Get())P->SetViewTarget(Camera.Get());
    State.Eye=Shot.Eye;
    if(Shot.bMove && Frame>=Shot.Warmup)
    {
        const double T=FMath::SmoothStep(0.,double(FMath::Max(1,Shot.Start+(Shot.Frames-1)*Shot.Every)),double(Frame-Shot.Warmup));
        State.Eye=FMath::Lerp(Shot.Eye,Shot.EndEye,T);
        const FVector Look=FMath::Lerp(Shot.Look,Shot.EndLook,T);
        Camera->SetActorLocationAndRotation(State.Eye,(Look-State.Eye).Rotation());
    }
    if(Frame==Shot.Warmup && Shot.Cue>0)
    {
        if(!Owner.StartCelebration(EWembleyCelebration(Shot.Cue-1)))
            UE_LOG(LogTemp,Error,TEXT("WEM LIVE could not start show"));
    }
    bStarted=true;
}

void FWembleyReview::Complete(AWembleyLife& Owner,const FWembleyFrame& State,int32 People,int32 Cars,int32 Fans,int32 Sparks)
{
    if(!Takes.IsValidIndex(Index))
    {
        if(++Tail==12)
        {
            UE_LOG(LogTemp,Display,TEXT("WEM REVIEW COMPLETE shots=%d frames=%d"),Takes.Num(),Requests);
            FPlatformMisc::RequestExit(false);
        }
        return;
    }
    if(!bStarted)return;
    const FTake& Shot=Takes[Index];
    const int32 Rel=Frame-Shot.Warmup;
    if(Rel>=Shot.Start && (Rel-Shot.Start)%Shot.Every==0)
    {
        const FString Key=FString::Printf(TEXT("%s_%04d"),*Shot.Name,Rel);
        FScreenshotRequest::RequestScreenshot(Folder/(Key+TEXT(".png")),false,false);
        UE_LOG(LogTemp,Display,TEXT("WEM REVIEW FRAME %s time=%.4f dt=%.5f walkers=%d cars=%d fans=%d sparks=%d show=%d night=%.3f rain=%.3f snow=%.3f wind=%.3f wet=%.3f athletes=%d frame=%llu solar=%.4f sunlight=%.4f moonlight=%.4f"),
            *Key,State.Time,State.Dt,People,Cars,Fans,Sparks,Owner.CelebrationActive(),
            State.Night,State.Rain,State.Snow,State.Wind,State.Wet,State.Athletes,GFrameCounter,State.SolarAltitude,State.DayWeight,State.MoonWeight);
        ++Requests;
    }
    ++Frame;
    if(Rel>=Shot.Start+(Shot.Frames-1)*Shot.Every)
    {
        Frame=0; ++Index; bStarted=false;
    }
}
#endif
