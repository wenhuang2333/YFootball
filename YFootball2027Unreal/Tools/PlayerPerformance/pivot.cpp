#include "Match3D/PlayerStrikePlant.h"
#include <cassert>
#include <cstdio>
using Pivot=FPlayerStrikePlant;
using Skill=YSim::EStrikeTechnique;

int main()
{
    int cases=0;
    for(int key=1;key<int(Skill::Count);++key){
        const auto style=Skill(key);
        const auto& clip=YSim::StrikePose(style);
        if(clip.HeightCm>32.f)continue;
        const float offset=Pivot::Bearing(style,false);
        assert(std::fabs(Pivot::Bearing(style,true)+offset)<.001f);
        if(clip.Family==YSim::EStrikeFamily::Heel)assert(offset<-125 && offset>-165);
        if(clip.Family==YSim::EStrikeFamily::Crossed)assert(offset>45 && offset<90);
        for(int mirror:{0,1})for(float yaw:{-179.f,-111.f,0.f,12.f,179.f})
        for(int wind:{10,13,18,23})for(int hz:{24,30,60,120}){
            Pivot pivot{};
            float expected=Pivot::Short(yaw+Pivot::Bearing(style,mirror));
            float initial=Pivot::Short(yaw+(mirror?-115.f:115.f)),p=initial;
            int prev=wind;
            for(int i=0;i<=hz;++i){
                int tick=std::max(0,wind-int(float(i)*60/hz));
                float a=pivot.Evaluate(style,mirror,tick,wind,p,yaw);
                float diff=std::fabs(Pivot::Short(a-expected)),before=std::fabs(Pivot::Short(p-expected));
                assert(diff<=before+.002f);
                if(tick==prev)assert(std::fabs(Pivot::Short(a-p))<.002f);
                if(tick<=1)assert(diff<.002f);
                if(tick==0)break;
                p=a;prev=tick;
            }
            ++cases;
        }
    }
    for(float speed:{0.f,1.f,6.f}){
        float start=45.f;
        for(int hz:{24,30,60,120}){
            float t=start;
            for(int i=0;i<hz;++i)t=Pivot::NextFloorSample(t,1.f/hz,speed);
            assert(std::fabs(t-Pivot::NextFloorSample(start,1.f,speed))<.005f);
        }
    }
    std::printf("Plant direction, mirrored release, bounce and recovery timing: %d cases\n",cases);
}
