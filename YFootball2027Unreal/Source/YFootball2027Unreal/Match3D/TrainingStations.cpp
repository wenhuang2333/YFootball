#include "TrainingStations.h"
#include "VenueTour.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
    // At impact the raised toe is ~38 cm forward. Bound lateral reach by
    // the feet and ball width, not the manager's wider body capsule.
    constexpr double ToeReach=49., SideReach=27.;
    bool InFootLane(const FVector& Dir,const FVector& Ball)
    {
        return FMath::Abs(FVector::CrossProduct(Dir,Ball).Z)<=SideReach;
    }

    // XY in metres from the local pitch centre. Z is the direction along the drill.
    const FVector Approaches[]={
        {-16.64,-17.14,-93},{-7.45,-20.42,90},{-20.52,-13.52,90},
        {20.2,-.94,0},{2.47,13.18,2},{-4.62,16.05,92}
    };
    const FKey* TourDigits[]={&EKeys::One,&EKeys::Two,&EKeys::Three,&EKeys::Four,&EKeys::Five,&EKeys::Six};

    FLinearColor TrainingColour(const FTourPlace& Place,bool Accent)
    {
        // Separate fabrics and piping, shared functional safety colours.
        const int32 Club=Place.Campus()?Place.Stadium:INDEX_NONE;
        const FName Stadium(Club>=0?FVenueTour::Places()[Club].Key:Place.Key);
        auto Pair=[Accent](const TCHAR* Base,const TCHAR* Stripe)
        {
            return FLinearColor::FromSRGBColor(FColor::FromHex(Accent?Stripe:Base));
        };
        if(Stadium==TEXT("bernabeu")) return Pair(TEXT("313d78"),TEXT("efcf76"));
        if(Stadium==TEXT("camp_nou")) return Pair(TEXT("193975"),TEXT("d7375a"));
        if(Stadium==TEXT("munich")) return Pair(TEXT("b82149"),TEXT("f8e7dc"));
        if(Stadium==TEXT("wembley")) return Pair(TEXT("17375a"),TEXT("fc5156"));
        if(Stadium==TEXT("san_siro")) return Pair(TEXT("173451"),TEXT("62b3fc"));
        if(Stadium==TEXT("maracana")) return Pair(TEXT("232a33"),TEXT("ff4553"));
        return Pair(TEXT("872038"),TEXT("f3c98e"));
    }
}

TConstArrayView<const TCHAR*> FTrainingStations::Names()
{
    static const TCHAR* Labels[]={TEXT("补给与战术"),TEXT("敏捷步法"),TEXT("传球练习"),TEXT("射门训练"),TEXT("速度与对抗"),TEXT("体能与恢复")};
    static_assert(UE_ARRAY_COUNT(Labels)==NumStations && UE_ARRAY_COUNT(Approaches)==NumStations &&
                  UE_ARRAY_COUNT(TourDigits)==NumStations);
    return MakeArrayView(Labels);
}

int32 FTrainingStations::Shortcut(APlayerController& PC)
{
    for(int32 I=0;I<NumStations;++I)
        if(PC.WasInputKeyJustPressed(*TourDigits[I])) return I;
    return INDEX_NONE;
}

bool FTrainingStations::Approach(int32 Station,FVector& Point,float& Yaw) const
{
    if(Station<0 || Station>=NumStations || !Placed[Station]) return false;
    Point=Entries[Station];
    Yaw=float(Approaches[Station].Z);
    return true;
}

void FTrainingStations::Clear()
{
    for(auto& Pair:Batches) if(Pair.Value.IsValid()) Pair.Value->DestroyComponent();
    ShotIndex=INDEX_NONE;
    Batches.Reset();
    Obstacles.Reset();
    for(bool& Active:Placed) Active=false;
}

