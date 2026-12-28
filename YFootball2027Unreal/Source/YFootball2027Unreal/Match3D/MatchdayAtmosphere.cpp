#include "MatchdayAtmosphere.h"
#include "ManchesterLife.h"
#include "PlayingSurface.h"
#include "FootballMatchManager.h"
#include "Data/YFootballGameInstance.h"
#include "Engine/StaticMesh.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/PlayerController.h"
#include "Camera/CameraActor.h"
#include "Camera/PlayerCameraManager.h"
#include "UnrealClient.h"

static OutdoorWeather::Surface ExteriorType(const FString& Name)
{
    using OutdoorWeather::Surface;
    if (Name.Contains(TEXT("glass")) || Name.StartsWith(TEXT("window_")) || Name == TEXT("dome_skylight"))
        return Surface::Glass;
    if (Name.StartsWith(TEXT("roof_")) || Name.Contains(TEXT("slate")) || Name == TEXT("warehouse_roof") ||
        Name == TEXT("dome_white") || Name == TEXT("hf_hotel_felt")) return Surface::Roof;
    if (Name.StartsWith(TEXT("asphalt_")) || Name.Contains(TEXT("paving")) || Name.Contains(TEXT("pavement")) ||
        Name.Contains(TEXT("curb")) || Name == TEXT("th_flagstone") || Name == TEXT("apron_tarmac") ||
        Name == TEXT("forecourt_edge") || Name == TEXT("ground_city")) return Surface::Pavement;
    if (Name == TEXT("road_line") || Name == TEXT("street_line")) return Surface::Marking;
    if (Name.Contains(TEXT("brick")) || Name.Contains(TEXT("cladding")) || Name.StartsWith(TEXT("wall_")) ||
        Name == TEXT("warehouse_wall") || Name == TEXT("foster_silver") || Name == TEXT("stone_grey"))
        return Surface::Masonry;
    return Surface::None;
}

AMatchdayAtmosphere::AMatchdayAtmosphere()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostUpdateWork;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Anchor")));
    RainField = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RainField"));
    SnowField = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SnowField"));
    Sparks = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Sparks"));
    for (UStaticMeshComponent* C : TArray<UStaticMeshComponent*>{RainField.Get(),SnowField.Get(),Sparks.Get()})
    {
        C->SetupAttachment(RootComponent);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetCastShadow(false);
        C->SetVisibility(false);
        C->SetCanEverAffectNavigation(false);
    }
    RainField->SetBoundsScale(1.65f);
    SnowField->SetBoundsScale(1.65f);
}

