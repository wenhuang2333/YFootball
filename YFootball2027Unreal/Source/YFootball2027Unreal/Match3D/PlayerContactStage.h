#pragma once
#include "CoreMinimal.h"
#include "PlayerContactApproach.h"

class AFootballPlayerActor;
struct FPlayerContactNeighbour
{
    FVector Skull{},Chest{},Waist{},Arm{},Elbow{},Hand{};
    bool Valid=false;
};

// A value copied to each skeletal actor. Draw selects stopped choreography.
// BackStep is an evasive step for players away from live control of the ball.
struct FPlayerContactTrack
{
    PlayerContact::View Interaction;
    PlayerContact::BackStep Check;
    FPlayerContactNeighbour Other[2];
    FName Take;
    float Frame=0,Weight=0,Facing=0,Look=0;
    float Entry=.094f,TrailCm=0.f;
    bool Full=false,Mirror=false,KeepYaw=false,Draw=false,Linked=false;
    YSim::Vec3 Position{},Velocity{},Attention{};
    // World centimetres on the free leg only. Never applied to simulation motion.
    YSim::Vec3 AnkleCm{};
    bool LeftBoot=false;
    bool InUse() const {return Interaction.InUse() || !Take.IsNone() || Draw || Check.Moving();}
};

struct FPlayerContactStage
{
    PlayerContact::Director Reader;
    std::array<FPlayerContactTrack,PlayerContact::Count> Actors{};
    void Read(const YSim::FSimMatchWorld& W,float Dt,const std::array<float,PlayerContact::Count>* Facing=nullptr);
    void ClearPose()
    {
        // Clear partners at the interval. A diagnostic recording has one
        // timeline for the entire match, including both sides of half-time.
        if(!Reader.Started)return;
        Reader.Clear();
        Steps={};
        Actors={};
#if WITH_EDITOR
        LastMode={};
#endif
    }
    using Lineup=std::array<AFootballPlayerActor*,PlayerContact::Count>;
    void Gather(const YSim::FSimMatchWorld& W,float Dt,const Lineup& Players);
#if WITH_EDITOR
    void Measure(const YSim::FSimMatchWorld& W,const Lineup& Players);
    std::array<uint8,PlayerContact::Count> LastMode{};
    // Explicit -DuelTrack only. No recording cost or save data in shipped play.
    TSharedPtr<FArchive> ClosePairs;
    int32 Recorded=0,Missed=0,Passage=0,TracePeriod=-1;
    void ObserveSurfaces(const YSim::FSimMatchWorld& W,const Lineup& Players);
#endif
private:
    std::array<float,PlayerContact::Count> Girth{};
    std::array<PlayerContact::BackStep,PlayerContact::Count> Steps{};
    void Stop(const YSim::FSimMatchWorld& W,int First,int Second);
    void Yield(const YSim::FSimMatchWorld& W,float Dt);
};
