#include "WembleyPyro.h"
#include "WembleyLife.h"
#include "WembleyFrame.h"
#include "Algo/BinarySearch.h"
#include "Components/PointLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace WembleyPyroStage
{
    // The trajectories are in Wembley-local metres, Y south. Only the anchor
    // positions use UE centimetres. The shader gets one immutable trajectory per
    // strip, not a screen-space overlay or a stream of CPU-updated vertices.
    enum EStyle : int32 { Lift, Fan, Peony, Willow, Ember, Flash, Pearl };
    const FLinearColor Gold(1.f,.475f,.094f);
    const FLinearColor Silver(.82f,.925f,1.f);
    const FLinearColor Ruby(1.f,.028f,.036f);
    const FLinearColor Ice(.114f,.436f,1.f);
    const FLinearColor Amber(1.f,.215f,.033f);

    static FVector ArchTop(int32 Node)
    {
        // Matching the upper edge of the tilted diaphragm in wem_roof.py.
        const double Tilt=FMath::DegreesToRadians(22.);
        const double Sag=(129.56-10.8)/FMath::Cos(Tilt);
        const double Radius=.5*(Sag+157.5*157.5/Sag);
        const double A=(Node-20)*FMath::Asin(157.5/Radius)/20.;
        // Three diaphragms also carry the upper red obstruction lamps.
        const double Rim=(Node==12 || Node==20 || Node==28) ? 4.11 : 3.83;
        const double D=(Radius+Rim)*FMath::Cos(A)+Sag-Radius;
        return FVector((Radius+Rim)*FMath::Sin(A),-43.-D*FMath::Sin(Tilt),10.8+D*FMath::Cos(Tilt));
    }

    static FVector PanelLip(double X)
    {
        // Parked south roof panel, not the lower cable truss or a floating line.
        return FVector(X,53.15-59.*FMath::Square(X/152.5),53.58);
    }

    static void Trajectory(FProcMeshSection& Section, FVector P, FVector V, FLinearColor Color,
                           float Birth, float Life, float Style, int32 Segments)
    {
        // UV0 chooses strip or head. UV1/2 carry velocity and start, UV3 is
        // duration and style + strength (or radius for the smoke section).
        FProcMeshVertex Vert;
        Vert.Position=P*100.;
        Vert.UV1={V.X,V.Y};
        Vert.UV2={V.Z,Birth};
        Vert.UV3={Life,Style};
        Vert.Color=Color.ToFColor(false);
        auto Row=[&](double U, bool bJoin)
        {
            const uint32 N=Section.ProcVertexBuffer.Num();
            Vert.UV0={U,-1.};
            Section.ProcVertexBuffer.Add(Vert);
            Vert.UV0.Y=1.;
            Section.ProcVertexBuffer.Add(Vert);
            if (bJoin)
            {
                Section.ProcIndexBuffer.Append({N-2,N-1,N,N,N-1,N+1});
            }
        };
        if (Segments>0)
        {
            for (int32 I=0; I<=Segments; ++I) Row(double(I)/Segments, I>0);
        }
        Row(2.,false);
        Row(4.,true);
    }
}

