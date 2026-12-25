#include "../../YFootball2027Unreal/Source/YFootball2027Unreal/Match3D/OutdoorWeather.h"
#include <initializer_list>
#include <cassert>
#include <cstdio>
using namespace OutdoorWeather;
int main()
{
    for (int i=0;i<=100;++i)
    {
        const float amount=i*.01f;
        for (auto kind:{Surface::Roof,Surface::Masonry,Surface::Glass,Surface::Pavement,Surface::Marking})
        {
            auto dry=Resolve(kind,.65f,0,0);
            auto rain=Resolve(kind,.65f,amount,0);
            auto snow=Resolve(kind,.65f,0,amount);
            assert(dry.Roughness==.65f && dry.Snow==0 && dry.Tint==1);
            assert(rain.Tint<=1 && rain.Roughness<=dry.Roughness && rain.Snow==0);
            if (i) assert(rain.Tint<1 && rain.Roughness<dry.Roughness);
            if(kind==Surface::Masonry || kind==Surface::Glass) assert(snow.Snow==0);
            else if(i) assert(snow.Snow>0 && snow.Roughness>dry.Roughness);
        }
    }
    assert(Density(0,.71f,0,0,0)<Density(0,.07f,.69f,0,0));
    assert(Density(0,.71f,.69f,0,0)<Density(0,.07f,0,1,0));
    assert(Density(0,.96f,0,1,0)<Density(0,.07f,0,0,1));
    puts("PASS 505 surface samples and visibility ordering across daily wind range");
}
