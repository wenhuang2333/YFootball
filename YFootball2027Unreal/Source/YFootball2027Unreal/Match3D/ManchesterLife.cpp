#include "ManchesterLife.h"
#include "ManchesterRoutes.h"
#include "Match3D/VenueTour.h"
#include "Match3D/FootballMatchManager.h"
#include "Match3D/FootballPitchActor.h"
#include "Match3D/FootballGoal.h"
#include "Munich/MunichFireworks.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "InputCoreTypes.h"
#include "Camera/CameraActor.h"
#include "Camera/PlayerCameraManager.h"
#include "Camera/CameraComponent.h"
#include "Match3D/FootballPlayerController.h"

namespace Manchester
{
struct Hour
{
    float Alt,Az,Key,Ambient,Dark;
    FLinearColor Sun,Sky,Horizon,Cloud,Shade;
};
const Hour Hours[]={
    {13,161,.78f,.84f,.14f,{1,.565,.29},{.126,.34,.75},{1.85,1.18,.72},{2.16,1.6,1.28},{.43,.48,.69}},
    {57,94,1.09f,1,0,{1,.947,.857},{.098,.348,.92},{1.42,1.875,2.42},{3.14,3.34,3.61},{.59,.72,.94}},
    {28,49,.94f,.91f,.045f,{1,.76,.49},{.088,.26,.645},{1.72,1.55,1.34},{2.67,2.52,2.32},{.52,.59,.71}},
    {5,10,.42f,.42f,.59f,{1,.303,.103},{.039,.061,.187},{1.34,.454,.243},{1.18,.555,.31},{.17,.139,.235}},
    {26,16,.048f,.13f,1,{.42,.591,1},{.002,.006,.026},{.037,.061,.128},{.057,.09,.151},{.012,.021,.044}}
};
}
AManchesterLife::AManchesterLife()
{
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.TickGroup=TG_PostUpdateWork;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("StreetOrigin")));
}

bool AManchesterLife::InVenueTour() const
{
    return Manager && Manager->GetViewMode()==EAppViewMode::VenueTour && Manager->GetTour().IsValid();
}

bool AManchesterLife::IsLocalView() const
{
    if(!bCampusOnly && InVenueTour())
    {
        const auto* Key=Manager->GetTour()->Place().Key;
        return Climate && (!FCString::Strcmp(Key,TEXT("old_trafford")) || !FCString::Strcmp(Key,TEXT("carrington")));
    }
    return Climate && (bCampusOnly || (Manager && Manager->IsManchesterView() &&
        (Manager->GetViewMode()==EAppViewMode::HubStadiumVista ||
         Manager->GetViewMode()==EAppViewMode::YouthAcademy3D ||
         Manager->GetViewMode()==EAppViewMode::Live3DMatch)));
}

bool AManchesterLife::CampusView() const
{
    return bCampusOnly || (InVenueTour() && !FCString::Strcmp(Manager->GetTour()->Place().Key,TEXT("carrington")))
           || (Manager && Manager->GetViewMode()==EAppViewMode::YouthAcademy3D);
}

void AManchesterLife::BeginPlay()
{
    Super::BeginPlay();
    for(TActorIterator<AFootballMatchManager> It(GetWorld());It;++It) Manager=*It;
    for(TActorIterator<AMatchdayAtmosphere> It(GetWorld());It;++It) Climate=*It;
    if(!Climate || !SkyFinish || !DomeMesh)
    {
        UE_LOG(LogTemp,Error,TEXT("MCR missing environment"));
        SetActorTickEnabled(false);
        return;
    }
    AddTickPrerequisiteActor(Climate);
    for(TActorIterator<AActor> It(GetWorld());It;++It)
    {
        if(It->ActorHasTag(TEXT("StadiumClouds"))) OldClouds=It->FindComponentByClass<UStaticMeshComponent>();
        if(auto* Light=It->FindComponentByClass<USkyLightComponent>())
            if(Light->Mobility!=EComponentMobility::Static) AmbientLight=Light;
    }
    Dome=NewObject<UStaticMeshComponent>(this);
    Dome->SetupAttachment(RootComponent);
    Dome->SetStaticMesh(DomeMesh);
    Dome->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Dome->SetCanEverAffectNavigation(false);
    Dome->SetCastShadow(false);
    Dome->SetVisibleInRayTracing(false);
    Dome->SetAffectDistanceFieldLighting(false);
    Dome->SetRelativeScale3D(FVector(10000));
    Dome->SetRelativeLocation(FVector(0,bCampusOnly?0:60000,0));
    Sky=UMaterialInstanceDynamic::Create(SkyFinish,this);
    Dome->SetMaterial(0,Sky);
    Dome->RegisterComponent();
    MakeStreet();
    SetActorHiddenInGame(true);
    UE_LOG(LogTemp,Display,TEXT("MCR initialized solo=%d groups=%d fleet=%d"),bCampusOnly,People.Num(),Fleet.Num());
}

void AManchesterLife::Activate(bool bShow)
{
    bEnabled=bShow;
    SetActorHiddenInGame(!bShow);
    if(OldClouds) OldClouds->SetHiddenInGame(bShow);
    if(!bShow){SetPanel(false); Tour(0);}
    if(bShow)
    {
        if(AmbientLight) AmbientPower=AmbientLight->Intensity;
        if(Climate->Sun)
        {
            OriginalSun=Climate->Sun->GetComponentRotation();
            OriginalAngle=Climate->Sun->LightSourceAngle;
        }
        if(CanopyRain && CanopySnow && Climate->RainField && Climate->SnowField)
        {
            OriginalRain=Climate->RainField->GetMaterial(0);
            OriginalSnow=Climate->SnowField->GetMaterial(0);
            Climate->RainField->CreateDynamicMaterialInstance(0,CanopyRain);
            Climate->SnowField->CreateDynamicMaterialInstance(0,CanopySnow);
        }
        if(Climate->Fill) OriginalFill=Climate->Fill->GetComponentRotation();
        if(Climate->Night) Period=EManchesterTime::Night;
        SetPeriod(Period);
        if(bCampusOnly)
        {
            // The default match manager creates a fallback stadium at world zero.
            // Only the standalone academy uses that same origin for its buildings.
            for(TActorIterator<AFootballPitchActor> It(GetWorld());It;++It)
                if(It->GetLevel()==GetLevel()) It->SetActorHiddenInGame(true);
            for(TActorIterator<AFootballGoal> It(GetWorld());It;++It)
                if(It->GetLevel()==GetLevel()) It->SetActorHiddenInGame(true);
            Tour(1);
        }
    }
    else
    {
        PlayCelebration(EManchesterCue::Off);
        PreviousStreetPoses.Reset();
        NearLastFrame.Reset();
        if(AmbientLight) AmbientLight->SetIntensity(AmbientPower);
        if(OriginalRain && OriginalSnow)
        {
            Climate->RainField->SetMaterial(0,OriginalRain);
            Climate->SnowField->SetMaterial(0,OriginalSnow);
            OriginalRain=OriginalSnow=nullptr;
        }
        if(Climate->Sun)
        {
            Climate->Sun->SetWorldRotation(OriginalSun);
            Climate->Sun->SetLightSourceAngle(OriginalAngle);
        }
        if(Climate->Fill) Climate->Fill->SetWorldRotation(OriginalFill);
        Climate->SetNight(false);
        for(UPointLightComponent* L:Lights) L->SetIntensity(0);
        for(USpotLightComponent* L:Beams) L->SetIntensity(0);
        for(USpotLightComponent* L:TrainingLights) L->SetIntensity(0);
    }
    UE_LOG(LogTemp,Display,TEXT("MCR local=%d"),bShow);
}

