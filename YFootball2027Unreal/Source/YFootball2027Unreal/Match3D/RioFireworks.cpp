#include "Match3D/RioFireworks.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

// One immutable set of particle initial conditions per performance. XYZ is
// local to the pitch. UV0 carries the strip sample and particle family, UV1
// birth and lifetime, UV2/3 velocity in m/s and optical radius in centimetres.
// The two unlit materials solve the trajectories for each render view. No
// per-particle Actors, collision meshes, clocks tied to a camera or Tick uploads.
struct ARioFireworks::FBatch
{
    enum EKind { Comet, Chrysanthemum, Willow, Star, Lift, Corona, Glitter, Smoke, Deposit };
    enum EBloom { Bouquet, Palm, Medallion, Cascade };
    ARioFireworks& Show;
    FRandomStream RNG;
    FProcMeshSection Fire, Mist;
    FQuat Rotation;
    int32 Shells = 0, Fountains = 0, Sparks = 0, Clouds = 0;

    // Linear intensities, not sRGB paint swatches.
    const FLinearColor Honey{1.f,.42f,.065f}, Champagne{1.f,.79f,.43f};
    const FLinearColor Pearl{.74f,.9f,1.f}, Azure{.05f,.32f,1.f};
    const FLinearColor Jade{.046f,1.f,.45f}, Ruby{1.f,.068f,.028f};

    FBatch(ARioFireworks& InOwner, int32 Seed, ECue Cue)
        : Show(InOwner), RNG(Seed), Rotation(InOwner.GetActorQuat())
    {
        const int32 Budget = Cue==ECue::Trophy ? 72000 : (Cue==ECue::Goal ? 11000 : 45000);
        Fire.ProcVertexBuffer.Reserve(Budget);
        Fire.ProcIndexBuffer.Reserve(Budget*2);
        Mist.ProcVertexBuffer.Reserve(Cue==ECue::Trophy ? 6400 : 2600);
        Mist.ProcIndexBuffer.Reserve(Cue==ECue::Trophy ? 9600 : 3900);
        // Include the moving vertices in culling even with a single low bank
        // visible. The bounds do not require extra, off-stage triangles.
        Fire.SectionLocalBox = Mist.SectionLocalBox =
            FBox(FVector(-24600,-23200,3000), FVector(24600,23200,22100));
    }

    float Range(float Min, float Max) { return RNG.FRandRange(Min,Max); }

    static FVector Bearing(double Degrees)
    {
        const double A = FMath::DegreesToRadians(Degrees);
        return FVector(FMath::Cos(A),FMath::Sin(A),0);
    }

    static FVector Rim(const FVector& D)
    {
        // 60 original roof anchor bays. The exterior ring is 147 x 129 m.
        return FVector(147.*D.X,129.*D.Y,34.8);
    }

    void Particle(EKind Kind, const FVector& P, const FVector& Velocity, float Birth,
                  float Life, float Radius, const FLinearColor& Tint)
    {
        const FVector WorldVelocity = Rotation.RotateVector(Velocity);
        const bool Ribbon = Kind<=Willow;
        const int32 Segments = Kind==Willow ? 6 : (Ribbon ? 3 : 1);
        FProcMeshSection& Section = Kind>=Smoke ? Mist : Fire;
        const int32 First = Section.ProcVertexBuffer.AddDefaulted(2*(Segments+1));
        FProcMeshVertex V;
        V.Position=P*100.;
        V.UV1=FVector2D(Birth,Life);
        V.UV2=FVector2D(WorldVelocity.X,WorldVelocity.Y);
        V.UV3=FVector2D(WorldVelocity.Z,Radius);
        V.Color=Tint.ToFColor(false);
        for (int32 J=0; J<=Segments; ++J)
        {
            const float T=Ribbon ? float(J)/Segments : float(2*J-1);
            const int32 I=First+2*J;
            V.UV0=FVector2D(-1.,4*int32(Kind)+1.+T);
            Section.ProcVertexBuffer[I]=V;
            V.UV0.X=1.;
            Section.ProcVertexBuffer[I+1]=V;
            if(J>0)
            {
                const uint32 K=uint32(I);
                Section.ProcIndexBuffer.Append({K-2u,K-1u,K, K,K-1u,K+1u});
            }
        }
        Show.EndTime=FMath::Max(Show.EndTime,Birth+Life+.016f);
        if(Kind>=Smoke) ++Clouds;
        if(Kind==Star || Kind==Glitter) ++Sparks;
    }

