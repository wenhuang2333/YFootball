// Standalone regression of the presentation reader. All players share one frame.
#include "Match3D/PlayerContactFrame.h"
#include "Match3D/ShoulderReview.h"

#include <cassert>
#include <cstdio>
#include <chrono>
using namespace PlayerContact;
using namespace YSim;
static void setup(World& W)
{
    W.Phase=EMatchPhase::LivePlay;W.Ball.OwnerIdx=7;W.Ball.Pos={.44f,.14f,.11f};
    for(int I=0;I<22;++I){
        auto& P=W.Players[I];
        P.Index=I;P.Team=I/11;P.Slot=I%11;P.Profile.Id=I+1;
        P.Pos=V(float(I),15,0);P.bSentOff=false;P.Stamina=78;
    }
    W.Players[7].Pos={0,0,0}; W.Players[7].Vel={4,0,0};
    W.Players[14].Pos={.04f,-.58f,0};W.Players[15].Pos={-.07f,.58f,0};
    W.Players[14].Vel=W.Players[15].Vel={4,0,0};
    W.Players[9].Pos={2.4f,1.1f,0};W.Players[19].Pos={-1.8f,-.7f,0};
}
static void shield(float Dt)
{
    World W;setup(W);
    Director C;
    const int Frames=int(.41f/Dt);
    for(int I=0;I<Frames;++I)C.Update(W,Dt);
    const auto& F=C.Frame[7];
    assert(F.Crowd()>.97f && F.Sides[0].Rival==14 && F.Sides[1].Rival==15);
    for(int K=0;K<2;++K){
        const auto& P=F.Sides[K];
        const auto& Q=C.Frame[P.Rival].Sides[1-K];
        assert(P.Kind==Shape::Cover && Q.Kind==Shape::Chase && Q.Rival==7);
        assert(P.High!=Q.High && P.Impact==0 && Q.Impact==0);
        assert((P.Normal+Q.Normal).Len2D()<.0001f && std::abs(1.f-Q.Weight-P.Weight)<.0001f);
    }
    // Only one shoulder struck. Neither a static neighbour nor the distant
    // team-mate sees the impulse on his independent channel.
    auto& D=W.Players[14];D.Pos.Y=-.566f;D.Vel.Y=3.4f;
    W.ResolveContact(W.Players[7],D);
    const auto Marker=W.Players[7].Pos;const auto Ball=W.Ball.Pos;
    const unsigned N=D.BodyContacts;
    assert(N==1);
    C.Update(W,Dt);
    assert(F.Sides[1].Impact==0.f && F.Sides[0].Impact>0.f);
    assert(C.Frame[9].Guard()==0.f && F.Event.Part==Role::None);
    assert((Marker-W.Players[7].Pos).Len2D()==0 && (Ball-W.Ball.Pos).Len2D()==0 && D.BodyContacts==N);
    W.Players[15].Profile.Id=9901;W.Players[15].Pos={-4,0,0};
    C.Update(W,Dt);assert(F.Sides[1].Rival==-1 && F.Sides[0].Rival==14);
    D.bSentOff=true;C.Update(W,Dt);assert(!F.InUse());
    D.bSentOff=false;D.Team=0;C.Update(W,Dt);assert(!F.InUse());
}
static void rulings(float Dt,Cause Why,bool Advantage,bool Mirror)
{
    World W;setup(W);
    Director C;
    auto& A=W.Players[14];auto& B=W.Players[7];
    A.Pos={-.58f,Mirror?.14f:-.14f,0};A.Vel={8,0,0};
    if(Why==Cause::KeeperChallenge){B.Profile.bIsGK=true;B.HoldTime=1;}
    C.Update(W,Dt);
    const auto& U=C.Frame[14].Event;const auto& R=C.Frame[7].Event;
    assert(U.Part==Role::None && R.Part==Role::None);
    Laws::Incident F{Why,14,7,B.Pos};
    F.Reckless=true;F.Closing=4.f;
    if(!Advantage){W.Phase=EMatchPhase::SetPiece;W.RestartStage=ERestartStage::Reaction;W.Ball.OwnerIdx=-1;}
    const auto Verdict=Advantage?Ruling::Advantage:Ruling::Stop;
    W.Ref.Log.push_back({F,Verdict}); C.Update(W,Dt);
    assert(R.Part==Role::Receiver && U.Part==Role::Challenger && R.Peer==14 && U.Peer==7);
    assert(R.Sign==(Mirror?-1.f:1.f) && R.Sign==U.Sign);
    assert(R.Hit()==(Why!=Cause::DangerousPlay) && !U.Hit());
    assert(R.Stopped()==!Advantage && R.Why==Why && U.Why==Why);
    int Spectators=0;
    for(const auto& X:C.Frame)Spectators+=int(X.Event.Part==Role::Witness);
    assert(Spectators==(Advantage?0:2));
    for(auto Later:{Verdict,Ruling::Booking,Ruling::Recall,Ruling::Realised,Ruling::Warning,Ruling::Dismissal}){
        const float Previous=R.Age;
        W.Ref.Log.push_back({F,Later}); C.Update(W,Dt);
        assert(R.Age>Previous && std::abs(U.Age-R.Age)<.001f);
        if(Why==Cause::DangerousPlay)assert(!R.Blink());
    }
    B.StatIdx=994;C.Update(W,Dt);assert(!U.Involved() && !R.Involved());
    W.RestartStage=ERestartStage::Black;W.RestartSerial++;
    C.Update(W,Dt);
    for(const auto& X:C.Frame)assert(!X.InUse());
}
// An advantage can be followed by a second challenge involving another
// defender. At the second decision neither participant may keep a stale peer.
static void continuation(float Dt)
{
    World W;setup(W);Director C;
    C.Update(W,Dt);
    auto signal=[&](int first,Ruling verdict){
        Laws::Incident F{Cause::Trip,first,7,W.Players[7].Pos};
        W.Ref.Log.push_back({F,verdict});
        C.Update(W,Dt);
        assert(C.Frame[7].Event.Peer==first && C.Frame[first].Event.Peer==7);
    };
    signal(14,Ruling::Advantage);
    signal(15,Ruling::Advantage);
    assert(C.Frame[14].Event.Part==Role::None);
    W.Phase=EMatchPhase::SetPiece; W.RestartStage=ERestartStage::Reaction;
    W.Ball.OwnerIdx=-1;
    signal(14,Ruling::Stop);
    for(int i=0;i<int(3.1f/Dt);++i)C.Update(W,Dt);
    W.RestartStage=ERestartStage::FadeOut;
    C.Update(W,Dt);assert(C.Frame[14].Event.Stopped() && C.Frame[7].Event.Stopped());
    W.RestartStage=ERestartStage::Black;C.Update(W,Dt);
    for(const auto& v:C.Frame)assert(!v.InUse());
}
static void crossing(float Dt)
{
    World W;setup(W);Director C;
    W.Players[15].Pos={3,3,0};
    auto& A=W.Players[14];A.Pos={.89f,-.93f,0};A.Vel={-4,0,0};
    for(int I=0;I<int(.52f/Dt);++I){
        C.Update(W,Dt);
        assert(C.Frame[7].Guard()==0.f);
        A.Pos+=A.Vel*Dt;W.Players[7].Pos+=W.Players[7].Vel*Dt;
    }
    W.Ref.Log.push_back({{Cause::OffsideDuel,14,7,{}},Ruling::Stop});
    W.Phase=EMatchPhase::SetPiece;W.RestartStage=ERestartStage::Reaction;
    C.Update(W,Dt);assert(!C.Frame[7].Event.Involved());
}
int main()
{
    int Cases=0;
    for(int Hz:{24,30,40,60,120}){
        const float Dt=1.f/Hz;
        shield(Dt);continuation(Dt);crossing(Dt);
        for(bool Benefit:{false,true})for(bool Mirrored:{false,true})
            for(auto Kind:{Cause::Trip,Cause::Slide,Cause::Charge,Cause::KeeperChallenge,Cause::Late,
                           Cause::HighKick,Cause::DangerousPlay}){
                rulings(Dt,Kind,Benefit,Mirrored);++Cases;
            }
        for(int K=0;K<FShoulderReview::Count;++K){
            World W;FShoulderReview::Set(W,K);Director C;
            bool Ready=false,Contact=false,Out=false;
            for(int I=0;I<192;I++){
                if(I && !(I%2))FShoulderReview::Step(W,I/2);
                if(I%(120/Hz))continue;
                C.Update(W,Dt);
                const auto& S=C.Frame[7].Sides[K%2?0:1];
                if(I<2*FShoulderReview::Mark)Ready|=S.Guard>.1f;
                if(S.Impact>0.f){assert(W.Players[7].BodyContacts>0);Contact=true;}
                if(Contact && S.Impact==0.f && S.Press<.01f && S.Guard<.85f)Out=true;
            }
            if(!Ready || !Contact || !Out){
                const auto& S=C.Frame[7].Sides[K%2?0:1];
                std::fprintf(stderr,"Hz=%d k=%d ready=%d contact=%d release=%d guard=%.2f press=%.2f dist=%.2f\n",
                    Hz,K,Ready,Contact,Out,S.Guard,S.Press,S.Distance);
            }
            assert(Ready && Contact && Out);
            W.Players[15].Pos.Y+=1.1f*FShoulderReview::Side(K);
            for(int I=0;I<Hz/4;++I)C.Update(W,Dt);
            assert(!C.Frame[7].InUse() && !C.Frame[15].InUse());
        }
    }
    std::printf("Passed %d role/side/decision cases, 40 simulated contacts, five frame rates.\n",Cases);
}
