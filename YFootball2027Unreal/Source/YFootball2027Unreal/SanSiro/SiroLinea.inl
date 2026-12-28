// Optional ATM heritage consist. The local source pose is the San Siro Stadio M5 platform.
// Keep traffic, sky and scenery independent. No collision, navigation or global actor queries.
#include "SanSiro/rotaia.inl"
#include "Components/PointLightComponent.h"

struct FSiroLinea
{
    struct FNode
    {
        TWeakObjectPtr<AActor> Actor;
        FTransform Origin;
        int32 Leaf=-1,Axle=-1;
        bool bLeading=false,bTrailing=false;
    };
    struct FCar
    {
        TArray<FNode> Nodes;
        FTransform Preview=FTransform::Identity;
        bool bBody=false;
        TWeakObjectPtr<ACameraActor> Driver;
        TWeakObjectPtr<ACameraActor> Aisle;
    };
    SiroRail::FTrack Track;
    FCar Consists[3];
    double Clock=0.;
    bool bAudit=false;
    int32 NextCamera=0;
    int32 LastSample=-1;
    static FTransform World(const SiroRail::FPose& P)
    {
        const double Yaw=FMath::RadiansToDegrees(FMath::Atan2(P.DX,P.DY));
        return FTransform(FRotator(0.,Yaw,0.),FVector(100.*P.X,-100.*P.Y,-7.5));
    }
    void Bind(AActor& Part)
    {
        const int32 Consist=Part.ActorHasTag(TEXT("Treno2"))?2:Part.ActorHasTag(TEXT("Treno1"))?1:0;
        auto& C=Consists[Consist];
        auto& K=C.Nodes.AddDefaulted_GetRef();
        K.Actor=&Part;
        K.Origin=Part.GetActorTransform();
        if(Part.ActorHasTag(TEXT("TramBody"))){C.Preview=K.Origin;C.bBody=true;}
        K.bLeading=Part.ActorHasTag(TEXT("TramFront"));
        K.bTrailing=Part.ActorHasTag(TEXT("TramBack"));
        for(auto Tag:Part.Tags)
        {
            FString Key=Tag.ToString();
            if(Key.RemoveFromStart(TEXT("Portella_")))K.Leaf=FCString::Atoi(*Key);
            if(Key.RemoveFromStart(TEXT("Assale_")))K.Axle=FCString::Atoi(*Key);
        }
        if(Part.ActorHasTag(TEXT("CabinView"))) C.Driver=Cast<ACameraActor>(&Part);
        if(Part.ActorHasTag(TEXT("SeatView"))) C.Aisle=Cast<ACameraActor>(&Part);
    }
    void Setup()
    {
        for(auto& C:Consists)
        {
            if(!C.bBody || !C.Driver.IsValid() || !C.Aisle.IsValid())
            {
                UE_LOG(LogTemp,Error,TEXT("SIRO incomplete transit kit"));
                C.Nodes.Reset();
                continue;
            }
            for(auto& K:C.Nodes) K.Origin=K.Origin.GetRelativeTransform(C.Preview);
        }
        bAudit=FParse::Param(FCommandLine::Get(),TEXT("SS54FlowAudit"));
#if WITH_EDITOR
        if(bAudit)
        {
            float Start=0;
            FParse::Value(FCommandLine::Get(),TEXT("SiroRailStart="),Start);
            if(FMath::IsFinite(Start))Clock=Start;
        }
#endif
        UE_LOG(LogTemp,Display,TEXT("SIRO LINEA total=%.3f period=%.3f pieces=%d,%d,%d start=%.3f"),
            Track.Length(),Track.Period(),Consists[0].Nodes.Num(),Consists[1].Nodes.Num(),Consists[2].Nodes.Num(),Clock);
    }
    static FTransform Hinge(const FNode& K,double Open)
    {
        static constexpr double Centre[]={-524.5,-41.,524.5};
        constexpr double Width=31.4;
        const double Sign=(K.Leaf%4<2)?1.:-1.;
        const double Angle=84.5*Open*Sign,Base=Sign<0?180.:0.;
        const double Swing=FMath::DegreesToRadians(Angle);
        const double Offset=FMath::Sin(Swing);
        const bool Inner=(K.Leaf%2)==1;
        const double Y=Centre[K.Leaf/4]-Sign*2.*Width-1.4*Offset;
        const double X=112.1+1.4*(1.-FMath::Cos(Swing));
        FTransform First(FRotator(0.,-Base-Angle,0.),FVector(X,-Y,0.));
        if(!Inner)return First;
        const FVector Knee=First.TransformPosition(FVector(0.,-Width,0.))+FVector(0.,-8.3*Offset,0.);
        return FTransform(FRotator(0.,-Base+Angle,0.),Knee);
    }
    ACameraActor* ChangeView()
    {
        auto& Coach=Consists[0];
        NextCamera=1-NextCamera;
        return NextCamera==1?Coach.Driver.Get():Coach.Aisle.Get();
    }
    template<class FMaterials>
    void Run(double Dt,const FMaterials& Rain)
    {
        Clock+=Dt;
        static const FName Paths[]={TEXT("CarroA"),TEXT("CarroB"),TEXT("CarroC")};
        for(int32 Index=0;Index<3;++Index)
        {
            const FCar& Car=Consists[Index];
            if(Car.Nodes.IsEmpty())continue;
            const double At=Clock+(double(Index)/3.)*Track.Period();
            const auto V=Track.AtTime(At);
            const double Trips=std::floor(At/Track.Period());
            const FTransform Coach=World(V.Body);
            for(const auto& K:Car.Nodes)
            {
                auto* Part=K.Actor.Get();
                if(!Part)continue;
                if(K.Axle>=0 && K.Axle<4)
                {
                    const auto& Bogie=K.Axle<2?V.Front:V.Rear;
                    const double AxleS=Bogie.S+(K.Axle%2==0?Bogie.H:-Bogie.H);
                    const auto XY=Track.AtDistance(AxleS);
                    const double Roll=-FMath::RadiansToDegrees((AxleS+Trips*Track.Length())/.343);
                    const double Yaw=FMath::RadiansToDegrees(FMath::Atan2(Bogie.DX,Bogie.DY));
                    Part->SetActorLocationAndRotation(FVector(XY.X*100.,-XY.Y*100.,26.8),FRotator(0.,Yaw,Roll));
                    continue;
                }
                const auto Result=K.bLeading?World(V.Front):K.bTrailing?World(V.Rear):
                    ((K.Leaf>=0 && K.Leaf<12?Hinge(K,V.Door):K.Origin)*Coach);
                Part->SetActorTransform(Result,false,nullptr,ETeleportType::None);
            }
            for(const auto& Mat:Rain)
                if(Mat) Mat->SetVectorParameterValue(Paths[Index],FLinearColor(float(V.Body.X),float(V.Body.Y),float(FMath::Atan2(V.Body.DX,V.Body.DY)),1.f));
            if(bAudit && Index==0 && int32(Clock*6.)!=LastSample)
            {
                LastSample=int32(Clock*6.);
                UE_LOG(LogTemp,Display,TEXT("SIRO TRAM t=%.3f s=%.3f x=%.4f y=%.4f speed=%.4f door=%.3f"),
                    Clock,V.S,V.Body.X,V.Body.Y,V.Speed,V.Door);
            }
        }
    }
};
