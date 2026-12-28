#include "Munich/MunichEnvironment.h"
#include "Components/SceneComponent.h"

AMunichLayer::AMunichLayer()
{
    PrimaryActorTick.bCanEverTick = false;
    USceneComponent* Anchor = CreateDefaultSubobject<USceneComponent>(TEXT("SceneAnchor"));
    Anchor->SetMobility(EComponentMobility::Movable);
    SetRootComponent(Anchor);
}
