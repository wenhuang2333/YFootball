#include "FootballMatchManager.h"
#include "FootballPlayerActor.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Sound/SoundWaveProcedural.h"
#include "Match3D/PlayerAppearance.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

// Two pea-whistle partials with breath attack and a short pitch fall.
void AFootballMatchManager::PlayMatchWhistle(int32 Blows)
{
    auto* World=GetWorld();
    if (!World || !World->AllowAudioPlayback()) return;
    World->GetTimerManager().ClearTimer(WhistleTimer);
    if (WhistleSource.IsValid()) WhistleSource->Stop();
    WhistleSource.Reset();
    constexpr int Rate=24000;
    const float Length=Blows==1?.45f:.43f*(Blows-1)+.68f;
    const int32 Samples=FMath::RoundToInt(Rate*Length);
    TArray<int16> PCM;
    PCM.SetNumZeroed(Samples);
    for (int32 Beat=0; Beat<Blows; ++Beat)
    {
        const double Duration=Blows==1?.45:Beat+1==Blows?.68:.27;
        const int32 Start=FMath::RoundToInt(Beat*.43*Rate);
        double Phase=0;
        for (int32 I=0; I<int32(Rate*Duration) && Start+I<Samples; ++I)
        {
            const double T=double(I)/Rate;
            Phase+=2.*PI*(3010.+51.*FMath::Sin(2.*PI*31.*T)-460.*T*T)/Rate;
            const double Envelope=FMath::SmoothStep(0.,.019,T)*(1.-FMath::SmoothStep(Duration*.73,Duration,T));
            PCM[Start+I]=int16(Envelope*(13100.*FMath::Sin(Phase)+6200.*FMath::Sin(Phase*1.054)));
        }
    }
    auto* Wave=NewObject<USoundWaveProcedural>();
    Wave->NumChannels=1;
    Wave->SetSampleRate(Rate);
    Wave->Duration=float(Samples)/Rate;
    Wave->bLooping=false;
    Wave->QueueAudio(reinterpret_cast<const uint8*>(PCM.GetData()),Samples*sizeof(int16));
    if (auto* Signal=UGameplayStatics::SpawnSound2D(World,Wave,.36f))
    {
        WhistleSource=Signal;
        // Keep every blow audible. Fading immediately attenuates the
        // decisive third note. Stop the procedural source after its PCM.
        World->GetTimerManager().SetTimer(WhistleTimer,FTimerDelegate::CreateWeakLambda(this,[this]() {
            if (WhistleSource.IsValid()) WhistleSource->FadeOut(.025f,0.f);
        }),Length+.025f,false);
#if WITH_EDITOR
        if (FParse::Param(FCommandLine::Get(),TEXT("Match46")))
            UE_LOG(LogTemp,Display,TEXT("Sound46 whistle playing=%d blows=%d"),int(Signal->IsPlaying()),Blows);
#endif
    }
}

namespace
{
    FLinearColor OfficialShirt(FLinearColor Home,FLinearColor Away,FLinearColor GK0,FLinearColor GK1)
    {
        // Maximise the weakest contrast against all four kits, including the keepers.
        const FLinearColor Options[]={{.010f,.52f,.98f},{.99f,.26f,.015f},{.86f,.025f,.44f},
                                      {.44f,.92f,.022f},{.018f,.024f,.043f}};
        FLinearColor Chosen=Options[0];
        float Best=-1.f;
        for (const auto& Dye:Options)
        {
            float Gap=10.f;
            for (const auto& Other:{Home,Away,GK0,GK1})
                Gap=FMath::Min(Gap,FLinearColor::Dist(Dye,Other));
            if (Gap>Best) { Chosen=Dye; Best=Gap; }
        }
        return Chosen;
    }
}

