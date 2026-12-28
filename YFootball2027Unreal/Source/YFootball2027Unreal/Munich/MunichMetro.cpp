#include "Munich/MunichMetro.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"

namespace MunichTransit
{
// Units m, s. Brake from a cruise section with symmetric acceleration and continuous speed.
// At each end of the local demonstration track the unit reverses away from the platform.
constexpr double A=1.021, Ramp=11., Cruise=5., Ride=2.*Ramp+Cruise, Wait=12., Stop=20.;
constexpr double Reach=A*Ramp*(Ramp+Cruise), Half=Wait+2.*Ride+Stop;
struct FTravel {double X,Vel,Slide,Throw;int32 Direction;};
FTravel Sample(double Clock)
{
    const double T=FMath::Fmod(Clock+2.*Half-8.,2.*Half);
    const double U=FMath::Fmod(T,Half);
    const int32 Start=T<Half?1:-1;
    if(U<Stop)
    {
        const double Phase=FMath::Min(U,Stop-U);
        return {0.,0.,FMath::SmoothStep(.85,2.52,Phase),FMath::SmoothStep(.41,.91,Phase),Start};
    }
    const double V=U-Stop;
    if(V>=Ride && V<Ride+Wait)return {Reach*Start,0.,0.,0.,V<Ride+Wait*.5?Start:-Start};
    const bool Back=V>=Ride+Wait;
    const double R=Back?2.*Ride+Wait-V:V;
    const double K=FMath::Min(R,Ride-R);
    const double Dist=K<Ramp?A*.5*K*K:A*Ramp*(K-Ramp*.5);
    const int32 Direction=Back?-Start:Start;
    return {Start*(R<Ride*.5?Dist:Reach-Dist),Direction*A*FMath::Min(Ramp,K),0.,0.,Direction};
}
FTransform Mount(double X,double Y,double Z, int32 Facing)
{
    return FTransform(FRotator(0.,Facing>0?0.:180.,0.),FVector(100.*X,-100.*Y,100.*Z));
}
}

void AMunichMetro::Cabin(int32 Direction)
{
    if(LastDirection==Direction)return;
    LastDirection=Direction;
    for(int32 I=0;I<2;++I)
    {
        const int32 Sign=I==0?Direction:-Direction;
        auto* C=Groups[2+I].Get();
        C->ClearInstances();
        C->AddInstance(MunichTransit::Mount(Sign*47.55,0,0,Sign));
    }
}

void AMunichMetro::Assemble()
{
    using namespace MunichTransit;
    Chassis=NewObject<USceneComponent>(this,NAME_None,RF_Transient);
    Chassis->SetMobility(EComponentMobility::Movable);
    Chassis->SetupAttachment(GetRootComponent());
    Chassis->RegisterComponent();
    for(int32 I=0;I<12;++I)
    {
        auto* C=NewObject<UInstancedStaticMeshComponent>(this,NAME_None,RF_Transient);
        C->SetupAttachment(Chassis); C->SetMobility(EComponentMobility::Movable);
        C->SetStaticMesh(Parts[I<6?I:I<8?I-2:6]);
        if(I==3 && Clothes.IsValidIndex(10)) C->SetMaterialByName(TEXT("MA_UHead"),Clothes[10]);
        C->SetCastShadow(I<8); C->SetVisibleInRayTracing(false);
        C->SetCanEverAffectNavigation(false); C->bAffectDistanceFieldLighting=false;
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        if(I>=8)
        {
            C->SetCullDistances(0,13700);
            for(FName Slot:C->GetMaterialSlotNames())
            {
                int32 K=9;
                if(Slot==TEXT("Top"))K=I-8==1?4:I-8;
                else if(Slot==TEXT("Skin"))K=6+I%3;
                else if(Slot==TEXT("Crimson"))K=0;
                else if(Slot==TEXT("Pearl"))K=2;
                else if(Slot==TEXT("Charcoal"))K=3;
                C->SetMaterialByName(Slot,Clothes[K]);
            }
        }
        C->RegisterComponent();
        Groups.Add(C);
    }
    constexpr double Centres[]={-47.55,-28.2,-9.4,9.4,28.2,47.55};
    for(int32 I=0;I<6;++I)
    {
        const int32 Sign=I==0?-1:1;
        const bool End=I==0 || I==5;
        const double X=Centres[I];
        Groups[End?0:1]->AddInstance(Mount(X,0,0,Sign));
        for(int32 Bay=-1;Bay<=1;++Bay)
        {
            const double Centre=X+Sign*(5.85*Bay-(End?.47:0.));
            // Negative local Y in Unreal is the station platform. Centre and rear doors stay locked on the far side.
            for(int32 Side=-1;Side<=1;Side+=2)
            for(int32 Leaf=-1;Leaf<=1;Leaf+=2)
            {
                const int32 Slot=4+(Side*Leaf>0?1:0)+(Side<0?2:0);
                Groups[Slot]->AddInstance(Mount(Centre+Leaf*.362,Side*1.385,1.019,Side));
            }
        }
        for(int32 K=-1;K<=1;++K)
        {
            auto* Light=NewObject<UPointLightComponent>(this,NAME_None,RF_Transient);
            Light->SetupAttachment(Chassis);Light->SetMobility(EComponentMobility::Movable);
            Light->SetRelativeLocation(FVector(100.*X+K*576.,0.,275.));
            Light->SetCastShadows(false);Light->SetAttenuationRadius(397.f);Light->SetSourceRadius(34.f);
            Light->SetLightColor(FLinearColor(1.f,.922f,.803f)); Light->SetIntensity(6.18f);
            Light->RegisterComponent();Tubes.Add(Light);
        }
    }
    Riders=0;
    for(const auto& Seat:PassengerSeats)
    {
        FTransform Transform(FRotator(0,Seat.W,0),FVector(Seat.X,Seat.Y,Seat.Z),FVector(.917,.949,.982));
        Groups[8+Riders%4]->AddInstance(Transform);
        ++Riders;
    }
    UE_LOG(LogTemp,Display,TEXT("Munich metro six units, %d passengers, %d paired doors"),Riders,Groups[4]->GetInstanceCount());
}
void AMunichMetro::ApplyFrame(const FMunichFrame& Frame)
{
    if(Parts.Num()!=7 || Clothes.Num()<10)return;
    if(!IsValid(Chassis))Assemble();
    const auto State=MunichTransit::Sample(Frame.Seconds);
    Speed=State.Vel; DoorFraction=State.Slide; PlatformOffset=State.X;
    Cabin(State.Direction);
    Chassis->SetRelativeLocation(FVector(100.*State.X,0,0));
    for(int32 J=0;J<2;++J)
        Groups[4+J]->SetRelativeLocation(FVector((J==0?-74.2:74.2)*State.Slide,-13.4*State.Throw,0.));
    const bool Near=!Frame.bHasEye || FVector::DistSquared(Frame.Eye,Chassis->GetComponentLocation())<FMath::Square(16900.);
    for(UPointLightComponent* Lamp:Tubes)if(Lamp->IsVisible()!=Near)Lamp->SetVisibility(Near);
}
