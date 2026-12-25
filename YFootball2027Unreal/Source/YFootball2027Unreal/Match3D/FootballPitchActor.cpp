#include "Match3D/FootballPitchActor.h"
#include "SimCore/Pitch.h"
#include "YFootball2027Unreal.h"
#include "Match3D/FootballGoal.h"
#include "ProceduralMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/Material.h"

AFootballPitchActor::AFootballPitchActor()
{
	PrimaryActorTick.bCanEverTick = false;

	RootScene = CreateDefaultSubobject<USceneComponent>(TEXT("RootScene"));
	SetRootComponent(RootScene);

	PitchMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("PitchMesh"));
	PitchMesh->SetupAttachment(RootScene);
	PitchMesh->SetCastShadow(false);

	PitchStaticMeshComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PitchStaticMesh"));
	PitchStaticMeshComp->SetupAttachment(RootScene);
	PitchStaticMeshComp->SetCastShadow(false);

	StadiumMeshComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("StadiumMesh"));
	StadiumMeshComp->SetupAttachment(RootScene);

	RoofMeshComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RoofTrussesMesh"));
	RoofMeshComp->SetupAttachment(RootScene);
	RoofMeshComp->SetCastShadow(false);

	ExteriorFacadeComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ExteriorFacadeMesh"));
	ExteriorFacadeComp->SetupAttachment(RootScene);

	DistrictMeshComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TraffordDistrictMesh"));
	DistrictMeshComp->SetupAttachment(RootScene);

	GoalEastComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GoalEast"));
	GoalEastComp->SetupAttachment(RootScene);

	GoalWestComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GoalWest"));
	GoalWestComp->SetupAttachment(RootScene);

	for (int32 i = 0; i < 4; ++i)
	{
		UStaticMeshComponent* Flag = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("CornerFlag_%d"), i));
		Flag->SetupAttachment(RootScene);
		CornerFlagComps.Add(Flag);
	}
}

void AFootballPitchActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	LoadStadiumAndProps();
}

void AFootballPitchActor::BeginPlay()
{
	Super::BeginPlay();
    AFootballGoal::EnsurePair(GetWorld());
	LoadStadiumAndProps();
	if (!PitchStaticMeshComp || !PitchStaticMeshComp->GetStaticMesh())
	{
		BuildProceduralPitch();
	}
}

UMaterialInstanceDynamic* AFootballPitchActor::CreateSolidColorMaterial(const FLinearColor& Color, float Roughness)
{
	UMaterial* BaseMat = LoadObject<UMaterial>(nullptr, TEXT("/Engine/EngineMaterials/DefaultMaterial.DefaultMaterial"));
	if (!BaseMat)
	{
		BaseMat = UMaterial::GetDefaultMaterial(MD_Surface);
	}
	UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(BaseMat, this);
	if (MID)
	{
		MID->SetVectorParameterValue(TEXT("Color"), Color);
		MID->SetVectorParameterValue(TEXT("BaseColor"), Color);
		MID->SetScalarParameterValue(TEXT("Roughness"), Roughness);
	}
	return MID;
}

void AFootballPitchActor::AddQuad(TArray<FVector>& Verts, TArray<int32>& Tris, TArray<FVector>& Normals, TArray<FVector2D>& UVs,
	float MinX, float MaxX, float MinY, float MaxY, float Z)
{
	const int32 Base = Verts.Num();
	Verts.Add(FVector(MinX, MinY, Z));
	Verts.Add(FVector(MaxX, MinY, Z));
	Verts.Add(FVector(MaxX, MaxY, Z));
	Verts.Add(FVector(MinX, MaxY, Z));

	for (int32 i = 0; i < 4; ++i) Normals.Add(FVector::UpVector);
	UVs.Add(FVector2D(0.f, 0.f));
	UVs.Add(FVector2D(1.f, 0.f));
	UVs.Add(FVector2D(1.f, 1.f));
	UVs.Add(FVector2D(0.f, 1.f));

	Tris.Add(Base + 0); Tris.Add(Base + 1); Tris.Add(Base + 2);
	Tris.Add(Base + 0); Tris.Add(Base + 2); Tris.Add(Base + 3);
}

