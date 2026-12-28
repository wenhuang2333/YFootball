#include "Munich/MunichFireworks.h"
#include "Components/PointLightComponent.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

namespace MunichPyro
{
    // Distances below are stadium-local metres. Only the final scene upload
    // uses centimetres. Analytic paths make a jump to t identical to playback.
    const FLinearColor Pearl(1.f, .855f, .665f);
    const FLinearColor White(.74f, .85f, 1.f);
    const FLinearColor Red(1.f, .008f, .025f);
    const FLinearColor Amber(1.f, .34f, .047f);
    const FLinearColor Gold(1.f, .583f, .155f);

    static double Rand(uint32 Key)
    {
        Key ^= Key >> 16;
        Key *= 0x7feb352du;
        Key ^= Key >> 15;
        Key *= 0x846ca68bu;
        Key ^= Key >> 16;
        return (Key & 0x00ffffffu) / 16777216.;
    }

    static double Smooth(double A, double B, double X)
    {
        const double T = FMath::Clamp((X-A)/(B-A), 0., 1.);
        return T*T*(3.-2.*T);
    }

    static FLinearColor Mix(const FLinearColor& A, const FLinearColor& B, double Ratio)
    {
        const float T = static_cast<float>(Ratio);
        return A*(1.f-T) + B*T;
    }

    static FVector Flight(const FVector& V, double Drag, double Age, const FVector& Wind,
                          double Gravity = 9.81)
    {
        const double Ballistic = (1.-FMath::Exp(-Drag*Age)) / Drag;
        return V*Ballistic + (Wind - FVector(0., 0., Gravity/Drag))*(Age-Ballistic);
    }

    // Match the raised paint in SM_MA_Field. The pivot stays on the supporting
    // surface while a landed strip shrinks, including when only a tip overlaps.
    struct FPaperFootprint
    {
        FVector Centre, U, V, Pivot;
        double Width, Length;

        bool Edge(FVector A, FVector B)
        {
            const FVector D = B-A;
            double Lo = 0., Hi = 1.;
            auto Clip = [&](const FVector& Axis, double Half)
            {
                const double T = FVector::DotProduct(A-Centre, Axis);
                const double S = FVector::DotProduct(D, Axis);
                if (FMath::Abs(S) < 1.e-10) return FMath::Abs(T) <= Half;
                const double L = (-Half-T)/S, R = (Half-T)/S;
                Lo = FMath::Max(Lo, FMath::Min(L,R));
                Hi = FMath::Min(Hi, FMath::Max(L,R));
                return Lo <= Hi;
            };
            if (!Clip(U, Width) || !Clip(V, Length)) return false;
            Pivot = A + D*FMath::Clamp(FVector::DotProduct(Centre-A,D)/D.SizeSquared(), Lo, Hi);
            return true;
        }

        bool Box(FVector C, FVector X, double HX, double HY)
        {
            const FVector Y(-X.Y,X.X,0.);
            if (FMath::Abs(FVector::DotProduct(Centre-C,X)) <= HX &&
                FMath::Abs(FVector::DotProduct(Centre-C,Y)) <= HY) return true;
            const FVector A = X*HX, B = Y*HY;
            return Edge(C+A-B,C+A+B) || Edge(C-A-B,C-A+B) ||
                   Edge(C-A+B,C+A+B) || Edge(C-A-B,C+A-B);
        }

        double Surface()
        {
            // The centre spot is a 16-gon. The centre circle consists of
            // 96 straight chalk strips, each 0.115 m wide.
            constexpr double Step = 2.*UE_DOUBLE_PI/96.;
            const double Reach = Width+Length+.00001;
            const double Radius = Centre.Size();
            if (Radius <= .145+Reach)
            {
                bool Inside = true;
                FVector A(.145,0.,0.);
                for (int32 J=1; J<=16; ++J)
                {
                    const double Angle = J*(2.*UE_DOUBLE_PI/16.);
                    const FVector B(.145*FMath::Cos(Angle),.145*FMath::Sin(Angle),0.);
                    if (Edge(A,B)) return .014;
                    Inside = Inside && FVector::CrossProduct(B-A,Centre-A).Z >= 0.;
                    A = B;
                }
                if (Inside) return .014;
            }
            if (FMath::Abs(Centre.X) <= .05751+Reach &&
                Box(FVector::ZeroVector,FVector::ForwardVector,.05751,34.)) return .013;
            if (FMath::Abs(Radius-9.15) <= .063+Reach)
            {
                const double Start = FMath::FloorToDouble(FMath::Atan2(Centre.Y,Centre.X)/Step);
                for (int32 I=-1; I<=1; ++I)
                {
                    const double Angle = (Start+I+.5)*Step;
                    const FVector Radial(FMath::Cos(Angle), FMath::Sin(Angle),0.);
                    if (Box(Radial*(9.15*FMath::Cos(.5*Step)),Radial,.05751,
                            9.15*FMath::Sin(.5*Step)+.00001)) return .013;
                }
            }
            // The windiest preset can carry a few fragments past the touchline.
            if (FMath::Abs(Centre.Y) > 33.)
            {
                if (Box(FVector(0.,Centre.Y > 0. ? 34. : -34.,0.),
                        FVector::ForwardVector,52.5,.05751)) return .013;
                if (!Box(FVector::ZeroVector,FVector::ForwardVector,55.5,36.)) return -.07;
            }
            return 0.;
        }
    };