    void Cover(const FVector& P, float T, const FLinearColor& Hue, float Size)
    {
        const FVector Drift(Range(-1.3f,1.3f),Range(-1.3f,1.3f),Range(.6f,1.6f));
        Particle(Smoke,P,Drift,T,Range(3.f,4.6f)*(.84f+.16f*Size),Size*Range(650,1060),Hue);
    }

    void Flare(const FVector& P, float T, const FLinearColor& Hue, float Power)
    {
        const FLinearColor Warm=Hue*.68f+Champagne*.32f;
        Particle(Corona,P,FVector::ZeroVector,T,.37f,Power*2240.f,Warm);
        Show.Flashes.Add(FFlash{P*100.,Warm,T,Power});
    }

    // A short two-colour bank rising from one roof bay. Adjacent jets splay
    // about the tangent and leave separate fading, wind-borne wisps.
    void Fountain(float T, float Angle, const FLinearColor& Hue, int32 Count)
    {
        ++Fountains;
        const FVector D=Bearing(Angle), P=Rim(D), Tangent(-D.Y,D.X,0);
        const float Altitude=Range(26,34);
        for(int32 I=0; I<Count; ++I)
        {
            const float Side=2.f*I/(Count-1)-1.f;
            const float Birth=T+.058f*FMath::Abs(Side);
            const FVector V=3.*D+Tangent*(Side*12.)+
                FVector(0,0,Altitude*(1.f-.24f*FMath::Abs(Side)));
            const float Span=Range(.92f,1.34f);
            const FLinearColor C=(I&1)?Hue:Champagne;
            Particle(Comet,P,V,Birth,Span,Range(25,38),C);
            Particle(Lift,P,V,Birth,Span,Range(49,73),C);
            for(int32 K=0; K<5; ++K)
            {
                const float At=Range(.11f,Span*.86f);
                const FVector Drop=P+V*At-FVector(0,0,4.905*At*At);
                Particle(Glitter,Drop,RNG.VRand()*2.2+V*.11,Birth+At,Range(.24f,.57f),
                         Range(26,38),Champagne);
            }
        }
        Flare(P+FVector(0,0,1.35),T,Champagne,.13f);
        Cover(P+FVector(0,0,1.5),T,Hue,.49f);
    }

    // Linear drag and gravity solve, matched to the star material. Downward
    // petals extinguish above the tallest part of the membrane, including
    // the low bouquet. Do not clip a sphere against the roof in the shader.
    static double Height(double Z, double VZ, double T)
    {
        const double Fall=(1.-FMath::Exp(-.95*T))/.95;
        return Z+VZ*Fall-9.81/.95*(T-Fall);
    }

    void Petal(const FVector& P, const FVector& V, float T, const FLinearColor& Hue, bool Silver, bool Long)
    {
        float Span=Long ? Range(2.16f,3.06f) : Range(1.24f,1.95f);
        while(Height(P.Z,V.Z,Span)<45. && Span>.35f) Span-=.08f;
        const float Width=Range(14,28)*(Long?1.12f:1.f);
        const float Gain=Range(.53f,1.f);
        const FLinearColor Base=Hue*Gain;
        Particle(Long?Willow:Chrysanthemum,P,V,T,Span,Width,Base);
        Particle(Star,P,V,T,Span,Width*2.65f,Base*.86f+Champagne*.14f);
        // Secondary stars peel off selected petals with inherited velocity.
        if(Silver)
        {
            const float Age=Span*Range(.38f,.69f);
            const double Travel=(1.-FMath::Exp(-.95*Age))/.95;
            const FVector Q(P.X+V.X*Travel,P.Y+V.Y*Travel,Height(P.Z,V.Z,Age));
            const FVector Velocity=V*(1.-.95*Travel)-FVector(0,0,9.81*Travel);
            if(Q.Z>58.)
            {
                const int32 N=Long?4:3;
                for(int32 I=0; I<N; ++I)
                {
                    const FVector Small=Velocity*.54+RNG.VRand()*Range(2.2f,6.7f);
                    Particle(Glitter,Q,Small,T+Age,Range(.48f,.91f),Range(30,53),Champagne);
                }
            }
        }
    }

