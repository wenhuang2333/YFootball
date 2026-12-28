#include "Match3D/CampNouFireworks.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

struct FCNFireworkPlan
{
    struct FFlash
    {
        FVector Centre;
        FLinearColor Hue;
        float Time;
        float Strength;
    };
    TArray<FFlash> Flashes;
    float End = 0.f;
    int32 Bursts = 0;
    int32 Trails = 0;
};

namespace CampNouShow
{
// Linear RGB packed into the procedural mesh colour stream. Different sets
// for the outer flowers, smaller inner breaks, and the slower gold drapes.
static const FColor Garnet(255, 3, 17), Blue(4, 31, 255), Ice(41, 132, 255);
static const FColor Gold(255, 115, 12), Pearl(255, 201, 114), White(195, 220, 255);

static FColor Gain(const FColor& C, const float Weight)
{
    return FColor(uint8(C.R * Weight),uint8(C.G * Weight),uint8(C.B * Weight));
}

// Child flecks start where the parent is under wind, not at its still-air
// position. One alpha byte stores the coefficient of the wind vector in
// seconds. A regular opaque vertex has 255 = zero inherited displacement.
static FColor WithWind(FColor Dye, float Seconds)
{
    Dye.A=uint8(255-FMath::Clamp(FMath::RoundToInt(Seconds*(255.f/1.9f)),0,255));
    return Dye;
}

// All strand paths use metres and seconds. Convert the local emitter origin
// to centimetres once. The GPU integrates the same path at every strip sample
// and expands the cross section independently for each view. UV0 = profile,
// UV1 = emission time & signed life, UV2 = XY velocity, UV3 = Vz & width.
struct FBatch
{
    TArray<FVector> Points;
    TArray<FVector2D> UV[4];
    TArray<int32> Faces;
    TArray<FColor> Tint;

    void Reserve(int32 VertexCount)
    {
        Points.Reserve(VertexCount);
        Tint.Reserve(VertexCount);
        for (auto& Coordinates:UV) Coordinates.Reserve(VertexCount);
        Faces.Reserve(3*VertexCount);
    }

    void Vertex(const FVector& P, const FVector& V, const FColor& C, float Start, float Life,
                float Width, float Across, float Along)
    {
        Points.Add(P * 100.);
        Tint.Add(C);
        UV[0].Emplace(Across, Along);
        UV[1].Emplace(Start, Life);
        UV[2].Emplace(V.X, V.Y);
        UV[3].Emplace(V.Z, Width);
    }

    void Strip(const FVector& P, const FVector& V, const FColor& C, float Start, float Life,
               float Width, int32 Steps)
    {
        // Steps = 0 for a round luminous tip, a flash, a fleck or a smoke lobe.
        const int32 Last = FMath::Max(Steps, 1);
        for (int32 J=0; J<=Last; ++J)
        {
            const float T = Steps ? float(J)/Steps : float(2*J-1);
            const int32 K = Points.Num();
            Vertex(P, V, C, Start, Life, Width, -1.f, T);
            Vertex(P, V, C, Start, Life, Width,  1.f, T);
            if (J)
            {
                Faces.Add(K-2); Faces.Add(K-1); Faces.Add(K);
                Faces.Add(K); Faces.Add(K-1); Faces.Add(K+1);
            }
        }
    }

    void Upload(UProceduralMeshComponent* Part)
    {
        // Unindexed bounds include the full paths, keeping the effects visible
        // even when the emitter is off camera. No per-frame topology rebuilds.
        Vertex(FVector(-155,-137,38), FVector::ZeroVector, FColor::Black, 0,1,0,0,0);
        Vertex(FVector(155,137,218), FVector::ZeroVector, FColor::Black, 0,1,0,0,0);
        Part->CreateMeshSection(0, Points, Faces, {}, UV[0], UV[1], UV[2], UV[3], Tint, {}, false);
    }
};

enum class EFlower : uint8 { Peony, Halo, Palm, Willow, Ripple };

struct FScore
{
    FBatch Sparks, Smoke;
    FRandomStream Rng;
    FCNFireworkPlan& Plan;

