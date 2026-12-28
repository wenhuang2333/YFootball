// Input is the runtime atlas index, converted to sRGB by check_match_kits.py.
#include "../../YFootball2027Unreal/Source/YFootball2027Unreal/Match3D/KitSelection.h"
#include <cassert>
#include <iostream>
#include <map>
#include <string>

int main()
{
    using namespace KitSelection;
    std::map<std::string,std::map<char,Swatch>> clubs;
    auto read=[](RGB& c){std::cin>>c.R>>c.G>>c.B;assert(std::cin);};
    std::string id;
    char style;
    while (std::cin>>id>>style)
    {
        Swatch row;
        read(row.Front);read(row.Back);read(row.Shorts);
        assert(clubs[id].emplace(style,row).second);
    }
    assert(clubs.size()==98);
    auto special=std::map<char,Swatch>{{'H',clubs.at("blue").at('H')},{'A',clubs.at("red").at('H')}};
    clubs.erase("blue");clubs.erase("red");clubs.emplace("other",special);
    int total=0;
    for (const auto& [home,h]:clubs)
        for (const auto& [away,a]:clubs)
        {
            std::vector<Swatch> H={h.at('H'),h.at('A')},A={a.at('A'),a.at('H')};
            if (h.count('T')) H.push_back(h.at('T'));
            if (a.count('T')) A.push_back(a.at('T'));
            auto pair=Choose(H,A);
            const Swatch one=H.at(pair.Home),two=A.at(pair.Away);
            float k=Distance(pair.Keeper[0],pair.Keeper[1]);
            for (auto shade:pair.Keeper)
                for (auto colour:{one.Front,one.Back,two.Front,two.Back})
                    k=std::min(k,Distance(shade,colour));
            assert(k>=40);
            if (home=="other" && away=="other") assert(!pair.Home && !pair.Away);
            assert(pair.Contrast>0);
            std::cout<<home<<" "<<away<<" "<<"HAT"[pair.Home]<<" "<<"AHT"[pair.Away]<<" "<<pair.Contrast
                    <<" "<<Distance(one.Front,two.Front)<<" "<<Distance(one.Back,two.Back)<<" "<<k<<"\n";
            total++;
        }
    assert(total==9409);
}
