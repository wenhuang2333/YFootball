#include "Match3D/PlayerContactFit.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>

int main()
{
    using namespace ContactFit;
    int samples=0;
    for(int style=0;style<=int(Take::Frontal);++style){
        for(int i=0;i<HeightN*MassN;++i)for(int j=0;j<HeightN*MassN;++j){
            auto body=[](int index){
                return Shape{float(Heights[index/MassN]),Tapers[index%MassN]};
            };
            const float value=OffsetCm(Take(style),body(i),body(j));
            assert(std::isfinite(value));
            assert(std::abs(value*100.f-Separation[style][i][j])<.002f);
            ++samples;
        }
    }
    for(int i=0;i<HeightN;++i)for(int j=0;j<HeightN;++j){
        Passage value=Cross({float(Heights[i]),.8f},{float(Heights[j]),-.8f});
        assert(std::abs(value.LeadCm*100.f-Sliding[i][j][0])<.002f);
        assert(std::abs(value.TrailCm*100.f-Sliding[i][j][1])<.002f);
        const auto Reach=InstepTarget({float(Heights[i]),0.f},{float(Heights[j]),0.f});
        assert(std::abs(Reach.Forward*100.f-Instep[i][j][0])<.002f);
        assert(std::abs(Reach.Right*100.f-Instep[i][j][1])<.002f);
        assert(std::abs(Reach.Up*100.f-Instep[i][j][2])<.002f);
        samples+=2;
    }
    float worst=0.f;
    int swept=0;
    for(int style=0;style<=int(Take::Frontal);++style)for(float h:{1.50f,1.65f,1.76f,1.83f,1.98f,2.16f,2.2f})
        for(float mass:{44.f,58.f,74.f,91.f,108.f}){
            const auto A=Make(h,mass);
            auto solve=[&](float cm){return OffsetCm(Take(style),A,{cm,.22f});};
            for(int k=1;k<700;++k){
                worst=std::max(worst,std::abs(solve(150.f+k*.1f)-solve(150.f+(k-1)*.1f)));
                ++swept;
            }
        }
    std::printf("%d table entries, %d interpolations. Max offset step for 1 mm stature: %.5f mm\n",samples,swept,worst*10.f);
    assert(worst<.5f);
}
