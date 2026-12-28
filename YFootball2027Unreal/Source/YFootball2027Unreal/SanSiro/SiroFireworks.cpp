#include "SanSiro/SiroFireworks.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/Scene.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

namespace SiroPyro
{
    // All geometry below is actor-local, in metres. The single conversion to
    // UE centimetres happens when writing the mesh and flash locations.
    const FLinearColor Ice(.58f,.83f,1.f);
    const FLinearColor Gold(1.f,.43f,.058f);
    const FLinearColor Pearl(1.f,.87f,.61f);
    const FLinearColor Ruby(1.f,.026f,.038f);
    const FLinearColor Blue(.021f,.19f,1.f);
    const FLinearColor Ember(1.f,.19f,.012f);

    enum class EForm : uint8 { Peony, Halo, Willow };

    float Unit(float Value)
    {
        return FMath::IsFinite(Value) ? FMath::Clamp(Value,0.f,1.f) : 0.f;
    }

    struct FSpark
    {
        FVector Ray;
        FLinearColor Tint;
        float Phase, Delay, Life, Drag, Size, Tail;
        bool bGlitter;
    };

    struct FFlower
    {
        FVector Foot, Centre;
        FLinearColor Petal;
        float Start, Rise, End;
        EForm Shape;
        TArray<FSpark> Stars;

        float Bloom() const { return Start+Rise; }

        // The independent maxima include the rising comet, burst highlight
        // and the extra glints. They bound the fixed mesh size for every seed.
        int32 QuadLimit(float T) const
        {
            if (T<Start || T>End) return 0;
            const int32 Comet=T<Bloom()+.46f ? 3+3+12*2+12*3 : 0;
            return Comet+(T>=Bloom() ? 24+7*Stars.Num()+3*((Stars.Num()+3)/4) : 0);
        }

        FVector CometAt(float U, const FVector& Drift) const
        {
            const float Q=U*(1.f-U);
            const FVector Span=Centre-Foot;
            return Foot+Span*U+FVector(-Span.Y*.053,Span.X*.053,Span.Z*.41)*Q+Drift*(.17f*U*U);
        }
    };

    // A single dynamic section. Crossed tapered streaks and three intersecting
    // radial lobes per spark keep the volume visible to all cameras, including
    // simultaneous scene captures. No view matrix or player camera is needed.
    struct FDisplayBatch
    {
        TArray<FVector> Positions;
        TArray<FColor> Colours;
        TArray<FVector2D> UV;
        int32 Cursor=0;
        float Brightness=1.f;

        void Allocate(int32 Quads)
        {
            Positions.SetNumZeroed(4*Quads);
            Colours.SetNumZeroed(4*Quads);
            UV.SetNumZeroed(4*Quads);
        }

        FColor Ink(const FLinearColor& Hue, float Intensity) const
        {
            FLinearColor Result=Hue;
            Result.A=Unit(Intensity*Brightness);
            return Result.ToFColor(false);
        }

        void Quad(const FVector& A, const FVector& B, const FVector& C, const FVector& D,
                  FColor First, FColor Last, bool bStreak)
        {
            const int32 I=Cursor;
            if (!ensureMsgf(I+3<Positions.Num(),TEXT("Siro fireworks exceeded the per-cue mesh budget"))) return;
            Positions[I]=A*100.; Positions[I+1]=B*100.; Positions[I+2]=C*100.; Positions[I+3]=D*100.;
            Colours[I]=Colours[I+1]=First;
            Colours[I+2]=Colours[I+3]=Last;
            const double V=bStreak?.5:0.;
            UV[I]=FVector2D(0,V); UV[I+1]=FVector2D(1,V);
            UV[I+2]=FVector2D(1,1.-V); UV[I+3]=FVector2D(0,1.-V);
            Cursor+=4;
        }

