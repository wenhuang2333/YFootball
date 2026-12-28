#include "PlayerGreeting.h"
#include "FootballPlayerActor.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "MatchBodySet.h"

namespace PlayerPair
{
struct FEnvelope
{
    FVector Shoulder,Elbow,Hand,OriginalShoulder,OriginalHand,Offset;
    double HandSize=1.,Upper=0.,Lower=0.;
    FQuat Turn=FQuat::Identity;
};
static FVector Canonical(const FVector& P,bool Mirror)
{
    return Mirror?FVector(-P.X,P.Y,P.Z):P;
}
static FQuat Spin(const FVector& Deg)
{
    const double Angle=Deg.Size();
    return Angle<1.e-10?FQuat::Identity:FQuat(Deg/Angle,FMath::DegreesToRadians(Angle));
}
static bool Prepare(FPlayerGreeting& A,FEnvelope& E,const FFootballClip& Take,
                    float Frame,double SharedScale,bool Mirror)
{
    const auto& Rig=*A.Rig;
    const int32 H=Rig.Wrist[Mirror?0:1];
    if(!Rig.Joints.IsValidIndex(H))return false;
    const int32 M=Rig.Joints[H].Parent;
    if(!Rig.Joints.IsValidIndex(M))return false;
    const int32 U=Rig.Joints[M].Parent;
    if(!Rig.Joints.IsValidIndex(U))return false;
    const auto S=FPlayerMotionBank::Get().At(Take,Frame,Mirror);
    TArray<FTransform> Pose;
    Pose.SetNum(Rig.Joints.Num());
    if(!Rig.Apply(S,Pose,true))return false;
    E.OriginalShoulder=Canonical(Pose[U].GetLocation()+S.Root,Mirror);
    E.OriginalHand=Canonical(Pose[H].GetLocation()+S.Root,Mirror);
    Rig.FitToPlayer(Pose,A.Body);
    A.Goal.Root=SharedScale*S.Root;
    E.Shoulder=Canonical(A.Scale*Pose[U].GetLocation()+A.Goal.Root,Mirror);
    E.Elbow=Canonical(A.Scale*Pose[M].GetLocation()+A.Goal.Root,Mirror);
    E.Hand=Canonical(A.Scale*Pose[H].GetLocation()+A.Goal.Root,Mirror);
    E.HandSize=A.Body.Hand*A.Scale;
    E.Upper=(E.Elbow-E.Shoulder).Size();
    E.Lower=(E.Hand-E.Elbow).Size();
    return E.Upper>1. && E.Lower>1. && E.HandSize>.1;
}
}

bool FPlayerGreeting::Pair(FPlayerGreeting (&Actors)[2],float Frame,bool Mirror)
{
    using namespace PlayerPair;
    const auto& Bank=FPlayerMotionBank::Get();
    const auto* Lead=Bank.Find(TEXT("Handshake"));
    const auto* Reply=Bank.Find(TEXT("Handshake_2"));
    if(!Lead || !Reply || Lead->Frames!=Reply->Frames || !FMath::IsFinite(Frame)
       || !Actors[0].Rig || !Actors[1].Rig || Bank.BodySet()<58)return false;
    Frame=FMath::Clamp(Frame,0.f,float(Lead->Frames-1));
    FEnvelope E[2];
    const double SharedScale=(Actors[0].Scale+Actors[1].Scale)*.5;
    for(int32 I=0;I<2;++I){
        Actors[I].Goal=FPlayerGreetingPose{};
        if(!Prepare(Actors[I],E[I],I?*Reply:*Lead,Frame,SharedScale,Mirror))return false;
    }
    const double T=double(Frame)+1.;
    const double Load=FMath::SmoothStep(11.,17.,T)*(1.-FMath::SmoothStep(46.,52.,T));
    if(Load<=0.)return true;
    const FQuat FrameQ=Spin(FVector(0.,0.,1.1+2.3*FMath::Sin(.217*(T-23.))))*
                       Spin(FVector(0.,-.46+1.22*FMath::Cos(.346*(T-25.)),0.));
    const FVector Pivot=(E[0].OriginalHand+E[1].OriginalHand)*.5+FrameQ.RotateVector(FVector(0.,0.,-6.25));
    const int32 Larger=E[1].HandSize>E[0].HandSize?1:0;
    const double Small=E[1-Larger].HandSize;
    const double Factor=FMath::Clamp((E[Larger].HandSize/Small-1.)*10.,0.,1.24);
    const FQuat Direction=Larger?FrameQ*FQuat(0.,0.,1.,0.):FrameQ;
    // Fitted in the moving palm reference frame from the signed surface distances.
    // Keep in sync with Build026/greeting.json and the independent handshake review.
    const FVector Split=Direction.RotateVector(FVector(-.0630400523,-.0197791845,-.2766565086))*Factor*Small;
    const FVector Span=E[1].Shoulder-E[0].Shoulder;
    const FVector Baseline=E[1].OriginalShoulder-E[0].OriginalShoulder;
    const double Tilt=FMath::Atan2(Span.Z,FMath::Max(32.,Span.Y))-FMath::Atan2(Baseline.Z,FMath::Max(32.,Baseline.Y));
    const FQuat Lean(FVector::ForwardVector,FMath::Clamp(Tilt,-.61,.61));
    FVector Center=FVector::ZeroVector;
    for(int32 I=0;I<2;++I){
        const bool Big=I==Larger;
        const FVector Degrees=Big?FVector(-.2987661244,-.5932132968,-1.8565196248):FVector(.3095118467,.5867925567,1.8545869428);
        const FQuat Turn=Spin(Direction.RotateVector(Degrees)*Factor);
        E[I].Turn=Lean*Turn;
        E[I].Offset=Lean.RotateVector(Turn.RotateVector(E[I].OriginalHand-Pivot)*E[I].HandSize+Split*(Big?-.5:.5));
        Center+=(E[I].Hand-E[I].Offset)*.5;
    }
    for(int32 Iter=0;Iter<6;++Iter){
        bool Inside=true;
        for(const auto& Arm:E){
            const FVector Ray=Center+Arm.Offset-Arm.Shoulder;
            const double Excess=(Ray.Size()-Arm.Upper-Arm.Lower+.18)*Load;
            if(Excess>.000005){Center-=Ray.GetSafeNormal()*Excess;Inside=false;}
        }
        if(Inside)break;
    }
    for(int32 I=0;I<2;++I){
        const auto& Arm=E[I];
        auto& Goal=Actors[I].Goal;
        const FVector Aim=FMath::Lerp(Arm.Hand,Center+Arm.Offset,Load)-Arm.Shoulder;
        const double D=FMath::Clamp(Aim.Size(),FMath::Abs(Arm.Upper-Arm.Lower)+.02,Arm.Upper+Arm.Lower-.12);
        const FVector Axis=Aim.GetSafeNormal();
        FVector Pole=FVector::VectorPlaneProject(Arm.Elbow-.5*(Arm.Shoulder+Arm.Hand),Axis).GetSafeNormal();
        if(Pole.IsNearlyZero())Pole=FVector::VectorPlaneProject(FVector(0.,0.,-1.),Axis).GetSafeNormal();
        if(Axis.IsNearlyZero() || Pole.IsNearlyZero())return false;
        const double Along=(D*D+Arm.Upper*Arm.Upper-Arm.Lower*Arm.Lower)/(2.*D);
        const double Lift=FMath::Sqrt(FMath::Max(0.,Arm.Upper*Arm.Upper-Along*Along));
        Goal.Elbow=(Canonical(Arm.Shoulder+Axis*Along+Pole*Lift,Mirror)-Goal.Root)/Actors[I].Scale;
        Goal.Hand=(Canonical(Arm.Shoulder+Axis*D,Mirror)-Goal.Root)/Actors[I].Scale;
        const FQuat Q=FQuat::Slerp(FQuat::Identity,Arm.Turn,Load).GetNormalized();
        Goal.Roll=Mirror?FQuat(Q.X,-Q.Y,-Q.Z,Q.W):Q;
        Goal.Active=true;
    }
    return true;
}