void AManchesterLife::SetPeriod(EManchesterTime Value)
{
    if(uint8(Value)>=UE_ARRAY_COUNT(Manchester::Hours) || !IsLocalView()) return;
    DayBlend=1.f;
    Period=Value;
    bWasNight=Value==EManchesterTime::Night;
    Climate->SetNight(bWasNight);
    bDirty=true;
    UE_LOG(LogTemp,Display,TEXT("MCR period=%d"),int32(Value));
}
float AManchesterLife::HourWeight(int32 Index) const
{
    const float A=FMath::SmoothStep(0.f,1.f,DayBlend);
    return (1.f-A)*StartHours[Index]+(Index==int32(Period)?A:0.f);
}
void AManchesterLife::FadePeriod(EManchesterTime Value)
{
    if(Period==Value || uint8(Value)>=UE_ARRAY_COUNT(Manchester::Hours) || !IsLocalView())return;
    // Rebase even an interrupted fade on what is currently visible.
    for(int32 I=0;I<5;++I)StartHours[I]=HourWeight(I);
    SetPeriod(Value);
    DayBlend=0;
}
void AManchesterLife::Preview(EManchesterCue Value)
{
    if(!PlayCelebration(Value) || Value==EManchesterCue::Off) return;
    bManualCue=true;
    if(Manager && Manager->GetViewMode()==EAppViewMode::HubStadiumVista)
    {
        if(!bPreviewCamera)ResumeTour=TourIndex;
        bPreviewCamera=true;
        Tour(3);
    }
}
void AManchesterLife::SetConditions(EGroundWeather Value)
{
    if(!IsLocalView() || uint8(Value)>uint8(EGroundWeather::Overcast))return;
    if(bClearing && Value==EGroundWeather::Clear)
    {
        Climate->Puddle=0.f;
        Climate->ApplySurfaces();
    }
    bClearing=false;
    Climate->SetWeather(Value);
    bDirty=true;
}
void AManchesterLife::AfterRain()
{
    if(!IsLocalView())return;
    // A clearing sky uses the normal drying model. Do not introduce a new
    // calendar weather value or leave the precipitation sheets enabled.
    Climate->SetWeather(EGroundWeather::Clear);
    Climate->Mix=Climate->StartMix=Climate->Target;
    Climate->Pack=0.f;
    Climate->Puddle=.89f;
    Climate->Cloud=Climate->CloudStart=0.f;
    Climate->Fade=1.f;
    Climate->ApplyWeather();
    bClearing=bDirty=true;
}

