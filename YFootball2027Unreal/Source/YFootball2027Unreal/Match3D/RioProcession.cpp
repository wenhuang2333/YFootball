#include "Match3D/RioProcession.h"
#include "Match3D/RioMetro.h"
#include "EngineUtils.h"
#include "Algo/BinarySearch.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "Misc/Crc.h"

namespace RioPedestrians
{
    constexpr int32 Styles = 9;
    constexpr int32 Dry = 6;
    constexpr int32 Fields = 8; // Frame, direction x/y, height, shade, wetness, idle frame, idle blend
    constexpr int32 Districts = 3; // Core, exterior, Corcovado (separate shadow bounds).
    constexpr double ViewRadius = 15500.;
    constexpr double Cycle = 129.;
    constexpr double InsideMargin = 45.;
}

ARioProcession::ARioProcession()
{
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.TickGroup=TG_PostUpdateWork;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("RioPedestrianOrigin")));
    for (int32 Index=0; Index<RioPedestrians::Styles*RioPedestrians::Districts; ++Index)
    {
        auto* C=CreateDefaultSubobject<UInstancedStaticMeshComponent>(*FString::Printf(TEXT("Walkers%02d"),Index));
        C->SetupAttachment(RootComponent);
        C->SetMobility(EComponentMobility::Movable);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetGenerateOverlapEvents(false);
        C->SetCanEverAffectNavigation(false);
        C->SetVisibleInRayTracing(false);
        C->bAffectDistanceFieldLighting=false;
        C->SetCullDistances(13800,15000);
        C->SetCastShadow(true);
        C->SetBoundsScale(1.18f);
        Batches.Add(C);
    }
}

