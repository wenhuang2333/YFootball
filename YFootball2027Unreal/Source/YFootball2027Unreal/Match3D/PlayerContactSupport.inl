// Included after the two-link IK solve. Resolve the *blended* pose. A
// precomputed take can be clear at both endpoints and still lose its footing
// half way between the incoming sprint and the planted slide.
const auto ProtectSoles=[&](){
    if(!Performance.SharedContact || Strike || Keeper || Performance.Throwing ||
       P.SkillTimer>0.f || Performance.Trapping || Performance.Air.Winner ||
       (!Performance.Contest.InUse() && Transition<=0.f && !Performance.Clip) ||
       (Performance.OnCue && !Performance.Contest.Full))return;
    const auto& Joints=Performance.Binding.Joints;
    if(Joints.Num()!=B.Num() || Foot[0]<=0 || Foot[1]<=0)return;
    for(int S=0;S<2;++S){
        const int Ankle=Foot[S],Shin=Ref.GetParentIndex(Ankle);
        const int Front=Bone(S?TEXT("ball_r"):TEXT("ball_l"));
        if(Shin<=0 || Front<=0)continue;
        const FVector Location=World.TransformPosition(B[Ankle].GetLocation());
        if(Location.Z>39.)continue;
        ContactGround::Plane Planes[3];
        const int Chain[3]={Shin,Ankle,Front};
        for(int K=0;K<3;++K){
            const auto& J=Joints[Chain[K]];
            if(J.BindScale.GetAbsMin()<UE_SMALL_NUMBER)return;
            const auto& T=B[Chain[K]];
            const auto Z=[&](FVector V){
                return World.TransformVector(T.TransformVector(J.Bind.UnrotateVector(V)/J.BindScale)).Z;
            };
            Planes[K]={Z(FVector::ForwardVector),Z(FVector::RightVector),Z(FVector::UpVector),
                World.TransformPosition(T.GetLocation()).Z};
        }
        const double Height=ContactGround::Low(S,Planes);
        if(Height<.018){
            const double Up=FMath::Min(.085-Height,39.);
            Solve(Ankle,B[Ankle].GetLocation()+World.InverseTransformVector(FVector(0.,0.,Up)));
        }
    }
};
