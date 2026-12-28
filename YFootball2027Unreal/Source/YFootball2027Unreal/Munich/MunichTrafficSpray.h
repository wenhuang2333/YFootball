#pragma once

#include "CoreMinimal.h"
#include "Materials/MaterialInterface.h"
#include "Munich/MunichEnvironment.h"
#include "ProceduralMeshComponent.h"

namespace MunichRoad
{
// A short analytic wake can be reconstructed when seeking, without a particle
// simulation or a per-car component. Distances in this file are centimetres.
struct FTyreSpray
{
    static constexpr int32 Limit=14;
    static constexpr int32 MaxPerCar=2*(5+3+6+4);
    static constexpr double RangeCm=5900.;
    static constexpr double HalfTrack=87.; // measured from tyre tread vertices
    struct FSource
    {
        int32 Route;
        uint32 Key;
        double At,Length,Speed,Radius,Scale,Range,Brake;
    };
    TArray<FSource> Sources;
    TArray<FVector> Positions;
    TArray<FVector2D> XY, ZOpacity, Axis, Aspect;
    TArray<FColor> Colours;
    int32 Cars=0, Clouds=0, Drops=0;

    void Begin()
    {
        Sources.Reset();
        Cars=Clouds=Drops=0;
    }

    void Consider(int32 Route,int32 Driver,double At,double Length,double Speed,
                  double Radius,double Scale,double Range,double Brake)
    {
        if(Range>=RangeCm || FMath::Abs(Speed)<=280.)return;
        const uint32 Key=uint32(Route)*65537u+uint32(Driver)*257u+8027u;
        Sources.Add(FSource{Route,Key,At,Length,Speed,Radius,Scale,Range,Brake});
    }

    static double Noise(uint32 Key)
    {
        Key^=Key>>16;Key*=0x7feb352du;
        Key^=Key>>15;Key*=0x846ca68bu;
        Key^=Key>>16;
        return (Key&0x00ffffffu)/16777216.;
    }

    // Eight corners bound a local ellipsoid. The material integrates through
    // this volume along the view ray. No camera-facing cards or floor mesh.
    void Particle(const FTransform& Root,const FVector& Centre,const FVector& Along,
                  double Radius,double Height,double Alpha,FColor Light,bool Drop)
    {
        if(Alpha<.002 || Radius<=0. || Height<=0.)return;
        const int32 Base=8*(Clouds+Drops);
        check(Base+8<=Positions.Num());
        const FVector Across(-Along.Y,Along.X,0.);
        const FVector Right=Across.GetSafeNormal();
        const FVector Up=FVector::CrossProduct(Along,Right);
        const FVector World=Root.TransformVectorNoScale(Along);
        const FVector2D Direction(World.X,World.Y);
        const FVector2D Shape(World.Z,(Drop?-1.:1.)*Radius/Height);
        const FVector A=Along*Radius;
        const FVector B=Right*(Drop?Height:Radius/2.34);
        const FVector H=Up*Height;
        for(int32 I=0;I<8;++I)
        {
            const double X=(I&1)?1.:-1.;
            const double Y=(I&2)?1.:-1.;
            const double Z=(I&4)?1.:-1.;
            const int32 J=Base+I;
            Positions[J]=Centre+X*A+Y*B+Z*H;
            XY[J]=FVector2D(X,Y);
            ZOpacity[J]=FVector2D(Z,Alpha);
            Axis[J]=Direction;
            Aspect[J]=Shape;
            Colours[J]=Light;
        }
        if(Drop)++Drops;else ++Clouds;
    }

