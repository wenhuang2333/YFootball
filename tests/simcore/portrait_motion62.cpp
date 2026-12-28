// Tests the production function, including short card replays and non-monotonic sampling.
#include "../../YFootball2027Unreal/Source/YFootball2027Unreal/Match3D/FiveStarExpression.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>
#include <vector>
using namespace FiveStarMotion;
std::array<float,11> Channels(FPose P)
{
    return {P.Blink,P.Smile,P.Jaw,P.Brow,P.Focus,P.Left,P.Right,P.Up,P.Down,P.Press,P.Exhale};
}
int main()
{
    int Total=0,Shortest=99999,Longest=0,Double=0;
    float MaxDelta=0;
    std::array<float,11> Peak{};
    std::array<int,7200> Simultaneous{};
    for(unsigned K=1;K<=121;++K)
    {
        unsigned Seed=838421u*K;
        int Last=-1;
        FPose Old{};
        for(int I=0;I<7200;++I)
        {
            const float T=I/120.f;
            auto Sample=[&](float U){return Evaluate(Seed,U,.54f+.46f*std::sin(U),float(K%3==0)*.86f,.73f*std::sin(U*1.26f),.69f*std::sin(U),std::max(0.f,std::cos(U*1.8f)),false);};
            auto P=Sample(T);
            assert(P.Left*P.Right==0.f && P.Up*P.Down==0.f);
            auto A=Channels(P);
            if(I%259==0){Sample(T+3.f);assert(Channels(Sample(T))==A);}
            for(unsigned J=0;J<A.size();++J)
            {
                assert(std::isfinite(A[J]) && A[J]>=0.f && A[J]<=1.f);
                Peak[J]=std::max(Peak[J],A[J]);
                if(I)MaxDelta=std::max(MaxDelta,std::abs(A[J]-Channels(Old)[J]));
            }
            if(P.Blink>.91f)
            {
                ++Simultaneous[I];
                assert(P.Focus<.106f && P.Brow<.068f);
            }
            if(P.Blink>=.9f && Old.Blink<.9f)
            {
                ++Total;
                if(Last>=0)
                {
                    if(I-Last<60)++Double;
                    Shortest=std::min(Shortest,I-Last);
                    Longest=std::max(Longest,I-Last);
                }
                Last=I;
            }
            Old=P;
        }
        for(float T:{0.f,.81f,1.f,1.12f,1.203f,1.37f,2.25f})
        {
            FPose P=Evaluate(Seed,T,.07f,0.f,0.f,0.f,0.f,true);
            if(T==1.203f)assert(P.Blink>.99f);else assert(P.Blink<.001f);
        }
    }
    const int PeakClosed=*std::max_element(Simultaneous.begin(),Simultaneous.end());
    assert(Shortest>32 && Longest<770 && Double>10 && PeakClosed<16);
    for(float V:Peak)assert(V>.2f);
    assert(MaxDelta<.24f);
    std::printf("121 seeds x 7200 samples, %d blinks, %d paired, intervals %.3f to %.3f sec, peak concurrent %d, max delta %.3f\n",Total,Double,Shortest/120.f,Longest/120.f,PeakClosed,MaxDelta);
}