void FWembleyPyro::Init(AWembleyLife& Owner, const FWembleyFrame& Frame)
{
    Stop();
    if (Emitter.IsValid()) Emitter->DestroyComponent();
    for (auto& Lamp:Reflections) if (Lamp.IsValid()) Lamp->DestroyComponent();
    Emitter.Reset();
    Sparks.Reset();
    Smoke.Reset();
    CachedCue=0;
    Clock=Frame.Time;
    if (Frame.bPark) return;
    UMaterialInterface* StarMaterial=Owner.Material(TEXT("PyroSpark"));
    UMaterialInterface* SmokeMaterial=Owner.Material(TEXT("PyroSmoke"));
    if (!StarMaterial || !SmokeMaterial)
    {
        UE_LOG(LogTemp,Error,TEXT("WembleyPyro missing PyroSpark or PyroSmoke material"));
        return;
    }

    auto* Mesh=NewObject<UProceduralMeshComponent>(&Owner,NAME_None,RF_Transient);
    Mesh->SetupAttachment(Owner.GetRootComponent());
    Mesh->SetMobility(EComponentMobility::Movable);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetCanEverAffectNavigation(false);
    Mesh->SetGenerateOverlapEvents(false);
    Mesh->SetCastShadow(false);
    Mesh->SetVisibleInRayTracing(false);
    Mesh->bAffectDistanceFieldLighting=false;
    Mesh->SetVisibility(false);
    Smoke=UMaterialInstanceDynamic::Create(SmokeMaterial,Mesh);
    Sparks=UMaterialInstanceDynamic::Create(StarMaterial,Mesh);
    Mesh->SetMaterial(0,Smoke.Get());
    Mesh->SetMaterial(1,Sparks.Get());
    Mesh->RegisterComponent();
    Emitter=Mesh;

    for (auto& Lamp:Reflections)
    {
        auto* L=NewObject<UPointLightComponent>(&Owner,NAME_None,RF_Transient);
        L->SetupAttachment(Owner.GetRootComponent());
        L->SetMobility(EComponentMobility::Movable);
        L->SetIntensityUnits(ELightUnits::Candelas);
        L->SetSourceRadius(205.f);
        L->SetAttenuationRadius(18400.f);
        L->SetIndirectLightingIntensity(0.f);
        L->SetVolumetricScatteringIntensity(.26f);
        L->SetAffectTranslucentLighting(false);
        L->SetCastShadows(false);
        L->SetIntensity(0.f);
        L->RegisterComponent();
        Lamp=L;
    }
}

