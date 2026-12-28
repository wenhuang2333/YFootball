// Referee-specific rig layers. Signal directions and rest meshes are made by
// Tools/Referee54/officials.py. Ball interaction stays entirely in SimCore.
#include "Match3D/FootballPlayerActor.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace OfficialArt
{
    struct FPart
    {
        FName Bone;
        TArray<FVector> Points;
        TArray<int32> Indices;
        TArray<FVector> Normals;
        TArray<FColor> Colours;
    };
    struct FGesture
    {
        FVector Upper,Lower,Pole;
    };
    struct FUniform
    {
        TArray<FPart> Parts;
        TMap<FName,FGesture> Poses;
        bool Load()
        {
            FString Data;
            if (!FFileHelper::LoadFileToString(Data,*(FPaths::ProjectContentDir()/TEXT("PlayerPerformance/Officials.json")))) return false;
            TSharedPtr<FJsonObject> Table;
            if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Data),Table) || !Table ||
                Table->GetIntegerField(TEXT("version"))!=1) return false;
            for (const auto& Entry:Table->GetObjectField(TEXT("poses"))->Values)
            {
                const auto& V=Entry.Value->AsArray();
                if (V.Num()!=9) return false;
                // Convert anatomical right, forward, up into skeletal mesh space.
                auto Direction=[&](int32 I) {return FVector(-V[I]->AsNumber(),V[I+1]->AsNumber(),V[I+2]->AsNumber()).GetSafeNormal();};
                Poses.Add(FName(*Entry.Key),FGesture{Direction(0),Direction(3),Direction(6)});
            }
            for (const auto& Field:Table->GetArrayField(TEXT("parts")))
            {
                const auto& J=Field->AsObject();
                auto& Part=Parts.AddDefaulted_GetRef();
                Part.Bone=FName(*J->GetStringField(TEXT("bone")));
                TArray<FColor> Palette;
                for (const auto& Swatch:J->GetArrayField(TEXT("colors")))
                    Palette.Add(FLinearColor::FromSRGBColor(FColor::FromHex(Swatch->AsString())).ToFColor(false));
                const auto& XYZ=J->GetArrayField(TEXT("xyz"));
                const auto& Faces=J->GetArrayField(TEXT("faces"));
                if (XYZ.Num()%3 || Faces.Num()%4 || !Faces.Num()) return false;
                TArray<FVector> V;
                for (int32 I=0; I<XYZ.Num(); I+=3)
                    V.Emplace(XYZ[I]->AsNumber(),XYZ[I+1]->AsNumber(),XYZ[I+2]->AsNumber());
                for (int32 I=0; I<Faces.Num(); I+=4)
                {
                    const int32 A=int32(Faces[I]->AsNumber()), B=int32(Faces[I+1]->AsNumber());
                    const int32 C=int32(Faces[I+2]->AsNumber()), P=int32(Faces[I+3]->AsNumber());
                    if (!V.IsValidIndex(A) || !V.IsValidIndex(B) || !V.IsValidIndex(C) || !Palette.IsValidIndex(P)) return false;
                    const auto N=FVector::CrossProduct(V[C]-V[A],V[B]-V[A]).GetSafeNormal();
                    for (int32 Idx:{A,B,C})
                    {
                        Part.Indices.Add(Part.Points.Num());
                        Part.Points.Add(V[Idx]);
                        Part.Normals.Add(N);
                        Part.Colours.Add(Palette[P]);
                    }
                }
            }
            return Parts.Num()==5 && Parts[3].Bone==TEXT("flag") && Parts.Last().Bone==TEXT("board") && Poses.Contains(TEXT("Board")) && Poses.Contains(TEXT("Standby"));
        }
    };
    // No process-lifetime ownership. Only the four actors on the field
    // retain the parsed kit, including when two PIE worlds coexist.
    TWeakPtr<const FUniform> Current;
    TSharedPtr<const FUniform> Shared()
    {
        if (auto Existing=Current.Pin()) return Existing;
        auto Data=MakeShared<FUniform>();
        if (!Data->Load())
        {
            UE_LOG(LogTemp,Error,TEXT("Unable to load field officials from PlayerPerformance/Officials.json"));
            return nullptr;
        }
        Current=Data;
        return Data;
    }
    using S=YSim::Laws::Signal;
    FName Animation(S Cue)
    {
        switch(Cue)
        {
        case S::Goal: return TEXT("RefGoal");
        case S::Penalty: return TEXT("RefSpot");
        case S::Yellow: return TEXT("RefYellow");
        case S::Red: return TEXT("RefRed");
        case S::Direct: case S::Indirect: case S::GoalKick: case S::Corner: case S::Throw:
        case S::Whistle: case S::End: return TEXT("RefWhistle");
        default: return NAME_None;
        }
    }
    // Upload just the illuminated segments on a number change. Both
    // faces must be readable from their respective sides of the sideline.
    void Display(UProceduralMeshComponent& Part,int32 Code)
    {
        if (Code<=0) { if (Part.GetNumSections()>1) Part.ClearMeshSection(1); return; }
        TArray<FVector> Points, Normals;
        TArray<int32> Indices;
        TArray<FColor> Lamp;
        const FColor Red(255,8,4),Green(47,255,42),Yellow(255,218,12);
        for (int32 Side:{-1,1})
        {
            const auto Bar=[&](double X,double Z,double W,double H,FColor Tone)
            {
                const int32 First=Points.Num();
                for (int32 I=0;I<4;++I)
                {
                    Points.Add(FVector(Side*(X+((I==1 || I==2)?W:-W)),Side*2.30,Z+(I>1?H:-H)));
                    Lamp.Add(Tone); Normals.Add(FVector(0,Side,0));
                }
                for (int32 J:{0,1,2,2,3,0}) Indices.Add(First+J);
            };
            const auto Digit=[&](double X,int32 Value,FColor Tone)
            {
                const uint8 Mask[]={63,6,91,79,102,109,125,7,127,111};
                const uint8 Segments=Mask[Value%10];
                for (int32 I=0;I<7;++I)
                {
                    if (!(Segments&(1<<I))) continue;
                    const bool Horizontal=I==0 || I==3 || I==6;
                    const double DX=Horizontal?0.:(I==1 || I==2?4.26:-4.26);
                    const double Z=I==0?26.4:I==3?9.8:I==6?18.1:I==1 || I==5?22.25:13.95;
                    Bar(X+DX,Z,Horizontal?3.85:1.06,Horizontal?1.03:3.14,Tone);
                }
            };
            const int32 Out=Code/100, In=Code%100;
            if (Out>0)
            {
                if (Out>9) Digit(-19.,Out/10,Red);
                Digit(Out>9?-7.:-13.,Out%10,Red);
            }
            else
            {
                Bar(-13.,18.1,5.95,1.27,Yellow);
                Bar(-13.,18.1,1.27,6.14,Yellow);
            }
            if (In>9) Digit(7.,In/10,Out?Green:Yellow);
            Digit(In>9?19.:13.,In%10,Out?Green:Yellow);
        }
        Part.CreateMeshSection(1,Points,Indices,Normals,{},Lamp,{},false);
        Part.SetMaterial(1,Part.GetMaterial(0));
    }

    FName Control(S Cue)
    {
        switch (Cue)
        {
        case S::Advantage: return TEXT("Advantage");
        case S::Indirect: return TEXT("Indirect");
        case S::Corner: case S::Penalty: return TEXT("Corner");
        case S::Beckon: case S::Goal: case S::Direct: case S::Throw: case S::GoalKick: return TEXT("Direct");
        case S::Count: return TEXT("Count");
        case S::Drop: return TEXT("Drop");
        case S::Offside: return TEXT("Offside");
        case S::Near: return TEXT("Near");
        case S::Middle: return TEXT("Middle");
        case S::Far: return TEXT("Far");
        case S::FlagThrow: return TEXT("FlagThrow");
        case S::FlagGoalKick: return TEXT("FlagGoalKick");
        case S::FlagCorner: return TEXT("FlagCorner");
        case S::FlagSub: return TEXT("FlagSub");
        case S::Board: return TEXT("Board");
        case S::VideoReview: return TEXT("VideoReview");
        default: return NAME_None;
        }
    }
}

