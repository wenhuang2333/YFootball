#include "Match3D/MatchStrip.h"
#include "Match3D/KitSelection.h"
#include "Data/FootballTypes.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace MatchStrips
{
    using namespace KitSelection;
    struct FEntry
    {
        FMatchStrip Strip;
        Swatch Sample;
    };
    RGB Channels(FColor C) { return {float(C.R),float(C.G),float(C.B)}; }
    FLinearColor Colour(RGB C) { return FLinearColor::FromSRGBColor(FColor(uint8(C.R),uint8(C.G),uint8(C.B))); }

    struct FCatalog
    {
        TMap<FString,FString> Names;
        TMap<FString,FEntry> Styles;
        FCatalog()
        {
            FString S;
            TSharedPtr<FJsonObject> Root;
            if (!FFileHelper::LoadFileToString(S,*(FPaths::ProjectContentDir()/TEXT("PlayerPerformance/MatchKits.json"))) ||
                !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(S),Root) || !Root) return;
            for (const auto& Item : Root->Values)
            {
                const auto& Obj = Item.Value->AsObject();
                if (!Obj) continue;
                const auto Read = [&](const TCHAR* Field){return FColor::FromHex(Obj->GetStringField(Field));};
                FEntry E;
                E.Strip.Key=Item.Key;
                E.Strip.Colour=FLinearColor::FromSRGBColor(Read(TEXT("base")));
                E.Strip.Ink=FLinearColor::FromSRGBColor(Read(TEXT("ink")));
                E.Strip.Trim=FLinearColor::FromSRGBColor(Read(TEXT("trim")));
                E.Sample={Channels(Read(TEXT("chest"))),Channels(Read(TEXT("back"))),Channels(Read(TEXT("shorts")))};
                Styles.Add(E.Strip.Key,E);
                FString Id;
                if (Obj->TryGetStringField(TEXT("team"),Id))
                    for (const TCHAR* Field : {TEXT("cn"),TEXT("en")})
                    {
                        FString Alias;
                        if (Obj->TryGetStringField(Field,Alias) && !Alias.IsEmpty()) Names.Add(Alias.ToLower(),Id);
                    }
            }
        }
    };
    const FCatalog& Get() { static const FCatalog Catalog; return Catalog; }
    struct FOptions
    {
        std::vector<Swatch> Samples;
        TArray<FMatchStrip> Styles;
        FOptions(const FString& Id,bool Visitor)
        {
            auto Add=[&](const FString& Key)
            {
                if (const auto* E=Get().Styles.Find(Key))
                {
                    Samples.push_back(E->Sample);
                    Styles.Add(E->Strip);
                }
            };
            for (const TCHAR* Code = (Visitor?TEXT("AHT"):TEXT("HAT")) ; *Code; ++Code)
                Add(FString::Printf(TEXT("K_%s_%c"),*Id,*Code));
            if (Styles.IsEmpty())
            {
                Add(Visitor ? TEXT("K_red_H") : TEXT("K_blue_H"));
                Add(Visitor ? TEXT("K_blue_H") : TEXT("K_red_H"));
            }
        }
    };
}

FString FMatchStrip::Club(const FFootballClubInfo& Info)
{
    if (!Info.TeamIdStr.IsEmpty()) return Info.TeamIdStr;
    const auto& Names=MatchStrips::Get().Names;
    if (const FString* Id=Names.Find(Info.NameEN.ToLower())) return *Id;
    return Names.FindRef(Info.NameCN.ToLower());
}

bool FMatchStrip::Select(const FString& First,const FString& Second,bool FirstVisiting,FMatchStrip& One,FMatchStrip& Two)
{
    const MatchStrips::FOptions H(FirstVisiting ? Second : First,false), A(FirstVisiting ? First : Second,true);
    One=Two=FMatchStrip();
    if (H.Styles.IsEmpty() || A.Styles.IsEmpty()) return false;
    const auto Pair=KitSelection::Choose(H.Samples,A.Samples);
    auto& Host=FirstVisiting ? Two : One;
    auto& Visitor=FirstVisiting ? One : Two;
    Host=H.Styles[Pair.Home];
    Visitor=A.Styles[Pair.Away];
    Host.Keeper=MatchStrips::Colour(Pair.Keeper[0]);
    Visitor.Keeper=MatchStrips::Colour(Pair.Keeper[1]);
    return true;
}
