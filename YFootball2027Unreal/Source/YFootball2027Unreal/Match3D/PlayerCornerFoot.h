#pragma once
#include "SimCore/SimMatchCore.h"

// The corner planner has already decided on the receiver, spin and speed.
// Feed its original plant and delivery to the same pose solver as other set pieces.
// Never write to the planner, its actors or its match clock.
struct FPlayerCornerFoot
{
    using Kind=YSim::EStrikeTechnique;
    using Vec=YSim::Vec3;
    static constexpr int Lead=19;
    Vec Spot,Forward,Launch,Missed;
    bool Armed=false,Active=false,Marker=false;
    Kind Style=Kind::Auto;
    int Ticks=0;
    float Age=0;
    float EndAngle(bool Left)const{
        const auto& Contact=YSim::StrikePose(Style);
        const float R=std::atan2(Contact.LeftCm,Contact.ForwardCm)*57.29577951f;
        return (Left?-1.f:1.f)*std::clamp(R,-26.f,26.f);
    }
    float Angle(bool Left)const{
        const float U=std::clamp(float(Lead-Ticks)/float(Lead-2),0.f,1.f);
        return EndAngle(Left)*(U*U*(3.f-2.f*U));
    }
    void Observe(const YSim::FSimMatchWorld& W,const YSim::FSimPlayer& P,float Dt){
        using Phase=YSim::EMatchPhase;
        Marker=false;
        if(P.bSentOff || P.Profile.bIsGK || P.Index<0 || P.Index>=22 || P.WindTicks>0 || Dt>.14f){
            Armed=Active=false;return;
        }
        if(W.Phase==Phase::SetPiece && W.SetPieceType==YSim::ESetPieceType::CornerKick &&
           W.Ball.OwnerIdx==P.Index && !W.Reacting()){
            Armed=true;
            Spot=W.SetPieceSpot;
            Forward={std::cos(P.FacingYawRad),std::sin(P.FacingYawRad),0};
            Age=0;Missed={};
            Style=((Spot.Y<0)==P.Profile.LeftFoot)?Kind::CornerOut:Kind::CornerIn;
            Ticks=std::max(1,int(std::round(60.f*W.PhaseTimer)));
            Active=Ticks<=Lead;
            return;
        }
        if(W.Phase!=Phase::LivePlay || W.Ball.LastTouchPlayerIdx!=P.Index ||
           W.Ball.OwnerIdx>=0 || P.SkillTimer>0 || P.AirLeapTimer>0 || W.GoalNet.End){
            Armed=Active=false;return;
        }
        if(Armed){
            Armed=false;Ticks=0;
            Missed=Spot-W.Ball.Pos;
            Active=Marker=Missed.Len()<2.6f && (Spot-P.Pos).Len2D()<1.f;
            Launch=W.Ball.Vel;Age=0;
        }else if(Active){
            Age+=std::max(0.f,Dt);
            if(Age>=.31f)Active=false;
        }
    }
    void Project(YSim::FSimPlayer& Pose)const{
        Pose.ContactBall=Spot;Pose.StrikeType=2;Pose.WindLength=Lead;Pose.WindTicks=Ticks;
        Pose.AnimState=YSim::EActionAnim::KickPass;Pose.AnimTimer=.31f-Age+Ticks/60.f;
        Pose.ExitVelocity=Ticks?Forward*24.f:Launch;
        Pose.LastStrikeContext={};
        if(Ticks){
            Pose.PendingStrike={};Pose.PendingStrike.Style=Style;
        }else{
            Pose.LastAccuracy={};Pose.LastAccuracy.Style=Style;
        }
    }
    bool Present(Vec& V)const{
        if(!Active || Ticks || Age>=.17f || Missed.Len()<.0001f)return false;
        const float T=Age/.17f;
        V+=Missed*((1.f-T)*(1.f-T)*(1.f+2.f*T));
        V.Z=std::max(V.Z,YSim::BallRadius);
        return true;
    }
};
