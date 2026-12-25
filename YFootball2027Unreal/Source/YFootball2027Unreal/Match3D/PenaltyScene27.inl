// Private implementation of the optional -Shootout presentation in FootballGameMode.
#include "SimCore/Shootout27.h"
#include "FootballPlayerActor.h"
#include "FootballBallActor.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Widgets/SLeafWidget.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Engine/Engine.h"
#include "UnrealClient.h"

namespace PenaltyScene27 {
using namespace Shootout27;
class SScore final : public SLeafWidget {
public:
    SLATE_BEGIN_ARGS(SScore){} SLATE_END_ARGS()
    void Construct(const FArguments&){}
    Series Score;
    TArray<bool> Marks[2];
    FString Caption;
    FVector2D ComputeDesiredSize(float) const override {return FVector2D(320,130);}
    int32 OnPaint(const FPaintArgs&,const FGeometry& G,const FSlateRect&,FSlateWindowElementList& Out,
        int32 Layer,const FWidgetStyle&,bool) const override {
        const float Scale=FMath::Min(1.f,float(G.GetLocalSize().X/1000));
        auto Geo=[&](float X,float Y,float W,float H){
            return G.ToPaintGeometry(FVector2f(W,H),FSlateLayoutTransform(Scale,FVector2f(X*Scale,Y*Scale)));};
        auto Box=[&](float X,float Y,float W,float H,FLinearColor C){
            FSlateDrawElement::MakeBox(Out,Layer,Geo(X,Y,W,H),FCoreStyle::Get().GetBrush("WhiteBrush"),ESlateDrawEffect::None,C);};
        auto Label=[&](float X,float Y,FString Text,int Size){
            FSlateDrawElement::MakeText(Out,Layer+1,Geo(X,Y,300,32),Text,FCoreStyle::GetDefaultFontStyle("Bold",Size),ESlateDrawEffect::None,FLinearColor::White);};
        const int Used=FMath::Max(Score.Kicks[0],Score.Kicks[1]);
        const int Start=FMath::Max(0,Used-5+(Score.Winner<0 && Score.Kicks[0]==Score.Kicks[1] ? 1:0));
        for(int I=0;I<2;++I){
            float Y=32+I*37;
            Box(32,Y,244,35,{.009,.015,.052,.95});
            Box(32,Y,5,35,I?FLinearColor(.03,.3,1):FLinearColor(.9,.02,.04));
            Label(47,Y+5,I?TEXT("AWAY"):TEXT("HOME"),14);
            for(int J=0;J<5;++J){
                int K=Start+J;
                FLinearColor C(.18,.22,.32);
                if(Marks[I].IsValidIndex(K)) C=Marks[I][K]?FLinearColor(.02,.83,.35):FLinearColor(1,.07,.05);
                Box(120+J*23,Y+9,17,17,C);
                if(Score.Winner<0 && I==Score.Team() && K==Score.Kicks[I]) Box(120+J*23,Y+29,17,2,FLinearColor::White);
            }
            Label(243,Y+4,FString::FromInt(Score.Goals[I]),16);
        }
        Box(32,106,244,27,{.01,.02,.045,.9});
        Label(44,109,Caption,12);
        return Layer+1;
    }
};

struct FScene {
    TSharedPtr<SScore> Board;
    ACameraActor* Camera=nullptr;
    AFootballBallActor* Ball=nullptr;
    AFootballPlayerActor* People[24]{};
    FRandomStream Random;
    Kick Shot{};
    YSim::FGoalFlight Finish;
    int Direction=1, Frame=0, Side=0, Shooter=0, Attempt=0;
    // A player's strike serial remains monotonic even while back in the centre circle.
    uint32 Strikes[22]{};
    double Clock=0;
    bool Review=false;
    void Next(){
        Frame=0;
        Finish.Net.Reset();
        Ball->RestNet();
        Side=Board->Score.Team();
        Shooter=Side*11+Board->Score.Slot();
        const int Style=Attempt==0?1:(Attempt+1)%3;
        const float Aim=Random.FRandRange(-3.92f,3.92f);
        const float Reach=Random.RandRange(-1,1)*2.08f;
        Shot={Aim,Random.FRandRange(.28f,2.46f),Reach,Style,Attempt%4==2};
        ++Attempt;
        UE_LOG(LogTemp,Display,TEXT("Penalty27 attempt=%d style=%d left=%d aim=%.2f reach=%.2f"),Attempt,Style,Shot.Left,Shot.Aim,Shot.Reach);
        Board->Caption=FString::Printf(TEXT("%s   /   %02d"),Attempt>10?TEXT("SUDDEN DEATH"):TEXT("PENALTIES"),(Attempt+1)/2);
    }
    void Start(AFootballPlayerController* PC){
        UWorld* W=PC->GetWorld();
        Review=FParse::Param(FCommandLine::Get(),TEXT("ShootoutReview"));
        int32 Seed=Review?27:FMath::Rand();
        FParse::Value(FCommandLine::Get(),TEXT("ShootoutSeed="),Seed);
        Random.Initialize(Seed);
        Board=SNew(SScore);
        GEngine->GameViewport->AddViewportWidgetContent(Board.ToSharedRef(),20);
        Direction=Random.RandRange(0,1)?1:-1;
        const int Toss=Random.RandRange(0,1);
        Board->Score.First=Toss; // winning side elects to go first
        UE_LOG(LogTemp,Display,TEXT("Penalty27 seed=%d end=%d first=%d"),Seed,Direction,Toss);
        Ball=W->SpawnActor<AFootballBallActor>();
        Camera=W->SpawnActor<ACameraActor>();
        PC->SetViewTarget(Camera);
        PC->bShowMouseCursor=false;
        for(int I=0;I<24;I++){
            auto* A=People[I]=W->SpawnActor<AFootballPlayerActor>();
            FLinearColor Colour=I>=22?FLinearColor(.04,.9,.29):I<11?FLinearColor(.74,.008,.018):FLinearColor(.018,.13,.76);
            A->ConfigureAppearance(I/11,I<22 && I%11==0,1.77f+.016f*(I%7),76,Colour,FLinearColor::White);
        }
        Next();
        Pose();
    }
    FVector World(float X,float Y,float Z) const {return FVector(X*Direction,Y*Direction,Z)*100.;}
    void View(FVector Eye,FVector Aim,float Fov){
        Camera->SetActorLocationAndRotation(Eye,(Aim-Eye).Rotation());
        Camera->GetCameraComponent()->SetFieldOfView(Fov);
    }
    void Pose(){
        const auto ResultNow=Shot.Outcome();
        const auto B=Shot.Ball(Frame);
        const auto Prior=Shot.Ball(Frame-1);
        const auto Run=Shot.Run(Frame), Prev=Shot.Run(Frame-1);
        const bool Ritual=Frame<57 && Attempt%4==1;
        const float Lift=FMath::SmoothStep(0.f,29.f,float(Frame))-FMath::SmoothStep(40.f,57.f,float(Frame));
        YSim::FSimBall BallState{};
        BallState.Pos={Direction*B.X,Direction*B.Y,B.Z};
        BallState.Vel={Direction*(B.X-Prior.X)*60,Direction*(B.Y-Prior.Y)*60,(B.Z-Prior.Z)*60};
        if(Frame>Kick::Impact) BallState.Spin={0,Direction*18.f,4.f};
        if(ResultNow==Result::Goal && Frame>=Kick::Line)
        {
            if(!Finish.Net.End) Finish.Start(BallState,Direction);
            Finish.AdvanceTo((Frame-Kick::Line)/60.f);
            BallState=Finish.Ball;
        }
        Ball->SyncFromSim(BallState,1.f/60,&Finish.Net);
        const int Since=Frame-Kick::Impact;
        for(int I=0;I<24;I++){
            // The full group is visible during centre shots and reverse reactions.
            // Hold distant waiting poses while the camera looks downfield.
            if(Frame>=60 && Frame<240 && I<22 && I!=Shooter && I%11!=0 && Frame%6!=0) continue;
            const int Team=I/11, Slot=I%11;
            YSim::FSimPlayer P{};
            P.Index=I; P.Team=Team; P.Slot=Slot; P.Profile.bIsGK=Slot==0 && I<22;
            float X=1.4f*FMath::Cos(Slot*.43f),Y=(Team?1.f:-1.f)*(.85f+.72f*(Slot-1)),Yaw=0;
            if(I==Shooter){
                X=Run.X; Y=Run.Y;
                P.Vel={(X-Prev.X)*60*Direction,(Y-Prev.Y)*60*Direction,0};
                P.Profile.LeftFoot=Shot.Left;
                if(Ritual) P.HoldTime=Lift;
                Yaw=FMath::Atan2(-Y,41.5f-X);
                if(Since>=-20) Yaw=0;
                if(Since>=-20 && Since<19){
                    P.StrikeType=3; P.WindLength=20; P.WindTicks=FMath::Max(0,-Since);
                    P.AnimState=YSim::EActionAnim::KickShoot; P.AnimTimer=.31f-Since/60.f;
                    P.ContactBall={Direction*41.5f,0,.11f};
                }
                if(Since==0) ++Strikes[I];
            } else if(I>=22){
                X=I==22?43.5f:52.5f; Y=I==22?-8.4f:9.16f;
                Yaw=I==22?1.32f:-1.68f;
            } else if(Slot==0 && Team==Side){
                X=52.5f; Y=-20.25f; Yaw=1.86f;
            } else if(Slot==0){
                X=52.54f; Y=0; Yaw=PI;
                const auto Hit=Shot.Ball(Kick::Contact);
                const float Target=ResultNow==Result::Saved?Hit.Y:Shot.Reach;
                if(Since>0 && Shot.Reach!=0){
                    const float U=FMath::SmoothStep(0.f,25.f,float(Since));
                    X-=.42f*U;
                    Y=FMath::Sign(Target)*FMath::Max(0.f,FMath::Abs(Target)-1.18f)*U;
                    if(Since<=44){
                        P.AnimState=Target>0?YSim::EActionAnim::GKDiveLeft:YSim::EActionAnim::GKDiveRight;
                        P.DiveLead=25.f/60; P.AnimTimer=.32f+(25-Since)/60.f;
                        P.DiveTarget={Hit.X*Direction,Target*Direction,Hit.Z}; P.LowSave=Hit.Z<1.05f;
                    }
                } else if(Shot.Reach==0 && Since>=16 && Since<=33){
                    P.SettleTime=(34-Since)/120.f;
                }
            }
            if(I<22) P.StrikeSerial=Strikes[I];
            P.Pos={Direction*X,Direction*Y,0};
            P.FacingYawRad=Yaw+(Direction<0?PI:0.f);
            auto* A=People[I];
            A->LiveBall=Ball->GetActorLocation();
            const bool Regret=I==Shooter && Since>49 && ResultNow!=Result::Goal;
            if(Ritual && I==Shooter) A->Tags.AddUnique(TEXT("PenaltyRitual"));
            else A->Tags.Remove(TEXT("PenaltyRitual"));
            if(Regret) A->Tags.AddUnique(TEXT("PenaltyRegret"));
            else A->Tags.Remove(TEXT("PenaltyRegret"));
            const bool Waiting=Frame>=60 && Frame<240 && I<22 && I!=Shooter && Slot!=0;
            A->SyncFromSim(P,false,Slot==0 && Team!=Side && P.SettleTime>0,Waiting?.1f:1.f/60);
            if(Ritual && I==Shooter) Ball->SetActorLocation(A->LiveBall);
        }
        if(Ritual){
            const float Heading=FMath::Atan2(-Run.Y,41.5f-Run.X);
            const float Angle=Heading+(Review?(Attempt==1?0.f:1.5f):.85f);
            View(World(Run.X+3.1f*FMath::Cos(Angle),Run.Y+3.1f*FMath::Sin(Angle),1.51f),
                 World(Run.X+.1f,Run.Y,1.39f),35);
        }
        else if(Frame<57) View(World(12,-3,3.15),World(0,0,1.08),75);
        else if(Frame>243) View(World(45.5f,1.7f,1.42f),World(Run.X,Run.Y,1.16f),36);
        else View(World(30.45f,0,2.04f),World(52.5f,0,.03f),48);
        if(Frame==Kick::Line+1){
            auto& S=Board->Score;
            S.Record(ResultNow);
            Board->Marks[Side].Add(ResultNow==Result::Goal);
            Board->Caption=ResultNow==Result::Goal?TEXT("GOAL"):ResultNow==Result::Saved?TEXT("SAVED"):TEXT("MISSED");
            if(S.Winner>=0) Board->Caption=S.Winner?TEXT("AWAY WIN"):TEXT("HOME WIN");
            UE_LOG(LogTemp,Display,TEXT("Penalty27 kick=%d side=%d slot=%d outcome=%d score=%d-%d winner=%d"),Attempt,Side,Shooter%11,int(ResultNow),S.Goals[0],S.Goals[1],S.Winner);
        }
        Board->Invalidate(EInvalidateWidgetReason::Paint);
        if(Review && ((Ritual && (Frame==8 || Frame==24 || Frame==34 || Frame==50)) || (Attempt==1 && (Frame==32 || Frame==58 || Frame==145 || Frame==180 || Frame==206 || Frame==260)) || (Attempt==2 && Frame==36) || (Attempt<=6 && (Frame==154 || Frame==204 || Frame==270)) || (Frame==282 && Board->Score.Winner>=0)))
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/FString::Printf(TEXT("Penalty27_%d_%d.png"),Attempt,Frame),true,false);
    }
    void Tick(AFootballPlayerController* PC,float Dt){
        if(Review && Frame%30==0) UE_LOG(LogTemp,Display,TEXT("Penalty27 FrameMs %.3f"),Dt*1000.);
        if(PC->GetViewTarget()!=Camera) PC->SetViewTarget(Camera);
        if(Frame==Kick::End-1 && Board->Score.Winner>=0 && !Review){
            if(PC->WasInputKeyJustPressed(EKeys::SpaceBar)){
                Board->Score=Series{};
                for(auto& History:Board->Marks) History.Reset();
                Board->Score.First=Random.RandRange(0,1);
                Direction=Random.RandRange(0,1)?1:-1;
                Attempt=0;
                Next();
            } else return;
        }
        Clock+=Review?2.:FMath::Min(Dt,.1f)*60.;
        while(Clock>=1.){
            Clock-=1.;
            if(++Frame>=Kick::End){
                if(Board->Score.Winner>=0){
                    if(Review) FPlatformMisc::RequestExit(false);
                    Clock=0;
                    Frame=Kick::End-1;
                    return;
                }
                Next();
            }
            Pose();
        }
    }
};
static TMap<AFootballPlayerController*,FScene> Scenes;
}
