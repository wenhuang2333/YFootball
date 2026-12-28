#include "Match3D/BernabeuShow.h"
#include "Match3D/MatchdayAtmosphere.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/Level.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Components/SpotLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProfilingDebugging/CsvProfiler.h"

void ABernabeuShow::InitRoad()
{
    if(Axles.Num()<2) return;
    for(AActor* Actor:GetLevel()->Actors)
    {
        auto* A=Cast<AStaticMeshActor>(Actor);
        if(!A) continue;
        auto* Component=A->GetStaticMeshComponent();
        if(A->ActorHasTag(TEXT("MadridSignal")))
        {
            for(FName Slot:{FName("BE_Go"),FName("BE_Wait"),FName("BE_Stop")})
            {
                const int32 I=Component->GetMaterialIndex(Slot);
                if(I>=0) Signals.Add(Component->CreateDynamicMaterialInstance(I));
            }
        }
        if(!A->ActorHasTag(TEXT("MadridDrive"))) continue;
        const bool Estate=A->ActorHasTag(TEXT("MadridEstate"));
        FCar& Car=Cars.AddDefaulted_GetRef();
        Car.Body=A;
        Car.Lane=A->ActorHasTag(TEXT("MadridNorth"))?1:4;
        for(int J=0;J<7;++J)
            if(A->ActorHasTag(FName(*FString::Printf(TEXT("Calzada%d"),J)))) Car.Lane=J;
        Car.X=A->GetActorLocation().X*.01;
        Car.Cruise=Car.Bus()?8.15:8.75+(Estate?0.:1.05)+.86*FMath::Sin(Car.X*.13)+.42*(Car.Lane%3-1);
        Car.Speed=Car.Cruise*.68;
        if(Car.Bus())
        {
            if(FMath::Abs(Car.X-MadridRoad::Board)<.1){Car.Speed=0.;Car.AtStop=0.;}
            Car.Served=Car.X>MadridRoad::Board+.1;
            const FName Leaves[]={TEXT("BE_Puerta"),TEXT("BE_Lona"),TEXT("BE_CristalIzq"),TEXT("BE_CristalDer")};
            for(int I=0;I<4;++I)
            {
                const int Slot=Component->GetMaterialIndex(Leaves[I]);
                if(Slot>=0) Car.Leaves[I]=Component->CreateDynamicMaterialInstance(Slot);
            }
        }
        const int32 Tail=Component->GetMaterialIndex(TEXT("BE_Stop"));
        if(Tail!=INDEX_NONE) Car.Tail=Component->CreateDynamicMaterialInstance(Tail);
        const int32 Marker=Component->GetMaterialIndex(TEXT("BE_Giro"));
        if(Marker!=INDEX_NONE) Car.Indicator=Component->CreateDynamicMaterialInstance(Marker);
        Car.Radius=Car.Bus()?.49:(Estate?.355:.332);
        for(int32 I=0;I<2;++I)
        {
            auto* Wheel=NewObject<UStaticMeshComponent>(A);
            Wheel->SetMobility(EComponentMobility::Movable);
            Wheel->SetCanEverAffectNavigation(false);
            Wheel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Wheel->SetStaticMesh(Axles[Car.Bus() && Axles.Num()>=3?2:Estate?1:0]);
            Wheel->SetupAttachment(A->GetRootComponent());
            Wheel->SetRelativeLocation(FVector(Car.Bus()?(I?325:-331):(I?144:-146.7),0,Car.Radius*100.));
            Wheel->SetCullDistance(Car.Bus()?0:27200);
            Wheel->RegisterComponent();
            Car.Wheels[I]=Wheel;
        }
        auto* Head=NewObject<USpotLightComponent>(A);
        Head->SetupAttachment(A->GetRootComponent());
        Head->SetMobility(EComponentMobility::Movable);
        Head->SetRelativeLocationAndRotation(FVector(Car.Bus()?613:242,0,Car.Bus()?69:67),FRotator(-7,0,0));
        Head->SetIntensityUnits(ELightUnits::Candelas);
        Head->SetIntensity(0); Head->SetSourceLength(129);
        Head->SetLightColor(Estate?FLinearColor(1,.871,.661):FLinearColor(.822,.899,1));
        Head->SetAttenuationRadius(1760);
        Head->SetOuterConeAngle(26); Head->SetInnerConeAngle(11);
        Head->SetCastShadows(false);
        Head->RegisterComponent();
        Car.Beam=Head;
    }
    if(SprayMesh && SprayFinish)
    {
        Spray=NewObject<UInstancedStaticMeshComponent>(this);
        Spray->SetMobility(EComponentMobility::Movable);
        Spray->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Spray->SetStaticMesh(SprayMesh);
        SprayMID=UMaterialInstanceDynamic::Create(SprayFinish,this);
        Spray->SetMaterial(0,SprayMID);
        Spray->SetCastShadow(false);
        Spray->SetCanEverAffectNavigation(false);
        Spray->SetCullDistances(0,12400);
        Spray->SetVisibility(false);
        Spray->RegisterComponent();
        Plumes.Reserve(Cars.Num()*2);
    }
    bRoadLinked=MadridRoad::Link(Cars,Cars.Num());
    UE_LOG(LogTemp,Display,TEXT("Madrid traffic cars=%d axles=%d linked=%d"),Cars.Num(),2*Cars.Num(),bRoadLinked);
#if WITH_EDITOR
    TSet<UMaterialInstanceDynamic*> Lamps,Panels;
    for(const auto& Car:Cars)
    {
        if(Car.Tail.IsValid()) Lamps.Add(Car.Tail.Get());
        if(Car.Bus()) for(const auto& Panel:Car.Leaves) if(Panel.IsValid()) Panels.Add(Panel.Get());
    }
    UE_LOG(LogTemp,Display,TEXT("MADRID54 independent lamps=%d panels=%d signals=%d"),Lamps.Num(),Panels.Num(),Signals.Num());
#endif
}
void ABernabeuShow::Drive(float Dt)
{
    CSV_SCOPED_TIMING_STAT_EXCLUSIVE(MadridTraffic);
    auto* PC=GetWorld()->GetFirstPlayerController();
    if(!bRoadLinked || Cars.IsEmpty() || !PC || !PC->PlayerCameraManager) return;
    const FVector Eye=PC->PlayerCameraManager->GetCameraLocation();
    const bool Outside=Eye.Z>5200 || FMath::Abs(Eye.X)>9200 || FMath::Abs(Eye.Y)>8200;
    const auto Mix=Atmosphere.IsValid()?Atmosphere->ExteriorMix():FVector::ZeroVector;
    const double Wet=FMath::Min(1.,Mix.Y*.82+Mix.Z);
    const float Dark=Climate.IsValid()?Climate->Evening():0.f;
    const float Pace=Climate.IsValid()?Climate->TrafficRate():1.f;
    MadridRoad::Advance(Cars,RoadTime,Dt,Wet,Pace);
    const double Phase=MadridRoad::Phase(RoadTime);
    const int32 Signal=MadridRoad::Signal(Phase);
    const bool Crossing=Phase>=21.36 && Phase<39.68;
    const int State=Signal+3*int(Crossing);
    if(State!=LastSignal)
    {
        LastSignal=State;
        for(int I=0;I<Signals.Num();++I)
            if(Signals[I])
            {
                Signals[I]->SetScalarParameterValue(TEXT("Power"),I==Signal?6.f:.022f);
                Signals[I]->SetScalarParameterValue(TEXT("Walk"),I==(Crossing?0:2)?5.1f:.012f);
            }
    }
    if(Outside!=bOutside && Atmosphere.IsValid()) Atmosphere->SetExteriorView(Outside);
    if(!Outside)
    {
        if(bOutside)
        {
            for(auto& C:Cars) if(C.Beam.IsValid())
            {
                C.BeamPower=0;
                C.Beam->SetIntensity(0);
            }
            if(Spray) Spray->SetVisibility(false);
        }
        bOutside=false;
        return;
    }
    const bool Mist=Spray && Mix.Y>.045;
    bool PlumeMoved=!bOutside || (Mist && !Spray->IsVisible());
    if(Mist)
    {
        Plumes.Reset();
        if(float(Mix.Y)!=LastSprayRain)
        {
            LastSprayRain=float(Mix.Y);
            SprayMID->SetScalarParameterValue(TEXT("Rain"),LastSprayRain);
        }
        if(Dark!=LastSprayDark)
        {
            LastSprayDark=Dark;
            SprayMID->SetScalarParameterValue(TEXT("Night"),Dark);
        }
    }
    Transit=-1;
    const float Glow=FMath::Max(float(Wet)*.484f,Dark*Dark);
    for(auto& C:Cars)
    {
        auto* Body=C.Body.Get();
        if(!Body) continue;
        const auto Lane=MadridRoad::At(C.X,C.Lane);
        const FVector Pos(C.X*100.,Lane.Y*100.,-38.);
        const double D2=FVector::DistSquared(Eye,Pos);
        if(C.Bus() && C.AtStop>=0.) Transit=C.AtStop;
        if(C.Beam.IsValid())
        {
            const float Atten=1.f-FMath::SmoothStep(8700.,14300.,FMath::Sqrt(D2));
            const float Power=(C.Bus()?198.f:128.f)*Glow*Atten;
            if(Power!=C.BeamPower)
            {
                C.Beam->SetIntensity(Power);
                C.BeamPower=Power;
            }
        }
        const float Level=FMath::Lerp(.32f+.95f*Glow,6.35f,float(C.Brake));
        if(C.Indicator.IsValid())
        {
            const float Warning=(C.Accel<-3.48 && FMath::Fmod(RoadTime,.386)<.193)?4.8f:.021f;
            if(Warning!=C.SignalPower)
            {
                C.SignalPower=Warning;
                C.Indicator->SetScalarParameterValue(TEXT("Power"),Warning);
            }
        }
        if(C.Tail.IsValid() && C.BrakeLevel!=Level)
        {
            C.BrakeLevel=Level;
            C.Tail->SetScalarParameterValue(TEXT("Power"),Level);
        }
        if(C.Bus() && C.Doors()!=C.Slide)
        {
            C.Slide=C.Doors();
            for(auto& M:C.Leaves) if(M.IsValid()) M->SetScalarParameterValue(TEXT("Slide"),C.Slide);
        }
        const FRotator Aim(0,FMath::RadiansToDegrees(Lane.Angle)+(C.Direction()<0?180.:0.),0);
        if(C.Advance>0 || !bOutside || FMath::Abs(Body->GetActorLocation().X-Pos.X)>.004)
        {
            bool Wrap=FMath::Abs(Body->GetActorLocation().X-Pos.X)>36000.;
            Body->SetActorLocationAndRotation(Pos,Aim,false,nullptr,Wrap || !bOutside?ETeleportType::TeleportPhysics:ETeleportType::None);
            PlumeMoved=true;
            const double Roll=-FMath::RadiansToDegrees(FMath::Fmod(C.Dist/C.Radius,2.*UE_DOUBLE_PI));
            for(int J=0;J<2;++J)
            {
                auto* W=C.Wheels[J].Get();
                if(!W) continue;
                W->SetRelativeRotation(FRotator(Roll,J?FMath::RadiansToDegrees(C.Turning):0.,0.));
            }
        }
        if(Mist)
        {
            for(int S:{-1,1})
            {
                const float V=FMath::Clamp(C.Speed*.107,.0001,1.);
                const FVector P=Pos+Aim.RotateVector(FVector(C.Bus()?-488:-231,S*(C.Bus()?117:89),8.+15.*V));
                Plumes.Emplace(FRotator(-13,Aim.Yaw-S*4,81),P,FVector(1.87*V,.55*V,1.));
            }
        }
    }
    if(Mist)
    {
        if(Spray->GetInstanceCount()!=Plumes.Num())
        {
            Spray->ClearInstances();
            Spray->AddInstances(Plumes,false,true,false);
        }
        else if(PlumeMoved)
        {
            Spray->BatchUpdateInstancesTransforms(0,Plumes,true,false,false);
            Spray->MarkRenderInstancesDirty();
        }
    }
    if(Spray && Spray->IsVisible()!=Mist) Spray->SetVisibility(Mist);
    bOutside=true;
#if WITH_EDITOR
    static const bool Inspect=bReview || FParse::Param(FCommandLine::Get(),TEXT("Bern54Review=")) ||
        FCString::Strstr(FCommandLine::Get(),TEXT("Bern54Review="))!=nullptr;
    if(Inspect && int(RoadTime*2)!=int((RoadTime-Dt)*2))
    {
        int32 Stop=0;
        double Gap=720.;
        for(const auto& C:Cars)
        {
            if(C.Speed<.5) ++Stop;
            Gap=FMath::Min(Gap,C.Spacing(Cars[C.Leader])-C.Length());
        }
        UE_LOG(LogTemp,Display,TEXT("MADRID54 road clock=%.3f signal=%d waiting=%d bumper=%.3f bus=%.2f wet=%.2f"),
            RoadTime,Signal,Stop,Gap,Transit,Wet);
    }
#endif
}
