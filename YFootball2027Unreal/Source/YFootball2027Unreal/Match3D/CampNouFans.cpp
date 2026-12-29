#include "Match3D/CampNouFans.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include <cmath>

namespace CampSeats
{
constexpr double Turn=6.2831853071795864769;
constexpr int32 Channels=5;
struct FTier
{
    double Start, Height, Step;
    int32 RowCount, Sections, Anchors;
};
constexpr FTier Tiers[]={{0.,.8,.265,31,32,25080},{20.,13.,.395,34,40,35514},{44.,37.5,.51,35,52,44072}};

// Reconstruct the actual arc-length sample used for the moulded seat banks.
// Keep metres and the right-handed Blender orientation until after the bend.
FVector2D Plan(double A,double D)
{
    const double N=2.55+3.6*std::pow(FMath::Max(0.,1.-D/75.),2.6);
    const double X=std::cos(A),Y=std::sin(A);
    const double K=std::pow(std::pow(std::abs(X),N)+std::pow(std::abs(Y),N),-1./N);
    return FVector2D((64.+D)*X*K,(44.+D)*Y*K);
}

FIntPoint Cell(FVector V)
{
    return FIntPoint(FMath::FloorToInt(V.X*.001),FMath::FloorToInt(V.Y*.001));
}

// A ticket, rather than its position inside an instance buffer, determines
// outfit and motion. The same people keep their seats across demand changes.
float Random(uint32 N)
{
    N^=N>>16; N*=0x7feb352dU; N^=N>>15; N*=0x846ca68bU; N^=N>>16;
    return float(N&0x00ffffffU)/16777216.f;
}

int32 Shirt(FVector2D XY,FVector2D Center,int32 TierIndex,int32 J,bool bBehindGoal,float Draw)
{
    // The second half of the seat bank is a rotated duplicate. Use the
    // original arc sample here so the tops line up with both sets of seats.
    if(TierIndex==1 && Draw<.92f && std::abs(XY.Y)>60.)
    {
        const double U=XY.X/17.,V=(J-16)/15.;
        const double Edge=1.-1.42*FMath::Square(FMath::Min(0.,V+.22));
        const double Top=.92-.125*FMath::Square(std::sin(Turn*U));
        if(std::abs(U)<Edge && V>-1. && V<Top)
        {
            if(std::abs(U)>Edge-.08 || V<-.91 || V>Top-.09) return 3;
            if(V>-.15 && V<.21)
            {
                static constexpr const char* Letters[]={"111101001100100","111100100100111","110101110101110"};
                const int32 Column=int32((XY.X+5.28)/.66);
                if(Column>=0 && Column<15 && Column%5<3 && J>=14 && J<=18 &&
                    Letters[Column/5][(18-J)*3+Column%5]=='1') return 5;
                return 3;
            }
            if(V>.17)
            {
                if(U>0.) return int32(U*10.)%2?0:3;
                return std::abs(U+.46)<.10 || std::abs(V-.51)<.10 ? 0:4;
            }
            if(std::hypot(U,V+.48)<.20) return 3;
            return int32((U+1.)*4.)%2 ? 1:0;
        }
    }
    if(TierIndex==1 && Draw<.92f && std::abs(XY.X)>80.)
    {
        const double U=XY.Y/11.,V=(J-16)/13.;
        if(std::hypot(U,V)<1.)
        {
            const double Arc=V+.27*U*U+.12*U;
            if(std::abs(U)<.78 && (std::abs(Arc-.43)<.085 || std::abs(Arc-.09)<.085 || std::abs(Arc+.23)<.085)) return 5;
            return 3;
        }
    }
    if(TierIndex==2 && Center.X<-87. && Center.Y>22. && Center.Y<52.) return Draw<.53f?4:5;
    const float Team=bBehindGoal?.84f:.66f;
    if(Draw<Team)
    {
        const float T=Draw/Team;
        if(T<.42f) return 2;
        return T<(TierIndex==0?.85f:TierIndex==1?.70f:.53f)?0:1;
    }
    if(Draw<Team+.055f) return 3;
    if(Draw<Team+.108f) return 4;
    return Draw<.932f?5:6;
}

struct FGeometry
{
    TArray<FVector> Vertices, Normals;
    TArray<FVector2D> Coordinates;
    TArray<FProcMeshTangent> Tangents;
    TArray<int32> Indices;
    void Add(FVector P,FVector N,FVector Right,double U,double V)
    {
        Vertices.Add(P); Normals.Add(N); Tangents.Emplace(Right,false);
        Coordinates.Emplace(U,V);
    }
    void Cell(int32 I,int32 Width,bool bReverse=false)
    {
        if(bReverse) Indices.Append({I,I+Width+1,I+1,I,I+Width,I+Width+1});
        else Indices.Append({I,I+1,I+Width+1,I,I+Width+1,I+Width});
    }
    void Cylinder(FVector Base,double Radius,double Height)
    {
        const int32 Start=Vertices.Num();
        for(int32 J=0; J<2; ++J)
        {
            for(int32 K=0; K<=8; ++K)
            {
                const double A=K*Turn/8.;
                const FVector N(std::cos(A),std::sin(A),0.);
                Add(Base+N*Radius+FVector(0,0,J*Height),N,FVector(-N.Y,N.X,0),-1.,J);
                if(J==0 && K<8) Cell(Start+K,9);
            }
        }
    }
    void Upload(UProceduralMeshComponent* Mesh,UMaterialInterface* Finish)
    {
        Mesh->ClearAllMeshSections();
        if(Vertices.IsEmpty()) return;
        Mesh->SetMaterial(0,Finish);
        Mesh->CreateMeshSection(0,Vertices,Indices,Normals,Coordinates,TArray<FColor>(),Tangents,false);
    }
};
}

