#pragma once

#include "CoreMinimal.h"
#include "SimCore/SimMatchCore.h"
#include "Match3D/ReplayLens.h"

// No UObjects or simulation copies in the recording. The caller owns the
// existing match cast. A sample never keeps the map or a material alive.
struct FFootballReplayBody
{
    FTransform3f Root, Mesh;
    TArray<FTransform3f> Bones;
    TArray<FTransform3f> Gear;
    FName PropMotion;
    float PropSample=0;
    uint8 VisibleGear=0;
    bool Shown=false;
};

enum class EFieldReview : uint8 { None, Goal, Foul, Line };
struct FReviewGraphic
{
    EFieldReview Kind=EFieldReview::None;
    FString Title, Description, Angle;
    float Progress=0.f, Fade=0.f;
    bool DrawLines=false, Onside=false, Cancelled=false, Verdict=false;
    bool Held=false, SightBlocked=false, AwayFromAction=false;
    bool Diagram=false, ReleaseOnly=false, MissingLead=false;
    int32 Official=-1, Toward=1;
    float FirstY=-34, LastY=34;
    bool ShowOverlay() const { return Kind!=EFieldReview::Foul; }
    bool Switchable() const { return !DrawLines && !Verdict && (Kind!=EFieldReview::Line || Cancelled); }
    YSim::Laws::LineFrame Line{};
};

// The retained values are measured presentation poses and compact net nodes.
// Capture on the game thread, only once per 1/30 s and at a key event.
// Reuse capacity across frames but release all storage when the match ends.
struct FFieldBroadcast
{
    static constexpr int32 Capacity=228;
    struct FFrame
    {
        FFootballReplayBody Body[26];
        // Only four physical view axes per sample. No extra image, mesh or
        // permanent recording. Retained and released with the same ring.
        YSim::Vec3 Gaze[4]{};
        FTransform3f Ball;
        int32 End=0;
        std::vector<YSim::Vec3> Net;
        uint32 Step=0;
    };
    TArray<FFrame> Ring;
    FFrame AtRelease;
    YSim::FGoalNet PlaybackNet;
    uint32 ReleaseStep=MAX_uint32;
    int32 Next=0, Size=0, Cut=-1;
    uint32 LastSignal=MAX_uint32;
    int32 Count[4]{};
    FReviewGraphic Graphic;
    FString InitialTitle, InitialDescription, InitialAngle;
    int32 ChosenView=-1;
    float RefereeAt=0;
    uint32 RefereeFirst=0;
    void RestoreCaption();
    float StepTime() const;
    FVector Anchor{};
    float Age=0, Duration=0, Speed=0, Still=0;
    uint32 First=0, Key=0, Last=0;
    float FreezeAt=0, VerdictAt=0;
    FVector VerdictOffset{};
    int32 ScoringEnd=0, GoalSide=1;
    YSim::ReplayLens::ContactAngle ContactLens;
    bool Active=false, Skip=false;
    FTransform LiveCamera{};
    float LiveFov=0, LiveMotionBlur=0;
    bool OverrideLiveBlur=false;
    void RestoreCamera(class ACameraActor* Camera) const;
    int32 TimeAtStop=0;
    uint32 StepAtStop=0;
    uint64 EventsAtStop=0;
    int32 HomeAtStop=0, AwayAtStop=0, HolderAtStop=-1, TouchAtStop=-1;
    int32 CardsAtStop[2][2]{};
    void Remember(const YSim::FSimMatchWorld& W);
    bool Unchanged(const YSim::FSimMatchWorld& W) const;
    void ResetHistory(int32 Serial);
    FFrame& Push(uint32 Step);
    const FFrame& Frame(int32 Logical) const;
    void Sample(double Step,const FFrame*& A,const FFrame*& B,float& Weight) const;
    SIZE_T Storage() const;
};