        void Glow(const FVector& P, float Radius, const FLinearColor& Hue, float Alpha)
        {
            if (Alpha*Brightness<.002f) return;
            const FColor C=Ink(Hue,Alpha);
            const FVector X(Radius,0,0), Y(0,Radius,0), Z(0,0,Radius);
            Quad(P-X-Y,P+X-Y,P+X+Y,P-X+Y,C,C,false);
            Quad(P-Y-Z,P+Y-Z,P+Y+Z,P-Y+Z,C,C,false);
            Quad(P-X-Z,P+X-Z,P+X+Z,P-X+Z,C,C,false);
        }

        void Streak(const FVector& A, const FVector& B, float WidthA, float WidthB,
                    const FLinearColor& Hue, float Start, float End)
        {
            const FVector Axis=(B-A).GetSafeNormal();
            if (Axis.IsNearlyZero()) return;
            const FVector Right=FVector::CrossProduct(Axis,FMath::Abs(Axis.Z)<.84 ?
                FVector::UpVector : FVector::RightVector).GetSafeNormal();
            const FVector Up=FVector::CrossProduct(Axis,Right);
            const FColor Head=Ink(Hue,Start), Tail=Ink(Hue,End);
            Quad(A-Right*WidthA,A+Right*WidthA,B+Right*WidthB,B-Right*WidthB,Head,Tail,true);
            Quad(A-Up*WidthA,A+Up*WidthA,B+Up*WidthB,B-Up*WidthB,Head,Tail,true);
        }

        void Flush(UProceduralMeshComponent& Mesh)
        {
            // Collapse unused triangles to a single point with no energy.
            // Fixed vertex count lets the component reuse the index buffer.
            for (int32 I=Cursor; I<Positions.Num(); ++I)
            {
                Positions[I]=FVector(0,0,10000);
                Colours[I]=FColor(0,0,0,0);
            }
            if (!Mesh.GetNumSections())
            {
                TArray<int32> Indices;
                Indices.Reserve(Positions.Num()/4*6);
                for (int32 I=0; I<Positions.Num(); I+=4)
                    Indices.Append({I,I+1,I+2,I,I+2,I+3});
                Mesh.CreateMeshSection(0,Positions,Indices,{},UV,Colours,{},false);
            }
            else Mesh.UpdateMeshSection(0,Positions,{},UV,Colours,{});
        }
    };

    struct FFlash
    {
        FVector Centre=FVector::ZeroVector;
        FLinearColor Tint=FLinearColor::White;
        float Strength=0.f;
    };

    // Analytic motion avoids any simulation dependency on the render step.
    // Both ends of each tail are sampled from the same original 3D trajectory.
    FVector Position(const FVector& Origin, const FSpark& S, float Age, const FVector& Drift)
    {
        const float Drag=1.f-FMath::Exp(-S.Drag*Age);
        const float Sink=4.905f*Age*Age;
        const float Gust=.14f*Age+.68f*(Age-Drag/S.Drag);
        return Origin+S.Ray*Drag+Drift*Gust+FVector(0,0,-Sink);
    }

    void TraceComet(FDisplayBatch& Draw, const FFlower& F, float T, const FVector& Drift)
    {
        const float Flight=T-F.Start;
        const float U=Unit(Flight/F.Rise);
        const FVector Head=F.CometAt(U,Drift);
        if (Flight<F.Rise)
        {
            Draw.Glow(Head,.62f,Pearl,.88f);
            Draw.Glow(Head,FMath::Min(2.5f,float(Head.Z)-61.25f),Gold,.072f);
        }
        FVector Previous=Head;
        const float Trail=.46f;
        for (int32 I=1; I<=12; ++I)
        {
            const float Knot=U*F.Rise-Trail*I/12.f;
            if (Knot<0.f) break;
            const float Age=Flight-Knot;
            if (Age>=Trail) break;
            const float Fade=1.f-Age/Trail;
            const FVector P=F.CometAt(Knot/F.Rise,Drift)+Drift*(Age*.29f);
            Draw.Streak(Previous,P,.125f+.21f*Fade,.11f+.21f*Fade,Gold,.47f*Fade,.39f*Fade);
            const float Phase=I*4.1f+F.Start*12.f;
            Draw.Glow(P+FVector(FMath::Sin(Phase),FMath::Cos(Phase),-Age)*Age*1.7f,
                      .21f+.08f*Fade,Pearl,.51f*Fade);
            Previous=P;
        }
    }

