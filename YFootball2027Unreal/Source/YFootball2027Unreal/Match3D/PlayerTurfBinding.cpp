#include "PlayerMotionBank.h"

namespace
{
using FTurf = FPlayerTurfFit;
using FChannels = FTurf::FChannels;

// No vertex access when actors play a motion. All probes share the same
// fitted rotations at each frame and use only the 12 body coefficients.
FChannels MinHeights(const FFootballClip& Clip,int32 Frame,const FTurf::FParameters& P,bool Travel)
{
    auto Ground=FTurf::Above();
    const int32 I=FMath::Clamp(Frame,0,Clip.Frames-1)-Clip.FloorStart;
    if(!Clip.FloorFrames.IsValidIndex(I))return Ground;
    const auto& Row=Clip.FloorFrames[I];
    for(int32 J=Row.First;J<Row.Last;++J){
        const auto& S=Clip.FloorPoints[J];
        Ground[S.Part]=std::min(Ground[S.Part],S.Z(P));
    }
    if(Travel)for(double& H:Ground)H+=Row.Base;
    return Ground;
}

// Retain the authored pole and every distal orientation. No scale change,
// including at the reach limit. The endpoint shift reaches toes and fingers.
void SupportLink(const FFootballRigBinding& Rig,TArray<FTransform>& B,int32 H,double Amount)
{
    if(FMath::Abs(Amount)<=.00001 || !B.IsValidIndex(H))return;
    const int32 M=Rig.Joints[H].Parent;
    if(!B.IsValidIndex(M))return;
    const int32 A=Rig.Joints[M].Parent;
    if(!B.IsValidIndex(A))return;
    const FVector First=B[A].GetLocation(),Mid=B[M].GetLocation(),Old=B[H].GetLocation();
    const FVector U=Mid-First,V=Old-Mid;
    const double LenA=U.Size(),LenB=V.Size();
    if(std::min(LenA,LenB)<1.)return;
    const FVector W=Old-First+FVector(0.,0.,Amount),Axis=W.GetSafeNormal();
    const FVector Source=(Old-First).GetSafeNormal();
    FVector Pole=FVector::VectorPlaneProject(FVector::VectorPlaneProject(U,Source),Axis).GetSafeNormal();
    if(Axis.IsNearlyZero())return;
    if(Pole.IsNearlyZero()){
        // Degenerate straight limb. Use the old mid-joint as the pole.
        Pole=FVector::VectorPlaneProject(U,Axis).GetSafeNormal();
        if(Pole.IsNearlyZero())return;
    }
    const double Len=std::clamp(W.Size(),FMath::Abs(LenA-LenB)+.003,LenA+LenB-.002);
    const double Along=(LenA*LenA-LenB*LenB+Len*Len)/(2.*Len);
    const FVector New=First+Axis*Along+Pole*FMath::Sqrt(std::max(0.,LenA*LenA-Along*Along));
    const FVector Tip=First+Axis*Len;
    const FQuat Upper=FQuat::FindBetweenNormals(U.GetSafeNormal(),(New-First).GetSafeNormal());
    const FQuat Lower=FQuat::FindBetweenNormals(V.GetSafeNormal(),(Tip-New).GetSafeNormal());
    B[A].SetRotation((Upper*B[A].GetRotation()).GetNormalized());
    B[M].SetRotation((Lower*B[M].GetRotation()).GetNormalized());
    B[M].SetLocation(New);
    B[H].SetLocation(Tip);
    for(int32 I=H+1;I<B.Num();++I){
        int32 Parent=Rig.Joints[I].Parent;
        while(Parent>H)Parent=Rig.Joints[Parent].Parent;
        if(Parent==H)B[I].AddToTranslation(Tip-Old);
    }
}
}

void FFootballRigBinding::FitGround(const FFootballClip* C,double Frame,bool Mirror,bool Travel,
                                   double Strength,const FPlayerProportions& Fit,TArray<FTransform>& B) const
{
    if(!C || C->FloorFrames.IsEmpty() || B.Num()!=Joints.Num() || !B.IsValidIndex(Pelvis) ||
       !FMath::IsFinite(Frame) || !FMath::IsFinite(Strength) || Strength<=0. ||
       Frame<C->FloorStart-4 || Frame>C->FloorStart+C->FloorFrames.Num()+3)return;
    const auto P=FTurf::Parameters(Fit);
    const int32 I=FMath::FloorToInt(Frame);
    FChannels Heights[10];
    for(int32 R=0;R<10;++R)Heights[R]=MinHeights(*C,I-4+R,P,Travel);
    const auto A=FTurf::Resolve(Heights+4),Z=FTurf::Resolve(Heights+5);
    auto Adjust=[&](int32 K){ return FMath::Lerp(A[K],Z[K],Frame-I)*Strength; };
    const double Raise=Adjust(0);
    if(Raise>.00001){
        const FVector Shift(0.,0.,Raise);
        for(int32 J=Pelvis;J<B.Num();++J){
            int32 R=J;
            while(R>Pelvis)R=Joints[R].Parent;
            if(R==Pelvis)B[J].AddToTranslation(Shift);
        }
    }
    for(int32 Side=0;Side<2;++Side){
        const int32 S=Mirror?1-Side:Side;
        SupportLink(*this,B,Wrist[Side],Adjust(1+S));
        SupportLink(*this,B,Ankle[Side],Adjust(3+S));
    }
}
