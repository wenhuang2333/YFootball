#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Data/FootballTypes.h"
#include "PlayerAppearance.h"
#include "FootballGachaStageActor.generated.h"

class USceneComponent;
class UStaticMeshComponent;
class UInstancedStaticMeshComponent;
class UProceduralMeshComponent;
class UPointLightComponent;
class ACameraActor;
class UMatchPoseMesh;
class USkeletalMesh;
class UAnimSequence;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UTexture2D;
class USoundWave;

UENUM()
enum class EGachaStagePhase : uint8
{
	Idle              = 0,
	DarkDropAndPitch  = 1,
	AscendLightWeb    = 2,
	BallApproach      = 3,
	BallOrbitAndPulse = 4,
	ShockwaveBurst    = 5,
	CardsMaterialize  = 6,
	PlayerCloseup     = 7,
	Finished          = 8
};

USTRUCT()
struct FGachaCardVisual
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<USceneComponent> Root;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> OuterGlowPlate;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> BorderPlate;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> PillarBeam;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> BackPlate;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> FrontPlate;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> CrestDecal;
	UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> StarMeshes;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> OuterGlowMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> BorderMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> PillarMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> BackMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> FrontMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> CrestMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> StarMID;
	int32 Star = 1;
	FLinearColor RarityCol = FLinearColor(0.50f, 0.56f, 0.64f, 1.f);
};

DECLARE_DELEGATE_OneParam(FYFGachaCloseupChanged, int32 /*PlayerIdx*/);
DECLARE_DELEGATE(FYFGachaStageFinished);

/** Upgraded AAA-style isolated 3D cinematic gacha reveal stage positioned far from Old Trafford & Carrington. */
UCLASS()
class YFOOTBALL2027UNREAL_API AFootballGachaStageActor : public AActor
{
	GENERATED_BODY()

public:
	AFootballGachaStageActor();

	static const FVector StageWorldOrigin;
	static FLinearColor GetRarityColor(int32 Star);
	static FLinearColor GetRarityGlowColor(int32 Star);

	void StartSequence(const TArray<FGachaPullResult>& InResults, ACameraActor* SharedCam);
	void StopSequence();
	void AdvanceOrSkipPlayer();
	void SkipToEnd();
	void TickSequence(float DeltaTime);
	void DebugSeekStage(const FString& StageName, int32 PlayerIdx = 0);

	bool IsActive() const { return Phase != EGachaStagePhase::Idle && Phase != EGachaStagePhase::Finished; }
	EGachaStagePhase GetPhase() const { return Phase; }
	int32 GetActiveCloseupIndex() const { return ActiveCloseupIdx; }

	FYFGachaCloseupChanged OnCloseupChanged;
	FYFGachaStageFinished OnSequenceFinished;

protected:
	virtual void BeginPlay() override;

private:
	void EnsureAssetsLoaded();
	void BuildStageGeometry();
	void BuildBowlRibsAndFloodlights();
	void BuildLightTrailWeb();
	void BuildOrbitalAstrolabeRings();
	void BuildParticleClouds();
	void BuildCloseupStudioFX();
	void AddTorusSection(UProceduralMeshComponent* Comp, int32 SectionIdx, float MajorR, float MinorR, int32 MajorSegs, int32 MinorSegs);
	void BuildFivePointStarMesh(UProceduralMeshComponent* Comp, float OuterR, float InnerR, float Depth);
	void EnsureCardPool(int32 Count);
	void PopulateCards();
	void SetupCloseupForPlayer(int32 Idx);
	void PosePlayerHoldingCard(TArray<FTransform>& Bones, float TimeSec, bool bIsGK);
	void UpdateHeldCardAttach(float TimeSec, bool bIsGK);
	void UpdateIntroTimeline(float T);
	void UpdateCloseupTimeline(float LocalT);
	void UpdateBurstStreaks(float Expand01, float Alpha01);
	void FacePlaneToCamera(UStaticMeshComponent* Comp, const FVector& LocalPos, const FVector& CamLocalPos);
	void ApplyCameraPose(const FVector& Loc, const FVector& LookAt, float FOV, const FVector& ShakeOffset = FVector::ZeroVector);
	void PlaySfx(USoundWave* Wave, float Volume = 0.85f);
	void SetIntroGroupVisible(bool bPitch, bool bWeb, bool bBall, bool bShock, bool bCards);

	UPROPERTY() TObjectPtr<USceneComponent> RootScene;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> DarkDomeComp;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> PitchPlaneComp;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> BowlMeshComp;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> BowlRibsMeshComp;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> RimLightsMeshComp;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> FloodBeamsMeshComp;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> CrowdSparksISM;

	UPROPERTY() TObjectPtr<UProceduralMeshComponent> LightWebMeshComp;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> WebSparksISM;

	UPROPERTY() TObjectPtr<USceneComponent> GoldenBallPivot;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> GoldenBallComp;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> BallFlareComp;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> OrbitRing1Comp;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> OrbitRing2Comp;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> OrbitRing3Comp;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> BallDustISM;

	UPROPERTY() TObjectPtr<UStaticMeshComponent> ShockwaveRing1Comp;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> ShockwaveRing2Comp;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> ShockwaveRing3Comp;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> ShockShellSphereComp;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> ShockStreaksISM;

	UPROPERTY() TObjectPtr<USceneComponent> CardsGroup;
	UPROPERTY() TArray<FGachaCardVisual> CardPool;