void ARioProcession::Prepare()
{
    using namespace RioPedestrians;
    Lanes.Reset(); Walkers.Reset(); Upload.Reset();
    Line.Reset();
    for(TActorIterator<ARioMetro> It(GetWorld());It;++It)
        if(It->GetLevel()==GetLevel()){Line=*It;break;}
    if (Wardrobe.Num()!=Styles || !Fabric || Batches.Num()!=Styles*Districts) return;
    for (int32 I=0; I<Batches.Num(); ++I)
    {
        auto* C=Batches[I].Get();
        if (C->GetStaticMesh()!=Wardrobe[I%Styles]) C->SetStaticMesh(Wardrobe[I%Styles]);
        if (C->GetMaterial(0)!=Fabric) C->SetMaterial(0,Fabric);
        C->SetNumCustomDataFloats(Fields);
    }
    Upload.SetNum(Batches.Num());
    TMap<FName,int32> IndexByName;
    for (const FRioFootpath& Route:Paths)
    {
        const int32 Id=Lanes.Num();
        IndexByName.Add(Route.Zone,Id);
        FLane& Lane=Lanes.AddDefaulted_GetRef();
        auto& Members=Walkers.AddDefaulted_GetRef();
        const int32 N=Route.Points.Num();
        if (!N || Route.People<1) continue;
        const FString Label=Route.Zone.ToString();
        Lane.bConcourse=Label.StartsWith(TEXT("Anel")) || Label.StartsWith(TEXT("Balcao"));
        Lane.bIsGate=Label.StartsWith(TEXT("Portao"));
        Lane.Group=Lane.bConcourse ? 0 : Route.Points[0].Z>60000. ? 2 : 1;
        Lane.Station.Reserve(N+1);
        Lane.Station.Add(0.f);
        float Length=0.f;
        for (int32 J=0; J<N; ++J)
        {
            Lane.Box+=Route.Points[J];
            Length+=float(FVector::Distance(Route.Points[J],Route.Points[(J+1)%N]));
            Lane.Station.Add(Length);
        }
        if (N>1 && Length<100.f) continue;
        if (Label.StartsWith(TEXT("Ponte")) || Label==TEXT("Calcada") || !Route.CompanionRoute.IsNone())
        {
            // The two ramp ovals have the same straight but different semicircles.
            // Match progress through the turn, not equal distances down each lane.
            const FVector Extent=Lane.Box.GetSize();
            Lane.Turn=.5*UE_DOUBLE_PI*FMath::Min(Extent.X,Extent.Y);
            if (!Route.CompanionRoute.IsNone())
            {
                const int32* Found=IndexByName.Find(Route.CompanionRoute);
                if (!Found || *Found>=Id || Walkers[*Found].Num()<2*Route.People || Lanes[*Found].Turn<=Lane.Turn)
                {
                    UE_LOG(LogTemp,Error,TEXT("RIO CROWD missing companion %s"),*Label);
                    continue;
                }
                Lane.Parent=*Found;
            }
        }
        // Reserve room for arms and the entire wet canopy, including the return curves.
        const int32 Count=N==1 ? 1 : FMath::Min(Route.People,FMath::FloorToInt(Length/(Route.bOpenSky?201.f:155.f)));
        if (!Count) continue;
        FRandomStream R(Seed ^ int32(FCrc::StrCrc32(*Label)));
        const float Step=Length/Count;
        const float Offset=R.FRand()*Step;
        for (int32 J=0; J<Count; ++J)
        {
            FWalker& Person=Members.AddDefaulted_GetRef();
            const float Margin=Route.bOpenSky ? 159.f : 114.f;
            const float Jitter=FMath::Min(.298f*Step,.46f*FMath::Max(0.f,Step-Margin));
            Person.Start=Offset+Step*J+R.FRandRange(-Jitter,Jitter);
            Person.Phase=R.FRand();
            Person.Width=R.FRandRange(.896f,Lane.bIsGate?1.f:1.049f);
            Person.Height=R.FRandRange(.893f,1.046f);
            Person.Chance=R.FRand();
            Person.Shade=R.FRand();
            Person.Variant=(J*5+R.RandRange(0,4))%Dry;
            Person.Cover=Route.bOpenSky && R.FRand()>.17f ? R.RandRange(Dry,Styles-1) : INDEX_NONE;
            if (Label.StartsWith(TEXT("Faixa"))) continue;
            // Keep a stable identity through weather and density changes. Use
            // the existing random stream only; neighbours cannot reroll a gait.
            uint32 Avoid=0,Canopies=0;
            auto Neighbour=[&](const FWalker& Other,bool bAdjacent)
            {
                Avoid|=1u<<Other.Variant;
                if (bAdjacent && Other.Cover!=INDEX_NONE) Canopies|=1u<<(Other.Cover-Dry);
            };
            for(int32 D=1;D<=2;++D)
            {
                if (J>=D) Neighbour(Members[J-D],D==1);
                if (J+D>=Count && J+D-Count<J) Neighbour(Members[J+D-Count],D==1);
            }
            if (N==1)
            {
                for(int32 K=Id-1;K>=0;--K)
                {
                    if(Paths[K].Points.Num()!=1 || Walkers[K].IsEmpty())continue;
                    if(FVector::DistSquared(Route.Points[0],Paths[K].Points[0])<320.*320.)
                        Neighbour(Walkers[K][0],true);
                }
                // A queue fills from the front. Service staff never disappear
                // halfway through a conversation as the local hour changes.
                if(Label.StartsWith(TEXT("Atendente")))
                {
                    Person.Chance=0.f;
                    Person.Variant=(Label==TEXT("Atendente1")||Label==TEXT("Atendente3")||Label==TEXT("AtendenteVisita"))?4:2;
                    continue;
                }
                if(Label.StartsWith(TEXT("Bilhete")))
                    Person.Chance=.246f+.151f*FMath::Clamp(FCString::Atoi(*Label.Right(1)),0,3);
                if (Label==TEXT("CafeFila0/0")) Person.Chance=.294f;
                if (Label==TEXT("CafeFila1/1")) Person.Chance=.23f;
                if (Label==TEXT("CafeFila2/0")) Person.Chance=.47f;
                if (Label==TEXT("CafeFila3/1")) Person.Chance=.66f;
                if (Label==TEXT("Mesa2/0")) Person.Chance=.55f;
                if (Label==TEXT("Mesa2/1") && Id>0 && Paths[Id-1].Zone==TEXT("Mesa2/0") && !Walkers[Id-1].IsEmpty())
                    Person.Chance=Walkers[Id-1][0].Chance;
            }
            if(Lane.Parent!=INDEX_NONE)
            {
                const auto& Friend=Walkers[Lane.Parent][2*J];
                Person.Start=Friend.Start+FMath::Lerp(-38.f,38.f,Person.Phase);
                Person.Chance=FMath::Max(Friend.Chance,.84f*Person.Chance);
                Neighbour(Friend,true);
            }
            for(int32 K=0;K<Dry && (Avoid&(1u<<Person.Variant));++K)
                Person.Variant=(Person.Variant+5)%Dry;
            if(Person.Cover!=INDEX_NONE)
                for(int32 K=0;K<Styles-Dry && (Canopies&(1u<<(Person.Cover-Dry)));++K)
                    Person.Cover=Dry+(Person.Cover+1-Dry)%(Styles-Dry);
        }
    }
}

