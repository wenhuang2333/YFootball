#include "Match3D/RioMatchday.h"
#include "Match3D/RioProcession.h"
#include "Match3D/RioMetro.h"
#include "Match3D/RioTraffic.h"
#include "Match3D/RioFireworks.h"
#include "Match3D/FootballMatchManager.h"
#include "Match3D/MatchdayAtmosphere.h"
#include "Match3D/SupporterSection.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/PostProcessVolume.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "EngineUtils.h"
#include "ProfilingDebugging/CsvProfiler.h"

ARioMatchday::ARioMatchday()
{
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.TickGroup=TG_PostUpdateWork;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("RioEnvironment")));
    RainCells=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("RainCells"));
    SnowCells=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("SnowCells"));
    for(auto* Grid:{RainCells.Get(),SnowCells.Get()})
    {
        Grid->SetupAttachment(RootComponent);
        Grid->SetMobility(EComponentMobility::Movable);
        Grid->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Grid->SetCanEverAffectNavigation(false);
        Grid->SetVisibleInRayTracing(false);
        Grid->SetCastShadow(false);
        Grid->bAffectDistanceFieldLighting=false;
        Grid->SetCullDistances(3920,6450);
        Grid->SetBoundsScale(1.36f);
        Grid->SetVisibility(false);
    }
}

void ARioMatchday::BeginPlay()
{
    Super::BeginPlay();
    Bind();
    if(!bReady) return;
    SetConditions(Period,Weather,0);
#if WITH_EDITOR
    InitReview();
#endif
}

void ARioMatchday::Bind()
{
    TMap<UMaterialInterface*,UMaterialInstanceDynamic*> FanMap;
    for(auto* Grid:{RainCells.Get(),SnowCells.Get()})
        if(Grid && Grid->GetStaticMesh() && Grid->GetMaterial(0))
            if(auto* M=Grid->CreateDynamicMaterialInstance(0))Fall.Add(M);
    // Adjacent validation level and persistent display maps use the same scoped tags.
    for(TActorIterator<AActor> It(GetWorld());It;++It)
    {
        AActor* A=*It;
        if(auto* Manager=Cast<AFootballMatchManager>(A)) Match=Manager;
        if(auto* SkyHost=Cast<AMatchdayAtmosphere>(A)) Host=SkyHost;
        if(A->ActorHasTag(TEXT("RioSun"))) Sun=A->FindComponentByClass<UDirectionalLightComponent>();
        if(A->ActorHasTag(TEXT("RioBounce"))) Fill=A->FindComponentByClass<UDirectionalLightComponent>();
        if(A->ActorHasTag(TEXT("RioSky"))) Sky=A->FindComponentByClass<USkyLightComponent>();
        if(A->ActorHasTag(TEXT("TijucaHaze"))) Haze=A->FindComponentByClass<UExponentialHeightFogComponent>();
        if(A->ActorHasTag(TEXT("RioExposure"))) Exposure=Cast<APostProcessVolume>(A);
        if(A->ActorHasTag(TEXT("RioDome")))
            if(auto* C=A->FindComponentByClass<UStaticMeshComponent>())
                Dome=C->CreateDynamicMaterialInstance(0);
        if((A->ActorHasTag(TEXT("RioFlood")) || A->ActorHasTag(TEXT("RioNight"))) && A->Tags.Num()>1)
            if(auto* L=A->FindComponentByClass<ULightComponent>())
                Banks.Add({L,FCString::Atof(*A->Tags[1].ToString()),A->ActorHasTag(TEXT("RioFlood")),A->ActorHasTag(TEXT("RioTier"))});
        if(A->GetLevel()!=GetLevel()) continue;
        if(auto* R=Cast<ARioTraffic>(A)) Traffic=R;
        if(auto* R=Cast<ARioProcession>(A)) Procession=R;
        if(auto* R=Cast<ARioFireworks>(A)) Display=R;
        if(A->ActorHasTag(TEXT("RioFans")))
        {
            auto* Block=Cast<ASupporterSection>(A);
            auto* C=Block?Block->Spectators.Get():nullptr;
            if(!C) continue;
            for(int I=0;I<C->GetNumMaterials();++I)
            {
                UMaterialInterface* Source=C->GetMaterial(I);
                if(!Source) continue;
                auto*& M=FanMap.FindOrAdd(Source);
                if(!M){ M=UMaterialInstanceDynamic::Create(Source,this); Fans.Add(M); }
                C->SetMaterial(I,M);
            }
        }
        else if(auto* SM=Cast<AStaticMeshActor>(A))
        {
            auto* C=SM->GetStaticMeshComponent();
            if(!C || !C->GetStaticMesh()) continue;
            if(A->ActorHasTag(TEXT("RioSurface")))
            {
                if(!Surface && C->GetMaterial(0)) Surface=UMaterialInstanceDynamic::Create(C->GetMaterial(0),this);
                if(Surface)for(int32 I=0;I<C->GetNumMaterials();++I) C->SetMaterial(I,Surface);
            }
            else if(A->ActorHasTag(TEXT("RioFabric")))
            {
                Fabric=C->CreateDynamicMaterialInstance(0);
            }
            else if(A->ActorHasTag(TEXT("RioTree")) || A->ActorHasTag(TEXT("RioCar")))
            {
                const bool Tree=A->ActorHasTag(TEXT("RioTree"));
                for(int32 I=0;I<C->GetNumMaterials();++I)
                {
                    auto* M=C->GetMaterial(I);
                    if(!M) continue;
                    const FName Slot=C->GetStaticMesh()->GetStaticMaterials().IsValidIndex(I)?C->GetStaticMesh()->GetStaticMaterials()[I].MaterialSlotName:NAME_None;
                    if(Tree && Slot==TEXT("Civic_Sprays")) Landscape.Add({C,M,I,-1});
                    if(!Tree && A->Tags.Num()>=2 && (Slot==TEXT("Tint")||Slot==TEXT("Paint")))
                    {
                        const int32 Index=Slot==TEXT("Tint")?5:FCString::Atoi(*A->Tags[1].ToString());
                        if(Index>=0 && Index<6) Landscape.Add({C,M,I,Index});
                    }
                }
            }
        }
    }
    bReady=Presets.Num()==30 && Display && Surface && Traffic && Procession;
    UE_LOG(LogTemp,Display,TEXT("RIO LIVE ready=%d presets=%d lights=%d sky=%d fans=%d foliage_coats=%d rain=%d snow=%d actor=%s"),
            bReady,Presets.Num(),Banks.Num(),Sky!=nullptr,Fans.Num(),Landscape.Num(),RainCells->GetInstanceCount(),SnowCells->GetInstanceCount(),*GetPathName());
    if(!bReady){ UE_LOG(LogTemp,Error,TEXT("RIO LIVE missing ensemble")); SetActorTickEnabled(false); }
}