void AMatchdayAtmosphere::BeginPlay()
{
    Super::BeginPlay();
    TMap<UMaterialInterface*,UMaterialInstanceDynamic*> Shared;
    for (TActorIterator<AActor> It(GetWorld()); It; ++It)
    {
        if (ADirectionalLight* Light = Cast<ADirectionalLight>(*It))
        {
            auto* D = Light->FindComponentByClass<UDirectionalLightComponent>();
            if (D && (!Sun || D->Intensity > Sun->Intensity)) { Fill=Sun; Sun=D; }
            else if (D) Fill=D;
        }
        if (AExponentialHeightFog* Fog = Cast<AExponentialHeightFog>(*It))
            Mist = Fog->FindComponentByClass<UExponentialHeightFogComponent>();
        TInlineComponentArray<UStaticMeshComponent*> Meshes(*It);
        for (auto* C : Meshes)
        {
            if (!C->IsVisible() || !C->GetStaticMesh()) continue;
            for (int32 Slot=0; Slot<C->GetNumMaterials(); ++Slot)
            {
                auto* Source = C->GetMaterial(Slot);
                if (!Source) continue;
                const auto Name=Source->GetName();
                const bool Fan=Name.StartsWith(TEXT("Crowd_"));
                const bool Lamp=Name.StartsWith(TEXT("Night_"));
                if (!Fan && !Lamp && !Name.StartsWith(TEXT("MI_Clear_")))
                {
                    // Keep the imported GLTF material, its textures, UVs and transparency.
                    const auto Type = ExteriorType(Name);
                    if (Type == OutdoorWeather::Surface::None) continue;
                    auto*& Exterior = Shared.FindOrAdd(Source);
                    if (!Exterior)
                    {
                        float Roughness;
                        if (!Source->GetScalarParameterValue(FMaterialParameterInfo(TEXT("RoughnessFactor")), Roughness)) continue;
                        FLinearColor Base = FLinearColor::White;
                        const bool HasColor = Source->GetVectorParameterValue(FMaterialParameterInfo(TEXT("BaseColorFactor")), Base);
                        Exterior = UMaterialInstanceDynamic::Create(Source, this);
                        Exteriors.Add(FExterior{Exterior, Type, Base, Roughness, HasColor});
                    }
                    C->SetMaterial(Slot, Exterior);
                    continue;
                }
                auto*& M = Shared.FindOrAdd(Source);
                if (!M) { M=UMaterialInstanceDynamic::Create(Source,this); (Fan?Fans:Lamp?Lamps:Surfaces).Add(M); }
                C->SetMaterial(Slot,M);
            }
        }
    }
    if (TActorIterator<APlayingSurface> SurfaceActor(GetWorld()); SurfaceActor) Sward=*SurfaceActor;
    if (Sward)
        for (const auto& Pair:Shared)
            if (Pair.Key->GetName().StartsWith(TEXT("MI_Clear_Sward"))) Sward->Bind(Pair.Value);
    if (Fill) FillPower=Fill->Intensity;
    if (Sun) SunPower=Sun->Intensity;
    if (Mist) DryFog=Mist->FogDensity;
    UE_LOG(LogTemp,Display,TEXT("Outdoor weather shared finishes %d"),Exteriors.Num());
    RainField->CreateDynamicMaterialInstance(0);
    SnowField->CreateDynamicMaterialInstance(0);
    if (!Fans.IsEmpty()) CreateBanks();
    ApplyWeather();
    UE_LOG(LogTemp,Display,TEXT("Matchday shared weather materials %d sun %d fog %d"),Surfaces.Num(),!!Sun,!!Mist);
#if WITH_EDITOR
    PitchReview=FParse::Param(FCommandLine::Get(),TEXT("PitchReview"));
    Season=FParse::Param(FCommandLine::Get(),TEXT("StadiumSeason"));
    Inspect=FParse::Param(FCommandLine::Get(),TEXT("StadiumReview"));
    bReview=FParse::Param(FCommandLine::Get(),TEXT("GroundReview"));
    if (PitchReview || Inspect || Season || bReview) return;
#endif
    if (auto* GI=Cast<UYFootballGameInstance>(GetGameInstance()))
    {
        GI->OnWeatherChanged.AddWeakLambda(this,[this](ESeasonType,ESeasonWeather,const FCalendarDateInfo&){SyncCalendar();});
        SyncCalendar();
    }
}

void AMatchdayAtmosphere::SyncCalendar()
{
#if WITH_EDITOR
    if (Season || Inspect || bReview || PitchReview) return;
#endif
    if (auto* GI=Cast<UYFootballGameInstance>(GetGameInstance()))
    {
        const auto Day=GI->GetDateInfo();
        EGroundWeather Mode=EGroundWeather::Clear;
        switch (Day.Weather)
        {
            case ESeasonWeather::Overcast: Mode=EGroundWeather::Overcast;break;
            case ESeasonWeather::Rain: Mode=EGroundWeather::Rain;break;
            case ESeasonWeather::Snow: Mode=EGroundWeather::Snow;break;
            default:break;
        }
        if (AppliedYear==Day.Year && AppliedDay==Day.DayOfSeason && Weather==Mode) return;
        AppliedYear=Day.Year;
        AppliedDay=Day.DayOfSeason;
        UE_LOG(LogTemp,Display,TEXT("Calendar pitch month %d weather %d ground %d"),Day.Month,int32(Day.Weather),int32(Mode));
        SetWeather(Mode);
        FRandomStream Gusts(Day.Year*381+Day.DayOfSeason);
        Target.X=Gusts.FRandRange(.07f,Mode==EGroundWeather::Rain?.96f:.71f);
        // A calendar advance skips many hours. Start in the day's established state,
        // including when a saved club arrives after BeginPlay.
        Mix=StartMix=Target;
        Cloud=CloudStart=Mode==EGroundWeather::Overcast?.69f:0.f;
        Puddle=Mix.Y*PitchExposure;
        Pack=Mix.Z*PitchExposure;
        WeatherClock=0;
        Fade=1;
        ApplyWeather();
    }
}

