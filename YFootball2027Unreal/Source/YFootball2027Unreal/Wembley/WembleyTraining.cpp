#include "WembleyTraining.h"
#include "WembleyLife.h"
#include "WembleyFrame.h"
#include "Match3D/PlayerMotionBank.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "ReferenceSkeleton.h"

namespace WembleyDrills
{
    // Centimetres in the independent academy world. Forward on the shared FBX is +Y.
    struct FTrack { double X,Y,Offset; int32 Pairs; };
    constexpr FTrack Ovals[2]={{4220.,2525.,0.,7},{3620.,2265.,-9400.,6}};
    constexpr double Lane=107.;
    constexpr double PairOffset[7]={0.,-.156,2.991,2.829,1.42,-1.521,-1.73};
    constexpr double Heights[10]={.984,1.014,.953,.977,1.023,.968,1.007,.961,.991,1.034};
    constexpr int32 Numbers[14]={8,21,14,17,6,25,4,12,23,15,2,19,26,10};
    const FLinearColor Skins[]={{.663f,.430f,.331f},{.295f,.163f,.101f},{.496f,.283f,.186f},
                               {.191f,.097f,.058f},{.741f,.523f,.397f},{.404f,.213f,.142f}};
    const FLinearColor Dyes[]={{.033f,.013f,.006f},{.022f,.014f,.011f},
                               {.145f,.081f,.037f},{.049f,.026f,.016f}};
    const FLinearColor Tops[]={{.052f,.198f,.432f},{.716f,.051f,.044f},
                               {.798f,.811f,.815f},{.098f,.328f,.359f}};
#include "WembleyTrainingContact.inl"
    struct FStud { int32 Bone; FVector Point; };
    struct FFit
    {
        TWeakObjectPtr<USkeletalMesh> Mesh;
        FFootballRigBinding Binding;
        TArray<FStud> Studs;
        int32 Chest=INDEX_NONE,Neck=INDEX_NONE;
        bool Set(USkeletalMesh* Asset, int32 Detail)
        {
            if(!Asset || !Binding.Init(Asset->GetRefSkeleton()))return false;
            Mesh=Asset;
            const FReferenceSkeleton& Ref=Asset->GetRefSkeleton();
            Chest=Ref.FindBoneIndex(TEXT("spine_01"));
            Neck=Ref.FindBoneIndex(TEXT("neck_01"));
            if(Chest<0 || Neck<0)return false;
            const int32 Joints[4]={
                Ref.FindBoneIndex(TEXT("foot_l")), Ref.FindBoneIndex(TEXT("ball_l")),
                Ref.FindBoneIndex(TEXT("foot_r")), Ref.FindBoneIndex(TEXT("ball_r"))
            };
            for(int32 I=0;I<4;++I)
            {
                const int32 Bone=Joints[I];
                if(Bone<0)return false;
                FTransform Rest=FTransform::Identity;
                for(int32 N=Bone;N>=0;N=Ref.GetParentIndex(N))Rest=Rest*Ref.GetRefBonePose()[N];
                for(const FContactTip& Tip:ContactTips)
                {
                    if(Tip.Detail!=Detail || Tip.Joint!=I)continue;
                    Studs.Add({Bone,Rest.InverseTransformPosition(FVector(Tip.X,Tip.Y,Tip.Z))});
                }
            }
            if(Studs.Num()<12)return false;
            return true;
        }
    };

    struct FRunner
    {
        TWeakObjectPtr<UPoseableMeshComponent> Body;
        TWeakObjectPtr<USkeletalMeshComponent> Hair;
        TArray<TWeakObjectPtr<UMaterialInstanceDynamic>> Fabric;
        int32 Track=0,Pair=0,Kit=0,Face=0,Detail=-1;
        double Scale=1.,Phase=0.,Offset=0.,Drift=0.;
        float Damp=-1.f;
        bool Enrolled=false,Known=false;
    };

    // Shift just enough to clear turf or a line. Leave both boots clear on flight frames.
    double Surface(const FVector& P,double Y0)
    {
        const double X=FMath::Abs(P.X),Y=FMath::Abs(P.Y-Y0);
        double D=X;
        if(Y<2022.)D=FMath::Min(D,FMath::Abs(X-3600.));
        if(X>3594.)D=FMath::Min(D,FMath::Abs(Y-2016.));
        if(X<3606.)D=FMath::Min(D,FMath::Abs(FMath::Sqrt(FMath::Square(X-4150.)+Y*Y)-915.));
        if(Y<14.)D=FMath::Min(D,FMath::Abs(X-4150.));
        return .09+1.11*(1.-FMath::SmoothStep(8.,15.,D));
    }