void FTrainingStations::Trigger(int32 Station)
{
    if (ShotIndex!=INDEX_NONE || (Station!=2 && Station!=3)) return;
    auto* Balls=Batches.FindRef(TEXT("Ball")).Get();
    if (!Balls) return;
    const FVector Aim=Entries[Station]+(Station==3?FVector(323,-316,72):FVector(115,37,0));
    double Best=180.;
    for(int32 I=0;I<Balls->GetInstanceCount();++I)
    {
        FTransform Pose;
        if(!Balls->GetInstanceTransform(I,Pose,true)) continue;
        // Stored balls never participate in foot contacts. A displaced practice
        // ball is measured at its centre even when its pivot has rotated.
        FVector At=Pose.GetLocation();
        for(const auto& O:Obstacles)
            if(O.Kind==TEXT("Ball") && O.Instance==I) At=O.Base;
        const double Range=FVector::Dist(At,Aim);
        if(Range>=Best) continue;
        LauncherBall=Pose; ShotIndex=I; Best=Range; ShotAge=0.f;
    }
    if(ShotIndex!=INDEX_NONE)
        for(auto& O:Obstacles) if(InFlight(O)) { O.Time=0.f; O.Velocity=FVector::ZeroVector; }
}

void FTrainingStations::Step(float Dt,const FTourFloor& Floor)
{
    AdvanceProps(Dt,Floor);
    if(ShotIndex==INDEX_NONE) return;
    auto* Balls=Batches.FindRef(TEXT("Ball")).Get();
    if(!Balls) {ShotIndex=INDEX_NONE;return;}
    ShotAge+=Dt;
    FTransform Pose=LauncherBall;
    const bool Launch=Pose.GetLocation().Z>Entries[3].Z+45.;
    const float T=FMath::Clamp(ShotAge/(Launch?.76f:1.04f),0.f,1.f);
    const float Travel=Launch?T:1.f-FMath::Abs(2.f*T-1.f);
    if(ShotAge<1.55f)
    {
        Pose.AddToTranslation(Launch?FVector(775*T,75*T,283*T*(1-T)+34*T):FVector(35*Travel,822*Travel,0));
        const FVector Mid=Balls->GetStaticMesh()->GetBoundingBox().GetCenter();
        const FVector Anchor=Pose.TransformPosition(Mid);
        Pose.SetRotation(FQuat(Launch?FVector::RightVector:FVector::ForwardVector,Travel*68.f)*Pose.GetRotation());
        Pose.AddToTranslation(Anchor-Pose.TransformPosition(Mid));
    }
    Balls->UpdateInstanceTransform(ShotIndex,Pose,true,true,true);
    if(ShotAge>=1.55f) ShotIndex=INDEX_NONE;
}

bool FTrainingStations::FObstacle::Touches(const FVector& P,double Radius) const
{
    const FVector D=P-Base;
    if(FMath::Abs(D.X)+FMath::Abs(D.Y)>420.+Radius) return false;
    const double X=FMath::Max(0.,FMath::Abs(D.X*Forward.X+D.Y*Forward.Y)-Extent.X);
    const double Y=FMath::Max(0.,FMath::Abs(D.Y*Forward.X-D.X*Forward.Y)-Extent.Y);
    return X*X+Y*Y<Radius*Radius;
}

bool FTrainingStations::InFlight(const FObstacle& O) const
{
    return O.Kind==TEXT("Ball") && O.Instance==ShotIndex;
}

bool FTrainingStations::Blocks(const FVector& P,double Radius,bool Camera) const
{
    for(const auto& O:Obstacles)
    {
        if(O.Flat || InFlight(O)) continue;
        if(O.Roof && (!Camera || P.Z+Radius<O.Base.Z)) continue;
        if(Camera && P.Z>O.Base.Z+O.Extent.Z+Radius) continue;
        if(O.Touches(P,Radius)) return true;
    }
    return false;
}

bool FTrainingStations::UnderRoof(const FVector& P) const
{
    for(const auto& O:Obstacles) if(O.Roof && O.Touches(P,34.)) return true;
    return false;
}

