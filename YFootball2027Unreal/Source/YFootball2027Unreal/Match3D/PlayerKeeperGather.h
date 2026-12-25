#pragma once
#include "SimCore/SimMatchCore.h"
#include <algorithm>
#include <cmath>

// Time a single pickup, secure hold and release against the match. The game owns
// both possession and the ball position. None of this class's state is sent back.
struct FPlayerKeeperGather
{
    float Frame=0.f,Grip=0.f,Entry=20.f,After=1.f;
    float LastRange=-1.f,Blend=1.f;
    bool Holding=false,Tracking=false;
    static float Sat(float A){return std::clamp(A,0.f,1.f);}
    static float Mix(float A,float B,float U){return A+(B-A)*Sat(U);}
    static float Lift(float Z){
        if(Z<.431f)return Mix(20.f,30.f,(Z-.176f)/.255f);
        if(Z<.886f)return Mix(30.f,39.f,(Z-.431f)/.455f);
        return Mix(39.f,49.f,(Z-.886f)/.303f);
    }
    void Observe(const YSim::FSimPlayer& P,float BallHeight,float Distance,float Dt,
                 bool Owns,bool Chasing,bool Live,bool Incoming=false)
    {
        Grip=0.f;Tracking=false;Blend=1.f;
        const float PriorRange=LastRange;
        LastRange=-1.f;
        if(!Live || !P.Profile.bIsGK || P.bSentOff || P.WindTicks>0){
            After=1.f;Holding=false;
            return;
        }
        if(Owns && P.HoldTime>0){
            // A save can start above the crossbar, or arrive with the catch
            // already in progress. A missing marker must not trigger a low scoop.
            if(!Holding)Entry=Lift(P.ContactBall.Z>.03f?P.ContactBall.Z:BallHeight);
            Holding=true;After=0.f;Tracking=true;Grip=1.f;
            const float Age=std::max(0.f,1.15f-P.HoldTime);
            // Approach with the spine, extend the knees after the palms close.
            // Reach the same upright posture for a low bounce or a chest catch.
            if(Age<.52f){
                const float U=Sat(Age/.52f);
                const float Curve=U*U*(3.f-2.f*U);
                Frame=Mix(Entry,52.f,.52f*U+.48f*Curve);
            }else Frame=Mix(52.f,71.f,(Age-.52f)/.63f);
            return;
        }
        Holding=false;
        if(!Owns){
            After=1.f;
            if(Chasing && BallHeight<.72f && Distance<1.8f){
                const float Near=Sat((1.80f-Distance)/1.21f);
                Frame=Mix(2.f,Lift(BallHeight),Near);
                Grip=Sat((Near-.67f)/.33f);
                Tracking=true;
            }else if(Incoming && BallHeight>=.72f && BallHeight<1.72f){
                // Open the hands to meet the incoming ball. Only an actual
                // ownership change can lock the gloves or lift the ball.
                LastRange=Distance;
                const float InSpeed=Dt>0.f?(PriorRange-Distance)/Dt:0.f;
                if(InSpeed>1.25f && InSpeed<43.f && Distance<2.8f){
                    const float Eta=(Distance-.46f)/InSpeed;
                    const float A=Sat((.245f-Eta)/.224f);
                    if(A>.001f && Eta>-.072f){
                        Blend=A*A*(3.f-2.f*A);
                        Frame=Lift(BallHeight)-(1.f-Blend)*6.f;
                        Grip=.55f*Blend*Sat((.89f-Distance)/.40f);
                        Tracking=true;
                    }
                }
            }
            return;
        }
        // The keeper keeps possession while lowering the ball for a kick.
        // Open the hands only as the simulated ball leaves the chest.
        if(After>=.62f || Distance>1.75f){After=1.f;return;}
        After+=std::max(0.f,Dt);
        Tracking=true;
        const float Drop=Sat((1.21f*P.Profile.HeightM/1.8f-BallHeight)/.44f);
        Frame=Mix(71.f,92.f,Drop*(1.35f-.35f*Drop))+16.f*Sat((After-.31f)/.31f);
        Grip=1.f-Sat((Drop-.23f)/.33f);
    }
};
