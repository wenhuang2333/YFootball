#include "ManchesterLife.h"
#if WITH_EDITOR
#include "ManchesterRoutes.h"
#include "Match3D/FootballMatchManager.h"
#include "Munich/MunichFireworks.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/PlayerController.h"
#include "UnrealClient.h"
#include "Engine/GameViewportClient.h"
#include "InputKeyEventArgs.h"
#include "InputCoreTypes.h"
#include "Engine/World.h"

void AManchesterLife::Review()
{
    auto* PC=GetWorld()->GetFirstPlayerController();
    if(!Manager || !PC || ++Frame<64)return;
    const TCHAR* Cmd=FCommandLine::Get();
    if(FParse::Param(Cmd,TEXT("McrKeys")))
    {
        const int32 TickIndex=Frame-64;
        auto Key=[&](int32 First,FKey K,int32 Frames=2)
        {
            if(TickIndex!=First && TickIndex!=First+Frames)return;
            bool Pressed=TickIndex==First;
            PC->InputKey(FInputKeyEventArgs(GetWorld()->GetGameViewport()->Viewport,
                FInputDeviceId::CreateFromInternalId(0),K,Pressed?IE_Pressed:IE_Released,
                Pressed?1.f:0.f,false,FPlatformTime::Cycles64()));
        };
        if(TickIndex==0)
        {
            Manager->EnterHubMode();
            SetPeriod(EManchesterTime::Afternoon);
            SetConditions(EGroundWeather::Wind);
        }
        Key(3,EKeys::M);
        Key(10,EKeys::F10);
        Key(18,EKeys::F6);
        Key(25,EKeys::LeftShift,7); Key(27,EKeys::F6);
        Key(124,EKeys::F7);
        Key(210,EKeys::F7);
        Key(246,EKeys::F7);
        Key(304,EKeys::LeftShift,7); Key(306,EKeys::F7);
        if(TickIndex==320)Manager->EnterAcademy3DMode();
        Key(332,EKeys::M); Key(340,EKeys::F10); Key(352,EKeys::F7);
        Key(406,EKeys::F10); Key(411,EKeys::F10); Key(417,EKeys::F10);
        Key(422,EKeys::F10); Key(427,EKeys::M);
        if(TickIndex==104 || TickIndex==196 || TickIndex==390)
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/FString::Printf(TEXT("MCR_%d.png"),TickIndex),true,false);
        if(TickIndex==104 || TickIndex==196 || TickIndex==230 || TickIndex==292 || TickIndex==316 || TickIndex==390 || TickIndex==436)
            UE_LOG(LogTemp,Display,TEXT("MCR controls test=%d ca=%d panel=%d tour=%d time=%d weather=%d show=%d"),
                TickIndex,CampusView(),Panel.IsValid(),TourIndex,int(Period),int(Climate->Weather),int(Cue));
        if(TickIndex>=440)FPlatformMisc::RequestExit(false);
        return;
    }
    if(FParse::Param(Cmd,TEXT("McrFilm")))
    {
        FString Output;
        if(!FParse::Value(Cmd,TEXT("McrOutput="),Output)) {FPlatformMisc::RequestExit(false);return;}
        const bool Sample=FParse::Param(Cmd,TEXT("McrSample"));
        const int Durations[]={72,72,72,72,96,72,120};
        const int Lead=24;
        int Cut=0, Local=Frame-64, First=0;
        while(Cut<7 && Local>=Lead+Durations[Cut])
        {
            First+=Durations[Cut];
            Local-=Lead+Durations[Cut++];
        }
        if(Cut==7 || (Sample && Local>Lead+1)){FPlatformMisc::RequestExit(false);return;}
        const int Periods[]={3,0,4,2,3,4,4};
        const int Conditions[]={0,0,2,3,0,0,0};
        const bool Academy=Cut==1 || Cut==3;
        if(!Local)
        {
            if(Academy!=CampusView())
            {
                if(Academy) Manager->EnterAcademy3DMode(); else Manager->EnterHubMode();
            }
            PlayCelebration(EManchesterCue::Off);
            SetPeriod(EManchesterTime(Periods[Cut]));
            SetConditions(EGroundWeather(Conditions[Cut]));
            Climate->Mix=Climate->StartMix=Climate->Target;
            Climate->Pack=Climate->Mix.Z;Climate->Puddle=Climate->Mix.Y;
            Climate->Cloud=Climate->CloudStart=0;
            Climate->Fade=1;
            Climate->ApplyWeather();
            bDirty=true;
            if(Cut>=4)
            {
                PlayCelebration(EManchesterCue(Cut-3));
                if(Cut==6)CueTime=4.28;
            }
        }
        if(!ReviewCamera.IsValid()) ReviewCamera=GetWorld()->SpawnActor<ACameraActor>();
        const double U=double(Local-Lead)/Durations[Cut];
        FVector Eye(23800,13400-4600*U,7760+1390*U),Aim(0,0,6290);
        float Lens=66;
        if(Cut==0){Eye={12650.-540*U,-1350.+460*U,241.+92*U};Aim={9680,-910,533};Lens=72;}
        if(Cut==1){Eye={-6730.+502*U,-186.+154*U,232.};Aim={-5360,770,222};Lens=69;}
        if(Cut==2){Eye={16208.,3230.-430*U,214.};Aim={15110,-890,279};Lens=68;}
        if(Cut==3){Eye={-10530.+671*U,2180.,521.+129*U};Aim={-7550,-574,242};Lens=71;}
        if(Cut==5){Eye={21900.-870*U,-15100.+2330*U,5410.};Aim={3490,0,5780};Lens=68;}
        if(Cut==6){Eye={31000.*std::cos(-.26+.53*U),31000.*std::sin(-.26+.53*U),8790.-1700*U};Aim={0,0,6010};Lens=62;}
        if(Academy){Eye.Y+=120000;Aim.Y+=120000;}
        ReviewCamera->SetActorLocationAndRotation(Eye,(Aim-Eye).Rotation());
        ReviewCamera->GetCameraComponent()->SetFieldOfView(Lens);
        PC->SetViewTarget(ReviewCamera.Get());
        if(Local>=Lead)
        {
            const int Index=First+Local-Lead;
            if(Local==Lead) UE_LOG(LogTemp,Display,TEXT("MCR film cut=%d frame=%d visitors=%d cars=%d"),Cut,Index,Visitors,Vehicles);
            FScreenshotRequest::RequestScreenshot(Output/FString::Printf(TEXT("Sequence_%04d.png"),Index),false,false);
        }
        return;
    }
    if(FParse::Param(Cmd,TEXT("ManchesterProfile")))
    {
        const int32 N=Frame-64;
        if(N%170==0)
        {
            const int32 Stage=N/170;
            Tour(0);
            if(Stage==0){Manager->EnterHubMode();SetPeriod(EManchesterTime::Morning);SetConditions(EGroundWeather::Clear);Tour(1);}
            if(Stage==1){SetPeriod(EManchesterTime::Dusk);SetConditions(EGroundWeather::Rain);Tour(2);}
            if(Stage==2){Manager->EnterAcademy3DMode();SetPeriod(EManchesterTime::Noon);SetConditions(EGroundWeather::Snow);Tour(1);}
            if(Stage==3){SetPeriod(EManchesterTime::Night);SetConditions(EGroundWeather::Wind);Tour(2);}
            if(Stage==4){Manager->EnterHubMode();SetPeriod(EManchesterTime::Night);SetConditions(EGroundWeather::Clear);Tour(3);PlayCelebration(EManchesterCue::Trophy);}
            if(Stage==5){Tour(3);}
            if(Stage==6){PlayCelebration(EManchesterCue::Off);}
        }
        if(N%30==0) UE_LOG(LogTemp,Display,TEXT("MCR profile=%d stage=%d t=%.3f ca=%d wet=%.3f pack=%.3f cars=%d people=%d covers=%d cue=%d sparks=%d foil=%d dropped=%d runners=%d"),
            N,N/170,Elapsed,CampusView(),Climate->Puddle,Climate->Pack,Vehicles,Visitors,Umbrellas,int(Cue),
            DisplayRig?DisplayRig->ActiveSparkPrisms:0,DisplayRig?DisplayRig->ActiveConfetti:0,DisplayRig?DisplayRig->DroppedPrisms:0,CurrentGroup);
        return;
    }
    int32 Start=0,Stop=164;
    FParse::Value(Cmd,TEXT("McrStart="),Start);
    FParse::Value(Cmd,TEXT("McrStop="),Stop);
    const bool IsPilot=FParse::Param(Cmd,TEXT("McrPilot"));
    const int N=Frame-64;
    int Shot=Start+N/29, F=N%29;
    if(bCampusOnly)
    {
        const int SoloShots[]={1,13,25,37,49,53,69,73,77,103,123,127,152,153,154,155,159,163};
        if(Shot>=int(UE_ARRAY_COUNT(SoloShots))){FPlatformMisc::RequestExit(false);return;}
        Shot=SoloShots[Shot];
    }
    if(IsPilot){Shot=0;Stop=1;}
    if(Shot>=Stop || (IsPilot && N>29)){FPlatformMisc::RequestExit(false);return;}
    if(!ReviewCamera.IsValid()) ReviewCamera=GetWorld()->SpawnActor<ACameraActor>();
    const bool DryingGrid=Shot>=132 && Shot<152;
    const bool Field=(Shot>=76 && Shot<126) || (DryingGrid && Shot>=142);
    const int Grid=DryingGrid?(Shot-132)%10:Field?Shot-76:Shot;
    bool Academy=Grid<50 && (Grid&1);
    int Time=Grid<50?(Grid/2)%5:4;
    int W=DryingGrid?5:Grid<50?Grid/10:0;
    // Extra stills leave the ordered comparison grids undisturbed.
    if(Shot>=50 && Shot<76)
    {
        Academy=Shot==52 || Shot==53 || Shot==58 || Shot==59 || (Shot>=63 && (Shot&1));
        Time=Shot<54?1:Shot>=72?4:Shot>=68?3:Shot>=64?1:Shot>=60?0:4;
        W=Shot==58 || Shot==60 || (Shot>=68 && Shot<=71)?2:Shot==59 || Shot==61?3:0;
    }
    if(Shot>=126 && Shot<132)
    {
        constexpr int Periods[]={1,4,0,3,2,4};
        constexpr int WeatherCodes[]={0,2,3,2,1,1};
        Time=Periods[Shot-126];W=WeatherCodes[Shot-126];Academy=Shot<130;
    }
    if(Shot>=152 && Shot<164)
    {
        constexpr int Periods[]={2,0,1,2,1,3,3,0,4,1,3,0};
        constexpr int WeatherCodes[]={0,0,4,1,0,2,5,5,0,0,0,0};
        Time=Periods[Shot-152];W=WeatherCodes[Shot-152];
        Academy=Shot<156 || Shot==159 || Shot==163;
    }
    if(IsPilot){Time=3;W=0;}
    const bool ClearingShot=W==5;
    const double Offset=Academy&&!bCampusOnly?120000.:0.;
    if(!F)
    {
        if(Academy!=CampusView())
        {
            if(Academy)Manager->EnterAcademy3DMode();
            else Manager->EnterHubMode();
        }
        SetPeriod(EManchesterTime(Time));
        if(ClearingShot)AfterRain();else SetConditions(EGroundWeather(W));
        // Independent established conditions. Live fades and drying are checked in a separate run.
        Climate->Mix=Climate->StartMix=Climate->Target;
        Climate->Pack=Climate->Mix.Z; Climate->Puddle=ClearingShot?.89f:Climate->Mix.Y;
        Climate->Cloud=Climate->CloudStart=W==4?.69f:0.f;
        Climate->Fade=1;
        Climate->ApplyWeather();
        bDirty=true;
        if(Shot>=54 && Shot<=56) PlayCelebration(EManchesterCue(Shot-53));
        else if(Shot==160)PlayCelebration(EManchesterCue::Trophy);
        else if(Shot==161)PlayCelebration(EManchesterCue::Opening);
        else if(Cue!=EManchesterCue::Off)PlayCelebration(EManchesterCue::Off);
    }
    FVector Eye=Academy?FVector(-11900,-2350,1690):FVector(19100,2490,1080);
    FVector Aim=Academy?FVector(-4650,-100,660):FVector(8460,-530,1830);
    float Fov=Academy?65:68;
    switch(Shot)
    {
        case 50:Eye={18200,1550,1050};Aim={9500,0,860};Fov=64;break;
        case 51:case 60:case 61:Eye={12300,-1880,215};Aim={8980,-630,680};Fov=64;break;
        case 52:Eye={-14000,-340,470};Aim={-7500,-250,220};Fov=64;break;
        case 53:case 58:case 59:Eye={-8380,240,200};Aim={-4320,-440,325};Fov=64;break;
        case 54:case 55:case 56:
            Eye={22200,13500,8500};Aim={0,0,5950};Fov=66;
            CueTime=(Shot==54?2.92:Shot==55?1.93:8.31)+(F-27)/30.;
            break;
        case 57:Eye={0,3140,1470};Aim={0,0,190};Fov=73;break;
        case 62:Eye={16000,3910,245};Aim={15450,-670,275};Fov=64;break;
        case 63:Eye={-8970,2200,258};Aim={-9300,-1300,192};Fov=64;break;
        case 64:case 68:case 72:Eye={11000,-1410,253};Aim={10400,-2370,138};Fov=64;break;
        case 65:case 69:case 73:Eye={-6620,-153,246};Aim={-5170,753,215};Fov=64;break;
        case 66:case 70:case 74:Eye={16210,3690,258};Aim={15200,-530,260};Fov=71;break;
        case 67:case 71:case 75:Eye={-10250,2360,420};Aim={-7660,-1080,214};Fov=71;break;
        case 126:case 127:case 128:case 129:
            Eye={-13410,-72,245};Aim={-11780,-540,184};Fov=64;break;
        case 130:case 131:Eye={11364,-1948,554};Aim={10400,-2500,504};Fov=64;break;
        case 152:Eye={6027,-935,286};Aim={4280,-2077,142};Fov=64;break;
        case 153:Eye={6254,-884,175};Aim={4400,-2881,305};Fov=64;break;
        case 154:Eye={1204,-5390,215};Aim={4930,-2770,405};Fov=62;break;
        case 155:
        {
            const auto P=ManchesterRoutes::Runner(WarmupMetres,0);
            Aim={100.*P.X,100.*P.Y,103.};
            Eye=Aim+FVector(427*std::cos(P.Yaw)-422*std::sin(P.Yaw),
                             427*std::sin(P.Yaw)+422*std::cos(P.Yaw),34);
            Fov=51;break;
        }
        case 156:case 157:Eye={9848,1771,186};Aim={10416,2360,154};Fov=64;break;
        case 158:Eye={16210,3690,114};Aim={15160,-530,244};Fov=67;break;
        case 159:Eye={-10250,2360,126};Aim={-7720,-1080,249};Fov=69;break;
        case 160:Eye={1850,880,174};Aim={-630,-601,842};Fov=78;CueTime=7.87+(F-27)/30.;break;
        case 161:Eye={22200,13500,8500};Aim={0,0,5950};Fov=66;CueTime=2.92+(F-27)/30.;break;
        case 162:Eye={19500,3660,6120};Aim={0,-420,5750};Fov=67;break;
        case 163:Eye={-14290,-2680,4220};Aim={-3000,521,1420};Fov=72;break;
        default:break;
    }
    if(Field)
    {
        Eye=Academy?FVector(6020,-812,189):FVector(3960,2980,141);
        Aim=Academy?FVector(-1150,-3070,502):FVector(-1030,-300,950);
        Fov=80;
    }
    Eye.Y+=Offset;Aim.Y+=Offset;
    ReviewCamera->SetActorLocationAndRotation(Eye,(Aim-Eye).Rotation());
    ReviewCamera->GetCameraComponent()->SetFieldOfView(Fov);
    PC->SetViewTarget(ReviewCamera.Get());
    if(F==27)
    {
        UE_LOG(LogTemp,Display,TEXT("MCR shot=%d ca=%d time=%d weather=%d cars=%d people=%d covers=%d cue=%d sparks=%d foil=%d dropped=%d runners=%d"),
            Shot,CampusView(),int(Period),bClearing?5:int(Climate->Weather),Vehicles,Visitors,Umbrellas,int(Cue),
            DisplayRig?DisplayRig->ActiveSparkPrisms:0,DisplayRig?DisplayRig->ActiveConfetti:0,DisplayRig?DisplayRig->DroppedPrisms:0,CurrentGroup);
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/FString::Printf(TEXT("MCR_%02d.png"),Shot),false,false);
    }
}
#endif