    void TraceFlower(FDisplayBatch& Draw, const FFlower& F, float Age, const FVector& Drift,
                     float Rain, FFlash (&Light)[2])
    {
        const FVector O=F.Centre+Drift*.17;
        const float Flash=FMath::Exp(-Age*9.f);
        if (Age<.46f)
        {
            Draw.Glow(O,2.26f+1.9f*Age,Pearl,.54f*Flash);
            Draw.Glow(O,6.95f+10.f*Age,F.Petal,.039f*Flash);
            // Only the two brightest local flashes light the structure.
            const int32 Slot=Light[0].Strength<=Light[1].Strength ? 0 : 1;
            const float Reflected=FMath::Exp(-Age*6.4f);
            if (Reflected>Light[Slot].Strength)
                Light[Slot]={O,FMath::Lerp(F.Petal,Pearl,.36f),Reflected};
        }
        // Expanding patches of lit haze. No new random values enter the spark trajectory stream.
        const float MistTime=FMath::Min(1.75f,F.End-F.Bloom());
        if(Age<MistTime)
        {
            const float X=Age/MistTime;
            const float Visibility=.158f*FMath::SmoothStep(0.f,.17f,X)*(1.f-FMath::SmoothStep(.24f,1.f,X));
            const FLinearColor Tint=FMath::Lerp(F.Petal*.029f,FLinearColor(.009f,.011f,.014f),X);
            for(int32 I=0;I<6;++I)
            {
                const float A=I*2.399963f+F.Start*9.24f;
                const float R=(1.31f+.778f*I)*(1.f+X);
                const FVector Shift(R*FMath::Cos(A),R*FMath::Sin(A),R*FMath::Sin(A*2.33f)*.714+Age*1.52);
                Draw.Glow(O+Shift+Drift*(.42f*Age),2.77f+3.9f*X+I*.207f,Tint,Visibility);
            }
        }
        for (const FSpark& S:F.Stars)
        {
            const float A=Age-S.Delay;
            const float Life=S.Life*(1.f-.11f*Rain);
            if (A<=0.f || A>=Life) continue;
            const float Fraction=A/Life;
            const FVector P=Position(O,S,A,Drift);
            // The corner beacon peaks at 63.96 m. Only dissipating embers
            // approach it, and they are gone before they reach the roof.
            const float Clearance=Unit(float(P.Z-66.)/5.f);
            const float Fade=Clearance*Unit((1.f-Fraction)*2.65f)*Unit(A*13.f);
            if (Fade<.013f) continue;
            const float Twinkle=.81f+.19f*FMath::Sin(S.Phase+A*(S.bGlitter?39.f:17.f));
            const float Size=S.Size*(1.f-.32f*Fraction);
            const FLinearColor Colour=FMath::Lerp(S.Tint,Ember,Unit((Fraction-.61f)*2.45f));
            const float Leading=Fade*Twinkle;
            Draw.Glow(P,Size,Colour,.63f*Leading);
            const float Span=FMath::Min(A,S.Tail*(1.f-.34f*Rain));
            const FVector M=Position(O,S,A-Span*.41f,Drift);
            const FVector B=Position(O,S,A-Span,Drift);
            const FLinearColor Tail=FMath::Lerp(Colour,Gold,F.Shape==EForm::Willow?.68f:.22f);
            const float Energy=Fade*(F.Shape==EForm::Willow?.31f:.22f);
            Draw.Streak(P,M,Size*.56f,Size*.44f,Tail,Energy,Energy*.43f);
            Draw.Streak(M,B,Size*.44f,Size*.17f,Tail,Energy*.43f,0.f);
            if (S.bGlitter)
            {
                const float Flicker=.5f+.5f*FMath::Sin(A*30.f+S.Phase);
                Draw.Glow(M+FVector(.37f*FMath::Sin(S.Phase),.24f*FMath::Cos(S.Phase),-.32f),
                          Size*.89f,Pearl,.68f*Flicker*Fade);
            }
        }
    }
}

