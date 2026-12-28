#pragma once
#include "SimCore/SimMatchCore.h"
#include <algorithm>
#include <array>
#include <cmath>

// Presentation only. Distances in metres, time in seconds. Every performer reads
// the same pre-animation snapshot. No pointers to a player survive this call.
namespace PlayerContact
{
using V=YSim::Vec3;
using Player=YSim::FSimPlayer;
using World=YSim::FSimMatchWorld;
using Cause=YSim::Laws::Reason;
using Ruling=YSim::Laws::Call;
using Anim=YSim::EActionAnim;
using Strike=YSim::EStrikeTechnique;
inline bool VisiblePause(const World& W)
{
    return W.Phase==YSim::EMatchPhase::SetPiece && (W.Reacting() || W.RestartStage==YSim::ERestartStage::FadeOut);
}
constexpr int Count=22;

inline float Unit(float X){return std::clamp(X,0.f,1.f);}
inline float Smooth(float X){X=Unit(X);return X*X*(3.f-2.f*X);}
inline float Reach(float A,float B,float T){return Smooth((T-A)/(B-A));}
inline float Follow(float X,float Y,float Rise,float Drop,float Dt)
{
    return X+std::clamp(Y-X,-Drop*Dt,Rise*Dt);
}
inline V Flat(V X){X.Z=0.f;return X;}
inline V Forward(float Rad){return {std::cos(Rad),std::sin(Rad),0.f};}
inline V Right(V N){return {-N.Y,N.X,0.f};}
inline float Dot(V A,V B){return V::Dot2D(A,B);}
inline bool Valid(int I){return I>=0 && I<Count;}

enum class Shape : unsigned char { Free, Meet, Seal, Run, Cover, Chase, Air, Low };
enum class Role : unsigned char { None, Challenger, Receiver, Witness };
struct Wing
{
    int Rival=-1;
    Shape Kind=Shape::Free;
    V Normal{};
    float Distance=0,Front=0,Side=0,Close=0,Height=0,Width=0;
    float Guard=0,Press=0,Impact=0,Duration=0,Score=0,Weight=0;
    bool BallSide=false,High=false,Parallel=false;
};
struct Reaction
{
    Role Part=Role::None;
    Cause Why=Cause::None;
    int Peer=-1;
    uint32_t Step=0;
    float Age=0,Duration=0,Strength=0,Sign=1,Closing=0,Angle=0,Speed=0,Delay=0;
    bool Benefit=false,Serious=false,Reckless=false,Contact=false;
    V Start{},Axis{},Facing{},Velocity{},Spot{};
    Strike Approach=Strike::Auto;
    bool Involved() const {return Part==Role::Challenger || Part==Role::Receiver;}
    bool Stopped() const {return Involved() && !Benefit;}
    bool Hit() const {return Part==Role::Receiver && Contact;}
    float Envelope(float At,float Peak,float Hold,float End) const
    {
        return Reach(At,Peak,Age-Delay)*(1.f-Reach(Hold,End,Age-Delay));
    }
    float Blink() const
    {
        if(!Hit())return 0;
        return Envelope(-.008f,.045f,.09f,.41f)*Strength;
    }
};
struct View
{
    Wing Sides[2]{};
    Reaction Event;
    // Deflection is bounded and only available after the whistle. Live control,
    // contact guides, possession and all referee decisions remain in the simulation.
    V Deflection{};
    float Crowd() const {return std::min(Sides[0].Guard,Sides[1].Guard);}
    float Guard() const {return std::max(Sides[0].Guard,Sides[1].Guard);}
    // Turning the pelvis sharply towards the ball as a marker drops below
    // sprint pace used to send the next cross-step through the other runner.
    float RunningLane() const
    {
        float Close=0.f;
        for(const Wing& S:Sides)if(S.Parallel)Close=std::max(Close,S.Guard);
        return Reach(.035f,.48f,Close);
    }
    bool InUse() const {return Guard()>.001f || Event.Part!=Role::None;}
};
inline bool IsFoul(Cause C)
{
    switch(C){
        case Cause::Trip:case Cause::Slide:case Cause::Charge:case Cause::Late:
        case Cause::KeeperChallenge:case Cause::HighKick:case Cause::DangerousPlay:return true;
        default:return false;
    }
}
inline float Balance(const Player& P)
{
    return std::clamp((.52f+.0022f*P.Profile.Strength+.0031f*P.Profile.Balance+.001f*P.Stamina)
        *std::sqrt(std::clamp(P.Profile.WeightKg,40.f,145.f)/75.f),.52f,1.58f);
}
inline float Width(const Player& P)
{
    return std::clamp( .205f+.082f*(P.Profile.HeightM-1.8f)+.00076f*(P.Profile.WeightKg-75.f),
        .165f,.252f);
}
struct Snapshot
{
    bool Present=false;
    int Profile=-1,Stat=-1;
    V Pos{},Velocity{};
    unsigned Impacts=0;
    Strike Approach=Strike::Auto;
    float Bearing=0.f;
    bool Same(const Player& P)const
    {return Present && P.Profile.Id==Profile && P.StatIdx==Stat;}
};

struct Director
{
    std::array<View,Count> Frame{};
    std::array<Snapshot,Count> Previous{};
    size_t Journal=0;
    uint32_t LastStep=0;
    int Restart=-1,Half=0;
    bool Started=false;

