#include "SanSiro/SiroDirector.h"
#include "SanSiro/SiroFlow.h"
#include "Match3D/SupporterSection.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Level.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Camera/CameraActor.h"
#include "Camera/PlayerCameraManager.h"
#include "Camera/CameraComponent.h"
#include "InputCoreTypes.h"
#include "Engine/GameViewportClient.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SBoxPanel.h"
#include "Styling/CoreStyle.h"
#include "SanSiro/SiroLinea.inl"
#include "SanSiro/SiroTraining.inl"
#include "SanSiro/coreografia.inl"

ASiroDirector::ASiroDirector()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("LocalOrigin")));
    PrimaryActorTick.bCanEverTick=true;
    // Move the camera mounts before PlayerCameraManager reads the current frame.
    PrimaryActorTick.TickGroup=TG_PrePhysics;
}

void ASiroDirector::BeginPlay()
{
    Super::BeginPlay();
    if (GetNetMode()==NM_DedicatedServer || Hours.Num()!=5 || Weathers.Num()!=7 ||
        !Hours.IsValidIndex(int32(TimeOfDay)) || !Weathers.IsValidIndex(int32(Weather)))
    {
        SetActorTickEnabled(false);
        return;
    }
    TMap<UMaterialInterface*,UMaterialInstanceDynamic*> Bound;
    for(AActor* A:GetLevel()->Actors)
    {
        if(!IsValid(A)) continue;
        if(!SiteIndex && A->ActorHasTag(TEXT("SiroTifo")))
        {
            if(!Tifo) Tifo=MakeShared<FSiroTifo>();
            Tifo->Bind(*A);
        }
        if(!SiteIndex && A->ActorHasTag(TEXT("Linea16")))
        {
            if(!Tram)Tram=MakeShared<FSiroLinea>();
            Tram->Bind(*A);
        }
        if(SiteIndex && A->ActorHasTag(TEXT("SiroPractice")))
        {
            if(!Practice)Practice=MakeShared<FSiroPractice>();
            Practice->Bind(*A);
            if(auto* Body=A->FindComponentByClass<USkeletalMeshComponent>())Body->AddTickPrerequisiteActor(this);
        }
        if(A->ActorHasTag(TEXT("SiroClock"))) ClockHands.Add(A);
        if(A->ActorHasTag(TEXT("SiroArrivals")) || A->ActorHasTag(TEXT("SiroEarly")))
            if(auto* B=Cast<ASupporterSection>(A)) Banks.Add(B);
        if(ASiroFlow* S=Cast<ASiroFlow>(A)) Traffic=S;
        if(ASiroFireworks* F=Cast<ASiroFireworks>(A)) Fireworks=F;
        if(A->ActorHasTag(TEXT("SiroSun"))) Sun=A->FindComponentByClass<UDirectionalLightComponent>();
        if(A->ActorHasTag(TEXT("SiroFill"))) Fill=A->FindComponentByClass<UDirectionalLightComponent>();
        if(A->ActorHasTag(TEXT("SiroSky"))) Sky=A->FindComponentByClass<USkyLightComponent>();
        if(A->ActorHasTag(TEXT("SiroMist"))) Fog=A->FindComponentByClass<UExponentialHeightFogComponent>();
        if(A->ActorHasTag(TEXT("SiroExposure"))) Exposure=Cast<APostProcessVolume>(A);
        if(A->ActorHasTag(TEXT("SiroDome")))
        {
            if(auto* D=A->FindComponentByClass<UStaticMeshComponent>()) Dome=D->CreateDynamicMaterialInstance(0);
        }
        const bool Bank=A->ActorHasTag(TEXT("SiroBank")),Wall=A->ActorHasTag(TEXT("SiroWall"));
        if(Bank || Wall || A->ActorHasTag(TEXT("SiroStreet")))
        {
            for(FName N:A->Tags)
            {
                FString Str=N.ToString();
                if(!Str.RemoveFromStart(TEXT("Candela_"))) continue;
                if(auto* S=A->FindComponentByClass<ULightComponent>())
                {
                    Spots.Add(S);
                    Power.Add(FCString::Atof(*Str));
                    LightType.Add(Bank?2:Wall?1:A->ActorHasTag(TEXT("SiroSalone"))?3:0);
                }
            }
        }
        const bool Tree=A->ActorHasTag(TEXT("SiroTree")),Fan=A->ActorHasTag(TEXT("SiroFans"));
        if(!Tree && !Fan && !A->ActorHasTag(TEXT("SiroSurface"))) continue;
        auto* Mesh=A->FindComponentByClass<UStaticMeshComponent>();
        if(!Mesh) continue;
        for(int32 I=0;I<Mesh->GetNumMaterials();++I)
        {
            auto* Base=Mesh->GetMaterial(I);
            if(!Base) continue;
            if(!Tree && !Fan && !Base->GetName().StartsWith(TEXT("MI_Live_")) && !Base->GetName().StartsWith(TEXT("M_SS_Rye"))) continue;
            auto*& M=Bound.FindOrAdd(Base);
            if(!M)
            {
                M=UMaterialInstanceDynamic::Create(Base,this);
                (Tree?Trees:Fan?Fans:Facings).Add(M);
            }
            Mesh->SetMaterial(I,M);
        }
    }
    bLaunch=FParse::Param(FCommandLine::Get(),TEXT("SiroTour"));
    BuildWeather();
    if(Tram){Tram->Setup();Tram->Run(0.,Fall);}
    bReady=true;
    SetScene(TimeOfDay,Weather,0.f);
    UE_LOG(LogTemp,Display,TEXT("SIRO BIND site=%d light=%d sky=%d fog=%d exposure=%d dome=%d spots=%d city=%d trees=%d fans=%d traffic=%d pyro=%d cells=%d"),
        SiteIndex,int32(!!Sun && !!Fill),!!Sky,!!Fog,!!Exposure,!!Dome,Spots.Num(),Facings.Num(),Trees.Num(),Fans.Num(),!!Traffic,!!Fireworks,Drops.Num());
#if WITH_EDITOR
    LoadReview();
#endif
}

