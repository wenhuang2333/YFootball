#include "Match3D/CampNouDirector.h"
#include "Match3D/CampNouStreet.h"
#include "Match3D/CampNouFans.h"
#include "Match3D/FootballMatchManager.h"
#include "Match3D/MatchdayAtmosphere.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"

ACampNouDirector::FEnv ACampNouDirector::MakeSky(ECNHour Time,ECNSky Sky)
{
    using C=FLinearColor;
    struct FPalette
    {
        float Elevation,Azimuth,Power,Fill,SkyLevel,Mist,Night,Warm,Flood,Bias;
        C Zenith,Horizon,Sun,Tone,FillColor;
    };
    // +X goal axis. Daylight moves from the lateral to the west stand.
    static const FPalette Data[]={
        {13.f,-78.f,4.22f,.81f,.68f,.012f,.09f,.52f,.06f,.16f,
            C(.112,.32,.688),C(1.38,1.04,.91),C(1.f,.64,.29),C(1.f,.754,.487),C(.59,.77,1.)},
        {69.f,-150.f,6.47f,.89f,.73f,.002f,0,.03f,0,.01f,
            C(.073,.317,.847),C(1.53,1.88,2.14),C(1.,.96,.9),C(1.,.961,.906),C(.69,.83,1.)},
        {35.f,132.f,5.54f,.73f,.69f,.004f,0,.19f,0,.04f,
            C(.08,.28,.705),C(1.72,1.71,1.55),C(1.,.82,.52),C(1.,.847,.69),C(.65,.8,1.)},
        {4.5f,86.f,2.37f,.63f,.72f,.010f,.49f,1.f,.67f,.29f,
            C(.039,.084,.347),C(1.22,.438,.218),C(1.,.371,.094),C(1.,.42,.167),C(.49,.59,1.)},
        {22.f,-38.f,.29f,.132f,.39f,.009f,1.,0.f,1.,.37f,
            C(.0025,.0068,.024),C(.039,.078,.168),C(.092,.162,.36),C(.37,.54,1.),C(.45,.58,.95)}
    };
    const FPalette& P=Data[FMath::Clamp(int32(Time),0,4)];
    FEnv E;
    E.SunDir=FRotator(P.Elevation,P.Azimuth,0).Vector();
    E.Night=P.Night;E.Warm=P.Warm;E.Flood=P.Flood;E.Bias=P.Bias;
    E.Wind=.105f;
    switch(Sky)
    {
        case ECNSky::Cloudy:E.Cloud=.84f;E.Wind=.23f;break;
        case ECNSky::Wind:E.Cloud=.38f;E.Wind=1.f;break;
        case ECNSky::Rain:E.Cloud=1.f;E.Wind=.62f;E.Rain=1;E.Wet=1;E.Storm=1;break;
        case ECNSky::AfterRain:E.Cloud=.39f;E.Wet=.91f;E.Wind=.16f;break;
        case ECNSky::Snow:E.Cloud=.94f;E.Wind=.28f;E.Snow=1;E.Pack=.83f;E.Wet=.22f;E.Storm=.48f;break;
        default:break;
    }
    float Veil=FMath::SmoothStep(.08f,1.f,E.Cloud);
    float Day=1.f-E.Night;
    E.Lux=P.Power*(1-.92f*Veil);
    E.Fill=P.Fill+Veil*Day*(1.06f-.43f*E.Storm);
    E.Sky=P.SkyLevel*(1-.16f*E.Cloud);
    E.Mist=P.Mist+.018f*Veil+.042f*E.Rain+.037f*E.Snow;
    E.Zenith=FMath::Lerp(P.Zenith,C(.41,.55,.74)*(.05f+.95f*Day),Veil*.95f);
    E.Horizon=FMath::Lerp(P.Horizon,C(1.14,1.28,1.44)*(.07f+.93f*Day)*(1.f-E.Storm*.4f),Veil*.92f);
    E.Solar=P.Sun;
    E.Tone=FMath::Lerp(P.Tone,C(.83,.89,1.),Veil*Day);
    E.FillTint=FMath::Lerp(P.FillColor,C(.81,.91,1.),Veil*Day);
    E.Fog=E.Horizon*(.49f-.11f*E.Warm);
    E.Flood=FMath::Max(E.Flood,.17f*Veil+.13f*E.Rain);
    return E;
}

