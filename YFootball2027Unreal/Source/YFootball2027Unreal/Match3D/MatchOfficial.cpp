#include "FootballMatchManager.h"
#include "FootballPlayerActor.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Sound/SoundWaveProcedural.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"

namespace
{
    // Two pea-whistle partials with breath attack and a short pitch fall.
    void PlayMatchWhistle(UWorld* World)
    {
        if (!World || !World->AllowAudioPlayback()) return;
        constexpr int Rate=24000, Samples=10800;
        TArray<int16> PCM;
        PCM.SetNumUninitialized(Samples);
        double Phase=0;
        for (int I=0; I<Samples; ++I)
        {
            const double T=double(I)/Rate;
            Phase+=2.*PI*(3010.+51.*FMath::Sin(2.*PI*31.*T)-460.*T*T)/Rate;
            const double Envelope=FMath::SmoothStep(0.,.019,T)*(1.-FMath::SmoothStep(.31,.45,T));
            PCM[I]=int16(Envelope*(13100.*FMath::Sin(Phase)+6200.*FMath::Sin(Phase*1.054)));
        }
        auto* Wave=NewObject<USoundWaveProcedural>();
        Wave->NumChannels=1;
        Wave->SetSampleRate(Rate);
        Wave->Duration=float(Samples)/Rate;
        Wave->bLooping=false;
        Wave->QueueAudio(reinterpret_cast<const uint8*>(PCM.GetData()),Samples*sizeof(int16));
        if (auto* Signal=UGameplayStatics::SpawnSound2D(World,Wave,.36f))
        {
            Signal->FadeOut(.50f,0.f);
#if WITH_EDITOR
            if (FParse::Param(FCommandLine::Get(),TEXT("Match46")))
                UE_LOG(LogTemp,Display,TEXT("Sound46 whistle playing=%d"),int(Signal->IsPlaying()));
#endif
        }
    }
}