void ARioMatchday::SetConditions(ERioPeriod NewPeriod,ERioWeather NewWeather,float BlendSeconds)
{
    const int32 I=int32(NewPeriod)*6+int32(NewWeather);
    if(!bReady || int32(NewPeriod)>=5 || int32(NewWeather)>=6 || !Presets.IsValidIndex(I))return;
    Period=NewPeriod;Weather=NewWeather;
    Start=Current;
    Duration=Start.Values.IsEmpty() || !FMath::IsFinite(BlendSeconds) ? 0.f : FMath::Clamp(BlendSeconds,0.f,1800.f);
    Age=Refresh=Capture=0;
    if(Duration<=0.f)
    {
        Current=Presets[I];
        UpdateLights(true);
        UpdateEffects();
    }
    UE_LOG(LogTemp,Display,TEXT("RIO LIGHT period=%d weather=%d blend=%.2f"),int32(Period),int32(Weather),Duration);
}

void ARioMatchday::UpdateLights(bool bRecapture)
{
    auto V=[this](const TCHAR* Key){return Current.Values.FindRef(FName(Key));};
    auto C=[this](const TCHAR* Key){return Current.Colours.FindRef(FName(Key));};
    // The material clock supplies uninterrupted motion between weather changes.
    // Preserve integrated travel across a change, including long-running sessions.
    const float Wind=V(TEXT("Wind"));
    if(PreviousWind>=0.f && Wind!=PreviousWind)
        WindOffset+=GetWorld()->GetTimeSeconds()*(double(PreviousWind)-double(Wind));
    PreviousWind=Wind;
    if(Dome)Dome->SetScalarParameterValue(TEXT("WindOffset"),float(WindOffset));
    if(Fabric)Fabric->SetScalarParameterValue(TEXT("WindOffset"),float(WindOffset));
    if(Sun)
    {
        Sun->SetWorldRotation(FRotator(-V(TEXT("Elevation")),V(TEXT("Heading"))+180.,0.));
        Sun->SetIntensity(V(TEXT("Sun")));Sun->SetLightColor(C(TEXT("SunTint")));
        Sun->SetLightSourceAngle(V(TEXT("Softness")));
    }
    if(Fill)
    {
        Fill->SetWorldRotation(FRotator(-56.,V(TEXT("Heading")),0));
        Fill->SetLightColor(C(TEXT("FillTint")));Fill->SetIntensity(V(TEXT("Fill")));
    }
    if(Haze)
    {
        Haze->SetFogDensity(V(TEXT("Fog"))); Haze->SetFogMaxOpacity(V(TEXT("Air")));
        Haze->SetFogInscatteringColor(C(TEXT("MistTint")));
    }
    if(Exposure)
    {
        Exposure->Settings.AutoExposureBias=V(TEXT("Exposure"));
        Exposure->Settings.BloomIntensity=.246f+.079f*V(TEXT("Night"));
    }
    for(const FLamp& B:Banks)
    {
        if(auto* L=B.Component.Get())
        {
            const float Value=B.Power*V(B.Tier?TEXT("Tier"):B.Stadium?TEXT("Flood"):TEXT("Night"));
            L->SetVisibility(Value>.01f); L->SetIntensity(Value);
        }
    }
    if(Dome)
    {
        for(const auto* K:{TEXT("SunDir"),TEXT("SunTint"),TEXT("Zenith"),TEXT("Horizon"),TEXT("CloudTop"),TEXT("CloudBase")})
            Dome->SetVectorParameterValue(K,C(K));
        for(const auto* K:{TEXT("Haze"),TEXT("Cloud"),TEXT("Wind"),TEXT("Dawn"),TEXT("Star")})
            Dome->SetScalarParameterValue(K,V(K));
    }
    if(Sky)
    {
        Sky->SetIntensity(V(TEXT("Ambient")));
        if(bRecapture) Sky->RecaptureSky();
    }
    if(Surface)
    {
        for(const auto* K:{TEXT("Dusk"),TEXT("Night"),TEXT("Flood"),TEXT("Wet"),TEXT("Rain"),TEXT("Frost"),TEXT("Wind")})
            Surface->SetScalarParameterValue(K,V(K));
        Surface->SetVectorParameterValue(TEXT("RoofTone"),C(TEXT("RoofTone")));
    }
}