void AManchesterLife::UpdateSky()
{
    auto H=Manchester::Hours[uint8(Period)];
    if(DayBlend<1.f)
    {
        H.Alt=H.Az=H.Key=H.Ambient=H.Dark=0.f;
        H.Sun=H.Sky=H.Horizon=H.Cloud=H.Shade=FLinearColor::Transparent;
        for(int32 I=0;I<5;++I)
        {
            const float W=HourWeight(I);
            const auto& T=Manchester::Hours[I];
            H.Alt+=T.Alt*W; H.Az+=T.Az*W; H.Key+=T.Key*W;
            H.Ambient+=T.Ambient*W; H.Dark+=T.Dark*W;
            H.Sun+=T.Sun*W; H.Sky+=T.Sky*W; H.Horizon+=T.Horizon*W;
            H.Cloud+=T.Cloud*W; H.Shade+=T.Shade*W;
        }
    }
    const FVector M=Climate->Mix;
    const float Cover=FMath::Clamp(float(Climate->Cloud+(bClearing?.245*Climate->Puddle:0.)+.25*(M.X-.06)+.91*M.Y+.82*M.Z),0.f,1.f);
    const float Snow=FMath::Max(Climate->Pack,float(M.Z)*.36f);
    const float Wet=FMath::Max(Climate->Puddle,float(M.Y)*.37f);
    if(!bDirty && LastWeatherRevision==Climate->WeatherRevision && Cover==LastCloud && LastWind==float(M.X) && Wet==LastWet && Snow==LastSnow) return;
    LastWeatherRevision=Climate->WeatherRevision;
    bDirty=false; LastCloud=Cover; LastWind=M.X; LastWet=Wet; LastSnow=Snow;
    Dark=H.Dark;
    // Both clock faces have the same local pivot. Interpolate the local
    // civil time even if a five-period blend is interrupted by another.
    const double DialHours[]={8.,12.,15.5,18.5,21.+40./60.};
    double LocalHour=0.;
    for(int32 I=0;I<5;++I)LocalHour+=DialHours[I]*HourWeight(I);
    for(AActor* Hand:DialHands)
    {
        if(!IsValid(Hand))continue;
        const double Speed=Hand->ActorHasTag(TEXT("ClockHour"))?30.:360.;
        const double Yaw=Hand->ActorHasTag(TEXT("RoadFace"))?-90.:90.;
        Hand->SetActorRotation(FRotator(-LocalHour*Speed,Yaw,0.));
    }
    const FRotator Dir(-H.Alt,H.Az,0);
    const FVector Disc=-Dir.Vector();
    Sky->SetVectorParameterValue(TEXT("Disc"),FLinearColor(Disc.X,Disc.Y,Disc.Z));
    Sky->SetVectorParameterValue(TEXT("Zenith"),H.Sky);
    Sky->SetVectorParameterValue(TEXT("Horizon"),H.Horizon);
    Sky->SetVectorParameterValue(TEXT("Bright"),H.Cloud);
    Sky->SetVectorParameterValue(TEXT("Shade"),H.Shade);
    Sky->SetVectorParameterValue(TEXT("Solar"),H.Sun);
    Sky->SetScalarParameterValue(TEXT("Cover"),Cover);
    Sky->SetScalarParameterValue(TEXT("Dark"),Dark);
    Sky->SetScalarParameterValue(TEXT("Dawn"),HourWeight(0));
    Sky->SetScalarParameterValue(TEXT("Dusk"),HourWeight(3));
    Sky->SetScalarParameterValue(TEXT("Storm"),float(M.Y));
    Sky->SetScalarParameterValue(TEXT("Flurry"),float(M.Z));
    Sky->SetScalarParameterValue(TEXT("Breeze"),float(M.X));
    const float Glow=FMath::Clamp(Dark+.22f*Cover,0.f,1.f);
    const auto Cool=FMath::Lerp(FLinearColor(.701,.782,.949),FLinearColor(.859,.924,1.),float(M.Z));
    if(auto* Key=Climate->Sun.Get())
    {
        Key->SetWorldRotation(Dir);
        Key->SetLightColor(FMath::Lerp(H.Sun,Cool,Cover*.86f));
        Key->SetIntensity(Climate->SunPower*H.Key*(1-.855*Cover));
        Key->SetLightSourceAngle(.55f+Cover*3.6f+.42f*HourWeight(0)+.66f*HourWeight(3));
    }
    if(auto* Fill=Climate->Fill.Get())
    {
        Fill->SetWorldRotation(FRotator(-39,H.Az+172,0));
        Fill->SetLightColor(FMath::Lerp(FLinearColor(.54,.686,1),Cool,Cover));
        Fill->SetIntensity(Climate->FillPower*H.Ambient*(.86+.67*Cover));
    }
    if(AmbientLight) AmbientLight->SetIntensity(AmbientPower*H.Ambient*(1.f-.14f*Cover));
    if(auto* Fog=Climate->Mist.Get())
    {
        const float Density=OutdoorWeather::Density(Climate->DryFog,M.X,Climate->Cloud,M.Y,M.Z);
        Fog->SetFogDensity(Density+.009f*HourWeight(0)+.0025f*HourWeight(3)+
            (bClearing?.004f*Wet:0.f));
        Fog->SetFogInscatteringColor(FMath::Lerp(H.Horizon*.36f,Cool*(.69f-.64f*Dark),Cover));
    }
    if(CampusView())
    {
        // The standalone academy shares world zero with the default pitch lights.
        // The measured academy masts take their place while touring the campus.
        for(USpotLightComponent* Bank:Climate->Banks) Bank->SetIntensity(0.f);
    }
    else if(Climate->Ceremony<=0)
    {
        // Match banks warm up just before sunset, independent of street lamps.
        for(int I=0;I<Climate->Banks.Num();++I)
        {
            const float Power=I>=4?1150.f:((I&2)?3980.f:5140.f);
            const float Delay=(I%4)*.036f;
            Climate->Banks[I]->SetIntensity(Power*FMath::SmoothStep(.245f+Delay,.86f+Delay,Glow));
        }
    }
    for(UMaterialInstanceDynamic* Mat:Climate->Lamps) Mat->SetScalarParameterValue(TEXT("Night"),Glow);
    for(UMaterialInstanceDynamic* Mat:Climate->Surfaces)
        Mat->SetScalarParameterValue(TEXT("Falling"),M.Y);
    for(UMaterialInstanceDynamic* Mat:Finishes)
    {
        Mat->SetScalarParameterValue(TEXT("Dark"),Glow);
        Mat->SetScalarParameterValue(TEXT("Rain"),Wet);
        Mat->SetScalarParameterValue(TEXT("Snow"),Snow);
        Mat->SetScalarParameterValue(TEXT("Gust"),M.X);
    }
    for(UPointLightComponent* L:Lights)
    {
        const bool Local=(bCampusOnly || L->GetComponentLocation().Y>60000.)==CampusView();
        const float Onset=L->AttenuationRadius>900.f?.19f:.067f;
        const float Stage=FMath::SmoothStep(Onset,.83f,Glow+.049f*Wet);
        L->SetIntensity(Local?Stage*L->AttenuationRadius*.154f:0.f);
    }
    const float TrainingPower=CampusView()?FMath::SmoothStep(.384f,.892f,Glow):0.f;
    for(USpotLightComponent* L:TrainingLights) L->SetIntensity(TrainingPower*(L->AttenuationRadius>4100?2020.f:1180.f));
}

