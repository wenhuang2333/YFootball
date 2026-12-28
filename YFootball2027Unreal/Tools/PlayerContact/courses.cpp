#include "Match3D/PlayerContactReview.h"
#include <cassert>
#include <cstdio>
int main()
{
    using namespace PlayerContact;
    using Course=FContactCourse;
    for(int G=0;G<Course::Count;++G){
        World W;
        Course::Load(W,G);
        Director C;
        int Reads=0,Pair=0,Surrounded=0,Observed=0;
        float Highest=0;
        for(int T=0;T<Course::Length(G);++T){
            Course::Step(W,G,T);
            C.Update(W,1.f/60.f);
            const auto& B=C.Frame[Course::Victim(G)];
            bool Touched=false;
            if(B.InUse())++Reads;
            if(B.Event.Involved())++Pair;
            if(B.Sides[0].Rival!=B.Sides[1].Rival && B.Crowd()>.43f)++Surrounded;
            for(const auto& F:C.Frame){
                for(const auto& S:F.Sides){
                    if(S.Impact>0)Touched=true;
                    Highest=std::max(Highest,S.Guard);
                }
                if(F.Event.Part==Role::Witness)++Observed;
            }
            if((G==10 || G==11 || G==18) && T>=Course::Mark){
                const auto& R=C.Frame[14].Event;
                assert(R.Approach==(G==18?YSim::EStrikeTechnique::Scorpion:YSim::EStrikeTechnique::Bicycle));
            }
            if(G==11 || G==18)assert(!Touched && B.Event.Blink()==0.f);
        }
        std::printf("course %d total %d active %d pinched %d decision %d bystanders %d maxguard %.3f contacts %u/%u\n",
            G,Course::Length(G),Reads,Surrounded,Pair,Observed,Highest,W.Players[7].BodyContacts,W.Players[14].BodyContacts);
        if(G<2)assert(Surrounded>=10);
        if(G<6)assert(Pair==0 && W.Ref.Log.empty() && Highest>.4f);
        if(G>=6)assert(Pair>0);
        if(G==14)assert(Pair==17);
        if(G==13 || G==14)assert(Observed==0);
    }
}
