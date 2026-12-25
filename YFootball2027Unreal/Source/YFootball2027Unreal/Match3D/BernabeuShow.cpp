#include "Match3D/BernabeuShow.h"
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
    Styles.AddUnique(FSoftObjectPath(TEXT("/Game/MatchPlayers/Performance/Groom34_Buzz.Groom34_Buzz")));
    AppearanceWarmup=UAssetManager::GetStreamableManager().RequestAsyncLoad(Styles);
    InitRoad();
    RefreshCrowd();
    BuildFrontLODs();
#if WITH_EDITOR
    bReview=FParse::Param(FCommandLine::Get(),TEXT("Bern37Review"));
#endif
}

void ABernabeuShow::LightRoof()
{
    const float Coverage=FMath::SmoothStep(0.f,1.f,Progress);
    for(int32 I=0;I<RoofLights.Num();++I)
    {
        const float Factor=FMath::SmoothStep(.035f+.045f*I,.92f,Coverage);
        RoofLights[I]->SetIntensity(1450.f+5900.f*Factor);
    }
}

void ABernabeuShow::InitRoad()
{
    if(Axles.Num()!=2) return;
    for(AActor* Actor:GetLevel()->Actors)
    {
        auto* A=Cast<AStaticMeshActor>(Actor);
        if(!A) continue;
        if(A->ActorHasTag(TEXT("MadridSignal")))
        {
            auto* C=A->GetStaticMeshComponent();
            for(FName Slot : {FName("BE_Go"), FName("BE_Wait"), FName("BE_Stop")})
            {
                int32 I=C->GetMaterialIndex(Slot);
                if(I>=0) Signals.Add(C->CreateDynamicMaterialInstance(I));
            }
        }
        if(!A->ActorHasTag(TEXT("MadridDrive"))) continue;
        const bool Estate=A->ActorHasTag(TEXT("MadridEstate"));
        FCar& C=Cars.AddDefaulted_GetRef();
        C.Body=A;
        C.North=A->ActorHasTag(TEXT("MadridNorth"));
        C.Offset=A->GetActorLocation().X;
        C.Cruise=875.+(Estate?0.:105.)+86.*FMath::Sin(C.Offset*.0013);
        auto* Component=A->GetStaticMeshComponent();
        const int32 Tail=Component->GetMaterialIndex(TEXT("BE_Stop"));
        if(Tail!=INDEX_NONE) C.Tail=Component->CreateDynamicMaterialInstance(Tail);
        C.Radius=Estate?35.5:33.2;
        for(int32 I=0;I<2;++I)
        {
            auto* Wheel=NewObject<UStaticMeshComponent>(A);
            Wheel->SetMobility(EComponentMobility::Movable);
            Wheel->SetCanEverAffectNavigation(false);
            Wheel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Wheel->SetStaticMesh(Axles[Estate?1:0]);
            Wheel->SetVisibleInRayTracing(false);
            Wheel->SetCastShadow(false);
            Wheel->SetupAttachment(A->GetRootComponent());
            Wheel->SetRelativeLocation(FVector(I?144:-146.7,0,C.Radius));
            Wheel->SetCullDistance(23000);
            Wheel->RegisterComponent();
            C.Wheels[I]=Wheel;
        }
    }
    UE_LOG(LogTemp,Display,TEXT("Madrid traffic cars=%d axles=%d"),Cars.Num(),2*Cars.Num());
}