    // Six vertices describe either a closed volume or a folded strip of foil.
    // Keep topology stable throughout a show. Unused slots collapse to a
    // single point with zero energy. Only the active cue allocates a pool.
    struct FStream
    {
        explicit FStream(int32 InLimit, int32 InMinimum, bool bFolded = false)
            : Limit(InLimit), Minimum(InMinimum), bPaper(bFolded) {}

        TArray<FVector> Positions, Normals;
        TArray<FVector2D> XY, ZI, Direction, Kind;
        TArray<FColor> Colours;
        int32 Used = 0;
        int32 Dropped = 0;
        int32 Previous = 0;
        const int32 Limit;
        const int32 Minimum;
        const bool bPaper;

        void Start()
        {
            Used = Dropped = 0;
        }

        int32 Next()
        {
            if (Used == Limit)
            {
                ++Dropped;
                return INDEX_NONE;
            }
            if (Used*6 >= Positions.Num())
            {
                const int32 Count = 6*FMath::Min(Limit, FMath::Max(2*Used, Minimum));
                Positions.SetNumZeroed(Count);
                Colours.SetNumZeroed(Count);
                if (bPaper)
                {
                    Normals.SetNumZeroed(Count);
                }
                else
                {
                    XY.SetNumZeroed(Count);
                    ZI.SetNumZeroed(Count);
                    Direction.SetNumZeroed(Count);
                    Kind.SetNumZeroed(Count);
                }
            }
            return 6 * Used++;
        }

        // The triangle with circumradius 2 encloses the entire unit circle.
        // The shader integrates a smooth profile within that inscribed radius.
        void Volume(const FVector& A, const FVector& B, const FVector& Axis,
                    double WidthA, double WidthB, double BrightA, double BrightB,
                    const FLinearColor& Tint, bool bCloud, double NoiseSeed = 0.,
                    double SmokeLight = 0.)
        {
            if (FMath::Max(BrightA, BrightB) < .0005) return;
            int32 Slot = Next();
            if (Slot == INDEX_NONE) return;
            FVector X, Y;
            Axis.FindBestAxisVectors(X, Y);
            const FVector Radial[] = { 2.*X, -X + 1.732050808*Y, -X - 1.732050808*Y };
            const FColor Colour = Tint.ToFColor(false);
            const FVector2D D = bCloud ? FVector2D(NoiseSeed, NoiseSeed*.436)
                                      : FVector2D(Axis.X, Axis.Y);
            const FVector2D K = bCloud ? FVector2D(SmokeLight, 1.) : FVector2D(Axis.Z, 0.);
            for (int32 End = 0; End < 2; ++End)
            {
                const FVector& Center = End ? B : A;
                const double Width = End ? WidthB : WidthA;
                for (const FVector& R : Radial)
                {
                    Positions[Slot] = 100. * (Center + Width * R);
                    XY[Slot] = FVector2D(R.X, R.Y);
                    ZI[Slot] = FVector2D(R.Z + (bCloud ? (End ? 1. : -1.) : 0.),
                                        End ? BrightB : BrightA);
                    Direction[Slot] = D;
                    Kind[Slot] = K;
                    Colours[Slot] = Colour;
                    ++Slot;
                }
            }
        }

        void Globe(const FVector& P, double Radius, double Bright, const FLinearColor& Tint,
                   double Seed = 0., double Light = 0.)
        {
            const FVector R(0., 0., Radius);
            Volume(P-R, P+R, FVector::UpVector, Radius, Radius, Bright, Bright, Tint, true, Seed, Light);
        }

        void Stroke(const FVector& A, const FVector& B, double WidthA, double WidthB,
                    double BrightA, double BrightB, const FLinearColor& Tint)
        {
            const FVector Delta = B-A;
            if (Delta.SizeSquared() < .000001) return;
            Volume(A, B, Delta.GetSafeNormal(), WidthA, WidthB, BrightA, BrightB, Tint, false);
        }

        void Fold(const FVector& P, const FVector& Across, const FVector& Along,
                  const FVector& Bend, const FLinearColor& Tint)
        {
            int32 Slot = Next();
            if (Slot == INDEX_NONE) return;
            const FColor Colour = Tint.ToFColor(false);
            for (int32 I = -1; I <= 1; ++I)
            {
                const FVector Mid = P + I*Along + FMath::Abs(I)*Bend;
                const FVector N = FVector::CrossProduct(Across, Along + I*Bend).GetSafeNormal();
                for (int32 Side : {-1, 1})
                {
                    Positions[Slot] = 100. * (Mid + Side*Across);
                    Normals[Slot] = N;
                    Colours[Slot] = Colour;
                    ++Slot;
                }
            }
        }

