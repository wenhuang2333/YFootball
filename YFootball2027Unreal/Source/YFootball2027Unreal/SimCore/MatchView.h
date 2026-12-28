#pragma once

#include "SimCore/SimMatchCore.h"
#include "SimCore/OfficialSight.h"

namespace YSim
{
struct FMatchView
{
    Vec3 Eye, Aim;
    float Fov; // UE horizontal degrees, maintain X
};

// The same pair drives the live overlay and the match review. Last touch
// and a predicted next touch are deliberately not treated as possession.
inline std::array<int,2> MatchNamePair(const FSimMatchWorld& W)
{
    const int Holder=W.Ball.OwnerIdx;
    if (W.Phase!=EMatchPhase::LivePlay || Holder<0 || Holder>=22 ||
        W.Players[Holder].Unavailable()) return {-1,-1};
    int Mark=-1;
    float Best=1.e9f;
    for (const auto& P:W.Players)
    {
        if (P.Unavailable() || P.Team==W.Players[Holder].Team) continue;
        const auto Delta=P.Pos-W.Ball.Pos;
        const float Dist=Vec3::Dot2D(Delta,Delta);
        if (Dist<Best) { Best=Dist; Mark=P.Index; }
    }
    return {Holder,Mark};
}

// Reframe around a visible pass. Keep the stadium rail and height fixed.
// Never pan ahead to a selected pass while a player can still cancel it.
inline FMatchView FrameDelivery(FMatchView V,const FSimMatchWorld& W,float Aspect)
{
    const auto& B=W.Ball;
    if (W.Phase!=EMatchPhase::LivePlay || B.OwnerIdx>=0 || B.LastTouchTeam<0 ||
        B.LastTouchTeam>1 || B.LastTouchPlayerIdx<0 || B.Vel.Len2D()<5.f || Aspect<.5f) return V;
    const auto& Lane=W.GetTacticalState().Team[B.LastTouchTeam];
    if (Lane.Passer!=B.LastTouchPlayerIdx || Lane.Receiver<0 || Lane.Receiver>=22 ||
        Lane.PassAge>Lane.Flight+.48f) return V;
    const auto& Target=W.Players[Lane.Receiver];
    const auto Travel=Lane.Destination-B.Pos;
    const float Gap=Travel.Len2D();
    const float ToBall=(Target.Pos-B.Pos).Len2D();
    if (Gap<4.f || ToBall<4.f || Target.Unavailable() || Target.Team!=B.LastTouchTeam ||
        Vec3::Dot2D(Travel.Norm2D(),B.Vel.Norm2D())<.58f ||
        (Target.Pos-Lane.Destination).Len2D()>16.f) return V;
    const auto Axis=V.Aim-V.Eye;
    const float D=Axis.Len();
    const Vec3 F=Axis*(1.f/D), Right=Vec3(-F.Y,F.X,0).Norm2D(), Up=Vec3::Cross(F,Right);
    const Vec3 Runner=Target.Pos+Vec3(0,0,1.05f)-V.Eye;
    const auto Ball=B.Pos-V.Eye;
    const float R=Goal::Dot(F,Runner), Z=Goal::Dot(F,Ball);
    if (R<3.f || Z<3.f) return V;
    const float Lens=std::tan(V.Fov*.00872664626f);
    const float Weight=std::clamp((std::min(Gap,ToBall)-4.f)/11.f,0.f,1.f);
    auto Nudge=[&](Vec3 Direction,float Extent,float Limit)
    {
        // Split spare screen space. The runner is optional, the ball
        // stays within the inner frame even before the lens widens.
        const float A=Goal::Dot(Direction,Runner)/R;
        const float P=Goal::Dot(Direction,Ball)/Z;
        const float Sign=A>=0.f?1.f:-1.f;
        const float Budget=std::max(0.f,.57f*Extent+Sign*P);
        return Sign*Weight*std::min({Limit,Budget,.58f*std::max(0.f,std::fabs(A)-.64f*Extent)});
    };
    const float Pan=Nudge(Right,Lens,.122f), Tilt=Nudge(Up,Lens/Aspect,.075f);
    if (std::fabs(Pan)+std::fabs(Tilt)<.0001f) return V;
    const auto Ray=F+Right*Pan+Up*Tilt;
    const auto Heading=Ray*(1.f/Ray.Len());
    const auto Side=Vec3(-Heading.Y,Heading.X,0).Norm2D();
    const auto Rise=Vec3::Cross(Heading,Side);
    auto Width=[&](Vec3 A) {
        return std::max(std::fabs(Goal::Dot(A,Side)),Aspect*std::fabs(Goal::Dot(A,Rise)))/
               std::max(.1f,Goal::Dot(A,Heading));
    };
    const float Wanted=std::max(Width(Runner)/.87f,Width(Ball)/.73f);
    const float Extra=std::min(4.5f,std::max(0.f,114.59156f*std::atan(Wanted)-V.Fov));
    V.Fov+=Weight*Extra;
    V.Aim=V.Eye+Heading*D;
    return V;
}

inline FMatchView MatchView(const FSimMatchWorld& W,int Mode,float Aspect,bool TrackDelivery=true)
{
    // The host's closest fascia starts at |y|=38.075 m and |x|=56.85 m.
    // Keep every live camera, including its interpolation, on the pitch side.
    const auto Inside=[](Vec3 P)
    {
        P.X=std::clamp(P.X,-56.1f,56.1f);
        P.Y=std::clamp(P.Y,-36.5f,36.5f);
        return P;
    };
    const Vec3 B=W.Ball.Pos;
    const float Dir=float(W.HomeAttackDir);
    if (Mode==-2)
    {
        const float D=W.SetPieceTeam?-Dir:Dir;
        // Frame both the start of the full run-up and the crossbar, even in ultrawide.
        const float Fov=114.59156f*std::atan(std::max(.456f,.2565f*Aspect));
        return {{D*29.5f,3.15f*D,3.6f},{D*45.7f,0,.25f},Fov};
    }
    // The opening view uses 27 internally. All four eye positions are
    // independent of a player slot and remain inside the stadium envelope.
    if (Mode>=28 && Mode<=31)
    {
        const auto& O=W.Ref.Crew[Mode-28];
        const Vec3 Head=O.Pos+Vec3(0,0,Sight::EyeHeight(Mode-28));
        if (O.Observing)
        {
            const auto Axis=Sight::Facing(O);
            const auto Eye=Inside(Head+Axis.Norm2D()*.14f);
            return {Eye,Eye+Axis*9.f,Mode==28?91.f:84.f};
        }
        Vec3 To=B-Head;
        if (W.Reacting() && O.Target.Len2D()>.1f) To=O.Target-Head;
        const float Range=To.Len2D();
        const Vec3 Forward=Range>.45f?To.Norm2D():Vec3(std::cos(O.Yaw),std::sin(O.Yaw),0);
        Vec3 Eye=Inside(Head+Forward*.14f);
        const float Slope=std::clamp((To.Z+.58f)/std::max(Range,2.f),-.52f,.13f);
        return {Eye,Eye+Forward*9.f+Vec3(0,0,9.f*Slope),Mode==28?91.f:84.f};
    }
    if (Mode>=5 && Mode<27)
    {
        const auto& A=W.Players[Mode-5];
        const float D=A.Team?-Dir:Dir;
        const Vec3 Lead=A.Vel*.25f;
        const float Side=std::clamp(.13f*(B.Y-A.Pos.Y),-3.f,3.f);
        const Vec3 Spot=A.Pos+Lead;
        return {Inside({Spot.X-D*9.4f,Spot.Y-Side*.55f,5.65f}),
                {Spot.X+D*3.3f,Spot.Y+Side*.67f,1.1f},65.f};
    }
    if (Mode==2 || Mode==3)
    {
        const float End=Mode==2?-Dir:Dir;
        // Just beyond the net supports. Pan toward the near corner,
        // while a ball at the far end needs much less yaw.
        const float Bearing=std::atan2(B.Y,std::max(3.f,56.1f-End*B.X));
        const float Yaw=std::clamp(Bearing*.68f,-.96f,.96f);
        const float Fov=114.59156f*std::atan(std::max(1.085f,.61f*Aspect));
        return {{End*56.1f,0,6.35f},
                {End*(56.1f-10.1f*std::cos(Yaw)),10.1f*std::sin(Yaw),.92f},Fov};
    }
    if (Mode==4)
    {
        const float H=std::max(0.f,B.Z-.25f);
        return {Inside({B.X-.66f*Dir,B.Y+1.66f+H*.65f,.92f+H*.70f}),{B.X,B.Y,.29f+H*.91f},64.f};
    }
    if (Mode==0)
    {
        // The broadcast lens follows play inside the stand overhang.
        // At midfield, cover 43 m along the pitch and prioritise a 24 m
        // strip across it. Only the fixed overview has to see all four flags.
        constexpr float Y=35.10f, Z=16.50f, HalfBand=12.f, HalfSpan=21.5f;
        const auto Smooth=[](float T)
        {
            T=std::clamp(T,0.f,1.f);
            return T*T*(3.f-2.f*T);
        };
        const float By=std::clamp(B.Y,-PitchHalfY,PitchHalfY);
        const float Rail=Smooth((By-16.f)/15.f);
        const float Band=By*(1.f-HalfBand/PitchHalfY);
        // Reserve room behind a thrower. Meter the lens with less travel
        // than the tilt, so a pass across midfield causes only a small zoom.
        const float Near=std::atan2(Z,Y-Band-HalfBand-1.8f*Rail);
        const float Far=std::atan2(Z,Y-Band+HalfBand);
        const float Down=std::atan2(Z,Y-By);
        const float Mid=(Near+Far)*.5f;
        const float PitchAngle=std::clamp(Down+.018f,Mid,Mid+.055f);
        const float Depth=(Y-.40f*By)*std::cos(PitchAngle)+Z*std::sin(PitchAngle);
        const float Vertical=std::max(Near-PitchAngle,PitchAngle-Far);
        const float Tangent=std::max(HalfSpan/Depth,Aspect*std::tan(Vertical+.05f));

        // Shift the framing towards the goal as the attack develops.
        // Stop the pan at the penalty spot, except when filming down the line.
        const float Ease=Smooth((By-7.f)/26.f);
        const float Lead=std::clamp(B.X+(.24f-.15f*Ease)*W.Ball.Vel.X,-PitchHalfX,PitchHalfX);
        const float End=Smooth((std::fabs(Lead)-6.f)/23.f);
        constexpr float Spot=PitchHalfX-11.f;
        const float Box=std::clamp(.5f*(Lead+std::copysign(Spot+2.f,Lead)),-Spot,Spot);
        const float Centre=.76f*Lead+(Box-.76f*Lead)*End;
        const float X=Centre+(Lead-Centre)*Ease;
        const float Shift=Rail*std::clamp(X/13.f,-1.f,1.f);
        const float Oblique=std::fabs(Shift);
        constexpr float Run=24.f;
        const float EyeX=X-Run*Shift;
        const float EyeY=Y-.37f*Oblique;
        const float Yaw=std::atan2(1.39f*Shift,.38f+.58f*Oblique);
        const float Angle=PitchAngle+(std::atan2(Z,Run)-PitchAngle)*std::min(1.f,1.9f*Oblique);
        const float Lens=Tangent+(std::max(.73f,.405f*Aspect)-Tangent)*Oblique;

        // Leave the near post foot and far crossbar in the shot on wide displays.
        constexpr float Post=Goal::PostY+Goal::PostRadius, Bar=Goal::BarZ+Goal::PostRadius;
        const float Mouth=std::max(std::atan2(Z,Y-Post)-Angle,Angle-std::atan2(Z-Bar,Y+Post));
        const float Zoom=std::max(Lens,End*Aspect*std::tan(Mouth+.056f));
        // Long diagonal passes can climb above the tightened frame. Allow
        // time for camera smoothing by tilting up before the ball hits the top.
        const float DX=std::sin(Yaw), DY=-std::cos(Yaw);
        const float Range=(B.X-EyeX)*DX+(By-EyeY)*DY;
        const float BallAngle=std::atan2(Z-B.Z,Range);
        const float AimDown=std::min(Angle,BallAngle+std::atan(.38f*Zoom/Aspect));
        const FMatchView Live{{EyeX,EyeY,Z},
                {EyeX+18.f*DX,EyeY+18.f*DY,Z-18.f*std::tan(AimDown)},
                114.59156f*std::atan(Zoom)};
        return TrackDelivery ? FrameDelivery(Live,W,Aspect) : Live;
    }
    // The opening sweep uses the previous high view as its landing point.
    // Fixed overview still includes both goals and the four corner flags.
    // Parallel travel keeps verticals stable and avoids whipping on a clearance.
    const bool Fixed=Mode==1;
    const float X=Fixed?0.f:std::clamp((B.X+.22f*W.Ball.Vel.X)*.61f,-26.25f,26.25f);
    const float Y=Fixed?12.f:36.5f, Z=Fixed?59.f:32.f;
    const float Near=std::atan2(Z,Y-PitchHalfY);
    const float Far=std::atan2(Z,Y+PitchHalfY);
    const float Tilt=(Near+Far)*.5f;
    const float Depth=(Y-PitchHalfY)*std::cos(Tilt)+Z*std::sin(Tilt);
    const float Span=Fixed?PitchHalfX+3.85f:PitchHalfX*.5f+1.95f;
    const float Tangent=std::max(Span/Depth,Aspect*std::tan(.5f*(Near-Far))*(Fixed?1.15f:1.18f));
    return {{X,Y,Z},{X,Y-Z/std::tan(Tilt),0},2.f*57.2957795f*std::atan(Tangent)};
}
}
