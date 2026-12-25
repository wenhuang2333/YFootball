#include "Match3D/FootballGameMode.h"
#include "Match3D/FootballPlayerController.h"
#include "Engine/Engine.h"
#include "Engine/World.h"

AFootballGameMode::AFootballGameMode()
{
	PlayerControllerClass = AFootballPlayerController::StaticClass();
	DefaultPawnClass = nullptr;
}

void AFootballGameMode::BeginPlay()
{
    Super::BeginPlay();
#if PLATFORM_MAC
    // Apply after user settings load. Never modify the saved preference or the editor viewport.
    if (GEngine && GetWorld()->WorldType == EWorldType::Game && GEngine->GetMaxFPS() <= 0.f
        && !FApp::UseFixedTimeStep() && !FParse::Param(FCommandLine::Get(), TEXT("Uncapped")))
    {
        GEngine->SetMaxFPS(30.f);
        bOwnsFrameLimit = GEngine->GetMaxFPS() == 30.f;
        UE_LOG(LogTemp,Display,TEXT("Mac match frame target %.1f"),GEngine->GetMaxFPS());
    }
#endif
}

void AFootballGameMode::EndPlay(const EEndPlayReason::Type Reason)
{
    if (bOwnsFrameLimit && GEngine && GEngine->GetMaxFPS()==30.f)
        GEngine->SetMaxFPS(0.f);
    Super::EndPlay(Reason);
}
