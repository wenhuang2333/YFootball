#include "Match3D/BernabeuShow.h"
#include "Match3D/VenueTour.h"
#include "Match3D/BernabeuCanopy.h"
#include "Match3D/FootballMatchManager.h"
#include "Match3D/MatchdayAtmosphere.h"
#include "Match3D/SupporterSection.h"
#include "Data/YFootballGameInstance.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/TextRenderComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "ProceduralMeshComponent.h"
#include "EngineUtils.h"
#include "Match3D/BernabeuCapture.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include "Engine/Engine.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Components/SpotLightComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/Level.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "UnrealClient.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"

ABernabeuShow::ABernabeuShow()
{
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.TickGroup=TG_PostUpdateWork;
    Roof=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("SlidingRoof"));
    SetRootComponent(Roof);
    Roof->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Roof->SetCanEverAffectNavigation(false);
    Roof->SetVisibleInRayTracing(false);
    Roof->SetCastShadow(true);
    for(int32 I=0; I<4; ++I)
    {
        const bool bEnd=(I%2)==0;
        const FVector Axis=FRotator(0,90*I,0).Vector();
        auto* Text=CreateDefaultSubobject<UTextRenderComponent>(*FString::Printf(TEXT("Halo%d"),I));
        Text->SetupAttachment(Roof);
        Text->SetRelativeLocation(Axis*(bEnd?6520:4600)+FVector(0,0,bEnd?5570:5790));
        Text->SetRelativeRotation(FRotator(-8,I*90+180,0));
        Text->SetHorizontalAlignment(EHTA_Center);
        Text->SetVerticalAlignment(EVRTA_TextCenter);
        Text->SetWorldSize(bEnd?283:323);
        Text->SetCastShadow(false);
        Text->SetText(FText::FromString(TEXT("REAL MADRID")));
        Screens.Add(Text);
    }
}

void ABernabeuShow::BeginPlay()
{
    Super::BeginPlay();
    if(TActorIterator<AFootballMatchManager> It(GetWorld());It) Match=*It;
    if(TActorIterator<AMatchdayAtmosphere> It(GetWorld());It) Atmosphere=*It;
    Roof->SetMaterial(0,Fabric);
    Roof->SetMaterial(1,Lattice);
    Roof->SetCastShadow(true);
    RebuildRoof(true);
    SetupDisplay();
    // Light only the interior. No global exposure or directional light overrides.
    for(int32 I=0;I<4;++I)
    {
        const FVector Rim(I&1 ? 3090:-3090,I&2 ? 4180:-4180,5920);
        const FVector Aim(Rim.X*.76,Rim.Y*.24,0);
        auto* L=NewObject<USpotLightComponent>(this);
        L->SetupAttachment(Roof);
        L->SetRelativeLocationAndRotation(Rim,(Aim-Rim).Rotation());
        L->SetIntensityUnits(ELightUnits::Candelas);
        L->SetLightColor(I&2 ? FLinearColor(.79,.91,1) : FLinearColor(1,.95,.88));
        L->SetInnerConeAngle(23);
        L->SetOuterConeAngle(51);
        L->SetAttenuationRadius(11600);
        L->SetSourceRadius(65);
        L->SetCastShadows(false);
        L->SetIntensity(1450.f);
        L->RegisterComponent();
        RoofLights.Add(L);
    }
    // The first televised close-up can arrive minutes into a match. The
    // player's hair cache requests these lazily at the distance transition.
    TArray<FSoftObjectPath> Styles;
    const FString Folder=TEXT("/Game/MatchPlayers/Performance/");
    for(const TCHAR* Id : {TEXT("Buzz"),TEXT("Crop"),TEXT("Knot"),TEXT("Crest"),TEXT("Locs"),TEXT("Coils"),TEXT("Quiff"),TEXT("Part")})
    {
        FString Key=FString(TEXT("Groom35_"))+Id;
        if(!FPackageName::DoesPackageExist(Folder+Key)) Key=FString(TEXT("Groom34_"))+Id;
        if(FPackageName::DoesPackageExist(Folder+Key)) Styles.Emplace(Folder+Key+TEXT(".")+Key);
    }
    if(FPackageName::DoesPackageExist(Folder+TEXT("Groom34_Buzz")))
        Styles.AddUnique(FSoftObjectPath(TEXT("/Game/MatchPlayers/Performance/Groom34_Buzz.Groom34_Buzz")));
    AppearanceWarmup=UAssetManager::GetStreamableManager().RequestAsyncLoad(Styles);
    for(AActor* A:GetLevel()->Actors)
        if(auto* Local=Cast<ABernabeuClimate>(A)) Climate=Local;
    PrepareCelebration();
    InitRoad();
    RefreshCrowd();
    BuildFrontLODs();
#if WITH_EDITOR
    bReview=FParse::Param(FCommandLine::Get(),TEXT("Bern37Review"));
#endif
}

