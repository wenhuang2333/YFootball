#include "Match3D/BernabeuClimate.h"
#include "Match3D/MatchdayAtmosphere.h"
#include "Match3D/BernabeuShow.h"
#include "Match3D/FootballMatchManager.h"
#include "Data/YFootballGameInstance.h"
#include "EngineUtils.h"
#include "Engine/Level.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/SkyLight.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProfilingDebugging/CsvProfiler.h"

ABernabeuGrove::ABernabeuGrove()
{
    Trees=CreateDefaultSubobject<UHierarchicalInstancedStaticMeshComponent>(TEXT("Trees"));
    SetRootComponent(Trees);
    Trees->SetMobility(EComponentMobility::Static);
    Trees->SetCanEverAffectNavigation(false);
    Trees->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}
ABernabeuClimate::ABernabeuClimate()
{
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.TickGroup=TG_PostUpdateWork;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("PlazaRoot")));
}

namespace MadridSurface
{
    enum : int32 { Rain, Snow, Wind, Night, Lamps, Shower, Blue, Skyline, Count };
    const FName Keys[Count]={TEXT("Rain"),TEXT("Snow"),TEXT("Wind"),TEXT("Night"),
        TEXT("Lamps"),TEXT("Shower"),TEXT("Blue"),TEXT("Skyline")};
}

void ABernabeuClimate::TrackSurface(UMaterialInstanceDynamic* M,UMaterialInterface* Base)
{
    if(!M || !Base) return;
    static_assert(UE_ARRAY_COUNT(SurfaceChannels)==MadridSurface::Count);
    const int32 Index=Finishes.Add(M);
    TArray<FMaterialParameterInfo> Params;
    TArray<FGuid> Ids;
    Base->GetAllScalarParameterInfo(Params,Ids);
    auto Track=[&](int32 K)
    {
        for(const auto& Info:Params) if(Info.Name==MadridSurface::Keys[K])
        {
            auto& Channel=SurfaceChannels[K];
            Channel.Dest.Add(Index);
            Channel.Value=FLinearColor(-1,-1,-1,-1);
            return;
        }
    };
    for(int K=0;K<MadridSurface::Blue;++K) Track(K);
    Params.Reset();Ids.Reset();
    Base->GetAllVectorParameterInfo(Params,Ids);
    Track(MadridSurface::Blue);
    Track(MadridSurface::Skyline);
}

