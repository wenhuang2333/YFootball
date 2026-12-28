#include "PerformanceReview.h"
#if WITH_EDITOR
#include "ShoulderReview.h"
#include "RestartReview.h"
#include "FootballPlayerActor.h"
#include "FootballBallActor.h"
#include "MatchdayAtmosphere.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Containers/Ticker.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include "UnrealClient.h"

// A controlled release on the regulation 44 x 16 cm plant point, mirrored on both feet.
// Exercise the actual wind-up, kick and return-to-play path. No match world is mutated.
static void ReviewStrikeTechnique(UWorld* World,ACameraActor* Camera,int32 N,AFootballPlayerActor* Shooter)
{
    if(!Camera || !Shooter || N<0)return;
    using Skill=YSim::EStrikeTechnique;
    const Skill Focus[]={Skill::Inside,Skill::Drive,Skill::Poke,Skill::OutsidePass,Skill::OutsideDrive,
        Skill::ToeLift,Skill::HalfPass,Skill::HalfVolley,Skill::HeelPass,Skill::Backheel,Skill::RabonaPass,
        Skill::RabonaShot,Skill::SlideShot,Skill::ScanPass};
    const bool All=FParse::Param(FCommandLine::Get(),TEXT("StrikeAll37"));
    const int32 Test=N/46,Local=N%46,T=Local-22;
    const bool Left=(Test&1)!=0;
    Skill Style=Skill::Auto;
    if(All){
        int32 K=0;
        for(int32 I=1;I<int32(Skill::Count);++I){
            if(YSim::StrikePose(Skill(I)).HeightCm>32.f)continue;
            if(K++==Test/2){Style=Skill(I);break;}
        }
    }else if(Test/2<int32(UE_ARRAY_COUNT(Focus)))Style=Focus[Test/2];
    if(Style==Skill::Auto)return;
    const auto& Form=YSim::StrikePose(Style);
    const int32 Wind=Form.Shot?15:13;
    const int32 Foot=Left?-1:1;
    float Stature=1.8f;
    FParse::Value(FCommandLine::Get(),TEXT("StrikeHeight37="),Stature);
    Stature=FMath::Clamp(Stature,1.50f,2.20f);
    const float Mass=75.f*FMath::Square(Stature/1.8f);
    if(!N){
        Shooter->ConfigureAppearance(0,false,Stature,Mass,FLinearColor(.55,.008,.014),FLinearColor(.02,.025,.048));
        Shooter->SetActorHiddenInGame(false);
    }
    YSim::FSimPlayer P{};
    P.Index=9;P.Slot=9;P.Team=0;P.Profile.LeftFoot=Left;
    P.Profile.HeightM=Stature;P.Profile.WeightKg=Mass;
    P.FacingYawRad=0;P.Stamina=100.f;
    P.Pos={7.82f,5.6f,0.f};P.ContactBall=P.Pos+YSim::Vec3(.44f,Foot*.16f,.11f);
    P.ExitVelocity={Form.Shot?23.f:12.f,0.f,Form.Shot?4.1f:1.3f};
    P.StrikeSerial=Test+(T>=0);
    if(T>=-Wind && T<=18){
        P.StrikeType=Form.Shot?3:1;
        P.AnimState=Form.Shot?YSim::EActionAnim::KickShoot:YSim::EActionAnim::KickPass;
        P.AnimTimer=.31f-float(T)/60.f;
        P.WindLength=Wind;
        P.WindTicks=FMath::Max(0,-T);
        if(T<0)P.PendingStrike.Style=Style;
        else P.LastAccuracy.Style=Style;
    }
    const double Sec=FMath::Max(0,T)/60.;
    const FVector At(double(P.Pos.X)*100.,double(P.Pos.Y)*100.,0.);
    FVector Ball=At+FVector(44.,Foot*16.,11.);
    Ball.X+=P.ExitVelocity.X*100.*Sec;
    Ball.Z+=FMath::Max(0.,P.ExitVelocity.Z*100.*Sec-490.5*Sec*Sec);
    Shooter->LiveBall=Ball;
    Shooter->SyncFromSim(P,false,T<0,1.f/60.f);
    for(TActorIterator<AFootballBallActor> B(World);B;++B){
        B->SetActorHiddenInGame(false);B->SetActorLocation(Ball);
    }
    const FVector Target=At+FVector(23.,0.,82.);
    const FVector Eye=At+FVector(192.,Foot*363.,73.);
    Camera->SetActorLocationAndRotation(Eye,(Target-Eye).Rotation());
    if(T==0 || (!All && (T==-5 || T==4))){
        const FString Name=FString::Printf(TEXT("Perf34_Strike_%02d_%02d_%s"),Test,Local,UTF8_TO_TCHAR(Form.Name));
        UE_LOG(LogTemp,Display,TEXT("StrikePhoto %s clip=%s"),*Name,*Shooter->CurrentPresentation().ToString());
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/(Name+TEXT(".png")),false,false);
    }
}

// Read the isolated 60 Hz shot experiment. Its rows come from StepAllPlayers
// and StepBall120Hz. The real match world and all its actors stay untouched.
static void ReviewKeeperDives(UWorld* World,ACameraActor* Camera,int32 N,AFootballPlayerActor* K)
{
    if(!Camera || !K || N<0)return;
    static TArray<FString> Rows;
    static TUniquePtr<YSim::FSimMatchWorld> Scene;
    static FVector Previous;
    if(N==0){
        Rows.Reset();
        FString File;
        if(!FParse::Value(FCommandLine::Get(),TEXT("ShotFile="),File) ||
           !FFileHelper::LoadFileToStringArray(Rows,*File)){
            UE_LOG(LogTemp,Error,TEXT("Dive44 could not load trajectory"));
            return;
        }
    }
    if(!Rows.IsValidIndex(N))return;
    TArray<FString> V;
    Rows[N].ParseIntoArrayWS(V);
    if(V.Num()!=41){UE_LOG(LogTemp,Error,TEXT("Dive44 row %d is incomplete"),N);return;}
    auto F=[&](int32 I){return FCString::Atof(*V[I]);};
    auto I=[&](int32 J){return FCString::Atoi(*V[J]);};
    auto Vec=[&](int32 J){return YSim::Vec3(F(J),F(J+1),F(J+2));};
    const int32 Test=I(0),T=I(1),Hit=I(2),Retry=I(3),Dir=I(4),Side=I(5);
    if(!T){
        Scene=MakeUnique<YSim::FSimMatchWorld>();
        Scene->Phase=YSim::EMatchPhase::LivePlay;
        Scene->HomeAttackDir=Dir;
        for(int32 J=0;J<22;++J){
            auto& Player=Scene->Players[J];
            Player.Index=J;Player.Profile.Id=J+1;Player.Team=J/11;Player.Slot=J%11;
            Player.bSentOff=J!=0;Player.Profile.bIsGK=J==0;
        }
        K->ConfigureAppearance(0,true,F(7),F(8),FLinearColor(.035,.44,.16),FLinearColor(.018,.028,.075));
        K->SetActorHiddenInGame(false);
        Previous=FVector::ZeroVector;
    }
    auto& W=*Scene;
    auto& P=W.Players[0];
    auto& B=W.Ball;
    P.Profile.HeightM=F(7);P.Profile.WeightKg=F(8);P.Stamina=100;
    // Values used for every isolated dive in saves.cpp.
    P.Profile.GKReach=83.f;P.Profile.GKReflexes=87.f;P.Profile.GKSaving=72.f;P.Profile.GKCatching=74.f;
    P.Pos=Vec(9);P.Vel=Vec(12);P.DiveTarget=Vec(15);P.ContactBall=Vec(18);
    B.Pos=Vec(21);B.Vel=Vec(24);B.OwnerIdx=I(27);B.LastTouchPlayerIdx=I(28);B.LastTouchTeam=I(29);
    P.AnimState=YSim::EActionAnim(I(30));P.LowSave=I(31)!=0;P.FacingYawRad=F(32);
    P.DiveLead=F(33);P.AnimTimer=F(34);P.TouchCooldown=F(35);P.ReboundWindow=F(36);
    P.RecoverTime=F(37);P.HoldTime=F(38);P.ScoopTime=F(39);P.SecondSaves=I(40);
    const FVector Physical=FVector(B.Pos.X,B.Pos.Y,B.Pos.Z)*100.;
    K->ObserveMatch(W,0,1.f/60.f,Previous);
    K->LiveBall=Physical;
    K->SyncFromSim(P,false,B.OwnerIdx==0,1.f/60.f);
    Previous=Physical;
    K->PresentationBall(Previous);
    for(TActorIterator<AFootballBallActor> Ball(World);Ball;++Ball){
        Ball->SetActorHiddenInGame(false);
        Ball->SetActorLocation(Previous);
    }
    const FVector H=K->PresentationPoint(TEXT("pelvis")),S=K->PresentationPoint(TEXT("neck_01"));
    const FVector L=K->ReviewGlove(0),R=K->ReviewGlove(1);
    const FVector Target=K->GetActorLocation()+FVector(16.*Dir,0.,82.)+FVector(0.,50.*Side*Dir,0.)*
        (1.-FMath::SmoothStep(0.,38.,double(T-Hit)));
    const FVector Eye=Target+FVector(474.*Dir,176.*Side*Dir,69.);
    Camera->SetActorLocationAndRotation(Eye,(Target-Eye).Rotation());
    UE_LOG(LogTemp,Display,TEXT("Dive44 %d %d %s %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f"),
        Test,T,*K->CurrentPresentation().ToString(),H.X,H.Y,H.Z,S.X,S.Y,S.Z,L.X,L.Y,L.Z,R.X,R.Y,R.Z,
        Previous.X,Previous.Y,Previous.Z);
    const int32 U=T-Hit,V2=T-Retry;
    if(U==-8 || U==-3 || U==0 || U==6 || U==14 || U==25 || U==44 || U==62 ||
       (Retry>0 && (V2==-7 || V2==0 || V2==12 || V2==33 || V2==58))){
        const FString Key=FString::Printf(TEXT("Perf34_Stop_%02d_%03d"),Test,T);
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/(Key+TEXT(".png")),false,false);
    }
}