void AFootballPitchActor::AddLineRect(TArray<FVector>& Verts, TArray<int32>& Tris, TArray<FVector>& Normals, TArray<FVector2D>& UVs,
	float MinX, float MaxX, float MinY, float MaxY, float Thickness, float Z)
{
	const float H = Thickness * 0.5f;
	// Top, Bottom, Left, Right strips
	AddQuad(Verts, Tris, Normals, UVs, MinX - H, MaxX + H, MaxY - H, MaxY + H, Z);
	AddQuad(Verts, Tris, Normals, UVs, MinX - H, MaxX + H, MinY - H, MinY + H, Z);
	AddQuad(Verts, Tris, Normals, UVs, MinX - H, MinX + H, MinY - H, MaxY + H, Z);
	AddQuad(Verts, Tris, Normals, UVs, MaxX - H, MaxX + H, MinY - H, MaxY + H, Z);
}

void AFootballPitchActor::AddCircleRing(TArray<FVector>& Verts, TArray<int32>& Tris, TArray<FVector>& Normals, TArray<FVector2D>& UVs,
	float CenterX, float CenterY, float Radius, float Thickness, float Z, int32 Segs, float StartAngle, float EndAngle)
{
	const float RIn = Radius - Thickness * 0.5f;
	const float ROut = Radius + Thickness * 0.5f;
	for (int32 i = 0; i < Segs; ++i)
	{
		const float A0 = FMath::Lerp(StartAngle, EndAngle, (float)i / Segs);
		const float A1 = FMath::Lerp(StartAngle, EndAngle, (float)(i + 1) / Segs);
		const int32 Base = Verts.Num();
		Verts.Add(FVector(CenterX + FMath::Cos(A0) * RIn,  CenterY + FMath::Sin(A0) * RIn,  Z));
		Verts.Add(FVector(CenterX + FMath::Cos(A0) * ROut, CenterY + FMath::Sin(A0) * ROut, Z));
		Verts.Add(FVector(CenterX + FMath::Cos(A1) * ROut, CenterY + FMath::Sin(A1) * ROut, Z));
		Verts.Add(FVector(CenterX + FMath::Cos(A1) * RIn,  CenterY + FMath::Sin(A1) * RIn,  Z));
		for (int32 k = 0; k < 4; ++k) { Normals.Add(FVector::UpVector); UVs.Add(FVector2D::ZeroVector); }
		Tris.Add(Base + 0); Tris.Add(Base + 2); Tris.Add(Base + 1);
		Tris.Add(Base + 0); Tris.Add(Base + 3); Tris.Add(Base + 2);
	}
}

