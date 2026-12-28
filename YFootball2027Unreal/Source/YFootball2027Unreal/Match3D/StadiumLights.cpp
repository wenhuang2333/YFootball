#include "MatchdayAtmosphere.h"
#include "SupporterSection.h"
#include "PlayingSurface.h"
#include "FootballPlayerActor.h"
#include "FootballBallActor.h"
#include "PerformanceReview.h"
#include "FootballMatchManager.h"
#include "Components/SpotLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "EngineUtils.h"
#include "Camera/CameraActor.h"
#include "GameFramework/PlayerController.h"
#include "UnrealClient.h"

void AMatchdayAtmosphere::SetAttendance(float Ratio)
{
    for (TActorIterator<ASupporterSection> It(GetWorld()); It; ++It) It->SetAttendance(Ratio);
    UE_LOG(LogTemp,Display,TEXT("Ticket demand %.3f"),Ratio);
}

void AMatchdayAtmosphere::Opening(float Ratio)
{
    SetAttendance(Ratio);
    Ceremony=4.f;
    StartFountains(true);
}

void AMatchdayAtmosphere::SetNight(bool Enabled)
{
    Night=Enabled;
    LightBanks();
    for (UMaterialInstanceDynamic* M:Lamps) M->SetScalarParameterValue(TEXT("Night"),Night?1:0);
    ApplyWeather();
}

void AMatchdayAtmosphere::CreateBanks()
{
    for (int32 I=0; I<8; ++I)
    {
        const bool Stand=I>=4;
        const float X=(I&1)?3000:-3000, Y=(I&2)?3670:-3670;
        FVector P(X,Y,Y>0?1420:3410);
        FVector Aim(X*.84,Stand?Y*1.45:Y*.14,Stand?780:0);
        auto* L=NewObject<USpotLightComponent>(this);
        L->SetMobility(EComponentMobility::Movable);
        L->SetWorldLocationAndRotation(P,(Aim-P).Rotation());
        L->SetIntensityUnits(ELightUnits::Candelas);
        L->SetLightColor(Stand?FLinearColor(1,.52,.34):FLinearColor(.86,.93,1));
        L->SetInnerConeAngle(Stand?28:32);
        L->SetOuterConeAngle(Stand?58:56);
        L->SetAttenuationRadius(Stand?5300:9900);
        // Only the primary bank projects a local shadow. The other lights share the directional key.
        L->SetCastShadows(I==0);
        L->SetCastRaytracedShadows(ECastRayTracedShadow::Disabled);
        if(!Stand)
        {
            L->SetSourceRadius(36.f);
            L->SetSoftSourceRadius(65.f);
            L->SetShadowBias(.34f);
            L->SetLightColor(Y>0?FLinearColor(.79,.89,1):FLinearColor(1,.957,.886));
        }
        L->SetIntensity(0);
        L->RegisterComponent();
        Banks.Add(L);
    }
}

void AMatchdayAtmosphere::LightBanks()
{
    for (int32 I=0; I<Banks.Num(); ++I)
    {
        const float Ramp=FMath::SmoothStep(0.f,1.f,4.f-Ceremony-(I%4)*.58f);
        const float Power=I>=4?1150.f:((I&2)?3980.f:5140.f);
        Banks[I]->SetIntensity(Power*Ramp*(Night?1.f:.35f*FMath::SmoothStep(0.f,1.f,Ceremony)));
    }
}

