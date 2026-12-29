// Editor-only, opt-in smoke test. The temporary career has a unique filename.
namespace YFWorldMap
{
    void Focus(const FYFViewCtx&,const FString&);
    void RequestVisit(const FYFViewCtx&,const FString&);
    void AnswerPurchase(const FYFViewCtx&,const FString&,bool);
}
namespace WorldReview
{
static void Step(FYFViewCtx C)
{
    static int Frame=0,Wait=0,Phase=0,Index=0,Scene=0;
    static FString File;
    static double LastTick=0;
    const double Clock=FPlatformTime::Seconds();
    if(LastTick>0) UE_LOG(LogTemp,Display,TEXT("WORLD frame phase=%d ms=%.3f"),Phase,(Clock-LastTick)*1000.);
    LastTick=Clock;
    FString Dir;
    if (!FParse::Value(FCommandLine::Get(),TEXT("WorldReport="),Dir)) return;
    auto* G=C.GI;
    auto* M=C.MatchMgr;
    auto& W=*C.State;
    auto Fail=[](FString Why){
        UE_LOG(LogTemp,Error,TEXT("WORLD FAILED %s"),*Why);
        FPlatformMisc::RequestExit(false);
    };
    if (++Frame>4500) {Fail(TEXT("timeout"));return;}
    if (Frame<24) return;
    auto Snap=[Dir](const FString& Name){
        FScreenshotRequest::RequestScreenshot(Dir/(Name+TEXT(".png")),true,false);
        UE_LOG(LogTemp,Display,TEXT("WORLD capture %s"),*Name);
    };
    auto Next=[](){++Phase; Wait=0;};
    FString Error;
    ++Wait;
    const FString Milan=TEXT("san_siro");
    switch(Phase)
    {
        case 0:
            File=TEXT("world_test_")+FGuid::NewGuid().ToString()+TEXT(".json");
            if (!G->OpenCareer(File,FDateTime(),true,Error)) {Fail(Error);return;}
            W.PickerClubId=TEXT("100");
            YFOpenWorld(C);
            Next();break;
        case 1:
            if (Wait==12) Snap(TEXT("overview"));
            if (Wait>17) { YFWorldMap::Focus(C,Milan);Next(); }
            break;
        case 2:
            if(FPlatformTime::Seconds()-W.ZoomStarted<.9) return;
            Snap(TEXT("picker")); Next(); break;
        case 3:
            if(Wait<5) return;
            YFWorldMap::Focus(C,Milan);
            if(!M->GetTour() || M->GetTour()->FilmVenue!=Milan || !M->GetTour()->SelectFilm(TEXT("old_trafford"),0)) {Fail(TEXT("film"));return;}
            Next();break;
        case 4:
        {
            auto T=M->GetTour();
            if(!T) {Fail(TEXT("lost film"));return;}
            if (!T->Ready) {Wait=0;return;}
            if(Wait==9) Snap(FString::Printf(TEXT("%s_%d"),*T->FilmVenue,Scene));
            if(Wait==13) T->ShotTime=6.5f;
            if(Wait==18) Snap(FString::Printf(TEXT("%s_%d_end"),*T->FilmVenue,Scene));
            if(Wait<22) return;
            Wait=0;
            if (++Scene==6) {Scene=0;++Index;}
            if(Index>=(FParse::Param(FCommandLine::Get(),TEXT("WorldAll"))?YFVenues::All().Num():1))
            {
                M->ExitTour(); Next(); return;
            }
            if(!T->SelectFilm(YFVenues::All()[Index].Id,Scene)) Fail(TEXT("switch"));
            break;
        }
        case 5:
            if(Wait<6) return;
            if(!G->SelectLeagueAndClub(TEXT("113"),TEXT("100"),true,Error,Milan)) {Fail(Error);return;}
            if(G->HomeVenue!=TEXT("old_trafford") || M->EnterTour(false,Milan)) {Fail(TEXT("locked"));return;}
            W.bShowClubPickerModal=W.WorldOpen=false;
            C.Refresh(); Next(); break;
        case 6:
            if(Wait==9) Snap(TEXT("hub"));
            if(Wait<14) return;
            YFOpenWorld(C); YFWorldMap::Focus(C,G->HomeVenue); W.ZoomStarted=0; Next(); break;
        case 7:
            if(Wait==8) Snap(TEXT("home"));
            if(Wait==12) {YFWorldMap::Focus(C,Milan); W.ZoomStarted=0;}
            if(Wait==20) Snap(TEXT("exchange"));
            if(Wait==24) YFWorldMap::RequestVisit(C,Milan);
            if(Wait==31) Snap(TEXT("purchase"));
            if(Wait==36)
            {
                if(!W.ConfirmPass || G->BalanceEur!=380000) {Fail(TEXT("premature charge"));return;}
                YFWorldMap::AnswerPurchase(C,Milan,false);
                if(W.ConfirmPass || G->CanVisit(Milan) || G->BalanceEur!=380000) {Fail(TEXT("cancel"));return;}
                G->BalanceEur=9999;
                YFWorldMap::RequestVisit(C,Milan);
            }
            if(Wait==44) Snap(TEXT("insufficient"));
            if(Wait==48)
            {
                YFWorldMap::AnswerPurchase(C,Milan,true);
                if(!W.ConfirmPass || G->BalanceEur!=9999 || G->CanVisit(Milan)) {Fail(TEXT("insufficient"));return;}
                YFWorldMap::AnswerPurchase(C,Milan,false);
                G->BalanceEur=380000;
                YFWorldMap::RequestVisit(C,Milan);
            }
            if(Wait==52)
            {
                YFWorldMap::AnswerPurchase(C,Milan,true);
                YFWorldMap::AnswerPurchase(C,Milan,true);
                G->BuyExchange(Milan);
                if(W.ConfirmPass || G->BalanceEur!=370000 || !G->CanVisit(Milan)) {Fail(G->ExchangeNotice);return;}
            }
            if(Wait==60) Snap(TEXT("unlocked"));
            if(Wait<65) return;
            G->LogoutPlayer();
            for (const auto& Row:G->CareerFiles()) if(Row.File==File && !G->OpenCareer(File,Row.Modified,false,Error)) {Fail(Error);return;}
            YFWorldMap::RequestVisit(C,Milan);
            if(G->BalanceEur!=370000 || !G->CanVisit(Milan) || W.ConfirmPass || !M->GetTour()) {Fail(TEXT("reload"));return;}
            UE_LOG(LogTemp,Display,TEXT("WORLD paid once, reloaded"));
            Next();break;
        case 8:
            if(Wait==9) Snap(TEXT("flight"));
            if(!M->FlightTo.IsEmpty()) return;
            Next();break;
        case 9:
        {
            auto T=M->GetTour();
            if(!T || !T->Ready || T->Failed) {Fail(TEXT("tour"));return;}
            auto* PC=M->GetWorld()->GetFirstPlayerController();
            if(Wait==12) { Snap(TEXT("tour")); if(PC->bShowMouseCursor) Fail(TEXT("capture")); }
            if(Wait==15 || Wait==21 || Wait==16 || Wait==22)
            {
                const bool Down=Wait==15 || Wait==21;
                FInputKeyEventArgs Key(PC->GetWorld()->GetGameViewport()->Viewport,FInputDeviceId::CreateFromInternalId(0),
                    EKeys::Escape,Down?IE_Pressed:IE_Released,Down?1.f:0.f,false,FPlatformTime::Cycles64());
                PC->InputKey(Key);
            }
            if(Wait==19 && !PC->bShowMouseCursor) Fail(TEXT("cursor"));
            if(Wait==26)
            {
                if(PC->bShowMouseCursor) Fail(TEXT("recapture"));
                T->VisitCity();
                if(!T->City) Fail(TEXT("district"));
            }
            if(Wait==40) Snap(TEXT("city"));
            if(Wait>46) {M->ExitTour();Next();}
            break;
        }
        case 10:
            if (Wait<8) return;
            if (M->GetViewMode()!=EAppViewMode::HubStadiumVista || G->HomeVenue!=TEXT("old_trafford") ||
                G->CalendarDayOfSeason!=1 || !M->GetWorld()->GetFirstPlayerController()->bShowMouseCursor)
            { Fail(TEXT("return"));return; }
            if(!G->DeleteCareer(File,G->LocalStamp,Error)) {Fail(Error);return;}
            G->UserClubNumericId=100;
            G->UserCupFixtures.Reset();
            {
                FLeagueFixture Test;
                Test.HomeClubId=109;Test.AwayClubId=100;Test.DayOfSeason=G->CalendarDayOfSeason;
                G->LeagueFixtures={Test};
            }
            M->StartLiveMatch(false);
            if(M->FlightTo!=TEXT("bernabeu")) {Fail(TEXT("away flight"));return;}
            Next();break;
        case 11:
            if(Wait==10) Snap(TEXT("away"));
            if(M->FlightTo.IsEmpty()) Next();
            break;
        case 12:
            if(Wait==9) Snap(TEXT("kickoff"));
            if(Wait==16)
            {
                M->EndMatchAndReturnToHub(false);
                if(M->FlightFrom!=TEXT("bernabeu") || M->FlightTo!=TEXT("old_trafford")) {Fail(TEXT("return flight"));return;}
                Next();
            }
            break;
        case 13:
            if(Wait==7) Snap(TEXT("return"));
            if(M->FlightTo.IsEmpty()) Next();
            break;
        case 14:
            if(Wait==9) {UE_LOG(LogTemp,Display,TEXT("WORLD COMPLETE"));FPlatformMisc::RequestExit(false);}
            break;
    }
}
}
