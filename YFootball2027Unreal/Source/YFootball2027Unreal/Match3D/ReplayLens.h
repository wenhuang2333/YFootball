#pragma once
#include "SimCore/MatchView.h"

// Metres throughout. A clip chooses its side once, even on crosses,
// ricochets and tackles where the ball changes direction abruptly.
namespace YSim::ReplayLens
{
    inline float Widescreen(float Fov,float Aspect)
    {
        const float Width=std::max(1.f,Aspect/(16.f/9.f));
        return std::atan(std::tan(Fov*.00872664626f)*Width)*114.591559f;
    }

    // Position in half-screen units and positive camera depth.
    inline Vec3 Project(const FMatchView& View,Vec3 World,float Aspect)
    {
        const auto Axis=View.Aim-View.Eye;
        const auto Forward=Axis*(1.f/std::max(.001f,Axis.Len()));
        const auto Right=Vec3(-Axis.Y,Axis.X,0).Norm2D();
        const auto Up=Vec3::Cross(Forward,Right);
        const auto Along=[&](Vec3 V) {
            const auto Difference=World-View.Eye;
            return Vec3::Dot2D(Difference,V)+Difference.Z*V.Z;
        };
        const float Depth=Along(Forward);
        const float Half=std::tan(View.Fov*.00872664626f)*std::max(.001f,Depth);
        return {Along(Right)/Half,Along(Up)*Aspect/Half,Depth};
    }

    // Survey along the line so the perspective cannot reverse a close
    // decision. Long diagonal passes may have the runner and reference at
    // opposite touchlines. Fit their heads and feet, not just their midpoint.
    struct Survey
    {
        FMatchView View;
        float FirstY,LastY;
        int Toward;
    };

    inline float ReferenceY(const Laws::LineFrame& L)
    {
        if (L.Line<=0.f) return L.Players[L.Involved].Y;
        return L.BallSetsLine || L.Defender<0 ? L.Ball.Y : L.Players[L.Defender].Y;
    }

    inline Survey Offside(const Laws::LineFrame& L,float Aspect)
    {
        const float AttackX=L.Edge[L.Involved]*L.Direction;
        const float ReferenceX=L.Line*L.Direction;
        const float AttackY=L.Players[L.Involved].Y;
        const float OtherY=ReferenceY(L);
        const float X=.5f*(AttackX+ReferenceX);
        const float Mid=.5f*(AttackY+OtherY);
        const float Gap=std::fabs(AttackY-OtherY);
        const float Height=std::clamp(std::max(Gap*1.02f,std::fabs(AttackX-ReferenceX)),14.f,67.f);
        const float Side=Mid>18.f?-1.f:1.f;
        const float Y=std::clamp(Mid+Side*Gap*.068f,-32.f,32.f);
        const float EyeY=std::clamp(Y+Side*Height*.74f,-33.8f,33.8f);
        FMatchView View{{X,EyeY,Height},{X,Y,.54f},90.f};
        // At 90 degrees Project returns the tangent needed to fit each
        // point. Keep clear of the title, controls and margin annotation.
        float Tangent=.343f*Aspect;
        auto Include=[&](float Px,float Py,float Z) {
            const auto P=Project(View,{Px,Py,Z},Aspect);
            Tangent=std::max({Tangent,std::fabs(P.X)/.81f,std::fabs(P.Y)/.70f});
        };
        for (float Offset:{-.72f,.72f}) for (float Z:{0.f,2.14f})
        {
            Include(AttackX,AttackY+Offset,Z);
            Include(ReferenceX,OtherY+Offset,Z);
        }
        if (L.BallSetsLine) Include(ReferenceX,OtherY,L.Ball.Z);
        View.Fov=114.59156f*std::atan(Tangent);
        // Clip the near end before the camera plane, otherwise projecting
        // the far touchline from a low angle can suppress both stripes.
        const float Low=Side>0?-PitchHalfY:std::max(-PitchHalfY,Y-1.28f*Height);
        const float High=Side<0?PitchHalfY:std::min(PitchHalfY,Y+1.28f*Height);
        return {View,Low,High,Side*L.Direction>0?1:-1};
    }

    inline FMatchView GoalAngle(Vec3 Ball,int End,int Side,float Progress,float Aspect)
    {
        const Vec3 Net(End*PitchHalfX,0,1.1f);
        const float Dx=std::fabs(Net.X-Ball.X);
        const float Weight=std::min(.87f,.44f+.01f*Dx);
        auto Aim=Net+(Ball-Net)*Weight;
        Aim.Z=std::clamp(Aim.Z,.65f,3.9f);
        return {{End*(49.5f-2.6f*Progress),Side*(17.1f-2.4f*Progress),6.8f-.91f*Progress},
            Aim,Widescreen(std::min(78.f,50.f+.5f*Dx),Aspect)};
    }

