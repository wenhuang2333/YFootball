#include "PlayerAppearance.h"
#include "Animation/MorphTarget.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PlayerPerformance.h"
#include "PlayerContactExpression.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Data/FootballTypes.h"
#include "FiveStarLook.inl"

namespace
{
struct FLookBook
{
    TArray<FMatchLook> All;
    TMap<int32,FName> Players;
    bool Read()
    {
        FString Data;
        if(!FFileHelper::LoadFileToString(Data,*(FPaths::ProjectContentDir()/TEXT("PlayerPerformance/Looks.json"))))return false;
        TSharedPtr<FJsonObject> Config;
        auto Reader=TJsonReaderFactory<>::Create(Data);
        if(!FJsonSerializer::Deserialize(Reader,Config) || !Config)return false;
        const TArray<TSharedPtr<FJsonValue>>* Profiles=nullptr;
        if(!Config->TryGetArrayField(TEXT("profiles"),Profiles))return false;
        auto Colour=[&](const TCHAR* Set,const FString& Id,FLinearColor Default){
            const TSharedPtr<FJsonObject>* Palette;
            const TArray<TSharedPtr<FJsonValue>>* Channels;
            if(!Config->TryGetObjectField(Set,Palette) || !(*Palette)->TryGetArrayField(Id,Channels) || Channels->Num()!=3)return Default;
            return FLinearColor((*Channels)[0]->AsNumber(),(*Channels)[1]->AsNumber(),(*Channels)[2]->AsNumber(),1.);
        };
        for(const auto& V:*Profiles){
            const auto& J=V->AsObject();
            if(!J)continue;
            FMatchLook Look;
            Look.Name=FName(*J->GetStringField(TEXT("person_id")));
            Look.Head=FName(*J->GetStringField(TEXT("head_id")));
            Look.Hair=FName(*J->GetStringField(TEXT("hair_id")));
            Look.Complexion=Colour(TEXT("tones"),J->GetStringField(TEXT("skin_tone")),FLinearColor(.69,.52,.41));
            Look.HairColour=Colour(TEXT("dyes"),J->GetStringField(TEXT("hair_color")),FLinearColor(.02,.011,.009));
            Look.Iris=Colour(TEXT("irises"),J->GetStringField(TEXT("iris_id")),FLinearColor(.20,.065,.018));
            Look.Beard=Colour(TEXT("dyes"),J->GetStringField(TEXT("beard_color")),Look.HairColour);
            Look.Zones=Colour(TEXT("beards"),J->GetStringField(TEXT("beard_id")),FLinearColor::Black);
            FString BootDesign;
            J->TryGetStringField(TEXT("boot_id"),BootDesign);
            Look.Upper=Colour(TEXT("boots"),BootDesign,FLinearColor(.77,.31,.013));
            All.Add(Look);
        }
        const TSharedPtr<FJsonObject>* Map;
        if(Config->TryGetObjectField(TEXT("players"),Map)){
            for(const auto& E:(*Map)->Values){
                int Id;
                if(LexTryParseString(Id,*E.Key))Players.Add(Id,FName(*E.Value->AsString()));
            }
        }
        UE_LOG(LogTemp,Display,TEXT("Player appearances ready profiles=%d assignments=%d"),All.Num(),Players.Num());
        return All.Num()!=0;
    }
};
const FLookBook& CurrentLooks()
{
    static const FLookBook Book=[](){FLookBook L;L.Read();return L;}();
    return Book;
}
}
int32 FMatchLook::PreviewNumber(int32 SquadIndex)
{
    if(SquadIndex<0 || SquadIndex>=22)return 0;
    // Preview fallback only. Competitive numbers are selected from the club roster.
    return 1+SquadIndex%11;
}
const FMatchLook* FMatchLook::Find(int32 PlayerId,int32 SquadIndex,FName Override)
{
    if(!Override.IsNone())
        if(const auto* Exact=FiveStar::Current().Looks.Find(Override))return Exact;
    const auto& Looks=CurrentLooks();
    if(Looks.All.IsEmpty())return nullptr;
    if(Override.IsNone() && PlayerId>0)Override=Looks.Players.FindRef(PlayerId);
    if(!Override.IsNone()){
        for(const auto& Style:Looks.All)if(Style.Name==Override)return &Style;
        return nullptr;
    }
    const int32 I=PlayerId>0?PlayerId:FMath::Max(0,SquadIndex);
    return &Looks.All[I%Looks.All.Num()];
}

