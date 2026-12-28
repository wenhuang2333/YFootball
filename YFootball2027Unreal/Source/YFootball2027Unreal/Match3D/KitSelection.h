#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace KitSelection
{
    // Display-referred sRGB, 0..255. Compare average chest and back colours
    // separately. A striped front can hide a near-identical solid back.
    struct RGB { float R=0, G=0, B=0; };
    struct Swatch { RGB Front,Back,Shorts; };
    struct Choice { int Home=0,Away=0; RGB Keeper[2]{}; float Contrast=0; };

    inline float Distance(RGB A, RGB B)
    {
        float R=A.R-B.R,G=A.G-B.G,Bv=A.B-B.B;
        float Y=.25f*R+.62f*G+.13f*Bv;
        return std::sqrt(.25f*R*R+.36f*G*G+.23f*Bv*Bv+.38f*Y*Y);
    }
    inline float Separation(const Swatch& A, const Swatch& B)
    {
        const float F=Distance(A.Front,B.Front),R=Distance(A.Back,B.Back);
        return .61f*std::min(F,R)+.30f*std::max(F,R)+.09f*Distance(A.Shorts,B.Shorts);
    }
    // First entry is the designated strip for this fixture. Prefer a change
    // by the visitors. Keep the correct club even for very close dark tones.
    inline Choice Choose(const std::vector<Swatch>& Home, const std::vector<Swatch>& Away)
    {
        Choice Best;
        if (Home.empty() || Away.empty()) return Best;
        float Score=-10000;
        for (int I=0; I<int(Home.size()); ++I)
            for (int J=0; J<int(Away.size()); ++J)
            {
                const float D=Separation(Home[I],Away[J]);
                const float S=std::min(105.f,D)-float(I?22+I:0)-float(J?6+J:0);
                if (S>Score) { Score=S; Best.Home=I; Best.Away=J; Best.Contrast=D; }
            }
        constexpr RGB Options[]={{255,219,13},{25,227,164},{248,73,142},{179,99,255},{255,114,12},{31,40,48},{167,249,21},{66,217,253}};
        for (int Team=0;Team<2;++Team)
        {
            float Gap=-1;
            for (RGB C:Options)
            {
                float Minimum=400;
                for (RGB Other:{Home[Best.Home].Front,Home[Best.Home].Back,Away[Best.Away].Front,Away[Best.Away].Back})
                    Minimum=std::min(Minimum,Distance(C,Other));
                if (Team) Minimum=std::min(Minimum,Distance(C,Best.Keeper[0]));
                if (Minimum>Gap) { Gap=Minimum; Best.Keeper[Team]=C; }
            }
        }
        return Best;
    }
}
