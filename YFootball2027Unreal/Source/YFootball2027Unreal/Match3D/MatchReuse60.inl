// Included only in an editor-built, isolated match audit. All state belongs
// to this manager. Never run GC from the real match or the pacing sample.
#include "Match3D/FootballPlayerController.h"
#include "UObject/GarbageCollection.h"
#include "UObject/UObjectArray.h"
#include "HAL/PlatformMemory.h"

void AFootballMatchManager::ReviewReuse60()
{
    using namespace YSim;
    auto* GI=Cast<UYFootballGameInstance>(GetGameInstance());
    UWorld* World=GetWorld();
    if (!GI || !World || !GEngine || ReuseRound60==-2) return;
    if (ReuseRound60<0) ReuseRound60=0;
    const int32 Scenario=ReuseRound60%7;
    auto& W=SimWorld;
    auto Record=[&](const TCHAR* Phase)
    {
        int32 People=0,Balls=0,Retained=0;
        for(TActorIterator<AFootballPlayerActor> It(World);It;++It) ++People;
        for(TActorIterator<AFootballBallActor> It(World);It;++It) ++Balls;
        for(const auto& Previous:PreviousCast60) Retained+=int(Previous.IsValid(true,true));
        const auto Stats=FPlatformMemory::GetStats();
        UE_LOG(LogTemp,Display,TEXT("Reuse60 run=%d case=%d phase=%s actors=%d players=%d officials=%d balls=%d retained=%d broadcast=%d replay=%d bytes=%llu calls=%d board=%d queue=%d speech=%d whistle=%d timer=%d policy=%d display=%d numbers=%d camera=%d pause=%d penalty=%d score=%d-%d stats=%d committed=%d day=%d round=%d wallet=%lld rss=%llu objects=%d gc=%.3f"),
            ReuseRound60,Scenario,Phase,People,PlayerActors.Num(),MatchOfficials.Num(),Balls,Retained,
            int(Broadcast.IsValid()),int(ShowingReview()),Broadcast?(unsigned long long)Broadcast->Storage():0ull,
            int(W.Ref.Log.size()),BoardPresentation.Minutes,SubBannerQueue.Num(),int(!AnnouncerChannel.IsNone()),
            int(WhistleSource.IsValid()),int(World->GetTimerManager().IsTimerActive(WhistleTimer)),
            int(PolicyModel || HybridPolicy || AnalyticPolicy || W.Config.Policy),int(PeriodPresentation.Actors.size()),
            UsedNumbers[0].Num()+UsedNumbers[1].Num(),CameraMode,int(bMatchPaused),int(PenaltyCamera),
            W.HomeGoals,W.AwayGoals,int(W.PlayerStats.size()),int(bMatchSettlementCommitted),
            GI->CalendarDayOfSeason,GI->CurrentRoundIndex,(long long)GI->BalanceEur,
            (unsigned long long)Stats.UsedPhysical,GUObjectArray.GetObjectArrayNumMinusAvailable(),GetLastGCTime());
    };
    if (ReuseHub60)
    {
        if (++ReuseHub60==10)
        {
            ReuseGC60=GetLastGCTime();
            GEngine->ForceGarbageCollection(true);
        }
        if (ReuseHub60<30) return;
        if (GetLastGCTime()<=ReuseGC60)
        {
            if (ReuseHub60<240) return;
            UE_LOG(LogTemp,Error,TEXT("Reuse60 no collection"));
            FPlatformMisc::RequestExit(false);
            return;
        }
        Record(TEXT("collected"));
        PreviousCast60.Reset();
        int32 Rounds=2;
        FParse::Value(FCommandLine::Get(),TEXT("ReuseCycles60="),Rounds);
        if (++ReuseRound60>=7*FMath::Clamp(Rounds,1,3))
        {
            ReuseRound60=-2;
            FPlatformMisc::RequestExit(false);
            return;
        }
        ReuseTick60=ReuseHub60=0;
        StartLiveMatch(false);
        return;
    }
    if (++ReuseTick60>720)
    {
        Record(TEXT("stalled"));
        UE_LOG(LogTemp,Error,TEXT("Reuse60 no transition"));
        FPlatformMisc::RequestExit(false);
        return;
    }
    if (ReuseTick60==6) Record(TEXT("fresh"));
    if (ReuseTick60<12) return;
    // Re-enter through StartLiveMatch with the regular walk-on. Use scripted
    // incidents only for the point at which the viewer leaves the match.
    if (Scenario && WalkOn>0.f) return;
    if (ReuseTick60<129 && Scenario) return;
    const int32 N=ReuseTick60-(Scenario?128:11);
    bool Exit=false;
    FPlayerInputCmd InputSample;
    InputSample.bShootPressed=InputSample.bLobPressed=InputSample.bSwitchPressed=true;
    InputSample.bThroughPressed=InputSample.bTacklePressed=true;
    InputSample.MoveY=1.f;
    auto Quiet=[&]()
    {
        return !PendingHumanCmd.bShootPressed && !PendingHumanCmd.bLobPressed &&
            !PendingHumanCmd.bSwitchPressed && !PendingHumanCmd.bThroughPressed &&
            !PendingHumanCmd.bTacklePressed && PendingHumanCmd.MoveY==0.f;
    };
    if (Scenario==0)
    {
        SetCameraMode(14);
        auto* PC=Cast<AFootballPlayerController>(World->GetFirstPlayerController());
        SetHumanInput(InputSample);
        const bool Focus=PC && !Quiet() && PC->ReviewFocusChange60() && Quiet();
        SetHumanInput(InputSample);
        SetPaused(true);
        const bool Cleared=Quiet();
        SetHumanInput(InputSample);
        UE_LOG(LogTemp,Display,TEXT("Input60 run=%d case=0 focus=%d pause=%d blocked=%d"),
            ReuseRound60,int(Focus),int(Cleared),int(Quiet()));
        Exit=true;
    }
    else if (Scenario==1)
    {
        if (N==1)
        {
            SetCameraMode(31);
            DebugPushSubBanner(TEXT("林"),TEXT("王"),62);
            FOfficialReview::AddTime(W);
        }
        if (N==16) { PlayMatchWhistle(2); Exit=true; }
    }
    else if (Scenario<=4)
    {
        if (N==1)
        {
            ReleaseBroadcast();
            FOfficialReview::Begin(W,Scenario==2?11:Scenario==3?13:12);
        }
        if (Scenario==4 && N>1 && N<=28 && W.Phase==EMatchPhase::LivePlay)
        {
            if (N<28) FOfficialReview::Approach(W,N-1);
            else FOfficialReview::Contact(W);
        }
        if (const auto* G=ReviewGraphic())
        {
            Exit=Scenario==3?G->DrawLines:Broadcast && Broadcast->Age>.38f;
            if (Exit)
            {
                const int32 LiveSeat=CameraMode;
                SetHumanInput(InputSample);
                const bool Blocked=Quiet();
                const bool Switchable=G->Switchable();
                const int32 OldSeat=G->Official;
                SetReviewView(1);
                const bool CorrectSeat=G->Official==(Switchable?1:OldSeat) && CameraMode==LiveSeat;
                if (Scenario!=3) RepeatReview();
                NudgeReview(1);
                const bool Held=G->Held;
                NudgeReview(-1);
                UE_LOG(LogTemp,Display,TEXT("Input60 run=%d case=%d replay=%d seat=%d blocked=%d"),
                    ReuseRound60,Scenario,int(Held && G->Held && Broadcast->Unchanged(W)),
                    int(CorrectSeat),int(Blocked && Quiet()));
            }
        }
    }
    else if (Scenario==5)
    {
        if (N==1) FOfficialReview::Begin(W,7);
        Exit=W.Blackout()>=.99f;
    }
    else
    {
        if (N==1)
        {
            W.Half=2; W.HomeAttackDir=-1; W.Config.ExtraTimeIfDraw=false;
            W.ReviewPeriodEnd();
            PeriodPresentation.Update(W,0,{-42,38,0});
        }
        Exit=CastReleased && PeriodPresentation.Age>=FPeriodPresentation::Opaque;
    }
    if (!Exit) return;
    Record(TEXT("leaving"));
    for(auto P:PlayerActors) PreviousCast60.Add(P.Get());
    for(auto P:MatchOfficials) PreviousCast60.Add(P.Get());
    if (BallActor) PreviousCast60.Add(BallActor.Get());
    EndMatchAndReturnToHub(false);
    Record(TEXT("hub"));
    ReuseHub60=1;
}