void AManchesterLife::MakeStreet(bool Moving)
{
    TMap<TPair<UMaterialInterface*,int32>,UMaterialInstanceDynamic*> Cache;
    auto Finish=[&](UMaterialInterface* Source,int32 Awning=-500)
    {
        auto*& M=Cache.FindOrAdd(TPair<UMaterialInterface*,int32>(Source,Awning));
        if(!M)
        {
            M=UMaterialInstanceDynamic::Create(Source,this);
            if(Awning>=0)M->SetScalarParameterValue(TEXT("Awning"),float(Awning));
            Finishes.Add(M);
        }
        return M;
    };
    if(Moving)
    {
        auto Group=[&](UStaticMesh* Mesh)
        {
            auto* C=NewObject<UInstancedStaticMeshComponent>(this);
            C->SetupAttachment(RootComponent);
            C->SetMobility(EComponentMobility::Movable);
            C->SetStaticMesh(Mesh);
            C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            C->SetCanEverAffectNavigation(false);
            C->SetGenerateOverlapEvents(false);
            C->SetVisibleInRayTracing(false);
            C->SetAffectDistanceFieldLighting(false);
            C->SetCastShadow(true);
            return C;
        };
        if(Cars.Num() && CarPaint.Num() && Headlamp && TailLamp)
        {
            for(int32 I=0;I<CarPaint.Num();++I)
            {
                auto* C=Group(Cars[I%Cars.Num()]);
                C->SetNumCustomDataFloats(5);
                C->SetEvaluateWorldPositionOffset(true);
                for(int32 J=0;J<C->GetNumMaterials();++J)
                {
                    const FName Key=C->GetStaticMesh()->GetStaticMaterials()[J].MaterialSlotName;
                    if(Key==TEXT("Paint")) C->SetMaterial(J,Finish(CarPaint[I]));
                    else if(Key==TEXT("Pearl")) C->SetMaterial(J,Finish(Headlamp));
                    else if(Key==TEXT("Stop")) C->SetMaterial(J,Finish(TailLamp));
                    else if(CarTrim.Contains(Key)) C->SetMaterial(J,CarTrim[Key]);
                }
                C->RegisterComponent();
                Fleet.Add(C);
            }
        }
        if(NearFigures.Num()==8 && StreetFigures.Num()==8 && WalkingFabric && DistantFabric)
        {
            for(int32 I=0;I<16;++I)
            {
                auto* C=Group(I<8?NearFigures[I].Get():StreetFigures[I-8].Get());
                C->SetNumCustomDataFloats(6);
                C->SetMaterial(0,Finish(I<8?WalkingFabric.Get():DistantFabric.Get()));
                C->SetEvaluateWorldPositionOffset(true);
                C->SetBoundsScale(1.39f);
                C->RegisterComponent();
                People.Add(C);
            }
        }
        return;
    }
    for(TActorIterator<AActor> It(GetWorld());It;++It)
    {
        if(!It->ActorHasTag(TEXT("ManchesterStreet")) && !It->ActorHasTag(TEXT("ManchesterTraining"))
           && !It->ActorHasTag(TEXT("ManchesterEquipment"))) continue;
        TInlineComponentArray<UStaticMeshComponent*> Parts(*It);
        if(It->ActorHasTag(TEXT("ClockHour")) || It->ActorHasTag(TEXT("ClockMinute"))) DialHands.Add(*It);
        const bool Ticket=It->ActorHasTag(TEXT("TicketCanopy"));
        const bool Arcade=It->ActorHasTag(TEXT("AcademyArcade"));
        const bool Kiosk=It->ActorHasTag(TEXT("ScarfShop"));
        const bool Bay=It->ActorHasTag(TEXT("PracticeCanopy"));
        const bool CoveredSeat=It->ActorHasTag(TEXT("CoveredSeat"));
        const bool Gate=It->ActorHasTag(TEXT("GateLight"));
        const bool Booth=It->ActorHasTag(TEXT("StreetBooth"));
        const int32 Height=Ticket?293:Arcade?289:Bay?216:CoveredSeat?211:Gate?276:Kiosk?268:
            It->ActorHasTag(TEXT("ReceptionCanopy"))?333:273;
        const int32 Cover=(Ticket || Arcade || Booth || Bay || Gate || CoveredSeat)?FMath::RoundToInt(It->GetActorLocation().Z)+Height:-500;
        for(auto* C:Parts)
        {
            for(int32 I=0;I<C->GetNumMaterials();++I)
            {
                auto* M=C->GetMaterial(I);
                if(M && M->GetName().StartsWith(TEXT("MCR_"))) C->SetMaterial(I,Finish(M,Cover));
            }
        }
        const bool Pole=It->ActorHasTag(TEXT("StreetLight"));
        if(Ticket || Arcade)
        {
            for(int32 Index=-1;Index<=1;++Index)
            {
                auto* LocalLamp=NewObject<UPointLightComponent>(this);
                LocalLamp->SetupAttachment(RootComponent);
                LocalLamp->SetMobility(EComponentMobility::Movable);
                LocalLamp->SetCastShadows(false);
                LocalLamp->SetIntensityUnits(ELightUnits::Candelas);
                LocalLamp->SetLightColor(Ticket?FLinearColor(.84,.91,1):FLinearColor(1,.72,.43));
                LocalLamp->SetAttenuationRadius(Ticket?361.f:426.f);
                LocalLamp->SetSourceRadius(16.f);
                LocalLamp->SetIntensity(0.f);
                const FVector Pos=Ticket?FVector(212*Index,0,264):FVector(522*Index,45,273);
                LocalLamp->SetWorldLocation(It->GetActorTransform().TransformPosition(Pos));
                LocalLamp->RegisterComponent();
                Lights.Add(LocalLamp);
            }
        }
        if(!Pole && !Booth && !Gate && !Bay)continue;
        auto* L=NewObject<UPointLightComponent>(this);
        L->SetupAttachment(RootComponent);
        L->SetMobility(EComponentMobility::Movable);
        L->SetCastShadows(false);
        L->SetIntensityUnits(ELightUnits::Candelas);
        L->SetLightColor(Bay?FLinearColor(.72,.861,1):Pole?FLinearColor(1,.72,.48):FLinearColor(1,.58,.25));
        L->SetAttenuationRadius(Pole?1170:Bay?458:Kiosk?489:625);
        L->SetSourceRadius(26);
        L->SetIntensity(0);
        L->SetWorldLocation(It->GetActorTransform().TransformPosition(Pole?FVector(0,64,428):Gate?FVector(0,351,248):Bay?FVector(0,65,192):Kiosk?FVector(0,45,221):FVector(0,138,233)));
        L->RegisterComponent();
        Lights.Add(L);
    }
    // Masts measured from the three existing training pitches. The lights are
    // switched off when the player leaves Carrington. No extra shadow maps.
    for(int Row=0;Row<6;++Row)
    {
        const double Y[]={-605,-5795,5695,705,-1205,-4395};
        const double Centre=Row<2?-3200.:Row<4?3200.:-2800.;
        for(int Col=-1;Col<2;++Col)
        {
            const double X=Row<4?4200.+2437.5*Col:11200.+1267.5*Col;
            FVector P(X,Y[Row],1505);
            const FVector Target(X,FMath::Lerp(Y[Row],Centre,.77),0);
            auto* L=NewObject<USpotLightComponent>(this);
            L->SetupAttachment(RootComponent);
            L->SetMobility(EComponentMobility::Movable);
            L->SetCastShadows(false);
            L->SetIntensityUnits(ELightUnits::Candelas);
            L->SetLightColor(FLinearColor(.872,.935,1.));
            L->SetAttenuationRadius(Row<4?4850:3540);
            L->SetInnerConeAngle(20);
            L->SetOuterConeAngle(52);
            L->SetSourceRadius(65);
            L->SetIntensity(0);
            L->SetWorldLocationAndRotation(P+FVector(0,bCampusOnly?0:120000,0),(Target-P).Rotation());
            L->RegisterComponent();
            TrainingLights.Add(L);
        }
    }
    for(int I=0;I<4;++I)
    {
        auto* L=NewObject<USpotLightComponent>(this);
        L->SetupAttachment(RootComponent);
        L->SetMobility(EComponentMobility::Movable);
        L->SetCastShadows(false);
        L->SetIntensityUnits(ELightUnits::Candelas);
        L->SetLightColor(FLinearColor(.73,.848,1));
        L->SetAttenuationRadius(1160);
        L->SetInnerConeAngle(12);
        L->SetOuterConeAngle(31);
        L->SetIntensity(0);
        L->RegisterComponent();
        Beams.Add(L);
    }
}