// Sweep in the intended direction once on takeoff. The whole landing footprint
// must fit before the next rail, including on a diagonal approach.
FTourCrossing FTrainingStations::PlanCrossing(const FVector& From,const FVector& Dir,bool Run) const
{
    const float Reach=Run?132.f:78.f;
    int32 Target=INDEX_NONE;
    float First=0.f;
    for(float S=0.f;S<Reach+160.f;S+=2.f)
    {
        if(Target==INDEX_NONE && S>Reach) return {};
        const FVector P=From+Dir*S;
        bool Inside=false;
        for(int I=0;I<Obstacles.Num();++I)
        {
            const auto& O=Obstacles[I];
            if(O.Flat || InFlight(O) || !O.Touches(P,34.)) continue;
            if(Target==INDEX_NONE)
            {
                if((O.Kind!=TEXT("Hurdle") && O.Kind!=TEXT("Cone")) ||
                    (O.Time>0.f && O.Response==EImpact::Slide) || O.Extent.Z>36. || FVector::DotProduct(O.Base-From,Dir)<=0.) return {};
                Target=I;
                First=S;
            }
            if(Target!=I) return {};
            Inside=true;
        }
        if(Target==INDEX_NONE || Inside) continue;
        const float Plant=FMath::Max(0.f,First-(Run?43.f:22.f));
        const float Landing=S+8.f;
        if(Blocks(From+Dir*Landing,35.,false)) return {};
        return {Target,Plant,Landing-Plant};
    }
    return {};
}

// Predict the swing only. The ball stays put until the actual contact sweep.
bool FTrainingStations::Anticipate(const FVector& P,const FVector& Dir,float Speed,FTourStrike& Strike) const
{
    if(Speed<20.f) return false;
    double Best=.17;
    for(const auto& O:Obstacles)
    {
        if(O.Response!=EImpact::Roll || InFlight(O) || (O.Time>0.f && O.Time<.23f)) continue;
        const FVector D=O.Base-P;
        const FVector Rel=Dir*Speed-O.Velocity;
        const double V2=Rel.SizeSquared2D();
        const double Dot=D.X*Rel.X+D.Y*Rel.Y;
        if(Dot<=0. || V2<1.) continue;
        const double Disc=Dot*Dot-V2*(D.SizeSquared2D()-ToeReach*ToeReach);
        if(Disc<0.) continue;
        const double T=FMath::Max(0.,(Dot-FMath::Sqrt(Disc))/V2);
        if(T>=Best || !InFootLane(Dir,D-Rel*T)) continue;
        Best=T;
        Strike.ToBall=D-Rel*T;
        Strike.Lead=float(T);
    }
    return Best<.17;
}

// Only real movement gives an impulse. Camera sweeps, route checks and spawn
// probes must never move equipment or cancel a drill.
bool FTrainingStations::Contact(const FVector& From,const FVector& To,float Speed,float Lift,int32 Target,FTourStrike* Strike)
{
    bool Blocked=false;
    for(auto& O:Obstacles)
    {
        if(InFlight(O)) continue;
        // The tucked feet are narrower than the standing body capsule. This
        // exception is restricted to the chosen rail or cone while airborne.
        const bool Crossing=Lift>0.f && Obstacles.IsValidIndex(Target) && &O==&Obstacles[Target];
        const bool Ball=O.Response==EImpact::Roll;
        if(Ball ? FVector::DistSquared2D(To,O.Base)>ToeReach*ToeReach : !O.Touches(To,Crossing?10.:34.)) continue;
        if(O.Roof)
        {
            Blocked|=Lift>12.f;
            continue;
        }
        if(To.Z+Lift>O.Base.Z+O.Extent.Z+1.) continue;
        const FVector Direction=(To-From).GetSafeNormal2D();
        // A landing or a returning drill ball can put feet inside a footprint.
        // Allow an exit without allowing a path through a fixed obstacle.
        if(O.Touches(From,34.) && FVector::DotProduct(From-O.Base,Direction)>0.) continue;
        if(Ball)
        {
            if(!InFootLane(Direction,O.Base-From)) continue;
            if((O.Time>0.f && O.Time<.23f) || (Strike && Strike->Hit)) continue;
            // A second ball under the same swing may be nudged by the shin,
            // but cannot re-trigger the striking pose or a second full drive.
            if(Strike && Strike->Recovering && FVector::DistSquared2D(To,O.Base)>25.*25.) continue;
            if(FVector::DotProduct(Direction*Speed-O.Velocity,O.Base-From)<=0.) continue;
        }
        Blocked|=!O.Flat && !(Ball && Strike && Strike->Recovering);
        if(O.Response==EImpact::Fixed) continue;
        if(O.Time>0.f && !Ball) continue;
        const float Strength=FMath::Clamp(Speed/378.f,.32f,1.f);
        const FVector Normal=(O.Base-From).GetSafeNormal2D();
        O.Push=(Direction*.68+Normal*.32).GetSafeNormal2D();
        O.Time=.001f;
        O.Strength=Strength;
        if(Ball)
        {
            const float Alignment=float(FMath::Clamp(FVector::DotProduct(Normal,Direction),0.,1.));
            const bool Run=Strike?Strike->Running:Speed>=220.f;
            const float Power=Run?FMath::Lerp(630.f,890.f,FMath::Clamp(Speed/378.f,0.f,1.f))
                                 :FMath::Lerp(140.f,260.f,FMath::Clamp(Speed/142.f,0.f,1.f));
            if(Strike && Strike->Recovering)
            {
                O.Velocity=Normal*FMath::Min(120.f,Speed);
                continue;
            }
            O.Velocity=O.Push*(Power*(.73f+.27f*Alignment));
#if WITH_EDITOR
            if(FParse::Param(FCommandLine::Get(),TEXT("TourFootwork")))
                UE_LOG(LogTemp,Display,TEXT("TOUR launch run=%d cm_s=%.1f"),Run,O.Velocity.Size());
#endif
            if(Strike)
            {
                Strike->Hit=true;
                Strike->ToBall=O.Base-From;
                Strike->Lead=0.f;
            }
        }
        if(O.Response==EImpact::Slide) O.Velocity=O.Push*(65.+210.*Strength);
#if WITH_EDITOR
        if(FParse::Param(FCommandLine::Get(),TEXT("TourImpacts")))
            UE_LOG(LogTemp,Display,TEXT("TOUR contact %s %d speed=%.1f"),*O.Kind.ToString(),O.Instance,Speed);
#endif
    }
    return Blocked;
}