bool FPlayerGreetingPose::Write(const FFootballRigBinding& Rig,bool Mirror,TArray<FTransform>& B) const
{
    if(!Active)return true;
    const int32 H=Rig.Wrist[Mirror?0:1];
    if(B.Num()!=Rig.Joints.Num() || !B.IsValidIndex(H))return false;
    const int32 M=Rig.Joints[H].Parent;
    if(!B.IsValidIndex(M))return false;
    const int32 U=Rig.Joints[M].Parent;
    if(!B.IsValidIndex(U))return false;
    const FVector Before=B[H].GetLocation(),Last=B[M].GetLocation(),Origin=B[U].GetLocation();
    const FQuat Up=FQuat::FindBetweenVectors(Last-Origin,Elbow-Origin);
    const FQuat Down=FQuat::FindBetweenVectors(Before-Last,Hand-Elbow);
    B[U].SetRotation((Up*B[U].GetRotation()).GetNormalized());
    B[M].SetRotation((Down*B[M].GetRotation()).GetNormalized());
    B[M].SetLocation(Elbow);
    for(int32 K=H;K<B.Num();++K){
        int32 P=K;
        while(P>H)P=Rig.Joints[P].Parent;
        if(P!=H)continue;
        B[K].SetLocation(Hand+Roll.RotateVector(B[K].GetLocation()-Before));
        B[K].SetRotation((Roll*B[K].GetRotation()).GetNormalized());
    }
    return true;
}

bool AFootballPlayerActor::SampleGreetingWith(AFootballPlayerActor* Partner,float Seconds,bool Mirror)
{
    if(!IsValid(Partner) || Partner==this || !FMath::IsFinite(Seconds) || MatchBodySet::Active()<58 ||
       !GetActorTransform().Equals(Partner->GetActorTransform(),.001))return false;
    AFootballPlayerActor* Performers[2]={this,Partner};
    FPlayerGreeting Pair[2];
    FFootballRigBinding High[2];
    for(int32 I=0;I<2;++I){
        const auto* Actor=Performers[I];
        if(Actor->Keeper || Actor->Variants.Num()!=4 || !Actor->UseBodyFit() || !Actor->Athlete)return false;
        Pair[I].Body=Actor->BodyFit;
        const FVector S=Actor->BodyPivot->GetRelativeScale3D();
        if(S.Z<.2 || !S.Equals(FVector(S.Z),.0001))return false;
        Pair[I].Scale=S.Z;
        Pair[I].Rig=&Actor->Performance.Binding;
        if(Actor->Detail!=0 || Pair[I].Rig->Joints.IsEmpty()){
            if(!High[I].Init(Actor->Variants[0]->GetRefSkeleton()))return false;
            Pair[I].Rig=&High[I];
        }
    }
    const float Time=FMath::Clamp(Seconds,0.f,PresentationDuration(TEXT("Handshake")));
    if(!FPlayerGreeting::Pair(Pair,Time*60.f,Mirror))return false;
    return SampleAuthoredPose(TEXT("Handshake"),Time,Mirror,true,true,&Pair[0].Goal)
        && Partner->SampleAuthoredPose(TEXT("Handshake_2"),Time,Mirror,true,true,&Pair[1].Goal);
}
