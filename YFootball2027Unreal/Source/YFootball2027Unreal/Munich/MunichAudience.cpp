#include "Munich/MunichAudience.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"

void AMunichAudience::ApplyFrame(const FMunichFrame& Frame)
{
    constexpr int32 Colours=6;
    constexpr int32 Wardrobe=10;
    constexpr int32 Groups=Colours*3;
    if(Poses.Num()!=3 || Kits.Num()<Wardrobe || Seats.IsEmpty())return;
    const int32 Requested=FMath::Clamp(FMath::RoundToInt(Frame.Attendance*Seats.Num()),0,Seats.Num());
    auto RefreshNearby = [&]()
    {
        NearOccupied = CloseSeats.Select(*this,Frame,Seats,Sections,NearSections,NearPoses,NearFabric.Get(),NearStrength);
    };
    if(Cached==Requested && Sections.Num()==Groups)
    {
        RefreshNearby();
        return;
    }
    if(Sections.IsEmpty())
    {
        static const int32 Tops[Colours]={0,1,2,3,4,5};
        for(int32 I=0;I<Groups;++I)
        {
            const int32 Pose=I/Colours, Colour=I%Colours;
            auto* C=NewObject<UInstancedStaticMeshComponent>(this,NAME_None,RF_Transient);
            C->SetupAttachment(GetRootComponent());
            C->SetMobility(EComponentMobility::Movable);
            C->SetCanEverAffectNavigation(false); C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            C->SetVisibleInRayTracing(false); C->SetCastShadow(false); C->bAffectDistanceFieldLighting=false;
            C->SetStaticMesh(Poses[Pose]); C->SetBoundsScale(1.06f);
            C->SetWorldPositionOffsetDisableDistance(18600);
            C->SetCullDistances(0,33500);
            C->InstancingRandomSeed=481+I*11;
            for(const FName Slot:C->GetMaterialSlotNames())
            {
                int32 K=9;
                if(Slot==TEXT("Skin"))K=6+((Pose+Colour)%3);
                else if(Slot==TEXT("Top"))K=Tops[Colour];
                else if(Slot==TEXT("Crimson"))K=Colour==1?2:0;
                else if(Slot==TEXT("Pearl"))K=2;
                else if(Slot==TEXT("Charcoal"))K=3;
                C->SetMaterialByName(Slot,Kits[K]);
            }
            C->RegisterComponent();
            Sections.Add(C);
        }
    }
    TArray<FTransform> Bins[Groups];
    Occupied=0;
    CloseSeats.Reset(Requested,NearSections);
    // Seats carry a fixed, shuffled ticket order. Changing the slider keeps existing families.
    FRandomStream R(742007);
    for(int32 I=0;I<Requested;++I)
    {
        const auto& Mark=Seats[I];
        const float Pick=R.FRand(), Dye=R.FRand();
        const bool End=Mark.X<-5830 && FMath::Abs(Mark.Y)<4010;
        const int32 Pose=Pick<.60f?0:Pick<(End?.76f:.916f)?1:2;
        const int32 Colour=Dye<(End?.55f:.274f)?0:Dye<(End?.79f:.45f)?1:Dye<.81f && End?2:
          Dye<.64f?2:Dye<.81f?3:Dye<.925f?4:5;
        const int32 Group=Pose*Colours+Colour;
        const double Height=R.FRandRange(.917f,1.045f);
        const auto& Bounds=Poses[Pose]->GetBounds();
        // Match the imported FBX forward axis rather than assuming Blender -Y is still -Y.
        const double Forward=FMath::RadiansToDegrees(FMath::Atan2(Bounds.Origin.Y,Bounds.Origin.X));
        const double Az=Mark.W-Forward+R.FRandRange(-3.1f,3.1f);
        const FVector Centre(Mark.X,Mark.Y,Mark.Z-3.5+44.*(1.-Height));
        CloseSeats.Bind(Mark,Group,Az+Forward-Mark.W);
        Bins[Group].Emplace(FRotator(0,Az,0),Centre,FVector(.899,.937,Height));
    }
    for(int32 I=0;I<Groups;++I)
    {
        auto* C=Sections[I].Get();
        C->ClearInstances();
        if(!Bins[I].IsEmpty())C->AddInstances(Bins[I],false,false,false);
        Occupied+=C->GetInstanceCount();
    }
    Cached=Requested;
    RefreshNearby();
    UE_LOG(LogTemp,Display,TEXT("Munich audience %d of %d classes=%d"),Occupied,Seats.Num(),Sections.Num());
}