void FWembleyPyro::Build(int32 Cue)
{
    using namespace WembleyPyroStage;
    FProcMeshSection Plumes, Streaks;
    // Explicit WPO bounds include the entire bank of lift, burst and drift paths.
    Plumes.SectionLocalBox=Streaks.SectionLocalBox=FBox(FVector(-21500,-16500,3700),FVector(21500,15500,26600));
    Flashes.Reset();
    Births.Reset();
    Deaths.Reset();
    FRandomStream Random(81197+137*Cue);
    auto Rand=[&](float A,float B){ return Random.FRandRange(A,B); };
    Length=(Cue==1)?8.6f:(Cue==2)?5.f:12.8f;
    auto Add=[&](FProcMeshSection& Section,FVector P,FVector V,FLinearColor Color,
                 float At,float Life,float Style,int32 N)
    {
        Life=FMath::Min(Life,Length-At-.015f);
        if (Life<=.025f) return;
        Trajectory(Section,P,V,Color,At,Life,Style,N);
        Births.Add(At);
        Deaths.Add(At+Life);
    };
    auto Star=[&](FVector P,FVector V,FLinearColor Color,float At,float Life,EStyle Type,float Strength)
    {
        const int32 Segments=Type==Flash ? 0 : Type==Willow ? 8 : Type==Lift ? 6 : Type==Ember ? 1 : 3;
        Add(Streaks,P,V,Color,At,Life,float(Type)+Strength,Segments);
    };
    auto Puff=[&](FVector P,FVector Drift,FLinearColor Color,float At,float Life,float Radius)
    {
        Add(Plumes,P,Drift,Color,At,Life,Radius,0);
    };
    auto Blink=[&](FVector P,FLinearColor Color,float At,bool bBurst)
    {
        const FVector Centre=P+FVector(0,0,bBurst?0.:1.55);
        Flashes.Add(FFlash{Centre,Color,At,bBurst?48600.f:1380.f,bBurst?.177f:.095f});
        Star(Centre,FVector::ZeroVector,Color,At,bBurst?.285f:.19f,Flash,bBurst?.91f:.29f);
    };

    // A row of small diverging traces attached to the actual panel or arch.
    auto Jet=[&](FVector P,FVector Axis,FLinearColor Hue,float At,float Scale)
    {
        Blink(P,Hue,At,false);
        for (int32 I=0; I<14; ++I)
        {
            const double Shift=I<3 ? (I-1)*.18 : Rand(-.31f,.31f);
            const FVector Direction=(Axis+FVector(Shift,Rand(-.161f,.161f),0.)).GetSafeNormal();
            const float Speed=I<3?Rand(30.f,36.f):Rand(12.f,28.f);
            Star(P,Direction*(Speed*Scale),I==1?Silver:Hue,At+Rand(.0f,.125f),
                 (I<3?1.61f:Rand(.56f,1.34f))*Scale,I<3?Fan:Ember,I<3?.82f:Rand(.29f,.72f));
        }
        Puff(P+Axis*1.7,Axis*3.,Hue,At,2.15f,Rand(3.2f,4.9f));
    };
    auto Arch=[&](float Start,float Sweep,bool bInward,FLinearColor Hue)
    {
        for (int32 I=-8; I<=8; ++I)
        {
            const FVector P=ArchTop(20+I*2);
            const float U=FMath::Abs(I)/8.f;
            const float T=Start+Sweep*(bInward?1.f-U:U);
            Jet(P,FVector(P.X*.0048,-.16,1.).GetSafeNormal(),I%2?Hue:Silver,T,.91f+.22f*(1.f-U));
        }
    };
    auto Crown=[&](float Start,float Sweep,FLinearColor Hue)
    {
        for (int32 I=-5; I<=5; ++I)
        {
            const float T=Start+Sweep*FMath::Abs(I)/5.f;
            Jet(PanelLip(12.*I),FVector(.053*I,-.22,1.).GetSafeNormal(),Hue,T,.98f);
        }
    };

    // The ascent and the flower share an exact 3D meeting point. The closed-form
    // lift uses the same drag as pyro.py. Wind entrains the ejected stars and ash.
    auto Shell=[&](FVector Start,FVector Centre,float At,float Rise,EStyle Shape,
                   FLinearColor Outer,FLinearColor Inner,float Span)
    {
        const float Launch=At-Rise;
        const double Travel=(1.-FMath::Exp(-.12*Rise))/.12;
        const FVector V=(Centre-Start+FVector(0.,0.,9.81*(Rise-Travel)/.12))/Travel;
        Blink(Start,Outer,Launch,false);
        Star(Start,V,Gold,Launch,Rise+.022f,Lift,.87f);
        Puff(Start+FVector(0,0,1),FVector(0,0,6),Gold,Launch,2.17f,4.7f);
        for (int32 I=1; I<=15; ++I)
        {
            const double Tick=I*Rise/16.;
            const double Arc=(1.-FMath::Exp(-.12*Tick))/.12;
            const FVector Position=Start+V*Arc-FVector(0,0,9.81*(Tick-Arc)/.12);
            if (I%2)
            {
                Puff(Position,FVector(0,0,1.4),Gold,Launch+Tick,1.53f,Rand(1.7f,3.1f));
            }
            Star(Position,FVector(Rand(-1.5f,1.5f),Rand(-1.5f,1.5f),Rand(.5f,3.4f)),
                Gold,Launch+Tick,Rand(.25f,.69f),Ember,Rand(.27f,.54f));
        }
        Blink(Centre,Inner,At,true);
        for (int32 I=0; I<9; ++I)
        {
            const FVector Drift=Random.VRand()*Rand(1.6f,5.9f)+FVector(0,0,2.);
            Puff(Centre+Drift*.56,Drift,Outer,At+Rand(0.f,.11f),Rand(2.1f,3.5f),Rand(7.9f,12.6f));
        }
        // Uneven shell and inner pistil on independent, rotated spheres.
        for (int32 Layer=0; Layer<2; ++Layer)
        {
            const int32 N=Layer==1 ? 31 : Shape==Willow ? 107 : 87;
            const double Offset=Rand(-3.14f,3.14f);
            for (int32 I=0; I<N; ++I)
            {
                const double Z=1.-2.*(I+Rand(.08f,.92f))/N;
                const double A=I*2.39996323+Offset+Rand(-.133f,.133f);
                const double R=FMath::Sqrt(1.-Z*Z);
                const FVector Dir(R*FMath::Cos(A),R*FMath::Sin(A),Z);
                const float Strength=Rand(.49f,.95f);
                const float Speed=Span*(Layer?.48f:1.f)*Rand(.86f,1.13f);
                const float Life=Layer?Rand(1.1f,1.73f):Shape==Willow?Rand(2.36f,3.52f):Rand(1.35f,2.44f);
                const EStyle Type=Layer?Pearl:Shape;
                const FLinearColor Hue=Layer?Inner:((I%11)==0 ? Silver : Outer);
                Star(Centre,Dir*Speed,Hue,At+Rand(0.f,.052f),Life,Type,Strength);
                if (!Layer && I%3==0)
                {
                    Star(Centre,Dir*(Speed*Rand(.59f,.92f)),Inner,At+Rand(.028f,.09f),
                         Life*Rand(.48f,.94f),Ember,Rand(.16f,.47f));
                }
            }
        }
    };
    auto Wings=[&](float At,float H,float Width,float Rise,EStyle Style,FLinearColor Color,FLinearColor Core)
    {
        for (int32 Side:{-1,1})
        {
            Shell(FVector(Side*69.75,9.,52.24),FVector(Side*Width,13.,H),
                  At+(Side>0?.094f:0.f),Rise,Style,Color,Core,35.f);
        }
    };
    if (Cue==1)
    {
        Arch(0.f,.94f,true,Gold);
        Crown(.97f,.53f,Silver);
        Wings(2.22f,143.f,78.f,1.78f,Peony,Ice,Silver);
        Shell(PanelLip(0),FVector(0,25,181),3.19f,2.04f,Peony,Ruby,Gold,43.f);
        Arch(3.78f,.48f,false,Ice);
        Wings(4.93f,147.f,97.f,1.81f,Willow,Gold,Silver);
        Shell(PanelLip(0),FVector(0,10,185),5.52f,2.1f,Peony,Silver,Ruby,40.f);
    }
    else if (Cue==2)
    {
        Crown(0.f,.32f,Ruby);
        Arch(.035f,.45f,false,Gold);
        Wings(1.24f,124.f,75.f,1.22f,Peony,Ruby,Silver);
        Shell(PanelLip(0),FVector(0,25,169),1.74f,1.68f,Peony,Gold,Ruby,39.f);
    }
    else
    {
        Arch(0.f,1.14f,true,Gold);
        Crown(.27f,.42f,Gold);
        Shell(PanelLip(0),FVector(0,22,188),2.47f,2.15f,Willow,Gold,Silver,46.f);
        Wings(3.47f,139.f,87.f,1.78f,Peony,Silver,Ice);
        Arch(4.24f,.78f,false,Amber);
        Wings(5.92f,152.f,105.f,1.94f,Peony,Amber,Gold);
        Shell(PanelLip(0),FVector(0,8,174),6.39f,2.1f,Peony,Ice,Silver,40.f);
        Crown(6.85f,.53f,Silver);
        Wings(8.05f,148.f,77.f,1.86f,Willow,Gold,Amber);
        Arch(8.1f,.45f,true,Gold);
        Shell(PanelLip(0),FVector(0,21,197),8.87f,2.26f,Willow,Gold,Silver,48.f);
        Wings(9.14f,124.f,108.f,1.68f,Peony,Silver,Gold);
    }
    Emitter->SetProcMeshSection(0,Plumes);
    Emitter->SetProcMeshSection(1,Streaks);
    Births.Sort();
    Deaths.Sort();
    CachedCue=Cue;
    UE_LOG(LogTemp,Display,TEXT("WembleyPyro built cue=%d duration=%.2fs traces=%d triangles=%d"),
           Cue,Length,Births.Num(),(Streaks.ProcIndexBuffer.Num()+Plumes.ProcIndexBuffer.Num())/3);
}