struct FSiroFireworkShow
{
    TArray<SiroPyro::FFlower> Flowers;
    SiroPyro::FDisplayBatch Draw;

    float Compose(ESiroCue Cue, int32 Seed)
    {
        using namespace SiroPyro;
        FRandomStream Rng(Seed);
        float End=0.f;
        auto Add=[&](float Start, float Rise, FVector Foot, FVector Centre, float Radius,
                     EForm Form, FLinearColor Petal, FLinearColor Heart, int32 Count)
        {
            FFlower& F=Flowers.AddDefaulted_GetRef();
            F.Start=Start; F.Rise=Rise; F.Foot=Foot; F.Centre=Centre;
            F.Petal=Petal; F.Shape=Form; F.End=F.Bloom()+.46f;
            const float Twist=Rng.FRandRange(0.f,2.f*UE_PI);
            const bool Willow=Form==EForm::Willow;
            const bool Ring=Form==EForm::Halo;
            const int32 Inner=Count/3;
            F.Stars.Reserve(Count+Inner);
            for (int32 I=0; I<Count+Inner; ++I)
            {
                const bool Core=I>=Count;
                const float Theta=I*2.3999632f+Twist+Rng.FRandRange(-.092f,.092f);
                float Z=1.f-2.f*(I%Count+.5f)/(Core ? Inner : Count);
                if (Willow && !Core) Z=.37f+.56f*Z;
                const float L=FMath::Sqrt(FMath::Max(0.f,1.f-Z*Z));
                FVector Ray(L*FMath::Cos(Theta),L*FMath::Sin(Theta),Z);
                if (Ring && !Core)
                {
                    // Two slightly inclined, intersecting orbits surround a
                    // smaller spherical centre, readable from either stand.
                    const float T=4.f*UE_PI*(I/2)/Count+Twist;
                    const float H=FMath::Sin(T), W=FMath::Cos(T), Sign=(I%2==0?1.f:-1.f);
                    Ray=FVector(W*.78f-Sign*H*.22f,W*.626f*Sign+H*.272f,H*.937f);
                }
                FSpark& S=F.Stars.AddDefaulted_GetRef();
                const float Scale=Core ? Rng.FRandRange(.32f,.57f) : Ring ?
                    Rng.FRandRange(.973f,1.02f) : Rng.FRandRange(.84f,1.11f);
                S.Ray=Ray*(Radius*Scale);
                S.Tint=Core ? Heart : (I%9==0 ? FMath::Lerp(Petal,Pearl,.53f) : Petal);
                S.Phase=Rng.FRandRange(0.f,2.f*UE_PI);
                S.Delay=Core ? Rng.FRandRange(.095f,.21f) : Rng.FRandRange(0.f,.044f);
                S.Life=(Core ? 1.21f : Willow ? 3.04f : Ring ? 1.72f : 1.92f)*Rng.FRandRange(.84f,1.07f);
                S.Drag=Willow ? Rng.FRandRange(.94f,1.34f) : Ring ? 1.72f : Rng.FRandRange(1.49f,1.83f);
                S.Size=Rng.FRandRange(.375f,.59f)*(Core?.81f:1.f);
                S.Tail=(Core?.19f:Willow?.76f:Ring?.155f:.39f)*Rng.FRandRange(.8f,1.19f);
                S.bGlitter=(I%4)==0;
                F.End=FMath::Max(F.End,F.Bloom()+S.Delay+S.Life);
            }
            End=FMath::Max(End,F.End);
        };

        // The foot points sit above the four red perimeter chords. The first
        // scene opens with alternating colours, then a travelling arch.
        if (Cue==ESiroCue::Opening)
        {
            for (int32 Side:{-1,1})
            {
                const FLinearColor Colour=Side<0 ? Ruby : Blue;
                Add(0.f,1.13f,{Side*81.,Side*80.,62.},{Side*93.,Side*59.,124.},32,EForm::Peony,Colour,Pearl,84);
                Add(.72f,1.17f,{Side*47.,-Side*80.,62.},{Side*41.,-Side*42.,144.},35,EForm::Halo,Ice,Colour,88);
                Add(2.21f,1.05f,{Side*100.,35.,62.},{Side*112.,20.,111.},23,EForm::Peony,Gold,Pearl,52);
                Add(2.54f,1.10f,{Side*63.,-80.,62.},{Side*70.,-52.,133.},29,EForm::Peony,Colour,Gold,68);
                Add(3.02f,1.24f,{Side*35.,80.,62.},{Side*31.,37.,150.},33,EForm::Peony,Ice,Colour,74);
            }
            Add(3.67f,1.43f,{0.,-80.,62.},{0.,-5.,166.},47,EForm::Willow,Gold,Pearl,112);
        }
        else if (Cue==ESiroCue::Goal)
        {
            for (int32 Side:{-1,1})
            {
                Add(0.f,.76f,{Side*100.,33.,62.},{Side*83.,13.,115.},26,EForm::Peony,Ice,Gold,70);
                Add(.17f,.91f,{Side*51.,-80.,62.},{Side*42.,-36.,135.},31,EForm::Halo,Gold,Blue,68);
            }
            Add(.28f,1.02f,{0.,80.,62.},{0.,23.,148.},37,EForm::Peony,Pearl,Gold,88);
        }
        else if (Cue==ESiroCue::Champions)
        {
            for (int32 Side:{-1,1})
            {
                Add(0.f,1.19f,{Side*75.,80.,62.},{Side*79.,51.,132.},37,EForm::Willow,Gold,Pearl,80);
                Add(.62f,1.31f,{Side*36.,-80.,62.},{Side*35.,-20.,155.},34,EForm::Halo,Pearl,Gold,76);
                Add(1.76f,1.16f,{Side*100.,-38.,62.},{Side*106.,-27.,124.},32,EForm::Peony,Ice,Gold,70);
                Add(2.17f,1.28f,{Side*56.,80.,62.},{Side*56.,44.,144.},36,EForm::Willow,Gold,Pearl,88);
                Add(4.21f,1.06f,{Side*100.,29.,62.},{Side*119.,15.,119.},29,EForm::Peony,Gold,Ice,74);
                Add(4.55f,1.16f,{Side*72.,-80.,62.},{Side*76.,-45.,137.},34,EForm::Halo,Pearl,Gold,80);
                Add(5.24f,1.31f,{Side*42.,80.,62.},{Side*42.,33.,155.},43,EForm::Willow,Gold,Pearl,104);
            }
            Add(2.76f,1.52f,{0.,-80.,62.},{0.,-19.,168.},42,EForm::Peony,Pearl,Gold,108);
            Add(5.59f,1.51f,{0.,-80.,62.},{0.,-12.,174.},50,EForm::Willow,Pearl,Gold,124);
        }
        // Capacity can increase only at the start of a comet or its bloom.
        int32 Peak=0;
        for (const FFlower& F:Flowers)
            for (float T:{F.Start,F.Bloom()})
            {
                int32 Total=0;
                for (const FFlower& Other:Flowers) Total+=Other.QuadLimit(T);
                Peak=FMath::Max(Total,Peak);
            }
        Draw.Allocate(Peak);
        return End;
    }
};

