#include "WembleyBowl.h"
#include "WembleyLife.h"
#include "WembleyFrame.h"
#include "Algo/BinarySearch.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace WembleyAudience
{
    constexpr double Pi=UE_DOUBLE_PI;
    struct FTier
    {
        double Ax,Ay,Bx,By,InnerPower,OuterPower,Z,Rise;
        int32 Rows,Entries,Seats;
    };
    // Match the exact arc-length cache, centres, portal widths and cumulative
    // seat rounding used by wem_bowl.py. All three tiers share the same solver.
    constexpr FTier Tiers[]={
        {64,43,97,75,5.6,3.1,.82,.287,41,36,34303},
        {93,71,107,84,3.1,2.84,15.,.378,17,40,16532},
        {104,81,133,105,2.84,2.45,23.8,.468,35,48,39165}
    };
    struct FRow
    {
        TArray<FVector2D> P;
        TArray<double> D;
        void Build(const FTier& Tier,int32 Row)
        {
            const double T=(Row+.5)/Tier.Rows;
            const double Ax=FMath::Lerp(Tier.Ax,Tier.Bx,T);
            const double Ay=FMath::Lerp(Tier.Ay,Tier.By,T);
            const double Power=2./FMath::Lerp(Tier.InnerPower,Tier.OuterPower,T);
            const auto Signed=[&](double X){return FMath::Sign(X)*FMath::Pow(FMath::Abs(X),Power);};
            P.Reserve(1025);D.Reserve(1025);
            for (int32 I=0;I<=1024;++I)
            {
                const double A=I*(2.*Pi)/1024.;
                P.Emplace(Ax*Signed(FMath::Cos(A)),Ay*Signed(FMath::Sin(A)));
                D.Add(I?D.Last()+(P[I]-P[I-1]).Size():0.);
            }
        }
        void Sample(double S,FVector2D& Point,double& Yaw) const
        {
            const int32 J=FMath::Clamp(Algo::UpperBound(D,S)-1,0,1023);
            const FVector2D V=P[J+1]-P[J];
            Point=P[J]+V*((S-D[J])/(D[J+1]-D[J]));
            // Old Trafford FanRow faces +Y in UE. Local +Y must face the pitch.
            Yaw=Pi-FMath::Atan2(V.Y,V.X);
        }
    };
    struct FBatch
    {
        TArray<FTransform> Poses;
        TArray<float> Custom;
    };
    constexpr int32 Layers=5, Gestures=3;
    constexpr float Ranks[Layers]={0.f,.47f,.67f,.79f,.897f};
    constexpr float Limits[Layers]={.44f,.61f,.74f,.859f,.947f};

    static int32 Populate(const FTier& Tier,int32 Level,TArray<FBatch>& Batches,FRandomStream& RNG)
    {
        TArray<FRow> Curves;
        Curves.SetNum(Tier.Rows);
        auto Edge=[&](int32 Row,int32 Sector)
        {
            if (Level==0 && Sector==Tier.Entries/4 && Row<10) return 3.18;
            if (Row>=Tier.Rows/2-3 && Row<Tier.Rows/2+3 && !(Sector%2)) return 2.05;
            return .69;
        };
        auto Clear=[&](int32 Row,int32 Sector)
        {
            return Curves[Row].D.Last()/Tier.Entries-Edge(Row,Sector)-Edge(Row,(Sector+1)%Tier.Entries);
        };
        double Total=0.;
        for (int32 J=0;J<Tier.Rows;++J)
        {
            Curves[J].Build(Tier,J);
            for (int32 K=0;K<Tier.Entries;++K) Total+=Clear(J,K);
        }
        double Reserved=0.;
        int32 Count=0;
        struct FSeat { FVector Centre; double Yaw; };
        struct FMove { FSeat From; int32 Batch,Index; };
        TArray<FSeat> Free;
        TArray<FMove> Pending;
        for (int32 J=0;J<Tier.Rows;++J)
        {
            const FRow& Row=Curves[J];
            for (int32 K=0;K<Tier.Entries;++K)
            {
                const double Length=Clear(J,K);
                Reserved+=Length*Tier.Seats/Total;
                const int32 N=FMath::RoundToInt(Reserved)-Count;
                const double Start=K*Row.D.Last()/Tier.Entries+Edge(J,K);
                for (int32 L=0;L<N;++L)
                {
                    ++Count;
                    const float Admission=RNG.FRand();
                    const bool Booked=Admission<Limits[Layers-1];
                    if (!Booked && Level!=2) continue;
                    FVector2D Point;
                    double Yaw=0.;
                    Row.Sample(Start+(L+.5)*Length/N,Point,Yaw);
                    const double Floor=100.*(Tier.Z+J*Tier.Rise);
                    const FSeat SeatAt{FVector(Point.X*100.,-Point.Y*100.,Floor),Yaw};
                    // The original twin screens cut through the upper deck.
                    // Leave room for the letters, seat backs and forward lean.
                    const bool Blocked=Level==2 && FMath::Abs(FMath::Abs(Point.X)-109.)<1.12
                        && FMath::Abs(Point.Y)<10.96;
                    if (!Booked)
                    {
                        if (!Blocked) Free.Add(SeatAt);
                        continue;
                    }
                    int32 Layer=0;
                    while (Layer<Layers-1 && Admission>=Limits[Layer]) ++Layer;
                    const float Pose=RNG.FRand();
                    const int32 Gesture=Pose<.58f?0:Pose<.852f?1:2;
                    FBatch& Batch=Batches[Layer*Gestures+Gesture];
                    if (Blocked) Pending.Add({SeatAt,Layer*Gestures+Gesture,Batch.Poses.Num()});
                    const double H=RNG.FRandRange(.922f,1.071f);
                    const double W=RNG.FRandRange(.856f,.982f)*FMath::Min(1.,Length/N/.495);
                    Yaw+=RNG.FRandRange(-.081f,.081f);
                    const FQuat Rot(FVector::UpVector,Yaw);
                    const FVector ToPitch=Rot.RotateVector(FVector::RightVector);
                    const FVector Seat(Point.X*100.,-Point.Y*100.,Floor+42.5-42.*H);
                    Batch.Poses.Emplace(Rot,Seat,FVector(W,.92,H));
                    const float Shade=RNG.FRand();
                    const float Mix=RNG.FRand();
                    // Adjacent supporters buy tickets in blocks, with plenty
                    // of neutral shirts between the white and red sections.
                    const float Hue=Mix<.36f?(Point.X>=0?.038f:.46f)+.16f*Shade:Shade;
                    Batch.Custom.Append({Hue,RNG.FRand(),float(ToPitch.X),float(ToPitch.Y)});
                }
            }
        }
        // Reseat in the nearest unbooked location on the same tier. Preserve
        // the original attendance, pose, clothing and in-seat angle variation.
        if (Pending.Num()>Free.Num()) return -1;
        for (const FMove& Move:Pending)
        {
            int32 Index=0;
            double Best=MAX_dbl;
            for (int32 I=0;I<Free.Num();++I)
            {
                const double Dist=FVector::DistSquared(Free[I].Centre,Move.From.Centre);
                if (Dist<Best) {Best=Dist;Index=I;}
            }
            const FSeat To=Free[Index];
            Free.RemoveAtSwap(Index,1,EAllowShrinking::No);
            FBatch& Batch=Batches[Move.Batch];
            FTransform& Pose=Batch.Poses[Move.Index];
            Pose.AddToTranslation(To.Centre-Move.From.Centre);
            Pose.SetRotation(FQuat(FVector::UpVector,To.Yaw-Move.From.Yaw)*Pose.GetRotation());
            const FVector Forward=Pose.GetRotation().RotateVector(FVector::RightVector);
            Batch.Custom[Move.Index*4+2]=float(Forward.X);
            Batch.Custom[Move.Index*4+3]=float(Forward.Y);
        }
        if (Pending.Num())
            UE_LOG(LogTemp,Display,TEXT("WEM LIVE BOWL screen relocations=%d"),Pending.Num());
        return Count;
    }
}