void ABernabeuShow::Drive(float Dt)
{
    RoadTime+=Dt;
    auto* PC=GetWorld()->GetFirstPlayerController();
    if(Cars.IsEmpty() || !PC || !PC->PlayerCameraManager) return;
    const FVector Eye=PC->PlayerCameraManager->GetCameraLocation();
    // The bowl hides both carriageways. Keep phase, skip transform uploads.
    const bool Outside=Eye.Z>5200 || FMath::Abs(Eye.X)>9200 || FMath::Abs(Eye.Y)>8200;
    const double Phase=FMath::Fmod(RoadTime+8.,27.);
    const int32 Signal=Phase<14.?0:Phase<17.?1:2;
    const bool Wet=Atmosphere.IsValid() && (Atmosphere->Weather==EGroundWeather::Rain || Atmosphere->Weather==EGroundWeather::Snow);
    if(Signal!=LastSignal)
    {
        LastSignal=Signal;
        for(int I=0;I<Signals.Num();++I) Signals[I]->SetScalarParameterValue(TEXT("Power"),(I==Signal)?8.f:.045f);
    }
    // Integrate the headway controller in centimetres, including out of sight.
    // All drivers sample the previous substep before any car advances.
    for(double Left=Dt;Left>0.;)
    {
        const double Step=FMath::Min(.05,Left);
        Left-=Step;
        for(FCar& C:Cars)
        {
            const double Dir=C.North?1.:-1.;
            double Gap=72000.,Lead=0.;
            for(const FCar& Other:Cars)
            {
                if(&C==&Other || C.North!=Other.North) continue;
                double D=Dir*(Other.Offset-C.Offset);
                if(D<0.) D+=72000.;
                if(D<Gap){Gap=D;Lead=Other.Speed;}
            }
            Gap-=493.;
            const double Stop=Dir*((C.North?2500.:3500.)-C.Offset)-250.;
            if(Stop>0. && Stop<Gap && (Signal==2 || (Signal==1 && Stop>C.Speed*C.Speed/610.)))
            {
                Gap=Stop;
                Lead=0.;
            }
            const double Brake=Wet?170.:240.;
            const double SpeedLimit=C.Cruise*(Wet?.78:1.);
            const double Desired=136.+FMath::Max(0.,C.Speed*(Wet?1.63:1.25)+C.Speed*(C.Speed-Lead)/(2.*FMath::Sqrt(143.*Brake)));
            C.Accel=FMath::Max(-450.,143.*(1.-FMath::Pow(C.Speed/SpeedLimit,4.)-FMath::Square(Desired/FMath::Max(1.,Gap))));
            C.Advance=FMath::Clamp(C.Speed*Step+.5*C.Accel*Step*Step,0.,FMath::Max(0.,Gap-75.));
        }
        for(FCar& C:Cars)
        {
            C.Speed=FMath::Clamp(C.Speed+C.Accel*Step,0.,2.*C.Advance/Step);
            C.Offset+=C.North?C.Advance:-C.Advance;
            if(C.Offset>36000.) C.Offset-=72000.;
            if(C.Offset<-36000.) C.Offset+=72000.;
            C.Travel+=C.Advance;
        }
    }
#if WITH_EDITOR
    if(bReview && (int(RoadTime*2)!=int((RoadTime-Dt)*2)))
    {
        int32 Stopped=0;
        double Gap=72000.;
        for(const auto& C:Cars)
        {
            if(C.Speed<50.) ++Stopped;
            for(const auto& B:Cars)
                if(&C!=&B && C.North==B.North)
                {
                    const double Dist=FMath::Abs(B.Offset-C.Offset);
                    Gap=FMath::Min(Gap,FMath::Min(Dist,72000.-Dist));
                }
        }
        UE_LOG(LogTemp,Display,TEXT("Madrid road signal=%d stopped=%d spacing=%.0f wet=%d"),Signal,Stopped,Gap,Wet);
    }
#endif
    if(Outside!=bOutside && Atmosphere.IsValid()) Atmosphere->SetExteriorView(Outside);
    if(!Outside){bOutside=false;return;}
    // Surveyed centre lines in metres, UE Y points west.
    static const FVector2D East[]={{-440,186.8},{-321.6,186.1},{-166.8,184.6},{-72,184.8},{114.4,182.4},{294.7,181.6},{367.2,182.9}};
    static const FVector2D West[]={{-440,199.2},{-334.7,199},{-194,197.6},{-71,197.3},{136.5,197.5},{280.5,195.4},{366.9,195.3}};
    for(const FCar& C:Cars)
    {
        auto* Body=C.Body.Get();
        if(!Body) continue;
        const auto* Lane=C.North?East:West;
        const double Travel=C.Travel;
        const double X=C.Offset;
        if(auto* M=C.Tail.Get()) M->SetScalarParameterValue(TEXT("Power"),C.Accel<-55. || C.Speed<35.?6.f:.5f);
        int32 I=1;
        while(I<6 && Lane[I].X*100.<X) ++I;
        const FVector2D D=Lane[I]-Lane[I-1];
        const double Y=Lane[I-1].Y*100.+(X-Lane[I-1].X*100.)*D.Y/D.X;
        const FVector Pos(X,Y,-38.);
        const bool Wrap=FMath::Abs(Body->GetActorLocation().X-X)>36000.;
        Body->SetActorLocationAndRotation(Pos,FRotator(0,FMath::RadiansToDegrees(FMath::Atan2(D.Y,D.X))+(C.North?0:180),0),
            false,nullptr,Wrap || !bOutside?ETeleportType::TeleportPhysics:ETeleportType::None);
        for(const auto& W:C.Wheels)
            if(W.IsValid()) W->SetRelativeRotation(FRotator(-FMath::RadiansToDegrees(Travel/C.Radius),0,0));
    }
    bOutside=true;
}