// Four measured pickup heights, three keeper sizes and both sides. Send the
// same sample clock through the live SyncFromSim path, never SamplePresentation.
static void ReviewKeeperGather(UWorld* World,ACameraActor* Camera,int32 N,AFootballPlayerActor* Keeper)
{
    if(!Keeper || !Camera || N<0 || N>=4*148)return;
    const int32 Test=N/148;
    const int32 Local=N%148;
    const int32 T=Local-32;
    const float Ground[]={.15f,.38f,.82f,1.27f};
    const float Stature[]={1.80f,1.98f,1.71f,1.80f};
    const float Mass[]={75.f,89.5f,70.f,75.f};
    const bool Retry=Test<2;
    const float Dt=1.f/60.f;
    if(!Local){
        Keeper->ConfigureAppearance(0,true,Stature[Test],Mass[Test],
            FLinearColor(.035,.44,.16),FLinearColor(.018,.028,.075));
        Keeper->SetActorHiddenInGame(false);
    }
    YSim::FSimPlayer P{};
    P.Index=0;P.Slot=0;P.Team=0;
    P.Profile.HeightM=Stature[Test];P.Profile.WeightKg=Mass[Test];P.Profile.bIsGK=true;
    P.FacingYawRad=0.f;P.Stamina=100.f;
    const float Time=Dt*float(T);
    const float X=Retry?.59f:.46f;
    const float Y=Test==2?-.05f:Test==3?.11f:0.f;
    const float Z=Ground[Test];
    const float Lift=1.21f*Stature[Test]/1.8f;
    P.Pos={7.82f,5.6f,0.f};
    P.ContactBall=P.Pos+YSim::Vec3(X,Y,Z);
    P.ScoopTime=Retry && T>=0?FMath::Max(0.f,.46f-Time):0.f;
    P.ReboundWindow=Retry && T<0?1.f:0.f;
    P.HoldTime=T>=0?FMath::Max(0.f,1.15f-Time):0.f;
    const FVector At(double(P.Pos.X)*100.,double(P.Pos.Y)*100.,0.);
    const double A=FMath::SmoothStep(0.,.52,double(Time));
    FVector Ball=At+FMath::Lerp(FVector(X,Y,Z),FVector(.32,0.,Lift),A)*100.;
    if(T<0)Ball.X-=Time*(Retry?358.:494.);
    if(T>=69){
        const double U=double(T-69)/60.;
        Ball.Z=FMath::Max(11.,Lift*100.-490.5*U*U);
        Ball.X+=18.*FMath::SmoothStep(0.,.41,U);
    }
    Keeper->LiveBall=Ball;
    Keeper->SyncFromSim(P,false,T>=0,Dt);
    for(TActorIterator<AFootballBallActor> B(World);B;++B){
        B->SetActorHiddenInGame(false);
        B->SetActorLocation(Ball);
    }
    const FVector Target=At+FVector(18.,0.,84.);
    const double Side=Test%2==0?-1.:1.;
    const FVector Eye=At+FVector(294.,Side*262.,92.);
    Camera->SetActorLocationAndRotation(Eye,(Target-Eye).Rotation());
    const bool KeyPose=T==-8 || T==0 || T==7 || T==18 || T==32 || T==60 || T==76 || T==92;
    const bool ReelFrame=(Test==0 || Test==2) && Local>=8 && Local<128 && !(Local%2) &&
        FParse::Param(FCommandLine::Get(),TEXT("MotionReel39"));
    if(KeyPose || ReelFrame){
        const FString Name=FString::Printf(TEXT("Perf34_%s_%d_%03d"),KeyPose?TEXT("Gather"):TEXT("CatchReel"),Test,Local);
        UE_LOG(LogTemp,Display,TEXT("GatherPhoto %s clip=%s z_cm=%.2f"),*Name,*Keeper->CurrentPresentation().ToString(),Ball.Z);
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/(Name+TEXT(".png")),false,false);
    }
}

// Real pose selection and IK, with isolated input snapshots. Never write to the live
// match, apply cutscene changes to the human team, or use the staged ball in play.
static void ReviewSequences(UWorld* World,ACameraActor* Camera,int32 N,
                             const TArray<TWeakObjectPtr<AFootballPlayerActor>>& Models)
{
    if(!Camera || N<0 || N>=8*166 || Models.Num()!=6)return;
    using Action=YSim::EActionAnim;
    using Skill=YSim::EStrikeTechnique;
    const int32 Test=N/166,Local=N%166;
    const bool Team=Test==0 || Test==1;
    const bool High=Test>=2 && Test<=5;
    const bool GK=Test==4 || Test==5;
    const bool Catch=Test==4;
    const int32 T=Local-(Team?12:High?34:29);
    constexpr float Dt=1.f/60.f;
    const float Sec=T*Dt;
    auto* First=Models[GK?5:0].Get();
    auto* Mate=Models[1].Get();
    const float H=GK?1.91f:1.8f;
    if(!First || !Mate)return;
    static TUniquePtr<YSim::FSimMatchWorld> Scene;
    static FVector Shown;
    if(!Local){
        Scene=MakeUnique<YSim::FSimMatchWorld>();
        for(int32 I=0;I<22;++I){
            auto& Other=Scene->Players[I];
            Other.Index=I;Other.Profile.Id=I+1;Other.Team=I/11;Other.Slot=I%11;
            Other.Profile.HeightM=H;Other.Profile.WeightKg=GK?85.f:75.f;
            Other.Profile.bIsGK=GK;Other.Stamina=100;Other.bSentOff=true;
        }
        First->ConfigureAppearance(0,GK,H,GK?85.f:75.f,GK?FLinearColor(.025,.48,.17):FLinearColor(.58,.008,.017),
            FLinearColor(.02,.025,.048));
        Mate->ConfigureAppearance(0,false,1.8f,75.f,FLinearColor(.58,.008,.017),FLinearColor(.02,.025,.048));
        for(const auto& A:Models)if(A.IsValid())A->SetActorHiddenInGame(A.Get()!=First && (!Team || A.Get()!=Mate));
        Shown=FVector::ZeroVector;
    }
    if(!Scene)return;
    auto& W=*Scene;
    auto& P=W.Players[GK?0:9];auto& Q=W.Players[8];auto& B=W.Ball;
    B.OwnerIdx=-1;P.bSentOff=false;
    P.Pos={7.82f,5.6f,0.f};P.FacingYawRad=0.f;
    const auto Centre=P.Pos;
    W.Phase=YSim::EMatchPhase::LivePlay;
    if(Team){
        Q.bSentOff=false;Q.FacingYawRad=PI;
        Q.Pos=Centre+YSim::Vec3(Test==1?5.9f:2.76f,.78f,0.f);
        B.Pos={52.85f,1.f,.23f};B.LastTouchPlayerIdx=9;
        if(T>=0){
            W.Phase=YSim::EMatchPhase::GoalScored;W.PhaseTimer=2.5f-Sec;
            W.SetPieceTeam=1;W.HomeGoals=1;
            if(T==0){
                auto& Goal=W.Timeline.emplace_back();
                Goal.Type="GOAL";Goal.Team=0;Goal.PlayerId=10;Goal.AssistPlayerId=9;
            }
        }
    }else if(High){
        const float Z=GK?2.59f:2.23f;
        if(T<0){
            B.Vel={-13.4f,0.f,-.92f};B.Pos=Centre+YSim::Vec3(.92f+Sec*B.Vel.X,0.f,Z+Sec*B.Vel.Z);
        }else{
            P.AirLeapDuration=.56f;P.AirLeapTimer=FMath::Max(0.f,.56f-Sec);P.AirLeapHeight=GK?.47f:.41f;
            P.Pos.Z=.56f>Sec?FMath::Sin(Sec*PI/.56f)*P.AirLeapHeight:0.f;
            P.bAirClearPose=Test==3 && P.AirLeapTimer>0;
            if(!GK){
                P.AnimState=P.AirLeapTimer>0?Action::Header:Action::Idle;
                P.LastAccuracy.Style=Test==3?Skill::HeadClear:Skill::HeadGoal;
            }
            B.LastTouchPlayerIdx=P.Index;
            if(Catch){
                B.OwnerIdx=P.Index;P.HoldTime=FMath::Max(0.f,1.f-Sec);
                P.ContactBall=Centre+YSim::Vec3(.92f,0.f,Z);
                const auto Chest=P.Pos+YSim::Vec3(.32f,0.f,1.21f*P.Profile.HeightM/1.8f);
                const float In=FMath::SmoothStep(0.f,.52f,1.15f-P.HoldTime);
                B.Pos=P.ContactBall+(Chest-P.ContactBall)*In;B.Vel={};
                if(Sec>1.f){
                    B.Pos.X+=.12f*FMath::SmoothStep(1.f,1.48f,Sec);
                    B.Pos.Z=FMath::Max(.11f,B.Pos.Z-4.905f*(Sec-1.f)*(Sec-1.f));
                }
            }else{
                B.Vel={GK?11.f:13.1f,Test==3?3.4f:-1.4f,Test==3?3.f:-.35f};
                B.Pos=Centre+YSim::Vec3(.68f,0.f,Z)+B.Vel*Sec;B.Pos.Z=FMath::Max(.11f,B.Pos.Z-4.905f*Sec*Sec);
            }
        }
    }else{
        const auto Style=Test==6?Skill::SlideShot:Skill::Bicycle;
        const float Z=Test==6?.11f:1.95f;
        P.ContactBall=P.Pos+YSim::Vec3(.44f,.16f,Z);
        P.ExitVelocity={18.f,0.f,3.4f};
        if(T>=-20 && T<=18){
            P.StrikeType=3;P.WindTicks=FMath::Max(0,-T);P.WindLength=20;
            P.AnimTimer=.31f-Sec;P.AnimState=Action::KickShoot;
            P.PendingStrike.Style=Style;
        }else {P.AnimState=Action::Idle;P.StrikeType=P.WindTicks=0;P.AnimTimer=0.f;}
        P.StrikeSerial=T>=0;
        if(T>=0)P.LastAccuracy.Style=Style;
        B.Pos=P.ContactBall;
        if(T>0){
            B.Pos+=P.ExitVelocity*Sec;
            B.Pos.Z=FMath::Max(.11f,B.Pos.Z-4.905f*Sec*Sec);
        }else if(T<0 && Test==7){
            B.Pos.X-=Sec*5.3f;B.Pos.Z-=Sec*.76f;
        }
    }
    const FVector Physical=FVector(B.Pos.X,B.Pos.Y,B.Pos.Z)*100.;
    auto Drive=[&](AFootballPlayerActor* A,const YSim::FSimPlayer& F){
        A->ObserveMatch(W,F.Index,Dt,Shown);
        A->LiveBall=Physical;A->SyncFromSim(F,false,B.OwnerIdx==F.Index,Dt);
    };
    Drive(First,P);
    if(Team)Drive(Mate,Q);
    Shown=Physical;
    if(!Team)First->PresentationBall(Shown);
    for(TActorIterator<AFootballBallActor> Ball(World);Ball;++Ball){
        Ball->SetActorHiddenInGame(Team);
        if(!Team)Ball->SetActorLocation(Shown);
    }
    const FVector At(Centre.X*100.,Centre.Y*100.,0.);
    FVector Target=At+FVector(22.,0.,High?139.:87.);
    if(Team)Target=(First->GetActorLocation()+Mate->GetActorLocation())*.5+FVector(0,0,100.);
    const double Distance=Team?FMath::Max(416.,FVector::Dist2D(First->GetActorLocation(),Mate->GetActorLocation())*1.35):High?643.:502.;
    const FVector Side=Test==0?FVector(.42,-.91,.04):Test==1?FVector(-.54,.84,.07):
        Test%2?FVector(.33,-.94,.06):FVector(.48,.88,.07);
    const FVector Eye=Target+Distance*Side;
    Camera->SetActorLocationAndRotation(Eye,(Target-Eye).Rotation());
    const FVector Hip=First->PresentationPoint(TEXT("pelvis"));
    const bool Apex=First->AerialImpact();
    const double PartnerGap=Team?FVector::Dist2D(First->GetActorLocation(),Mate->GetActorLocation()):0.;
    UE_LOG(LogTemp,Display,TEXT("Sequence37 %d %d %s %s %.3f %.2f %d %.2f %.2f %.2f"),
        Test,T,*First->CurrentPresentation().ToString(),Team?*Mate->CurrentPresentation().ToString():TEXT("None"),
        Hip.Z,PartnerGap,Apex,Shown.X,Shown.Y,Shown.Z);
    const bool Capture=Team?(T==0 || T==25 || T==51 || T==64 || T==78 || T==92 || T==101 || T==118 || T==147):
        High?(T==-4 || T==0 || T==4 || Apex || T==15 || T==21 || T==31 || T==40 || T==63):
        (T==-12 || T==-5 || T==0 || T==8 || T==19 || T==27 || T==44 || T==67 || T==85 || T==104 || T==124);
    constexpr int ReelIn []={ 0,12,12, 0, 10,12,10, 4};
    constexpr int ReelOut[]={ 0,162,82,0,130,94,162,164};
    const bool ReelFrame=Local>=ReelIn[Test] && Local<ReelOut[Test] && !(Local%2) &&
        FParse::Param(FCommandLine::Get(),TEXT("MotionReel39"));
    if(Capture || ReelFrame){
        const FString Name=FString::Printf(TEXT("Perf34_Sequence_%d_%03d"),Test,Local);
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/(Name+TEXT(".png")),false,false);
    }
}