#if WITH_EDITOR
#include "Match3D/BernabeuCapture.h"
#include "Match3D/BoxReview.inl"
void AMatchdayAtmosphere::Audit()
{
    auto* PC=GetWorld()->GetFirstPlayerController();
    if (!PC || ++TestFrame<100) return;
    const int32 Frame=TestFrame-100;
    if (Season)
    {
        TActorIterator<AFootballMatchManager> Manager(GetWorld());
        if (!Manager) return;
        if (!Frame) { SetNight(true); Manager->StartLiveMatch(false); }
        const auto& W=Manager->GetSimWorld();
        const int32 Stage=FMath::Min(3,int32(W.MatchMinutes/22.5f));
        if (Stage!=TestStage)
        {
            SetWeather(EGroundWeather(Stage));
            TestStage=Stage;
        }
        if (Frame%150==0 || W.Phase==YSim::EMatchPhase::FullTime)
            UE_LOG(LogTemp,Display,TEXT("Fixture %d %.2f half %d score %d-%d players %d"),Frame,W.MatchMinutes,W.Half,W.HomeGoals,W.AwayGoals,int32(W.Players.size()));
        unsigned Starts=0,Touches=0,Retained=0;
        for(const auto& P:W.Players){
            Starts+=P.SkillStarts;Touches+=P.SkillTouches;Retained+=P.SkillRetained;
        }
        static unsigned LastTouches=0;
        if(!Frame)LastTouches=0;
        if(LastTouches!=Touches){
            LastTouches=Touches;
            UE_LOG(LogTemp,Display,TEXT("Live33 frame=%d minute=%.2f starts=%u contacts=%u retained=%u"),Frame,W.MatchMinutes,Starts,Touches,Retained);
            if(FParse::Param(FCommandLine::Get(),TEXT("CaptureSkills33")) && Frame%825!=325 && Frame!=160 && Frame!=45 && W.Phase==YSim::EMatchPhase::LivePlay)
                FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/FString::Printf(TEXT("LiveSkill%d"),Frame),false,false);
        }
        if (FParse::Param(FCommandLine::Get(), TEXT("CaptureBox64"))) BoxReview::Observe(W, Frame);
        if(FParse::Param(FCommandLine::Get(),TEXT("CaptureActions34")))
            ReviewLiveAthletes(*Manager,PC,Frame,Stage);
        if (W.Phase==YSim::EMatchPhase::FullTime) {
            UE_LOG(LogTemp,Display,TEXT("Totals33 starts=%u contacts=%u retained=%u"),Starts,Touches,Retained);
            unsigned Braces=0,Seconds=0,SkillContacts=0;
            for(const auto& P:W.Players){Braces+=P.BodyContacts;Seconds+=P.SecondSaves;SkillContacts+=P.SkillTouches;}
            UE_LOG(LogTemp,Display,TEXT("Match25 reactions %u second_saves %u skill_contacts %u"),Braces,Seconds,SkillContacts);
            Season=false;
            if (Sward && FParse::Param(FCommandLine::Get(),TEXT("TurfContact")))
            {
                const FVector Aim=Sward->RecentContact(), Eye=Aim+FVector(59,-120,113);
                PC->SetViewTarget(GetWorld()->SpawnActor<ACameraActor>(Eye,(Aim-Eye).Rotation()));
                UE_LOG(LogTemp,Display,TEXT("Final turf contact %s"),*Aim.ToString());
                ContactFrames=24;
            }
            return;
        }
        if ((Frame==45 || Frame%825==325 || Frame==160) && !FParse::Param(FCommandLine::Get(),TEXT("NoFixtureShots")))
            BernabeuCapture::Request(FString::Printf(TEXT("Fixture%d"),Frame));
        return;
    }
    const int32 Index=Frame/90, F=Frame%90;
    if (Index>13) return;
    if (!F)
    {
        FVector Eye(0,-3320,300),Aim(0,-4600,350);
        if (Index==0) SetAttendance(.48f);
        if (Index==1) SetAttendance(1.f);
        if (Index==3 || Index==4) { Eye={0,2450,1030}; Aim={0,-4600,600}; }
        if (Index==4) SetNight(true);
        if (Index==5 || Index==6) { Eye={-10330,10350,203}; Aim={-11000,11240,194}; }
        if (Index==6) SetNight(false);
        if (Index>=7 && Index<=9) { Eye={-9350,10900,310}; Aim={-9340,8700,465}; SetWeather(EGroundWeather(Index-6)); }
        if (Index==10) { Eye={-110,-4230,680}; Aim={1400,-1900,100}; SetWeather(EGroundWeather::Rain); }
        if (Index==11) { Eye={-5200,118670,174}; Aim={-4220,118000,343}; }
        if (Index==12) { Eye={-9350,10900,600}; Aim={-9340,8700,1220}; }
        if (Index==13) { Eye={-9350,10900,310}; Aim={-9340,8700,465}; SetWeather(EGroundWeather::Clear); }
        PC->SetViewTarget(GetWorld()->SpawnActor<ACameraActor>(Eye,(Aim-Eye).Rotation()));
    }
    if (Index==2 && F==45) CelebrateGoal();
    if (F==80)
    {
        UE_LOG(LogTemp,Display,TEXT("Stadium audit %d wet %.3f snow %.3f"),Index,Puddle,Pack);
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/FString::Printf(TEXT("Stadium%d.png"),Index),false,false);
    }
}
#endif