void ASiroDirector::SetTimeOfDay(ESiroTime NewTime,float Seconds)
{
    SetScene(NewTime,Weather,Seconds);
}
void ASiroDirector::SetWeather(ESiroWeather NewWeather,float Seconds)
{
    SetScene(TimeOfDay,NewWeather,Seconds);
}
void ASiroDirector::SetScene(ESiroTime NewTime, ESiroWeather NewWeather, float Seconds)
{
    if(!Hours.IsValidIndex(int32(NewTime)) || !Weathers.IsValidIndex(int32(NewWeather))) return;
    DayCursor=-1;
    TimeOfDay=NewTime;
    Weather=NewWeather;
    if(!bReady) return;
    static constexpr float Minutes[]={440.f,725.f,940.f,1115.f,1270.f};
    if(FixedOccupancy<0 && DisplayedTime!=int32(NewTime))
    {
        DisplayedTime=int32(NewTime);
        RefreshBank=0;
    }
    FromDial=Dial;
    TargetDial=Minutes[int32(NewTime)];
    FromHour=Now;
    FromSky=Air;
    Elapsed=0;
    Duration=FMath::IsFinite(Seconds)?FMath::Clamp(Seconds,0.f,7200.f):0.f;
    if(Duration<=0) Apply(1.f);
    UE_LOG(LogTemp,Display,TEXT("SIRO SET time=%d weather=%d fade=%.3f"),int32(TimeOfDay),int32(Weather),Duration);
}

