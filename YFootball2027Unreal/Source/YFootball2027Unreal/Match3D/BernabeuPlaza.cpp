#include "Match3D/BernabeuClimate.h"
#include "Match3D/BernabeuShow.h"
#include "Match3D/FootballMatchManager.h"
#include "Match3D/MatchdayAtmosphere.h"
#include "Match3D/BernabeuRoutes.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProfilingDebugging/CsvProfiler.h"

void ABernabeuClimate::AddLights()
{
    auto Post=[this](double X,double Y,double Z,double Offset,float Power,float Cone,FLinearColor Hue)
    {
        auto* Bulb=NewObject<USpotLightComponent>(this);
        const FVector At(X*100.,Y*100.,Z*100.);
        Bulb->SetMobility(EComponentMobility::Movable);
        Bulb->SetWorldLocationAndRotation(At,FVector(0,Offset,-Z).Rotation());
        Bulb->SetIntensityUnits(ELightUnits::Candelas);
        Bulb->SetIntensity(0);
        Bulb->SetLightColor(Hue);
        Bulb->SetInnerConeAngle(Cone*.46f);Bulb->SetOuterConeAngle(Cone);
        Bulb->SetSourceRadius(14.f); Bulb->SetSourceLength(54.f);
        Bulb->SetAttenuationRadius(Z*230.);
        Bulb->SetCastShadows(false);
        Bulb->RegisterComponent();
        Posts.Add({Bulb,Power});
    };
    if(bCampus)
    {
        for(int Side:{-1,1})
        {
            for(int J=0;J<7;++J) Post(Side*(9.423+6.49*J),1247.98,4.78,-2.,56,59,{1,.738,.456});
            for(double U:{162.,261.,167.})
                for(int End:{-1,1})
                    for(int J:{-1,1})
                        Post(Side*U+J*11.767,2400.-(U==167.?1032.:1382.)-End*((U==167.?9.:U==261.?13.5:10.)+7.602),
                            4.81,1.62,78,62,{1,.773,.524});
        }
        // Warm overhead pools on the lettering and the two cycle stands.
        Post(7.,1237.94,3.83,1.52,39,47,{1,.758,.449});
        for(int Side:{-1,1}) Post(38.47*Side,1247.98,4.78,-2.47,61,54,{.915,.891,.823});
        for(int I=0;I<4;++I) Post(-6.+4.*I,1236.55,3.47,1.2,64,52,{1,.845,.661});
        return;
    }
    Post(-19.56,170.78,2.705,0.,43.,54.,{.72,.874,1.});
    Post(-21.91,170.78,2.73,0.,24.,47.,{.68,.798,1.});
    for(int Side:{-1,1})
    {
        for(int I=0;I<5;++I) Post(Side*(21+9*I),106.26,4.66,2.25,124,64,{1,.806,.565});
        for(int I=0;I<7;++I) Post(Side*(9+11*I),I<6?118.3:111.3,7.95,2.1,192,58,{1,.715,.455});
        for(int I=0;I<18;++I)
        {
            const double X=-152+18*I;
            if(FMath::Abs(X-30)<6) continue;
            Post(X,190.55-.0067*X+Side*3.308,10.46,3.35*Side,346,59,{1,.81,.62});
        }
        Post(87*Side,117.6,2.96,1.09,37,61,{1,.71,.394});
        Post(27.+2.65*Side,171.36,2.48,.1,34,64,{.796,.921,1});
    }
}
void ABernabeuClimate::SetupCrowd()
{
#if WITH_EDITOR
    // Moving passers-by never become permanent obstructions in a floor bake.
    if(FParse::Param(FCommandLine::Get(),TEXT("TourBake"))) return;
#endif
    if(Pedestrians.Num()!=6 || !Wardrobe) return;
    Clothes=UMaterialInstanceDynamic::Create(Wardrobe,this);
    TrackSurface(Clothes,Wardrobe);
    for(int32 I=0;I<Pedestrians.Num();++I)
    {
        auto* C=NewObject<UInstancedStaticMeshComponent>(this);
        C->SetMobility(EComponentMobility::Movable);
        C->SetStaticMesh(Pedestrians[I]);
        C->SetMaterial(0,Clothes);
#if WITH_EDITOR
        // Both paths retain the complete source mesh. The test switch affects
        // only this instance set, never the shared venue or engine defaults.
        if(FParse::Param(FCommandLine::Get(),TEXT("Bern54FullMesh"))) C->SetForceDisableNanite(true);
#endif
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetCanEverAffectNavigation(false);
        C->SetNumCustomDataFloats(4);
        C->SetBoundsScale(1.1f);
        C->InstancingRandomSeed=36719+I*227;
        C->SetCastShadow(true);
        C->RegisterComponent();
        UE_LOG(LogTemp,Display,TEXT("MADRID54 walker %d clustered=%d source=%d"),I,
               C->HasValidNaniteData(),C->IsForceDisableNanite());
        auto& Batch=Crowd.AddDefaulted_GetRef();
        Batch.Mesh=C;
        Batch.Transforms.Reserve(bCampus?48:136);
        Batch.Data.Reserve(bCampus?192:544);
    }
}

