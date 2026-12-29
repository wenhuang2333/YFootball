#pragma once
#include "CoreMinimal.h"

class UInstancedStaticMeshComponent;
struct FTourFloor;
struct FTourPlace;

struct FTourCrossing
{
    int32 Target=INDEX_NONE;
    float Plant=0.f, Flight=0.f;
};

struct FTourStrike
{
    FVector ToBall=FVector::ZeroVector;
    float Lead=0.f;
    bool Hit=false;
    bool Running=false;
    bool Recovering=false;
};

// Equipment and walking clearances use the same ground-space transforms.
struct FTrainingStations
{
    static constexpr int32 NumStations = 6;
    void Arrange(AActor& Owner,const FTourFloor& Floor,const FVector& Centre,const FTourPlace& Place);
    void Clear();
    void Trigger(int32 Station);
    void Step(float Dt,const FTourFloor& Floor);
    bool UnderRoof(const FVector& P) const;
    FTourCrossing PlanCrossing(const FVector& From,const FVector& Dir,bool Run) const;
    bool Anticipate(const FVector& P,const FVector& Dir,float Speed,FTourStrike& Strike) const;
    bool Contact(const FVector& From,const FVector& To,float Speed,float Lift,int32 Target=INDEX_NONE,
                 FTourStrike* Strike=nullptr);
    bool Blocks(const FVector& P,double Radius,bool Camera) const;
    bool Approach(int32 Station,FVector& Point,float& Yaw) const;
    static TConstArrayView<const TCHAR*> Names();
    static int32 Shortcut(APlayerController& PC);
#if WITH_EDITOR
    bool AuditContacts(const FTourFloor& Floor);
    bool Audit(const FTourFloor& Floor,const TCHAR* Venue) const;
#endif
private:
    enum class EImpact : uint8 { Fixed, Roll, Slide, Spring };
    struct FObstacle
    {
        FVector Base;
        FVector Forward;
        FVector Extent;
        bool Roof = false;
        bool Flat=false;
        FName Kind=NAME_None;
        int32 Instance=INDEX_NONE;
        EImpact Response=EImpact::Fixed;
        FTransform Rest=FTransform::Identity;
        FVector LocalCentre=FVector::ZeroVector, Velocity=FVector::ZeroVector, Push=FVector::ZeroVector;
        float Time=0.f, Strength=0.f;
        double Offset=0.;
        bool Touches(const FVector& P,double Radius) const;
    };
    bool InFlight(const FObstacle& O) const;
    void AdvanceProps(float Dt,const FTourFloor& Floor);
    TMap<FName,TWeakObjectPtr<UInstancedStaticMeshComponent>> Batches;
    TArray<FObstacle> Obstacles;
    FTransform LauncherBall;
    int32 ShotIndex=INDEX_NONE;
    float ShotAge=0.f;
    FVector Entries[NumStations]{};
    bool Placed[NumStations]{};
};
