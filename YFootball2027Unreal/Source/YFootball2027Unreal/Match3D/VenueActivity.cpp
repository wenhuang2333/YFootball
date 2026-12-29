#include "FootballMatchManager.h"
#include "SupporterSection.h"
#include "VenueTour.h"
#include "EngineUtils.h"
#include "Engine/LevelStreamingDynamic.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "ManchesterLife.h"
#include "ManchesterRoutes.h"
#include "CampNouFans.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Data/YFootballGameInstance.h"
#include "Misc/FileHelper.h"
#include "Serialization/MemoryReader.h"

// No additional stadium package is needed for the shared wardrobe and vehicles.
// Borrow the persistent ground's meshes, never the original seating transforms.
struct FVenueActivity
{
    using FGroup=TWeakObjectPtr<UStaticMeshComponent>;
    TArray<TWeakObjectPtr<ASupporterSection>> Sections;
    TArray<TWeakObjectPtr<ASupporterSection>> Samples;
    TWeakObjectPtr<AManchesterLife> Library;
    TWeakObjectPtr<ACampNouFans> Barcelona;
    TWeakObjectPtr<UStaticMeshComponent> Plant;
    TMap<int32,FGroup> Groups;
    TArray<uint8> Tickets;
    int32 Start[16]{},Count[16]{};
    double Next=0;
    FString Path,Key;
    bool Seating=false;
    FVector Eye,Forward;
    double Limit=0;
    bool Visible(const FVector& At,double Radius,double Range) const
    {
        const FVector D=At-Eye;
        const double Distance=D.Size();
        return Distance<Range+Radius && (Forward|D)+Radius>Limit*Distance;
    }
    void Remove(int32 Id)
    {
        if(auto* C=Groups.FindRef(Id).Get()) C->DestroyComponent();
        Groups.Remove(Id);
    }
    void Clear()
    {
        for(auto& Pair:Groups) if(auto* C=Pair.Value.Get()) C->DestroyComponent();
        Groups.Reset();
    }
    UInstancedStaticMeshComponent* Batch(AActor& Owner,int32 Id,UStaticMesh* Mesh,int32 Channels=0)
    {
        if(!Mesh) return nullptr;
        if(auto* C=Groups.FindRef(Id).Get()) return CastChecked<UInstancedStaticMeshComponent>(C);
        auto* C=NewObject<UInstancedStaticMeshComponent>(&Owner,NAME_None,RF_Transient);
        C->SetMobility(EComponentMobility::Movable);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetCanEverAffectNavigation(false);
        C->SetCastShadow(Channels!=0);
        C->SetVisibleInRayTracing(false);
        C->SetAffectDistanceFieldLighting(false);
        C->SetStaticMesh(Mesh);
        C->SetNumCustomDataFloats(Channels);
        C->RegisterComponent();
        Groups.Add(Id,C);
        return C;
    }
    void Seats(AActor& Owner,bool Match,float Demand)
    {
        if(Key!=TEXT("munich") && Key!=TEXT("wembley") && Key!=TEXT("san_siro")) return;
        if(!Match)
        {
            if(Seating)
            {
                for(int I=0;I<48;++I) Remove(I);
                Tickets.Empty();
                Seating=false;
            }
            return;
        }
        if(!Seating)
        {
            Seating=true;
            if(!FFileHelper::LoadFileToArray(Tickets,*(FPaths::ProjectContentDir()/TEXT("TourGrounds")/(Key+TEXT(".seats"))))) return;
            FMemoryReader Reader(Tickets);
            for(int I=0;I<16;++I)
            {
                Reader<<Count[I];
                Start[I]=int32(Reader.Tell());
                if(Reader.IsError() || Count[I]<=0 || Count[I]>20000 || Start[I]+8*Count[I]>Tickets.Num())
                { Tickets.Empty(); return; }
                Reader.Seek(Start[I]+8*Count[I]);
            }
        }
        if(Tickets.IsEmpty() || Samples.IsEmpty()) return;
        int Budget=2;
        for(int I=0;I<16;++I)
        {
            const double Angle=(I+.5)*UE_DOUBLE_PI/8.;
            const FVector Mid(9300*FMath::Cos(Angle),8200*FMath::Sin(Angle),1700);
            if(!Visible(Mid,5200,37000))
            {
                for(int J=0;J<3;++J) Remove(I*3+J);
                continue;
            }
            if(Groups.Contains(I*3) || Budget<=0) continue;
            --Budget;
            FMemoryReader Reader(Tickets);
            Reader.Seek(Start[I]);
            FRandomStream R(6043+I);
            TArray<FTransform> Poses[3];
            for(int K=0;K<Count[I];++K)
            {
                int16 X,Y,Z,A;
                Reader<<X<<Y<<Z<<A;
                const float Admission=R.FRand(),Gesture=R.FRand(),Height=R.FRandRange(.91f,1.02f);
                if(Admission>Demand) continue;
                const float Scale=Key==TEXT("san_siro")?.86f:.94f;
                Poses[Gesture<.58?0:Gesture<.86?1:2].Emplace(FRotator(0,A*.1,0),FVector(X,Y,Z-2.),FVector(Scale,Scale,Scale*Height));
            }
            for(int J=0;J<3;++J)
            {
                auto* Source=Samples[(I*7+J)%Samples.Num()].Get();
                if(!Source) continue;
                auto* Src=Source->Spectators.Get();
                if(auto* C=Batch(Owner,I*3+J,Src->GetStaticMesh()))
                {
                    for(int M=0;M<Src->GetNumMaterials();++M) C->SetMaterial(M,Src->GetMaterial(M));
                    C->SetWorldPositionOffsetDisableDistance(15800);
                    C->AddInstances(Poses[J],false,true,false);
                }
            }
        }
    }

