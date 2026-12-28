#pragma once
#include "PlayerContactFrame.h"

namespace PlayerContact
{
// A player entering the space under a rising boot has time to check the
// step and turn away before any decision. Do not read the referee queue,
// assume a foul or move a striking, jumping, receiving or dribbling player.
struct BackStep
{
    V Shift{},Rate{};
    int Peer=-1,Profile=-1;
    bool Moving()const {return Dot(Shift,Shift)>1.e-7f;}
};

inline bool Eligible(const World& W,int I)
{
    const auto& P=W.Players[I];
    return !P.Unavailable() && W.Ball.OwnerIdx!=I && P.Pos.Z<.04f &&
        !P.Profile.bIsGK && P.WindTicks<=0 && P.StrikeType==0 && P.AirLeapTimer<=0 &&
        P.HoldTime<=0.f && P.SkillTimer<=0.f && P.StunTimer<=0.f && P.SettleTime<=0.f &&
        P.AnimState!=Anim::SlideTackle && P.AnimState!=Anim::Header;
}
inline void Approach(const World& W,const std::array<View,Count>& Things,
                     std::array<BackStep,Count>& Steps,float Dt)
{
    struct Request { V Delta{}; int Peer=-1; float Amount=0; };
    std::array<Request,Count> Requests{};
    const bool Live=W.Phase==YSim::EMatchPhase::LivePlay;
    if(Live)for(int I=0;I<Count;++I){
        const auto& P=W.Players[I];
        if(P.Unavailable() || P.WindTicks<=0 || P.PendingStrike.Style!=Strike::Bicycle)continue;
        const V ForwardAxis=Forward(P.FacingYawRad);
        for(int J=0;J<Count;++J){
            if(I==J || !Eligible(W,J))continue;
            const auto& Q=W.Players[J];
            const V Separation=Flat(Q.Pos-P.Pos);
            const float Distance=Separation.Len2D();
            if(Distance<.04f || Distance>1.42f)continue;
            const V N=Separation*(1.f/Distance);
            const float Rear=Reach(.16f,.84f,-Dot(ForwardAxis,N));
            if(Rear<=0.f)continue;
            const float Inward=Reach(-.32f,.72f,-Dot(Forward(Q.FacingYawRad),N));
            const float Closing=std::clamp(-Dot(Q.Vel-P.Vel,N),0.f,3.2f);
            const float Span=.819f+.265f*Inward+(Width(Q)+Width(P)-.41f)*.97f;
            const float Withdraw=std::clamp(Span-Distance+.065f*Closing,0.f,.36f)*Rear;
            if(Withdraw>Requests[J].Amount)Requests[J]={N*Withdraw,I,Withdraw};
        }
    }
    // Swing the approaching marker around the carrier's outside boot.
    // Both sides of a frontal meeting share the stop according to their
    // balance. Keep the carrier's root and every guided strike untouched.
    if(Live)for(int J=0;J<Count;++J){
        const auto& Q=W.Players[J];
        if(!Eligible(W,J) || Requests[J].Peer>=0)continue;
        for(const auto& Lane:Things[J].Sides){
            if(!Valid(Lane.Rival) || Lane.Guard<.01f || Lane.Distance>1.20f ||
               Lane.Kind==Shape::Low || Lane.Kind==Shape::Air)continue;
            const auto& P=W.Players[Lane.Rival];
            if(P.WindTicks>0 || P.AirLeapTimer>0.f)continue;
            V Direction=Lane.Normal*(-1.f);
            float Amount=0.f;
            if(Lane.Kind==Shape::Meet && Lane.Front>.44f && !Lane.Parallel){
                const float Cushion=.803f+Width(P)+Width(Q)-.41f;
                const float Size=std::clamp(Cushion-Lane.Distance,0.f,.19f);
                Amount=Size*Lane.Weight*Lane.Guard;
            }else if(Lane.Kind==Shape::Chase && Lane.Parallel){
                const V Run=Flat(P.Vel).Norm2D();
                if(Run.Len2D()<.8f)continue;
                V Out=Right(Run);
                const V ToMarker=Flat(Q.Pos-P.Pos);
                const float Gap=Dot(Out,ToMarker);
                const float Trail=-Dot(Run,ToMarker);
                const float Pace=Reach(2.8f,5.3f,Q.Vel.Len2D());
                const float Rear=Reach(.33f,.62f,Trail)*(1.f-Reach(.96f,1.18f,Trail));
                const float Need=std::max(0.f,.513f-std::abs(Gap));
                if(Gap<-.016f || (std::abs(Gap)<=.016f && !Q.Profile.LeftFoot))Out=Out*(-1.f);
                Direction=Out;
                Amount=std::min(.195f,Need)*Rear*Pace*Reach(.015f,.65f,Lane.Guard);
            }
            if(Amount>Requests[J].Amount)Requests[J]={Direction*Amount,Lane.Rival,Amount};
        }
    }
    for(int J=0;J<Count;++J){
        auto& S=Steps[J];
        const auto& Q=W.Players[J];
        const auto& R=Things[J].Event;
        if(S.Profile!=Q.Profile.Id)S={};
        if(!S.Moving() && Requests[J].Peer<0){S={};continue;}
        if(!Live){
            // Carry the retreat across the whistle, then transfer the weight
            // to the foot used in the evasive movement. Never add it twice.
            if(!R.Stopped() || R.Peer!=S.Peer){S={};continue;}
            S.Rate={};
            const bool Overhead=R.Why==Cause::DangerousPlay || R.Why==Cause::HighKick;
            S.Shift=S.Shift*std::exp(-Dt*(Overhead?5.5f:24.f));
            continue;
        }
        if(!Eligible(W,J)){S={};continue;}
        const auto& Want=Requests[J];
        if(Valid(Want.Peer)){S.Peer=Want.Peer;S.Profile=Q.Profile.Id;}
        const V Target=Want.Delta;
        const V Current=S.Shift;
        const V Delta=Target-Current;
        const bool Raising=Valid(Want.Peer);
        const float Step=std::clamp(Dt,0.f,.09f);
        const float Limit=Raising?2.75f:1.33f;
        const float Response=1.f-std::exp(-Step*(Raising?24.f:9.f));
        const float Amount=std::min(Response,Step*Limit/std::max(.0001f,Delta.Len2D()));
        S.Shift+=Delta*Amount;
        S.Rate=Delta*(Amount/std::max(.001f,Step));
    }
}
}