ACampNouFans::ACampNouFans()
{
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.TickGroup=TG_PostUpdateWork;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("BowlOrigin")));
    Display=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("MatchScreens"));
    Pennants=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("SupporterFlags"));
    for(UProceduralMeshComponent* Part:{Display.Get(),Pennants.Get()})
    {
        Part->SetupAttachment(RootComponent);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetCanEverAffectNavigation(false);
        Part->SetVisibleInRayTracing(false);
        Part->SetCastShadow(false);
        Part->bAffectDistanceFieldLighting=false;
    }
    Pennants->SetBoundsScale(1.08f);
}

void ACampNouFans::BeginPlay()
{
    Super::BeginPlay();
    if(GetNetMode()==NM_DedicatedServer) { SetActorTickEnabled(false); return; }
    FParse::Value(FCommandLine::Get(),TEXT("CNFanQuality="),CrowdQuality);
    FParse::Value(FCommandLine::Get(),TEXT("CNAttendance="),Attendance);
    FParse::Value(FCommandLine::Get(),TEXT("CNActivity="),Activity);
    CrowdQuality=FMath::Clamp(CrowdQuality,0,3);
    Attendance=GetLevel()==GetWorld()->PersistentLevel ? FMath::Clamp(Attendance,0.f,1.f) : 0.f;
    Activity=FMath::Clamp(Activity,0.f,1.f);
    if(RowMeshes.Num()!=3 || PortraitMeshes.Num()!=6 ||
        (!MiddleMeshes.IsEmpty() && (MiddleMeshes.Num()!=3 || MiddleMeshes.Contains(nullptr))) ||
        RowMeshes.Contains(nullptr) || PortraitMeshes.Contains(nullptr))
    {
        UE_LOG(LogTemp,Error,TEXT("CN FANS incomplete supporter meshes"));
        SetActorTickEnabled(false);
        return;
    }
    for(const auto& Pair:FanFinishes)
        if(Pair.Value) Dynamic.Add(Pair.Key,UMaterialInstanceDynamic::Create(Pair.Value,this));
    for(FName Key : {FName(TEXT("Top")), FName(TEXT("Band")), FName(TEXT("Skin")), FName(TEXT("Face")),
            FName(TEXT("Denim")), FName(TEXT("Pearl")), FName(TEXT("Iris")), FName(TEXT("Locks")),
            FName(TEXT("Display")), FName(TEXT("Flags"))})
    {
        if(!Dynamic.FindRef(Key))
        {
            UE_LOG(LogTemp,Error,TEXT("CN FANS missing material %s"),*Key.ToString());
            SetActorTickEnabled(false);
            return;
        }
    }
    for(UStaticMesh* Item:RowMeshes) Rows.Add(CreateBank(Item));
    for(UStaticMesh* Item:PortraitMeshes) Portraits.Add(CreateBank(Item));
    for(UStaticMesh* Item:MiddleMeshes) Portraits.Add(CreateBank(Item));
    bPrepared=true;
    MountDisplays();
    PushScore();
    ApplyConditions(Darkness,Wetness,Ice,Breeze);
    SetActivity(Activity);
    PlaceFans();
}

