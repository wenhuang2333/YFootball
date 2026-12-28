#pragma once

#include "SimCore/SimMatchCore.h"
#include <algorithm>
#include <cmath>

// Authored landmarks at the rule's instant, in metres relative to the moving
// root. Validate these against the installed motion bank with restart_pose.py.
// The simulation never depends on visibility, screen rate, an LOD or bones
// read back from a renderer. Each landmark can be projected in a review.
namespace YSim::RestartPose
{
struct Frame
{
    Vec3 Root,Front,Left;
    float Scale;
    explicit Frame(const FSimPlayer& P)
    : Root(P.Pos), Front(std::cos(P.FacingYawRad),std::sin(P.FacingYawRad),0.f),
      Left(Front.Y,-Front.X,0),Scale(std::clamp(P.Profile.HeightM,1.5f,2.2f)/1.8f)
    {}
    Vec3 At(float LeftM,float ForwardM,float UpM=0) const
    {
        return Root+(Left*LeftM+Front*ForwardM+Vec3(0.f,0.f,UpM))*Scale;
    }
};

struct Boot
{
    Vec3 Heel,Toe;
    float AtLine(float Direction) const
    {
        return std::max(Heel.X*Direction,Toe.X*Direction)-PitchHalfX;
    }
    bool OnGround(float Side) const
    {
        // Either end can remain on or outside the touchline. The sole of
        // each boot must still have ground contact at the release marker.
        return (Heel.Z<=.018f && Heel.Y*Side>=PitchHalfY-.001f) ||
               (Toe.Z<=.018f && Toe.Y*Side>=PitchHalfY-.001f);
    }
};

struct Stance
{
    Boot L,R;
    bool OnLine(float Direction) const
    {
        // A foot vertically above the line also qualifies.
        return std::max(L.AtLine(Direction),R.AtLine(Direction))>=-.001f;
    }
};

// The authored +X shoe is the player's left after the model's -90 degree
// yaw. Share the side selection with the presentation, also at the far end.
inline float Lateral(const FSimPlayer& P)
{
    return Vec3::Dot2D(P.Vel,Frame(P).Left);
}
inline bool Shuffling(const FSimPlayer& P) { return std::fabs(Lateral(P))>.35f; }
inline bool MirrorKeeper(const FSimPlayer& P) { return Lateral(P)<0.f; }
constexpr int StrikeTicks=13;
inline float UntilPenalty(const FSimPlayer& P,float Approach)
{
    return P.WindTicks>0 ? P.WindTicks*SimFixedDt : std::max(0.f,Approach)+StrikeTicks*SimFixedDt;
}

inline Stance OnGoalLine(const FSimPlayer& P)
{
    const Frame F(P);
    // KeeperStay sample 31, KeeperAnticipate sample 30, mirrored when
    // moving in the other direction. Tested with both attack directions.
    if (!Shuffling(P))
        return {{F.At(.255f,-.072f),F.At(.280f,.215f)},
                {F.At(-.255f,-.072f),F.At(-.280f,.215f)}};
    const bool Mirror=MirrorKeeper(P);
    const float Sign=Mirror?-1.f:1.f;
    const Boot Wide{F.At(.411f*Sign,-.071f),F.At(.451f*Sign,.214f)};
    const Boot Close{F.At(-.114f*Sign,-.072f),F.At(-.144f*Sign,.215f)};
    return Mirror?Stance{Close,Wide}:Stance{Wide,Close};
}

struct Grip
{
    Vec3 Head,Left,Right,Ball;
};
struct Throw
{
    Stance Boots;
    Grip Back,Above,Release;
    bool Legal(const Vec3& Spot,const Frame& F) const
    {
        const float Side=Spot.Y<0.f?-1.f:1.f;
        if (F.Front.Y*Side>=0.f || std::fabs(F.Root.X-Spot.X)>.9f ||
            !Boots.L.OnGround(Side) || !Boots.R.OnGround(Side)) return false;
        const auto Together=[&](const Grip& G) {
            const auto Half=(G.Left-G.Right)*.5f;
            const auto Mid=(G.Left+G.Right)*.5f;
            return Vec3::Dot2D(Half,F.Left)>.066f && Half.Len()<.175f &&
                (Mid-G.Ball).Len()<.076f;
        };
        if (!Together(Back) || !Together(Above) || !Together(Release)) return false;
        return Vec3::Dot2D(Back.Ball-Back.Head,F.Front)<0.f &&
            Above.Ball.Z>Above.Head.Z+.22f*F.Scale &&
            std::fabs(Vec3::Dot2D(Above.Ball-Above.Head,F.Left))<.115f &&
            Vec3::Dot2D(Release.Ball-Release.Head,F.Front)>0.f;
    }
};

inline Throw AtTouchline(const Frame& F)
{
    // ThrowIn frame 32 and RunThrow frame 50 share the same upper body
    // after subtraction of the run. The contacts are -8, -3 and 0 ticks.
    return {
        {{F.At(.15f,.098f),F.At(.15f,.386f)}, {F.At(-.16f,-.222f),F.At(-.16f,.066f)}},
        {F.At(0,-.079f,1.542f),F.At(.122f,-.219f,1.888f),F.At(-.109f,-.219f,1.888f),F.At(.007f,-.193f,1.91f)},
        {F.At(.01f,.114f,1.563f),F.At(.116f,.171f,1.945f),F.At(-.116f,.171f,1.945f),F.At(0,.197f,1.966f)},
        {F.At(.02f,.253f,1.545f),F.At(.116f,.515f,1.799f),F.At(-.116f,.515f,1.799f),F.At(0,.542f,1.82f)}
    };
}

inline bool Entered(Vec3 Ball)
{
    const float DX=std::max(0.f,std::fabs(Ball.X)-PitchHalfX);
    const float DY=std::max(0.f,std::fabs(Ball.Y)-PitchHalfY);
    return DX*DX+DY*DY<=BallRadius*BallRadius;
}
}
