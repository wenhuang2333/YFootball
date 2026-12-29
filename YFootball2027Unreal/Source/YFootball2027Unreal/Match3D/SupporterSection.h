#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SupporterSection.generated.h"

class UInstancedStaticMeshComponent;

UCLASS()
class YFOOTBALL2027UNREAL_API ASupporterSection : public AActor
{
    GENERATED_BODY()
public:
    ASupporterSection();
    UPROPERTY(VisibleAnywhere,Category="Crowd")
    TObjectPtr<UInstancedStaticMeshComponent> Spectators;
    virtual void BeginPlay() override;
    void SetAttendance(float Ratio);
    void SetInView(bool Visible);
private:
    void Populate(float Ratio);
    bool InView=true;
    float Requested=1.f;
public:
    FBox SectionBounds=FBox(ForceInit);
private:
    TArray<FTransform> Seats;
};