        void Upload(UProceduralMeshComponent* Mesh)
        {
            if (!Mesh) return;
            if (Used == 0)
            {
                Mesh->SetVisibility(false);
                return;
            }
            for (int32 I = Used*6; I < Previous*6; ++I)
            {
                Positions[I] = FVector::ZeroVector;
                Colours[I] = FColor(0,0,0,0);
                if (!bPaper) ZI[I] = FVector2D::ZeroVector;
            }
            Previous = Used;
            const FProcMeshSection* Section = Mesh->GetProcMeshSection(0);
            if (!Section || Section->ProcVertexBuffer.Num() != Positions.Num())
            {
                static const int32 Solid[] = {0,2,1, 3,4,5, 0,1,4, 0,4,3, 1,2,5, 1,5,4, 2,0,3, 2,3,5};
                static const int32 Strip[] = {0,1,2, 2,1,3, 2,3,4, 4,3,5};
                TArray<int32> Triangles;
                const int32 Num = bPaper ? UE_ARRAY_COUNT(Strip) : UE_ARRAY_COUNT(Solid);
                Triangles.Reserve(Positions.Num()/6*Num);
                for (int32 Base = 0; Base < Positions.Num(); Base += 6)
                    for (int32 J = 0; J < Num; ++J)
                        Triangles.Add(Base + (bPaper ? Strip[J] : Solid[J]));
                Mesh->CreateMeshSection(0, Positions, Triangles, Normals,
                                        XY, ZI, Direction, Kind, Colours, {}, false);
            }
            else
            {
                Mesh->UpdateMeshSection(0, Positions, Normals, XY, ZI, Direction, Kind, Colours, {});
            }
            Mesh->SetVisibility(true);
        }
    };

    struct FLamp
    {
        FVector Center;
        FLinearColor Colour;
        double Intensity;
        double Range;
    };

    enum class EStyle : uint8 { Crimson, PearlBloom, Split, Willow };

    struct FShell
    {
        double Burst;
        FVector Center;
        double Speed;
        EStyle Style;
        int32 Stars;
    };

    // Alternating heights and offsets keep the bursts separated from the
    // Esplanade, and visible through the real roof opening from the pitch.
    const FShell Opening[] = {
        {1.05, { 18., -69.,  96.}, 33., EStyle::Crimson, 92},
        {1.22, { 18.,  69.,  96.}, 33., EStyle::Crimson, 92},
        {2.24, { 56.,   0., 125.}, 42., EStyle::PearlBloom, 122},
        {3.32, {-66., -41.,  93.}, 27., EStyle::PearlBloom, 72},
        {3.51, {-66.,  41.,  93.}, 27., EStyle::PearlBloom, 72},
        {4.13, { 61., -86.,  98.}, 31., EStyle::Crimson, 88},
        {4.26, { 61.,  86.,  98.}, 31., EStyle::Crimson, 88},
        {5.03, { 23., -43., 107.}, 31., EStyle::Split, 82},
        {5.07, { 23.,  43., 107.}, 31., EStyle::Split, 82},
        {5.54, { 43.,   0., 131.}, 43., EStyle::Willow, 130}
    };
    const FShell Goal[] = {
        { .64, { 53., -44.,  88.}, 34., EStyle::Crimson, 100},
        { .72, { 53.,  44.,  88.}, 34., EStyle::Crimson, 100},
        {1.44, { 68.,   0., 116.}, 45., EStyle::Split, 132}
    };
    const FShell Trophy[] = {
        {1.15, { 51.,   0., 116.}, 41., EStyle::Willow, 120},
        {2.17, {-55., -74., 104.}, 31., EStyle::Crimson, 92},
        {2.26, {-55.,  74., 104.}, 31., EStyle::Crimson, 92},
        {3.37, { 21., -41., 117.}, 36., EStyle::PearlBloom, 96},
        {3.48, { 21.,  41., 117.}, 36., EStyle::PearlBloom, 96},
        {4.46, { 76.,   0., 134.}, 45., EStyle::Split, 134},
        {5.62, { 25., -86., 101.}, 34., EStyle::Willow, 106},
        {5.71, { 25.,  86., 101.}, 34., EStyle::Willow, 106},
        {6.26, {-54.,   0., 108.}, 36., EStyle::Crimson, 105},
        {7.38, { 32., -75., 116.}, 37., EStyle::PearlBloom, 94},
        {7.56, { 32.,  75., 116.}, 37., EStyle::PearlBloom, 94},
        {7.95, { 67., -34., 101.}, 29., EStyle::Willow, 110},
        {8.04, { 67.,  34., 101.}, 29., EStyle::Willow, 110},
        {8.58, { 43.,   0., 135.}, 47., EStyle::Willow, 150}
    };
}

struct FMunichFireworkBuffers
{
    MunichPyro::FStream Sparks{8192, 1024};
    MunichPyro::FStream Smoke{512, 128};
    MunichPyro::FStream Paper{2048, 1024, true};
    TArray<MunichPyro::FLamp, TInlineAllocator<16>> Lights;

    double Time = 0., Scale = 1., Dark = 0., Moisture = 0., EndFade = 1.;
    FVector Wind = FVector::ZeroVector;
    uint32 Seed = 0;

    void Shell(const MunichPyro::FShell& S, uint32 Id);
    void Jet(const FVector& Base, double Start, double Duration, double Height, uint32 Id);
    void Ribbons(double Start, uint32 Id);
    void Programme(const FMunichFrame& Frame, bool bPitch, bool bFoil);
};