ASiroFireworks::ASiroFireworks()
{
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.bStartWithTickEnabled=false;
    PrimaryActorTick.TickGroup=TG_PostPhysics;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("ArenaCentre")));
    Sparks=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("FireworkTrails"));
    Sparks->SetupAttachment(GetRootComponent());
    Sparks->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Sparks->SetGenerateOverlapEvents(false);
    Sparks->SetCanEverAffectNavigation(false);
    Sparks->SetVisibleInRayTracing(false);
    Sparks->SetCastShadow(false);
    Sparks->SetVisibility(false);
    for (int32 I=0; I<2; ++I)
    {
        auto* Flash=CreateDefaultSubobject<UPointLightComponent>(I==0 ? TEXT("FirstBloom") : TEXT("SecondBloom"));
        Flash->SetupAttachment(GetRootComponent());
        Flash->SetMobility(EComponentMobility::Movable);
        Flash->SetIntensityUnits(ELightUnits::Candelas);
        Flash->SetSourceRadius(320.f);
        Flash->SetAttenuationRadius(13500.f);
        Flash->SetCastShadows(false);
        Flash->SetIntensity(0.f);
        Flash->SetVisibility(false);
        Flashes.Add(Flash);
    }
}

void ASiroFireworks::SetConditions(float Wind, float Rain, float Night)
{
    Breeze=SiroPyro::Unit(Wind);
    Wetness=SiroPyro::Unit(Rain);
    Darkness=SiroPyro::Unit(Night);
}