void ARioMatchday::UpdateEffects()
{
    auto V=[this](const TCHAR* Key){return Current.Values.FindRef(FName(Key));};
    const float Night=V(TEXT("Night")), Wet=V(TEXT("Wet")), Wind=V(TEXT("Wind")), Hour=V(TEXT("Hour"));
    const float Drops=V(TEXT("Rain")), Frost=V(TEXT("Frost"));
    if(Fabric)
    {
        Fabric->SetScalarParameterValue(TEXT("Night"),Night);
        Fabric->SetScalarParameterValue(TEXT("Wind"),Wind);
        Fabric->SetScalarParameterValue(TEXT("Wet"),Wet);
    }
    if(Traffic) Traffic->SetConditions(Night,Wet,Wind,Hour);
    if(Procession){Procession->SetConditions(Night,Wet,Wind,Hour);Procession->SetRaining(Drops>.29f);}
    if(Display) Display->SetConditions(Night,Wet,Wind,Hour);
    for(auto& M:Fall)
    {
        M->SetScalarParameterValue(TEXT("Rain"),Drops);
        M->SetScalarParameterValue(TEXT("Frost"),Frost);
        M->SetScalarParameterValue(TEXT("Night"),Night);
        M->SetScalarParameterValue(TEXT("Wind"),Wind);
    }
    RainCells->SetVisibility(Drops>.025f);
    SnowCells->SetVisibility(Frost>.025f);
    int32 Index=Frost>.32f?3:Wet>.36f?2:Wind>.52f?1:0;
    int32 Finish=Wet>.38f;
    if(LastClimate!=Index || LastFinish!=Finish)
    {
        for(const auto& Part:Landscape)
        {
            if(auto* C=Part.Part.Get())
            {
                if(Part.Style<0 && Leaves.IsValidIndex(Index))C->SetMaterial(Part.Slot,Leaves[Index]);
                else if(Part.Style>=0 && WetFinishes.IsValidIndex(Part.Style+6*Finish))
                    C->SetMaterial(Part.Slot,WetFinishes[Part.Style+6*Finish]);
            }
        }
        LastClimate=Index;LastFinish=Finish;
    }
}