void ASiroDirector::PlayDayTour(float SecondsPerPeriod)
{
    if(!bReady || Hours.Num()!=5 || !FMath::IsFinite(SecondsPerPeriod)) return;
    PeriodSeconds=FMath::Clamp(SecondsPerPeriod,1.f,7200.f);
    SetScene(ESiroTime::Morning,Weather,0.f);
    DayCursor=1;
    DayCountdown=.5f*PeriodSeconds;
    UE_LOG(LogTemp,Display,TEXT("SIRO DAY begin period=%.3f weather=%d"),PeriodSeconds,int32(Weather));
}

void ASiroDirector::AdvanceDayTour(float Dt)
{
    if(DayCursor<1) return;
    DayCountdown-=Dt;
    if(DayCountdown>0.f) return;
    if(DayCursor>=Hours.Num())
    {
        UE_LOG(LogTemp,Display,TEXT("SIRO DAY complete clock=%d weather=%d"),int32(TimeOfDay),int32(Weather));
        DayCursor=-1;
        return;
    }
    const int32 NextHour=DayCursor;
    SetScene(static_cast<ESiroTime>(NextHour),Weather,.88f*PeriodSeconds);
    DayCursor=NextHour+1;
    DayCountdown+=PeriodSeconds;
}

void ASiroDirector::Apply(float Alpha)
{
    const auto& To=Hours[int32(TimeOfDay)];
    const auto& Target=Weathers[int32(Weather)];
    const float T=FMath::SmoothStep(0.f,1.f,Alpha);
    // The transition always starts at the displayed state, even after an interrupted fade.
#define SIRO_BLEND(member) Now.member=FMath::Lerp(FromHour.member,To.member,T)
    UpdateDials(T);
    SIRO_BLEND(Altitude); SIRO_BLEND(SunPower); SIRO_BLEND(FillPower);
    Now.Azimuth=FromHour.Azimuth+T*FMath::FindDeltaAngleDegrees(FromHour.Azimuth,To.Azimuth);
    SIRO_BLEND(SkyPower); SIRO_BLEND(Exposure); SIRO_BLEND(Fog); SIRO_BLEND(Night); SIRO_BLEND(Demand);
    SIRO_BLEND(Sun); SIRO_BLEND(Ambient); SIRO_BLEND(Zenith); SIRO_BLEND(Horizon); SIRO_BLEND(Sunlit); SIRO_BLEND(Shade);
#undef SIRO_BLEND
    Air.Mist=FMath::Lerp(FromSky.Mist,Target.Mist,T);
    Air.Wind=FMath::Lerp(FromSky.Wind,Target.Wind,T);
    Air.Cover=FMath::Lerp(FromSky.Cover,Target.Cover,T);
    Air.Rain=FMath::Lerp(FromSky.Rain,Target.Rain,FMath::SmoothStep(0.f,.78f,Alpha));
    Air.Snow=FMath::Lerp(FromSky.Snow,Target.Snow,T);
    Air.Wet=FMath::Lerp(FromSky.Wet,Target.Wet,FMath::SmoothStep(.15f,1.f,Alpha));
    const float Occlusion=FMath::SmoothStep(.21f,.99f,Air.Cover);
    const float Dark=Now.Night;
    const float LightUp=FMath::Clamp(Dark*1.34f+.22f*Occlusion+.078f*Air.Rain,0.f,1.f);
    const auto Ray=FRotator(-Now.Altitude,Now.Azimuth+180.f,0);
    const FVector Dir=-Ray.Vector();
    if(Dome)
    {
        Dome->SetVectorParameterValue(TEXT("Solar"),FLinearColor(Dir.X,Dir.Y,Dir.Z));
        Dome->SetVectorParameterValue(TEXT("Zenith"),Now.Zenith);
        Dome->SetVectorParameterValue(TEXT("Horizon"),Now.Horizon);
        Dome->SetVectorParameterValue(TEXT("Sunlit"),Now.Sunlit);
        Dome->SetVectorParameterValue(TEXT("Shade"),Now.Shade);
        Dome->SetScalarParameterValue(TEXT("Night"),Dark);
        Dome->SetScalarParameterValue(TEXT("Cover"),Air.Cover);
    }
    if(Sun)
    {
        Sun->SetWorldRotation(Ray);
        Sun->SetIntensity(Now.SunPower*(1.f-.91f*Occlusion));
        Sun->SetLightColor(FMath::Lerp(Now.Sun,FLinearColor(.72f,.811f,1.f),Occlusion*.83f));
        Sun->SetLightSourceAngle(.81f+Occlusion*3.85f);
    }
    if(Fill)
    {
        Fill->SetWorldRotation(FRotator(-37.,Now.Azimuth,0.));
        Fill->SetIntensity(Now.FillPower*(1.f+.43f*Occlusion));
        Fill->SetLightColor(FMath::Lerp(Now.Ambient,FLinearColor(.827f,.876f,.98f),Occlusion*.74f));
    }
    if(Sky) Sky->SetIntensity(Now.SkyPower*(1.f+.12f*Occlusion));
    if(Exposure)
    {
        auto& S=Exposure->Settings;
        S.AutoExposureMinBrightness=S.AutoExposureMaxBrightness=Now.Exposure-.32f*Occlusion*(1.f-Dark);
        S.BloomIntensity=.268f+.175f*LightUp;
    }
    if(Fog)
    {
        Fog->SetFogInscatteringColor(FMath::Lerp(Now.Horizon*.122f,Now.Shade*.22f,Occlusion*.86f));
        Fog->SetFogDensity(Now.Fog+.031f*Air.Mist+.009f*Occlusion+.041f*FMath::SmoothStep(.76f,1.f,Air.Mist));
        Fog->SetStartDistance(5600.f-4900.f*Air.Mist);
    }
    for(int32 I=0;I<Spots.Num();++I)
    {
        auto* S=Spots[I].Get();
        if(!IsValid(S)) continue;
        // A running tram is enclosed even at noon. Keep light on the seated faces,
        // and do not drive the street network with this interior dimmer.
        const float Weight=LightType[I]==3 ? .275f+.668f*Dark+.057f*Occlusion :
            (LightType[I]==2 ? LightUp : (LightType[I]==1 ? Dark*Dark : FMath::Min(1.f,Dark+.13f*Occlusion)));
        S->SetIntensity(Power[I]*Weight);
        S->SetVisibility(Weight>.015f);
    }
    for(auto* Arr:{&Trees,&Facings})
    {
        for(UMaterialInstanceDynamic* M:*Arr)
        {
            M->SetScalarParameterValue(TEXT("Wind"),Air.Wind);
            M->SetScalarParameterValue(TEXT("Rain"),Air.Wet);
            M->SetScalarParameterValue(TEXT("Snow"),Air.Snow);
            if(Arr==&Facings)
            {
                M->SetScalarParameterValue(TEXT("Night"),Dark);
                M->SetScalarParameterValue(TEXT("Bank"),LightUp);
                M->SetScalarParameterValue(TEXT("Falling"),Air.Rain);
            }
        }
    }
    if(Traffic)
    {
        Traffic->SetRoadMoisture(Air.Wet);
        Traffic->SetConditions(Air.Wind,Air.Rain,Air.Snow,Dark,Now.Demand);
    }
    if(Fireworks) Fireworks->SetConditions(Air.Wind,Air.Rain,Dark);
    for(int32 I=0;I<Fall.Num();++I)
    {
        const bool IsSnow=I>0;
        auto* M=Fall[I].Get();
        M->SetScalarParameterValue(TEXT("Night"),Dark);
        M->SetScalarParameterValue(TEXT("Wind"),Air.Wind);
        M->SetScalarParameterValue(TEXT("Visibility"),IsSnow?.78f*Air.Snow:.207f*Air.Rain);
    }
    for(int32 I=0;I<Drops.Num();++I) Drops[I]->SetVisibility((I<18?Air.Rain:Air.Snow)>.015f);
    if(Alpha>=1.f)
    {
        UE_LOG(LogTemp,Display,TEXT("SIRO LIGHT key=%d weather=%d altitude=%.1f sun=%.3f dark=%.3f bank=%.3f wind=%.3f wet=%.3f snow=%.3f rain=%.3f cover=%.3f"),
            int32(TimeOfDay),int32(Weather),Now.Altitude,Sun?Sun->Intensity:0.f,Dark,LightUp,Air.Wind,Air.Wet,Air.Snow,Air.Rain,Air.Cover);
    }
}