	// Player close-up luxury studio stage
	UPROPERTY() TObjectPtr<USceneComponent> CloseupGroup;
	UPROPERTY() TObjectPtr<UMatchPoseMesh> ShowcasePlayerMesh;
	UPROPERTY() TObjectPtr<class USkeletalMeshComponent> ShowcasePortrait;
	FMatchFace ShowcaseFace;
#if WITH_EDITOR
	FString PortraitFolder;
	int32 PortraitFrame = 0;
	void ReviewPortraits();
#endif
	UPROPERTY() TObjectPtr<UStaticMeshComponent> PedestalDiscComp;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> PedestalGlowRingComp;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> StudioHaloRing1Comp;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> StudioHaloRing2Comp;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> StudioSpotlightBeamComp;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> StudioBackAuraComp;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> StudioEmbersISM;

	UPROPERTY() TObjectPtr<USceneComponent> HeldCardAnchor;
	UPROPERTY() TObjectPtr<USceneComponent> HeldCardRoot;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> HeldCardAura;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> HeldCardBorder;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> HeldCardFront;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> HeldCardBack;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> HeldCardCrestOverlay;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> HeldCardCrestOverlayBack;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> HeldPalmRingComp;

	// Lights
	UPROPERTY() TObjectPtr<UPointLightComponent> BallKeyLight;
	UPROPERTY() TObjectPtr<UPointLightComponent> PitchEmeraldLight;
	UPROPERTY() TObjectPtr<UPointLightComponent> CloseupKeyLight;
	UPROPERTY() TObjectPtr<UPointLightComponent> CloseupRimLight;
	UPROPERTY() TObjectPtr<UPointLightComponent> CloseupFillLight;

	// Materials & MIDs
	UPROPERTY() TObjectPtr<UMaterialInterface> MatDarkDome;
	UPROPERTY() TObjectPtr<UMaterialInterface> MatEmissiveOpaque;
	UPROPERTY() TObjectPtr<UMaterialInterface> MatEmissiveAdd;
	UPROPERTY() TObjectPtr<UMaterialInterface> MatBeamAdd;
	UPROPERTY() TObjectPtr<UMaterialInterface> MatFlareAdd;
	UPROPERTY() TObjectPtr<UMaterialInterface> MatSoftHalo;
	UPROPERTY() TObjectPtr<UMaterialInterface> MatPlasmaRing;
	UPROPERTY() TObjectPtr<UMaterialInterface> MatEnergyShell;
	UPROPERTY() TObjectPtr<UMaterialInterface> MatPitchGlow;
	UPROPERTY() TObjectPtr<UMaterialInterface> MatGoldBallV2;
	UPROPERTY() TObjectPtr<UMaterialInterface> MatCardBackV2;
	UPROPERTY() TObjectPtr<UMaterialInterface> MatCardSurface;
	UPROPERTY() TObjectPtr<UMaterialInterface> MatTexAlpha;

	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> PitchMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> BowlMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> RibsMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> RimMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> FloodBeamsMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> CrowdSparksMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> WebMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> WebSparksMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> GoldBallMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> BallFlareMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> OrbitRingMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> BallDustMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Shock1MID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Shock2MID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Shock3MID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> ShockShellMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> ShockStreaksMID;

	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> PedestalMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> PedestalRingMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> StudioHaloMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> StudioBeamMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> StudioAuraMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> StudioEmbersMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> HeldAuraMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> HeldBorderMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> HeldFrontMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> HeldBackMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> HeldCrestMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> HeldCrestBackMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> HeldPalmRingMID;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> PlayerUniformMID;

	UPROPERTY() TObjectPtr<UTexture2D> TexCardBackV2;
	UPROPERTY() TObjectPtr<UTexture2D> TexCrestEmpty;
	UPROPERTY() TObjectPtr<UStaticMesh> MeshCube;
	UPROPERTY() TObjectPtr<UStaticMesh> MeshPlane;
	UPROPERTY() TObjectPtr<UStaticMesh> MeshSphere;
	UPROPERTY() TObjectPtr<UStaticMesh> MeshCylinder;
	UPROPERTY() TObjectPtr<UStaticMesh> MeshMatchBall;
	UPROPERTY() TObjectPtr<USkeletalMesh> MeshOutfield;
	UPROPERTY() TObjectPtr<USkeletalMesh> MeshKeeper;
	UPROPERTY() TObjectPtr<UAnimSequence> AnimReady;
	UPROPERTY() TObjectPtr<UAnimSequence> AnimGKReady;

	// Audio
	UPROPERTY() TObjectPtr<USoundWave> SfxGreenlight;
	UPROPERTY() TObjectPtr<USoundWave> SfxLightweb;
	UPROPERTY() TObjectPtr<USoundWave> SfxStarorbit;
	UPROPERTY() TObjectPtr<USoundWave> SfxShockwave;
	UPROPERTY() TObjectPtr<USoundWave> SfxRevealLow;
	UPROPERTY() TObjectPtr<USoundWave> SfxReveal3;
	UPROPERTY() TObjectPtr<USoundWave> SfxReveal4;
	UPROPERTY() TObjectPtr<USoundWave> SfxReveal5;
	UPROPERTY() TObjectPtr<USoundWave> SfxSettle;

	TWeakObjectPtr<ACameraActor> CamPtr;
	TArray<FGachaPullResult> Results;
	TArray<FVector> BurstDirs;
	TArray<FVector> StudioEmberSeeds;
	TArray<FVector> BallDustSeeds;

	EGachaStagePhase Phase = EGachaStagePhase::Idle;
	float Elapsed = 0.f;
	float CloseupElapsed = 0.f;
	float CloseupDuration = 2.6f;
	int32 ActiveCloseupIdx = -1;
	bool bStageBuilt = false;
	bool bSfxWebPlayed = false;
	bool bSfxOrbitPlayed = false;
	bool bSfxShockPlayed = false;
	bool bActiveIsGK = false;
};
