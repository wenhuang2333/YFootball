#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "YouthAcademyActor.generated.h"

class UStaticMeshComponent;

UCLASS()
class YFOOTBALL2027UNREAL_API AYouthAcademyActor : public AActor
{
	GENERATED_BODY()

public:
	AYouthAcademyActor();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
	TObjectPtr<USceneComponent> RootScene;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
	TObjectPtr<UStaticMeshComponent> AcademyMeshComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
	TObjectPtr<UStaticMeshComponent> SurroundingsMeshComp;

private:
	void LoadCarringtonMeshes();
};
