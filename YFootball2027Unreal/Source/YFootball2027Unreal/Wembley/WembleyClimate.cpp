#include "WembleyClimate.h"
#include "WembleyLife.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Engine/Level.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/RectLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace WembleySkyMath
{
    FLinearColor Mix(FLinearColor A,FLinearColor B,float T) {return A+(B-A)*T;}
    float Blend(float A,float B,float T){return A+(B-A)*T;}
    FVector Dir(double Azimuth,double Elevation)
    {
        return FRotator(Elevation,Azimuth,0).Vector();
    }
    struct FDay
    {
        float Az,El,Sun,Fill,Sky,Fog,Exposure,Night,Activity;
        FLinearColor Warm, Low, Top;
    };
    // Angles are world-space azimuths, east is +X and south +Y. The fifth light is moonlight.
    const FDay Days[]={
        {24,11,3.72,.77,1.23,.008f,.04,.11,.54,{1,.59,.39},{2.05,1.37,1.04},{.16,.36,.81}},
        {89,58,5.72,1.14,1.44,.0028f,.02,0,.78,{1,.92,.814},{1.32,1.64,1.98},{.09,.32,.83}},
        {147,29,5.18,.94,1.28,.0042f,-.045,0,.93,{1,.76,.57},{1.78,1.61,1.44},{.087,.257,.60}},
        {176,2.3,1.64,.48,.93,.0065f,-.01,.63,1.,{1,.37,.145},{1.30,.527,.311},{.045,.095,.264}},
        {42,31,.22,.137,.68,.0064f,.16,1,.9,{.46,.65,1},{.061,.098,.175},{.006,.016,.061}}
    };
}

FWembleyClimate::FLook FWembleyClimate::Look(int32 Period,int32 Weather) const
{
    using namespace WembleySkyMath;
    FLook L;
    const FDay& D=Days[FMath::Clamp(Period,0,4)];
    const float CloudTable[]={.215f,.89f,.48f,.995f,.974f};
    const float WindTable[]={.115f,.224f,1.f,.61f,.405f};
    const float Clouds=CloudTable[Weather], Wind=WindTable[Weather];
    const float Rain=Weather==3?1.f:0.f, Snow=Weather==4?1.f:0.f;
    const float Cover=FMath::SmoothStep(.38f,1.f,Clouds);
    const float Night=D.Night;
    L.Lunar=Period==4?1.f:0.f;
    L.ToSun=Period==4?Dir(176.,-9.):Dir(D.Az,D.El);
    L.Fields=FLinearColor(Night,.93*Rain+.165*Snow,Snow);
    L.State=FLinearColor(Wind,Clouds,Rain);
    L.Scene=float(Period);
    L.Crowd=D.Activity*(1.f-.13f*Rain-.096f*Snow);
    L.Sun=Mix(D.Warm,FLinearColor(.726,.86,1),Cover);
    L.Direct=D.Sun*(1.f-Cover*(.72f-.06f*Snow+.065f*Rain));
    L.Fill=D.Fill*(1.f+.16f*Cover);
    L.Sky=D.Sky*(1.f+.02f*Cover);
    L.Fog=D.Fog+.0052f*Cover+.011f*Rain+.025f*Snow;
    L.Exposure=D.Exposure-.13f*Snow;
    L.Horizon=Mix(D.Low,FLinearColor(.91,1.055,1.19)*((1-.90f*Night)*(1.f-.32f*Rain+.34f*Snow)),Cover);
    L.Zenith=Mix(D.Top,FLinearColor(.34,.43,.55)*((1-.95f*Night)*(1.f-.33f*Rain+.22f*Snow)),Cover);
    L.Haze=L.Horizon*(.42f+.10f*Night);
    return L;
}

