#include "Match3D/FootballGachaStageActor.h"
#include "Match3D/MatchPoseMesh.h"
#include "Match3D/MatchBodySet.h"
#include "Data/YFootballGameInstance.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "ProceduralMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture2D.h"
#include "PlayerPerformance.h"
#if WITH_EDITOR
#include "UnrealClient.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#endif
#include "Animation/AnimSequence.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Sound/SoundWave.h"
#include "Kismet/GameplayStatics.h"

const FVector AFootballGachaStageActor::StageWorldOrigin = FVector(0.f, -150000.f, 5000.f);

static constexpr float T_PITCH_END    = 2.40f;
static constexpr float T_WEB_END      = 4.60f;
static constexpr float T_APPROACH_END = 6.20f;
static constexpr float T_ORBIT_END    = 9.40f;
static constexpr float T_SHOCK_END    = 10.60f;
static constexpr float T_CARDS_END    = 13.00f;

static float Smooth01(float V) { const float C = FMath::Clamp(V, 0.f, 1.f); return C * C * (3.f - 2.f * C); }
static float EaseOutCubic(float V) { const float C = FMath::Clamp(V, 0.f, 1.f); const float I = 1.f - C; return 1.f - I * I * I; }
static float EaseInOutCubic(float V) { const float C = FMath::Clamp(V, 0.f, 1.f); return C < 0.5f ? 4.f * C * C * C : 1.f - FMath::Pow(-2.f * C + 2.f, 3.f) * 0.5f; }

static FRotator CardFaceNegYRot() { return FRotationMatrix::MakeFromXY(FVector(-1.f, 0.f, 0.f), FVector(0.f, 0.f, -1.f)).Rotator(); }
static FRotator CardFacePosYRot() { return FRotationMatrix::MakeFromXY(FVector(1.f, 0.f, 0.f), FVector(0.f, 0.f, -1.f)).Rotator(); }

FLinearColor AFootballGachaStageActor::GetRarityColor(int32 Star)
{
	if (Star >= 5) return FLinearColor(0.42f, 0.28f, 0.96f, 1.f); // 5★ 紫蓝
	if (Star == 4) return FLinearColor(0.14f, 0.66f, 0.98f, 1.f); // 4★ 冰蓝
	if (Star == 3) return FLinearColor(0.82f, 0.48f, 0.20f, 1.f); // 3★ 暖铜
	return FLinearColor(0.60f, 0.66f, 0.74f, 1.f);                // 1★2★ 银灰
}

FLinearColor AFootballGachaStageActor::GetRarityGlowColor(int32 Star)
{
	if (Star >= 5) return FLinearColor(0.62f, 0.44f, 1.00f, 1.f);
	if (Star == 4) return FLinearColor(0.38f, 0.86f, 1.00f, 1.f);
	if (Star == 3) return FLinearColor(0.96f, 0.65f, 0.30f, 1.f);
	return FLinearColor(0.78f, 0.83f, 0.89f, 1.f);
}

AFootballGachaStageActor::AFootballGachaStageActor()
{
	PrimaryActorTick.bCanEverTick = false;
	RootScene = CreateDefaultSubobject<USceneComponent>(TEXT("RootScene"));
	SetRootComponent(RootScene);

	auto MkMesh = [this](USceneComponent* Parent, const TCHAR* Name) -> UStaticMeshComponent*
	{
		auto* C = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		C->SetupAttachment(Parent);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		return C;
	};
	auto MkProc = [this](USceneComponent* Parent, const TCHAR* Name) -> UProceduralMeshComponent*
	{
		auto* C = CreateDefaultSubobject<UProceduralMeshComponent>(Name);
		C->SetupAttachment(Parent);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		return C;
	};
	auto MkISM = [this](USceneComponent* Parent, const TCHAR* Name) -> UInstancedStaticMeshComponent*
	{
		auto* C = CreateDefaultSubobject<UInstancedStaticMeshComponent>(Name);
		C->SetupAttachment(Parent);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		return C;
	};

	DarkDomeComp       = MkMesh(RootScene, TEXT("DarkDome"));
	PitchPlaneComp     = MkMesh(RootScene, TEXT("PitchPlane"));
	BowlMeshComp       = MkProc(RootScene, TEXT("BowlMesh"));
	BowlRibsMeshComp   = MkProc(RootScene, TEXT("BowlRibsMesh"));
	RimLightsMeshComp  = MkProc(RootScene, TEXT("RimLightsMesh"));
	FloodBeamsMeshComp = MkProc(RootScene, TEXT("FloodBeamsMesh"));
	CrowdSparksISM     = MkISM(RootScene, TEXT("CrowdSparksISM"));

	LightWebMeshComp   = MkProc(RootScene, TEXT("LightWebMesh"));
	WebSparksISM       = MkISM(RootScene, TEXT("WebSparksISM"));

	GoldenBallPivot    = CreateDefaultSubobject<USceneComponent>(TEXT("GoldenBallPivot"));
	GoldenBallPivot->SetupAttachment(RootScene);
	GoldenBallComp     = MkMesh(GoldenBallPivot, TEXT("GoldenBall"));
	BallFlareComp      = MkMesh(RootScene, TEXT("BallFlare"));
	OrbitRing1Comp     = MkProc(RootScene, TEXT("OrbitRing1"));
	OrbitRing2Comp     = MkProc(RootScene, TEXT("OrbitRing2"));
	OrbitRing3Comp     = MkProc(RootScene, TEXT("OrbitRing3"));
	BallDustISM        = MkISM(RootScene, TEXT("BallDustISM"));

	ShockwaveRing1Comp   = MkMesh(RootScene, TEXT("ShockwaveRing1"));
	ShockwaveRing2Comp   = MkMesh(RootScene, TEXT("ShockwaveRing2"));
	ShockwaveRing3Comp   = MkMesh(RootScene, TEXT("ShockwaveRing3"));
	ShockShellSphereComp = MkMesh(RootScene, TEXT("ShockShellSphere"));
	ShockStreaksISM      = MkISM(RootScene, TEXT("ShockStreaksISM"));

	CardsGroup = CreateDefaultSubobject<USceneComponent>(TEXT("CardsGroup"));
	CardsGroup->SetupAttachment(RootScene);

	CloseupGroup = CreateDefaultSubobject<USceneComponent>(TEXT("CloseupGroup"));
	CloseupGroup->SetupAttachment(RootScene);

	ShowcasePlayerMesh = CreateDefaultSubobject<UMatchPoseMesh>(TEXT("ShowcasePlayer"));
	ShowcasePlayerMesh->SetupAttachment(CloseupGroup);
	ShowcasePlayerMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ShowcasePortrait=CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("ShowcasePortrait"));
	ShowcasePortrait->SetupAttachment(ShowcasePlayerMesh);
	ShowcasePortrait->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ShowcasePortrait->SetGenerateOverlapEvents(false);
	ShowcasePortrait->SetVisibility(false);

	PedestalDiscComp        = MkMesh(CloseupGroup, TEXT("PedestalDisc"));
	PedestalGlowRingComp    = MkMesh(CloseupGroup, TEXT("PedestalGlowRing"));
	StudioHaloRing1Comp     = MkProc(CloseupGroup, TEXT("StudioHaloRing1"));
	StudioHaloRing2Comp     = MkProc(CloseupGroup, TEXT("StudioHaloRing2"));
	StudioSpotlightBeamComp = MkMesh(CloseupGroup, TEXT("StudioSpotlightBeam"));
	StudioBackAuraComp      = MkMesh(CloseupGroup, TEXT("StudioBackAura"));
	StudioEmbersISM         = MkISM(CloseupGroup, TEXT("StudioEmbersISM"));

	HeldPalmRingComp = MkMesh(CloseupGroup, TEXT("HeldPalmRing"));

	HeldCardAnchor = CreateDefaultSubobject<USceneComponent>(TEXT("HeldCardAnchor"));
	HeldCardAnchor->SetupAttachment(CloseupGroup);
	HeldCardAura = MkMesh(HeldCardAnchor, TEXT("HeldCardAura"));

	HeldCardRoot = CreateDefaultSubobject<USceneComponent>(TEXT("HeldCardRoot"));
	HeldCardRoot->SetupAttachment(HeldCardAnchor);
	HeldCardBorder           = MkMesh(HeldCardRoot, TEXT("HeldCardBorder"));
	HeldCardFront            = MkMesh(HeldCardRoot, TEXT("HeldCardFront"));
	HeldCardBack             = MkMesh(HeldCardRoot, TEXT("HeldCardBack"));
	HeldCardCrestOverlay     = MkMesh(HeldCardRoot, TEXT("HeldCardCrestOverlay"));
	HeldCardCrestOverlayBack = MkMesh(HeldCardRoot, TEXT("HeldCardCrestOverlayBack"));

	BallKeyLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("BallKeyLight"));
	BallKeyLight->SetupAttachment(RootScene);
	BallKeyLight->SetIntensityUnits(ELightUnits::Candelas);
	BallKeyLight->SetCastShadows(false);
	BallKeyLight->SetAttenuationRadius(3200.f);

	PitchEmeraldLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("PitchEmeraldLight"));
	PitchEmeraldLight->SetupAttachment(RootScene);
	PitchEmeraldLight->SetIntensityUnits(ELightUnits::Candelas);
	PitchEmeraldLight->SetCastShadows(false);
	PitchEmeraldLight->SetAttenuationRadius(12000.f);

	CloseupKeyLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("CloseupKeyLight"));
	CloseupKeyLight->SetupAttachment(CloseupGroup);
	CloseupKeyLight->SetIntensityUnits(ELightUnits::Candelas);
	CloseupKeyLight->SetCastShadows(false);
	CloseupKeyLight->SetAttenuationRadius(1200.f);

	CloseupRimLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("CloseupRimLight"));
	CloseupRimLight->SetupAttachment(CloseupGroup);
	CloseupRimLight->SetIntensityUnits(ELightUnits::Candelas);
	CloseupRimLight->SetCastShadows(false);
	CloseupRimLight->SetAttenuationRadius(1200.f);

	CloseupFillLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("CloseupFillLight"));
	CloseupFillLight->SetupAttachment(CloseupGroup);
	CloseupFillLight->SetIntensityUnits(ELightUnits::Candelas);
	CloseupFillLight->SetCastShadows(false);
	CloseupFillLight->SetAttenuationRadius(900.f);
}

void AFootballGachaStageActor::BeginPlay()
{
	Super::BeginPlay();
	SetActorLocation(StageWorldOrigin);
	SetActorHiddenInGame(true);
}

void AFootballGachaStageActor::EnsureAssetsLoaded()
{
	if (bStageBuilt) return;

	MeshCube      = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	MeshPlane     = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
	MeshSphere    = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	MeshCylinder  = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	MeshMatchBall = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Models/Ball/match_ball.match_ball"));

	MeshOutfield = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/MatchPlayers/Outfield32Match_LOD0.Outfield32Match_LOD0"));
	MeshKeeper   = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/MatchPlayers/Keeper32Match_LOD0.Keeper32Match_LOD0"));
	AnimReady    = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/MatchPlayers/A_Move_Ready.A_Move_Ready"));
	AnimGKReady  = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/MatchPlayers/A_GK_Penalty.A_GK_Penalty"));

	MatDarkDome       = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Gacha/Materials/M_Gacha_DarkDome.M_Gacha_DarkDome"));
	MatEmissiveOpaque = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Gacha/Materials/M_Gacha_EmissiveOpaque.M_Gacha_EmissiveOpaque"));
	MatEmissiveAdd    = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Gacha/Materials/M_Gacha_EmissiveAdd.M_Gacha_EmissiveAdd"));
	MatBeamAdd        = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Gacha/Materials/M_Gacha_BeamAdd.M_Gacha_BeamAdd"));
	MatFlareAdd       = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Gacha/Materials/M_Gacha_FlareAdd.M_Gacha_FlareAdd"));
	MatSoftHalo       = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Gacha/Materials/M_Gacha_SoftHalo.M_Gacha_SoftHalo"));
	MatPlasmaRing     = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Gacha/Materials/M_Gacha_PlasmaRing.M_Gacha_PlasmaRing"));
	MatEnergyShell    = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Gacha/Materials/M_Gacha_EnergyShell.M_Gacha_EnergyShell"));
	MatPitchGlow      = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Gacha/Materials/M_Gacha_PitchGlow.M_Gacha_PitchGlow"));
	MatGoldBallV2     = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Gacha/Materials/M_Gacha_GoldBallV2.M_Gacha_GoldBallV2"));
	MatCardBackV2     = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Gacha/Materials/M_Gacha_CardBackV2.M_Gacha_CardBackV2"));
	MatCardSurface    = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Gacha/Materials/M_Gacha_CardSurface.M_Gacha_CardSurface"));
	MatTexAlpha       = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Gacha/Materials/M_Gacha_TexAlpha.M_Gacha_TexAlpha"));

	TexCardBackV2 = LoadObject<UTexture2D>(nullptr, TEXT("/Game/Gacha/Textures/T_Gacha_CardBackV2.T_Gacha_CardBackV2"));
	TexCrestEmpty = LoadObject<UTexture2D>(nullptr, TEXT("/Game/Gacha/Textures/T_Crest_Empty.T_Crest_Empty"));

	SfxGreenlight = LoadObject<USoundWave>(nullptr, TEXT("/Game/Audio/Gacha/sfx_gacha_greenlight.sfx_gacha_greenlight"));
	SfxLightweb   = LoadObject<USoundWave>(nullptr, TEXT("/Game/Audio/Gacha/sfx_gacha_lightweb.sfx_gacha_lightweb"));
	SfxStarorbit  = LoadObject<USoundWave>(nullptr, TEXT("/Game/Audio/Gacha/sfx_gacha_starorbit.sfx_gacha_starorbit"));
	SfxShockwave  = LoadObject<USoundWave>(nullptr, TEXT("/Game/Audio/Gacha/sfx_gacha_shockwave.sfx_gacha_shockwave"));
	SfxRevealLow  = LoadObject<USoundWave>(nullptr, TEXT("/Game/Audio/Gacha/sfx_gacha_reveal_low.sfx_gacha_reveal_low"));
	SfxReveal3    = LoadObject<USoundWave>(nullptr, TEXT("/Game/Audio/Gacha/sfx_gacha_reveal_3.sfx_gacha_reveal_3"));
	SfxReveal4    = LoadObject<USoundWave>(nullptr, TEXT("/Game/Audio/Gacha/sfx_gacha_reveal_4.sfx_gacha_reveal_4"));
	SfxReveal5    = LoadObject<USoundWave>(nullptr, TEXT("/Game/Audio/Gacha/sfx_gacha_reveal_5.sfx_gacha_reveal_5"));
	SfxSettle     = LoadObject<USoundWave>(nullptr, TEXT("/Game/Audio/Gacha/sfx_gacha_settle.sfx_gacha_settle"));

	BuildStageGeometry();
	bStageBuilt = true;
}

