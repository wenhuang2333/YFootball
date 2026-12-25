#pragma once
#include "SimCore/SimMatchCore.h"
#include <algorithm>
#include <cmath>

// All positions here are in metres and read only. A match awards a duel on entry
// into its search radius. Separate that award from the visible impact and return
// the displayed ball to its simulated path before the landing.
struct FPlayerAirContact
{
    using Point=YSim::Vec3;
    bool Valid=false,Active=false,Winner=false,Claim=false,Punch=false,Marker=false,Released=false;
    float PreviousTimer=0,Age=0,ContactTime=.15f,ExitTime=0,Load=0;
    // The estimate drives only anticipation. Neither touch nor possession may
    // be created before an actual encounter is reported by the match world.
    float Ready=0.f,Arrival=.42f,LeadIn=0.f,LeadSeconds=.24f;
    float LastHipZ=-1.f;
    Point Previous,Speed,Origin,Tangent,Aim,Normal,Shift,Departure,Advance;
    static float Limit(float X,float A=0.f,float B=1.f){return std::min(B,std::max(A,X));}
    static float Ease(float U){U=Limit(U);return U*U*(3.f-2.f*U);}
    static Point ClampLength(Point A,float Max){
        const float N=A.Len();
        return N>Max?A*(Max/N):A;
    }
    static Point ToPoint(Point V){return V*(1.f/std::max(V.Len(),.00001f));}
    static Point Lerp(Point A,Point B,float U){return A+(B-A)*U;}