ACampNouDirector::FEnv ACampNouDirector::Blend(const FEnv& A,const FEnv& B,float T)
{
    FEnv E;
#define BCN_BLEND(Field) E.Field=FMath::Lerp(A.Field,B.Field,T)
    BCN_BLEND(Zenith);BCN_BLEND(Horizon);BCN_BLEND(Solar);BCN_BLEND(Tone);BCN_BLEND(FillTint);BCN_BLEND(Fog);
    BCN_BLEND(Lux);BCN_BLEND(Fill);BCN_BLEND(Sky);BCN_BLEND(Mist);BCN_BLEND(Night);BCN_BLEND(Cloud);
    BCN_BLEND(Warm);BCN_BLEND(Storm);BCN_BLEND(Rain);BCN_BLEND(Wind);BCN_BLEND(Wet);BCN_BLEND(Snow);
    BCN_BLEND(Pack);BCN_BLEND(Flood);BCN_BLEND(Bias);
#undef BCN_BLEND
    E.SunDir=FMath::Lerp(A.SunDir,B.SunDir,double(T)).GetSafeNormal();
    return E;
}

void ACampNouDirector::Discover()
{
    if(bReady)return;
    TMap<UMaterialInterface*,UMaterialInstanceDynamic*> Shared;
    for(TActorIterator<AActor> It(GetWorld());It;++It)
    {
        AActor* A=*It;
        if(A->IsA<AFootballMatchManager>()) Match=Cast<AFootballMatchManager>(A);
        if(A->IsA<AMatchdayAtmosphere>()) HostWeather=Cast<AMatchdayAtmosphere>(A);
        const bool HostRig=bSharedHost && A->GetLevel()==GetWorld()->PersistentLevel &&
            (A->ActorHasTag(TEXT("CNL_Sun")) || A->ActorHasTag(TEXT("CNL_Fill")) ||
             A->ActorHasTag(TEXT("CNL_Haze")) || A->ActorHasTag(TEXT("CNL_SkyLight")) ||
             A->ActorHasTag(TEXT("CNL_Grade")) || A->ActorHasTag(TEXT("CNL_Dome")));
        if(A->GetLevel()!=GetLevel()&&!HostRig)continue;
        if(A->IsA<ACampNouStreet>()) Street=Cast<ACampNouStreet>(A);
        if(A->IsA<ACampNouFans>()) Fans=Cast<ACampNouFans>(A);
        if(A->IsA<ACampNouFireworks>()) Show=Cast<ACampNouFireworks>(A);
        if(A->ActorHasTag(TEXT("CNL_Sun")))SunLight=A->FindComponentByClass<UDirectionalLightComponent>();
        if(A->ActorHasTag(TEXT("CNL_Fill")))FillLight=A->FindComponentByClass<UDirectionalLightComponent>();
        if(A->ActorHasTag(TEXT("CNL_Haze")))FogLayer=A->FindComponentByClass<UExponentialHeightFogComponent>();
        if(A->ActorHasTag(TEXT("CNL_SkyLight")))SkyLight=A->FindComponentByClass<USkyLightComponent>();
        if(A->ActorHasTag(TEXT("CNL_Grade")))Grade=Cast<APostProcessVolume>(A);
        if(A->ActorHasTag(TEXT("CNL_Dome")))
        {
            if(auto* C=A->FindComponentByClass<UStaticMeshComponent>())Dome=C->CreateDynamicMaterialInstance(0);
        }
        if(A->ActorHasTag(TEXT("CNL_Lamp")))
        {
            if(auto* L=A->FindComponentByClass<ULightComponent>())
            {
                FFixture F;
                F.Value=L->Intensity;
                F.Light=L;
                F.bMatch=A->ActorHasTag(TEXT("CNL_Flood"));
                F.bIndoor=A->ActorHasTag(TEXT("CNL_Indoor"));
                F.bSeats=A->ActorHasTag(TEXT("CNL_Stands"));
                F.bCounter=A->ActorHasTag(TEXT("CNL_Counter"));
                Fixtures.Add(F);
            }
        }
        const bool IsTree=A->ActorHasTag(TEXT("CNL_Foliage"));
        if(!IsTree && !A->ActorHasTag(TEXT("CNL_Surfaces")))continue;
        TInlineComponentArray<UStaticMeshComponent*> Components(A);
        for(auto* C:Components)for(int32 I=0;I<C->GetNumMaterials();++I)
        {
            auto* M=C->GetMaterial(I);
            if(!M || (!IsTree && !M->GetName().StartsWith(TEXT("MI_CNL_"))))continue;
            auto*& Dynamic=Shared.FindOrAdd(M);
            if(!Dynamic)
            {
                Dynamic=UMaterialInstanceDynamic::Create(M,this);
                if(IsTree)Civic.Add(Dynamic);
                else
                {
                    Surfaces.Add(Dynamic);
                    const FVector Base=GetActorLocation();
                    Dynamic->SetVectorParameterValue(TEXT("GroundOrigin"),FLinearColor(Base.X,Base.Y,Base.Z,1.f));
                    if(M->GetName().StartsWith(TEXT("MI_CNL_strip_"))||M->GetName().StartsWith(TEXT("MI_CNL_CNL_Neon")))
                        Ribbons.Add(Dynamic);
                }
            }
            C->SetMaterial(I,Dynamic);
        }
    }
    UE_LOG(LogTemp,Display,TEXT("CNLive vegetation=%d facadeAndRibbonMIDs=%d"),Civic.Num(),Ribbons.Num());
    FindViews();
    bReady=true;
    UE_LOG(LogTemp,Display,TEXT("CNLive ready site=%d shared=%d dome=%d sun=%d lamps=%d surfaces=%d street=%d fans=%d show=%d views=%d"),
        bAcademy,bSharedHost,!!Dome,SunLight.IsValid(),Fixtures.Num(),Surfaces.Num(),Street.IsValid(),Fans.IsValid(),Show.IsValid(),Views.Num());
}

