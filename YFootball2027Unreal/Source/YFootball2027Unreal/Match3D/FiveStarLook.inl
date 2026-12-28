#include "FiveStarExpression.h"
#include "Misc/Crc.h"
#include "Materials/MaterialInstanceDynamic.h"
// Included by PlayerAppearance.cpp. The regular look rotation stays independent
// so an unrelated card can never receive a fitted likeness by modulo.
namespace FiveStar
{
struct FBook
{
    struct FAlias
    {
        FString Player;
        FName Key;
    };
    TMap<FName,FMatchLook> Looks;
    TMultiMap<int32,FAlias> Aliases;
    TMap<FString,FName> Measurements;
    TMap<FString,FName> Names;
    static FString Pair(const FString& Name,const FString& Other)
    {
        return Name.TrimStartAndEnd().ToLower()+TEXT("|")+Other.TrimStartAndEnd().ToLower();
    }
    static FString Signature(const FString& Player,const FString& Position,int32 Height,int32 Weight)
    {
        return FString::Printf(TEXT("%s|%s|%d|%d"),*Player,*Position,Height,Weight);
    }
    bool Read()
    {
        FString Data;
        const FString File=FPaths::ProjectContentDir()/TEXT("PlayerPerformance/FiveStar.json");
        if(!FPaths::FileExists(File) || !FFileHelper::LoadFileToString(Data,*File))return false;
        TSharedPtr<FJsonObject> Root;
        auto Reader=TJsonReaderFactory<>::Create(Data);
        if(!FJsonSerializer::Deserialize(Reader,Root) || !Root)return false;
        const TArray<TSharedPtr<FJsonValue>>* Items=nullptr;
        if(!Root->TryGetArrayField(TEXT("profiles"),Items) || Items->IsEmpty())return false;
        const FString Folder=Root->GetStringField(TEXT("folder"));
        if(!Folder.StartsWith(TEXT("/Game/MatchPlayers/FiveStar/V")) || Folder.Contains(TEXT("..")))return false;
        TArray<TSharedPtr<FJsonValue>> All=*Items;
        const TArray<TSharedPtr<FJsonValue>>* Fictional=nullptr;
        if(Root->TryGetArrayField(TEXT("fictional"),Fictional))All.Append(*Fictional);
        // Additional current-season likenesses have no roster slot. Do not
        // resolve a historical card just because both names are the same.
        const int32 MainCount=All.Num();
        const TArray<TSharedPtr<FJsonValue>>* Additional=nullptr;
        if(Root->TryGetArrayField(TEXT("supplemental"),Additional))All.Append(*Additional);
        for(int32 Row=0;Row<All.Num();++Row)
        {
            const auto& Entry=All[Row]->AsObject();
            if(!Entry)return false;
            const FString Key=Entry->GetStringField(TEXT("id"));
            if(Key.Len()!=5 || (!Key.StartsWith(TEXT("FS")) && !Key.StartsWith(TEXT("FC"))) || !Key.Right(3).IsNumeric())return false;
            FMatchLook Style{};
            Style.Name=FName(*Key);
            if(Looks.Contains(Style.Name))return false;
            // Versions can advance per portrait, without cloning all the
            // unchanged meshes and textures into every close-up release.
            FString Edition,Directory=Folder;
            if(Entry->TryGetStringField(TEXT("portrait_version"),Edition))
            {
                if(Edition.Len()!=3 || !FChar::IsDigit(Edition[0]) ||
                    !FChar::IsDigit(Edition[1]) || !FChar::IsDigit(Edition[2]))return false;
                Directory=FString(TEXT("/Game/MatchPlayers/FiveStar/V"))+Edition;
            }
            Style.Portrait=Directory+TEXT("/")+Key;
            const auto& Shape=Entry->GetArrayField(TEXT("body_shape"));
            const auto& Skin=Entry->GetArrayField(TEXT("skin"));
            const auto& Scale=Entry->GetArrayField(TEXT("scales"));
            if(Shape.Num()!=6 || Skin.Num()!=3 || Scale.Num()!=3)return false;
            for(int32 I=0;I<6;++I)Style.Build[I]=FMath::Clamp(float(Shape[I]->AsNumber()),0.f,1.f);
            Style.PreviewSize=FVector(Scale[0]->AsNumber(),Scale[1]->AsNumber(),Scale[2]->AsNumber());
            // The body shader multiplies its own albedo by SkinTone.
            Style.Complexion=FLinearColor(Skin[0]->AsNumber()*1.86,Skin[1]->AsNumber()*2.73,Skin[2]->AsNumber()*3.5);
            Style.Hair=TEXT("Buzz");
            Style.HairColour=Style.Beard=FLinearColor(.022,.013,.01);
            Style.Zones=FLinearColor::Black;
            Style.Iris=FLinearColor(.14,.066,.03);
            Style.Upper=FLinearColor(.038,.034,.03);
            const FString CN=Entry->GetStringField(TEXT("name_cn"));
            const FString SignatureKey=Signature(CN,Entry->GetStringField(TEXT("pos")),
                    int32(Entry->GetNumberField(TEXT("height_cm"))),int32(Entry->GetNumberField(TEXT("weight_kg"))));
            if(Measurements.Contains(SignatureKey))return false;
            Measurements.Add(SignatureKey,Style.Name);
            const FString EN=Entry->GetStringField(TEXT("name_en"));
            const auto PosKey=Pair(EN,Entry->GetStringField(TEXT("pos")));
            const auto NameKey=Pair(EN,CN);
            if(EN.IsEmpty() || Names.Contains(PosKey) || Names.Contains(NameKey))return false;
            Names.Add(PosKey,Style.Name);
            if(Row<MainCount)Names.Add(NameKey,Style.Name);
            // Older roster rows sometimes omit the Latin name.
            // A bare numeric key is ambiguous across starter and league rosters.
            for(const auto& A:Entry->GetArrayField(TEXT("aliases")))
            {
                const auto& Alias=A->AsObject();
                if(!Alias)return false;
                FAlias AliasEntry{Alias->GetStringField(TEXT("name_cn")),Style.Name};
                Aliases.Add(int32(Alias->GetNumberField(TEXT("source_id"))),AliasEntry);
            }
            Looks.Add(Style.Name,MoveTemp(Style));
        }
        UE_LOG(LogTemp,Display,TEXT("FiveStar catalog profiles=%d bindings=%d fictional=%d supplemental=%d"),Items->Num(),Aliases.Num()-(MainCount-Items->Num()),MainCount-Items->Num(),All.Num()-MainCount);
        return true;
    }
};
const FBook& Current()
{
    static const FBook Instance=[](){FBook Result;if(!Result.Read())return FBook{};return Result;}();
    return Instance;
}
}
FName FMatchLook::FromRoster(int32 Id,const FString& Player,const FString& Position,float HeightM,float WeightKg)
{
    if(Id<=0 || Player.IsEmpty())return NAME_None;
    const auto& Book=FiveStar::Current();
    for(auto It=Book.Aliases.CreateConstKeyIterator(Id);It;++It)
        if(It.Value().Player==Player)return It.Value().Key;
    // Server cards may carry different IDs. Require all four fields to agree.
    return Book.Measurements.FindRef(FiveStar::FBook::Signature(Player,Position,
        FMath::RoundToInt(HeightM*100.f),FMath::RoundToInt(WeightKg)));
}