    FScore(FCNFireworkPlan& InPlan, int32 Seed) : Rng(Seed), Plan(InPlan) {}

    float Range(float A,float B) { return Rng.FRandRange(A,B); }
    static FVector Rim(double X,int32 Side)
    {
        // Same superellipse as cn_stadium.py, d = -3.5 on the roof light band.
        constexpr double N = 6.60;
        const double Y = 40.5 * FMath::Pow(1.-FMath::Pow(FMath::Abs(X)/60.5,N),1./N);
        return FVector(X,Side*Y,62.0);
    }

    static FVector SparkPoint(const FVector& V, float T)
    {
        const FVector Terminal(0.,0.,-9.81);
        return Terminal*T + (V-Terminal)*(1.-FMath::Exp(-T));
    }

    void Wisp(const FVector& P, const FVector& V, float T, float Life, float Size, FColor Dye)
    {
        Smoke.Strip(P,V,Dye,T,Life,Size,0);
        Plan.End=FMath::Max(Plan.End,T+Life);
    }

    void Star(const FVector& P, FVector V, float T, float Life, float Width, FColor Dye,
              int32 Steps, bool bGlitter)
    {
        // Stop even the downward branches above the highest roof ribs.
        // With positive drag Z(t) can have a maximum, never an interior minimum.
        if (P.Z+SparkPoint(V,Life).Z<70.)
        {
            float Lo=0.f, Hi=Life;
            for (int32 I=0; I<8; ++I)
            {
                const float M=.5f*(Lo+Hi);
                if (P.Z+SparkPoint(V,M).Z<70.) Hi=M;
                else Lo=M;
            }
            Life=Lo;
        }
        if (Life<.13f) return;
        const float Onset=T+Range(0.f,.041f);
        Sparks.Strip(P,V,Dye,Onset,Life,Width,Steps);
        Sparks.Strip(P,V,Dye,Onset,Life,-Width*1.76f,0);
        ++Plan.Trails;
        Plan.End=FMath::Max(Plan.End,Onset+Life);
        if (!bGlitter) return;
        // Small late, separately timed embers along the cooling path.
        const FVector Down(0.,0.,-9.81);
        const int32 Count=Life>2.05f ? 4 : 2;
        for (int32 I=0; I<Count; ++I)
        {
            const float Delay = Life*(.12f + .64f*(I+Range(.04f,.97f))/Count);
            const FVector Here=P+SparkPoint(V,Delay);
            const FVector Drift = (Down+(V-Down)*FMath::Exp(-Delay))*.32+Rng.VRand()*Range(.4f,2.7f);
            if (Here.Z<77.) continue;
            const float Length=Range(.28f,.65f);
            const float WindTime=Delay-(1.f-FMath::Exp(-Delay));
            Sparks.Strip(Here,Drift,WithWind(Gain(Pearl,Range(.46f,.93f)),WindTime),Onset+Delay,Length,-Range(.29f,.56f),0);
            Plan.End=FMath::Max(Plan.End,Onset+Delay+Length);
        }
    }

    void Rise(const FVector& P, const FVector& To, float T, float Flight,
              const FColor& Dye, float Width, bool bMain)
    {
        // A negative lifetime selects the ascending parabolic trajectory.
        const FVector V=(To-P)/Flight + FVector(0,0,4.905*Flight);
        Sparks.Strip(P,V,Dye,T,-Flight,Width,8);
        Sparks.Strip(P,V,Pearl,T,-Flight,-Width*2.23f,0);
        ++Plan.Trails;
        Plan.End=FMath::Max(Plan.End,T+Flight);
        const int32 Count=bMain ? 24 : 8;
        for (int32 I=0; I<Count; ++I)
        {
            const float A=Flight*((I+Range(.15f,.84f))/Count);
            const FVector Here=P+V*A-FVector(0,0,4.905*A*A);
            const FVector Drift=Rng.VRand()*Range(.32f,2.5f)+FVector(0,0,Range(1.f,4.4f));
            const float Length=Range(.32f,.87f);
            const float WindTime=.59f*A*(Flight-A);
            Sparks.Strip(Here,Drift,WithWind(Gain(Dye,Range(.44f,.93f)),WindTime),T+A,Length,-Range(.27f,.55f),0);
            Plan.End=FMath::Max(Plan.End,T+A+Length);
            if (bMain && !(I%5))
                Wisp(Here,Drift*.52,T+A,Range(1.06f,1.78f),Range(2.1f,3.8f),WithWind(Gain(Dye,.62f),WindTime));
        }
    }

