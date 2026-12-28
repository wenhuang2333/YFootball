// Local pedestrians for the independent Allianz Arena scene.
#pragma once
#include "CoreMinimal.h"
#include "Munich/MunichEnvironment.h"
#include "MunichPeople.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UStaticMesh;
struct FMunichPeopleFlow;

UCLASS()
class YFOOTBALL2027UNREAL_API AMunichPeople : public AMunichLayer
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, Category="Munich|Pedestrians")
    TArray<TObjectPtr<UStaticMesh>> NearFigures;
    UPROPERTY(EditAnywhere, Category="Munich|Pedestrians")
    TArray<TObjectPtr<UStaticMesh>> StreetFigures;
    UPROPERTY(EditAnywhere, Category="Munich|Pedestrians")
    TObjectPtr<UMaterialInterface> WalkingFabric;
    UPROPERTY(EditAnywhere, Category="Munich|Pedestrians")
    TObjectPtr<UMaterialInterface> DistantFabric;

    /** Number drawn after weather, crowd and distance selection. */
    UPROPERTY(VisibleAnywhere, Transient, BlueprintReadOnly, Category="Munich|Pedestrians")
    int32 PedestrianCount = 0;
    UPROPERTY(VisibleAnywhere, Transient, BlueprintReadOnly, Category="Munich|Pedestrians")
    int32 NearCount = 0;
    UPROPERTY(VisibleAnywhere, Transient, BlueprintReadOnly, Category="Munich|Pedestrians")
    int32 UmbrellaCount = 0;
    /** Visible travellers walking to and from U6. DoorwayCount is a subset. */
    UPROPERTY(VisibleAnywhere, Transient, BlueprintReadOnly, Category="Munich|Pedestrians")
    int32 BoardingCount = 0;
    UPROPERTY(VisibleAnywhere, Transient, BlueprintReadOnly, Category="Munich|Pedestrians")
    int32 AlightingCount = 0;
    UPROPERTY(VisibleAnywhere, Transient, BlueprintReadOnly, Category="Munich|Pedestrians")
    int32 DoorwayCount = 0;
    /** Standing transfers inside the train. Excludes MunichMetro's seated riders. */
    UPROPERTY(VisibleAnywhere, Transient, BlueprintReadOnly, Category="Munich|Pedestrians")
    int32 OnTrainCount = 0;
    virtual void ApplyFrame(const FMunichFrame& Frame) override;
private:
    UPROPERTY(Transient, DuplicateTransient)
    TArray<TObjectPtr<UInstancedStaticMeshComponent>> ClothingGroups;
    UPROPERTY(Transient, DuplicateTransient)
    TArray<TObjectPtr<UMaterialInstanceDynamic>> Fabrics;
    TSharedPtr<FMunichPeopleFlow> Flow;
    bool PrepareFigures();
};
