#include "Data/YFootballGameInstance.h"
#include "Data/FootballVenues.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonSerializer.h"

#include "Data/FootballWeather.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/Guid.h"

namespace LocalFiles
{
static FString Folder() { return FPaths::ProjectDir()/TEXT("Saved/LocalCareers"); }
static bool Safe(const FString& Name)
{
    return Name.EndsWith(TEXT(".json")) && Name.Len()>5 && !Name.StartsWith(TEXT(".")) &&
        FPaths::GetCleanFilename(Name)==Name && FPaths::MakeValidFileName(Name)==Name &&
        FPlatformFileManager::Get().GetPlatformFile().IsSymlink(*(Folder()/Name))!=ESymlinkResult::Symlink;
}

static bool Matches(const FString& Name,FDateTime Stamp)
{
    if (!Safe(Name)) return false;
    auto& Files=IFileManager::Get();
    const auto Path=Folder()/Name;
    if (Stamp==FDateTime()) return !Files.FileExists(*Path);
    return Files.FileExists(*Path) && Files.GetTimeStamp(*Path)==Stamp;
}

static bool Read(const FString& Name,const TArray<FClubV2CatalogEntry>& AllClubsV2,
                 TSharedPtr<FJsonObject>& State,FYFCareerFile* Details=nullptr)
{
        if (!Safe(Name)) return false;
        const auto File=Folder()/Name;
        FString Source,Club,League,Venue;
        int32 Version=0;
        const TArray<TSharedPtr<FJsonValue>>* Cards=nullptr;
        if (!FFileHelper::LoadFileToString(Source,*File) ||
            !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Source),State) || !State ||
            !State->TryGetNumberField(TEXT("local_version"),Version) || Version!=1 ||
            !State->TryGetStringField(TEXT("user_club_id"),Club) ||
            !State->TryGetStringField(TEXT("user_league_id"),League) ||
            !State->TryGetStringField(TEXT("home_venue"),Venue) || YFVenues::Get(Venue).Id!=Venue ||
            !AllClubsV2.ContainsByPredicate([&](const auto& C){return C.TeamId==Club && C.LeagueId==League && C.bSelectable;}) ||
            !State->TryGetArrayField(TEXT("owned_players"),Cards) || Cards->Num()<11) return false;
        for (const auto& Entry:*Cards)
        {
            if (!Entry || Entry->Type!=EJson::Object) return false;
            const auto Card=Entry->AsObject();
            FString Series,ServerId,Art;
            bool History=false;
            if (!Card->TryGetStringField(TEXT("series"),Series) || Series!=TEXT("普通") ||
                (Card->TryGetStringField(TEXT("server_card_id"),ServerId) && !ServerId.IsEmpty()) ||
                (Card->TryGetStringField(TEXT("art_url"),Art) && !Art.IsEmpty()) ||
                (Card->TryGetStringField(TEXT("art_key"),Art) && !Art.IsEmpty()) ||
                (Card->TryGetBoolField(TEXT("is_history"),History) && History)) return false;
        }
        int32 Season=0,Day=0;
        if (!State->TryGetNumberField(TEXT("season_year"),Season) || Season<1 || Season>9998 ||
            !State->TryGetNumberField(TEXT("calendar_day"),Day) || Day<1 || Day>365) return false;
        if (!Details) return true;
        int32 Y,M,D;
        YFWeather::DayOfSeasonToDate(Season,Day,Y,M,D);
        Details->Date=FString::Printf(TEXT("%d/%02d/%02d  ·  第 %d 天"),Y,M,D,Day);
        for (const auto& Entry:AllClubsV2) if (Entry.TeamId==Club)
        {
            Details->Club=Entry.NameCN;
            Details->Crest=Entry.UECrest;
            Details->League=Entry.LeagueCN;
            break;
        }
        Details->Venue=YFVenues::Get(Venue).Label;
        Details->Players=Cards->Num();
        State->TryGetNumberField(TEXT("balance_eur"),Details->Balance);
        State->TryGetNumberField(TEXT("total_matches_won"),Details->W);
        State->TryGetNumberField(TEXT("total_matches_drawn"),Details->D);
        State->TryGetNumberField(TEXT("total_matches_lost"),Details->L);
        return true;
}

static bool Commit(const FString& Name,FDateTime& Expected,const FString& Data)
{
    auto& Files=IFileManager::Get();
    if (!Files.MakeDirectory(*Folder(),true) || !Matches(Name,Expected)) return false;
    const FString File=Folder()/Name, Temp=File+FGuid::NewGuid().ToString()+TEXT(".tmp");
    const bool Ready=FFileHelper::SaveStringToFile(Data,*Temp,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)
        && Matches(Name,Expected);
#if PLATFORM_MAC
    // A same-directory rename replaces atomically. FileManager::Move deletes first.
    const bool Moved=Ready && FPlatformFileManager::Get().GetPlatformFile().MoveFile(*File,*Temp);
#else
    const bool Moved=Ready && Files.Move(*File,*Temp,Expected!=FDateTime());
#endif
    if (!Moved)
    {
        Files.Delete(*Temp);
        return false;
    }
    Expected=Files.GetTimeStamp(*File);
    return true;
}
}