void FWembleyClimate::Init(AWembleyLife& Site,FWembleyFrame& F)
{
    Owner=&Site;
    if(Site.Sun) Key=Site.Sun->FindComponentByClass<UDirectionalLightComponent>();
    if(Site.Bounce) Fill=Site.Bounce->FindComponentByClass<UDirectionalLightComponent>();
    if(Site.Sky) Sky=Site.Sky->FindComponentByClass<USkyLightComponent>();
    if(Site.Haze) Haze=Site.Haze->FindComponentByClass<UExponentialHeightFogComponent>();
    if(Site.Dome)Dome=Site.Dome->GetStaticMeshComponent()->CreateDynamicMaterialInstance(0);
    TMap<UMaterialInterface*,UMaterialInstanceDynamic*> LiveSurfaces;
    for(AActor* Actor:Site.GetLevel()->Actors)
    {
        auto* Part=Cast<AStaticMeshActor>(Actor);
        if(!Part || Part==Site.Dome.Get())continue;
        auto* C=Part->GetStaticMeshComponent();
        if(!C || !C->GetStaticMesh())continue;
        const auto& Slots=C->GetStaticMesh()->GetStaticMaterials();
        for(int32 I=0;I<Slots.Num();++I)
        {
            if(Slots[I].MaterialSlotName==TEXT("Civic_Sprays")){ Trees.Add({C,I});continue; }
            auto* M=C->GetMaterial(I);
            if(!M || !M->GetName().StartsWith(TEXT("MI_WML_")))continue;
            auto*& D=LiveSurfaces.FindOrAdd(M);
            if(!D)
            {
                D=UMaterialInstanceDynamic::Create(M,&Site);
                Surfaces.Add(D);
                const FString N=M->GetName();
                if(N.Contains(TEXT("WArch")) || N.Contains(TEXT("WRing")) || N.Contains(TEXT("Live_Show")) ||
                   N.Contains(TEXT("BlueLamp")) || N.Contains(TEXT("WLamps")))Accents.Add(D);
            }
            C->SetMaterial(I,D);
        }
    }
    Illuminate(Site);
    const int32 Points=Site.InteriorPoints.Num();
    if(Points!=Site.InteriorProfiles.Num() || Points!=Site.InteriorDay.Num())
    {
        UE_LOG(LogTemp,Error,TEXT("WEM LIVE missing room light profiles"));
    }
    else
    {
        // Use a small fixed group. All emitting meshes remain in their world locations.
        for(int32 I=0;I<FMath::Min(16,Points);++I)
        {
            auto* L=NewObject<USpotLightComponent>(&Site,NAME_None,RF_Transient);
            L->SetupAttachment(Site.GetRootComponent());
            L->SetMobility(EComponentMobility::Movable);
            L->SetCastShadows(false);
            L->SetRelativeRotation(FRotator(-90.,0.,0.));
            L->SetUseTemperature(true);
            L->SetIntensityUnits(ELightUnits::Lumens);
            L->SetInnerConeAngle(34.f);
            L->SetOuterConeAngle(70.f);
            L->SetSourceRadius(14.f);
            L->SetSoftSourceRadius(26.f);
            L->SetIntensity(0.f);
            L->SetVisibility(false);
            L->RegisterComponent();
            LocalPool.AddDefaulted_GetRef().Light=L;
        }
    }
    UE_LOG(LogTemp,Display,TEXT("WEM INTERIOR fixtures=%d pool=%d"),Points,LocalPool.Num());
    Precipitation(Site);
    Change(F,0);
    UE_LOG(LogTemp,Display,TEXT("WEM CLIMATE surfaces=%d accents=%d trees=%d lamps=%d precipitation=%d sky=%d"),
        Surfaces.Num(),Accents.Num(),Trees.Num(),Lamps.Num(),Water.Num(),Dome.IsValid());
}

void FWembleyClimate::Change(FWembleyFrame& F,float Seconds)
{
    Start=Current;
    Target=Look(F.Period,F.Weather);
    // The sun remains in the same part of the sky as it crosses the horizon.
    // The moon has its own position. Never sweep a bright disc between them.
    if(Target.Lunar==1.f) Target.ToSun=WembleySkyMath::Dir(Start.ToSun.Rotation().Yaw,-9.);
    if(Start.Lunar==1.f) Start.ToSun=WembleySkyMath::Dir(Target.ToSun.Rotation().Yaw,-9.);
    Blend=0;Duration=Seconds;
    if(Duration<=0)
    {
        Current=Target;
        Apply(F);
    }
}

