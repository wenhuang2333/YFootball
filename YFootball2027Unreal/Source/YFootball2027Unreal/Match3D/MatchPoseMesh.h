#pragma once
#include "CoreMinimal.h"
#include "Components/SkeletalMeshComponent.h"
#include "MatchPoseMesh.generated.h"

// One synchronous post-evaluation pass before the component publishes the pose to skinning.
UCLASS()
class UMatchPoseMesh : public USkeletalMeshComponent
{
    GENERATED_BODY()
public:
    TFunction<void(TArray<FTransform>&)> Adjust;
    // The loaded single-node pose is finalized synchronously. Publish body shape
    // overrides computed from *this* solved pose, including on the first displayed frame.
    void PublishBodyShapes() { ApplyAnimationCurvesToComponent(nullptr,&GetMorphTargetCurves()); }
    virtual void FinalizeBoneTransform() override
    {
        if (Adjust) Adjust(GetEditableComponentSpaceTransforms());
        Super::FinalizeBoneTransform();
    }
};