void ABernabeuShow::LightRoof()
{
    const float Dimming=Climate.IsValid()?Climate->Evening():0.f;
    if(PreviousSlide==Progress && Dimming==PreviousDim) return;
    PreviousSlide=Progress;
    PreviousDim=Dimming;
    const float Coverage=FMath::SmoothStep(0.f,1.f,Progress);
    for(int32 I=0;I<RoofLights.Num();++I)
    {
        const float Factor=FMath::SmoothStep(.035f+.045f*I,.92f,Coverage);

        RoofLights[I]->SetIntensity(1450.f+5900.f*Factor+Dimming*2490.f*(1.f-Factor));
    }
}

void ABernabeuShow::EndPlay(const EEndPlayReason::Type Reason)
{
    if(Atmosphere.IsValid() && Reason==EEndPlayReason::RemovedFromWorld)
        { Atmosphere->SetPitchExposure(1.f); Atmosphere->SetExteriorView(false); }
    StopCelebration();
    AppearanceWarmup.Reset();
    Super::EndPlay(Reason);
}

void ABernabeuShow::RefreshCrowd()
{
    TMap<UMaterialInterface*,UMaterialInstanceDynamic*> Shared;
    int32 Count=0;
    for(AActor* Actor:GetLevel()->Actors)
    {
        if(auto* Static=Cast<AStaticMeshActor>(Actor))
        {
            if(Static->ActorHasTag(TEXT("BE37")) || Static->ActorHasTag(TEXT("BE38")))
            {
                const auto P=Static->GetActorLocation();
                if(P.SizeSquared2D()>FMath::Square(10500.)) Static->GetStaticMeshComponent()->SetVisibleInRayTracing(false);
            }
            // Keep the shade continuous across the fixed crown and moving membrane.
            auto* C=Static->GetStaticMeshComponent();
            if(C->GetStaticMesh() && C->GetStaticMesh()->GetName()==TEXT("Cubierta"))
            {
                C->SetCastShadow(true);
                UE_LOG(LogTemp,Display,TEXT("Madrid fixed canopy shadow %d"),C->CastShadow?1:0);
            }
            continue;
        }
        auto* Section=Cast<ASupporterSection>(Actor);
        if (!Section || !Section->ActorHasTag(TEXT("MadridFans"))) continue;
        Blocks.Add(Section);
        auto* C=Section->Spectators.Get();
        C->SetVisibility(false);
        Count+=C->GetInstanceCount();
        for(int32 I=0;I<C->GetNumMaterials();++I)
        {
            UMaterialInterface* Parent=C->GetMaterial(I);
            auto*& MID=Shared.FindOrAdd(Parent);
            if (!MID)
            {
                MID=UMaterialInstanceDynamic::Create(Parent,this);
                CrowdMaterials.Add(MID);
            }
            C->SetMaterial(I,MID);
        }
    }
    UE_LOG(LogTemp,Display,TEXT("Madrid crowd %d seats, %d sections, %d materials"),Count,Blocks.Num(),Shared.Num());
}