void AManchesterLife::Animate(const FVector& Eye,bool bCampus)
{
    using namespace ManchesterRoutes;
    const double North=bCampus&&!bCampusOnly?120000.:0.;
    const FVector Origin(0,North,0);
    const bool Visiting=InVenueTour();
    const bool Inside=!bCampus && (Visiting ? !Manager->GetTour()->Outside :
        FMath::Abs(Eye.X)<8000 && FMath::Abs(Eye.Y)<5850 && Eye.Z<3450);
    if(!Inside && Fleet.IsEmpty() && People.IsEmpty()) MakeStreet(true);
    const auto* PC=GetWorld()->GetFirstPlayerController();
    const FVector Forward=PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraRotation().Vector() : FVector::ZeroVector;
    auto Behind=[&](FVector At){return (Forward|(At-Eye)) < -480.;};
    if(Inside && !Vehicles && !Visitors)return;
    struct FBatch { TArray<FTransform> Transforms,Previous; TArray<float> Data; };
    TMap<int32,FTransform> Next;
    TSet<int32> Close;
    // Stable keys survive a change of model, material, umbrella or draw order.
    // New arrivals start with zero velocity, never another character's previous pose.
    auto Place=[&](FBatch& Batch,int32 Id,const FQuat& Facing,const FVector& At,double Scale)
    {
        const FTransform Pose(Facing,At,FVector(Scale));
        const int32 Key=Id+(bCampus?4096:0);
        const FTransform* Prior=PreviousStreetPoses.Find(Key);
        Batch.Transforms.Add(Pose);
        Batch.Previous.Add(Prior && FVector::DistSquared(Prior->GetLocation(),At)<400.*400.?*Prior:Pose);
        Next.Add(Key,Pose);
    };
    auto Detail=[&](int32 Id,double D2)
    {
        const int32 Key=Id+(bCampus?4096:0);
        const double Limit=NearLastFrame.Contains(Key)?2410.:2050.;
        if(D2>Limit*Limit)return 8;
        Close.Add(Key);
        return 0;
    };
    TArray<FBatch,TInlineAllocator<16>> Bodies,Walkers;
    Bodies.SetNum(Fleet.Num());
    Walkers.SetNum(People.Num());
    const Circuit Lane=Road(bCampus);
    int Lit=0;
    Visitors=Vehicles=Umbrellas=0;
    const bool Playing=Manager && Manager->GetViewMode()==EAppViewMode::Live3DMatch;
    // Academy arrivals peak before training. The plaza fills later around kick-off.
    struct FSchedule { float Footfall; int32 CarsOnRoad,QueueLength; };
    constexpr FSchedule PlazaHours[]={{.49f,8,1},{.83f,11,3},{.98f,13,4},{.91f,12,3},{.58f,9,2}};
    constexpr FSchedule CampusHours[]={{.91f,5,0},{.72f,3,0},{.94f,5,0},{.54f,4,0},{.26f,2,0}};
    float Occupation=0.f,Traffic=0.f,Queue=0.f;
    for(int32 I=0;I<5;++I)
    {
        const float Weight=HourWeight(I);
        const auto& Hour=bCampus?CampusHours[I]:PlazaHours[I];
        Occupation+=Weight*Hour.Footfall;
        Traffic+=Weight*Hour.CarsOnRoad;
        Queue+=Weight*Hour.QueueLength;
    }
    const FSchedule Schedule={Occupation,FMath::RoundToInt(Traffic),FMath::RoundToInt(Queue)};
    const float Demand=(Visiting || Playing)?1.f:Schedule.Footfall;
    if(!Inside && Fleet.Num())
    {
        for(int I=0;I<Lane.Count;++I)
        {
            if(!Playing && !Visiting && (I*(bCampus?2:5))%Lane.Count>=Schedule.CarsOnRoad)continue;
            const auto P=Car(bCampus,RoadTime,I);
            const FVector At=Origin+FVector(P.X,P.Y,P.Z)*100;
            if(Behind(At) || FVector::DistSquared(Eye,At)>49000.*49000.) continue;
            FQuat Yaw(FVector::UpVector,P.Yaw);
            auto& CarBatch=Bodies[I%Fleet.Num()];
            Place(CarBatch,I,Yaw,At,1.);
            const float Hub=(I%Fleet.Num())%2?35.5f:33.2f;
            CarBatch.Data.Append({float(std::fmod(P.Travel*100./Hub,2.*Pi)),float(std::cos(P.Yaw)),float(std::sin(P.Yaw)),Hub,float(P.Braking)});
            ++Vehicles;
            if(Lit<Beams.Num() && (Dark>.165 || LastWet>.045 || LastSnow>.12) && FVector::DistSquared(Eye,At)<14800.*14800.)
            {
                auto* Lamp=Beams[Lit++].Get();
                Lamp->SetWorldLocationAndRotation(At+Yaw.RotateVector(FVector(235,0,62)),FRotator(-8,FMath::RadiansToDegrees(P.Yaw),0));
                const double Range=1.-FMath::SmoothStep(10800.,14800.,FVector::Dist(Eye,At));
                Lamp->SetIntensity(float(Range)*(181*Dark+76*LastWet+58*LastSnow));
            }
        }
    }
    for(;Lit<Beams.Num();++Lit)Beams[Lit]->SetIntensity(0);
    auto Walk=[&](const Circuit& Path,int Row)
    {
        for(int I=0;I<Path.Count;++I)
        {
            FRandomStream Seed(1+I*373+Row*1229);
            const double Side=Partner(Path,I);
            FRandomStream Party(6731+Row*997+FMath::RoundToInt((I-Side)*2.)*379);
            if(Party.FRand()>Demand) continue;
            const float Scale=Seed.FRandRange(.906f,1.049f);
            const float Dye=Seed.FRand();
            const auto P=Walker(Path,WalkTime,Row,I);
            const FVector At=Origin+FVector(P.X,P.Y,P.Z)*100;
            const double D2=FVector::DistSquared(At,Eye);
            if(Behind(At) || D2>33500.*33500.)continue;
            const bool Umbrella=Seed.FRand()<Climate->Mix.Y*.57+Climate->Mix.Z*.12;
            const int Style=Umbrella?6+(Dye>.5):Seed.RandRange(0,5);
            const int32 Id=100+64*Row+I;
            auto& Batch=Walkers[Style+Detail(Id,D2)];
            const double Cycle=Seed.FRandRange(1.225f,1.42f)*Scale;
            const double Steps=P.Travel/Cycle+.147*I;
            const float Phase=float(Steps-std::floor(Steps));
            const float Glance=.118*std::sin(.94*Elapsed+I+Row)+.051*std::sin(2.1*Elapsed+I)-
                Side*(.074+.11*std::sin(.57*Elapsed+Row));
            const float Stride=FMath::Clamp(float(Cycle/(1.32*Scale)+.23*(P.Speed-Path.Speed)-.094*Climate->Mix.Z),.78f,1.12f);
            Place(Batch,Id,FQuat(FVector::UpVector,P.Yaw),At,Scale);
            Batch.Data.Append({Phase,float(std::cos(P.Yaw)*Scale),float(std::sin(P.Yaw)*Scale),Stride,Dye,Glance});
            ++Visitors;
            if(Umbrella)++Umbrellas;
        }
    };
    if(!Inside && Walkers.Num())
    {
        int Row=0;
        auto Wait=[&](double X,double Y,double Yaw,int Id,bool Roof=false,double Rise=0.)
        {
            const FVector At=Origin+FVector(X*100,Y*100,(bCampus?18.3:1.7)+Rise);
            const double D2=FVector::DistSquared(At,Eye);
            if(Behind(At) || D2>22600.*22600.)return;
            FRandomStream Seed(Id*809+143);
            const float Scale=Seed.FRandRange(.91f,1.025f), Dye=Seed.FRand();
            const bool Open=!Roof && (Id%2) && Climate->Mix.Y>.5;
            const int Style=Open?6+Id%3%2:Seed.RandRange(0,5);
            auto& Batch=Walkers[Style+Detail(Id+2000,D2)];
            Place(Batch,Id+2000,FQuat(FVector::UpVector,Yaw),At,Scale);
            const float Glance=.17*std::sin(.99*Elapsed+Id)+.08*std::sin(1.47*Elapsed+Id*3.);
            Batch.Data.Append({0.f,float(std::cos(Yaw)*Scale),float(std::sin(Yaw)*Scale),0.f,Dye,Glance});
            ++Visitors;
            if(Open)++Umbrellas;
        };
        if(bCampus)
        {
            for(const auto& Path:Campus)Walk(Path,Row++);
            if(Demand>.5f)
            {
                Wait(-60.39,-14.04,-.53,76);
                Wait(-54.66,-12.96,-1.53,77);
                // Coach at the whiteboard and a pair preparing the equipment.
                Wait(55.04,-10.59,-.55,80,false,-3.2);
                Wait(56.63,-9.82,-1.99,81,false,-3.2);
                Wait(58.34,-11.54,2.21,82,false,-3.2);
                Wait(35.97,8.53,1.91,83,false,-3.2);
                Wait(36.93,9.47,-2.72,84,false,-3.2);
            }
            Wait(-57.42,7.31,1.34,11,true);
            Wait(-56.73,6.71,2.28,12,true);
            Wait(-64.,-13.42,1.51,13);
            Wait(-64.38,-12.17,-1.1,14);
            if(Demand>.67f){Wait(-59.85,-11.1,-.6,15);Wait(-58.75,-11.9,2.43,16);}
        }
        else
        {
            for(const auto& Path:Plaza)Walk(Path,Row++);
            // Counter staff stand on the raised floor, between the bar and the shelving.
            Wait(105.29,-23.91,1.62,66,true,15.8);
            if(Playing || Schedule.QueueLength>2) Wait(102.77,-23.92,1.38,67,true,15.8);
            // Two queues face the service counter, leaving the through lanes clear.
            for(int LaneId=0;LaneId<2;++LaneId)
            {
                const int N=Playing?4:Schedule.QueueLength;
                for(int I=0;I<N;++I)
                    Wait(102.85+2.33*LaneId+.134*std::sin(I*7.+LaneId),-22.36+I*1.19,-1.57+.1*std::cos(I),20+I+LaneId*10,!I);
            }
            // Scarf vendor stands inside the booth. The queue bends around
            // the counter, clear of the two-way walk to the east turnstiles.
            if(Playing || Schedule.QueueLength>1)
            {
                Wait(103.68,23.77,-1.62,68,true,9.2);
                for(int I=0;I<(Playing?4:Schedule.QueueLength);++I)
                    Wait(103.51-.24*I+.13*std::sin(I*2.3),22.23-1.32*I,1.41+.12*std::sin(I),90+I);
                Wait(105.64,22.18,2.08,96);
                Wait(106.53,21.12,2.56,97);
                Wait(103.1,-35.2,-1.8,98);
                Wait(101.76,-34.83,-.18,99);
            }
            // Short parallel queues at the three east readers, and on the
            // two exposed ends of the existing raised tram platform.
            const double ReaderYs[]={-15.,-17.09,-19.29};
            for(int LaneId=0;LaneId<3;++LaneId)
            {
                const int N=FMath::Min(Playing?4:Schedule.QueueLength,LaneId==2?3:4);
                for(int I=0;I<N;++I)
                {
                    Wait(128.91+1.16*I+.095*std::sin(I+LaneId),ReaderYs[LaneId]+.107*std::sin(4*I+LaneId),
                        3.09+.105*std::cos(I+2*LaneId),110+LaneId*5+I,!I,-1.2);
                }
            }
            const double StopYs[]={-6.15,-4.91,15.24,16.61,19.03};
            for(int I=0;I<5;++I)
                if(Demand>.36+.112*I)Wait(166.38+.16*std::sin(3*I),StopYs[I],2.91+.22*std::sin(I),132+I,false,23.7);
            Wait(114.72,20.98,.06,40);
            Wait(116.12,21.19,-2.87,41);
            Wait(107.14,3.45,-2.79,42);
            Wait(105.95,3.12,.24,43);
        }
    }
    auto Upload=[](const auto& Groups,const auto& Batches)
    {
        for(int32 I=0;I<Groups.Num();++I)
        {
            auto* C=Groups[I].Get();
            const FBatch& B=Batches[I];
            const int N=B.Transforms.Num();
            if(C->GetInstanceCount()!=N)
            {
                // UE keeps its separate history array across ClearInstances.
                C->SetHasPerInstancePrevTransforms(false);
                C->ClearInstances();
                if(N)C->AddInstances(B.Transforms,false,false,false);
                C->SetHasPerInstancePrevTransforms(true);
            }
            if(N)
            {
                C->BatchUpdateInstancesTransforms(0,B.Transforms,B.Previous,false,false,false);
                if(B.Data.Num()) C->SetCustomData(0,N-1,B.Data,false);
                C->MarkRenderInstancesDirty();
            }
        }
    };
    Upload(Fleet,Bodies);
    Upload(People,Walkers);
    PreviousStreetPoses=MoveTemp(Next);
    NearLastFrame=MoveTemp(Close);
}