    template<typename T> T* Part(AWembleyLife& Site,USceneComponent* Parent)
    {
        T* C=NewObject<T>(&Site,NAME_None,RF_Transient);
        C->SetupAttachment(Parent);
        C->SetMobility(EComponentMobility::Movable);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetCanEverAffectNavigation(false);
        C->SetGenerateOverlapEvents(false);
        C->SetVisibleInRayTracing(false);
        C->SetVisibility(false);
        return C;
    }

    void KitColour(FRunner& R)
    {
        auto* B=R.Body.Get();
        R.Fabric.Reset();
        R.Damp=-1.f;
        const FLinearColor Tone=Skins[R.Face%6],Shade=Dyes[(R.Face+2)%4];
        auto SurfaceFor=[&](FName Slot)->UMaterialInstanceDynamic*
        {
            const int32 Index=B->GetMaterialIndex(Slot);
            if(Index==INDEX_NONE)return nullptr;
            auto* M=B->CreateDynamicMaterialInstance(Index);
            if(M)R.Fabric.Add(M);
            return M;
        };
        if(auto* Kit=SurfaceFor(TEXT("Kit")))
        {
            Kit->SetVectorParameterValue(TEXT("Club"),Tops[(R.Pair/2+R.Track*2)%4]);
            Kit->SetScalarParameterValue(TEXT("Squad"),float(Numbers[R.Kit]));
        }
        for(FName Name:{FName(TEXT("Skin")),FName(TEXT("Complexion"))})
            if(auto* M=SurfaceFor(Name))
            {
                M->SetVectorParameterValue(TEXT("SkinTone"),Tone);
                if(Name==TEXT("Complexion"))M->SetVectorParameterValue(TEXT("BeardTint"),Shade);
            }
        if(auto* M=SurfaceFor(TEXT("Hair")))M->SetVectorParameterValue(TEXT("HairTone"),Shade);
        auto* Hair=R.Hair.Get();
        if(auto* M=Hair->CreateDynamicMaterialInstance(0))
        {
            M->SetVectorParameterValue(TEXT("HairTone"),Shade);
            if(R.Detail<2)M->SetVectorParameterValue(TEXT("SkinTone"),Tone);
            R.Fabric.Add(M);
            for(int32 I=1;I<Hair->GetNumMaterials();++I)Hair->SetMaterial(I,M);
        }
    }

    void Lean(TArray<FTransform>& P,const FFit& Fit,double Slope,double Glance)
    {
        // Lean from the spine into the bend. No view-dependent look-at or root skew.
        const FQuat Turn(FVector::RightVector,-Slope);
        const FVector Centre=P[Fit.Chest].GetLocation();
        for(int32 I=Fit.Chest;I<P.Num();++I)
        {
            if(!Fit.Binding.Joints[I].Upper)continue;
            auto& Bone=P[I];
            Bone.SetLocation(Centre+Turn.RotateVector(Bone.GetLocation()-Centre));
            Bone.SetRotation((Turn*Bone.GetRotation()).GetNormalized());
        }
        const FQuat Head(FVector::UpVector,Glance);
        const FVector Pivot=P[Fit.Neck].GetLocation();
        for(int32 I=Fit.Neck;I<P.Num();++I)
        {
            int32 N=I;
            while(N>Fit.Neck)N=Fit.Binding.Joints[N].Parent;
            if(N!=Fit.Neck)continue;
            auto& Bone=P[I];
            Bone.SetLocation(Pivot+Head.RotateVector(Bone.GetLocation()-Pivot));
            Bone.SetRotation((Head*Bone.GetRotation()).GetNormalized());
        }
    }
}

