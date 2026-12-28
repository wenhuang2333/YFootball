// stdin is binary. No Epic SDK or renderer is needed to test the pose shaper.
#include "PlayerTurfFit.h"
#include <iostream>
#include <cstdio>
#include <vector>
struct TestSample {
    std::array<FPlayerTurfFit::FChannels,10> Z;
    FPlayerTurfFit::FChannels Result;
};
int main(){
    TestSample P;
    unsigned long Count=0;
    double Error=0.;
    while(std::fread(&P,sizeof(P),1,stdin)==1){
        auto Q=FPlayerTurfFit::Resolve(P.Z.data()+4);
        for(int J=0;J<5;++J){
            if(!std::isfinite(Q[J]))return 2;
            Error=std::max(Error,std::abs(P.Result[J]-Q[J]));
        }
        ++Count;
    }
    std::cout<<Count<<" support samples / maximum deviation "<<Error*10<<" mm\n";
    return Count>=226578 && Error<1.e-6 ?0:2;
}