    void Street(AActor& Owner,double Time,bool Show,bool Visit)
    {
        using namespace ManchesterRoutes;
        auto* Lib=Library.Get();
        if(!Lib || Key==TEXT("old_trafford")) return;
        const bool Munich=Key==TEXT("munich"),Milan=Key==TEXT("san_siro"),London=Key==TEXT("wembley");
        // The other three match sublevels own their routes. Visitors reuse the
        // quieter common wardrobe instead of assembling a matchday procession.
        if(!Visit && !Munich && !Milan && !London) Show=false;
        Circuit Lane{},Walk{};
        if(Munich) {Walk={-155,34,3.805,14,1.3,1.26,16,false}; Lane={-111,231,-1.64,95,1.7,19,10,false};}
        else if(Milan) {Walk={132.16,-2,-.14,37,.9,1.14,28,true}; Lane={28,120.4,-.125,152,3.2,9.6,19,false};}
        else if(London) {Walk={7.5,-144,8.02,11,1.1,1.31,14,true}; Lane={221,-205,-.044,139,3.4,10,19,false};}
        else if(Key==TEXT("bernabeu")) Walk={0,110.78,-.208,41,1.2,1.2,36,false};
        else if(Key==TEXT("camp_nou")) Walk={3,135.86,.007,8,1.2,1.21,10,true};
        else if(Key==TEXT("maracana")) Walk={-181.76,6.96,-.14,8.35,1.24,1.11,10,false};
        const auto At=[](const Pose& P){return FVector(P.X,P.Y,P.Z)*100.;};
        TSet<int32> Used;
        struct FStream
        {
            TArray<FTransform> Poses;
            TArray<float> Values;
        };
        TMap<int32,FStream> Streams;
        auto Add=[&](int Id,const Pose& P,std::initializer_list<float> Fields)
        {
            auto& Stream=Streams.FindOrAdd(Id);
            Stream.Poses.Emplace(FQuat(FVector::UpVector,P.Yaw),At(P));
            Stream.Values.Append(Fields.begin(),int32(Fields.size()));
        };
        if(Show && Walk.Count && Lib->StreetFigures.Num()>=6 && Lib->NearFigures.Num()>=6)
        {
            for(int I=0;I<Walk.Count;++I)
            {
                const auto P=Walker(Walk,Time,1,I);
                if(!Visible(At(P),160,36000)) continue;
                const int Style=(I*5+3)%6;
                const bool Close=FVector::DistSquared(At(P),Eye)<2400.*2400.;
                Add((Close?100:106)+Style,P,{float(FMath::Frac(P.Travel/1.25)),float(cos(P.Yaw)),float(sin(P.Yaw)),.96f,float(I%9)*.11f,.09f*float(sin(Time+I))});
            }
        }
        if(Show && Lane.Count && Lib->Cars.Num() && Lib->CarPaint.Num())
        {
            for(int I=0;I<Lane.Count;++I)
            {
                const double Travel=Time*Lane.Speed+Lane.Length()*I/Lane.Count;
                auto P=Lane.Sample(Travel);
                if(Munich)
                {
                    // A9: the visible straight follows ma_traffic's northbound bearing.
                    const double D=P.X-Lane.X;
                    P.X=Lane.X+.828*D; P.Y=Lane.Y+.56*D+(P.Y-Lane.Y);
                    P.Yaw+=.595;
                }
                if(!Visible(At(P),430,48000)) continue;
                Add(200+I%Lib->CarPaint.Num(),P,{float(FMath::Fmod(Travel*100./34.,2.*UE_DOUBLE_PI)),float(cos(P.Yaw)),float(sin(P.Yaw)),34.f,0.f});
            }
        }
        for(auto& Entry:Streams)
        {
            const int Id=Entry.Key;
            const bool Car=Id>=200, Near=Id<106;
            const int Style=Car?Id-200:(Id-100)%6;
            UStaticMesh* Mesh=Car?Lib->Cars[Style%Lib->Cars.Num()].Get():
                (Near?Lib->NearFigures[Style].Get():Lib->StreetFigures[Style].Get());
            auto* C=Batch(Owner,Id,Mesh,Car?5:6);
            if(!C) continue;
            Used.Add(Id);
            const auto& Poses=Entry.Value.Poses;
            if(!C->GetInstanceCount())
            {
                if(Car)
                {
                    C->SetMaterialByName(TEXT("Paint"),Lib->CarPaint[Style]);
                    if(Lib->Headlamp) C->SetMaterialByName(TEXT("Pearl"),Lib->Headlamp);
                    if(Lib->TailLamp) C->SetMaterialByName(TEXT("Stop"),Lib->TailLamp);
                    for(auto& Trim:Lib->CarTrim) C->SetMaterialByName(Trim.Key,Trim.Value);
                }
                else C->SetMaterial(0,Near?Lib->WalkingFabric.Get():Lib->DistantFabric.Get());
                C->SetEvaluateWorldPositionOffset(true);
            }
            if(C->GetInstanceCount()!=Poses.Num())
            {
                C->ClearInstances();
                C->AddInstances(Poses,false,true,false);
            }
            else C->BatchUpdateInstancesTransforms(0,Poses,true,false,false);
            C->SetCustomData(0,Poses.Num()-1,Entry.Value.Values,false);
            C->MarkRenderInstancesDirty();
        }
        if(Show && Plant.IsValid() && (Milan || Munich || London))
        {
            for(int I=0;I<4;++I)
            {
                const double D=(I-1.5)*6.;
                const FVector Position=(Walk.NorthSouth?FVector(Walk.X+5.4,Walk.Y+D,Walk.Z):FVector(Walk.X+D,Walk.Y+5.4,Walk.Z))*100.;
                if(!Visible(Position,400,28000)) continue;
                // Civic_privet uses ordinary wood and leaf shaders. Each of these four
                // single-placement groups shares the mesh without requiring ISM variants.
                Used.Add(300+I);
                if (Groups.FindRef(300+I).IsValid()) continue;
                auto* Shrub=NewObject<UStaticMeshComponent>(&Owner,NAME_None,RF_Transient);
                Shrub->SetMobility(EComponentMobility::Movable);
                Shrub->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                Shrub->SetCanEverAffectNavigation(false);
                Shrub->SetCastShadow(false);
                Shrub->SetVisibleInRayTracing(false);
                Shrub->SetAffectDistanceFieldLighting(false);
                Shrub->SetStaticMesh(Plant->GetStaticMesh());
                for(int M=0;M<Plant->GetNumMaterials();++M) Shrub->SetMaterial(M,Plant->GetMaterial(M));
                Shrub->SetWorldTransform(FTransform(FRotator(0,73*I,0),Position,FVector(.7+.04*I)));
                Shrub->RegisterComponent();
                Groups.Add(300+I,Shrub);
            }
        }
        TArray<int32> Old;
        for(auto& Pair:Groups) if(Pair.Key>=100 && !Used.Contains(Pair.Key)) Old.Add(Pair.Key);
        for(int Id:Old) Remove(Id);
    }
};