    void Observe(const YSim::FSimMatchWorld& W,const YSim::FSimPlayer& P,float Dt,const Point* LastDisplay=nullptr){
        const auto& B=W.Ball;
        Marker=false;
        const bool Live=W.Phase==YSim::EMatchPhase::LivePlay && !P.bSentOff;
        const bool Start=P.AirLeapTimer>PreviousTimer+.085f && P.AirLeapDuration>=.40f;
        const bool Touch=B.LastTouchPlayerIdx==P.Index;
        // Cancel a stale visual override immediately when someone else plays the ball.
        if(!Live || Dt>.19f || P.AirLeapTimer<=0 || (Winner &&
            (!Touch || (Claim?B.OwnerIdx!=P.Index:B.OwnerIdx>=0))))Active=false;
        if(!Live || Dt>.19f){Load=0;LastHipZ=-1.f;}
        if(Live && Start && Dt<=.19f){
            LeadIn=Ready;
            LeadSeconds=Limit(Arrival-Dt,.055f,.267f);
            Winner=Touch;
            Claim=Touch && P.Profile.bIsGK && B.OwnerIdx==P.Index;
            Punch=Touch && P.Profile.bIsGK && B.OwnerIdx<0;
            const Point R=P.Pos;
            const Point Entry=Valid?Previous+Speed*std::min(.022f,Dt):B.Pos;
            const Point Incoming=Valid?Speed:(R-B.Pos)*6.f;
            // A high claim immediately enters the existing hold routine. It can already
            // be reporting chest height, so take the approach from the preceding sample.
            Origin=Valid?Previous:B.Pos;
            if(Valid && LastDisplay && (*LastDisplay-Previous).Len()<6.4f)Origin=*LastDisplay;
            Active=(Entry-R).Len2D()<4.6f && (!Touch || Claim || B.OwnerIdx<0);
            Released=false;
            Age=0;
            const Point Delta=Entry-R;
            const Point V=Incoming-P.Vel;
            const float Meet=Limit(-Point::Dot2D(V,Delta)/std::max(.02f,Point::Dot2D(V,V)),0.f,.165f);
            const Point Close=Delta+V*Meet;
            const float Height=Limit(P.Profile.HeightM,1.49f,2.1f);
            const float Z=Entry.Z+Incoming.Z*Meet-4.905f*Meet*Meet;
            const float Low=P.Profile.bIsGK?Height-.16f:Height-.12f;
            const float High=Height+(P.Profile.bIsGK?.96f:.69f);
            Aim=Point(0,0,Limit(Z,Low,High));
            Shift=ClampLength(Point(Close.X,Close.Y,0),.49f);
            const Point Diff=(Claim?Point(0,0,0):B.Vel)-Incoming;
            const Point Horizontal=Diff.Len2D()>.7f?Diff.Norm2D():Point(std::cos(P.FacingYawRad),std::sin(P.FacingYawRad),0);
            Normal=ToPoint(Horizontal+Point(0,0,Limit(-Incoming.Z*.038f+.23f,.04f,.68f)));
            const Point Estimated=Point(R.X,R.Y,Aim.Z)+Shift;
            const float Travel=(Estimated-Origin).Len()/Limit(Incoming.Len(),14.f,26.f);
            ContactTime=Limit(.063f+.018f*(Aim.Z-Height)+.013f*(1.f-Load),.066f,.098f);
            ContactTime=Limit(std::max(Travel,ContactTime),.068f,.176f);
            Tangent=ClampLength(Incoming*ContactTime,(Origin-R).Len2D()*1.6f+.18f);
        }
        if(Active){
            // Keep render interpolation continuous between simulation ticks. The
            // extrapolation is capped at one fixed tick and decays before rejoining.
            const float SimAge=std::max(0.f,P.AirLeapDuration-P.AirLeapTimer);
            Age=Start?SimAge:Limit(Age+Dt,SimAge,SimAge+YSim::SimFixedDt);
            Advance=Claim?Point():B.Vel*((Age-SimAge)*(1.f-Ease((Age-.27f)/.21f)));
            if(!Released && Age>=ContactTime){Marker=true;Released=true;ExitTime=Age;}
        }
        // Predict time to crossing from observed free flight. A high cross
        // near a player loads the legs before the award. Never use future
        // decisions or move the ball during this part of a jump.
        float Desire=0.f,Intent=0.f;
        if(Live && !Active && B.OwnerIdx<0 && B.Pos.Z>1.08f && B.Pos.Z<4.8f && P.TouchCooldown<=0.f){
            const Point R=B.Pos-P.Pos,V=B.Vel-P.Vel;
            const float Speed2=Point::Dot2D(V,V);
            const float Tau=-Point::Dot2D(V,R)/std::max(.1f,Speed2);
            const float Heights=B.Pos.Z+B.Vel.Z*Tau-4.905f*Tau*Tau;
            const float Range=(R+V*Tau).Len2D();
            if(Tau>.012f && Tau<.44f && Heights>1.28f && Heights<3.16f)
                Desire=Ease((2.48f-Range)/.98f)*Ease((.44f-Tau)/.20f);
            const float Stature=Limit(P.Profile.HeightM,1.50f,2.10f);
            const bool GK=P.Profile.bIsGK;
            const float Low=Stature+(GK?.11f:-.04f);
            const float High=Stature+(GK?1.21f:.94f);
            if(Tau>.002f && Tau<=.424f && Speed2>8.f && P.WindTicks==0 &&
               P.SkillTimer<=0 && P.StunTimer<=0 && P.RecoverTime<=0 &&
               Heights>Low && Heights<High && Range<1.28f &&
               B.Vel.Z-9.81f*Tau<2.6f && P.Pos.Z<.04f){
                const float Reach=Ease((1.28f-Range)/.72f)*Ease((Heights-Low)/.17f)*Ease((High-Heights)/.22f);
                Arrival=Tau;
                Intent=Reach*Ease((.424f-Arrival)/.199f);
            }
        }
        if(!Live || Dt>.19f || Active || B.OwnerIdx>=0 || P.AirLeapTimer>0.f)Ready=0.f;
        else Ready+=Limit(Intent-Ready,-Dt*6.25f,Dt*9.f);
        Load+=(Desire-Load)*Limit(Dt*(Desire>Load?18.f:10.f));
        PreviousTimer=P.AirLeapTimer;
        Previous=B.Pos;Speed=B.Vel;Valid=Live && B.OwnerIdx<0 && Dt<=.19f;
    }
    float LeadFrames()const{
        const float Remaining=Limit(-Position()/std::max(.01f,ContactTime));
        const float Natural=Limit(LeadSeconds*60.f,3.3f,16.f);
        return (16.f+(Natural-16.f)*LeadIn)*Remaining;
    }
    float Position()const{return Marker?0.f:Age-(Released?ExitTime:ContactTime);}
    float Lift(float Duration)const{
        const float U=Position()/std::max(.06f,Released?Duration-ExitTime:ContactTime);
        const float Pre=Released?0.f:.59f*LeadIn;
        return Limit(1.f-U*U*(1.f-Pre));
    }
    // True for a single frame at the event, even if this tick skipped the precise sample.
    // Surface is a world-space skin contact, not the centre of the head bone.
    bool Display(Point Surface,Point Live,Point& Out){
        if(!Active || !Winner)return false;
        const Point Target=Surface+Normal*YSim::BallRadius;
        Live+=Advance;
        if(Marker){
            Departure=Target-Live;
            Out=Target;
        }else if(!Released){
            const float U=Limit(Age/ContactTime);
            const Point End=Lerp(Point(Target.X,Target.Y,Aim.Z),Target,Ease((U-.58f)/.42f));
            Point Direction=End-Origin;
            Point Velocity=Tangent;
            // Do not run a glancing incoming ball through a player and then reverse it.
            if(Point::Dot2D(Direction,Velocity)<0)Velocity=Velocity*.13f;
            const Point Arc=Origin+Direction*U+ClampLength(Velocity-Direction,.97f)*(U*(1.f-U)*(1.f-U));
            Out=Arc+Point(0,0,4.905f*ContactTime*ContactTime*U*(1.f-U));
        }else if(Claim){
            Out=Lerp(Target,Live,Ease((Position()-.17f)/.185f));
        }else{
            // Overlap exactly at the event and restore the simulator's velocity
            // and position at the end of the follow-through.
            const float U=Limit(Position()/.371f);
            if(U>=1.f)return false;
            Out=Live+Departure*((1.f-U)*(1.f-U)*(1.f+U*.48f));
        }
        Out.Z=std::max(YSim::BallRadius,Out.Z);
        return true;
    }
};

