#include "WembleyRail.h"
#include "WembleyLife.h"
#include "WembleyFrame.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace WembleyService
{
    // Metres and seconds; the three-car body and its six platform-facing
    // door leaves are authored at the stop, facing west (-X).
    constexpr double Stop=-264.;
    constexpr double Reset=1646.;
    constexpr double Dwell=16.;
    constexpr double Lead=13.70;
    constexpr double Ramp=2.50;
    constexpr double Brake=22.50;
    constexpr double Cruise=20.80;
    constexpr double Slide=1.320;
    constexpr double Approach=(Reset-Stop)/Cruise+Brake*.5;
    constexpr double Departure=(Reset+Stop)/Cruise+Brake*.5;
    constexpr double Period=Approach+Dwell+Departure;

    static double Distance(double Seconds)
    {
        // Integrate the trapezoidal acceleration analytically. Acceleration
        // and velocity both reach zero at the start of the platform dwell.
        if(Seconds>=Brake)return Cruise*(Seconds-Brake*.5);
        auto Cube=[](double A){return A>0.?A*A*A:0.;};
        return (Cube(Seconds)-Cube(Seconds-Ramp)-Cube(Seconds-Brake+Ramp))*
            (Cruise/(6.*Ramp*(Brake-Ramp)));
    }
    struct FFinish
    {
        TWeakObjectPtr<UMaterialInstanceDynamic> Material;
        FLinearColor Tint;
        float Glow;
        int32 Window;
    };
    static USpotLightComponent* Light(AWembleyLife& Site,USceneComponent* Parent,FVector P,FRotator R,bool IsHead)
    {
        auto* L=NewObject<USpotLightComponent>(&Site,NAME_None,RF_Transient);
        L->SetupAttachment(Parent);
        L->SetMobility(EComponentMobility::Movable);
        L->SetRelativeLocationAndRotation(P*100.,R);
        L->SetIntensityUnits(ELightUnits::Candelas);
        L->SetLightColor(IsHead?FLinearColor(.91f,.951f,1.f):FLinearColor(1.f,.81f,.61f));
        L->SetInnerConeAngle(IsHead?8.f:43.f);
        L->SetOuterConeAngle(IsHead?19.f:72.f);
        L->SetAttenuationRadius(IsHead?3400.f:890.f);
        L->SetSourceRadius(IsHead?10.f:35.f);
        L->SetSourceLength(IsHead?12.f:68.f);
        L->SetMaxDrawDistance(IsHead?17300.f:9400.f);
        L->SetMaxDistanceFadeRange(IsHead?4400.f:2200.f);
        L->SetCastShadows(false);
        L->SetIndirectLightingIntensity(0.f);
        L->SetAffectTranslucentLighting(false);
        L->SetIntensity(0.f);
        L->RegisterComponent();
        return L;
    }
}

struct FWembleyRailState
{
    TWeakObjectPtr<UStaticMeshComponent> Body,Doors;
    TArray<WembleyService::FFinish> Finishes;
    TArray<TWeakObjectPtr<USpotLightComponent>> Headlamps,Canopy;
    FLinearColor Season=FLinearColor(-1,-1,-1),Weather=FLinearColor(-1,-1,-1);
    float Light=-1.f;
    int32 Slot=-1,Phase=-1;
};

void FWembleyRail::Init(AWembleyLife& Site,const FWembleyFrame& Frame)
{
    using namespace WembleyService;
    if(State || Frame.bPark || !Site.bStreetLife || !Site.LibraryMeshes.Contains(TEXT("RY_Shuttle")))return;
    auto Session=MakeShared<FWembleyRailState>();
    auto& S=*Session;
    auto Load=[&](const TCHAR* Key,USceneComponent* Parent)->UStaticMeshComponent*
    {
        auto* Mesh=Site.Mesh(Key);
        if(!Mesh)return nullptr;
        auto* C=NewObject<UStaticMeshComponent>(&Site,NAME_None,RF_Transient);
        C->SetupAttachment(Parent);
        C->SetMobility(EComponentMobility::Movable);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetGenerateOverlapEvents(false);
        C->SetCanEverAffectNavigation(false);
        C->bAffectDistanceFieldLighting=false;
        C->SetCastShadow(true);
        C->SetVisibility(false);
        C->SetStaticMesh(Mesh);
        const auto& Slots=Mesh->GetStaticMaterials();
        for(int32 I=0;I<Slots.Num();++I)
        {
            auto* Master=Site.Material(FString::Printf(TEXT("Rail_%s_%d"),Key,I));
            if(!Master)return nullptr;
            auto* M=C->CreateDynamicMaterialInstance(I,Master);
            if(!M)return nullptr;
            const FString Label=Master->GetName();
            const int32 Window=Label.Contains(TEXT("RY_SaloonA"))?1:Label.Contains(TEXT("RY_SaloonB"))?2:0;
            S.Finishes.Add(FFinish{M,M->K2_GetVectorParameterValue(TEXT("Tint")),
                                  M->K2_GetScalarParameterValue(TEXT("Glow")),Window});
        }
        C->RegisterComponent();
        return C;
    };
    auto* Body=Load(TEXT("RY_Shuttle"),Site.GetRootComponent());
    if(!Body)return;
    auto* Doors=Load(TEXT("RY_Doors"),Body);
    if(!Doors){Body->DestroyComponent();return;}
    S.Body=Body;
    S.Doors=Doors;
    for(int32 Side:{-1,1})
    {
        S.Headlamps.Add(Light(Site,Body,{-296.94,205.70+Side*.806,1.424},FRotator(-7.8,180.,0.),true));
        for(double X:{-298.,-280.,-262.,-244.,-226.})
            S.Canopy.Add(Light(Site,Site.GetRootComponent(),{X,203.+Side*6.684,3.855},FRotator(-90.,0.,0.),false));
    }
    State=Session;
    UE_LOG(LogTemp,Display,TEXT("WEM RAIL ready cars=3 doors=6 materials=%d period=%.4f"),S.Finishes.Num(),Period);
    Update(Frame);
}

