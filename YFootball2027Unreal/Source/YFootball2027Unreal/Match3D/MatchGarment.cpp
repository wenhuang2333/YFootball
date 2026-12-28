#include "Match3D/FootballPlayerActor.h"
#include "Match3D/KitPrint.h"
#include "Match3D/MatchStrip.h"
#include "Match3D/MatchPoseMesh.h"
#include "Animation/MorphTarget.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"

namespace MatchGarment
{
    template<class T> T* Piece(const FString& Name)
    {
        const FString Path=TEXT("/Game/MatchPlayers/MatchKits/V001/")+Name;
        if (!FPackageName::DoesPackageExist(Path)) return nullptr;
        return LoadObject<T>(nullptr,*(Path+TEXT(".")+Name));
    }
    FName Family(FName Name)
    {
        const FString S=Name.ToString();
        for (const TCHAR* Prefix:{TEXT("MT_"),TEXT("Cloth_"),TEXT("PSD_")})
        {
            const int32 At=S.Find(Prefix,ESearchCase::CaseSensitive,ESearchDir::FromEnd);
            if (At!=INDEX_NONE) return FName(*S.Mid(At));
        }
        return NAME_None;
    }
}

void AFootballPlayerActor::ResetGarment()
{
    if (Garment)
    {
        Garment->SetVisibility(false);
        Garment->SetLeaderPoseComponent(nullptr);
        Garment->EmptyOverrideMaterials();
        Garment->SetSkeletalMeshAsset(nullptr);
        const int32 Index=Athlete->GetMaterialIndex(TEXT("Kit"));
        if (Index!=INDEX_NONE) Athlete->ShowMaterialSection(Index,Index,true,0);
    }
    Fabric=nullptr;
    Apparel.Reset();
    GarmentCurves.Reset();
    CurveNames.Reset();
    PrintedName.Reset();
    NumberOverride=-1;
}

void AFootballPlayerActor::Dress(const FMatchStrip& Strip,const FString& Label,int32 Number)
{
    SetPresentationNumber(Number);
    if (OfficialRole!=INDEX_NONE || !Athlete || Variants.Num()!=4 || Strip.Key.IsEmpty()) return;
    auto* Plate=MatchGarment::Piece<UTexture2D>(Strip.Key);
    if (!Plate) return;
    TArray<TObjectPtr<USkeletalMesh>> Complete;
    for (int32 L=0;L<4;++L)
    {
        auto* Part=MatchGarment::Piece<USkeletalMesh>(FString::Printf(TEXT("%s001Match_LOD%d"),Keeper?TEXT("Keeper"):TEXT("Field"),L));
        if (!Part || Part->GetSkeleton()!=Variants[L]->GetSkeleton() || Part->GetMaterials().Num()!=1) return;
        Complete.Add(Part);
    }
    auto* Print=MatchPrint::Make(Label,Number);
    if (!Print) return;
    auto* Material=Complete[0]->GetMaterials()[0].MaterialInterface.Get();
    if (!Material) return;
    Fabric=UMaterialInstanceDynamic::Create(Material,this);
    if (!Fabric) return;
    Apparel=MoveTemp(Complete);
    PrintedName=Label;
    Fabric->SetTextureParameterValue(TEXT("Plate"),Plate);
    Fabric->SetTextureParameterValue(TEXT("Lettering"),Print);
    const auto Dye=Strip.Keeper;
    const auto KeeperInk=Dye.GetLuminance()>.33f ? FLinearColor(.006f,.009f,.019f) : FLinearColor::White;
    Fabric->SetVectorParameterValue(TEXT("Ink"),Keeper?KeeperInk:Strip.Ink);
    Fabric->SetVectorParameterValue(TEXT("Trim"),Keeper?KeeperInk:Strip.Trim);
    Fabric->SetVectorParameterValue(TEXT("KeeperDye"),Dye);
    Fabric->SetScalarParameterValue(TEXT("IsKeeper"),Keeper?1.f:0.f);
    Fabric->SetScalarParameterValue(TEXT("Wetness"),FMath::Max(0.f,CurrentDampness));
    if (!Garment)
    {
        Garment=NewObject<UMatchPoseMesh>(this);
        Garment->SetupAttachment(Athlete);
        Garment->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Garment->SetGenerateOverlapEvents(false);
        Garment->SetCanEverAffectNavigation(false);
        Garment->RegisterComponent();
        Garment->SetComponentTickEnabled(false);
    }
    FitGarment();
    PublishGarment();
    UE_LOG(LogTemp,Display,TEXT("MatchKit %s player=%s number=%d keeper=%d"),*Strip.Key,*Label,Number,int(Keeper));
}

void AFootballPlayerActor::FitGarment()
{
    if (!Fabric || !Garment) return;
    const int32 L=FMath::Max(0,Detail);
    const int32 Index=Athlete->GetMaterialIndex(TEXT("Kit"));
    if (!Apparel.IsValidIndex(L)) {Garment->SetVisibility(false);return;}
    if (Garment->GetSkeletalMeshAsset()!=Apparel[L])
    {
        Garment->SetLeaderPoseComponent(nullptr);
        Garment->SetSkeletalMeshAsset(Apparel[L]);
        Garment->SetMaterial(0,Fabric);
        Garment->SetVisibleInRayTracing(L<2);
        Garment->SetLeaderPoseComponent(Athlete,true,false);
        Garment->SetRelativeTransform(FTransform::Identity);
        CurveNames.Reset();
        GarmentCurves.Reset();
        TMap<FName,FName> FromBody;
        for (const auto& M:Variants[L]->GetMorphTargets())
            if (M) FromBody.Add(MatchGarment::Family(M->GetFName()),M->GetFName());
        for (const auto& M:Apparel[L]->GetMorphTargets())
        {
            if (!M) continue;
            const FName Key=MatchGarment::Family(M->GetFName());
            if (!Key.IsNone())
                if (const auto* Src=FromBody.Find(Key)) CurveNames.Add(M->GetFName(),*Src);
        }
    }
    // The legacy mesh is still a fallback for portraits, officials and
    // incomplete installs. Never draw two layers on the same skin.
    if (Index!=INDEX_NONE) Athlete->ShowMaterialSection(Index,Index,false,0);
    Garment->SetVisibility(true);
}

void AFootballPlayerActor::PublishGarment()
{
    if (!Fabric || !Garment || !Garment->IsVisible()) return;
    const auto& Weights=Athlete->GetMorphTargetCurves();
    for (const auto& Pair:CurveNames)
        GarmentCurves.FindOrAdd(Pair.Key)=Weights.FindRef(Pair.Value);
    Garment->ApplyAnimationCurvesToComponent(nullptr,&GarmentCurves);
    Garment->MarkRenderDynamicDataDirty();
}
