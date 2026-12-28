#include "Munich/MunichMatchday.h"
#include "Camera/CameraActor.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "InputCoreTypes.h"
#include "Misc/CommandLine.h"
#if WITH_EDITOR
#include "UnrealClient.h"
#include "Munich/MunichPeople.h"
#include "Munich/MunichTraffic.h"
#include "Munich/MunichAudience.h"
#include "Munich/MunichFireworks.h"
#include "Munich/MunichStorm.h"
#include "InputKeyEventArgs.h"
#include "Misc/Paths.h"
#endif

namespace MunichDay
{
struct FSky
{
    double Elevation, Bearing;
    float Energy, Fill, Ambient, Ev, Darkness, Traffic, Arrival;
    FLinearColor Sunlight, Zenith, Horizon, Base, Silver;
};
// Linear intensities. The sun vector uses the same north/east axes as the Blender master.
const FSky Keys[] = {
    {13,105,2.32f,.49f,.84f,1.15f,.045f,.57f,.32f,
    {1,.663f,.389f},{.089f,.294f,.666f},{1.52f,.998f,.678f},{.453f,.519f,.664f},{2.29f,1.92f,1.61f}},
    {58,175,3.57f,.53f,1.06f,1.47f,0,.76f,.71f,
    {1,.956f,.893f},{.049f,.203f,.572f},{1.12f,1.42f,1.68f},{.52f,.646f,.841f},{2.94f,3.18f,3.49f}},
    {29,230,3.16f,.49f,.94f,1.31f,.012f,.91f,.87f,
    {1,.805f,.605f},{.065f,.272f,.69f},{1.519f,1.389f,1.225f},{.47f,.545f,.701f},{2.61f,2.504f,2.18f}},
    {4,266,1.14f,.278f,.76f,.97f,.72f,1,1,
    {1,.425f,.155f},{.031f,.075f,.241f},{1.32f,.398f,.177f},{.164f,.129f,.213f},{1.69f,.548f,.24f}},
    {27,322,.083f,.086f,.42f,.63f,1,.81f,.77f,
    {.396f,.543f,1},{.003f,.009f,.039f},{.077f,.057f,.097f},{.021f,.025f,.051f},{.092f,.114f,.177f}}
};
struct FWeather
{
    float Cover, Wind, Beam, Diffuse, Fog, SunSize, Exposure, Arrival;
};
const FWeather Presets[] = {
    {.263f,1.9f,1.f,1.f,.0052f,.89f,0,1.f},
    {.805f,3.1f,.405f,1.34f,.0148f,7.f,-.098f,.95f},
    {.483f,8.6f,.846f,1.14f,.0076f,1.9f,-.022f,.91f},
    {.936f,5.1f,.243f,1.34f,.022f,9.f,-.215f,.79f},
    {.873f,2.46f,.364f,1.3f,.037f,8.1f,.11f,.714f}
};
template<typename T> T* Find(AActor* A) {return IsValid(A)?A->FindComponentByClass<T>():nullptr;}
FLinearColor Between(FLinearColor A,FLinearColor B,float K){return A*(1.f-K)+B*K;}
float Daylight(float T){return FMath::SmoothStep(.01f,.975f,T);}
}

AMunichMatchday::AMunichMatchday()
{
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.TickGroup=TG_PostUpdateWork;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("MunichAnchor")));
}