void FWembleyRail::Update(const FWembleyFrame& Frame)
{
    using namespace WembleyService;
    if(!State)return;
    auto& S=*State;
    auto* Body=S.Body.Get();
    auto* Doors=S.Doors.Get();
    if(!Body || !Doors)return;
    const double T=FMath::Fmod(Frame.Time+Approach-Lead,Period)-Approach;
    const double Shift=T<0.?Distance(-T):T>Dwell?-Distance(T-Dwell):0.;
    const double Centre=Stop+Shift;
    const double Open=FMath::SmoothStep(1.5,3.3,T)*(1.-FMath::SmoothStep(12.3,14.3,T));
    // The two ends join deep inside the closed 189 m sleeves. Hide the entire
    // service before changing cells, including its projected headlamp pools.
    const double Depth=FMath::Abs(Centre);
    const bool InService=Depth<1636.;
    const float Sky=float(1.-FMath::SmoothStep(1564.,1626.,Depth));
    if(!InService && Body->IsVisible())Body->SetVisibility(false,true);
    Body->SetRelativeLocation({Shift*100.,0.,0.},false,nullptr,
        InService?ETeleportType::None:ETeleportType::TeleportPhysics);
    Doors->SetRelativeLocation({Open*Slide*100.,0.,0.});
    if(InService && !Body->IsVisible())Body->SetVisibility(true,true);
    const int32 Phase=!InService?4:T<0.?0:T>Dwell?3:Open>0.?2:1;
    if(S.Phase!=Phase)
    {
        S.Phase=Phase;
        UE_LOG(LogTemp,Display,TEXT("WEM RAIL phase=%d time=%.4f centre=%.4f door=%.4f"),Phase,Frame.Time,Centre,Open);
    }
    const FLinearColor Season(Frame.Night,Frame.Wet*Sky,Frame.Snow*Sky);
    const FLinearColor Weather(Frame.Wind,Frame.Clouds,Frame.Rain*Sky);
    if(Season.Equals(S.Season) && Weather.Equals(S.Weather) && S.Light==Sky && S.Slot==Frame.Period)return;
    S.Season=Season; S.Weather=Weather; S.Light=Sky; S.Slot=Frame.Period;
    const float Lamps=FMath::Clamp(Frame.Night+.28f*Frame.Rain+.19f*Frame.Snow+.09f*Frame.Clouds,0.f,1.f);
    for(const FFinish& Surface:S.Finishes)
    {
        auto* M=Surface.Material.Get();
        if(!M)continue;
        FLinearColor Tint=Surface.Tint;
        float Glow=Surface.Glow;
        if(Surface.Window)
        {
            const FLinearColor Lit=Surface.Window==1?FLinearColor(.375f,.343f,.276f):FLinearColor(.275f,.339f,.379f);
            Tint+=(Lit-Tint)*Lamps;
            Glow+=Lamps*(Surface.Window==1?.79f:.49f);
        }
        Tint*=Sky;
        Tint.A=1.f;
        M->SetVectorParameterValue(TEXT("Tint"),Tint);
        M->SetScalarParameterValue(TEXT("Glow"),Glow*Sky);
        M->SetScalarParameterValue(TEXT("Period"),float(Frame.Period));
        M->SetVectorParameterValue(TEXT("Season"),Season);
        M->SetVectorParameterValue(TEXT("Weather"),Weather);
    }
    for(const auto& Ref:S.Headlamps)if(auto* L=Ref.Get())L->SetIntensity(Sky*(12.f+424.f*Lamps));
    for(const auto& Ref:S.Canopy)if(auto* L=Ref.Get())L->SetIntensity(1.7f+36.f*Lamps);
}
