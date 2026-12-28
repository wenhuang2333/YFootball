#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CampNouStreet.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInterface;
class USpotLightComponent;
class UStaticMesh;
struct FCNStreetWorld;

/** Local street life for the two Barcelona sites. The saved actor owns only
 *  its mesh/material references. Walking rigs and traffic are per-world.
 */
UCLASS()
class YFOOTBALL2027UNREAL_API ACampNouStreet : public AActor
{
    GENERATED_BODY()
public:
    ACampNouStreet();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void Tick(float DeltaSeconds) override;
    UFUNCTION(BlueprintCallable,Category="Camp Nou|Street")
    void ApplyConditions(float Night,float Rain,float Snow,float Wind,float SurfaceWet=0.f);
    UFUNCTION(BlueprintCallable,Category="Camp Nou|Review")
    void PreviewStreet(float ElapsedSeconds);

    UPROPERTY(EditAnywhere,Category="Camp Nou|Street") bool bAcademy=false;
    UPROPERTY(EditAnywhere,Category="Camp Nou|Street") TArray<TObjectPtr<UStaticMesh>> Prototypes;
    UPROPERTY(EditAnywhere,Category="Camp Nou|Street") TArray<TObjectPtr<UMaterialInterface>> Finishes;
    UPROPERTY(EditAnywhere,Category="Camp Nou|Street") TArray<int32> SurfaceSlots;
    UPROPERTY(Transient,VisibleAnywhere,BlueprintReadOnly,Category="Camp Nou|Street") int32 VehicleCount=0;
    UPROPERTY(Transient,VisibleAnywhere,BlueprintReadOnly,Category="Camp Nou|Street") int32 PedestrianCount=0;
    UPROPERTY(Transient,VisibleAnywhere,BlueprintReadOnly,Category="Camp Nou|Street") int32 UmbrellaCount=0;
    UPROPERTY(Transient,VisibleAnywhere,BlueprintReadOnly,Category="Camp Nou|Street") int32 StoppedCars=0;
    UPROPERTY(Transient,VisibleAnywhere,BlueprintReadOnly,Category="Camp Nou|Street") float MinimumGapMetres=0;
private:
    UPROPERTY(Transient,DuplicateTransient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> StreetParts;
    UPROPERTY(Transient,DuplicateTransient) TArray<TObjectPtr<USpotLightComponent>> DippedBeams;
    TSharedPtr<FCNStreetWorld> SceneData;
    float ResidualWet=0.f;
    FVector4 Climate=FVector4(0.,0.,0.,0.);
    bool CreateStreet();
    void DrawStreet(bool bForce);
    void ClearStreet();
};