    void Fans(float T,int32 Side,int32 Count, float Delay, float Height, bool bReverse)
    {
        for (int32 I=0; I<Count; ++I)
        {
            const float X=(bReverse?-1.f:1.f)*(2.f*I/(Count-1)-1.f);
            const FVector P=Rim(X*49.,Side);
            const float Start=T+Delay*I;
            for (int32 J=-1;J<2;++J)
            {
                const FVector Delta(7.*J+5.*X, -Side*Range(2.f,7.f),
                                    Height*(J?.78f:1.f)*Range(.92f,1.1f));
                Rise(P,P+Delta,Start+.039f*FMath::Abs(J),Range(.57f,.78f),
                     J==0 ? Pearl : ((I+Side)%2 ? Gold : Ice),J ? .245f:.335f,false);
            }
        }
    }

    void Flower(FVector P, float T, float Speed, int32 Count, float Life,
                FColor Dye, EFlower Form)
    {
        const float Phase=Range(0.f,6.283185f);
        // A stratified spherical distribution, with individual direction and
        // velocity variations, prevents both grids and artificial spoke spacing.
        const FVector RingNormal=FVector(.625,.695,.35).GetSafeNormal();
        const FVector Right=FVector::CrossProduct(RingNormal,FVector::UpVector).GetSafeNormal();
        const FVector Up=FVector::CrossProduct(Right,RingNormal);
        for (int32 I=0; I<Count; ++I)
        {
            const float F=(I+Range(.12f,.88f))/Count;
            const float Az=Phase+2.3999632f*I+Range(-.081f,.081f);
            float Z=1.f-2.f*F;
            const bool bPalm=Form==EFlower::Palm;
            const bool bWillow=Form==EFlower::Willow;
            if (bPalm) Z=.21f+.77f*F;
            if (bWillow) Z=-.45f+1.44f*F;
            const float H=FMath::Sqrt(FMath::Max(0.f,1.f-Z*Z));
            FVector D(FMath::Cos(Az)*H,FMath::Sin(Az)*H,Z);
            float SpeedScale=Range(.84f,1.06f);
            if (Form==EFlower::Halo)
            {
                const float Angle=Phase+F*6.283185f;
                D=Right*FMath::Cos(Angle)+Up*FMath::Sin(Angle)+RingNormal*Range(-.046f,.046f);
                SpeedScale=Range(.981f,1.023f);
            }
            const FVector V=D*(Speed*SpeedScale)+FVector(.72,.18,bWillow?2.15:3.4);
            const float Width=Range(.26f,.455f)*(bPalm?1.38f:(bWillow?.75f:1.f));
            const bool bGlitter=bWillow || bPalm || I%6==0;
            const float Delay=Form==EFlower::Ripple?.32f*F:0.f;
            Star(P,V,T+Delay,Life*Range(.76f,1.19f),Width,Gain(Dye,Range(.65f,1.f)),
                 bWillow || bPalm ? 5 : 3,bGlitter);
        }
    }

