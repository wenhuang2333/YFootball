#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CampNouFans.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UProceduralMeshComponent;
class UStaticMesh;

/** Venue-local supporters. No writes to source mesh assets or the persistent stadium. */
UCLASS()
class YFOOTBALL2027UNREAL_API ACampNouFans : public AActor
{
    GENERATED_BODY()
public:
    ACampNouFans();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;

    UFUNCTION(BlueprintCallable, Category="Camp Nou|Supporters")
    void ApplyConditions(float Night, float Rain, float Snow, float Wind);
    UFUNCTION(BlueprintCallable, Category="Camp Nou|Supporters")
    void SetScore(int32 Home, int32 Away, int32 Seconds);
    UFUNCTION(BlueprintCallable, Category="Camp Nou|Supporters")
    void Celebrate(float Strength);
    UFUNCTION(BlueprintCallable, Category="Camp Nou|Supporters")
    void SetAttendance(float Ratio);
    UFUNCTION(BlueprintCallable, Category="Camp Nou|Supporters")
    void SetActivity(float Ratio);
    /** 0 scoreboard only, 1 lighter population, 2 normal, 3 close shots. */
    UFUNCTION(BlueprintCallable, Category="Camp Nou|Supporters")
    void SetCrowdQuality(int32 Level);

    /** Set by venue assembly only on maps with the two open lower-tier cross aisles. */
    UPROPERTY(EditAnywhere, Category="Camp Nou|Supporters")
    bool bPublicCrossAisles=false;
    UPROPERTY(EditAnywhere, Category="Camp Nou|Supporters", meta=(ClampMin="0",ClampMax="1"))
    float Attendance=.82f;
    UPROPERTY(EditAnywhere, Category="Camp Nou|Supporters", meta=(ClampMin="0",ClampMax="1"))
    float Activity=.60f;
    UPROPERTY(EditAnywhere, Category="Camp Nou|Supporters", meta=(ClampMin="0",ClampMax="3"))
    int32 CrowdQuality=2;
    UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category="Camp Nou|Supporters")
    int32 OccupiedSeats=0;
    UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category="Camp Nou|Supporters")
    int32 ActiveFlags=0;

    // Linked once by cn_live/fans.py and retained as hard dependencies for cooking.
    UPROPERTY(EditAnywhere, Category="Camp Nou|Library")
    TArray<TObjectPtr<UStaticMesh>> RowMeshes;
    UPROPERTY(EditAnywhere, Category="Camp Nou|Library")
    TArray<TObjectPtr<UStaticMesh>> PortraitMeshes;
    // Optional for the previous two-distance maps. These use the same local
    // seat, hand and knee pivots as the six detailed portraits.
    UPROPERTY(EditAnywhere, Category="Camp Nou|Library")
    TArray<TObjectPtr<UStaticMesh>> MiddleMeshes;
    UPROPERTY(EditAnywhere, Category="Camp Nou|Library")
    TMap<FName,TObjectPtr<UMaterialInterface>> FanFinishes;
private:
    UPROPERTY(Transient) TMap<FName,TObjectPtr<UMaterialInstanceDynamic>> Dynamic;
    UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> Rows;
    UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> Portraits;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Display;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Pennants;
    struct FTicket
    {
        FTransform Seat;
        int32 RowIndex;
        int32 Look;
        float Data[5];
    };
    TArray<FTicket> Tickets;
    TMap<FIntPoint,TArray<int32>> Cells;
    TSet<int32> CloseTickets;
    TSet<int32> PortraitTickets;
    TArray<int32> PresentedIds[9];
    FVector LastEye=FVector::ZeroVector;
    FVector LastAxis=FVector::ForwardVector;
    float LastFov=0.f;
    bool bEyeReady=false;
    bool bPrepared=false;
    int32 HomeGoals=0, AwayGoals=0, ClockSeconds=0;
    float Darkness=0, Wetness=0, Ice=0, Breeze=0;
    float CheerTime=0, CheerStrength=0, LastReaction=0;
    double FlagPhase=0.;

    UInstancedStaticMeshComponent* CreateBank(UStaticMesh* Model);
    void PlaceFans();
    void RefreshPortraits();
    void MountFlags();
    void MountDisplays();
    void PushScore();
    void Broadcast(FName Parameter,float Value);
};