void ABernabeuShow::EndPlay(const EEndPlayReason::Type Reason)
{
    if(Atmosphere.IsValid() && Reason==EEndPlayReason::RemovedFromWorld)
        { Atmosphere->SetPitchExposure(1.f); Atmosphere->SetExteriorView(false); }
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
    bClose=bClosed;
}

void ABernabeuShow::RebuildRoof(bool bCreate)
{
    // Two banks of six trusses. Fixed vertex order permits incremental updates.
    const double Slide=Progress*Progress*(3.-2.*Progress);
    const double Step=108.+Slide*(1212.-108.);
    for(int32 Part=0;Part<2;++Part)
    {
        TArray<FVector> V,N;
        TArray<int32> Tri;
        TArray<FVector2D> UV;
        auto Quad=[&](FVector A,FVector B,FVector C,FVector D)
        {
            const int32 I=V.Num();
            V.Append({A,B,C,D});
            const FVector Normal=FVector::CrossProduct(B-A,D-A).GetSafeNormal();
            for(int32 J=0;J<4;++J) N.Add(Normal);
            if(bCreate)
            {
                Tri.Append({I,I+2,I+1,I,I+3,I+2});
                UV.Append({{0,0},{1,0},{1,1},{0,1}});
            }
        };
        auto Beam=[&](FVector P,FVector Q,double Width)
        {
            const FVector U(Width,0,0);
            const FVector W=FVector::CrossProduct(Q-P,U).GetSafeNormal()*Width;
            Quad(P+U+W,P-U+W,Q-U+W,Q+U+W);
            Quad(P-U-W,P+U-W,Q+U-W,Q-U-W);
            Quad(P+U-W,P+U+W,Q+U+W,Q+U-W);
            Quad(P-U+W,P-U-W,Q-U-W,Q-U+W);
        };
        for(int32 Side:{-1,1})
        {
            auto Point=[&](double J,double T,double Height)
            {
                return FVector(Side*(6060.-J*Step),T*4250.,7240.+225.*(1.-T*T)+Height);
            };
            for(int32 J=0;J<6;++J)
            {
                if(Part==1)
                {
                    for(int32 Edge:{-1,1})
                        Beam(Point(J,Edge,-206),Point(J,Edge,-266),29);
                }
                for(int32 K=0;K<24;++K)
                {
                    const double T=K/12.-1., U=(K+1)/12.-1.;
                    if(Part==1)
                    {
                        Beam(Point(J,T,0),Point(J,U,0),19);
                        Beam(Point(J,T,-205),Point(J,U,-205),13);
                        Beam(Point(J,T,K%2?-205:0),Point(J,U,K%2?0:-205),8);
                    }
                    else if(J<5)
                    {
                        auto Skin=[&](int32 L,double Z){
                            return Point(J+L/8.,Z,9.+(32.+95.*Slide)*FMath::Sin(PI*L/8.));
                        };
                        // Flexible edge seals sit on both tracks. End skirts close
                        // the gaps below the outermost arch and above the fixed roof.
                        if(!J) Quad(Point(0,T,9),Point(0,U,9),FVector(Side*6060.,U*4250,6890),FVector(Side*6060.,T*4250,6890));
                        for(int32 L=0;L<8;++L)
                        {
                            if(K==0 || K==23)
                            {
                                const double Edge=K==0?-1.:1.;
                                auto A=Skin(L,Edge), B=Skin(L+1,Edge);
                                Quad(A,B,FVector(B.X,B.Y,6975),FVector(A.X,A.Y,6975));
                            }
                            if(Side>0) Quad(Skin(L,U),Skin(L+1,U),Skin(L+1,T),Skin(L,T));
                            else Quad(Skin(L,T),Skin(L+1,T),Skin(L+1,U),Skin(L,U));
                        }
                    }
                }
            }
        }
        if(bCreate) Roof->CreateMeshSection(Part,V,Tri,N,UV,TArray<FColor>(),TArray<FProcMeshTangent>(),false);
        else Roof->UpdateMeshSection(Part,V,N,UV,TArray<FColor>(),TArray<FProcMeshTangent>());
    }
}