void FWembleyClimate::Apply(FWembleyFrame& F)
{
    const FLook& L=Current;
    F.Night=L.Fields.R; F.Wet=L.Fields.G; F.Snow=L.Fields.B;
    F.Wind=L.State.R; F.Clouds=L.State.G; F.Rain=L.State.B; F.Crowd=L.Crowd;
    const auto& Moon=WembleySkyMath::Days[4];
    const FVector MoonRay=WembleySkyMath::Dir(Moon.Az,Moon.El);
    const bool bUseMoon=L.Lunar>=.5f;
    const float Sunset=(1.f-FMath::SmoothStep(.06f,.5f,L.Lunar))*FMath::SmoothStep(-.014f,.028f,float(L.ToSun.Z));
    const float Moonrise=FMath::SmoothStep(.5f,1.f,L.Lunar);
    F.SolarAltitude=float(L.ToSun.Rotation().Pitch);
    F.DayWeight=Sunset;
    F.MoonWeight=Moonrise;
    if(Key.IsValid())
    {
        Key->SetWorldRotation((-(bUseMoon?MoonRay:L.ToSun)).Rotation());
        Key->SetLightColor(bUseMoon?WembleySkyMath::Mix(Moon.Warm,L.Sun,L.Lunar):L.Sun);
        Key->SetIntensity(bUseMoon?FMath::Min(Moon.Sun,L.Direct)*Moonrise:L.Direct*Sunset);
        Key->SetLightSourceAngle(.58f+F.Clouds*F.Clouds*4.8f);
    }
    if(Fill.IsValid())
    {
        const FVector FillAim=FMath::Lerp(L.ToSun,MoonRay,double(L.Lunar));
        Fill->SetWorldRotation(FRotator(-41.,FillAim.Rotation().Yaw,0));
        Fill->SetIntensity(L.Fill);
        Fill->SetLightColor(FLinearColor(.53,.694,.98));
    }
    if(Sky.IsValid()) Sky->SetIntensity(L.Sky);
    if(Haze.IsValid())
    {
        Haze->SetFogInscatteringColor(L.Haze);
        Haze->SetFogDensity(L.Fog);
        Haze->SetStartDistance(1550);
        Haze->SetFogHeightFalloff(.24f);
        Haze->SetFogMaxOpacity(.89f);
    }
    if(Owner.IsValid() && Owner->Grade)
    {
        auto& PP=Owner->Grade->Settings;
        PP.bOverride_AutoExposureBias=true;
        PP.AutoExposureBias=L.Exposure;
        PP.bOverride_BloomIntensity=true;
        PP.BloomIntensity=.225f+.22f*F.Night;
        PP.bOverride_VignetteIntensity=true;
        PP.VignetteIntensity=.21f;
        PP.bOverride_LensFlareIntensity=true;
        PP.LensFlareIntensity=.052f;
        PP.bOverride_MotionBlurAmount=true;
        PP.MotionBlurAmount=.2f;
    }
    if(Dome.IsValid())
    {
        Dome->SetVectorParameterValue(TEXT("SunRay"),FLinearColor(L.ToSun.X,L.ToSun.Y,L.ToSun.Z));
        Dome->SetVectorParameterValue(TEXT("MoonRay"),FLinearColor(MoonRay.X,MoonRay.Y,MoonRay.Z));
        Dome->SetScalarParameterValue(TEXT("Lunar"),L.Lunar);
        Dome->SetVectorParameterValue(TEXT("Horizon"),L.Horizon);
        Dome->SetVectorParameterValue(TEXT("Zenith"),L.Zenith);
        Dome->SetVectorParameterValue(TEXT("Solar"),L.Sun);
        Dome->SetVectorParameterValue(TEXT("Season"),L.Fields);
        Dome->SetVectorParameterValue(TEXT("Weather"),L.State);
        Dome->SetScalarParameterValue(TEXT("Period"),L.Scene);
    }
    for(const auto& M:Surfaces)if(M.IsValid())
    {
        M->SetVectorParameterValue(TEXT("Season"),L.Fields);
        M->SetVectorParameterValue(TEXT("Weather"),L.State);
        M->SetScalarParameterValue(TEXT("Period"),L.Scene);
        M->SetVectorParameterValue(TEXT("Horizon"),L.Horizon);
    }
    for(const auto& M:Drops)if(M.IsValid())
    {
        M->SetVectorParameterValue(TEXT("Season"),L.Fields);
        M->SetVectorParameterValue(TEXT("Weather"),L.State);
    }
    const int32 Choice=F.Snow>.42f?3:F.Rain>.46f?2:F.Wind>.70f?1:0;
    if(LeafType!=Choice && Owner.IsValid())
    {
        LeafType=Choice;
        const TCHAR* Names[]={TEXT("LeafClear"),TEXT("LeafWind"),TEXT("LeafRain"),TEXT("LeafSnow")};
        if(auto* Leaves=Owner->Material(Names[LeafType]))
            for(const FLeaf& Tree:Trees)if(Tree.Component.IsValid())Tree.Component->SetMaterial(Tree.Index,Leaves);
    }
    const float Dusk=FMath::SmoothStep(.08f,.68f,F.Night+F.Rain*.25f+F.Snow*.14f);
    for(const FLamp& Entry:Lamps)
    {
        if(auto* Light=Entry.Lamp.Get())
        {
            const float I=Entry.Brightness*FMath::Lerp(Entry.DayRatio,1.f,Dusk);
            Light->SetVisibility(I>.01f);Light->SetIntensity(I);
        }
    }
}

