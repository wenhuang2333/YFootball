#pragma once

#include "CoreMinimal.h"

namespace MunichRoad
{
// Static vehicles have their own selection and counts, but append to the six
// existing road batches. A garage does not create actors, timers or emitters.
struct FGarageParking
{
    static constexpr int32 TotalLimit=1600;
    static constexpr int32 NearLimit=145;
    static constexpr int32 FirstKey=2048;
    static constexpr int32 KeyPage=1024;
    static constexpr int32 PlateCapacity=9000-FirstKey;
    static constexpr double NearCm=3800.;
    static constexpr double FadeCm=13500.;
    static constexpr double EndCm=16000.;
    static constexpr double Length=54300.;
    static constexpr double HalfWidth=6800.;
    static constexpr double Lower=-160.7;
    static constexpr double Soffit=69.;
    static constexpr double Upper=107.3;
    static constexpr double Roof=336.;

    struct FStall
    {
        FVector P;
        FVector2D Half;
        int32 Index;
    };
    struct FVisible
    {
        double Dist2;
        int32 Index;
    };
    TArray<FStall> Stalls;
    TArray<FVisible> Visible;
    FVector LastEye=FVector::ZeroVector;
    int32 LastCount=-1;
    int32 NearCount=0;
    bool bSelected=false;