    inline FMatchView Goal(Vec3 Ball,int End,int Side,float Progress,float Aspect)
    {
        auto Shot=GoalAngle(Ball,End,Side,Progress,Aspect);
        const auto P=Project(Shot,Ball,Aspect);
        // A cross can pass close to *both* candidate cameras. Match the
        // ball more closely when it would reach the edge of the screen.
        const float Edge=std::max(std::fabs(P.X),std::fabs(P.Y));
        if (Edge>.64f || P.Z<2.f)
        {
            const float Pull=P.Z<2.f?1.f:std::min(1.f,(Edge-.64f)*2.65f);
            Shot.Aim+=(Ball-Shot.Aim)*Pull;
        }
        return Shot;
    }

    // Follow the route to the goal. In a long sequence the first frame of
    // the buffer can belong to the other side of the pitch entirely.
    // Clearance between the sightline and the two uprights/crossbar.
    // The ball and the post have finite radii. A bar behind the ball
    // cannot obscure it. Work in metres before projection.
    inline float FrameRisk(Vec3 Eye,Vec3 Ball,int End)
    {
        if (Ball.X*End<PitchHalfX-.25f) return 0.f;
        const Vec3 Ray=Ball-Eye;
        float Risk=0;
        for (int J=0;J<3;++J)
        {
            const bool Bar=J==2;
            const Vec3 Part(End*PitchHalfX,J?YSim::Goal::PostY:-YSim::Goal::PostY,YSim::Goal::BarZ);
            const Vec3 Delta=Part-Eye;
            const float A=Bar?Ray.Z:Ray.Y, B=Bar?Delta.Z:Delta.Y;
            const float Along=(Delta.X*Ray.X+B*A)/std::max(.001f,Ray.X*Ray.X+A*A);
            if (Along<=0.f || Along>=1.f) continue;
            const Vec3 Point=Eye+Ray*Along;
            if (Bar?std::fabs(Point.Y)>YSim::Goal::PostY+BallRadius:Point.Z>YSim::Goal::BarZ+BallRadius) continue;
            const float Gap=std::hypot(Point.X-Part.X,Bar?Point.Z-Part.Z:Point.Y-Part.Y);
            Risk=std::max(Risk,1.f-Gap/(YSim::Goal::PostRadius+.015f+BallRadius*Along));
        }
        return Risk;
    }

    struct GoalAngles
    {
        float Worst[2]{},Sum[2]{},Post[2]{};
        void Add(Vec3 Ball,int End,float Progress,float Aspect)
        {
            for (int I=0; I<2; ++I)
            {
                const auto View=GoalAngle(Ball,End,I?1:-1,Progress,Aspect);
                const auto Mark=Project(View,Ball,Aspect);
                const float Error=Mark.Z<1.f?10.f:std::max(std::fabs(Mark.X),std::fabs(Mark.Y));
                Worst[I]=std::max(Worst[I],Error);
                Sum[I]+=Error;
                Post[I]=std::max(Post[I],FrameRisk(View.Eye,Ball,End));
            }
        }
        int Choose() const
        {
            if (std::fabs(Post[0]-Post[1])>.05f && Worst[0]<1.f && Worst[1]<1.f)
                return Post[0]<Post[1]?-1:1;
            if (std::fabs(Worst[0]-Worst[1])>.02f) return Worst[0]<Worst[1]?-1:1;
            return Sum[0]<=Sum[1]?-1:1;
        }
    };

    struct Pair
    {
        Vec3 First{},Second{};
        Vec3 Mid() const { return (First+Second)*.5f; }
    };

    inline bool ClearSight(Vec3 Observer,Pair Touch,const std::array<Vec3,26>& Actors,
                           uint32_t Visible,int Offender,int Victim)
    {
        const auto Target=Touch.Mid()-Observer;
        const float Distance=Target.Len2D();
        if (Distance<3.f || Distance>21.f) return false;
        const auto Axis=Target.Norm2D();
        for (int J=0;J<22;++J)
        {
            if (J==Offender || J==Victim || !(Visible&(1u<<J))) continue;
            const Vec3 Delta=Actors[J]-Observer;
            const float Along=Vec3::Dot2D(Delta,Axis);
            if (Along<.10f || Along>=Distance+.2f) continue;
            if ((Delta-Axis*Along).Len2D()<.42f+.38f*(Along/Distance)) return false;
        }
        return true;
    }

