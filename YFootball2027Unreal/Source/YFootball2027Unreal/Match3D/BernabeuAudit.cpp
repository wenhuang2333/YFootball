#include "Match3D/BernabeuClimate.h"
#if WITH_EDITOR
#include "Match3D/BernabeuShow.h"
#include "Match3D/FootballMatchManager.h"
#include "Match3D/MatchdayAtmosphere.h"
#include "Data/YFootballGameInstance.h"
#include "Camera/CameraActor.h"
#include "Components/DirectionalLightComponent.h"
#include "UnrealClient.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include "Containers/Ticker.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"

void ABernabeuClimate::Review(float Dt)
{
    if(!Match.IsValid() || !Sky.IsValid()) return;
    if(ReviewPath.IsEmpty())
    {
#if CSV_PROFILER
        static const bool Whistle=FParse::Param(FCommandLine::Get(),TEXT("Bern54End")) &&
            FParse::Param(FCommandLine::Get(),TEXT("YFUseStarterDB"));
        if(Whistle && !EndFrames && bLive && Match->GetSimWorld().Phase==YSim::EMatchPhase::FullTime)
        {
            ++EndFrames;
            UE_LOG(LogTemp,Display,TEXT("MADRID54 full time %d-%d"),Match->GetSimWorld().HomeGoals,Match->GetSimWorld().AwayGoals);
            FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Count=105](float) mutable {
                if(--Count>0) return true;
                if(FCsvProfiler::IsCapturing()) FCsvProfiler::Get()->EndCapture();
                return false;
            }));
        }