void AFootballGachaStageActor::BuildStageGeometry()
{
	// 1. Pure deep midnight dome
	if (MeshSphere)
	{
		DarkDomeComp->SetStaticMesh(MeshSphere);
		DarkDomeComp->SetRelativeScale3D(FVector(-440.f, 440.f, 440.f));
		if (MatDarkDome)
		{
			UMaterialInstanceDynamic* DomeMID = UMaterialInstanceDynamic::Create(MatDarkDome, this);
			DomeMID->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.0003f, 0.0007f, 0.0018f, 1.f));
			DarkDomeComp->SetMaterial(0, DomeMID);
		}
	}

	// 2. Upgraded deep emerald night stadium pitch (110m x 72m)
	if (MeshPlane)
	{
		PitchPlaneComp->SetStaticMesh(MeshPlane);
		PitchPlaneComp->SetRelativeScale3D(FVector(110.f, 72.f, 1.f));
		if (MatPitchGlow)
		{
			PitchMID = UMaterialInstanceDynamic::Create(MatPitchGlow, this);
			PitchMID->SetScalarParameterValue(TEXT("RevealRadius"), 0.f);
			PitchMID->SetScalarParameterValue(TEXT("Intensity"), 1.0f);
			PitchMID->SetScalarParameterValue(TEXT("EdgeIntensity"), 4.5f);
			PitchPlaneComp->SetMaterial(0, PitchMID);
		}
	}

	BuildBowlRibsAndFloodlights();
	BuildLightTrailWeb();
	BuildOrbitalAstrolabeRings();
	BuildParticleClouds();
	BuildCloseupStudioFX();

	// 3. Golden Football centered strictly at geometric bounds origin
	if (MeshMatchBall)
	{
		GoldenBallComp->SetStaticMesh(MeshMatchBall);
		GoldenBallComp->SetRelativeLocation(-MeshMatchBall->GetBounds().Origin);
		GoldenBallPivot->SetRelativeScale3D(FVector(2.2f));
		if (MatGoldBallV2)
		{
			GoldBallMID = UMaterialInstanceDynamic::Create(MatGoldBallV2, this);
			for (int32 i = 0; i < GoldenBallComp->GetNumMaterials(); ++i)
			{
				GoldenBallComp->SetMaterial(i, GoldBallMID);
			}
		}
	}
	else if (MeshSphere)
	{
		GoldenBallComp->SetStaticMesh(MeshSphere);
		GoldenBallPivot->SetRelativeScale3D(FVector(0.50f));
		if (MatGoldBallV2)
		{
			GoldBallMID = UMaterialInstanceDynamic::Create(MatGoldBallV2, this);
			GoldenBallComp->SetMaterial(0, GoldBallMID);
		}
	}

	// 4. Silky anamorphic lens flare behind ball (replaces chunky wagon-wheel lattice!)
	if (MeshPlane && MatFlareAdd)
	{
		BallFlareComp->SetStaticMesh(MeshPlane);
		BallFlareMID = UMaterialInstanceDynamic::Create(MatFlareAdd, this);
		BallFlareMID->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.0f, 0.86f, 0.42f, 1.f));
		BallFlareMID->SetScalarParameterValue(TEXT("Intensity"), 0.f);
		BallFlareComp->SetMaterial(0, BallFlareMID);
	}

	// 5. Triple-layer razor-thin concentric plasma shockwave rings + Fresnel eruption shell
	if (MeshPlane && MatPlasmaRing)
	{
		ShockwaveRing1Comp->SetStaticMesh(MeshPlane);
		Shock1MID = UMaterialInstanceDynamic::Create(MatPlasmaRing, this);
		Shock1MID->SetVectorParameterValue(TEXT("Tint"), FLinearColor(1.0f, 0.86f, 0.38f, 1.f));
		Shock1MID->SetScalarParameterValue(TEXT("Intensity"), 0.f);
		ShockwaveRing1Comp->SetMaterial(0, Shock1MID);

		ShockwaveRing2Comp->SetStaticMesh(MeshPlane);
		Shock2MID = UMaterialInstanceDynamic::Create(MatPlasmaRing, this);
		Shock2MID->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.28f, 0.92f, 1.0f, 1.f));
		Shock2MID->SetScalarParameterValue(TEXT("Intensity"), 0.f);
		ShockwaveRing2Comp->SetMaterial(0, Shock2MID);

		ShockwaveRing3Comp->SetStaticMesh(MeshPlane);
		Shock3MID = UMaterialInstanceDynamic::Create(MatPlasmaRing, this);
		Shock3MID->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.88f, 0.96f, 1.0f, 1.f));
		Shock3MID->SetScalarParameterValue(TEXT("Intensity"), 0.f);
		ShockwaveRing3Comp->SetMaterial(0, Shock3MID);
	}
	if (MeshSphere && MatEnergyShell)
	{
		ShockShellSphereComp->SetStaticMesh(MeshSphere);
		ShockShellMID = UMaterialInstanceDynamic::Create(MatEnergyShell, this);
		ShockShellMID->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.0f, 0.88f, 0.46f, 1.f));
		ShockShellMID->SetScalarParameterValue(TEXT("Intensity"), 0.f);
		ShockShellSphereComp->SetMaterial(0, ShockShellMID);
	}

	// Lights calibrated for EV -0.35 non-physical manual exposure
	BallKeyLight->SetLightColor(FLinearColor(1.0f, 0.90f, 0.62f, 1.f));
	BallKeyLight->SetIntensity(0.f);
	PitchEmeraldLight->SetRelativeLocation(FVector(0.f, 0.f, 650.f));
	PitchEmeraldLight->SetLightColor(FLinearColor(0.10f, 1.0f, 0.56f, 1.f));
	PitchEmeraldLight->SetIntensity(0.f);

	CloseupKeyLight->SetRelativeLocation(FVector(115.f, -220.f, 205.f));
	CloseupKeyLight->SetLightColor(FLinearColor(1.0f, 0.96f, 0.91f, 1.f));
	CloseupKeyLight->SetIntensity(20.f);
	CloseupRimLight->SetRelativeLocation(FVector(-125.f, 125.f, 195.f));
	CloseupRimLight->SetIntensity(44.f);
	CloseupFillLight->SetRelativeLocation(FVector(-130.f, -170.f, 105.f));
	CloseupFillLight->SetLightColor(FLinearColor(0.60f, 0.72f, 0.98f, 1.f));
	CloseupFillLight->SetIntensity(6.f);
}

void AFootballGachaStageActor::BuildBowlRibsAndFloodlights()
{
	const int32 Segs = 72;
	TArray<FVector> Verts, Norms;
	TArray<int32> Tris;
	TArray<FVector2D> UVs;

	auto AddRing = [&](float Rx0, float Ry0, float Z0, float Rx1, float Ry1, float Z1)
	{
		const int32 Base = Verts.Num();
		for (int32 i = 0; i <= Segs; ++i)
		{
			const float A = (float)i / Segs * 2.f * PI;
			const float Ca = FMath::Cos(A), Sa = FMath::Sin(A);
			Verts.Add(FVector(Ca * Rx0, Sa * Ry0, Z0));
			Verts.Add(FVector(Ca * Rx1, Sa * Ry1, Z1));
			Norms.Add(FVector(-Ca, -Sa, 0.4f).GetSafeNormal());
			Norms.Add(FVector(-Ca, -Sa, 0.4f).GetSafeNormal());
			UVs.Add(FVector2D((float)i / Segs, 0.f));
			UVs.Add(FVector2D((float)i / Segs, 1.f));
		}
		for (int32 i = 0; i < Segs; ++i)
		{
			const int32 k = Base + i * 2;
			Tris.Add(k); Tris.Add(k + 1); Tris.Add(k + 2);
			Tris.Add(k + 2); Tris.Add(k + 1); Tris.Add(k + 3);
		}
	};

	AddRing(6100.f, 4350.f,   50.f, 7350.f, 5350.f,  860.f);
	AddRing(7500.f, 5500.f,  910.f, 8800.f, 6500.f, 1850.f);
	AddRing(8950.f, 6650.f, 1930.f, 10200.f, 7600.f, 2950.f);
	AddRing(10200.f, 7600.f, 2950.f, 8150.f, 5950.f, 3300.f);

	BowlMeshComp->CreateMeshSection(0, Verts, Tris, Norms, UVs, TArray<FColor>(), TArray<FProcMeshTangent>(), false);
	if (MatEmissiveOpaque)
	{
		BowlMID = UMaterialInstanceDynamic::Create(MatEmissiveOpaque, this);
		BowlMID->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.002f, 0.005f, 0.009f, 1.f));
		BowlMID->SetScalarParameterValue(TEXT("Intensity"), 0.55f);
		BowlMeshComp->SetMaterial(0, BowlMID);
	}

	// 36 structural steel roof & bowl ribs giving unmistakable stadium architecture silhouette!
	TArray<FVector> RV, RN;
	TArray<int32> RT;
	TArray<FVector2D> RU;
	for (int32 r = 0; r < 36; ++r)
	{
		const float A = (float)r / 36.f * 2.f * PI;
		const float Ca = FMath::Cos(A), Sa = FMath::Sin(A);
		const FVector Side(-Sa * 22.f, Ca * 22.f, 0.f);
		const FVector Pts[3] = {
			FVector(Ca * 6100.f, Sa * 4350.f, 60.f),
			FVector(Ca * 10150.f, Sa * 7550.f, 2950.f),
			FVector(Ca * 8100.f, Sa * 5900.f, 3300.f)
		};
		for (int32 s = 0; s < 2; ++s)
		{
			const int32 B = RV.Num();
			RV.Add(Pts[s] - Side); RV.Add(Pts[s] + Side);
			RV.Add(Pts[s + 1] - Side); RV.Add(Pts[s + 1] + Side);
			for (int32 k = 0; k < 4; ++k) { RN.Add(FVector::UpVector); RU.Add(FVector2D::ZeroVector); }
			RT.Add(B); RT.Add(B + 1); RT.Add(B + 2);
			RT.Add(B + 2); RT.Add(B + 1); RT.Add(B + 3);
		}
	}
	BowlRibsMeshComp->CreateMeshSection(0, RV, RT, RN, RU, TArray<FColor>(), TArray<FProcMeshTangent>(), false);
	if (MatEmissiveOpaque)
	{
		RibsMID = UMaterialInstanceDynamic::Create(MatEmissiveOpaque, this);
		RibsMID->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.012f, 0.032f, 0.042f, 1.f));
		RibsMID->SetScalarParameterValue(TEXT("Intensity"), 0.8f);
		BowlRibsMeshComp->SetMaterial(0, RibsMID);
	}

	// Ultra-thin continuous LED fascia ribbons along tiers (NO chunky dashed blocks!)
	TArray<FVector> LV, LN;
	TArray<int32> LT;
	TArray<FVector2D> LU;
	auto AddRibbon = [&](float Rx, float Ry, float Z, float HalfH)
	{
		const int32 B = LV.Num();
		for (int32 i = 0; i <= Segs; ++i)
		{
			const float A = (float)i / Segs * 2.f * PI;
			const float Ca = FMath::Cos(A), Sa = FMath::Sin(A);
			LV.Add(FVector(Ca * Rx, Sa * Ry, Z - HalfH));
			LV.Add(FVector(Ca * Rx, Sa * Ry, Z + HalfH));
			LN.Add(FVector::UpVector); LN.Add(FVector::UpVector);
			LU.Add(FVector2D(0.f, (float)i / Segs));
			LU.Add(FVector2D(1.f, (float)i / Segs));
		}
		for (int32 i = 0; i < Segs; ++i)
		{
			const int32 k = B + i * 2;
			LT.Add(k); LT.Add(k + 1); LT.Add(k + 2);
			LT.Add(k + 2); LT.Add(k + 1); LT.Add(k + 3);
		}
	};
	AddRibbon(7460.f, 5460.f,  890.f, 16.f);
	AddRibbon(8880.f, 6580.f, 1900.f, 18.f);
	AddRibbon(8140.f, 5940.f, 3240.f, 24.f);
	RimLightsMeshComp->CreateMeshSection(0, LV, LT, LN, LU, TArray<FColor>(), TArray<FProcMeshTangent>(), false);
	if (MatBeamAdd)
	{
		RimMID = UMaterialInstanceDynamic::Create(MatBeamAdd, this);
		RimMID->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.24f, 1.0f, 0.72f, 1.f));
		RimMID->SetScalarParameterValue(TEXT("Intensity"), 0.f);
		RimMID->SetScalarParameterValue(TEXT("PulseSpeed"), 0.25f);
		RimLightsMeshComp->SetMaterial(0, RimMID);
	}

	// 16 volumetric emerald/icy-white diagonal stadium floodlight sky-beams sweeping upward!
	TArray<FVector> BV, BN;
	TArray<int32> BT;
	TArray<FVector2D> BU;
	TArray<FColor> BC;
	for (int32 i = 0; i < 16; ++i)
	{
		const float A = (float)i / 16.f * 2.f * PI + 0.12f;
		const float Ca = FMath::Cos(A), Sa = FMath::Sin(A);
		const FVector BaseP(Ca * 8100.f, Sa * 5900.f, 3150.f);
		const FVector TopP(Ca * 5200.f, Sa * 3700.f, 7600.f);
		const FVector Side(-Sa, Ca, 0.f);
		const float W0 = 160.f, W1 = 760.f;
		const int32 B = BV.Num();
		BV.Add(BaseP - Side * W0); BV.Add(BaseP + Side * W0);
		BV.Add(TopP - Side * W1);  BV.Add(TopP + Side * W1);
		BU.Add(FVector2D(0.f, 0.15f)); BU.Add(FVector2D(1.f, 0.15f));
		BU.Add(FVector2D(0.f, 0.92f)); BU.Add(FVector2D(1.f, 0.92f));
		const FColor Col = (i % 3 == 0) ? FColor(165, 255, 230) : (i % 3 == 1 ? FColor(95, 255, 175) : FColor(255, 230, 175));
		for (int32 k = 0; k < 4; ++k) { BN.Add(FVector::UpVector); BC.Add(Col); }
		BT.Add(B); BT.Add(B + 1); BT.Add(B + 2);
		BT.Add(B + 2); BT.Add(B + 1); BT.Add(B + 3);
	}
	FloodBeamsMeshComp->CreateMeshSection(0, BV, BT, BN, BU, BC, TArray<FProcMeshTangent>(), false);
	if (MatBeamAdd)
	{
		FloodBeamsMID = UMaterialInstanceDynamic::Create(MatBeamAdd, this);
		FloodBeamsMID->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, 1.f, 1.f, 1.f));
		FloodBeamsMID->SetScalarParameterValue(TEXT("Intensity"), 0.f);
		FloodBeamsMID->SetScalarParameterValue(TEXT("PulseSpeed"), 0.12f);
		FloodBeamsMeshComp->SetMaterial(0, FloodBeamsMID);
	}
}

void AFootballGachaStageActor::BuildLightTrailWeb()
{
	// 96 ultra-fine silky Bezier light-trail arcs (Steps=44, razor-soft feathered edges + multi-hue vertex colors!)
	FRandomStream Rng(202709);
	TArray<FVector> Verts, Norms;
	TArray<int32> Tris;
	TArray<FVector2D> UVs;
	TArray<FColor> Cols;

	const FColor Palette[4] = {
		FColor(38, 255, 178),   // luminous emerald
		FColor(62, 226, 255),   // electric cyan
		FColor(255, 218, 120),  // champagne gold comet
		FColor(140, 255, 220)   // mint-white laser
	};

	const int32 ArcCount = 96;
	const int32 Steps = 44;
	for (int32 a = 0; a < ArcCount; ++a)
	{
		const float Ang0 = Rng.FRandRange(0.f, 2.f * PI);
		const float Ang1 = Ang0 + Rng.FRandRange(PI * 0.48f, PI * 1.52f);
		const float R0 = Rng.FRandRange(2100.f, 6800.f);
		const float R1 = Rng.FRandRange(2100.f, 6800.f);
		const FVector P0(FMath::Cos(Ang0) * R0, FMath::Sin(Ang0) * R0 * 0.72f, Rng.FRandRange(120.f, 950.f));
		const FVector P2(FMath::Cos(Ang1) * R1, FMath::Sin(Ang1) * R1 * 0.72f, Rng.FRandRange(180.f, 1250.f));
		const FVector Mid((P0.X + P2.X) * 0.5f + Rng.FRandRange(-1100.f, 1100.f),
		                  (P0.Y + P2.Y) * 0.5f + Rng.FRandRange(-800.f, 800.f),
		                  Rng.FRandRange(1900.f, 4400.f));
		const float HalfW = (a % 8 == 0) ? Rng.FRandRange(18.f, 26.f) : Rng.FRandRange(7.f, 15.f);
		const FColor ArcCol = (a % 6 == 0) ? Palette[2] : Palette[a % 4];

		const int32 Base = Verts.Num();
		for (int32 s = 0; s <= Steps; ++s)
		{
			const float T = (float)s / Steps;
			const float Omt = 1.f - T;
			const FVector Pos = P0 * (Omt * Omt) + Mid * (2.f * Omt * T) + P2 * (T * T);
			const FVector Tan = (2.f * Omt * (Mid - P0) + 2.f * T * (P2 - Mid)).GetSafeNormal();
			FVector Side = FVector::CrossProduct(Tan, FVector::UpVector).GetSafeNormal();
			if (Side.IsNearlyZero()) Side = FVector::RightVector;
			const float Taper = 0.45f + 0.55f * FMath::Sin(T * PI);
			Verts.Add(Pos - Side * (HalfW * Taper));
			Verts.Add(Pos + Side * (HalfW * Taper));
			Norms.Add(FVector::UpVector);
			Norms.Add(FVector::UpVector);
			UVs.Add(FVector2D(0.f, T));
			UVs.Add(FVector2D(1.f, T));
			Cols.Add(ArcCol);
			Cols.Add(ArcCol);
		}
		for (int32 s = 0; s < Steps; ++s)
		{
			const int32 k = Base + s * 2;
			Tris.Add(k); Tris.Add(k + 1); Tris.Add(k + 2);
			Tris.Add(k + 2); Tris.Add(k + 1); Tris.Add(k + 3);
		}
	}

	LightWebMeshComp->CreateMeshSection(0, Verts, Tris, Norms, UVs, Cols, TArray<FProcMeshTangent>(), false);
	if (MatBeamAdd)
	{
		WebMID = UMaterialInstanceDynamic::Create(MatBeamAdd, this);
		WebMID->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, 1.f, 1.f, 1.f));
		WebMID->SetScalarParameterValue(TEXT("Intensity"), 0.f);
		WebMID->SetScalarParameterValue(TEXT("PulseSpeed"), 0.85f);
		LightWebMeshComp->SetMaterial(0, WebMID);
	}
}