// Reuse the row meshes and the very same dynamic materials as the close
// model. Both representations receive the same occupied transform list.
void ABernabeuShow::BuildFrontLODs()
{
    TMap<FString,UStaticMesh*> Rows;
    for(const auto& Weak:Blocks)
    {
        if(!Weak.IsValid()) continue;
        UStaticMesh* Mesh=Weak->Spectators->GetStaticMesh();
        if(Mesh) Rows.Add(Mesh->GetName(),Mesh);
    }
    for(const auto& Weak:Blocks)
    {
        if(!Weak.IsValid() || !Weak->ActorHasTag(TEXT("MadridFront"))) continue;
        auto* Near=Weak->Spectators.Get();
        UStaticMesh* Detail=Near->GetStaticMesh();
        if(!Detail) continue;
        auto* Row=Rows.FindRef(FString(TEXT("FanRow"))+Detail->GetName().Right(1));
        if(!Row) continue;
        auto* Far=NewObject<UInstancedStaticMeshComponent>(this);
        Far->SetCanEverAffectNavigation(false);
        Far->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Far->SetVisibleInRayTracing(false);
        Far->SetCastShadow(false);
        Far->SetStaticMesh(Row);
        Far->SetWorldTransform(Near->GetComponentTransform());
        Far->SetVisibility(false);
        Far->SetBoundsScale(1.08f);
        for(int32 Slot=0;Slot<Row->GetStaticMaterials().Num();++Slot)
        {
            FName Key=Row->GetStaticMaterials()[Slot].MaterialSlotName;
            if(Key==TEXT("Crimson")) Key=TEXT("Band");
            if(Key==TEXT("Tyre") || Key==TEXT("Charcoal")) Key=TEXT("Denim");
            const int32 Source=Detail->GetMaterialIndex(FName(*(FString(TEXT("BE_"))+Key.ToString())));
            Far->SetMaterial(Slot,Near->GetMaterial(Source==INDEX_NONE?0:Source));
        }
        Far->RegisterComponent();
        FrontLODs.Add(Near,Far);
    }
}

void ABernabeuShow::UpdateFrontLODs(bool bReset)
{
    auto* PC=GetWorld()->GetFirstPlayerController();
    if(!PC || !PC->PlayerCameraManager) return;
    const FVector Eye=PC->PlayerCameraManager->GetCameraLocation();
    // 2 m hysteresis avoids flicker during damped camera changes. Only swap
    // when the nearest seat can actually resolve facial detail.
    const bool Close=bLive && Eye.Z<(bCloseView?1300.:1100.);
    if(!bReset && Close==bCloseView) return;
    bCloseView=Close;
    int32 Count=0;
    for(auto& Pair:FrontLODs)
    {
        auto* Fine=Pair.Key;
        auto* Row=Pair.Value;
        if(!IsValid(Fine) || !IsValid(Row)) continue;
        if(bReset && bLive)
        {
            TArray<FTransform> Seats;
            Seats.Reserve(Fine->GetInstanceCount());
            for(int32 I=0;I<Fine->GetInstanceCount();++I)
            {
                FTransform Tr;
                if(Fine->GetInstanceTransform(I,Tr)) Seats.Add(Tr);
            }
            Row->ClearInstances();
            Row->AddInstances(Seats,false,false,false);
        }
        Fine->SetVisibility(bLive && Close);
        Row->SetVisibility(bLive && !Close);
        Count+=Row->GetInstanceCount();
    }
    UE_LOG(LogTemp,Display,TEXT("Madrid front LOD near=%d groups=%d occupied=%d"),Close,FrontLODs.Num(),Count);
}

void ABernabeuShow::SetRoofClosed(bool bClosed)
{
    TravelTo(bClosed?1.f:0.f);
}
void ABernabeuShow::TravelTo(float Fraction)
{
    TargetCoverage=FMath::Clamp(Fraction,0.f,1.f);
    bClose=TargetCoverage>=.5f;
}

void ABernabeuShow::PublishFold(float Slide)
{
    // The velocity pass needs the actual preceding frame even on a reversal.
    // R and G travel in one uniform update per material.
    FoldTravel=FLinearColor(Slide,FoldTravel.R,0.f,1.f);
    static const FName TravelName(TEXT("Travel"));
    SlidingSkin->SetVectorParameterValue(TravelName,FoldTravel);
    SlidingTruss->SetVectorParameterValue(TravelName,FoldTravel);
}

