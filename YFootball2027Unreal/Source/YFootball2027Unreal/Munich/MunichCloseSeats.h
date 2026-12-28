#pragma once

#include "Munich/MunichEnvironment.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"

// Runtime indexing only. A ticket always belongs to exactly one ISM. All
// close meshes use +X as their pitch-facing axis. FanRow's imported rotation
// is kept intact when its ticket is returned to the distant bank.
class FMunichCloseSeats
{
    static constexpr int32 Dyes = 6;
    static constexpr int32 Poses = 3;
    static constexpr int32 Portraits = Poses * 2;
    static constexpr int32 Banks = Dyes * Poses;
    static constexpr int32 Limit = 288;
    static constexpr int32 Channels = 8;
    using FSections = TArray<TObjectPtr<UInstancedStaticMeshComponent>>;

    struct FTicket
    {
        int32 Group;
        int32 Slot;
        float Jitter;
        int32 NearMesh = INDEX_NONE;
    };
    struct FCandidate
    {
        int32 Ticket;
        double Score;
    };

    TArray<FTicket> Tickets;
    TArray<int32> Occupants[Banks + Portraits];
    TMap<FIntPoint, TArray<int32>> Grid;
    TMap<int32, FTransform> Active;
    FVector LastEye = FVector::ZeroVector;
    float LastStrength = -1.f;
    bool bSampled = false;
    bool bViewing = false;

    static FIntPoint Cell(double X, double Y)
    {
        return FIntPoint(FMath::FloorToInt(X / 1160.), FMath::FloorToInt(Y / 1160.));
    }
    static float Seed(int32 Id)
    {
        uint32 Value = static_cast<uint32>(Id + 23) * 747796405u + 2891336453u;
        Value = ((Value >> ((Value >> 28u) + 4u)) ^ Value) * 277803737u;
        return static_cast<float>(((Value >> 22u) ^ Value) & 65535u) / 65536.f;
    }

public:
    // Called only alongside a complete rebuild of the distant banks.
    void Reset(int32 Count, FSections& Close)
    {
        for (auto& List : Occupants) List.Reset();
        for (auto& Group : Close) if (Group) Group->ClearInstances();
        Active.Reset();
        Grid.Reset();
        Tickets.Reset(Count);
        bSampled = false;
    }

    void Bind(const FVector4& Mark, int32 Group, double Jitter)
    {
        const int32 Id = Tickets.Num();
        const int32 Slot = Occupants[Group].Add(Id);
        Tickets.Add(FTicket{Group, Slot, static_cast<float>(Jitter)});
        Grid.FindOrAdd(Cell(Mark.X, Mark.Y)).Add(Id);
    }

