#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RioMetro.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMesh;
class ARioMatchday;

/** Six-car shuttle on the surveyed corridor. All distances are local centimetres. */
UCLASS()
class YFOOTBALL2027UNREAL_API ARioMetro final : public AActor
{
    GENERATED_BODY()
public:
    ARioMetro();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;

    UPROPERTY(EditAnywhere,Category="Rio|Linha2")
    TArray<FVector> Route;
    UPROPERTY(EditAnywhere,Category="Rio|Linha2")
    double Station = 0.;
    /** Cab, saloon, door, bogie, axle, bellows. */
    UPROPERTY(EditAnywhere,Category="Rio|Linha2")
    TArray<TObjectPtr<UStaticMesh>> Equipment;

    UFUNCTION(BlueprintCallable,Category="Rio|Linha2")
    void PreviewMetro(float Seconds, float Night, float Wet);
    UFUNCTION(BlueprintPure,Category="Rio|Linha2")
    FVector GetRailState() const { return FVector(Progress,Speed,Opening); }
    /** One persistent passenger per door. The crowd component owns all mesh batches. */
    struct FRider
    {
        FVector Foot, Facing;
        float TravelCm, StrideWeight;
    };
    const TArray<FRider>& GetRiders() const {return Riders;}
    bool GetSaloonPose(FTransform& OutPose) const;

private:
    UPROPERTY(VisibleAnywhere,Category="Rio|Linha2")
    TArray<TObjectPtr<UInstancedStaticMeshComponent>> Parts;
    TWeakObjectPtr<ARioMatchday> Environment;
    struct FGroup { TArray<FTransform> Poses; TArray<float> Channels; };
    FGroup Batches[6];
    TArray<FRider> Riders;
    double LastUpload=-1.;
    float UploadedNight=-1.f, UploadedWet=-1.f;
    int32 UploadedDirection=0;
    TArray<double> Chain;
    double Elapsed=0.;
    UPROPERTY(VisibleInstanceOnly,Category="Rio|Linha2")
    double Progress=0.;
    UPROPERTY(VisibleInstanceOnly,Category="Rio|Linha2")
    double Speed=0.;
    UPROPERTY(VisibleInstanceOnly,Category="Rio|Linha2")
    double Opening=0.;
    bool bTrace=false;
    bool Prepare();
    FVector At(double S) const;
    void Place(double Seconds, float Night, float Wet);
};
