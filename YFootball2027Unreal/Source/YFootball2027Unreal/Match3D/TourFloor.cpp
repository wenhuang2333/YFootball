#include "VenueTour.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/Compression.h"
#if WITH_EDITOR
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "MeshDescription.h"
#include "Match3D/PlayingSurface.h"
#include "Match3D/SupporterSection.h"
#endif

namespace
{
    constexpr int8 Blocked = 127, Void = -128;
    FString SurveyPath(const FTourPlace& Place)
    {
        return FPaths::ProjectContentDir()/TEXT("TourGrounds")/(FString(Place.Key)+TEXT(".floor"));
    }
}

bool FVenueTour::Available(int32 Destination)
{
    return Places().IsValidIndex(Destination) && FPaths::FileExists(SurveyPath(Places()[Destination]));
}

bool FTourFloor::Load(const FTourPlace& Place, const FVector& Centre)
{
    Side = 2*Place.HalfSize*100/Cell;
    Origin = Centre - FVector(Place.HalfSize*100,Place.HalfSize*100,0);
    TArray<uint8> Bytes;
    Heights.SetNumUninitialized(Side*Side);
    const bool Decoded= FFileHelper::LoadFileToArray(Bytes,*SurveyPath(Place)) && Bytes.Num()>0 &&
        FCompression::UncompressMemory(NAME_Zlib,Heights.GetData(),Heights.Num(),Bytes.GetData(),Bytes.Num());
    if(!Decoded) Heights.Reset();
    return Decoded;
}

bool FTourFloor::Height(const FVector& Point, double& Out, int Radius) const
{
    if(Heights.IsEmpty()) return false;
    const int X=FMath::FloorToInt((Point.X-Origin.X)/Cell);
    const int Y=FMath::FloorToInt((Point.Y-Origin.Y)/Cell);
    if (X<Radius || Y<Radius || X>=Side-Radius || Y>=Side-Radius) return false;
    const int Mid=X+Side*Y;
    const int H=Heights[Mid];
    for (int J=-Radius;J<=Radius;++J)
        for (int I=-Radius;I<=Radius;++I)
        {
            const int V=Heights[Mid+I+Side*J];
            if (V==Void || V==Blocked || FMath::Abs(V-H)>24) return false;
        }
    Out=Origin.Z+H;
    return true;
}

