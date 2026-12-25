#pragma once
#include "SimCore/SimMatchCore.h"
#include <algorithm>
#include <cmath>

// A first touch is a visible response to a possession awarded by SimCore.
// A predicted arrival may open the body, never lay claim to a ball.
struct FPlayerFirstTouch
{
    using Point=YSim::Vec3;
    enum class EPart {None,Inside,Through,Sole,Thigh,Chest,Turn,Intercept};
    EPart Part=EPart::None;
    bool Left=false,Active=false,Marker=false,Primed=false,Valid=false,Owned=false;
    float Age=0.f,Weight=0.f,Lead=.24f,Height=0.f;
    float Impact=0.f;
    Point LastVelocity,Incoming,Relative,Intercept;
    static float Unit(float Value){return std::clamp(Value,0.f,1.f);}
    static float Ease(float V){V=Unit(V);return V*V*(3.f-2.f*V);}
    static bool ContactLeg(EPart Site){
        return Site==EPart::Inside || Site==EPart::Through || Site==EPart::Intercept || Site==EPart::Sole;
    }
    static EPart Choose(float Z,float Side,float Speed,float Vertical,float D,bool Opponent){
        if(Z>1.108f)return std::fabs(Side)>.235f?EPart::Turn:EPart::Chest;
        if(Z>.525f)return EPart::Thigh;
        if(Opponent && D>.40f)return EPart::Intercept;
        if(Vertical< -2.6f && Z>.115f)return EPart::Sole;
        return Speed>11.1f && D>.54f?EPart::Through:EPart::Inside;
    }
    static float AtHeight(float Z,float V,float Time){
        return std::max(YSim::BallRadius,Z+Time*(V-4.905f*Time));
    }
    static float SideAt(const Point& Delta,float Face){
        return Delta.Y*std::cos(Face)-Delta.X*std::sin(Face);
    }
    // A receiving foot yields during contact, then gets out of the ball's path.
    float FrameDelta()const{
        return Active?Age*(48.f+18.f*Impact):-std::min(.225f,Lead)*60.f;
    }
    float Grip()const{
        if(Active)return 1.f-Ease((Age-.012f)/.113f);
        // At pace, the receiving foot must already be close to its reach plane
        // one frame before impact. Avoid a final 20 cm snap to an awarded ball.
        const bool Reach=Part==EPart::Through || Part==EPart::Intercept ||
            (Part==EPart::Thigh && Relative.Len2D()>.50f);
        const float Blend=Reach?Unit(Weight*1.08f):.9f*Weight;
        return Blend*Ease((.186f-Lead)/.160f);
    }
    float Step()const{
        return Active?1.f-Ease((Age-.065f)/.174f):Ease((.232f-Lead)/.224f)*Weight;
    }
    void Cancel(){
        Primed=Active=Marker=false;Age=Weight=0.f;Lead=.24f;Part=EPart::None;
    }
    void Observe(const YSim::FSimMatchWorld& W,const YSim::FSimPlayer& P,float Dt){
        const auto& B=W.Ball;
        const bool Previous=Owned,WasValid=Valid;
        const Point Prior=LastVelocity;
        LastVelocity=B.Vel;Marker=false;
        Owned=B.OwnerIdx==P.Index;
        const bool Live=P.Index>=0 && P.Index<22 && P.Team>=0 && P.Team<2 && W.Phase==YSim::EMatchPhase::LivePlay && !P.bSentOff && !P.Profile.bIsGK &&
            Dt>=0.f && Dt<=.135f && P.AirLeapTimer<=0.f && !P.WindTicks && P.SkillTimer<=0.f &&
            P.AnimState!=YSim::EActionAnim::SlideTackle && P.AnimState!=YSim::EActionAnim::KickPass &&
            P.AnimState!=YSim::EActionAnim::KickShoot && P.Pos.Z<.09f;
        Valid=Live;
        if(!Live || (B.OwnerIdx>=0 && !Owned)){
            Cancel();return;
        }
        if(Owned && !Previous && P.SettleTime>0.f && B.LastTouchPlayerIdx==P.Index){
            const Point D=B.Pos-P.Pos;
            if(D.Len2D()>1.21f || D.Z>1.5f){Cancel();return;}
            const Point V=WasValid?Prior:B.Vel;
            float Side=SideAt(D,P.FacingYawRad);
            const bool Contest=P.TackleCooldown>.45f || (Primed && Part==EPart::Intercept);
            const auto Wanted=Choose(D.Z,Side,(V-P.Vel).Len2D(),V.Z,D.Len2D(),Contest);
            // A difference of a few centimetres in the final display tick must not
            // swap a loaded leg or restart a near-identical first-touch clip.
            const auto Inside=[](EPart K){return K==EPart::Inside || K==EPart::Through;};
            if(!Primed || !Inside(Wanted) || !Inside(Part))Part=Wanted;
            if(!Primed || std::fabs(Side)>.46f)
                Left=std::fabs(Side)>.075f?Side<0.f:P.Profile.LeftFoot;
            Active=Marker=true;Age=0.f;Weight=1.f;Lead=0.f;Primed=false;
            Impact=Unit((V-P.Vel).Len()*.054f);Incoming=V;
            Height=D.Z;Relative=D;Intercept=B.Pos;
            return;
        }
        if(Active && Owned){
            Age+=Dt;
            Weight=1.f-Ease((Age-.102f)/.145f);
            if(Age>.248f || P.NextTap>.046f || P.BraceTime>.085f)Cancel();
            return;
        }
        if(Active || Owned || B.FreeKickGraceTimer>.14f || B.LastTouchPlayerIdx==P.Index){
            Cancel();return;
        }
        const Point D=B.Pos-P.Pos;
        const Point V=B.Vel-P.Vel;
        const float Square=Point::Dot2D(D,D);
        if(Square>37.f || Square<.024f){Cancel();return;}
        const float V2=Point::Dot2D(V,V),Along=-Point::Dot2D(D,V);
        if(V2<2.25f || V2>596.f || Along<.015f){Cancel();return;}
        const float Closest=Along/V2;
        const float Lateral=std::max(0.f,Square-Along*Closest);
        const auto& Team=W.GetTacticalState().Team[P.Team];
        const bool OwnSide=B.LastTouchTeam==P.Team;
        const bool Read=OwnSide && (Team.Receiver==P.Index || Team.Chaser==P.Index);
        const bool Secondary=OwnSide && !Read && Team.Receiver>=0 && V2>36.f;
        const bool Opposing=B.LastTouchTeam>=0 && B.LastTouchTeam!=P.Team;
        // Bystanders can turn towards the pass. Only the nearest reachable track
        // raises the foot fully. Do not take a step towards an untouchable rocket.
        const float Span=Read?.87f:Opposing && V2>64.f?.705f:.77f;
        if(Lateral>Span*Span){Cancel();return;}
        // Intersect the velocity ray with a reachable disc, not the player origin.
        const float ToLine=std::sqrt(std::max(.0f,Span*Span-Lateral)/V2);
        const float Time=std::max(0.f,Closest-ToLine);
        if(Time>.248f || P.TouchCooldown>Time+.08f || B.Vel.Len2D()>21.5f){Cancel();return;}
        const float Landing=AtHeight(B.Pos.Z,B.Vel.Z,Time)-P.Pos.Z;
        if(Landing>1.48f || (Landing>1.26f && B.Vel.Z>1.f)){Cancel();return;}
        const float Distant=std::min(Closest,Time+(Landing>.49f?.029f:.014f));
        const Point Aim=D+V*Distant;
        const float Forecast=AtHeight(B.Pos.Z,B.Vel.Z,Distant)-P.Pos.Z;
        const float Side=SideAt(Aim,P.FacingYawRad);
        const float Facing=D.X*std::cos(P.FacingYawRad)+D.Y*std::sin(P.FacingYawRad);
        if(Facing<-.26f && !Read){Cancel();return;}
        const bool Foe=Opposing;
        const float Ref=std::sqrt(V2);
        const EPart Predicted=Choose(Forecast,Side,Ref,B.Vel.Z-Distant*9.81f,Aim.Len2D(),Foe);
        if(!Primed || Time>.105f || (ContactLeg(Part)!=ContactLeg(Predicted)))
            Part=Predicted;
        if(!Primed || Time>.084f)Left=std::fabs(Side)>.084f?Side<0.f:P.Profile.LeftFoot;
        Primed=true;
        Lead=Time;
        const float Fringe=Ease((Lateral-.15f)/.30f);
        const float Commit=Secondary && Lateral>.135f?.58f:(Read?.97f:.91f-.29f*Fringe);
        Weight=Ease((.248f-Lead)/.206f)*Commit;
        // Keep selection and contact location separate. Fast deliveries strike
        // the extended instep near the outside of the reachable disc. The old
        // extra 14 ms lead put the trap up to 30 cm behind an interception.
        if(Part==EPart::Through || Part==EPart::Intercept){
            const float Radius=std::clamp(.62f+.012f*Ref,.70f,.83f);
            const float ReachTime=std::max(0.f,Closest-
                std::sqrt(std::max(0.f,Radius*Radius-Lateral)/V2));
            const Point Early=B.Pos+B.Vel*ReachTime;
            Intercept=Point(Early.X,Early.Y,AtHeight(B.Pos.Z,B.Vel.Z,ReachTime));
        }else Intercept=P.Pos+P.Vel*Distant+Point(Aim.X,Aim.Y,Forecast);
        Height=Forecast;Relative={Aim.X,Aim.Y,Forecast};Incoming=B.Vel;
        if(Part==EPart::Thigh){
            // A runner reaches a dropping ball in front of the hip, well before
            // the closest approach to the trunk. Extrapolate in the runner's
            // frame so the leg travels with the body until the actual touch.
            const float Closing=std::max(0.f,-Point::Dot2D(P.Vel,V)/Ref);
            const float Radius=std::clamp(.355f+.068f*Closing,.355f,.72f);
            const float ReachTime=std::max(0.f,Closest-
                std::sqrt(std::max(0.f,Radius*Radius-Lateral)/V2));
            const float Drop=AtHeight(B.Pos.Z,B.Vel.Z,ReachTime);
            const float Shift=Ease((Closing-.6f)/2.f)*Ease((1.15f-Drop)/.12f);
            const Point Knee=D+V*ReachTime;
            const Point RelativeKnee(Knee.X,Knee.Y,Drop-P.Pos.Z);
            Intercept=Intercept+(P.Pos+RelativeKnee-Intercept)*Shift;
            Relative=Relative+(RelativeKnee-Relative)*Shift;
            Height=Relative.Z;
        }
        Impact=Unit(Ref*.054f);
    }
};
