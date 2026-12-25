#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FootballPitchActor.generated.h"

class UProceduralMeshComponent;
class UStaticMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;

UCLASS()
class YFOOTBALL2027UNREAL_API AFootballPitchActor : public AActor
{
	GENERATED_BODY()

public:
	AFootballPitchActor();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
	TObjectPtr<USceneComponent> RootScene;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
	TObjectPtr<UProceduralMeshComponent> PitchMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
	TObjectPtr<UStaticMeshComponent> PitchStaticMeshComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
	TObjectPtr<UStaticMeshComponent> StadiumMeshComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
	TObjectPtr<UStaticMeshComponent> RoofMeshComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
	TObjectPtr<UStaticMeshComponent> ExteriorFacadeComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
	TObjectPtr<UStaticMeshComponent> DistrictMeshComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
	TObjectPtr<UStaticMeshComponent> GoalEastComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
	TObjectPtr<UStaticMeshComponent> GoalWestComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
	TArray<TObjectPtr<UStaticMeshComponent>> CornerFlagComps;

private:
	void BuildProceduralPitch();
	void LoadStadiumAndProps();
	UMaterialInstanceDynamic* CreateSolidColorMaterial(const FLinearColor& Color, float Roughness = 0.85f);

	void AddQuad(TArray<FVector>& Verts, TArray<int32>& Tris, TArray<FVector>& Normals, TArray<FVector2D>& UVs,
		float MinX, float MaxX, float MinY, float MaxY, float Z);
	void AddLineRect(TArray<FVector>& Verts, TArray<int32>& Tris, TArray<FVector>& Normals, TArray<FVector2D>& UVs,
		float MinX, float MaxX, float MinY, float MaxY, float Thickness, float Z);
	void AddCircleRing(TArray<FVector>& Verts, TArray<int32>& Tris, TArray<FVector>& Normals, TArray<FVector2D>& UVs,
		float CenterX, float CenterY, float Radius, float Thickness, float Z, int32 Segs = 48, float StartAngle = 0.f, float EndAngle = 2.f * PI);
};