void FWembleyPyro::Play(int32 Cue)
{
    if (Cue<1 || Cue>3 || !Emitter.IsValid() || !Smoke.IsValid() || !Sparks.IsValid()) return;
    if (bPlaying) Stop();
    if (Cue!=CachedCue) Build(Cue);
    CueStart=Clock;
    FlashLevel=0.f;
    bPlaying=true;
    for (UMaterialInstanceDynamic* M:{Sparks.Get(),Smoke.Get()}) M->SetScalarParameterValue(TEXT("ShowSeconds"),0.f);
    LiveCount=Algo::UpperBound(Births,0.f);
    Emitter->SetVisibility(true);
    UE_LOG(LogTemp,Display,TEXT("WembleyPyro start cue=%d time=%.3f"),Cue,CueStart);
}

void FWembleyPyro::Stop()
{
    if (bPlaying) UE_LOG(LogTemp,Display,TEXT("WembleyPyro stop cue=%d elapsed=%.3f"),CachedCue,Clock-CueStart);
    bPlaying=false;
    FlashLevel=0.f;
    LiveCount=0;
    if (Emitter.IsValid()) Emitter->SetVisibility(false);
    for (auto& Lamp:Reflections) if (Lamp.IsValid()) Lamp->SetIntensity(0.f);
}

