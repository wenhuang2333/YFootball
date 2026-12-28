// Editor-only observer for the regular live match. It never assigns a profile or a pose.
#include "Animation/MorphTarget.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"

static void ObserveFiveStarMatch(AFootballMatchManager* Manager,APlayerController* PC,int32 Frame)
{
    static TWeakObjectPtr<ACameraActor> Lens;
    static TWeakObjectPtr<AActor> ReturnView;
    if(!Frame){
        ReturnView=PC->GetViewTarget();
        Lens=Manager->GetWorld()->SpawnActor<ACameraActor>();
        if(!Lens.IsValid())return;
        auto* Camera=Lens->GetCameraComponent();
        Camera->SetFieldOfView(35.f);
        Camera->PostProcessSettings.bOverride_MotionBlurAmount=true;
        Camera->PostProcessSettings.MotionBlurAmount=0.f;
    }
    constexpr int32 First=65,Hold=14,Slots=22;
    if(!Lens.IsValid() || Frame<First)return;
    if(Frame>=First+Slots*Hold){
        if(ReturnView.IsValid())PC->SetViewTarget(ReturnView.Get());
        Lens->Destroy();
        Lens.Reset();
        return;
    }
    const int32 I=(Frame-First)/Hold,Phase=(Frame-First)%Hold;
    const auto& W=Manager->GetSimWorld();
    if(int32(W.Players.size())<=I)return;
    const auto& P=W.Players[I];
    if(P.Profile.PortraitKey.empty())return;
    auto* Player=Manager->AthleteAt(I);
    if(!Player || Player->IsHidden() || P.bSentOff)return;
    const FVector Face=Player->PresentationPoint(TEXT("head"));
    const FVector Front=Player->GetActorForwardVector();
    const FVector Aim=Face+Front*4.+FVector(0.,0.,4.);
    const double Side=(I%3-1)*31.;
    const FVector Eye=Aim+Front*116.+Player->GetActorRightVector()*Side+FVector(0.,0.,4.);
    Lens->SetActorLocationAndRotation(Eye,(Aim-Eye).Rotation());
    PC->SetViewTarget(Lens.Get());
    if(Phase==0 && PC->PlayerCameraManager)PC->PlayerCameraManager->SetGameCameraCutThisFrame();
    if(Phase!=Hold-2)return;
    const FString Tag=UTF8_TO_TCHAR(P.Profile.PortraitKey.c_str());
    const auto* Look=FMatchLook::Find(P.Profile.Id,I,FName(*Tag));
    TInlineComponentArray<USkeletalMeshComponent*> Parts(Player);
    for(auto* Component:Parts){
        auto* Mesh=Component->GetSkeletalMeshAsset();
        if(!Mesh || !Component->IsVisible() || !Look || Mesh->GetPathName()!=Look->Portrait+TEXT(".")+Tag)continue;
        float Blink=0.f,Jaw=0.f,Focus=0.f,Horizontal=0.f,Vertical=0.f,Exhale=0.f;
        for(const auto& Morph:Mesh->GetMorphTargets()){
            if(!Morph)continue;
            const FString Name=Morph->GetName();
            const float V=Component->GetMorphTarget(Morph->GetFName());
            if(Name.EndsWith(TEXT("FS_Blink")))Blink=V;
            if(Name.EndsWith(TEXT("FS_Jaw")))Jaw=V;
            if(Name.EndsWith(TEXT("FS_Focus")))Focus=V;
            if(Name.EndsWith(TEXT("FS_Left")))Horizontal-=V;
            if(Name.EndsWith(TEXT("FS_Right")))Horizontal+=V;
            if(Name.EndsWith(TEXT("FS_Up")))Vertical+=V;
            if(Name.EndsWith(TEXT("FS_Down")))Vertical-=V;
            if(Name.EndsWith(TEXT("FS_Exhale")))Exhale=V;
        }
        const FString Name=FString::Printf(TEXT("StarLive_%02d_%s"),I,*Tag);
        UE_LOG(LogTemp,Display,TEXT("FiveStar follow %s card=%d minute=%.4f speed=%.3f blink=%.4f jaw=%.4f focus=%.4f gaze=%.4f,%.4f exhale=%.4f path=%s"),
            *Name,P.Profile.Id,W.MatchMinutes,P.Vel.Len2D(),Blink,Jaw,Focus,Horizontal,Vertical,Exhale,*Mesh->GetPathName());
        if(PC->PlayerCameraManager)PC->PlayerCameraManager->UpdateCamera(0.f);
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/(Name+TEXT(".png")),false,false);
        return;
    }
    UE_LOG(LogTemp,Error,TEXT("FiveStar missing live portrait slot=%d tag=%s"),I,*Tag);
}