void ABernabeuShow::RebuildRoof(bool bCreate)
{
    CSV_SCOPED_TIMING_STAT_EXCLUSIVE(MadridRoof);
    const double Slide=MadridRoof::Curve(Progress);
    if(!bCreate && SlidingSkin && SlidingTruss)
    {
        // Update the position, velocity and normal from the fold pair.
        // Refresh the virtual shadow map for every moving frame including
        // reversals. A stationary roof is rigid and can reuse its shadow.
        bRoofMoving=Progress!=TargetCoverage;
        const auto Mode=bRoofMoving?
            EShadowCacheInvalidationBehavior::Always:EShadowCacheInvalidationBehavior::Rigid;
        if(Roof->ShadowCacheInvalidationBehavior!=Mode)
        {
            Roof->ShadowCacheInvalidationBehavior=Mode;
            Roof->MarkRenderStateDirty();
        }
        PublishFold(float(Slide));
        return;
    }
    if(bCreate && MembraneFinish && TrackFinish)
    {
        SlidingSkin=UMaterialInstanceDynamic::Create(MembraneFinish,this);
        SlidingTruss=UMaterialInstanceDynamic::Create(TrackFinish,this);
        Roof->SetMaterial(0,SlidingSkin);
        Roof->SetMaterial(1,SlidingTruss);
        FoldTravel.R=float(Slide);
        PublishFold(float(Slide));
        Roof->ShadowCacheInvalidationBehavior=EShadowCacheInvalidationBehavior::Rigid;
    }
    const bool Baked=SlidingSkin && SlidingTruss;
    for(int32 Part=0;Part<2;++Part)
    {
        const int Count=MadridRoof::FaceCount(Part);
        TArray<FVector> V,N;
        TArray<int32> Tri;
        TArray<FVector2D> UV,Raised,Lowered,Height;
        V.Reserve(Count*4);N.Reserve(Count*4);
        if(bCreate){Tri.Reserve(Count*6);UV.Reserve(Count*4);}
        TArray<MadridRoof::Face> Open;
        if(Baked)
        {
            Open.Reserve(Count);
            MadridRoof::Build(Part,0.,[&](const MadridRoof::Face& F){Open.Add(F);});
            Raised.Reserve(Count*4);Lowered.Reserve(Count*4);Height.Reserve(Count*4);
        }
        // The closed envelope bounds both endpoints. UV0 stores the two
        // displacement axes. UV1..3 keep area-weighted normals to recover
        // the exact panel slopes at every intermediate fold.
        MadridRoof::Build(Part,Baked?1.:Slide,[&](const MadridRoof::Face& F)
        {
            const int32 I=V.Num();
            const auto Raw=F.Normal();
            const double Inv=1./Raw.Norm();
            const auto B=Raw*Inv;
            const auto A=Baked?Open[I/4].Normal()*Inv:B;
            for(int32 J=0;J<4;++J)
            {
                const auto P=F.P[J];
                V.Emplace(P.X,P.Y,P.Z);
                N.Emplace(B.X,B.Y,B.Z);
                if(Baked)
                {
                    const auto D=Open[I/4].P[J]-P;
                    UV.Emplace(D.X/MadridRoof::Unit,D.Z);
                    Raised.Emplace(A.X,A.Y);Lowered.Emplace(B.X,B.Y);Height.Emplace(A.Z,B.Z);
                }
            }
            if(bCreate)
            {
                Tri.Append({I,I+2,I+1,I,I+3,I+2});
                if(!Baked) UV.Append({{0,0},{1,0},{1,1},{0,1}});
            }
        });
        check(V.Num()==Count*4);
        if(bCreate) Roof->CreateMeshSection(Part,V,Tri,N,UV,Raised,Lowered,Height,TArray<FColor>(),TArray<FProcMeshTangent>(),false);
        else Roof->UpdateMeshSection(Part,V,N,UV,TArray<FColor>(),TArray<FProcMeshTangent>());
        if(bCreate) UE_LOG(LogTemp,Display,TEXT("MADRID64 canopy part=%d vertices=%d baked=%d"),Part,V.Num(),Baked);
    }
}