    void Shell(float At, float Angle, float HeightM, EBloom Style, const FLinearColor& Coat,
               const FLinearColor& Centre, int32 Count, float Reach=1.f)
    {
        ++Shells;
        const FVector D=Bearing(Angle);
        const FVector Origin=Rim(D);
        const float Climb=FMath::Min(At, .74f+.0079f*(HeightM-35.f)+Range(-.045f,.045f));
        const float Birth=At-Climb;
        const FVector P(Origin.X*Reach+Range(-2.f,2.f),Origin.Y*Reach+Range(-2.f,2.f),HeightM);
        const FVector Velocity=(P-Origin+FVector(0,0,4.905*Climb*Climb))/Climb;
        Particle(Comet,Origin,Velocity,Birth,Climb,49.f,Champagne);
        Particle(Lift,Origin,Velocity,Birth,Climb,91.f,Champagne);
        // Deposit a continuous plume, separate from the few bright fragments.
        // Stretch along the launch tangent, then drift with the wind.
        const int32 Plumes=FMath::Clamp(FMath::RoundToInt(float((P-Origin).Size()/3.3)),24,30);
        for(int32 K=0; K<Plumes; ++K)
        {
            const float Age=Climb*(K+Range(.12f,.83f))/Plumes;
            const FVector Q=Origin+Velocity*Age-FVector(0,0,4.905*Age*Age);
            const FVector Line=(Velocity-FVector(0,0,9.81*Age)).GetSafeNormal();
            Particle(Deposit,Q,Line*Range(.61f,1.12f)+RNG.VRand()*.115,
                     Birth+Age,Range(2.23f,3.71f),Range(284.f,427.f),Champagne);
        }
        for(int32 K=0; K<14; ++K)
        {
            const float Age=Climb*(K+.2f)/14.f;
            const FVector Q=Origin+Velocity*Age-FVector(0,0,4.905*Age*Age);
            Particle(Glitter,Q,Velocity*.065+RNG.VRand()*2.6,Birth+Age,Range(.33f,.58f),
                     Range(32,46),Honey);
        }
        Flare(P,At,Coat,Style==Cascade?1.21f:1.f);
        const bool Long=Style==Cascade || Style==Palm;
        const double Speed=(Long?43.:35.)*Range(.91f,1.1f);
        const double Phase=Range(0.f,6.28f);
        const FVector Right(-D.Y,D.X,0);
        const FVector Up=D*.27+FVector(0,0,.963);
        const int32 OuterCount=Style==Medallion ? Count*2/3 : 0;
        for(int32 K=0; K<Count; ++K)
        {
            // Equal-area sphere with angular jitter. Palms form loose
            // bundles. A medallion's centre spans both hemispheres
            // independently of the number of points in the outer ring.
            const bool Ring=K<OuterCount;
            const int32 Index=Ring ? K : K-OuterCount;
            const int32 Samples=Ring ? OuterCount : Count-OuterCount;
            const double Jitter=Range(-.055f,.055f);
            const double Phi=Phase+Index*2.39996323+Jitter;
            const double Z=1.-2.*(Index+Range(.15f,.85f))/Samples;
            const double R=FMath::Sqrt(1.-Z*Z);
            FVector Ray(R*FMath::Cos(Phi),R*FMath::Sin(Phi),Z);
            double Length=Range(.86f,1.13f);
            FLinearColor Colour=K%7==0 ? Coat*.52f+Centre*.48f : Coat;
            if(Ring)
            {
                const double A=Phase+2.*PI*K/OuterCount+Jitter*.33;
                Ray=Right*FMath::Cos(A)+Up*FMath::Sin(A);
                Length=Range(1.01f,1.16f);
                Colour=Coat;
            }
            else if(Style==Palm)
            {
                const double A=Phase+(K%11)*2.*PI/11.+Range(-.057f,.057f);
                Ray=FVector(FMath::Cos(A),FMath::Sin(A),.38+.31*FMath::Sin(A*3.)+Range(-.06f,.06f));
                Length=Range(.73f,1.04f);
            }
            else if(Style==Medallion || K%6==2)
            {
                Length=Range(.31f,.61f);
                Colour=Centre;
            }
            const float Offset=Range(0,.024f);
            Petal(P,Ray*(Speed*Length),At+Offset,Colour,K%(Long?3:6)==0,Long);
        }
        for(int32 J=0; J<10; ++J)
        {
            const FVector Q=P+RNG.VRand()*Range(2.1f,11.3f);
            Cover(Q,At+Range(.015f,.34f),Coat,Range(1.1f,1.93f));
        }
    }

