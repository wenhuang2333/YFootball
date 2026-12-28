#include "Match3D/KitPrint.h"
#include "Engine/Texture2D.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
THIRD_PARTY_INCLUDES_START
#include "Match3D/KitLettering.h"
THIRD_PARTY_INCLUDES_END

namespace MatchPrint
{
    // These are the same Engine fonts staged for Slate. The memory faces
    // retain a pointer to their backing data, so the buffers outlive Fonts.
    static TArray<uint8> ReadFont(const TCHAR* File)
    {
        TArray<uint8> Data;
        FFileHelper::LoadFileToArray(Data,*(FPaths::EngineContentDir()/TEXT("Slate/Fonts")/File));
        return Data;
    }
    UTexture2D* Make(const FString& Label, int32 Number)
    {
        check(IsInGameThread());
        static const TArray<uint8> Latin=ReadFont(TEXT("Roboto-BoldCondensed.ttf"));
        static const TArray<uint8> Fallback=ReadFont(TEXT("DroidSansFallback.ttf"));
        static const KitLettering::Fonts Fonts(Latin.GetData(),Latin.Num(),Fallback.GetData(),Fallback.Num());
        std::u32string Name;
        for (TCHAR C:Label.TrimStartAndEnd().ToUpper())
            if (C>=32 && Name.size()<64) Name+=char32_t(C);
        auto Pixels=Fonts.Print(Name,Number);
        if (Pixels.empty()) return nullptr;
        constexpr int32 N=KitLettering::Size;
        static_assert(sizeof(KitLettering::Pixel)==2);
        auto* Tex=UTexture2D::CreateTransient(N,N,PF_R8G8);
        if (!Tex) return nullptr;
        Tex->SRGB=false;
        Tex->NeverStream=true;
        Tex->Filter=TF_Trilinear;
        Tex->AddressX=TA_Clamp;
        Tex->AddressY=TA_Clamp;
        auto& Mips=Tex->GetPlatformData()->Mips;
        for (int32 Dim=N;Dim>=1;Dim/=2)
        {
            if (Dim<N)
            {
                Mips.Add(new FTexture2DMipMap(Dim,Dim,1));
                for (int32 Y=0;Y<Dim;++Y)
                    for (int32 X=0;X<Dim;++X)
                    {
                        const auto* P=Pixels.data()+4*Y*Dim+2*X;
                        auto Avg=[&](auto Channel)
                        {
                            return uint8((P[0].*Channel+P[1].*Channel+P[2*Dim].*Channel+P[2*Dim+1].*Channel+2)/4);
                        };
                        Pixels[Y*Dim+X]={Avg(&KitLettering::Pixel::Ink),Avg(&KitLettering::Pixel::Edge)};
                    }
            }
            auto& Data=Mips.Last().BulkData;
            Data.Lock(LOCK_READ_WRITE);
            FMemory::Memcpy(Data.Realloc(Dim*Dim*2),Pixels.data(),Dim*Dim*2);
            Data.Unlock();
        }
        Tex->UpdateResource();
        return Tex;
    }
}