bool AFootballPlayerActor::HasOfficialRig()
{
    return OfficialArt::Current.IsValid();
}

void AFootballPlayerActor::EndPlay(const EEndPlayReason::Type Reason)
{
    AppearanceWarmup.Reset();
    OfficialRig.Reset();
    Super::EndPlay(Reason);
}

// One set of reference geometry and poses is shared by all four officials.
void AFootballPlayerActor::FitOfficial(int32 Role,FLinearColor Colour)
{
    OfficialRole=Role;
    OfficialState={}; FlagAxis=FVector::DownVector; FlagCross=FVector::ForwardVector;
    GestureBlend=0; FlagLeft=false;
    for (auto& Arm:OfficialArm) for (auto& Joint:Arm) Joint=FVector::ZeroVector;
    StopPresentation();
    const FName Profiles[]={TEXT("look_05"),TEXT("look_09"),TEXT("look_02"),TEXT("look_12")};
    ConfigureAppearance(0,false,Role==0?1.81f:Role==1?1.77f:1.83f,Role==1?70.f:74.f,Colour,FLinearColor(.009f,.018f,.03f));
    // Reuse the authored fabric and outsole at every LOD. White socks and
    // orange toe caps in the player meshes have their own vertex dyes.
    if (Athlete && !Variants.IsEmpty())
    {
        auto Dye=[&](FName Slot,const TCHAR* Path) -> UMaterialInstanceDynamic* {
            const int32 Id=Athlete->GetMaterialIndex(Slot);
            if (Id==INDEX_NONE) return nullptr;
            auto* Source=LoadObject<UMaterialInterface>(nullptr,Path);
            return Source?Athlete->CreateDynamicMaterialInstance(Id,Source):nullptr;
        };
        auto* Shirt=Dye(TEXT("Kit"),TEXT("/Game/MatchPlayers/Performance/M_60_OfficialKit.M_60_OfficialKit"));
        auto* Shoe=Dye(TEXT("Boot"),TEXT("/Game/MatchPlayers/Performance/M_60_OfficialBoot.M_60_OfficialBoot"));
        if (Shirt)
        {
            Uniform=Shirt;
            Uniform->SetVectorParameterValue(TEXT("Club"),Colour);
        }
        if (Shoe)
        {
            Shoe->SetVectorParameterValue(TEXT("Upper"),FLinearColor(.016f,.023f,.035f));
            LookMaterials.Add(TEXT("Boot"),Shoe);
        }
#if WITH_EDITOR
        UE_LOG(LogTemp,Display,TEXT("Uniform60 role=%d shirt=%d boot=%d"),Role,int(Shirt!=nullptr),int(Shoe!=nullptr));
#endif
    }
    // The officials have explicit styles, independent of player IDs.
    // Queue the near as well as far hair before the first camera cut.
    WarmLook(0,22+Role,Profiles[Role]);
    SetPerformanceProfile(Profiles[Role]);
    SetPresentationNumber(0);
    if (!OfficialKit.IsEmpty() || !Athlete || Variants.IsEmpty()) return;
    auto* Material=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/MatchPlayers/Performance/M_36_Equipment.M_36_Equipment"));
    if (!Material) return;
    OfficialRig=OfficialArt::Shared();
    if (!OfficialRig) return;
    const auto& Source=*OfficialRig;
    for (const auto& Part:Source.Parts)
    {
        const bool IsFlag=Part.Bone==TEXT("flag");
        const bool IsBoard=Part.Bone==TEXT("board");
        if ((IsFlag && (Role==0 || Role==3)) || (IsBoard && Role!=3)) continue;
        FTransform Bind=FTransform::Identity;
        if (!IsFlag && !IsBoard)
        {
            int32 Id=Athlete->GetBoneIndex(Part.Bone);
            if (Id==INDEX_NONE) { UE_LOG(LogTemp,Error,TEXT("Missing official socket %s"),*Part.Bone.ToString());return; }
            for (; Id!=INDEX_NONE; Id=Variants[0]->GetRefSkeleton().GetParentIndex(Id))
                Bind=Bind*Athlete->GetRefPoseTransform(Id);
        }
        if (Part.Bone==TEXT("head"))
            EarLocal=Bind.InverseTransformPosition(FVector(-9.83,1.61,165.08));
        auto* Item=NewObject<UProceduralMeshComponent>(this);
        Item->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Item->SetGenerateOverlapEvents(false);
        Item->SetCanEverAffectNavigation(false);
        Item->SetVisibleInRayTracing(false);
        Item->SetCastShadow(IsFlag || IsBoard);
        Item->SetupAttachment(RootScene);
        OfficialKit.Add(Item);
        OfficialSockets.Add(Part.Bone);
        Item->RegisterComponent();
        // Only local coordinates are uploaded. Movement requires just one
        // transform per socket, no vertex upload during a running match.
        auto Points=Part.Points,Normals=Part.Normals;
        for (auto& P:Points) P=Bind.InverseTransformPosition(P);
        for (auto& N:Normals) N=Bind.InverseTransformVectorNoScale(N);
        Item->CreateMeshSection(0,Points,Part.Indices,Normals,{},Part.Colours,{},false);
        Item->SetMaterial(0,Material);
    }
    UE_LOG(LogTemp,Display,TEXT("Crew54 role=%d parts=%d poses=%d identity=%s shirt=%s"),
        Role,OfficialKit.Num(),Source.Poses.Num(),*Profiles[Role].ToString(),*Colour.ToString());
}