    void Clear(){*this=Director{};}

    // Both members use the same name of the offence and first decision. The
    // subsequent card, recall or delayed free kick must never replay the impact.
    void Signal(const World& W,const YSim::Laws::Decision& D)
    {
        const auto& F=D.F;
        if((D.Outcome!=Ruling::Stop && D.Outcome!=Ruling::Advantage) || !IsFoul(F.Why) ||
           !Valid(F.Offender) || !Valid(F.Victim) || F.Offender==F.Victim ||
           (D.Period>0 && D.Period!=W.Half) || W.WorldStep()-F.Step>12u)return;
        const auto& A=W.Players[F.Offender]; const auto& B=W.Players[F.Victim];
        if(A.Team==B.Team || (A.Unavailable() && !W.ShowingDismissal(F.Offender)) || B.Unavailable())return;
        const auto& Existing=Frame[F.Offender].Event;
        if(Existing.Involved() && Existing.Step==F.Step && Existing.Peer==F.Victim)return;
        const bool Benefit=D.Outcome==Ruling::Advantage;
        const V Delta=Flat(B.Pos-A.Pos);
        if(Delta.Len2D()>3.6f)return;
        for(int I:{F.Offender,F.Victim}){
            auto& Old=Frame[I].Event;
            if(Old.Involved() && Valid(Old.Peer) && Frame[Old.Peer].Event.Peer==I)
                Frame[Old.Peer].Event={};
        }
        const V N=Delta.Len2D()>.035f?Delta.Norm2D():Forward(A.FacingYawRad);
        const V Bearing=Forward(B.FacingYawRad);
        float Side=Dot(N,Right(Bearing));
        if(std::abs(Side)<.06f)Side=Dot(A.Vel-B.Vel,Right(Bearing));
        if(std::abs(Side)<.06f)Side=A.Profile.LeftFoot?-1.f:1.f;
        const float Aggression=F.Serious?1.f:F.Reckless?.80f:.35f;
        const float Intensity=Unit(.25f+.3f*Aggression+.42f*Reach(.7f,9.8f,F.Closing)
            +.13f*(Balance(A)-Balance(B))+.05f*W.Water+.06f*W.LooseSnow);
        const float StartAge=YSim::SimFixedDt*float(W.WorldStep()-F.Step);
        for(int I:{F.Offender,F.Victim}){
            const auto& P=W.Players[I];
            const bool First=I==F.Offender;
            Reaction& R=Frame[I].Event;
            R={}; R.Step=F.Step; R.Age=StartAge; R.Peer=First?F.Victim:F.Offender;
            R.Part=First?Role::Challenger:Role::Receiver;
            R.Why=F.Why;R.Serious=F.Serious;R.Reckless=F.Reckless;
            R.Contact=F.Why!=Cause::DangerousPlay;R.Benefit=Benefit;
            R.Start=P.Pos; R.Spot=F.At; R.Facing=Forward(P.FacingYawRad);
            R.Axis=N; R.Angle=Dot(Bearing,N); R.Sign=Side>0.f?1.f:-1.f;
            R.Strength=Intensity; R.Closing=F.Closing;
            R.Velocity=Previous[I].Same(P)?Previous[I].Velocity:P.Vel;
            R.Speed=R.Velocity.Len2D();
            if(First && Previous[I].Same(P) && (F.Why==Cause::HighKick || F.Why==Cause::DangerousPlay)){
                const auto Technique=Previous[I].Approach;
                if(Technique==Strike::Bicycle || Technique==Strike::Scorpion){
                    R.Approach=Technique;
                    R.Facing=Forward(Previous[I].Bearing);
                }
            }
            R.Duration=Benefit?.58f+.37f*Intensity:2.92f;
        }
        // A single nearby player from each side can check the incident. Keep
        // the player on the ball, keepers and anyone already involved free.
        if(Benefit)return;
        for(int Team=0;Team<2;++Team){
            int Selected=-1;
            float Best=6.7f;
            for(int J=0;J<Count;++J){
                const auto& Q=W.Players[J];
                if(Q.Unavailable() || Q.Team!=Team || Q.Profile.bIsGK || J==W.Ball.OwnerIdx ||
                    Frame[J].Event.Involved())continue;
                const V Aim=Flat(F.At-Q.Pos);
                const float Length=Aim.Len2D();
                if(Length<.7f || Length>5.7f)continue;
                const float Cost=Length+1.25f*(1.f-Dot(Aim.Norm2D(),Forward(Q.FacingYawRad)));
                if(Cost<Best){Best=Cost;Selected=J;}
            }
            if(!Valid(Selected))continue;
            auto& R=Frame[Selected].Event;
            R={};R.Step=F.Step;R.Part=Role::Witness;R.Why=F.Why;R.Spot=F.At;R.Age=StartAge;
            R.Peer=F.Victim;R.Strength=Intensity;R.Delay=.13f+.051f*Best+(Team==A.Team?.146f:0.f);
            R.Duration=R.Delay+1.31f; R.Sign=Team==B.Team?1.f:-1.f;
        }
    }
    // Work out both sides of a pair together. A near miss can induce a guard,
    // but only a new change of the simulation's BodyContacts can carry impulse.
    void Compare(const World& W,int I,int J,const std::array<V,Count>& Facing,
                 std::array<std::array<Wing,2>,Count>& Best)const
    {
        const auto& A=W.Players[I];const auto& B=W.Players[J];
        if(A.Team==B.Team || A.Unavailable() || B.Unavailable() || std::fabs(B.Pos.Z-A.Pos.Z)>.7f)return;
        const V D=Flat(B.Pos-A.Pos);
        const float Sq=Dot(D,D);
        if(Sq>2.9f*2.9f || Sq<.0001f)return;
        const V Rel=Flat(A.Vel-B.Vel);
        const float Len=std::sqrt(Sq);
        const V N=D*(1.f/Len);
        const float Closing=Dot(Rel,N);
        const float Time=std::clamp(Dot(D,Rel)/std::max(.002f,Dot(Rel,Rel)),0.f,.20f);
        const float Near=(D-Rel*Time).Len2D();
        const bool Low=A.AnimState==Anim::SlideTackle || B.AnimState==Anim::SlideTackle;
        const bool Air=A.AirLeapTimer>0 || B.AirLeapTimer>0 || std::max(A.Pos.Z,B.Pos.Z)>.12f;
        const float Contact=Low?1.08f:.58f;
        const float Window=1.f-Reach(.01f,.20f,std::max(0.f,Len-Contact)/std::max(.25f,Closing));
        const float Meet=(1.f-Reach(Contact+.01f,Contact+.20f,Near))*Reach(.45f,1.47f,Closing)*Window;
        const bool FaceToFace=Dot(Facing[I],Facing[J])<-.31f &&
            Dot(Facing[I],N)>.45f && Dot(Facing[J],N)<-.45f;
        const float EndReach=FaceToFace?.576f:.34f;
        const float Close=1.f-Reach(Contact+.035f,Contact+EndReach,Len);
        const float Guard=std::max(Meet,Close);
        if(Guard<=.0001f)return;
        const auto Struck=[&](int K,const Player& P,V To){
            const auto& Old=Previous[K];
            return Old.Same(P) && P.BodyContacts>Old.Impacts && P.BraceTime>0 &&
                P.ShoulderSide*Dot(Right(Forward(P.FacingYawRad)),To)>.04f && Len<.735f;
        };
        const bool HitA=Struck(I,A,N),HitB=Struck(J,B,N*(-1.f));
        const float Energy=std::max(HitA?A.ImpactLoad:0.f,HitB?B.ImpactLoad:0.f);
        const float Align=Dot(Facing[I],Facing[J]);
        const bool Running=Align>.4f && (A.Vel+B.Vel).Len2D()>6.5f;
        const int Owner=W.Ball.OwnerIdx;
        for(int K:{I,J}){
            const int Other=K==I?J:I;
            const auto& P=W.Players[K];const auto& Q=W.Players[Other];
            const V Direction=K==I?N:N*(-1.f);
            const float Across=Dot(Right(Facing[K]),Direction);
            const float Ahead=Dot(Facing[K],Direction);
            const float Lateral=Reach(.18f,.80f,std::abs(Across));
            // Moving apart unloads the shoulder first. Keep some protection
            // over the ribs while the other elbow is still within reach.
            const float Squeeze=(1.f-Reach(.61f,.736f,Len))*
                (1.f-Reach(.016f,.068f,-Closing)*Reach(.59f,.636f,Len));
            const float Impulse=Energy>0.f?std::clamp(Energy*Balance(Q)/Balance(P),.12f,1.f):0.f;
            const Shape Kind=Low?Shape::Low:Air?Shape::Air:Owner==K?Shape::Cover:
                Owner==Other?Shape::Chase:Running?Shape::Run:Align<-.33f?Shape::Meet:Shape::Seal;
            const float Holding=Kind==Shape::Seal || Kind==Shape::Cover || Kind==Shape::Chase?.76f:.53f;
            const float Pressure=std::max(std::max(Meet*.59f,Squeeze*Holding),Impulse);
            for(int S=0;S<2;++S){
                // The arm across the chest is available to a second marker.
                // A square collision asks for both elbows until that happens.
                const float Channel=Across*(S?1.f:-1.f);
                const float Access=Reach(-.49f,-.055f,Channel);
                if(Access<=0.f)continue;
                const auto& Old=Frame[K].Sides[S];
                const float Priority=Access*(Guard*(.56f+.44f*Lateral)+Impulse*.47f+.24f*Squeeze)*
                    (Old.Rival==Other?1.15f:1.f);
                auto& Candidate=Best[K][S];
                if(Priority<=Candidate.Score)continue;
                Candidate.Rival=Other;
                const float Returning=Reach(.59f,.756f,Len)*Reach(.008f,.08f,-Closing);
                // A separating pair unloads the shoulder before the forearms
                // and knees have passed. Keep the guard without a second hit.
                const float Release=FaceToFace?.06f:Running?.28f:.80f;
                Candidate.Guard=Guard*Access*(1.f-Release*Returning);
                Candidate.Press=Pressure*Access;
                Candidate.Impact=Impulse*Access;
                Candidate.Normal=Direction;
                Candidate.Front=Ahead; Candidate.Side=Across;
                Candidate.Close=Closing; Candidate.Distance=Len;
                Candidate.Height=(P.Profile.HeightM+P.Pos.Z)-(Q.Profile.HeightM+Q.Pos.Z);
                Candidate.Width=Width(Q)-Width(P);
                Candidate.Score=Priority;
                Candidate.Weight=Balance(Q)/(Balance(P)+Balance(Q));
                Candidate.BallSide=Owner==K;
                Candidate.Parallel=!Low && !Air && (Running ||
                    (Dot(P.Vel,Q.Vel)>3.2f && P.Vel.Len2D()>1.5f && Q.Vel.Len2D()>1.5f));
                // Assign distinct forearm levels, including equal-height players.
                Candidate.High=std::abs(Candidate.Height)>.035f?Candidate.Height>0:
                    Owner==K || (Owner!=Other && K<Other);
                Candidate.Kind=Kind;
            }
        }
    }

