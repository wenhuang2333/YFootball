#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FootballGoal.generated.h"

namespace YSim { struct FGoalNet; }
class UProceduralMeshComponent;
class UStaticMeshComponent;

// Local +X is behind the goal line. The two instances use the very same frame,
// resting weave and material. Only an impacted net needs a dynamic section.
UCLASS()
class YFOOTBALL2027UNREAL_API AFootballGoal : public AActor
{
    GENERATED_BODY()
public:
    AFootballGoal();
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Frame;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Weave;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Moving;
    void Present(const YSim::FGoalNet* Net);
    int End() const { return GetActorLocation().X>0 ? 1 : -1; }
    static void EnsurePair(UWorld* World);

#if WITH_EDITOR
    // Edit a derived pitch package only. Dry run returns residual goal triangles.
    UFUNCTION(BlueprintCallable,Category="Match Goal")
    int32 StripEmbeddedGoal(UStaticMeshComponent* Source,UStaticMesh* Derived,bool bApply);
#endif
private:
    TArray<FVector> Vertices,Normals;
    bool bMoving=false;
};