void FTrainingStations::AdvanceProps(float Dt,const FTourFloor& Floor)
{
    for(auto& O:Obstacles)
    {
        if(O.Time<=0.f || InFlight(O)) continue;
        auto* Batch=Batches.FindRef(O.Kind).Get();
        if(!Batch) continue;
        const bool Ball=O.Response==EImpact::Roll;
        // Display the contact frame with the toe still at the ball.
        if(Ball && O.Time==.001f) { O.Time+=.0001f; continue; }
        const double Radius=FMath::Max(O.Extent.X,O.Extent.Y);
        O.Time+=Dt;
        if(!O.Velocity.IsNearlyZero())
        {
            const int Count=FMath::Max(1,FMath::CeilToInt(O.Velocity.Size()*Dt/5.));
            const double Step=Dt/Count;
            for(int I=0;I<Count;++I)
            {
                const FVector D=O.Velocity*Step;
                FVector Next=O.Base+D;
                double H;
                bool Clear=Floor.Height(Next,H) && FMath::Abs(H+O.Offset-O.Base.Z)<5.;
                for(int J=0;Clear && J<NumStations;++J)
                    if(Placed[J] && FVector::Dist2D(Next,Entries[J])<Radius+48.) Clear=false;
                for(const auto& Other:Obstacles)
                {
                    if(!Clear) break;
                    if(&Other==&O || Other.Roof || Other.Flat || InFlight(Other)) continue;
                    if(Other.Touches(Next,Radius) && FVector::DotProduct(D,Other.Base-O.Base)>0.) Clear=false;
                }
                if(!Clear)
                {
                    O.Velocity*=Ball?-.32:0.;
                    break;
                }
                Next.Z=H+O.Offset;
                O.Rest.AddToTranslation(Next-O.Base);
                O.Base=Next;
                if(Ball)
                {
                    // The mesh pivot is on the turf, not at the ball centre.
                    const FVector Centre=O.Rest.TransformPosition(O.LocalCentre);
                    O.Rest.SetRotation((FQuat(FVector::CrossProduct(FVector::UpVector,D).GetSafeNormal(),D.Size()/Radius)*O.Rest.GetRotation()).GetNormalized());
                    O.Rest.AddToTranslation(Centre-O.Rest.TransformPosition(O.LocalCentre));
                }
                O.Velocity*=FMath::Exp(-(Ball?1.65:7.5)*Step);
                if(O.Velocity.SizeSquared()<36.) { O.Velocity=FVector::ZeroVector; break; }
            }
        }
        FTransform Pose=O.Rest;
        if(!Ball && O.Time<.78f)
        {
            const float Angle=(O.Response==EImpact::Spring?.24f:.36f)*O.Strength*FMath::Exp(-5.8f*O.Time)*FMath::Sin(O.Time*19.f);
            Pose.SetRotation(FQuat(FVector::CrossProduct(FVector::UpVector,O.Push),Angle)*Pose.GetRotation());
        }
        else if(O.Velocity.IsNearlyZero()) O.Time=0.f;
        Batch->UpdateInstanceTransform(O.Instance,Pose,true,true,true);
    }
}

