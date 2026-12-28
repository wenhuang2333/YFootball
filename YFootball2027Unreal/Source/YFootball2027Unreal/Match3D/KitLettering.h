#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>
#include <ft2build.h>
#include FT_FREETYPE_H

// The name and number share one per-player, two-channel coverage map.
// This file also runs unchanged in the offline print proof.
namespace KitLettering
{
    constexpr int Size=512;
    struct Pixel { uint8_t Ink, Edge; };
    using Image=std::vector<Pixel>;

    struct Fonts
    {
        FT_Library Library{};
        FT_Face Roman{}, CJK{};
        Fonts(const unsigned char* Latin,long LatinBytes,const unsigned char* Fallback,long FallbackBytes)
        {
            if (FT_Init_FreeType(&Library)) return;
            if (LatinBytes>0) FT_New_Memory_Face(Library,Latin,LatinBytes,0,&Roman);
            if (FallbackBytes>0) FT_New_Memory_Face(Library,Fallback,FallbackBytes,0,&CJK);
        }
        Fonts(const Fonts&)=delete;
        Fonts& operator=(const Fonts&)=delete;
        ~Fonts()
        {
            if (CJK) FT_Done_Face(CJK);
            if (Roman) FT_Done_Face(Roman);
            if (Library) FT_Done_FreeType(Library);
        }
        FT_Face Face(char32_t C) const
        {
            if (Roman && FT_Get_Char_Index(Roman,C)) return Roman;
            if (CJK && FT_Get_Char_Index(CJK,C)) return CJK;
            return Roman;
        }
        bool Row(Image& Out,const std::u32string& Text,bool Digits) const
        {
            if (Text.empty()) return true;
            if (!Roman) return false;
            const int Px=Digits?381:77;
            FT_Set_Pixel_Sizes(Roman,0,Px);
            if (CJK) FT_Set_Pixel_Sizes(CJK,0,63);
            const int Spacing=Digits?4:3;
            int Width=0, Top=0, Bottom=0;
            for (auto Ch:Text)
            {
                auto F=Face(Ch);
                if (FT_Load_Char(F,Ch,FT_LOAD_DEFAULT)) return false;
                const auto& M=F->glyph->metrics;
                Width+=int(F->glyph->advance.x>>6)+Spacing;
                Top=std::max(Top,int(M.horiBearingY>>6));
                Bottom=std::max(Bottom,int((M.height-M.horiBearingY)>>6));
            }
            Width-=Spacing;
            if (Width<=0 || Top+Bottom<=0) return false;
            float XScale=std::min(1.f,(Digits?382.f:432.f)/Width);
            float YScale=(Digits?310.f:68.f)/(Top+Bottom);
            if (!Digits) YScale=std::min(YScale,1.10f);
            float Cursor=.5f*(Size-Width*XScale);
            for (auto Ch:Text)
            {
                auto F=Face(Ch);
                if (FT_Load_Char(F,Ch,FT_LOAD_RENDER)) return false;
                const auto* G=F->glyph;
                const auto& Map=G->bitmap;
                const int Left=int(std::round(Cursor+G->bitmap_left*XScale));
                const int Y0=(Digits?144:23)+int(std::round((Top-G->bitmap_top)*YScale));
                const int W=int(std::round(Map.width*XScale)), H=int(std::round(Map.rows*YScale));
                for (int I=0;I<W;++I)
                {
                    const int X=I+Left;
                    if (X<0 || X>=Size) continue;
                    const float U=(X-256)/216.f;
                    const int Arc=Digits?0:int(20*U*U);
                    const int SX=std::min(int(Map.width)-1,int((I+.5f)/XScale));
                    for (int J=0;J<H;++J)
                    {
                        const int Y=Y0+J+Arc;
                        if (Y<0 || Y>=Size) continue;
                        const int SY=std::min(int(Map.rows)-1,int((J+.5f)/YScale));
                        auto& P=Out[Y*Size+X];
                        P.Ink=std::max(P.Ink,Map.buffer[SY*Map.pitch+SX]);
                    }
                }
                Cursor+=((G->advance.x>>6)+Spacing)*XScale;
            }
            return true;
        }
        Image Print(const std::u32string& Name,int Number) const
        {
            if (Number<1 || Number>99) return {};
            Image Out(Size*Size);
            std::u32string Digits;
            if (Number>9) Digits+=char32_t('0'+Number/10);
            Digits+=char32_t('0'+Number%10);
            if (!Row(Out,Digits,true)) return {};
            Row(Out,Name,false);
            // Grow only edge pixels. Keep the opening of condensed glyphs clear.
            for (int Y=4;Y<Size-4;++Y)
                for (int X=4;X<Size-4;++X)
                {
                    const int Index=Y*Size+X;
                    const auto Ink=Out[Index].Ink;
                    if (!Ink || (Out[Index-1].Ink && Out[Index+1].Ink && Out[Index-Size].Ink && Out[Index+Size].Ink)) continue;
                    const int R=Y<129?2:4;
                    for (int I=-R;I<=R;++I)
                        for (int J=-R;J<=R;++J)
                            if (I*I+J*J<=R*R)
                            {
                                auto& Edge=Out[Index+J*Size+I].Edge;
                                Edge=std::max(Edge,Ink);
                            }
                }
            return Out;
        }
    };
}