void AFootballPitchActor::BuildProceduralPitch()
{
	PitchMesh->ClearAllMeshSections();

	// Convert meters to cm (1m = 100cm): Pitch is 10500 x 6800 cm
	constexpr float HalfX = YSim::PitchHalfX*100.f;
	constexpr float HalfY = YSim::PitchHalfY*100.f;
	constexpr float ApronX = 6200.f;
	constexpr float ApronY = 4300.f;

	// Use vertex colors so turf looks lush even with default UE material!
	auto BuildColoredSection = [&](int32 SecIdx, const TArray<FVector>& Verts, const TArray<int32>& Tris,
		const TArray<FVector>& Normals, const TArray<FVector2D>& UVs, const FLinearColor& LinCol)
	{
		TArray<FLinearColor> Colors;
		Colors.Init(LinCol, Verts.Num());
		TArray<FProcMeshTangent> Tangents;
		PitchMesh->CreateMeshSection_LinearColor(SecIdx, Verts, Tris, Normals, UVs, Colors, Tangents, SecIdx == 0);
	};

	// Section 0: Outer dark emerald apron (Z = -1cm)
	{
		TArray<FVector> V, N; TArray<int32> T; TArray<FVector2D> UV;
		AddQuad(V, T, N, UV, -ApronX, ApronX, -ApronY, ApronY, -1.5f);
		BuildColoredSection(0, V, T, N, UV, FLinearColor(0.045f, 0.16f, 0.055f, 1.f));
	}

	// Section 1 & 2: 18 alternating mowed grass stripes (Light & Dark Emerald)
	{
		TArray<FVector> VL, NL, VD, ND; TArray<int32> TL, TD; TArray<FVector2D> UVL, UVD;
		const int32 NumStripes = 18;
		const float StripeW = (HalfX * 2.f) / NumStripes;
		for (int32 i = 0; i < NumStripes; ++i)
		{
			const float X0 = -HalfX + i * StripeW;
			const float X1 = X0 + StripeW;
			if (i % 2 == 0) AddQuad(VL, TL, NL, UVL, X0, X1, -HalfY, HalfY, 0.f);
			else            AddQuad(VD, TD, ND, UVD, X0, X1, -HalfY, HalfY, 0.f);
		}
		BuildColoredSection(1, VL, TL, NL, UVL, FLinearColor(0.085f, 0.30f, 0.095f, 1.f));
		BuildColoredSection(2, VD, TD, ND, UVD, FLinearColor(0.062f, 0.23f, 0.072f, 1.f));
	}

	// Section 3: Crisp FIFA White Chalk Pitch Markings (Z = +1.8cm)
	{
		TArray<FVector> V, N; TArray<int32> T; TArray<FVector2D> UV;
		constexpr float LW = 12.f; // Same width as the goal frame
		constexpr float LZ = 1.8f;

		// Outer pitch rectangle
		AddLineRect(V, T, N, UV, -HalfX, HalfX, -HalfY, HalfY, LW, LZ);
		// Halfway line
		AddQuad(V, T, N, UV, -LW * 0.5f, LW * 0.5f, -HalfY, HalfY, LZ);
		// Center circle (R = 9.15m = 915cm) & spot
		AddCircleRing(V, T, N, UV, 0.f, 0.f, 915.f, LW, LZ, 64);
		AddCircleRing(V, T, N, UV, 0.f, 0.f, 18.f, 36.f, LZ, 16);

		// Penalty Areas (16.5m deep x 40.32m wide), Goal Areas (5.5m x 18.32m), Penalty Spots (11m), Arcs
		for (float Side : { -1.f, 1.f })
		{
			const float GoalX = Side * HalfX;
			const float PenX = Side * (HalfX - 1650.f);
			const float SixX = Side * (HalfX - 550.f);
			const float SpotX = Side * (HalfX - 1100.f);

			AddLineRect(V, T, N, UV, FMath::Min(GoalX, PenX), FMath::Max(GoalX, PenX), -2016.f, 2016.f, LW, LZ);
			AddLineRect(V, T, N, UV, FMath::Min(GoalX, SixX), FMath::Max(GoalX, SixX), -916.f, 916.f, LW, LZ);
			AddCircleRing(V, T, N, UV, SpotX, 0.f, 16.f, 32.f, LZ, 16);

			// Penalty arc outside 16.5m box
			const float HalfArc = FMath::Acos(550.f / 915.f);
			const float BaseAng = (Side > 0.f) ? PI : 0.f;
			AddCircleRing(V, T, N, UV, SpotX, 0.f, 915.f, LW, LZ, 28, BaseAng - HalfArc, BaseAng + HalfArc);
		}

		// 4 Corner Arcs (R = 1m = 100cm)
		AddCircleRing(V, T, N, UV, -HalfX, -HalfY, 100.f, LW, LZ, 12, 0.f, PI * 0.5f);
		AddCircleRing(V, T, N, UV,  HalfX, -HalfY, 100.f, LW, LZ, 12, PI * 0.5f, PI);
		AddCircleRing(V, T, N, UV,  HalfX,  HalfY, 100.f, LW, LZ, 12, PI, PI * 1.5f);
		AddCircleRing(V, T, N, UV, -HalfX,  HalfY, 100.f, LW, LZ, 12, PI * 1.5f, PI * 2.f);

		BuildColoredSection(3, V, T, N, UV, FLinearColor(0.95f, 0.96f, 0.95f, 1.f));
	}

	// Assign a VertexColor-enabled material if imported, else default material
	UMaterialInterface* PitchMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_VertexColorLit.M_VertexColorLit"));
	if (PitchMat)
	{
		for (int32 s = 0; s < 4; ++s) PitchMesh->SetMaterial(s, PitchMat);
	}
}

