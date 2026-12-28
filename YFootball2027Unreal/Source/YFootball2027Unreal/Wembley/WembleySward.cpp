#include "WembleySward.h"
#include "WembleyLife.h"
#include "WembleyFrame.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

void FWembleySward::Init(AWembleyLife& Site,const FWembleyFrame& Frame)
{
    Owner=&Site;
    for(const auto& Position:Site.FullSizePitches)
    {
        FSection& Patch=Grounds.AddDefaulted_GetRef();
        Patch.Centre=Position;
        Patch.bIndoor=Site.bPark && FVector::DistSquared(Patch.Centre,FVector(0.,-9400.,0.))<100.;
    }
    // Whole grids in pitch-local space. The distribution and mown stripes
    // remain identical after unloading and re-entering a venue.
    FRandomStream R(19660730);
    for(int32 X=-52;X<=52;X++)
        for(int32 Y=-34;Y<34;Y++)
            Tiles.Emplace(FQuat(FVector::UpVector,R.RandRange(0,3)*UE_DOUBLE_HALF_PI),
                FVector(100.*X,100.*Y+50.,0),FVector(1.,1.,R.FRandRange(.92f,1.092f)));
    // Tile edges coincide at both ends. No z-fighting or overhang on the goal lines.
    const double Dx=10500./53.;
    for(int32 X=-26;X<=26;X++)
        for(int32 Y=-17;Y<17;Y++)
            Blankets.Emplace(FQuat::Identity,FVector(Dx*X,200.*Y+100.,0),FVector(Dx/200.,1.,1.));
    UE_LOG(LogTemp,Display,TEXT("WEM SWARD fields=%d grass=%d snow=%d"),Grounds.Num(),Tiles.Num(),Blankets.Num());
}
void FWembleySward::Add(FSection& Patch)
{
    auto* Site=Owner.Get();
    if(!Site)return;
    auto Unit=[&](bool bIce)
    {
        auto* C=NewObject<UInstancedStaticMeshComponent>(Site,NAME_None,RF_Transient);
        C->SetupAttachment(Site->GetRootComponent());
        C->SetMobility(EComponentMobility::Movable);
        C->SetRelativeLocation(Patch.Centre);
        C->SetCanEverAffectNavigation(false);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetGenerateOverlapEvents(false);
        C->SetCastShadow(false);
        C->SetVisibleInRayTracing(false);
        C->bAffectDistanceFieldLighting=false;
        C->SetStaticMesh(Site->Mesh(bIce?TEXT("SnowSoft"):TEXT("RyeCut")));
        auto* Material=UMaterialInstanceDynamic::Create(Site->Material(bIce?TEXT("SwardCrust"):TEXT("SwardRye")),Site);
        Material->SetVectorParameterValue(TEXT("GroundOrigin"),FLinearColor(Patch.Centre.X,Patch.Centre.Y,Patch.Centre.Z));
        Material->SetScalarParameterValue(TEXT("Indoor"),Patch.bIndoor?1.f:0.f);
        C->SetMaterial(0,Material);
        C->SetCullDistances(bIce?635:334,bIce?825:464);
        C->SetVisibility(false);
        C->AddInstances(bIce?Blankets:Tiles,false,false,false);
        C->RegisterComponent();
        if(bIce){Patch.Crust=Material;Patch.Snow=C;}
        else {Patch.Blade=Material;Patch.Grass=C;}
    };
    Unit(false);
    if(!Patch.bIndoor) Unit(true);
    UE_LOG(LogTemp,Display,TEXT("WEM SWARD area %.1f,%.1f indoor=%d"),Patch.Centre.X,Patch.Centre.Y,Patch.bIndoor);
}
void FWembleySward::Update(const FWembleyFrame& Frame)
{
    const bool Changed=Frame.Rain!=LastRain || Frame.Snow!=LastSnow || Frame.Wind!=LastWind;
    LastRain=Frame.Rain;LastSnow=Frame.Snow;LastWind=Frame.Wind;
    for(auto& P:Grounds)
    {
        const FVector D=(Frame.Eye-P.Centre).GetAbs();
        const bool Near=D.X<6420 && D.Y<4540 && D.Z<1160;
        const bool New=Near && !P.Grass.IsValid();
        if(New)Add(P);
        if(!P.Grass.IsValid())continue;
        if(Changed || New)
        {
            FLinearColor State(Frame.Wind,Frame.Rain,Frame.Snow);
            if(P.bIndoor)State=FLinearColor(.016f,0,0);
            P.Blade->SetVectorParameterValue(TEXT("AirGround"),State);
            if(P.Crust.IsValid())P.Crust->SetVectorParameterValue(TEXT("AirGround"),State);
        }
        if(P.Grass->IsVisible()!=Near)P.Grass->SetVisibility(Near);
        const bool Snow=Near && Frame.Snow>.01f;
        if(P.Snow.IsValid() && P.Snow->IsVisible()!=Snow)P.Snow->SetVisibility(Snow);
    }
}