// Reproducible incoming paths exercise the full Observe -> Choose -> IK chain.
// No game simulation is advanced in this editor-only shot list.
static void ReviewFirstTouch(UWorld* World,ACameraActor* Camera,int32 N,AFootballPlayerActor* Receiver)
{
    const bool Reaching=FParse::Param(FCommandLine::Get(),TEXT("ExtraReceives50"));
    if(!Camera || !Receiver || N<0 || N>=(Reaching?20:14)*72)return;
    struct FRoute {const TCHAR* Name;float X,Y,Z,Speed,Fall;};
    static const FRoute Feed[]={
        {TEXT("Receive"),.44f,.165f,.11f,8.f,0.f},
        {TEXT("ReceiveLong"),.78f,.215f,.11f,14.f,0.f},
        {TEXT("SoleTrap"),.40f,.18f,.132f,6.8f,-3.85f},
        {TEXT("Thigh"),.305f,.126f,.946f,10.3f,-2.35f},
        {TEXT("Chest"),.255f,-.042f,1.291f,11.8f,-1.9f},
        {TEXT("ChestTurn"),.22f,.33f,1.278f,10.2f,-1.75f},
        {TEXT("InterceptGo"),.716f,.353f,.11f,13.2f,0.f},
        // Six stress cases. Distances and delivery speeds bracket outliers
        // seen at game cadence. These are reconstructions, not match replays.
        {TEXT("Thigh"),.695f,.177f,.733f,14.13f,-3.02f},
        {TEXT("Thigh"),.505f,.252f,.964f,8.46f,-2.91f},
        {TEXT("Receive"),.462f,.157f,.11f,0.f,0.f}
    };
    const int32 Test=N/72,Kind=Test/2,Local=N%72,T=Local-31;
    const bool Left=Test%2;
    const float Sign=Left?-1.f:1.f;
    const FRoute& Path=Feed[Kind];
    const float H=Left?1.92f:1.76f,Mass=75.f*FMath::Square(H/1.8f);
    constexpr float Dt=1.f/60.f;
    const float Sec=Dt*T;
    static TUniquePtr<YSim::FSimMatchWorld> Scene;
    static FVector Shown;
    if(!Local){
        Scene=MakeUnique<YSim::FSimMatchWorld>();
        for(int32 I=0;I<22;++I){
            auto& Other=Scene->Players[I];
            Other.Index=I;Other.Profile.Id=I+1;Other.Team=I/11;Other.Slot=I%11;
            Other.Profile.HeightM=H;Other.Profile.WeightKg=Mass;
            Other.Profile.LeftFoot=Left;Other.Stamina=100;Other.bSentOff=I!=9;
            Other.Pos={-20.f,float(I),0.f};
        }
        Receiver->ConfigureAppearance(0,false,H,Mass,FLinearColor(.58,.008,.017),FLinearColor(.02,.025,.048));
        Receiver->SetActorHiddenInGame(false);
        Shown=FVector::ZeroVector;
    }
    auto& W=*Scene;auto& P=W.Players[9];auto& B=W.Ball;
    W.Phase=YSim::EMatchPhase::LivePlay;W.MatchMinutes=28.f+Sec;
    const float Speed=Kind==1?1.2f:Kind==6?1.45f:Kind==7?5.31f:Kind==8?3.45f:Kind==9?3.04f:0.f;
    const float Angle=Kind==5?Sign*.39f:0.f;
    P.Pos={-1.6f+Speed*Sec,2.65f,0.f};P.Vel={Speed,0.f,0.f};
    P.FacingYawRad=Kind==5 && T>0?Angle*FMath::SmoothStep(0.f,.28f,Sec):0.f;
    P.TackleCooldown=Kind==6?.6f:0.f;
    P.SettleTime=T>=0?FMath::Max(0.f,.139f-Sec):0.f;
    P.AnimState=YSim::EActionAnim::Idle;
    B.OwnerIdx=T<0?-1:9;B.LastTouchPlayerIdx=T<0?(Kind==6?18:7):9;
    B.LastTouchTeam=T<0 && Kind==6?1:0;
    const float VX=-Path.Speed*FMath::Cos(Angle),VY=-Path.Speed*FMath::Sin(Angle);
    const float Fly=FMath::Min(0.f,Sec),Coast=FMath::Max(0.f,Sec);
    const float Height=FMath::Max(.11f,Path.Z+Path.Fall*Fly-4.905f*Fly*Fly-1.82f*Coast-4.905f*Coast*Coast);
    const float Retreat=Kind<=2 || Kind==6?.103f:.038f;
    B.Pos=P.Pos+YSim::Vec3(Path.X+(VX-Speed)*Fly-Retreat*(1.f-FMath::Exp(-Coast*10.f))+.43f*Coast,
        Path.Y*Sign+VY*Fly,Height);
    B.Vel=T<0?YSim::Vec3(VX,VY,Height>.11001f?Path.Fall-9.81f*Fly:0.f):
        YSim::Vec3(Speed-Retreat*10.f*FMath::Exp(-Coast*10.f)+.43f,0.f,Height>.11001f?-1.82f-9.81f*Coast:0.f);
    const FVector Physical=FVector(B.Pos.X,B.Pos.Y,B.Pos.Z)*100.;
    Receiver->ObserveMatch(W,9,Dt,Shown);
    Receiver->LiveBall=Physical;
    Receiver->SyncFromSim(P,false,B.OwnerIdx==9,Dt);
    Shown=Physical;
    Receiver->PresentationBall(Shown);
    for(TActorIterator<AFootballBallActor> Ball(World);Ball;++Ball){
        Ball->SetActorHiddenInGame(false);Ball->SetActorLocation(Shown);
    }
    const FVector At(P.Pos.X*100.,P.Pos.Y*100.,0.);
    const FVector Target=At+FVector(21.,0.,88.);
    const FVector Eye=At+FVector(180.,Sign*361.,87.);
    Camera->SetActorLocationAndRotation(Eye,(Target-Eye).Rotation());
    const FVector Hip=Receiver->PresentationPoint(TEXT("pelvis"));
    const FVector Touch=Receiver->PresentationTrapSite(Path.Name,Left);
    UE_LOG(LogTemp,Display,TEXT("First41 %d %d %s %s %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f"),
        Test,T,Path.Name,*Receiver->CurrentPresentation().ToString(),Hip.Z,
        Touch.X,Touch.Y,Touch.Z,Shown.X,Shown.Y,Shown.Z,Physical.X,Physical.Y,Physical.Z);
    if(T==-6 || T==0 || T==4 || T==12 || T==23){
        const FString Name=FString::Printf(TEXT("Perf34_First_%02d_%02d_%s"),Test,Local,Path.Name);
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/(Name+TEXT(".png")),false,false);
    }
}