void AFootballPitchActor::LoadStadiumAndProps()
{
	if (UStaticMesh* PitchSM = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Models/Stadium/fifa_pitch.fifa_pitch")))
	{
		PitchStaticMeshComp->SetStaticMesh(PitchSM);
		PitchStaticMeshComp->SetRelativeLocation(FVector(0.f, 0.f, 3.5f));
		if (PitchMesh)
		{
			PitchMesh->SetVisibility(false);
		}
	}

	// Load high-detail modular Old Trafford ("Theatre of Dreams") + Surrounding Trafford District meshes!
	if (UStaticMesh* BowlMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Models/OldTrafford/ot_bowl_stands.ot_bowl_stands")))
	{
		StadiumMeshComp->SetStaticMesh(BowlMesh);
		StadiumMeshComp->SetRelativeLocation(FVector::ZeroVector);
		StadiumMeshComp->SetRelativeScale3D(FVector(1.f));
	}
	else if (UStaticMesh* FallbackStad = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Models/Stadium/stadium_pro.stadium_pro")))
	{
		StadiumMeshComp->SetStaticMesh(FallbackStad);
		StadiumMeshComp->SetRelativeLocation(FVector::ZeroVector);
	}

	if (RoofMeshComp)
	{
		if (UStaticMesh* RoofMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Models/OldTrafford/ot_roof_trusses.ot_roof_trusses")))
		{
			RoofMeshComp->SetStaticMesh(RoofMesh);
			RoofMeshComp->SetRelativeLocation(FVector::ZeroVector);
			RoofMeshComp->SetCastShadow(false);
		}
	}

	if (ExteriorFacadeComp)
	{
		if (UStaticMesh* FacadeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Models/OldTrafford/ot_exterior_facade.ot_exterior_facade")))
		{
			ExteriorFacadeComp->SetStaticMesh(FacadeMesh);
			ExteriorFacadeComp->SetRelativeLocation(FVector::ZeroVector);
		}
	}

	if (DistrictMeshComp)
	{
		if (UStaticMesh* DistMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Models/OldTrafford/ot_district_trafford.ot_district_trafford")))
		{
			DistrictMeshComp->SetStaticMesh(DistMesh);
			DistrictMeshComp->SetRelativeLocation(FVector::ZeroVector);
		}
	}

    // Keep legacy component names for serialized maps, but never draw or collide
    // a second, baked goal over the shared frame and simulated net.
    for(auto* Legacy:{GoalEastComp.Get(),GoalWestComp.Get()})
    {
        Legacy->SetStaticMesh(nullptr);
        Legacy->SetVisibility(false);
        Legacy->SetHiddenInGame(true);
        Legacy->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    }

	if (UStaticMesh* FlagMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Models/Stadium/corner_flag.corner_flag")))
	{
		constexpr float X=YSim::PitchHalfX*100.f, Y=YSim::PitchHalfY*100.f;
        const FVector Corners[4] = {
			FVector(-X, -Y, 0.f),
			FVector( X, -Y, 0.f),
			FVector( X,  Y, 0.f),
			FVector(-X,  Y, 0.f)
		};
		for (int32 i = 0; i < 4 && i < CornerFlagComps.Num(); ++i)
		{
			CornerFlagComps[i]->SetStaticMesh(FlagMesh);
			CornerFlagComps[i]->SetRelativeLocation(Corners[i]);
		}
	}
}
