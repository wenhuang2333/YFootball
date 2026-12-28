#include "Munich/MunichStorm.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"

void AMunichStorm::ApplyFrame(const FMunichFrame& Frame)
{
    if(Fields.Num()!=2 || RainAndSnow.Num()!=2)return;
    const int32 State=Frame.Weather==EMunichWeather::Rain?0:Frame.Weather==EMunichWeather::Snow?1:-1;
    const FVector View=Frame.bHasEye?Frame.Eye:FVector(-15400,0,580);
    const FIntVector Here(FMath::RoundToInt32(View.X/2600.),FMath::RoundToInt32(View.Y/2600.),
                          FMath::FloorToInt32((View.Z+220.)/1400.));
    if(Selected==State && (State<0 || Here==Cell))return;
    if(Selected>=0 && Selected!=State && Banks.IsValidIndex(Selected)) Banks[Selected]->ClearInstances();
    VisibleCells=0;
    Selected=State;
    if(State<0)return;
    Cell=Here;
    if(Banks.IsEmpty())for(int32 K=0;K<2;++K)
    {
        auto* C=NewObject<UInstancedStaticMeshComponent>(this,NAME_None,RF_Transient);
        C->SetupAttachment(GetRootComponent()); C->SetMobility(EComponentMobility::Movable);
        C->SetNumCustomDataFloats(1);
        C->SetStaticMesh(Fields[K]); C->SetMaterial(0,RainAndSnow[K]);
        C->SetCanEverAffectNavigation(false); C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetCastShadow(false); C->SetVisibleInRayTracing(false); C->bAffectDistanceFieldLighting=false;
        C->SetBoundsScale(1.32f); C->SetTranslucentSortPriority(1);
        C->RegisterComponent(); Banks.Add(C);
    }
    TArray<FTransform> Tiles;
    TArray<float> Seeds;
    const int32 Bottom=FMath::Max(0,Here.Z-2);
    const int32 Top=FMath::Max(0,Here.Z+2);
    Tiles.Reserve((Top-Bottom+1)*25);
    for(int32 Z=Bottom;Z<=Top;++Z)
    for(int32 X=Here.X-2;X<=Here.X+2;++X)
    for(int32 Y=Here.Y-2;Y<=Here.Y+2;++Y)
    {
        const uint32 Hash=uint32(X)*1337u ^ uint32(Y)*307u ^ uint32(Z)*7817u;
        const FVector Centre(X*2600.,Y*2600.,Z*1400.-220.);
        Seeds.Add(static_cast<float>(((Hash^(Hash>>8))*1597334677u)>>8)/16777216.f);
        Tiles.Emplace(FRotator(0,(Hash&3u)*90.,0),Centre);
    }
    auto* Bank=Banks[State].Get();
    Bank->ClearInstances(); Bank->AddInstances(Tiles,false,false,false);
    // Preserve every existing column's start phase even when a camera crosses a cell boundary.
    for(int32 I=0;I<Seeds.Num();++I) Bank->SetCustomDataValue(I,0,Seeds[I],I==Seeds.Num()-1);
    VisibleCells=Bank->GetInstanceCount();
}