// Same trajectory for every display cadence. The motion integral is evaluated
// on a common 120 Hz grid; the actor only sees its actual input sample rate.
static void ReviewFootwork(UWorld* World,ACameraActor* Camera,int32 N,AFootballPlayerActor* Subject)
{
    if(!Camera || !Subject || N<0 || N>=2808)return;
    constexpr int32 Rates[]={24,30,60,120};
    const int32 Climate=N/936;
    int32 I=0,Local=N%936;
    while(I<3 && Local>=4*Rates[I]){Local-=4*Rates[I];++I;}
    const int32 Rate=Rates[I],Segment=Climate*4+I;
    const float Time=float(Local)/Rate;
    constexpr float Heights[]={1.80f,1.65f,1.98f};
    const float H=Heights[Climate],Mass=75.f*FMath::Square(H/1.8f);
    const int32 S=Climate==1?-1:1;
    static TUniquePtr<YSim::FSimMatchWorld> Scene;
    if(!Local){
        if(!I)for(TActorIterator<AMatchdayAtmosphere> Env(World);Env;++Env)
            Env->SetWeather(Climate==1?EGroundWeather::Rain:Climate==2?EGroundWeather::Snow:EGroundWeather::Clear);
        Scene=MakeUnique<YSim::FSimMatchWorld>();
        for(int32 K=0;K<22;++K){
            auto& Player=Scene->Players[K];
            Player.Index=K;Player.Slot=K%11;Player.Team=K/11;
            Player.Profile.Id=K+1;Player.Stamina=94.f;
            Player.bSentOff=K!=7;Player.Pos={-23.f,float(K),0.f};
            Player.Profile.HeightM=H;Player.Profile.WeightKg=Mass;
            Player.Profile.LeftFoot=S<0;
        }
        Subject->ConfigureAppearance(0,false,H,Mass,FLinearColor(.52,.007,.018),FLinearColor(.02,.025,.048));
        Subject->SetActorHiddenInGame(false);
        for(TActorIterator<AFootballBallActor> Ball(World);Ball;++Ball)Ball->SetActorHiddenInGame(true);
    }
    auto& W=*Scene;
    auto& P=W.Players[7];
    W.Water=Climate==1?.83f:0.f;W.LooseSnow=Climate==2?.56f:0.f;
    W.Phase=YSim::EMatchPhase::LivePlay;W.MatchMinutes=27.f;
    W.Ball.Pos={22.f,-16.f,.11f};W.Ball.OwnerIdx=8;W.Ball.LastTouchPlayerIdx=8;
    auto Velocity=[S](float T){
        const float Launch=FMath::SmoothStep(0.f,.707f,T);
        const float Cut=FMath::SmoothStep(.837f,1.423f,T);
        const float Stop=FMath::SmoothStep(1.613f,2.169f,T);
        const float Turn=FMath::SmoothStep(2.306f,2.92f,T);
        const float Push=FMath::SmoothStep(3.12f,3.254f,T)*(1.f-FMath::SmoothStep(3.27f,3.89f,T));
        return YSim::Vec3(6.92f*Launch-4.45f*Cut-2.47f*Stop-4.61f*Turn+Push*.83f,
                           (4.51f*(Cut-Stop)-Turn*.91f+Push*1.72f)*S,0.f);
    };
    const int32 To=Local*120/Rate;
    if(!Local)P.Pos={-5.2f,2.4f,0.f};
    else for(int32 T=To-120/Rate;T<To;++T)P.Pos+=Velocity((T+.5f)/120.f)*(1.f/120.f);
    P.Vel=Velocity(Time);
    P.AnimState=YSim::EActionAnim::Idle;
    P.BodyContacts=Time>=3.12f;
    P.ImpactLoad=Time>=3.12f?.66f:0.f;
    P.BraceTime=Time>=3.12f?FMath::Max(0.f,3.37f-Time):0.f;
    P.ShoulderSide=float(S);
    if(Time>2.12f && Time<2.43f){
        P.FacingYawRad=S*FMath::Lerp(1.07f,3.34f,FMath::SmoothStep(2.12f,2.43f,Time));
    }else if(P.Vel.Len2D()>.05f)P.FacingYawRad=FMath::Atan2(P.Vel.Y,P.Vel.X);
    constexpr int32 Timings[]={55,108,147,190,221,249,286,321,390,425,463};
    const float Dt=1.f/Rate;
    Subject->ObserveMatch(W,7,Dt);
    Subject->LiveBall=FVector(W.Ball.Pos.X,W.Ball.Pos.Y,W.Ball.Pos.Z)*100.;
    Subject->SyncFromSim(P,false,false,Dt);
    const FVector At=Subject->GetActorLocation();
    const FVector Eye=At+FVector(135.,S*391.,84.);
    Camera->SetActorLocationAndRotation(Eye,(At+FVector(0.,0.,90.)-Eye).Rotation());
    const FVector Hip=Subject->PresentationPoint(TEXT("pelvis"));
    const FVector Neck=Subject->PresentationPoint(TEXT("neck_01"));
    for(int32 K=0;K<2;++K){
        FVector Heel,Toe;
        if(!Subject->BootEnds(K,Heel,Toe))return;
        UE_LOG(LogTemp,Display,TEXT("Step42 %d %d %d %s %d %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f"),
            Segment,To,K,*Subject->CurrentPresentation().ToString(),int(Subject->Supporting(K)),
            At.X,At.Y,Hip.X,Hip.Y,Hip.Z,Neck.X,Neck.Y,Neck.Z,Heel.X,Heel.Y,Heel.Z,Toe.X,Toe.Y,Toe.Z,P.Vel.Len2D(),Subject->GetActorRotation().Yaw);
    }
    for(int32 Tick:Timings){
        if(Tick>=To && Tick<To+120/Rate && (I==1 || Tick==221 || Tick==390)){
            const FString Name=FString::Printf(TEXT("Perf34_Step_%02d_%03d"),Segment,To);
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/(Name+TEXT(".png")),false,false);
        }
    }
}

// Controlled shoulder challenge using the same position and impulse response as a live match.
static void ReviewShoulders(UWorld* World,ACameraActor* Camera,int32 N,AFootballPlayerActor* A,AFootballPlayerActor* B)
{
    using Test=FShoulderReview;
    if(!Camera || !A || !B || N<0)return;
    static TUniquePtr<YSim::FSimMatchWorld> Scene;
    const int32 Group=N/Test::Length,T=N%Test::Length;
    if(Group>=Test::Count || (Group>0 && FParse::Param(FCommandLine::Get(),TEXT("SingleDuel"))))return;
    const double Side=Test::Side(Group);
    AFootballPlayerActor* Pair[]={A,B};
    if(!T){
        Scene=MakeUnique<YSim::FSimMatchWorld>();
        Test::Set(*Scene,Group);
        for(int32 K=0;K<2;++K){
            const auto& P=Scene->Players[Test::Index(K)];
            Pair[K]->ConfigureAppearance(K,false,P.Profile.HeightM,P.Profile.WeightKg,
                K?FLinearColor(.88,.87,.83):FLinearColor(.58,.009,.016),FLinearColor(.02,.025,.048));
            Pair[K]->SetActorHiddenInGame(false);
        }
        for(TActorIterator<AFootballBallActor> It(World);It;++It)It->SetActorHiddenInGame(true);
    }
    auto& W=*Scene;
    Test::Step(W,T);
    FVector Middle=FVector::ZeroVector;
    for(int32 K=0;K<2;++K){
        auto* Subject=Pair[K];
        const auto& P=W.Players[Test::Index(K)];
        Subject->ObserveMatch(W,P.Index,1.f/60.f);
        Subject->LiveBall=FVector(W.Ball.Pos.X,W.Ball.Pos.Y,W.Ball.Pos.Z)*100.;
        Subject->SyncFromSim(P,false,false,1.f/60.f);
        Middle+=FVector(P.Pos.X,P.Pos.Y,0.)*50.;
        static const FName Joints[]={TEXT("pelvis"),TEXT("spine_03"),TEXT("neck_01"),TEXT("head"),
            TEXT("upperarm_l"),TEXT("lowerarm_l"),TEXT("hand_l"),TEXT("upperarm_r"),TEXT("lowerarm_r"),TEXT("hand_r"),
            TEXT("thigh_l"),TEXT("calf_l"),TEXT("foot_l"),TEXT("thigh_r"),TEXT("calf_r"),TEXT("foot_r")};
        FString Data;
        for(FName Key:Joints){
            const FVector V=Subject->PresentationPoint(Key);
            Data+=FString::Printf(TEXT(" %.3f %.3f %.3f"),V.X,V.Y,V.Z);
        }
        UE_LOG(LogTemp,Display,TEXT("Shoulder45 %d %d %d %s %d %.4f %.4f %.4f %.4f %.4f%s"),Group,T,K,
            *Subject->CurrentPresentation().ToString(),int(P.BodyContacts),P.Pos.X,P.Pos.Y,P.ImpactLoad,P.BraceTime,
            Subject->GetActorRotation().Yaw,*Data);
    }
    const FVector Target=Middle+FVector(0,0,97.);
    const FVector Eye=Target+FVector(Group%2?-397.:407.,Side*128.,Group%2?120.:37.);
    Camera->SetActorLocationAndRotation(Eye,(Target-Eye).Rotation());
    const int32 Relative=T-Test::Mark;
    if(Relative==-13 || Relative==-5 || Relative==0 || Relative==3 || Relative==8 || Relative==16 ||
       Relative==23 || Relative==36 || Relative==58){
        const FString Key=FString::Printf(TEXT("Perf34_Duel_%02d_%03d"),Group,T);
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/(Key+TEXT(".png")),false,false);
    }
}