void ASiroFireworks::PlayCue(ESiroCue Cue, int32 Seed)
{
    StopShow();
    Clock=0.;
    Duration=0.f;
    if (GetNetMode()==NM_DedicatedServer) return;
    if (!SparkMaterial)
    {
        UE_LOG(LogTemp,Warning,TEXT("SiroFireworks requires a two-sided additive vertex colour material"));
        return;
    }
    Show=MakeShared<FSiroFireworkShow>();
    Duration=Show->Compose(Cue,Seed);
    if (Duration<=0.f)
    {
        Show.Reset();
        return;
    }
    Sparks->SetMaterial(0,SparkMaterial);
    Sparks->SetVisibility(true);
    Sample(0.);
    SetActorTickEnabled(true);
    UE_LOG(LogTemp,Display,TEXT("SiroFireworks cue=%d seed=%d duration=%.3f flowers=%d vertex_budget=%d"),
           int32(Cue),Seed,Duration,Show->Flowers.Num(),Show->Draw.Positions.Num());
}

void ASiroFireworks::Sample(double Time)
{
    using namespace SiroPyro;
    if (!Show) return;
    Clock=FMath::Clamp(Time,0.,double(Duration));
    if (Clock>=Duration)
    {
        StopShow();
        return;
    }
    const float T=float(Clock);
    FFlash Light[2];
    const FVector Drift=FVector(4.9,-2.25,0)*Breeze;
    FDisplayBatch& Draw=Show->Draw;
    Draw.Cursor=0;
    Draw.Brightness=(1.33f-.45f*Darkness)*(1.f-.16f*Wetness);
    for (const FFlower& F:Show->Flowers)
    {
        if (T<F.Start || T>F.End) continue;
        const float Age=T-F.Bloom();
        if (Age<.46f) TraceComet(Draw,F,T,Drift);
        if (Age>=0.f) TraceFlower(Draw,F,Age,Drift,Wetness,Light);
    }
    Draw.Flush(*Sparks);
    for (int32 I=0; I<2; ++I)
    {
        UPointLightComponent* L=Flashes[I];
        const FFlash& V=Light[I];
        if (V.Strength>.028f)
        {
            L->SetRelativeLocation(V.Centre*100.);
            L->SetLightColor(V.Tint);
            L->SetIntensity((1700.f+6100.f*Darkness)*V.Strength*(1.f-.23f*Wetness));
            L->SetVisibility(true);
        }
        else if (L->IsVisible()) L->SetVisibility(false);
    }
}

void ASiroFireworks::SeekShow(float ElapsedSeconds)
{
    if (FMath::IsFinite(ElapsedSeconds)) Sample(ElapsedSeconds);
}

void ASiroFireworks::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (Show && DeltaSeconds>0.f) Sample(Clock+DeltaSeconds);
}

void ASiroFireworks::StopShow()
{
    SetActorTickEnabled(false);
    for (UPointLightComponent* Flash:Flashes)
    {
        Flash->SetVisibility(false);
        Flash->SetIntensity(0.f);
    }
    Sparks->SetVisibility(false);
    if (Sparks->GetNumSections()) Sparks->ClearAllMeshSections();
    Show.Reset();
}

void ASiroFireworks::EndPlay(const EEndPlayReason::Type Reason)
{
    StopShow();
    Super::EndPlay(Reason);
}