void FWembleyClimate::RoomLights(const FWembleyFrame& F)
{
    if(!Owner.IsValid() || LocalPool.IsEmpty())return;
    const AWembleyLife& Site=*Owner.Get();
    const float Dusk=FMath::SmoothStep(.08f,.79f,F.Night+.24f*F.Rain+.115f*F.Clouds);
    const double Travel=FVector::DistSquared(F.Eye,LastSample);
    const bool Cut=Travel>FMath::Square(1140.);
    const bool NewSet=Travel>FMath::Square(38.);
    if(NewSet)
    {
        LastSample=F.Eye;
        VisibleRooms.Reset();
        // Reject other storeys first. Near a doorway a small overlap remains
        // so the floor and the first bays are lit when crossing the threshold.
        for(int32 J=0;J<Site.InteriorPoints.Num();++J)
        {
            const FVector V=Site.InteriorPoints[J]-F.Eye;
            if(V.Z < -150. || V.Z > Site.InteriorProfiles[J].Y*100.+125.)continue;
            if(V.SizeSquared()<FMath::Square(3150.))VisibleRooms.Add(J);
        }
        auto Score=[&](int32 Id)
        {
            const FVector V=Site.InteriorPoints[Id]-F.Eye;
            const double Weight=LocalPool.ContainsByPredicate([Id](const FLocalFixture& S){return S.Index==Id;})?.90:1.;
            return (V.SizeSquared()+7.*V.Z*V.Z)*Weight;
        };
        VisibleRooms.Sort([&](int32 A,int32 B){return Score(A)<Score(B);});
        VisibleRooms.SetNum(FMath::Min(VisibleRooms.Num(),LocalPool.Num()),EAllowShrinking::No);
    }
    for(FLocalFixture& Slot:LocalPool)
    {
        auto* L=Slot.Light.Get();
        if(!L)continue;
        if(Slot.Index!=INDEX_NONE && !VisibleRooms.Contains(Slot.Index))
        {
            Slot.Strength=Cut?0.f:FMath::Max(0.f,Slot.Strength-F.Dt*7.f);
            if(Slot.Strength>0.f)
            {
                L->SetIntensity(Slot.Strength*float(Site.InteriorProfiles[Slot.Index].X));
                continue;
            }
            L->SetVisibility(false);
            Slot.Index=INDEX_NONE;
        }
        if(Slot.Index==INDEX_NONE)
        {
            for(int32 J:VisibleRooms)
            {
                if(LocalPool.ContainsByPredicate([J](const FLocalFixture& S){return S.Index==J;}))continue;
                Slot.Index=J;
                const FVector Params=Site.InteriorProfiles[J];
                L->SetWorldLocation(Site.InteriorPoints[J]);
                L->SetAttenuationRadius(float(Params.Y*100.));
                L->SetTemperature(float(Params.Z));
                L->SetVisibility(true);
                break;
            }
        }
        if(Slot.Index==INDEX_NONE)continue;
        const float Day=FMath::Clamp(Site.InteriorDay[Slot.Index],0.f,1.f);
        const float Range=float(FVector::Dist(F.Eye,Site.InteriorPoints[Slot.Index]));
        const float RoomGain=(1.f-FMath::SmoothStep(1830.f,3150.f,Range))*FMath::Lerp(Day,1.f,Dusk);
        if(Slot.Strength==RoomGain && !NewSet && Dusk==LastDusk)continue;
        Slot.Strength=Cut?RoomGain:FMath::FInterpConstantTo(Slot.Strength,RoomGain,F.Dt,5.f);
        L->SetIntensity(Slot.Strength*float(Site.InteriorProfiles[Slot.Index].X));
    }
    LastDusk=Dusk;
}