UInstancedStaticMeshComponent* ACampNouFans::CreateBank(UStaticMesh* Model)
{
    auto* Component=NewObject<UInstancedStaticMeshComponent>(this);
    Component->SetupAttachment(RootComponent);
    Component->SetMobility(EComponentMobility::Movable);
    Component->SetStaticMesh(Model);
    Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Component->SetCanEverAffectNavigation(false);
    Component->SetVisibleInRayTracing(false);
    Component->SetCastShadow(false);
    Component->bAffectDistanceFieldLighting=false;
    Component->SetBoundsScale(1.25f);
    Component->SetNumCustomDataFloats(CampSeats::Channels);
    for(int32 I=0; I<Model->GetStaticMaterials().Num(); ++I)
    {
        FString Slot=Model->GetStaticMaterials()[I].MaterialSlotName.ToString();
        Slot.RemoveFromStart(TEXT("BE_"));
        if(Slot==TEXT("Tyre") || Slot==TEXT("Charcoal")) Slot=TEXT("Denim");
        if(Slot==TEXT("Crimson")) Slot=TEXT("Band");
        // Mid-distance eyes and lip are modelled islands in solid dark
        // colours. Unlike the portraits, they have no dedicated iris atlas.
        if(Slot==TEXT("Hair") || Slot==TEXT("Eye") || Slot==TEXT("Lip")) Slot=TEXT("Locks");
        UMaterialInstanceDynamic* Finish=Dynamic.FindRef(FName(*Slot));
        if(!Finish)
        {
            UE_LOG(LogTemp,Error,TEXT("CN FANS unsupported slot %s on %s"),*Slot,*Model->GetName());
            Finish=Dynamic.FindRef(TEXT("Top"));
        }
        Component->SetMaterial(I,Finish);
    }
    Component->RegisterComponent();
    return Component;
}

