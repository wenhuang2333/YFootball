// Offline acceptance test. No fixtures, profiles or save files are persisted.
#include "Match3D/FootballMatchManager.h"
#if WITH_EDITOR
#include "Match3D/FootballPlayerActor.h"
#include "Components/SkeletalMeshComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Data/YFootballGameInstance.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "UnrealClient.h"

bool UYFootballGameInstance::ReviewShirtNumbers()
{
    if (IsOnline() || !Backend.AuthToken.IsEmpty() || !Backend.LoggedInUser.IsEmpty() ||
        StartingXI.Num()!=11 || BenchIndices.IsEmpty()) return false;
    const int32 First=StartingXI[9], Second=BenchIndices.Last();
    if (!ChangeShirtNumber(First,97) || !ChangeShirtNumber(Second,88) ||
        ChangeShirtNumber(First,88) || ChangeShirtNumber(First,100) ||
        !ChangeShirtNumber(First,88,Second) || ShirtNumber(Second)!=97 ||
        !ChangeShirtNumber(First,97,Second) || ShirtNumber(Second)!=88) return false;
    auto Valid=[&]{
        TSet<int32> Seen;
        for (int32 I=0;I<OwnedPlayers.Num();++I)
        {
            const int32 N=ShirtNumber(I);
            if (!StartingXI.Contains(I) && !BenchIndices.Contains(I))
            {
                if (N || ShirtNumbers[I]) return false;
                continue;
            }
            if (N<1 || N>99 || Seen.Contains(N)) return false;
            Seen.Add(N);
        }
        return Seen.Num()==StartingXI.Num()+BenchIndices.Num();
    };
    const auto Snapshot=BuildClubStateJsonObj();
    const auto Expected=ShirtNumbers;
    if (!SetBenchRegistration(Second,false) || ShirtNumbers.Contains(88) || ShirtNumber(Second) ||
        SetBenchRegistration(First,false) || SetBenchRegistration(Second,false)) return false;
    const auto WithVacancy=BuildClubStateJsonObj();
    ApplyClubStateJsonObj(WithVacancy);
    if (!Valid() || ShirtNumber(Second) || !ChangeShirtNumber(First,88) || !SetBenchRegistration(Second,true) ||
        ShirtNumber(First)!=88 || !ShirtNumber(Second) || ShirtNumber(Second)==88 || !Valid()) return false;
    ApplyClubStateJsonObj(Snapshot);
    const auto Locker=GetLockerReserveIndices();
    if (Locker.Num())
    {
        if (!SwapStartingPlayer(9,Locker[0]) || ShirtNumber(First) || ShirtNumbers.Contains(97) ||
            ChangeShirtNumber(First,77) || !ChangeShirtNumber(Locker[0],97) || !Valid()) return false;
    }
    FString Message;
    OwnedPlayers[Second].bLocked=false;
    if (!ReleasePlayer(Second,Message) || ShirtNumbers.Contains(88) || !Valid()) return false;
    ApplyClubStateJsonObj(Snapshot);
    if (ShirtNumbers!=Expected || !Valid()) return false;
    auto Legacy=BuildClubStateJsonObj();
    const auto& Cards=Legacy->GetArrayField(TEXT("owned_players"));
    for (const auto& Item:Cards) Item->AsObject()->RemoveField(TEXT("shirt_number"));
    ApplyClubStateJsonObj(Legacy);
    if (!Valid()) return false;
    for (const auto& Item:Cards) Item->AsObject()->SetNumberField(TEXT("shirt_number"),7);
    Cards[Second]->AsObject()->SetNumberField(TEXT("shirt_number"),3.5);
    Cards[First]->AsObject()->SetNumberField(TEXT("shirt_number"),1000);
    ApplyClubStateJsonObj(Legacy);
    if (!Valid()) return false;
    ApplyClubStateJsonObj(Snapshot);
    UE_LOG(LogTemp,Display,TEXT("KitReview registration=%d locker=%d swap vacancy reassign release restore legacy duplicates"),StartingXI.Num()+BenchIndices.Num(),Locker.Num());
    return Valid() && ShirtNumbers==Expected;
}