void AFootballGachaStageActor::AddTorusSection(UProceduralMeshComponent* Comp, int32 SectionIdx, float MajorR, float MinorR, int32 MajorSegs, int32 MinorSegs)
{
	TArray<FVector> Verts, Norms;
	TArray<int32> Tris;
	TArray<FVector2D> UVs;

	for (int32 i = 0; i <= MajorSegs; ++i)
	{
		const float U = (float)i / MajorSegs;
		const float Theta = U * 2.f * PI;
		const float Ct = FMath::Cos(Theta), St = FMath::Sin(Theta);
		for (int32 j = 0; j <= MinorSegs; ++j)
		{
			const float V = (float)j / MinorSegs;
			const float Phi = V * 2.f * PI;
			const float Cp = FMath::Cos(Phi), Sp = FMath::Sin(Phi);
			const float R = MajorR + MinorR * Cp;
			Verts.Add(FVector(R * Ct, R * St, MinorR * Sp));
			Norms.Add(FVector(Cp * Ct, Cp * St, Sp));
			UVs.Add(FVector2D(U, V));
		}
	}
	const int32 Stride = MinorSegs + 1;
	for (int32 i = 0; i < MajorSegs; ++i)
	{
		for (int32 j = 0; j < MinorSegs; ++j)
		{
			const int32 A = i * Stride + j;
			const int32 B = (i + 1) * Stride + j;
			Tris.Add(A); Tris.Add(B); Tris.Add(A + 1);
			Tris.Add(A + 1); Tris.Add(B); Tris.Add(B + 1);
		}
	}
	Comp->CreateMeshSection(SectionIdx, Verts, Tris, Norms, UVs, TArray<FColor>(), TArray<FProcMeshTangent>(), false);
}

void AFootballGachaStageActor::BuildOrbitalAstrolabeRings()
{
	if (!MatEmissiveAdd) return;
	OrbitRingMID = UMaterialInstanceDynamic::Create(MatEmissiveAdd, this);
	OrbitRingMID->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.0f, 0.84f, 0.34f, 1.f));
	OrbitRingMID->SetScalarParameterValue(TEXT("Intensity"), 2.4f);
	OrbitRingMID->SetScalarParameterValue(TEXT("Opacity"), 0.85f);

	// 3 razor-thin gyroscope rings encircling the golden football!
	AddTorusSection(OrbitRing1Comp, 0, 39.f, 0.55f, 96, 12);
	AddTorusSection(OrbitRing2Comp, 0, 46.f, 0.42f, 96, 12);
	AddTorusSection(OrbitRing3Comp, 0, 54.f, 0.32f, 96, 12);
	OrbitRing1Comp->SetMaterial(0, OrbitRingMID);
	OrbitRing2Comp->SetMaterial(0, OrbitRingMID);
	OrbitRing3Comp->SetMaterial(0, OrbitRingMID);
}

void AFootballGachaStageActor::BuildFivePointStarMesh(UProceduralMeshComponent* Comp, float OuterR, float InnerR, float Depth)
{
	// Crisp 3D faceted 5-pointed star oriented in XZ plane facing -Y!
	TArray<FVector> Verts, Norms;
	TArray<int32> Tris;
	TArray<FVector2D> UVs;

	// Center front peak at -Y = -Depth
	Verts.Add(FVector(0.f, -Depth, 0.f));
	Norms.Add(FVector(0.f, -1.f, 0.f));
	UVs.Add(FVector2D(0.5f, 0.5f));

	for (int32 i = 0; i < 10; ++i)
	{
		const float A = PI * 0.5f + i * (PI / 5.f); // point straight UP (+Z)
		const float R = (i % 2 == 0) ? OuterR : InnerR;
		Verts.Add(FVector(FMath::Cos(A) * R, 0.f, FMath::Sin(A) * R));
		Norms.Add(FVector(FMath::Cos(A) * 0.25f, -0.96f, FMath::Sin(A) * 0.25f).GetSafeNormal());
		UVs.Add(FVector2D(0.5f + FMath::Cos(A) * 0.5f, 0.5f - FMath::Sin(A) * 0.5f));
	}
	for (int32 i = 0; i < 10; ++i)
	{
		const int32 Next = (i == 9) ? 1 : (i + 2);
		Tris.Add(0); Tris.Add(i + 1); Tris.Add(Next);
	}
	Comp->CreateMeshSection(0, Verts, Tris, Norms, UVs, TArray<FColor>(), TArray<FProcMeshTangent>(), false);
}

void AFootballGachaStageActor::BuildParticleClouds()
{
	FRandomStream Rng(991177);

	// 1. ~650 twinkling distant stadium crowd lights across all 3 bowl tiers!
	if (MeshPlane && MatFlareAdd)
	{
		CrowdSparksISM->SetStaticMesh(MeshPlane);
		CrowdSparksMID = UMaterialInstanceDynamic::Create(MatFlareAdd, this);
		CrowdSparksMID->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.68f, 1.0f, 0.90f, 1.f));
		CrowdSparksMID->SetScalarParameterValue(TEXT("Intensity"), 0.f);
		CrowdSparksISM->SetMaterial(0, CrowdSparksMID);
		for (int32 i = 0; i < 650; ++i)
		{
			const float A = Rng.FRandRange(0.f, 2.f * PI);
			const int32 Tier = i % 3;
			const float TFrac = Rng.FRandRange(0.08f, 0.92f);
			const float Rx = (Tier == 0) ? FMath::Lerp(6150.f, 7300.f, TFrac) : (Tier == 1 ? FMath::Lerp(7550.f, 8750.f, TFrac) : FMath::Lerp(9000.f, 10150.f, TFrac));
			const float Ry = (Tier == 0) ? FMath::Lerp(4380.f, 5320.f, TFrac) : (Tier == 1 ? FMath::Lerp(5520.f, 6460.f, TFrac) : FMath::Lerp(6680.f, 7560.f, TFrac));
			const float Z  = (Tier == 0) ? FMath::Lerp(120.f, 830.f, TFrac) : (Tier == 1 ? FMath::Lerp(960.f, 1820.f, TFrac) : FMath::Lerp(1980.f, 2900.f, TFrac));
			const FVector Pos(FMath::Cos(A) * Rx, FMath::Sin(A) * Ry, Z);
			const FRotator Rot = FRotationMatrix::MakeFromXY(FVector(-FMath::Sin(A), FMath::Cos(A), 0.f), FVector::UpVector).Rotator();
			const float Sz = Rng.FRandRange(0.35f, 1.10f);
			CrowdSparksISM->AddInstance(FTransform(Rot, Pos, FVector(Sz, Sz, 1.f)));
		}
	}

	// 2. ~220 fine distant light-web stardust spark nodes (no big white ping-pong spheres!)
	if (MeshSphere && MatEmissiveAdd)
	{
		WebSparksISM->SetStaticMesh(MeshSphere);
		WebSparksMID = UMaterialInstanceDynamic::Create(MatEmissiveAdd, this);
		WebSparksMID->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.36f, 1.0f, 0.88f, 1.f));
		WebSparksMID->SetScalarParameterValue(TEXT("Intensity"), 0.f);
		WebSparksMID->SetScalarParameterValue(TEXT("Opacity"), 0.72f);
		WebSparksISM->SetMaterial(0, WebSparksMID);
		for (int32 i = 0; i < 220; ++i)
		{
			const float A = Rng.FRandRange(0.f, 2.f * PI);
			const float R = Rng.FRandRange(800.f, 5400.f);
			const FVector P(FMath::Cos(A) * R, FMath::Sin(A) * R * 0.72f, Rng.FRandRange(400.f, 3400.f));
			const float Sz = Rng.FRandRange(0.024f, 0.068f);
			WebSparksISM->AddInstance(FTransform(FRotator::ZeroRotator, P, FVector(Sz)));
		}
	}

	// 3. ~120 fine orbital golden dust sparkles around hovering ball
	if (MeshSphere && MatEmissiveAdd)
	{
		BallDustISM->SetStaticMesh(MeshSphere);
		BallDustMID = UMaterialInstanceDynamic::Create(MatEmissiveAdd, this);
		BallDustMID->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.0f, 0.82f, 0.30f, 1.f));
		BallDustMID->SetScalarParameterValue(TEXT("Intensity"), 2.2f);
		BallDustMID->SetScalarParameterValue(TEXT("Opacity"), 0.85f);
		BallDustISM->SetMaterial(0, BallDustMID);
		BallDustSeeds.Reset();
		for (int32 i = 0; i < 120; ++i)
		{
			// Seed = (baseAngle, radius, zOffset)
			BallDustSeeds.Add(FVector(Rng.FRandRange(0.f, 2.f * PI), Rng.FRandRange(36.f, 118.f), Rng.FRandRange(-55.f, 55.f)));
			BallDustISM->AddInstance(FTransform(FRotator::ZeroRotator, FVector(0.f, 0.f, 1750.f), FVector(0.0055f)));
		}
	}

	// 4. 96 needle-sharp 3D radial burst speed-streaks along Fibonacci sphere
	if (MeshCube && MatEmissiveAdd)
	{
		ShockStreaksISM->SetStaticMesh(MeshCube);
		ShockStreaksMID = UMaterialInstanceDynamic::Create(MatEmissiveAdd, this);
		ShockStreaksMID->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.0f, 0.92f, 0.56f, 1.f));
		ShockStreaksMID->SetScalarParameterValue(TEXT("Intensity"), 0.f);
		ShockStreaksMID->SetScalarParameterValue(TEXT("Opacity"), 0.9f);
		ShockStreaksISM->SetMaterial(0, ShockStreaksMID);
		BurstDirs.Reset();
		const int32 N = 96;
		const float Gold = PI * (3.f - FMath::Sqrt(5.f));
		for (int32 i = 0; i < N; ++i)
		{
			const float Y = 1.f - ((float)i / (N - 1)) * 2.f;
			const float R = FMath::Sqrt(FMath::Max(0.f, 1.f - Y * Y));
			const float Th = Gold * i;
			BurstDirs.Add(FVector(FMath::Cos(Th) * R, FMath::Sin(Th) * R, Y).GetSafeNormal());
			ShockStreaksISM->AddInstance(FTransform(FRotator::ZeroRotator, FVector(0.f, 0.f, 1750.f), FVector(0.001f)));
		}
	}
}