#if WITH_EDITOR
// Orthographic survey of the ground storey. Sublevels deliberately ship without physics.
// Mark a cell under a wall even when the wall's projected triangle has zero area.
bool FTourFloor::Survey(UWorld* World, const FTourPlace& Place, const FVector& Centre, const ULevel* Level)
{
    Side=2*Place.HalfSize*100/Cell;
    Origin=Centre-FVector(Place.HalfSize*100,Place.HalfSize*100,0);
    Heights.Init(Void,Side*Side);
    const FBox Region(Origin-FVector(0,0,100),Origin+FVector(Side*Cell,Side*Cell,230));
    auto Raster=[&](FVector A,FVector B,FVector C)
    {
        const double L=FMath::Min3(A.Z,B.Z,C.Z), H=FMath::Max3(A.Z,B.Z,C.Z);
        if (L>205 || H< -100) return;
        const int X0=FMath::Max(0,FMath::FloorToInt(FMath::Min3(A.X,B.X,C.X)/Cell));
        const int X1=FMath::Min(Side-1,FMath::FloorToInt(FMath::Max3(A.X,B.X,C.X)/Cell));
        const int Y0=FMath::Max(0,FMath::FloorToInt(FMath::Min3(A.Y,B.Y,C.Y)/Cell));
        const int Y1=FMath::Min(Side-1,FMath::FloorToInt(FMath::Max3(A.Y,B.Y,C.Y)/Cell));
        if (X1<X0 || Y1<Y0) return;
        const FVector U=B-A, V=C-A, N=U^V;
        if (H>30 || FMath::Abs(N.Z)<.78*N.Size())
        {
            if (H<18) return;
            // Clip each row of a projected triangle. This also covers both long thin rails and posts.
            for (int Y=Y0;Y<=Y1;++Y)
            {
                double Left=DBL_MAX,Right=-DBL_MAX;
                auto Edge=[&](FVector P,FVector Q)
                {
                    if(P.Y>Q.Y) Swap(P,Q);
                    if(P.Y>(Y+1)*Cell || Q.Y<Y*Cell) return;
                    const double D=Q.Y-P.Y;
                    const double X=D<1.e-6?P.X:FMath::Lerp(P.X,Q.X,FMath::Max(0.,(Y*Cell-P.Y)/D));
                    const double Z=D<1.e-6?Q.X:FMath::Lerp(P.X,Q.X,FMath::Min(1.,((Y+1)*Cell-P.Y)/D));
                    Left=FMath::Min3(Left,X,Z); Right=FMath::Max3(Right,X,Z);
                };
                Edge(A,B); Edge(B,C); Edge(C,A);
                if(Left>Right) continue;
                const int End=FMath::Min(X1,FMath::FloorToInt(Right/Cell));
                for(int X=FMath::Max(X0,FMath::FloorToInt(Left/Cell));X<=End;++X)
                    Heights[Y*Side+X]=Blocked;
            }
            return;
        }
        if (FMath::Abs(N.Z)<1.e-6) return;
        for(int Y=Y0;Y<=Y1;++Y)
            for(int X=X0;X<=X1;++X)
            {
                const double DX=(X+.5)*Cell-A.X,DY=(Y+.5)*Cell-A.Y;
                const double I=(DX*V.Y-DY*V.X)/N.Z,J=(DY*U.X-DX*U.Y)/N.Z;
                if(I< -1.e-6 || J< -1.e-6 || I+J>1.000001) continue;
                const int Z=FMath::RoundToInt(A.Z+I*U.Z+J*V.Z);
                int8& Slot=Heights[Y*Side+X];
                if(Z>=-100 && Z>Slot) Slot=int8(Z);
            }
    };
    for (TActorIterator<AActor> It(World);It;++It)
    {
        // A retired venue may still be pending garbage collection on a fast transfer.
        if(It->GetLevel()!=World->PersistentLevel && It->GetLevel()!=Level) continue;
        if(It->IsHidden() || It->IsA<ASupporterSection>() || It->IsA<APlayingSurface>()) continue;
        TInlineComponentArray<UStaticMeshComponent*> Parts(*It);
        for (auto* Part:Parts)
        {
            UStaticMesh* Mesh=Part->GetStaticMesh();
            if(!Mesh || !Part->IsVisible() || Part->bHiddenInGame || !Region.Intersect(Part->Bounds.GetBox())) continue;
            auto* Batch=Cast<UInstancedStaticMeshComponent>(Part);
            auto* Source=Mesh->GetMeshDescription(0);
            if(!Source) continue;
            const FBox Box=Mesh->GetBoundingBox();
            for(int K=0;K<(Batch?Batch->GetInstanceCount():1);++K)
            {
                FTransform T=Part->GetComponentTransform();
                if(Batch && !Batch->GetInstanceTransform(K,T,true)) continue;
                if(!Region.Intersect(Box.TransformBy(T))) continue;
                T.AddToTranslation(-Origin);
                for(FTriangleID Tri:Source->Triangles().GetElementIDs())
                {
                    const auto Vs=Source->GetTriangleVertices(Tri);
                    auto P=[&](int I){ return T.TransformPosition(FVector(Source->GetVertexPosition(Vs[I]))); };
                    Raster(P(0),P(1),P(2));
                }
            }
        }
    }
    int32 Size=FCompression::CompressMemoryBound(NAME_Zlib,Heights.Num());
    TArray<uint8> Packed;
    Packed.SetNumUninitialized(Size);
    if (!FCompression::CompressMemory(NAME_Zlib,Packed.GetData(),Size,Heights.GetData(),Heights.Num())) return false;
    Packed.SetNum(Size);
    UE_LOG(LogTemp,Display,TEXT("TOUR survey %s size=%d centre=%d"),Place.Key,Size,int(Heights[(Side+1)*Side/2]));
    if (FParse::Param(FCommandLine::Get(),TEXT("TourCity")))
    {
        FString Report;
        if (!FParse::Value(FCommandLine::Get(),TEXT("TourReport="),Report)) return false;
        return FFileHelper::SaveArrayToFile(Packed,*(Report/(FString(Place.Key)+TEXT("_city.floor"))));
    }
    const int32 Middle=(Side+1)*Side/2;
    if(Heights[Middle]==Void || Heights[Middle]==Blocked)
    {
        // The actual field can have a permanent centre cone. Permit a walkable
        // start but never overwrite a usable file with a wholly empty survey.
        double H;
        if(!Height(Centre+FVector(-1550,-1780,0),H,2)) return false;
    }
    return FFileHelper::SaveArrayToFile(Packed,*SurveyPath(Place));
}
#endif
