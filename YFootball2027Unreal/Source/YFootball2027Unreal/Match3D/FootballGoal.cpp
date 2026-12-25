#include "Match3D/FootballGoal.h"
#include "SimCore/GoalNet.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "ProceduralMeshComponent.h"
#if WITH_EDITOR
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#endif

AFootballGoal::AFootballGoal()
{
    PrimaryActorTick.bCanEverTick=false;
    Frame=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GoalFrame"));
    SetRootComponent(Frame);
    Weave=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GoalWeave"));
    Weave->SetupAttachment(Frame);
    Moving=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("GoalMotion"));
    Moving->SetupAttachment(Frame);
    Moving->SetVisibility(false);
    Frame->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Weave->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Moving->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Moving->SetCanEverAffectNavigation(false);
}

void AFootballGoal::EnsurePair(UWorld* World)
{
    // Bind the regulation opening on the existing actors. Do not duplicate
    // goals on a streamed ground or write over the level's original assets.
    auto LoadPair=[](const FString& Version,UStaticMesh*& Posts,UStaticMesh*& Mesh)
    {
        const FString Dir=TEXT("/Game/MatchGoal/")+Version;
        const FString A=Dir+TEXT("/GoalFrame/GoalFrame"), B=Dir+TEXT("/GoalWeave/GoalWeave");
        if (!FPackageName::DoesPackageExist(A) || !FPackageName::DoesPackageExist(B)) return false;
        Posts=LoadObject<UStaticMesh>(nullptr,*(A+TEXT(".GoalFrame")));
        Mesh=LoadObject<UStaticMesh>(nullptr,*(B+TEXT(".GoalWeave")));
        return Posts && Mesh;
    };
    UStaticMesh *Posts=nullptr,*Mesh=nullptr;
    if (!LoadPair(TEXT("V002"),Posts,Mesh) && !LoadPair(TEXT("V001"),Posts,Mesh)) return;
    for (int Side:{-1,1})
    {
        AFootballGoal* Goal=nullptr;
        for (TActorIterator<AFootballGoal> It(World);It;++It)
            if (It->End()==Side) { Goal=*It; break; }
        if (!Goal)
            Goal=World->SpawnActor<AFootballGoal>(FVector(Side*100.f*YSim::PitchHalfX,0,0),FRotator(0,Side>0?0:180,0));
        if (!Goal) continue;
        if (Goal->Frame->GetStaticMesh()!=Posts || Goal->Weave->GetStaticMesh()!=Mesh)
        {
            Goal->Frame->SetMobility(EComponentMobility::Movable);
            Goal->Weave->SetMobility(EComponentMobility::Movable);
        }
        Goal->Frame->SetStaticMesh(Posts);
        Goal->Weave->SetStaticMesh(Mesh);
#if WITH_EDITOR
        if (FParse::Param(FCommandLine::Get(),TEXT("Match46")))
            UE_LOG(LogTemp,Display,TEXT("Size46 end=%d frame=%s net=%s"),Side,
                   *GetPathNameSafe(Goal->Frame->GetStaticMesh()),*GetPathNameSafe(Goal->Weave->GetStaticMesh()));
#endif
    }
#if WITH_EDITOR
    if (FParse::Param(FCommandLine::Get(),TEXT("Match46")))
    {
        // Measure the inside faces on the imported enamel, in UE centimetres.
        if (FMeshDescription* Source=Posts->GetMeshDescription(0))
        {
            const auto Slots=FStaticMeshAttributes(*Source).GetPolygonGroupMaterialSlotNames();
            double HalfWidth=999,Height=999;
            for (FTriangleID ID:Source->Triangles().GetElementIDs())
            {
                if (Slots[Source->GetTrianglePolygonGroup(ID)]!=TEXT("Enamel")) continue;
                double MinY=999,MaxY=-999,MinZ=999;
                for (auto Vertex:Source->GetTriangleVertices(ID))
                {
                    const FVector P(Source->GetVertexPosition(Vertex));
                    if (P.Z<10.) HalfWidth=FMath::Min(HalfWidth,FMath::Abs(P.Y));
                    MinY=FMath::Min(MinY,P.Y);
                    MaxY=FMath::Max(MaxY,P.Y);
                    MinZ=FMath::Min(MinZ,P.Z);
                }
                // Only the long triangles of the crossbar span both posts.
                if (MaxY-MinY>700.) Height=FMath::Min(Height,MinZ);
            }
            UE_LOG(LogTemp,Display,TEXT("Size46 frame=%s clear_cm=%.3fx%.3f"),*Posts->GetPathName(),2*HalfWidth,Height);
        }
    }
#endif
}