void AFootballGachaStageActor::BuildCloseupStudioFX()
{
	CloseupGroup->SetRelativeLocation(FVector(0.f, 0.f, 1800.f));

	if (MeshCylinder && MatEmissiveOpaque)
	{
		PedestalDiscComp->SetStaticMesh(MeshCylinder);
		PedestalDiscComp->SetRelativeLocation(FVector(0.f, 0.f, -2.5f));
		PedestalDiscComp->SetRelativeScale3D(FVector(2.8f, 2.8f, 0.05f));
		PedestalMID = UMaterialInstanceDynamic::Create(MatEmissiveOpaque, this);
		PedestalMID->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.01f, 0.02f, 0.035f, 1.f));
		PedestalMID->SetScalarParameterValue(TEXT("Intensity"), 1.f);
		PedestalDiscComp->SetMaterial(0, PedestalMID);
	}
	if (MeshPlane && MatPlasmaRing)
	{
		PedestalGlowRingComp->SetStaticMesh(MeshPlane);
		PedestalGlowRingComp->SetRelativeLocation(FVector(0.f, 0.f, 0.5f));
		PedestalGlowRingComp->SetRelativeScale3D(FVector(3.4f, 3.4f, 1.f));
		PedestalRingMID = UMaterialInstanceDynamic::Create(MatPlasmaRing, this);
		PedestalRingMID->SetScalarParameterValue(TEXT("Intensity"), 2.0f);
		PedestalGlowRingComp->SetMaterial(0, PedestalRingMID);
	}
	if (MatEmissiveAdd)
	{
		StudioHaloMID = UMaterialInstanceDynamic::Create(MatEmissiveAdd, this);
		StudioHaloMID->SetScalarParameterValue(TEXT("Intensity"), 1.35f);
		StudioHaloMID->SetScalarParameterValue(TEXT("Opacity"), 0.80f);
		// Two delicate sleek laser halo rings framed cleanly INSIDE viewport behind player!
		AddTorusSection(StudioHaloRing1Comp, 0, 72.f, 0.42f, 96, 12);
		StudioHaloRing1Comp->SetRelativeLocation(FVector(0.f, 118.f, 124.f));
		StudioHaloRing1Comp->SetRelativeRotation(FRotator(0.f, 8.f, 86.f));
		StudioHaloRing1Comp->SetMaterial(0, StudioHaloMID);

		AddTorusSection(StudioHaloRing2Comp, 0, 90.f, 0.28f, 96, 12);
		StudioHaloRing2Comp->SetRelativeLocation(FVector(0.f, 138.f, 124.f));
		StudioHaloRing2Comp->SetRelativeRotation(FRotator(0.f, -12.f, 94.f));
		StudioHaloRing2Comp->SetMaterial(0, StudioHaloMID);
	}
	if (MeshPlane && MatBeamAdd)
	{
		// Slanted volumetric overhead spotlight beam (soft & moody)
		StudioSpotlightBeamComp->SetStaticMesh(MeshPlane);
		StudioSpotlightBeamComp->SetRelativeLocation(FVector(-4.f, 26.f, 188.f));
		StudioSpotlightBeamComp->SetRelativeRotation(FRotationMatrix::MakeFromXY(FVector(-1.f, 0.f, 0.f), FVector(0.14f, 0.f, -1.f).GetSafeNormal()).Rotator());
		StudioSpotlightBeamComp->SetRelativeScale3D(FVector(1.35f, 4.1f, 1.f));
		StudioBeamMID = UMaterialInstanceDynamic::Create(MatBeamAdd, this);
		StudioBeamMID->SetScalarParameterValue(TEXT("Intensity"), 0.18f);
		StudioBeamMID->SetScalarParameterValue(TEXT("PulseSpeed"), 0.18f);
		StudioSpotlightBeamComp->SetMaterial(0, StudioBeamMID);
	}
	// Smooth radial vignette halo behind player (NO harsh cross spikes, keeps OLED midnight!)
	if (MeshPlane && (MatSoftHalo || MatFlareAdd))
	{
		StudioBackAuraComp->SetStaticMesh(MeshPlane);
		StudioBackAuraComp->SetRelativeLocation(FVector(0.f, 120.f, 126.f));
		StudioBackAuraComp->SetRelativeRotation(CardFaceNegYRot());
		StudioBackAuraComp->SetRelativeScale3D(FVector(2.55f, 2.55f, 1.f));
		StudioAuraMID = UMaterialInstanceDynamic::Create(MatSoftHalo ? MatSoftHalo.Get() : MatFlareAdd.Get(), this);
		StudioAuraMID->SetScalarParameterValue(TEXT("Intensity"), 0.30f);
		StudioBackAuraComp->SetMaterial(0, StudioAuraMID);
	}
	// ~100 delicate rising glowing ember pinpoints strictly around player hero side (keep right text area clean!)
	if (MeshSphere && MatEmissiveAdd)
	{
		StudioEmbersISM->SetStaticMesh(MeshSphere);
		StudioEmbersMID = UMaterialInstanceDynamic::Create(MatEmissiveAdd, this);
		StudioEmbersMID->SetScalarParameterValue(TEXT("Intensity"), 2.0f);
		StudioEmbersMID->SetScalarParameterValue(TEXT("Opacity"), 0.80f);
		StudioEmbersISM->SetMaterial(0, StudioEmbersMID);
		FRandomStream Rng(445511);
		StudioEmberSeeds.Reset();
		for (int32 i = 0; i < 100; ++i)
		{
			StudioEmberSeeds.Add(FVector(Rng.FRandRange(-95.f, 120.f), Rng.FRandRange(-45.f, 120.f), Rng.FRandRange(0.f, 260.f)));
			StudioEmbersISM->AddInstance(FTransform(FRotator::ZeroRotator, FVector::ZeroVector, FVector(Rng.FRandRange(0.003f, 0.0075f))));
		}
	}

	// Compact floating spinning card (exact 3:4, 18cm x 24cm) with mirrored back & glowing palm ring!
	const FRotator FaceNegY = CardFaceNegYRot();
	if (MeshPlane && MatPlasmaRing)
	{
		HeldPalmRingComp->SetStaticMesh(MeshPlane);
		HeldPalmRingComp->SetRelativeScale3D(FVector(0.36f, 0.36f, 1.f));
		HeldPalmRingMID = UMaterialInstanceDynamic::Create(MatPlasmaRing, this);
		HeldPalmRingMID->SetScalarParameterValue(TEXT("Intensity"), 3.0f);
		HeldPalmRingComp->SetMaterial(0, HeldPalmRingMID);
	}
	if (MeshPlane && (MatSoftHalo || MatFlareAdd))
	{
		HeldCardAura->SetStaticMesh(MeshPlane);
		HeldCardAura->SetRelativeLocation(FVector(0.f, 8.f, 0.f)); // strictly behind spinning slab, never rotates edge-on!
		HeldCardAura->SetRelativeRotation(FaceNegY);
		HeldCardAura->SetRelativeScale3D(FVector(0.46f, 0.58f, 1.f));
		HeldAuraMID = UMaterialInstanceDynamic::Create(MatSoftHalo ? MatSoftHalo.Get() : MatFlareAdd.Get(), this);
		HeldAuraMID->SetScalarParameterValue(TEXT("Intensity"), 0.55f);
		HeldCardAura->SetMaterial(0, HeldAuraMID);
	}
	if (MeshCube && MatEmissiveOpaque)
	{
		HeldCardBorder->SetStaticMesh(MeshCube);
		HeldCardBorder->SetRelativeScale3D(FVector(0.192f, 0.010f, 0.252f)); // slim 1.0cm beveled glowing slab matching 3:4
		HeldBorderMID = UMaterialInstanceDynamic::Create(MatEmissiveOpaque, this);
		HeldCardBorder->SetMaterial(0, HeldBorderMID);
	}
	if (MeshPlane && MatCardSurface)
	{
		HeldCardFront->SetStaticMesh(MeshPlane);
		HeldCardFront->SetRelativeLocation(FVector(0.f, -0.58f, 0.f));
		HeldCardFront->SetRelativeRotation(FaceNegY);
		HeldCardFront->SetRelativeScale3D(FVector(0.18f, 0.24f, 1.f)); // exact 3:4 (18cm x 24cm)
		HeldFrontMID = UMaterialInstanceDynamic::Create(MatCardSurface, this);
		HeldCardFront->SetMaterial(0, HeldFrontMID);

		// Mirror back: same FaceNegY rotation + two_sided Unlit card surface placed on +Y side of slab!
		HeldCardBack->SetStaticMesh(MeshPlane);
		HeldCardBack->SetRelativeLocation(FVector(0.f, 0.58f, 0.f));
		HeldCardBack->SetRelativeRotation(FaceNegY);
		HeldCardBack->SetRelativeScale3D(FVector(0.18f, 0.24f, 1.f));
		HeldBackMID = UMaterialInstanceDynamic::Create(MatCardSurface, this);
		HeldCardBack->SetMaterial(0, HeldBackMID);
	}
	if (MeshPlane && MatTexAlpha)
	{
		HeldCardCrestOverlay->SetStaticMesh(MeshPlane);
		HeldCardCrestOverlay->SetRelativeLocation(FVector(0.f, -0.92f, 0.f));
		HeldCardCrestOverlay->SetRelativeRotation(FaceNegY);
		HeldCardCrestOverlay->SetRelativeScale3D(FVector(0.10f, 0.10f, 1.f));
		HeldCrestMID = UMaterialInstanceDynamic::Create(MatTexAlpha, this);
		HeldCardCrestOverlay->SetMaterial(0, HeldCrestMID);

		HeldCardCrestOverlayBack->SetStaticMesh(MeshPlane);
		HeldCardCrestOverlayBack->SetRelativeLocation(FVector(0.f, 0.92f, 0.f));
		HeldCardCrestOverlayBack->SetRelativeRotation(FaceNegY);
		HeldCardCrestOverlayBack->SetRelativeScale3D(FVector(0.10f, 0.10f, 1.f));
		HeldCrestBackMID = UMaterialInstanceDynamic::Create(MatTexAlpha, this);
		HeldCardCrestOverlayBack->SetMaterial(0, HeldCrestBackMID);
	}
}

void AFootballGachaStageActor::EnsureCardPool(int32 Count)
{
	const FRotator FaceNegY = CardFaceNegYRot();
	const FRotator FacePosY = CardFacePosYRot();

	while (CardPool.Num() < Count)
	{
		const int32 Idx = CardPool.Num();
		FGachaCardVisual CV;
		CV.Root = NewObject<USceneComponent>(this, *FString::Printf(TEXT("GachaCard_%d"), Idx));
		CV.Root->SetupAttachment(CardsGroup);
		CV.Root->RegisterComponent();

		// Soft outer glow halo plate behind each hovering card
		CV.OuterGlowPlate = NewObject<UStaticMeshComponent>(this, *FString::Printf(TEXT("GachaCardGlow_%d"), Idx));
		CV.OuterGlowPlate->SetupAttachment(CV.Root);
		CV.OuterGlowPlate->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		CV.OuterGlowPlate->SetCastShadow(false);
		CV.OuterGlowPlate->SetStaticMesh(MeshPlane);
		CV.OuterGlowPlate->SetRelativeLocation(FVector(0.f, 0.8f, 0.f));
		CV.OuterGlowPlate->SetRelativeRotation(FaceNegY);
		CV.OuterGlowPlate->SetRelativeScale3D(FVector(0.84f, 1.16f, 1.f));
		if (MatSoftHalo || MatFlareAdd)
		{
			CV.OuterGlowMID = UMaterialInstanceDynamic::Create(MatSoftHalo ? MatSoftHalo.Get() : MatFlareAdd.Get(), this);
			CV.OuterGlowPlate->SetMaterial(0, CV.OuterGlowMID);
		}
		CV.OuterGlowPlate->RegisterComponent();

		// Subtle vertical soft rarity light pillar rising through card
		CV.PillarBeam = NewObject<UStaticMeshComponent>(this, *FString::Printf(TEXT("GachaCardPillar_%d"), Idx));
		CV.PillarBeam->SetupAttachment(CV.Root);
		CV.PillarBeam->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		CV.PillarBeam->SetCastShadow(false);
		CV.PillarBeam->SetStaticMesh(MeshPlane);
		CV.PillarBeam->SetRelativeLocation(FVector(0.f, 1.4f, 0.f));
		CV.PillarBeam->SetRelativeRotation(FaceNegY);
		CV.PillarBeam->SetRelativeScale3D(FVector(0.38f, 1.85f, 1.f));
		if (MatBeamAdd)
		{
			CV.PillarMID = UMaterialInstanceDynamic::Create(MatBeamAdd, this);
			CV.PillarMID->SetScalarParameterValue(TEXT("PulseSpeed"), 0.35f);
			CV.PillarBeam->SetMaterial(0, CV.PillarMID);
		}
		CV.PillarBeam->RegisterComponent();

		// Thin precision metallic bevel rim
		CV.BorderPlate = NewObject<UStaticMeshComponent>(this, *FString::Printf(TEXT("GachaCardBorder_%d"), Idx));
		CV.BorderPlate->SetupAttachment(CV.Root);
		CV.BorderPlate->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		CV.BorderPlate->SetCastShadow(false);
		CV.BorderPlate->SetStaticMesh(MeshCube);
		CV.BorderPlate->SetRelativeScale3D(FVector(0.45f, 0.014f, 0.67f));
		if (MatEmissiveOpaque)
		{
			CV.BorderMID = UMaterialInstanceDynamic::Create(MatEmissiveOpaque, this);
			CV.BorderPlate->SetMaterial(0, CV.BorderMID);
		}
		CV.BorderPlate->RegisterComponent();

		// 2x HD Embossed Card Back with animated holographic foil sheen!
		CV.BackPlate = NewObject<UStaticMeshComponent>(this, *FString::Printf(TEXT("GachaCardBack_%d"), Idx));
		CV.BackPlate->SetupAttachment(CV.Root);
		CV.BackPlate->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		CV.BackPlate->SetCastShadow(false);
		CV.BackPlate->SetStaticMesh(MeshPlane);
		CV.BackPlate->SetRelativeLocation(FVector(0.f, -0.95f, 0.f));
		CV.BackPlate->SetRelativeRotation(FaceNegY);
		CV.BackPlate->SetRelativeScale3D(FVector(0.435f, 0.65f, 1.f));
		if (MatCardBackV2)
		{
			CV.BackMID = UMaterialInstanceDynamic::Create(MatCardBackV2, this);
			CV.BackMID->SetTextureParameterValue(TEXT("CardTex"), TexCardBackV2);
			CV.BackPlate->SetMaterial(0, CV.BackMID);
		}
		CV.BackPlate->RegisterComponent();

		// Embossed Club Crest inside central medallion
		CV.CrestDecal = NewObject<UStaticMeshComponent>(this, *FString::Printf(TEXT("GachaCardCrest_%d"), Idx));
		CV.CrestDecal->SetupAttachment(CV.Root);
		CV.CrestDecal->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		CV.CrestDecal->SetCastShadow(false);
		CV.CrestDecal->SetStaticMesh(MeshPlane);
		CV.CrestDecal->SetRelativeLocation(FVector(0.f, -1.45f, 4.2f));
		CV.CrestDecal->SetRelativeRotation(FaceNegY);
		CV.CrestDecal->SetRelativeScale3D(FVector(0.22f, 0.22f, 1.f));
		if (MatTexAlpha)
		{
			CV.CrestMID = UMaterialInstanceDynamic::Create(MatTexAlpha, this);
			CV.CrestMID->SetTextureParameterValue(TEXT("Tex"), TexCrestEmpty);
			CV.CrestMID->SetScalarParameterValue(TEXT("Opacity"), 0.96f);
			CV.CrestMID->SetScalarParameterValue(TEXT("Brightness"), 1.05f);
			CV.CrestDecal->SetMaterial(0, CV.CrestMID);
		}
		CV.CrestDecal->RegisterComponent();

		// 5 true 3D faceted 5-pointed star meshes inside the recessed bottom star-dock!
		if (MatEmissiveOpaque)
		{
			CV.StarMID = UMaterialInstanceDynamic::Create(MatEmissiveOpaque, this);
		}
		for (int32 s = 0; s < 5; ++s)
		{
			UProceduralMeshComponent* StarC = NewObject<UProceduralMeshComponent>(this, *FString::Printf(TEXT("GachaStar_%d_%d"), Idx, s));
			StarC->SetupAttachment(CV.Root);
			StarC->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			StarC->SetCastShadow(false);
			BuildFivePointStarMesh(StarC, 2.55f, 1.08f, 0.9f);
			if (CV.StarMID) StarC->SetMaterial(0, CV.StarMID);
			StarC->RegisterComponent();
			CV.StarMeshes.Add(StarC);
		}

		// Opposite side FrontPlate
		CV.FrontPlate = NewObject<UStaticMeshComponent>(this, *FString::Printf(TEXT("GachaCardFront_%d"), Idx));
		CV.FrontPlate->SetupAttachment(CV.Root);
		CV.FrontPlate->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		CV.FrontPlate->SetCastShadow(false);
		CV.FrontPlate->SetStaticMesh(MeshPlane);
		CV.FrontPlate->SetRelativeLocation(FVector(0.f, 0.95f, 0.f));
		CV.FrontPlate->SetRelativeRotation(FacePosY);
		CV.FrontPlate->SetRelativeScale3D(FVector(0.435f, 0.65f, 1.f));
		if (MatCardSurface)
		{
			CV.FrontMID = UMaterialInstanceDynamic::Create(MatCardSurface, this);
			CV.FrontPlate->SetMaterial(0, CV.FrontMID);
		}
		CV.FrontPlate->RegisterComponent();

		CardPool.Add(CV);
	}
}

