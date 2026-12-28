#include "ManchesterLife.h"
#include "ManchesterRoutes.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

void AManchesterLife::Warmup(float DeltaSeconds,bool bCampus,const FVector& Eye)
{
    if(!TrainingRunner || !JogCycle || (!bCampus && CurrentGroup==0))return;
    const double North=bCampusOnly?0.:120000.;
    const FVector Field(4500.,North-2940.,15.);
    const bool Nearby=bCampus && FVector::DistSquared(Eye,Field)<26000.*26000.;
    constexpr int32 Attendance[]={6,4,6,3,0};
    const int32 Joggers=Nearby?FMath::Min(Attendance[uint8(Period)],Climate->Mix.Z>.45?2:6):0;
    const int32 Weavers=(Joggers>=4 && Climate->Mix.Z<.28)?(Climate->Mix.Y>.62?1:2):0;
    const int32 Count=Joggers+Weavers;
    if(Count!=CurrentGroup)
    {
        UE_LOG(LogTemp,Display,TEXT("MCR practice runners=%d campus=%d period=%d"),Count,bCampus,int(Period));
        for(int32 I=Count;I<CurrentGroup;++I)Runners[I]->SetVisibility(false);
        for(int32 I=CurrentGroup;I<Count;++I)
        {
            if(!Runners.IsValidIndex(I))
            {
                auto* Mesh=NewObject<USkeletalMeshComponent>(this);
                Mesh->SetupAttachment(RootComponent);
                Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                Mesh->SetCanEverAffectNavigation(false);
                Mesh->SetGenerateOverlapEvents(false);
                Mesh->SetVisibleInRayTracing(false);
                Mesh->SetSkeletalMeshAsset(TrainingRunner);
                Mesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
                Mesh->RegisterComponent();
                Mesh->SetComponentTickEnabled(false);
                Mesh->SetAnimation(JogCycle);
                const int32 Shirt=Mesh->GetMaterialIndex(TEXT("Kit"));
                if(Shirt!=INDEX_NONE)
                {
                    auto* Kit=Mesh->CreateDynamicMaterialInstance(Shirt);
                    if(Kit)
                    {
                        Kit->SetVectorParameterValue(TEXT("Club"),I%2?FLinearColor(.78,.88,.047):FLinearColor(.71,.016,.03));
                        Kit->SetScalarParameterValue(TEXT("Squad"),float(31+I));
                    }
                }
                Runners.Add(Mesh);
            }
            Runners[I]->SetVisibility(true);
        }
        CurrentGroup=Count;
    }
    if(!Count)return;
    WarmupMetres+=DeltaSeconds*3.32*(1.-.09*Climate->Mix.Y-.17*Climate->Mix.Z);
    const double Fit=180./FMath::Clamp(TrainingRunner->GetImportedBounds().BoxExtent.Z*2.,145.,215.);
    for(int32 I=0;I<Count;++I)
    {
        const bool Drill=I>=Joggers;
        const auto P=Drill?ManchesterRoutes::Weave(WarmupMetres*.642+(I==Joggers?23.8:3.7),I>Joggers):
            ManchesterRoutes::Runner(WarmupMetres,I);
        const double Scale=Fit*(.941+.014*(I*5%6));
        const FVector Position(P.X*100.,North+P.Y*100.,P.Z*100.);
        const FRotator Facing(0.,FMath::RadiansToDegrees(P.Yaw)-90.,0.);
        auto* Mesh=Runners[I].Get();
        Mesh->SetWorldTransform(FTransform(Facing,Position,FVector(Scale)));
        // Sample the supplied alternating-foot loop by distance, including wet-weather pace.
        const float Phase=FMath::Frac(float(P.Travel/((Drill?1.875:2.38)*Scale)+.13*I));
        Mesh->SetPosition(Phase*JogCycle->GetPlayLength(),false);
        Mesh->TickAnimation(0.f,false);
        Mesh->RefreshBoneTransforms();
    }
}