void AMunichMatchday::RefreshLights()
{
    using namespace MunichDay;
    if(!GetWorld()) return;
    const int32 K=FMath::Clamp(int32(Period),0,4);
    const int32 J=FMath::Clamp(int32(Weather),0,4);
    const FSky& S=Keys[K];
    const FWeather& W=Presets[J];
    const bool Night=Period==EMunichTime::Night;
    const bool Raining=Weather==EMunichWeather::Rain;
    const bool Snowing=Weather==EMunichWeather::Snow;
    const float Grey=FMath::SmoothStep(.28f,1.f,W.Cover);
    const float Day=1.f-S.Darkness;
    const float Dark=S.Darkness+.096f*Grey*Day;
    const float CloudMix=Grey*(.93f-S.Darkness*.47f);
    const float CloudStrength=1.f-.94f*S.Darkness;
    const FVector Beam=FRotator(S.Elevation,S.Bearing,0).Vector();
    const FVector Wind=FVector(-.388f,.922f,0.)*(W.Wind*100.);
    const FLinearColor DayHorizon=Snowing?FLinearColor(1.13f,1.223f,1.38f):FLinearColor(.74f,.886f,1.026f);
    const FLinearColor Horizon=Between(S.Horizon,DayHorizon*CloudStrength,CloudMix);
    const FLinearColor Zenith=Between(S.Zenith,FLinearColor(.245f,.33f,.476f)*CloudStrength,CloudMix);
    const FLinearColor SunColour=Between(S.Sunlight,FLinearColor(.763f,.85f,1.f),.77f*Grey);
    const float Pitch=FMath::Clamp(Daylight(S.Darkness)+Grey*(Snowing?.218f:.35f)*Day + (K==0?.152f:(K==2?.142f:0.f)),0.f,1.f);
    Frame.Period=Period; Frame.Weather=Weather; Frame.Darkness=Dark; Frame.Wind=Wind;
    if(Parameters)
    {
        auto* P=GetWorld()->GetParameterCollectionInstance(Parameters);
        P->SetVectorParameterValue(TEXT("SunVector"),FLinearColor(Beam.X,Beam.Y,Beam.Z,1));
        P->SetVectorParameterValue(TEXT("Sunlight"),S.Sunlight);
        P->SetVectorParameterValue(TEXT("Zenith"),Zenith);
        P->SetVectorParameterValue(TEXT("Horizon"),Horizon);
        P->SetVectorParameterValue(TEXT("CloudShade"),Between(S.Base,FLinearColor(.223f,.282f,.359f)*CloudStrength,CloudMix));
        P->SetVectorParameterValue(TEXT("CloudLight"),Between(S.Silver,FLinearColor(1.f,1.12f,1.22f)*CloudStrength,CloudMix));
        P->SetVectorParameterValue(TEXT("WindVector"),FLinearColor(Wind.X,Wind.Y,Wind.Z,1));
        P->SetScalarParameterValue(TEXT("Darkness"),Dark);
        P->SetScalarParameterValue(TEXT("Cover"),W.Cover);
        P->SetScalarParameterValue(TEXT("Wet"),Raining?1.f:0.f);
        P->SetScalarParameterValue(TEXT("White"),Snowing?1.f:0.f);
        P->SetScalarParameterValue(TEXT("PitchLight"),Pitch);
        P->SetScalarParameterValue(TEXT("ClockIndex"),float(K));
    }
    if(auto* Light=Find<UDirectionalLightComponent>(Sun))
    {
        Light->SetWorldRotation((-Beam).Rotation());
        Light->SetIntensity(S.Energy*W.Beam);
        Light->SetLightColor(SunColour);
        Light->SetLightSourceAngle(W.SunSize);
    }
    if(auto* Light=Find<UDirectionalLightComponent>(Fill))
    {
        Light->SetWorldRotation(FRotator(-58,S.Bearing+12,0));
        Light->SetIntensity(S.Fill*W.Diffuse);
        Light->SetLightColor(Between(FLinearColor(.637f,.793f,1.f),FLinearColor(.72f,.831f,.985f),Grey));
    }
    if(auto* Light=Find<USkyLightComponent>(Sky))
    {
        Light->SetIntensity(S.Ambient*(1.f+.073f*Grey));
        if(!Light->IsRealTimeCaptureEnabled()) Light->RecaptureSky();
    }
    if(auto* Fog=Find<UExponentialHeightFogComponent>(Haze))
    {
        Fog->SetFogDensity(W.Fog*(K==4?.497f:.619f)+(K==0?.0018f:0.f)+(K==3?.0007f:0.f));
        Fog->SetFogInscatteringColor(Horizon*(Night?.31f:.437f));
        Fog->SetDirectionalInscatteringColor(S.Sunlight*((1.f-Grey)*Day*.20f));
        Fog->SetFogHeightFalloff(.206f);
        Fog->SetStartDistance(Snowing?2320.f:4710.f);
        Fog->SetFogMaxOpacity(.971f);
        Fog->SetFogCutoffDistance(940000.f);
    }
    if(IsValid(Exposure))
    {
        auto& V=Exposure->Settings;
        V.bOverride_AutoExposureMinBrightness=V.bOverride_AutoExposureMaxBrightness=true;
        V.AutoExposureMinBrightness=V.AutoExposureMaxBrightness=S.Ev+W.Exposure;
        V.bOverride_AutoExposureBias=true; V.AutoExposureBias=-.026f;
        V.bOverride_ColorContrast=true; V.ColorContrast=FVector4(1,1,1,Night?1.089f:1.091f);
        V.bOverride_BloomIntensity=true; V.BloomIntensity=.192f+.203f*Dark;
        V.bOverride_MotionBlurAmount=true; V.MotionBlurAmount=.085f;
        V.bOverride_VignetteIntensity=true; V.VignetteIntensity=.187f;
    }
    for(const auto& I:Fixtures)
    {
        auto* Light=Find<ULightComponent>(I.Lamp);
        if(Light) Light->SetIntensity(FMath::Lerp(I.Day,I.Output,I.bPitch?Pitch:Daylight(Dark)));
    }
    for(AActor* A:Trees)
    {
        if(auto* C=Find<UStaticMeshComponent>(A); C && Leaves.IsValidIndex(J) && Leaves[J])
        {
            const int32 Slot=C->GetMaterialIndex(TEXT("Civic_Sprays"));
            if(Slot>=0 && C->GetMaterial(Slot)!=Leaves[J]) C->SetMaterial(Slot,Leaves[J]);
        }
    }
    bReady=true;
    UE_LOG(LogTemp,Display,TEXT("Munich lighting period=%d weather=%d pitch=%.3f wet=%d snow=%d darkness=%.3f lamps=%d"),
        K,J,Pitch,Raining,Snowing,Dark,Fixtures.Num());
}