void ASiroDirector::BuildWeather()
{
    if(!RainMesh || !RainMaterial || !SnowMesh || !SnowMaterial) return;
    // Fixed 26 m cells. Walking through a tile boundary changes only the offscreen border,
    // rather than dragging a sheet of rain along with the camera.
    for(int32 Kind=0;Kind<2;++Kind)
    {
        auto* Mat=UMaterialInstanceDynamic::Create(Kind?SnowMaterial.Get():RainMaterial.Get(),this);
        Mat->SetScalarParameterValue(TEXT("Campus"),float(SiteIndex));
        Fall.Add(Mat);
        for(int32 I=0;I<18;++I)
        {
            auto* Mesh=NewObject<UStaticMeshComponent>(this);
            Mesh->SetupAttachment(RootComponent);
            Mesh->SetMobility(EComponentMobility::Movable);
            Mesh->SetStaticMesh(Kind?SnowMesh:RainMesh);
            Mesh->SetMaterial(0,Mat);
            Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Mesh->SetCanEverAffectNavigation(false);
            Mesh->SetCastShadow(false);
            Mesh->SetVisibleInRayTracing(false);
            Mesh->bAffectDistanceFieldLighting=false;
            Mesh->SetBoundsScale(1.86f);
            Mesh->SetVisibility(false);
            Mesh->RegisterComponent();
            Drops.Add(Mesh);
        }
    }
}

