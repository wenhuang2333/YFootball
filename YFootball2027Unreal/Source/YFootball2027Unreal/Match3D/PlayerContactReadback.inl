#if WITH_EDITOR
// Store joint-to-world skin bases after IK, not an illustration of the input
// clip. The offline triangle query can reconstruct just the requested frames.
bool AFootballPlayerActor::WriteContactPose(FArchive& Ar,int32 Course,int32 FrameIndex,int32 Slot,bool TraceNames) const
{
    if(!Athlete || Detail<0 || !Performance.Observed)return false;
    const auto& Rig=Performance.Binding;
    const auto& Bones=Athlete->GetComponentSpaceTransforms();
    if(Bones.Num()!=Rig.Joints.Num() || Rig.Joints.IsEmpty())return false;
    const FTransform Model=Athlete->GetComponentTransform();
    TArray<float,TInlineAllocator<720>> Row;
    const auto Vector=[&](const FVector& V){Row.Add(float(V.X));Row.Add(float(V.Y));Row.Add(float(V.Z));};
    Vector(GetActorLocation());
    Row.Add(float(GetActorRotation().Yaw));Row.Add(float(Locked[0]));Row.Add(float(Locked[1]));
    Row.Add(Performance.Flinch);Row.Add(Performance.GazeYaw);
    const bool EmitBasis=TraceNames || (Course<100 && FrameIndex==0 && Slot==(Course==12?5:0));
    FString Names;
    const auto& T=Performance.Contest;
    for(const auto& S:T.Interaction.Sides){
        Row.Add(float(S.Rival));Row.Add(S.Guard);Row.Add(S.Press);Row.Add(S.Impact);
    }
    Row.Add(float(T.Interaction.Event.Part));Row.Add(float(T.Interaction.Event.Why));Row.Add(T.Interaction.Event.Age);
    Row.Add(Performance.Frame);Row.Add(T.Frame);Row.Add(T.Weight);
    for(int32 Track=0;Track<int32(UE_ARRAY_COUNT(Rig.ByTrack[0]));++Track){
        const int32 I=Rig.ByTrack[0][Track];
        if(!Bones.IsValidIndex(I))return false;
        const auto& J=Rig.Joints[I];
        if(J.Track[0]!=Track || J.BindScale.GetAbsMin()<UE_SMALL_NUMBER)return false;
        if(EmitBasis)Names+=Athlete->GetBoneName(I).ToString()+TEXT(",");
        Vector(Model.TransformPosition(Bones[I].GetLocation()));
        for(FVector Axis:{FVector::ForwardVector,FVector::RightVector,FVector::UpVector}){
            Vector(Model.TransformVector(Bones[I].TransformVector(J.Bind.UnrotateVector(Axis)/J.BindScale)));
        }
    }
    static const FName Channels[]={
        TEXT("MT_ShoulderWidth"),TEXT("MT_ChestDepth"),TEXT("MT_WaistGirth"),TEXT("MT_ThighMuscle"),
        TEXT("MT_CalfMuscle"),TEXT("MT_ArmMuscle"),TEXT("Cloth_DampDrape"),TEXT("Cloth_WaistTension"),
        TEXT("Cloth_ShortDrive_l"),TEXT("Cloth_ShortDrive_r"),TEXT("Cloth_HipPull_l"),TEXT("Cloth_HipPull_r"),
        TEXT("PSD_ElbowLoad_l"),TEXT("PSD_ElbowLoad_r"),TEXT("PSD_ScapulaGlide_l"),TEXT("PSD_ScapulaGlide_r"),
        TEXT("PSD_HipSplit_Block_l"),TEXT("PSD_HipSplit_Block_r"),TEXT("PSD_HipFlex_HighKick_l"),TEXT("PSD_HipFlex_HighKick_r"),
        TEXT("PSD_QuadDrive_l"),TEXT("PSD_QuadDrive_r"),TEXT("PSD_CalfLoad_l"),TEXT("PSD_CalfLoad_r"),
        TEXT("PSD_KneeFlex_Sprint_l"),TEXT("PSD_KneeFlex_Sprint_r"),TEXT("PSD_ShoulderUp_GKDive_l"),TEXT("PSD_ShoulderUp_GKDive_r")};
    for(const auto& K:Channels){
        const FName* Key=Face.Channels.Find(K);
        Row.Add(Key?Athlete->GetMorphTarget(*Key):0.f);
        if(EmitBasis)Names+=K.ToString()+TEXT(",");
    }
    if(Course>=22 && Course<26){
        const auto& Line=Performance.Line;
        UE_LOG(LogTemp,Display,TEXT("WallMember %d %d %d %d %d %d %d %.5f %.5f %.5f %.5f"),
            Course,FrameIndex,Slot,Line.Slot,int(Performance.WallChosen),int(Line.Base),Line.Hit,
            Line.Frame,Line.GuardFrame,Line.Recoil,Line.Hush);
    }
    if(!Names.IsEmpty())UE_LOG(LogTemp,Display,TEXT("ContactBasis %d %s"),Course,*Names);
    if(Course<100 && Performance.SharedContact && FrameIndex%3==0 &&
       (T.Interaction.Event.Part!=PlayerContact::Role::None || T.Interaction.Guard()>.02f)){
        auto Current=[&](FName Id){
            const auto* Channel=Face.Channels.Find(Id);
            return Channel?Athlete->GetMorphTarget(*Channel):-1.f;
        };
        auto Extra=[&](FName Id){
            const auto* Channel=Face.EyeKeys.Find(Id);
            return Groom && Channel?Groom->GetMorphTarget(*Channel):-1.f;
        };
        UE_LOG(LogTemp,Display,TEXT("ContactFace %d %d %d %d %.6f %.6f %.6f %.6f %.6f %.6f %.6f %.6f %.6f %.6f"),
            Course,FrameIndex,Slot,int(T.Interaction.Event.Part),
            Current(TEXT("Blink_l")),Current(TEXT("Blink_r")),Current(TEXT("Impact_Squint")),Current(TEXT("BrowLift_l")),
            Current(TEXT("BrowLift_r")),Current(TEXT("Jaw_Breath")),Current(TEXT("Nostril_Flare")),
            Current(TEXT("Cloth_WaistTension")),Extra(TEXT("FS_Press")),Extra(TEXT("FS_Exhale")));
    }
    int32 Header[]={Course,FrameIndex,Slot,Detail,Row.Num()};
    Ar.Serialize(Header,sizeof(Header));
    Ar.Serialize(Row.GetData(),Row.Num()*sizeof(float));
    return !Ar.IsError();
}
#endif