void ARioProcession::BeginPlay()
{
    Super::BeginPlay();
    if (GetNetMode()==NM_DedicatedServer) { SetActorTickEnabled(false); return; }
    Clock=0.; Travel=0.; NextReport=0.;
    bTraceCrossing=FParse::Param(FCommandLine::Get(),TEXT("RioCrosswalkAudit"));
    Prepare();
    if(Line.IsValid())AddTickPrerequisiteActor(Line.Get());
    if (Lanes.IsEmpty())
    {
        UE_LOG(LogTemp,Warning,TEXT("RIO CROWD missing pedestrian library or paths"));
        SetActorTickEnabled(false);
        return;
    }
    DrawPeople(false);
}

void ARioProcession::SetConditions(float Night,float Wet,float Wind,float Hour)
{
    NightFactor=FMath::Clamp(Night,0.f,1.f);
    WetFactor=FMath::Clamp(Wet,0.f,1.f);
    WindFactor=FMath::Clamp(Wind,0.f,1.f);
    LocalHour=FMath::Clamp(Hour,0.f,24.f);
}

void ARioProcession::SetRaining(bool bRain)
{
    bRaining=bRain;
}

float ARioProcession::SpeedScale() const
{
    return 1.f+.058f*WetFactor+(bRaining?.046f:0.f)-.048f*WindFactor-.019f*NightFactor;
}

float ARioProcession::Density() const
{
    const float Hour = LocalHour;
    const float Arrival = Hour<6.f ? .34f : Hour<12.f ? .36f+.061f*(Hour-6.f)
                        : Hour<18.f ? .726f+.045f*(Hour-12.f) : FMath::Max(.44f,.996f-.071f*(Hour-18.f));
    return FMath::Clamp(Attendance,0.f,1.f)*Arrival;
}

void ARioProcession::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (DeltaSeconds<=0.f || Lanes.IsEmpty()) return;
    // Same stall cap as ARioTraffic. Never run through a complete red phase on a single hitch.
    const float Step=FMath::Min(.45f,DeltaSeconds);
    Clock+=Step;
    Travel+=Step*SpeedScale();
    DrawPeople(false);
}

void ARioProcession::PreviewCrowd(float Seconds)
{
    Prepare();
    Clock=FMath::Max(0.f,Seconds);
    Travel=Clock*SpeedScale();
    DrawPeople(true);
}