void ACampNouDirector::RenderEnvironment()
{
    const FEnv& E=State;
    float Night=E.Night;
    float Lit=FMath::Clamp(Night*1.37f+E.Rain*.22f+E.Snow*.14f,0.f,1.f);
    if(SunLight.IsValid())
    {
        SunLight->SetWorldRotation((-E.SunDir).Rotation());
        SunLight->SetIntensity(E.Lux);SunLight->SetLightColor(E.Tone);
        SunLight->SetLightSourceAngle(.64f+4.1f*E.Cloud+.51f*E.Warm);
    }
    if(FillLight.IsValid())
    {
        FillLight->SetWorldRotation(FRotator(-47.,E.SunDir.Rotation().Yaw,0));
        FillLight->SetIntensity(E.Fill);FillLight->SetLightColor(E.FillTint);
    }
    if(SkyLight.IsValid())SkyLight->SetIntensity(E.Sky);
    if(Grade.IsValid())
    {
        Grade->Settings.AutoExposureBias=E.Bias;
        Grade->Settings.BloomIntensity=.23f+.37f*E.Night;
    }
    if(FogLayer.IsValid())
    {
        FogLayer->SetFogDensity(E.Mist);
        FogLayer->SetFogInscatteringColor(E.Fog);
        FogLayer->SetStartDistance(650.+E.Rain*150.);
    }
    if(Dome)
    {
        Dome->SetVectorParameterValue(TEXT("Zenith"),E.Zenith);
        Dome->SetVectorParameterValue(TEXT("Horizon"),E.Horizon);
        Dome->SetVectorParameterValue(TEXT("SunVec"),FLinearColor(E.SunDir.X,E.SunDir.Y,E.SunDir.Z,1));
        Dome->SetVectorParameterValue(TEXT("Solar"),E.Solar);
        Dome->SetVectorParameterValue(TEXT("Vars"),FLinearColor(E.Night,E.Cloud,E.Warm,1));
        Dome->SetScalarParameterValue(TEXT("Storm"),E.Storm);
    }
    for(const FFixture& F:Fixtures)
    {
        if(auto* L=F.Light.Get())
        {
            float Weight=F.bMatch?E.Flood:F.bIndoor?.13f+.87f*Lit:Lit;
            if(F.bSeats)Weight=.41f+.59f*E.Flood;
            if(F.bCounter)Weight=.48f+.41f*Lit;
            if(Weight<.025f) Weight=0.f;
            L->SetVisibility(Weight>0.f);
            L->SetIntensity(F.Value*Weight);
        }
    }
    for(UMaterialInstanceDynamic* M:Surfaces)
    {
        M->SetVectorParameterValue(TEXT("WeatherMix"),FLinearColor(E.Wet,E.Pack,Night,1));
        M->SetVectorParameterValue(TEXT("Breeze"),FLinearColor(E.Wind,E.Rain,E.Flood,1));
    }
    for(UMaterialInstanceDynamic* M:Civic)
    {
        M->SetScalarParameterValue(TEXT("Wind"),E.Wind);
        M->SetScalarParameterValue(TEXT("Rain"),E.Wet);
        M->SetScalarParameterValue(TEXT("Snow"),E.Pack);
    }
    if(Street.IsValid())Street->ApplyConditions(Night,E.Rain,E.Snow,E.Wind,E.Wet);
    if(Fans.IsValid())Fans->ApplyConditions(Night,E.Rain,E.Snow,E.Wind);
    if(Show.IsValid())Show->ApplyConditions(Night,E.Rain,E.Snow,E.Wind);
}
