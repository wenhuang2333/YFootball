#include "../../YFootball2027Unreal/Source/YFootball2027Unreal/Match3D/KitLettering.h"
#include <fstream>
#include <iostream>
#include <cassert>
#include <set>
using namespace KitLettering;
auto ReadFont(const char* Filename)
{
    std::ifstream F(Filename,std::ios::binary);
    assert(F);
    return std::vector<unsigned char>(std::istreambuf_iterator<char>(F),{});
}
int main(int argc,char** argv)
{
    assert(argc==4);
    auto A=ReadFont(argv[1]), B=ReadFont(argv[2]);
    Fonts Type(A.data(),A.size(),B.data(),B.size());
    assert(Type.Roman && Type.CJK);
    assert(Type.Print(U"?",0).empty() && Type.Print(U"?",100).empty());
    std::set<std::string> Digits;
    int Index=0;
    for(auto Name:{U"SAKA",U"MBAPPÉ",U"ÇAĞLAR SÖYÜNCÜ",U"亚历山大",U"GARCÍA-LÓPEZ",U"VAN DER VAART",U"ŁUKASZ",U"ALEXANDER-ARNOLD",U"LIN"})
    {
        const int No[]={7,10,99,8,16,87,1,88,14};
        auto Art=Type.Print(Name,No[Index]);
        int Top=0,Bottom=0;
        std::ofstream File(std::string(argv[3])+std::to_string(Index)+".ppm",std::ios::binary);
        File<<"P6\n512 512\n255\n";
        for(int i=0;i<Size*Size;++i){
            auto P=Art[i];
            int X=i%Size,Y=i/Size;
            if (P.Ink>100) {assert(X>7 && X<504 && Y>7 && Y<504);if(Y<128)++Top;else ++Bottom;}
            for(int C:{178,11,43})File.put(char(P.Ink+(((255-P.Edge)*C/255)*(255-P.Ink)/255)));
        }
        assert(Bottom>10000 && Top>1000);
        ++Index;
    }
    for (int N=1;N<=99;N++){
        auto Art=Type.Print(U"",N);
        std::string S;
        for(int Y=130;Y<470;Y+=10)for(int X=32;X<480;X+=10)S+=Art[Y*512+X].Ink>128?'#':' ';
        assert(Digits.insert(S).second);
    }
    std::cout<<"99 distinct number masks, 9 scripts / lengths OK\n";
}
