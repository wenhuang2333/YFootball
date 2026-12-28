// Included inside SolvePose, after the FK/IK helpers. This operates on the
// current component pose; no impulses or per-player ticks are generated here.
const auto ShapeContest=[&](bool InFlight)
{
    using Channel=PlayerContact::Shape;
    const auto& Contact=Performance.Contest;
    const auto& Bands=Contact.Interaction;
    if(Bands.Guard()<.001f || !Performance.SharedContact || Performance.OnCue || Strike ||
       Keeper || Performance.Throwing || Recovery || P.SkillTimer>0 || Performance.Trapping ||
       P.AnimState==YSim::EActionAnim::SlideTackle || Bands.Event.Stopped())return;
    const FVector Front=GetActorForwardVector(),RightAxis=GetActorRightVector();
    const FVector Origin=GetActorLocation();
    const int Lumbar=Bone(TEXT("spine_01")),Neck=Bone(TEXT("neck_01"));
    const auto At=[&](int J){return World.TransformPosition(B[J].GetLocation());};
    if(Lumbar<=0 || Neck<=0)return;
    const int Arms[]={Bone(TEXT("upperarm_l")),Bone(TEXT("upperarm_r"))};
    if(Arms[0]<=0 || Arms[1]<=0)return;
    InFlight=InFlight || Performance.Air.Ready>.20f;
    const bool Pinched=Bands.Sides[0].Rival!=Bands.Sides[1].Rival;
    const double Both=Pinched?Bands.Crowd():0.;
    double Load=0.,Twist=0.,Roll=0.,Balance=0.,Duck=0.;
    for(int S=0;S<2;++S){
        const auto& Wing=Bands.Sides[S];
        if(Wing.Guard<=.001f)continue;
        const FVector N(Wing.Normal.X,Wing.Normal.Y,0.);
        const double Sign=S?1.:-1.;
        const double Across=FMath::Max(0.,Sign*FVector::DotProduct(N,RightAxis));
        const double SideOn=FMath::SmoothStep(.36,.88,Across);
        const double Level=FMath::Clamp(Wing.Height*5.,-1.,1.);
        const double Pressure=FMath::Min(double(Wing.Guard),Wing.Press+.28*Wing.Impact);
        Load=FMath::Max(Load,Pressure);
        const auto Shoulder=At(Arms[S]);
        const auto& Peer=Contact.Other[S];
        const double Width=FMath::Clamp(7.95+1.47*BodyFit.Shape[0]+.46*BodyFit.Shape[5],6.2,9.8);
        double Line=Wing.Distance*50.-Wing.Width*50.-Width-.92*FMath::Max(.0,Level);
        if(Peer.Valid && SideOn>.35 && FMath::Abs(Peer.Arm.Z-Shoulder.Z)<21.){
            // Share the discrepancy between the two shoulders. The symmetric
            // half-space remains the stable term if the other arm has just moved.
            const double Seam=FVector::DotProduct(Peer.Arm-Origin,N)-Width-7.6;
            Line+=.31*FMath::Clamp(Seam-Line,-5.,5.);
        }
        const double Span=FVector::DotProduct(Shoulder-Origin,N);
        const double Height=FMath::Max(25.,Shoulder.Z-At(Lumbar).Z);
        const double LeanDemand=FMath::Clamp((FMath::Clamp(Line,16.,23.5)-Span)/Height,-.18,.155);
        const double Target=FMath::Max(Pressure,double(Wing.Guard)*FMath::SmoothStep(20.,25.,Span));
        Roll-=Sign*SideOn*LeanDemand*Target;
        Balance+=Target*SideOn;
        Twist+=Sign*(.12+.086*Wing.Impact)*Pressure*(1.-SideOn*.59)*
            (Wing.Kind==Channel::Cover?-1.:1.);
        Duck=FMath::Max(Duck,Pressure*(.038+.065*FMath::Max(0.,Level)));
        if(Peer.Valid && !InFlight){
            const FVector HeadGap=Peer.Skull-At(Neck);
            const double Avoid=1.-FMath::SmoothStep(18.,32.,HeadGap.Size2D());
            Roll+=Sign*Avoid*.074*Wing.Guard;
        }
    }
    if(!InFlight){
        Roll=FMath::Clamp(Roll/FMath::Max(1.,Balance),-.186,.186);
        const double Yaw=FMath::Clamp(Twist,-.16,.16);
        BendJoint(Lumbar,FVector::RightVector,Roll*.61);
        BendJoint(Chest,FVector::RightVector,Roll*.39);
        BendJoint(Neck,FVector::RightVector,-Roll*.89);
        BendJoint(Lumbar,FVector::ForwardVector,-Duck-.042*Both);
        BendJoint(Neck,FVector::ForwardVector,Duck*.76+.039*Load);
        BendJoint(Chest,FVector::UpVector,Yaw);
        BendJoint(Neck,FVector::UpVector,-Yaw*.60);
        Update(Lumbar);
    }
    for(int S=0;S<2;++S){
        const auto& Wing=Bands.Sides[S];
        if(Wing.Guard<.001f)continue;
        const auto& Peer=Contact.Other[S];
        const int Hand=Bone(S?TEXT("hand_r"):TEXT("hand_l"));
        if(Hand<1)continue;
        const int Elbow=Ref.GetParentIndex(Hand),Arm=Arms[S];
        const int Clav=Ref.GetParentIndex(Arm);
        if(Elbow<1 || Ref.GetParentIndex(Elbow)!=Arm || Clav<1)continue;
        const double SideSign=S?1.:-1.;
        const FVector Out=RightAxis*SideSign;
        const FVector N(Wing.Normal.X,Wing.Normal.Y,0.);
        const double Across=FVector::DotProduct(Out,N);
        const double Square=1.-FMath::SmoothStep(.28,.78,Across);
        const double FrontBack=FVector::DotProduct(Front,N);
        const double Guard=FMath::Min(1.,Wing.Guard*(InFlight?1.27:1.));
        const double Brace=FMath::Clamp(Wing.Press+.49*Wing.Impact,0.,1.);
        const bool High=Wing.High;
        const double Lift=High?1.:-1.;
        const double Down=Wing.Kind==Channel::Low?1.:0.;
        // The higher shoulder brings its forearm up. Its counterpart protects
        // the waist instead, leaving room for both elbows to articulate.
        BendJoint(Clav,FVector::UpVector,SideSign*(.037+.072*Brace)*Guard);
        BendJoint(Clav,FVector::RightVector,SideSign*(-.053*Lift+.042*Brace)*Guard);
        Update(Clav);
        const double Width=FMath::Clamp(7.64+1.05*BodyFit.Shape[5],5.9,9.2);
        const double Axis=Wing.Distance*50.-Wing.Width*50.-(InFlight?2.71:.33);
        const double Base=FVector::DotProduct(At(Chest)-Origin,Out);
        const double Pocket=Base+20.7+1.7*BodyFit.Shape[0];
        const double Stride=Wing.Parallel && !InFlight?FMath::SmoothStep(1.7,4.6,double(Speed)):0.;
        const double Leg=Stride>.001 && Foot[S]>0 && Foot[1-S]>0 ?
            FMath::Clamp(FVector::DotProduct(At(Foot[S])-At(Foot[1-S]),Front)/68.,-1.,1.):0.;
        const double Screen=Stride*(Wing.BallSide?1.:.66);
        const double Tuck=FMath::Max(Pocket,FMath::Min(29.8,Axis-Width+1.35+2.1*Screen));
        const FVector Shoulder=At(Arm);
        const double Back=3.5+6.2*Square*FrontBack+4.1*Lift+Both+3.*Brace+
            Stride*Leg*(13.7-4.1*Brace);
        const double Up=FMath::Clamp(3.8+Lift*8.8+4.6*Brace+Down*3.+
            Stride*(2.7-8.5*Leg+1.9*SideSign),-12.,22.);
        auto Direct=[&](int RootJoint,int TipJoint,FVector Desired,double Radius,double Mix,bool Wrist){
            const FVector Start=At(RootJoint),Natural=At(TipJoint)-Start;
            const double Length=Natural.Size();
            if(Length<1.)return;
            FVector DesiredAxis=FMath::Lerp(Natural.GetSafeNormal(),Desired.GetSafeNormal(),FMath::Clamp(Mix,0.,1.));
            if(DesiredAxis.IsNearlyZero())return;
            FVector End=Start+DesiredAxis.GetSafeNormal()*Length;
            // Keep out of the opponent's actual upper arm, chest and head.
            // A single bounded correction avoids recursive elbow feedback.
            if(Peer.Valid && Wing.Distance<.95f){
                auto Avoid=[&](const FVector& A,const FVector& C,double Allowance){
                    const FVector V=C-A;
                    const double Ratio=FMath::Clamp(FVector::DotProduct(End-A,V)/FMath::Max(.01,V.SizeSquared()),0.,1.);
                    const FVector Delta=End-(A+V*Ratio);
                    const double Offset=Radius+Allowance-Delta.Size();
                    if(Offset>0.)End+=FMath::Min(6.4,Offset)*Guard*(Delta.GetSafeNormal()*.51-N*.49);
                };
                Avoid(Peer.Waist,Peer.Chest,15.4);
                Avoid(Peer.Arm,Peer.Elbow,6.1);
                Avoid(Peer.Elbow,Peer.Hand,4.9);
                Avoid(Peer.Skull,Peer.Skull,11.);
            }
            // Project onto a sphere cut by the common pressure plane. A bent
            // elbow is preferred to stretching the radius or shrinking the humerus.
            const double Toward=FVector::DotProduct(Start-Origin,N);
            const double Allow=FMath::Clamp(Axis-Radius-Toward,-.76*Length,.96*Length);
            const FVector Direction=(End-Start).GetSafeNormal();
            const double Original=FVector::DotProduct(Direction,N)*Length;
            const double Cap=FMath::Lerp(Original,FMath::Min(Allow,Original),Guard);
            if(Cap<Original-.001){
                FVector Flat=FVector::VectorPlaneProject(Direction,N).GetSafeNormal();
                if(Flat.IsNearlyZero())Flat=Wrist?FVector::UpVector:-FVector::UpVector;
                End=Start+N*Cap+Flat*FMath::Sqrt(FMath::Max(0.,Length*Length-Cap*Cap));
            }
            if((End-Start).SizeSquared()>1.)Aim(RootJoint,TipJoint,World.InverseTransformPosition(End));
        };
        const double Outside=Tuck-FVector::DotProduct(Shoulder-Origin,Out);
        Direct(Arm,Elbow,Out*Outside-Front*Back-FVector::UpVector*(26.-2.3*Lift),
            Width-.8,InFlight?.89*Guard:Guard*(.54+.30*Brace+.12*Square),false);
        B[Hand]=Local[Hand]*B[Elbow];
        const double Fold=FMath::Clamp(Tuck-6.7-2.2*Brace+3.2*Both+6.7*Screen,Base+10.,Base+24.5);
        const double Inward=Fold-FVector::DotProduct(At(Elbow)-Origin,Out);
        Direct(Elbow,Hand,Out*Inward+Front*(24.-7.8*Square*FrontBack)+FVector::UpVector*Up,
            5.85+5.3*Square,Guard*(.65+.27*Brace+.08*Square),true);
        BendJoint(Hand,FVector::RightVector,SideSign*Guard*(.076*Lift+.12*Brace));
        Update(Hand);
        // Partial finger flex follows the load, not the ball animation. Vary
        // the knuckles from index to little finger and leave the thumb free.
        if(Guard>.08 && !InFlight && Detail<=1){
            const int IndexBone=Bone(S?TEXT("index_01_r"):TEXT("index_01_l"));
            const int SmallBone=Bone(S?TEXT("pinky_01_r"):TEXT("pinky_01_l"));
            if(IndexBone>0 && SmallBone>0){
                const FVector CurlAxis=(B[SmallBone].GetLocation()-B[IndexBone].GetLocation()).GetSafeNormal()*SideSign;
                const double Curl=Guard*FMath::Clamp(.115+.068*Brace+.043*Stride-.034*Leg,.06,.27);
                if(!CurlAxis.IsNearlyZero()){
                    const int Knuckles[]={IndexBone,Bone(S?TEXT("middle_01_r"):TEXT("middle_01_l")),
                        Bone(S?TEXT("ring_01_r"):TEXT("ring_01_l")),SmallBone};
                    for(int Digit=0;Digit<4;++Digit){
                        const int Joint=Knuckles[Digit];
                        if(Joint<=0)continue;
                        BendJoint(Joint,CurlAxis,Curl*(.68+.08*Digit));
                        if(Joint+1<B.Num() && Ref.GetParentIndex(Joint+1)==Joint)
                            BendJoint(Joint+1,CurlAxis,Curl*(.77+.13*Digit));
                    }
                    Update(Hand);
                }
            }
        }
    }
};