void ACampNouFans::PlaceFans()
{
    using namespace CampSeats;
    for(auto& Group:Rows)
    {
        Group->ClearInstances();
        Group->SetWorldPositionOffsetDisableDistance(CrowdQuality==1 ? 8500 : CrowdQuality==2 ? 15200 : 22800);
    }
    for(auto& Group:Portraits) Group->ClearInstances();
    for(auto& Ids:PresentedIds) Ids.Reset();
    Tickets.Reset(); Cells.Reset(); CloseTickets.Reset(); PortraitTickets.Reset(); bEyeReady=false;
    OccupiedSeats=0;
    if(CrowdQuality==0 || Attendance<=0.f)
    {
        MountFlags();
        UE_LOG(LogTemp,Display,TEXT("CN FANS tier=off occupied=0 flags=0 screens=3"));
        return;
    }
    TArray<FTransform> Positions[3];
    TArray<float> Attributes[3];
    int32 Anchors[3]={},Occupied[3]={},Restricted=0;
    for(int32 Layer=0; Layer<3; ++Layer)
    {
        const FTier& Bank=Tiers[Layer];
        const double Section=Turn/Bank.Sections;
        // Compute both halves from the first one, just as the linked .blend banks are built.
        for(int32 J=0; J<Bank.RowCount; ++J)
        {
            const double D=Bank.Start+J*.8+.39;
            const double Z=Bank.Height+J*Bank.Step+.00235*J*J;
            for(int32 I=0; I<Bank.Sections/2; ++I)
            {
                const double A=(I-.5)*Section;
                const FVector2D Gate=Plan(I*Section,Bank.Start+8.);
                const bool bDoor=Layer!=1 || (std::abs(Gate.X)>19. && std::abs(Gate.Y)>14.);
                double Length[19]={};
                FVector2D Prev=Plan(A,D);
                for(int32 P=1; P<=18; ++P)
                {
                    const FVector2D Next=Plan(A+P*Section/18.,D);
                    Length[P]=Length[P-1]+(Next-Prev).Size();
                    Prev=Next;
                }
                const int32 Count=int32((Length[18]-1.38)/.495);
                int32 M=1;
                for(int32 K=0; K<Count; ++K)
                {
                    const double Delta=(K+.5-Count*.5)*.495;
                    if(bDoor && J>=7 && J<=13 && std::abs(Delta)<1.61) continue;
                    // Omit both mirror banks while preserving all other seat IDs and colours.
                    if(bPublicCrossAisles && Layer==0 && I==Bank.Sections/4 && (J==5 || J==6)) continue;
                    Anchors[Layer]+=2;
                    // The last three rows below hospitality have <1.70 m clear headroom.
                    if(Layer==1 && D>41. && 29.2-Z<1.9) { Restricted+=2; continue; }
                    const double F=Delta+Length[18]*.5;
                    while(M<18 && Length[M]<F) ++M;
                    const double T=A+(M-1+(F-Length[M-1])/(Length[M]-Length[M-1]))*Section/18.;
                    const FVector2D XY=Plan(T,D);
                    const FVector2D Tangent=Plan(T+.0001,D)-Plan(T-.0001,D);
                    const double BaseYaw=180.-FMath::RadiansToDegrees(std::atan2(Tangent.Y,Tangent.X));
                    for(int32 Side=0; Side<2; ++Side)
                    {
                        const int32 Block=I+Side*(Bank.Sections/2);
                        const uint32 Code=uint32((((Layer*64+Block)*40+J)*128+K));
                        const float SeatSeed=Random(Code+574009U);
                        const float Family=Random(Code/3+102173U);
                        const bool bBehindGoal=std::abs(XY.X)>62. && std::abs(XY.Y)<30.;
                        const float Weight=bBehindGoal?1.25f:Layer==2?.88f:1.f;
                        const float Fill=Attendance*Weight/(1.f+(Weight-1.f)*Attendance);
                        if((SeatSeed<.57f?Family:Random(Code+1180777U))>=Fill) continue;
                        if(CrowdQuality==1 && Random(Code+304745U)>(Layer==0?.83f:.56f)) continue;
                        const float Identity=.015f+.97f*Random(Code+1208011U);
                        const float Roll=Random(Code+1578369U);
                        const int32 Pose=Roll<(bBehindGoal?.23f:.104f)?2:Roll<(bBehindGoal?.61f:.39f)?1:0;
                        const int32 Look=Pose+(Random(Code+16637U)<.5f ? 3:0);
                        const FVector2D Center=XY*(Side?-1.:1.);
                        const int32 Kit=Shirt(XY,Center,Layer,J,bBehindGoal,Random(Code+307301U));
                        const double Yaw=BaseYaw+Side*180.+(Random(Code+587U)-.5f)*6.;
                        const FRotator Facing(0.,Yaw,0.);
                        const FVector Front=Facing.RotateVector(FVector::RightVector);
                        const double H=.905+.079*Random(Code+10687U);
                        const FVector Scale(.814+.076*Random(Code+601U),.862,H);
                        const FVector Origin=FVector(Center.X*100.,-Center.Y*100.,Z*100.-.68)-Front*4.8;
                        const FTransform Tr(Facing,Origin,Scale);
                        const int32 RowIndex=Positions[Pose].Add(Tr);
                        const float Data[Channels]={Pose+Identity,Kit+Identity,float(Front.X),float(Front.Y),float(T+Side*Turn*.5+Layer*.13)};
                        Attributes[Pose].Append(Data,Channels);
                        ++Occupied[Layer];
                        if(CrowdQuality>=2)
                        {
                            FTicket& Person=Tickets.AddDefaulted_GetRef();
                            Person.Seat=Tr; Person.RowIndex=RowIndex; Person.Look=Look;
                            FMemory::Memcpy(Person.Data,Data,sizeof(Data));
                            Cells.FindOrAdd(Cell(Origin)).Add(Tickets.Num()-1);
                        }
                    }
                }
            }
        }
        const int32 Expected=Bank.Anchors-((bPublicCrossAisles && Layer==0)?96:0);
        if(Anchors[Layer]!=Expected)
            UE_LOG(LogTemp,Error,TEXT("CN FANS tier %d anchor mismatch %d expected %d"),Layer+1,Anchors[Layer],Expected);
        OccupiedSeats+=Occupied[Layer];
    }
    for(int32 Pose=0; Pose<3; ++Pose)
    {
        if(Positions[Pose].IsEmpty()) continue;
        Rows[Pose]->AddInstances(Positions[Pose],false,false,false);
        Rows[Pose]->SetCustomData(0,Positions[Pose].Num()-1,Attributes[Pose],true);
    }
    MountFlags();
    UE_LOG(LogTemp,Display,TEXT("CN FANS anchors=%d,%d,%d restricted=%d occupied=%d layers=%d,%d,%d flags=%d screens=3 quality=%d activity=%.3f"),
        Anchors[0],Anchors[1],Anchors[2],Restricted,OccupiedSeats,Occupied[0],Occupied[1],Occupied[2],ActiveFlags,CrowdQuality,Activity);
}