    inline FMatchView FromOfficial(Vec3 Root,int Role,Vec3 Action,float Aspect,bool Shot)
    {
        Vec3 Eye=Root+Vec3(0,0,Role==0?1.696f:Role==1?1.671f:1.717f);
        const auto Vector=Action-Eye;
        const float Range=Vector.Len2D();
        const auto Face=Range>.05f?Vector.Norm2D():Vec3(0,Role==2?1.f:-1.f,0);
        Eye+=Face*.14f;
        Eye.X=std::clamp(Eye.X,-56.1f,56.1f);
        Eye.Y=std::clamp(Eye.Y,-36.5f,36.5f);
        const float Slope=std::clamp((Vector.Z+(Shot?.48f:0.f))/std::max(2.f,Range),-.52f,.38f);
        // A modest optical crop keeps a distant challenge identifiable.
        const float Field=std::clamp(88.f-Range*1.63f,44.f,85.f);
        return {Eye,Eye+Face*9.f+Vec3(0,0,9.f*Slope),Widescreen(Field,Aspect)};
    }

    struct ContactAngle
    {
        Vec3 Lead{},Side{};
        float Fov=53.f;
        FMatchView View(Vec3 Spot,float Before,float Progress,float Aspect) const
        {
            // Follow the approach and decelerate as the contact point comes
            // into view. Keep both feet and shoulders in shot through impact.
            Before=std::clamp(Before,0.f,1.f);
            auto Aim=Spot+Lead*(Before*Before*(2.f-Before));
            Aim.Z=1.f;
            auto Eye=Aim+Side*(9.9f-1.75f*Progress);
            Eye.Z=3.35f-.46f*Progress;
            return {Eye,Aim,Widescreen(Fov,Aspect)};
        }
    };

    inline ContactAngle Contact(Vec3 Spot,Pair Approach,Pair Collision,
        const std::array<Vec3,26>& Actors,uint32_t Visible,int Offender,int Victim,
        Pair Initial={},Pair Follow={})
    {
        ContactAngle Best;
        Best.Lead=Approach.Mid()-Spot;
        Best.Lead.Z=0;
        Best.Lead=Best.Lead*(10.f/std::max(10.f,Best.Lead.Len2D()));
        const auto Gap=Collision.Second-Collision.First;
        const float Spread=(Approach.Second-Approach.First).Len2D();
        Best.Fov=std::clamp(48.f+1.85f*Spread,52.f,76.f);
        float Highest=-1.e8f;
        for (int I=0;I<24;++I)
        {
            const float Radians=.261799388f*I;
            const Vec3 Side(std::cos(Radians),std::sin(Radians),0);
            // Prefer a view perpendicular to the two bodies at contact.
            auto Aligned=[&](Vec3 Span){
                return std::fabs(Vec3::Dot2D(Side,Span))/(.08f+Span.Len2D());
            };
            float Score=1.f-1.6f*Aligned(Gap);
            for (const auto& Instant:{Initial,Follow})
            {
                const auto Span=Instant.Second-Instant.First;
                // A player already two metres away gives no information
                // about which side will show the actual point of contact.
                if (Span.Len2D()<1.65f) Score-=.46f*Aligned(Span);
            }
            Score+=.18f*std::fabs(Side.Y);
            for (const auto& Start:{Spot,Spot+Best.Lead})
            {
                const auto Eye=Start+Side*9.9f;
                Score-=3.f*(std::max(0.f,std::fabs(Eye.X)-55.f)+std::max(0.f,std::fabs(Eye.Y)-35.4f));
            }
            for (int J=0;J<26;++J)
            {
                if (J==Offender || J==Victim || !(Visible&(1u<<J))) continue;
                const auto Delta=Actors[J]-Spot;
                const float Depth=Vec3::Dot2D(Delta,Side);
                if (Depth<=.04f || Depth>=5.7f) continue;
                const float Clearance=(Delta-Side*Depth).Len2D();
                Score-=std::max(0.f,1.f-Clearance)*std::min(1.f,(5.7f-Depth)*.63f)*1.6f;
            }
            // A clear midpoint does not imply two visible players. Trace
            // each shoulder and boot against the whole intervening cast.
            const Vec3 Eye=Spot+Side*8.85f+Vec3(0,0,3.02f-Spot.Z);
            for (const auto& Player:{Collision.First,Collision.Second})
            for (float Height:{.25f,1.35f})
            {
                const Vec3 Ray=Player+Vec3(0,0,Height)-Eye;
                float Blocked=0;
                for (int J=0;J<26;++J)
                {
                    if (J==Offender || J==Victim || !(Visible&(1u<<J))) continue;
                    const Vec3 Offset=Actors[J]-Eye;
                    const float U=Vec3::Dot2D(Offset,Ray)/std::max(.01f,Vec3::Dot2D(Ray,Ray));
                    if (U<=0 || U>=.985f) continue;
                    const auto Miss=Offset-Ray*U;
                    if (Miss.Z< -1.94f || Miss.Z>.10f) continue;
                    Blocked=std::max(Blocked,1.f-Miss.Len2D()/(.29f+.23f*U));
                }
                Score-=.78f*Blocked;
            }
            if (Score>Highest) { Highest=Score; Best.Side=Side; }
        }
        return Best;
    }
}