void FMunichFireworkBuffers::Shell(const MunichPyro::FShell& S, uint32 Id)
{
    using namespace MunichPyro;
    const bool bWillow = S.Style == EStyle::Willow;
    const bool bRed = S.Style == EStyle::Crimson;
    const bool bSplit = S.Style == EStyle::Split;
    const double Age = Time - S.Burst;
    const double Rise = FMath::Min(S.Burst, .65 + .0105*(S.Center.Z-50.));
    if (Age < -Rise || Age > (bWillow ? 4.4 : 3.6)) return;

    // Find the local superellipse on the upper ring. The actual membrane
    // spans z=49.25..52.11 m. All ascending heads start above the pillows.
    const double Radius = FMath::Pow(FMath::Pow(FMath::Abs(S.Center.X/78.), 3.2)
                                 + FMath::Pow(FMath::Abs(S.Center.Y/62.), 3.2), -1./3.2);
    const FVector Base(S.Center.X*Radius, S.Center.Y*Radius, 52.24);
    const FVector Origin = S.Center + (.26*Rise)*Wind;
    const FLinearColor Tint = bRed ? Red : bWillow ? Gold : White;
    const double Phase = Rand(Id)*2.*UE_DOUBLE_PI;
    auto Ascent = [&](double FromStart)
    {
        const double A = FMath::Clamp(FromStart/Rise, 0., 1.);
        const double T = A*(1.53-.53*A);
        return Base + (Origin-Base)*T + FVector(.72*FMath::Sin(6.*A+Phase),
                        .75*FMath::Cos(4.*A+Phase), 7.)*(A*(1.-A));
    };

    // Comet tails break into grains trailing the rising heads. Both grains
    // and smoke continue moving after their parent has opened.
    if (Age < 1.7)
    {
        const double Travel = Age+Rise;
        if (Age < 0.)
        {
            Sparks.Globe(Ascent(Travel), 1.24, Scale*26., Pearl);
            Sparks.Globe(Ascent(Travel), 3.1, Scale*1.22, Amber);
        }
        const double Width = .39 + .12*Moisture;
        for (int32 J = 0; J < 15; ++J)
        {
            const double A = J*.052;
            const double B = (J+1)*.052;
            if (B < Age || A >= Travel) continue;
            const double Bright = Scale*10.*FMath::Exp(-5.35*A);
            Sparks.Stroke(Ascent(Travel-B)+Wind*(B*.32),
                          Ascent(Travel-A)+Wind*(A*.32), Width, Width,
                          Bright*.76, Bright, Mix(Pearl, Amber, Smooth(0., .66, A)));
        }
        for (int32 J = 0; J < 82; ++J)
        {
            const uint32 K = Id + 271u*J;
            const double Emitted = Rand(K)*Rise;
            const double T = Travel-Emitted;
            const double Life = .26+.55*Rand(K+1);
            if (T <= 0. || T >= Life) continue;
            const double Az = 2.*UE_DOUBLE_PI*Rand(K+2);
            const FVector V(1.3*FMath::Cos(Az), 1.3*FMath::Sin(Az), 4.8*Rand(K+3));
            const FVector P = Ascent(Emitted) + Flight(V, 1.6, T, Wind);
            Sparks.Globe(P, .21+.23*Rand(K+4), Scale*8.*(1.-T/Life), Amber);
        }
        for (int32 J = 0; J < 17; ++J)
        {
            const uint32 K = Id + 431u*J;
            const double Emitted = (J+Rand(K)*.75)*Rise/17.;
            const double T = Travel-Emitted;
            if (T <= 0. || T >= 1.68) continue;
            const FVector Eddy(.58*FMath::Sin(Phase+J), .49*FMath::Cos(Phase+J), .80);
            const FVector Center = Ascent(Emitted) + T*(Wind*.53+Eddy);
            const double Light = .11+.45*(1.-Dark)+.73*FMath::Exp(-3.*T);
            Smoke.Globe(Center, .62+T*(2.2+Rand(K+1)),
                EndFade*.28*(1.-T/1.68), Mix(White, Amber, .39), Rand(K+2)*72., Light);
        }
    }
    if (Age < 0.) return;

    // A brief, spatially limited light also reaches the roof. Pulse energy
    // decays smoothly; nothing ever writes to exposure or global light state.
    const double Flash = FMath::Exp(-7.3*Age);
    if (Age < .68)
    {
        Sparks.Globe(Origin, 6.+Age*6., Scale*34.*Flash, Pearl);
        Sparks.Globe(Origin, 19.+Age*19., Scale*2.7*Flash, Mix(Tint, Pearl, .23));
        Lights.Add(FLamp{Origin, Mix(Tint, Pearl, .46), 17800.*Flash*EndFade, 132.});
    }

    const double Decay = 1.-Smooth(.41, bWillow ? 4.35 : 3.55, Age);
    for (int32 I = 0; I < 18; ++I)
    {
        const uint32 K = Id + 2897u*I;
        const double A = 2.*UE_DOUBLE_PI*Rand(K);
        const FVector Drift(12.*FMath::Cos(A), 12.*FMath::Sin(A), 17.*Rand(K+1)-5.);
        const FVector P = Origin + Flight(Drift, .92, Age, Wind, -1.3);
        const double Bright = .095+.55*(1.-Dark)+1.75*FMath::Exp(-2.65*Age);
        const double Density = (.126+.027*Moisture)*EndFade*Decay*Smooth(0., .38, Age);
        Smoke.Globe(P, (1.35+5.4*Rand(K+2))*(1.+Age*.51), Density,
                    Mix(White, Tint, .18+.66*Flash), Rand(K+3)*97., Bright);
    }

    for (int32 I = 0; I < S.Stars; ++I)
    {
        const uint32 K = Id + 65537u*I;
        const double T = Age - .054*Rand(K);
        const double Lifetime = (bWillow ? 2.52+1.44*Rand(K+1) : 1.10+1.11*Rand(K+1))
                              * (1.-.112*Moisture);
        if (T < 0. || T > Lifetime) continue;
        const double Normalized = T/Lifetime;
        const bool bCore = (I%5==0);
        const double Size = Rand(K+2);
        const double Z = 2.*((I+Rand(K+3))/S.Stars)-1.;
        const double Az = Phase + 2.39996322973*I + .154*Rand(K+4);
        const double XY = FMath::Sqrt(FMath::Max(0.,1.-Z*Z));
        const FVector Direction(FMath::Cos(Az)*XY, FMath::Sin(Az)*XY, Z);
        const double Speed = S.Speed*(bCore ? .34+.27*Size : .84+.26*Size);
        const FVector Velocity = Speed*Direction + FVector(0., 0., bWillow ? 6.7 : 2.2);
        const double Drag = .86+.42*Rand(K+5)+.14*Moisture;
        const double Spin = Rand(K+6)*2.*UE_DOUBLE_PI;
        const FVector Lateral(-Direction.Y, Direction.X, 0.);
        auto Path = [&](double Seconds)
        {
            const double Drift = .42*Seconds*FMath::Sin(Spin+Seconds*3.8);
            return Origin + Flight(Velocity, Drag, Seconds, Wind) + Lateral*Drift;
        };
        const FVector Head = Path(T);
        const double Height = Smooth(54., 64., Head.Z);
        if (Height <= 0.) continue;
        const double Flicker = FMath::Sin(Spin+T*(16.+8.*Rand(K+7)));
        const double Burn = Scale*(1.-Smooth(.53, 1., Normalized))*Height*
                            (.74+.26*Flicker)*(.74+.43*Size);
        const FLinearColor Edge = bCore ? (bRed ? Pearl : Red) : Tint;
        const FLinearColor Tip = Mix(Edge, bWillow ? Amber : Pearl, .31*Normalized);
        const FLinearColor Tail = Mix(Edge, bWillow ? Amber : Gold, bRed&&!bCore ? .08 : .48);
        const double Extent = bWillow ? 1.12 : bSplit ? .54 : .47;
        const double Suffix = FMath::Min(T, Extent*(.74+.33*Rand(K+8)));
        const int32 Steps = bWillow ? 5 : 3;
        const double Width = .30+.14*Size;
        FVector Previous = Head;
        double PreviousIntensity = 9.2*Burn;
        double PreviousWidth = Width;
        for (int32 J = 1; J <= Steps; ++J)
        {
            const double A = static_cast<double>(J)/Steps;
            const double Span = Suffix*A;
            const FVector P = Path(T-Span) + Span*.35*Wind;
            const double Bright = 9.2*Burn*FMath::Square(1.-A);
            const double Thickness = Width*(1.-.41*A);
            Sparks.Stroke(Previous, P, PreviousWidth, Thickness, PreviousIntensity, Bright,
                          Mix(Tip, Tail, A));
            Previous = P;
            PreviousWidth = Thickness;
            PreviousIntensity = Bright;
        }
        Sparks.Globe(Head, .67+.34*Size, 17.*Burn, Tip);
        if (bWillow || (I%3==1))
        {
            // Discrete grains keep the fine trailing ends visible after the
            // brighter filament has thinned. Their phases are independent.
            const int32 Count = bWillow ? 3 : 1;
            for (int32 J = 0; J < Count; ++J)
            {
                const double GrainAge = Suffix*(.32+.94*Rand(K+13+J));
                if (GrainAge >= T) continue;
                const FVector P = Path(T-GrainAge) + GrainAge*(.44*Wind +
                    FVector(.54*FMath::Sin(Spin+J), .56*FMath::Cos(Spin+J), -1.4*GrainAge));
                const double Glint = FMath::Square(FMath::Sin(T*11.5+Spin+7.*J));
                Sparks.Globe(P, .38+.17*Size, 8.8*Burn*Glint, Mix(Pearl, Tail, .56));
            }
        }
        if (!bSplit || I%3 != 0) continue;
        const double Fork = .48+.31*Rand(K+30);
        if (T <= Fork) continue;
        const FVector Branch = Path(Fork);
        for (int32 J = 0; J < 5; ++J)
        {
            const double A = Spin + 2.*UE_DOUBLE_PI*J/5.;
            const FVector V = 9.6*Direction +
                FVector(10.*FMath::Cos(A), 10.*FMath::Sin(A), 17.*Rand(K+35+J)-8.);
            const double SinceFork = T-Fork;
            const FVector P = Branch + Flight(V, 1.68, SinceFork, Wind);
            const FVector Q = Branch + Flight(V, 1.68, FMath::Max(0., SinceFork-.22), Wind);
            const double Glow = Burn*(1.-Smooth(.36,.93,SinceFork));
            Sparks.Stroke(Q, P, .14, .24, 0., 6.7*Glow, Amber);
            Sparks.Globe(P, .53, 13.6*Glow, Gold);
        }
    }
}