// Live restart timings, observed in an isolated world with the same players and pitch.
// The player is never positioned by this camera and no ball sample comes from the take.
static void ReviewRestarts(UWorld* World,ACameraActor* Camera,int32 N,AFootballPlayerActor* A,AFootballPlayerActor* GK)
{
    using R=FRestartReview;
    constexpr int32 Length=R::Pre+R::Post+1;
    const int32 ID=N/Length,T=N%Length-R::Pre;
    if(N<0 || !Camera || !A || !GK || ID>=R::Count ||
       (ID>0 && FParse::Param(FCommandLine::Get(),TEXT("SingleRestart"))))return;
    static TUniquePtr<YSim::FSimMatchWorld> Scene;
    static int32 Player=INDEX_NONE;
    static FVector Last=FVector::ZeroVector;
    if(T==-R::Pre){
        Scene=MakeUnique<YSim::FSimMatchWorld>();
        const int32 Total=R::Measure(*Scene,ID);
        if(Total<=R::Pre || R::Prepare(*Scene,ID)<0){
            UE_LOG(LogTemp,Error,TEXT("Restart47 did not stage %d"),ID);
            Player=INDEX_NONE;return;
        }
        Player=Scene->Ball.OwnerIdx;
        for(int32 Frame=R::Pre;Frame<Total;++Frame)Scene->Step(1.f/60.f,{});
        Last=FVector::ZeroVector;
    }else if(Player!=INDEX_NONE)Scene->Step(1.f/60.f,{});
    if(Player==INDEX_NONE)return;
    auto& W=*Scene;
    const auto& P=W.Players[Player];
    const bool Throw=R::Type(ID)==YSim::ESetPieceType::ThrowIn;
    const bool Corner=R::Type(ID)==YSim::ESetPieceType::CornerKick;
    const auto& Q=P.Profile;
    auto* Subject=Q.bIsGK?GK:A;
    if(T==-R::Pre){
        A->SetActorHiddenInGame(Q.bIsGK);
        GK->SetActorHiddenInGame(!Q.bIsGK);
        Subject->ConfigureAppearance(P.Team,Q.bIsGK,Q.HeightM,Q.WeightKg,Q.bIsGK?
            FLinearColor(.035,.44,.16):FLinearColor(.58,.009,.016),FLinearColor(.02,.025,.048));
    }
    const auto& B=W.Ball.Pos;
    const FVector Actual=FVector(B.X,B.Y,B.Z)*100.;
    Subject->ObserveMatch(W,P.Index,1.f/60.f,Last);
    Subject->LiveBall=Actual;
    Subject->SyncFromSim(P,false,W.Ball.OwnerIdx==P.Index,1.f/60.f);
    Last=Actual;
    Subject->PresentationBall(Last);
    for(TActorIterator<AFootballBallActor> Ball(World);Ball;++Ball){
        Ball->SetActorHiddenInGame(false);
        Ball->SetActorLocation(Last);
    }
    const FVector Root=FVector(P.Pos.X,P.Pos.Y,0)*100.;
    const double Side=ID%2?-1.:1.;
    const double Attack=P.Team?-W.HomeAttackDir:W.HomeAttackDir;
    const FVector At=Root+FVector(0.,0.,Throw?113.:88.);
    const FVector Eye=At+(Corner?FVector(-Attack*397.,-Side*178.,57.):
        Throw?FVector(Attack*332.,-Side*372.,28.):
        FVector(Attack*133.,Side*399.,54.));
    Camera->SetActorLocationAndRotation(Eye,(At-Eye).Rotation());
    const FVector Body=Subject->PresentationPoint(TEXT("pelvis"));
    const FVector Probe=Throw?Subject->ReviewGlove(0):Subject->ReviewStrike(Q.LeftFoot);
    const FVector Other=Throw?Subject->ReviewGlove(1):Subject->PresentationPoint(Q.LeftFoot?TEXT("ball_r"):TEXT("ball_l"));
    UE_LOG(LogTemp,Display,TEXT("Restart47 %d %d %d %d %d %s %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f"),
        ID,T,Player,W.Ball.OwnerIdx,int(W.Phase),*Subject->CurrentPresentation().ToString(),
        Root.X,Root.Y,Body.X,Body.Y,Body.Z,Probe.X,Probe.Y,Probe.Z,Other.X,Other.Y,Other.Z,
        Actual.X,Actual.Y,Actual.Z,Last.X,Last.Y,Last.Z);
    if(T==-64 || T==-33 || T==-13 || T==-5 || T==-1 || T==0 || T==4 || T==11 || T==26){
        const FString Key=FString::Printf(TEXT("Perf34_Restart_%02d_%03d"),ID,T+R::Pre);
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/(Key+TEXT(".png")),false,false);
    }
}

// Only invoked in an isolated -game review. One six-player formation is kept
// throughout its list so repeated samples do not reload a rig or costume.
static void ReviewSkin57(UWorld* World, ACameraActor* Lens,
    const TArray<TWeakObjectPtr<AFootballPlayerActor>>& Models,const TArray<FString>& List,int32 Frame)
{
    static int32 CaptureAt=INDEX_NONE;
    static int32 PreviousGroup=INDEX_NONE;
    if(!List.IsValidIndex(Frame) || !Lens || Models.Num()!=6)return;
    if(Frame==0){
        PreviousGroup=INDEX_NONE;
        for(TActorIterator<AFootballBallActor> B(World);B;++B)B->SetActorHiddenInGame(true);
    }
    TArray<FString> Row;
    List[Frame].ParseIntoArrayWS(Row);
    if(Row.Num()<17 || Row.Num()>77 || (Row.Num()-5)%12){
        UE_LOG(LogTemp,Error,TEXT("Skin57 invalid row %d"),Frame);return;
    }
    const int32 Group=FCString::Atoi(*Row[0]);
    const FName Take(*Row[1]);
    const int32 Index=FCString::Atoi(*Row[2]);
    const bool Mirror=(FCString::Atoi(*Row[3])&1)!=0;
    const bool Gloves=FCString::Atoi(*Row[4])!=0;
    const auto* C=FPlayerMotionBank::Get().Find(Take);
    const bool HoldPass=FParse::Param(FCommandLine::Get(),TEXT("GripReview59"));
    const bool GroundPass=FParse::Param(FCommandLine::Get(),TEXT("GroundReview59"));
    const bool Travel=GroundPass && FCString::Atoi(*Row[3])>=2;
    if(!C || (GroundPass?(Index<0 || Index>=C->Frames || C->FloorFrames.IsEmpty()):
       HoldPass?!C->Cradle.IsValidIndex(Index-C->CradleStart):!C->Contacts.IsValidIndex(Index))){
        UE_LOG(LogTemp,Error,TEXT("Skin57 missing event %d"),Frame);return;
    }
    const int32 Count=(Row.Num()-5)/12;
    const FVector Center(782.,560.,0.);
    if(Group!=PreviousGroup){
        for(auto& Model:Models)Model->SetActorHiddenInGame(true);
        const FVector Eye=Center+(GroundPass?FVector(1655.,-221.,290.):FVector(1144.,70.,145.));
        Lens->SetActorLocationAndRotation(Eye,(Center+FVector(0.,0.,GroundPass?61.:103.)-Eye).Rotation());
    }
    for(int32 I=0;I<Count;++I){
        const int32 Base=5+I*12;
        auto Read=[&](int32 J){return FCString::Atof(*Row[Base+J]);};
        auto* Player=Models[I].Get();
        if(Group!=PreviousGroup){
            Player->ConfigureAppearance(Gloves?1:0,Gloves,Read(1)*.01f,Read(2),Gloves?
                FLinearColor(.025,.29,.183):FLinearColor(.61,.014,.021),FLinearColor(.03,.035,.044));
            TArray<float> FrameShape;
            for(int32 J=6;J<12;++J)FrameShape.Add(Read(J));
            if(!Player->SetPlayerBodyProfile(Read(3),Read(4),0.f,0.f,FrameShape)){
                UE_LOG(LogTemp,Error,TEXT("Skin57 profile error %d"),Frame);return;
            }
            Player->SetActorLocationAndRotation(Center+FVector(0.,(I-(Count-1)*.5)*174.,0.),FRotator::ZeroRotator);
            Player->SetActorHiddenInGame(false);
        }
        if(GroundPass){
            if(!Player->SamplePresentation(Take,Index/60.f,Mirror,Travel)){
                UE_LOG(LogTemp,Error,TEXT("Support59 pose error %d actor %d"),Frame,I);return;
            }
            auto Z=[&](FName Part){return Player->PresentationPoint(Part).Z-Player->GetActorLocation().Z;};
            const FVector Pelvis=Player->PresentationPoint(TEXT("pelvis"));
            const FVector At=Center+FVector(0.,(I-(Count-1)*.5)*264.,0.);
            Player->AddActorWorldOffset(FVector(At.X-Pelvis.X,At.Y-Pelvis.Y,0.));
            UE_LOG(LogTemp,Display,TEXT("Support59 pose %s %s %d %d %d %.6f %.6f %.6f %.6f %.6f %.6f %.6f %.6f %.6f %.6f"),
                *Row[Base],*Row[1],Index,Mirror,Travel,
                Z(TEXT("pelvis")),Z(TEXT("head")),Z(TEXT("calf_l")),Z(TEXT("calf_r")),
                Z(TEXT("foot_l")),Z(TEXT("foot_r")),Z(TEXT("lowerarm_l")),Z(TEXT("lowerarm_r")),
                Z(TEXT("hand_l")),Z(TEXT("hand_r")));
            continue;
        }
        if(HoldPass){
            FVector LeftCenter,RightCenter;
            if(!Player->SamplePresentation(Take,Index/60.f,Mirror,false) ||
               !Player->PresentationGloveCenters(LeftCenter,RightCenter) ||
               LeftCenter.ContainsNaN() || RightCenter.ContainsNaN()){
                UE_LOG(LogTemp,Error,TEXT("Hold59 pose error %d actor %d"),Frame,I);return;
            }
            const FVector Centre=(LeftCenter+RightCenter)*.5-Player->GetActorLocation();
            const FVector L=Player->PresentationPoint(TEXT("hand_l"))-Player->GetActorLocation();
            const FVector R=Player->PresentationPoint(TEXT("hand_r"))-Player->GetActorLocation();
            UE_LOG(LogTemp,Display,TEXT("Hold59 pose %s %s %d %d %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f"),
                *Row[Base],*Row[1],Index,Mirror,Centre.X,Centre.Y,Centre.Z,
                L.X,L.Y,L.Z,R.X,R.Y,R.Z,10.*FVector::Dist(LeftCenter,RightCenter));
            continue;
        }
        FVector Point,Direction;
        if(!Player->SampleAuthoredPose(Take,C->Contacts[Index]/60.f,Mirror,false,false) ||
            !Player->PresentationContact(Take,Index,Mirror,Point,Direction) || Point.ContainsNaN() ||
            !FMath::IsNearlyEqual(Direction.SizeSquared(),1.,.00001)){
            UE_LOG(LogTemp,Error,TEXT("Skin57 registration error row %d actor %d"),Frame,I);return;
        }
        Point-=Player->GetActorLocation();
        UE_LOG(LogTemp,Display,TEXT("Skin57 hit %s %s %d %d %.5f %.5f %.5f %.6f %.6f %.6f"),
            *Row[Base],*Row[1],Index,Mirror,Point.X,Point.Y,Point.Z,Direction.X,Direction.Y,Direction.Z);
    }
    // The camera manager still has the old view on the first tick after SetViewTarget.
    // Keep sampling every row and give the lens and the new kit four ticks to settle.
    if(Group!=PreviousGroup)CaptureAt=Frame+4;
    if(Frame==CaptureAt){
        UE_LOG(LogTemp,Display,TEXT("Body review image group=%d row=%d take=%s index=%d"),Group,Frame,*Row[1],Index);
        const FString Name=FString::Printf(TEXT("Perf34_%s_Group_%02d"),GroundPass?TEXT("Support"):HoldPass?TEXT("Hold"):TEXT("Skin"),Group);
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/(Name+TEXT(".png")),false,false);
    }
    PreviousGroup=Group;
    if(Frame==List.Num()-1){
        if(GroundPass){UE_LOG(LogTemp,Display,TEXT("Support59 sweep complete rows=%d"),List.Num());}
        else if(HoldPass){UE_LOG(LogTemp,Display,TEXT("Hold59 sweep complete rows=%d"),List.Num());}
        else{UE_LOG(LogTemp,Display,TEXT("Skin57 sweep complete rows=%d"),List.Num());}
    }
}