void FWembleyClimate::Update(FWembleyFrame& F,float Celebration,int32 Cue)
{
    if(Duration>0)
    {
        Blend+=F.Dt;
        const float T=FMath::SmoothStep(0.f,Duration,Blend);
        auto& A=Start; auto& B=Target; auto& C=Current;
        using WembleySkyMath::Mix;
        C.Sun=Mix(A.Sun,B.Sun,T);C.Haze=Mix(A.Haze,B.Haze,T);
        C.Horizon=Mix(A.Horizon,B.Horizon,T);C.Zenith=Mix(A.Zenith,B.Zenith,T);
        C.Fields=Mix(A.Fields,B.Fields,T);C.State=Mix(A.State,B.State,T);
        C.ToSun=FMath::Lerp(A.ToSun,B.ToSun,double(T)).GetSafeNormal();
        C.Lunar=FMath::Lerp(A.Lunar,B.Lunar,T);
        C.Direct=FMath::Lerp(A.Direct,B.Direct,T);C.Fill=FMath::Lerp(A.Fill,B.Fill,T);
        C.Sky=FMath::Lerp(A.Sky,B.Sky,T);C.Fog=FMath::Lerp(A.Fog,B.Fog,T);
        C.Exposure=FMath::Lerp(A.Exposure,B.Exposure,T);
        C.Scene=FMath::Lerp(A.Scene,B.Scene,T);
        C.Crowd=FMath::Lerp(A.Crowd,B.Crowd,T);
        if(Blend>=Duration){Current=Target;Duration=0;}
        Apply(F);
    }
    // Integrate velocity, so a late gust never repositions the entire sky.
    CloudTravel+=F.Dt*(.00021+.00074*F.Wind);
    DropTravel+=F.Dt*(23.+142.*F.Wind);
    if(Dome.IsValid())Dome->SetScalarParameterValue(TEXT("CloudDistance"),float(CloudTravel));
    RoomLights(F);
    if(Celebration>0 || LastFlash!=Celebration)
    {
        LastFlash=Celebration;
        for(const auto& M:Accents)if(M.IsValid())
            M->SetVectorParameterValue(TEXT("Celebration"),FLinearColor(Celebration,float(Cue),F.Time));
    }
    for(int32 I=0;I<Water.Num();++I)
    {
        auto* C=Water[I].Get(); if(!C)continue;
        const bool Rain=I%2==0;
        bool Visible=(Rain?F.Rain:F.Snow)>.001f;
#if !UE_BUILD_SHIPPING
        // Paired diagnosis. Keep identical skies, timing, surface state and simulation.
        static const bool bNoPrecip=FParse::Param(FCommandLine::Get(),TEXT("WemNoPrecip"));
        Visible=Visible && !bNoPrecip;
#endif
        if(C->IsVisible()!=Visible)C->SetVisibility(Visible);
        if(Visible)
        {
            // The material wraps in absolute world space. Motion of the sampling volume
            // does not attach individual drops to the eye.
            const double Span=I<2?2600.:5200.;
            const FVector P=F.Eye.GridSnap(75.)-FVector(0,0,I<2?540.:1150.);
            C->SetWorldLocation(P);
            if(Drops.IsValidIndex(I) && Drops[I].IsValid())
            {
                Drops[I]->SetVectorParameterValue(TEXT("Origin"),FLinearColor(P.X/Span,P.Y/Span,P.Z/Span));
                Drops[I]->SetScalarParameterValue(TEXT("DriftDistance"),float(DropTravel));
            }
        }
    }
}

