// Editor and uncooked -game inspection only. No writes to save games or match results.
// A tab separated review plan contains camera poses, local lighting and cue names.
// All camera bindings are scoped to the optional viewer or a local audit.
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Misc/FileHelper.h"
#include "UnrealClient.h"
#include "InputCoreTypes.h"
#include "InputKeyEventArgs.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"

void ARioMatchday::InitReview()
{
    bExplore=FParse::Param(FCommandLine::Get(),TEXT("RioExplore"));
    bReel=FParse::Value(FCommandLine::Get(),TEXT("RioReel="),ReelName);
    if(!bExplore && !bReel)return;
    if(bExplore && GetWorld()->GetAuthGameMode() && GetWorld()->GetAuthGameMode()->GetClass()->GetName()==TEXT("FootballGameMode"))
    {
        bExplore=false;if(!bReel)return;
    }
    if(bReel)
    {
        const FString File=FPaths::ConvertRelativePathToFull(ReelName);
        InspectPath=FPaths::GetPath(File);
        TArray<FString> Rows;
        if(!FFileHelper::LoadFileToStringArray(Rows,*File))
        { UE_LOG(LogTemp,Error,TEXT("RIO REEL not found %s"),*File); bReel=false;return; }
        for(FString& Row:Rows)
        {
            if(Row.StartsWith(TEXT("#")) || Row.IsEmpty())continue;
            TArray<FString> F;
            Row.ParseIntoArray(F,TEXT("\t"),false);
            if(F.Num()!=13 || FPaths::GetCleanFilename(F[1])!=F[1]){bReel=false;break;}
            auto& P=Schedule.AddDefaulted_GetRef();
            auto N=[&](int32 I){return FCString::Atod(*F[I]);};
            P.At=int32(N(0));P.File=F[1];P.Command=F[2];P.Day=int32(N(3));P.Mode=int32(N(4));P.Blend=N(5);
            P.Eye=FVector(N(6),N(7),N(8));P.Target=FVector(N(9),N(10),N(11));P.Fov=N(12);
        }
        if(!bReel || Schedule.IsEmpty()) { UE_LOG(LogTemp,Error,TEXT("RIO REEL invalid input"));bReel=false; return; }
        UE_LOG(LogTemp,Display,TEXT("RIO REEL frames=%d records=%d"),Schedule.Last().At,Schedule.Num());
    }
    if(auto* Cam=GetWorld()->SpawnActor<ACameraActor>())
    {
        Inspect=Cam;
        auto* Lens=Cam->GetCameraComponent();
        Lens->bConstrainAspectRatio=false;
        Lens->SetFieldOfView(53);
        Cam->SetActorLocationAndRotation(FVector(-29800,41400,12300),FRotator(-6.37,-54.27,0));
    }
    if(bExplore)
    {
        for(TActorIterator<ARioMetro> It(GetWorld());It;++It)
            if(It->GetLevel()==GetLevel()){TourTrain=*It;AddTickPrerequisiteActor(*It);break;}
        SetFeaturedFixture(true);
        SetConditions(ERioPeriod::Dusk,ERioWeather::Clear,0);
    }
}