    // Inverse of ma_live_data.deck after the Blender-to-Unreal Y flip.
    // All coordinates, including load-bearing slab heights, are centimetres.
    static FVector ToDeck(const FVector& Local)
    {
        static const double C=FMath::Cos(2.535);
        static const double S=FMath::Sin(2.535);
        const double X=Local.X+19100.;
        const double Y=Local.Y+6900.;
        return FVector(C*X-S*Y,-S*X-C*Y,Local.Z);
    }
    static bool Within(const FVector& P)
    {
        return P.X>=0. && P.X<=Length && FMath::Abs(P.Y)<=HalfWidth;
    }
    static int32 Ramp(const FVector& P)
    {
        if(FMath::Abs(P.Y)>360.)return 0;
        if(P.X>=11200. && P.X<=14400.)return 1;
        if(P.X>=25600. && P.X<=28800.)return 2;
        if(P.X>=41600. && P.X<=44800.)return 3;
        return 0;
    }
    static bool Open(const FVector& Eye,const FVector& Target)
    {
        // Clip the line to the convex deck plan first. Thus a view from
        // above the roof *beside* the deck can still see under its fascia.
        const FVector D=Target-Eye;
        double Enter=0.;
        if(Eye.X<0.)Enter=-Eye.X/D.X;
        else if(Eye.X>Length)Enter=(Length-Eye.X)/D.X;
        if(Eye.Y<-HalfWidth)Enter=FMath::Max(Enter,(-HalfWidth-Eye.Y)/D.Y);
        else if(Eye.Y>HalfWidth)Enter=FMath::Max(Enter,(HalfWidth-Eye.Y)/D.Y);
        const double Z=Eye.Z+Enter*D.Z;
        if(Z>Roof || Z<Lower)return false;
        if(Target.Z<Soffit ? Z<=Soffit : Z>=Upper)return true;
        // A floor crossing must pass through one continuous ramp aperture
        // at both faces of the separator. A line through solid deck is culled.
        if(FMath::Abs(D.Z)<.0001)return false;
        const int32 Hole=Ramp(Eye+D*FMath::Max(Enter,(Soffit-Eye.Z)/D.Z));
        return Hole!=0 && Hole==Ramp(Eye+D*FMath::Max(Enter,(Upper-Eye.Z)/D.Z));
    }
    static bool Exposed(const FVector& Eye,const FStall& Stall)
    {
        const FVector& P=Stall.P;
        if(Open(Eye,P+FVector(0.,0.,87.)))return true;
        // Check front/rear corners at tyre and roof level near slab edges.
        // Avoid dropping an entire vehicle when only its centre is hidden.
        for(int32 I=0;I<4;++I)
        {
            const FVector Corner(FMath::Clamp(P.X+((I&1)?Stall.Half.X:-Stall.Half.X),0.,Length),
                                 FMath::Clamp(P.Y+((I&2)?Stall.Half.Y:-Stall.Half.Y),-HalfWidth,HalfWidth),P.Z);
            if(Open(Eye,Corner+FVector(0.,0.,17.)) || Open(Eye,Corner+FVector(0.,0.,149.)))return true;
        }
        return false;
    }
    void IndexStalls(const TArray<FTransform>& Garage)
    {
        LastCount=Garage.Num();
        const int32 Count=FMath::Min(LastCount,PlateCapacity);
        Stalls.Reset(Count);
        for(int32 I=0;I<Count;++I)
        {
            const FTransform& Pose=Garage[I];
            if(Pose.ContainsNaN() || Pose.GetScale3D().GetMin()<=0.)continue;
            const FVector P=ToDeck(Pose.GetLocation());
            if(!Within(P))continue;
            const FVector Front=ToDeck(Pose.TransformPosition(FVector(239.5,0.,0.)))-P;
            const FVector Left=ToDeck(Pose.TransformPosition(FVector(0.,110.8,0.)))-P;
            const FVector2D Extent(FMath::Abs(Front.X)+FMath::Abs(Left.X),FMath::Abs(Front.Y)+FMath::Abs(Left.Y));
            Stalls.Add(FStall{P,Extent,I});
        }
        Stalls.Sort([](const FStall& A,const FStall& B)
            {return A.P.X==B.P.X ? A.Index<B.Index : A.P.X<B.P.X;});
        bSelected=false;
    }
    void Select(const TArray<FTransform>& Garage,const FVector& LocalEye,bool bReset)
    {
        const FVector Eye=ToDeck(LocalEye);
        if(bReset || LastCount!=Garage.Num())IndexStalls(Garage);
        if(bSelected && Eye==LastEye)return;
        LastEye=Eye;
        bSelected=true;
        Visible.Reset();
        NearCount=0;
        if(Eye.Z<Lower || Eye.Z>Roof+EndCm || (Eye.Z>Roof && Within(Eye)) ||
           Eye.X<-EndCm || Eye.X>Length+EndCm || FMath::Abs(Eye.Y)>HalfWidth+EndCm)return;
        for(const FStall& Stall:Stalls)
        {
            if(Stall.P.X<Eye.X-EndCm)continue;
            if(Stall.P.X>Eye.X+EndCm)break;
            const double D2=FVector::DistSquared(Eye,Stall.P);
            if(D2>=EndCm*EndCm || !Exposed(Eye,Stall))continue;
            Visible.Add(FVisible{D2,Stall.Index});
        }
        Visible.Sort([](const FVisible& A,const FVisible& B)
            {return A.Dist2==B.Dist2 ? A.Index<B.Index : A.Dist2<B.Dist2;});
        if(Visible.Num()>TotalLimit)Visible.SetNum(TotalLimit,EAllowShrinking::No);
        while(NearCount<FMath::Min(NearLimit,Visible.Num()) && Visible[NearCount].Dist2<NearCm*NearCm)
            ++NearCount;
    }
    template<typename TBatch>
    void Append(const TArray<FTransform>& Garage,TBatch* Groups,const FLinearColor* Colours,
                int32 ColourCount,double Rear,double Front) const
    {
        for(int32 J=0;J<Visible.Num();++J)
        {
            const FVisible& Car=Visible[J];
            const int32 Id=Car.Index;
            const int32 Shape=(Id%3)==1 ? 1 : 0;
            const bool bNear=J<NearCount;
            const FTransform& Pose=Garage[Id];
            TBatch& Body=Groups[Shape+(bNear?0:4)];
            Body.PushStatic(Pose);
            const FLinearColor& Paint=Colours[(Id*37+13)%ColourCount];
            Body.Data.Add(Paint.R);
            Body.Data.Add(Paint.G);
            Body.Data.Add(Paint.B);
            Body.Data.Add(0.f); // stationary, no brake lights
            // A negative lamp gain marks a parked vehicle. Close cars use
            // integer pages for exact plate keys in half-precision varyings.
            // Distant cars use its magnitude as a coverage mask, keeping the
            // original road LOD, positions and lamp response untouched.
            if(!bNear)
            {
                const double Fade=1.-FMath::SmoothStep(FadeCm,EndCm,FMath::Sqrt(Car.Dist2));
                Body.Data.Add(-float(FMath::Max(.0001,Fade)));
                continue;
            }
            Body.Data.Add(-float(1+(FirstKey+Id)/KeyPage));
            Body.Data.Add(float((FirstKey+Id)%KeyPage));
            TBatch& Wheels=Groups[2+Shape];
            const double R=Shape?35.5:33.2;
            Wheels.PushStatic(FTransform(FQuat::Identity,FVector(Rear,0.,R))*Pose);
            Wheels.PushStatic(FTransform(FQuat::Identity,FVector(Front,0.,R))*Pose);
        }
    }
};
}