#include "GreetingReview.inl"
#include "PlayerContactReview.inl"
void ReviewPerformance(UWorld* World,APlayerController* PC,int32 Frame)
{
    // This review exists in editor -game only. No staged positions are read by a match.
    if(Frame<42)return;
    static TArray<FString> Shots;
    static TWeakObjectPtr<ACameraActor> Lens;
    static TArray<TWeakObjectPtr<AFootballPlayerActor>> Models;
    static int32 Hold=9;
    const auto& Bank=FPlayerMotionBank::Get();
    if(Frame==42){
        Shots.Reset();Models.Reset();
        FString Sheet=FPaths::ProjectDir()/TEXT("Tools/PlayerPerformance/pilot.txt");
        FParse::Value(FCommandLine::Get(),TEXT("PerformanceList="),Sheet);
        FParse::Value(FCommandLine::Get(),TEXT("PerformanceHold="),Hold);
        Hold=FMath::Clamp(Hold,4,45);
        if(!FFileHelper::LoadFileToStringArray(Shots,*Sheet)){
            UE_LOG(LogTemp,Error,TEXT("Missing performance shot list %s"),*Sheet);
            return;
        }
        Shots.RemoveAll([](const FString& Line){return Line.TrimStartAndEnd().IsEmpty() || Line.StartsWith(TEXT("#"));});
        for(TActorIterator<AFootballPlayerActor> It(World);It;++It)It->SetActorHiddenInGame(true);
        Lens=World->SpawnActor<ACameraActor>();
        Lens->GetCameraComponent()->SetFieldOfView(53.f);
        PC->SetViewTarget(Lens.Get());
        for(int32 I=0;I<6;++I){
            auto* A=World->SpawnActor<AFootballPlayerActor>();
            A->ConfigureAppearance(I>=1,I==5,1.8,75,
                I==5?FLinearColor(.035,.48,.22):I==0?FLinearColor(.58,.009,.016):FLinearColor(.88,.87,.83),
                FLinearColor(.02,.025,.048));
            A->SetActorHiddenInGame(true);
            Models.Add(A);
        }
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("DuelReview"))){
        ReviewContactCourse(World,Lens.Get(),Models,Shots,Frame-42);
        return;
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("GreetingReview60"))){
        ReviewGreeting60(World,Lens.Get(),Models,Shots,Frame-42);
        return;
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("SurfaceReview57")) || FParse::Param(FCommandLine::Get(),TEXT("GripReview59")) ||
       FParse::Param(FCommandLine::Get(),TEXT("GroundReview59"))){
        ReviewSkin57(World,Lens.Get(),Models,Shots,Frame-42);
        return;
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("Restarts47"))){
        if(Models.Num()==6)ReviewRestarts(World,Lens.Get(),Frame-42,Models[0].Get(),Models[5].Get());
        return;
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("Shoulder45"))){
        if(Models.Num()==6)ReviewShoulders(World,Lens.Get(),Frame-42,Models[0].Get(),Models[1].Get());
        return;
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("Dives44"))){
        if(Models.Num()==6)ReviewKeeperDives(World,Lens.Get(),Frame-42,Models[5].Get());
        return;
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("Footwork42"))){
        if(Models.Num()==6)ReviewFootwork(World,Lens.Get(),Frame-42,Models[0].Get());
        return;
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("FirstTouch41"))){
        if(Models.Num()==6)ReviewFirstTouch(World,Lens.Get(),Frame-42,Models[0].Get());
        return;
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("SequenceReview37"))){
        ReviewSequences(World,Lens.Get(),Frame-42,Models);
        return;
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("StrikeReview37"))){
        if(Models.Num()==6)ReviewStrikeTechnique(World,Lens.Get(),Frame-42,Models[0].Get());
        return;
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("KeeperGather37"))){
        if(Models.Num()==6)ReviewKeeperGather(World,Lens.Get(),Frame-42,Models[5].Get());
        return;
    }
    const int32 K=(Frame-42)/Hold;
    if(!Shots.IsValidIndex(K) || !Lens.IsValid() || Models.Num()!=6)return;
    TArray<FString> Row;Shots[K].ParseIntoArrayWS(Row);
    if(FParse::Param(FCommandLine::Get(),TEXT("BodyReview56"))){
        // Rows contain a pose, sample, camera angle, spacing and one to three complete frames.
        if(Row.Num()<16 || (Row.Num()-4)%12){UE_LOG(LogTemp,Error,TEXT("Body56 bad row %d"),K);return;}
        const int32 Count=(Row.Num()-4)/12,Beat=(Frame-42)%Hold;
        if(Count>3)return;
        const FName Take(*Row[0]);
        const auto* Sequence=Bank.Find(Take);
        if(!Sequence){UE_LOG(LogTemp,Error,TEXT("No performance clip: %s"),*Row[0]);return;}
        const int32 SampleIndex=FMath::Clamp(FCString::Atoi(*Row[1])+Beat-Hold+2,0,Sequence->Frames-1);
        const double Angle=FMath::DegreesToRadians(FCString::Atod(*Row[2]));
        const double Width=FCString::Atod(*Row[3]);
        const FVector Facing(FMath::Cos(Angle),FMath::Sin(Angle),0.);
        const FVector Across(Facing.Y,-Facing.X,0.);
        const FVector Center(782.,560.,0.);
        static TWeakObjectPtr<AFootballBallActor> Samples[3];
        const bool ShowEvent=FParse::Param(FCommandLine::Get(),TEXT("ContactPhoto57"));
        if(Beat==0){
            for(auto& Model:Models)Model->SetActorHiddenInGame(true);
            for(TActorIterator<AFootballBallActor> B(World);B;++B)B->SetActorHiddenInGame(true);
        }
        for(int32 I=0;I<Count;++I){
            const int32 A=4+12*I;
            auto Read=[&](int32 J){return FCString::Atof(*Row[A+J]);};
            const bool Goal=Read(5)>.5f;
            AFootballPlayerActor* Player=Models[I].Get();
            const double Offset=(I-(Count-1)*.5)*Width;
            if(Beat==0){
                Player->ConfigureAppearance(0,Goal,Read(1)*.01f,Read(2),
                    Goal?FLinearColor(.045,.37,.21):FLinearColor(.59,.009,.016),FLinearColor(.022,.028,.046));
                TArray<float> Sizes;
                for(int32 J=6;J<12;++J)Sizes.Add(Read(J));
                if(!Player->SetPlayerBodyProfile(Read(3),Read(4),0.f,0.f,Sizes)){
                    UE_LOG(LogTemp,Error,TEXT("Body56 formation unavailable %s"),*Row[A]);return;
                }
                Player->SetPresentationNumber(Goal?1:7+I);
                Player->SetActorLocationAndRotation(Center+Across*Offset,FRotator::ZeroRotator);
                Player->SetActorHiddenInGame(false);
            }
            if(!Player->SamplePresentation(Take,SampleIndex/60.f,false,false)){
                UE_LOG(LogTemp,Error,TEXT("Body56 could not pose %s"),*Row[A]);return;
            }
            if(ShowEvent && SampleIndex==FCString::Atoi(*Row[1])){
                const int32 EventIndex=Sequence->Contacts.IndexOfByKey(SampleIndex);
                FVector Point,Normal;
                if(!Player->PresentationContact(Take,EventIndex,false,Point,Normal)){
                    UE_LOG(LogTemp,Error,TEXT("Skin57 missing photo anchor %s"),*Row[0]);return;
                }
                if(!Samples[I].IsValid())Samples[I]=World->SpawnActor<AFootballBallActor>();
                if(!Samples[I].IsValid())return;
                Samples[I]->SetActorHiddenInGame(false);
                FVector LeftCenter,RightCenter;
                Samples[I]->SetActorLocation(Player->PresentationGloveCenters(LeftCenter,RightCenter)?
                    (LeftCenter+RightCenter)*.5:Point+Normal*(100.*YSim::BallRadius));
            }
            if(Beat==Hold-2){
                auto Joint=[&](FName N){return Player->PresentationPoint(N);};
                auto Length=[&](FName P,FName Q){return FVector::Dist(Joint(P),Joint(Q));};
                FVector L,T,R,U;
                Player->BootEnds(0,L,T);Player->BootEnds(1,R,U);
                UE_LOG(LogTemp,Display,TEXT("Body56 review=%d label=%s clip=%s sample=%d h=%.2f leg=%.3f span=%.3f hip=%.3f head=%.3f toe=%.3f,%.3f heel=%.3f,%.3f"),
                    K,*Row[A],*Take.ToString(),SampleIndex,Read(1),
                    Length(TEXT("thigh_l"),TEXT("calf_l"))+Length(TEXT("calf_l"),TEXT("foot_l")),
                    Length(TEXT("upperarm_r"),TEXT("lowerarm_r"))+Length(TEXT("lowerarm_r"),TEXT("hand_r")),
                    Joint(TEXT("pelvis")).Z,Joint(TEXT("head")).Z,T.Z,U.Z,L.Z,R.Z);
            }
        }
        const double Range=FMath::Max(432.,Width*Count*1.14);
        const double Height=Take==TEXT("HighCatch") || Take==TEXT("Claim")?135.:101.;
        const FVector Aim=Center+FVector(0.,0.,Height);
        const FVector Eye=Aim+Facing*Range+FVector(0.,0.,26.);
        Lens->SetActorLocationAndRotation(Eye,(Aim-Eye).Rotation());
        if(Beat==Hold-2){
            const FString Name=FString::Printf(TEXT("Perf34_Frame_%02d_%s_%03d"),K,*Row[0],SampleIndex);
            if(FParse::Param(FCommandLine::Get(),TEXT("PlayerMeasureOnly"))){UE_LOG(LogTemp,Display,TEXT("PlayerMeasure %s"),*Name);}
            else{FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/(Name+TEXT(".png")),false,false);}
        }
        return;
    }
    if(Row.Num()<8)return;
    FName Look;
    if(Row.Last().StartsWith(TEXT("@"))){
        Look=FName(*Row.Pop().RightChop(1));
        if(Row.Num()<8)return;
    }
    int32 Shirt=9;
    if(Row.Last().StartsWith(TEXT("#"))){
        Shirt=FCString::Atoi(*Row.Pop().RightChop(1));
        if(Row.Num()<8)return;
    }
    const FName Key(*Row[0]);
    const FFootballClip* Clip=Bank.Find(Key);
    if(!Clip){UE_LOG(LogTemp,Error,TEXT("No performance clip: %s"),*Row[0]);return;}
    const int32 Offset=(Frame-42)%Hold-(Hold-2);
    int32 T=FCString::Atoi(*Row[1]);
    if(T<0)T=Clip->Marker();
    T=FMath::Clamp(T+Offset,0,Clip->Frames-1);
    const bool Mirror=FCString::Atoi(*Row[2])!=0;
    const bool HasBall=Clip->HasBall && FCString::Atoi(*Row[3])!=0;
    const double Angle=FMath::DegreesToRadians(FCString::Atod(*Row[4]));
    const double Distance=FCString::Atod(*Row[5]);
    const double Level=FCString::Atod(*Row[6]);
    const bool GK=FCString::Atoi(*Row[7])!=0;
    const auto Primary=Bank.At(*Clip,T,Mirror);
    auto InWorld=[&](FVector P){return FVector(P.Y-Primary.Root.Y+782.,-P.X+Primary.Root.X+560.,P.Z);};
    FVector Center=FVector::ZeroVector;
    for(auto& Model:Models)Model->SetActorHiddenInGame(true);
    FVector Head=FVector::ZeroVector;
    int32 Count=0;
    for(int32 I=0;I<1+Row.Num()-8 && I<5;++I){
        const FName Part=I==0?Key:FName(*Row[7+I]);
        const auto* C=Bank.Find(Part);
        if(!C)continue;
        const bool Saves=I>0 && Row[0].StartsWith(TEXT("Spot"));
        auto* Player=Models[(I==0 && GK) || Saves?5:I].Get();
        const FName Style=I==0?Look:FName(*FString::Printf(TEXT("look_%02d"),I*2+2));
        if(Offset==2-Hold && !Player->SetPerformanceProfile(Style)){
            UE_LOG(LogTemp,Error,TEXT("Unknown performance profile %s"),*Look.ToString());
            return;
        }
        if(Offset==2-Hold)Player->SetPresentationNumber(I==0?(GK?1:Shirt):4+I);
        const auto S=Bank.At(*C,T,Mirror);
        Player->SetActorLocationAndRotation(InWorld(S.Root),FRotator::ZeroRotator);
        Player->SetActorHiddenInGame(false);
        if(!Player->SamplePresentation(Part,T/60.f,Mirror,false)){
            UE_LOG(LogTemp,Error,TEXT("Performance review could not pose %s"),*Part.ToString());
            return;
        }
        const FVector Hip=Player->PresentationPoint(TEXT("pelvis"));
        if(Hip.ContainsNaN() || Hip.Z<1 || Hip.Z>232 || FVector::Dist2D(Hip,Player->GetActorLocation())>260.)
            UE_LOG(LogTemp,Error,TEXT("Performance review pose outside physical range %s %s"),*Part.ToString(),*Hip.ToString());
        if(I==0)Head=Player->PresentationPoint(TEXT("head"));
        Center+=Hip;
        if(Offset==0){
            FVector HL,TL,HR,TR;
            Player->BootEnds(0,HL,TL);Player->BootEnds(1,HR,TR);
            auto F=[&](FName N){return Player->PresentationPoint(N).ToCompactString();};
            UE_LOG(LogTemp,Display,TEXT("Pose34 %d %s %d hip %s head %s left %s right %s toes %.2f %.2f heels %.2f %.2f"),
                K,*Part.ToString(),T,*Hip.ToCompactString(),*F(TEXT("head")),*F(TEXT("foot_l")),*F(TEXT("foot_r")),TL.Z,TR.Z,HL.Z,HR.Z);
        }
        ++Count;
    }
    Center/=FMath::Max(1,Count);
    const FVector Ball=InWorld(Primary.ReviewBall);
    for(TActorIterator<AFootballBallActor> B(World);B;++B){
        B->SetActorHiddenInGame(!HasBall);
        if(HasBall)B->SetActorLocation(Ball);
    }
    if(HasBall)Center+=(Ball-Center).GetClampedToMaxSize2D(95.)*.17;
    Center.Z=FMath::Max(53.,Center.Z+9.);
    if(Distance<248. && !HasBall && Count==1)Center=Head+FVector(2.,0.,5.);
    if(Distance<248. && HasBall && Count==1)Center=Ball+FVector(0.,0.,10.);
    const FVector Eye=Center+FVector(FMath::Cos(Angle)*Distance,FMath::Sin(Angle)*Distance,Level-Center.Z);
    Lens->SetActorLocationAndRotation(Eye,(Center-Eye).Rotation());
    if(Offset==0){
        const FString Name=FString::Printf(TEXT("Perf34_%03d_%s_%03d"),K,*Row[0],T);
        if(FParse::Param(FCommandLine::Get(),TEXT("PlayerMeasureOnly"))){UE_LOG(LogTemp,Display,TEXT("PlayerMeasure %s"),*Name);}
        else{FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/(Name+TEXT(".png")),false,false);}
    }
}
#endif