void ARioProcession::DrawPeople(bool bPreview)
{
    using namespace RioPedestrians;
    if (Lanes.IsEmpty() || Paths.Num()!=Lanes.Num() || Upload.Num()!=Batches.Num()) return;
    FVector Eye=FVector::ZeroVector;
    bool bLocal=false;
    if (!bPreview)
    {
        auto* Controller=GetWorld()->GetFirstPlayerController();
        if (Controller && Controller->PlayerCameraManager)
        {
            bLocal=true;
            Eye=GetActorTransform().InverseTransformPosition(Controller->PlayerCameraManager->GetCameraLocation());
        }
    }
    // Only the broadcast interior is guaranteed opaque to every exterior lane.
    // Integrate the phase even while uploads are suspended.
    const bool bAtPitch=bLocal && Eye.Z<3100. && FMath::Square(Eye.X/7200.)+FMath::Square(Eye.Y/5340.)<1.;
    if (bAtPitch!=bHiddenLastTick)
    {
        for (auto& C:Batches) C->SetVisibility(!bAtPitch);
        bHiddenLastTick=bAtPitch;
    }
    if (bAtPitch)
    {
        if (NextReport<=0.)
        {
            UE_LOG(LogTemp,Display,TEXT("RIO CROWD lanes=%d pitch culled, clock retained"),Lanes.Num());
            NextReport=1.;
        }
        return;
    }
    const float Ratio=Density();
    int32 Moving=0,Waiting=0,Umbrellas=0,AtWest=0,WalkingWest=0;
    double Foot=-1.;
    FVector First=FVector::ZeroVector;
    for (auto& Stroke:Upload)
    {
        Stroke.Transforms.Reset();
        Stroke.Values.Reset();
        Stroke.Ids.Reset();
    }
    for (int32 I=0; I<Lanes.Num(); ++I)
    {
        const auto& Lane=Lanes[I];
        if (Walkers[I].IsEmpty() || (bLocal && Lane.Box.ComputeSquaredDistanceToPoint(Eye)>ViewRadius*ViewRadius)) continue;
        const auto& Route=Paths[I];
        const auto& P=Route.Points;
        const bool bStill=P.Num()==1;
        const float Capacity=Ratio*(Lane.bConcourse ? 1.f : 1.f-WetFactor*.044f);
        const bool bWest=Route.Zone==TEXT("FaixaN") || Route.Zone==TEXT("FaixaS");
        const double TravelBase=Travel*Route.Pace;
        const double Total=Lane.Station.Last();
        auto At=[&](double Distance)
        {
            const float Station=float(FMath::Fmod(FMath::Fmod(Distance,Total)+Total,Total));
            const int32 K=FMath::Clamp(Algo::UpperBound(Lane.Station,Station)-1,0,P.Num()-1);
            const float Blend=(Station-Lane.Station[K])/FMath::Max(.01f,Lane.Station[K+1]-Lane.Station[K]);
            return FMath::Lerp(P[K],P[(K+1)%P.Num()],double(Blend));
        };
        for (int32 J=0; J<Walkers[I].Num(); ++J)
        {
            const auto& W=Walkers[I][J];
            if (W.Chance>=(bWest ? Attendance : Capacity)) continue;
            double D=TravelBase;
            double Travelled=D+W.Start;
            bool bWaiting=bStill;
            float ScaleXY=.6f*W.Height+.4f*W.Width;
            double Gait=D/(Cycle*ScaleXY)+W.Phase;
            float IdleWeight=0.f;
            if (Lane.Parent!=INDEX_NONE)
            {
                const auto& Outer=Lanes[Lane.Parent];
                const double LeadHalf=Outer.Station.Last()*.5;
                const double Half=Total*.5;
                const double Lap=FMath::FloorToDouble(Travelled/LeadHalf);
                const double Local=Travelled-Lap*LeadHalf;
                const double Arc=FMath::Min(Local/Outer.Turn,1.);
                const double StraightFraction=FMath::Max((Local-Outer.Turn)/(LeadHalf-Outer.Turn),0.);
                Travelled=Lap*Half+Arc*Lane.Turn+StraightFraction*(Half-Lane.Turn);
                Gait=Travelled/(Cycle*ScaleXY)+W.Phase;
                Gait-=FMath::FloorToDouble(Gait);
            }
            if (bWest)
            {
                // The twin west signals are red in [12.7,23.7). Wait for car tails,
                // traverse both lanes, then take the turn entirely on the opposite kerb.
                const double Lap=FMath::FloorToDouble(Clock/34.7);
                const double T=FMath::Fmod(Clock,34.7)-14.21-.41*W.Shade;
                constexpr double Duration=8.47;
                // Integrate a smoothstep speed ramp so position, speed and
                // acceleration are continuous at both ends of the red phase.
                constexpr double Ramp=.25;
                const double U=FMath::Clamp(T,0.,Duration);
                const double NearEnd=FMath::Min(U,Duration-U);
                const double X=FMath::Min(1.,NearEnd/Ramp);
                const double Half=NearEnd<Ramp ? Ramp*X*X*X*(1.-.5*X) : NearEnd-.5*Ramp;
                const double Blend=U<.5*Duration ? Half/(Duration-Ramp) : 1.-Half/(Duration-Ramp);
                D=(Lap+Blend)*.5*Total;
                Travelled=D+.5*Total*J;
                bWaiting=T<=0. || T>=Duration;
                // Align the resting shoes to the closest passing pose.
                // Small stride correction keeps the supporting foot planted.
                const int32 Steps=FMath::Max(1,FMath::RoundToInt32(Total/(Cycle*ScaleXY)));
                ScaleXY=float(Total/(Cycle*Steps));
                Gait=(W.Phase>=.5f ? 19.15 : 6.55)/24.+.5*Steps*Blend;
                if (!bWaiting) IdleWeight=float(1.-X*X*(3.-2.*X));
            }
            const FVector Pos=bStill ? P[0] : At(Travelled);
            if (bLocal && FVector::DistSquared(Eye,Pos)>ViewRadius*ViewRadius) continue;
            if (bWest) { ++AtWest; if (!bWaiting) ++WalkingWest; }
            const bool bUmbrella=bRaining && W.Cover!=INDEX_NONE;
            auto& Batch=Upload[Lane.Group*Styles+(bUmbrella?W.Cover:W.Variant)];
            const FVector Ahead=bStill ? FRotator(0,Route.Heading,0).Vector()
                : (At(Travelled+InsideMargin)-At(Travelled-InsideMargin)).GetSafeNormal2D();
            const FRotator Rot(0.,FMath::RadiansToDegrees(FMath::Atan2(Ahead.Y,Ahead.X))-90.,0.);
            const float Idle=FMath::Min(31.99999f,24.f+float(FMath::Fmod(Clock*(.32+.077*W.Height)+W.Phase,1.))*8.f);
            const float Frame=bWaiting ? Idle : FMath::Min(23.99999f,float(FMath::Fmod(Gait,1.))*24.f);
            Batch.Ids.Add((I<<16)+J);
            Batch.Transforms.Emplace(Rot,Pos,FVector(ScaleXY,ScaleXY,W.Height));
            Batch.Values.Append({Frame,float(Ahead.X)*ScaleXY,float(Ahead.Y)*ScaleXY,W.Height,W.Shade,WetFactor,Idle,IdleWeight});
            if (bTraceCrossing && bWest && IdleWeight>0.f)
                UE_LOG(LogTemp,Display,TEXT("RIO BLEND sec=%.3f lane=%d person=%d phase=%.4f waiting=%.4f mix=%.5f"),
                       Clock,I,J,Frame,Idle,IdleWeight);
            if (bWaiting) ++Waiting;
            else if (++Moving==1) { First=Pos; Foot=Frame; }
            if (bUmbrella) ++Umbrellas;
        }
    }
    if(Line.IsValid() && Attendance>0.f)
    {
        // Both the station and the carriage have roofs. Share the six unencumbered
        // outfits and the exterior batches, without adding material instances.
        const auto& Riders=Line->GetRiders();
        const FTransform Relative=Line->GetActorTransform().GetRelativeTransform(GetActorTransform());
        for(int32 K=0;K<Riders.Num();++K)
        {
            if(float((K*17+5)%24)+.5f>24.f*Attendance)continue;
            const auto& Rider=Riders[K];
            const FVector Pos=Relative.TransformPosition(Rider.Foot);
            if(bLocal && FVector::DistSquared(Eye,Pos)>ViewRadius*ViewRadius)continue;
            const FVector Ahead=Relative.TransformVectorNoScale(Rider.Facing).GetSafeNormal2D();
            const float H=.916f+.012f*((K*13+3)%10);
            const float ScaleXY=H*(.958f+.019f*((K*7+4)%6));
            const float Shade=.87f+.025f*((K*5+2)%11);
            const float Idle=FMath::Min(31.99999f,24.f+float(FMath::Fmod(Clock*(.31+.076*H)+K*.618,1.))*8.f);
            const bool Rest=Rider.StrideWeight<=.0001f;
            const float Frame=Rest?Idle:FMath::Min(23.99999f,24.f*float(FMath::Fmod(.271+Rider.TravelCm/(Cycle*ScaleXY),1.)));
            auto& Batch=Upload[Styles+((K*5+K/4+3)%Dry)];
            Batch.Ids.Add(0x40000000+K);
            Batch.Transforms.Emplace(FRotator(0.,Ahead.Rotation().Yaw-90.,0.),Pos,FVector(ScaleXY,ScaleXY,H));
            Batch.Values.Append({Frame,float(Ahead.X)*ScaleXY,float(Ahead.Y)*ScaleXY,H,Shade,.12f*WetFactor,Idle,Rest?0.f:1.f-Rider.StrideWeight});
            if(Rest)++Waiting;
            else if(++Moving==1){First=Pos;Foot=Frame;}
        }
    }
    for (int32 I=0; I<Upload.Num(); ++I)
    {
        auto& Batch=Upload[I];
        auto* C=Batches[I].Get();
        const int32 N=Batch.Transforms.Num();
        const bool Changed=Batch.Ids!=Batch.Previous;
        if (C->GetInstanceCount()!=N)
        {
            C->ClearInstances();
            if (N) C->AddInstances(Batch.Transforms,false,false,false);
        }
        else if (N) C->BatchUpdateInstancesTransforms(0,Batch.Transforms,false,false,Changed);
        if (N) C->SetCustomData(0,N-1,Batch.Values,true);
        if (Changed) Batch.Previous=Batch.Ids;
    }
    if (bPreview || Clock>=NextReport || (bTraceCrossing && AtWest))
    {
        UE_LOG(LogTemp,Display,TEXT("RIO CROWD sec=%.3f paths=%d walking=%d waiting=%d umbrellas=%d rain=%d night=%.2f wet=%.2f wind=%.2f hour=%.2f first=(%.2f,%.2f,%.2f) gait=%.4f preview=%d west=%d west_walking=%d"),
               Clock,Paths.Num(),Moving,Waiting,Umbrellas,bRaining,NightFactor,WetFactor,WindFactor,LocalHour,First.X,First.Y,First.Z,Foot,bPreview,AtWest,WalkingWest);
        NextReport=Clock+(Clock<6.?.5:30.);
    }
}