void AFootballPlayerActor::SyncOfficial(const YSim::Laws::Official& State,FVector BallAt,float Dt)
{
    using S=YSim::Laws::Signal;
    const bool Changed=State.Cue!=OfficialState.Cue || State.Gesture!=OfficialState.Gesture;
    if (Changed)
    {
        const FName Motion=OfficialArt::Animation(State.Gesture);
        StopPresentation();
        if (!Motion.IsNone())
        {
            const bool Card=State.Gesture==S::Yellow || State.Gesture==S::Red;
            const float Speed=Card?1.24f:1.f;
            PlayPresentation(Motion,false,Speed,State.Age*Speed/60.f);
        }
#if WITH_EDITOR
        if (FParse::Param(FCommandLine::Get(),TEXT("StadiumSeason")) && State.Gesture!=S::None)
            UE_LOG(LogTemp,Display,TEXT("Gesture54 role=%d step=%d cue=%u signal=%d clip=%s arms=%s location=%.2f,%.2f"),
                OfficialRole,State.Age,State.Cue,int(State.Gesture),*Motion.ToString(),
                *OfficialArt::Control(State.Gesture).ToString(),State.Pos.X,State.Pos.Y);
#endif
    }
    OfficialState=State;
    LiveBall=BallAt;
    YSim::FSimPlayer P;
    P.Index=22+OfficialRole;
    P.Profile.Id=0; P.Profile.Agility=82; P.Stamina=96;
    P.Pos=State.Pos;P.Vel=State.Vel;
    P.FacingYawRad=State.Yaw;
    P.StridePhase=State.Stride;
    P.AnimState=P.Vel.Len2D()>.38f?YSim::EActionAnim::Jog:YSim::EActionAnim::Idle;
    SyncFromSim(P,false,false,Dt);
}


