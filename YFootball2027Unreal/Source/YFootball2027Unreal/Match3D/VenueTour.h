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
    void Control(APlayerController& PC, float Dt);
    void Tick(AFootballMatchManager& Manager, float Dt, bool Visible);
    void Reset();
    void VisitStation(int32 Station);
    void VisitWalkway();
    bool Outside=false, Cursor=false, Film=false, City=false;
    FString FilmVenue;
    int32 FilmShot=0, Warmup=0;
    float ShotTime=0;
    bool SelectFilm(const FString& Key,int32 Scene);
    void Roll(AFootballMatchManager& Manager,float Dt,bool Visible);
    void VisitCity();
    bool HasCity() const { return CityFloor.Side>0 && !CityFloor.Heights.IsEmpty(); }
    static constexpr int CityRadius=180;
    FVector ExteriorGate() const;
    bool Running = false;
    bool Ready = false;
    bool Menu = false;
    bool Failed = false;
    bool ReturnToAcademy = false;
    FString Hint;
private:
    friend class AFootballMatchManager;
    int32 Index = INDEX_NONE;
    void Choose(int32 Destination);
    TWeakObjectPtr<UPoseableMeshComponent> Body;
    enum EFootClip : int32 { WalkOver=6, RunOver, TapL, TapR, DriveL, DriveR, ClipCount };
    TStrongObjectPtr<UAnimSequence> Clips[ClipCount];
    FTourCrossing Crossing;
    float CrossingTravel(float Time) const;
    int32 KickClip=INDEX_NONE;
    float KickTime=0.f, KickYaw=0.f;
    bool FollowThrough=false;
    void UpdateKick(float Dt,const FVector& Dir,const FTourStrike& Strike);
    int32 JumpClip=INDEX_NONE;
    float JumpTime=0.f;
    float JumpLift=0.f;
    void EndJump();
    void BeginJump();
    float Clearance(float Time) const;
    TWeakObjectPtr<UCameraComponent> TourCamera;
    float SavedBlur=0.f, SavedFov=0.f;
    bool OverrideBlur=false, Cut=true;
    TArray<int32> FaceChannels;
    float ExpressionTime=0.f;
    FTrainingStations Stations;
    float NoticeTime = 0.f;
    TArray<TWeakObjectPtr<AActor>> Hidden;
    FTourFloor Floor,CityFloor;
    FVector Centre = FVector::ZeroVector;
    FVector Point = FVector::ZeroVector;
    FVector2D Input = FVector2D::ZeroVector;
    float Yaw = 0, Pitch = 0, Facing = 0, Speed = 0, Phase = 0, Breath = 0;
    float Zoom = 0, Arm = 0, Gait = 0, Stride = 0;
    bool Prepare(AFootballMatchManager& Manager);
    void Arrive(const FVector& P,float Heading,const TCHAR* Label);
    void Move(float Dt);
    bool Ground(const FVector& At,double& Height,int Radius=1) const;
    int32 NearbyStation() const;
    FVector InnerGate=FVector::ZeroVector;
    float DrillTime=0;
    int32 Drill=INDEX_NONE;
    int32 Reps[6]{};
    void Expression(float Dt);
    void Pose(float Dt);
    void Camera(AFootballMatchManager& Manager, float Dt);
#if WITH_EDITOR
    void Review(AFootballMatchManager& Manager, float Dt);
    int32 Frames = 0;
    int32 WaitFrames = 0;
    double StartTime = 0;
    TArray<float> Samples;
#endif
};
