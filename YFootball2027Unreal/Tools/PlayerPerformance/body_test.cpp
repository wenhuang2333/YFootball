#include "Match3D/PlayerProportions.h"
#include <cstdio>
#include <cassert>

int main(){
    long N=0;
    float maxGround=0,maxCrown=0;
    for(int h=150;h<=220;++h)for(int w=56;w<=102;++w)
        for(float leg:{-1.f,0.f,1.f})for(float arm:{-1.f,0.f,1.f})for(int g:{0,1}){
            auto p=FPlayerProportions::Make(h/100.f,w,g,leg,arm);
            float S=h/180.f;
            float hip=97.18188f+p.PelvisLift(97.18188f);
            float ground=(hip-.505197f-86.852708f*p.Leg-9.824f*p.Boot)*S;
            float crown=(hip+67.36629f*p.Trunk+15.451829f*p.Head)*S;
            maxGround=std::max(maxGround,std::abs(ground));
            maxCrown=std::max(maxCrown,std::abs(crown-h));
            assert(p.Trunk>.88f && p.Trunk<1.12f);
            assert(p.PelvisLift(15)==0);
            const float Palm=p.Hand*S;
            assert(.952f<Palm && Palm<1.061f);
            assert(std::abs(Palm-(.75f+.25f*S))<.00001f);
            for(auto v:p.Shape)assert(std::isfinite(v) && v>=-1.f && v<=1.f);
            ++N;
        }
    assert(maxGround<.001f && maxCrown<.001f);
    auto standard=FPlayerProportions::Make(1.80f,75,false);
    assert(!standard.HasLengths() && standard.Shape[5]==0.f);
    for(int i=0;i<6;++i){
        auto lean=FPlayerProportions::Make(1.80f,62.f,false);
        auto strong=FPlayerProportions::Make(1.80f,88.f,false);
        assert(lean.Shape[i]<0.f && strong.Shape[i]>0.f);
    }
    std::printf("%ld anatomical parameter tests. Max theoretical bind deviations foot %.4f mm crown %.4f mm\n",N,10*maxGround,10*maxCrown);
}