    template<typename TSample>
    void Build(const FMunichFrame& Frame,const FTransform& Root,int32 Budget,
               double RearAxle,double FrontAxle,TSample&& Sample)
    {
        if(Sources.IsEmpty() || Budget<=0)return;
        const int32 Count=FMath::Min(Sources.Num(),FMath::Min(Budget,Limit));
        const int32 Size=Limit*MaxPerCar*8;
        if(Positions.Num()!=Size)
        {
            Positions.SetNumZeroed(Size);Colours.SetNumZeroed(Size);
            XY.SetNumZeroed(Size);ZOpacity.SetNumZeroed(Size);
            Axis.SetNumZeroed(Size);Aspect.SetNumZeroed(Size);
        }
        Sources.Sort([](const FSource& A,const FSource& B){return A.Range<B.Range;});
        const double Cutoff=Sources.Num()>Count?Sources[Count].Range:RangeCm;
        const bool Snow=Frame.Weather==EMunichWeather::Snow;
        const FVector Wind=Root.InverseTransformVectorNoScale(Frame.Wind);
        for(int32 C=0;C<Count;++C)
        {
            const FSource& Vehicle=Sources[C];
            const int32 Before=Clouds+Drops;
            const double Speed=FMath::Abs(Vehicle.Speed);
            const double Sign=Vehicle.Speed<0.?-1.:1.;
            const double Pressure=FMath::SmoothStep(275.,1680.,Speed);
            const double Flow=FMath::SmoothStep(280.,710.,Speed)*(.32+.68*Pressure);
            const double Amount=Flow*(1.-FMath::SmoothStep(3100.,RangeCm,Vehicle.Range))*
                (1.-FMath::SmoothStep(.83*Cutoff,Cutoff,Vehicle.Range));
            const double Close=1.-FMath::SmoothStep(1650.,3640.,Vehicle.Range);
            if(Amount<.013)continue;
            for(int32 Wheel=0;Wheel<4;++Wheel)
            {
                const bool Front=Wheel>=2;
                const bool Leading=Front==(Sign>0.);
                const double Side=(Wheel&1)?1.:-1.;
                const double Hub=Vehicle.At+(Front?FrontAxle:RearAxle)*Vehicle.Scale;
                const double Weight=Leading?.54+.34*Vehicle.Brake:1.-.19*Vehicle.Brake;
                const uint32 Seed=Vehicle.Key+uint32(Wheel)*13577u;
                // Re-sample the actual lane behind each contact. Both traffic
                // directions follow the road tangent, including elevated ramps.
                const auto Deposit=[&](double Lag,double Lateral,double Lift,double Radius,
                                       double Height,double Alpha,uint32 Key,bool Drop,
                                       double Outward,double Vertical,double Slip)
                {
                    const double S=Hub-Sign*Lag;
                    if(S<1. || S>Vehicle.Length-1.)return;
                    const FVector A=Sample(Vehicle.Route,S-42.);
                    const FVector B=Sample(Vehicle.Route,S+42.);
                    const FVector Forward=Sign*(B-A).GetSafeNormal();
                    const FVector Right=FVector::CrossProduct(FVector::UpVector,Forward).GetSafeNormal();
                    const FVector Up=FVector::CrossProduct(Forward,Right);
                    const double Shift=FVector::DotProduct(Wind,Right)*Lag/FMath::Max(400.,Speed)*.146;
                    const double Offset=Side*(HalfTrack*Vehicle.Scale+Lateral)+Shift;
                    const FVector Point=Sample(Vehicle.Route,S)+Offset*Right+Lift*Up;
                    FVector Direction=Forward;
                    if(Drop)Direction=(Slip*Forward+Side*Outward*Right+Vertical*Up).GetSafeNormal();
                    const double NearLamp=1.-FMath::SmoothStep(118.,328.,Lag);
                    const double Red=!Front?NearLamp*(.29+.71*Vehicle.Brake):0.;
                    const FColor Light(uint8(Noise(Key)*255.),uint8(255.*Red),
                        uint8(255.*(Front?.32:.09)*NearLamp),255);
                    Particle(Root,Point,Direction,Radius,Height,Amount*Weight*Alpha,Light,Drop);
                };
                const double Contact=Vehicle.Radius*Vehicle.Scale*.79;
                const int32 PuffCount=Leading?3:5;
                const double Lifetime=Leading?(Snow?.228:.178):(Snow?.443:.344);
                const double Tick=Frame.Seconds*PuffCount/Lifetime+Noise(Seed);
                const int32 Step=FMath::FloorToInt32(Tick);
                for(int32 J=0;J<PuffCount;++J)
                {
                    const double T=(Tick-Step+J)/PuffCount;
                    const uint32 Key=Seed+uint32(Step-J)*48571u;
                    const double Age=T*Lifetime;
                    const double Lag=Contact+Age*Speed*(.617+.135*T);
                    const double Spread=FMath::Min(1.,Age*3.27);
                    const double Width=(16.+Spread*(32.+38.*Pressure))*(.88+.24*Noise(Key+1));
                    const double Height=(4.1+Spread*(7.4+15.6*Pressure))*(Snow?1.23:1.);
                    const double Rise=Height+3.7+Age*(6.+21.*Pressure)*Noise(Key+2);
                    const double Lateral=7.4+Age*(24.+44.*Noise(Key+3))+(Leading?4.:0.);
                    const double Fade=FMath::SmoothStep(0.,.094,T)*(1.-FMath::SmoothStep(.54,1.,T));
                    const double Opacity=Fade*(Snow?.292:.236)*(.79+.34*Noise(Key+4));
                    Deposit(Lag,Lateral,Rise,Width,Height,Opacity,Key,false,0.,0.,0.);
                }
                if(Close<=0.)continue;
                const int32 Pieces=Leading?4:6;
                for(int32 J=0;J<Pieces;++J)
                {
                    const uint32 Stream=Seed+uint32(J)*13271u;
                    const double Cycle=Frame.Seconds/((Snow?.415:.322)+Noise(Stream+91)*.133)+Noise(Stream+92);
                    const int32 Birth=FMath::FloorToInt32(Cycle);
                    const uint32 Key=Stream+27103u*uint32(Birth);
                    const double Gravity=Snow?571.:981.;
                    const double Launch=(47.+76.*Pressure+69.*Noise(Key+31))*(Snow?.805:1.);
                    const double Age=(Cycle-Birth)*((Snow?.415:.322)+Noise(Stream+91)*.133);
                    const double T=Age*Gravity/(2.*Launch);
                    if(T>=1.)continue;
                    const double Slip=Speed*(.115+.204*Noise(Key+34));
                    const double Out=44.+Noise(Key+33)*114.;
                    const double Lag=Contact+Age*(Speed-Slip);
                    const double Rise=4.7+Age*(Launch-.5*Gravity*Age);
                    const double Radius=Snow?1.24+Noise(Key+32)*1.21:1.99+Noise(Key+32)*2.39;
                    const double Fade=FMath::SmoothStep(0.,.081,T)*(1.-FMath::SmoothStep(.668,1.,T));
                    Deposit(Lag,7.1+Age*Out,Rise,Radius,Radius/(Snow?1.42:4.7),
                            Fade*Close*(Snow?.867:.726),Key,true,Out,Launch-Gravity*Age,Slip);
                }
            }
            if(Clouds+Drops>Before)++Cars;
        }
    }

