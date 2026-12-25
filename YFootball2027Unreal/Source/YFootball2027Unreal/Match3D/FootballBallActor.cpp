#include "Match3D/FootballBallActor.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Match3D/FootballGoal.h"
#include "EngineUtils.h"

AFootballBallActor::AFootballBallActor()
{
	PrimaryActorTick.bCanEverTick = false;

	RootScene = CreateDefaultSubobject<USceneComponent>(TEXT("RootScene"));
	SetRootComponent(RootScene);

	BallMeshComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BallMesh"));
	BallMeshComp->SetupAttachment(RootScene);
	BallMeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void AFootballBallActor::BeginPlay()
{
	Super::BeginPlay();

	if (UStaticMesh* MatchBall = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Models/Ball/match_ball.match_ball")))
	{
		BallMeshComp->SetStaticMesh(MatchBall);
        // Match the imported panel envelope and pivot to the same sphere used by the solver.
        const FBox Box=MatchBall->GetBoundingBox();
        const double Diameter=200.*YSim::BallRadius;
        const FVector Scale=FVector(Diameter)/Box.GetSize().ComponentMax(FVector(.001));
        BallMeshComp->SetRelativeScale3D(Scale);
        BallMeshComp->SetRelativeLocation(-Box.GetCenter()*Scale);
        UE_LOG(LogTemp,Display,TEXT("Size46 ball_raw=%s ball_cm=%s centre_cm=%s"),
               *Box.GetSize().ToString(),*(Box.GetSize()*Scale).ToString(),
               *(Box.GetCenter()*Scale+BallMeshComp->GetRelativeLocation()).ToString());
	}
	else if (UStaticMesh* FallbackSphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")))
	{
		BallMeshComp->SetStaticMesh(FallbackSphere);
		BallMeshComp->SetRelativeScale3D(FVector(2.f*YSim::BallRadius));
	}
}

void AFootballBallActor::RestNet()
{
    if(ActiveGoal.IsValid()) ActiveGoal->Present(nullptr);
    ActiveGoal.Reset();
}

void AFootballBallActor::SyncFromSim(const YSim::FSimBall& BallState, float Dt, const YSim::FGoalNet* Net)
{
    if(!Net || Net->Points.empty() || !Net->Touched)
    {
        if(ActiveGoal.IsValid()) RestNet();
    }
    else
    {
        if(!ActiveGoal.IsValid() || ActiveGoal->End()!=Net->End)
        {
            RestNet();
            for(TActorIterator<AFootballGoal> It(GetWorld());It;++It)
                if(It->End()==Net->End){ActiveGoal=*It;break;}
        }
        if(ActiveGoal.IsValid()) ActiveGoal->Present(Net);
    }
	SetActorLocation(FVector(BallState.Pos.X * 100.f, BallState.Pos.Y * 100.f, BallState.Pos.Z * 100.f));

	// Visual rolling rotation proportional to linear velocity + Magnus spin
	const FVector Vel(BallState.Vel.X, BallState.Vel.Y, BallState.Vel.Z);
    const FVector Spin(BallState.Spin.X,BallState.Spin.Y,BallState.Spin.Z);
    const FVector Omega=BallState.Pos.Z>YSim::BallRadius+.003f ? Spin :
        FVector::CrossProduct(FVector::UpVector,Vel)/YSim::BallRadius;
    if (!Omega.IsNearlyZero())
    {
        CurrentSpinQuat=(FQuat(Omega.GetSafeNormal(),Omega.Size()*Dt)*CurrentSpinQuat).GetNormalized();
        SetActorRotation(CurrentSpinQuat);
    }
}