struct FWembleyTrainingState
{
    TWeakObjectPtr<AWembleyLife> Owner;
    WembleyDrills::FFit Fits[4];
    TWeakObjectPtr<USkeletalMesh> Grooms[5];
    TArray<WembleyDrills::FRunner> Runners;
    TArray<TWeakObjectPtr<UMaterialInstanceDynamic>> Surfaces;
    double Clock[2]={0.,0.},Omega[2]={0.,0.};
    int32 Active[2]={0,0},Period=-1;
    FLinearColor Season=FLinearColor(-1,-1,-1),Weather=FLinearColor(-1,-1,-1);
    bool Failed=false;
};

void FWembleyTraining::Init(AWembleyLife& Site,const FWembleyFrame& Frame)
{
    using namespace WembleyDrills;
    if(!Frame.bPark || State || !Site.bTraining)return;
#if !UE_BUILD_SHIPPING
    if(FParse::Param(FCommandLine::Get(),TEXT("WemNoTraining")) ||
       FParse::Param(FCommandLine::Get(),TEXT("WemQuiet"))) return;
#endif
    // A prior version of the map can be opened without changing its source.
    if(Site.TrainingRigs.IsEmpty())return;
    auto GetRig=[&](const FString& Name)->USkeletalMesh*
    {
        const auto* V=Site.TrainingRigs.Find(Name);
        return V?V->Get():nullptr;
    };
    TSharedPtr<FWembleyTrainingState> NewSession=MakeShared<FWembleyTrainingState>();
    auto& T=*NewSession;
    T.Owner=&Site;
    for(int32 I=0;I<4;++I)
    {
        T.Grooms[I]=GetRig(FString::Printf(TEXT("Groom%d"),I));
        if(!T.Grooms[I].IsValid() || !T.Fits[I].Set(GetRig(FString::Printf(TEXT("Body%d"),I)),I))
        {
            UE_LOG(LogTemp,Error,TEXT("WEM TRAIN invalid body or groom %d"),I);
            return;
        }
    }
    T.Grooms[4]=GetRig(TEXT("GroomFar"));
    const auto& Bank=FPlayerMotionBank::Get();
    if(!T.Grooms[4].IsValid() || !Bank.Find(TEXT("StrideJog0")) || !Bank.Find(TEXT("StrideWalk0")) || !Bank.Find(TEXT("StrideSprint0")))
    {
        UE_LOG(LogTemp,Error,TEXT("WEM TRAIN missing gait or distant hair"));
        return;
    }
    for(const TCHAR* Key:{TEXT("SG_DrillOutdoor"),TEXT("SG_DrillHall")})
    {
        UStaticMesh* Mesh=Site.Mesh(Key);
        if(!Mesh)return;
        auto* C=Part<UStaticMeshComponent>(Site,Site.GetRootComponent());
        C->SetStaticMesh(Mesh);
        C->SetCullDistance(33000.f);
        C->SetCastShadow(true);
        C->RegisterComponent();
        for(int32 I=0;I<Mesh->GetStaticMaterials().Num();++I)
        {
            const FString Name=FString::Printf(TEXT("Train_%s_%d"),Key,I);
            auto* MI=Site.Material(Name);
            if(!MI)return;
            if(auto* M=C->CreateDynamicMaterialInstance(I,MI)) T.Surfaces.Add(M);
        }
        C->SetVisibility(true);
    }
    for(int32 Zone=0;Zone<2;++Zone)
        for(int32 I=0;I<Ovals[Zone].Pairs*2;++I)
        {
            auto& R=T.Runners.AddDefaulted_GetRef();
            R.Track=Zone;
            R.Pair=I/2;
            R.Kit=I;
            R.Face=I*5+Zone*3;
            R.Scale=Heights[(I+Zone*7)%10];
            R.Phase=FMath::Frac(.113+I*.61727+Zone*.419);
            R.Drift=I*1.389+Zone;
            R.Offset=(Zone?0.:UE_DOUBLE_PI)-.103+PairOffset[R.Pair]+(I%2?.018:-.014);
        }
    State=NewSession;
    UE_LOG(LogTemp,Display,TEXT("WEM TRAIN ready body=4 groom=5 slots=%d surfaces=%d"),T.Runners.Num(),T.Surfaces.Num());
}

int32 FWembleyTraining::Count() const
{
    return State?State->Active[0]+State->Active[1]:0;
}