    void Upload(UProceduralMeshComponent& Mesh)
    {
        const int32 Used=(Clouds+Drops)*8;
        check(Used>0);
        // Collapse slack at the first wake, so the bounds exclude the stadium
        // origin and cannot grow as the observer drives through the district.
        for(int32 I=Used;I<Positions.Num();++I)
        {
            Positions[I]=Positions[0];
            ZOpacity[I]=FVector2D::ZeroVector;
            Axis[I]=FVector2D(1.,0.);
            Aspect[I]=FVector2D(0.,1.);
        }
        const FProcMeshSection* Section=Mesh.GetProcMeshSection(0);
        if(!Section || Section->ProcVertexBuffer.Num()!=Positions.Num())
        {
            // Closed six-sided cages. Every face has a single visible surface.
            static constexpr int32 Faces[]={
                0,1,3,0,3,2, 4,6,7,4,7,5, 0,4,5,0,5,1,
                2,3,7,2,7,6, 0,2,6,0,6,4, 1,5,7,1,7,3};
            TArray<int32> Indices;
            Indices.Reserve(int32(UE_ARRAY_COUNT(Faces))*Positions.Num()/8);
            for(int32 Base=0;Base<Positions.Num();Base+=8)
                for(int32 K:Faces)Indices.Add(Base+K);
            Mesh.CreateMeshSection(0,Positions,Indices,{},XY,ZOpacity,Axis,Aspect,Colours,{},false);
        }
        else Mesh.UpdateMeshSection(0,Positions,{},XY,ZOpacity,Axis,Aspect,Colours,{});
        Mesh.SetVisibility(true);
    }
};
}