void AFootballGoal::Present(const YSim::FGoalNet* Net)
{
    if(!Net || Net->End!=End() || Net->Points.empty() || !Net->Touched)
    {
        if(bMoving)
        {
            Moving->SetVisibility(false);
            Weave->SetVisibility(true);
            bMoving=false;
        }
        return;
    }
    const auto& Pattern=YSim::Goal::Model();
    if(!ensure(Net->Points.size()==Pattern.Knots.size()))return;
    // The same four-sided strands as the idle asset. Evolve actual 3D chord
    // directions and smooth normals, without rebuilding indices or collisions.
    const bool bFirst=Vertices.IsEmpty();
    TArray<int32> Indices;
    if(bFirst)
    {
        Vertices.SetNumUninitialized(Pattern.Cords.size()*8);
        Normals.SetNumUninitialized(Vertices.Num());
        Indices.Reserve(Pattern.Cords.size()*24);
    }
    int32 Base=0;
    for(const auto& L:Pattern.Cords)
    {
        const auto& PA=Net->Points[L.A];
        const auto& PB=Net->Points[L.B];
        const FVector A=FVector(PA.X,PA.Y,PA.Z)*100.,B=FVector(PB.X,PB.Y,PB.Z)*100.;
        const FVector T=(B-A).GetSafeNormal();
        const FVector Axis=FMath::Abs(T.Z)<.83 ? FVector::UpVector : FVector::RightVector;
        const FVector U=FVector::CrossProduct(T,Axis).GetSafeNormal();
        const FVector W=FVector::CrossProduct(T,U);
        const FVector Ring[]={U,W,-U,-W};
        const double Radius=L.Border?.6:100.*YSim::Goal::CordRadius;
        for(int K=0;K<4;++K)
        {
            const int J=Base+2*K;
            Normals[J]=Normals[J+1]=Ring[K];
            Vertices[J]=A+Ring[K]*Radius;
            Vertices[J+1]=B+Ring[K]*Radius;
            if(bFirst)
            {
                const int Next=Base+2*((K+1)%4);
                Indices.Append({J,J+1,Next, Next,J+1,Next+1});
            }
        }
        Base+=8;
    }
    if(bFirst)
    {
        Moving->SetMaterial(0,Weave->GetMaterial(0));
        Moving->CreateMeshSection(0,Vertices,Indices,Normals,{},{},{},false);
    }
    else Moving->UpdateMeshSection(0,Vertices,Normals,{},{},{});
    if(!bMoving)
    {
        Weave->SetVisibility(false);
        Moving->SetVisibility(true);
        bMoving=true;
#if WITH_EDITOR
        if(FParse::Param(FCommandLine::Get(),TEXT("GoalTelemetry")))
            UE_LOG(LogTemp,Display,TEXT("GOAL CONTACT end=%d strands=%d visible=%d"),End(),
                   int32(Pattern.Cords.size()),int(!IsHidden() && Moving->IsVisible() && !Weave->IsVisible()));
#endif
    }
}