void AFootballPlayerActor::OfficialPose(TArray<FTransform>& Bones,float Dt)
{
    using S=YSim::Laws::Signal;
    if (!OfficialRig) return;
    const auto& Art=*OfficialRig;
    const auto& State=OfficialState;
    const S Signal=State.Gesture;
    const auto* Standby=Art.Poses.Find(TEXT("Standby"));
    if (!Standby || Detail<0) return;
    const auto* Key=Art.Poses.Find(OfficialArt::Control(Signal));
    const bool Assistant=OfficialRole==1 || OfficialRole==2;
    const bool Fourth=OfficialRole==3;
    const bool Horizontal=Signal==S::FlagSub;
    const bool Screen=Signal==S::VideoReview && OfficialRole==0;
    const bool Both=Fourth || Horizontal || Signal==S::Advantage || Screen;
    const bool FromHigh=Signal==S::Near || Signal==S::Middle || Signal==S::Far;
    const bool Raised=Fourth || Signal==S::Offside || Signal==S::Indirect || Horizontal || Signal==S::Count;
    const bool ChangeHands=Signal==S::FlagThrow || Signal==S::FlagCorner || Signal==S::FlagGoalKick;
    if (Assistant && ChangeHands && State.Age<8)
    {
        const auto To=State.Target-State.Pos;
        FlagLeft=FVector::DotProduct(GetActorRightVector(),FVector(To.X,To.Y,0))<0.;
    }
    if (Assistant && (Signal==S::Offside || Horizontal)) FlagLeft=false;
    const float Start=OfficialArt::Animation(Signal).IsNone()?0.f:12.f;
    float Shape=Key?FMath::SmoothStep(Start,Start+17.f,float(State.Age)):0.f;
    if (FromHigh) Shape=1.f;
    if (Signal!=S::Offside && Signal!=S::Indirect) Shape*=FMath::SmoothStep(0.f,14.f,float(State.Hold));
    if (Signal==S::Drop) Shape*=1.f-FMath::SmoothStep(142.f,159.f,float(State.Age));
    GestureBlend=FMath::FInterpConstantTo(GestureBlend,Shape,Dt,7.6f);
    const auto& Skeleton=Variants[Detail]->GetRefSkeleton();
    // Solve in component space. Rotate each descendant about the real joint,
    // preserving skinning, palm offsets, arm lengths and the original foot plant.
    auto Turn=[&](int32 Joint,FQuat Delta)
    {
        const FVector Pivot=Bones[Joint].GetLocation();
        for (int32 I=Joint; I<Bones.Num(); ++I)
        {
            int32 Parent=I;
            while (Parent>Joint) Parent=Skeleton.GetParentIndex(Parent);
            if (Parent!=Joint) continue;
            Bones[I].SetLocation(Pivot+Delta.RotateVector(Bones[I].GetLocation()-Pivot));
            Bones[I].SetRotation((Delta*Bones[I].GetRotation()).GetNormalized());
        }
    };
    auto Aim=[&](int32 Root,int32 Child,FVector Target,float Weight)
    {
        if (!Bones.IsValidIndex(Root) || !Bones.IsValidIndex(Child) || Target.IsNearlyZero()) return;
        const auto Axis=(Bones[Child].GetLocation()-Bones[Root].GetLocation()).GetSafeNormal();
        const auto Delta=FQuat::FindBetweenNormals(Axis,Target);
        Turn(Root,FQuat::Slerp(FQuat::Identity,Delta,double(Weight)).GetNormalized());
    };
    if (State.Observing && !Screen)
    {
        // The head can hold the incident in view while the hips travel. Use
        // two links, with a short nod during actual crew communication.
        const float Yaw=FMath::Clamp(FMath::UnwindRadians(State.EyeYaw-State.Yaw),-1.21f,1.21f);
        const float Pitch=FMath::Clamp(State.Pitch,-.48f,.22f);
        const auto TurnHeadBone=[&](FName Name,double Portion)
        {
            const int32 Bone=Athlete->GetBoneIndex(Name);
            if (!Bones.IsValidIndex(Bone)) return;
            Turn(Bone,FQuat(FVector::UpVector,double(Yaw)*Portion)*
                FQuat(FVector::ForwardVector,double(Pitch)*Portion));
        };
        TurnHeadBone(TEXT("neck_01"),.39); TurnHeadBone(TEXT("head"),.61);
    }
    const bool Card=Signal==S::Yellow || Signal==S::Red;
    const bool Pipe=Signal==S::Whistle || Signal==S::Goal || Signal==S::Penalty || Signal==S::Indirect;
    const bool Pointing=Signal==S::Penalty || Signal==S::Corner || Signal==S::Direct ||
        Signal==S::Throw || Signal==S::GoalKick || Signal==S::Goal;
    // Keep the authored wrist and prop tracks. Finger flexion is applied to
    // the two actual phalanges on close LODs only, never to an adjacent bone.
    auto Fingers=[&](int32 Side,int32 Hand,const FVector& Direction,float Amount)
    {
        if (Detail>1 || Amount<.01f || !Bones.IsValidIndex(Hand)) return;
        static const FName Roots[2][5]={
            {TEXT("index_01_l"),TEXT("middle_01_l"),TEXT("ring_01_l"),TEXT("pinky_01_l"),TEXT("thumb_01_l")},
            {TEXT("index_01_r"),TEXT("middle_01_r"),TEXT("ring_01_r"),TEXT("pinky_01_r"),TEXT("thumb_01_r")}};
        const auto Centre=Bones[Hand].TransformPosition(Palm[Side]);
        const auto Along=Direction.GetSafeNormal();
        const bool Counting=Signal==S::Count;
        for (int32 J=0;J<5;++J)
        {
            const int32 StartBone=Athlete->GetBoneIndex(Roots[Side][J]);
            if (StartBone<0 || !Bones.IsValidIndex(StartBone+2) ||
                Skeleton.GetParentIndex(StartBone+1)!=StartBone || Skeleton.GetParentIndex(StartBone+2)!=StartBone+1) continue;
            // Last second is the index finger. The thumb closes first.
            const bool Straight=Counting?J<State.Fingers:Pointing && Side==1 && J==0;
            const bool Pinch=(Card || Side==0) && (J==0 || J==4);
            const auto Across=(Bones[StartBone].GetLocation()-Centre).GetSafeNormal();
            if (Straight)
            {
                const auto Axis=(Along+Across*(J==4?.60:.08)).GetSafeNormal();
                Aim(StartBone,StartBone+1,Axis,.83f*Amount);
                Aim(StartBone+1,StartBone+2,Axis,.85f*Amount);
            }
            else
            {
                const auto At=Centre+Along*(Pinch?3.4:1.0)+FVector(0,Pinch?1.4:.5,-.32);
                const auto Bend=(At-Bones[StartBone+1].GetLocation()).GetSafeNormal();
                Aim(StartBone+1,StartBone+2,Bend,(Pinch?.36f:.51f)*Amount);
            }
        }
    };
    if (!Assistant && !Fourth && !Screen)
    {
        if (Card)
        {
            const int32 Side=Performance.Mirrored?0:1;
            Fingers(Side,Athlete->GetBoneIndex(Side?TEXT("hand_r"):TEXT("hand_l")),
                FVector::UpVector,FMath::SmoothStep(10.f,23.f,float(State.Age))*FMath::SmoothStep(0.f,9.f,float(State.Hold)));
        }
        if (Pipe && State.Age<27)
        {
            const int32 Side=Performance.Mirrored?1:0;
            Fingers(Side,Athlete->GetBoneIndex(Side?TEXT("hand_r"):TEXT("hand_l")),FVector::UpVector,
                FMath::SmoothStep(2.f,9.f,float(State.Age))*(1.f-FMath::SmoothStep(17.f,27.f,float(State.Age))));
        }
        if (!Key && GestureBlend<.001f) return;
    }
    for (int32 Side=0; Side<2; ++Side)
    {
        const bool Left=Side==0;
        const bool Grip=Fourth || (Assistant && (Horizontal || Left==FlagLeft));
        if (!Both && !Grip && (Assistant || Left)) continue;
        const int32 Upper=Athlete->GetBoneIndex(Left?TEXT("upperarm_l"):TEXT("upperarm_r"));
        const int32 Lower=Athlete->GetBoneIndex(Left?TEXT("lowerarm_l"):TEXT("lowerarm_r"));
        const int32 Hand=Athlete->GetBoneIndex(Left?TEXT("hand_l"):TEXT("hand_r"));
        const int32 Middle=Athlete->GetBoneIndex(Left?TEXT("middle_01_l"):TEXT("middle_01_r"));
        if (Upper<0 || Lower<0 || Hand<0) continue;
        if (Screen)
        {
            // Touch the headset, then trace the four edges of the television
            // sign with both index fingers. Shoulder / elbow / hand pivots and
            // bone lengths come from this official's actual evaluated pose.
            const int32 Head=Athlete->GetBoneIndex(TEXT("head"));
            const int32 Other=Athlete->GetBoneIndex(Left?TEXT("upperarm_r"):TEXT("upperarm_l"));
            const int32 Tip=Athlete->GetBoneIndex(Left?TEXT("index_02_l"):TEXT("index_02_r"));
            if (!Bones.IsValidIndex(Head) || !Bones.IsValidIndex(Other)) continue;
            const double Age=State.Age;
            const auto Ease=[&](double A,double B){return FMath::SmoothStep(A,B,Age);};
            const double Sign=Left?1.:-1.;
            const double BoxWeight=Ease(36,58);
            const double Blend=(Left?BoxWeight:Ease(1,20))*(1.-Ease(133,150));
            if (Blend<.001) continue;
            const auto StartAt=Bones[Upper].GetLocation();
            const auto Elbow=Bones[Lower].GetLocation();
            const double Humerus=(StartAt-Elbow).Size();
            const double Forearm=(Bones[Hand].GetLocation()-Elbow).Size();
            if (Forearm<1. || Humerus<1.) continue;
            const auto Chest=(StartAt+Bones[Other].GetLocation())*.5;
            const double Open=Ease(59,83)-Ease(107,131);
            const double Down=Ease(83,107);
            const auto Forefinger=FVector(-Sign*.47,.63,.68-.28*Down).GetSafeNormal();
            const auto Panel=Chest+FVector(Sign*(9.+24.*Open),37.,8.-28.*Down);
            const auto Ear=Bones[Head].TransformPosition(EarLocal);
            const auto ToEar=FVector(.45,-.16,.92).GetSafeNormal();
            const auto Wrist=Left?Panel:FMath::Lerp(Ear-ToEar*13.8,Panel,BoxWeight);
            const auto Axis=(Wrist-StartAt).GetSafeNormal();
            const double Reach=FMath::Clamp((Wrist-StartAt).Size(),FMath::Abs(Humerus-Forearm)+.1,Humerus+Forearm-.1);
            const double Along=(Reach*Reach+Humerus*Humerus-Forearm*Forearm)/(2.*Reach);
            const auto Pole=FVector(Sign*.86,.4,-1.);
            const auto Away=(Pole-Axis*FVector::DotProduct(Pole,Axis)).GetSafeNormal();
            const auto UpperGoal=Axis*Along+Away*FMath::Sqrt(FMath::Max(0.,Humerus*Humerus-Along*Along));
            Aim(Upper,Lower,UpperGoal.GetSafeNormal(),float(Blend));
            Aim(Lower,Hand,(Axis*Reach-UpperGoal).GetSafeNormal(),float(Blend));
            const auto Point=Left?Forefinger:FMath::Lerp(ToEar,Forefinger,BoxWeight).GetSafeNormal();
            Aim(Hand,Tip,Point,float(Blend));
            // Straighten the index finger and lightly tuck the other three.
            // Some low-detail skeletons omit the distal phalanges.
            const auto Distal=[&](int32 Bone,FVector Direction,float Weight) {
                if (Bone>0 && Bones.IsValidIndex(Bone+1) && Skeleton.GetParentIndex(Bone+1)==Bone)
                    Aim(Bone,Bone+1,Direction,Weight);
            };
            Distal(Tip,Point,float(Blend));
            const auto Fold=(-.74*Point+FVector(.31*Sign,.12,-.65)).GetSafeNormal();
            Distal(Athlete->GetBoneIndex(Left?TEXT("middle_02_l"):TEXT("middle_02_r")),Fold,.68f*Blend);
            Distal(Athlete->GetBoneIndex(Left?TEXT("ring_02_l"):TEXT("ring_02_r")),Fold,.73f*Blend);
            Distal(Athlete->GetBoneIndex(Left?TEXT("pinky_02_l"):TEXT("pinky_02_r")),Fold,.68f*Blend);
            continue;
        }
        const auto& Goal=Key?*Key:*Standby;
        const float Weight=Grip?1.f:GestureBlend;
        auto Direction=[&](int32 Joint,FVector Want,FVector Base)
        {
            FVector V=Want;
            if (Grip)
            {
                if (Fourth) Base=Joint?FVector(.105,.91,-.66):FVector(-.16,.20,-1.);
                V=FMath::Lerp(Base,Want,double(GestureBlend));
                if (Raised) V.Y+=FMath::Sin(double(GestureBlend)*PI)*.95;
            }
            if (Signal==S::Beckon)
            {
                // A low, inward fold of the forearm reads differently from
                // pointing at a free kick. The hand faces the player returning.
                const double Fold=FMath::Square(FMath::Sin(PI*FMath::Clamp((double(State.Age)-8.)/26.,0.,1.)));
                V=Joint?FVector(.15,.91-.81*Fold,.06+.84*Fold):FVector(.47,.66,-.57);
            }
            if (Left) V.X=-V.X;
            // A restrained downward sweep marks each of the last five seconds.
            if (Signal==S::Count)
                V.Z-=.67*FMath::Square(FMath::Sin(PI*double(State.Age%60)/60.));
            auto& PreviousAim=OfficialArm[Side][Joint];
            if (PreviousAim.IsNearlyZero()) PreviousAim=V.GetSafeNormal();
            const FQuat Rotation=FQuat::FindBetweenNormals(PreviousAim,V.GetSafeNormal());
            PreviousAim=FQuat::Slerp(FQuat::Identity,Rotation,FMath::Min(1.,Dt*14./FMath::Max(.01,Rotation.GetAngle())))
                .RotateVector(PreviousAim).GetSafeNormal();
            return PreviousAim;
        };
        const auto Top=Direction(0,Goal.Upper,Standby->Upper);
        const auto Bottom=Direction(1,Goal.Lower,Standby->Lower);
        Aim(Upper,Lower,Top,Weight);
        Aim(Lower,Hand,Bottom,Weight);
        Aim(Hand,Middle,Bottom,Weight);
        if (!Assistant && !Fourth && !Left && (Pointing || Signal==S::Count))
            Fingers(Side,Hand,Bottom,Weight);
        if (Grip)
        {
            const int32 Thumb=Athlete->GetBoneIndex(Left?TEXT("thumb_01_l"):TEXT("thumb_01_r"));
            if (Bones.IsValidIndex(Thumb) && Bones.IsValidIndex(Middle))
            {
                const auto Inner=(Bones[Hand].TransformPosition(Palm[Side])-Bones[Middle].GetLocation()).GetSafeNormal();
                // Curl the second joints toward the palm. Thumb remains outside the handle.
                const FName Names[2][4]={{TEXT("index_02_l"),TEXT("middle_02_l"),TEXT("ring_02_l"),TEXT("pinky_02_l")},
                                         {TEXT("index_02_r"),TEXT("middle_02_r"),TEXT("ring_02_r"),TEXT("pinky_02_r")}};
                for (FName Name:Names[Side])
                {
                    const int32 Finger=Athlete->GetBoneIndex(Name);
                    if (Finger>0 && Bones.IsValidIndex(Finger+1) && Skeleton.GetParentIndex(Finger+1)==Finger)
                        Aim(Finger,Finger+1,Inner,.52f);
                }
            }
        }
    }
}