void ABernabeuClimate::MoveCrowd(float Dt)
{
    if(Crowd.Num()!=6) return;
    CSV_SCOPED_TIMING_STAT_EXCLUSIVE(MadridPeople);
    WalkTime+=Dt;
    const FVector Mix=Sky->ExteriorMix();
    const double Cadence=.84+.16*Current.People+.116*Mix.Y-.18*Mix.Z;
    Metres+=Dt*Cadence;
    auto* PC=GetWorld()->GetFirstPlayerController();
    if(!PC || !PC->PlayerCameraManager) return;
    const FVector Eye=PC->PlayerCameraManager->GetCameraLocation();
    // The low, enclosed match camera cannot see the approach roads. Clocks
    // advance continuously. Re-entering the street needs one batch per style.
    const bool Outside=(bCampus || Eye.Z>5200 || FMath::Abs(Eye.X)>9200 || FMath::Abs(Eye.Y)>8200);
    if(!Outside)
    {
        if(bStreetDrawn) for(auto& Batch:Crowd) Batch.Mesh->SetVisibility(false);
        bStreetDrawn=false;
        return;
    }
    for(auto& Batch:Crowd){Batch.Transforms.Reset();Batch.Data.Reset();}
    VisibleWalkers=0;VisibleParasols=0;
    auto Hash=MadridRoad::Random01;
    // Distance, not wall time, moves each foot through the step cycle.
    auto Person=[&](int32 Id,double X,double Y,double Z,double Radians,double Distance,double Speed,bool Shelter=false)
    {
        const double H=Hash(Id+771);
        int32 Style=int(Hash(Id+123)*5.995);
        if(Shelter) Style|=1;
        const float Size=.899+.174*H;
        const float Width=Size*(.91+.183*Hash(Id+4184));
        const double Yaw=Radians-UE_HALF_PI;
        auto& Batch=Crowd[Style];
        Batch.Transforms.Emplace(FRotator(0.,FMath::RadiansToDegrees(Yaw),0.),
            FVector(X*100.,Y*100.,Z*100.),FVector(Width,Size,Size));
        const double Stride=1.334*Size;
        // UV-independent grip flag in the integer part of the phase channel.
        Batch.Data.Add(float(FMath::Frac(Distance/Stride+H*3.2))+(Style%2==0?2.f:0.f));
        Batch.Data.Add(float(MadridRoad::Ramp(FMath::Abs(Speed)/.912)));
        Batch.Data.Add(float(Yaw));
        Batch.Data.Add(Size);
        ++VisibleWalkers;
        if(Style%2==0 && Mix.Y>.48) ++VisibleParasols;
    };
    // Arc-length parameterised loops with tangent-continuous turns. Group
    // offsets are bounded so that walkers keep their order around both bends.
    auto Route=[&](int Id,int Count,double CX,double CY,double Z,double Half,double Radius,double Rate,bool Shelter=false)
    {
        const double Elapsed=Metres*FMath::Abs(Rate);
        for(int J=0;J<Count;++J)
        {
            const auto P=MadridRoad::PlazaWalk(Id,Count,J,Elapsed,2.*Half,Radius,Rate);
            // Keep adjacent companions under the same canopy. Alternating
            // slots leave room for the open ribs around the hairpins.
            const bool Share=Radius<.91 || (J&1) || (Radius<1.29 && J%6==2);
            Person(Id+J,CX+P.X,CY+P.Y,Z,P.Yaw,P.Distance,P.Speed*Cadence,Shelter || Share);
        }
    };
    if(bCampus)
    {
        Route(2100,42,0,1244.59,-.033,30.3,1.06,1.29);
        Route(2200,26,0,1237.51,-.035,26.41,.603,-1.079,true);
        for(int I=0;I<6;++I)
        {
            const int Side=I>2?1:-1;
            const double C=I%3==0?162.:I%3==1?261.:167.;
            Route(2400+I*36,16,Side*C,2400.-(C==167.?1032.:1382.)+(C==261.?13.5:C==167.?9.:10.)+3.012,.013,
                C==261.?28.:23.72,.774,(I%2?-1.:1.)*1.39,true);
        }
    }
    else
    {
        Route(10,114,0,110.783,-.208,68.12,1.207,1.32);
        Route(154,110,-1.24,122.318,-.235,69.74,1.953,-1.267);
        Route(304,86,-.21,122.307,-.235,68.34,.647,1.536,true);
        Route(405,68,0,153.15,-.626,59.421,2.893,1.203);
        float Clear[21]={};
        const bool Exit=Match.IsValid() && bLive && Match->GetSimWorld().Phase==YSim::EMatchPhase::FullTime;
        Leaving=FMath::FInterpConstantTo(Leaving,Exit?1.f:0.f,Dt,.088f);
        for(int s=0;s<2;++s)
        {
            const int Side=s?1:-1;
            for(int G=0;G<5;++G)
            {
                const double Door=Side*(21.+9.*G);
                const int Id=600+s*90+G*16;
                for(int J=0;J<8;++J)
                {
                    const auto P=MadridRoad::Gate(Id,J,WalkTime,Leaving);
                    Person(Id+J,Door+P.X,P.Y,-.18,P.Yaw,P.Distance,P.Speed,true);
                    const int Lane=2*(5*s+G)+(P.X>0.?1:0);
                    const double Gap=FMath::Abs(P.Y-106.35);
                    if(FMath::Abs(FMath::Abs(P.X)-1.59)<.58)
                        Clear[Lane]=FMath::Max(Clear[Lane],float(MadridRoad::Ramp((1.12-Gap)/.69)));
                }
            }
            for(int J=0;J<10;++J)
                Person(840+s*12+J,Side*(83.1+J*.82),119.17+.162*FMath::Sin(WalkTime+.93*J),-.237,-UE_HALF_PI+.15*FMath::Sin(double(J)),0.,0.,true);
        }
        for(int J=0;J<7 && !Readers.IsEmpty();++J)
        {
            const FLinearColor Open(Clear[3*J],Clear[3*J+1],Clear[3*J+2],1);
            if(GateOpenness[J]==Open) continue;
            GateOpenness[J]=Open;
            for(UMaterialInstanceDynamic* Reader:Readers) Reader->SetVectorParameterValue(GateKeys[J],Open);
        }
        for(int I=0;I<12;++I)
        {
            const auto P=MadridRoad::Zebra(I,WalkTime);
            const double Direction=P.Velocity!=0.?P.Velocity:(P.Y<190?1.:-1.);
            Person(924+I,P.X,P.Y,P.Y>178.85 && P.Y<202.16?(P.Y>188.48 && P.Y<192.34?-.298:-.284):-.309,
                   Direction>0.?UE_HALF_PI:-UE_HALF_PI,P.Y*(Direction>0.?1.:-1.),P.Velocity,true);
        }
        // Use the same road state for vehicle, leaves, steps and passengers.
        int32 RiderId=942, ExitId=1020;
        if(Show.IsValid()) for(const auto& Bus:Show->Cars)
        {
            if(!Bus.Bus()) continue;
            for(int J=0;J<12;++J)
            {
                const auto Guest=MadridRoad::Rider(Bus,J);
                Person(RiderId++,Guest.X,Guest.Y,Guest.Z,Guest.Yaw,Guest.Distance,Guest.Speed,true);
            }
            for(int J=0;J<2;++J)
            {
                const auto Walker=MadridRoad::Alight(Bus,J);
                Person(ExitId++,Walker.X,Walker.Y,Walker.Z,Walker.Yaw,Walker.Distance,Walker.Speed,true);
            }
        }
    }
    for(auto& Batch:Crowd)
    {
        auto* C=Batch.Mesh.Get();
        if(!C) continue;
        const int32 Count=Batch.Transforms.Num();
        if(C->GetInstanceCount()!=Count)
        {
            C->ClearInstances();
            C->AddInstances(Batch.Transforms,false,true,false);
        }
        else C->BatchUpdateInstancesTransforms(0,Batch.Transforms,true,false,!bStreetDrawn);
        if(Count)
        {
            // The ISM data manager tracks changed transforms and custom
            // values. Keep the proxy, its draw commands and its lighting.
            C->SetCustomData(0,Count-1,MakeArrayView(Batch.Data),false);
            C->MarkRenderInstancesDirty();
        }
        if(!bStreetDrawn) C->SetVisibility(true);
    }
    bStreetDrawn=true;
}