    int32 Select(AMunichLayer& Owner, const FMunichFrame& Frame, const TArray<FVector4>& Seats,
                 const FSections& Far, FSections& Close, const TArray<TObjectPtr<UStaticMesh>>& Models,
                 UMaterialInterface* Surface, float Strength)
    {
        const bool bComplete = Surface && (Models.Num() == Poses || Models.Num() == Portraits)
            && Models[0] && Models[1] && Models[2]
            && (Models.Num() == Poses || (Models[3] && Models[4] && Models[5]));
        const bool bViewingNow = bComplete && Frame.bHasEye && !Tickets.IsEmpty();
        const FVector Eye = bViewingNow ? Owner.GetActorTransform().InverseTransformPosition(Frame.Eye) : FVector::ZeroVector;
        Strength = FMath::Clamp(Strength, 0.f, 1.f);
        const bool bAdjust = LastStrength != Strength;
        if (bSampled && bViewingNow == bViewing && !bAdjust && FVector::DistSquared(LastEye, Eye) < 33. * 33.)
            return Active.Num();
        LastEye = Eye;
        LastStrength = Strength;
        bViewing = bViewingNow;
        bSampled = true;

        TArray<FCandidate> Nearby;
        if (bViewing)
        {
            const FIntPoint Centre = Cell(Eye.X, Eye.Y);
            for (int32 X = -1; X <= 1; ++X)
            for (int32 Y = -1; Y <= 1; ++Y)
            {
                const auto* Bucket = Grid.Find(Centre + FIntPoint(X, Y));
                if (!Bucket) continue;
                for (const int32 Id : *Bucket)
                {
                    const FVector4& M = Seats[Id];
                    const double D2 = FVector::DistSquared(FVector(M.X, M.Y, M.Z + 91.), Eye);
                    if (D2 > 960. * 960.) continue;
                    const double Distance = FMath::Sqrt(D2) - (Active.Contains(Id) ? 50. : 0.);
                    if (Distance <= 910.) Nearby.Add(FCandidate{Id, Distance});
                }
            }
            Nearby.Sort([](const FCandidate& A, const FCandidate& B)
            {
                return A.Score == B.Score ? A.Ticket < B.Ticket : A.Score < B.Score;
            });
            if (Nearby.Num() > Limit) Nearby.SetNum(Limit, EAllowShrinking::No);
        }
        if (Active.IsEmpty() && Nearby.IsEmpty()) return 0;

        if (bComplete && Close.Num() < Models.Num())
        {
            for (int32 I = Close.Num(); I < Models.Num(); ++I)
            {
                auto* C = NewObject<UInstancedStaticMeshComponent>(&Owner, NAME_None, RF_Transient);
                C->SetupAttachment(Owner.GetRootComponent());
                C->SetMobility(EComponentMobility::Movable);
                C->SetCanEverAffectNavigation(false);
                C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                C->SetVisibleInRayTracing(false);
                C->SetCastShadow(true);
                C->bAffectDistanceFieldLighting = false;
                C->SetNumCustomDataFloats(Channels);
                C->SetRemoveSwap();
                C->SetStaticMesh(Models[I]);
                C->SetMaterial(0, Surface);
                C->SetBoundsScale(1.77f);
                C->SetWorldPositionOffsetDisableDistance(1520);
                C->InstancingRandomSeed = 10477 + I;
                C->RegisterComponent();
                Close.Add(C);
            }
        }
        // RemoveAtSwap mirrors the engine's compaction in our reverse index.
        // Keep the original transform so no drift accrues across repeated moves.
        auto Extract = [this](UInstancedStaticMeshComponent* Bank, int32 Group, int32 Slot)
        {
            auto& List = Occupants[Group];
            Bank->SetRemoveSwap();
            check(Bank->SupportsRemoveSwap() && List.Num() == Bank->GetInstanceCount());
            const bool bRemoved = Bank->RemoveInstance(Slot);
            if (!ensure(bRemoved)) return false;
            List.RemoveAtSwap(Slot, EAllowShrinking::No);
            if (List.IsValidIndex(Slot)) Tickets[List[Slot]].Slot = Slot;
            return true;
        };
        TSet<int32> Wanted;
        for (const auto& Candidate : Nearby) Wanted.Add(Candidate.Ticket);
        for (auto It = Active.CreateIterator(); It; ++It)
        {
            const int32 Id = It.Key();
            FTicket& T = Tickets[Id];
            if (Wanted.Contains(Id))
            {
                if (bAdjust) Close[T.NearMesh]->SetCustomDataValue(T.Slot, 7, Strength, false);
                continue;
            }
            if (!Extract(Close[T.NearMesh], Banks + T.NearMesh, T.Slot)) continue;
            T.NearMesh = INDEX_NONE;
            T.Slot = Far[T.Group]->AddInstance(It.Value(), false);
            const int32 Expected = Occupants[T.Group].Add(Id);
            ensure(Expected == T.Slot);
            It.RemoveCurrent();
        }
        for (const auto& Candidate : Nearby)
        {
            const int32 Id = Candidate.Ticket;
            if (Active.Contains(Id)) continue;
            FTicket& T = Tickets[Id];
            const int32 Pose = T.Group / Dyes;
            const FVector4& M = Seats[Id];
            FTransform Original;
            if (!ensure(Far[T.Group]->GetInstanceTransform(T.Slot, Original, false))) continue;
            if (!Extract(Far[T.Group], T.Group, T.Slot)) continue;
            Active.Add(Id, Original);

            const float Random = Seed(Id);
            const float Width = .881f + .025f * Random;
            const float Height = static_cast<float>(Original.GetScale3D().Z);
            const double Angle = M.W + .264 * T.Jitter;
            const double Radians = FMath::DegreesToRadians(Angle);
            const FVector Location(M.X, M.Y, M.Z); // Shader scales height around the seat pan, leaving the soles planted.
            const FTransform Seat(FRotator(0., Angle, 0.), Location, FVector(1., Width, Height));
            // Sample the portrait separately from motion and fabric. Keep it
            // stable across camera moves and preserve the far-bank pose ID.
            const bool Alternate = Models.Num() == Portraits && Seed(Id ^ 0x5912AB) < (Pose == 0 ? .34f : .48f);
            T.NearMesh = Alternate ? Poses + Pose : Pose;
            T.Slot = Close[T.NearMesh]->AddInstance(Seat, false);
            const int32 Expected = Occupants[Banks + T.NearMesh].Add(Id);
            ensure(Expected == T.Slot);
            const float Values[Channels] = {
                Random, static_cast<float>(FMath::Cos(Radians)), static_cast<float>(FMath::Sin(Radians)),
                Height, static_cast<float>(T.Group % Dyes), static_cast<float>(Pose), Width, Strength
            };
            Close[T.NearMesh]->SetCustomData(T.Slot, MakeArrayView(Values), false);
        }
        if (bAdjust)
            for (auto& Section : Close)
                if (Section->GetInstanceCount()) Section->MarkRenderStateDirty();
        return Active.Num();
    }
};