    void Opening()
    {
        for(int32 I=0; I<6; ++I)
            for(int32 S:{-1,1})
                Fountain(.137f*I,90.f+S*(15.f+I*30.f),I%2?Jade:Honey,3);
        Shell(1.37f,0,106,Bouquet,Jade,Honey,108,.86f);
        Shell(1.48f,180,104,Bouquet,Azure,Pearl,108,.87f);
        Shell(1.69f,114,124,Medallion,Honey,Jade,114,.76f);
        Shell(1.84f,270,94,Bouquet,Honey,Pearl,94,.97f);
        Shell(3.94f,45,95,Palm,Honey,Jade,66);
        Shell(4.16f,225,103,Palm,Honey,Azure,66);
        Shell(4.40f,315,125,Bouquet,Azure,Pearl,120,.79f);
        Shell(4.63f,135,114,Bouquet,Jade,Honey,120,.82f);
        for(int32 I=0; I<16; ++I) Fountain(5.42f+.044f*I,22.5f*I,Azure,3);
        for(int32 I=0; I<5; ++I)
            Shell(6.79f+.112f*I,72.f*I,I%2?134.f:97.f,Cascade,Honey,Champagne,104,I%2?.74f:.94f);
    }

    void Goal()
    {
        const float Spin=Range(-9,9);
        for(int32 I=0; I<10; ++I) Fountain(.049f*(I%5),36.f*I,Champagne,3);
        Shell(.88f,Spin,91,Bouquet,Honey,Pearl,112,.89f);
        Shell(.93f,180.f+Spin,94,Bouquet,Honey,Pearl,112,.89f);
        Shell(1.22f,90.f+Spin,117,Medallion,Azure,Honey,126,.77f);
        Shell(1.31f,270.f+Spin,112,Bouquet,Jade,Honey,112,.78f);
    }

    void Trophy()
    {
        for(int32 I=0; I<20; ++I) Fountain(.078f*I,18.f*I,Pearl,3);
        Shell(1.72f,0,111,Bouquet,Honey,Ruby,100,.81f);
        Shell(1.82f,180,112,Bouquet,Honey,Azure,100,.81f);
        Shell(2.07f,90,145,Medallion,Champagne,Honey,140,.62f);
        Shell(2.26f,270,103,Medallion,Jade,Pearl,102,.8f);
        for(int32 I=0; I<8; ++I)
            Shell(3.65f+.295f*I,I*45.f,96.f+(I%3)*14.f,I%2?Palm:Bouquet,
                  I%2?Honey:Azure,Champagne,I%2?66:86,.92f);
        for(int32 I=0; I<3; ++I)
        {
            const FLinearColor C=I==0 ? Ruby : (I==1 ? Jade : Azure);
            Shell(6.27f+.48f*I,I*60.f,104.f+I*15.f,Bouquet,C,Champagne,108,.88f);
            Shell(6.32f+.48f*I,180.f+I*60.f,104.f+I*15.f,Bouquet,C,Champagne,108,.88f);
        }
        for(int32 I=0; I<20; ++I) Fountain(8.24f+.041f*I,I*18.f,Honey,5);
        // Stagger the terminal line so the gold petals overlap and fall in
        // layers instead of all becoming a single overexposed disk.
        for(int32 I=0; I<7; ++I)
            Shell(9.46f+.152f*I,360.f*I/7.f-((I==3||I==5)?18.f:0.f),I%2?144.f:105.f,Cascade,
                  I%2?Champagne:Honey,Honey,124,I%2?.64f:.97f);
    }
};