// Follow the diagonal in open grass. This actor has no collision, updates no
// match state, and can signal only decisions already made by the match.
void AFootballMatchManager::PresentOfficial(float DeltaSeconds)
{
    using Phase=YSim::EMatchPhase;
    const auto& W=SimWorld;
    if(PlayerActors.Num()<22 || W.Players.size()<22 || !GetWorld())return;
    if(!IsValid(FieldOfficial)){
        FActorSpawnParameters Params;
        Params.Owner=this;
        Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        FieldOfficial=GetWorld()->SpawnActor<AFootballPlayerActor>(FVector::ZeroVector,FRotator::ZeroRotator,Params);
        if(!FieldOfficial)return;
        FieldOfficial->SetActorEnableCollision(false);
        FieldOfficial->Tags.Add(TEXT("FieldOfficial"));
        FieldOfficial->ConfigureAppearance(0,false,1.78f,73.f,FLinearColor(.025,.029,.042),FLinearColor(.004,.006,.009));
        FieldOfficial->SetPerformanceProfile(TEXT("look_05"));
        PresentedSequence=-1;
    }
    const FVector Ball(W.Ball.Pos.X*100.,W.Ball.Pos.Y*100.,W.Ball.Pos.Z*100.);
    const bool Reset=PresentedSequence<0 || FieldOfficial->IsHidden() ||
        (W.Timeline.empty()?PresentedSequence>0:PresentedSequence>W.Timeline.back().Sequence);
    const double Dt=FMath::Min(.067,double(DeltaSeconds));
    if(Reset){
        FieldOfficial->SetActorHiddenInGame(false);
        FieldOfficial->SetActorLocation(FVector(-475.,-850.,0.));
        FieldOfficial->StopPresentation();
        OfficialVelocity=FVector::ZeroVector;
        OfficialHold=0;
        PresentedSequence=W.Timeline.empty()?0:W.Timeline.back().Sequence;
        OfficialPhase=W.Phase;
    }
    auto Point=[&](FName Action,FVector Focus,float Hold){
        if(FieldOfficial->PlayPresentation(Action)){
            OfficialHold=Hold;SignalTarget=Focus;
#if WITH_EDITOR
            if(FParse::Param(FCommandLine::Get(),TEXT("StadiumSeason")))
                UE_LOG(LogTemp,Display,TEXT("Official34 minute=%.2f sequence=%d motion=%s"),W.MatchMinutes,PresentedSequence,*Action.ToString());
#endif
        }
    };
    OfficialHold=FMath::Max(0.f,OfficialHold-float(Dt));
    const bool NewPhase=OfficialPhase!=W.Phase;
    OfficialPhase=W.Phase;
#if WITH_EDITOR
    if (NewPhase && FParse::Param(FCommandLine::Get(),TEXT("StadiumSeason")))
    {
        const auto& C=W.Clock();
        const TCHAR* Reason=C.Whistle==YSim::EPeriodWhistle::DeadBall?TEXT("dead"):
            C.Whistle==YSim::EPeriodWhistle::Clearance?TEXT("clearance"):
            C.Whistle==YSim::EPeriodWhistle::KeeperLong?TEXT("keeper"):TEXT("play");
        UE_LOG(LogTemp,Display,TEXT("Official46 half=%d phase=%d reason=%s ticks=%d lost=%d board=%d target=%d protected=%d wall=%.4f"),
               W.Half,int(W.Phase),Reason,C.Ticks,C.Lost,C.Announced,C.Target,C.AttacksKept,FPlatformTime::Seconds());
    }
#endif
    if (NewPhase && (W.Phase==Phase::SetPiece || W.Phase==Phase::GoalScored ||
        W.Phase==Phase::HalfTime || W.Phase==Phase::FullTime))
        PlayMatchWhistle(GetWorld());
    if(NewPhase && W.Phase==Phase::SetPiece)
        Point(W.bIsPenaltyKick?TEXT("RefSpot"):TEXT("RefWhistle"),Ball,1.f);
    if(!W.Timeline.empty() && W.Timeline.back().Sequence>PresentedSequence){
        for(const auto& Event:W.Timeline){
            if(Event.Sequence<=PresentedSequence)continue;
            PresentedSequence=Event.Sequence;
            if(Event.Type=="CARD"){
                FVector Focus=Ball;
                for(const auto& Player:W.Players)
                    if(Player.Profile.Id==Event.PlayerId && Player.Team==Event.Team){
                        Focus=FVector(Player.Pos.X*100.,Player.Pos.Y*100.,0.);
                        break;
                    }
                Point(Event.CardType=="YELLOW"?TEXT("RefYellow"):TEXT("RefRed"),Focus,1.48f);
            }else if(Event.Type=="GOAL")Point(TEXT("RefGoal"),FVector::ZeroVector,1.22f);
            else if(Event.Type=="PENALTY" && OfficialHold<.75f)Point(TEXT("RefSpot"),Ball,1.04f);
            else if(Event.Type=="HALF_TIME" || Event.Type=="FULL_TIME")
                Point(TEXT("RefWhistle"),FVector::ZeroVector,1.f);
        }
    }
    const FVector Now=FieldOfficial->GetActorLocation();
    const FVector Focus=OfficialHold>0?SignalTarget:Ball;
    const double Side=Ball.Y>600.?-1.:Ball.Y< -600.?1.:Now.Y<0?-1.:1.;
    const FVector Follow(FMath::Clamp(Ball.X*.71,-3450.,3450.),
        FMath::Clamp(Ball.Y*.75+Side*820.-Ball.X*.073,-2280.,2280.),0.);
    FVector Desired=(Follow-Now)*1.3;
    if(OfficialHold>0 || W.Phase==Phase::FullTime || W.Phase==Phase::HalfTime || W.Phase==Phase::GoalScored)
        Desired=FVector::ZeroVector;
    Desired=Desired.GetClampedToMaxSize2D(652.);
    auto Yield=[&](FVector Other,double Space){
        const FVector Delta=Now+OfficialVelocity*.21-Other;
        const double Distance=Delta.Size2D();
        if(Distance<Space)Desired+=Delta.GetSafeNormal2D()*((Space-Distance)*5.25);
    };
    Yield(Ball+FVector(W.Ball.Vel.X,W.Ball.Vel.Y,0.)*16.,248.);
    for(const auto& Player:W.Players){
        if(Player.bSentOff)continue;
        Yield(FVector(Player.Pos.X,Player.Pos.Y,0.)*100.+FVector(Player.Vel.X,Player.Vel.Y,0.)*21.,164.);
    }
    Desired.Z=0.;
    OfficialVelocity+=(Desired.GetClampedToMaxSize(690.)-OfficialVelocity).GetClampedToMaxSize(918.*Dt);
    const FVector Position=Now+OfficialVelocity*Dt;
    const auto Heading=OfficialVelocity.Size2D()>143.?OfficialVelocity:Focus-Position;
    YSim::FSimPlayer Actor;
    Actor.Index=22;Actor.Profile.Id=0;
    Actor.Profile.Agility=78;Actor.Pos={float(Position.X*.01),float(Position.Y*.01),0.f};
    Actor.Vel={float(OfficialVelocity.X*.01),float(OfficialVelocity.Y*.01),0.f};
    Actor.FacingYawRad=FMath::Atan2(Heading.Y,Heading.X);
    FieldOfficial->LiveBall=Ball;
    FieldOfficial->SyncFromSim(Actor,false,false,float(Dt));
}
