// Editor-only standalone game evidence, opt-in via -SiroPlan=<absolute JSON>.
// No edits to world assets and no camera binding in the absence of that switch.
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "Engine/Engine.h"
#include "ProceduralMeshComponent.h"
#include "Components/PointLightComponent.h"

struct FSiroReview
{
    TArray<TSharedPtr<FJsonValue>> Shots;
    TWeakObjectPtr<ACameraActor> Camera;
    int32 Index=0,Step=-1,Global=0,First=0,Take=0,Stride=1,Burst=-1,Stop=0;
    bool bShots=true,bTour=false;
    FVector Origin, Aim, Exit, EndAim;
    FString Name;
    static FVector Read(const TSharedPtr<FJsonObject>& O,const TCHAR* K)
    {
        const auto& A=O->GetArrayField(K);
        return FVector(100.*A[0]->AsNumber(),-100.*A[1]->AsNumber(),100.*A[2]->AsNumber());
    }
};
void ASiroDirector::LoadReview()
{
    FString Path;
    if(!FParse::Value(FCommandLine::Get(),TEXT("SiroPlan="),Path)) return;
    FString Text;
    TSharedPtr<FJsonObject> Plan;
    if(!FFileHelper::LoadFileToString(Text,*Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Plan)
        || !Plan.IsValid() || int32(Plan->GetNumberField(TEXT("site")))!=SiteIndex)
    {
        UE_LOG(LogTemp,Error,TEXT("SIRO plan unavailable or wrong site"));
        FPlatformMisc::RequestExit(false);
        return;
    }
    Review=MakeShared<FSiroReview>();
    Review->Shots=Plan->GetArrayField(TEXT("shots"));
    Review->bShots=Plan->GetBoolField(TEXT("save"));
    Review->bTour=Plan->GetStringField(TEXT("sequence"))==TEXT("tour");
    if(Fireworks && Plan->GetBoolField(TEXT("exercise")))
    {
        auto* C=Fireworks->FindComponentByClass<UProceduralMeshComponent>();
        bool Ok=!!C && !Fireworks->IsPlaying() && C->GetNumSections()==0;
        for(auto Cue:{ESiroCue::Opening,ESiroCue::Goal,ESiroCue::Champions})
        {
            Fireworks->PlayCue(Cue,54);
            const float D=Fireworks->GetDuration();
            Fireworks->SeekShow(D*.48f);
            Ok=Ok && D>1 && Fireworks->IsPlaying() && C->GetNumSections()==1;
            Fireworks->PlayCue(Cue,97);
            Ok=Ok && Fireworks->GetElapsedTime()==0;
            Fireworks->StopShow();
            Ok=Ok && !Fireworks->IsPlaying() && C->GetNumSections()==0;
            Fireworks->PlayCue(Cue,54);
            Fireworks->SeekShow(D);
            Ok=Ok && !Fireworks->IsPlaying() && C->GetNumSections()==0;
        }
        TInlineComponentArray<UPointLightComponent*> Flashes(Fireworks);
        Ok=Ok && Flashes.Num()==2;
        for(auto* Cmp:Flashes) Ok=Ok && (!Cmp->IsVisible() || Cmp->Intensity==0);
        if(!Ok) UE_LOG(LogTemp,Error,TEXT("SIRO failed fireworks self-check"));
        UE_LOG(LogTemp,Display,TEXT("SIRO EXERCISE ok=%d reset=3 end=3 inactive_lights=%d"),Ok,Flashes.Num());
    }
    UE_LOG(LogTemp,Display,TEXT("SIRO PLAN %d save=%d"),Review->Shots.Num(),Review->bShots);
}
void ASiroDirector::Capture(APlayerController* PC)
{
    FSiroReview& Q=*Review;
    ++Q.Global;
    if(!Q.Camera.IsValid())
    {
        Q.Camera=GetWorld()->SpawnActor<ACameraActor>();
        PC->SetViewTarget(Q.Camera.Get());
        if(GEngine) GEngine->bEnableOnScreenDebugMessages=false;
    }
    if(!Q.Shots.IsValidIndex(Q.Index))
    {
        if(++Q.Stop==14)
        {
            UE_LOG(LogTemp,Display,TEXT("SIRO REVIEW COMPLETE shots=%d global=%d playing=%d"),Q.Index,Q.Global,Fireworks && Fireworks->IsPlaying());
            FPlatformMisc::RequestExit(false);
        }
        return;
    }
    const auto O=Q.Shots[Q.Index]->AsObject();
    auto* View=Q.Camera.Get();
    if(Q.Step<0)
    {
        Q.Step=0;
        Q.Name=O->GetStringField(TEXT("name"));
        Q.First=int32(O->GetNumberField(TEXT("wait")));
        Q.Take=int32(O->GetNumberField(TEXT("count")));
        Q.Stride=FMath::Max(1,int32(O->GetNumberField(TEXT("stride"))));
        Q.Burst=int32(O->GetNumberField(TEXT("cue")));
        Q.Origin=FSiroReview::Read(O,TEXT("eye"));
        Q.Aim=FSiroReview::Read(O,TEXT("aim"));
        Q.Exit=O->HasField(TEXT("exit"))?FSiroReview::Read(O,TEXT("exit")):Q.Origin;
        Q.EndAim=O->HasField(TEXT("endAim"))?FSiroReview::Read(O,TEXT("endAim")):Q.Aim;
        View->GetCameraComponent()->SetFieldOfView(float(O->GetNumberField(TEXT("fov"))));
        View->SetActorLocationAndRotation(Q.Origin,(Q.Aim-Q.Origin).Rotation());
        if(PC->PlayerCameraManager) PC->PlayerCameraManager->SetGameCameraCutThisFrame();
        PC->SetViewTarget(View);
        if(Q.Name.StartsWith(TEXT("Cabin")) || Q.Name.StartsWith(TEXT("OnBoard")))Ride(PC);
        if(Fireworks && Q.Burst!=-2) EndCelebration();
        const int32 Clock=int32(O->GetNumberField(TEXT("hour")));
        const int32 Mode=int32(O->GetNumberField(TEXT("weather")));
        if(Clock>=0 && Mode>=0) SetScene(ESiroTime(Clock),ESiroWeather(Mode),float(O->GetNumberField(TEXT("fade"))));
        if(O->HasField(TEXT("occupancy"))) SetOccupancy(float(O->GetNumberField(TEXT("occupancy"))));
        if(Q.bTour)
        {
            if(Q.Index==0) LaunchTour(PC);
            else if(Q.Index==1) {ShowGuide(false);TourCamera(1);}
            else if(Q.Index==2) {TourCamera(TourStops.Num()-1);TourCamera(-1);}
            else if(Q.Index==3) {TourCamera(0);ShowGuide(true);}
            UE_LOG(LogTemp,Display,TEXT("SIRO KEYS shot=%d guide=%d free=%d view=%s"),Q.Index,Guide.IsValid(),PC->GetViewTarget()==PC->GetPawn(),*GetNameSafe(PC->GetViewTarget()));
        }
        UE_LOG(LogTemp,Display,TEXT("SIRO CUT %s frame=%d from=(%s)"),*Q.Name,Q.Global,*Q.Origin.ToString());
    }
    const int32 Offset=Q.Step-Q.First;
    if(Offset==0 && O->HasField(TEXT("dayPeriod"))) PlayDayTour(float(O->GetNumberField(TEXT("dayPeriod"))));
    if(Offset==0 && O->HasField(TEXT("tifo"))) SetTifo(O->GetBoolField(TEXT("tifo")));
    if(Q.Burst>=0 && Offset==-int32(O->GetNumberField(TEXT("lead")))) Celebrate(ESiroCue(Q.Burst),54);
    if(Offset>=0)
    {
        const double X=FMath::Clamp(double(Offset)/double(FMath::Max(1,(Q.Take-1)*Q.Stride)),0.,1.);
        const double A=X*X*(3.-2.*X);
        const FVector P=FMath::Lerp(Q.Origin,Q.Exit,A), R=FMath::Lerp(Q.Aim,Q.EndAim,A);
        View->SetActorLocationAndRotation(P,(R-P).Rotation());
        if(Offset%Q.Stride==0)
        {
            const FString File=FString::Printf(TEXT("SS54_%s_%04d.png"),*Q.Name,Offset/Q.Stride);
            if(Q.bShots && FPaths::GetCleanFilename(File)==File)
                FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/File,Q.bTour && Guide.IsValid(),false);
            UE_LOG(LogTemp,Display,TEXT("SIRO FRAME %s step=%d t=%.3f cue=%.3f on=%d cheer=%.3f wind=%.3f wet=%.3f rain=%.3f snow=%.3f dark=%.3f"),
                *File,Q.Global,GetWorld()->GetTimeSeconds(),Fireworks?Fireworks->GetElapsedTime():0.f,Fireworks&&Fireworks->IsPlaying(),Cheer,
                Air.Wind,Air.Wet,Air.Rain,Air.Snow,Now.Night);
        }
        if(Offset>=(Q.Take-1)*Q.Stride)
        {
            ++Q.Index;
            Q.Step=-1;
            return;
        }
    }
    ++Q.Step;
}
