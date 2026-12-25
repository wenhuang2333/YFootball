#include "Match3D/BernabeuClimate.h"
#include "Match3D/MatchdayAtmosphere.h"
#include "EngineUtils.h"
#include "Engine/Level.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

ABernabeuGrove::ABernabeuGrove()
{
    Trees=CreateDefaultSubobject<UHierarchicalInstancedStaticMeshComponent>(TEXT("Trees"));
    SetRootComponent(Trees);
    Trees->SetMobility(EComponentMobility::Static);
    Trees->SetCanEverAffectNavigation(false);
    Trees->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}
ABernabeuClimate::ABernabeuClimate()
{
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.TickInterval=.1f;
}
void ABernabeuClimate::BeginPlay()
{
    Super::BeginPlay();
    if(TActorIterator<AMatchdayAtmosphere> It(GetWorld());It) Sky=*It;
    TMap<UMaterialInterface*,UMaterialInstanceDynamic*> Shared;
    for(AActor* A:GetLevel()->Actors)
    {
        if(!A || !A->ActorHasTag(TEXT("MadridWeather"))) continue;
        auto* C=A->FindComponentByClass<UStaticMeshComponent>();
        if(!C) continue;
        const bool Vegetation=A->ActorHasTag(TEXT("MadridTree"));
        for(int32 I=0;I<C->GetNumMaterials();++I)
        {
            auto* Base=C->GetMaterial(I);
            if(!Base || (!Vegetation && !Base->GetName().StartsWith(TEXT("M_Clima_")))) continue;
            auto*& M=Shared.FindOrAdd(Base);
            if(!M)
            {
                M=UMaterialInstanceDynamic::Create(Base,this);
                Finishes.Add(M);
            }
            C->SetMaterial(I,M);
        }
    }
    UE_LOG(LogTemp,Display,TEXT("Madrid climate materials=%d"),Finishes.Num());
}
void ABernabeuClimate::Tick(float Dt)
{
    Super::Tick(Dt);
    if(!Sky.IsValid()) return;
    const FVector Mix=Sky->ExteriorMix();
    if(Last==Mix && Night==int32(Sky->IsNight())) return;
    Last=Mix;
    Night=Sky->IsNight();
    for(UMaterialInstanceDynamic* M:Finishes)
    {
        M->SetScalarParameterValue(TEXT("Rain"),Mix.Y);
        M->SetScalarParameterValue(TEXT("Snow"),Mix.Z);
        M->SetScalarParameterValue(TEXT("Wind"),Mix.X);
        M->SetScalarParameterValue(TEXT("Night"),Night);
    }
}