void FMunichFireworkBuffers::Jet(const FVector& Base, double Start, double Duration, double Height, uint32 Id)
{
    using namespace MunichPyro;
    const double Age = Time-Start;
    if (Age < 0. || Age >= Duration+1.74) return;
    const double Energy = Smooth(0.,.074,Age)*(1.-Smooth(Duration,Duration+.14,Age));
    const bool bWarm = (Id&1u) != 0u;
    const FLinearColor Tint = bWarm ? Gold : Pearl;
    const double Strength = Energy*Scale*(1.+.18*FMath::Sin(Age*28.5));
    Sparks.Globe(Base+FVector(0.,0.,.32), 1.28, Strength*8.2, Tint);
    Sparks.Stroke(Base, Base+FVector(0.,0.,.86*Height), .27, .62, 16.*Strength, 0., Tint);
    if (Energy > .01)
    {
        Lights.Add(FLamp{Base+FVector(0.,0.,1.69), Tint, 188.*Energy*EndFade, 15.});
    }
    const FVector LocalWind = .23*Wind;
    const int32 Grains = FMath::CeilToInt(142.*Duration);
    for (int32 I = 0; I < Grains; ++I)
    {
        const uint32 K = Id + I*1793u;
        const double T = Age-Duration*(I+Rand(K))/Grains;
        const double Life = (.51+.79*Rand(K+1))*(1.-.14*Moisture);
        if (T < 0. || T >= Life) continue;
        const double Phase = 2.*UE_DOUBLE_PI*Rand(K+2);
        const double Launch = (.56+.68*Rand(K+3))*FMath::Sqrt(2.*9.81*Height);
        const double Edge = .27+2.58*Rand(K+4);
        const FVector V(Edge*FMath::Cos(Phase), Edge*FMath::Sin(Phase), Launch);
        const FVector P = Base + Flight(V, .66, T, LocalWind);
        const FVector Q = Base + Flight(V, .66, FMath::Max(0.,T-.018-.061*Rand(K+5)), LocalWind);
        const double Fade = Scale*(1.-Smooth(.5,1.,T/Life))*(.76+.23*FMath::Sin(14.*T+Phase));
        const FLinearColor Color = Mix(Pearl, Amber, .63*T/Life+.28*Rand(K+6));
        const double Width = .031+.044*Rand(K+7);
        Sparks.Stroke(Q, P, .48*Width, Width, .62*Fade, 9.6*Fade, Color);
        Sparks.Globe(P, Width*1.52, 13.*Fade, Color);
    }
    for (int32 I = 0; I < 9; ++I)
    {
        const uint32 K = Id + I*719u;
        const double T = Age-Rand(K)*Duration;
        if (T < 0. || T >= 1.72) continue;
        const FVector Eddy(.42*FMath::Sin(1.*I), .45*FMath::Cos(1.*I), 2.3+Rand(K+1)*1.7);
        const FVector P = Base + T*(LocalWind+Eddy);
        Smoke.Globe(P, .36+T*(.70+.52*Rand(K+2)), EndFade*.276*(1.-T/1.72),
                    Mix(White, Pearl, .65), Rand(K+3)*78., .38+.34*(1.-Dark)+1.26*Energy);
    }
}