void ASiroDirector::FallAround(const FVector& Origin)
{
    if(Air.Rain<=.015f && Air.Snow<=.015f) return;
    const FIntVector Cell(FMath::RoundToInt(Origin.X/2600.),FMath::RoundToInt(Origin.Y/2600.),FMath::RoundToInt(Origin.Z/1400.));
    if(Cell==LastCell) return;
    LastCell=Cell;
    for(int32 I=0;I<Drops.Num();++I)
    {
        const int32 X=Cell.X+(I%3)-1,Y=Cell.Y+(I/3)%3-1,Z=Cell.Z+(I/9)%2-1;
        const FVector At(X*2600.,Y*2600.,Z*1400.);
        Drops[I]->SetWorldLocation(At,false,nullptr,ETeleportType::TeleportPhysics);
    }
}

void ASiroDirector::Celebrate(ESiroCue Cue,int32 Seed)
{
    if(!IsValid(Fireworks)) return;
    Fireworks->PlayCue(Cue,Seed);
    CheerStrength=(Cue==ESiroCue::Goal?1.f:(Cue==ESiroCue::Champions?.95f:.76f));
    CheerTime=Fireworks->GetDuration()+1.2f;
}
void ASiroDirector::EndCelebration()
{
    if(IsValid(Fireworks)) Fireworks->StopShow();
    CheerTime=0;
}
void ASiroDirector::Crowd(float Dt)
{
    if(CheerTime<=0 && Cheer<=0) return;
    CheerTime=FMath::Max(0.f,CheerTime-Dt);
    Cheer=FMath::FInterpConstantTo(Cheer,CheerTime>0?CheerStrength:0.f,Dt,CheerTime>0?3.11f:.77f);
    for(UMaterialInstanceDynamic* M:Fans) M->SetScalarParameterValue(TEXT("Cheer"),Cheer);
}
void ASiroDirector::TourCamera(int32 Index)
{
    auto* PC=GetWorld()->GetFirstPlayerController();
    if(!PC) return;
    TourIndex=TourStops.IsValidIndex(Index)?Index:-1;
    AActor* Next=TourIndex<0?static_cast<AActor*>(PC->GetPawn()):static_cast<AActor*>(TourStops[TourIndex].Get());
    if(!Next) return;
    if(bLaunch && TourIndex<0 && PC->GetViewTarget()!=Next)
    {
        FVector P; FRotator R;
        PC->GetPlayerViewPoint(P,R);
        Next->SetActorLocation(P,false,nullptr,ETeleportType::TeleportPhysics);
        PC->SetControlRotation(R);
    }
    PC->SetViewTarget(Next);
    if(PC->PlayerCameraManager) PC->PlayerCameraManager->SetGameCameraCutThisFrame();
}
void ASiroDirector::Ride(APlayerController* PC)
{
    if(!Tram || !PC)return;
    if(auto* Cab=Tram->ChangeView())
    {
        PC->SetViewTarget(Cab);
        if(PC->PlayerCameraManager) PC->PlayerCameraManager->SetGameCameraCutThisFrame();
        UE_LOG(LogTemp,Display,TEXT("SIRO ON BOARD %s"),*GetNameSafe(Cab));
    }
}
void ASiroDirector::ReadTourInput(APlayerController* PC)
{
    if(!PC || !bTourKeys) return;
    const FKey Times[]={EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five};
    const FKey WeatherKeys[]={EKeys::Z,EKeys::X,EKeys::C,EKeys::V,EKeys::B,EKeys::N,EKeys::M};
    for(int32 I=0;I<5;I++) if(PC->WasInputKeyJustPressed(Times[I])) SetTimeOfDay(ESiroTime(I));
    for(int32 I=0;I<7;I++) if(PC->WasInputKeyJustPressed(WeatherKeys[I])) SetWeather(ESiroWeather(I));
    if(PC->WasInputKeyJustPressed(EKeys::J)) Celebrate(ESiroCue::Opening);
    if(PC->WasInputKeyJustPressed(EKeys::K)) Celebrate(ESiroCue::Goal);
    if(PC->WasInputKeyJustPressed(EKeys::L)) Celebrate(ESiroCue::Champions);
    if(PC->WasInputKeyJustPressed(EKeys::BackSpace)) EndCelebration();
    if(PC->WasInputKeyJustPressed(EKeys::Zero)) TourCamera(0);
    if(ActorHasTag(TEXT("SiroVisit006")))
    {
        const FKey Stops[]={EKeys::Six,EKeys::Seven,EKeys::Eight,EKeys::Nine};
        for(int32 I=0;I<4;++I) if(PC->WasInputKeyJustPressed(Stops[I])) TourCamera(I+1);
    }
    if(PC->WasInputKeyJustPressed(EKeys::P)) TourCamera(TourIndex+1);
    if(PC->WasInputKeyJustPressed(EKeys::O)) TourCamera(TourIndex>0?TourIndex-1:TourStops.Num()-1);
    if(PC->WasInputKeyJustPressed(EKeys::Y)) PlayDayTour();
    if(PC->WasInputKeyJustPressed(EKeys::H)) ShowGuide(!Guide.IsValid());
    if(PC->WasInputKeyJustPressed(EKeys::I)) Ride(PC);
    if(Tifo && PC->WasInputKeyJustPressed(EKeys::U)) SetTifo(!Tifo->bRaised);
    if(PC->WasInputKeyJustPressed(EKeys::T)) TourCamera(-1);
}
void ASiroDirector::Tick(float Dt)
{
    Super::Tick(Dt);
    if(!bReady) return;
    auto* PC=GetWorld()->GetFirstPlayerController();
#if WITH_EDITOR
    if(Review.IsValid() && PC) Capture(PC);
    else
#endif
    {
        if(bLaunch && !bTourReady && PC && PC->GetPawn()) LaunchTour(PC);
        ReadTourInput(PC);
    }
    if(DayCursor>0) AdvanceDayTour(Dt);
    if(Elapsed<Duration)
    {
        Elapsed=FMath::Min(Elapsed+Dt,Duration);
        Apply(Elapsed/Duration);
    }
    if(Tram)
    {
        Tram->Run(Dt,Fall);
        if(Traffic)Traffic->UpdateBoarding(Tram->Clock,Tram->Track);
    }
    if(Practice)Practice->Run(Dt,Now.Demand,Air.Rain,Air.Snow,Now.Night);
    CloudClock+=Dt*(.48f+Air.Wind*3.86f);
    if(Dome) Dome->SetScalarParameterValue(TEXT("FlowTime"),CloudClock);
    if(PC)
    {
        FVector Origin;
        FRotator Rot;
        PC->GetPlayerViewPoint(Origin,Rot);
        FallAround(Origin);
    }
    if(RefreshBank>=0) UpdateGates();
    Crowd(Dt);
    if(Tifo) Tifo->Run(Dt,Fans);
}
void ASiroDirector::EndPlay(const EEndPlayReason::Type Why)
{
    ShowGuide(false);
    Tram.Reset();
    Practice.Reset();
    Tifo.Reset();
    bReady=false;
    Super::EndPlay(Why);
}
#if WITH_EDITOR
#include "SanSiro/SiroReview.inl"
#endif