void FMatchFace::Bind(USkeletalMesh* Geometry)
{
    Channels.Reset();
    if(!Geometry)return;
    // Legacy FBX import can prefix shape names with the mesh or shape channel.
    static const TCHAR* Families[]={TEXT("Face_"),TEXT("Blink_"),TEXT("Smile_"),TEXT("BrowLift_"),
        TEXT("Jaw_Breath"),TEXT("Nostril_Flare"),TEXT("Impact_Squint"),TEXT("Gaze_"),TEXT("ID_"),TEXT("MT_"),TEXT("PSD_"),TEXT("Cloth_")};
    for(const auto& Target:Geometry->GetMorphTargets()){
        if(!Target)continue;
        const FString Full=Target->GetName();
        for(auto Start:Families){
            const int At=Full.Find(Start,ESearchCase::CaseSensitive,ESearchDir::FromEnd);
            if(At==INDEX_NONE)continue;
            Channels.Add(FName(*Full.Mid(At)),Target->GetFName());
            break;
        }
    }
}

void FMatchFace::Evaluate(USkeletalMeshComponent* Body,const FPlayerPresentation& View,
            float Speed,float Reaction,float Strength,float Stamina,bool Celebration,const FPlayerProportions* Proportions)
{
    if(Channels.IsEmpty() || !Style)return;
    auto Shape=[&](FName Key,float Value,float Minimum=0.f){
        // A channel can occur on both the skin and the clothing. FBX may prefix either.
        const float Clamped=FMath::Clamp(Value,Minimum,1.f);
        for(auto It=Channels.CreateConstKeyIterator(Key);It;++It)
            Body->SetMorphTarget(It.Value(),Clamped,Proportions==nullptr);
    };
    const float Offset=(LastIndex%19)*.632f;
    const float Period=3.25f+.194f*(LastIndex%8);
    const float Phase=FMath::Fmod(FMath::Max(0.f,View.Clock+Offset),Period);
    const float Blink=FMath::SmoothStep(0.f,.051f,Phase)*(1.f-FMath::SmoothStep(.072f,.162f,Phase));
    const float Effort=FMath::Clamp(.13f+.53f*Speed/8.f+.29f*(1.f-Stamina/100.f),.1f,1.f);
    const float Breath=.5f+.5f*FMath::Sin(View.Clock*(2.85f+Effort*3.2f)+Offset);
    const bool Smile=Celebration || View.MotionName.ToString().StartsWith(TEXT("Cheer"));
    const auto EffortFace=View.SharedContact && !Smile ? PlayerContact::Expression::Read(
        View.Contest.Interaction,View.Contest.Take==TEXT("HoldShirt_2")) : PlayerContact::Expression{};
    const float ToRight=FMath::Clamp(EffortFace.Side,-1.f,1.f);
    const float Flinch=FMath::Max3(Reaction,View.Flinch,(View.MotionName==TEXT("PainRoll") || View.MotionName==TEXT("WallHit"))?.82f:0.f);
    Shape(Style->Head,1.f);
    Shape(TEXT("ID_JawBridge_B"),.036f*(LastId>0?LastId%7:LastIndex%7));
    Shape(TEXT("Blink_l"),FMath::Max(Blink,EffortFace.Shut*(.96f+.04f*ToRight)));
    Shape(TEXT("Blink_r"),FMath::Max(Blink,EffortFace.Shut*(.96f-.04f*ToRight)));
    Shape(TEXT("Jaw_Breath"),Smile?.78f:Effort*(.32f+.53f*Breath)*(1.f-.66f*EffortFace.Tension)+EffortFace.Jaw);
    Shape(TEXT("Nostril_Flare"),Effort*(.32f+.4f*Breath)+.47f*EffortFace.Exhale);
    Shape(TEXT("Impact_Squint"),FMath::Max(Flinch*.78f,EffortFace.Tension));
    Shape(TEXT("Smile_l"),Smile?.78f:0.f);Shape(TEXT("Smile_r"),Smile?.68f:0.f);
    Shape(TEXT("BrowLift_l"),Smile?.49f:.05f+Effort*.12f+EffortFace.Brow*(1.f+.24f*ToRight));
    Shape(TEXT("BrowLift_r"),Smile?.44f:.06f+Effort*.14f+EffortFace.Brow*(1.f-.24f*ToRight));
    const float X=FMath::Clamp(-View.GazeYaw/82.f,-.64f,.64f),Y=FMath::Clamp(View.GazePitch/58.f,-.57f,.57f);
    Shape(TEXT("Gaze_Yaw_l"),X);Shape(TEXT("Gaze_Yaw_r"),X);
    Shape(TEXT("Gaze_YawNeg_l"),-X);Shape(TEXT("Gaze_YawNeg_r"),-X);
    Shape(TEXT("Gaze_Pitch_l"),Y);Shape(TEXT("Gaze_Pitch_r"),Y);
    Shape(TEXT("Gaze_PitchNeg_l"),-Y);Shape(TEXT("Gaze_PitchNeg_r"),-Y);
    const float Power=FMath::SmoothStep(53.f,95.f,Strength);
    const bool Fitted=!Style->Portrait.IsEmpty();
    const float Defaults[]={Power*.37f,Power*.48f,Power*.14f,Power*.51f,Power*.47f,Power*.61f};
    static const FName Shapes[]={TEXT("MT_ShoulderWidth"),TEXT("MT_ChestDepth"),TEXT("MT_WaistGirth"),
        TEXT("MT_ThighMuscle"),TEXT("MT_CalfMuscle"),TEXT("MT_ArmMuscle")};
    for(int32 I=0;I<6;++I){
        float V=Fitted?Style->Build[I]:Defaults[I];
        if(Proportions){
            // Hand fitted bodies keep their identity. Explicit artist channels override the automatic blend.
            const float Amount=Proportions->ExplicitFrame?1.f:Fitted?.36f:.91f;
            V=FMath::Lerp(V,Proportions->Shape[I],Amount);
        }
        const float Air=I==1?.13f:I==2?.09f:0.f;
        Shape(Shapes[I],V+Air*Breath,Proportions?-1.f:0.f);
    }
    Shape(TEXT("Cloth_WaistTension"),.09f+.27f*Effort+.15f*Flinch+EffortFace.Pull);
    if(Proportions){
        // Evaluate in the mesh axes after IK. Y is forward. Each corrective
        // is unilateral and fades with its own anatomical driver.
        auto Point=[&](FName Joint){return Body->GetSocketTransform(Joint,RTS_Component).GetLocation();};
        struct FControl {
            FName Hip,Knee,Ankle,Shoulder,Elbow,Wrist;
            FName Flex,Lift,Fold,Split,Back,Hem,Arm,Quad,Calf,Shorts,Shirt;
        };
        static const FControl Side[]={
            {TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l"), TEXT("PSD_KneeFlex_Sprint_l"), TEXT("PSD_ShoulderUp_GKDive_l"), TEXT("PSD_HipFlex_HighKick_l"), TEXT("PSD_HipSplit_Block_l"), TEXT("PSD_ScapulaGlide_l"), TEXT("Cloth_HipPull_l"), TEXT("PSD_ElbowLoad_l"), TEXT("PSD_QuadDrive_l"), TEXT("PSD_CalfLoad_l"), TEXT("Cloth_ShortDrive_l"), TEXT("PSD_ThighRaise_Shirt_l")},
            {TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"), TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r"), TEXT("PSD_KneeFlex_Sprint_r"), TEXT("PSD_ShoulderUp_GKDive_r"), TEXT("PSD_HipFlex_HighKick_r"), TEXT("PSD_HipSplit_Block_r"), TEXT("PSD_ScapulaGlide_r"), TEXT("Cloth_HipPull_r"), TEXT("PSD_ElbowLoad_r"), TEXT("PSD_QuadDrive_r"), TEXT("PSD_CalfLoad_r"), TEXT("Cloth_ShortDrive_r"), TEXT("PSD_ThighRaise_Shirt_r")}
        };
        for(const FControl& S:Side){
            const FVector Knee=Point(S.Knee),Elbow=Point(S.Elbow);
            const FVector Thigh=(Knee-Point(S.Hip)).GetSafeNormal(),Shin=(Point(S.Ankle)-Knee).GetSafeNormal();
            const FVector Arm=(Elbow-Point(S.Shoulder)).GetSafeNormal(),Fore=(Point(S.Wrist)-Elbow).GetSafeNormal();
            const double Flex=1.-FVector::DotProduct(Thigh,Shin);
            const double Ahead=FMath::SmoothStep(.46,.99,Thigh.Y),Out=FMath::SmoothStep(.41,.94,FMath::Abs(Thigh.X));
            Shape(S.Flex,.72*FMath::SmoothStep(.42,1.49,Flex));
            Shape(S.Lift,.69*FMath::SmoothStep(-.27,.67,Arm.Z));
            Shape(S.Fold,.84*Ahead*(1.-Out*.4));
            Shape(S.Split,.85*Out);
            Shape(S.Back,FMath::SmoothStep(-.05,.82,Arm.Y));
            Shape(S.Hem,FMath::SmoothStep(.24,.92,Thigh.Y));
            Shape(S.Arm,FMath::SmoothStep(.36,1.18,1.-FVector::DotProduct(Arm,Fore)));
            Shape(S.Quad,FMath::SmoothStep(.04,.89,Flex)*(.46+.54*Effort));
            Shape(S.Calf,FMath::SmoothStep(.015,.58,Shin.Y+.18)*Effort);
            Shape(S.Shorts,FMath::SmoothStep(.22,.98,Thigh.Y));
            Shape(S.Shirt,FMath::SmoothStep(.5,.92,Ahead)*(1.-.4*Out));
        }
        Shape(TEXT("Cloth_DampDrape"),FMath::Clamp(.91f*View.Water+.25f*View.Snow+.15f*View.Fatigue,0.f,1.f));
        return;
    }
    auto P=[&](FName Joint){return Body->GetSocketLocation(Joint);};
    auto Correct=[&](FName Thigh,FName Knee,FName Foot,FName Upper,FName Fore,FName Bend,FName Raise){
        const FVector From=P(Knee);
        const double Flex=1.+FVector::DotProduct((P(Thigh)-From).GetSafeNormal(),(P(Foot)-From).GetSafeNormal());
        const double Lift=(P(Fore)-P(Upper)).GetSafeNormal().Z;
        Shape(Bend,.72*FMath::SmoothStep(.42,1.49,Flex));
        Shape(Raise,.69*FMath::SmoothStep(-.27,.67,Lift));
    };
    // The corrective for a raised thigh differs from a keeper's lateral split.
    const FTransform Root=Body->GetComponentTransform();
    auto HipFold=[&](FName Hip,FName Leg,FName Kick,FName Abduct){
        const FVector Axis=Root.InverseTransformVectorNoScale((P(Leg)-P(Hip)).GetSafeNormal());
        const double Ahead=FMath::SmoothStep(.46,.99,Axis.Y);
        const double Out=FMath::SmoothStep(.41,.94,FMath::Abs(Axis.X));
        Shape(Kick,.84*Ahead*(1.-Out*.4));
        Shape(Abduct,.85*Out);
    };
    HipFold(TEXT("thigh_l"),TEXT("calf_l"),TEXT("PSD_HipFlex_HighKick_l"),TEXT("PSD_HipSplit_Block_l"));
    HipFold(TEXT("thigh_r"),TEXT("calf_r"),TEXT("PSD_HipFlex_HighKick_r"),TEXT("PSD_HipSplit_Block_r"));
    Correct(TEXT("thigh_l"),TEXT("calf_l"),TEXT("foot_l"),TEXT("upperarm_l"),TEXT("lowerarm_l"),TEXT("PSD_KneeFlex_Sprint_l"),TEXT("PSD_ShoulderUp_GKDive_l"));
    Correct(TEXT("thigh_r"),TEXT("calf_r"),TEXT("foot_r"),TEXT("upperarm_r"),TEXT("lowerarm_r"),TEXT("PSD_KneeFlex_Sprint_r"),TEXT("PSD_ShoulderUp_GKDive_r"));
}