void FWembleyPyro::Update(const FWembleyFrame& Frame)
{
    Clock=Frame.Time;
    if (!bPlaying) return;
    const float T=float(Clock-CueStart);
    if (T<0 || T>=Length || Frame.bPark || !Emitter.IsValid() || !Sparks.IsValid() || !Smoke.IsValid())
    {
        Stop();
        return;
    }
    LiveCount=Algo::UpperBound(Births,T)-Algo::UpperBound(Deaths,T);
    const FVector Wind=Frame.WindDir.GetSafeNormal2D()*(1.35f+6.7f*Frame.Wind);
    const FLinearColor Air(float(Wind.X),float(Wind.Y),Frame.Night,1.f);
    const FLinearColor Weather(Frame.Rain,Frame.Snow,Frame.Clouds,1.f);
    for (UMaterialInstanceDynamic* M:{Sparks.Get(),Smoke.Get()})
    {
        M->SetScalarParameterValue(TEXT("ShowSeconds"),T);
        M->SetVectorParameterValue(TEXT("BreezeNight"),Air);
        M->SetVectorParameterValue(TEXT("RainSnowCloud"),Weather);
    }
    // Three non-shadowed lights are recycled across the west, centre and east.
    // Weight by instantaneous radiance so an overlapping cue cannot double cost.
    FVector Locations[3]={FVector::ZeroVector,FVector::ZeroVector,FVector::ZeroVector};
    FLinearColor Tints[3]={FLinearColor::Black,FLinearColor::Black,FLinearColor::Black};
    float Radiance[3]={};
    for (const auto& Light:Flashes)
    {
        const float Age=T-Light.Time;
        if (Age<0.f || Age>Light.Decay*5.f) continue;
        const int32 Side=Light.Centre.X<-33. ? 0 : Light.Centre.X>33. ? 2 : 1;
        const float W=Light.Power*FMath::Exp(-Age/Light.Decay)*FMath::SmoothStep(0.f,.048f,Age);
        Locations[Side]+=Light.Centre*W;
        Tints[Side]+=Light.Tint*W;
        Radiance[Side]+=W;
    }
    const float Peak=FMath::Max3(Radiance[0],Radiance[1],Radiance[2]);
    const float Sum=Radiance[0]+Radiance[1]+Radiance[2];
    const float Level=FMath::Clamp((.67f*Peak+.33f*Sum)/37400.f,0.f,1.f);
    FlashLevel=.71f*Level+.29f*FMath::Sqrt(Level);
    for (int32 I=0; I<3; ++I)
    {
        UPointLightComponent* L=Reflections[I].Get();
        if (!L) continue;
        if (Radiance[I]<2.f)
        {
            L->SetIntensity(0.f);
            continue;
        }
        FLinearColor Hue=Tints[I]*(1.f/Radiance[I]);
        Hue.A=1.f;
        L->SetRelativeLocation(Locations[I]*(100./Radiance[I]));
        L->SetLightColor(Hue,false);
        L->SetIntensity(FMath::Min(Radiance[I],52000.f)*(1.f-.56f*Frame.Night)*(1.f+.12f*Frame.Wet));
    }
}
