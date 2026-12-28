#pragma once
#include "PlayerMotionBank.h"
#include "SimCore/SimMatchCore.h"
#include "PlayerAirContact.h"
#include "PlayerFirstTouch.h"
#include "PlayerKeeperGather.h"
#include "PlayerKeeperStop.h"
#include "PlayerStrikePlant.h"
#include "PlayerCornerFoot.h"
#include "PlayerGoalPair.h"
#include "PlayerJostle.h"
#include "PlayerContactStage.h"
#include "PlayerContactWall.h"

struct FPlayerPresentation
{
    // A snapshot, never a pointer to the match world.
    bool Observed=false, Defending=false, InWall=false, ScoringSide=false;
    bool WinningGoal=false, InBox=false, LeftCorner=false, TeamOnBall=false;
    float Water=0,Snow=0,PhaseAge=0,Remaining=0,Time=0,Pressure=100,RecentRestart=0;
    int32 Scorer=-1,Owner=-1,GoalCount=0;
    bool Penalty=false, RunningThrow=false,Throwing=false,OnCue=false;
    bool HasFacing=false,KeeperIncoming=false,Deflection=false;
    float LastSpeed=0,LastFacing=0,LaunchAge=10, PivotAge=10;
    float KeeperRead=0,LastBallZ=0,IncomingHeight=0,IncomingVZ=0;
    float Flinch=0;
    PlayerContact::WallResponse Line;
    bool WallReact=false,WallChosen=false;
    FName GoalGesture,WallGesture;
    float GoalDelay=0;
    FVector IncomingVelocity=FVector::ZeroVector;
    float RunIn=0;
    FVector BallVelocity=FVector::ZeroVector;
    FVector DecisionLook=FVector::ZeroVector;
    float TimeSinceWhistle=-1.f;
    YSim::EMatchPhase Phase=YSim::EMatchPhase::LivePlay;
    YSim::ESetPieceType Restart=YSim::ESetPieceType::None;

    FPlayerAirContact Air;
    FPlayerFirstTouch Receipt;
    bool Trapping=false;
    FPlayerKeeperGather Gather;
    FPlayerKeeperStop Stop;
    FPlayerStrikePlant StrikePlant;
    FPlayerCornerFoot Corner;
    FPlayerGoalPair GoalPair;
    FPlayerJostle Jostle;
    FPlayerContactTrack Contest;
    bool SharedContact=false,OverlayContact=false;
    bool Rising=false;
    float SupportFlex=0.f;
    // Prior evaluated boot position in world cm. Invalid across a teleport,
    // a skipped update, a non-running pose, or a change to a ball contact.
    bool HasSwing=false;
    FVector LastToe[2]{};

    void Observe(const YSim::FSimMatchWorld& World,int32 Player,float Dt,const FVector& Display,const FPlayerContactTrack* Contacts=nullptr);

    // Cue, Mirror and Rate are optical only, e.g. a cutscene or a referee signal.
    FName Cue;
    float CueFrame=0,CueRate=1;
    bool CueMirror=false;
    FName PreviousName;
    bool PreviousMirror=false;
    // World-space ball tracking and shoulder checks share the same smoothed gaze.
    int GlanceSide=0;
    bool ReadingPlay=false;
    float GazeYaw=0, GazePitch=0, Pivot=0, Clock=0, Turn=0, Fatigue=0;
    float TouchAge=0, SupportAge=0, StrikeAge=10, DiveAge=10;
    float RestartTime=10;
    FName SelectedStrike, SelectedReceive, SelectedSlide, SelectedDive;
    bool SlideMirror=false, DiveMirror=false;
    float BalanceSide=0;
    FFootballRigBinding Binding;
    FStrideBlend Strides;
    bool IsStride=false,WasStride=false;
    FName MotionName;
    float Frame=0,Weight=1;
    bool Mirrored=false,UpperOnly=false,KeepYaw=false,Grounded=true;
    const FFootballClip* Clip=nullptr;
    // Mirrored is the requested anatomical side. Some authored takes are already left-sided.
    bool BakedLeft=false;
    bool MirrorSample() const { return Mirrored!=BakedLeft; }

    void StartCue(FName Name, bool Mirror, float Rate, float Start);
    void Choose(const YSim::FSimPlayer& P,const FVector& Ball,const FTransform& Body,
                bool Keeper,bool Carry,bool Strike,bool Hit,float Cycle,float Brake,float Cut,
                float ContactAge,float RecoveryLoad,float PreviousTap,float Dt,float Recovery,
                int32 Section);
    bool Apply(TArray<FTransform>& B,float Override=-1) const;
};