int32 AFootballMatchManager::TakeShirtNumber(int32 Slot,int32 Bench)
{
    auto& Used=UsedNumbers[Slot/11];
    int32 Number=Slot%11+1;
    if (Slot<11 && LiveSlotOwnedIdx.IsValidIndex(Slot))
    {
        if (const auto* Shirt=RegisteredShirts.Find(LiveSlotOwnedIdx[Slot]))
        {
            Number=Shirt->Key;
            MatchLabels[Slot]=Shirt->Value;
        }
    }
    else if (Bench>=0)
    {
        Number=12+Bench;
        MatchLabels[Slot]=VisitingShirts.IsValidIndex(Bench) ? VisitingShirts[Bench] :
            FString(UTF8_TO_TCHAR(SimWorld.Players[Slot].Profile.Name.c_str()));
    }
    if (Number<1 || Number>99 || Used.Contains(Number))
    {
        Number=12;
        while (Used.Contains(Number) && Number<99) ++Number;
    }
    Used.Add(Number);
    MatchNumbers[Slot]=Number;
    return Number;
}

void AFootballMatchManager::FitMatchNumbers()
{
    UsedNumbers[0].Reset(); UsedNumbers[1].Reset();
    for (int32 Slot=0; Slot<22; ++Slot)
    {
        TakeShirtNumber(Slot);
        DressSlot(Slot);
    }
}