void AFootballPlayerActor::OfficialEquipment(float Dt)
{
    using S=YSim::Laws::Signal;
    if (!OfficialRig) return;
    const auto& Art=*OfficialRig;
    for (int32 I=0; I<OfficialKit.Num(); ++I)
    {
        auto* Part=OfficialKit[I].Get();
        const auto Bone=OfficialSockets[I];
        if (Bone==TEXT("board"))
        {
            const auto& D=OfficialState;
            const auto GripL=Athlete->GetSocketTransform(TEXT("hand_l")).TransformPosition(Palm[0]);
            const auto GripR=Athlete->GetSocketTransform(TEXT("hand_r")).TransformPosition(Palm[1]);
            const auto Bar=(GripR-GripL).GetSafeNormal();
            const auto Right=GetActorRightVector();
            const auto Axis=FVector::DotProduct(Bar,Right)>.88?Bar:Right;
            Part->SetWorldLocationAndRotation((GripL+GripR)*.5,
                FRotationMatrix::MakeFromXZ(Axis,FVector::UpVector).ToQuat());
            const int32 Code=D.Gesture==S::Board?D.BoardOut*100+D.BoardIn:0;
            if (Code!=DisplayedBoard)
            {
                DisplayedBoard=Code;
                OfficialArt::Display(*Part,Code);
#if WITH_EDITOR
                if (Code>0 && FParse::Param(FCommandLine::Get(),TEXT("StadiumSeason")))
                    UE_LOG(LogTemp,Display,TEXT("Board54 out=%d in=%d"),D.BoardOut,D.BoardIn);
#endif
            }
            continue;
        }
        if (Bone!=TEXT("flag"))
        {
            if (Part->IsVisible()!=(Detail<2)) Part->SetVisibility(Detail<2);
            if (Detail<2) Part->SetWorldTransform(Athlete->GetSocketTransform(Bone));
            continue;
        }
        const auto& State=OfficialState;
        const auto& Base=Art.Poses.FindChecked(TEXT("Standby"));
        const auto* Goal=Art.Poses.Find(OfficialArt::Control(State.Gesture));
        const auto PalmAt=[&](bool Left){
            return Athlete->GetSocketTransform(Left?TEXT("hand_l"):TEXT("hand_r")).TransformPosition(Palm[Left?0:1]);
        };
        const FVector PoleGrip=PalmAt(FlagLeft);
        FVector V=Goal?FMath::Lerp(Base.Pole,Goal->Pole,double(GestureBlend)):Base.Pole;
        if (State.Gesture==S::Offside) V.Y+=FMath::Sin(double(GestureBlend)*PI);
        if (FlagLeft) V.X=-V.X;
        FVector Aim=Athlete->GetComponentTransform().TransformVectorNoScale(V).GetSafeNormal();
        if (State.Gesture==S::FlagSub && GestureBlend>.84f) Aim=(PalmAt(true)-PoleGrip).GetSafeNormal();
        // Keep the cloth under a level pole. At the vertical, open the sheet
        // away from the face. The transition is continuous across the zenith.
        const double Angle=FMath::Min(1.,13.*Dt/FMath::Max(.01,FQuat::FindBetweenNormals(FlagAxis,Aim).GetAngle()));
        FlagAxis=FQuat::Slerp(FQuat::Identity,FQuat::FindBetweenNormals(FlagAxis,Aim),Angle)
            .RotateVector(FlagAxis).GetSafeNormal();
        const auto Outside=GetActorRightVector()*(FlagLeft?-1.:1.);
        auto Hanging=FVector::DownVector+Outside*FMath::SmoothStep(.45,.91,FMath::Abs(FlagAxis.Z))*1.26
            +GetActorForwardVector()*(.08+.10*FMath::Sin(Performance.Clock*5.2)-FMath::Min(.48f,State.Vel.Len2D()*.067f));
        // During substitution the free arm grips the far end of the shaft.
        // Both forearms rise behind the pole. Drape the cloth forward so
        // it clears the left wrist while the two hands are overhead.
        const double TwoHands=State.Gesture==S::FlagSub?FMath::SmoothStep(.50,.91,double(GestureBlend)):0.;
        Hanging+=GetActorForwardVector()*(TwoHands*1.12);
        auto Across=FVector::VectorPlaneProject(Hanging,FlagAxis).GetSafeNormal();
        if (Across.IsNearlyZero()) Across=GetActorForwardVector();
        FlagCross=FMath::Lerp(FlagCross,Across,1.-FMath::Exp(-Dt*16.)).GetSafeNormal();
        if (FVector::CrossProduct(FlagAxis,FlagCross).SizeSquared()<.001) FlagCross=Across;
        if (TwoHands>=.999)
        {
            const auto GripDelta=PalmAt(true)-PoleGrip;
            if (GripDelta.SizeSquared()>1.) FlagAxis=GripDelta.GetSafeNormal();
#if WITH_EDITOR
            if (FParse::Param(FCommandLine::Get(),TEXT("Officials54")) && State.Age%15==0)
                UE_LOG(LogTemp,Display,TEXT("Flag58 age=%d spanCm=%.2f poleGapCm=%.3f"),
                    int(State.Age),GripDelta.Size(),FVector::VectorPlaneProject(GripDelta,FlagAxis).Size());
#endif
        }
        Part->SetWorldLocationAndRotation(PoleGrip,FRotationMatrix::MakeFromZX(FlagAxis,FlagCross).ToQuat());
    }
}