void ASiroDirector::UpdateDials(float Ratio)
{
    Dial=FMath::Lerp(FromDial,TargetDial,Ratio);
    for(const auto& X:ClockHands)
    {
        auto* A=X.Get();
        if(!A) continue;
        const bool IsMinute=A->ActorHasTag(TEXT("Minute"));
        const double Angle=-FMath::Fmod(Dial*(IsMinute?6.f:.5f),360.f);
        const double Side=A->ActorHasTag(TEXT("Reverse")) ? 180. : 0.;
        A->SetActorRotation(FRotator(Angle,Side,0.),ETeleportType::TeleportPhysics);
    }
    if(Ratio==1.f && ClockHands.Num()>0)
        UE_LOG(LogTemp,Display,TEXT("SIRO CLOCK %d hands=%d"),FMath::RoundToInt(Dial),ClockHands.Num());
}

// Informational legend for the opt-in local tour. It never intercepts controls.
void ASiroDirector::ShowGuide(bool bShow)
{
    auto* V=GetWorld()?GetWorld()->GetGameViewport():nullptr;
    if(Guide.IsValid())
    {
        if(V) V->RemoveViewportWidgetContent(Guide.ToSharedRef());
        Guide.Reset();
    }
    if(!V || !bShow) return;
    const auto Ink=FLinearColor(.9f,.935f,.98f,1.f);
    const auto Cyan=FLinearColor(.32f,.835f,.946f,1.f);
    TSharedRef<SVerticalBox> Rows=SNew(SVerticalBox);
    auto TextLine=[&](const TCHAR* Str,int32 Size,FLinearColor Tint,bool Bold=false)
    {
        Rows->AddSlot().AutoHeight().Padding(0.f,2.f)
        [
            SNew(STextBlock)
            .Font(FCoreStyle::GetDefaultFontStyle(Bold ? "Bold" : "Regular",Size))
            .ColorAndOpacity(FSlateColor(Tint))
            .Text(FText::FromString(Str))
        ];
    };
    TextLine(SiteIndex==0?TEXT("SAN SIRO    /    梅阿查"):SiteIndex==1?TEXT("INTERELLO    /    青训基地"):TEXT("APPIANO GENTILE    /    一队基地"),15,Cyan,true);
    TextLine(TEXT("1  早晨    2  正午    3  下午    4  黄昏    5  夜幕    Y  演示全天"),12,Ink);
    TextLine(TEXT("Z  晴     X  风     C  阴     V  雨     B  雪     N  雨后     M  雾"),12,Ink);
    if(ActorHasTag(TEXT("SiroVisit006")))
        TextLine(SiteIndex==0 ? TEXT("0  全景    6  橙看台    7  站台    8  车流    9  烟花远景")
            : TEXT("0  全景    6  跑圈    7  步道    8  路口    9  训练器材"),12,Cyan);
    if(SiteIndex==0) TextLine(TEXT("J  开场烟花     K  进球     L  颁奖     ⌫  停止    （含闪光）"),12,Ink);
    if(Tram)TextLine(TEXT("I  乘坐 16 路电车，再按可切换车内视角"),11,Ink);
    if(Tifo)TextLine(TEXT("U  看台举牌  ·  再按收起"),11,Ink);
    TextLine(TEXT("O / P  切换机位      T  自由飞行      H  隐藏或显示按键"),11,Cyan);
    TextLine(TEXT("自由飞行时，鼠标转向，W A S D 移动，E / Q 升降"),11,Ink);
    Guide=SNew(SOverlay).Visibility(EVisibility::HitTestInvisible)
        +SOverlay::Slot().VAlign(VAlign_Bottom).HAlign(HAlign_Left).Padding(24.f,0.f,24.f,24.f)
        [
            SNew(SBorder)
            .BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
            .BorderBackgroundColor(FLinearColor(.006f,.017f,.036f,.86f))
            .Padding(FMargin(17.f,10.f))
            [Rows]
        ];
    V->AddViewportWidgetContent(Guide.ToSharedRef(),5);
}
void ASiroDirector::LaunchTour(APlayerController* PC)
{
    if(!PC || !PC->IsLocalPlayerController()) return;
    bTourReady=true;
    PC->SetInputMode(FInputModeGameOnly());
    PC->SetShowMouseCursor(false);
    TourCamera(0);
    ShowGuide(true);
    UE_LOG(LogTemp,Display,TEXT("SIRO TOUR site=%d guide=%d stops=%d view=%s"),SiteIndex,Guide.IsValid(),TourStops.Num(),*GetNameSafe(PC->GetViewTarget()));
}