FName FMatchLook::FromCard(const FFootballPlayerCard& Card)
{
    if(Card.Star!=5)return NAME_None;
    const auto& Book=FiveStar::Current();
    if(!Card.NameEN.TrimStartAndEnd().IsEmpty())
    {
        if(const FName* Key=Book.Names.Find(FiveStar::FBook::Pair(Card.NameEN,Card.Pos)))return *Key;
        if(const FName* Key=Book.Names.Find(FiveStar::FBook::Pair(Card.NameEN,Card.NameCN)))return *Key;
    }
    return FromRoster(Card.Id,Card.NameCN,Card.Pos,Card.HeightCm*.01f,Card.WeightKg);
}

void FMatchFace::BindPortrait(USkeletalMeshComponent* Portrait)
{
    EyeKeys.Reset();
    PortraitSeed=0;
    PortraitFinish.Reset();
    LastTension=FLinearColor(-1.f,-1.f,-1.f,0.f);
    if(!Portrait || !Portrait->GetSkeletalMeshAsset())return;
    PortraitSeed=FCrc::StrCrc32(*Portrait->GetSkeletalMeshAsset()->GetName());
    Portrait->EmptyOverrideMaterials();
    Portrait->ClearMorphTargets();
    for(const auto& Key:Portrait->GetSkeletalMeshAsset()->GetMorphTargets())
    {
        if(!Key)continue;
        const FString Name=Key->GetName();
        const int32 Start=Name.Find(TEXT("FS_"),ESearchCase::CaseSensitive,ESearchDir::FromEnd);
        if(Start!=INDEX_NONE)EyeKeys.Add(FName(*Name.Mid(Start)),Key->GetFName());
    }
    if(EyeKeys.Contains(TEXT("FS_Exhale")))
        PortraitFinish=Portrait->CreateDynamicMaterialInstance(0);
}
void FMatchFace::Express(USkeletalMeshComponent* Portrait,float Clock,float Effort,float Smile,float Gaze,bool Showcase,float Pitch,float Contact) const
{
    if(EyeKeys.IsEmpty() || !Portrait || !Style || Style->Portrait.IsEmpty())return;
    const auto Pose=FiveStarMotion::Evaluate(PortraitSeed,Clock,Effort,Smile,Gaze,Pitch,Contact,Showcase);
    const auto Drive=[&](FName Key,float Value){
        if(const FName* Channel=EyeKeys.Find(Key))Portrait->SetMorphTarget(*Channel,FMath::Clamp(Value,0.f,1.f),true);
    };
    Drive(TEXT("FS_Blink"),Pose.Blink);
    Drive(TEXT("FS_Smile"),Pose.Smile);
    Drive(TEXT("FS_Jaw"),Pose.Jaw);
    Drive(TEXT("FS_Brow"),Pose.Brow);
    Drive(TEXT("FS_Focus"),Pose.Focus);
    Drive(TEXT("FS_Left"),Pose.Left);
    Drive(TEXT("FS_Right"),Pose.Right);
    Drive(TEXT("FS_Up"),Pose.Up);
    Drive(TEXT("FS_Down"),Pose.Down);
    Drive(TEXT("FS_Press"),Pose.Press);
    Drive(TEXT("FS_Exhale"),Pose.Exhale);
    if(auto* Material=PortraitFinish.Get())
    {
        const FLinearColor Tension(Pose.Brow,Pose.Smile,Pose.Focus,0.f);
        if(!LastTension.Equals(Tension,.024f))
        {
            Material->SetVectorParameterValue(TEXT("FS_Tension"),Tension);
            LastTension=Tension;
        }
    }
    Portrait->UpdateFollowerComponent();
    Portrait->MarkRenderDynamicDataDirty();
}
