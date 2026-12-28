#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PlayingSurface.generated.h"

class UInstancedStaticMeshComponent;
class UTexture2D;
class UMaterialInstanceDynamic;
class AFootballMatchManager;

UCLASS()
class YFOOTBALL2027UNREAL_API APlayingSurface : public AActor
{
    GENERATED_BODY()
public:
    APlayingSurface();
    UPROPERTY(VisibleAnywhere) TObjectPtr<UInstancedStaticMeshComponent> Blades;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UInstancedStaticMeshComponent> Drifts;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UInstancedStaticMeshComponent> Drops;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UInstancedStaticMeshComponent> Mud;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UInstancedStaticMeshComponent> Chaff;
#if WITH_EDITOR
    void ReviewContact(int Kind);
#endif
    void Bind(UMaterialInstanceDynamic* Material);
    void Advance(float Seconds, float Rain, float Snow);
    void ResetPitch();
    FVector RecentContact() const;
private:
    UPROPERTY(Transient) TObjectPtr<UTexture2D> Impressions;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Materials;
    TWeakObjectPtr<AFootballMatchManager> Manager;
    UPROPERTY(Transient) TObjectPtr<UTexture2D> Micro;
    struct FGroundMark { FVector2D At,Dir;float Half,Born;int Kind; };
    struct FFragment { FVector Pos,Vel;float Scale;int Kind; };
    TArray<FGroundMark> Marks;
    TArray<FFragment> Bits;
    FRandomStream Random{4185};
    float Clock=0, EyeHeight=10000;
    FVector2D EyeXY{}, LastCenter{-99999,-99999};
    void Print(FVector2D A,FVector2D B,int Kind,float Wet,bool Emit=true);
    void Particles(float Dt);
    void Detail(bool Force);
    TArray<FColor> Field;
    // Half-open row spans include every cell whose green or blue channel
    // has yet to recover. Permanent red-channel wear is never discarded.
    TArray<FIntPoint> RecoverRows;
    FIntRect ChangedField{0,0,0,0};
    uint64 UploadedBytes=0;
    int32 UploadCount=0;
    FVector2D Last[23]{};
    double ToStep[22]{};
    bool Left[22]{};
    bool Planted[44]{};
    float Elapsed=0, Recovery=0, LastMinute=-1;
    int32 PreviousHalf=0;
    bool InGame=false;
    uint32 LastLanding=0;
    bool WasRolling=false;
    void Upload();
    void Stroke(FVector2D A,FVector2D B,bool Ball,bool Slide,float Wet);
};
