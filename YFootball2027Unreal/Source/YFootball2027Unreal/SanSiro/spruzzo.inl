// Include at file scope after the portable SiroFlow54 model. No spawning, collision,
// motion tied to a cut, texture atlas or camera-facing surfaces. Distances in metres.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace SiroSpray54
{
constexpr int MaxCars=6;
constexpr int Count=56; // 18 per rear tyre, 10 per front, includes entrained mist
constexpr double Gravity=9.81;
inline double Ease(double V){V=std::clamp(V,0.,1.);return V*V*(3.-2.*V);}
inline double Noise(std::uint32_t N)
{
    N^=N>>16; N*=0x7feb352du; N^=N>>15; N*=0x846ca68bu; N^=N>>16;
    return double(N>>8)*(1./16777216.);
}
struct FAir
{
    double Rain=0.,Snow=0.,Wet=0.,Dark=0.,Wind=0.;
    double Liquid()const
    {
        // Moisture from fog alone cannot sustain a fan of spray. After a shower the
        // asphalt retains a thin film while the splash intensity falls rapidly.
        return std::max(Rain,.41*Ease((Wet-.31)/.69))*(1.-.78*Snow);
    }
    double Water()const{return std::min(1.,Liquid()+.67*Snow);}
    double Lamp()const{return std::max({Dark,.41*Rain,.31*Snow});}
};
inline double LowBeam(double Night,double Rain,double Snow,double Film)
{
    const double Road=Ease(((Film<0.?Rain:Film)-.23)/.77);
    return 49.+34.*Road*(1.-.78*Snow)*(.76+.24*Night);
}

struct FPoint
{
    double X=0.,Y=0.,Z=0.;
};
struct FGlobule
{
    FPoint Point,Direction;
    double Ground=0.,Radius=0.,HalfLength=0.,Density=0.,Warmth=0.;
    bool Mist=false;
};
struct FPulse
{
    FPoint From,Velocity;
    double Floor=0.,AgeLimit=0.,Radius=0.,HalfLength=0.,Density=0.;
    double Born=-100.,LateralWind=0.,Phase=0.,Period=0.;
    bool Mist=false,Rear=false;
    void Reset(std::uint32_t Key)
    {
        Phase=Noise(Key+14u);
        Period=.559+.103*Noise(Key+17u);
        Born=-100.;Density=0.;
    }
    template<class FRoad,class FVehicle>
    void Seed(const FRoad& Road,const FVehicle& Car,const FAir& Air,int Slot,
              std::uint32_t Key,double Time,double Ago)
    {
        Born=Time-Ago;
        const double Speed=std::clamp(Car.Speed-Car.Accel*Ago,0.,11.5);
        const double Fast=Ease((Speed-1.14)/4.95),Load=Air.Water()*Fast;
        Density=0.;
        if(Load<.011 || Noise(Key+86u)>.30+.70*Load)return;
        Rear=Slot<36;
        const double Side=Slot%2 ? 1. : -1.;
        Mist=(Slot/2)%3==1;
        if(Mist && Fast<.13)return;
        // Each pulse samples its parent's tyre contact ONCE in the surveyed road
        // frame. Even during hard braking, emitted water keeps its own momentum.
        const double Distance=Car.S-.5*(Car.Speed+Speed)*Ago;
        const auto Base=Road.At(Distance);
        const double C=std::cos(Base.Angle),S=std::sin(Base.Angle);
        const double X=(Rear?-1.467:1.44)-.11-.115*Noise(Key+11u);
        const double Y=Side*(.798+.077*Noise(Key+2u));
        Floor=Base.Z;
        From={Base.X+C*X-S*Y,Base.Y+S*X+C*Y,Floor+.015+.016*Noise(Key+15u)};
        const double U=Noise(Key),T=Noise(Key+1u);
        // Slush is heavier and settles earlier than liquid spray.
        const double Rise=std::min(2.26,Speed*(.119+.214*U))*(Rear?1.:.69)*(1.-.28*Air.Snow);
        const double Across=Side*std::min(1.93,Speed*(.135+.154*T))*(1.-.17*Air.Snow);
        const double Forward=Speed*((Mist?.28:.02)+.19*Noise(Key+5u));
        Velocity={C*Forward-S*Across,S*Forward+C*Across,Rise};
        AgeLimit=(Rise+std::sqrt(Rise*Rise+2.*Gravity*(From.Z-Floor)))/Gravity;
        // A single diminishing rebound for larger drops. All other trajectories
        // end at the surveyed asphalt. The next emission follows after landing.
        LateralWind=Air.Wind*(Mist?1.72:.32);
        Radius=(Mist?.024+.041*T:.0043+.0082*T)*(1.+.13*Air.Snow);
        HalfLength=Mist?Radius*1.42:.019+.029*U;
        Density=(Mist?.162:.786)*(.55+.45*Noise(Key+35u))*std::sqrt(Load)*(1.+.12*Air.Snow);
    }
    bool Sample(double Time,double Fade,double Load,FGlobule& G) const
    {
        if(Density<=0.)return false;
        const double Age=Time-Born;
        if(Age<0. || Age>AgeLimit+.08)return false;
        double Z=From.Z-Floor+(Velocity.Z-.5*Gravity*Age)*Age;
        double VZ=Velocity.Z-Gravity*Age;
        double A=Density*Fade*Ease((Age+.012)/.049)*Ease(Load/.12);
        const double F=Age/AgeLimit;
        if(Mist)A*=1.-Ease((F-.32)/.56);
        const double Extra=std::max(0.,Age-AgeLimit);
        if(Extra>0.)
        {
            if(Mist)return false;
            const double Up=.158*(Gravity*AgeLimit-Velocity.Z);
            if(Extra>=2.*Up/Gravity)return false;
            Z=(Up-.5*Gravity*Extra)*Extra;
            VZ=Up-Gravity*Extra;
            A*=1.-Ease(Extra*Gravity/(2.*Up));
        }
        if(A<.009 || Z<.003)return false;
        const double T=Age-Extra*.70;
        G.Point={From.X+Velocity.X*T+.5*LateralWind*T*T,
                 From.Y+Velocity.Y*T+.073*LateralWind*T*T,Floor+Z};
        const double Scale=Extra>0.?.30:1.;
        G.Direction={Scale*(Velocity.X+LateralWind*T),Scale*(Velocity.Y+.146*LateralWind*T),VZ};
        G.Ground=Floor;
        const double Size=Mist?.61+.88*F:1.;
        // Every triangular facet lies above the road, not just the centre.
        G.Radius=std::min(Radius*Size,Z-.0015);
        G.HalfLength=std::min(HalfLength*Size,Z-.0015);
        G.Density=A;
        G.Mist=Mist;
        G.Warmth=Rear?(1.-Ease(F))*.57:0.;
        return true;
    }
};

struct FBank
{
    int Vehicle=-1;
    double LastMove=-100.;
    FPulse Drops[Count];
    void Assign(int Id)
    {
        Vehicle=Id;
        LastMove=-100.;
        for(int J=0;J<Count;++J)Drops[J].Reset(std::uint32_t(1+Id*Count+J)*65537u);
    }
    template<class FRoad,class FVehicle,class FView>
    void Sample(const FRoad& Road,const FVehicle& Car,double Time,const FAir& Air,double Fade,FView& View)
    {
        if(Car.Speed>1.14)LastMove=Time;
        const double Load=Air.Water();
        for(int J=0;J<Count;++J)
        {
            auto& Pulse=Drops[J];
            const double Cycle=Time/Pulse.Period+Pulse.Phase;
            const auto Turn=std::floor(Cycle);
            const double Ago=(Cycle-Turn)*Pulse.Period;
            if(std::abs(Time-Ago-Pulse.Born)>.0001)
            {
                const std::uint32_t Key=std::uint32_t(1+Vehicle*Count+J)*65537u+
                        std::uint32_t(std::int64_t(Turn))*15143u;
                Pulse.Seed(Road,Car,Air,J,Key,Time,Ago);
            }
            FGlobule Drop;
            if(Pulse.Sample(Time,Fade,Load,Drop))View.Add(Drop,Air);
        }
    }
};
struct FPool
{
    struct FNearby
    {
        int Road=0,Car=0,Id=-1;
        double D2=32.*32.;
    };
    FBank Banks[MaxCars];
    int Active=0;
    double Previous=-1.;
    int Find(int Id)const
    {
        for(int K=0;K<MaxCars;++K)if(Banks[K].Vehicle==Id)return K;
        return -1;
    }
    template<class FMobility,class FView>
    void Run(const FMobility& Model,const FPoint& Eye,const FAir& Air,FView& View,bool Inside)
    {
        const double Time=Model.Seconds;
        Active=0;
        FNearby Near[MaxCars+1];
        if(Time<Previous || Time-Previous>1.)
            for(auto& B:Banks)B.Vehicle=-1;
        Previous=Time;
        int Id=0;
        if(!Inside && Eye.Z<32. && Air.Water()>.008)
        {
            int I=0;
            for(const auto& R:Model.Roads)
            {
                int J=0;
                for(const auto& V:R.Cars)
                {
                    const int ThisId=Id++;
                    const int Car=J++;
                    if(V.Speed<=1.14)
                    {
                        const int K=Find(ThisId);
                        if(K<0 || Time-Banks[K].LastMove>.57)continue;
                    }
                    const auto P=R.At(V.S);
                    const double DX=P.X-Eye.X,DY=P.Y-Eye.Y,DZ=P.Z-Eye.Z;
                    const double D2=DX*DX+DY*DY+DZ*DZ;
                    if(D2>=Near[MaxCars].D2)continue;
                    int K=MaxCars;
                    while(K>0 && Near[K-1].D2>D2){Near[K]=Near[K-1];--K;}
                    Near[K]={I,Car,ThisId,D2};
                }
                ++I;
            }
        }
        for(auto& Bank:Banks)
        {
            if(Bank.Vehicle<0)continue;
            bool Kept=false;
            for(int K=0;K<MaxCars;++K)Kept|=Bank.Vehicle==Near[K].Id;
            if(!Kept)Bank.Vehicle=-1;
        }
        for(int K=0;K<MaxCars && Near[K].Id>=0;++K)
        {
            const auto& Hit=Near[K];
            int B=Find(Hit.Id);
            if(B<0)
            {
                B=Find(-1);
                Banks[B].Assign(Hit.Id);
            }
            const double D=std::sqrt(Hit.D2);
            const double Fade=Ease((32.-D)/11.)*Ease((std::sqrt(Near[MaxCars].D2)-D)/4.7);
            const auto& R=Model.Roads[Hit.Road];
            Banks[B].Sample(R,R.Cars[Hit.Car],Time,Air,Fade,View);
            ++Active;
        }
    }
};
} // namespace SiroSpray54