    void Update(const World& W,float Dt,const std::array<float,Count>* VisualFacing=nullptr)
    {
        const bool Live=W.Phase==YSim::EMatchPhase::LivePlay && W.RestartStage==YSim::ERestartStage::None;
        const bool Stopped=VisiblePause(W);
        const uint32_t Now=W.WorldStep();
        const size_t End=W.Ref.Log.size();
        if(!Started || Now<LastStep || Restart!=W.RestartSerial || W.Half!=Half ||
           Journal>End || !std::isfinite(Dt) || Dt<0 || Dt>.28f || Now-LastStep>18){
            Clear();Started=true;
            Journal=End;
            // A newly attached camera may see the current whistle, never old calls.
            while(Journal && Now-W.Ref.Log[Journal-1].AtStep<=4u)--Journal;
            Restart=W.RestartSerial;Half=W.Half;Dt=std::isfinite(Dt)?std::clamp(Dt,0.f,.05f):0.f;
        }
        LastStep=Now;
        if(!Live && !Stopped){Frame={};Previous={};Journal=End;return;}
        std::array<V,Count> Facing;
        std::array<bool,Count> Discontinuity{};
        for(int I=0;I<Count;++I){
            auto& F=Frame[I];const auto& P=W.Players[I];
            Facing[I]=Forward(VisualFacing?(*VisualFacing)[I]:P.FacingYawRad);
            auto& Old=Previous[I];
            if((P.Unavailable() && !W.ShowingDismissal(I)) || (Old.Present && (!Old.Same(P) ||
                (Old.Pos-P.Pos).Len2D()>std::max(1.35f,Dt*16.f)))){
                Discontinuity[I]=true; F={};Old={};
            }
        }
        for(auto& F:Frame){
            auto& R=F.Event;
            if(R.Part==Role::None)continue;
            R.Age+=Dt;
            if((R.Age>R.Duration && !R.Stopped()) || !Valid(R.Peer) || Discontinuity[R.Peer] ||
                (!R.Benefit && !Stopped) || (R.Benefit && !Live))R={};
        }
        for(;Journal<End;++Journal){
            const auto& D=W.Ref.Log[Journal];
            if((Live && D.Outcome==Ruling::Advantage) || (Stopped && D.Outcome==Ruling::Stop))Signal(W,D);
        }
        std::array<std::array<Wing,2>,Count> Best{};
        if(Live)for(int I=0;I<Count;++I)
            for(int J=I+1;J<Count;++J)Compare(W,I,J,Facing,Best);
        for(int I=0;I<Count;++I){
            auto& F=Frame[I];const auto& P=W.Players[I];
            for(int S=0;S<2;++S){
                auto& Old=F.Sides[S];auto& New=Best[I][S];
                if(Valid(Old.Rival) && Discontinuity[Old.Rival])Old={};
                if(New.Rival!=Old.Rival && Old.Guard>.09f && New.Impact<=0.f){
                    // Release before changing target. Prevent the wrist sweeping
                    // across an approaching body when two players cross lanes.
                    Old.Guard=std::max(0.f,Old.Guard-12.f*Dt);
                    Old.Press=std::max(0.f,Old.Press-12.f*Dt);
                    Old.Impact=std::max(0.f,Old.Impact-6.f*Dt);
                    continue;
                }
                if(!Valid(New.Rival)){Old={};continue;}
                const bool Same=Old.Rival==New.Rival;
                New.Guard=Follow(Same?Old.Guard:0.f,New.Guard,15.f,10.f,Dt);
                New.Press=Follow(Same?Old.Press:0.f,New.Press,13.f,9.f,Dt);
                New.Impact=std::max(New.Impact,Same?Old.Impact-4.9f*Dt:0.f);
                New.Duration=Same?Old.Duration+Dt:0.f;
                Old=New;
            }
            const Strike Wind=P.WindTicks>0?P.PendingStrike.Style:Strike::Auto;
            Previous[I]={!P.Unavailable(),P.Profile.Id,P.StatIdx,P.Pos,P.Vel,P.BodyContacts,Wind,
                VisualFacing?(*VisualFacing)[I]:P.FacingYawRad};
        }
    }
};
}