#if WITH_EDITOR
#include "FootballMatchManager.h"
#include "FiveStarMatchShots.inl"

// Optional sideline observer. No input, time scaling, actor transforms, clip overrides
// or event injection. Record real competition separately from rehearsal and performance runs.
void ReviewLiveAthletes(AFootballMatchManager* Manager,APlayerController* PC,int32 Frame,int32 Weather)
{
    if(!Manager || !PC)return;
    if(FParse::Param(FCommandLine::Get(),TEXT("YFStarObserver"))){
        ObserveFiveStarMatch(Manager,PC,Frame);
        return;
    }
    const auto& W=Manager->GetSimWorld();
    static TWeakObjectPtr<ACameraActor> Lens;
    static TWeakObjectPtr<AActor> ReturnView;
    static TSet<FString> Seen;
    static int32 Previous=-1,LastShot=-100;
    static int32 CameraIndex=0;
    static unsigned LastRelease[22]{};
    if(!Frame){
        Previous=-1;Seen.Reset();LastShot=-100;
        FMemory::Memzero(LastRelease);
        ReturnView=PC->GetViewTarget();
        Lens=Manager->GetWorld()->SpawnActor<ACameraActor>();
        Lens->GetCameraComponent()->SetFieldOfView(50.f);
        // This observer alone disables shutter blur. A separate match without the
        // capture flag measures the broadcast camera with its original settings.
        auto& PP=Lens->GetCameraComponent()->PostProcessSettings;
        PP.bOverride_MotionBlurAmount=true;
        PP.MotionBlurAmount=0.f;
    }
    if(!Lens.IsValid())return;
#if CSV_PROFILER
    // Added time is intentionally unbounded in gameplay. Stop only the
    // requested review capture, letting the 24-frame turf shot land first.
    if(W.Phase==YSim::EMatchPhase::FullTime && FParse::Param(FCommandLine::Get(),TEXT("EndAtWhistle34"))){
        FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Frames=48](float) mutable {
            if(--Frames>0)return true;
            if(FCsvProfiler::IsCapturing())FCsvProfiler::Get()->EndCapture();
            return false;
        }));
    }