void ACampNouFans::RefreshPortraits()
{
    if(CrowdQuality<2 || Tickets.IsEmpty()) return;
    APlayerController* PC=GetWorld()->GetFirstPlayerController();
    if(!PC || !PC->PlayerCameraManager) return;
    const auto* Camera=PC->PlayerCameraManager.Get();
    const FTransform& Space=GetActorTransform();
    const FVector Eye=Space.InverseTransformPosition(Camera->GetCameraLocation());
    const FVector Axis=Space.InverseTransformVectorNoScale(Camera->GetCameraRotation().Vector());
    const float Fov=FMath::Clamp(Camera->GetFOVAngle(),20.f,130.f);
    if(bEyeReady && (Eye-LastEye).SizeSquared()<FMath::Square(55.) &&
        FVector::DotProduct(LastAxis,Axis)>.9985 && FMath::Abs(LastFov-Fov)<1.5f) return;
    bEyeReady=true;
    LastEye=Eye; LastAxis=Axis; LastFov=Fov;
    const FIntPoint Key=CampSeats::Cell(Eye);
    const bool bMiddle=Portraits.Num()==9;
    // Retain the three compact banks for the whole stadium. A camera turn
    // or zoom changes only the two detail bands in the visible sector.
    // Maximum extra geometry stays below the old cap of 139 / 275 portraits.
    const double Magnification=bMiddle?FMath::Clamp(1./FMath::Tan(FMath::DegreesToRadians(Fov*.5)),.90,1.45):1.;
    const double Radius=(CrowdQuality==3 ? 925. : 685.)*Magnification;
    const double Reach=bMiddle?Radius*2.23:Radius;
    const int32 Rings=FMath::CeilToInt((Reach+65.)*.001);
    const int32 PortraitLimit=bMiddle?(CrowdQuality==3?190:92):(CrowdQuality==3?275:139);
    const int32 MiddleLimit=bMiddle?(CrowdQuality==3?608:340):0;
    const double Cone=FMath::Cos(FMath::DegreesToRadians(Fov*.60+7.));
    struct FNearby { double Priority; int32 Id; bool bPortrait; };
    TArray<FNearby> Nearby;
    for(int32 X=Key.X-Rings; X<=Key.X+Rings; ++X)
        for(int32 Y=Key.Y-Rings; Y<=Key.Y+Rings; ++Y)
            if(const TArray<int32>* Bucket=Cells.Find(FIntPoint(X,Y)))
                for(int32 Id:*Bucket)
                {
                    const FVector Delta=Tickets[Id].Seat.GetLocation()+FVector(0.,0.,97.)-Eye;
                    const double DS=Delta.SizeSquared();
                    if(DS>FMath::Square(Reach+65.)) continue;
                    const bool bExisting=CloseTickets.Contains(Id);
                    if(!bExisting && DS>FMath::Square(Reach)) continue;
                    const double Depth=FVector::DotProduct(Delta,Axis);
                    const double Distance=FMath::Sqrt(DS);
                    if(Depth+(bExisting?162.:105.)<Cone*Distance) continue;
                    // Only extend the near boundary for an existing portrait.
                    // A middle-distance spectator must not jump up a level
                    // when the camera rotates in place.
                    const bool bPortrait=DS<FMath::Square(Radius+(bExisting && PortraitTickets.Contains(Id)?65.:0.));
                    const double CentreBias=1.+.66*(1.-Depth/FMath::Max(1.,Distance));
                    Nearby.Add(FNearby{DS*CentreBias*(bExisting?.91:1.),Id,bPortrait});
                }
    if(Nearby.IsEmpty() && CloseTickets.IsEmpty()) return;
    Nearby.Sort([](const FNearby& A,const FNearby& B){return A.Priority<B.Priority;});
    TArray<int32> Draw[9];
    TSet<int32> Selection,FullDetail;
    Selection.Reserve(FMath::Min(Nearby.Num(),PortraitLimit+MiddleLimit));
    FullDetail.Reserve(FMath::Min(Nearby.Num(),PortraitLimit));
    int32 Detailed=0,Middle=0;
    for(const FNearby& Item:Nearby)
    {
        const int32 Look=Tickets[Item.Id].Look;
        if(Item.bPortrait && Detailed<PortraitLimit)
        {
            Draw[Look].Add(Item.Id);
            FullDetail.Add(Item.Id);
            ++Detailed;
        }
        else if(Middle<MiddleLimit)
        {
            Draw[6+Look%3].Add(Item.Id);
            ++Middle;
        }
        else if(Detailed==PortraitLimit) break;
        else continue;
        Selection.Add(Item.Id);
    }

    // Only the entering and leaving low-detail seats change. Hide the tiny
    // dormant version inside its chair, without removing or renumbering tickets.
    bool Dirty[3]={};
    auto Switch=[this,&Dirty](int32 Id,bool bClose)
    {
        const FTicket& Person=Tickets[Id];
        const int32 Pose=Person.Look%3;
        FTransform Tr=Person.Seat;
        if(bClose)
        {
            Tr.SetScale3D(FVector(.0002));
            Tr.AddToTranslation(FVector(0,0,38));
        }
        // WPO is evaluated in world units, after instance scaling. Mute it on
        // the dormant ticket too so a dissolved scarf never protrudes.
        Rows[Pose]->SetCustomDataValue(Person.RowIndex,0,bClose?-1.f:Person.Data[0],false);
        Rows[Pose]->UpdateInstanceTransform(Person.RowIndex,Tr,false,false,true);
        Dirty[Pose]=true;
    };
    for(int32 Id:CloseTickets) if(!Selection.Contains(Id)) Switch(Id,false);
    for(int32 Id:Selection) if(!CloseTickets.Contains(Id)) Switch(Id,true);
    // The three large banks are not rebuilt on a camera cut. Only sparse
    // changes to transform and custom data are sent to their instance buffers.
    for(int32 Pose=0; Pose<3; ++Pose) if(Dirty[Pose]) Rows[Pose]->MarkRenderInstancesDirty();
    for(int32 M=0; M<Portraits.Num(); ++M)
    {
        TArray<int32>& Ids=Draw[M];
        Ids.Sort();
        if(Ids==PresentedIds[M]) continue;
        auto* Group=Portraits[M].Get();
        if(Ids.Num()==PresentedIds[M].Num())
        {
            for(int32 I=0; I<Ids.Num(); ++I)
            {
                if(Ids[I]==PresentedIds[M][I]) continue;
                const FTicket& Person=Tickets[Ids[I]];
                Group->UpdateInstanceTransform(I,Person.Seat,false,false,true);
                Group->SetCustomData(I,MakeArrayView(Person.Data),false);
            }
            Group->MarkRenderInstancesDirty();
        }
        else
        {
            TArray<FTransform> Positions;
            TArray<float> Attributes;
            Positions.Reserve(Ids.Num()); Attributes.Reserve(Ids.Num()*CampSeats::Channels);
            for(int32 Id:Ids)
            {
                const FTicket& Person=Tickets[Id];
                Positions.Add(Person.Seat);
                Attributes.Append(Person.Data,CampSeats::Channels);
            }
            Group->ClearInstances();
            if(!Positions.IsEmpty())
            {
                Group->AddInstances(Positions,false,false,false);
                Group->SetCustomData(0,Positions.Num()-1,Attributes,true);
            }
        }
        PresentedIds[M]=MoveTemp(Ids);
    }
    if(PortraitTickets.IsEmpty()!=FullDetail.IsEmpty() ||
       (CloseTickets.Num()>PortraitTickets.Num())!=(Middle>0))
        UE_LOG(LogTemp,Display,TEXT("CN FANS nearby portraits=%d middle=%d"),Detailed,Middle);
    CloseTickets=MoveTemp(Selection);
    PortraitTickets=MoveTemp(FullDetail);
}