void AFootballMatchManager::UpdateActivity(bool Ready)
{
    if(!Ready || (Activity && Activity->Path!=PresentedGround))
    {
        if(Activity) Activity->Clear();
        Activity.Reset();
        if(!Ready) return;
    }
    const auto* Level=VenueLevel?VenueLevel->GetLoadedLevel():GetWorld()->PersistentLevel.Get();
    if(!Activity)
    {
        Activity=MakeShared<FVenueActivity>();
        Activity->Path=PresentedGround;
        for(TActorIterator<ASupporterSection> It(GetWorld());It;++It)
        {
            Activity->Sections.Add(*It);
            if(It->GetLevel()==GetWorld()->PersistentLevel) Activity->Samples.Add(*It);
        }
        for(TActorIterator<AManchesterLife> It(GetWorld());It;++It) if(!It->bCampusOnly) Activity->Library=*It;
        for(TActorIterator<ACampNouFans> It(GetWorld());It;++It) if(It->GetLevel()==Level) Activity->Barcelona=*It;
        for(AActor* Actor:GetWorld()->PersistentLevel->Actors)
        {
            if(!Actor) continue;
            auto* C=Actor->FindComponentByClass<UStaticMeshComponent>();
            if(C && C->GetStaticMesh() && C->GetStaticMesh()->GetName()==TEXT("Civic_privet")) {Activity->Plant=C; break;}
        }
    }
    auto* PC=GetWorld()->GetFirstPlayerController();
    if (!PC || !PC->PlayerCameraManager) return;
    auto& A=*Activity;
    FRotator ViewRotation; PC->GetPlayerViewPoint(A.Eye,ViewRotation);
    A.Forward=ViewRotation.Vector();
    A.Limit=FMath::Cos(FMath::DegreesToRadians(FMath::Min(88.f,PC->PlayerCameraManager->GetFOVAngle()*.55f+12.f)));
    const bool Film=Tour && Tour->Film;
    const bool Live=Film || (CurrentMode==EAppViewMode::Live3DMatch && !bTrainingSandbox);
    const bool Visit=Tour.IsValid();
    const bool Campus=Visit?Tour->Place().Campus():CurrentMode==EAppViewMode::YouthAcademy3D;
    A.Key=Visit?FString(Tour->Place().Key):Live?FixtureVenue:SelectGround(false);
    const bool Exterior=Visit?Tour->Outside:(A.Eye.Z>4800 || A.Eye.Size2D()>10300.);
    const double Time=GetWorld()->GetTimeSeconds();
    if(!VenueLevel && !PresentedGround.IsEmpty()) A.Key=TEXT("old_trafford");
    A.Street(*this,Time,!Campus && Exterior && (Visit || Live || CurrentMode==EAppViewMode::HubStadiumVista),Visit && !Film);
    const auto* GI=Cast<UYFootballGameInstance>(GetGameInstance());
    const float Demand=Film?.92f:GI?(FixtureVenue==GI->HomeVenue?GI->HomeOccupancy():.95f):.91f;
    A.Seats(*this,Live && !Campus,Demand);
    if(A.Next>Time) return;
    A.Next=Time+.16;
    if(A.Barcelona.IsValid()) A.Barcelona->SetAttendance(Live?Demand:0.f);
    for(auto& Section:A.Sections) if(auto* S=Section.Get())
        S->SetInView(Live && S->GetLevel()==Level && A.Visible(S->SectionBounds.GetCenter(),S->SectionBounds.GetExtent().Size(),42000));
}