void FWembleyBowl::Init(AWembleyLife& Owner,const FWembleyFrame& Frame)
{
    using namespace WembleyAudience;
    for (FBank& Bank:Banks) if (Bank.Mesh.IsValid()) Bank.Mesh->DestroyComponent();
    Banks.Reset();Finishes.Reset();
    Occupied=0;Event=0;Clock=Frame.Time;PreviousAttendance=-1.f;
    if (Frame.bPark) return;
    UMaterialInterface* Master=Owner.Material(TEXT("BowlCloth"));
    if (!Master) return;
    UStaticMesh* Poses[Gestures];
    for (int32 I=0;I<Gestures;++I)
    {
        Poses[I]=Owner.Mesh(FString::Printf(TEXT("BowlPose%d"),I));
        if (!Poses[I]) return;
    }
    for (int32 I=0;I<6;++I)
    {
        UMaterialInstanceDynamic* Surface=UMaterialInstanceDynamic::Create(Master,&Owner);
        Surface->SetScalarParameterValue(TEXT("Piece"),float(I));
        Finishes.Add(Surface);
    }
    TArray<FBatch> Tiles;
    Tiles.SetNum(Layers*Gestures);
    FRandomStream Tickets(19662007);
    int32 Total=0;
    for (int32 I=0;I<3;++I)
    {
        const int32 N=Populate(Tiers[I],I,Tiles,Tickets);
        if (N!=Tiers[I].Seats)
        {
            UE_LOG(LogTemp,Error,TEXT("WEM LIVE tier mismatch %d %d %d"),I,N,Tiers[I].Seats);
            return;
        }
        Total+=N;
    }
    int32 Placed=0;
    for (int32 I=0;I<Tiles.Num();++I)
    {
        FBatch& Data=Tiles[I];
        UStaticMesh* Pose=Poses[I%Gestures];
        UInstancedStaticMeshComponent* C=NewObject<UInstancedStaticMeshComponent>(&Owner,NAME_None,RF_Transient);
        C->SetupAttachment(Owner.GetRootComponent());
        C->SetMobility(EComponentMobility::Movable);
        C->SetStaticMesh(Pose);
        C->SetCanEverAffectNavigation(false);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->bAffectDistanceFieldLighting=false;
        C->SetCastShadow(false);
        C->SetVisibleInRayTracing(false);
        C->SetBoundsScale(1.04f);
        C->SetNumCustomDataFloats(4);
        for (int32 M=0;M<Pose->GetStaticMaterials().Num();++M)
        {
            const FName Name=Pose->GetStaticMaterials()[M].MaterialSlotName;
            const int32 Id=Name==TEXT("Top")?0:Name==TEXT("Skin")?1:Name==TEXT("Tyre")?2:
                           Name==TEXT("Crimson")?3:Name==TEXT("Charcoal")?4:5;
            C->SetMaterial(M,Finishes[Id].Get());
        }
        C->SetVisibility(false);
        C->RegisterComponent();
        C->AddInstances(Data.Poses,false,true,false);
        C->SetCustomData(0,Data.Poses.Num()-1,TConstArrayView<float>(Data.Custom),true);
        FBank& Bank=Banks.AddDefaulted_GetRef();
        Bank.Mesh=C;
        Bank.Admission=Ranks[I/Gestures];
        Bank.Tickets=Data.Poses.Num();
        Placed+=Bank.Tickets;
    }
    UE_LOG(LogTemp,Display,TEXT("WEM LIVE BOWL checked=%d available=%d layers=%d batches=%d"),Total,Placed,Layers,Banks.Num());
    Update(Frame);
}