void ARioMatchday::SetFeaturedFixture(bool bEnabled){ bFeaturedFixture=bEnabled; }

void ARioMatchday::SetScore(int32 HomeGoals,int32 AwayGoals,bool bAnimate)
{
    if(HomeGoals<0 || AwayGoals<0 || !Surface)return;
    const bool Rise=HomeGoals+AwayGoals>ScoreA+ScoreB;
    if(ScoreA==HomeGoals && ScoreB==AwayGoals)return;
    ScoreA=HomeGoals;ScoreB=AwayGoals;
    Surface->SetScalarParameterValue(TEXT("Home"),float(FMath::Min(99,ScoreA)));
    Surface->SetScalarParameterValue(TEXT("Away"),float(FMath::Min(99,ScoreB)));
    UE_LOG(LogTemp,Display,TEXT("RIO SCORE %d-%d rise=%d animate=%d"),ScoreA,ScoreB,Rise,bAnimate);
    if(Rise && bAnimate)
    {
        CheerSpan=Cheer=5.3f;
        if(bFeaturedFixture && bCelebrateGoals) Celebrate(ERioCelebration::Goal);
    }
}

bool ARioMatchday::Celebrate(ERioCelebration Event)
{
    if(!bFireworksEnabled || !Display || !bReady)return false;
    if(Display->IsPlaying() && Cue==ERioCelebration::Trophy && Event!=ERioCelebration::Trophy)return false;
    switch(Event)
    {
        case ERioCelebration::Opening: Display->PlayOpening();break;
        case ERioCelebration::Goal: Display->PlayGoal();break;
        case ERioCelebration::Trophy: Display->PlayTrophy();break;
        default:return false;
    }
    if(!Display->IsPlaying())return false;
    Cue=Event;
    Flash=Envelope=Display->GetShowDuration();
    CheerSpan=Cheer=Event==ERioCelebration::Trophy?10.f:5.3f;
    UE_LOG(LogTemp,Display,TEXT("RIO CUE %d score=%d-%d featured=%d"),int32(Event),ScoreA,ScoreB,bFeaturedFixture);
    return true;
}

bool ARioMatchday::PresentTrophy(FName CeremonyId)
{
    if(CeremonyId.IsNone() || LastTrophy==CeremonyId)return false;
    if(!Celebrate(ERioCelebration::Trophy))return false;
    LastTrophy=CeremonyId;
    return true;
}

void ARioMatchday::StopCelebration()
{
    if(Display && Display->IsPlaying())Display->StopShow();
    Flash=Cheer=0;
    if(Surface)Surface->SetScalarParameterValue(TEXT("Cue"),0.f);
    for(auto& M:Fans)M->SetScalarParameterValue(TEXT("Cheer"),0.f);
}