void FTrainingStations::Arrange(AActor& Owner,const FTourFloor& Floor,const FVector& Centre,const FTourPlace& Place)
{
    Clear();
    struct FProp
    {
        FName Id;
        UInstancedStaticMeshComponent* Batch;
        FVector Pivot;
        FRotator Rotation;
        bool Solid;
        double Lift;
    };
    TArray<FProp> Props;
    TMap<UInstancedStaticMeshComponent*,TArray<FTransform>> Transforms;
    int32 Count=0,Requested=0;
    auto Add=[&](const TCHAR* Name,double X,double Y,float Yaw=0.f,bool Solid=true,double Lift=0.)
    {
        ++Requested;
        const FName Id(Name);
        auto& Weak=Batches.FindOrAdd(Id);
        if(!Weak.IsValid())
        {
            const FString Path=FString::Printf(TEXT("/Game/VenueTour/Kit009/FT_%s.FT_%s"),Name,Name);
            auto* Mesh=LoadObject<UStaticMesh>(nullptr,*Path);
            if(!Mesh) return;
            auto* ISM=NewObject<UInstancedStaticMeshComponent>(&Owner);
            ISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            ISM->SetCanEverAffectNavigation(false);
            ISM->SetStaticMesh(Mesh);
            for(bool Accent:{false,true})
            {
                const int32 Slot=Mesh->GetMaterialIndex(Accent?TEXT("FT_ClubEdge"):TEXT("FT_Club"));
                if(Slot==INDEX_NONE) continue;
                if(auto* Fabric=ISM->CreateDynamicMaterialInstance(Slot))
                    Fabric->SetVectorParameterValue(TEXT("Tone"),TrainingColour(Place,Accent));
            }
            ISM->RegisterComponent();
            Weak=ISM;
        }
        Props.Add({Id,Weak.Get(),Centre+FVector(X*100.,Y*100.,0.),FRotator(0,Yaw,0),Solid,Lift});
    };

    // Move a whole group, including all linked balls, straps and targets, as one unit
    // when an existing campus fixture (or the edge of the grass) is in the way.
    auto Install=[&](int32 Station)
    {
        const FVector A=Approaches[Station];
        const FVector Start=Centre+FVector(A.X*100.,A.Y*100.,0.);
        auto Try=[&](const FVector& Shift)
        {
            FVector Entry=Start+Shift;
            if(!Floor.Height(Entry,Entry.Z,2) || Blocks(Entry,45.,false)) return false;
            for(const FProp& Item:Props)
            {
                FVector P=Item.Pivot+Shift;
                if(!Floor.Height(P,P.Z) || Blocks(P,10.,false)) return false;
                const FBox Box=Item.Batch->GetStaticMesh()->GetBoundingBox();
                if(!Item.Solid && Box.GetExtent().GetMax()<45.) continue;
                for(int R:{-1,0,1}) for(int S:{-1,0,1})
                {
                    double H;
                    FVector Offset=Box.GetCenter()+Box.GetExtent()*FVector(R,S,0);
                    Offset.Z=0.;
                    const FVector Corner=P+Item.Rotation.RotateVector(Offset);
                    if(!Floor.Height(Corner,H,0) || FMath::Abs(H-P.Z)>6. || Blocks(Corner,10.,false)) return false;
                }
            }
            Entries[Station]=Entry;
            Placed[Station]=true;
            for(const FProp& Item:Props)
            {
                FVector P=Item.Pivot+Shift;
                Floor.Height(P,P.Z);
                P.Z+=Item.Lift;
                const auto& Rot=Item.Rotation;
                const int32 Instance=Transforms.FindOrAdd(Item.Batch).Emplace(Rot,P);
                const bool Flat=Item.Id==TEXT("Disc") || Item.Id==TEXT("Hoop") || Item.Id==TEXT("Roller");
                if(Item.Id==TEXT("Shelter"))
                {
                    auto Piece=[&](FVector Base,FVector Extent,bool Roof=false)
                    {
                        Obstacles.Add({P+Rot.RotateVector(Base),Rot.Vector(),Extent,Roof});
                    };
                    for(int R:{-1,1}) for(int S:{-1,1}) Piece({232.*R,118.*S,0},{15.,16.,229.});
                    Piece({0,-119.,0},{232.,4.,224.});
                    Piece({0,0,204.},{238.,124.,97.},true);
                }
                else if(Item.Solid || Flat)
                {
                    const FBox Box=Item.Batch->GetStaticMesh()->GetBoundingBox();
                    const FVector Mid=Box.GetCenter();
                    const FVector Half=Box.GetExtent();
                    auto& O=Obstacles.AddDefaulted_GetRef();
                    O.Base=P+Rot.RotateVector(FVector(Mid.X,Mid.Y,0));
                    O.Forward=Rot.Vector();
                    O.Extent={Half.X,Half.Y,Box.Max.Z};
                    O.Kind=Item.Id;
                    O.Instance=Instance;
                    O.Rest=FTransform(Rot,P);
                    O.LocalCentre=Mid;
                    O.Flat=Flat;
                    O.Offset=Item.Lift;
                    if(Item.Id==TEXT("Ball")) O.Response=EImpact::Roll;
                    else if(Flat || Item.Id==TEXT("Cone") || Item.Id==TEXT("Bottles") || Item.Id==TEXT("Duffel"))
                        O.Response=EImpact::Slide;
                    else if(Item.Id==TEXT("Pole") || Item.Id==TEXT("Dummy") || Item.Id==TEXT("Shield") ||
                            Item.Id==TEXT("Hurdle") || Item.Id==TEXT("Gate") || Item.Id==TEXT("Rebound"))
                        O.Response=EImpact::Spring;
                }
                ++Count;
            }
            UE_LOG(LogTemp,Display,TEXT("TRAINING station %s id=%d props=%d offset=%s"),Place.Key,Station+1,Props.Num(),*Shift.ToString());
            return true;
        };
        if(!Try(FVector::ZeroVector))
        {
            for(int N=1;N<=16 && !Placed[Station];++N)
                for(int I=-N;I<=N && !Placed[Station];++I)
                    for(int J=-N;J<=N && !Placed[Station];++J)
                        if(FMath::Abs(I)==N || FMath::Abs(J)==N) Try({I*50.,J*50.,0.});
        }
        if(!Placed[Station]) UE_LOG(LogTemp,Warning,TEXT("TRAINING no room %s %d"),Place.Key,Station+1);
        Props.Reset();
    };

    // Tactical meeting, shelter, split bibs and a linked two-tier cart.
    Add(TEXT("Shelter"),-17.8,-23.02);
    Add(TEXT("Board"),-18.86,-22.91,-10);
    Add(TEXT("Bench"),-16.87,-23.31);
    Add(TEXT("Duffel"),-13.23,-21.67,18);
    Add(TEXT("Bibs"),-12.65,-22.48,11);
    Add(TEXT("Medical"),-14.98,-22.49,-11);
    Add(TEXT("Cooler"),-14.24,-22.52);
    Add(TEXT("Bottles"),-14.17,-21.82,4);
    Add(TEXT("Bottles"),-16.25,-22.52,-6);
    Add(TEXT("Tracker"),-22.18,-22.64,-21);
    Add(TEXT("Trolley"),-20.98,-22.29);
    for(int I=0;I<16;++I)
        Add(TEXT("Ball"),-20.98+(I%4-1.5)*.237,-22.29+((I/4)%2-.5)*.234,37*I,false,I<8?18.7:56.5);
    Add(TEXT("CoolingFan"),-11.05,-22.32,31);
    Install(0);

    // Footwork lanes, low rungs, rings and weighted upright poles.
    for(int Lane=0;Lane<2;++Lane)
    {
        const double X=-8.7+Lane*2.5;
        Add(TEXT("Ladder"),X,-12.9,0,false,1.);
        for(int I=0;I<5;++I) Add(TEXT("Hurdle"),X,-9.5+I*1.23);
        for(int S:{-1,1}) Add(TEXT("Cone"),X+S*.63,-15.87);
    }
    for(int I=0;I<7;++I)
    {
        Add(TEXT("Hoop"),-4.2+(I%2)*.49,-14.82+I*.648,0,false,.8);
        Add(TEXT("Pole"),-1.95+(I%2)*.83,-15.4+1.934*I);
        Add(TEXT("Disc"),-1.07+(I%2)*.83,-15.4+1.934*I,0,false,.4);
    }
    Install(1);

    // Passing circuit. Rebound nets meet the ball at an angle.
    for(int S:{-1,1})
    {
        Add(TEXT("MiniGoal"),-21.+S*4.9,-3.5,180+S*13);
        Add(TEXT("Rebound"),-21.+S*2.12,-4.68,180+S*24);
        Add(TEXT("Arch"),-21.+S*4.26,-10,0);
        for(int J=0;J<3;++J) Add(TEXT("Ball"),-21.+S*(1.59+J*.43),-13.15+.19*(J%2),J*48);
    }
    for(int I=0;I<6;++I) Add(TEXT("Cone"),-16.2+I*.48,-11.4+I*1.32);
    Install(2);

    // A wall for set pieces, plus clip-on corner pockets on the finishing goal.
    for(int I=0;I<5;++I) Add(TEXT("Dummy"),26.5,.13+.67*I,90);
    for(int I=0;I<4;++I) Add(TEXT("Ball"),22.68,-2.43-I*.48,I*81);
    for(int I=0;I<3;++I) Add(TEXT("Pole"),25.4,-5.8-I*1.58);
    Add(TEXT("Backstop"),33.76,-4.10,90);
    Add(TEXT("MiniGoal"),31.6,-4.10,90);
    for(int S:{-1,1}) Add(TEXT("Target"),31.16,-4.10+S*.75,90,false);
    Add(TEXT("Tracker"),29.8,7.6,119);
    // Wheel centres aim down the free lane between the poles and the wall.
    Add(TEXT("Launcher"),23.84,-4.10,-90);
    Add(TEXT("Ball"),23.429,-4.10,-90,false,71.5);
    Install(3);

    // Two measured 10 m intervals. Lane markers stay clear of tripod feet.
    for(int X:{6,16,26})
        for(int S:{-1,1}) Add(TEXT("Gate"),X,13.3+S*1.6,S>0?180:0);
    for(int X=7;X<=25;X+=2)
        for(int S:{-1,1}) Add(TEXT("Disc"),X,13.3+S*1.20,0,false,.35);
    for(int I=0;I<4;++I) Add(TEXT("Shield"),10.+I*2.14,17.49+.88*(I%2),90);
    Add(TEXT("Timer"),7.26,16.48,127);
    Add(TEXT("Sled"),7.62,9.63,-90);
    Add(TEXT("Sled"),7.62,7.84,-90);
    for(int I=0;I<3;++I) Add(TEXT("PlyoBox"),11.18+2.61*I,8.91,0);
    Install(4);

    // Recovery area. Canvas on the far side faces the pitch, with a walkable entrance.
    Add(TEXT("Shelter"),-7.56,22.42,180);
    Add(TEXT("Duffel"),-9.05,21.86,173);
    Add(TEXT("Physio"),-8.38,22.65,180);
    Add(TEXT("Medical"),-7.11,22.65,172);
    Add(TEXT("Cooler"),-6.12,22.81,180);
    Add(TEXT("Bottles"),-6.14,22.15,180);
    for(int I=0;I<4;++I)
    {
        const double X=-3.93+I*1.48;
        Add(TEXT("Mat"),X,21.99,0,false,1.);
        Add(TEXT("Roller"),X,22.56,0,false,3.3);
        for(int S:{-1,1}) Add(TEXT("Kettlebell"),X+S*.17,20.71,163+S*11);
    }
    for(int I=0;I<7;++I) Add(TEXT("Cone"),-18.+I*1.83,15.48+.9*(I%2));
    Add(TEXT("MiniGoal"),-22.75,15.9,-90);
    Add(TEXT("Bottles"),-23.4,18.6);
    // The recovery team works outside the running lanes. Keep the bicycle
    // pedals clear of each other and leave access to both levels of the rack.
    Add(TEXT("CoolingFan"),-5.67,20.08,-162);
    Add(TEXT("Dumbbells"),-11.28,22.3,180);
    for(int I=0;I<3;++I) Add(TEXT("Bike"),-3.75+I*1.79,24.49,-71);
    Install(5);
    // Send one transform array per shared mesh. No collision or navmesh rebuilds.
    for(auto& Group:Transforms)
        Group.Key->AddInstances(Group.Value,false,true,false);
    UE_LOG(LogTemp,Display,TEXT("TRAINING layout %s props=%d requested=%d meshes=%d solids=%d"),
        Place.Key,Count,Requested,Batches.Num(),Obstacles.Num());
}