void FWembleyBowl::Celebrate(int32 Cue)
{
    Start=Clock;
    Event=FMath::Clamp(Cue,0,3);
}

void FWembleyBowl::Update(const FWembleyFrame& Frame)
{
    if (Banks.IsEmpty()) return;
    Clock=Frame.Time;
    const bool NewInside=Frame.Eye.Z>3650. || FMath::Square(Frame.Eye.X/16200.)+FMath::Square(Frame.Eye.Y/13600.)<1.;
    const float Admission=FMath::Clamp(Frame.Crowd,0.f,1.f);
    if (NewInside!=bInside || !FMath::IsNearlyEqual(PreviousAttendance,Admission))
    {
        PreviousAttendance=Admission;
        bInside=NewInside;
        Occupied=0;
        for (FBank& Bank:Banks)
        {
            const bool Admitted=Bank.Admission<Admission;
            if (Admitted) Occupied+=Bank.Tickets;
            if (Bank.Mesh.IsValid() && Bank.Mesh->IsVisible()!=(bInside && Admitted))
                Bank.Mesh->SetVisibility(bInside && Admitted);
        }
    }
    constexpr float Duration[]={0.f,7.5f,4.8f,11.4f};
    const float Age=float(Clock-Start);
    if (Age>Duration[Event]) Event=0;
    if (!bInside) return;
    for (auto& Surface:Finishes)
    {
        if (!Surface.IsValid()) continue;
        Surface->SetScalarParameterValue(TEXT("ShowClock"),float(Clock));
        Surface->SetScalarParameterValue(TEXT("EventAge"),Age);
        Surface->SetScalarParameterValue(TEXT("Duration"),Duration[Event]);
        Surface->SetScalarParameterValue(TEXT("Cue"),float(Event));
    }
}
