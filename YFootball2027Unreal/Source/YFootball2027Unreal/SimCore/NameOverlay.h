#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace YSim::Names
{
struct Point { double X=0,Y=0; };
struct Box
{
    double X=0,Y=0,W=0,H=0;
    bool Visible() const { return W>0 && H>0; }
    bool Hits(Box B,double Gap=0.) const
    {
        return Visible() && B.Visible() && X<B.X+B.W+Gap && X+W+Gap>B.X &&
               Y<B.Y+B.H+Gap && Y+H+Gap>B.Y;
    }
    Point Anchor(Point P) const
    {
        return {std::clamp(P.X,X+2.,X+W-2.),std::clamp(P.Y,Y+2.,Y+H-2.)};
    }
};
struct Label { Point Head{}; double W=0,H=0; };

// Allocate the two labels together. No projection or string layout is
// repeated per candidate. Positions are viewport-local, after DPI scaling.
inline std::array<Box,2> Place(Point Size,const std::array<Label,2>& Pair,Box Ball)
{
    struct Choice { Box B; double Cost=0; };
    constexpr int N=22;
    Choice Options[2][N]{};
    const Box Score{0,0,std::min(322.,Size.X*.52),56};
    const Box Pause{Size.X-90,0,90,56};
    const Box Radar{(Size.X-206.)*.5,Size.Y-138.,206.,138.};
    for (int I=0;I<2;++I)
    {
        const auto& T=Pair[I];
        if (T.W<5 || T.H<5 || T.W+8>Size.X || T.H+8>Size.Y) continue;
        for (int J=0;J<N;++J)
        {
            const int Row=J/3, Side=J%3;
            const double X=J>=18?(J%2?4.:Size.X-T.W-4.):
                T.Head.X-(Side==0?T.W*.5:Side==1?T.W+13.:-13.);
            const double Y=J>=18?(J>=20?Size.Y-T.H-4.:4.):Row<3?T.Head.Y-(T.H+5.)*(Row+1)-4.:
                                   T.Head.Y+18.+(T.H+5.)*(Row-3);
            Box B{std::clamp(X,4.,Size.X-T.W-4.),std::clamp(Y,4.,Size.Y-T.H-4.),T.W,T.H};
            const auto Foot=B.Anchor(T.Head);
            const double DX=Foot.X-T.Head.X,DY=Foot.Y-T.Head.Y;
            double Price=DX*DX+DY*DY+.14*std::fabs(B.X+T.W*.5-T.Head.X);
            if (B.Hits(Score) || B.Hits(Pause) || B.Hits(Radar)) Price+=9000.;
            if (B.Y>T.Head.Y) Price+=1600.;
            for (const auto& Other:Pair)
                if (Other.W>0 && B.Hits({Other.Head.X-11.,Other.Head.Y-5.,22.,30.})) Price+=1.e6;
            if (B.Hits(Ball,3.)) Price+=2.e6;
            Options[I][J]={B,Price};
        }
    }
    std::array<Box,2> Result{};
    double Best=1.e12;
    for (int I=0;I<(Pair[0].W>0?N:1);++I) for (int J=0;J<(Pair[1].W>0?N:1);++J)
    {
        const auto& A=Options[0][I];
        const auto& B=Options[1][J];
        double Cost=A.Cost+B.Cost;
        if (Cost>=Best || A.B.Hits(B.B,4.)) continue;
        // Avoid crossing the short leader lines in a shoulder challenge.
        if (std::fabs(Pair[0].Head.Y-Pair[1].Head.Y)<28. &&
            (Pair[0].Head.X-Pair[1].Head.X)*(A.B.X-B.B.X)<0) Cost+=450.;
        if (Cost<Best) { Best=Cost; Result={A.B,B.B}; }
    }
    if (Best==1.e12)
    {
        for (const auto& C:Options[0]) if(C.Cost<Best) { Best=C.Cost;Result[0]=C.B; }
    }
    return Result;
}
}