    void Break(float T, const FVector& P, float Radius, int32 Count, int32 Side,
               FColor Dye, FColor Core, EFlower Form, float Lift=1.08f)
    {
        const bool bDrape=Form==EFlower::Willow;
        const bool bPalm=Form==EFlower::Palm;
        const FVector Base=Rim(FMath::Clamp(P.X*1.1+Range(-5.f,5.f),-52.,52.),Side);
        Rise(Base,P,T-Lift,Lift,Core,.405f,true);
        const float Life=bDrape ? 2.95f : (bPalm ? 2.25f : 1.70f);
        Flower(P,T,Radius,Count,Life,Dye,Form);
        Flower(P,T+.084f,Radius*(bPalm?.57f:.47f),FMath::Max(26,Count/3),
               bDrape ? 1.82f:1.15f,Core,EFlower::Ripple);
        // A small, hot central ignition, followed by a much softer glow.
        Sparks.Strip(P,FVector::ZeroVector,Pearl,T,.182f,-4.4f,0);
        Sparks.Strip(P,FVector::ZeroVector,Gain(Dye,.53f),T,.325f,-8.f,0);
        const float Power=FMath::Clamp(Radius/36.f,.46f,1.34f);
        const FLinearColor Hue=FMath::Lerp(FLinearColor::FromSRGBColor(Dye),FLinearColor(1,.83f,.65f),.22f);
        Plan.Flashes.Add({P*100.,Hue,T,Power});
        ++Plan.Bursts;
        for (int32 I=0;I<9;++I)
        {
            const FVector Branch=Rng.VRand();
            Wisp(P+Branch*Range(.1f,1.7f),Branch*(Radius*Range(.15f,.51f)),
                 T+Range(.025f,.29f),Range(2.31f,3.48f),Range(8.2f,15.f)*Power,
                 Gain(I%3==0 ? Core : Dye,Range(.65f,1.f)));
        }
    }

    void Compose(ECNShowCue Cue)
    {
        // Size to the previous full capture. Avoid repeated reallocation of
        // seven geometry streams during the live goal or trophy event.
        Sparks.Reserve(Cue==ECNShowCue::Goal?9400:Cue==ECNShowCue::Opening?30500:52000);
        Smoke.Reserve(Cue==ECNShowCue::Goal?176:Cue==ECNShowCue::Opening?520:760);
        Plan.Flashes.Reserve(13);
        switch (Cue)
        {
        case ECNShowCue::Opening:
            // Paired sweeps, a rising arch in the club colours, then a gold crown.
            Fans(0.f,-1,8,.082f,20.f,false);
            Fans(.08f,1,8,.082f,20.f,true);
            Break(1.25f,FVector(-39,-9,106),33,100,-1,Garnet,Pearl,EFlower::Peony);
            Break(1.43f,FVector(41,10,109),34,108,1,Blue,White,EFlower::Peony);
            Break(2.88f,FVector(0,1,123),45,100,1,Pearl,Ice,EFlower::Halo,1.2f);
            Break(3.87f,FVector(-49,18,102),29,68,-1,Ice,White,EFlower::Palm);
            Break(4.09f,FVector(49,-16,105),31,74,1,Garnet,Gold,EFlower::Palm);
            Break(4.56f,FVector(5,5,132),44,144,-1,Gold,Pearl,EFlower::Peony,1.4f);
            Fans(5.76f,-1,9,.057f,24.f,true);
            Fans(5.84f,1,9,.057f,24.f,false);
            Break(6.88f,FVector(-46,3,111),32,116,1,Blue,Pearl,EFlower::Peony);
            Break(7.05f,FVector(46,-3,112),33,108,-1,Garnet,White,EFlower::Peony);
            Break(7.58f,FVector(0,7,135),45,166,1,Pearl,Gold,EFlower::Willow,1.39f);
            break;
        case ECNShowCue::Goal:
            // Short enough to let the live match cut quickly to its replay.
            Fans(0.f,1,6,.043f,14.f,true);
            Fans(.035f,-1,6,.043f,14.f,false);
            Break(.73f,FVector(-35,-6,100),31,90,-1,Garnet,Gold,EFlower::Peony,.69f);
            Break(.86f,FVector(35,5,102),33,99,1,Blue,White,EFlower::Peony,.79f);
            Break(1.29f,FVector(0,-5,120),39,121,-1,Pearl,Gold,EFlower::Peony,1.04f);
            Flower(FVector(0,-5,120),1.45f,50,86,1.5f,Ice,EFlower::Halo);
            break;
        case ECNShowCue::Trophy:
            // Gold palms, a high double break, low mirrored waves, willow finish.
            Fans(.05f,-1,11,.054f,27.f,true);
            Fans(.12f,1,11,.054f,27.f,false);
            Break(1.24f,FVector(-42,3,102),35,65,1,Gold,White,EFlower::Palm);
            Break(1.35f,FVector(42,-3,102),36,68,-1,Pearl,Gold,EFlower::Palm);
            Break(2.11f,FVector(0,14,134),46,144,1,Pearl,Garnet,EFlower::Peony,1.38f);
            Flower(FVector(0,14,134),2.39f,50,95,1.81f,Blue,EFlower::Halo);
            Break(3.94f,FVector(-56,-4,106),28,88,-1,Ice,White,EFlower::Peony);
            Break(4.25f,FVector(55,4,107),29,88,1,Garnet,Pearl,EFlower::Peony);
            Break(4.71f,FVector(-22,20,116),38,122,-1,White,Blue,EFlower::Peony);
            Break(5.08f,FVector(24,-19,123),41,138,1,Gold,Pearl,EFlower::Willow);
            Fans(5.86f,-1,10,.096f,21.f,false);
            Fans(5.86f,1,10,.096f,21.f,true);
            Break(6.87f,FVector(2,0,136),53,127,1,Gold,White,EFlower::Halo,1.43f);
            Break(8.47f,FVector(-53,-7,107),34,107,-1,Garnet,Pearl,EFlower::Peony);
            Break(8.62f,FVector(53,7,109),34,110,1,Blue,Ice,EFlower::Peony);
            Break(8.96f,FVector(-30,25,129),36,132,-1,Gold,White,EFlower::Willow,1.34f);
            Break(9.09f,FVector(30,-23,131),35,129,1,Pearl,Gold,EFlower::Willow,1.42f);
            Break(9.43f,FVector(0,0,151),51,191,-1,Gold,White,EFlower::Willow,1.67f);
            Flower(FVector(0,0,151),9.64f,32,81,2.05f,White,EFlower::Halo);
            break;
        }
        Plan.End+=.08f;
    }
};
}