void FWembleyClimate::Precipitation(AWembleyLife& Site)
{
    for(int32 I=0;I<4;++I)
    {
        auto* C=NewObject<UStaticMeshComponent>(&Site,NAME_None,RF_Transient);
        const FString Type=I%2==0?TEXT("Rain"):TEXT("Snow");
        C->SetupAttachment(Site.GetRootComponent());
        C->SetMobility(EComponentMobility::Movable);
        C->SetCanEverAffectNavigation(false);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetGenerateOverlapEvents(false);
        C->SetCastShadow(false);
        C->SetVisibleInRayTracing(false);
        C->bAffectDistanceFieldLighting=false;
        C->SetStaticMesh(Site.Mesh(Type+TEXT("Field")));
        C->SetRelativeScale3D(FVector(I<2?1.:2.));
        C->SetBoundsScale(2.2f);
        C->SetVisibility(false);
        C->SetMaterial(0,Site.Material(Type+TEXT("Motion")));
        C->RegisterComponent();
        auto* MID=C->CreateDynamicMaterialInstance(0);
        MID->SetScalarParameterValue(TEXT("Span"),I<2?2600.f:5200.f);
        Drops.Add(MID);Water.Add(C);
    }
}

void FWembleyClimate::Illuminate(AWembleyLife& Site)
{
    const FLinearColor Sodium(1,.581,.293), Warm(1,.72,.43), Daylight(.83,.91,1), Cyan(.36,.72,1);
    // A handful of broad overlapping emitters for play, narrow pools for the public realm.
    auto Configure=[&](ULocalLightComponent* L,FVector Point,FVector At,FLinearColor Color,
                       float Candela,float Radius,float Day,float Cull)
    {
        L->SetupAttachment(Site.GetRootComponent());
        L->SetMobility(EComponentMobility::Movable);
        L->SetCastShadows(false);
        L->SetRelativeLocation(Point*100.);
        L->SetRelativeRotation((At-Point).Rotation());
        L->SetIntensityUnits(ELightUnits::Candelas);
        L->SetIntensity(Candela*Day);
        L->SetAttenuationRadius(Radius*100.f);
        L->SetLightColor(Color);
        L->SetMaxDrawDistance(Cull*100.f);
        L->SetMaxDistanceFadeRange(Cull*21.f);
        L->SetVisibility(Day>0);
        L->RegisterComponent();
        Lamps.Add({L,Candela,Day});
    };
    auto Beam=[&](FVector Point,FVector At,FLinearColor Color,float I,float Radius,float Cone,float Day=0,float Cull=148)
    {
        auto* L=NewObject<USpotLightComponent>(&Site,NAME_None,RF_Transient);
        L->SetInnerConeAngle(Cone*.42f); L->SetOuterConeAngle(Cone);
        L->SetSourceRadius(Radius*1.32f);
        Configure(L,Point,At,Color,I,Radius,Day,Cull);
    };
    auto Strip=[&](FVector Point,FVector At,FLinearColor Color,float I,float Radius,float Width,float Height,float Day=0,float Cull=0)
    {
        auto* L=NewObject<URectLightComponent>(&Site,NAME_None,RF_Transient);
        L->SetSourceWidth(Width*100.f);L->SetSourceHeight(Height*100.f);
        Configure(L,Point,At,Color,I,Radius,Day,Cull);
    };
    for(const FVector& V:Site.RoadLights)
    {
        FVector P=V*.01;
        if(P.Z<1.7)continue; // entrance bollards have individual, low-output fittings
        P.Z-=.13;
        Beam(P,FVector(P.X,P.Y,0),Warm,112,17,63,0,137);
    }
    for(int32 S:{-1,1})
    {
        if(!Site.bPark)
        {
            for(int J=0;J<24;++J)
            {
                const double Y=-202.-28.*J;
                Beam({S*15.73,Y,12.65},{S*10.,Y,0},Warm,376,27,55,0,230);
            }
            for(int J=0;J<4;++J)
            {
                const double Y=-229.-12.8*J;
                Strip({S*34.44,Y,3.06},{S*31.,Y,.32},Sodium,39,7.5,7.4,.64,.16,85);
            }
            for(int J=0;J<7;++J)
            {
                const double X=S*(3.25+J*6.);
                Beam({X,-128,15.1},{X,-130,8},Warm,112,14,59,.18,185);
            }
            // Edge of the north glazing and the warm entrance hall.
            Strip({S*25.,-126.,20.1},{S*25.,-121.,28.},Daylight,254,23,35,1.5,0,350);
            // Main playing area. Broad rectangular emitters soften player shadows.
            Strip({0,S*30.,40.2},{0,S*5.,0},Daylight,6700,85,94,16,.014);
            for(double X:{-59.,59.})
                Strip({X,S*26.,42.},{X*.66,S*11.,0},Daylight,3190,69,29,7,.022);
            Strip({S*83.,0.,43.},{S*85.,0.,12.},Daylight,1450,65,62,8,.03);
            for(double X:{-45.,0.,45.})
                Strip({X,S*45.,39.},{X,S*76.,24.},FLinearColor(.72,.74,1),1210,68,37,5,.07);
        }
        else
        {
            // Five evening training grounds. Narrow cutoffs keep the fabric roof in shade.
            for(const FVector& P:Site.LitPitches)
            {
                const FVector O=P*.01;
                for(int32 End:{-1,1})
                {
                    const FVector M=O+FVector(End*(O.X==0?46.:47.),S*39.,O.X==0?17.1:15.2);
                    Beam(M,O+FVector(18*End,9*S,0),Daylight,4370,79,55,0,485);
                }
            }
            Strip({S*28.,-94.,21.6},{S*28.,-94.,0},Daylight,1080,39,31,41,.24,135);
            Strip({-459.8,-107.+S*2.45,4.12},{-461.,-107.+S*2.45,.15},Warm,48,8.7,3.4,.9,.18,96);
            Strip({-418.,-107.+S*2.5,3.22},{-415.,-107.+S*2.5,0},Warm,42,9,3.1,.7,.12,99);
            for(int I=0;I<7;I+=2)
            {
                const double X=-494.-6.*I;
                Beam({X,-107.+S*6.,.814},{X,-107.+S*5.,0},Warm,2.5,3.6,60,.03,56);
            }
            for(double X:{-146.,-126.,-106.})
                Beam({X+S*4.,-77.,7.2},{X+S*4.,-73.,0},Warm,123,17,51,.06,131);
        }
    }
    if(!Site.bPark)
    {
        for(double Y:{-52.,-59.,-66.,-73.})
            Strip({0,Y,2.74},{0,Y,0},Daylight,13,5.2,1.4,3.5,.63,61);
        for(int I=0;I<2;++I)
            Beam({I?2.9:-2.9,-136.,8.3},{0,-134.,13.7},Warm,87,8.7,26,.07,172);
    }
    else
    {
        for(int J=0;J<8;++J)
        {
            const double A=J*UE_DOUBLE_PI/4.;
            const FVector D(FMath::Cos(A),FMath::Sin(A),0),O(-472.,-107.,0);
            Beam(O+D*3.2+FVector(0,0,.52),O+D*5.7+FVector(0,0,8),J%2==0?Warm:Cyan,122,12.3,31,.045,147);
        }
        for(double X:{-48.,-32.,-16.,0.,16.,32.,48.})
            Strip({X,-134.68,6.33},{X,-132.,5.22},Warm,9.2,5.2,6.7,.34,.62,71);
    }
}
