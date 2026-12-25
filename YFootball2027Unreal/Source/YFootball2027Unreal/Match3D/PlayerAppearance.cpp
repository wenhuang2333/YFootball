#include "PlayerAppearance.h"
#include "Animation/MorphTarget.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PlayerPerformance.h"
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
    TMap<int32,int32> Numbers;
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
        if(Config->TryGetObjectField(TEXT("numbers"),Map)){
            for(const auto& E:(*Map)->Values){
                int Id=0;int Number=0;
                if(LexTryParseString(Id,*E.Key) && Id>0 && E.Value->TryGetNumber(Number) && Number>=1 && Number<=99)
                    Numbers.Add(Id,Number);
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
int32 FMatchLook::Number(int32 PlayerId,int32 SquadIndex)
{
    if(SquadIndex<0 || SquadIndex>=22)return 0;
    if(const int32* Assigned=CurrentLooks().Numbers.Find(PlayerId))return *Assigned;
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
            float Speed,float Reaction,float Strength,float Stamina,bool Celebration)
{
    if(Channels.IsEmpty() || !Style)return;
    auto Shape=[&](FName Key,float Value){
        if(const FName* Name=Channels.Find(Key))Body->SetMorphTarget(*Name,FMath::Clamp(Value,0.f,1.f),true);
    };
    const float Offset=(LastIndex%19)*.632f;
    const float Period=3.25f+.194f*(LastIndex%8);
    const float Phase=FMath::Fmod(FMath::Max(0.f,View.Clock+Offset),Period);
    const float Blink=FMath::SmoothStep(0.f,.051f,Phase)*(1.f-FMath::SmoothStep(.072f,.162f,Phase));
    const float Effort=FMath::Clamp(.13f+.53f*Speed/8.f+.29f*(1.f-Stamina/100.f),.1f,1.f);
    const float Breath=.5f+.5f*FMath::Sin(View.Clock*(2.85f+Effort*3.2f)+Offset);
    const bool Smile=Celebration || View.MotionName.ToString().StartsWith(TEXT("Cheer"));
    const float Flinch=FMath::Max3(Reaction,View.Flinch,(View.MotionName==TEXT("PainRoll") || View.MotionName==TEXT("WallHit"))?.82f:0.f);
    Shape(Style->Head,1.f);
    Shape(TEXT("ID_JawBridge_B"),.036f*(LastId>0?LastId%7:LastIndex%7));
    Shape(TEXT("Blink_l"),Blink);Shape(TEXT("Blink_r"),Blink);
    Shape(TEXT("Jaw_Breath"),Smile?.78f:Effort*(.32f+.53f*Breath));
    Shape(TEXT("Nostril_Flare"),Effort*(.32f+.4f*Breath));
    Shape(TEXT("Impact_Squint"),Flinch*.78f);
    Shape(TEXT("Smile_l"),Smile?.78f:0.f);Shape(TEXT("Smile_r"),Smile?.68f:0.f);
    Shape(TEXT("BrowLift_l"),Smile?.49f:.05f+Effort*.12f);
    Shape(TEXT("BrowLift_r"),Smile?.44f:.06f+Effort*.14f);
    const float X=FMath::Clamp(-View.GazeYaw/82.f,-.64f,.64f),Y=FMath::Clamp(View.GazePitch/58.f,-.57f,.57f);
    Shape(TEXT("Gaze_Yaw_l"),X);Shape(TEXT("Gaze_Yaw_r"),X);
    Shape(TEXT("Gaze_YawNeg_l"),-X);Shape(TEXT("Gaze_YawNeg_r"),-X);
    Shape(TEXT("Gaze_Pitch_l"),Y);Shape(TEXT("Gaze_Pitch_r"),Y);
    Shape(TEXT("Gaze_PitchNeg_l"),-Y);Shape(TEXT("Gaze_PitchNeg_r"),-Y);
    const float Power=FMath::SmoothStep(53.f,95.f,Strength);
    const bool Fitted=!Style->Portrait.IsEmpty();
    Shape(TEXT("MT_ArmMuscle"),Fitted?Style->Build[5]:Power*.61f);
    Shape(TEXT("MT_ThighMuscle"),Fitted?Style->Build[3]:Power*.51f);
    Shape(TEXT("MT_CalfMuscle"),Fitted?Style->Build[4]:Power*.47f);
    Shape(TEXT("MT_ChestDepth"),(Fitted?Style->Build[1]:Power*.48f)+.13f*Breath);
    Shape(TEXT("MT_ShoulderWidth"),Fitted?Style->Build[0]:Power*.37f);
    Shape(TEXT("MT_WaistGirth"),(Fitted?Style->Build[2]:Power*.14f)+.09f*Breath);
    Shape(TEXT("Cloth_WaistTension"),.09f+.27f*Effort+.15f*Flinch);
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