void FWembleyTraining::Update(const FWembleyFrame& F)
{
    using namespace WembleyDrills;
    if(!State || State->Failed || !State->Owner.IsValid())return;
    auto& T=*State;
    auto& Site=*T.Owner.Get();
    const FLinearColor Season(F.Night,F.Wet,F.Snow), Weather(F.Wind,F.Clouds,F.Rain);
    if(!Season.Equals(T.Season) || !Weather.Equals(T.Weather) || T.Period!=F.Period)
    {
        for(const auto& M:T.Surfaces)if(M.IsValid())
        {
            M->SetVectorParameterValue(TEXT("Season"),Season);
            M->SetVectorParameterValue(TEXT("Weather"),Weather);
            M->SetScalarParameterValue(TEXT("Period"),float(F.Period));
        }
        T.Season=Season;
        T.Weather=Weather;
        T.Period=F.Period;
    }

    // Keep both lanes of a pair together while easing the pace into a shower or a turn.
    constexpr int32 Outdoor[]={5,4,7,5,3},Hall[]={2,3,4,4,3};
    constexpr double Pace[]={344.,380.,419.,366.,309.};
    const int32 Slot=FMath::Clamp(F.Period,0,4);
    const bool Snow=F.Snow>.42f,Rain=F.Rain>.46f,Wind=F.Wind>.7f;
    const int32 Pairs[]={Snow?0:FMath::Max(2,Outdoor[Slot]-(Rain?2:Wind?1:0)),
                         FMath::Min(Ovals[1].Pairs,Hall[Slot]+(Snow?2:Rain?1:0))};
    const double Dt=F.Dt;
    for(int32 Z=0;Z<2;++Z)
    {
        const double Rate=Z?.95:(1.-.12*F.Rain-.06*FMath::Max(0.,double(F.Wind)-.4));
        const double Target=Pace[Slot]*Rate/Ovals[Z].X;
        T.Omega[Z]=T.Omega[Z]>0.?FMath::Lerp(T.Omega[Z],Target,1.-FMath::Exp(-1.8*Dt)):Target;
        T.Clock[Z]=FMath::Fmod(T.Clock[Z]+T.Omega[Z]*Dt,2.*UE_DOUBLE_PI);
    }
    FVector Forward=FVector::ZeroVector;
    if(auto* PC=Site.GetWorld()->GetFirstPlayerController())
    {
        FVector Eye;
        FRotator View;
        PC->GetPlayerViewPoint(Eye,View);
        Forward=View.Vector();
    }
    int32 Active[2]={0,0};
    for(auto& R:T.Runners)
    {
        const int32 Z=R.Track;
        const auto& Track=Ovals[Z];
        const double LaneOffset=R.Kit%2?Lane:-Lane;
        const double A=Track.X+LaneOffset,B=Track.Y+LaneOffset;
        const double Deviation=.53*F.Time+R.Drift;
        const double Angle=T.Clock[Z]+R.Offset+.005*FMath::Sin(Deviation);
        const double AngularSpeed=T.Omega[Z]+.00265*FMath::Cos(Deviation);
        const double S=FMath::Sin(Angle),C=FMath::Cos(Angle);
        const FVector Location(A*S,Track.Offset-B*C,0.),Tangent(A*C,B*S,0.);
        const double Distance=FVector::Dist(Location,F.Eye);
        const bool Wanted=R.Pair<Pairs[Z];
        // A change of session never teleports a runner in front of a nearby spectator.
        if(!R.Known || Distance>7000. || FVector::DotProduct(Location-F.Eye,Forward)<-120.)
        {
            R.Enrolled=Wanted;
            R.Known=true;
        }
        const double Arc=Tangent.Size();
        const double Speed=AngularSpeed*Arc;
        FStrideBlend Gait;
        Gait.Prepare(FVector(Speed/(100.*R.Scale),0.,0.));
        if(!Gait.IsValid())
        {
            UE_LOG(LogTemp,Error,TEXT("WEM TRAIN missing stride at %.3f"),Speed);
            T.Failed=true;
            return;
        }
        // The motion library measures a stride in centimetres. Retain phase across LOD and culling.
        R.Phase=FMath::Frac(R.Phase+Speed*Dt/(Gait.Length*R.Scale));
        Gait.Phase=float(R.Phase);
        if(R.Enrolled)++Active[Z];
        auto* Body=R.Body.Get();
        auto* Hair=R.Hair.Get();
        if(!R.Enrolled || Distance>25000.)
        {
            if(Body && Body->IsVisible())Body->SetVisibility(false,true);
            continue;
        }
        constexpr double Limits[]={1000.,2300.,4500.};
        int32 Level=FMath::Max(0,R.Detail);
        while(Level<3 && Distance>Limits[Level]+120.)++Level;
        while(Level>0 && Distance<Limits[Level-1]-120.)--Level;
        auto& Fit=T.Fits[Level];
        if(R.Detail!=Level)
        {
            if(!Body)
            {
                Body=Part<UPoseableMeshComponent>(Site,Site.GetRootComponent());
                Hair=Part<USkeletalMeshComponent>(Site,Body);
                R.Body=Body;
                R.Hair=Hair;
            }
            else
            {
                Hair->SetLeaderPoseComponent(nullptr,true,false);
                Body->EmptyOverrideMaterials();
                Hair->EmptyOverrideMaterials();
            }
            Body->SetSkinnedAssetAndUpdate(Fit.Mesh.Get());
            Body->SetVisibleInRayTracing(Level<2);
            Body->SetCastShadow(true);
            if(!Body->IsRegistered())Body->RegisterComponent();
            Body->SetComponentTickEnabled(false);
            Hair->SetSkeletalMeshAsset(T.Grooms[Level<2?R.Face%4:4].Get());
            Hair->SetVisibleInRayTracing(Level==0);
            Hair->SetCastShadow(true);
            if(!Hair->IsRegistered())Hair->RegisterComponent();
            Hair->SetLeaderPoseComponent(Body,true,false);
            Hair->SetComponentTickEnabled(false);
            R.Detail=Level;
            KitColour(R);
        }
        const float Damp=Z?0.f:F.Wet;
        if(FMath::Abs(Damp-R.Damp)>.025f || (Damp==0.f && R.Damp>0.f))
        {
            for(const auto& M:R.Fabric)if(M.IsValid())M->SetScalarParameterValue(TEXT("Wetness"),Damp);
            R.Damp=Damp;
        }
        const auto* Clip=Gait.Clips[0];
        const auto Sample=FPlayerMotionBank::Get().At(*Clip,Gait.Phase*(Clip->Frames-1));
        auto& Bones=Body->BoneSpaceTransforms;
        if(!Fit.Binding.Apply(Sample,Bones,false,1.f,false,&Gait))
        {
            UE_LOG(LogTemp,Error,TEXT("WEM TRAIN pose failed level=%d bones=%d"),Level,Bones.Num());
            T.Failed=true;
            return;
        }
        const double Curve=A*B/(Arc*Arc*Arc);
        const double Roll=FMath::Atan(Speed*Speed*Curve/981.);
        Lean(Bones,Fit,Roll,.085*FMath::Sin(.77*F.Time+R.Drift));
        FTransform Placement(FRotator(0.,Tangent.Rotation().Yaw-90.,0.).Quaternion(),Location,FVector(R.Scale));
        double Lift=0.;
        for(const auto& Stud:Fit.Studs)
        {
            const FVector Spot=Placement.TransformPosition(Bones[Stud.Bone].TransformPosition(Stud.Point));
            Lift=FMath::Max(Lift,Surface(Spot,Track.Offset)-Spot.Z);
        }
        Placement.AddToTranslation(FVector(0.,0.,FMath::Clamp(Lift,0.,4.)));
        // Apply() returns component transforms. The poseable component takes parent-relative ones.
        for(int32 I=Bones.Num()-1;I>=0;--I)
        {
            const int32 Parent=Fit.Binding.Joints[I].Parent;
            if(Parent>=0)Bones[I].SetToRelativeTransform(Bones[Parent]);
        }
        Body->SetWorldTransform(Placement);
        Body->MarkRefreshTransformDirty();
        Body->RefreshBoneTransforms();
        Body->RefreshFollowerComponents();
        if(!Body->IsVisible())Body->SetVisibility(true,true);
    }
    if(T.Active[0]!=Active[0] || T.Active[1]!=Active[1])
    {
        T.Active[0]=Active[0];T.Active[1]=Active[1];
        UE_LOG(LogTemp,Display,TEXT("WEM TRAIN active outdoor=%d indoor=%d period=%d weather=%d"),
               T.Active[0],T.Active[1],Slot,F.Weather);
    }
}