#if WITH_EDITOR
int32 AFootballGoal::StripEmbeddedGoal(UStaticMeshComponent* Source,UStaticMesh* Derived,bool bApply)
{
    if(!Source || !Derived || !Derived->GetPathName().StartsWith(TEXT("/Game/MatchGoal/V001/Fields/")))return -1;
    auto* Mesh=Derived->GetMeshDescription(0);
    if(!Mesh || Derived->GetNumSourceModels()!=1)return -2;
    const auto ToWorld=Source->GetComponentTransform();
    TSet<FTriangleID> Old;
    FStaticMeshAttributes Original(*Mesh);
    const auto Names=Original.GetPolygonGroupMaterialSlotNames();
    int Left=0,Right=0;
    for(FTriangleID ID:Mesh->Triangles().GetElementIDs())
    {
        bool Inside=true;
        int Side=0;
        for(const auto Vertex:Mesh->GetTriangleVertices(ID))
        {
            const auto P=ToWorld.TransformPosition(FVector(Mesh->GetVertexPosition(Vertex)));
            const int Sign=P.X>0?1:-1;
            if((Side && Sign!=Side) || FMath::Abs(P.X)<5235. || FMath::Abs(P.X)>5560. ||
                FMath::Abs(P.Y)>460. || P.Z< -9. || P.Z>310.) {Inside=false;break;}
            Side=Sign;
        }
        if(!Inside) continue;
        // MatchTrim also includes thousands of grass blades in this volume.
        if(Derived->GetName()==TEXT("MatchTrim") || Derived->GetName()==TEXT("MatchPitch"))
        {
            const auto Group=Mesh->GetTrianglePolygonGroup(ID);
            if(!Names.IsValid() || !Names[Group].ToString().StartsWith(TEXT("pitch_goal_")))continue;
        }
        Old.Add(ID);
        if(Side<0)++Left;else ++Right;
    }
    UE_LOG(LogTemp,Display,TEXT("Goal replacement %s west=%d east=%d total=%d apply=%d"),
        *Derived->GetName(),Left,Right,Mesh->Triangles().Num(),int(bApply));
    if(!bApply)return Old.Num();
    if(Left<30 || Right<30 || Old.Num()>=Mesh->Triangles().Num() || Derived==Source->GetStaticMesh()) return -3;
    // Imported LODs may have sparse or suspended adjacency indices. Build a
    // fresh connected mesh, preserving the source's seams and material slots.
    FMeshDescription Field;
    FStaticMeshAttributes Out(Field);
    Out.Register();
    auto UV=Out.GetVertexInstanceUVs();
    const auto SrcUV=Original.GetVertexInstanceUVs();
    UV.SetNumChannels(SrcUV.GetNumChannels());
    for(const auto Group:Mesh->PolygonGroups().GetElementIDs())
    {
        Field.CreatePolygonGroupWithID(Group);
        Out.GetPolygonGroupMaterialSlotNames()[Group]=Names[Group];
    }
    TMap<FVertexID,FVertexID> VerticesBySource;
    TMap<FVertexInstanceID,FVertexInstanceID> Corners;
    for(const auto ID:Mesh->Triangles().GetElementIDs())
    {
        if(Old.Contains(ID))continue;
        FVertexInstanceID Tri[3];
        int I=0;
        for(const FVertexInstanceID Corner:Mesh->GetTriangleVertexInstances(ID))
        {
            auto& NewCorner=Corners.FindOrAdd(Corner,FVertexInstanceID(INDEX_NONE));
            if(NewCorner.GetValue()==INDEX_NONE)
            {
                const auto V=Mesh->GetVertexInstanceVertex(Corner);
                auto& NewVertex=VerticesBySource.FindOrAdd(V,FVertexID(INDEX_NONE));
                if(NewVertex.GetValue()==INDEX_NONE)
                {
                    NewVertex=Field.CreateVertex();
                    Out.GetVertexPositions()[NewVertex]=Mesh->GetVertexPosition(V);
                }
                NewCorner=Field.CreateVertexInstance(NewVertex);
                Out.GetVertexInstanceNormals()[NewCorner]=Original.GetVertexInstanceNormals()[Corner];
                Out.GetVertexInstanceTangents()[NewCorner]=Original.GetVertexInstanceTangents()[Corner];
                Out.GetVertexInstanceBinormalSigns()[NewCorner]=Original.GetVertexInstanceBinormalSigns()[Corner];
                Out.GetVertexInstanceColors()[NewCorner]=Original.GetVertexInstanceColors()[Corner];
                for(int C=0;C<SrcUV.GetNumChannels();++C)UV.Set(NewCorner,C,SrcUV.Get(Corner,C));
            }
            Tri[I++]=NewCorner;
        }
        Field.CreateTriangle(Mesh->GetTrianglePolygonGroup(ID),Tri);
    }
    if(Field.Triangles().Num()!=Mesh->Triangles().Num()-Old.Num())return -4;
    Derived->Modify();
    Derived->ModifyMeshDescription(0);
    *Mesh=MoveTemp(Field);
    Derived->CommitMeshDescription(0);
    Derived->Build();
    Derived->MarkPackageDirty();
    return Old.Num();
}
#endif