void ASiroDirector::SetOccupancy(float Ratio)
{
    FixedOccupancy=Ratio<0.f || !FMath::IsFinite(Ratio)?-1.f:FMath::Clamp(Ratio,0.f,1.f);
    DisplayedTime=int32(TimeOfDay);
    RefreshBank=0;
}

void ASiroDirector::UpdateGates()
{
    // No changes to the host's attendance model. Refresh distinct banks once, in batches.
    // The per-bank shuffle in the shared SupporterSection is stable over the visit.
    static constexpr float Lower[]={.21f,.56f,.91f,.989f,1.f};
    static constexpr float Later[]={.018f,.16f,.42f,.82f,.983f};
    const int32 Key=FMath::Clamp(int32(TimeOfDay),0,4);
    const float Alpha=Duration>0.f?FMath::Clamp(Elapsed/Duration,0.f,1.f):1.f;
    const int32 Ready=FMath::CeilToInt(Banks.Num()*Alpha);
    const int32 Limit=FMath::Min(Ready,RefreshBank+3);
    for(;RefreshBank<Limit;++RefreshBank)
    {
        auto* B=Banks[RefreshBank].Get();
        if(B)
        {
            const float R=B->ActorHasTag(TEXT("SiroEarly"))?Lower[Key]:Later[Key];
            B->SetAttendance(FixedOccupancy<0?R:FixedOccupancy);
        }
    }
    if(RefreshBank>=Banks.Num())
    {
        RefreshBank=-1;
        if(!Banks.IsEmpty())
        {
            int32 Count=0;
            for(auto& Ref:Banks) if(auto* B=Ref.Get()) Count+=B->Spectators->GetInstanceCount();
            UE_LOG(LogTemp,Display,TEXT("SIRO CROWD time=%d blocks=%d tickets=%d"),Key,Banks.Num(),Count);
        }
    }
}