ARioFireworks::ARioFireworks()
{
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.bStartWithTickEnabled=false;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("PitchCentre")));
}

void ARioFireworks::PlayOpening() { Start(ECue::Opening); }
void ARioFireworks::PlayGoal()    { Start(ECue::Goal); }
void ARioFireworks::PlayTrophy()  { Start(ECue::Trophy); }

void ARioFireworks::SetConditions(float Night, float Wet, float Wind, float Hour)
{
    Darkness=FMath::Clamp(Night,0.f,1.f);
    Moisture=FMath::Clamp(Wet,0.f,1.f);
    Breeze=FMath::Clamp(Wind,0.f,1.f);
    LocalHour=FMath::Clamp(Hour,0.f,24.f);
    if(bPlaying)
    {
        SyncMaterials();
        Light(Elapsed);
    }
}

void ARioFireworks::SyncMaterials()
{
    for(UMaterialInstanceDynamic* M : {Stars.Get(),Vapour.Get()})
    {
        M->SetScalarParameterValue(TEXT("ShowTime"),Elapsed);
        M->SetScalarParameterValue(TEXT("Night"),Darkness);
        M->SetScalarParameterValue(TEXT("Wet"),Moisture);
        M->SetScalarParameterValue(TEXT("Breeze"),Breeze);
    }
    const float Warm=1.f-FMath::Clamp(FMath::Min(FMath::Abs(LocalHour-6.5f),FMath::Abs(LocalHour-17.8f))*.34f,0.f,1.f);
    Vapour->SetScalarParameterValue(TEXT("Sunset"),Warm);
}

void ARioFireworks::Start(ECue Cue)
{
    if(!GetWorld() || !SparkMaterial || !SmokeMaterial)
    {
        UE_LOG(LogTemp,Warning,TEXT("RIO_FIREWORKS missing world or materials on %s"),*GetName());
        return;
    }
    if(bPlaying) StopShow();
    const double Begin=FPlatformTime::Seconds();
    const uint32 Index=uint32(Cue);
    const uint32 Serial=++Variants[Index];
    const int32 Seed=int32(uint32(PatternSeed)^((Index+1u)*0x9e3779b9u)^(Serial*747796405u));
    Elapsed=EndTime=0.f;
    FBatch Data(*this,Seed,Cue);
    switch(Cue)
    {
        case ECue::Opening: CueName=TEXT("Opening"); Data.Opening(); break;
        case ECue::Goal:    CueName=TEXT("Goal");    Data.Goal();    break;
        case ECue::Trophy:  CueName=TEXT("Trophy");  Data.Trophy();  break;
    }
    Geometry=NewObject<UProceduralMeshComponent>(this,NAME_None,RF_Transient);
    Geometry->SetupAttachment(GetRootComponent());
    Geometry->SetMobility(EComponentMobility::Movable);
    Geometry->SetCanEverAffectNavigation(false);
    Geometry->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Geometry->SetGenerateOverlapEvents(false);
    Geometry->SetVisibleInRayTracing(false);
    Geometry->SetCastShadow(false);
    Geometry->SetReceivesDecals(false);
    Vapour=UMaterialInstanceDynamic::Create(SmokeMaterial,this);
    Stars=UMaterialInstanceDynamic::Create(SparkMaterial,this);
    SyncMaterials();
    Geometry->SetMaterial(0,Vapour);
    Geometry->SetMaterial(1,Stars);
    Geometry->SetProcMeshSection(0,Data.Mist);
    Geometry->SetProcMeshSection(1,Data.Fire);
    Geometry->RegisterComponent();
    bPlaying=true;
    Light(0.f);
    SetActorTickEnabled(GetWorld()->IsGameWorld());
    UE_LOG(LogTemp,Display,TEXT("RIO_FIREWORKS play cue=%s serial=%u seed=%d duration=%.3f shells=%d banks=%d stars=%d clouds=%d triangles=%d night=%.2f wet=%.2f wind=%.2f hour=%.2f setup_ms=%.3f"),
        CueName,Serial,Seed,EndTime,Data.Shells,Data.Fountains,Data.Sparks,Data.Clouds,
        (Data.Fire.ProcIndexBuffer.Num()+Data.Mist.ProcIndexBuffer.Num())/3,
        Darkness,Moisture,Breeze,LocalHour,(FPlatformTime::Seconds()-Begin)*1000.);
}