#if WITH_EDITOR
void AMatchdayAtmosphere::PitchAudit()
{
    auto* PC=GetWorld()->GetFirstPlayerController();
    if (!PC || ++TestFrame<90) return;
    const int F=TestFrame-90;
    // Isolated pose inspection after the weather series, never in a live match.
    if (F==1490) {Pack=Puddle=0;for(TActorIterator<AFootballPlayerActor> It(GetWorld());It;++It) It->SetActorHiddenInGame(true); SetWeather(EGroundWeather::Overcast);PC->SetViewTarget(GetWorld()->SpawnActor<ACameraActor>(FVector(0,2910,1510),FRotator(-29,-90,0)));}
    if (F==1640) FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("CloudReview.png"),false,false);
    if (F==1644) {SetWeather(EGroundWeather::Snow); PC->SetViewTarget(GetWorld()->SpawnActor<ACameraActor>(FVector(150,210,118),FRotator(-49,90,0)));}
    if (Sward && F==2090) Sward->ReviewContact(0);
    if (F==2110) FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("Sole.png"),false,false);
    if (F==2120) SetWeather(EGroundWeather::Rain);
    if (F==2330)
    {
        const FVector NearEye(151,203,33), NearAim(150,310,4);
        PC->SetViewTarget(GetWorld()->SpawnActor<ACameraActor>(NearEye,(NearAim-NearEye).Rotation()));
    }
    if (Sward && F==2360) Sward->ReviewContact(3);
    if (F==2363) FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("BootSpray.png"),false,false);
    if (F>=2400 && F<=2423)
        for(TActorIterator<AFootballBallActor> It(GetWorld());It;++It)
        {
            It->SetActorHiddenInGame(F==2423);
            YSim::FSimBall Sample{};
            Sample.Pos={1.5f+.124f*(F-2410),3.10f,YSim::BallRadius};
            Sample.Vel={3.72f,0,0};
            It->SyncFromSim(Sample,1.f/30.f);
        }
    if (Sward && F==2410) Sward->ReviewContact(2);
    if (F==2413) FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("Splash.png"),false,false);
    if (Sward && F==2440) Sward->ReviewContact(1);
    if (F==2444) FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("Divot.png"),false,false);
    if (F==1456)
    {
        auto* Player=GetWorld()->SpawnActor<AFootballPlayerActor>();
        Player->ConfigureAppearance(0,false,1.8f,75.f,FLinearColor::Red,FLinearColor::White);
        YSim::FSimPlayer Pose{};
        Pose.Pos.X=2; Pose.Pos.Y=4; Pose.Pos.Z=0;
        Pose.FacingYawRad=0;
        Pose.AnimState=YSim::EActionAnim::SlideTackle;
        Player->SyncFromSim(Pose,false,false,0.f);
        const FVector Eye(163,222,65),Aim(135,400,16);
        PC->SetViewTarget(GetWorld()->SpawnActor<ACameraActor>(Eye,(Aim-Eye).Rotation()));
    }
    if (F==1480)
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("SlidePose.png"),false,false);
    const int Times[]={0,70,145,235,460,535,610,710,1090,1165,1240,1315,1390};
    const FVector Eyes[]={{88,94,13},{135,140,55},{88,94,13},{135,140,55},{135,140,55},{-135,140,55},{0,2910,1510},{88,94,13},{88,94,13},{135,140,55},{0,2910,1510},{4760,330,89},{135,140,55}};
    const FVector Aims[]={{116,195,1},{46,520,1},{116,195,1},{46,520,1},{46,520,1},{46,520,1},{0,180,0},{116,195,1},{116,195,1},{46,520,1},{0,180,0},{5230,0,45},{46,520,1}};
    for (int I=0;I<int(UE_ARRAY_COUNT(Times));++I)
    {
        if (F==Times[I])
        {
            PC->SetViewTarget(GetWorld()->SpawnActor<ACameraActor>(Eyes[I],(Aims[I]-Eyes[I]).Rotation()));
            if (I==2) SetWeather(EGroundWeather::Wind);
            if (I==3 || I==12) SetWeather(EGroundWeather::Rain);
            if (I==7) SetWeather(EGroundWeather::Snow);
        }
        if (F==Times[I]+62)
        {
            UE_LOG(LogTemp,Display,TEXT("Pitch shot %d wet %.3f snow %.3f"),I,Puddle,Pack);
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/FString::Printf(TEXT("Turf%d.png"),I),false,false);
        }
    }
}
#endif