void AFootballMatchManager::PresentOfficial(float DeltaSeconds)
{
    using Phase=YSim::EMatchPhase;
    using Signal=YSim::Laws::Signal;
    const auto& W=SimWorld;
    if(PlayerActors.Num()<22 || !GetWorld())return;
    if (MatchOfficials.Num()!=4) MatchOfficials.SetNum(4);
    if (!bOfficialsReady)
    {
        const auto Colour=OfficialShirt(HomeKitColor,AwayKitColor,Strips[0].Keeper,Strips[1].Keeper);
        for(int32 I=0; I<4; ++I)
        {
            auto& Official=MatchOfficials[I];
            if (!IsValid(Official))
            {
                FActorSpawnParameters Params;
                Params.Owner=this;
                Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
                Official=GetWorld()->SpawnActor<AFootballPlayerActor>(FVector::ZeroVector,FRotator::ZeroRotator,Params);
                if(!Official) return;
                Official->SetActorEnableCollision(false);
                Official->Tags.Add(I==3?TEXT("FourthOfficial"):I?TEXT("AssistantReferee"):TEXT("FieldOfficial"));
            }
            Official->FitOfficial(I,Colour);
            Official->SetActorHiddenInGame(false);
        }
        LastWhistleCue=LastDecisionStep=0;
        DecisionsPresented=0;
        OfficialPhase=W.Phase;
        bOfficialsReady=true;
    }
    const bool NewPhase=OfficialPhase!=W.Phase;
    OfficialPhase=W.Phase;
#if WITH_EDITOR
    if (NewPhase && FParse::Param(FCommandLine::Get(),TEXT("StadiumSeason")))
    {
        const auto& C=W.Clock();
        const TCHAR* Reason=C.Whistle==YSim::EPeriodWhistle::DeadBall?TEXT("dead"):
            C.Whistle==YSim::EPeriodWhistle::Clearance?TEXT("clearance"):
            C.Whistle==YSim::EPeriodWhistle::KeeperLong?TEXT("keeper"):
            C.Whistle==YSim::EPeriodWhistle::SoftLimit?TEXT("soft_limit"):
            C.Whistle==YSim::EPeriodWhistle::HardLimit?TEXT("hard_limit"):TEXT("play");
        UE_LOG(LogTemp,Display,TEXT("Official46 half=%d phase=%d reason=%s ticks=%d lost=%d board=%d target=%d protected=%d wall=%.4f"),
               W.Half,int(W.Phase),Reason,C.Ticks,C.Lost,C.Announced,C.Target,C.AttacksKept,FPlatformTime::Seconds());
    }
#endif
    const bool Period=W.Phase==Phase::HalfTime || W.Phase==Phase::FullTime;
    const auto& U=W.Ref.Crew[0];
    const bool RestartCue=(U.Gesture==Signal::Whistle ||
        (U.Gesture==Signal::Count && W.Ref.DelaySteps>300 && W.Ref.Holding<0)) &&
        U.Cue!=LastWhistleCue && !W.Reacting();
    if (NewPhase && Period) PlayMatchWhistle(W.Phase==Phase::HalfTime?2:3);
    else if ((W.Reacting() && W.Ref.SignalStep!=LastDecisionStep) || RestartCue) PlayMatchWhistle();
    LastWhistleCue=U.Cue;
    LastDecisionStep=W.Ref.SignalStep;
    const FVector Ball=FVector(W.Ball.Pos.X,W.Ball.Pos.Y,W.Ball.Pos.Z)*100.;
    for (int32 I=0; I<4; ++I)
    {
        auto State=W.Ref.Crew[I];
        if (!I && State.Gesture==Signal::Count) State.Fingers=W.Ref.Countdown();
        // The number on a shirt, the live substitution banner and the physical
        // board share one entry, including simultaneous changes and both teams.
        if (I==3)
        {
            const auto* Sub=!SubBannerQueue.IsEmpty() && SubBannerQueue[0].Announced ? &SubBannerQueue[0] : nullptr;
            BoardPresentation.Update(State,W.Half,Period,IsSubTransitionActive(),DeltaSeconds,
                Sub?Sub->OutNumber:0,Sub?Sub->InNumber:0,
                Sub?Sub->TotalSec-Sub->RemainingSec:0.f,Sub?Sub->RemainingSec:0.f);
        }
        if (Period)
        {
            State.Vel={};
            // At full time simulation has stopped. Continue the whistle and
            // any delayed sanctions on the same six-second presentation clock.
            const int32 Tick=int32(PeriodPresentation.Age*60.);
            if (!I && Tick>=64 && (Tick-64)/73<int32(W.Ref.CardSignals.size()))
            {
                const int32 N=(Tick-64)/73;
                const int32 Id=W.Ref.CardSignals[N];
                State.Gesture=Id>0?Signal::Yellow:Signal::Red;
                State.Cue=0x70000000u+uint32(N);
                State.Age=(Tick-64)%73; State.Hold=73-State.Age;
                const auto To=W.Players[FMath::Abs(Id)-1].Pos-State.Pos;
                State.Yaw=State.EyeYaw=FMath::Atan2(To.Y,To.X); State.Pitch=0;
            }
            else if (!I) { State.Gesture=Tick<64?Signal::End:Signal::None; State.Age=Tick; }
            else State.Gesture=Signal::None;
        }
        // UpdateCamera holds its previous seat until the dead-ball dissolve.
        const bool HoldView=(W.Reacting() || PeriodPresentation.Active()) && LastCamera!=-1;
        const bool Penalty=(W.bIsPenaltyKick && W.Phase==YSim::EMatchPhase::SetPiece) || W.PenaltyViewTicks>0;
        const bool AtEye=HoldView ? LastCamera==28+I : CameraMode==28+I && !Penalty;
        MatchOfficials[I]->SetActorHiddenInGame(AtEye);
        MatchOfficials[I]->SyncOfficial(State,Ball,FMath::Clamp(DeltaSeconds,.001f,.075f));
    }
#if WITH_EDITOR
    if (FParse::Param(FCommandLine::Get(),TEXT("StadiumSeason")))
    {
        while (DecisionsPresented<int32(W.Ref.Log.size()))
        {
            const auto& Verdict=W.Ref.Log[DecisionsPresented++];
            UE_LOG(LogTemp,Display,TEXT("Law54 half=%d tick=%d step=%u decision=%d why=%s culprit=%d victim=%d spot=%.3f,%.3f advantage=%d penalty=%d reckless=%d serious=%d obvious=%d promising=%d"),
                Verdict.Period,Verdict.Tick,Verdict.AtStep,int(Verdict.Outcome),
                UTF8_TO_TCHAR(YSim::Laws::Description(Verdict.F.Why)),Verdict.F.Offender,Verdict.F.Victim,
                Verdict.F.At.X,Verdict.F.At.Y,int(W.Ref.Advantage()),int(Verdict.F.Penalty),
                int(Verdict.F.Reckless),int(Verdict.F.Serious),int(Verdict.F.Obvious),int(Verdict.F.Promising));
        }
    }
#endif
}