ACampNouFireworks::ACampNouFireworks()
{
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.bStartWithTickEnabled=false;
    PrimaryActorTick.TickGroup=TG_PostUpdateWork;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("ShowOrigin")));
    Stars=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Trails"));
    Mist=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Afterglow"));
    for (UProceduralMeshComponent* Part : {Stars.Get(),Mist.Get()})
    {
        Part->SetupAttachment(RootComponent);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetGenerateOverlapEvents(false);
        Part->SetCanEverAffectNavigation(false);
        Part->SetVisibleInRayTracing(false);
        Part->SetCastShadow(false);
        Part->SetVisibility(false);
    }
    Stars->SetTranslucentSortPriority(3);
    Mist->SetTranslucentSortPriority(2);
    for (int32 I=0; I<3; ++I)
    {
        auto* Light=CreateDefaultSubobject<UPointLightComponent>(*FString::Printf(TEXT("BloomLight%d"),I));
        Light->SetupAttachment(RootComponent);
        Light->SetIntensityUnits(ELightUnits::Candelas);
        Light->SetAttenuationRadius(9100.f);
        Light->SetSourceRadius(220.f);
        Light->SetCastShadows(false);
        Light->SetIntensity(0.f);
        Light->SetVisibility(false);
        Lights.Add(Light);
    }
}

void ACampNouFireworks::ApplyConditions(float Night,float Rain,float Snow,float Wind)
{
    Climate=FLinearColor(FMath::Clamp(Night,0.f,1.f),FMath::Clamp(Rain+.72f*Snow,0.f,1.f),
                         FMath::Clamp(Wind,0.f,1.f),1.f);
}