void ABernabeuClimate::BeginPlay()
{
    Super::BeginPlay();
    if(TActorIterator<AMatchdayAtmosphere> It(GetWorld());It) Sky=*It;
    if(TActorIterator<AFootballMatchManager> It(GetWorld());It) Match=*It;
    Settings=GetGameInstance()?GetGameInstance()->GetSubsystem<UBernabeuSettings>():nullptr;
    TMap<UMaterialInterface*,UMaterialInstanceDynamic*> Shared;
    for(AActor* A:GetLevel()->Actors)
    {
        if(!A) continue;
        if(auto* S=Cast<ABernabeuShow>(A)) Show=S;
        if(!A->ActorHasTag(TEXT("MadridWeather"))) continue;
        auto* C=A->FindComponentByClass<UStaticMeshComponent>();
        if(!C) continue;
        const bool Vegetation=A->ActorHasTag(TEXT("MadridTree"));
        const bool Fleet=A->ActorHasTag(TEXT("MadridDrive"));
        const int32 Tail=Fleet?C->GetMaterialIndex(TEXT("BE_Stop")):INDEX_NONE;
        const int32 Marker=Fleet?C->GetMaterialIndex(TEXT("BE_Giro")):INDEX_NONE;
        for(int32 I=0;I<C->GetNumMaterials();++I)
        {
            // Shared finishes are safe only for global weather. Brake lamps
            // and leaves must never acquire another vehicle's dynamic instance.
            if(I==Tail || I==Marker) continue;
            auto* Base=C->GetMaterial(I);
            if(!Base) continue;
            const FString KeyName=Base->GetName();
            if(Fleet && (KeyName.StartsWith(TEXT("M_M54_Gate")) ||
                    KeyName==TEXT("M_M54_BusPuerta") || KeyName==TEXT("M_M54_BusLona"))) continue;
            if(!Vegetation && !KeyName.StartsWith(TEXT("M_Clima_")) && !KeyName.StartsWith(TEXT("M_M54_"))) continue;
            auto*& M=Shared.FindOrAdd(Base);
            if(!M)
            {
                M=UMaterialInstanceDynamic::Create(Base,this);
                TrackSurface(M,Base);
                if(KeyName.StartsWith(TEXT("M_M54_Reader"))) Readers.Add(M);
                if(KeyName.Contains(TEXT("Rib")) || KeyName.Contains(TEXT("Metal")) || KeyName.Contains(TEXT("Halo")))
                    Ribbons.Add(M);
            }
            C->SetMaterial(I,M);
        }
    }
    for(int J=0;J<7;++J)
    {
        GateOpenness[J]=FLinearColor(-1,-1,-1,1);
        GateKeys[J]=FName(*FString::Printf(TEXT("Approach%d"),J));
    }
    UE_LOG(LogTemp,Display,TEXT("Madrid climate materials=%d"),Finishes.Num());
    if(!SkyFinish || !SkySphere || !Settings) return; // also loads the 012 rollback maps
    if(Sky.IsValid()) AddTickPrerequisiteActor(Sky.Get());
    if(Match.IsValid()) AddTickPrerequisiteActor(Match.Get());
    if(Show.IsValid()) Show->AddTickPrerequisiteActor(this);
    SkyComponent=NewObject<UStaticMeshComponent>(this);
    SkyComponent->SetMobility(EComponentMobility::Movable);
    SkyComponent->SetCanEverAffectNavigation(false);
    SkyComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SkyComponent->SetStaticMesh(SkySphere);
    SkyComponent->SetCastShadow(false);
    SkyComponent->SetVisibleInRayTracing(false);
    SkyComponent->SetWorldLocation(FVector(0,bCampus?120000:0,0));
    SkyComponent->SetWorldScale3D(FVector(16000));
    Dome=UMaterialInstanceDynamic::Create(SkyFinish,this);
    SkyComponent->SetMaterial(0,Dome);
    SkyComponent->RegisterComponent();
    SetupCrowd();
    AddLights();
    TakeLightControl();
#if WITH_EDITOR
    if(FParse::Param(FCommandLine::Get(),TEXT("YFUseStarterDB")))
        FParse::Value(FCommandLine::Get(),TEXT("Bern54Review="),ReviewPath);
#endif
}
void ABernabeuClimate::TakeLightControl()
{
    if(Settings->Owner.IsValid() && Settings->Owner.Get()!=this) Settings->Owner->Restore();
    Settings->Owner=this;
    bOwner=true;
    for(TActorIterator<ADirectionalLight> It(GetWorld());It;++It)
    {
        auto* Light=It->FindComponentByClass<UDirectionalLightComponent>();
        if(!Light || It->GetLevel()!=GetWorld()->PersistentLevel) continue;
        if(Light->IsUsedAsAtmosphereSunLight()) Key=Light;
        else Bounce=Light;
    }
    if(TActorIterator<ASkyLight> It(GetWorld());It) Ambient=It->FindComponentByClass<USkyLightComponent>();
    if(TActorIterator<AExponentialHeightFog> It(GetWorld());It) Fog=It->FindComponentByClass<UExponentialHeightFogComponent>();
    for(TActorIterator<AActor> It(GetWorld());It;++It)
    {
        if(!It->ActorHasTag(TEXT("StadiumClouds"))) continue;
        CloudSheet=It->FindComponentByClass<UStaticMeshComponent>();
        if(CloudSheet.IsValid())
        {
            bOriginalClouds=CloudSheet->IsVisible();
            CloudSheet->SetVisibility(false);
        }
    }
    if(Key.IsValid())
    {
        OldSun=Key->GetComponentRotation();
        OldKeyPower=Key->Intensity;
        OldKeyAngle=Key->LightSourceAngle;
        OldSunColour=Key->GetLightColor();
    }
    if(Bounce.IsValid())
    {
        OldFill=Bounce->GetComponentRotation();
        OldFillPower=Bounce->Intensity;
        OldFillColour=Bounce->GetLightColor();
    }
    if(Fog.IsValid())
    {
        OldFogDensity=Fog->FogDensity;
        OldMist=Fog->FogInscatteringLuminance;
    }
    if(Ambient.IsValid()) OldAmbience=Ambient->Intensity;
    if(Sky.IsValid())
    {
        ArrivalMix=Sky->ExteriorMix();
        ArrivalWeather=int32(Sky->Weather);
        bStartedNight=bNight=Sky->IsNight();
        StartingWeather=uint8(Sky->Weather);
        Water=Sky->ExteriorMix().Y;
        Frost=Sky->ExteriorMix().Z;
        Cloud=Sky->Weather==EGroundWeather::Overcast?1.f:0.f;
        if(Settings->Conditions>=0) OverrideWeather(Settings->Conditions);
    }
    CalendarTime(true);
    UE_LOG(LogTemp,Display,TEXT("MADRID54 own campus=%d key=%d bounce=%d ambient=%d fog=%d clouds=%d posts=%d materials=%d"),
        bCampus,Key.IsValid(),Bounce.IsValid(),Ambient.IsValid(),Fog.IsValid(),bOriginalClouds,Posts.Num(),Finishes.Num());
}
void ABernabeuClimate::Restore()
{
    if(!bOwner) return;
    bOwner=false;
    if(Controls) TogglePanel();
    if(SkyComponent) SkyComponent->SetVisibility(false);
    if(CloudSheet.IsValid()) CloudSheet->SetVisibility(bOriginalClouds);
    if(Key.IsValid()) Key->SetWorldRotation(OldSun);
    if(Bounce.IsValid()) Bounce->SetWorldRotation(OldFill);
    if(Ambient.IsValid()) Ambient->SetIntensity(OldAmbience);
    if(Sky.IsValid())
    {
        if(bManualWeather) Sky->SetWeather(EGroundWeather(StartingWeather));
        Sky->SetNight(bStartedNight);
    }
    // SetNight also refreshes the host's current weather. Restore the exact
    // entry colours only when the host hasn't moved into a different forecast.
    if(!Sky.IsValid() || (ArrivalWeather==int32(Sky->Weather) && ArrivalMix==Sky->ExteriorMix()))
    {
        if(Key.IsValid())
        {
            Key->SetLightSourceAngle(OldKeyAngle);
            Key->SetIntensity(OldKeyPower);
            Key->SetLightColor(OldSunColour);
        }
        if(Bounce.IsValid())
        {
            Bounce->SetIntensity(OldFillPower);
            Bounce->SetLightColor(OldFillColour);
        }
        if(Fog.IsValid())
        {
            Fog->SetFogDensity(OldFogDensity);
            Fog->SetFogInscatteringColor(OldMist);
        }
    }
    UE_LOG(LogTemp,Display,TEXT("MADRID64 surfaces materials=%d ticks=%lld writes=%lld"),Finishes.Num(),SurfaceTicks,ParamUpdates);
    if(Settings && Settings->Owner==this) Settings->Owner.Reset();
    UE_LOG(LogTemp,Display,TEXT("MADRID54 restored campus=%d key=%s fill=%s ambient=%.3f clouds=%d"),
        bCampus,Key.IsValid()?*Key->GetComponentRotation().ToString():TEXT("-"),
        Bounce.IsValid()?*Bounce->GetComponentRotation().ToString():TEXT("-"),
        Ambient.IsValid()?Ambient->Intensity:0.f,CloudSheet.IsValid() && CloudSheet->IsVisible());
}
void ABernabeuClimate::EndPlay(const EEndPlayReason::Type Reason)
{
    if(Controls) TogglePanel();
    if(Reason==EEndPlayReason::RemovedFromWorld || Reason==EEndPlayReason::Destroyed) Restore();
    Super::EndPlay(Reason);
}

