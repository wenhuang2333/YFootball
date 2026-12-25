#include "Facility3D/YouthAcademyActor.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"

AYouthAcademyActor::AYouthAcademyActor()
{
	PrimaryActorTick.bCanEverTick = false;

	RootScene = CreateDefaultSubobject<USceneComponent>(TEXT("RootScene"));
	SetRootComponent(RootScene);

	AcademyMeshComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("AcademyMesh"));
	AcademyMeshComp->SetupAttachment(RootScene);

	SurroundingsMeshComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SurroundingsMesh"));
	SurroundingsMeshComp->SetupAttachment(RootScene);
}

void AYouthAcademyActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	LoadCarringtonMeshes();
}

void AYouthAcademyActor::BeginPlay()
{
	Super::BeginPlay();
	LoadCarringtonMeshes();
}

void AYouthAcademyActor::LoadCarringtonMeshes()
{
	if (UStaticMesh* Campus = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Models/Carrington/carrington_campus.carrington_campus")))
	{
		AcademyMeshComp->SetStaticMesh(Campus);
		AcademyMeshComp->SetRelativeLocation(FVector::ZeroVector);
		AcademyMeshComp->SetRelativeScale3D(FVector(1.f));
	}
	else if (UStaticMesh* Fallback = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Models/Academy/youth_academy_base.youth_academy_base")))
	{
		AcademyMeshComp->SetStaticMesh(Fallback);
		AcademyMeshComp->SetRelativeLocation(FVector::ZeroVector);
	}

	if (SurroundingsMeshComp)
	{
		if (UStaticMesh* Surr = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Models/Carrington/carrington_surroundings.carrington_surroundings")))
		{
			SurroundingsMeshComp->SetStaticMesh(Surr);
			SurroundingsMeshComp->SetRelativeLocation(FVector::ZeroVector);
			SurroundingsMeshComp->SetRelativeScale3D(FVector(1.f));
		}
	}
}
