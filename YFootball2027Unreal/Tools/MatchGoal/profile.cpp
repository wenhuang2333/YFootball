// Side view of a strip of the actual back panel. No interpolation or playback physics.
#include "SimCore/SimMatchCore.cpp"
#include <cstdio>
#include <cassert>
using namespace YSim;
int main()
{
    FSimBall B;
    B.Pos={51.15f,0,1.22f};B.Vel={30,0,1};B.Spin={0,7,4};
    FGoalNet Net;
    const auto& G=Goal::Model();
    std::vector<int> Indices;
    for(int I=0;I<int(G.Knots.size());++I)
    {
        Vec3 P=G.Knots[I].Rest;
        // Sample the same 21 central columns for both frame widths.
        const float HalfBand=21.f*(GoalHalfY+Goal::PostRadius)/Goal::Width;
        if(P.X>=Goal::TopDepth-.0001f && std::abs(P.Y)<HalfBand)Indices.push_back(I);
    }
    assert(Indices.size()==21*21);
    printf("[");
    for(int T=1;T<=72;++T)
    {
        for(int J=0;J<2;++J)AdvanceBall(B,1.f/120,0,0,false,&Net);
        if(T<4)continue;
        float Peak=0;
        for(int I=0;I<int(Net.Points.size());++I)
            Peak=std::max(Peak,(Net.Points[I]-G.Knots[I].Rest).Len());
        printf("%s[%d,%d,%d,%d,%.3f,%.4f",T==4?"":",",T,
          int(std::round(1000*(B.Pos.X-PitchHalfX))),int(std::round(1000*B.Pos.Y)),int(std::round(1000*B.Pos.Z)),B.Vel.Len(),Peak);
        for(int I:Indices)
        {
            const auto P=Net.Points.empty()?G.Knots[I].Rest:Net.Points[I];
            printf(",%d,%d,%d",int(std::round(1000*P.X)),int(std::round(1000*P.Y)),int(std::round(1000*P.Z)));
        }
        printf("]");
    }
    puts("]");
}