void AFootballGachaStageActor::PopulateCards()
{
	const int32 N = FMath::Min(Results.Num(), 10);
	EnsureCardPool(N);
	UYFootballGameInstance* GI = Cast<UYFootballGameInstance>(GetGameInstance());

	for (int32 i = 0; i < CardPool.Num(); ++i)
	{
		FGachaCardVisual& CV = CardPool[i];
		if (i >= N) { CV.Root->SetVisibility(false, true); continue; }

		const FFootballPlayerCard& P = Results[i].Player;
		CV.Star = FMath::Clamp(P.Star, 1, 5);
		CV.RarityCol = GetRarityColor(CV.Star);
		const FLinearColor GlowCol = GetRarityGlowColor(CV.Star);

		if (CV.OuterGlowMID)
		{
			CV.OuterGlowMID->SetVectorParameterValue(TEXT("Color"), GlowCol);
			CV.OuterGlowMID->SetScalarParameterValue(TEXT("Intensity"), CV.Star >= 5 ? 0.78f : (CV.Star == 4 ? 0.54f : 0.30f));
		}
		if (CV.PillarMID)
		{
			CV.PillarMID->SetVectorParameterValue(TEXT("Color"), GlowCol);
			CV.PillarMID->SetScalarParameterValue(TEXT("Intensity"), CV.Star >= 5 ? 0.48f : 0.24f);
		}
		if (CV.BorderMID)
		{
			CV.BorderMID->SetVectorParameterValue(TEXT("Color"), CV.RarityCol);
			CV.BorderMID->SetScalarParameterValue(TEXT("Intensity"), CV.Star >= 5 ? 1.55f : (CV.Star == 4 ? 1.35f : 1.05f));
		}
		if (CV.BackMID)
		{
			CV.BackMID->SetTextureParameterValue(TEXT("CardTex"), TexCardBackV2.Get());
			CV.BackMID->SetVectorParameterValue(TEXT("Tint"), FLinearColor::LerpUsingHSV(FLinearColor(0.24f, 0.27f, 0.34f, 1.f), CV.RarityCol, 0.72f));
			CV.BackMID->SetVectorParameterValue(TEXT("SheenColor"), GlowCol);
			CV.BackMID->SetScalarParameterValue(TEXT("Brightness"), 1.20f);
		}
		UTexture2D* CrestTex = TexCrestEmpty.Get();
		if (GI)
		{
			const FString RelCrest = GI->ResolveClubCrestPathByName(P.ClubCN);
			if (UTexture2D* Loaded = GI->GetOrLoadCrestTexture(RelCrest)) CrestTex = Loaded;
		}
		if (CV.CrestMID)
		{
			CV.CrestMID->SetTextureParameterValue(TEXT("Tex"), CrestTex ? CrestTex : TexCrestEmpty.Get());
			CV.CrestMID->SetScalarParameterValue(TEXT("Opacity"), 0.97f);
			CV.CrestMID->SetScalarParameterValue(TEXT("Brightness"), 1.12f);
		}
		if (CV.StarMID)
		{
			CV.StarMID->SetVectorParameterValue(TEXT("Color"), GlowCol);
			CV.StarMID->SetScalarParameterValue(TEXT("Intensity"), 2.8f);
		}
		const float Spacing = 5.6f;
		const float StartX = -0.5f * (CV.Star - 1) * Spacing;
		for (int32 s = 0; s < 5; ++s)
		{
			const bool bShow = s < CV.Star;
			CV.StarMeshes[s]->SetVisibility(bShow);
			if (bShow)
			{
				CV.StarMeshes[s]->SetRelativeLocation(FVector(StartX + s * Spacing, -1.55f, -21.2f));
			}
		}
		UTexture2D* FrontTex = (GI && !P.CardFile.IsEmpty()) ? GI->GetOrLoadCardTexture(P.CardFile) : nullptr;
		if (CV.FrontMID)
		{
			CV.FrontMID->SetTextureParameterValue(TEXT("CardTex"), FrontTex ? FrontTex : TexCardBackV2.Get());
			CV.FrontMID->SetVectorParameterValue(TEXT("Tint"), FrontTex ? FLinearColor::White : CV.RarityCol);
		}

		const FVector BallCenter(0.f, 0.f, 1750.f);
		if (N == 1)
		{
			CV.Root->SetRelativeLocation(BallCenter + FVector(0.f, -155.f, 0.f));
			CV.Root->SetRelativeRotation(FRotator(0.f, 0.f, 0.f));
		}
		else
		{
			const int32 Row = (i < 5) ? 0 : 1;
			const int32 Col = (i < 5) ? i : (i - 5);
			const float Az = FMath::DegreesToRadians(-56.f + Col * 28.f);
			const float Radius = (Row == 0) ? 225.f : 245.f;
			const float ZOff = (Row == 0) ? 62.f : -62.f;
			const FVector Pos = BallCenter + FVector(FMath::Sin(Az) * Radius, -FMath::Cos(Az) * Radius, ZOff);
			CV.Root->SetRelativeLocation(Pos);
			const FRotator FaceCam = (FVector(0.f, -660.f, 1750.f) - Pos).Rotation();
			CV.Root->SetRelativeRotation(FRotator(0.f, FaceCam.Yaw + 90.f, 0.f));
		}
		CV.Root->SetVisibility(true, true);
	}
}

void AFootballGachaStageActor::FacePlaneToCamera(UStaticMeshComponent* Comp, const FVector& LocalPos, const FVector& CamLocalPos)
{
	const FVector Nrm = (CamLocalPos - LocalPos).GetSafeNormal();
	FVector Rgt = FVector::CrossProduct(FVector::UpVector, Nrm).GetSafeNormal();
	if (Rgt.IsNearlyZero()) Rgt = FVector::RightVector;
	const FVector PUp = FVector::CrossProduct(Nrm, Rgt).GetSafeNormal();
	Comp->SetRelativeLocation(LocalPos);
	Comp->SetRelativeRotation(FRotationMatrix::MakeFromXY(Rgt, PUp).Rotator());
}

void AFootballGachaStageActor::UpdateBurstStreaks(float Expand01, float Alpha01)
{
	const FVector Center(0.f, 0.f, 1750.f);
	for (int32 i = 0; i < BurstDirs.Num(); ++i)
	{
		const FVector D = BurstDirs[i];
		const float Dist = 50.f + Expand01 * (360.f + (i % 5) * 85.f);
		const float Len = (0.45f + (i % 3) * 0.25f) * Alpha01 * 2.2f;
		const FRotator Rot = D.Rotation();
		ShockStreaksISM->UpdateInstanceTransform(i, FTransform(Rot, Center + D * Dist, FVector(Len, 0.012f, 0.012f)), false, false, true);
	}
	ShockStreaksISM->MarkRenderStateDirty();
	if (ShockStreaksMID) ShockStreaksMID->SetScalarParameterValue(TEXT("Intensity"), Alpha01 * 3.8f);
}

void AFootballGachaStageActor::StartSequence(const TArray<FGachaPullResult>& InResults, ACameraActor* SharedCam)
{
	EnsureAssetsLoaded();
	Results = InResults;
	if (Results.Num() == 0) return;

	CamPtr = SharedCam;
	if (SharedCam && SharedCam->GetCameraComponent())
	{
		UCameraComponent* CC = SharedCam->GetCameraComponent();
		CC->bConstrainAspectRatio = false;
		CC->PostProcessSettings.bOverride_AutoExposureMethod = true;
		CC->PostProcessSettings.AutoExposureMethod = EAutoExposureMethod::AEM_Manual;
		CC->PostProcessSettings.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
		CC->PostProcessSettings.AutoExposureApplyPhysicalCameraExposure = false;
		CC->PostProcessSettings.bOverride_AutoExposureBias = true;
		CC->PostProcessSettings.AutoExposureBias = -0.35f;
		CC->PostProcessSettings.bOverride_BloomIntensity = true;
		CC->PostProcessSettings.BloomIntensity = 0.72f;
		CC->PostProcessSettings.bOverride_BloomThreshold = true;
		CC->PostProcessSettings.BloomThreshold = 0.85f;
		CC->PostProcessBlendWeight = 1.0f;
	}

	SetActorLocation(StageWorldOrigin);
	SetActorHiddenInGame(false);
	PopulateCards();

	Phase = EGachaStagePhase::DarkDropAndPitch;
	Elapsed = 0.f;
	CloseupElapsed = 0.f;
	ActiveCloseupIdx = -1;
	bSfxWebPlayed = bSfxOrbitPlayed = bSfxShockPlayed = false;

	SetIntroGroupVisible(true, false, false, false, false);
	CloseupGroup->SetVisibility(false, true);
	PlaySfx(SfxGreenlight, 0.85f);
	OnCloseupChanged.ExecuteIfBound(-1);
	UpdateIntroTimeline(0.f);
}

void AFootballGachaStageActor::StopSequence()
{
	Phase = EGachaStagePhase::Idle;
	ActiveCloseupIdx = -1;
	SetActorHiddenInGame(true);
	if (ACameraActor* A = CamPtr.Get())
		if (UCameraComponent* CC = A->GetCameraComponent()) CC->PostProcessBlendWeight = 0.f;
}

void AFootballGachaStageActor::AdvanceOrSkipPlayer()
{
	if (!IsActive()) return;
	if (Phase != EGachaStagePhase::PlayerCloseup) { SetupCloseupForPlayer(0); return; }
	if (ActiveCloseupIdx + 1 < Results.Num()) SetupCloseupForPlayer(ActiveCloseupIdx + 1);
	else SkipToEnd();
}

void AFootballGachaStageActor::SkipToEnd()
{
	if (Phase == EGachaStagePhase::Idle || Phase == EGachaStagePhase::Finished) return;
	Phase = EGachaStagePhase::Finished;
	ActiveCloseupIdx = -1;
	SetActorHiddenInGame(true);
	if (ACameraActor* A = CamPtr.Get())
		if (UCameraComponent* CC = A->GetCameraComponent()) CC->PostProcessBlendWeight = 0.f;
	PlaySfx(SfxSettle, 0.80f);
	OnCloseupChanged.ExecuteIfBound(-1);
	OnSequenceFinished.ExecuteIfBound();
}

void AFootballGachaStageActor::SetIntroGroupVisible(bool bPitch, bool bWeb, bool bBall, bool bShock, bool bCards)
{
	PitchPlaneComp->SetVisibility(bPitch);
	BowlMeshComp->SetVisibility(bPitch);
	BowlRibsMeshComp->SetVisibility(bPitch);
	RimLightsMeshComp->SetVisibility(bPitch);
	FloodBeamsMeshComp->SetVisibility(bPitch);
	CrowdSparksISM->SetVisibility(bPitch);

	LightWebMeshComp->SetVisibility(bWeb);
	WebSparksISM->SetVisibility(bWeb);

	GoldenBallPivot->SetVisibility(bBall, true);
	BallFlareComp->SetVisibility(bBall);
	OrbitRing1Comp->SetVisibility(bBall);
	OrbitRing2Comp->SetVisibility(bBall);
	OrbitRing3Comp->SetVisibility(bBall);
	BallDustISM->SetVisibility(bBall);

	ShockwaveRing1Comp->SetVisibility(bShock);
	ShockwaveRing2Comp->SetVisibility(bShock);
	ShockwaveRing3Comp->SetVisibility(bShock);
	ShockShellSphereComp->SetVisibility(bShock);
	ShockStreaksISM->SetVisibility(bShock);

	CardsGroup->SetVisibility(bCards, true);
}

void AFootballGachaStageActor::TickSequence(float DeltaTime)
{
	if (!IsActive()) return;
#if WITH_EDITOR
	if (!PortraitFolder.IsEmpty() && Phase==EGachaStagePhase::PlayerCloseup) { ReviewPortraits(); return; }
	if (FParse::Param(FCommandLine::Get(), TEXT("YFGachaFreeze"))) return;
#endif
	const float Dt = FMath::Clamp(DeltaTime, 0.f, 0.05f);
	if (Phase != EGachaStagePhase::PlayerCloseup)
	{
		Elapsed += Dt;
		if (Elapsed >= T_CARDS_END) { SetupCloseupForPlayer(0); return; }
		if (Elapsed >= T_SHOCK_END) Phase = EGachaStagePhase::CardsMaterialize;
		else if (Elapsed >= T_ORBIT_END) Phase = EGachaStagePhase::ShockwaveBurst;
		else if (Elapsed >= T_APPROACH_END) Phase = EGachaStagePhase::BallOrbitAndPulse;
		else if (Elapsed >= T_WEB_END) Phase = EGachaStagePhase::BallApproach;
		else if (Elapsed >= T_PITCH_END) Phase = EGachaStagePhase::AscendLightWeb;
		else Phase = EGachaStagePhase::DarkDropAndPitch;
		UpdateIntroTimeline(Elapsed);
	}
	else
	{
		CloseupElapsed += Dt;
		if (CloseupElapsed >= CloseupDuration)
		{
			if (ActiveCloseupIdx + 1 < Results.Num()) { SetupCloseupForPlayer(ActiveCloseupIdx + 1); return; }
			SkipToEnd();
			return;
		}
		UpdateCloseupTimeline(CloseupElapsed);
	}
}