void AMunichMatchday::Publish(float Dt,bool bReset)
{
    if(!bReady || Frame.Period!=Period || Frame.Weather!=Weather) RefreshLights();
    if(!GetWorld()) return;
    const auto& S=MunichDay::Keys[FMath::Clamp(int32(Period),0,4)];
    const auto& W=MunichDay::Presets[FMath::Clamp(int32(Weather),0,4)];
    Frame.Traffic=FMath::Clamp(TrafficDensity,0.f,1.f)*(bNaturalFlow?S.Traffic:1.f);
    Frame.Crowd=FMath::Clamp(PedestrianDensity,0.f,1.f)*(bNaturalFlow?S.Arrival*W.Arrival:1.f);
    Frame.bDeparting=bDeparting;
    Frame.Attendance=FMath::Clamp(Attendance,0.f,1.f);
    Frame.bReset=bReset; Frame.DeltaSeconds=Dt;
    Frame.Cue=ActiveCue; Elapsed=static_cast<float>(Frame.CueSeconds);
    if(GetWorld()->IsGameWorld())
    {
        if(auto* PC=GetWorld()->GetFirstPlayerController();PC && PC->PlayerCameraManager)
        {
            Frame.bHasEye=true;
            Frame.Eye=PC->PlayerCameraManager->GetCameraLocation();
        }
    }
    if(Parameters)
    {
        auto* P=GetWorld()->GetParameterCollectionInstance(Parameters);
        P->SetScalarParameterValue(TEXT("Seconds"),static_cast<float>(Frame.Seconds));
        float Cheer=0;
        if(ActiveCue!=EMunichCue::None)
        {
            const float Rise=FMath::SmoothStep(0.f,.47f,Elapsed);
            const float Fade=FMath::SmoothStep(0.f,1.3f,ProgrammeDuration(ActiveCue)-Elapsed);
            Cheer=Rise*Fade;
        }
        P->SetScalarParameterValue(TEXT("Cheer"),Cheer);
        P->SetScalarParameterValue(TEXT("Ceremony"),float(ActiveCue));
    }
    if(TurfParameters)
    {
        // The paper and ground layers share the same clock. The grass remains
        // compressed until the last paper prism retires, including the fade.
        const bool bPaper=ActiveCue==EMunichCue::Trophy;
        if(bReset)
            PressPhase=bPaper ? FMath::Clamp(Elapsed/.47f,0.f,1.f) : 0.f;
        else
            PressPhase=FMath::Clamp(PressPhase+(bPaper?Dt/.47f:-Dt/.78f),0.f,1.f);
        TurfPress=FMath::SmoothStep(0.f,1.f,PressPhase);
        GetWorld()->GetParameterCollectionInstance(TurfParameters)->SetScalarParameterValue(TEXT("TurfPress"),TurfPress);
    }
    if(IsValid(HillRotor))
    {
        // Kinematic preview. Coast to rest in low wind or snow. Integrate the
        // exponential response over the whole step, even at uneven frame rates.
        const double WindMS=Frame.Wind.Size()*.01;
        const double Target=(WindMS<2.9 || Weather==EMunichWeather::Snow)?0.:FMath::Min(18.,1.814*WindMS);
        const double Initial=RotorRPM;
        const double Decay=FMath::Exp(-.5*double(Dt));
        RotorRPM=bReset?Target:Target+(Initial-Target)*Decay;
        const double Angle=bReset?20.34+6.*Frame.Seconds*Target:
            RotorPhase+6.*(Target*Dt+2.*(Initial-Target)*(1.-Decay));
        RotorPhase=FMath::Fmod(Angle,360.);
        const FRotator Pose(0.,(-Frame.Wind).Rotation().Yaw,RotorPhase);
        if(!HillRotor->GetActorRotation().Equals(Pose,.00001))HillRotor->SetActorRotation(Pose);
    }
    for(AMunichLayer* Layer:SceneLayers) if(IsValid(Layer)) Layer->ApplyFrame(Frame);
}

