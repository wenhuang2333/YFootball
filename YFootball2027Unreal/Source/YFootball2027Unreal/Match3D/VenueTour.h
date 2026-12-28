#pragma once

#include "CoreMinimal.h"
#include "TrainingStations.h"
#include "UObject/StrongObjectPtr.h"

class AFootballMatchManager;
class UPoseableMeshComponent;
class UAnimSequence;
class UCameraComponent;

// Separate from the schedule's venue registry. A visit has no host, opponent or result.
struct FTourPlace
{
    const TCHAR* Key;
    const TCHAR* Label;
    const TCHAR* Map;
    int32 Stadium;
    FVector2D Centre = FVector2D::ZeroVector; // local metres
    int32 HalfSize = 180;                    // survey half width in metres
    FVector Walkway = {-30.5,-29.4,43.};    // local metres, yaw in degrees
    bool Campus() const { return Stadium >= 0; }
};

struct FTourFloor
{
    static constexpr int32 Cell = 25; // cm
    int32 Side = 0;
    FVector Origin = FVector::ZeroVector;
    TArray<int8> Heights;
    bool Load(const FTourPlace& Place, const FVector& Centre);
    bool Height(const FVector& Point, double& Out, int Radius = 1) const;
#if WITH_EDITOR
    bool Survey(UWorld* World, const FTourPlace& Place, const FVector& Centre, const ULevel* Level);
#endif
};

struct FVenueTour
{
    static TConstArrayView<FTourPlace> Places();
    static bool Available(int32 Destination);
    const FTourPlace& Place() const { return Places()[Index]; }
    bool Start(AFootballMatchManager& Manager, const FString& Home, bool Academy);
    void Stop();
    void Choose(int32 Destination);
    void PairedGround();
    void Control(APlayerController& PC, float Dt);
    void Tick(AFootballMatchManager& Manager, float Dt, bool Visible);
    void Reset();
    void VisitStation(int32 Station);
    void VisitWalkway();
    bool Running = false;
    bool Ready = false;
    bool Menu = false;
    bool Failed = false;
    bool ReturnToAcademy = false;
    int32 Index = 0;
    FString Hint;
private:
    TWeakObjectPtr<UPoseableMeshComponent> Body;
    TStrongObjectPtr<UAnimSequence> Clips[3];
    TWeakObjectPtr<UCameraComponent> TourCamera;
    float SavedBlur=0.f, SavedFov=0.f;
    bool OverrideBlur=false, Cut=true;
    TArray<int32> FaceChannels;
    float ExpressionTime=0.f;
    FTrainingStations Stations;
    float NoticeTime = 0.f;
    TArray<TWeakObjectPtr<AActor>> Hidden;
    FTourFloor Floor;
    FVector Centre = FVector::ZeroVector;
    FVector Point = FVector::ZeroVector;
    FVector2D Input = FVector2D::ZeroVector;
    float Yaw = 0, Pitch = 0, Facing = 0, Speed = 0, Phase = 0, Breath = 0;
    float Zoom = 0, Arm = 0, Gait = 0, Stride = 0;
    bool Prepare(AFootballMatchManager& Manager);
    void Arrive(const FVector& P,float Heading,const TCHAR* Label);
    void Move(float Dt);
    void Expression(float Dt);
    void Pose(float Dt);
    void Camera(AFootballMatchManager& Manager, float Dt);
#if WITH_EDITOR
    void Review(AFootballMatchManager& Manager, float Dt);
    int32 PendingPair = INDEX_NONE;
    int32 Frames = 0;
    int32 WaitFrames = 0;
    double StartTime = 0;
    TArray<float> Samples;
#endif
};