void AFootballGachaStageActor::UpdateIntroTimeline(float T)
{
	const FVector BallCenter(0.f, 0.f, 1750.f);

	if (T < T_PITCH_END)
	{
		SetIntroGroupVisible(true, false, false, false, false);
		CloseupGroup->SetVisibility(false, true);
		const float U = T / T_PITCH_END;
		const float Expand = EaseOutCubic(FMath::Clamp((U - 0.12f) / 0.88f, 0.f, 1.f));
		if (PitchMID)
		{
			PitchMID->SetScalarParameterValue(TEXT("RevealRadius"), Expand * 0.92f);
			PitchMID->SetScalarParameterValue(TEXT("Intensity"), 0.50f + Expand * 0.95f);
			PitchMID->SetScalarParameterValue(TEXT("EdgeIntensity"), FMath::Lerp(5.8f, 1.6f, Expand));
		}
		if (RimMID) RimMID->SetScalarParameterValue(TEXT("Intensity"), Expand * 2.2f);
		if (FloodBeamsMID) FloodBeamsMID->SetScalarParameterValue(TEXT("Intensity"), Expand * 0.72f);
		if (CrowdSparksMID) CrowdSparksMID->SetScalarParameterValue(TEXT("Intensity"), Expand * 2.1f);
		PitchEmeraldLight->SetIntensity(Expand * 110.f);
		BallKeyLight->SetIntensity(0.f);

		const FVector CamLoc = FMath::Lerp(FVector(0.f, -1800.f, 3600.f), FVector(0.f, -4900.f, 700.f), EaseInOutCubic(U));
		const FVector LookAt = FMath::Lerp(FVector(0.f, 0.f, 0.f), FVector(0.f, 1400.f, 380.f), EaseInOutCubic(U));
		ApplyCameraPose(CamLoc, LookAt, FMath::Lerp(54.f, 58.f, U));
	}
	else if (T < T_WEB_END)
	{
		if (!bSfxWebPlayed) { bSfxWebPlayed = true; PlaySfx(SfxLightweb, 0.82f); }
		SetIntroGroupVisible(true, true, false, false, false);
		const float U = (T - T_PITCH_END) / (T_WEB_END - T_PITCH_END);
		const float Ease = EaseInOutCubic(U);
		if (PitchMID) PitchMID->SetScalarParameterValue(TEXT("RevealRadius"), 0.95f);
		if (RimMID) RimMID->SetScalarParameterValue(TEXT("Intensity"), 2.4f);
		if (FloodBeamsMID) FloodBeamsMID->SetScalarParameterValue(TEXT("Intensity"), 0.85f);
		if (CrowdSparksMID) CrowdSparksMID->SetScalarParameterValue(TEXT("Intensity"), 2.0f);
		if (WebMID) WebMID->SetScalarParameterValue(TEXT("Intensity"), Smooth01(U * 1.4f) * 3.4f);
		if (WebSparksMID) WebSparksMID->SetScalarParameterValue(TEXT("Intensity"), Smooth01(U * 1.3f) * 3.2f);
		PitchEmeraldLight->SetIntensity(120.f * (1.f - U * 0.4f));

		const FVector CamLoc = FMath::Lerp(FVector(0.f, -4900.f, 700.f), FVector(0.f, -2100.f, 1980.f), Ease);
		const FVector LookAt = FMath::Lerp(FVector(0.f, 1400.f, 380.f), FVector(0.f, 800.f, 2320.f), Ease);
		ApplyCameraPose(CamLoc, LookAt, FMath::Lerp(58.f, 66.f, Ease));
	}
	else if (T < T_APPROACH_END)
	{
		SetIntroGroupVisible(true, true, true, false, false);
		const float U = (T - T_WEB_END) / (T_APPROACH_END - T_WEB_END);
		const float Ease = EaseOutCubic(U);
		const FVector BallPos = FMath::Lerp(FVector(0.f, 2400.f, 2150.f), BallCenter, Ease);
		const FVector CamLoc = FMath::Lerp(FVector(0.f, -2100.f, 1980.f), FVector(0.f, -265.f, 1765.f), Ease);

		GoldenBallPivot->SetRelativeLocation(BallPos);
		GoldenBallPivot->SetRelativeScale3D(FVector(FMath::Lerp(1.2f, 2.2f, Ease)));
		GoldenBallPivot->SetRelativeRotation(FRotator(U * 260.f, U * 500.f, U * 120.f));
		OrbitRing1Comp->SetRelativeLocation(BallPos); OrbitRing1Comp->SetRelativeRotation(FRotator(24.f, U * 180.f, 15.f));
		OrbitRing2Comp->SetRelativeLocation(BallPos); OrbitRing2Comp->SetRelativeRotation(FRotator(-38.f, -U * 220.f, 32.f));
		OrbitRing3Comp->SetRelativeLocation(BallPos); OrbitRing3Comp->SetRelativeRotation(FRotator(68.f, U * 130.f, -24.f));
		FacePlaneToCamera(BallFlareComp, BallPos, CamLoc);
		BallFlareComp->SetRelativeScale3D(FVector(FMath::Lerp(1.2f, 2.6f, Ease), FMath::Lerp(1.2f, 2.6f, Ease), 1.f));
		if (BallFlareMID) BallFlareMID->SetScalarParameterValue(TEXT("Intensity"), 0.55f + Ease * 0.9f);
		BallKeyLight->SetRelativeLocation(BallPos + FVector(-140.f, -240.f, 160.f));
		BallKeyLight->SetIntensity(110.f + Ease * 120.f);
		ApplyCameraPose(CamLoc, BallPos, FMath::Lerp(66.f, 44.f, Ease));
	}
	else if (T < T_ORBIT_END)
	{
		if (!bSfxOrbitPlayed) { bSfxOrbitPlayed = true; PlaySfx(SfxStarorbit, 0.88f); }
		SetIntroGroupVisible(true, true, true, false, false);
		const float U = (T - T_APPROACH_END) / (T_ORBIT_END - T_APPROACH_END);
		const float OrbitAng = U * 2.f * PI;
		const float Dist = FMath::Lerp(265.f, 210.f, EaseInOutCubic(U));
		const FVector CamLoc = BallCenter + FVector(FMath::Sin(OrbitAng) * Dist, -FMath::Cos(OrbitAng) * Dist, FMath::Sin(U * PI) * 32.f);

		const float SpinDeg = 240.f * U + 2200.f * U * U * U;
		GoldenBallPivot->SetRelativeLocation(BallCenter);
		GoldenBallPivot->SetRelativeScale3D(FVector(2.2f));
		GoldenBallPivot->SetRelativeRotation(FRotator(SpinDeg * 0.42f, SpinDeg, SpinDeg * 0.25f));

		const float PulseFreq = 3.0f + 16.0f * U;
		const float Pulse = 0.5f + 0.5f * FMath::Sin(U * PulseFreq * PI);
		if (GoldBallMID)
		{
			GoldBallMID->SetScalarParameterValue(TEXT("StarIntensity"), 1.8f + U * 1.6f + Pulse * 1.2f);
			GoldBallMID->SetScalarParameterValue(TEXT("PulseIntensity"), 0.35f + Pulse * 0.65f);
		}
		// 3 accelerating tilted gyroscope astrolabe rings
		OrbitRing1Comp->SetRelativeLocation(BallCenter); OrbitRing1Comp->SetRelativeRotation(FRotator(24.f + U * 90.f, SpinDeg * 0.35f, 15.f));
		OrbitRing2Comp->SetRelativeLocation(BallCenter); OrbitRing2Comp->SetRelativeRotation(FRotator(-38.f - U * 110.f, -SpinDeg * 0.48f, 32.f));
		OrbitRing3Comp->SetRelativeLocation(BallCenter); OrbitRing3Comp->SetRelativeRotation(FRotator(68.f, SpinDeg * 0.26f, -24.f + U * 75.f));
		if (OrbitRingMID) OrbitRingMID->SetScalarParameterValue(TEXT("Intensity"), 1.8f + U * 2.2f + Pulse * 1.8f);

		// Silky anamorphic lens flare behind ball
		FacePlaneToCamera(BallFlareComp, BallCenter, CamLoc);
		const float FlareSz = 2.6f + U * 1.4f + Pulse * 0.9f;
		BallFlareComp->SetRelativeScale3D(FVector(FlareSz, FlareSz * 0.85f, 1.f));
		if (BallFlareMID) BallFlareMID->SetScalarParameterValue(TEXT("Intensity"), 0.95f + U * 1.2f + Pulse * 0.8f);

		// Swirling orbital dust motes pulled closer
		for (int32 i = 0; i < BallDustSeeds.Num(); ++i)
		{
			const FVector& Sd = BallDustSeeds[i];
			const float Ang = Sd.X + T * (1.4f + U * 3.8f);
			const float R = Sd.Y * FMath::Lerp(1.1f, 0.72f, U);
			const float Z = Sd.Z * FMath::Lerp(1.1f, 0.65f, U) + FMath::Sin(T * 2.5f + i) * 6.f;
			BallDustISM->UpdateInstanceTransform(i, FTransform(FRotator::ZeroRotator, BallCenter + FVector(FMath::Cos(Ang) * R, FMath::Sin(Ang) * R, Z), FVector(0.0040f + (i % 3) * 0.0022f)), false, false, true);
		}
		BallDustISM->MarkRenderStateDirty();

		if (WebMID) WebMID->SetScalarParameterValue(TEXT("Intensity"), 1.6f);
		if (WebSparksMID) WebSparksMID->SetScalarParameterValue(TEXT("Intensity"), 2.0f);
		BallKeyLight->SetRelativeLocation(CamLoc + FVector(0.f, 0.f, 70.f));
		BallKeyLight->SetIntensity(170.f + Pulse * 80.f);
		ApplyCameraPose(CamLoc, BallCenter, FMath::Lerp(44.f, 48.f, U));
	}
	else if (T < T_SHOCK_END)
	{
		if (!bSfxShockPlayed) { bSfxShockPlayed = true; PlaySfx(SfxShockwave, 0.95f); }
		SetIntroGroupVisible(true, true, true, true, T > T_ORBIT_END + 0.25f);
		const float U = (T - T_ORBIT_END) / (T_SHOCK_END - T_ORBIT_END);
		const float Expand = EaseOutCubic(U);
		const float Fade = 1.f - FMath::Clamp((U - 0.14f) / 0.86f, 0.f, 1.f);

		GoldenBallPivot->SetRelativeLocation(BallCenter);
		GoldenBallPivot->SetRelativeScale3D(FVector(FMath::Lerp(2.2f, 1.35f, Expand)));
		GoldenBallPivot->SetRelativeRotation(FRotator(U * 140.f, U * 920.f, 0.f));

		// Triple concentric plasma shockwaves
		ShockwaveRing1Comp->SetRelativeLocation(BallCenter);
		ShockwaveRing1Comp->SetRelativeRotation(FRotator(0.f, U * 40.f, 0.f));
		ShockwaveRing1Comp->SetRelativeScale3D(FVector(FMath::Lerp(1.0f, 24.f, Expand), FMath::Lerp(1.0f, 24.f, Expand), 1.f));
		if (Shock1MID) Shock1MID->SetScalarParameterValue(TEXT("Intensity"), Fade * 3.8f);

		ShockwaveRing2Comp->SetRelativeLocation(BallCenter);
		ShockwaveRing2Comp->SetRelativeRotation(FRotator(68.f, 28.f - U * 30.f, 14.f));
		ShockwaveRing2Comp->SetRelativeScale3D(FVector(FMath::Lerp(0.8f, 18.f, FMath::Clamp(Expand * 1.15f, 0.f, 1.f)), FMath::Lerp(0.8f, 18.f, FMath::Clamp(Expand * 1.15f, 0.f, 1.f)), 1.f));
		if (Shock2MID) Shock2MID->SetScalarParameterValue(TEXT("Intensity"), Fade * 2.8f);

		ShockwaveRing3Comp->SetRelativeLocation(BallCenter);
		ShockwaveRing3Comp->SetRelativeRotation(FRotator(-48.f, -35.f + U * 22.f, -18.f));
		ShockwaveRing3Comp->SetRelativeScale3D(FVector(FMath::Lerp(0.6f, 14.f, FMath::Clamp(Expand * 0.85f, 0.f, 1.f)), FMath::Lerp(0.6f, 14.f, FMath::Clamp(Expand * 0.85f, 0.f, 1.f)), 1.f));
		if (Shock3MID) Shock3MID->SetScalarParameterValue(TEXT("Intensity"), Fade * 2.2f);

		// Expanding translucent Fresnel energy sphere dome
		ShockShellSphereComp->SetRelativeLocation(BallCenter);
		ShockShellSphereComp->SetRelativeScale3D(FVector(FMath::Lerp(1.0f, 11.5f, Expand)));
		if (ShockShellMID) ShockShellMID->SetScalarParameterValue(TEXT("Intensity"), Fade * 1.65f);

		UpdateBurstStreaks(Expand, Fade);

		const FVector CamLoc = FMath::Lerp(FVector(0.f, -220.f, 1760.f), FVector(0.f, -580.f, 1765.f), Expand);
		FacePlaneToCamera(BallFlareComp, BallCenter, CamLoc);
		BallFlareComp->SetRelativeScale3D(FVector(FMath::Lerp(5.5f, 2.2f, Expand)));
		if (BallFlareMID) BallFlareMID->SetScalarParameterValue(TEXT("Intensity"), Fade * 2.4f);

		const float CardEmergence = EaseOutCubic(FMath::Clamp((U - 0.25f) / 0.75f, 0.f, 1.f));
		for (int32 i = 0; i < Results.Num() && i < CardPool.Num(); ++i)
			CardPool[i].Root->SetRelativeScale3D(FVector(CardEmergence));

		const float ShakeAmp = (1.f - U) * 14.f;
		const FVector Shake(FMath::Sin(T * 73.f) * ShakeAmp, FMath::Cos(T * 59.f) * ShakeAmp * 0.6f, FMath::Sin(T * 97.f + 1.3f) * ShakeAmp);
		ApplyCameraPose(CamLoc, BallCenter, FMath::Lerp(48.f, 54.f, Expand), Shake);
	}
	else
	{
		SetIntroGroupVisible(true, true, true, false, true);
		const float U = (T - T_SHOCK_END) / (T_CARDS_END - T_SHOCK_END);
		GoldenBallPivot->SetRelativeLocation(BallCenter + FVector(0.f, 0.f, FMath::Sin(T * 2.2f) * 6.f));
		GoldenBallPivot->SetRelativeScale3D(FVector(1.30f));
		GoldenBallPivot->SetRelativeRotation(FRotator(0.f, T * 72.f, 10.f));
		OrbitRing1Comp->SetRelativeLocation(BallCenter); OrbitRing1Comp->SetRelativeRotation(FRotator(24.f, T * 38.f, 15.f));
		OrbitRing2Comp->SetRelativeLocation(BallCenter); OrbitRing2Comp->SetRelativeRotation(FRotator(-38.f, -T * 46.f, 32.f));
		OrbitRing3Comp->SetRelativeLocation(BallCenter); OrbitRing3Comp->SetRelativeRotation(FRotator(68.f, T * 28.f, -24.f));
		if (OrbitRingMID) OrbitRingMID->SetScalarParameterValue(TEXT("Intensity"), 1.6f);
		if (GoldBallMID) { GoldBallMID->SetScalarParameterValue(TEXT("StarIntensity"), 1.8f); GoldBallMID->SetScalarParameterValue(TEXT("PulseIntensity"), 0.45f); }
		if (WebMID) WebMID->SetScalarParameterValue(TEXT("Intensity"), 0.85f);
		if (WebSparksMID) WebSparksMID->SetScalarParameterValue(TEXT("Intensity"), 1.6f);
		if (BallDustMID) BallDustMID->SetScalarParameterValue(TEXT("Intensity"), 1.5f);

		const float DriftX = FMath::Sin((U - 0.5f) * 1.1f) * 42.f;
		const FVector CamLoc = (Results.Num() == 1)
			? FVector(DriftX * 0.3f, -430.f, 1756.f)
			: FVector(DriftX, -660.f, 1756.f);
		FacePlaneToCamera(BallFlareComp, BallCenter, CamLoc);
		BallFlareComp->SetRelativeScale3D(FVector(2.2f));
		if (BallFlareMID) BallFlareMID->SetScalarParameterValue(TEXT("Intensity"), 0.72f);

		for (int32 i = 0; i < Results.Num() && i < CardPool.Num(); ++i)
		{
			CardPool[i].Root->SetRelativeScale3D(FVector(1.f));
			const FVector Base = CardPool[i].Root->GetRelativeLocation();
			const float TargetZ = (Results.Num() == 1 ? 1752.f : (i < 5 ? 1812.f : 1688.f)) + FMath::Sin(T * 2.8f + i * 0.7f) * 4.0f;
			CardPool[i].Root->SetRelativeLocation(FVector(Base.X, Base.Y, TargetZ));
		}
		ApplyCameraPose(CamLoc, BallCenter, Results.Num() == 1 ? 46.f : 54.f);
	}
}

