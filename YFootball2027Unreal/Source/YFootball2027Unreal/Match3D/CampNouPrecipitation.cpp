#include "Match3D/CampNouDirector.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"

namespace CampNouWeather
{
    static double Wrap(double A,double Width)
    {
        return A-Width*FMath::FloorToDouble(A/Width+.5);
    }
    // cm in venue coordinates. Intersect the fall line with the oculus and eaves.
    static bool UnderCover(const FVector& V,const FVector& Velocity,bool Academy)
    {
        if(V.Z<4.)return true;
        if(Academy)
        {
            if(V.Z>1500.)return false;
            if(V.Z<857. && ((V.X>-10969. && V.X<-9699. && V.Y>-22750. && V.Y<-14050.)
                || (V.X>21950. && V.X<30650. && V.Y>-8048. && V.Y<-6700.)))return true;
            return (V.X>-1810&&V.X<1210&&V.Y>-1700&&V.Y<1710)
                ||(V.X>=1210&&V.X<1810&&V.Y>-1720&&V.Y<1120);
        }
        // The sloping fall line can clear the ring but hit the inner public concourse.
        // Treat the solid hall and the first-tier portals separately from the open bowl.
        const double HallY=FMath::Abs(V.Y);
        if(V.Z<647. && FMath::Abs(V.X)<1090. && HallY>=5730. && HallY<11035.)return true;
        if(V.Z<472. && FMath::Abs(V.X)<161. && HallY>=5070. && HallY<5770.)return true;
        if(V.Z<6500.)
        {
            double Top=FMath::Max(0.,6100.-V.Z);
            FVector P=V-Velocity*(Top/FMath::Max(1.,-Velocity.Z));
            double X=FMath::Abs(P.X),Y=FMath::Abs(P.Y);
            if(X<14500.&&Y<12500.&&FMath::Pow(X/14500.,2.55)+FMath::Pow(Y/12500.,2.55)<=1.)
            {
                if(FMath::Pow(X/5890.,6.8)+FMath::Pow(Y/3890.,6.8)>1.)return true;
            }
        }
        if(V.Z<1240. && FMath::Abs(V.X-22600.)<975. && FMath::Abs(V.Y+11500.)<627.)return true;
        if(V.Z<555.&&FMath::Abs(V.X)<2360.&&V.Y>=11750.&&V.Y<12870.)return true;
        if(V.Z<378.&&FMath::Abs(FMath::Abs(V.X)-2175.)<360.&&
            (FMath::Abs(V.Y-16500.)<440.||FMath::Abs(V.Y-25500.)<440.))return true;
        if(V.Z<480.&&FMath::Abs(V.X-2500.)<4300.&&V.Y>36200.&&V.Y<37150.)return true;
        return false;
    }
}