float AMunichMatchday::ProgrammeDuration(EMunichCue P)
{
    switch(P)
    {
        case EMunichCue::Opening:return 9.f;
        case EMunichCue::Goal:return 5.f;
        case EMunichCue::Trophy:return 13.f;
        default:return 0.f;
    }
}

void AMunichMatchday::SetEnvironment(EMunichTime T,EMunichWeather W)
{
    Period=T; Weather=W;
    RefreshLights();
    Publish(0);
}
void AMunichMatchday::SetFlow(float Pedestrians,float Vehicles,float Seats,bool Departing)
{
    PedestrianDensity=FMath::Clamp(Pedestrians,0.f,1.f);
    TrafficDensity=FMath::Clamp(Vehicles,0.f,1.f);
    Attendance=FMath::Clamp(Seats,0.f,1.f);
    bDeparting=Departing;
    Publish(0);
}
void AMunichMatchday::PlayFireworks(EMunichCue P)
{
    if(ProgrammeDuration(P)<=0){StopFireworks();return;}
    ActiveCue=P; Frame.CueSeconds=0.; Frame.CueSerial=++ShowCount;
    if(GetWorld() && !GetWorld()->IsGameWorld() && !bPreview){bAutoStop=true;bPreview=true;}
    Publish(0);
    UE_LOG(LogTemp,Display,TEXT("Munich show begin cue=%d serial=%d duration=%.1f"),int32(P),ShowCount,ProgrammeDuration(P));
}
void AMunichMatchday::Opening(){PlayFireworks(EMunichCue::Opening);}
void AMunichMatchday::Goal(){PlayFireworks(EMunichCue::Goal);}
void AMunichMatchday::Trophy(){PlayFireworks(EMunichCue::Trophy);}
void AMunichMatchday::ClearCue()
{
    if(ActiveCue!=EMunichCue::None)UE_LOG(LogTemp,Display,TEXT("Munich show end cue=%d serial=%d elapsed=%.3f"),int32(ActiveCue),ShowCount,Frame.CueSeconds);
    ActiveCue=EMunichCue::None;Frame.CueSeconds=-1.;
    if(bAutoStop){bPreview=false;bAutoStop=false;}
}
void AMunichMatchday::StopFireworks()
{
    ClearCue();
    Publish(0);
}
void AMunichMatchday::SampleAt(double Seconds,EMunichCue P,float AtCueSeconds)
{
    bPreview=bAutoStop=false;
    Frame.Seconds=FMath::Max(Seconds,0.);
    if(AtCueSeconds>=0.f && AtCueSeconds<ProgrammeDuration(P))
    {
        // Seek and reverse playback always reconstruct the same authored show.
        // Only the live PlayFireworks command starts a new random variation.
        Frame.CueSerial=0;
        ActiveCue=P;Frame.CueSeconds=AtCueSeconds;
    }
    else{ActiveCue=EMunichCue::None;Frame.CueSeconds=-1.;}
    Publish(0,true);
}
void AMunichMatchday::ReviewPosition(FVector Position)
{
    Frame.bHasEye=true; Frame.Eye=Position;
}
void AMunichMatchday::StepScene(float Dt)
{
    if(!FMath::IsFinite(Dt) || Dt<0.f) return;
    Frame.Seconds+=Dt;
    if(ActiveCue!=EMunichCue::None)
    {
        // Accumulate in double precision. The blueprint-facing float is a read-only mirror.
        Frame.CueSeconds+=static_cast<double>(Dt);
        if(Frame.CueSeconds>=ProgrammeDuration(ActiveCue)-.000002) ClearCue();
    }
    Publish(Dt);
}
void AMunichMatchday::ApplyScene()
{
    bReady=false;
    SampleAt(StartSeconds,EMunichCue::None,-1.f);
}
void AMunichMatchday::TogglePreview(){bAutoStop=false;bPreview=!bPreview;if(!bReady)Publish(0,true);}
void AMunichMatchday::SelectPreviewCamera(int32 Index)
{
    auto* PC=GetWorld()->GetFirstPlayerController();
    if(!PC || Views.IsEmpty())return;
    AActor* Target=Views.IsValidIndex(Index)?static_cast<AActor*>(Views[Index].Get()):static_cast<AActor*>(PC->GetPawn());
    if(!IsValid(Target))return;
    SelectedCamera=Views.IsValidIndex(Index)?Index:-1;
    PC->SetViewTarget(Target);
}
void AMunichMatchday::CycleCamera()
{
    SelectPreviewCamera(SelectedCamera>=Views.Num()-1?-1:SelectedCamera+1);
}
void AMunichMatchday::FlyFromView()
{
    auto* PC=GetWorld()->GetFirstPlayerController();
    APawn* Pawn=PC?PC->GetPawn():nullptr;
    if(!Pawn || !Views.IsValidIndex(SelectedCamera) || !Views[SelectedCamera])return;
    // Keep the camera position and sightline, and retain the previous safe
    // position if the chosen view is too close to a wall for the explorer.
    auto* Source=Views[SelectedCamera].Get();
    const FRotator Look=Source->GetActorRotation();
    const FRotator Body(0.,Look.Yaw,0.);
    FVector Place=Source->GetActorLocation()-FVector(0.,0.,Pawn->BaseEyeHeight);
    if(GetWorld()->FindTeleportSpot(Pawn,Place,Body) && Pawn->TeleportTo(Place,Body,false,true))
        PC->SetControlRotation(Look);
    SelectPreviewCamera(-1);
}
void AMunichMatchday::CheckShortcuts()
{
    if(!bPreviewKeys || !GetWorld()->IsGameWorld())return;
    auto* Mode=GetWorld()->GetAuthGameMode();
    if(!Mode || Mode->GetClass()!=AGameModeBase::StaticClass())return;
    auto* PC=GetWorld()->GetFirstPlayerController(); if(!PC)return;
    if(bStartOnView && PC->GetPawn() && !Views.IsEmpty())
    {
        SelectPreviewCamera(0);
        bStartOnView=false;
    }
    const FKey Periods[]={EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five};
    const FKey WeatherKeys[]={EKeys::Six,EKeys::Seven,EKeys::Eight,EKeys::Nine,EKeys::Zero};
    for(int32 I=0;I<5;++I)
    {
        if(PC->WasInputKeyJustPressed(Periods[I])) SetEnvironment(EMunichTime(I),Weather);
        if(PC->WasInputKeyJustPressed(WeatherKeys[I])) SetEnvironment(Period,EMunichWeather(I));
    }
    if(PC->WasInputKeyJustPressed(EKeys::Z))Opening();
    if(PC->WasInputKeyJustPressed(EKeys::X))Goal();
    if(PC->WasInputKeyJustPressed(EKeys::T))Trophy();
    if(PC->WasInputKeyJustPressed(EKeys::V))StopFireworks();
    if(PC->WasInputKeyJustPressed(EKeys::N))bDeparting=!bDeparting;
    if(PC->WasInputKeyJustPressed(EKeys::M))CycleCamera();
    if(PC->WasInputKeyJustPressed(EKeys::K))SelectPreviewCamera(SelectedCamera<0?Views.Num()-1:SelectedCamera-1);
    if(PC->WasInputKeyJustPressed(EKeys::F))FlyFromView();
    if(PC->WasInputKeyJustPressed(EKeys::P))bPreviewPaused=!bPreviewPaused;
    if(PC->WasInputKeyJustPressed(EKeys::B))Attendance=Attendance>.01f?0.f:.88f;
}
void AMunichMatchday::BeginPlay()
{
    Super::BeginPlay();
    ApplyScene();
    bStartOnView=FParse::Param(FCommandLine::Get(),TEXT("MunichExplorer"));
#if WITH_EDITOR
    if(FParse::Param(FCommandLine::Get(),TEXT("MunichInputs"))) ProbeStep=0;
    bReviewProfile=FParse::Param(FCommandLine::Get(),TEXT("MunichProfile"));
    if(bReviewProfile || FParse::Param(FCommandLine::Get(),TEXT("MunichReview")))ReviewStep=0;
#endif
    UE_LOG(LogTemp,Display,TEXT("Munich ready layers=%d cameras=%d trees=%d fixtures=%d"),SceneLayers.Num(),Views.Num(),Trees.Num(),Fixtures.Num());
}
void AMunichMatchday::EndPlay(const EEndPlayReason::Type Reason)
{
    bPreview=bAutoStop=false;
    Super::EndPlay(Reason);
}
void AMunichMatchday::Tick(float Dt)
{
    Super::Tick(Dt);
    if(!GetWorld())return;
#if WITH_EDITOR
    if(ReviewStep>=0){ReviewTick();return;}
    if(!GetWorld()->IsGameWorld() && !SceneLayers.IsEmpty() && (bPreview || !bReady))
    {
        // During live viewport navigation the observer follows the editor.
        // Deterministic captures use ReviewPosition, SampleAt and StepScene instead.
        const auto& Eyes=GetWorld()->ViewLocationsRenderedLastFrame;
        if(!Eyes.IsEmpty()) ReviewPosition(Eyes[0]);
        if(!bReady)
        {
            const bool bContinue=bPreview;
            ApplyScene();
            bPreview=bContinue;
        }
    }
#endif
    if(!GetWorld()->IsGameWorld() && !bPreview)return;
    CheckShortcuts();
#if WITH_EDITOR
    if(ProbeStep>=0)VerifyPreviewControls();
#endif
    StepScene(bPreviewPaused?0.f:Dt);
}
#if WITH_EDITOR
#include "Munich/MunichPreviewCheck.inl"
bool AMunichMatchday::ShouldTickIfViewportsOnly() const{return bPreview || (!bReady && !SceneLayers.IsEmpty());}
void AMunichMatchday::ReviewTick()
{
    // Editor standalone only. Exercise the actual saved world, its camera rig and the public event API.
    struct FStep
    {
        int32 Camera, Time, Weather, Show;
        float At;
        const TCHAR* Name;
    };
    const FStep Sequence[]={
        {2,0,0,0,0,TEXT("Morning")},{1,1,1,0,0,TEXT("Noon")},{4,2,2,0,0,TEXT("Walk")},
        {3,3,3,0,0,TEXT("GateRain")},{5,4,3,0,0,TEXT("RoadRain")},{6,2,4,0,0,TEXT("U6Snow")},
        {12,4,0,0,0,TEXT("A9")},{0,4,0,1,3.30f,TEXT("Opening")},{10,3,0,2,1.42f,TEXT("Goal")},
        {11,4,0,3,6.82f,TEXT("Foil")},{9,4,0,3,9.30f,TEXT("Trophy")},{1,4,0,0,0,TEXT("Clear")},
        {7,3,2,0,0,TEXT("Roof")},{15,1,0,0,0,TEXT("Stand")},{3,4,0,0,0,TEXT("Exit")}
    };
    if(ReviewShot>=UE_ARRAY_COUNT(Sequence))
    {
        if(ReviewStep++==0) UE_LOG(LogTemp,Display,TEXT("MUNICH STANDALONE VERIFIED %d"),ReviewShot);
        StepScene(1.f/30.f);
        return;
    }
    auto* PC=GetWorld()->GetFirstPlayerController();
    if(!PC || !PC->PlayerCameraManager)return;
    const FStep& K=Sequence[ReviewShot];
    const int32 Hold=bReviewProfile?68:31;
    if(ReviewStep==0)
    {
        if(!Views.IsValidIndex(K.Camera) || !Views[K.Camera])return;
        PC->SetViewTarget(Views[K.Camera].Get());
        SetEnvironment(EMunichTime(K.Time),EMunichWeather(K.Weather));
        bDeparting=(ReviewShot==UE_ARRAY_COUNT(Sequence)-1);
        if(K.Show==0)StopFireworks();
        else if(ActiveCue!=EMunichCue(K.Show))PlayFireworks(EMunichCue(K.Show));
        SampleAt(11.+K.At,EMunichCue(K.Show),K.At);
    }
    ++ReviewStep;
    if(bReviewProfile)StepScene(1.f/30.f);
    else StepScene(0);
    if(ReviewStep==Hold-6)
    {
        int32 Cars=0,Near=0,People=0,Umbrellas=0,Fans=0,Sparks=0,Foil=0,WeatherCells=0;
        for(AMunichLayer* Layer:SceneLayers)
        {
            if(auto* Road=Cast<AMunichTraffic>(Layer)){Cars=Road->ActiveCars;Near=Road->CloseCars;}
            if(auto* Walk=Cast<AMunichPeople>(Layer)){People=Walk->PedestrianCount;Umbrellas=Walk->UmbrellaCount;}
            if(auto* Row=Cast<AMunichAudience>(Layer))Fans=Row->Occupied;
            if(auto* Fire=Cast<AMunichFireworks>(Layer)){Sparks=Fire->ActiveSparkPrisms;Foil=Fire->ActiveConfetti;}
            if(auto* Snow=Cast<AMunichStorm>(Layer))WeatherCells=Snow->VisibleCells;
        }
        UE_LOG(LogTemp,Display,TEXT("Munich sample name=%s frame=%d cars=%d near=%d people=%d umbrellas=%d seats=%d sparks=%d foil=%d banks=%d"),
            K.Name,ReviewShot*Hold+ReviewStep,Cars,Near,People,Umbrellas,Fans,Sparks,Foil,WeatherCells);
        if(!bReviewProfile) FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/FString::Printf(TEXT("Munich_%02d_%s.png"),ReviewShot,K.Name),false,false);
    }
    if(ReviewStep>=Hold){ReviewStep=0;++ReviewShot;}
}
#endif
