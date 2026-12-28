#pragma once
#include "PlayerContactFrame.h"

// A defending line shares a delivery and a clock, not an animation phase.
// The match decides which feet leave the ground and whether the shot is blocked.
// Read the deflection journal without consuming events or altering the referee.
namespace PlayerContact
{
struct WallResponse
{
    enum class Action { None, Set, Jump, Low, Protect, Scatter };
    Action Base=Action::None;
    float Frame=0,Guard=0,GuardFrame=0,Recoil=0,RecoilFrame=0,Hush=0;
    int Slot=-1,Hit=-1;
    bool Mirror=false;
    float Ready=0,Flight=0,Since=0,Until=0,Incoming=0;
    bool Released=false,Low=false,Near=false;
    uint64_t Cursor=0;
    uint32_t Step=0;
    bool Active() const{return Base!=Action::None;}
    static int Lane(const World& W,const Player& P)
    {
        V Centre{};
        int N=0;
        for(const auto& A:W.Players)if(A.InRestartWall && !A.Unavailable() && A.Team==P.Team){
            Centre+=A.Pos;++N;
        }
        if(!N)return -1;
        // Use one cross-line axis for every member, even at an oblique free kick.
        const auto To=Centre*(1.f/N)-W.SetPieceSpot;
        const auto Along=Right(To.Len2D()>.2f?To.Norm2D():Forward(P.FacingYawRad)*-1.f);
        int Index=0;
        for(const auto& A:W.Players)if(A.InRestartWall && !A.Unavailable() && A.Team==P.Team && A.Index!=P.Index){
            const float D=Dot(A.Pos-P.Pos,Along);
            if(D<-.001f || (std::abs(D)<=.001f && A.Index<P.Index))++Index;
        }
        return Index%4;
    }
    void Read(const World& W,const Player& P,float Dt)
    {
        const bool Lining=W.Phase==YSim::EMatchPhase::SetPiece && !W.Reacting() && !W.bIsPenaltyKick &&
            W.SetPieceType==YSim::ESetPieceType::FreeKick;
        const bool Going=W.Phase==YSim::EMatchPhase::LivePlay;
        if(P.Unavailable() || P.Profile.bIsGK || (!Lining && !Going) ||
           (Lining && (!P.InRestartWall || P.Team==W.SetPieceTeam))){
            *this={};return;
        }
        if(W.WorldStep()<Step || (Released && Lining))*this={};
        const float Delta=std::clamp(Dt,0.f,.12f);
        if(Slot<0){
            if(!P.InRestartWall || (!Lining && W.Ref.WallSteps<=0))return;
            Slot=Lane(W,P);Cursor=W.BallEventSerial();
            if(Slot<0)return;
        }
        Step=W.WorldStep();
        Recoil=Hush=Guard=0;
        if(Lining){
            if(P.Vel.Len2D()>1.3f)Slot=Lane(W,P);
            Mirror=(Slot&1)!=0;
            Ready+=Delta;
            Base=Action::Set;
            Frame=std::min(42.f,Ready*(55.f+2.5f*Slot))+
                std::sin(3.25f*Ready+Slot*1.66f)*Reach(.45f,.9f,Ready)*10.f;
            Guard=.82f;GuardFrame=std::min(92.f,Ready*46.f+Slot*2.f);
            Cursor=W.BallEventSerial();
            return;
        }
        if(!Released){
            Released=true;
            Mirror=(Slot&1)!=0;
            const auto Velo=Flat(W.Ball.Vel);
            const auto Gap=Flat(P.Pos-W.Ball.Pos);
            Incoming=std::clamp(Dot(Gap,Velo)/std::max(.01f,Dot(Velo,Velo)),0.f,.85f);
            Near=(Gap-Velo*Incoming).Len2D()<.56f;
            const float Z=W.Ball.Pos.Z+Incoming*(W.Ball.Vel.Z-4.905f*Incoming);
            Low=Z<.63f;
        }
        Flight+=Delta;Since+=Delta;
        const auto Head=W.BallEventSerial();
        if(Head<Cursor || W.CheckBallEventOverrun(Cursor))Cursor=Head;
        for(;Cursor<Head;){
            const auto* E=W.BallEventAt(++Cursor);
            if(!E || E->Kind!=YSim::EBallEventKind::BlockDeflect || E->Actor<0 || E->Actor>=Count ||
               W.WorldStep()<E->WorldStep || W.WorldStep()-E->WorldStep>12u || W.Ref.WallSteps<=0)continue;
            const auto& Contact=W.Players[E->Actor];
            if(!Contact.InRestartWall || Contact.Team!=P.Team || (P.Pos-E->Position).Len2D()>1.17f)continue;
            if(Hit==P.Index || (Hit>=0 && E->Actor!=P.Index))continue;
            Hit=E->Actor;
            Since=(W.WorldStep()-E->WorldStep)*YSim::SimFixedDt;
        }
        const bool Air=P.InRestartWall && P.WallFrame>=0;
        const bool JustLanded=Base==Action::Jump && !Air && Frame>=45.f;
        if(!P.InRestartWall && !JustLanded && (P.Vel.Len2D()>1.32f || Flight>.85f || Base==Action::Jump)){
            *this={};return;
        }
        if(Air || JustLanded){
            Base=Action::Jump;
            Frame=Air?float(P.WallFrame):Frame+60.f*Delta;
            // One physical WallJump underneath four different upper poses.
            // Use matching left/right protection to keep arms from scissoring.
            constexpr float Peaks[]={125.f,126.f,124.f,127.f};
            GuardFrame=std::clamp(Peaks[Slot]+(Frame-34.f)*.91f,89.f,154.f);
            Guard=.78f;
            if(!Air && (Frame>=65.f || P.Vel.Len2D()>1.32f)){*this={};return;}
        }else if(Near && Low){
            Base=Action::Low;
            Frame=std::clamp((Flight-Incoming)*51.f+16.f,0.f,36.f);
        }else if(Near){
            Base=Action::Set;
            Frame=std::clamp(36.f+(Flight-Incoming)*33.f,8.f,73.f);
            Guard=.77f;
            GuardFrame=std::clamp(87.f+Flight*32.f,75.f,105.f);
        }else if(!Low && (Slot==0 || Slot==3)){
            Base=Action::Protect;
            Frame=std::clamp((Flight-Incoming)*(52.f+Slot*2.f)+21.f,0.f,57.f);
        }else{
            // Do not turn and run before the ball has cleared the line.
            const float After=Flight-Incoming-.02f-.018f*Slot;
            Base=After<=0?Action::Set:Action::Scatter;
            Frame=After<=0?40.f:std::min(39.f,60.f*After);
        }
        if(Hit==P.Index){
            RecoilFrame=14.f+Since*60.f;
            Recoil=Reach(-.008f,.047f,Since)*(1.f-Reach(.27f,.57f,Since));
            if(Low)Recoil*=.38f;
        }else if(Hit>=0){
            // A neighbour flinches a few frames after a deflection. No hit pose.
            Hush=Reach(.039f,.122f,Since)*(1.f-Reach(.175f,.39f,Since));
        }
        if(Flight>1.35f)*this={};
    }
};
}