TArray<FYFCareerFile> UYFootballGameInstance::CareerFiles() const
{
    TArray<FYFCareerFile> Rows;
    TArray<FString> Names;
    auto& Files=IFileManager::Get();
    Files.FindFiles(Names,*(LocalFiles::Folder()/TEXT("*.json")),true,false);
    for (const auto& Name:Names)
    {
        if (!LocalFiles::Safe(Name)) continue;
        const FString File=LocalFiles::Folder()/Name;
        FYFCareerFile Row;
        Row.File=Name;
        Row.Modified=Files.GetTimeStamp(*File);
        Row.Size=Files.FileSize(*File);
        TSharedPtr<FJsonObject> State;
        Row.Valid=LocalFiles::Read(Name,AllClubsV2,State,&Row);
        // Ignore unrelated JSON. Keep broken legacy slots visible for diagnosis.
        if (!Row.Valid && !Name.StartsWith(TEXT("slot_")) && (!State || !State->HasField(TEXT("local_version")))) continue;
        Rows.Add(MoveTemp(Row));
    }
    Rows.Sort([](const auto& A,const auto& B){return A.Modified==B.Modified?A.File<B.File:A.Modified>B.Modified;});
    return Rows;
}

bool UYFootballGameInstance::OpenCareer(const FString& File,FDateTime Expected,bool NewGame,FString& Error)
{
    if (IsAuthenticated() || bIsSyncing) { Error=TEXT("请先结束当前会话"); return false; }
    Error=TEXT("存档名称不可用或文件已变更，请刷新后重试");
    if (!LocalFiles::Matches(File,Expected)) return false;
    TSharedPtr<FJsonObject> State;
    if (!NewGame && (Expected==FDateTime() || !LocalFiles::Read(File,AllClubsV2,State)))
    {
        Error=TEXT("存档损坏、版本不兼容或包含特殊卡，已保留原件"); return false;
    }
    LogoutPlayer();
    LocalFile=File;
    LocalStamp=Expected;
    Backend.bBlockNetwork=true;
    if (State)
    {
        ApplyClubStateJsonObj(State);
        bClubSelected=bClubLocked=true;
        RefreshActiveUserCups();
        LastCareerSave=SerializeClubStateJson();
    }
    Error.Reset();
    OnAuthCompleted.Broadcast(true,State ? TEXT("已继续本地生涯") : TEXT("请选择执教球队"));
    OnDataUpdated.Broadcast();
    return true;
}

bool UYFootballGameInstance::SaveCareerAs(const FString& File,FDateTime Expected,FString& Error)
{
    Error=TEXT("保存失败，请检查名称、磁盘空间或刷新文件列表");
    if (!IsLocalCareer() || !bClubSelected || (File==LocalFile && Expected!=LocalStamp)) return false;
    const FString Snapshot=SerializeClubStateJson();
    if (!LocalFiles::Commit(File,Expected,Snapshot)) return false;
    LocalFile=File;
    LocalStamp=Expected;
    LastCareerSave=Snapshot;
    return true;
}

bool UYFootballGameInstance::CopyCareer(const FYFCareerFile& Original,const FString& File,FString& Error) const
{
    Error=TEXT("另存失败，名称重复或原件已变化，请刷新");
    FString Data;
    FDateTime Empty;
    return !IsAuthenticated() && Original.Valid && LocalFiles::Matches(Original.File,Original.Modified) &&
        FFileHelper::LoadFileToString(Data,*(LocalFiles::Folder()/Original.File)) && LocalFiles::Commit(File,Empty,Data);
}

bool UYFootballGameInstance::DeleteCareer(const FString& File,FDateTime Expected,FString& Error)
{
    Error=TEXT("无法删除，请先另存当前生涯或刷新列表");
    if (IsOnline() || Expected==FDateTime() || !LocalFiles::Matches(File,Expected)) return false;
    if (File==LocalFile && Expected!=LocalStamp) return false;
    if (!IFileManager::Get().Delete(*(LocalFiles::Folder()/File),true)) return false;
    if (File==LocalFile)
    {
        LocalFile.Reset(); // Don't let LogoutPlayer recreate the deleted file.
        LogoutPlayer();
    }
    return true;
}

bool UYFootballGameInstance::WriteCareer()
{
    if (!IsLocalCareer() || !bClubSelected) return false;
    const auto Data=SerializeClubStateJson();
    if (!LocalFiles::Commit(LocalFile,LocalStamp,Data)) return false;
    LastCareerSave=Data;
    return true;
}

void UYFootballGameInstance::FlushCareer()
{
    if (!IsAuthenticated() || !bClubSelected || bIsSyncing) return;
    const FString Snapshot=SerializeClubStateJson();
    if (Snapshot==LastCareerSave) return;
    if (IsLocalCareer()) SaveLocalClubCache();
    else PushPlayerStateToServer();
}

void UYFootballGameInstance::Shutdown()
{
    if (IsLocalCareer() && bClubSelected) SaveLocalClubCache();
    Backend.RequestScope.Reset();
    Super::Shutdown();
}