void ACampNouFans::MountFlags()
{
    CampSeats::FGeometry Geo;
    ActiveFlags=0;
    const FVector Up=FVector::UpVector;
    if(OccupiedSeats>0)
    {
        for(int32 Tier=0; Tier<3; ++Tier)
        {
            const auto& Bank=CampSeats::Tiers[Tier];
            // Clamp each mast to an existing rail upright. Keep the sideline
            // camera and team areas free. Denser groups sit behind both goals.
            for(int32 Lobe=0; Lobe<2; ++Lobe)
            {
                int32 LastPost=-100;
                for(int32 Post=-81; Post<82; ++Post)
                {
                    if(std::abs(Post)>25 && std::abs(Post)<48) continue;
                    if(std::abs(Post)>73 || std::abs(Post)<3) continue;
                    const uint32 Choice=uint32((Tier*2+Lobe)*1000+Post+121);
                    const float P=CampSeats::Random(Choice+30317U);
                    const double A=CampSeats::Turn*(Post+184*Lobe)/368.;
                    const double Stairs=std::abs(std::remainder(A*Bank.Sections/CampSeats::Turn,1.));
                    if(Stairs>.395) continue;
                    const bool bEnd=std::abs(Post)<25;
                    if(Post-LastPost<(bEnd?5:9)) continue;
                    const float Density=FMath::Sqrt(Attendance)*(CrowdQuality==1?.43f:1.f);
                    if(P>(bEnd?.51f:.105f)*Density) continue;
                    const FVector2D At=CampSeats::Plan(A,Bank.Start);
                    const FVector2D T=CampSeats::Plan(A+.0001,Bank.Start)-CampSeats::Plan(A-.0001,Bank.Start);
                    const FVector Right=FVector(-T.X,T.Y,0.).GetSafeNormal();
                    const FVector In(-Right.Y,Right.X,0.);
                    const FVector Socket(At.X*100.,-At.Y*100.,Bank.Height*100.);
                    const float Mix=CampSeats::Random(Choice+8488U);
                    const double H=(bEnd?348.:308.)+Mix*57.;
                    const double W=(bEnd?168.:135.)+Mix*72.;
                    const double Drop=W*.616;
                    const double Sign=CampSeats::Random(Choice+4221U)<.5f?1.:-1.;
                    const FVector Start=Socket+In*4.1;
                    Geo.Cylinder(Start+Up*33.,1.57,H-24.);
                    Geo.Cylinder(Socket+In*2.+Up*38.,5.2,7.);
                    Geo.Cylinder(Socket+In*2.+Up*90.,5.2,7.);
                    Geo.Cylinder(Start+Up*(H+3.),2.75,4.);
                    const int32 First=Geo.Vertices.Num();
                    constexpr int32 Across=18, High=9;
                    const int32 Design=int32(CampSeats::Random(Choice+10007U)*5.);
                    // Use the integer part of V for a width bin and the
                    // mirrored fly direction. Keep fractional UVs unchanged.
                    const int32 Cloth=FMath::RoundToInt((W-135.)/8.)*2+(Sign<0.?1:0);
                    for(int32 J=0; J<=High; ++J)
                    {
                        const double V=double(J)/High;
                        for(int32 I=0; I<=Across; ++I)
                        {
                            const double U=double(I)/Across;
                            const FVector Point=Start+Right*(Sign*(1.+U*W))+Up*(H-(1.-V)*Drop-8.*U*U)
                                +In*(U*(14.+6.*std::sin(U*8.+V)));
                            Geo.Add(Point,In,Right*Sign,Design+.02+.96*U,Cloth+.02+.96*V);
                            if(I<Across && J<High) Geo.Cell(First+J*(Across+1)+I,Across+1,Sign<0.);
                        }
                    }
                    LastPost=Post;
                    ++ActiveFlags;
                }
            }
        }
    }
    Geo.Upload(Pennants,Dynamic.FindRef(TEXT("Flags")));
}

