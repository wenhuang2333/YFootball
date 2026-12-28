#pragma once
#include "SimCore/SimMatchCore.h"
#include <cmath>
#include <algorithm>

// Metres, relative to the turf. A useful view of a challenge is a separate
// observation from possession or a verdict. All decisions remain authoritative.
namespace YSim::Sight
{
inline float EyeHeight(int I)
{
    constexpr float Eye[]={1.696f,1.671f,1.717f,1.687f};
    return Eye[std::clamp(I,0,3)];
}
inline Vec3 Focus(Vec3 Ball)
{
    return Ball+Vec3(0,0,std::clamp(.76f-Ball.Z,.05f,.52f));
}

struct Ray
{
    int Blocker=-1;
    float Clearance=.70f;
    float Along=0;
};

// Count other players only. At the point of contact the bodies of the
// two participants are part of the action; do not reject every shoulder duel.
// Clearances are an estimate from the players' height, pose and movement.
inline Ray Inspect(const FSimMatchWorld& W,Vec3 Eye,Vec3 Point,float Ahead=0,
                   int First=-1,int Second=-1)
{
    Ray Result;
    const Vec3 Segment=Point-Eye;
    const float D2=Vec3::Dot2D(Segment,Segment);
    if (D2<.16f) return Result;
    const float D=std::sqrt(D2);
    const auto Unit=Segment*(1.f/D);
    for (const auto& P:W.Players)
    {
        if (P.Unavailable() || P.Index==First || P.Index==Second) continue;
        const Vec3 Offset=P.Pos+P.Vel*Ahead-Eye;
        const float Along=Vec3::Dot2D(Offset,Unit);
        if (Along<=.12f || Along>=D-.94f) continue;
        const float Height=Unit.Z*Along-Offset.Z;
        const bool Down=P.AnimState==EActionAnim::SlideTackle || P.RecoverTime>.35f;
        const float Upper=Down?.64f:P.Profile.HeightM+(P.InRestartWall?P.WallLift():0.f);
        if (Height>Upper+.02f || Height<-.05f) continue;
        const float Radius=Down?.49f:Height>Upper-.24f?.165f:Height>.82f?.303f:.207f;
        const float Side=Unit.X*Offset.Y-Unit.Y*Offset.X;
        const float Clearance=std::fabs(Side)-Radius;
        if (Clearance<Result.Clearance) Result={P.Index,Clearance,Along};
    }
    return Result;
}

inline float Angle(float A) { return std::remainder(A,6.28318531f); }

inline void Look(Laws::Official& U,int Role,Vec3 Point,float Dt,bool Cut,int Partner=-1)
{
    const Vec3 To=Point-U.Pos-Vec3(0,0,EyeHeight(Role));
    const float R=To.Len2D();
    const float Yaw=R>.30f?std::atan2(To.Y,To.X):U.Yaw;
    const float Aim=U.Yaw+std::clamp(Angle(Yaw-U.Yaw),-1.30f,1.30f);
    float Pitch=std::clamp(std::atan2(To.Z,std::max(.6f,R)),-.57f,.27f);
    if (Partner<0 || Partner!=U.Partner) U.Acknowledge=0;
    // One short nod after turning to the colleague. A gesture aimed at
    // the pitch does not automatically establish eye contact.
    if (Partner>=0 && std::fabs(Angle(Yaw-U.EyeYaw))<.36f && U.Acknowledge<20)
    {
        ++U.Acknowledge;
        Pitch-=.135f*std::sin(3.14159265f*U.Acknowledge/20.f);
    }
    U.Partner=Partner;
    if (Cut || !U.Observing) { U.EyeYaw=Angle(Aim); U.Pitch=Pitch; }
    else
    {
        U.EyeYaw=Angle(U.EyeYaw+std::clamp(Angle(Aim-U.EyeYaw),-6.7f*Dt,6.7f*Dt));
        U.Pitch+=std::clamp(Pitch-U.Pitch,-2.4f*Dt,2.4f*Dt);
        U.EyeYaw=Angle(U.Yaw+std::clamp(Angle(U.EyeYaw-U.Yaw),-1.32f,1.32f));
    }
    U.Observing=true;
}

inline Vec3 Facing(const Laws::Official& U)
{
    return {std::cos(U.EyeYaw),std::sin(U.EyeYaw),std::tan(U.Pitch)};
}

inline float Shift(const FSimMatchWorld& W,const Laws::Official& U,Vec3 Point)
{
    const auto Forward=(Point-U.Pos).Norm2D();
    const Vec3 Side(-Forward.Y,Forward.X,0.f);
    const float Range=(Point-U.Pos).Len2D();
    if (Range<4.f || Range>25.f) return 0.f;
    const float Lookahead=.28f;
    const auto Eye=U.Pos+U.Vel*Lookahead+Vec3{0.f,0.f,EyeHeight(0)};
    const auto Score=[&](float Lateral) {
        const auto Place=Eye+Side*Lateral;
        if (std::fabs(Place.Y)>32.3f || std::fabs(Place.X)>49.f) return -1.f;
        float Value=Inspect(W,Place,Point,Lookahead,W.Ball.OwnerIdx).Clearance;
        // Avoid stepping into a nearby player to gain a cleaner angle.
        for (const auto& P:W.Players)
        {
            if (P.Unavailable()) continue;
            const auto Gap=Place-(P.Pos+P.Vel*Lookahead);
            if (Vec3::Dot2D(Gap,Gap)<1.65f*1.65f) Value-=.5f;
        }
        return Value;
    };
    const float Straight=Score(0.f);
    if (Straight>.15f) return 0.f;
    const float A=Score(-1.34f)+(U.SightShift<0.f?.12f:0.f);
    const float B=Score(1.34f)+(U.SightShift>0.f?.12f:0.f);
    if (std::max(A,B)<Straight+.11f) return 0.f;
    return std::copysign(std::min(3.35f,1.45f+4.f*(.15f-Straight)),B>A?1.f:-1.f);
}
}