void FMunichFireworkBuffers::Ribbons(double Start, uint32 Id)
{
    using namespace MunichPyro;
    // Trophy only. Tumble folded, two-sided red/white/gold fragments from the
    // perimeter of the central presentation area, then settle onto the grass.
    const double Age = Time-Start;
    if (Age < 0. || Age >= 6.9) return;
    for (int32 I = 0; I < 896; ++I)
    {
        const uint32 K = Id + 1747u*I;
        const double T = Age-.81*Rand(K);
        const double Size = EndFade*(1.-Smooth(4.55,5.92,T));
        if (T < 0. || Size <= .01) continue;
        const FVector Base((I&1) ? -9. : 9., (I&2) ? -6. : 6., .41);
        const FVector V(42.*Rand(K+1)-21., 43.*Rand(K+2)-21., 14.+17.*Rand(K+3));
        const double Spin = 2.*UE_DOUBLE_PI*Rand(K+4);
        // Stop lateral motion just above the highest paint. Refine the
        // descending root of Flight so every frame rate uses the same pose.
        const double Root = (V.Z+6.8/1.68+(.41-.016)*1.68)/6.8;
        double Landing = Root;
        if (T > Root-.06)
            for (int32 J=0; J<5; ++J)
                Landing = Root - (V.Z+6.8/1.68)*FMath::Exp(-1.68*Landing)/6.8;
        const double Moving = FMath::Min(T, Landing);
        const double Phase = Spin+Moving*(4.+6.*Rand(K+5));
        FVector P = Base + Flight(V, 1.68, Moving, Wind*.47, 6.8);
        // Fade the oscillation against the ballistic height. Clamping the
        // clock while a positive flutter is still active leaves paper aloft.
        const double Settle = Smooth(.035, .83, P.Z);
        P += FVector(.53*FMath::Sin(Phase), .39*FMath::Cos(Phase), .194*Settle*FMath::Sin(1.4*Phase));
        const double Flutter = Smooth(.03,.72,P.Z);
        const double Angle = Spin + Moving*(4.1+3.2*Rand(K+6));
        const double Roll = FMath::Sin(Phase)*1.52*Flutter;
        const FVector U(FMath::Cos(Angle), FMath::Sin(Angle), 0.);
        const FVector W(-U.Y*FMath::Cos(Roll), U.X*FMath::Cos(Roll), FMath::Sin(Roll));
        const FVector N = FVector::CrossProduct(U, W);
        const bool bRibbon = I%12 == 0;
        const double Width = (.017+.038*Rand(K+7))*(bRibbon ? .69 : 1.);
        const double Length = (.054+.101*Rand(K+8))*(bRibbon ? 1.92 : 1.);
        if (T >= Landing)
        {
            const double AtRest = (1.-Smooth(4.55,5.92,Landing))*
                (1.-Smooth(12.42,13.,Start+.81*Rand(K)+Landing));
            const double Ratio = FMath::Min(1., Size/FMath::Max(.000001,AtRest));
            const FVector XY(P.X,P.Y,0.);
            FPaperFootprint Contact{XY,U,W,XY,Width*AtRest,Length*AtRest};
            const double FloorZ = Contact.Surface()+.0006;
            P = Contact.Pivot + (XY-Contact.Pivot)*Ratio;
            P.Z = FMath::Max(FloorZ, .016-(T-Landing)*4.);
        }
        // Reflective red paper, brushed gold foil and warm white tissue.
        // Keep hue independent of the launcher quadrant and stable on seek.
        const double Dye = Rand(K+9);
        const double Shade = Rand(K+10);
        const FLinearColor Tint = Dye < .44 ?
            Mix(FLinearColor(.39f,.002f,.010f), FLinearColor(.82f,.007f,.019f), Shade) :
            Dye < .74 ?
            Mix(FLinearColor(.71f,.273f,.019f), FLinearColor(.97f,.56f,.087f), Shade) :
            Mix(FLinearColor(.62f,.555f,.452f), FLinearColor(.935f,.902f,.829f), Shade);
        Paper.Fold(P, U*(Size*Width), W*(Size*Length), N*(Size*Length*.32*Flutter), Tint);
    }
}