void ABernabeuClimate::SelectPeriod(EMadridTime NewPeriod, float Blend)
{
    // Light vector points from the observer TO the disc. Azimuth follows local
    // axes (+X north, +Y west). The moon replaces the key only after twilight.
    static const FLook Presets[]={
        {13,-103,4.25f,1.08f,1.45f,.112f,.23f,.0039f,.95f,.62f,
         {1,.691,.415},{.65,.78,1},{.075,.206,.468},{1.28,.692,.387},{1.47,1.156,.95},{.64,.53,.454}},
        {67,-174,6.48f,1.44f,1.52f,0,0,.0004f,.89f,.76f,
         {1,.947,.844},{.668,.79,1},{.032,.208,.562},{.665,.918,1.28},{1.61,1.73,1.84},{.424,.554,.727}},
        {33,-232,5.63f,1.35f,1.44f,.046f,.035f,.0018f,1.f,.97f,
         {1,.798,.565},{.695,.795,1},{.047,.167,.429},{1.2,.896,.62},{1.92,1.62,1.33},{.565,.511,.461}},
        {4.2,-263,1.26f,.72f,1.28f,.59f,.84f,.0037f,.911f,1.08f,
         {1,.415,.146},{.47,.559,.994},{.029,.042,.163},{1.35,.328,.097},{.873,.354,.288},{.261,.137,.129}},
        {32,-304,.236f,.191f,.88f,1,1,.0017f,1.04f,.69f,
         {.635,.761,1},{.471,.556,1},{.0016,.0046,.0182},{.051,.066,.112},{.029,.037,.081},{.021,.032,.074}}
    };
    if(uint8(NewPeriod)>=UE_ARRAY_COUNT(Presets)) return;
    Period=NewPeriod;
    From=Current; To=Presets[uint8(Period)];
    From.Bearing=FRotator::NormalizeAxis(From.Bearing);
    To.Bearing=FRotator::NormalizeAxis(To.Bearing);
    Duration=FMath::Max(0.f,Blend);Transition=Duration>0.f?0.f:1.f;
    if(Duration<=0.f) From=Current=To;
    Last=FVector(-1);
    UE_LOG(LogTemp,Display,TEXT("MADRID54 period=%d transition=%.2f campus=%d"),int(Period),Blend,bCampus);
}
void ABernabeuClimate::SetTimeOfDay(EMadridTime NewPeriod,float BlendSeconds)
{
    if(!Settings || uint8(NewPeriod)>4) return;
    Settings->Period=int32(NewPeriod);
    SelectPeriod(NewPeriod,BlendSeconds);
}
void ABernabeuClimate::CalendarTime(bool bInstant)
{
    const auto* GI=Cast<UYFootballGameInstance>(GetGameInstance());
    Day=GI?GI->CalendarDayOfSeason:1;
    bLive=Match.IsValid() && Match->GetViewMode()==EAppViewMode::Live3DMatch && !Match->IsTrainingSandbox();
    EMadridTime Preferred=EMadridTime::Afternoon;
    if(bCampus) Preferred=EMadridTime::Morning;
    if(bLive)
    {
        const EMadridTime Rounds[]={EMadridTime::Dusk,EMadridTime::Noon,EMadridTime::Afternoon,EMadridTime::Night,EMadridTime::Afternoon};
        if(GI)
        {
            Preferred=Rounds[FMath::Max(0,GI->CurrentRoundIndex)%UE_ARRAY_COUNT(Rounds)];
            for(const auto& Cup:GI->UserCupFixtures)
                if(Cup.DayOfSeason==Day){Preferred=EMadridTime::Night;break;}
        }
    }
    if(bStartedNight) Preferred=EMadridTime::Night;
    if(Settings->Period>=0) Preferred=EMadridTime(Settings->Period);
    if(bInstant || Period!=Preferred) SelectPeriod(Preferred,bInstant?0.f:3.2f);
}
void ABernabeuClimate::UseMatchCalendar()
{
    if(!Settings) return;
    Settings->Period=Settings->Conditions=-1;
    if(Sky.IsValid())
    {
        Sky->SetWeather(EGroundWeather(StartingWeather));
        Sky->SyncCalendar();
    }
    bManualWeather=false;
    if(Show.IsValid() && Sky.IsValid())
        Show->SetRoofClosed(Sky->Weather==EGroundWeather::Rain || Sky->Weather==EGroundWeather::Snow);
    CalendarTime(false);
}
void ABernabeuClimate::OverrideWeather(int32 Index)
{
    if(!Settings || !Sky.IsValid() || Index<0 || Index>4) return;
    if(!bManualWeather) StartingWeather=uint8(Sky->Weather);
    bManualWeather=true;Settings->Conditions=Index;
    Sky->SetWeather(EGroundWeather(Index));
}
void ABernabeuClimate::SetFireworksEnabled(bool bEnabled)
{
    if(Settings) Settings->bEffects=bEnabled;
    if(!bEnabled && Show.IsValid()) Show->StopCelebration();
}
void ABernabeuClimate::SetRadiance(float Gain,FLinearColor Hue)
{
    for(UMaterialInstanceDynamic* M:Ribbons)
    {
        M->SetScalarParameterValue(TEXT("Fete"),Gain);
        M->SetVectorParameterValue(TEXT("Colour"),Hue);
    }
}
void ABernabeuClimate::UpdateLight(float Dt)
{
    if(!Dome || !Sky.IsValid()) return;
    if(Transition<1.f)
    {
        Transition=FMath::Min(1.f,Transition+Dt/Duration);
        const float T=FMath::SmoothStep(0.f,1.f,Transition);
        auto Blend=[T](auto A,auto B){return FMath::Lerp(A,B,T);};
        Current.Angle=Blend(From.Angle,To.Angle);
        Current.Bearing=From.Bearing+FMath::FindDeltaAngleDegrees(From.Bearing,To.Bearing)*T;
        Current.Power=Blend(From.Power,To.Power);Current.Fill=Blend(From.Fill,To.Fill);
        Current.Ambient=Blend(From.Ambient,To.Ambient);Current.Dark=Blend(From.Dark,To.Dark);
        Current.Lamps=Blend(From.Lamps,To.Lamps);Current.Haze=Blend(From.Haze,To.Haze);
        Current.Pace=Blend(From.Pace,To.Pace);Current.People=Blend(From.People,To.People);
        Current.Direct=Blend(From.Direct,To.Direct);Current.Soft=Blend(From.Soft,To.Soft);
        Current.Zenith=Blend(From.Zenith,To.Zenith);Current.Horizon=Blend(From.Horizon,To.Horizon);
        Current.Vapour=Blend(From.Vapour,To.Vapour);Current.Mist=Blend(From.Mist,To.Mist);
    }
    const auto Mix=Sky->ExteriorMix();
    const float Cover=FMath::Clamp(float(Cloud*.905+.174*Mix.X+.931*Mix.Y+.784*Mix.Z),0.f,1.f);
    const float Dark=Current.Dark;
    const bool On=Dark>.769f;
    if(On!=bNight){bNight=On;Sky->SetNight(On);}
    const auto SunDir=FRotator(Current.Angle,Current.Bearing,0).Vector();
    const float Diffuse=1.f-.69f*Dark;
    if(Key.IsValid())
    {
        Key->SetWorldRotation((-SunDir).Rotation());
        Key->SetIntensity(Current.Power*(1.f-.849f*Cover));
        LastKeyPower=Key->Intensity;
        Key->SetLightSourceAngle(.56f+3.47f*Cover+.51f*Dark);
        Key->SetLightColor(FMath::Lerp(Current.Direct,FLinearColor(.729,.805,.935),Cover*.916f));
    }
    if(Bounce.IsValid())
    {
        Bounce->SetWorldRotation(FRotator(-43,Current.Bearing,0));
        Bounce->SetIntensity(Current.Fill*(1.f+.473f*Cover));
        Bounce->SetLightColor(FMath::Lerp(Current.Soft,FLinearColor(.789,.848,1),Cover));
    }
    if(Ambient.IsValid()) Ambient->SetIntensity(Current.Ambient*(1.f-.143f*Cover));
    if(Fog.IsValid())
    {
        Fog->SetFogDensity(.00116f+Current.Haze+.0047f*Mix.X+.0125f*Cloud+.031f*Mix.Y+.041f*Mix.Z);
        Fog->SetFogInscatteringColor(FMath::Lerp(Current.Mist,FLinearColor(.397,.486,.61)*Diffuse*Diffuse,Cover*.923f));
    }
    Dome->SetVectorParameterValue(TEXT("Disc"),FLinearColor(SunDir.X,SunDir.Y,SunDir.Z,1));
    Dome->SetVectorParameterValue(TEXT("Zenith"),Current.Zenith);
    Dome->SetVectorParameterValue(TEXT("Horizon"),Current.Horizon);
    Dome->SetVectorParameterValue(TEXT("Vapour"),Current.Vapour);
    Dome->SetVectorParameterValue(TEXT("Direct"),Current.Direct);
    Dome->SetScalarParameterValue(TEXT("Night"),Dark);
    Dome->SetScalarParameterValue(TEXT("Cover"),Cover);
    Dome->SetScalarParameterValue(TEXT("Wind"),Mix.X);
    const float Lamps=FMath::Max(Current.Lamps,.174f*Cover);
    for(const auto& P:Posts) if(P.Bulb.IsValid()) P.Bulb->SetIntensity(Lamps*P.Power);
}
void ABernabeuClimate::UpdateFinish(float Dt,bool bForce)
{
    if(!Sky.IsValid()) return;
    const FVector Mix=Sky->ExteriorMix();
    if(!bRoofTracked && Show.IsValid() && Show->SlidingSkin && Show->SlidingTruss)
    {
        TrackSurface(Show->SlidingSkin,Show->MembraneFinish);
        TrackSurface(Show->SlidingTruss,Show->TrackFinish);
        bRoofTracked=true;
        bForce=true;
    }
    const float Prev=Water,OldSnow=Frost;
    Frost=FMath::Clamp(Frost+Dt*(.168*Mix.Z-(.027+.108*Mix.Y)*(1.-Mix.Z)),0.,1.);
    Water=FMath::Clamp(Water+Dt*(.319*Mix.Y-(.036+.042*Mix.X)*(1.-Mix.Y))+.41*FMath::Max(0.f,OldSnow-Frost),0.,1.);
    if(!bForce && Last==Mix && Prev==Water && OldSnow==Frost &&
        (Dome || SurfaceChannels[MadridSurface::Night].Value.R==float(Sky->IsNight()))) return;
    Last=Mix;
    const float Rain=Dome?.61*Mix.Y+.39*Water:Mix.Y;
    const float Snow=Dome?.41*Mix.Z+.59*Frost:Mix.Z;
    CSV_SCOPED_TIMING_STAT_EXCLUSIVE(MadridFinish);
    ++SurfaceTicks;
    // Preserve every transition sample. A post-rain evaporation step does
    // not change the sky tint, lamp parameters or wind of every window.
    auto Scalar=[&](int K,float V)
    {
        auto& Channel=SurfaceChannels[K];
        if(Channel.Value.R==V) return;
        Channel.Value.R=V;
        for(const int I:Channel.Dest) Finishes[I]->SetScalarParameterValue(MadridSurface::Keys[K],V);
        ParamUpdates+=Channel.Dest.Num();
    };
    auto Colour=[&](int K,const FLinearColor& V)
    {
        auto& Channel=SurfaceChannels[K];
        if(Channel.Value==V) return;
        Channel.Value=V;
        for(const int I:Channel.Dest) Finishes[I]->SetVectorParameterValue(MadridSurface::Keys[K],V);
        ParamUpdates+=Channel.Dest.Num();
    };
    Scalar(MadridSurface::Rain,Rain);
    Scalar(MadridSurface::Snow,Snow);
    Scalar(MadridSurface::Wind,float(Mix.X));
    Scalar(MadridSurface::Night,Dome?Current.Dark:float(Sky->IsNight()));
    if(Dome)
    {
        Scalar(MadridSurface::Lamps,FMath::Max(Current.Lamps,float(.181*Mix.Y+.09*Cloud)));
        Scalar(MadridSurface::Shower,float(Mix.Y));
        Colour(MadridSurface::Blue,Current.Zenith);
        Colour(MadridSurface::Skyline,Current.Horizon);
    }
}
void ABernabeuClimate::Tick(float Dt)
{
    Super::Tick(Dt);
    CSV_SCOPED_TIMING_STAT_EXCLUSIVE(MadridDistrict);
    if(!Sky.IsValid()) return;
    if(!Dome)
    {
#if WITH_EDITOR
        if(Match.IsValid() && Match->GetViewMode()==EAppViewMode::Live3DMatch)
        {
            bLive=true;
            Review(Dt);
        }
#endif
        UpdateFinish(Dt,false);
        return;
    }
    if(!bOwner) return;
    const bool Live=Match.IsValid() && Match->GetViewMode()==EAppViewMode::Live3DMatch && !Match->IsTrainingSandbox();
    const auto* GI=Cast<UYFootballGameInstance>(GetGameInstance());
    if(GI && Day!=GI->CalendarDayOfSeason)
    {
        bManualWeather=false;
        Settings->Conditions=-1;
        StartingWeather=uint8(Sky->Weather);
        CalendarTime(false);
    }
    if(bNight!=Sky->IsNight())
    {
        bNight=Sky->IsNight();
        SelectPeriod(bNight?EMadridTime::Night:EMadridTime::Noon,1.8f);
        if(Settings->Period>=0) Settings->Period=int(Period);
    }
    if(Live!=bLive)
    {
        if(Controls) TogglePanel();
        // The stadium stress fixture and key 9 use the existing night switch.
        if(Sky->IsNight() && !bLive && Settings->Period<0) bLive=Live;
        else CalendarTime(false);
    }
    UpdateControls();
#if WITH_EDITOR
    Review(Dt);
#endif
    const bool Changing=Transition<1.f;
    const float Goal=Sky->Weather==EGroundWeather::Overcast?1.f:0.f;
    const bool ChangeCloud=Cloud!=Goal;
    Cloud=FMath::FInterpConstantTo(Cloud,Goal,Dt,.624f);
    Accum+=Dt;
    // The shared atmosphere can re-apply lighting even when transitioning
    // between two identical weather states. Restore the local sun that frame.
    const bool Reapply=Key.IsValid() && !FMath::IsNearlyEqual(Key->Intensity,LastKeyPower,.00001f);
    const bool LightChanged=Changing || ChangeCloud || Last!=Sky->ExteriorMix() || Reapply;
    if(LightChanged || Accum>.096f)
    {
        if(LightChanged) UpdateLight(Dt);
        UpdateFinish(Accum,Changing || ChangeCloud);
        Accum=0;
    }
    // Advance bus poses before transforming the riders, even on a long frame.
    if(Show.IsValid()) Show->Drive(Dt);
    MoveCrowd(Dt);
}
