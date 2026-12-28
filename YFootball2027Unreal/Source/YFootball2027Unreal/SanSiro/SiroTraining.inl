// The two _Live training grounds have the same 105 m pitch at the local origin.
// Coordinates below are UE centimetres, +Y south. Keep the path math engine-free
// so the FBX shoe and clearance check can exercise the actual shipping trajectory.
#include <cmath>

namespace SiroPractice54
{
    constexpr double Tau = 6.283185307179586;
    constexpr double Stride = 202.; // root displacement, A_Move_Jog samples 0..42

    struct FPath
    {
        double X, Y, TX, TY, Metric, Curvature;
    };

    inline FPath Path(double Angle, double Side, double Lane)
    {
        // A flattened oval keeps the straights broad without a curvature jump
        // at the turn. The two rows follow concentric curves, not a rigid raft.
        const double A = (4300. + Lane) * Side, B = 2500. + Lane;
        const double S = std::sin(Angle), C = std::cos(Angle);
        const double DX = A*C, DY = -B*S*(.24 + 1.14*S*S);
        const double DDX = -A*S, DDY = -B*C*(.24 + 3.42*S*S);
        const double M = std::sqrt(DX*DX + DY*DY);
        return {A*S, B*C*(1. + .38*S*S), DX/M, DY/M, M, (DX*DDY - DY*DDX)/(M*M*M)};
    }

    inline double Pace(double Demand, double Rain, double Snow, double Darkness)
    {
        return (278. + 22.*Demand) * (1. - .08*Rain - .14*Snow - .065*Darkness);
    }

    struct FGroup
    {
        double Angle = 0., Speed = 0.;
        double Advance(double Dt, double Target)
        {
            if (Speed == 0.) Speed = Target;
            const double Blend = 1. - std::exp(-2.*Dt);
            const double Travel = Target*Dt + (Speed - Target)*Blend*.5;
            Speed += (Target - Speed)*Blend;
            const double Mid = Angle + .5*Travel / Path(Angle, 1., 0.).Metric;
            const double Delta = Travel / Path(Mid, 1., 0.).Metric;
            Angle = std::fmod(Angle + Delta, Tau);
            return Delta;
        }
    };

    inline double Falloff(double Value, double Start, double End)
    {
        if (Value <= Start) return 1.;
        if (Value >= End) return 0.;
        const double T = (Value - Start)/(End - Start);
        return 1. - T*T*(3. - 2.*T);
    }

    inline double Chalk(double X, double Y)
    {
        X = std::abs(X);
        Y = std::abs(Y);
        // Only the halfway and penalty-area lines intersect either running lane.
        double D = X;
        if (Y < 2030.) D = std::fmin(D, std::abs(X - 3600.));
        if (X > 3586.) D = std::fmin(D, std::abs(Y - 2016.));
        return 1.6 * Falloff(D, 10.6, 16.);
    }

    struct FStep
    {
        double X, Y, Z, Heading, Lean;
    };

    struct FGait
    {
        double Side = 1., Lane = 0., Length = 1., Width = 1., Angle = 0., Phase = 0.;

        FStep Advance(double Delta, double Dt)
        {
            const FPath Mid = Path(Angle + Delta*.5, Side, Lane);
            const double Travel = Delta*Mid.Metric;
            Angle = std::fmod(Angle + Delta, Tau);
            Phase = std::fmod(Phase + Travel / (Stride*Length), 1.);
            const FPath P = Path(Angle, Side, Lane);
            const double Speed = Dt > 0. ? Travel/Dt : 0.;
            const double Lean = std::atan(.74*Speed*Speed*P.Curvature/981.);
            // Shoe centres relative to the locked root at the two plant keys.
            // Compensate for the turning frame while a foot is loaded. Release
            // through flight rather than snapping the other shoe to the turf.
            const int Plant = int(std::floor(2.*Phase + .5));
            const double Local = Phase - .5*Plant;
            const double Support = Falloff(std::abs(Local), .15, .235);
            const double Along = Local*Stride*Length;
            const double Across = (Plant == 1 ? -12.5 : 12.5)*Width;
            const double DX = -P.Curvature*Along*Across*Support;
            const double DY = P.Curvature*Along*(7.7*Length - .5*Along)*Support;
            const double X = P.X + DX*P.TX + DY*P.TY;
            const double Y = P.Y + DX*P.TY - DY*P.TX;
            double Lift = 0.;
            for (int I = 0; I < 4; ++I)
            {
                const double Foot = (7.8*I - 4.)*Length - Along;
                Lift = std::fmax(Lift, Chalk(X + Foot*P.TX + Across*P.TY,
                                            Y + Foot*P.TY - Across*P.TX));
            }
            const double Z = .08 + Support*(Lift - Across*std::sin(Lean) + 4.*Width*std::abs(Lean));
            return {X, Y, Z, std::atan2(P.TY,P.TX) - Tau*.25, Lean};
        }
    };
}

#include "Animation/AnimSingleNodeInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

struct FSiroPractice
{
    struct FRunner
    {
        TWeakObjectPtr<USkeletalMeshComponent> Body;
        SiroPractice54::FGait Gait;
        double Duration = 0., Pending = 1.;
    };