void FMunichFireworkBuffers::Programme(const FMunichFrame& Frame, bool bPitch, bool bFoil)
{
    using namespace MunichPyro;
    Sparks.Start();
    Smoke.Start();
    Paper.Start();
    Lights.Reset();
    Time = Frame.CueSeconds;
    Dark = FMath::Clamp(static_cast<double>(Frame.Darkness), 0., 1.);
    Moisture = Frame.Weather == EMunichWeather::Rain ? 1. :
               Frame.Weather == EMunichWeather::Snow ? .65 : 0.;
    Wind = FVector(Frame.Wind.X, Frame.Wind.Y, 0.).GetClampedToMaxSize(1250.)*.01;
    Seed = 120037u + 331u*static_cast<uint32>(Frame.CueSerial);
    const bool bTrophy = Frame.Cue == EMunichCue::Trophy;
    const bool bGoal = Frame.Cue == EMunichCue::Goal;
    const double End = bTrophy ? 13. : bGoal ? 5. : 9.;
    EndFade = 1.-Smooth(End-.58,End,Time);
    Scale = (1.+.66*(1.-Dark))*(1.-.085*Moisture)*EndFade;
    if (bPitch)
    {
        // The four pairs stand immediately behind the perimeter LED runs,
        // clear of camera tripods, player boxes, screens and goal packages.
        for (int32 I = 0; I < 8; ++I)
        {
            const FVector Base((I&1 ? -1. : 1.)*(I&2 ? 43.5 : 31.),
                               (I&4 ? -39.36 : 39.36), 1.18);
            const double Offset = (I&2 ? .165 : 0.) + (I&1 ? .056 : 0.);
            const uint32 Id = Seed + I*22037u;
            if (bGoal)
            {
                Jet(Base, Offset, .62, 9.1, Id);
                Jet(Base, 1.04-Offset, .38, 6.9, Id+391u);
            }
            else if (bTrophy)
            {
                Jet(Base, Offset, 1.65, 10.1, Id);
                Jet(Base, 3.2-Offset, 1.27, 8.8, Id+391u);
                Jet(Base, 7.40+Offset, 1.67, 11.4, Id+717u);
            }
            else
            {
                Jet(Base, Offset*3., .88, 8.6, Id);
                Jet(Base, 2.32-Offset*3., .78, 9.9, Id+391u);
                Jet(Base, 4.92+Offset, 1.11, 11.2, Id+717u);
            }
        }
    }
    if (bTrophy && bFoil)
    {
        Ribbons(1.15, Seed);
        Ribbons(6.50, Seed+87671u);
    }
    uint32 Id = Seed + 8903u;
    if (bGoal)
    {
        for (const FShell& S : Goal) Shell(S, Id += 188339u);
    }
    else if (bTrophy)
    {
        for (const FShell& S : Trophy) Shell(S, Id += 188339u);
    }
    else
    {
        for (const FShell& S : Opening) Shell(S, Id += 188339u);
    }
}