void ARioMatchday::Review(float Dt)
{
    auto* PC=GetWorld()->GetFirstPlayerController();
    auto* Cam=Inspect.Get();
    if(!PC || !Cam)return;
    if(PC->GetViewTarget()!=Cam) PC->SetViewTarget(Cam);
    if(APawn* Pawn=PC->GetPawn())Pawn->SetActorHiddenInGame(true);
    ++InspectFrame;
    if(bExplore)
    {
        // Use the pre-authored review views only as starting points. Navigation is free thereafter.
        const FKey Times[]={EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five};
        for(int I=0;I<5;++I)if(PC->WasInputKeyJustPressed(Times[I]))SetConditions(ERioPeriod(I),Weather,1.9f);
        if(PC->WasInputKeyJustPressed(EKeys::T))SetConditions(Period,ERioWeather((int32(Weather)+1)%6),1.4f);
        if(PC->WasInputKeyJustPressed(EKeys::O))Celebrate(ERioCelebration::Opening);
        if(PC->WasInputKeyJustPressed(EKeys::G))SetScore(ScoreA+1,ScoreB,true);
        if(PC->WasInputKeyJustPressed(EKeys::C))Celebrate(ERioCelebration::Trophy);
        if(PC->WasInputKeyJustPressed(EKeys::X))StopCelebration();
        if(PC->WasInputKeyJustPressed(EKeys::R))SetScore(0,0,false);
        const bool Summit=PC->WasInputKeyJustPressed(EKeys::V);
        const bool Station=PC->WasInputKeyJustPressed(EKeys::M);
        const bool Touchline=PC->WasInputKeyJustPressed(EKeys::B);
        const TCHAR* Jump=Summit?TEXT("Tele"):Station?TEXT("Plataforma"):Touchline?TEXT("Bowl"):
            PC->WasInputKeyJustPressed(EKeys::F)?TEXT("RostoPedra"):
            PC->WasInputKeyJustPressed(EKeys::H)?TEXT("Cantina"):
            PC->WasInputKeyJustPressed(EKeys::J)?TEXT("BalcaoRua"):
            PC->WasInputKeyJustPressed(EKeys::K)?TEXT("Cobertas"):
            PC->WasInputKeyJustPressed(EKeys::N)?TEXT("Fila"):nullptr;
        if(PC->WasInputKeyJustPressed(EKeys::Tab) || InspectFrame==1 || Jump)
        {
            bInSaloon=false;
            static const TCHAR* Views[]={TEXT("Noite"),TEXT("Festa"),TEXT("GolAlto"),TEXT("Arquibancada"),TEXT("Bowl"),TEXT("Geral"),
                TEXT("Fila"),TEXT("Placar"),TEXT("Anel"),TEXT("Entrada"),TEXT("Ponte"),TEXT("Mercado"),TEXT("BalcaoRua"),TEXT("Giz"),
                TEXT("VarandaRua"),TEXT("Faixa"),TEXT("Rua"),TEXT("Passarela"),TEXT("Viaduto"),TEXT("Plataforma"),TEXT("Embarque"),
                TEXT("LinhaDois"),TEXT("Cabine"),TEXT("Bilhete"),TEXT("Jardim"),TEXT("Tele"),TEXT("Corcovado"),TEXT("Cume"),TEXT("Granito"),TEXT("Chapel"),TEXT("Face"),
                TEXT("RostoPedra"),TEXT("MaoPedra"),TEXT("MantoPedra"),TEXT("Mata"),TEXT("Escarpa"),TEXT("Cobertas"),TEXT("BairroNorte"),
                TEXT("Cantina"),TEXT("AlaLeste"),TEXT("AlaOeste"),TEXT("GaleriaSul"),TEXT("Acesso"),TEXT("BancoDentro")};
            constexpr int32 NumViews=UE_ARRAY_COUNT(Views);
            const int32 Step=InspectFrame>1 && PC->IsInputKeyDown(EKeys::LeftShift)?-1:1;
            if(Jump)
            {
                for(int32 I=0;I<NumViews;++I)if(FCString::Strcmp(Views[I],Jump)==0){ ExploreIndex=I-Step;break; }
            }
            bool Found=false;
            for(int32 Attempt=0;Attempt<NumViews && !Found;++Attempt)
            {
                ExploreIndex=(ExploreIndex+NumViews+Step)%NumViews;
                const FName Label(*FString::Printf(TEXT("View_%s"),Views[ExploreIndex]));
                for(TActorIterator<ACameraActor> I(GetWorld());I;++I)if(I->ActorHasTag(Label))
                {
                    Cam->SetActorTransform(I->GetActorTransform());
                    Cam->GetCameraComponent()->SetFieldOfView(I->GetCameraComponent()->FieldOfView);
                    if(PC->PlayerCameraManager) PC->PlayerCameraManager->SetGameCameraCutThisFrame();
                    UE_LOG(LogTemp,Display,TEXT("RIO EXPLORE view=%s frame=%d"),Views[ExploreIndex],InspectFrame);
                    Found=true;
                    break;
                }
            }
        }
        // Follow the actual middle carriage while retaining local head and body movement.
        const bool Board=PC->WasInputKeyJustPressed(EKeys::L);
        if((Board || bInSaloon) && TourTrain.IsValid())
        {
            FTransform Now;
            if(TourTrain->GetSaloonPose(Now))
            {
                if(Board)
                {
                    bInSaloon=!bInSaloon;
                    if(bInSaloon)
                    {
                        Cam->SetActorTransform(FTransform(FRotator(-3.,-2.,0.),FVector(-503.,0.,246.))*Now);
                        Cam->GetCameraComponent()->SetFieldOfView(84.f);
                        if(PC->PlayerCameraManager)PC->PlayerCameraManager->SetGameCameraCutThisFrame();
                    }
                }
                else Cam->SetActorTransform(Cam->GetActorTransform().GetRelativeTransform(LastCarriage)*Now);
                LastCarriage=Now;
            }
        }
        const float Speed=bInSaloon?107.f:PC->IsInputKeyDown(EKeys::LeftShift)?7400.f:PC->IsInputKeyDown(EKeys::LeftControl)?160.f:960.f;
        auto Axis=[PC](FKey A,FKey B){ return float(PC->IsInputKeyDown(A))-float(PC->IsInputKeyDown(B));};
        FRotator R=Cam->GetActorRotation();
        auto* Lens=Cam->GetCameraComponent();
        const float Zoom=FMath::Clamp(Lens->FieldOfView+Axis(EKeys::Hyphen,EKeys::Equals)*Dt*50,2.f,116.f);
        Lens->SetFieldOfView(Zoom);
        const float Rate=FMath::Min(Dt,.1f)*Zoom*.83f;
        R.Yaw+=Axis(EKeys::Right,EKeys::Left)*Rate;
        R.Pitch=FMath::Clamp(R.Pitch+Axis(EKeys::Up,EKeys::Down)*Rate,-89.,89.);
        const FVector Vel=R.Vector()*Axis(EKeys::W,EKeys::S)+FRotationMatrix(R).GetUnitAxis(EAxis::Y)*Axis(EKeys::D,EKeys::A)
                         +FVector::UpVector*Axis(EKeys::E,EKeys::Q);
        Cam->SetActorLocationAndRotation(Cam->GetActorLocation()+Vel.GetClampedToMaxSize(1.)*Speed*FMath::Min(Dt,.1f),R);
    }
    // Real-time audits can finish at the whistle without imposing a gameplay timeout.
#if CSV_PROFILER
    if(bReel && Match.IsValid() && InspectHold>=0 && FParse::Param(FCommandLine::Get(),TEXT("RioWhistle")))
    {
        const auto& W=Match->GetSimWorld();
        if((bLive && W.Phase==YSim::EMatchPhase::FullTime && W.MatchMinutes>=89.9f) || InspectHold>0)
        {
            if(++InspectHold==1)
                UE_LOG(LogTemp,Display,TEXT("RIO FULLTIME frame=%d min=%.3f score=%d-%d"),InspectFrame,W.MatchMinutes,W.HomeGoals,W.AwayGoals);
            if(InspectHold>=60)
            {
                InspectHold=-1;
                if(FCsvProfiler::IsCapturing())FCsvProfiler::Get()->EndCapture();
            }
        }
    }
#endif
    if(!bReel || !Schedule.IsValidIndex(InspectIndex))return;
    const auto& P=Schedule[InspectIndex];
    if(InspectFrame<P.At)return;
    ++InspectIndex;
    const auto Cmd=P.Command;
    // Optional local editor audit through PlayerInput. Do not send input to the OS or another game.
    if(bExplore && (Cmd.StartsWith(TEXT("press_")) || Cmd.StartsWith(TEXT("lift_"))))
    {
        static const FKey Controls[]={EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five,EKeys::T,
            EKeys::O,EKeys::G,EKeys::C,EKeys::X,EKeys::R,EKeys::Tab,EKeys::W,EKeys::A,EKeys::S,EKeys::D,
            EKeys::Q,EKeys::E,EKeys::LeftShift,EKeys::LeftControl,EKeys::Right,EKeys::Left,EKeys::Up,EKeys::Down,EKeys::Equals,EKeys::Hyphen,
            EKeys::B,EKeys::V,EKeys::M};
        const bool Down=Cmd.StartsWith(TEXT("press_"));
        const FString Name=Cmd.Mid(Down?6:5);
        for(const FKey& Key:Controls)if(Key.ToString()==Name)
        {
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key,Down?IE_Pressed:IE_Released,Down?1.f:0.f));
            break;
        }
    }
    if(P.Day>=0 && P.Mode>=0)SetConditions(ERioPeriod(P.Day),ERioWeather(P.Mode),P.Blend);
    if(Cmd==TEXT("opener"))Celebrate(ERioCelebration::Opening);
    if(Cmd==TEXT("goal")){SetFeaturedFixture(true);SetScore(ScoreA+1,ScoreB,true);}
    if(Cmd==TEXT("again"))SetScore(ScoreA,ScoreB,true);
    if(Cmd==TEXT("cup") || Cmd==TEXT("duplicate"))
    {
        const bool Played=PresentTrophy(TEXT("RioFinal"));
        UE_LOG(LogTemp,Display,TEXT("RIO TROPHY request=%s accepted=%d"),*Cmd,Played);
    }
    if(Cmd==TEXT("mute")){ bFireworksEnabled=false;StopCelebration(); }
    if(Cmd==TEXT("off")){StopCelebration(); SetScore(0,0,false);SetFeaturedFixture(false);}
    if(Cmd==TEXT("ordinary")){SetFeaturedFixture(false);SetScore(1,0,true);}
    if(Cmd==TEXT("match") && Match.IsValid())
    {
        SetFeaturedFixture(true);
        Match->StartLiveMatch(false);
    }
    if(P.Fov>0.)
    {
        bool Cut=FVector::Distance(Cam->GetActorLocation(),P.Eye)>700.;
        Cam->SetActorLocationAndRotation(P.Eye,(P.Target-P.Eye).Rotation());
        Cam->GetCameraComponent()->SetFieldOfView(P.Fov);
        if(Cut && PC->PlayerCameraManager)PC->PlayerCameraManager->SetGameCameraCutThisFrame();
    }
    if(P.File!=TEXT("-"))
    {
        if(bExplore)
        {
            const auto Where=Cam->GetActorLocation();
            UE_LOG(LogTemp,Display,TEXT("RIO TOUR shot=%s x=%.1f y=%.1f z=%.1f yaw=%.2f lens=%.2f"),*P.File,Where.X,Where.Y,Where.Z,Cam->GetActorRotation().Yaw,Cam->GetCameraComponent()->FieldOfView);
        }
        if(FScreenshotRequest::IsScreenshotRequested())
            {UE_LOG(LogTemp,Error,TEXT("RIO missed frame %d"),InspectFrame);}
        else FScreenshotRequest::RequestScreenshot(InspectPath/(P.File+TEXT(".png")),false,false);
    }
    const float LiveTime=Match.IsValid()?Match->GetSimWorld().MatchMinutes:0.f;
    UE_LOG(LogTemp,Display,TEXT("RIO SHOT %d %s %s look=%d/%d live=%d clock=%.3f goals=%d/%d time=%.4f active=%d dt=%.5f"),
        InspectFrame,*P.File,*Cmd,int32(Period),int32(Weather),bLive,LiveTime,ScoreA,ScoreB,
        Display->GetShowTime(),Display->IsPlaying(),Dt);
}