#if WITH_EDITOR
void AMatchdayAtmosphere::PersonAudit()
{
    auto* PC=GetWorld()->GetFirstPlayerController();
    if(!PC) return;
    int N=++TestFrame;
#if WITH_EDITOR
    if(FParse::Param(FCommandLine::Get(),TEXT("PerformanceReview"))){
        if(N==1){SetWeather(EGroundWeather::Clear);Pack=Puddle=0;}
        ReviewPerformance(GetWorld(),PC,N);
        return;
    }
    const bool Skills32=FParse::Param(FCommandLine::Get(),TEXT("Skills32"));
    const bool Cut26=FParse::Param(FCommandLine::Get(),TEXT("Cut26"));
    if(Cut26 || FParse::Param(FCommandLine::Get(),TEXT("Duel25")))
    {
        static YSim::FSimMatchWorld Test;
        const int F=N-60;
        if(F<0 || F>(Skills32?350:260))return;
        const bool Solo32=Skills32 && (F<190 || F>=261);
        if(!F){
            SetWeather(EGroundWeather::Clear);Pack=Puddle=0;
            for(TActorIterator<AFootballPlayerActor> I(GetWorld());I;++I) I->SetActorHiddenInGame(true);
            PC->SetViewTarget(GetWorld()->SpawnActor<ACameraActor>());
            Test=YSim::FSimMatchWorld{};
            YSim::FSimMatchConfig C;C.RandomSeed=4;Test.Initialize(C,{},{},{},{});
            Test.Phase=YSim::EMatchPhase::LivePlay;Test.Config.bHumanControlsHome=false;
            for(int i=0;i<22;i++){auto& P=Test.Players[i];P.Index=i;P.Team=i/11;P.Pos={float(i),22,0};P.StunTimer=6;}
            auto& G=Test.Players[0];G.Profile.bIsGK=true;G.Pos={-51.f,0,0};G.StunTimer=0;G.Profile.GKSaving=72;G.Profile.GKReflexes=83;
            Test.Ball.Pos={-44.f,2.2f,1.14f};Test.Ball.Vel={-21,0,1.1f};
        }
        auto& G=Test.Players[0];auto& A=Test.Players[1];auto& D=Test.Players[12];
        if(Solo32){
            const int Start=F<46?0:F<92?46:F<140?92:F<261?140:F<303?261:303;
            if(F==Start){
                A.Pos={-8,0,0};A.Vel={};A.StunTimer=0;A.FacingYawRad=0;
                A.Profile.bIsGK=false;A.Profile.LeftFoot=false;A.Profile.RoleCode=1;
                A.SkillTimer=A.SettleTime=A.AnimTimer=A.SkillMiss=0;
                A.WindTicks=0;A.BraceTime=0;A.TouchCooldown=0;
                Test.Ball.Pos=A.Pos+YSim::Vec3(.45f,.14f,YSim::BallRadius);
                Test.Ball.Vel={};Test.Ball.Spin={};Test.Ball.OwnerIdx=1;
                Test.ExecuteSkillMove(A,Start==303?5:Start==261?3:Start==140?2:Start==92?4:1,{1,0,0});
            }else{
                if(F==68){Test.Ball.OwnerIdx=-1;Test.Ball.Vel={0,5,0};A.TouchCooldown=.45f;}
                Test.Step(YSim::SimFixedDt,{});
            }
            UE_LOG(LogTemp,Display,TEXT("Skill32 f=%d hits=%u owner=%d frame=%d"),F,A.SkillTouches,Test.Ball.OwnerIdx,A.SkillFrame);
        }
        else if(Cut26 && F<190){
            if(!F){ A.Pos={-12.f,-4.f,0}; A.Profile.bIsGK=false; A.StunTimer=0; }
            auto Ease=[&](float Start,float Stop){return FMath::SmoothStep(Start,Stop,float(F));};
            const float Yaw=1.92f*(Ease(35,50)-Ease(73,91));
            const float Speed=7.6f-4.2f*(Ease(28,41)-Ease(43,59))-4.7f*(Ease(66,80)-Ease(82,97))
                -7.6f*Ease(106,121)+6.9f*Ease(139,155);
            A.Vel={Speed*FMath::Cos(Yaw),Speed*FMath::Sin(Yaw),0};
            A.Pos+=A.Vel*(1.f/30);
            A.FacingYawRad=1.92f*((F>=35 && F<73)?1.f:0.f);
        }
        else if(F<190) Test.Step(YSim::SimFixedDt,{});
        else {
            if(F==190){
                A.Pos={0,-.9f,0};D.Pos={0,.9f,0};A.Vel={3.6f,1.9f,0};D.Vel={3.6f,-1.9f,0};
                A.Profile.WeightKg=69;D.Profile.WeightKg=88;
                A.StunTimer=D.StunTimer=A.FacingYawRad=D.FacingYawRad=0;
                A.Profile.bIsGK=D.Profile.bIsGK=false;
            }
            for(auto* P:{&A,&D}){
                P->Pos+=P->Vel*(1.f/60);
                P->BraceTime=FMath::Max(0.f,P->BraceTime-1.f/60);
            }
            Test.ResolveContact(A,D);
        }
        const FVector At=F<190 && !Cut26?FVector(G.Pos.X*100,G.Pos.Y*100,75):FVector(A.Pos.X*100,(Solo32 || F<190)?A.Pos.Y*100:0,96);
        const FVector Eye=At+(Cut26 && (F<190 || Solo32)?FVector(90,-249,9):F<190?FVector(312,292,86):FVector(283,82,17));
        PC->GetViewTarget()->SetActorLocationAndRotation(Eye,(At-Eye).Rotation());
        for(int i=0;i<3;i++){
            const FName Tag(*FString::Printf(TEXT("Review25_%d"),i));
            if(!F){
                auto* Actor=GetWorld()->SpawnActor<AFootballPlayerActor>();
                Actor->Tags.Add(Tag);
                Actor->ConfigureAppearance(i==2,!i,1.8,i==1?69:88,i==0?FLinearColor::Green:i==1?FLinearColor(.58,.009,.016):FLinearColor::White,FLinearColor::Black);
            }
            for(TActorIterator<AFootballPlayerActor> I(GetWorld());I;++I){
                if(!I->ActorHasTag(Tag)) continue;
                bool Hide=Cut26 && (F<190 || Solo32)?i!=1:(F<190)!=(i==0);
                I->SetActorHiddenInGame(Hide);
                if(Hide)continue;
                I->LiveBall=FVector(Test.Ball.Pos.X,Test.Ball.Pos.Y,Test.Ball.Pos.Z)*100.;
                I->SyncFromSim(!i?G:i==1?A:D,false,Solo32?i==1 && Test.Ball.OwnerIdx==1:!i && Test.Ball.OwnerIdx==0,Cut26 && !Skills32 && F<190?1.f/30:1.f/60);
                if(Cut26){
                    for(int S=0;S<2;S++){
                        FVector H,T;
                        if(I->BootEnds(S,H,T))
                            UE_LOG(LogTemp,Display,TEXT("Foot26 %d %d %d %.3f %.3f %.3f %.3f %.3f %.3f"),F,i,S,T.X,T.Y,T.Z,H.X,H.Y,H.Z);
                    }
                }
            }
        }
        for(TActorIterator<AFootballBallActor> B(GetWorld());B;++B){
            B->SetActorHiddenInGame((Cut26 && !Skills32) || (F>=190 && !Solo32));
            auto VisualBall=Test.Ball;
            if(Skills32 && A.SkillTimer>0 && A.SkillFrame>0 && A.SkillFrame==A.SkillTouchFrame)
                VisualBall.Pos=A.SkillContact;
            B->SyncFromSim(VisualBall,1.f/60);
        }
        UE_LOG(LogTemp,Display,TEXT("Duel25 %d window %.3f second %u owner %d reach %.3f brace %.3f %.3f"),F,G.ReboundWindow,G.SecondSaves,Test.Ball.OwnerIdx,(Test.Ball.Pos-G.Pos).Len2D(),A.BraceTime,D.BraceTime);
        if(Cut26){
            for(int Shot:{12,14,16,31,32,33,60,68,79,127,158,166,174,181,280,291,333,340,17,21,25,29,34,38,41,44,47,51,57,66,72,78,84,90,101,107,110,113,116,119,122,126,131,139,143,146,149,154,167,200,209,213,218,224,230,236,242,250,258}) if(F==Shot)
                FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/FString::Printf(TEXT("Cut%d.png"),F),false,false);
            return;
        }
        for(int Shot:{20,35,60,68,74,82,94,105,130,139,149,170,200,211,218,226,245}) if(F==Shot)
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/FString::Printf(TEXT("Duel%d.png"),F),false,false);
        return;
    }