    SiroPractice54::FGroup Group;
    TArray<FRunner> Team;
    TArray<TWeakObjectPtr<UMaterialInstanceDynamic>> Cloth;
    float Damp = -1.f;
    bool bAudit = false;
    double Seconds = 0.;
    int32 LastSample = -1;

    void Bind(AActor& Part)
    {
        if (!Part.ActorHasTag(TEXT("SiroPractice"))) return;
        auto* Body = Part.FindComponentByClass<USkeletalMeshComponent>();
        auto* Node = Body ? Body->GetSingleNodeInstance() : nullptr;
        if (!Node || FMath::Abs(Node->GetLength() - .7f) > .002f)
        {
            UE_LOG(LogTemp, Error, TEXT("SIRO PRACTICE invalid jog on %s"), *Part.GetName());
            return;
        }
        const bool West = Part.ActorHasTag(TEXT("SiroPracticeWest"));
        if (Team.IsEmpty())
        {
            Group.Angle = std::asin((West ? -1400. : 900.)/4300.);
            bAudit = FParse::Param(FCommandLine::Get(), TEXT("SS54FlowAudit"));
        }
        auto& R = Team.AddDefaulted_GetRef();
        R.Body = Body;
        R.Duration = Node->GetLength();
        auto& G = R.Gait;
        G.Side = West ? -1. : 1.;
        G.Lane = Part.ActorHasTag(TEXT("SiroPracticeOuter")) ? 85. : -85.;
        G.Angle = std::asin(G.Side*Part.GetActorLocation().X / (4300. + G.Lane));
        G.Length = Part.GetActorScale3D().Y;
        G.Width = Part.GetActorScale3D().X;
        G.Phase = Body->GetPosition()/R.Duration;
        Body->SetComponentTickEnabled(false);
        Body->SetCanEverAffectNavigation(false);
        for (const FName Slot : {FName(TEXT("Kit")), FName(TEXT("Skin")), FName(TEXT("Boot")), FName(TEXT("Hair"))})
        {
            const int32 Index = Body->GetMaterialIndex(Slot);
            if (Index != INDEX_NONE)
                if (auto* M = Body->CreateDynamicMaterialInstance(Index)) Cloth.Add(M);
        }
        UE_LOG(LogTemp, Display, TEXT("SIRO PRACTICE bind n=%d phase=%.3f stride=%.2f lane=%.0f"),
               Team.Num(), G.Phase, SiroPractice54::Stride*G.Length, G.Lane);
    }

    void Run(double Dt, float Demand, float Rain, float Snow, float Darkness)
    {
        if (Team.IsEmpty() || Dt <= 0.) return;
        Seconds += Dt;
        const double Delta = Group.Advance(Dt, SiroPractice54::Pace(Demand,Rain,Snow,Darkness));
        const float Wet = FMath::Clamp(Rain + .29f*Snow, 0.f, 1.f);
        if (FMath::Abs(Wet - Damp) > .004f)
        {
            Damp = Wet;
            for (const auto& M : Cloth)
                if (M.IsValid()) M->SetScalarParameterValue(TEXT("Wetness"), Wet);
        }
        FVector Eye = FVector::ZeroVector;
        FRotator View = FRotator::ZeroRotator;
        if (auto* First = Team[0].Body.Get())
            if (auto* PC = First->GetWorld()->GetFirstPlayerController()) PC->GetPlayerViewPoint(Eye, View);
        int32 Evaluated = 0;
        const bool Sample = bAudit && int32(Seconds*6.) != LastSample;
        for (auto& R : Team)
        {
            auto* Body = R.Body.Get();
            if (!Body) continue;
            const auto Pose = R.Gait.Advance(Delta, Dt);
            const FVector At(Pose.X, Pose.Y, Pose.Z);
            const double Dist = FVector::Dist(At, Eye);
            // The route and phase always advance, even while no bones are evaluated.
            const bool Visible = Dist < (Body->IsVisible() ? 26000. : 25000.);
            if (Visible != Body->IsVisible())
            {
                Body->SetVisibility(Visible);
                R.Pending = 1.;
            }
            R.Pending += Dt;
            if (!Visible) continue;
            const double Interval = Dist < 5300. ? 0. : Dist < 12500. ? 1./24. : 1./12.;
            if (R.Pending + .00001 < Interval) continue;
            R.Pending = Interval > 0. ? std::fmod(R.Pending + .00001, Interval) : 0.;
            Body->SetWorldLocationAndRotation(At, FRotator(FMath::RadiansToDegrees(Pose.Lean),
                                              FMath::RadiansToDegrees(Pose.Heading), 0.));
            Body->SetPosition(float(R.Gait.Phase*R.Duration), false);
            Body->TickAnimation(0.f, false);
            Body->RefreshBoneTransforms();
            ++Evaluated;
        }
        if (Sample)
        {
            LastSample = int32(Seconds*6.);
            const auto& G = Team[0].Gait;
            const auto P = SiroPractice54::Path(G.Angle,G.Side,G.Lane);
            UE_LOG(LogTemp, Display, TEXT("SIRO PRACTICE t=%.3f count=%d eval=%d pace=%.2f wet=%.3f leader=%.1f,%.1f phase=%.3f"),
                   Seconds, Team.Num(), Evaluated, Group.Speed, Damp, P.X, P.Y, G.Phase);
        }
    }
};