#endif
        return;
    }
    if(EndFrames>0) return;
    const int F=AuditFrame++;
    static const bool NoCapture=FParse::Param(FCommandLine::Get(),TEXT("Bern54NoShots"));
    auto Shot=[&](FString Name,bool UI=false)
    {
        const auto Mix=Sky->ExteriorMix();
        UE_LOG(LogTemp,Display,TEXT("MADRID54 shot %s frame=%d time=%d weather=%d mix=%.3f,%.3f,%.3f wet=%.2f frost=%.2f sun=%.3f people=%d parasols=%d roof=%.3f road=%.3f boarding=%.3f show=%d"),
            *Name,F,int32(Period),int32(Sky->Weather),Mix.X,Mix.Y,Mix.Z,Water,Frost,Key.IsValid()?Key->Intensity:-1.f,
            bStreetDrawn?VisibleWalkers:0,bStreetDrawn?VisibleParasols:0,Show.IsValid()?Show->Coverage():0.,
            Show.IsValid()?Show->RoadSeconds():0.,Show.IsValid()?Show->BusDwell():-1.,Show.IsValid() && Show->IsCelebrating());
        if(!NoCapture) FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/(Name+TEXT(".png")),UI,false);
    };
    auto Finish=[&]()
    {
        if(Controls) TogglePanel();
        LeaveLens();
        UE_LOG(LogTemp,Display,TEXT("MADRID54 review end %s frames=%d step=%.5f"),*ReviewPath,F,Dt);
#if CSV_PROFILER
        if(NoCapture && FCsvProfiler::IsCapturing())
        {
            ++EndFrames;
            FCsvProfiler::Get()->EndCapture();
            return;
        }
#endif
        FPlatformMisc::RequestExit(false);
    };
    auto Weather=[&](int W)
    {
        OverrideWeather(W);
        Water=W==2?1.f:0.f;
        Frost=W==3?1.f:0.f;
        Last=FVector(-1);
    };
    struct FView {FVector Eye,Target;float Angle;};
    const FView City={{24300,31100,21100},{0,0,2700},59};
    const FView Gate={{2450,12470,165},{1625,10550,270},75};
    const FView Plaza={{1280,11150,235},{3390,10480,443},78};
    const FView Facade={{-9240,18200,534},{0,0,3460},66};
    const FView Road={{7900,17910,211},{-1500,18430,117},54};
    const FView Platform={{1250,16590,157},{2940,17300,131},54};
    const FView Fare={{2110,17001,157},{2800,17330,138},67};
    const FView Home={{-11630,8030,1040},{-16430,3800,1180},62};
    const FView Faces={{410,4030,245},{720,4350,195},48};
    const FView Field={{4700,3400,510},{-1230,-820,940},82};
    const FView Upper={{0,3110,2500},{0,-3000,3100},84};
    const FView Turn={{3900,12490,179},{3570,12415,157},64};
    const FView Crossing={{1100,18400,773},{3560,18991,24},71};
    const FView Outside={{19500,26320,14200},{0,0,8230},64};
    const FView Skyline={{-4400,-24700,7530},{0,0,11020},73};
    const FView Up={{0,3010,530},{0,-1930,5000},91};
    const FView Sparks={{3850,3300,182},{5500,1750,396},74};
    const FView Flight={{1134,24740,1725},{0,0,9240},70};
    auto View=[&](FView A){SetLens(A.Eye,A.Target,A.Angle);};
    if(F==0)
    {
        UE_LOG(LogTemp,Display,TEXT("MADRID54 review begin %s campus=%d"),*ReviewPath,bCampus);
        SetTimeOfDay(bCampus?EMadridTime::Morning:EMadridTime::Afternoon,0);
        Weather(0);
    }
    if(ReviewPath==TEXT("campus"))
    {
        if(!bCampus)
        {
            if(F==24)
            {
                auto* GI=CastChecked<UYFootballGameInstance>(GetGameInstance());
                GI->HomeVenue=TEXT("bernabeu");
                Match->EnterAcademy3DMode();
            }
            if(F>300) Finish();
            return;
        }
        const FView Grounds[]={
            {{3100,125600,490},{0,123100,575},69},
            {{17600,106100,2090},{24100,99600,450},66},
            {{9700,152500,28600},{0,119100,200},86},
            {{8950,124000,780},{15800,116000,250},73},
            {{900,124740,168},{-400,124180,123},68},
            {{14900,137954,171},{16700,137920,143},61}};
        const int I=F/170,K=F%170;
        if(I>=25){if(K==5) Finish();return;}
        const int T=I%5,W=I/5;
        if(!K){ if(!T) Weather(W);SetTimeOfDay(EMadridTime(T),0); }
        if(K>=50)
        {
            int J=(K-50)/20;
            if(!((K-50)%20)) View(Grounds[J]);
            if((K-50)%20==18) Shot(FString::Printf(TEXT("Campus_%d_%d_%d"),T,W,J));
        }
        return;
    }
    if(!Show.IsValid()){if(F>20) Finish();return;}
    auto Start=[&](){Match->StartLiveMatch(false);};
    if(ReviewPath==TEXT("preview") || ReviewPath==TEXT("review"))
    {
        const bool Short=ReviewPath==TEXT("preview");
        if(!F) View(Gate);
        if(F==61) Shot(TEXT("MadridDetail"));
        if(F==63) View(Turn);
        if(F==80) Shot(TEXT("Walkers"));
        if(F==83) View(Plaza);
        if(F==98) Shot(TEXT("MadridPlaza"));
        if(F==99) View(City);
        if(F==117) Shot(TEXT("MadridCity"));
        if(F==119){View(Road);SetTimeOfDay(EMadridTime::Noon,0);}
        if(F==142) Shot(TEXT("MadridRoadSun"));
        if(F==143){View(Facade);SetTimeOfDay(EMadridTime::Morning,0);}
        if(F==165) Shot(TEXT("MadridEast"));
        if(F==167){View(Outside);SetTimeOfDay(EMadridTime::Night,0);Show->PlayCelebration(EMadridCelebration::Trophy);}
        if(F==227 || F==304) Shot(FString::Printf(TEXT("Shell%d"),F));
        if(F==229){View(Flight);}
        if(F==307){TogglePanel();SelectControl(2,3);}
        if(F==324) Shot(TEXT("Panel"),true);
        if(F==327){TogglePanel();Weather(2);View(Platform);}
        if(F==387) Shot(TEXT("Shelter"));
        if(F==390){View(Turn);}
        if(F==413) Shot(TEXT("RainWear"));
        if(Short){if(F==419) Finish();return;}
        if(F==415){View(Gate);}
        if(F==439) Shot(TEXT("GateWet"));
        if(F==440){View(Home);}
        if(F==460) Shot(TEXT("MadridHomesNight"));
        if(F==461){Weather(0);Start();View(Field);SetTimeOfDay(EMadridTime::Noon,0);}
        if(F==462) Show->StopCelebration();
        // The previous rain lasts 134 frames. Let the real 18-second
        // drive rewind that distance, then allow the view to settle.
        // Neither the live roof nor its weather response is accelerated.
        constexpr int RainFrames=461-327;
        const int Dry=F-(461+RainFrames+36);
        if(Dry==0) Shot(TEXT("MadridLightOpen"));
        if(Dry==2){View(Faces);}
        if(Dry==25) Shot(TEXT("MadridFaces"));
        if(Dry==26) View(Upper);
        if(Dry==42) Shot(TEXT("MadridUpper"));
        if(Dry==44){View(Field);Show->SetRoofClosed(true);}
        if(Dry==314 || Dry==597) Shot(Dry==314?TEXT("MadridLightHalf"):TEXT("MadridLightClosed"));
        if(Dry==599){SelectControl(0,4);View(Up);}
        if(Dry==704) Shot(TEXT("NightClosed"));
        if(Dry==706){Show->PlayCelebration(EMadridCelebration::Goal);View(Sparks);}
        if(Dry==734) Shot(TEXT("JetClosed"));
        if(Dry==737){View(Upper);}
        if(Dry==756) Shot(TEXT("ArenaGoal"));
        if(Dry==764) Finish();
        return;
    }
    if(ReviewPath==TEXT("gallery") || ReviewPath==TEXT("weather"))
    {
        const bool Bowl=ReviewPath==TEXT("weather");
        if(!F && Bowl) Start();
        if(F==1 && Bowl) Show->StopCelebration();
        // Establish precipitation materials before each photo. The separate
        // flow route lets them build up and dry out at normal gameplay speed.
        const int Length=Bowl?109:128;
        // Settle the 18 s roof before comparing five skies for one weather.
        // A separate route records the whole roof travel under identical sun.
        constexpr int Settle=558;
        int PhotoFrame=F;
        for(int Shift:{2,4})
        {
            const int At=5*Length*Shift;
            if(PhotoFrame<At) break;
            if(PhotoFrame==At){Weather(Shift);View(Bowl?Field:Outside);}
            if(PhotoFrame<At+Settle) return;
            PhotoFrame-=Settle;
        }
        const int I=PhotoFrame/Length,K=PhotoFrame%Length;
        const int W=I/5,T=I%5;
        if(I>=25){if(K==5) Finish();return;}
        if(!K)
        {
            SetTimeOfDay(EMadridTime(T),0);
            if(!T && W!=2 && W!=4) Weather(W);
            View(Bowl?Field:Outside);
        }
        const FView B[]={Field,Upper,Up,{{-2050,3640,340},{-1440,4390,223},52}};
        const FView A[]={Outside,Road,Gate,Home,Facade};
        const int Wait=52,Step=14;
        if(K>=Wait && K<Wait+(Bowl?4:5)*Step)
        {
            const int J=(K-Wait)/Step;
            if((K-Wait)%Step==0) View(Bowl?B[J]:A[J]);
            if((K-Wait)%Step==Step-1) Shot(FString::Printf(TEXT("%s_%d_%d_%d"),Bowl?TEXT("Arena"):TEXT("Town"),T,W,J));
        }
        return;
    }
    if(ReviewPath==TEXT("boarding"))
    {
        if(F==0){SetTimeOfDay(EMadridTime::Noon,0);View({{2744,17077,159},{2904,17322,124},69});}
        if(F==116) View({{1910,17122,164},{2910,17354,141},56});
        if(F==228) View({{3831,16801,214},{2910,17418,135},64});
        for(int Mark:{7,19,28,42,67,94,111,135,158,181,199,210,225,247,263,282,310})
            if(F==Mark) Shot(FString::Printf(TEXT("Board_%03d"),F));
        if(F==318) Finish();
        return;
    }
    if(ReviewPath==TEXT("sunpath"))
    {
        const int Step=F/123,K=F%123;
        if(Step>=6){if(K==2) Finish();return;}
        if(!F) View(Outside);
        if(!K) SetTimeOfDay(EMadridTime(Step%5),Step?3.f:0.f);
        if(K==19 || K==45 || K==67 || K==103 || K==120)
            Shot(FString::Printf(TEXT("Path_%d_%03d"),Step,K));
        if(K==120 && Key.IsValid()) UE_LOG(LogTemp,Display,TEXT("MADRID54 light end period=%d power=%.3f rot=%s"),
            int32(Period),Key->Intensity,*Key->GetComponentRotation().ToString());
        return;
    }
    if(ReviewPath==TEXT("flow") || ReviewPath==TEXT("walk"))
    {
        const bool Wet=ReviewPath==TEXT("walk");
        if(!F){SetTimeOfDay(Wet?EMadridTime::Dusk:EMadridTime::Afternoon,0);if(Wet) Weather(2);View(Platform);}
        if(F==33) View(Fare);
        if(F==175) View(Road);
        if(F==331) View(Crossing);
        if(F==617) View({{2300,17920,161},{2960,19400,132},66});
        if(F==856) View(Crossing);
        if(F==920 && Wet) OverrideWeather(0);
        if(F==1042) View(Road);
        if(F==1117) View(Plaza);
        if(F==1199) View(Turn);
        if(F==1281) View(Gate);
        if(F==1360) View(Platform);
        if(F>=4 && (F%31==14 || F==164 || F==905 || F==943)) Shot(FString::Printf(TEXT("Flow_%04d"),F));
        if(F==1470) Finish();
        return;
    }
    if(ReviewPath==TEXT("film") || ReviewPath==TEXT("demo"))
    {
        const bool Cinematic=ReviewPath==TEXT("film");
        auto Record=[&](int StartFrame,int Length,int First)
        {
            if(F>=StartFrame && F<StartFrame+Length) Shot(FString::Printf(TEXT("Clip_%04d"),First+(F-StartFrame)));
        };
        if(Cinematic)
        {
            if(!F){SetTimeOfDay(EMadridTime::Night,0);View(Skyline);}
            if(F==87) Show->PlayCelebration(EMadridCelebration::Trophy);
            Record(90,270,0);
            if(F==368) Finish();
        }
        else
        {
            if(!F){SetTimeOfDay(EMadridTime::Dusk,0);View(Fare);}
            if(F==144) View(Road);
            if(F==287) View(Crossing);
            if(F==552){Weather(2);View(Gate);}
            Record(23,120,0);
            Record(166,120,120);
            Record(310,240,240);
            Record(617,150,480);
            if(F==776) Finish();
        }
        return;
    }
    if(ReviewPath==TEXT("effects"))
    {
        if(!F){Start();SetTimeOfDay(EMadridTime::Night,0);View(Skyline);}
        if(F==1) Show->StopCelebration();
        if(F<55) return;
        int T=F-55,I=T/292,K=T%292;
        if(I>=9){if(K==6) Finish();return;}
        if(!K)
        {
            const FView Mood[]={Skyline,Outside,Flight,Up,Sparks,Upper,Outside,Flight,Skyline};
            View(Mood[I]);SetTimeOfDay(I<6?EMadridTime::Night:I==6?EMadridTime::Dusk:I==7?EMadridTime::Noon:EMadridTime::Morning,0);
        }
        if(K==19) Show->PlayCelebration(EMadridCelebration(I%3));
        if(K==15 || K==33 || K==51 || K==62 || K==78 || K==95 || K==117 || K==146 || K==187 || K==215 || K==253 || K==290)
            Shot(FString::Printf(TEXT("Cue_%d_%03d"),I,K));
        return;
    }
    if(ReviewPath==TEXT("check"))
    {
        if(F==1){View(Outside);SetTimeOfDay(EMadridTime::Dusk,0);}
        auto Press=[&](const FKey& Button,int Frame)
        {
            if(F!=Frame && F!=Frame+2) return;
            auto* Player=GetWorld()->GetFirstPlayerController();
            if(!Player) return;
            const bool Down=F==Frame;
            Player->InputKey(FInputKeyEventArgs::CreateSimulated(Button,Down?IE_Pressed:IE_Released,Down?1.f:0.f));
        };
        Press(EKeys::Zero,5);Press(EKeys::F6,10);Press(EKeys::F7,12);Press(EKeys::F8,15);
        if(F==21)
            UE_LOG(LogTemp,Display,TEXT("MADRID54 key panel=%d time=%d weather=%d roof=%d"),
                Controls.IsValid(),int32(Period),int32(Sky->Weather),Show->Coverage()>.001f);
        Press(EKeys::Zero,23);
        if(F==28)
        {
            UE_LOG(LogTemp,Display,TEXT("MADRID54 key returned=%d"),!Controls.IsValid() && !Lens.IsValid());
            if(Controls) TogglePanel();
            Weather(0);
            SetTimeOfDay(EMadridTime::Dusk,0);
            View(Outside);
        }
        if(F==46)
        {
            Show->PlayCelebration(EMadridCelebration::Opening);
            const bool ActiveStart=Show->IsCelebrating();
            SetFireworksEnabled(false);
            Show->PlayCelebration(EMadridCelebration::Trophy);
            UE_LOG(LogTemp,Display,TEXT("MADRID54 controls start=%d mute=%d"),ActiveStart,!Show->IsCelebrating());
            SetFireworksEnabled(true);
            Show->AuditEventRouting();
        }
        if(F==57){TogglePanel();SelectControl(1,2);SelectControl(0,4);SelectControl(2,3);SelectControl(3,2);}
        if(F==148) Shot(TEXT("Settings"),true);
        if(F==157) {SelectControl(4,0);SelectControl(4,1);}
        if(F==161){View(Outside);Show->StopCelebration();}
        if(F==280) Shot(TEXT("Calendar"));
        if(F==294) Finish();
        return;
    }
    if(!F) UE_LOG(LogTemp,Error,TEXT("MADRID54 unknown review %s"),*ReviewPath);
    if(F>=8) Finish();
}
#endif