void AMatchdayAtmosphere::SetWeather(EGroundWeather Mode)
{
    static const FVector Presets[]={{.06,0,0},{1,0,0},{.48,1,0},{.23,0,1},{.36,0,0}};
    if (uint8(Mode)>=UE_ARRAY_COUNT(Presets)) return;
    CloudStart=Cloud; Weather=Mode;
    StartMix=Mix; Target=Presets[uint8(Mode)]; Fade=0;
    UE_LOG(LogTemp,Display,TEXT("Ground weather %d"),int32(Mode));
}

// A venue can shelter the playing surface without changing the calendar sky.
void AMatchdayAtmosphere::SetPitchExposure(float OpenFraction)
{
    const float Next=FMath::Clamp(OpenFraction,0.f,1.f);
    if (PitchExposure==Next) return;
    PitchExposure=Next;
    // Only precipitation and ground finishes depend on membrane coverage.
    ApplySurfaces();
    UpdateFall();
}

void AMatchdayAtmosphere::ApplySurfaces()
{
    const float Wet=.43*Mix.Y*PitchExposure+.57*Puddle;
    const float Snow=.22*Mix.Z*PitchExposure+.78*Pack;
    const bool DampChanged=AppliedWet!=Wet || AppliedSnow!=Snow;
    const bool WindChanged=AppliedWind!=float(Mix.X);
    if (!DampChanged && !WindChanged) return;
    AppliedWind=float(Mix.X);
    AppliedWet=Wet;
    AppliedSnow=Snow;
    // Dry wind changes don't touch the 100+ exterior surface instances.
    if (DampChanged)
    for (const FExterior& Finish : Exteriors)
    {
        auto* M=Finish.Material.Get();
        if (!M) continue;
        const auto Response=OutdoorWeather::Resolve(Finish.Type,Finish.Roughness,Wet,Snow);
        M->SetScalarParameterValue(TEXT("RoughnessFactor"),Response.Roughness);
        if (Finish.HasColor)
        {
            auto Color=FMath::Lerp(Finish.Base*Response.Tint,FLinearColor(.76f,.83f,.92f),Response.Snow);
            Color.A=Finish.Base.A;
            M->SetVectorParameterValue(TEXT("BaseColorFactor"),Color);
        }
    }
    for (UMaterialInstanceDynamic* M : Surfaces)
    {
        if (WindChanged) M->SetScalarParameterValue(TEXT("Wind"),Mix.X);
        if (!DampChanged) continue;
        M->SetScalarParameterValue(TEXT("Rain"),Wet);
        M->SetScalarParameterValue(TEXT("Snow"),Snow);
    }
}

void AMatchdayAtmosphere::ApplyWeather()
{
    ++WeatherRevision;
    ApplySurfaces();
    const float Cover=FMath::Clamp(float(Cloud+.25*(Mix.X-.06)+.884*Mix.Y+.79*Mix.Z),0.f,1.f);
    for (UMaterialInstanceDynamic* M:Lamps) M->SetScalarParameterValue(TEXT("Cover"),Cover);
    if (Sun)
    {
        Sun->SetIntensity(SunPower*(Night?.045f:1.f)*(1-.81*Cover));
        Sun->SetLightColor(FMath::Lerp(FLinearColor(1.f,.916f,.79f),FLinearColor(.66f,.77f,1.f),Cover));
        Sun->SetLightSourceAngle(.68f+2.5f*Cover);
    }
    if (Fill)
    {
        Fill->SetIntensity(FillPower*(Night?.10f:1.f)*(.86f+.72f*Cover));
        Fill->SetLightColor(FMath::Lerp(FLinearColor(.67f,.8f,1.f),FLinearColor(.83f,.887f,.98f),Cover));
    }
    if (Mist)
    {
        Mist->SetFogInscatteringColor(Night?FLinearColor(.008,.014,.04):FMath::Lerp(FLinearColor(.34f,.465f,.61f),FLinearColor(.55f,.64f,.735f),Cover));
        Mist->SetFogDensity(OutdoorWeather::Density(DryFog,Mix.X,Cloud,Mix.Y,Mix.Z));
    }
    if (Mist) Mist->SetVisibility(!Showcase);
    UpdateFall();
}

