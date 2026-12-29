#include "Match3D/SupporterSection.h"
#include "Match3D/FootballMatchManager.h"
#include "EngineUtils.h"
#include "Components/InstancedStaticMeshComponent.h"

ASupporterSection::ASupporterSection()
{
    PrimaryActorTick.bCanEverTick=false;
    Spectators=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Spectators"));
    SetRootComponent(Spectators);
    Spectators->SetMobility(EComponentMobility::Static);
    Spectators->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Spectators->SetCanEverAffectNavigation(false);
    Spectators->SetVisibleInRayTracing(false);
    Spectators->SetCastShadow(false);
    Spectators->bAffectDistanceFieldLighting=false;
}

void ASupporterSection::BeginPlay()
{
    Super::BeginPlay();
    SectionBounds=Spectators->Bounds.GetBox();
    Spectators->SetWorldPositionOffsetDisableDistance(15800);
    for (int32 I=0; I<Spectators->GetInstanceCount(); ++I)
    {
        FTransform T;
        if (Spectators->GetInstanceTransform(I,T)) Seats.Add(T);
    }
    // A fixed permutation makes the same ticket holders return as demand rises.
    FRandomStream R(GetTypeHash(GetName()));
    for (int32 I=Seats.Num()-1; I>0; --I) Seats.Swap(I,R.RandRange(0,I));
    if(TActorIterator<AFootballMatchManager> It(GetWorld());It) SetInView(false);
}

void ASupporterSection::SetAttendance(float Ratio)
{
    Requested=Ratio;
    if (InView) Populate(Ratio);
}

void ASupporterSection::SetInView(bool Visible)
{
    if (Visible==InView) return;
    InView=Visible;
    Populate(InView?Requested:0.f);
}

void ASupporterSection::Populate(float Ratio)
{
    const int32 N=FMath::RoundToInt(Seats.Num()*FMath::Clamp(Ratio,0.f,1.f));
    if (Seats.IsEmpty() || N==Spectators->GetInstanceCount()) return;
    TArray<FTransform> Occupied;
    Occupied.Append(Seats.GetData(),N);
    if(ActorHasTag(TEXT("MadridFans")))
    {
        // Reorder after the demand sample to preserve ticket ownership.
        Occupied.Sort([](const FTransform& A,const FTransform& B)
        {
            auto Key=[](FVector V)
            {
                const uint32 X=FMath::Clamp(int32((V.X+18000.)/70.),0,1023);
                const uint32 Y=FMath::Clamp(int32((V.Y+18000.)/70.),0,1023);
                return FMath::MortonCode2(X)|(FMath::MortonCode2(Y)<<1);
            };
            return Key(A.GetLocation())<Key(B.GetLocation());
        });
    }
    Spectators->ClearInstances();
    if (N) Spectators->AddInstances(Occupied,false,false,false);
}