void ACampNouFireworks::PlayShow(ECNShowCue Cue)
{
    if (GetNetMode()==NM_DedicatedServer || uint8(Cue)>uint8(ECNShowCue::Trophy)) return;
    if (!SparkMaterial || !SmokeMaterial)
    {
        UE_LOG(LogTemp,Warning,TEXT("CN Fireworks missing material references, cue skipped."));
        return;
    }
    if (bPlaying) StopShow();
    Show=MakeShared<FCNFireworkPlan>();
    CampNouShow::FScore Score(*Show,66891+int32(Cue)*703);
    Score.Compose(Cue);
    StarMID=UMaterialInstanceDynamic::Create(SparkMaterial,this);
    MistMID=UMaterialInstanceDynamic::Create(SmokeMaterial,this);
    Stars->SetMaterial(0,StarMID);
    Mist->SetMaterial(0,MistMID);
    Score.Sparks.Upload(Stars);
    Score.Smoke.Upload(Mist);
    Stars->SetVisibility(true);
    Mist->SetVisibility(true);
    DurationSeconds=Show->End;
    bPlaying=true;
    SeekShow(0.f);
    SetActorTickEnabled(true);
    UE_LOG(LogTemp,Display,TEXT("CN Fireworks START cue=%d bursts=%d trails=%d duration=%.3f vertices=%d"),
           int32(Cue),Show->Bursts,Show->Trails,DurationSeconds,Score.Sparks.Points.Num()+Score.Smoke.Points.Num());
}

void ACampNouFireworks::SeekShow(float Seconds)
{
    if (!bPlaying || !FMath::IsFinite(Seconds)) return;
    if (Seconds>=DurationSeconds)
    {
        StopShow();
        return;
    }
    ElapsedSeconds=FMath::Max(0.f,Seconds);
    const float Gain=FMath::Clamp(Brightness,0.f,3.f);
    for (auto* MID : {StarMID.Get(), MistMID.Get()})
    {
        MID->SetScalarParameterValue(TEXT("ShowSeconds"),ElapsedSeconds);
        MID->SetScalarParameterValue(TEXT("ShowGain"),Gain);
        MID->SetVectorParameterValue(TEXT("ShowSky"),Climate);
    }
    // At most three local, unshadowed pulses. The shared pitch lights, sky
    // and camera exposure are left exactly as the host configured them.
    for (int32 Slot=0; Slot<Lights.Num(); ++Slot)
    {
        auto* Light=Lights[Slot].Get();
        float Intensity=0.f;
        const FCNFireworkPlan::FFlash* Selected=nullptr;
        if (bLightRoof && Gain>0.f)
        {
            for (int32 J=Slot; J<Show->Flashes.Num(); J+=Lights.Num())
            {
                const auto& Flash=Show->Flashes[J];
                const float A=ElapsedSeconds-Flash.Time;
                if (A<0.f || A>.72f) continue;
                const float Strength=FMath::SmoothStep(0.f,.083f,A)*FMath::Exp(-5.7f*A)
                                     *(1.f-FMath::SmoothStep(.48f,.72f,A))*Flash.Strength;
                if (Strength>Intensity) { Selected=&Flash; Intensity=Strength; }
            }
        }
        if (Selected)
        {
            Light->SetRelativeLocation(Selected->Centre);
            Light->SetLightColor(Selected->Hue);
            Light->SetIntensity(Intensity*Gain*(7800.f-4300.f*Climate.R));
        }
        if (Light->IsVisible()!=(Selected!=nullptr)) Light->SetVisibility(Selected!=nullptr);
    }
}

void ACampNouFireworks::StopShow()
{
    if (!bPlaying) return;
    UE_LOG(LogTemp,Display,TEXT("CN Fireworks STOP elapsed=%.3f duration=%.3f"),ElapsedSeconds,DurationSeconds);
    bPlaying=false;
    SetActorTickEnabled(false);
    for (UPointLightComponent* Light : Lights) Light->SetVisibility(false);
    for (auto* Part : {Stars.Get(),Mist.Get()})
    {
        Part->SetVisibility(false);
        Part->ClearAllMeshSections();
        Part->SetMaterial(0,nullptr);
    }
    StarMID=nullptr;
    MistMID=nullptr;
    Show.Reset();
}

void ACampNouFireworks::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (bPlaying) SeekShow(ElapsedSeconds+DeltaSeconds);
}

void ACampNouFireworks::EndPlay(const EEndPlayReason::Type Reason)
{
    StopShow();
    Super::EndPlay(Reason);
}
