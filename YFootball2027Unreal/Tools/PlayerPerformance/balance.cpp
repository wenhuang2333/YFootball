#include "Match3D/PlayerStrikeBalance.h"
#include <cassert>
#include <cstdio>
using T=YSim::EStrikeTechnique;
using B=FPlayerStrikeBalance;
int main()
{
    using Field=float B::*;
    int trials=0;
    for(int i=1;i<int(T::Count);++i)for(int h:{24,30,60,120})for(float s:{4.f,17.f,36.f})
    for(float strain:{0.f,1.f})for(float side:{-1.f,1.f}){
        const auto at=[&](int t){return B::Sample(T(i),float(t)*60.f/h,s,strain,strain,side);};
        const auto impact=at(0);
        assert(impact.Lean==B::Sample(T(i),0,s,strain,strain,side).Lean);
        for(Field field:{&B::Lean,&B::Flex,&B::Twist,&B::Reach,&B::Sweep,&B::Elbow,&B::Open,&B::LiftEyes}){
            assert(at(-h).*field==0.f && at(h).*field==0.f);
            for(int tick=-h/2;tick<h/2;++tick){
                const float current=at(tick).*field,prev=at(tick-1).*field;
                assert(std::isfinite(current) && std::fabs(current)<.55f);
                assert(std::fabs(current-prev)*h<9.5f);
            }
        }
        ++trials;
    }
    auto u=B::Sample(T::Inside,0,11,0,0,0);
    auto v=B::Sample(T::GoalKick,0,24,0,0,0);
    auto z=B::Sample(T::Drive,0,32,0,0,0);
    assert(z.Flex>u.Flex && v.Flex<0 && z.Reach>u.Reach);
    std::printf("Verified %d balanced releases at 24/30/60/120 Hz\n",trials);
}