void AManchesterLife::OnMatchEvent(bool bOpening)
{
    if(!bOpening && !bGoalShow)return;
    if(bOpening && !bOpeningShow)return;
    // StartLiveMatch resolves the venue before it changes CurrentMode.
    // Consume the event only after the manager has finished that transition.
    if(bOpening){bStartPending=true;return;}
    PlayCelebration(EManchesterCue::Goal);
}
bool AManchesterLife::PlayCelebration(EManchesterCue Value)
{
    if(!DisplayRig || uint8(Value)>3)return false;
    if(Value!=EManchesterCue::Off && (!IsLocalView() || CampusView()))return false;
    bManualCue=false;
    if(Value==EManchesterCue::Off)
    {
        bStartPending=false;
        if(Climate && Climate->Sparks && IsLocalView() && !CampusView())
        {
            Climate->Age=-1;
            Climate->Sparks->SetVisibility(false);
        }
        if(bOpeningCamera)Tour(0);
        else if(bPreviewCamera)
        {
            bPreviewCamera=false;
            Tour(TourIndex && IsLocalView() && !CampusView()?ResumeTour:0);
        }
    }
    else if(bOpeningCamera && Value!=EManchesterCue::Opening)Tour(0);
    Cue=Value;
    CueTime=0;
    ++Serial;
    StepShow(0);
    UE_LOG(LogTemp,Display,TEXT("MCR cue=%d serial=%d"),int(Cue),Serial);
    return true;
}
void AManchesterLife::StepShow(float DeltaSeconds)
{
    if(!DisplayRig)return;
    CueTime+=DeltaSeconds;
    FMunichFrame State;
    const double Duration[]={0,9,5,13};
    if(CueTime>=Duration[uint8(Cue)] || CampusView() || !IsLocalView()) Cue=EManchesterCue::Off;
    State.Cue=Cue==EManchesterCue::Opening?EMunichCue::Opening:Cue==EManchesterCue::Goal?
        EMunichCue::Goal:Cue==EManchesterCue::Trophy?EMunichCue::Trophy:EMunichCue::None;
    State.CueSeconds=CueTime;
    State.CueSerial=Serial;
    State.Darkness=Dark;
    State.Wind=FVector(-460,126,0)*Climate->Mix.X;
    State.Weather=Climate->Mix.Y>.3?EMunichWeather::Rain:Climate->Mix.Z>.3?EMunichWeather::Snow:EMunichWeather::Clear;
    DisplayRig->ApplyFrame(State);
    ShowLight();
}
void AManchesterLife::ShowLight()
{
    if(!Sky)return;
    // Sample the two strongest real shell pulses. The same bursts light the
    // nearby clouds without allocating a second rig or duplicating its timeline.
    FLinearColor Tint[2]={FLinearColor::Black,FLinearColor::Black};
    FVector Local[2]={FVector::ZeroVector,FVector::ZeroVector};
    int32 Used=0;
    if(Cue!=EManchesterCue::Off && DisplayRig && DisplayRig->ActivePulseLights>0)
    {
        TInlineComponentArray<UPointLightComponent*> Bursts(DisplayRig.Get());
        for(const auto* Light:Bursts)
        {
            if(!Light->IsVisible() || Light->Intensity<1.f || Light->GetComponentLocation().Z<6000.)continue;
            const float Strength=FMath::Clamp(Light->Intensity/17800.f,0.f,1.f);
            int32 Slot=Strength>Tint[0].A?0:1;
            if(!Used || Strength>Tint[0].A)
            {
                if(Used){Tint[1]=Tint[0]; Local[1]=Local[0];}
                Slot=0;
            }
            else if(Used>1 && Tint[1].A>=Strength)continue;
            Tint[Slot]=Light->GetLightColor();
            Tint[Slot].A=Strength;
            Local[Slot]=Light->GetComponentLocation();
            Used=FMath::Min(2,Used+1);
        }
    }
    if(!Used && !bHadBloom)return;
    for(int32 I=0;I<2;++I)
    {
        const FVector& P=Local[I];
        const auto Radius=FLinearColor(P.X,P.Y,P.Z);
        const auto Emission=I<Used?Tint[I]*Tint[I].A:FLinearColor::Black;
        Sky->SetVectorParameterValue(I?TEXT("SecondBurst"):TEXT("FirstBurst"),Radius);
        Sky->SetVectorParameterValue(I?TEXT("SecondTint"):TEXT("FirstTint"),Emission);
    }
    bHadBloom=Used>0;
}
void AManchesterLife::Tick(float Dt)
{
    Super::Tick(Dt);
    auto* PC=GetWorld()->GetFirstPlayerController();
    if(!PC)return;
    // The academy may receive its manager from the controller after our BeginPlay.
    if(!Manager)
        if(TActorIterator<AFootballMatchManager> It(GetWorld());It)Manager=*It;
    if(bEnabled!=IsLocalView())Activate(!bEnabled);
    if(bStartPending)
    {
        bStartPending=false;
        SetPanel(false);
        if(bEnabled && Manager && Manager->GetViewMode()==EAppViewMode::Live3DMatch)
        {
            if(TourIndex) Tour(0);
            PlayCelebration(EManchesterCue::Opening);
        }
    }
    if(!bEnabled)return;
    if(!Manager && !bCampusOnly) return;
    const bool Visiting=InVenueTour();
    if(bWasTour!=Visiting)
    {
        bWasTour=Visiting;
        SetPanel(false);
        if(TourIndex)Tour(0);
    }
    if(Climate->Ceremony>0 || bLastCeremony)bDirty=true;
    bLastCeremony=Climate->Ceremony>0;
    if(Climate->Night!=bWasNight)SetPeriod(Climate->Night?EManchesterTime::Night:EManchesterTime::Noon);
    // F5 and F9 are editor debug bindings. Keep both available outside our tour.
    const bool Shift=PC->IsInputKeyDown(EKeys::LeftShift)||PC->IsInputKeyDown(EKeys::RightShift);
    if(!Visiting && PC->WasInputKeyJustPressed(EKeys::M))SetPanel(!Panel.IsValid());
    if(!Shift && PC->WasInputKeyJustPressed(EKeys::F6))
        FadePeriod(EManchesterTime((uint8(Period)+1)%5));
    if(DayBlend<1.f)
    {
        DayBlend=FMath::Min(1.f,DayBlend+Dt/2.2f);
        bDirty=true;
    }
    if(bClearing && (Climate->Puddle<=.01f || Climate->Weather!=EGroundWeather::Clear))
    {
        bClearing=false;
        bDirty=true;
    }
    if(Shift && PC->WasInputKeyJustPressed(EKeys::F6))
    {
        if(Climate->Weather==EGroundWeather::Overcast) AfterRain();
        else SetConditions(bClearing?EGroundWeather::Clear:EGroundWeather(uint8(Climate->Weather)+1));
    }
    if(!Shift && PC->WasInputKeyJustPressed(EKeys::F7) && !CampusView())
        Preview(EManchesterCue(1+(Demo++%3)));
    if(!Visiting && PC->WasInputKeyJustPressed(EKeys::F10) && !bOpeningCamera)
    {
        bPreviewCamera=false;
        Tour((TourIndex+1)%8);
    }
    if(Shift && PC->WasInputKeyJustPressed(EKeys::F7) && !CampusView())PlayCelebration(EManchesterCue::Off);
#if WITH_EDITOR
    static const bool bAudit=FParse::Param(FCommandLine::Get(),TEXT("ManchesterReview")) ||
        FParse::Param(FCommandLine::Get(),TEXT("ManchesterProfile"));
    if(bAudit)Review();
#endif
    const bool Campus=CampusView();
    if(bWasCampus!=Campus)
    {
        bWasCampus=Campus;
        if(Panel.IsValid())SetPanel(true);
        bDirty=true;
    }
    UpdateSky();
    Elapsed+=Dt;
    RoadTime+=Dt*(1.-.23*Climate->Mix.Y-.38*Climate->Mix.Z);
    WalkTime+=Dt*(1.+.084*Climate->Mix.Y-.195*Climate->Mix.Z);
    CloudTime+=Dt*(.42+Climate->Mix.X*2.2);
    Sky->SetScalarParameterValue(TEXT("Drift"),float(CloudTime));
    if(Cue!=EManchesterCue::Off)
    {
        const bool Paused=!bManualCue && Manager && Manager->GetViewMode()==EAppViewMode::Live3DMatch && Manager->IsMatchPaused();
        StepShow(Paused?0.f:Dt);
    }
    UpdateTour();
    FVector Eye;FRotator Aim;
    PC->GetPlayerViewPoint(Eye,Aim);
    Animate(Eye,Campus);
    Warmup(Dt,Campus,Eye);
}