void ARioMatchday::MatchEvents()
{
    if(!Match.IsValid() || !bSynced)
    {
        if(TActorIterator<AFootballMatchManager> It(GetWorld()); It)Match=*It;
        bSynced=true;
    }
    if(!Match.IsValid())return;
    auto* Manager=Match.Get();
    const bool Now=Manager->GetViewMode()==EAppViewMode::Live3DMatch && !Manager->IsTrainingSandbox();
    if(Now && !bLive)
    {
        const auto& World=Manager->GetSimWorld();
        LastTrophy=NAME_None;
        SetScore(World.HomeGoals,World.AwayGoals,false);
        const bool Fresh=World.MatchMinutes<.3 && World.HomeGoals+World.AwayGoals==0;
        if(bFeaturedFixture && Fresh)Celebrate(ERioCelebration::Opening);
        UE_LOG(LogTemp,Display,TEXT("RIO MATCH start fresh=%d min=%.2f"),Fresh,World.MatchMinutes);
    }
    if(Now)
    {
        const auto& World=Manager->GetSimWorld();
        SetScore(World.HomeGoals,World.AwayGoals,true);
    }
    else if(bLive)
    {
        if(Cue!=ERioCelebration::Trophy)StopCelebration();
        SetScore(0,0,false);
        UE_LOG(LogTemp,Display,TEXT("RIO MATCH leave"));
    }
    bLive=Now;
    // Lighting passes are owned by the actual host when streaming. The scene
    // responds locally without editing the host, its player library or the live score.
    if(!Sky && bFollowHostWeather && Host.IsValid())
    {
        const bool Night=Host->IsNight();const int32 Code=int32(Host->Weather);
        if(LastHost!=Code || bHostNight!=Night)
        {
            LastHost=Code;bHostNight=Night;
            ERioWeather Local=ERioWeather::Clear;
            switch(Host->Weather)
            {
                case EGroundWeather::Rain:Local=ERioWeather::Rain;break;
                case EGroundWeather::Wind:Local=ERioWeather::Wind;break;
                case EGroundWeather::Overcast:Local=ERioWeather::Overcast;break;
                case EGroundWeather::Snow:Local=ERioWeather::Snow;break;
                default:break;
            }
            SetConditions(Night?ERioPeriod::Night:ERioPeriod::Noon,Local,1.4f);
        }
    }
}
void ARioMatchday::Animate(float Seconds)
{
    if(Flash>0.f)
    {
        Flash=FMath::Max(0.f,Flash-Seconds);
        const float Intensity=FMath::SmoothStep(0.f,.53f,Envelope-Flash)*FMath::SmoothStep(0.f,1.62f,Flash);
        if(Surface)Surface->SetScalarParameterValue(TEXT("Cue"),Intensity);
    }
    if(Cheer>0.f)
    {
        Cheer=FMath::Max(0.f,Cheer-Seconds);
        for(auto& M:Fans)M->SetScalarParameterValue(TEXT("Cheer"),FMath::SmoothStep(0.f,.64f,CheerSpan-Cheer)*FMath::SmoothStep(0.f,1.24f,Cheer));
    }
    if(Duration<=0.f)return;
    Age+=Seconds;Refresh+=Seconds;Capture+=Seconds;
    if(Refresh<1.f/30 && Age<Duration)return;
    Refresh=0;
    const float Alpha=FMath::SmoothStep(0.f,Duration,Age);
    auto& Target=Presets[int32(Period)*6+int32(Weather)];
    for(auto& E:Target.Values)
    {
        const float From=Start.Values.FindRef(E.Key);
        Current.Values.Add(E.Key, E.Key==TEXT("Heading") ? From+Alpha*FMath::FindDeltaAngleDegrees(From,E.Value)
                                                        : FMath::Lerp(From,E.Value,Alpha));
    }
    for(auto& E:Target.Colours)Current.Colours.Add(E.Key,FMath::Lerp(Start.Colours.FindRef(E.Key),E.Value,Alpha));
    // Match the drawn solar disc to the shadow vector throughout the blend.
    auto D=FRotator(Current.Values.FindRef(TEXT("Elevation")),Current.Values.FindRef(TEXT("Heading")),0).Vector();
    Current.Colours.Add(TEXT("SunDir"),FLinearColor(D.X,D.Y,D.Z,1));
    const bool Done=Age>=Duration;
    if(Done){Current=Target;Duration=0;}
    const bool RefreshSky=Done || Capture>=1.1f;
    UpdateLights(RefreshSky);
    if(RefreshSky) Capture=0;
    UpdateEffects();
    if(Done)UE_LOG(LogTemp,Display,TEXT("RIO LIGHT settled=%d/%d"),int32(Period),int32(Weather));
}
void ARioMatchday::Tick(float Seconds)
{
    Super::Tick(Seconds);
    CSV_SCOPED_TIMING_STAT_EXCLUSIVE(RioLive);
    if(!bReady)return;
    if(!bFireworksEnabled && Display && Display->IsPlaying())StopCelebration();
    if(!bSynced || Match.IsValid() || (GFrameCounter%45)==0)MatchEvents();
    Animate(Seconds);
#if WITH_EDITOR
    if(bReel || bExplore)Review(Seconds);
#endif
}
void ARioMatchday::EndPlay(const EEndPlayReason::Type Reason)
{
    if(IsValid(Display) && Display->IsPlaying()) Display->StopShow();
    Super::EndPlay(Reason);
}
#if WITH_EDITOR
#include "Match3D/RioReview.inl"
#endif