#endif
    if(W.Phase==YSim::EMatchPhase::FullTime || Frame<63){
        // A touch during the opening camera move is not a new hit at frame 63.
        for(const auto& A:W.Players)if(A.Index>=0 && A.Index<22)LastRelease[A.Index]=A.AccuracySerial;
        if(ReturnView.IsValid())PC->SetViewTarget(ReturnView.Get());
        return;
    }
    int Target=-1,Best=0;
    FString Event;
    for(const auto& A:W.Players){
        if(A.bSentOff || A.Index<0 || A.Index>=22)continue;
        const int I=A.Index;
        // Air contacts are recorded at the visible apex, not on the preceding
        // solver award. The next shot must refer to the correct actor and ID.
        const bool Hit=A.AccuracySerial!=LastRelease[I] &&
            YSim::StrikePose(A.LastAccuracy.Style).Family!=YSim::EStrikeFamily::Heading;
        LastRelease[I]=A.AccuracySerial;
        int Rank=0;
        FString Label;
        if(const auto* Actor=Manager->AthleteAt(I); Actor && Actor->AerialImpact()){
            Rank=35;Label=TEXT("Apex");
        }else if(Actor && Actor->KeeperImpact()){
            Rank=32;Label=TEXT("Save");
        }else if(Actor && Actor->CornerImpact()){
            Rank=22;Label=TEXT("Corner");
        }else if(Hit || (A.StrikeType && A.WindTicks>0)){
            Rank=Hit?20:A.WindTicks<5?9:7;
            Label=Hit?TEXT("Hit"):TEXT("Plant");
        }else if(Actor && Actor->ReceivingImpact()){
            Rank=18;Label=TEXT("Receive");
        }else if(A.SkillTimer>0){
            Rank=12;Label=TEXT("Skill");
        }else if(A.AnimState==YSim::EActionAnim::GKDiveLeft || A.AnimState==YSim::EActionAnim::GKDiveRight ||
                 A.ScoopTime>0 || A.HoldTime>0){
            Rank=11;Label=TEXT("Save");
        }else if(A.AirLeapTimer>0){
            Rank=10;Label=TEXT("Air");
        }else if(A.BraceTime>0 || A.StunTimer>0){
            Rank=9;Label=TEXT("Duel");
        }else if(W.Phase==YSim::EMatchPhase::GoalScored && W.Ball.LastTouchPlayerIdx==I){
            Rank=13;Label=TEXT("Goal");
        }else if(W.Ball.OwnerIdx==I){
            Rank=4;Label=TEXT("Carry");
        }else if(A.Vel.Len2D()>6.f && (W.Ball.Pos-A.Pos).Len2D()<9.f){
            Rank=2;Label=TEXT("Run");
        }
        if(Rank>0 && I==Previous)++Rank;
        if(Rank>Best){Best=Rank;Target=I;Event=Label;}
    }
    if(Target<0 && Previous>=0 && Frame-LastShot<13)Target=Previous;
    if(Target<0 || Target>=22){
        if(ReturnView.IsValid())PC->SetViewTarget(ReturnView.Get());
        Previous=-1;return;
    }
    auto* Subject=Manager->AthleteAt(Target);
    if(!Subject)return;
    const auto& A=W.Players[Target];
    const FVector At=Subject->GetActorLocation();
    FVector Aim=At+FVector(0,0,96.);
    FVector Ball(W.Ball.Pos.X*100.,W.Ball.Pos.Y*100.,W.Ball.Pos.Z*100.);
    Subject->PresentationBall(Ball);
    if(Event==TEXT("Apex"))Aim.Z+=47.;
    if(FVector::Dist2D(Aim,Ball)<410.)Aim+=.18*(Ball-Aim);
    const FVector Forward=Subject->GetActorForwardVector();
    const FVector Right=Subject->GetActorRightVector();
    const double Side=(A.Team==1?-1.:1.)*(Weather%2==1?-1.:1.);
    const float Radius=(Event==TEXT("Apex") || Event==TEXT("Air") || Event==TEXT("Duel") || Event==TEXT("Save"))?680.f:513.f;
    // Choose a clear sideline on cuts and reacquire it on impact. An opponent
    // can have crossed the sightline since the previous wind-up frame. Only
    // the optional observer uses this camera. Include the official and keep
    // all athletes, the goal and the ball in their original positions.
    const bool Impact=Event==TEXT("Apex") || Event==TEXT("Hit") || Event==TEXT("Receive");
    static constexpr double Angle[]={59.,-59.,29.,-29.,81.,-81.,105.,-105.,13.,-13.,67.,-67.};
    auto Vantage=[&](int32 View){
        const double Theta=FMath::DegreesToRadians(Angle[View])*Side;
        return Aim+(Forward*FMath::Cos(Theta)+Right*FMath::Sin(Theta))*Radius
                   +FVector(0.,0.,View>=10?292.:81.);
    };
    bool Cut=Target!=Previous;
    if(Cut || Impact || Event==TEXT("Save") || Event==TEXT("Duel")){
        struct FBlocker {FVector Waist;double Floor,Crown;};
        TArray<FBlocker,TInlineAllocator<24>> Obstacles;
        for(TActorIterator<AFootballPlayerActor> I(Manager->GetWorld());I;++I){
            if(*I==Subject || I->IsHidden() || FVector::DistSquared2D(I->GetActorLocation(),Aim)>920.*920.)continue;
            const FVector Other=I->PresentationPoint(TEXT("pelvis"));
            const FVector Neck=I->PresentationPoint(TEXT("neck_01"));
            Obstacles.Add(FBlocker{Other,FMath::Max(0.,Other.Z-106.),FMath::Max(Other.Z+28.,Neck.Z+38.)});
        }
        const FVector Hip=Subject->PresentationPoint(TEXT("pelvis"));
        const FVector Face=Subject->PresentationPoint(TEXT("neck_01"))+FVector(0.,0.,14.);
        const bool HasBall=FVector::DistSquared2D(Hip,Ball)<225.*225.;
        auto Obstructions=[&](int32 View){
            const FVector From=Vantage(View);
            auto Blocked=[&](const FVector& To,const FBlocker& Body){
                const FVector N=From-To;
                const FVector Off=Body.Waist-To;
                const double U=(Off.X*N.X+Off.Y*N.Y)/FMath::Max(1.,N.SizeSquared2D());
                if(U<=0. || U>1.09)return 0.;
                const FVector G=To+N*U;
                const double SideGap=FVector::Dist2D(G,Body.Waist);
                const double UpGap=G.Z-FMath::Clamp(G.Z,Body.Floor,Body.Crown);
                const double Clearance=FMath::Sqrt(SideGap*SideGap+UpGap*UpGap);
                return FMath::Max(0.,78.-Clearance)*(1.+1.12*U);
            };
            double Loss=View<2?0.:View>=10?13.:View>=6?6.:3.;
            if(!Cut && CameraIndex!=View)Loss+=17.;
            for(const auto& Item:Obstacles){
                Loss+=.70*Blocked(Hip,Item)+.92*Blocked(Face,Item);
                if(HasBall)Loss+=1.35*Blocked(Ball,Item);
            }
            return Loss;
        };
        int32 BestView=Cut?0:CameraIndex;
        double Least=Obstructions(BestView);
        for(int32 I=0;I<int32(UE_ARRAY_COUNT(Angle)) && Least>0.;++I){
            const double Loss=Obstructions(I);
            if(Loss<Least){BestView=I;Least=Loss;}
        }
        Cut|=BestView!=CameraIndex;
        CameraIndex=BestView;
    }
    const FVector Eye=Vantage(CameraIndex);
    Lens->SetActorLocationAndRotation(Eye,(Aim-Eye).Rotation());
    PC->SetViewTarget(Lens.Get());
    if(Cut && PC->PlayerCameraManager)PC->PlayerCameraManager->SetGameCameraCutThisFrame();
    const bool Stable=Previous==Target;
    Previous=Target;
    // Reserve shots throughout both halves; a flurry in the first minutes must
    // not exhaust the observer before the first goal, recovery or change of weather.
    const bool Glove=Event==TEXT("Save") && Subject->KeeperImpact();
    const bool Unusual=Glove || (Event==TEXT("Hit") && YSim::StrikePose(A.LastAccuracy.Style).Difficulty>.1f);
    const bool Priority=Unusual || Event==TEXT("Apex") || Event==TEXT("Goal") || Event==TEXT("Save") ||
        (Event==TEXT("Hit") && A.StrikeType==3);
    const int32 Budget=Unusual?62:FMath::Min(55,10+FMath::FloorToInt(W.MatchMinutes*.455f)+
        (Priority?8:Event==TEXT("Receive")?4:0));
    if(Event.IsEmpty() || Seen.Num()>=Budget || (!Stable && Best<15) || (Frame-LastShot<2 && !Unusual) ||
       Frame%825==325 || Frame==160 || FScreenshotRequest::IsScreenshotRequested())return;
    FString Mark=(Glove?FString(TEXT("Glove")):Event)+TEXT("_")+Subject->CurrentPresentation().ToString()+FString::Printf(TEXT("_W%d"),Weather);
    if(Seen.Contains(Mark))return;
    Seen.Add(Mark);
    LastShot=Frame;
    FString Id=FString::Printf(TEXT("Track34_%04d_P%02d_%s"),Frame,Target,*Mark);
    if(Event==TEXT("Hit") || (Event==TEXT("Apex") &&
        YSim::StrikePose(A.LastAccuracy.Style).Family==YSim::EStrikeFamily::Heading)){
        UE_LOG(LogTemp,Display,TEXT("StrikePhotoID39 %s actor=%d id=%u style=%s"),
               *Id,Target,A.AccuracySerial,UTF8_TO_TCHAR(YSim::StrikePose(A.LastAccuracy.Style).Name));
    }
    UE_LOG(LogTemp,Display,TEXT("ActionCapture %s minute=%.3f at=%s ball=%s"),*Id,W.MatchMinutes,*At.ToCompactString(),*Ball.ToCompactString());
    // The review lens may have cut after the normal camera tick. Refresh the
    // view for the current frame only, without advancing the world or athlete.
    if(PC->PlayerCameraManager)PC->PlayerCameraManager->UpdateCamera(0.f);
    FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/(Id+TEXT(".png")),false,false);
}
#endif
