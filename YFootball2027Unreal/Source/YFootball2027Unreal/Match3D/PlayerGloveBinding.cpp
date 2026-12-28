#include "PlayerMotionBank.h"

// At a dense catch sample each wrist predicts the centre of the same regulation
// ball. The offsets already include its fixed 11 cm radius. Only bone positions
// are scaled with stature. Rotations go through the original bind bases.
bool FFootballRigBinding::GloveOffset(const FFootballClip* Take,double Frame,bool Mirror,int32 Side,
                                     double Scale,double Hand,const TArray<FTransform>& Bones,FVector& Offset) const
{
    if(!Take || Take->Cradle.IsEmpty() || Side<0 || Side>1 || !FMath::IsFinite(Frame) ||
       !FMath::IsFinite(Scale) || !FMath::IsFinite(Hand) || Scale<=UE_SMALL_NUMBER || Hand<=0.)return false;
    const int32 H=Wrist[Side];
    if(!Joints.IsValidIndex(H) || Joints.Num()!=Bones.Num())return false;
    const double T=FMath::Clamp(Frame-Take->CradleStart,0.,double(Take->Cradle.Num()-1));
    const int32 A=FMath::FloorToInt(T),B=FMath::Min(A+1,Take->Cradle.Num()-1);
    const double Size=Scale*Hand;
    const int32 Target=Size<1.?0:2;
    const double Blend=FMath::Clamp((Size-1.)*(Size<1.?-24.:18.),0.,1.);
    auto Sample=[&](int32 Index){
        const auto& Choices=Take->Cradle[Index].Relative[Mirror?1-Side:Side];
        return FMath::Lerp(Choices[1],Choices[Target],Blend);
    };
    FVector Local=FMath::Lerp(Sample(A),Sample(B),T-A);
    if(Mirror)Local.X*=-1.;
    Offset=Bones[H].TransformVectorNoScale(Joints[H].Bind.UnrotateVector(Local))/Scale;
    return !Offset.ContainsNaN();
}

// For authored presentations only. Live pickups have their own external ball
// constraint. Keep both hand rotations and the complete finger pose when
// adjusting the forearm. Parent and child rotations are in component space.
void FFootballRigBinding::FitPresentationCatch(const FFootballClip* Take,double Frame,bool Mirror,
                                               double Scale,double Hand,TArray<FTransform>& Bones) const
{
    if(!Take || Take->Cradle.IsEmpty() || !FMath::IsFinite(Frame))return;
    const double Start=Take->CradleStart,End=Start+Take->Cradle.Num()-1;
    const double Load=FMath::SmoothStep(Start-5.,Start,Frame)*(1.-FMath::SmoothStep(End,End+5.,Frame));
    if(Load<=.00001)return;
    struct FArmData {
        int32 Upper,Elbow;
        FVector Origin,Mid,Tip,Offset,EndPoint;
        double UpperLength,LowerLength,Limit;
    };
    FArmData Arm[2];
    FVector Shared=FVector::ZeroVector;
    for(int32 I=0;I<2;++I){
        auto& D=Arm[I];
        if(!GloveOffset(Take,Frame,Mirror,I,Scale,Hand,Bones,D.Offset))return;
        D.Elbow=Joints[Wrist[I]].Parent;
        if(!Bones.IsValidIndex(D.Elbow))return;
        D.Upper=Joints[D.Elbow].Parent;
        if(!Bones.IsValidIndex(D.Upper))return;
        D.Origin=Bones[D.Upper].GetLocation();
        D.Mid=Bones[D.Elbow].GetLocation();
        D.Tip=Bones[Wrist[I]].GetLocation();
        D.UpperLength=FVector::Distance(D.Origin,D.Mid);
        D.LowerLength=FVector::Distance(D.Mid,D.Tip);
        if(FMath::Min(D.UpperLength,D.LowerLength)<1.)return;
        D.Limit=D.UpperLength+D.LowerLength-.036/Scale;
        Shared+=(D.Tip+D.Offset)*.5;
    }
    for(int32 Pass=0;Pass<8;++Pass){
        bool Within=true;
        for(const auto& D:Arm){
            const FVector Excess=Shared-(D.Origin+D.Offset);
            if(Excess.SizeSquared()>D.Limit*D.Limit){
                Shared=D.Origin+D.Offset+Excess.GetClampedToMaxSize(D.Limit);
                Within=false;
            }
        }
        if(Within)break;
    }
    for(auto& D:Arm){
        const FVector Want=FMath::Lerp(D.Tip,Shared-D.Offset,Load)-D.Origin;
        const double Length=FMath::Clamp(Want.Size(),FMath::Abs(D.UpperLength-D.LowerLength)+.004,D.Limit);
        const FVector Forward=Want.GetSafeNormal();
        if(Forward.IsNearlyZero())return;
        D.EndPoint=D.Origin+Forward*Length;
    }
    for(int32 I=0;I<2;++I){
        const auto& D=Arm[I];
        const FVector Aim=D.EndPoint-D.Origin;
        const double Len=Aim.Size();
        const FVector Dir=Aim/Len, Before=D.Mid-D.Origin;
        FVector Pole=FVector::VectorPlaneProject(Before,Dir).GetSafeNormal();
        if(Pole.IsNearlyZero())Pole=FVector::VectorPlaneProject(FVector(I?-1.:1.,-.5,-.2),Dir).GetSafeNormal();
        if(Pole.IsNearlyZero())Pole=FVector::CrossProduct(Dir,FVector::UpVector).GetSafeNormal();
        const double Along=(Len*Len+D.UpperLength*D.UpperLength-D.LowerLength*D.LowerLength)/ (2.*Len);
        const double Height=FMath::Sqrt(FMath::Max(0.,D.UpperLength*D.UpperLength-Along*Along));
        const FVector Elbow=D.Origin+Dir*Along+Pole*Height;
        const FQuat Up=FQuat::FindBetweenNormals(Before.GetSafeNormal(),(Elbow-D.Origin).GetSafeNormal());
        const FQuat Down=FQuat::FindBetweenNormals((D.Tip-D.Mid).GetSafeNormal(),(D.EndPoint-Elbow).GetSafeNormal());
        Bones[D.Upper].SetRotation((Up*Bones[D.Upper].GetRotation()).GetNormalized());
        Bones[D.Elbow].SetRotation((Down*Bones[D.Elbow].GetRotation()).GetNormalized());
        Bones[D.Elbow].SetLocation(Elbow);
        const FVector Delta=D.EndPoint-D.Tip;
        Bones[Wrist[I]].AddToTranslation(Delta);
        for(int32 J=Wrist[I]+1;J<Joints.Num();++J){
            int32 Parent=Joints[J].Parent;
            while(Parent>Wrist[I])Parent=Joints[Parent].Parent;
            if(Parent==Wrist[I])Bones[J].AddToTranslation(Delta);
        }
    }
}