#endif
    if(FParse::Param(FCommandLine::Get(),TEXT("Run25")))
    {
        if(N==60){
            SetWeather(EGroundWeather::Clear);Pack=Puddle=0;
            for(TActorIterator<AFootballPlayerActor> I(GetWorld());I;++I) I->SetActorHiddenInGame(true);
            auto* A=GetWorld()->SpawnActor<AFootballPlayerActor>();
            A->Tags.Add(TEXT("Runner25"));
            A->ConfigureAppearance(0,false,1.8,75,FLinearColor(.58,.009,.016),FLinearColor::White);
            PC->SetViewTarget(GetWorld()->SpawnActor<ACameraActor>());
        }
        if(N<60 || N>349) return;
        for(TActorIterator<AFootballPlayerActor> I(GetWorld());I;++I)
        {
            if(!I->ActorHasTag(TEXT("Runner25"))) continue;
            const int F=N-60;
            const float Yaw=FMath::SmoothStep(65.f,98.f,float(F))*.95f;
            const float Speed=F<138?4.2f:F<168?4.2f*(168-F)/30.f:F<222?0.f:6.9f;
            const FVector Dir(FMath::Cos(Yaw),FMath::Sin(Yaw),0);
            const FVector At=I->GetActorLocation()+Dir*Speed*(100./60.);
            YSim::FSimPlayer P{};
            P.Pos={float(.01*At.X),float(.01*At.Y),0};P.Vel={float(Speed*Dir.X),float(Speed*Dir.Y),0};P.FacingYawRad=Yaw;
            const FVector Aim=At+FVector(0,0,89);
            const bool Side=FParse::Param(FCommandLine::Get(),TEXT("Side25"));
            const FVector Eye=Side?At+FVector(Dir.Y*254,-Dir.X*254,92):At+FVector(245,285,91);
            PC->GetViewTarget()->SetActorLocationAndRotation(Eye,(Aim-Eye).Rotation());
            YSim::FSimBall Ball{};
            Ball.Pos=P.Pos+YSim::Vec3(.44f*Dir.X-.16f*Dir.Y,.44f*Dir.Y+.16f*Dir.X,.11f);
            if(F>=162 && F<174) P.SettleTime=(174-F)/60.f;
            if(F>=174){
                P.StrikeType=2;P.StrikeSerial=F>=192;P.WindLength=18;P.WindTicks=FMath::Max(0,192-F);
                P.ContactBall=Ball.Pos;
                if(F<211){P.AnimState=YSim::EActionAnim::KickPass;P.AnimTimer=(211-F)/60.f;}
                if(F>=192)Ball.Pos+=YSim::Vec3(.17,.24,.105)*(F-192);
            }
            I->LiveBall=FVector(Ball.Pos.X,Ball.Pos.Y,Ball.Pos.Z)*100.;
            I->SyncFromSim(P,false,F>=100 && F<192,1.f/60);
            for(TActorIterator<AFootballBallActor> B(GetWorld());B;++B){
                B->SetActorHiddenInGame(F<100 || F>205);
                B->SyncFromSim(Ball,1.f/60);
            }
            for(int S=0;S<2;S++){
                FVector Heel,Toe;
                if(I->BootEnds(S,Heel,Toe))UE_LOG(LogTemp,Display,TEXT("Run25 %d %d %.3f %.3f %.3f %.3f %.3f %.3f"),F,S,Toe.X,Toe.Y,Toe.Z,Heel.X,Heel.Y,Heel.Z);
            }
        }
        if(FParse::Param(FCommandLine::Get(),TEXT("Side25"))){
            for(int F:{36,44,78,105,157,192,235,238,241,244,247,250,253,256,259,262,265,268,271,274,277,280,283,286}) if(N==F+60)
                FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/FString::Printf(TEXT("Side%d.png"),F),false,false);
            return;
        }
        for(int F:{36,78,105,135,157,170,183,192,196,235,270}) if(N==F+60)
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/FString::Printf(TEXT("Stride%d.png"),F),false,false);
        return;
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("Chain24")))
    {
        // Fixed synthetic timeline, independent of the live fixture and actual display cadence.
        if(N==65 || N==182){
            const FVector Eye(320,179,93),Aim(0,0,86);
            if(N==65) PC->SetViewTarget(GetWorld()->SpawnActor<ACameraActor>(Eye,(Aim-Eye).Rotation()));
            for(TActorIterator<AFootballPlayerActor> It(GetWorld());It;++It) It->SetActorHiddenInGame(true);
            auto* Model=GetWorld()->SpawnActor<AFootballPlayerActor>();
            Model->Tags.Add(TEXT("Chain24"));
            Model->ConfigureAppearance(0,N==182,1.8,75,FLinearColor(.58,.009,.016),FLinearColor::White);
        }
        if(N<65 || N>279) return;
        YSim::FSimPlayer P{};
        YSim::FSimBall Ball{};
        bool Carry=false;
        if(N<182){
            Carry=N>=85 && N<131;
            P.Vel.X=N<85?4.f:N<101?2.f:0.f;
            Ball.Pos={.36f,.14f,.11f};
            if(N>=101 && N<113) P.SettleTime=(113-N)/60.f;
            if(N>=113){
                P.StrikeType=2;P.StrikeSerial=N>=131;P.WindLength=18;P.WindTicks=FMath::Max(0,131-N);
                P.ContactBall={.44f,.16f,.11f};Ball.Pos=P.ContactBall;
                if(N>=131) Ball.Pos+=YSim::Vec3(.28f,0,.125f)*(N-131);
                if(N<150){P.AnimState=YSim::EActionAnim::KickPass;P.AnimTimer=(150-N)/60.f;}
                else P.Vel.X=4.f;
            }
        } else {
            if(N>=202 && N<242){
                P.AnimState=YSim::EActionAnim::GKDiveLeft;P.DiveLead=.34f;P.DiveTarget={.36f,-1.32f,1.54f};
                P.AnimTimer=(242-N)/60.f;
            }
            Ball.Pos={.36f+.17f*FMath::Abs(223-N),-1.32f-.025f*(N-223),1.54f};
        }
        for(TActorIterator<AFootballPlayerActor> It(GetWorld());It;++It)
            if(It->ActorHasTag(TEXT("Chain24")) && !It->IsHidden()){
                It->LiveBall=FVector(Ball.Pos.X,Ball.Pos.Y,Ball.Pos.Z)*100.;
                It->SyncFromSim(P,false,Carry,1.f/60);
                FVector A,B;
                if(It->BootEnds(0,A,B)) UE_LOG(LogTemp,Display,TEXT("Chain24 %d %.2f %.2f %.2f"),N,B.X,B.Y,B.Z);
            }
        for(TActorIterator<AFootballBallActor> It(GetWorld());It;++It){
            It->SetActorHiddenInGame(N<85 || (N>=150 && N<205));It->SyncFromSim(Ball,1.f/60);
        }
        for(int Frame:{99,105,111,119,130,131,135,155,212,223,238,255,278})
            if(N==Frame) FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/FString::Printf(TEXT("Chain%d.png"),N),false,false);
        return;
    }
    if(N==65)
    {
        const FVector Eye(345,162,99),Aim(0,0,85);
        PC->SetViewTarget(GetWorld()->SpawnActor<ACameraActor>(Eye,(Aim-Eye).Rotation()));
    }
    if(N>=75 && N<=525 && (N-75)%50==0)
    {
        const int K=(N-75)/50;
        for(TActorIterator<AFootballPlayerActor> It(GetWorld());It;++It) It->SetActorHiddenInGame(true);
        auto* Player=GetWorld()->SpawnActor<AFootballPlayerActor>();
        Player->ConfigureAppearance(0,K==6,1.8,75,FLinearColor(.58,.009,.016),FLinearColor::White);
        YSim::FSimPlayer P{};
        if(K==0) P.Vel.X=6;
        if(K==1) P.SettleTime=.13;
        if(K>=2 && K<=4) {P.StrikeType=K-1; P.StrikeSerial=1; P.ContactBall={.46,.155,.11};}
        if(K>=7){P.Profile.LeftFoot=true; P.StrikeType=K-6; P.StrikeSerial=1; P.ContactBall={.46,-.155,.11};}
        if(K==5) P.AnimState=YSim::EActionAnim::SlideTackle;
        if(K==6) P.AnimState=YSim::EActionAnim::GKDiveLeft;
        Player->SyncFromSim(P,false,K==1,.085);
        FVector A,B;Player->BootEnds(K<7,A,B);
        UE_LOG(LogTemp,Display,TEXT("PersonPose %d heel %s toe %s"),K,*A.ToString(),*B.ToString());
        for(TActorIterator<AFootballBallActor> It(GetWorld());It;++It)
        {
            It->SetActorHiddenInGame(K<1 || K==5 || K==6);
            YSim::FSimBall Ball{}; Ball.Pos=K==1?YSim::Vec3(.322,.13,.11):P.ContactBall;
            It->SyncFromSim(Ball,.016f);
        }
    }
    if(N>=110 && N<=560 && (N-110)%50==0)
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/FString::Printf(TEXT("Person%d.png"),(N-110)/50),false,false);
}
#endif