void ACampNouDirector::AnimateFall(float Dt)
{
    if(!bLive)return;
    const float Water=State.Rain,Ice=State.Snow;
    if(Water<.01f && Ice<.01f)
    {
        if(Drops->IsVisible())Drops->SetVisibility(false);
        if(Flakes->IsVisible())Flakes->SetVisibility(false);
        return;
    }
    auto* Controller=GetWorld()->GetFirstPlayerController();
    if(!Controller||!Controller->PlayerCameraManager) return;
    const FTransform Transform=GetActorTransform();
    FVector Eye=Transform.InverseTransformPosition(Controller->PlayerCameraManager->GetCameraLocation());
    const FVector Up=FVector::UpVector;
    // Three nested world-space volumes recycle particles at the outer edge only.
    // Wind is integrated, so changing it does not teleport the rain.
    AirTravel+=Dt*(.4+State.Wind*3.4);
    auto Step=[&](TSharedPtr<FPrecipBatch>& Batch,UProceduralMeshComponent* M,bool Snow,float Density)
    {
        if(Density<=.01f){M->SetVisibility(false);return;}
        M->SetVisibility(true);
        const int32 Count=Snow?4352:5424;
        if(!Batch)Batch=MakeShared<FPrecipBatch>();
        auto& B=*Batch;
        const bool Construct=B.V.Num()==0;
        if(Construct)
        {
            B.V.SetNum(Count*4); B.UV.SetNum(Count*4); B.Color.SetNum(Count*4);
            B.I.Reserve(Count*6);
            for(int32 J=0;J<Count;++J)
            {
                int32 K=J*4;
                B.I.Append({K,K+1,K+2,K,K+2,K+3});
                B.UV[K]={0.,0.};B.UV[K+1]={1.,0.};B.UV[K+2]={1.,1.};B.UV[K+3]={0.,1.};
            }
        }
        FRandomStream Seed(Snow?4479:8529);
        for(int32 J=0;J<Count;++J)
        {
            const double Half=J<Count/3?940.:J<Count*2/3?2520.:6810.;
            const double Height=Half*.8;
            const double A=Seed.FRand(),B1=Seed.FRand(),C=Seed.FRand();
            const double R=Seed.FRand(),Phase=Seed.FRand()*6.283185307;
            const double Side=Snow?FMath::Sin(LocalTime*1.36+Phase):0.;
            const double Speed=Snow?80.+105.*R:1100.+650.*R;
            const double Drag=(Snow?45.:90.)*(.68+.43*R);
            const FVector Velocity(Drag*(.4+State.Wind*3.4),Drag*(.4+State.Wind*3.4)*.26,-Speed);
            const FVector Delta(
                CampNouWeather::Wrap(2.*Half*A+Drag*AirTravel+33.*Side-Eye.X,Half*2.),
                CampNouWeather::Wrap(2.*Half*B1+Drag*.26*AirTravel+21.*Side-Eye.Y,Half*2.),
                CampNouWeather::Wrap(2.*Height*C-Speed*LocalTime-Eye.Z,Height*2.));
            const double L=Delta.Size();
            const FVector Mid=Eye+Delta;
            const int32 K=J*4;
            const double Edge=FMath::Max3(FMath::Abs(Delta.X)/Half,FMath::Abs(Delta.Y)/Half,FMath::Abs(Delta.Z)/Height);
            if(Edge>.993||L<62.||CampNouWeather::UnderCover(Mid,Velocity,bAcademy))
            {
                for(int32 I=0;I<4;++I){B.V[K+I]=Mid;B.Color[K+I]=FColor(0,0,0,0);}
                continue;
            }
            const FVector Toward=Delta/L;
            FVector Axis=Snow?Up:Velocity.GetSafeNormal();
            FVector Right=FVector::CrossProduct(Toward,Axis).GetSafeNormal();
            if(Snow)Axis=FVector::CrossProduct(Right,Toward);
            double S=(Snow?1.1+.64*R:.49+.37*R)+L*(Snow?.00115:.00064);
            if(Snow)S*=.69+FMath::Abs(Side)*.31;
            Axis*=Snow?S:Speed*.017;
            Right*=S;
            B.V[K]=Mid-Right-Axis;B.V[K+1]=Mid+Right-Axis;B.V[K+2]=Mid+Right+Axis;B.V[K+3]=Mid-Right+Axis;
            const float FadeEdge=FMath::Clamp((1.-Edge)*5.4,0.,1.)*FMath::Clamp((L-62.)/215.,0.,1.);
            const float Power=Density*FadeEdge*(.36+.64*R)*(.95-.34*(Half/6800.));
            const float Bright=.96f-State.Night*.23f;
            const FColor Tone=FLinearColor(Bright*.93f,Bright*.97f,Bright,Power).ToFColor(false);
            for(int32 I=0;I<4;++I)B.Color[K+I]=Tone;
        }
        if(Construct)M->CreateMeshSection(0,B.V,B.I,B.N,B.UV,B.Color,B.Tangents,false);
        else M->UpdateMeshSection(0,B.V,B.N,B.UV,B.Color,B.Tangents);
    };
    Step(Streaks,Drops,false,Water);
    Step(Crystals,Flakes,true,Ice);
}