// The shared match manager directs the walk-on.
// Goals never take camera control away from a live match.
void AManchesterLife::Tour(int32 View)
{
    auto* PC=GetWorld()->GetFirstPlayerController();
    if(!PC)return;
    if(View<1 || View>7)
    {
        if(TourIndex && PC->GetViewTarget()==TourCamera && PreviousTarget.IsValid())PC->SetViewTarget(PreviousTarget.Get());
        if(TourIndex && !bOpeningCamera)
            if(auto* Football=Cast<AFootballPlayerController>(PC))Football->SetManchesterTour(false);
        PreviousTarget.Reset();
        TourIndex=0; bOpeningCamera=bPreviewCamera=false;
        return;
    }
    if(!IsLocalView() || (!bOpeningCamera && Manager && Manager->GetViewMode()!=EAppViewMode::HubStadiumVista && !CampusView()))return;
    if(!TourCamera)TourCamera=GetWorld()->SpawnActor<ACameraActor>();
    if(!TourIndex)PreviousTarget=PC->GetViewTarget();
    TourStart=Elapsed;
    TourIndex=View;
    bTourCampus=CampusView();
    if(!bOpeningCamera)
        if(auto* Football=Cast<AFootballPlayerController>(PC))Football->SetManchesterTour(true);
    UpdateTour();
    if(TourIndex)PC->SetViewTarget(TourCamera);
}
void AManchesterLife::UpdateTour()
{
    if(!TourIndex)return;
    const bool Playing=Manager && Manager->GetViewMode()==EAppViewMode::Live3DMatch;
    if(bTourCampus!=CampusView() || bOpeningCamera!=Playing || (bOpeningCamera && (Cue!=EManchesterCue::Opening || CueTime>=3.08 || Elapsed-TourStart>=3.08)))
    {
        Tour(0);return;
    }
    if(bPreviewCamera && Cue==EManchesterCue::Off)
    {
        bPreviewCamera=false;
        Tour(ResumeTour);
        return;
    }
    const double Phase=(Elapsed-TourStart)*.19;
    FVector Eye,Aim;
    if(bTourCampus)
    {
        if(TourIndex==1){Eye=FVector(-6620,-153+48*std::sin(Phase),236);Aim=FVector(-5170,753,215);}
        else if(TourIndex==2){Eye=FVector(-10250,2360,420);Aim=FVector(-7660,-1080,214);}
        else if(TourIndex==4){Eye=FVector(6020,-812-130*std::sin(Phase),189);Aim=FVector(-1150,-3070,502);}
        else if(TourIndex==5){Eye=FVector(6144,-803+49*std::sin(Phase),144);Aim=FVector(5693,-1043,103);}
        else if(TourIndex==6){Eye=FVector(-6180,-922+68*std::sin(Phase),163);Aim=FVector(-5641,-1493,102);}
        else if(TourIndex==7){Eye=FVector(5722,1394+81*std::sin(Phase),206);Aim=FVector(5020,681,129);}
        else{Eye=FVector(-13100,-3410+1210*std::sin(Phase),2270);Aim=FVector(-2840,-200,465);}
        if(!bCampusOnly){Eye.Y+=120000;Aim.Y+=120000;}
    }
    else
    {
        if(TourIndex==1){Eye=FVector(11400,-1280+182*std::sin(Phase),186);Aim=FVector(9020,-650,568);}
        else if(TourIndex==2){Eye=FVector(16210,3690,258);Aim=FVector(15200,-530,260);}
        else if(TourIndex==4){Eye=FVector(3960,2980-246*std::sin(Phase),141);Aim=FVector(-1030,-300,950);}
        else if(TourIndex==5){Eye=FVector(9875,1756+67*std::sin(Phase),186);Aim=FVector(10412,2360,153);}
        else if(TourIndex==6){Eye=FVector(10463,-3196+41*std::sin(Phase),138);Aim=FVector(9924,-3649,86);}
        else if(TourIndex==7){Eye=FVector(11177,-1442+95*std::sin(Phase),189);Aim=FVector(10376,-2354,151);}
        else{Eye=FVector(24700,10300+4230*std::sin(Phase),8310+680*std::sin(Phase));Aim=FVector(0,0,6430);}
    }
    TourCamera->SetActorLocationAndRotation(Eye,(Aim-Eye).Rotation());
    TourCamera->GetCameraComponent()->SetFieldOfView(TourIndex==3?66:TourIndex==4?80:TourIndex>=5?60:71);
}
void AManchesterLife::EndPlay(const EEndPlayReason::Type Reason)
{
    SetPanel(false);
    if(TourIndex)Tour(0);
    Super::EndPlay(Reason);
}
