#include "Match3D/PlayerContactReview.h"
#include "Match3D/PlayerContactApproach.h"
#include <cassert>
#include <cstdio>

int main(){
    using namespace PlayerContact;
    using Course=FContactCourse;
    for(int G=0;G<Course::Count;++G){
        World W;
        Course::Load(W,G);
        Director D;
        std::array<BackStep,Count> Steps{};
        const int I=Course::Victim(G);
        float Peak=0.f;
        for(int T=0;T<Course::Length(G);++T){
            Course::Step(W,G,T);
            D.Update(W,1.f/60.f);
            Approach(W,D.Frame,Steps,1.f/60.f);
            for(int J=0;J<Count;++J){
                const auto& S=Steps[J];
                assert(S.Shift.Len2D()<=.36001f && S.Rate.Len2D()<2.751f);
                if(S.Moving())assert(!(W.Players[J].bSentOff || J==W.Ball.OwnerIdx || (J==14 && (G==10 || G==11))));
            }
            const auto& S=Steps[I];
            if(T<Course::Mark)Peak=std::max(Peak,S.Shift.Len2D());
            if((G==10 || G==11) && (T==17 || T==22 || T==31 || T==33 || T==41 || T==50))
                std::printf("%d %d shift %.3f %.3f\n",G,T,S.Shift.X,S.Shift.Y);
        }
        if(G==10)assert(Peak>.24f);
        else if(G==11)assert(Peak>.08f);
        else assert(Peak<.196f);
        if(G==10 || G==11)assert(!Steps[I].Moving());
    }
}