void AMunichFireworks::ReleaseShow()
{
    if (!Buffers && !Fire && !Mist && !Foil && Pulses.IsEmpty()) return;
    for (UPointLightComponent* Light : Pulses)
    {
        if (IsValid(Light)) Light->DestroyComponent();
    }
    Pulses.Reset();
    for (UProceduralMeshComponent* Mesh : {Fire.Get(), Mist.Get(), Foil.Get()})
    {
        if (IsValid(Mesh)) Mesh->DestroyComponent();
    }
    Fire = nullptr;
    Mist = nullptr;
    Foil = nullptr;
    Buffers.Reset();
    ActiveSparkPrisms = ActiveSmokeVolumes = ActiveConfetti = ActivePulseLights = DroppedPrisms = 0;
}

void AMunichFireworks::ApplyFrame(const FMunichFrame& Frame)
{
    const double End = Frame.Cue == EMunichCue::Opening ? 9. :
                       Frame.Cue == EMunichCue::Goal ? 5. :
                       Frame.Cue == EMunichCue::Trophy ? 13. : 0.;
    if (!(Frame.CueSeconds >= 0. && Frame.CueSeconds < End) || !SparkMaterial || !GetWorld())
    {
        ReleaseShow();
        return;
    }
    if (!Buffers) Buffers = MakeShared<FMunichFireworkBuffers>();
    Buffers->Programme(Frame, bPitchEffects, bTrophyFoil && PaperMaterial != nullptr);
    auto Send = [this](TObjectPtr<UProceduralMeshComponent>& Mesh, MunichPyro::FStream& Stream,
                       UMaterialInterface* Material, int32 Priority)
    {
        if (!Material || Stream.Used == 0)
        {
            if (IsValid(Mesh)) Mesh->SetVisibility(false);
            return;
        }
        if (!IsValid(Mesh))
        {
            Mesh = NewObject<UProceduralMeshComponent>(this, NAME_None, RF_Transient);
            Mesh->SetupAttachment(GetRootComponent());
            Mesh->SetMobility(EComponentMobility::Movable);
            Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Mesh->SetGenerateOverlapEvents(false);
            Mesh->SetCanEverAffectNavigation(false);
            Mesh->SetCastShadow(false);
            Mesh->SetReceivesDecals(false);
            Mesh->SetVisibleInRayTracing(false);
            Mesh->SetTranslucentSortPriority(Priority);
            Mesh->SetMaterial(0, Material);
            Mesh->RegisterComponent();
        }
        Stream.Upload(Mesh);
    };
    Send(Fire, Buffers->Sparks, SparkMaterial, 3);
    Send(Mist, Buffers->Smoke, SmokeMaterial, 2);
    Send(Foil, Buffers->Paper, PaperMaterial, 0);

    // At most four dynamic lights even at the finale. Take the strongest
    // pulses, switch off unused slots immediately, and reuse them on re-entry.
    auto& Lights = Buffers->Lights;
    Lights.Sort([](const MunichPyro::FLamp& A, const MunichPyro::FLamp& B)
                { return A.Intensity > B.Intensity; });
    ActivePulseLights = bPulseLighting ? FMath::Min(4, Lights.Num()) : 0;
    Pulses.RemoveAll([](const TObjectPtr<UPointLightComponent>& Item){ return !IsValid(Item.Get()); });
    while (Pulses.Num() < ActivePulseLights)
    {
        auto* Light = NewObject<UPointLightComponent>(this, NAME_None, RF_Transient);
        Light->SetupAttachment(GetRootComponent());
        Light->SetMobility(EComponentMobility::Movable);
        Light->SetIntensityUnits(ELightUnits::Candelas);
        Light->SetCastShadows(false);
        Light->SetAffectTranslucentLighting(false);
        Light->SetVolumetricScatteringIntensity(.17f);
        Light->SetIntensity(0.f);
        Light->RegisterComponent();
        Pulses.Add(Light);
    }
    for (int32 I = 0; I < Pulses.Num(); ++I)
    {
        auto* Light = Pulses[I].Get();
        if (I >= ActivePulseLights)
        {
            Light->SetIntensity(0.f);
            Light->SetVisibility(false);
            continue;
        }
        const MunichPyro::FLamp& Lamp = Lights[I];
        Light->SetRelativeLocation(Lamp.Center*100.);
        Light->SetAttenuationRadius(static_cast<float>(Lamp.Range*100.));
        Light->SetSourceRadius(static_cast<float>(Lamp.Range*1.74));
        Light->SetLightColor(Lamp.Colour);
        Light->SetIntensity(static_cast<float>(Lamp.Intensity));
        Light->SetVisibility(true);
    }
    ActiveSparkPrisms = Buffers->Sparks.Used;
    ActiveSmokeVolumes = Mist ? Buffers->Smoke.Used : 0;
    ActiveConfetti = Buffers->Paper.Used;
    const int32 Excess = Buffers->Sparks.Dropped + Buffers->Smoke.Dropped + Buffers->Paper.Dropped;
    if (Excess > 0 && DroppedPrisms == 0)
        UE_LOG(LogTemp, Warning, TEXT("MA Fireworks capacity reached at %.3fs, dropped %d"), Frame.CueSeconds, Excess);
    DroppedPrisms = Excess;
}