void ACampNouFans::MountDisplays()
{
    CampSeats::FGeometry Geo;
    for(const FVector& Center:{FVector(6100,0,5160),FVector(-6100,0,5160),FVector(0,-4100,5160)})
    {
        const FVector In=FVector(-Center.X,-Center.Y,0).GetSafeNormal();
        const FVector Right=FVector::CrossProduct(In,FVector::UpVector);
        const int32 Start=Geo.Vertices.Num();
        // Cover all thirteen 2 m LED modules (including the two glossy
        // wings), while leaving the original 26.7 m metal surround visible.
        // UV 0..1 remains the central score area, preserving the digit size.
        for(int32 V=0; V<2; ++V)
            for(int32 U=0; U<2; ++U)
            {
                const double X=(U-.5)*2604., Z=(V-.5)*902.;
                Geo.Add(Center+In*52.+Right*X+FVector(0,0,Z),In,Right,.5+X/1968.,.5+Z/896.);
            }
        Geo.Cell(Start,2);
    }
    Geo.Upload(Display,Dynamic.FindRef(TEXT("Display")));
}

void ACampNouFans::SetScore(int32 Home,int32 Away,int32 Seconds)
{
    const int32 H=FMath::Clamp(Home,0,99), A=FMath::Clamp(Away,0,99), S=FMath::Clamp(Seconds,0,59999);
    if(H==HomeGoals && A==AwayGoals && S==ClockSeconds) return;
    const bool Changed=H!=HomeGoals || A!=AwayGoals;
    HomeGoals=H; AwayGoals=A; ClockSeconds=S;
    PushScore();
    if(Changed) UE_LOG(LogTemp,Display,TEXT("CN FANS score %d-%d at %02d:%02d"),H,A,S/60,S%60);
}