void AFootballGachaStageActor::SetupCloseupForPlayer(int32 Idx)
{
	if (!Results.IsValidIndex(Idx)) { SkipToEnd(); return; }
	Phase = EGachaStagePhase::PlayerCloseup;
	ActiveCloseupIdx = Idx;
	CloseupElapsed = 0.f;

	const FFootballPlayerCard& P = Results[Idx].Player;
	const int32 Star = FMath::Clamp(P.Star, 1, 5);
	CloseupDuration = (Star >= 5) ? 3.4f : 2.6f;
	bActiveIsGK = (P.Zone == EFootballZone::GK);

	// Pure luxury studio stage — ZERO cluttered thick flat ribbons!
	SetIntroGroupVisible(false, false, false, false, false);
	PitchEmeraldLight->SetIntensity(0.f);
	BallKeyLight->SetIntensity(0.f);
	CloseupGroup->SetVisibility(true, true);

	const FLinearColor RarCol = GetRarityColor(Star);
	const FLinearColor GlowCol = GetRarityGlowColor(Star);

	if (PedestalRingMID) { PedestalRingMID->SetVectorParameterValue(TEXT("Tint"), GlowCol); PedestalRingMID->SetScalarParameterValue(TEXT("Intensity"), Star >= 5 ? 2.6f : 1.8f); }
	if (PedestalMID) PedestalMID->SetVectorParameterValue(TEXT("Color"), FLinearColor::LerpUsingHSV(FLinearColor(0.01f, 0.015f, 0.025f, 1.f), RarCol, 0.14f));
	if (StudioHaloMID) { StudioHaloMID->SetVectorParameterValue(TEXT("Color"), GlowCol); StudioHaloMID->SetScalarParameterValue(TEXT("Intensity"), Star >= 5 ? 1.45f : (Star >= 3 ? 1.05f : 0.72f)); }
	if (StudioBeamMID) { StudioBeamMID->SetVectorParameterValue(TEXT("Color"), GlowCol); StudioBeamMID->SetScalarParameterValue(TEXT("Intensity"), Star >= 5 ? 0.32f : (Star >= 3 ? 0.24f : 0.16f)); }
	if (StudioAuraMID) { StudioAuraMID->SetVectorParameterValue(TEXT("Color"), RarCol); StudioAuraMID->SetScalarParameterValue(TEXT("Intensity"), Star >= 5 ? 0.38f : (Star == 4 ? 0.28f : (Star == 3 ? 0.26f : 0.14f))); }
	if (StudioEmbersMID) { StudioEmbersMID->SetVectorParameterValue(TEXT("Color"), GlowCol); StudioEmbersMID->SetScalarParameterValue(TEXT("Intensity"), Star >= 5 ? 2.2f : 1.6f); }

	CloseupRimLight->SetLightColor(GlowCol);
	CloseupRimLight->SetIntensity(Star >= 5 ? 52.f : 36.f);

	USkeletalMesh* Skel = bActiveIsGK && MeshKeeper ? MeshKeeper.Get() : MeshOutfield.Get();
	UAnimSequence* IdleAnim = bActiveIsGK && AnimGKReady ? AnimGKReady.Get() : AnimReady.Get();
	UYFootballGameInstance* GI = Cast<UYFootballGameInstance>(GetGameInstance());
	const FLinearColor KitCol = GI ? GI->ResolveClubKitColorByName(P.ClubCN) : FLinearColor(0.16f, 0.34f, 0.72f, 1.f);

	if (Skel && ShowcasePlayerMesh)
	{
		ShowcasePortrait->SetVisibility(false);
		ShowcasePortrait->ClearMorphTargets();
		ShowcasePortrait->SetLeaderPoseComponent(nullptr,true,false);
		ShowcasePortrait->SetSkeletalMeshAsset(nullptr);
		ShowcaseFace=FMatchFace{};
		FName Pick=FMatchLook::FromCard(P);
#if WITH_EDITOR
		if (!PortraitFolder.IsEmpty() && PortraitFrame==0)Pick=NAME_None; // Original stage, comparison frame only.
#endif
		USkeletalMesh* HeadMesh=nullptr;
		if(!Pick.IsNone())
		{
			const FMatchLook* Look=FMatchLook::Find(P.Id,Idx,Pick);
			const int32 BodySet=MatchBodySet::Active();
            const FString Suit=FString::Printf(TEXT("%s%dMatch_LOD0"),
                bActiveIsGK ? TEXT("Keeper") : TEXT("Outfield"),BodySet?BodySet:37);
			auto* BodyMesh=LoadObject<USkeletalMesh>(nullptr,*FString::Printf(TEXT("/Game/MatchPlayers/Performance/%s.%s"),*Suit,*Suit));
			if(Look && !Look->Portrait.IsEmpty() && BodyMesh)
			{
				HeadMesh=LoadObject<USkeletalMesh>(nullptr,*(Look->Portrait+TEXT(".")+Pick.ToString()));
				if(HeadMesh && HeadMesh->GetSkeleton()==BodyMesh->GetSkeleton())
				{
					Skel=BodyMesh;
					ShowcaseFace.Style=Look;
					ShowcaseFace.LastId=P.Id;
					ShowcaseFace.LastIndex=Idx;
				}
			}
			if(!ShowcaseFace.Style)UE_LOG(LogTemp,Warning,TEXT("FiveStar fallback gacha %s"),*Pick.ToString());
		}
		ShowcasePlayerMesh->ClearMorphTargets();
		ShowcasePlayerMesh->SetSkeletalMeshAsset(Skel);
		ShowcasePlayerMesh->ShowAllMaterialSections(0);
		ShowcasePlayerMesh->EmptyOverrideMaterials();
		const float ScaleZ = FMath::Clamp(P.HeightCm / 180.f, 0.88f, 1.15f);
		const float ScaleXY = FMath::Clamp(FMath::Sqrt(P.WeightKg / 75.f) / FMath::Sqrt(ScaleZ), 0.88f, 1.16f);
		ShowcasePlayerMesh->SetRelativeScale3D(FVector(ScaleXY, ScaleXY, ScaleZ));
		ShowcasePlayerMesh->SetRelativeLocation(FVector::ZeroVector);
		ShowcasePlayerMesh->SetRelativeRotation(FRotator(0.f, 166.f, 0.f));
		if(ShowcaseFace.Style)
		{
			ShowcasePlayerMesh->SetRelativeScale3D(ShowcaseFace.Style->PreviewSize);
			ShowcaseFace.Bind(Skel);
			for(FName Slot:{FName(TEXT("Complexion")),FName(TEXT("Hair")),FName(TEXT("Eye")),FName(TEXT("Iris_Brown"))})
			{
				const int32 SlotIndex=ShowcasePlayerMesh->GetMaterialIndex(Slot);
				if(SlotIndex!=INDEX_NONE)ShowcasePlayerMesh->ShowMaterialSection(SlotIndex,SlotIndex,false,0);
			}
			const int32 Skin=ShowcasePlayerMesh->GetMaterialIndex(TEXT("Skin"));
			if(Skin!=INDEX_NONE)
				if(auto* Dye=ShowcasePlayerMesh->CreateDynamicMaterialInstance(Skin))
					Dye->SetVectorParameterValue(TEXT("SkinTone"),ShowcaseFace.Style->Complexion);
			ShowcasePortrait->SetSkeletalMeshAsset(HeadMesh);
			ShowcasePortrait->SetLeaderPoseComponent(ShowcasePlayerMesh,true,false);
			ShowcasePortrait->SetComponentTickEnabled(false);
			ShowcasePortrait->SetVisibility(true);
			ShowcaseFace.BindPortrait(ShowcasePortrait);
			UE_LOG(LogTemp,Display,TEXT("FiveStar gacha mesh=%s card=%d keys=%d body=%s"),*Pick.ToString(),P.Id,ShowcaseFace.EyeKeys.Num(),*Skel->GetName());
		}
		const bool bDetailed=ShowcaseFace.EyeKeys.Contains(TEXT("FS_Exhale"));
        // A broader highlight through the moving shot. Restore stock radii for every ordinary card.
        CloseupKeyLight->SetSourceRadius(bDetailed?16.f:0.f);
        CloseupFillLight->SetSourceRadius(bDetailed?22.f:0.f);
        CloseupRimLight->SetSourceRadius(bDetailed?9.f:0.f);
        const int32 KitIdx = ShowcasePlayerMesh->GetMaterialIndex(TEXT("Kit"));
		if (KitIdx != INDEX_NONE)
		{
			PlayerUniformMID = ShowcasePlayerMesh->CreateDynamicMaterialInstance(KitIdx, ShowcasePlayerMesh->GetMaterial(KitIdx));
			if (PlayerUniformMID) PlayerUniformMID->SetVectorParameterValue(TEXT("Club"), KitCol);
		}
		if (IdleAnim)
		{
			ShowcasePlayerMesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
			ShowcasePlayerMesh->SetAnimation(IdleAnim);
			ShowcasePlayerMesh->SetComponentTickEnabled(false);
		}
	}

	if (HeldPalmRingMID) { HeldPalmRingMID->SetVectorParameterValue(TEXT("Tint"), GlowCol); HeldPalmRingMID->SetScalarParameterValue(TEXT("Intensity"), Star >= 5 ? 3.4f : (Star >= 3 ? 2.6f : 2.1f)); }
	if (HeldAuraMID) { HeldAuraMID->SetVectorParameterValue(TEXT("Color"), GlowCol); HeldAuraMID->SetScalarParameterValue(TEXT("Intensity"), Star >= 5 ? 0.68f : 0.44f); }
	if (HeldBorderMID) { HeldBorderMID->SetVectorParameterValue(TEXT("Color"), RarCol); HeldBorderMID->SetScalarParameterValue(TEXT("Intensity"), Star >= 5 ? 1.55f : (Star == 4 ? 1.35f : 1.10f)); }

	UTexture2D* FrontTex = (GI && !P.CardFile.IsEmpty()) ? GI->GetOrLoadCardTexture(P.CardFile) : nullptr;
	const FLinearColor CardTint = FrontTex ? FLinearColor::White : FLinearColor::LerpUsingHSV(FLinearColor(0.24f, 0.28f, 0.34f, 1.f), RarCol, 0.72f);
	const float CardGain = FrontTex ? 1.05f : 1.25f;
	if (HeldFrontMID)
	{
		HeldFrontMID->SetTextureParameterValue(TEXT("CardTex"), FrontTex ? FrontTex : TexCardBackV2.Get());
		HeldFrontMID->SetVectorParameterValue(TEXT("Tint"), CardTint);
		HeldFrontMID->SetScalarParameterValue(TEXT("Brightness"), CardGain);
	}
	if (HeldBackMID)
	{
		HeldBackMID->SetTextureParameterValue(TEXT("CardTex"), FrontTex ? FrontTex : TexCardBackV2.Get());
		HeldBackMID->SetVectorParameterValue(TEXT("Tint"), CardTint);
		HeldBackMID->SetScalarParameterValue(TEXT("Brightness"), CardGain);
	}
	UTexture2D* CrestTex = TexCrestEmpty.Get();
	if (GI)
	{
		const FString RelCrest = GI->ResolveClubCrestPathByName(P.ClubCN);
		if (UTexture2D* Loaded = GI->GetOrLoadCrestTexture(RelCrest)) CrestTex = Loaded;
	}
	if (HeldCardCrestOverlay && HeldCrestMID)
	{
		HeldCardCrestOverlay->SetVisibility(FrontTex == nullptr);
		HeldCrestMID->SetTextureParameterValue(TEXT("Tex"), CrestTex ? CrestTex : TexCrestEmpty.Get());
	}
	if (HeldCardCrestOverlayBack && HeldCrestBackMID)
	{
		HeldCardCrestOverlayBack->SetVisibility(FrontTex == nullptr);
		HeldCrestBackMID->SetTextureParameterValue(TEXT("Tex"), CrestTex ? CrestTex : TexCrestEmpty.Get());
	}

	if (Star >= 5) PlaySfx(SfxReveal5, 0.92f);
	else if (Star == 4) PlaySfx(SfxReveal4, 0.88f);
	else if (Star == 3) PlaySfx(SfxReveal3, 0.84f);
	else PlaySfx(SfxRevealLow, 0.80f);

	OnCloseupChanged.ExecuteIfBound(Idx);
	UpdateCloseupTimeline(0.f);
}

void AFootballGachaStageActor::PosePlayerHoldingCard(TArray<FTransform>& Bones, float TimeSec, bool bIsGK)
{
	const USkeletalMesh* Skel = ShowcasePlayerMesh->GetSkeletalMeshAsset();
	if (!Skel || Bones.IsEmpty()) return;
	const FReferenceSkeleton& Ref = Skel->GetRefSkeleton();

	auto RotateSubtree = [&](int32 RootIdx, const FQuat& DQ)
	{
		if (RootIdx == INDEX_NONE || RootIdx >= Bones.Num()) return;
		const FVector Pivot = Bones[RootIdx].GetLocation();
		for (int32 i = 0; i < Bones.Num(); ++i)
		{
			bool bIsDesc = (i == RootIdx);
			if (!bIsDesc)
				for (int32 p = Ref.GetParentIndex(i); p != INDEX_NONE; p = Ref.GetParentIndex(p))
					if (p == RootIdx) { bIsDesc = true; break; }
			if (bIsDesc)
			{
				Bones[i].SetLocation(Pivot + DQ.RotateVector(Bones[i].GetLocation() - Pivot));
				Bones[i].SetRotation((DQ * Bones[i].GetRotation()).GetNormalized());
			}
		}
	};

	// One-shot diagnostic log of arm/hand bone positions for accurate verification
	static bool bLoggedArmBones = false;
	const int32 ShL = Ref.FindBoneIndex(TEXT("upperarm_l"));
	const int32 ElL = Ref.FindBoneIndex(TEXT("lowerarm_l"));
	const int32 HaL = Ref.FindBoneIndex(TEXT("hand_l"));
	const int32 ShR = Ref.FindBoneIndex(TEXT("upperarm_r"));
	if (ShL == INDEX_NONE || ElL == INDEX_NONE || HaL == INDEX_NONE) return;

	// Analytical 2-bone IK in mesh component space (+X = player left / viewer right, +Y = forward, +Z = up)
	// Opens the left arm generously OUT to the side & slightly forward, palm cleanly below floating card!
	const FVector SPos = Bones[ShL].GetLocation();
	const FVector EPos = Bones[ElL].GetLocation();
	const FVector HPos = Bones[HaL].GetLocation();
	const float L1 = FMath::Max(10.f, (EPos - SPos).Size());
	const float L2 = FMath::Max(10.f, (HPos - EPos).Size());
	const float Breathe = FMath::Sin(TimeSec * 2.1f) * 1.4f;

	// Target wrist position: generously open out to player's left (+X -> clean gap toward center!), relaxed height
	const FVector TargetHand = SPos + FVector(31.f, 30.f, -24.f + Breathe);
	const FVector Pole       = SPos + FVector(36.f, 2.f, -28.f); // keep elbow wide & open away from ribs!
	const FVector DVec = TargetHand - SPos;
	const float Dist = FMath::Clamp(DVec.Size(), FMath::Abs(L1 - L2) + 2.f, L1 + L2 - 2.f);
	const FVector Dir = DVec.GetSafeNormal();
	const float A = (L1 * L1 - L2 * L2 + Dist * Dist) / (2.f * Dist);
	const float H = FMath::Sqrt(FMath::Max(0.f, L1 * L1 - A * A));
	FVector Side = (Pole - SPos) - Dir * FVector::DotProduct(Pole - SPos, Dir);
	if (Side.IsNearlyZero()) Side = FVector(1.f, 0.f, -0.5f).GetSafeNormal();
	else Side.Normalize();
	const FVector NewElbow = SPos + Dir * A + Side * H;

	// Aim upperarm_l -> NewElbow, then lowerarm_l -> TargetHand
	const FQuat UpperQ = FQuat::FindBetweenNormals((EPos - SPos).GetSafeNormal(), (NewElbow - SPos).GetSafeNormal());
	RotateSubtree(ShL, UpperQ);
	const FVector EPos2 = Bones[ElL].GetLocation();
	const FVector HPos2 = Bones[HaL].GetLocation();
	const FQuat LowerQ = FQuat::FindBetweenNormals((HPos2 - EPos2).GetSafeNormal(), (TargetHand - EPos2).GetSafeNormal());
	RotateSubtree(ElL, LowerQ);

	// Level hand_l outward/forward with palm facing UP (+Z)
	const FVector ForeDir = (Bones[HaL].GetLocation() - Bones[ElL].GetLocation()).GetSafeNormal();
	const int32 MidIdx = Ref.FindBoneIndex(TEXT("middle_01_l"));
	const int32 IdxIdx = Ref.FindBoneIndex(TEXT("index_01_l"));
	const int32 PnkIdx = Ref.FindBoneIndex(TEXT("pinky_01_l"));
	if (MidIdx != INDEX_NONE)
	{
		const FVector CurHandFwd = (Bones[MidIdx].GetLocation() - Bones[HaL].GetLocation()).GetSafeNormal();
		FVector WantFwd = (ForeDir * 0.85f + FVector(0.15f, 0.35f, 0.12f)).GetSafeNormal();
		RotateSubtree(HaL, FQuat::FindBetweenNormals(CurHandFwd, WantFwd));

		// Twist hand gently around wrist-to-middle axis so palm faces cleanly UP (+Z)
		if (IdxIdx != INDEX_NONE && PnkIdx != INDEX_NONE)
		{
			const FVector Axis = (Bones[MidIdx].GetLocation() - Bones[HaL].GetLocation()).GetSafeNormal();
			// Compute across-knuckle vector; compare against bind-pose palm-up sense
			const FVector Across = (Bones[IdxIdx].GetLocation() - Bones[PnkIdx].GetLocation()).GetSafeNormal();
			// Left hand palm-up rule (+X left/outward, +Y forward, +Z up):
			// With palm UP and fingers forward (+Y), thumb & index point outward (+X), so Across = Index-Pinky ≈ +X.
			// Cross(Across, Axis) = (+X) x (+Y) = +Z (UP = palm normal)!
			const FVector CurP = FVector::CrossProduct(Across, Axis).GetSafeNormal();
			const FVector DesiredUp = (FVector::UpVector - Axis * FVector::DotProduct(FVector::UpVector, Axis)).GetSafeNormal();
			if (FVector::DotProduct(CurP, DesiredUp) < 0.99f && !DesiredUp.IsNearlyZero())
			{
				const FVector CrossCheck = FVector::CrossProduct(CurP, DesiredUp);
				const float Sign = (FVector::DotProduct(CrossCheck, Axis) >= 0.f) ? 1.f : -1.f;
				const float Ang = FMath::Acos(FMath::Clamp(FVector::DotProduct(CurP, DesiredUp), -1.f, 1.f));
				RotateSubtree(HaL, FQuat(Axis, Sign * Ang));
			}
		}
	}

	// Open the right arm slightly away from the hip (+Y forward axis rotates hanging (0,0,-1) to (-1,0,0) = outward right!)
	if (ShR != INDEX_NONE)
	{
		RotateSubtree(ShR, FQuat(FVector(0.f, 1.f, 0.f), FMath::DegreesToRadians(12.f)));
	}

	if (!bLoggedArmBones)
	{
		bLoggedArmBones = true;
		UE_LOG(LogTemp, Display, TEXT("[GACHA_POSE] SPos=%s NewElbow=%s Hand=%s L1=%.1f L2=%.1f Mid=%d Idx=%d Pnk=%d"),
			*SPos.ToString(), *Bones[ElL].GetLocation().ToString(), *Bones[HaL].GetLocation().ToString(),
			L1, L2, MidIdx, IdxIdx, PnkIdx);
	}
}