void AMatchdayAtmosphere::SetExteriorView(bool Exterior)
{
    bExteriorView=Exterior;
    UpdateFall();
}

void AMatchdayAtmosphere::UpdateFall()
{
    const float Visible=bExteriorView?1.f:PitchExposure;
    RainField->SetVisibility(!Showcase && Visible>0.f && Mix.Y>.01);
    SnowField->SetVisibility(!Showcase && Visible>0.f && Mix.Z>.01);
    if (auto* M=Cast<UMaterialInstanceDynamic>(RainField->GetMaterial(0))) M->SetScalarParameterValue(TEXT("Visibility"),(Sward?.155:.20)*Visible*Mix.Y);
    if (auto* M=Cast<UMaterialInstanceDynamic>(SnowField->GetMaterial(0))) M->SetScalarParameterValue(TEXT("Visibility"),.82*Visible*Mix.Z);
}

// Update ground state at 8 Hz. Precipitation visibility still fades at frame rate.
void AMatchdayAtmosphere::Accumulate(float Seconds)
{
    const float LastWet=Puddle, LastPack=Pack;
    const double Rain=Mix.Y*PitchExposure, Snow=Mix.Z*PitchExposure;
    Pack=FMath::Clamp(Pack+Seconds*(.079f*Snow-(.022f+.109f*Rain)*(1-Snow)),0.,1.);
    const float Melt=FMath::Max(0.f,LastPack-Pack);
    Puddle=FMath::Clamp(Puddle+Melt*.65+Seconds*(.145*Rain-(.032+.038*Mix.X)*(1-Rain)),0.,1.);
    if (Puddle==LastWet && Pack==LastPack) return;
    ApplySurfaces();
}

