#pragma once
#include "SimCore/SimMatchCore.h"
#include <algorithm>
#include <cmath>

// Presentation only. The actor and the ball may already have almost crossed
// paths. The remaining glove reach, not the initial shot width, selects a take.
struct FPlayerKeeperStop
{
    enum class EForm { None, Low, Bounce, Reflex, Above, StretchLow, StretchHigh };
    EForm Form=EForm::None;
    float Beat=0, Expected=0, Lift=0, Side=1;
    bool Diving=false, Touched=false, Cradling=false, Marker=false;
    YSim::Vec3 VisualCorrection;
    float Handoff=1.f,Depth=.35f;
    // A keeper who has just landed turns through the shoulder before facing
    // a rebound. Charge headings can change by >60 degrees on a single tick.
    static float RecoveryTurn(float Remaining,float DeltaDeg,float Dt){
        const float Rate=83.f+238.f*Ease((.47f-Remaining)/.41f);
        const float Step=Rate*std::clamp(Dt,0.f,.07f);
        return std::clamp(DeltaDeg,-Step,Step);
    }
    static float Ease(float V)
    {
        V=std::clamp(V,0.f,1.f);
        return V*V*(3.f-2.f*V);
    }
    bool Broad() const {return Form==EForm::StretchLow || Form==EForm::StretchHigh;}
    bool Close() const {return !Broad() && Form!=EForm::None;}
    float Attack() const {return Ease((Beat+.194f)/.19f);}
    float Grasp() const {return Attack()*(1.f-Ease((Beat-.008f)/.115f));}
    float Travel() const {return Ease((Beat+.24f)/.218f)*(1.f-Ease((Beat-.04f)/(Broad()?.254f:.154f)));}
    // No ball is locked to a hand here. Reading the awarded contact bypasses the
    // stale prediction even on a frame that straddled the interception tick.
    bool Show(YSim::Vec3& Centre) const
    {
        if(Handoff>=.09f)return false;
        Centre+=VisualCorrection*(1.f-Ease(Handoff/.09f));
        Centre.Z=std::max(YSim::BallRadius,Centre.Z);
        return true;
    }
    void Observe(const YSim::FSimPlayer& P,bool Carry,float Dt,
                 const YSim::Vec3& At={},bool Deflected=false,const YSim::Vec3& Flight={})
    {
        using Action=YSim::EActionAnim;
        Marker=false;
        if(Carry || !Deflected || Dt>.115f || P.bSentOff)Handoff=1.f;
        else Handoff=std::min(1.f,Handoff+std::max(0.f,Dt));
        const bool Left=P.AnimState==Action::GKDiveLeft;
        const bool Off=(!Left && P.AnimState!=Action::GKDiveRight) || P.DiveLead<=0 ||
            !P.Profile.bIsGK || P.bSentOff || P.WindTicks>0;
        if(Off){
            Diving=Touched=false;
            Cradling=Cradling && Carry && P.HoldTime>0;
            if(!Cradling)Form=EForm::None;
            return;
        }
        const float Until=P.AnimTimer-.32f;
        const float S=Left?-1.f:1.f;
        const bool Start=!Diving || Side!=S || -Until<Beat-.08f;
        if(Start){
            Form=EForm::None;Side=S;Touched=false;Cradling=false;
        }
        Diving=true;Beat=-Until;
        Marker=!Touched && (P.TouchCooldown>0 || (Carry && P.HoldTime>0));
        Touched=Touched || Marker;
        if(Marker){
            // A render may straddle several simulation ticks. Sample the
            // intercept once and repay only the distance the parry has already
            // travelled, immediately cancelling on any new touch.
            Beat=0.f;
            if(Deflected && !Carry && (At-P.DiveTarget).Len()<.84f && Dt<=.115f){
                VisualCorrection=P.DiveTarget-At;Handoff=0.f;
            }
        }
        if(!Touched && Until<0.f && Until>-.03f)Beat=0.f;
        Cradling=Carry && P.HoldTime>0;
        const auto D=P.DiveTarget-P.Pos;
        const float C=std::cos(P.FacingYawRad),Z=std::sin(P.FacingYawRad);
        const float Width=S*(D.Y*C-D.X*Z);
        const float Speed=S*(P.Vel.Y*C-P.Vel.X*Z);
        // The keeper advances on the release tick too. Distribute the final
        // closing step across six simulation ticks before reaching for the ball.
        // Never use the display interval as a prediction of that last step.
        const float Set=Ease((.125f-Until)/.108f);
        const float Spare=!Touched && Until>=-.04f?YSim::SimFixedDt*Set:0.f;
        const float LeftToCover=Touched?0.f:(std::max(0.f,Until)+Spare)*std::max(0.f,Speed);
        // He can take a closing step before extending his hands. Saturate
        // the foot travel to avoid predicting a dive across his own body.
        const float Next=std::max(std::min(.105f,std::max(0.f,Width)),Width-LeftToCover);
        if(Start || Touched || Until<=.081f)Expected=Next;
        else Expected+=(Next-Expected)*std::min(1.f,Dt*16.f);
        Lift=P.DiveTarget.Z;
        // Estimate the fore-aft depth independently of the lateral lunge.
        // The keeper's predicted plane can be half a metre ahead of the
        // actual pad when the last step is needed to cover a wide shot.
        // This only times the shoulders. No touch may be generated here.
        if(Start)Depth=.35f;
        const float Along=Flight.X*C+Flight.Y*Z;
        if(!Touched && Until<.145f && Along< -3.f){
            const auto Relative=At-P.Pos;
            const float DepthStart=Relative.X*C+Relative.Y*Z;
            const float Ahead=Along-(P.Vel.X*C+P.Vel.Y*Z);
            const float Outward=S*(Flight.Y*C-Flight.X*Z)-Speed;
            const float Y=S*(Relative.Y*C-Relative.X*Z);
            const float Radius=1.27f*(.88f+.0048f*P.Profile.GKReach);
            for(int Frame=1;Frame<=12;++Frame){
                const float T=Frame*YSim::SimFixedDt;
                const float Distance=DepthStart+Ahead*T;
                if(Distance<-.16f)break;
                if(Distance>.54f || std::fabs(Y+Outward*T)>Radius+.004f)continue;
                Depth+=(std::max(-.14f,Distance)-Depth)*Ease((.145f-Until)/.096f);
                break;
            }
        }else if(Touched)Depth=D.X*C+D.Y*Z;
        if(Start){
            const float Scale=std::clamp(P.Profile.HeightM/1.80f,.86f,1.16f);
            const float H=Lift/Scale;
            Form=Next>.57f*Scale?(H<1.04f?EForm::StretchLow:EForm::StretchHigh):
                H<.39f?EForm::Low:H<.87f?EForm::Bounce:H<1.68f?EForm::Reflex:EForm::Above;
        }
    }
};
