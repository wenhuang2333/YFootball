// Standalone, memory-only fixture. No write-back to club or match data.
#if WITH_EDITOR
namespace ReviewPenaltyDrill {
static void Step(AFootballMatchManager* M){
    static int Case=0,Wait=0,Count=0;
    static const TCHAR* Tags[]={TEXT("attack"),TEXT("defend"),TEXT("homeFirst"),TEXT("awayFirst")};
    if(++Count>4400){UE_LOG(LogTemp,Error,TEXT("Drill27 stalled")); FPlatformMisc::RequestExit(false);return;}
    auto Start=[&](){
        if(auto* Sky=Cast<AMatchdayAtmosphere>(UGameplayStatics::GetActorOfClass(M,AMatchdayAtmosphere::StaticClass()))){
            Sky->SetWeather(EGroundWeather(Case));
            Sky->SetNight(Case==3);
        }
        TArray<FFootballPlayerCard> A,B;
        for(int I=0;I<11;I++){
            FFootballPlayerCard C;
            C.NameCN=FString::Printf(TEXT("A-%02d"),I);
            C.HeightCm=180; C.WeightKg=75; C.bLeftFoot=I%2==0;
            A.Add(C);
            C.NameCN=FString::Printf(TEXT("B-%02d"),I);
            B.Add(C);
        }
        M->EnterTrainingPenalty(A,B,4,0,3,1,Case%2==0,Case>=2,FLinearColor::Red,FLinearColor::Blue);
        UE_LOG(LogTemp,Display,TEXT("Drill27 start %s"),Tags[Case]);
    };
    if(Count<60) return;
    if(Count==60){Start();return;}
    const auto& D=M->GetPenaltyDrillState();
    auto Snap=[&](const TCHAR* K){
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/FString::Printf(TEXT("Drill27_%d_%s.png"),Case,K),true,false);
    };
    if(Case==0 && D.AttemptCount==1 && D.Phase==EDrillPhase::Settled && Wait>=11) return;
    if(D.Phase==EDrillPhase::Ready){
        ++Wait;
        if(Wait==8 && !D.AttemptCount) Snap(TEXT("ready"));
        if(Wait<(D.AttemptCount?5:20)) return;
        Wait=0;
        const auto Swipe=YDrill::EvaluatePenaltySwipe(500,360,500+(D.AttemptCount%2?148:-126),D.bUserAttacks && D.AttemptCount>=6?85:285,Case==1?5.f:.4f,220,D.bUserAttacks);
        M->SubmitPenaltyUserSwipe(Swipe);
    }else if(D.Phase==EDrillPhase::Settled){
        ++Wait;
        if(Wait==3){
            UE_LOG(LogTemp,Display,TEXT("Drill27 %s kick=%d attack=%d taker=%s keeper=%s timed=%d result=%d score=%d-%d winner=%d"),Tags[Case],D.AttemptCount,D.bUserAttacks,*D.TakerName,*D.KeeperName,D.LastSwipe.bTimedOut,int(D.LastRes.Outcome),D.ShootoutScore.Goals[0],D.ShootoutScore.Goals[1],D.ShootoutScore.Winner);
            if(D.AttemptCount==1) Snap(TEXT("result"));
            if(D.ShootoutScore.Winner>=0) Snap(TEXT("end"));
        }
        if(Wait<12) return;
        Wait=0;
        if(Case==0 && D.AttemptCount==1) return; // auto-advance after 2.8 seconds
        if(Case>=2 && D.ShootoutScore.Winner<0){M->AdvancePenaltyDrillNextRound();return;}
        if(Case>=2){
            M->RestartPenaltyDrillShootout();
            if(D.AttemptCount || D.UserTakerIdx!=4 || D.OppTakerIdx!=3 || D.ShootoutScore.Winner!=-1 || D.ShootoutMarks[0].Num() || D.ShootoutMarks[1].Num() || D.bUserAttacks!=(Case==2))
                UE_LOG(LogTemp,Error,TEXT("Drill27 restart failed"));
        }
        M->ExitTrainingDrill();
        if(M->IsTrainingSandbox()) UE_LOG(LogTemp,Error,TEXT("Drill27 exit failed"));
        if(++Case<4) Start();
        else {UE_LOG(LogTemp,Display,TEXT("Drill27 complete"));FPlatformMisc::RequestExit(false);}
    }else Wait=0;
}
}
#endif
