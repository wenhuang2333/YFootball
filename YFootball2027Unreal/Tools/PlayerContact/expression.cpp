#include "Match3D/PlayerContactExpression.h"
#include <cassert>
#include <cstdio>
int main()
{
    using namespace PlayerContact;
    View V;
    auto S=Expression::Read(V);
    assert(!S.Shut && !S.Tension && !S.Pull && !S.Brow && !S.Jaw && !S.Exhale);
    V.Sides[0].Press=.7f;
    assert(Expression::Read(V).Pull>0.f && !Expression::Read(V).Shut);
    V.Sides[0].Impact=.9f;
    assert(Expression::Read(V).Shut>.1f);
    V={};
    auto& R=V.Event;
    int Samples=0;
    for(auto C:{Cause::Charge,Cause::Trip,Cause::Slide,Cause::KeeperChallenge,
                Cause::HighKick,Cause::DangerousPlay,Cause::Late}){
        for(auto K:{Role::Witness,Role::Receiver,Role::Challenger})for(bool Benefit:{false,true}){
            R.Part=K;R.Why=C;R.Serious=true;R.Strength=1.f;R.Benefit=Benefit;
            R.Delay=K==Role::Witness?.37f:0.f;R.Contact=C!=Cause::DangerousPlay;
            float Peak=0;
            for(int I=0;I<=180;++I){
                R.Age=I/60.f;
                auto E=Expression::Read(V,C==Cause::Charge);
                for(float X:{E.Shut,E.Tension,E.Brow,E.Pull,E.Exhale,E.Jaw})assert(X>=0 && X<=1);
                if(!R.Contact || K==Role::Witness)assert(!E.Pull && !E.Tension && !E.Exhale);
                if(K==Role::Witness && R.Age<R.Delay)assert(!E.Brow && !E.Shut && !E.Jaw);
                if(R.Age>2.5f)assert(!E.Shut && !E.Tension && !E.Pull && !E.Brow && !E.Jaw && !E.Exhale);
                if(K==Role::Challenger && Benefit)assert(!E.Brow && !E.Jaw);
                Peak=std::max(Peak,E.Shut);
                ++Samples;
            }
            if(K==Role::Receiver)assert(Peak>.3f);
        }
    }
    printf("Expression samples %d passed\n",Samples);
}