void ABernabeuShow::Tick(float Dt)
{
    Super::Tick(Dt);
    CSV_SCOPED_TIMING_STAT_EXCLUSIVE(MadridShow);
    if(!Climate.IsValid() || !Climate->SkyFinish) Drive(Dt);
    UpdateCelebration(Dt);
    if(!Match.IsValid()) return;
    const bool Live=Match->GetViewMode()==EAppViewMode::Live3DMatch;
    const auto& W=Match->GetSimWorld();
    const bool Film=Match->GetTour() && Match->GetTour()->Film;
    const bool Showing=Live || Film;
    const bool Changed=Showing!=bLive;
    if(Changed)
    {
        bLive=Showing;
        // Finish the post-stream GC at the walk-on boundary. Do not change
        // the engine GC interval or delay any normal in-play collections.
        if(Live && bColdStart && GEngine && W.MatchMinutes<=0)
        {
            GEngine->ForceGarbageCollection(false);
            bColdStart=false;
            UE_LOG(LogTemp,Display,TEXT("Madrid walk-on collection requested"));
        }
        LastSecond=-1;
        LastPensHome=LastPensAway=-1;
        Goals=0;
        Cheer=Live?3.f:0.f;
        bSwap=false;
        float Demand=.92f;
        if(const auto* GI=Cast<UYFootballGameInstance>(GetGameInstance()))
        {
            Demand=GI->HomeOccupancy();
            for(const auto& Fix:GI->LeagueFixtures)
                if(!Fix.bPlayed && Fix.Round==GI->CurrentRoundIndex+1 && Fix.AwayClubId==GI->UserClubNumericId)
                    bSwap=true;
            if (const auto* Cup=GI->TodayCup()) bSwap=!Cup->bIsHome;
        }
        int32 Count=0;
        for(auto& Weak:Blocks)
        {
            if(auto* Block=Weak.Get())
            {
                if(Showing) Block->SetAttendance(Film?.92f:bSwap?.95f:Demand);
                // UpdateFrontLODs owns front visibility. A show/hide pair in
                // this frame would issue two proxy rebuilds for each section.
                if(!FrontLODs.Contains(Block->Spectators.Get())) Block->Spectators->SetVisibility(Showing);
                Count+=Block->Spectators->GetInstanceCount();
            }
        }
        UE_LOG(LogTemp,Display,TEXT("Madrid attending %d live=%d away=%d"),Count,Live,bSwap);
        if(!Live) DisplayLine(TEXT("REAL MADRID"),false);
    }
    if(Changed)
    {
        if(Live && !Match->IsTrainingSandbox()) OnCeremonyStart();
        else StopCelebration();
    }
    if(Changed || Showing) UpdateFrontLODs(Changed);
    if(Atmosphere.IsValid() && Weather!=int32(Atmosphere->Weather))
    {
        Weather=int32(Atmosphere->Weather);
        SetRoofClosed(Atmosphere->Weather==EGroundWeather::Rain || Atmosphere->Weather==EGroundWeather::Snow);
    }
    if(auto* PC=GetWorld()->GetFirstPlayerController(); PC && PC->WasInputKeyJustPressed(EKeys::F8))
        SetRoofClosed(!bClose);
    if(bReview && Live)
    {
        ++ReviewFrame;
        if(ReviewFrame<150) SetRoofClosed(ReviewFrame>21 && ReviewFrame<=86);
    }
    const float Next=FMath::FInterpConstantTo(Progress,TargetCoverage,bReview?1.f:Dt,bReview?1.f/46.f:1.f/18.f);
    if(Next!=Progress)
    {
        Progress=Next;
        RebuildRoof(false);
        if(Atmosphere.IsValid()) Atmosphere->SetPitchExposure(1.f-Progress*Progress*(3.f-2.f*Progress));
        if(Progress==TargetCoverage)
            UE_LOG(LogTemp,Display,TEXT("Madrid roof %.2f at %.2f light %.0f shadow %d"),Progress,W.MatchMinutes,RoofLights[0]->Intensity,Roof->CastShadow?1:0);
    }
    else if(SlidingSkin && SlidingTruss && FoldTravel.R!=FoldTravel.G)
    {
        // One settling frame resets velocity at the stationary endpoint.
        PublishFold(FoldTravel.R);
    }
    LightRoof();
    if(!Live) return;
    const bool Shootout=W.Shootout.Started;
    const int32 PenH=Shootout?W.Shootout.Series.Goals[0]:-1;
    const int32 PenA=Shootout?W.Shootout.Series.Goals[1]:-1;
    const bool PenChanged=LastPensHome!=PenH || LastPensAway!=PenA;
    if(!Match->IsTrainingSandbox() && !W.Ref.Abandoned)
        OnScoring(W.HomeGoals,W.AwayGoals,W.Phase==YSim::EMatchPhase::FullTime,Shootout?W.Shootout.Series.Winner:-1);
    const int32 Total=W.HomeGoals+W.AwayGoals;
    const int32 Sec=FMath::Max(0,FMath::FloorToInt(W.MatchMinutes*60.f)+W.AddedSeconds());
    const bool Goal=Total>Goals;
    if(Goal) Cheer=6;
#if WITH_EDITOR
    // Hold the real scoreboard for a short goal cutaway in the audit only.
    // Leave the live simulation, game clock and normal match camera alone.
    if(!bReview && FParse::Param(FCommandLine::Get(),TEXT("Bern37GoalCapture")))
    {
        if(Goal) ReviewFrame=18;
        if(ReviewFrame>0)
        {
            --ReviewFrame;
            auto* PC=GetWorld()->GetFirstPlayerController();
            if(auto* Camera=PC?Cast<ACameraActor>(PC->GetViewTarget()):nullptr)
            {
                const FVector Eye(1350,980,4010),Aim(0,-4640,5660);
                Camera->SetActorLocationAndRotation(Eye,(Aim-Eye).Rotation());
                if(ReviewFrame==3)
                    BernabeuCapture::Request(FParse::Param(FCommandLine::Get(),TEXT("Bern40Capture"))?FString::Printf(TEXT("MadridGoal%d"),Total):FString(TEXT("MadridGoal")));
            }
        }
    }
#endif
    const bool Flash=Cheer>3.f;
    if(LastSecond!=Sec || Total!=Goals || PenChanged || LastHalf!=W.Half || (Flash && Cheer-Dt<=3.f))
    {
        LastPensHome=PenH;LastPensAway=PenA;
        const FString H=Match->GetHomeClubAbbr(), A=Match->GetAwayClubAbbr();
        const int32 Regular=FMath::Max(0,FMath::FloorToInt(W.MatchMinutes*60.f));
        const int32 Added=W.AddedSeconds();
        const FString Extra=Added>0?FString::Printf(TEXT(" +%02d:%02d"),Added/60,Added%60):FString();
        const FString Stamp=Shootout?FString::Printf(TEXT("PEN %d - %d"),bSwap?PenA:PenH,bSwap?PenH:PenA)
                                   :FString::Printf(TEXT("%02d:%02d%s"),Regular/60,Regular%60,*Extra);
        const FString Line=FString::Printf(TEXT("%s   %d - %d   %s    %s"),
            *(bSwap?A:H),bSwap?W.AwayGoals:W.HomeGoals,bSwap?W.HomeGoals:W.AwayGoals,*(bSwap?H:A),*Stamp);
        DisplayLine(Line,Cheer-Dt>3.f);
        if(LastSecond/300!=Sec/300 || Goal || LastSecond<0 || LastHalf!=W.Half)
            UE_LOG(LogTemp,Display,TEXT("Madrid Halo %s half %d sim %d-%d cheer %.1f roof %.2f"),*Line,W.Half,W.HomeGoals,W.AwayGoals,Cheer,Progress);
        LastSecond=Sec;LastHalf=W.Half;Goals=Total;
    }
    if(Cheer>0)
    {
        const float Previous=Cheer;
        Cheer=FMath::Max(0.f,Cheer-Dt);
        if(Cheer<1.f || Previous==6.f || Changed) for(const auto& MID:CrowdMaterials) MID->SetScalarParameterValue(TEXT("Cheer"),FMath::Min(Cheer,1.f));
    }
}
