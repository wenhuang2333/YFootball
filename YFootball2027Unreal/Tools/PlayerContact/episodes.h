#pragma once
// Editor / command-line replays only. Discover windows in ordinary 22-player
// fixtures. A complete simulator checkpoint retains the referee's log, queued
// tackles, ball contacts, tactical state and random generator for each replay.
#include <fstream>
#include <map>
#include <cassert>
#include <memory>
#include <array>
#include <cmath>
#include "Match3D/PlayerContactFrame.h"

namespace YContactEpisodes
{
#include "../MatchAI/Fixtures.h"
using World=YSim::FSimMatchWorld;
using Vector=YSim::Vec3;
using namespace PlayerContact;
constexpr int Lead=48;
constexpr int Frames=157;
constexpr int Gap=64;

enum class Kind{Whistle,Continue,Both,Collide,Cross,Header,Count};
struct Window
{
    int Source=0,Tick=0,Owner=-1,Other=-1,Third=-1;
    Kind Scene=Kind::Whistle;
    Cause Reason=Cause::None;
    unsigned Beat=0;
    Vector Pos{},Vel{},Peer{},Ball{},Axis{};
    float Range=0;
    bool Match(const World& W)const
    {
        const auto& A=W.Players[Owner];
        const auto& B=W.Players[Other];
        return Beat==W.WorldStep() && (Pos-A.Pos).Len()<.00001f && (Peer-B.Pos).Len()<.00001f &&
            (Vel-A.Vel).Len()<.00001f && (Ball-W.Ball.Pos).Len()<.00001f;
    }
};

struct Archive
{
    Squads Clubs;
    std::unique_ptr<World> Search,Past[2];
    int Ticks=0,Seed=0,Last=-Frames;
    int Distribution[int(Kind::Count)]{};
    std::array<unsigned,22> Impacts{};
    int ReasonUse[2][64]{};
    explicit Archive(const char* File,int Initial=0):Clubs(load(File)),Seed(Initial){}
    bool Begin()
    {
        constexpr int Teams[]={100,101,173,109,108,102};
        const auto Home=Clubs.find({433,Teams[Seed%6]});
        const auto Away=Clubs.find({433,Teams[(Seed%6)^1]});
        if(Home==Clubs.end() || Away==Clubs.end())return false;
        FSimMatchConfig Options;
        Options.RealDurationMinutes=10;
        Options.RandomSeed=2027u+3343u*Seed;
        Options.DifficultyTier=2;
        Options.Tactics[0].Style=EPlayStyle(Seed%4);
        Options.Tactics[1].Style=EPlayStyle((Seed/4+1)%4);
        Search=std::make_unique<World>();
        start(*Search,Options,Home->second,Away->second);
        Ticks=0;Last=-Frames;Impacts={};
        for(auto& Slot:Past)Slot=std::make_unique<World>(*Search);
        return true;
    }
    static void Advance(World& W)
    {
        W.Step(SimFixedDt,{});
        W.AcknowledgeBallEvents(W.BallEventSerial());
    }
    bool Next(World& Playback,Window& Out)
    {
        const int Until=Seed+8;
        for(;Seed<Until;Search.reset(),++Seed){
            if(!Search && !Begin())return false;
            auto& W=*Search;
            while(W.Phase!=EMatchPhase::FullTime && Ticks<108000){
                if(Ticks%Gap==0)*Past[(Ticks/Gap)%2]=W;
                const auto Previous=Impacts;
                const auto Start=W.Ref.Log.size();
                Advance(W);++Ticks;
                for(int I=0;I<22;++I)Impacts[I]=W.Players[I].BodyContacts;
                if(Ticks<=Lead || Ticks-Last<Frames)continue;
                auto Record=[&](Kind Tag,int A,int B,int C=-1,Cause Foul=Cause::None){
                    const auto& P=W.Players[A];const auto& Q=W.Players[B];
                    const Vector Relative=Flat(Q.Pos-P.Pos);
                    const Vector Eye=Flat(W.Ball.Vel).Len2D()>1.f?W.Ball.Vel:P.Vel;
                    Out={Seed,Ticks,A,B,C,Tag,Foul,W.WorldStep(),P.Pos,P.Vel,Q.Pos,W.Ball.Pos,
                        Eye.Len2D()>.3f?Flat(Eye).Norm2D():Forward(P.FacingYawRad),Relative.Len2D()};
                    const int Key=(Ticks-Lead-1)/Gap;
                    Playback=*Past[Key%2];
                    for(int Pos=Key*Gap;Pos<Ticks-Lead;++Pos)Advance(Playback);
                    Last=Ticks;++Distribution[int(Tag)];
                    return true;
                };
                for(size_t J=Start;J<W.Ref.Log.size();++J){
                    const auto& D=W.Ref.Log[J];const auto& F=D.F;
                    if(!Valid(F.Victim) || !Valid(F.Offender) || !IsFoul(F.Why))continue;
                    if(D.Outcome!=Ruling::Advantage && D.Outcome!=Ruling::Stop)continue;
                    const bool Run=D.Outcome==Ruling::Advantage;
                    auto& Seen=ReasonUse[Run][int(F.Why)];
                    if(Seen>=2+Seed/3)continue;
                    ++Seen;
                    return Record(Run?Kind::Continue:Kind::Whistle,F.Victim,F.Offender,-1,F.Why);
                }
                if(W.Phase!=EMatchPhase::LivePlay || W.RestartStage!=ERestartStage::None)continue;
                Kind Winner=Kind::Count;
                int A=-1,B=-1;
                auto Limited=[&](Kind T){return Distribution[int(T)]>=2+Seed;};
                auto Prefer=[&](Kind T,int Actor,int Partner){
                    if(int(T)<int(Winner) && !Limited(T)){Winner=T;A=Actor;B=Partner;}
                };
                for(int I=0;I<22;++I){
                    const auto& P=W.Players[I];
                    if(P.bSentOff || (P.Pos-W.Ball.Pos).Len2D()>7.f)continue;
                    int First=-1;
                    for(int J=0;J<22;++J){
                        const auto& Q=W.Players[J];if(I==J || Q.bSentOff)continue;
                        const Vector D=Flat(Q.Pos-P.Pos);
                        if(Dot(D,D)>1.21f)continue;
                        if(P.Team==Q.Team){
                            if(Dot(D,D)<.70f*.70f && Dot(P.Vel-Q.Vel,D)>.62f)
                                Prefer(Kind::Cross,I,J);
                            continue;
                        }
                        if(First>=0 && Dot(W.Players[First].Pos-P.Pos,D)<.05f &&
                            Dot(D,D)<.89f*.89f && !Limited(Kind::Both))return Record(Kind::Both,I,First,J);
                        if(Dot(D,D)<.87f*.87f)First=J;
                        if(W.Ball.Pos.Z>1.15f && (P.AirLeapTimer>0 || Q.AirLeapTimer>0) &&
                           (P.Pos-W.Ball.Pos).Len2D()<1.3f)Prefer(Kind::Header,I,J);
                        if(Impacts[I]!=Previous[I] && Impacts[J]!=Previous[J] && Dot(D,D)<.69f*.69f)
                            Prefer(Kind::Collide,I,J);
                    }
                }
                if(A>=0)return Record(Winner,A,B);
            }
        }
        return false;
    }
};
}