void AFootballGachaStageActor::UpdateHeldCardAttach(float TimeSec, bool bIsGK)
{
	if (!ShowcasePlayerMesh || !HeldCardAnchor || !HeldCardRoot) return;
	const FTransform HandWS = ShowcasePlayerMesh->GetSocketTransform(TEXT("hand_l"), RTS_World);
	const FVector LocalHand = CloseupGroup->GetComponentTransform().InverseTransformPosition(HandWS.GetLocation());
	// Offset slightly outward along hand-to-palm center (+4cm along forearm direction toward viewer/left)
	const FVector ForeRef = ShowcasePlayerMesh->GetSocketTransform(TEXT("lowerarm_l"), RTS_World).GetLocation();
	const FVector LocalFore = CloseupGroup->GetComponentTransform().InverseTransformPosition(ForeRef);
	const FVector ForeDir = (LocalHand - LocalFore).GetSafeNormal2D();
	const FVector PalmCenter = LocalHand + (ForeDir.IsNearlyZero() ? FVector(-4.f, -4.f, 0.f) : ForeDir * 5.5f);

	// Mini glowing summoning ring hovering just above open palm (slightly tilted so visible from every height!)
	if (HeldPalmRingComp)
	{
		HeldPalmRingComp->SetRelativeLocation(PalmCenter + FVector(0.f, 0.f, 5.5f));
		const FQuat TiltTowardCam(FVector(1.f, 0.f, 0.f), FMath::DegreesToRadians(12.f)); // X x Z = -Y (toward camera!)
		const FQuat RingSpin(FVector(0.f, 0.f, 1.f), FMath::DegreesToRadians(-TimeSec * 82.f));
		HeldPalmRingComp->SetRelativeRotation((TiltTowardCam * RingSpin).Rotator());
	}

	// Floating card hovers generously ABOVE palm ring & fingertips (zero clipping at any angle or player height!)
	const float Bob = FMath::Sin(TimeSec * 2.8f) * 1.8f;
	const FVector CardCenter = PalmCenter + FVector(0.f, 0.f, 27.0f + Bob);
	HeldCardAnchor->SetRelativeLocation(CardCenter);

	// Smooth 360-degree showcase spin around vertical axis with subtle presentation tilt & gleam
	const float SpinYaw = 14.f + TimeSec * 120.f;
	const float TiltPitch = 5.f + FMath::Sin(TimeSec * 2.0f) * 1.6f;
	const float TiltRoll = FMath::Cos(TimeSec * 1.5f) * 2.0f;
	HeldCardRoot->SetRelativeRotation(FRotator(TiltPitch, SpinYaw, TiltRoll));

	const float EdgeGlint = FMath::Abs(FMath::Sin(FMath::DegreesToRadians(SpinYaw)));
	if (HeldBorderMID)
	{
		const float BaseI = (Results.IsValidIndex(ActiveCloseupIdx) && Results[ActiveCloseupIdx].Player.Star >= 5) ? 1.55f : 1.25f;
		HeldBorderMID->SetScalarParameterValue(TEXT("Intensity"), BaseI + EdgeGlint * 1.15f);
	}
	if (HeldAuraMID)
	{
		const float BaseA = (Results.IsValidIndex(ActiveCloseupIdx) && Results[ActiveCloseupIdx].Player.Star >= 5) ? 0.62f : 0.42f;
		HeldAuraMID->SetScalarParameterValue(TEXT("Intensity"), BaseA + FMath::Sin(TimeSec * 3.2f) * 0.08f);
	}
}

void AFootballGachaStageActor::UpdateCloseupTimeline(float LocalT)
{
	if (!ShowcasePlayerMesh) return;
	const float AnimLen = (bActiveIsGK && AnimGKReady) ? AnimGKReady->GetPlayLength() : (AnimReady ? AnimReady->GetPlayLength() : 1.f);
	ShowcasePlayerMesh->Adjust = [this, LocalT](TArray<FTransform>& Bones) { PosePlayerHoldingCard(Bones, LocalT, bActiveIsGK); };
	ShowcasePlayerMesh->SetPosition(FMath::Fmod(LocalT * 0.6f, FMath::Max(AnimLen, 0.1f)), false);
	if(ShowcaseFace.Style)
	{
		FPlayerPresentation View;
		View.Clock=LocalT;
		ShowcaseFace.Evaluate(ShowcasePlayerMesh,View,0.f,0.f,77.f,97.f,false);
		ShowcaseFace.Express(ShowcasePortrait,LocalT,.08f,.82f*FMath::SmoothStep(1.32f,2.24f,LocalT),
			-.25f*(1.f-FMath::SmoothStep(.43f,.62f,LocalT)),true,
            -.23f*(1.f-FMath::SmoothStep(.28f,.58f,LocalT)));
	}
	ShowcasePlayerMesh->TickAnimation(0.f, false);
	ShowcasePlayerMesh->RefreshBoneTransforms();
	ShowcasePlayerMesh->Adjust = nullptr;

	UpdateHeldCardAttach(LocalT, bActiveIsGK);

	// Gently sway thin studio halo rings cleanly in backdrop plane behind player!
	StudioHaloRing1Comp->SetRelativeRotation(FRotator(FMath::Sin(LocalT * 0.9f) * 6.f, 8.f + FMath::Cos(LocalT * 0.7f) * 8.f, 86.f));
	StudioHaloRing2Comp->SetRelativeRotation(FRotator(FMath::Cos(LocalT * 0.8f) * 7.f, -12.f - FMath::Sin(LocalT * 0.6f) * 9.f, 94.f));
	for (int32 i = 0; i < StudioEmberSeeds.Num(); ++i)
	{
		const FVector& Sd = StudioEmberSeeds[i];
		const float Z = FMath::Fmod(Sd.Z + LocalT * (22.f + (i % 5) * 6.f), 270.f);
		const float X = Sd.X + FMath::Sin(LocalT * 1.8f + i * 0.9f) * 6.f;
		const float Sz = 0.0032f + (i % 3) * 0.0020f;
		StudioEmbersISM->UpdateInstanceTransform(i, FTransform(FRotator::ZeroRotator, FVector(X, Sd.Y, Z), FVector(Sz)), false, false, true);
	}
	StudioEmbersISM->MarkRenderStateDirty();

	const float Enter = EaseOutCubic(FMath::Clamp(LocalT / 0.48f, 0.f, 1.f));
	const float Drift = LocalT / FMath::Max(CloseupDuration, 1.f);
	const FVector BaseOrigin = CloseupGroup->GetComponentLocation();
	const FVector LookAt = BaseOrigin + FVector(-82.f, 0.f, 128.f);
	const FVector CamLoc = BaseOrigin + FVector(
		FMath::Lerp(-130.f, -72.f, Enter) - FMath::Sin(Drift * PI) * 5.f,
		FMath::Lerp(-410.f, -352.f, Enter),
		FMath::Lerp(148.f, 132.f, Enter));
	// Start on the player's eyes, then frame the open hand and the card.
    // Retain the established card framing from one second onward and reserve the right for the UI.
    if (LocalT<.96f && ShowcaseFace.EyeKeys.Contains(TEXT("FS_Exhale")) &&
        ShowcasePlayerMesh->DoesSocketExist(TEXT("head")))
    {
        const FVector Head=ShowcasePlayerMesh->GetSocketLocation(TEXT("head"));
        const FVector Eye=Head+FVector(-2.f,-7.f,4.2f);
        const float Pass=FMath::SmoothStep(0.f,.76f,LocalT);
        const FVector Close=Eye+FVector(FMath::Lerp(-62.f,-26.f,Pass),-132.f,1.4f);
        const FVector Focus=Eye+FVector(-18.4f,2.f,-4.4f);
        const float W=FMath::SmoothStep(.22f,.96f,LocalT);
        ApplyCameraPose(FMath::Lerp(Close,CamLoc,W),FMath::Lerp(Focus,LookAt,W),
            FMath::Lerp(31.f,FMath::Lerp(46.f,42.f,Enter),W));
        return;
    }
    ApplyCameraPose(CamLoc, LookAt, FMath::Lerp(46.f, 42.f, Enter));
}

void AFootballGachaStageActor::ApplyCameraPose(const FVector& Loc, const FVector& LookAt, float FOV, const FVector& ShakeOffset)
{
	ACameraActor* Cam = CamPtr.Get();
	if (!Cam) return;
	const bool bAlreadyWorld = (Loc.Y < -50000.f);
	const FVector FinalLoc = bAlreadyWorld ? (Loc + ShakeOffset) : (StageWorldOrigin + Loc + ShakeOffset);
	const FVector FinalLook = bAlreadyWorld ? LookAt : (StageWorldOrigin + LookAt);
	Cam->SetActorLocation(FinalLoc);
	Cam->SetActorRotation((FinalLook - FinalLoc).Rotation());
	if (UCameraComponent* CC = Cam->GetCameraComponent()) CC->FieldOfView = FOV;
}

void AFootballGachaStageActor::PlaySfx(USoundWave* Wave, float Volume)
{
	if (Wave) UGameplayStatics::PlaySound2D(this, Wave, Volume);
}

void AFootballGachaStageActor::DebugSeekStage(const FString& StageName, int32 PlayerIdx)
{
	if (Results.Num() == 0) return;
	bSfxWebPlayed = bSfxOrbitPlayed = bSfxShockPlayed = true;
	if (StageName == TEXT("pitch")) { Phase = EGachaStagePhase::DarkDropAndPitch; Elapsed = 1.98f; ActiveCloseupIdx = -1; CloseupGroup->SetVisibility(false, true); UpdateIntroTimeline(Elapsed); }
	else if (StageName == TEXT("web")) { Phase = EGachaStagePhase::AscendLightWeb; Elapsed = 4.15f; ActiveCloseupIdx = -1; CloseupGroup->SetVisibility(false, true); UpdateIntroTimeline(Elapsed); }
	else if (StageName == TEXT("ball")) { Phase = EGachaStagePhase::BallOrbitAndPulse; Elapsed = 7.55f; ActiveCloseupIdx = -1; CloseupGroup->SetVisibility(false, true); UpdateIntroTimeline(Elapsed); }
	else if (StageName == TEXT("shockwave")) { Phase = EGachaStagePhase::ShockwaveBurst; Elapsed = 9.72f; ActiveCloseupIdx = -1; CloseupGroup->SetVisibility(false, true); UpdateIntroTimeline(Elapsed); }
	else if (StageName == TEXT("cards")) { Phase = EGachaStagePhase::CardsMaterialize; Elapsed = 11.55f; ActiveCloseupIdx = -1; CloseupGroup->SetVisibility(false, true); UpdateIntroTimeline(Elapsed); }
	else if (StageName == TEXT("closeup"))
	{
		float SeekT = 1.0f;
#if WITH_EDITOR
		FParse::Value(FCommandLine::Get(), TEXT("YFGachaTime="), SeekT);
		FParse::Value(FCommandLine::Get(), TEXT("YFPortraitAudit="), PortraitFolder);
#endif
		SetupCloseupForPlayer(FMath::Clamp(PlayerIdx, 0, Results.Num() - 1));
		CloseupElapsed = FMath::Max(0.f, SeekT);
		UpdateCloseupTimeline(CloseupElapsed);
	}
}

#if WITH_EDITOR
// Only the existing deterministic editor preview calls this. No draw, currency or save mutations.
void AFootballGachaStageActor::ReviewPortraits()
{
	++PortraitFrame;
	auto Capture=[this](const FString& Label){
		FScreenshotRequest::RequestScreenshot(PortraitFolder/(Label+TEXT(".png")),true,false);
	};
	auto Seek=[this](float Time){
		CloseupElapsed=Time;
		UpdateCloseupTimeline(Time);
	};
	if(PortraitFrame==55)Capture(TEXT("previous"));
	static const bool bInspect=FParse::Param(FCommandLine::Get(),TEXT("YFInspectGachaFaces"));
    if(PortraitFrame==60){SetupCloseupForPlayer(0);Seek(bInspect?.17f:1.f);}
    if(bInspect && PortraitFrame==69)Capture(TEXT("eyes"));
    if(bInspect && PortraitFrame==70)Seek(.56f);
    if(bInspect && PortraitFrame==78)Capture(TEXT("travel"));
    if(bInspect && PortraitFrame==80)Seek(1.f);
	if(PortraitFrame==95)Capture(TEXT("current"));
	if(PortraitFrame==100)Seek(1.204f);
	if(PortraitFrame==107)Capture(TEXT("blink"));
	if(PortraitFrame==112)Seek(2.46f);
	if(PortraitFrame==120)Capture(TEXT("smile"));
	if(PortraitFrame==124)
	{
		const auto* Game=Cast<UYFootballGameInstance>(GetGameInstance());
		if(!Game)return;
		for(const auto& Card:Game->AllPoolPlayers)
		{
			const FName Resolved=FMatchLook::FromCard(Card);
			if(Card.Star==5 || !Resolved.IsNone())
				UE_LOG(LogTemp,Display,TEXT("FiveStar draw pool %d %d %s"),Card.Id,Card.Star,*Resolved.ToString());
		}
		TArray<FString> Lines;
		FFileHelper::LoadFileToStringArray(Lines,*(PortraitFolder/TEXT("cards.tsv")));
		for(const FString& Line:Lines)
		{
			TArray<FString> V;
			Line.ParseIntoArray(V,TEXT("\t"),false);
			if(V.Num()!=9)continue;
			FGachaPullResult Entry;
			auto& P=Entry.Player;
			P.Id=FCString::Atoi(*V[1]);P.Star=FCString::Atoi(*V[2]);P.NameEN=V[3];P.NameCN=V[4];P.Pos=V[5];
			P.HeightCm=FCString::Atoi(*V[6]);P.WeightKg=FCString::Atoi(*V[7]);P.Zone=P.Pos==TEXT("GK")?EFootballZone::GK:EFootballZone::MID;
			const FName Key=FMatchLook::FromCard(P);
			if(Key!=FName(*V[0]))UE_LOG(LogTemp,Error,TEXT("FiveStar card mismatch %s %d %s"),*V[0],P.Id,*Key.ToString());
			if(V[8]==TEXT("1"))Results.Add(Entry);
		}
		UE_LOG(LogTemp,Display,TEXT("FiveStar card audit rows=%d stage=%d"),Lines.Num(),Results.Num()-1);
	}
	if(PortraitFrame>=130)
	{
		const int32 Stride=bInspect?14:6;
        const int32 N=(PortraitFrame-130)/Stride+1;
        const int32 Step=(PortraitFrame-130)%Stride;
        if(!Results.IsValidIndex(N))return;
        if(Step==0)
        {
            SetupCloseupForPlayer(N);
            Seek(bInspect?.17f:1.f);
        }
        if(bInspect && Step==6 && ShowcaseFace.Style)
            Capture(TEXT("close_")+ShowcaseFace.Style->Name.ToString());
        if(bInspect && Step==7)Seek(1.f);
        if(Step==(bInspect?12:4))
        {
            const FString Label=ShowcaseFace.Style?ShowcaseFace.Style->Name.ToString():TEXT("ordinary");
			UE_LOG(LogTemp,Display,TEXT("FiveStar stage %s visible=%d keys=%d"),*Label,ShowcasePortrait->IsVisible(),ShowcaseFace.EyeKeys.Num());
			Capture(Label);
		}
	}
}
#endif
