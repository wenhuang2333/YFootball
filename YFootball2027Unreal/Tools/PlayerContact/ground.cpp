#include "Match3D/PlayerContactGround.h"
#include <cstdio>
#include <cassert>
#include <cmath>
int main()
{
    using namespace ContactGround;
    static_assert(sizeof(Plane)==4*sizeof(double));
    Plane p[2][3];
    int count=0;
    while(std::fread(p,sizeof(p),1,stdin)==1){
        double low[]={Low(0,p[0]),Low(1,p[1])};
        assert(std::isfinite(low[0]) && std::isfinite(low[1]));
        ++count;
        if(std::fwrite(low,sizeof(low),1,stdout)!=1)return 1;
    }
    return count && std::feof(stdin)?0:2;
}