#ifndef SIRO_SPRAY_OFFLINE
namespace SiroSpray54
{
struct FBatch
{
    static constexpr int32 MaxPoints=MaxCars*Count*6;
    UProceduralMeshComponent* Batch=nullptr;
    TArray<FVector> Positions,Normals;
    TArray<FProcMeshTangent> Tangents;
    TArray<FColor> Colours;
    TArray<int32> Indices;
    FPool Pool;
    int32 Mist=0,LastTick=-1;
    bool Visible=false;
    double Beam=49.;
    void Bind(ASiroFlow& Host,UMaterialInterface* Material)
    {
        if(!Material)return; // Deliberately absent on legacy levels.
        Batch=NewObject<UProceduralMeshComponent>(&Host);
        Batch->SetupAttachment(Host.GetRootComponent());
        Batch->SetMobility(EComponentMobility::Movable);
        Batch->SetCanEverAffectNavigation(false);
        Batch->SetGenerateOverlapEvents(false);
        Batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Batch->SetCastShadow(false);
        Batch->SetVisibleInRayTracing(false);
        Batch->SetMaterial(0,Material);
        Batch->SetVisibility(false);
        Batch->RegisterComponent();
    }
    void Dot(const FVector& Point,const FVector& Normal,const FVector& Tangent,const FColor& Colour)
    {
        Positions.Add(Point);
        Normals.Add(Normal);
        Tangents.Emplace(Tangent,false);
        Colours.Add(Colour);
    }
    void Add(const FGlobule& G,const FAir& Air)
    {
        // Six vertices, eight triangles and real depth. The frame follows the
        // airborne velocity. It is never built from a camera-facing normal.
        const FVector P(100.*G.Point.X,-100.*G.Point.Y,100.*G.Point.Z);
        const FVector D=FVector(G.Direction.X,-G.Direction.Y,G.Direction.Z).GetSafeNormal();
        const FVector U=FVector::CrossProduct(FVector::UpVector,D).GetSafeNormal();
        const FVector V=FVector::CrossProduct(D,U);
        const double Size=G.Radius*100.;
        const FVector Tip=D*(G.HalfLength*100.);
        const double Lamp=Air.Lamp();
        const double Red=G.Warmth*Lamp*(.66+.34*Air.Dark);
        const double Bright=(1.-.71*Air.Dark)*(.94+.15*Air.Snow)*(G.Mist?.81:1.);
        auto Byte=[](double X){return uint8(std::clamp(X,0.,1.)*255.+.5);};
        const FColor Tint(Byte(.654*Bright+.54*Red),Byte(.754*Bright+.036*Red),
                          Byte(.881*Bright),Byte(G.Density));
        FColor Edge=Tint;
        Edge.A=uint8(double(Tint.A)*(G.Mist?.33:.68));
        Dot(P+Tip, D,U,Edge);
        Dot(P-Tip,-D,U,Edge);
        Dot(P+U*Size, U,D,Tint);
        Dot(P+V*Size, V,D,Tint);
        Dot(P-U*Size,-U,D,Tint);
        Dot(P-V*Size,-V,D,Tint);
        Mist+=G.Mist?1:0;
    }
    void Advance(const SiroFlow54::FMobility& Model,const FVector& Eye,float WetRoad,
                 float Rain,float Snow,float Night,bool Inside,bool Audit)
    {
        if(!Batch)return;
        const double Film=WetRoad<0.f?Rain:std::clamp(WetRoad,0.f,1.f);
        Beam=LowBeam(Night,Rain,Snow,Film);
        const FAir Air{Rain,Snow,Film,Night,Model.Wind};
        Mist=0;
        if(Pool.Active || (!Inside && Air.Water()>.008))
            Pool.Run(Model,{Eye.X*.01,-Eye.Y*.01,Eye.Z*.01},Air,*this,Inside);
        const int32 N=Positions.Num();
        if(Audit && LastTick!=int32(Model.Seconds*3.))
        {
            LastTick=int32(Model.Seconds*3.);
            UE_LOG(LogTemp,Display,TEXT("SS54 SPRAY t=%.3f cars=%d drops=%d mist=%d film=%.3f rain=%.3f snow=%.3f"),
                Model.Seconds,Pool.Active,N/6-Mist,Mist,Film,Rain,Snow);
        }
        if(Visible!=(N>0)){Visible=N>0;Batch->SetVisibility(Visible);}
        if(!N)return;
        check(N<=MaxPoints);
        // Constant section size. Collapse unused octahedra at a live vertex,
        // keeping culling bounds near the road, even far from world origin.
        const FVector First=Positions[0];
        while(Positions.Num()<MaxPoints)
            Dot(First,FVector::UpVector,FVector::ForwardVector,FColor(0,0,0,0));
        if(Indices.IsEmpty())
        {
            Indices.Reserve(MaxPoints*4);
            for(int32 K=0;K<MaxPoints;K+=6)
            {
                for(int32 Q=0;Q<4;++Q)
                {
                    const int32 A=K+Q+2, B=K+(Q+1)%4+2;
                    Indices.Append({K,B,A,K+1,A,B});
                }
            }
            Batch->CreateMeshSection(0,Positions,Indices,Normals,{},Colours,Tangents,false);
        }
        else Batch->UpdateMeshSection(0,Positions,Normals,{},Colours,Tangents);
        Positions.Reset();Normals.Reset();Tangents.Reset();Colours.Reset();
    }
};
} // namespace SiroSpray54
#endif