void ACampNouFans::PushScore()
{
    if(UMaterialInstanceDynamic* Board=Dynamic.FindRef(TEXT("Display")))
    {
        Board->SetScalarParameterValue(TEXT("Home"),float(HomeGoals));
        Board->SetScalarParameterValue(TEXT("Away"),float(AwayGoals));
        Board->SetScalarParameterValue(TEXT("Elapsed"),float(ClockSeconds));
    }
}

void ACampNouFans::Broadcast(FName Parameter,float Value)
{
    for(auto& Pair:Dynamic)
    {
        if(Pair.Key==TEXT("Display") && Parameter!=TEXT("Night") && Parameter!=TEXT("Cheer")) continue;
        Pair.Value->SetScalarParameterValue(Parameter,Value);
    }
}

void ACampNouFans::ApplyConditions(float Night,float Rain,float Snow,float Wind)
{
    Darkness=FMath::Clamp(Night,0.f,1.f); Wetness=FMath::Clamp(Rain,0.f,1.f);
    Ice=FMath::Clamp(Snow,0.f,1.f); Breeze=FMath::Clamp(Wind,0.f,1.f);
    Broadcast(TEXT("Night"),Darkness);
    Broadcast(TEXT("Rain"),Wetness);
    Broadcast(TEXT("Snow"),Ice);
    Broadcast(TEXT("Wind"),Breeze);
}

void ACampNouFans::SetAttendance(float Ratio)
{
    const float NewValue=FMath::Clamp(Ratio,0.f,1.f);
    if(FMath::IsNearlyEqual(Attendance,NewValue)) return;
    Attendance=NewValue;
    if(bPrepared) PlaceFans();
}

void ACampNouFans::SetCrowdQuality(int32 Level)
{
    const int32 NewValue=FMath::Clamp(Level,0,3);
    if(CrowdQuality==NewValue) return;
    CrowdQuality=NewValue;
    if(bPrepared) PlaceFans();
}

void ACampNouFans::SetActivity(float Ratio)
{
    Activity=FMath::Clamp(Ratio,0.f,1.f);
    Broadcast(TEXT("Activity"),Activity);
}

void ACampNouFans::Celebrate(float Strength)
{
    CheerStrength=FMath::Clamp(Strength,0.f,1.f);
    CheerTime=0.f;
    UE_LOG(LogTemp,Display,TEXT("CN FANS celebration %.2f"),CheerStrength);
}

void ACampNouFans::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    CSV_SCOPED_TIMING_STAT_EXCLUSIVE(CampNouSupporters);
    RefreshPortraits();
    CheerTime+=DeltaSeconds;
    const float Next=CheerStrength*FMath::SmoothStep(0.f,.53f,CheerTime)
        *(1.f-FMath::SmoothStep(3.9f,6.7f,CheerTime));
    if(ActiveFlags>0)
    {
        // Integrate angular velocity, never multiply a changing wind or
        // cheer strength by the absolute match clock. The second harmonic
        // runs at 177 / 100, so both waves wrap after 100 turns.
        FlagPhase=std::fmod(FlagPhase+DeltaSeconds*(2.85+4.87*Breeze+1.3*Next),CampSeats::Turn*100.);
        if(auto* Flags=Dynamic.FindRef(TEXT("Flags")).Get())
            Flags->SetScalarParameterValue(TEXT("WavePhase"),float(FlagPhase));
    }
    if(FMath::Abs(Next-LastReaction)>.001f || (Next==0.f && LastReaction!=0.f))
    {
        LastReaction=Next;
        Broadcast(TEXT("Cheer"),Next);
    }
}