void AMatchdayAtmosphere::Tick(float Dt)
{
    Super::Tick(Dt);
    if (!ViewManager.IsValid())
        if (TActorIterator<AFootballMatchManager> Manager(GetWorld()); Manager) ViewManager=*Manager;
    const bool InShowcase=ViewManager.IsValid() && ViewManager->GetViewMode()==EAppViewMode::GachaShowcase;
    if (Showcase!=InShowcase)
    {
        Showcase=InShowcase;
        ApplyWeather();
    }
#if WITH_EDITOR
    // Offline only. Exercise the real camera and calendar delegate without committing a match.
    static const bool WeatherReview=FParse::Param(FCommandLine::Get(),TEXT("WeatherReview"))
        && FParse::Param(FCommandLine::Get(),TEXT("YFUseStarterDB"));
    if (WeatherReview && ViewManager.IsValid())
    {
        auto* GI=CastChecked<UYFootballGameInstance>(GetGameInstance());
        auto* Manager=ViewManager.Get();
        const int32 Shot=TestFrame/150, Frame=TestFrame++%150;
        const int32 View=Shot%4, Mode=Shot/4;
        if (Shot==16) FPlatformMisc::RequestExit(false);
        else if (Shot<16 && Frame==0)
        {
            if (View==0)
            {
                if (Manager->IsHubAutoOrbit()) Manager->ToggleHubAutoOrbit();
                GI->CalendarDayOfSeason=111+Mode;
                GI->CurrentWeather=ESeasonWeather(Mode);
                GI->OnWeatherChanged.Broadcast(GI->GetCurrentSeason(),GI->CurrentWeather,GI->GetDateInfo());
                Manager->EnterHubMode();
            }
            if (View==1) Manager->EnterAcademy3DMode();
            if (View==2) Manager->StartLiveMatch(false);
            if (View==3) Manager->EndMatchAndReturnToHub(false);
        }
        else if (Shot<16 && Frame==140)
        {
            const bool Ok=AppliedDay==111+Mode && int32(GI->CurrentWeather)==Mode
                && RainField->IsVisible()==(Mode==2) && SnowField->IsVisible()==(Mode==3)
                && Puddle==float(Mode==2) && Pack==float(Mode==3) && Mist && Mist->IsVisible()
                && !Exteriors.IsEmpty() && !Surfaces.IsEmpty() && Fade==1
                && Manager->GetViewMode()==(View==1 ? EAppViewMode::YouthAcademy3D :
                    View==2 ? EAppViewMode::Live3DMatch : EAppViewMode::HubStadiumVista);
            UE_LOG(LogTemp,Display,TEXT("Weather29 shot=%d ok=%d fog=%.5f dt=%.2fms"),Shot,Ok,Mist?Mist->FogDensity:0.f,Dt*1000);
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/FString::Printf(TEXT("Weather29_%02d.png"),Shot),false,false);
        }
    }
    if (ContactFrames>0 && --ContactFrames==0)
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("TurfBoots.png"),false,false);
    if (PitchReview) PitchAudit();
    static const bool CalendarReview=FParse::Param(FCommandLine::Get(),TEXT("CalendarReview"));
    if (CalendarReview)
    {
        ++TestFrame;
        if (TestFrame==100 || TestFrame==280 || TestFrame==435)
        {
            if (TActorIterator<AFootballMatchManager> Match(GetWorld());Match)
            {
                if (TestFrame==100) Match->StartLiveMatch(false);
                if (TestFrame==280) for(int I=0;I<4;++I) Match->CycleCameraMode();
                if (TestFrame==435) SetWeather(EGroundWeather::Rain);
            }
        }
        if (TestFrame==250 || TestFrame==399 || TestFrame==745)
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/FString::Printf(TEXT("Calendar%d.png"),TestFrame),false,false);
    }
    static const bool People=FParse::Param(FCommandLine::Get(),TEXT("PersonReview"));
    if(People) PersonAudit();
    if (Inspect || Season) Audit();
    if (bReview) Review();
#endif
    if (Cheer>0)
    {
        Cheer=FMath::Max(0.f,Cheer-Dt);
        const float Gain=FMath::Clamp(FMath::Min((6.f-Cheer)*2,Cheer*.7f),0.f,1.f);
        for (UMaterialInstanceDynamic* M:Fans) M->SetScalarParameterValue(TEXT("Cheer"),Gain);
    }
    if (Ceremony>0)
    {
        Ceremony=FMath::Max(0.f,Ceremony-Dt);
        LightBanks();
    }
    const bool BlendingWeather=Fade<1;
    if (BlendingWeather)
    {
        Fade=FMath::Min(1.f,Fade+Dt/1.6f);
        Cloud=FMath::Lerp(CloudStart,Weather==EGroundWeather::Overcast?.69f:0.f,Fade*Fade*(3-2*Fade));
        Mix=FMath::Lerp(StartMix,Target,Fade*Fade*(3-2*Fade));
    }
    WeatherClock+=Dt;
    if (WeatherClock>=.125f) { Accumulate(WeatherClock); WeatherClock=0; }
    // Commit the final wetness only once when a surface step and the
    // interpolated sky change coincide. Keep the lighting fade continuous.
    if (BlendingWeather) ApplyWeather();
    if (Mix.Y>.01 || Mix.Z>.01)
    {
        if (auto* PC=GetWorld()->GetFirstPlayerController())
        {
            FVector Eye; FRotator Aim;
            PC->GetPlayerViewPoint(Eye,Aim);
            FVector Center=Eye+Aim.Vector()*495;
            Center.Z=FMath::Max(-50.,Center.Z-680);
            for (auto* C : {RainField.Get(),SnowField.Get()})
                if (C->IsVisible() && FVector::DistSquared(Center,C->GetComponentLocation())>22500) C->SetWorldLocation(Center);
        }
    }
    if (Sward) Sward->Advance(Dt,Mix.Y*PitchExposure,.22f*Mix.Z*PitchExposure+.78f*Pack);
    if (Age>=0) UpdateBurst(Dt);
}