void ARioFireworks::Light(float Seconds)
{
    // Three short-lived pools of indirect colour at most. No VSM casters.
    int32 Used=0;
    for(const FFlash& Pulse:Flashes)
    {
        if(!bLightSpill || Used==3) break;
        const float T=Seconds-Pulse.At;
        if(T<0 || T>.38f) continue;
        if(Spill.Num()<=Used)
        {
            UPointLightComponent* Lamp=NewObject<UPointLightComponent>(this,NAME_None,RF_Transient);
            Lamp->SetupAttachment(GetRootComponent());
            Lamp->SetMobility(EComponentMobility::Movable);
            Lamp->SetCastShadows(false);
            Lamp->SetIntensityUnits(ELightUnits::Lumens);
            Lamp->SetIndirectLightingIntensity(0.f);
            Lamp->SetVolumetricScatteringIntensity(0.f);
            Lamp->SetAffectTranslucentLighting(false);
            Lamp->SetSourceRadius(240.f);
            Lamp->SetIntensity(0.f);
            Lamp->RegisterComponent();
            Spill.Add(Lamp);
        }
        UPointLightComponent* Lamp=Spill[Used++];
        Lamp->SetRelativeLocation(Pulse.Centre);
        Lamp->SetLightColor(Pulse.Colour,false);
        const bool Low=Pulse.Strength<.5f;
        Lamp->SetAttenuationRadius(Low ? 2750.f : 15300.f);
        const float Envelope=FMath::Exp(-10.f*T)*(1.f-FMath::SmoothStep(.24f,.38f,T));
        Lamp->SetIntensity((Low?3100.f:69000.f)*Pulse.Strength*(.46f+.54f*Darkness)*Envelope);
    }
    for(int32 I=Used; I<Spill.Num(); ++I) Spill[I]->SetIntensity(0.f);
}

void ARioFireworks::Present(float Seconds)
{
    if(!bPlaying || !FMath::IsFinite(Seconds)) return;
    const float Previous=Elapsed;
    Elapsed=FMath::Clamp(Seconds,0.f,EndTime);
    if(Elapsed>=EndTime) { StopShow(); return; }
    Stars->SetScalarParameterValue(TEXT("ShowTime"),Elapsed);
    Vapour->SetScalarParameterValue(TEXT("ShowTime"),Elapsed);
    Light(Elapsed);
#if WITH_EDITOR
    for(const FFlash& Pulse:Flashes)
    {
        if(Pulse.Strength>.5f && Pulse.At>Previous && Pulse.At<=Elapsed)
            UE_LOG(LogTemp,Display,TEXT("RIO_FIREWORKS bloom cue=%s at=%.3f centre_cm=%.1f,%.1f,%.1f"),
                CueName,Pulse.At,Pulse.Centre.X,Pulse.Centre.Y,Pulse.Centre.Z);
    }
#else
    (void)Previous;
#endif
}

void ARioFireworks::SeekPreview(float Seconds) { Present(Seconds); }

void ARioFireworks::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    Present(Elapsed+DeltaSeconds);
}

void ARioFireworks::StopShow()
{
    if(!bPlaying) return;
    bPlaying=false;
    SetActorTickEnabled(false);
    for(UPointLightComponent* Lamp:Spill) if(IsValid(Lamp)) Lamp->DestroyComponent();
    Spill.Reset();
    Flashes.Reset();
    if(IsValid(Geometry)) Geometry->DestroyComponent();
    Geometry=nullptr;
    Stars=nullptr;
    Vapour=nullptr;
    UE_LOG(LogTemp,Display,TEXT("RIO_FIREWORKS stop cue=%s at=%.3f complete=%d ticking=%d lights=%d geometry=%d"),
        CueName,Elapsed,int32(Elapsed>=EndTime),int32(IsActorTickEnabled()),Spill.Num(),int32(Geometry!=nullptr));
}

void ARioFireworks::EndPlay(const EEndPlayReason::Type Reason)
{
    StopShow();
    Super::EndPlay(Reason);
}
