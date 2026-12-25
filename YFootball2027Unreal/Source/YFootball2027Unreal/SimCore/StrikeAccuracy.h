#pragma once
// Standalone, deterministic. Nothing in the accuracy calculation reads a render mesh.
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace YSim
{
enum class EStrikeTechnique : uint8_t {
    Auto,
#define YF_STRIKE(Name, ...) Name,
#include "SimCore/StrikePoseData.inl"
#undef YF_STRIKE
    Count
};
enum class EStrikeFamily : uint8_t {
    Ground, FirstTime, Chip, Toe, Outside, Volley, Heel, Crossed, Acrobatic, Heading, Count
};
enum class EPrecisionTier : uint8_t { Clean, Minor, Moderate, Severe, Extreme };

struct FStrikePose
{
    const char* Name;
    EStrikeFamily Family;
    bool Shot;
    float Difficulty, LeftCm, ForwardCm, HeightCm;
    float PlantCm, TrunkDeg, TwistDeg, KneeDeg, LegRatio, SwingDeg, CrossCm, SocketGapCm;
};
inline constexpr FStrikePose StrikePoses[]={
    {"",EStrikeFamily::Ground,false,0,0,0,0,0,0,0,0,0,0,0,0},
#define YF_STRIKE(Name, Group, Use, ...) {#Name,EStrikeFamily::Group,#Use[0]=='S',__VA_ARGS__},
#include "SimCore/StrikePoseData.inl"
#undef YF_STRIKE
};
static_assert(sizeof(StrikePoses)/sizeof(FStrikePose)==int(EStrikeTechnique::Count));
inline constexpr const FStrikePose& StrikePose(EStrikeTechnique Key)
{
    return StrikePoses[Key<EStrikeTechnique::Count?int(Key):0];
}

// Hip orientation relative to the launch line at the measured touch. Shared by the
// animation and accuracy stages, with no dependency on evaluating an actor.
inline float StrikeStanceDeg(EStrikeTechnique T,bool Left)
{
    constexpr float ToDegrees=57.2957795131f;
    const auto& Contact=StrikePose(T);
    // A cross-behind kick wraps onto the other side of the plant leg. Face partway
    // across the delivery; leave a small lateral reach for the support step.
    const float Side=Left?-1.f:1.f;
    if(T==EStrikeTechnique::Bicycle)return Side*-180.f;
    const float Delta=std::remainder((std::atan2(16.f,44.f)-std::atan2(-Contact.LeftCm,Contact.ForwardCm))*ToDegrees,360.f);
    if(Contact.Family==EStrikeFamily::Heel)return Side*(Delta-10.f);
    if(Contact.Family==EStrikeFamily::Crossed)return Side*(Delta-11.f);
    if(T==EStrikeTechnique::SlideShot)return Side*Delta;
    return 0.f;
}

inline float StrikeUnit(float Value)
{
    return !(Value>0.f)?0.f:Value<1.f?Value:1.f;
}

// Skills grant proficiency in a particular family. Combining multiple grants uses the
// strongest one. There is no path that can stack multipliers and eliminate difficulty.
struct FStrikeSkills
{
    std::array<float,int(EStrikeFamily::Count)> Levels{};
    std::array<float,int(EStrikeTechnique::Count)> Specialties{};
    void Set(EStrikeFamily Family,float Level)
    {
        if(Family<EStrikeFamily::Count)Levels[int(Family)]=StrikeUnit(Level);
    }
    void Grant(EStrikeFamily Family,float Level)
    {
        if(Family<EStrikeFamily::Count && Level>Levels[int(Family)])Set(Family,Level);
    }
    void Set(EStrikeTechnique Technique,float Level)
    {
        if(Technique>EStrikeTechnique::Auto && Technique<EStrikeTechnique::Count)
            Specialties[int(Technique)]=StrikeUnit(Level);
    }
    void Grant(EStrikeTechnique Technique,float Level)
    {
        if(Technique>EStrikeTechnique::Auto && Technique<EStrikeTechnique::Count &&
           Level>Specialties[int(Technique)])Set(Technique,Level);
    }
    float Get(EStrikeTechnique Technique) const
    {
        if(Technique==EStrikeTechnique::Auto || Technique>=EStrikeTechnique::Count)return 0.f;
        const float Group=Get(StrikePose(Technique).Family);
        const float Specific=StrikeUnit(Specialties[int(Technique)]);
        return Specific>Group?Specific:Group;
    }
    float Get(EStrikeFamily Family) const
    {
        return Family<EStrikeFamily::Count?StrikeUnit(Levels[int(Family)]):0.f;
    }
};

#include "SimCore/StrikeBalance.inl"
#include "SimCore/StrikeKinematics.inl"

struct FStrikeContext
{
    EStrikeTechnique Style=EStrikeTechnique::Auto;
    // Difference between travel and face before wind-up, remaining rotation at contact.
    float TurnDeg=0, LateralMps=0, Impact=0, IncomingMps=0;
    // Foot/forehead contact residual in the planted frame after reach allowances.
    float OffsetCm=0, HeightErrorCm=0, Roll=0;
    bool SettledRestart=false;
    FStrikeJointFit Joints{};
};
struct FStrikeAccuracy
{
    EStrikeTechnique Style=EStrikeTechnique::Auto;
    EPrecisionTier Tier=EPrecisionTier::Clean;
    float Anatomy=0, Instability=0, Contact=0, Difficulty=0;
    float ExtraHalfAngleDeg=0, AppliedDeg=0, Relief=0;
};

inline FStrikeAccuracy EvaluateStrike(const FStrikeContext& C,const FStrikeSkills& Skills)
{
    FStrikeAccuracy R;
    if(C.Style==EStrikeTechnique::Auto || C.Style>=EStrikeTechnique::Count)return R;
    R.Style=C.Style;
    const FStrikePose& P=StrikePose(C.Style);
    const bool Head=P.Family==EStrikeFamily::Heading;
    const auto& J=C.Joints;
    const bool Fitted=J.Valid && !Head && P.Family!=EStrikeFamily::Acrobatic;
    const float Stretch=Head?0.f:StrikeUnit(((Fitted?J.LegRatio:P.LegRatio)-.935f)/.063f);
    const float Split=Head?0.f:StrikeUnit((Fitted?J.CrossCm:P.CrossCm)/21.f);
    const float Plant=Head?0.f:StrikeUnit(((Fitted?J.PlantCm:P.PlantCm)-11.f)/35.f);
    const float Tilt=StrikeUnit(((Fitted?J.TrunkDeg:P.TrunkDeg)-24.f)/70.f);
    const float Twist=StrikeUnit(((Fitted?J.TwistDeg:P.TwistDeg)-18.f)/39.f);
    const float Glance=StrikeUnit((P.SwingDeg-36.f)/72.f);
    const float KneeLock=Head?0.f:StrikeUnit(((Fitted?J.KneeDeg:P.KneeDeg)-145.f)/32.f);
    // Do not punish a well-planted ordinary delivery just for its club's authored stance.
    const float Base=P.Difficulty;
    const float Strain=.10f*Split+.066f*Plant+.057f*Tilt+.051f*Twist+.045f*Glance+
                       .037f*Stretch+.028f*KneeLock;
    const float TwistLoad=StrikeUnit((std::fabs(C.TurnDeg)-40.f)/95.f);
    const float Across=StrikeUnit((std::fabs(C.LateralMps)-3.4f)/3.7f);
    const float Force=StrikeUnit(C.Impact);
    R.Instability=(C.SettledRestart?0.f:.32f*TwistLoad+.125f*Across)+.23f*Force;
    const float Miss=Fitted?std::max(C.OffsetCm,J.BeyondReachCm):C.OffsetCm;
    const float Reach=StrikeUnit((Miss-(Head?6.f:2.f))/(Head?66.f:26.f));
    const float Height=StrikeUnit((std::fabs(C.HeightErrorCm)-2.4f)/14.f);
    const float Pace=StrikeUnit((C.IncomingMps-(Head?17.f:8.f))/19.f);
    R.Contact=.22f*Reach+.19f*Height+.074f*Pace*(.4f+.6f*Glance);
    // A normal strike inside the adjustment envelope keeps its original aiming accuracy.
    if(Base==0 && R.Instability+R.Contact<.04f && Force<.09f && Reach<.08f && Height<.10f && Pace<.72f)return R;
    R.Anatomy=Base+Strain*StrikeUnit(Base*6.f+R.Instability+R.Contact);
    R.Difficulty=StrikeUnit(R.Anatomy+R.Instability+R.Contact);
    if(R.Difficulty<=0.f)return R;
    R.Tier=R.Difficulty<.20f?EPrecisionTier::Minor:R.Difficulty<.43f?EPrecisionTier::Moderate:
           R.Difficulty<.72f?EPrecisionTier::Severe:EPrecisionTier::Extreme;
    // The tier is the difficulty of the unassisted action. The skill scales extra scatter,
    // never the player's normal aim error. Max proficiency always leaves 40 percent.
    R.Relief=.60f*Skills.Get(C.Style);
    R.ExtraHalfAngleDeg=(P.Shot?6.9f:7.8f)*R.Difficulty*(1.f-R.Relief);
    const float Roll=std::isfinite(C.Roll)?C.Roll:0.f;
    R.AppliedDeg=R.ExtraHalfAngleDeg*(Roll<-1.f?-1.f:Roll>1.f?1.f:Roll);
    return R;
}
}
