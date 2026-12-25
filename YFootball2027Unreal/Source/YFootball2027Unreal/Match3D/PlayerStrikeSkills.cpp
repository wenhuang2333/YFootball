#include "PlayerStrikeSkills.h"
#include "Data/FootballTypes.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace YFootballStrikeSkills
{
namespace
{
using Family=YSim::EStrikeFamily;
using Technique=YSim::EStrikeTechnique;
struct FGrant
{
    FString Skill;
    Family Group=Family::Count;
    Technique Specific=Technique::Auto;
    float Strength=0;
};
struct FBindings
{
    TArray<FGrant> Entries;
    bool Read(const FString& Data)
    {
        const TArray<TSharedPtr<FJsonValue>>* Items;
        TSharedPtr<FJsonObject> Document;
        int32 Version=0;
        const auto Reader=TJsonReaderFactory<>::Create(Data);
        if(!FJsonSerializer::Deserialize(Reader,Document) || !Document ||
           !Document->TryGetNumberField(TEXT("version"),Version) || Version!=1 ||
           !Document->TryGetArrayField(TEXT("bindings"),Items))return false;
        static constexpr const TCHAR* Types[]={TEXT("Ground"),TEXT("FirstTime"),TEXT("Chip"),TEXT("Toe"),
            TEXT("Outside"),TEXT("Volley"),TEXT("Heel"),TEXT("Crossed"),TEXT("Acrobatic"),TEXT("Heading")};
        static_assert(UE_ARRAY_COUNT(Types)==int32(Family::Count));
        TArray<FGrant> Valid;
        for(const auto& Value:*Items){
            const TSharedPtr<FJsonObject>* Obj;
            FGrant E;
            double N;
            if(!Value || !Value->TryGetObject(Obj) || !*Obj ||
               !(*Obj)->TryGetStringField(TEXT("skill"),E.Skill) || E.Skill.TrimStartAndEnd().IsEmpty() ||
               !(*Obj)->TryGetNumberField(TEXT("level"),N) || !FMath::IsFinite(N) || N<0. || N>1.)return false;
            E.Strength=float(N);
            FString Group,Name;
            const bool ByFamily=(*Obj)->TryGetStringField(TEXT("family"),Group);
            const bool ByTechnique=(*Obj)->TryGetStringField(TEXT("technique"),Name);
            if(ByFamily==ByTechnique)return false;
            if(ByFamily){
                for(int I=0;I<int(Family::Count);++I)if(Group==Types[I]){E.Group=Family(I);break;}
                if(E.Group==Family::Count)return false;
            }else{
                for(int I=1;I<int(Technique::Count);++I){
                    if(Name==UTF8_TO_TCHAR(YSim::StrikePoses[I].Name)){E.Specific=Technique(I);break;}
                }
                if(E.Specific==Technique::Auto)return false;
            }
            Valid.Add(MoveTemp(E));
        }
        Entries=MoveTemp(Valid);
        return true;
    }
    void Assign(const FFootballPlayerCard& Card,YSim::FStrikeSkills& Output) const
    {
        for(const auto& E:Entries){
            if(!Card.HasSkill(*E.Skill))continue;
            if(E.Specific!=Technique::Auto)Output.Grant(E.Specific,E.Strength);
            else Output.Grant(E.Group,E.Strength);
        }
    }
};
#if WITH_EDITOR
bool SelfTest()
{
    FBindings Test;
    if(!Test.Read(TEXT(R"({"version":1,"bindings":[{"skill":"A","family":"Heel","level":0.5},{"skill":"B","technique":"HeelPass","level":0.9},{"skill":"C","family":"Chip","level":0.7}]})")))return false;
    if(Test.Read(TEXT(R"({"version":1,"bindings":[{"skill":"A","family":"Unknown","level":0.9}]})")))return false;
    FFootballPlayerCard Card;
    Card.Skills={TEXT("A"),TEXT("A"),TEXT("B")};
    YSim::FStrikeSkills S;
    Test.Assign(Card,S);
    return FMath::IsNearlyEqual(S.Get(Technique::HeelPass),.9f) && FMath::IsNearlyEqual(S.Get(Technique::Backheel),.5f)
        && S.Get(Technique::ChipPass)==0.f && S.Get(Technique::Drive)==0.f;
}
#endif
}
void Apply(const FFootballPlayerCard& Card,YSim::FStrikeSkills& Result)
{
    static const FBindings Config=[](){
        FBindings Rules;
        FString Text;
        const auto Path=FPaths::ProjectContentDir()/TEXT("PlayerPerformance/StrikeSkills.json");
        if(!FFileHelper::LoadFileToString(Text,*Path) || !Rules.Read(Text))
            UE_LOG(LogTemp,Warning,TEXT("Invalid strike skill configuration. No card adjustment applied."));
#if WITH_EDITOR
        if(FParse::Param(FCommandLine::Get(),TEXT("StadiumSeason"))){
            const bool Valid=SelfTest();
            ensureAlwaysMsgf(Valid,TEXT("Skill dispatch self-test failed"));
            UE_LOG(LogTemp,Display,TEXT("StrikeSkill34 bindings=%d test=%d"),Rules.Entries.Num(),Valid);
        }
#endif
        return Rules;
    }();
    Config.Assign(Card,Result);
}
}
