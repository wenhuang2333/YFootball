#pragma once
#include "SimCore/SimMatchCore.h"

// Read-only spacing for the sleeve, forearm and shoulder of the nearest opponent.
// A close pass can tuck an elbow. Only the simulation can cause a body impact.
struct FPlayerJostle
{
    float Guard=0, Press=0, Distance=0, Dip=0, Ahead=0, Side=1;
    int Rival=-1;
    YSim::Vec3 Bearing{};
    static float Smooth(float T){T=std::clamp(T,0.f,1.f);return T*T*(3.f-2.f*T);}
    void Read(const YSim::FSimMatchWorld& W,const YSim::FSimPlayer& P,float Dt)
    {
        using YSim::Vec3;
        using A=YSim::EActionAnim;
        auto Eligible=[](const YSim::FSimPlayer& Q){
            return !Q.bSentOff && Q.Pos.Z<.09f && !Q.Profile.bIsGK &&
                Q.AnimState!=A::SlideTackle && Q.AirLeapTimer<=0.f;
        };
        if(W.Phase!=YSim::EMatchPhase::LivePlay || Dt>.115f || !Eligible(P) || P.WindTicks || P.SettleTime>0){
            *this={};return;
        }
        const Vec3 F(std::cos(P.FacingYawRad),std::sin(P.FacingYawRad),0);
        const Vec3 R(-F.Y,F.X,0);
        float Best=0,Arm=0,Shoulder=0,OtherSide=1;
        const YSim::FSimPlayer* Other=nullptr;
        for(const auto& O:W.Players){
            if(O.Team==P.Team || !Eligible(O))continue;
            const Vec3 D=O.Pos-P.Pos;
            const float D2=Vec3::Dot2D(D,D);
            if(D2>2.8f*2.8f || D2<.12f)continue;
            const Vec3 V=P.Vel-O.Vel;
            const float DNow=std::sqrt(D2);
            const Vec3 N=D*(1.f/DNow);
            const float Facing=Vec3::Dot2D(N,R);
            const float Lateral=Smooth((std::abs(Facing)-.14f)/.64f);
            const float Close=Vec3::Dot2D(V,N);
            const float T=std::clamp(Vec3::Dot2D(D,V)/std::max(.002f,Vec3::Dot2D(V,V)),0.f,.178f);
            const float Near=(D-V*T).Len2D();
            const float Approach=Smooth((.80f-Near)/.206f)*Smooth((Close-.52f)/.74f);
            const float Window=Smooth((.178f-std::max(0.f,DNow-.58f)/std::max(.25f,Close))/.151f);
            const float Guarding=std::max(Approach*Window,Smooth((.90f-DNow)/.263f));
            const float Hit=(P.BraceTime>0 && P.ShoulderSide*Facing>0.f)?
                Smooth((P.BraceTime-.21f)/.197f)*Smooth((.76f-DNow)/.13f):0.f;
            const float Intent=std::max(Hit,Approach*Window);
            const float Cost=(.69f*Guarding+.31f*Intent)*(.35f+.65f*Lateral)*
                (O.Index==Rival?1.10f:1.f);
            if(Cost<=Best)continue;
            Best=Cost;Other=&O;
            Arm=Guarding;
            Shoulder=Intent*Smooth((std::abs(Facing)-.6f)/.35f);
            OtherSide=Facing>=0.f?1.f:-1.f;
        }
        // Never swing a held forearm through the ribs on a change of marker.
        const float Step=std::clamp(Dt,0.f,.08f);
        if(Other && (Rival==Other->Index || Guard<=.12f) && (Side==OtherSide || Guard<=.12f)){
            Rival=Other->Index;Side=OtherSide;
            Distance=(Other->Pos-P.Pos).Len2D();
            Bearing=(Other->Pos-P.Pos)*(1.f/Distance);
            Dip=std::clamp((P.Profile.HeightM-Other->Profile.HeightM)*4.9f,-1.f,1.f);
            Ahead=std::clamp(-Vec3::Dot2D(Other->Pos-P.Pos,F)*4.f,-1.f,1.f);
        }else Arm=Shoulder=0.f;
        Guard+=std::clamp(Arm-Guard,-Step*9.f,Step*13.f);
        Press+=std::clamp(Shoulder-Press,-Step*8.f,Step*13.f);
        if(Guard<.0001f && Press<.0001f)*this={};
    }
};
