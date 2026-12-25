// Standalone. Read the same eight pairs across variable display intervals.
// Checking the motion cue must not change positions, velocity or contact counts.
#include "Match3D/PlayerJostle.h"
#include "Match3D/ShoulderReview.h"
#include "SimCore/SimMatchCore.cpp"
#include <cassert>
#include <cstdio>

int main()
{
    int Cases=0;
    for(int Hz:{30,40,60,120})for(int id=0;id<FShoulderReview::Count;++id){
        YSim::FSimMatchWorld W;
        FShoulderReview::Set(W,id);
        FPlayerJostle A,B;
        bool Set=false,Hit=false,Exit=false;
        auto& P=W.Players[7];
        auto& Q=W.Players[15];
        for(int Tick=0;Tick<FShoulderReview::Length*2;Tick++){
            if(Tick && Tick%2==0)FShoulderReview::Step(W,Tick/2);
            if(Tick%(120/Hz))continue;
            const int Events=P.BodyContacts;
            const auto Pos=Q.Pos;
            A.Read(W,P,1.f/Hz);
            B.Read(W,Q,1.f/Hz);
            assert(std::abs(A.Guard-B.Guard)<1.e-4f && std::abs(A.Press-B.Press)<1.e-4f);
            assert(P.BodyContacts==Events && (Pos-Q.Pos).Len()<1.e-6f);
            if(!Tick)assert(A.Guard==0.f && A.Press==0.f);
            if(Events==0 && A.Guard>.51f)Set=true;
            if(Events && !Hit){
                assert(A.Press>.95f && A.Guard>.98f);
                assert(A.Side==FShoulderReview::Side(id) && B.Side==-A.Side);
                assert(A.Rival==15 && B.Rival==7 && A.Dip==-B.Dip);
                assert((A.Bearing+B.Bearing).Len()<1.e-5f);
                Hit=true;
            }
            if(Hit && A.Press<.01f)Exit=true;
        }
        assert(Set && Hit && Exit && P.BodyContacts==1 && Q.BodyContacts==1);
        Q.bSentOff=true;
        for(int T=0;T<Hz/2;++T)A.Read(W,P,1.f/Hz);
        assert(A.Guard==0 && A.Press==0 && A.Rival==-1);
        ++Cases;
    }
    std::printf("%d paired guard runs, mirrored pressure and release verified\n",Cases);
}