void AMatchdayAtmosphere::CelebrateGoal()
{
    StartFountains(false);
}
void AMatchdayAtmosphere::StartFountains(bool bOpening)
{
    Cheer=6;
    for(TActorIterator<AManchesterLife> It(GetWorld());It;++It)
    {
        if(It->GetLevel()!=GetLevel() || It->bCampusOnly)continue;
        // The manager commits the fixture view after Opening(). Manchester
        // resolves this pending request on its next tick against the actual venue.
        if(bOpening || It->IsLocalView())It->OnMatchEvent(bOpening);
        if(It->IsLocalView() && !(bOpening?It->bOpeningShow:It->bGoalShow))
        {
            Age=-1;
            Sparks->SetVisibility(false);
            return;
        }
    }
    Age=0;
    Sparks->SetVisibility(true);
    UE_LOG(LogTemp,Display,TEXT("Matchday goal sparks %s %s"),*GetNameSafe(Sparks->GetStaticMesh()),*GetNameSafe(Sparks->GetMaterial(0)));
    UpdateBurst(0);
}

void AMatchdayAtmosphere::UpdateBurst(float Dt)
{
    Age+=Dt;
    if (Age>2.4f)
    {
        Sparks->SetVisibility(false); Age=-1; return;
    }
    // Four short gold fountains on the perimeter, outside the lines of play.
    TArray<FTransform> Points;
    Points.Reserve(240);
    FRandomStream R(2027);
    for (int32 I=0; I<240; ++I)
    {
        const float T=Age-R.FRandRange(0,.96);
        const float V=R.FRandRange(710,1140);
        const FVector Origin((I&1)?5520:-5520,(I&2)?2380:-2380,32);
        const FVector Velocity(R.FRandRange(-94,94),R.FRandRange(-125,125),V);
        const FVector P=Origin+Velocity*T-FVector(0,0,490*T*T);
        const FVector D=Velocity-FVector(0,0,980*T);
        const float Size=(T>0 && P.Z>25 && T<1.39f)? .055f : .0001f;
        Points.Emplace(D.Rotation(),P,FVector(Size*4.5,Size,Size));
    }
    if (!Sparks->GetInstanceCount()) Sparks->AddInstances(Points,false,true,false);
    else Sparks->BatchUpdateInstancesTransforms(0,Points,true,true,true);
}

#if WITH_EDITOR
void AMatchdayAtmosphere::Review()
{
    auto* PC=GetWorld()->GetFirstPlayerController();
    if (!PC || !PC->PlayerCameraManager) return;
    const int32 Index=ReviewFrame/90, F=ReviewFrame%90;
    if (Index>=14) return;
    ++ReviewFrame;
    if (!F)
    {
        const bool CA=Index%2;
        FVector Eye=Index==8?FVector(3990,1050,208):CA?FVector(-4200,120080,190):FVector(-9350,10900,310);
        FVector Look=Index==8?FVector(5520,2380,323):CA?FVector(-3100,119000,390):FVector(-9340,8700,465);
        if (Index==9)  { Eye={-9490,120736,131}; Look={-10000,120400,77}; }
        if (Index==10) { Eye={15950,2430,225}; Look={14890,1800,175}; }
        if (Index==11) { Eye={-10480,13750,235}; Look={-11000,14600,248}; }
        if (Index==12) { Eye={0,-2600,170}; Look={0,-3800,123}; }
        if (Index==13) { Eye={-9240,119310,220}; Look={-10000,120060,78}; }
        auto* Cam=GetWorld()->SpawnActor<ACameraActor>(Eye,(Look-Eye).Rotation());
        PC->SetViewTarget(Cam);
        if (!CA && Index<=8) SetWeather(EGroundWeather((Index/2)%4));
    }
    if (Index==8 && F==52) CelebrateGoal();
    if (F==80)
    {
        UE_LOG(LogTemp,Display,TEXT("Ground shot %d wind %.2f rain %.2f snow %.2f"),Index,Mix.X,Mix.Y,Mix.Z);
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/FString::Printf(TEXT("Ground%d.png"),Index),false,false);
    }
}
#endif
