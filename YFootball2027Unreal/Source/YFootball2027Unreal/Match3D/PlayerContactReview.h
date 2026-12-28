#pragma once
// Deterministic, editor-only inputs for the normal live actor path. The six
// contact courses use the production contact solver. The law examples feed
// labelled decisions, not AI output, and never enter a saved match.
#include "PlayerContactFrame.h"
struct FContactCourse
{
    using World=YSim::FSimMatchWorld;
    using V=YSim::Vec3;
    using Cause=YSim::Laws::Reason;
    using Anim=YSim::EActionAnim;
    static constexpr int Mark=33,Count=22;
    static int Length(int G){return G<6?101:(G==7 || G==9 || G==10 || G==11 || G==17 || G==18?177:121);}
    static int Player(int K){constexpr int Ids[]={7,14,15,9,18,0};return Ids[K];}
    static int Victim(int G){return G==12?0:7;}
    static Cause Reason(int G){
        switch(G){
            case 6:case 19:case 20:return Cause::Trip;
            case 7:case 13:case 14:case 17:return Cause::Slide;
            case 8:case 15:case 16:return Cause::Charge;
            case 9:case 21:return Cause::Late;
            case 10:return Cause::HighKick;
            case 11:case 18:return Cause::DangerousPlay;
            case 12:return Cause::KeeperChallenge;
            default:return Cause::None;
        }
    }
    static void Load(World& W,int G)
    {
        W.Phase=YSim::EMatchPhase::LivePlay;W.MatchMinutes=33.f;
        W.Ball.LastTouchTeam=0;W.Ball.OwnerIdx=Victim(G); W.Ball.LastTouchPlayerIdx=Victim(G);
        W.Water=G==1?.91f:G==7?.57f:0.f;
        W.LooseSnow=G==4?.7f:0.f;
        for(int I=0;I<22;++I){
            auto& P=W.Players[I];
            P.Index=I;P.Team=I/11;P.Slot=I%11;P.Profile.Id=I+1;P.bSentOff=true;
        }
        auto Set=[&](int K,V Spot,V Speed,float Angle,float H,float KG,float Balance){
            auto& P=W.Players[Player(K)];
            P.bSentOff=false;P.Profile.HeightM=H;P.Profile.WeightKg=KG;
            P.Profile.bIsGK=K==5;P.Stamina=K==2?66:92;
            P.Profile.LeftFoot=(K%2==0)!=(G%2==0);P.Profile.Balance=Balance;
            P.Profile.Strength=K==2?91:74;
            P.Vel=Speed;P.Pos=Spot-Speed*(Mark/60.f);
            P.FacingYawRad=Angle;P.AnimState=Speed.Len2D()>5.7f?Anim::Sprint:Anim::Jog;
            P.NextTap=.35f;
        };
        constexpr float Pi=3.14159265f;
        if(G<2){
            const float M=G?-1.f:1.f;
            Set(0,{0,0,0},{4.7f,0,0},0,G?1.97f:1.69f,G?91:64,70);
            Set(1,{.04f,M*.576f,0},{4.6f,-1.86f*M,0},0,1.83f,80,82);
            Set(2,{-.11f,-.876f*M,0},{4.88f,2.02f*M,0},0,G?1.69f:1.93f,G?63:88,83);
            Set(3,{1.45f,-1.24f*M,0},{3.f,-1.08f*M,0},-.3f*M,1.75f,69,74);
        }else if(G==2){
            W.Ball.OwnerIdx=-1;W.Ball.LastTouchPlayerIdx=13;
            Set(0,{-.281f,-.048f,0},{4.41f,.21f,0},.02f,1.83f,78,74);
            Set(1,{.281f,.048f,0},{-4.69f,-.21f,0},Pi,1.84f,84,82);
        }else if(G==3){
            Set(0,{0,0,0},{.57f,.03f,0},0,1.92f,86,81);
            Set(1,{-.524f,.222f,0},{2.72f,-.67f,0},-.21f,1.68f,64,72);
        }else if(G==4){
            Set(0,{0,0,0},{6.9f,.86f,0},.06f,1.74f,66,63);
            Set(1,{-.128f,.554f,0},{7.47f,-1.84f,0},-.22f,1.92f,88,81);
        }else if(G==5){
            W.Ball.OwnerIdx=-1;W.Ball.LastTouchPlayerIdx=12;
            Set(0,{-.082f,-.285f,0},{1.63f,.57f,0},0,1.88f,80,83);
            Set(1,{.082f,.285f,0},{-1.71f,-.56f,0},Pi,1.77f,70,81);
            Set(2,{.55f,1.18f,0},{-1.4f,.09f,0},Pi,1.81f,79,75);
        }else{
            const bool High=G==10 || G==11 || G==18;
            const bool Across=G==6 || G==7 || G==13 || G==14 || G==17;
            const bool Hold=G==12;
            if(Hold){
                Set(5,{0,0,0},{0,0,0},0,1.96f,88,82);
                W.Players[0].HoldTime=.8f;
            }else{
                Set(0,{0,0,0},High?V{G==10?-.48f:1.07f,0,0}:V{G==9?3.64f:4.31f,0,0},High && G==10?Pi:0,
                    G==15?1.97f:G==16?1.69f:G==17?1.98f:1.77f,G==15 || G==17?93:72,71);
            }
            if(High){
                Set(1,{G==10?.47f:G==11?.91f:.58f,G==11?-.228f:.22f,0},{-.52f,0,0},0,1.82f,77,78);
                W.Ball.OwnerIdx=-1;W.Ball.LastTouchPlayerIdx=18;
            }else if(G==19 || G==21){
                Set(1,{G==19?.89f:.58f,.038f,0},{G==19?-2.1f:-5.95f,-.11f,0},Pi,1.84f,80,78);
            }else if(G==20){
                Set(1,{-.99f,-.25f,0},{4.62f,.95f,0},.28f,1.79f,72,68);
            }else if(G==15){
                Set(1,{-.38f,-.46f,0},{5.26f,2.96f,0},.42f,1.65f,58,71);
            }else if(G==16){
                Set(1,{-.508f,.292f,0},{6.62f,-1.41f,0},-.22f,1.97f,93,81);
            }else if(Across){
                const float Side=(G==14 || G==17)?1.f:-1.f;
                Set(1,{.02f,Side*(G==6?.78f:1.12f),0},{.12f,-Side*(G==6?3.72f:6.28f),0},
                    -Side*Pi*.5f,G==17?1.65f:1.88f,G==17?58:81,77);
            }else if(Hold)Set(1,{.58f,.064f,0},{-4.26f,-.11f,0},Pi,1.80f,74,68);
            else Set(1,{-.53f,.22f,0},{8.63f,-.39f,0},0,1.86f,86,78);
            Set(3,{1.7f,-1.69f,0},{.26f,.15f,0},2.47f,1.72f,68,71);
            Set(4,{-2.12f,1.25f,0},{.72f,-.28f,0},-.63f,1.82f,76,74);
            W.Ref.Crew[0].Pos={1.55f,4.3f,0};
        }
    }
    static void Decision(World& W,int G)
    {
        const bool Benefit=G==13 || G==14;
        auto& A=W.Players[14];auto& B=W.Players[Victim(G)];
        YSim::Laws::Incident F{Reason(G),14,B.Index,B.Pos};
        F.Closing=G==9?11.2f:G==8?4.5f:G==6 || G==15 || G==16?3.74f:7.8f;
        F.Serious=G==9;F.Reckless=G<19 && G!=6 && G!=8 && G!=11 && G!=15 && G!=16 && G!=18;
        W.Ref.Log.push_back({F,Benefit?YSim::Laws::Call::Advantage:YSim::Laws::Call::Stop});
        if(Benefit){
            A.AnimState=Anim::SlideTackle;A.AnimTimer=.46f;
            B.BraceTime=.38f;B.ImpactLoad=.72f;A.Vel=A.Vel*.36f;
        }else{
            W.Phase=YSim::EMatchPhase::SetPiece;W.RestartStage=YSim::ERestartStage::Reaction;
            W.SetPieceType=YSim::ESetPieceType::FreeKick;W.Ball.OwnerIdx=-1;
            for(auto& P:W.Players){
                P.AnimState=Anim::Idle;P.HoldTime=P.AnimTimer=P.StunTimer=P.SkillTimer=0;
                P.WindTicks=P.StrikeType=0;P.PendingStrike={};
            }
        }
    }
    static void Step(World& W,int G,int T)
    {
        const float Dt=1.f/60.f;
        const float Age=(T-Mark)*Dt;
        auto& B=W.Players[Victim(G)];
        auto& A=W.Players[14];
        for(auto& P:W.Players){
            if(P.bSentOff)continue;
            P.BraceTime=std::max(0.f,P.BraceTime-Dt);
            P.StunTimer=std::max(0.f,P.StunTimer-Dt);
            if(T>0)P.Pos+=P.Vel*Dt;
            if(W.Reacting()){
                const float U=PlayerContact::Unit((Age-.05f*(P.Index%5))/.62f);
                P.Relaxed=U*(.48f+.12f*((P.Index*7)%5));
                P.Vel+=(PlayerContact::Forward(P.FacingYawRad)*.94f-P.Vel)*(1.f-std::exp(-5.2f*U*Dt));
                P.AnimState=P.Vel.Len2D()>.35f?Anim::Jog:Anim::Idle;
            }
        }
        if(G<=5 && T>0){
            W.ResolveContact(A,B);
            if(G<2)W.ResolveContact(B,W.Players[15]);
        }
        const bool High=G==10 || G==11 || G==18;
        const bool Hook=G==18;
        const auto Type=Hook?YSim::EStrikeTechnique::Scorpion:YSim::EStrikeTechnique::Bicycle;
        if(High && T>=Mark-28 && T<Mark){
            A.WindLength=28;A.WindTicks=Mark-T;A.StrikeType=3;
            A.PendingStrike.Style=Type;A.AnimState=Anim::KickShoot;A.AnimTimer=.31f-Age;
            A.ExitVelocity={Hook?17.f:-18.f,0,3.4f};
            A.ContactBall=A.Pos+V{Hook?.44f:-.44f,(A.Profile.LeftFoot?-1.f:1.f)*(Hook?.16f:-.16f),
                YSim::StrikePose(Type).HeightCm*.01f};
        }
        if(G>5 && T==Mark)Decision(W,G);
        if(G==14 && T==Mark+17){
            const auto F=W.Ref.Log.front().F;
            W.Ref.Log.push_back({F,YSim::Laws::Call::Recall});
            W.Ref.Log.push_back({F,YSim::Laws::Call::Booking});
            W.Phase=YSim::EMatchPhase::SetPiece;
            W.RestartStage=YSim::ERestartStage::Reaction;
            W.Ball.OwnerIdx=-1;
        }
        if((G==13 || G==14) && T>Mark){
            A.AnimTimer=std::max(0.f,A.AnimTimer-Dt);
            if(A.AnimTimer<=0 || W.Reacting())A.AnimState=Anim::Jog;
        }
        if(G==5){
            W.Ball.Pos={Age<0?-Age*8.5f:Age*8.8f,0,2.03f-1.61f*Age-4.905f*Age*Age};
            W.Ball.Vel={Age<0?-8.5f:8.8f,0,-1.61f-9.81f*Age};
            W.Ball.Pos.Z=std::max(.11f,W.Ball.Pos.Z);
            if(T>=Mark)W.Ball.LastTouchPlayerIdx=7;
            if(Age>=0.f && Age<.62f)for(auto* P:{&B,&A}){
                P->AnimState=Anim::Header;P->AirLeapDuration=.62f;
                P->AirLeapTimer=.62f-Age;P->AirLeapHeight=P==&B?.37f:.29f;
                P->Pos.Z=std::max(0.f,P->AirLeapHeight*std::sin(3.14159f*Age/.62f));
            }else if(Age>.61f){
                for(auto* P:{&B,&A}){P->AirLeapTimer=0;P->AnimState=Anim::Jog;P->Pos.Z=0;}
            }
        }else if(G==2)W.Ball.Pos={.1f,.58f+.45f*Age,.11f};
        else if(High){
            W.Ball.Pos=A.ContactBall;
            if(T<Mark-28)W.Ball.Pos=A.Pos+V{Hook?.44f:-.44f,0,YSim::StrikePose(Type).HeightCm*.01f};
            W.Ball.Pos.X+=(Hook?-4.f:4.f)*(-Age);
            W.Ball.Pos.Z=std::max(.11f,W.Ball.Pos.Z-Age*.76f-4.905f*Age*Age);
        }
        else if(!W.Reacting())W.Ball.Pos=B.Pos+V{G==12?.26f:.47f,G==3?-.23f:.02f,G==12?1.24f:.11f};
        else{
            const float U=std::max(0.f,Age);
            W.Ball.Pos={.47f+(G==9?9.4f:2.7f)*(1.f-std::exp(-1.51f*U)),.02f,
                G==12?std::max(.11f,1.24f-4.9f*U*U):.11f};
        }
    }
};