void AFootballMatchManager::ReviewShirts()
{
    static int Frame=0;
    static bool Finished=false;
    auto Stop=[](const FString& Why){
        UE_LOG(LogTemp,Display,TEXT("KitReview %s"),*Why);
        Finished=true;
        FPlatformMisc::RequestExit(false);
    };
    if (Finished) return;
    const TCHAR* Command=FCommandLine::Get();
    const bool Plain=FParse::Param(Command,TEXT("YFKitLegacy"));
    const bool Generic=FParse::Param(Command,TEXT("YFKitGeneric"));
    const bool Timing=FParse::Param(Command,TEXT("YFKitTiming"));
    auto* GI=CastChecked<UYFootballGameInstance>(GetGameInstance());
    if (++Frame<22) return;
    if (Frame==22)
    {
        FString Message;
        if (GI->IsOnline() || !GI->Backend.LoggedInUser.IsEmpty() || !GI->Backend.AuthToken.IsEmpty())
            return Stop(TEXT("FAIL offline"));
        GI->bClubLocked=false;
        if (!GI->SelectLeagueAndClub(Generic?TEXT("130"):TEXT("113"),Generic?TEXT("16679"):TEXT("101"),false,Message))
            return Stop(TEXT("FAIL select ")+Message);
        if (!GI->ReviewShirtNumbers()) return Stop(TEXT("FAIL registration"));
        GI->ActiveOpponentClubId=Generic?20478:108;
        GI->UserCupFixtures.Reset();
        GI->LeagueFixtures.Reset();
        StartLiveMatch(false);
        if (CurrentMode!=EAppViewMode::Live3DMatch || MatchNumbers[9]!=97 || PlayerActors.Num()!=22)
            return Stop(TEXT("FAIL starting XI"));
        if (!Plain)
        {
            if (!(Generic ? Strips[0].Key==TEXT("K_blue_H") && Strips[1].Key==TEXT("K_red_H") :
                Strips[0].Key==TEXT("K_101_H") && Strips[1].Key.StartsWith(TEXT("K_108_"))))
                return Stop(TEXT("FAIL strips ")+Strips[0].Key+TEXT(" ")+Strips[1].Key);
        }
        for (int I=0;I<22;++I)
        {
            auto* G=AthleteAt(I)->ReviewGarment();
            if (MatchLabels[I].IsEmpty() || (!Plain && (!G || !G->IsVisible() || !G->GetSkeletalMeshAsset())))
                return Stop(FString::Printf(TEXT("FAIL garment %d"),I));
            if (I<11 && MatchNumbers[I]!=GI->ShirtNumber(LiveSlotOwnedIdx[I]))
                return Stop(TEXT("FAIL starter assignment"));
            for (int J=I/11*11;J<I;++J)
                if (MatchNumbers[I]==MatchNumbers[J]) return Stop(TEXT("FAIL duplicate"));
        }
        UE_LOG(LogTemp,Display,TEXT("KitReview kickoff %s %s name=%s number=%d"),*Strips[0].Key,*Strips[1].Key,*MatchLabels[9],MatchNumbers[9]);
        return;
    }
    if (Timing)
    {
        if (Frame==420) UE_LOG(LogTemp,Display,TEXT("KitReview timing live %.3f"),double(SimWorld.MatchMinutes));
        return; // The CSV profiler terminates the uncaptured timing pass.
    }
    FString Folder;
    if (!FParse::Value(Command,TEXT("YFKitReport="),Folder) || Folder.IsEmpty()) return Stop(TEXT("FAIL output"));
    if (Frame==228)
    {
        FString Error;
        if (!QueueHomeSub(9,GI->BenchIndices.Last(),Error) || SimWorld.ApplyPendingHomeSubs()!=1)
            return Stop(TEXT("FAIL substitution ")+Error);
        ApplyPendingSubsAndSyncActors();
        if (MatchNumbers[9]!=88 || MatchLabels[9]!=RegisteredShirts.FindChecked(GI->BenchIndices.Last()).Value ||
            SubBannerQueue.IsEmpty() || SubBannerQueue.Last().OutNumber!=97 || SubBannerQueue.Last().InNumber!=88 ||
            (!Plain && !AthleteAt(9)->ReviewGarment()->IsVisible()))
            return Stop(TEXT("FAIL incoming shirt"));
        UE_LOG(LogTemp,Display,TEXT("KitReview substitute %s number=%d"),*MatchLabels[9],MatchNumbers[9]);
    }
    struct FView {int End,Slot; double Direction; const TCHAR* Name;};
    constexpr FView Views[]={
        {60,9,1,TEXT("front")},{86,9,-1,TEXT("back")},{112,20,1,TEXT("visitor_front")},{138,20,-1,TEXT("visitor_back")},
        {164,0,1,TEXT("keeper")},{190,0,-1,TEXT("keeper_back")},{222,-1,0,TEXT("match")},
        {278,9,-1,TEXT("substitute")},{310,-1,0,TEXT("live")}};
    for (const auto& V:Views)
    {
        if (Frame>V.End) continue;
        if (V.Slot>=0)
        {
            const auto* Player=AthleteAt(V.Slot);
            const FVector Aim=Player->GetActorLocation()+FVector(0,0,124);
            const FVector Eye=Aim+Player->GetActorForwardVector()*V.Direction*233.;
            MainCameraActor->SetActorLocationAndRotation(Eye,(Aim-Eye).Rotation());
            auto* Lens=MainCameraActor->GetCameraComponent();
            Lens->FieldOfView=38.f;
            Lens->bConstrainAspectRatio=false;
            GetWorld()->GetFirstPlayerController()->SetViewTarget(MainCameraActor);
        }
        if (Frame==V.End)
            FScreenshotRequest::RequestScreenshot(Folder/(FString(V.Name)+TEXT(".png")),false,false);
        break;
    }
    if (Frame==324) Stop(TEXT("PASS"));
}
#endif