#if WITH_EDITOR
bool FTrainingStations::AuditContacts(const FTourFloor& Floor)
{
    for(const FName Kind:{FName(TEXT("Ball")),FName(TEXT("Cone")),FName(TEXT("Pole")),FName(TEXT("Bench"))})
    {
        const auto* O=Obstacles.FindByPredicate([&](const FObstacle& Item){return Item.Kind==Kind;});
        if(!O) return false;
        const FVector Pos=O->Base;
        const FVector Near=Pos-FVector(0,O->Extent.Y+33.,0);
        if(!Contact(Near-FVector(0,4,0),Near,378.f,0.f)) return false;
        for(int I=0;I<6;++I) Step(1.f/60.f,Floor);
        FTransform Current;
        auto* Batch=Batches.FindRef(Kind).Get();
        if(!Batch || !Batch->GetInstanceTransform(O->Instance,Current,true)) return false;
        const double Travel=FVector::Dist2D(Pos,O->Base);
        if(O->Response==EImpact::Fixed && !Current.Equals(O->Rest,.02)) return false;
        if(O->Response==EImpact::Spring && Current.GetRotation().Equals(O->Rest.GetRotation(),.005)) return false;
        if(O->Response==EImpact::Slide || O->Response==EImpact::Roll)
        {
            if(Travel<4. || FVector::Dist2D(Current.TransformPosition(O->LocalCentre),O->Base)>1.) return false;
        }
        for(int I=0;I<180;++I) Step(1.f/60.f,Floor);
        if(O->Time!=0.f || !Batch->GetInstanceTransform(O->Instance,Current,true) || !Current.Equals(O->Rest,.02)) return false;
        UE_LOG(LogTemp,Display,TEXT("TOUR checked contact %s travel_cm=%.1f"),*Kind.ToString(),Travel);
    }
    return true;
}

bool FTrainingStations::Audit(const FTourFloor& Floor,const TCHAR* Venue) const
{
    int32 N=0;
    for(const auto& Item:Batches)
    {
        if(!Item.Value.IsValid() || Item.Value->GetInstanceCount()<1) return false;
        N+=Item.Value->GetInstanceCount();
    }
    int32 Checked=0;
    for(int I=0;I<NumStations;++I)
    {
        double H;
        if(!Placed[I] || Blocks(Entries[I],40.,false) || !Floor.Height(Entries[I],H,2)) return false;
    }
    for(const auto& O:Obstacles)
    {
        if(O.Roof)
        {
            if(Blocks(O.Base-FVector(0,0,25),12.,true) || !Blocks(O.Base,12.,true)) return false;
        }
        else if(!O.Flat && !Blocks(O.Base,34.,false)) return false;
        ++Checked;
    }
    UE_LOG(LogTemp,Display,TEXT("TRAINING checked %s stations=%d instances=%d blockers=%d"),Venue,NumStations,N,Checked);
    return true;
}
#endif