void ABernabeuShow::Tick(float Dt)
{
    Super::Tick(Dt);
    CSV_SCOPED_TIMING_STAT_EXCLUSIVE(MadridShow);
    Drive(Dt);
    if(!Match.IsValid()) return;
    const bool Live=Match->GetViewMode()==EAppViewMode::Live3DMatch;
    const auto& W=Match->GetSimWorld();
    const bool Changed=Live!=bLive;
    if(Changed)
    {
        bLive=Live;
        // Finish the post-stream GC at the walk-on boundary. Do not change
        // the engine GC interval or delay any normal in-play collections.
        if(Live && bColdStart && GEngine && W.MatchMinutes<=0)
        {
            GEngine->ForceGarbageCollection(false);
            bColdStart=false;
            UE_LOG(LogTemp,Display,TEXT("Madrid walk-on collection requested"));
        }
        LastSecond=-1;
        Goals=0;
        Cheer=Live?3.f:0.f;
        bSwap=false;
        float Demand=.92f;
        if(const auto* GI=Cast<UYFootballGameInstance>(GetGameInstance()))
        {
            Demand=FMath::Clamp(.91f+.009f*GI->StadiumLevel-.006f*(GI->TicketPriceEur-24),.25f,1.f);
            for(const auto& Fix:GI->LeagueFixtures)
                if(!Fix.bPlayed && Fix.Round==GI->CurrentRoundIndex+1 && Fix.AwayClubId==GI->UserClubNumericId)
                    bSwap=true;
            for(const auto& Cup:GI->UserCupFixtures)
                if(Cup.DayOfSeason==GI->CalendarDayOfSeason){ bSwap=!Cup.bIsHome;break; }
        }
        int32 Count=0;
        for(auto& Weak:Blocks)
        {
            if(auto* Block=Weak.Get())
            {
                if(Live) Block->SetAttendance(bSwap?.95f:Demand);
                Block->Spectators->SetVisibility(Live);
                Count+=Block->Spectators->GetInstanceCount();
            }
        }
        UE_LOG(LogTemp,Display,TEXT("Madrid attending %d live=%d away=%d"),Count,Live,bSwap);
        if(!Live) for(const auto& Text:Screens) Text->SetText(FText::FromString(TEXT("REAL MADRID")));
    }
    if(Changed || Live) UpdateFrontLODs(Changed);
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
    const float Next=FMath::Clamp(Progress+(bClose?1.f:-1.f)*(bReview?1.f/46.f:Dt/18.f),0.f,1.f);
    if(Next!=Progress)
    {
        Progress=Next;
        RebuildRoof(false);
        LightRoof();
        if(Atmosphere.IsValid()) Atmosphere->SetPitchExposure(1.f-Progress*Progress*(3.f-2.f*Progress));
        if(Progress==1.f || Progress==0.f)
            UE_LOG(LogTemp,Display,TEXT("Madrid roof %.2f at %.2f light %.0f shadow %d"),Progress,W.MatchMinutes,RoofLights[0]->Intensity,Roof->CastShadow?1:0);
    }
    if(!Live) return;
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
    if(LastSecond!=Sec || Total!=Goals || LastHalf!=W.Half || (Flash && Cheer-Dt<=3.f))
    {
        const FString H=Match->GetHomeClubAbbr(), A=Match->GetAwayClubAbbr();
        const FString Line=FString::Printf(TEXT("%s   %d - %d   %s    %02d:%02d"),
            *(bSwap?A:H),bSwap?W.AwayGoals:W.HomeGoals,bSwap?W.HomeGoals:W.AwayGoals,*(bSwap?H:A),Sec/60,Sec%60);
        const FText SharedLine=FText::FromString(Line);
        for(const auto& Text:Screens)
        {
            Text->SetText(SharedLine);
            Text->SetTextRenderColor(Cheer-Dt>3.f?FColor(255,190,25):FColor::White);
        }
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
