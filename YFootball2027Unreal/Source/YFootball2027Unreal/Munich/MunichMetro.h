#pragma once
#include "Munich/MunichEnvironment.h"
#include "MunichMetro.generated.h"
class UStaticMesh;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UPointLightComponent;
class USceneComponent;

/** Shuttle in station space. All geometry follows a common frame, only the platform-side leaves slide. */
UCLASS()
class YFOOTBALL2027UNREAL_API AMunichMetro : public AMunichLayer
{
    GENERATED_BODY()
public:
    UPROPERTY(EditInstanceOnly,Category="Munich|Metro") TArray<TObjectPtr<UStaticMesh>> Parts;
    UPROPERTY(EditInstanceOnly,Category="Munich|Metro") TArray<TObjectPtr<UMaterialInterface>> Clothes;
    UPROPERTY(EditInstanceOnly,Category="Munich|Metro") TArray<FVector4> PassengerSeats;
    UPROPERTY(VisibleInstanceOnly,Transient,BlueprintReadOnly,Category="Munich|Metro") float PlatformOffset = 0.f;
    UPROPERTY(VisibleInstanceOnly,Transient,BlueprintReadOnly,Category="Munich|Metro") float DoorFraction = 0.f;
    UPROPERTY(VisibleInstanceOnly,Transient,BlueprintReadOnly,Category="Munich|Metro") float Speed = 0.f;
    UPROPERTY(VisibleInstanceOnly,Transient,BlueprintReadOnly,Category="Munich|Metro") int32 Riders = 0;
    virtual void ApplyFrame(const FMunichFrame& Frame) override;
private:
    UPROPERTY(Transient,DuplicateTransient) TObjectPtr<USceneComponent> Chassis;
    UPROPERTY(Transient,DuplicateTransient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> Groups;
    UPROPERTY(Transient,DuplicateTransient) TArray<TObjectPtr<UPointLightComponent>> Tubes;
    int32 LastDirection = 0;
    void Assemble();
    void Cabin(int32 Direction);
};
