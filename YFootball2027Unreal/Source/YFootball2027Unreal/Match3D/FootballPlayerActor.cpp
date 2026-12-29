#include "Match3D/FootballPlayerActor.h"
#include "Match3D/KitPrint.h"
#include "Engine/Texture2D.h"
#include "PlayerGreeting.h"
#include "PlayerContactGround.h"
#include "PlayerContactExpression.h"
#include "Components/StaticMeshComponent.h"
#include "MatchPoseMesh.h"
#include "MatchBodySet.h"
#include "PlayerStrikeBalance.h"
#include "Misc/PackageName.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/Material.h"

AFootballPlayerActor::AFootballPlayerActor()
{
	PrimaryActorTick.bCanEverTick = false;

	RootScene = CreateDefaultSubobject<USceneComponent>(TEXT("RootScene"));
	SetRootComponent(RootScene);
    Athlete=CreateDefaultSubobject<UMatchPoseMesh>(TEXT("Personmodel"));
    Athlete->SetupAttachment(RootScene);
    Athlete->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Athlete->SetRelativeRotation(FRotator(0,-90,0));

	BodyPivot = CreateDefaultSubobject<USceneComponent>(TEXT("BodyPivot"));
	BodyPivot->SetupAttachment(RootScene);

	TorsoHeadComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TorsoHead"));
	TorsoHeadComp->SetupAttachment(BodyPivot);
	TorsoHeadComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	// Anatomical joint pivots (in cm: hip Z=90cm, Y=±10.5cm; shoulder Z=137cm, Y=±20.5cm)
	LeftLegPivot = CreateDefaultSubobject<USceneComponent>(TEXT("LeftLegPivot"));
	LeftLegPivot->SetupAttachment(BodyPivot);
	LeftLegPivot->SetRelativeLocation(FVector(0.f, 10.5f, 90.f));
	LeftLegComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LeftLeg"));
	LeftLegComp->SetupAttachment(LeftLegPivot);
	LeftLegComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	RightLegPivot = CreateDefaultSubobject<USceneComponent>(TEXT("RightLegPivot"));
	RightLegPivot->SetupAttachment(BodyPivot);
	RightLegPivot->SetRelativeLocation(FVector(0.f, -10.5f, 90.f));
	RightLegComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RightLeg"));
	RightLegComp->SetupAttachment(RightLegPivot);
	RightLegComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	LeftArmPivot = CreateDefaultSubobject<USceneComponent>(TEXT("LeftArmPivot"));
	LeftArmPivot->SetupAttachment(BodyPivot);
	LeftArmPivot->SetRelativeLocation(FVector(0.f, 20.5f, 137.f));
	LeftArmComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LeftArm"));
	LeftArmComp->SetupAttachment(LeftArmPivot);
	LeftArmComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	RightArmPivot = CreateDefaultSubobject<USceneComponent>(TEXT("RightArmPivot"));
	RightArmPivot->SetupAttachment(BodyPivot);
	RightArmPivot->SetRelativeLocation(FVector(0.f, -20.5f, 137.f));
	RightArmComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RightArm"));
	RightArmComp->SetupAttachment(RightArmPivot);
	RightArmComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	// Ground active-player selection disc
	SelectionRingComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SelectionRing"));
	SelectionRingComp->SetupAttachment(RootScene);
	SelectionRingComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SelectionRingComp->SetRelativeLocation(FVector(0.f, 0.f, 3.5f));
	SelectionRingComp->SetRelativeScale3D(FVector(1.3f, 1.3f, 0.02f));
	SelectionRingComp->SetVisibility(false);
}

void AFootballPlayerActor::ApplyTeamTint(UStaticMeshComponent* Comp, const FLinearColor& KitCol)
{
	if (!Comp) return;
	const int32 NumMats = Comp->GetNumMaterials();
	for (int32 i = 0; i < NumMats; ++i)
	{
		UMaterialInterface* M = Comp->GetMaterial(i);
		if (!M) continue;
		const FString MatName = M->GetName().ToLower();
		// Only recolor jersey/shorts/sock materials, preserving skin, hair, and boots!
		if (MatName.Contains(TEXT("jersey")) || MatName.Contains(TEXT("shirt")) || MatName.Contains(TEXT("kit")) || MatName.Contains(TEXT("sock")) || MatName.Contains(TEXT("default")))
		{
			UMaterialInstanceDynamic* MID = Comp->CreateDynamicMaterialInstance(i, M);
			if (MID)
			{
				MID->SetVectorParameterValue(TEXT("BaseColor"), KitCol);
				MID->SetVectorParameterValue(TEXT("BaseColorFactor"), KitCol);
				MID->SetVectorParameterValue(TEXT("Color"), KitCol);
			}
		}
	}
}

void AFootballPlayerActor::ConfigureAppearance(int32 InTeam, bool bIsGK, float HeightM, float WeightKg,
	const FLinearColor& PrimaryKitColor, const FLinearColor& SecondaryKitColor)
{
	// Load articulated Sculta footballer sub-meshes if imported, else full player mesh, else stylized fallback
	UStaticMesh* TorsoMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Models/Player/player_torso_head.player_torso_head"));
	UStaticMesh* LegLMesh  = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Models/Player/player_leg_l.player_leg_l"));
	UStaticMesh* LegRMesh  = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Models/Player/player_leg_r.player_leg_r"));
	UStaticMesh* ArmLMesh  = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Models/Player/player_arm_l.player_arm_l"));
	UStaticMesh* ArmRMesh  = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Models/Player/player_arm_r.player_arm_r"));

	const FLinearColor KitCol = bIsGK
		? (InTeam == 0 ? FLinearColor(0.95f, 0.88f, 0.12f, 1.f) : FLinearColor(0.12f, 0.85f, 0.72f, 1.f))
		: PrimaryKitColor;

	if (TorsoMesh && LegLMesh && LegRMesh && ArmLMesh && ArmRMesh)
	{
		bUsingArticulatedParts = true;
		TorsoHeadComp->SetStaticMesh(TorsoMesh);
		LeftLegComp->SetStaticMesh(LegLMesh);
		RightLegComp->SetStaticMesh(LegRMesh);
		LeftArmComp->SetStaticMesh(ArmLMesh);
		RightArmComp->SetStaticMesh(ArmRMesh);

		ApplyTeamTint(TorsoHeadComp, KitCol);
		ApplyTeamTint(LeftLegComp, KitCol);
		ApplyTeamTint(RightLegComp, KitCol);
		ApplyTeamTint(LeftArmComp, KitCol);
		ApplyTeamTint(RightArmComp, KitCol);
	}
	else if (UStaticMesh* FullMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Models/Player/football_player.football_player")))
	{
		bUsingArticulatedParts = false;
		TorsoHeadComp->SetStaticMesh(FullMesh);
		ApplyTeamTint(TorsoHeadComp, KitCol);
	}
	else if (UStaticMesh* Cyl = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")))
	{
		bUsingArticulatedParts = false;
		TorsoHeadComp->SetStaticMesh(Cyl);
		TorsoHeadComp->SetRelativeLocation(FVector(0.f, 0.f, 90.f));
		TorsoHeadComp->SetRelativeScale3D(FVector(0.55f, 0.55f, 1.80f));
		ApplyTeamTint(TorsoHeadComp, KitCol);
	}

	if (UStaticMesh* Disc = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")))
	{
		SelectionRingComp->SetStaticMesh(Disc);
        SelectionRingComp->SetCastShadow(false);
		UMaterialInterface* BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/MatchPlayers/M_Indicator.M_Indicator"));
		if (BaseMat)
		{
			UMaterialInstanceDynamic* RingMID = SelectionRingComp->CreateDynamicMaterialInstance(0, BaseMat);
			if (RingMID)
			{
				const FLinearColor RingCol = (InTeam == 0) ? FLinearColor(0.15f, 0.95f, 0.45f, 1.f) : FLinearColor(0.95f, 0.25f, 0.25f, 1.f);
				RingMID->SetVectorParameterValue(TEXT("Color"), RingCol);
				RingMID->SetVectorParameterValue(TEXT("BaseColor"), RingCol);
			}
		}
	}

	// Real height/weight morphological scaling from now_player.xlsx (doc/08 & doc/23)
	const float ScaleZ = FMath::Clamp(HeightM, 1.50f, 2.20f) / 1.80f;
	const float ScaleXY = FMath::Clamp(FMath::Sqrt(WeightKg / 75.f) / FMath::Sqrt(ScaleZ), 0.88f, 1.16f);
	BodyPivot->SetRelativeScale3D(FVector(ScaleXY, ScaleXY, ScaleZ));
    BodyHeightM=ScaleZ*1.80f;
    BodyMassKg=FMath::Clamp(WeightKg,40.f,145.f);
    BodyFit=FPlayerProportions::Make(BodyHeightM,BodyMassKg,bIsGK);
    PrepareRig(bIsGK,KitCol,FVector(ScaleXY,ScaleXY,ScaleZ));
}

void AFootballPlayerActor::SyncFromSim(const YSim::FSimPlayer& SimP, bool bIsHumanControlled, bool bHasBall, float Dt)
{
    AirVisible=false;
    if(Performance.SharedContact && Performance.Contest.Draw && Variants.Num()==4 &&
        Performance.Phase==YSim::EMatchPhase::SetPiece && Performance.Cue.IsNone()){
        const auto& Track=Performance.Contest;
        auto Display=SimP;
        Display.Pos=Track.Position;Display.Vel=Track.Velocity;
        if(Track.Interaction.Event.Involved()){
            Display.StrikeType=Display.WindTicks=0;
            Display.BraceTime=Display.SkillTimer=Display.AirLeapTimer=Display.SettleTime=0.f;
            Display.Relaxed=Track.Full?0.f:SimP.Relaxed*.34f;
            Display.AnimState=Display.Vel.Len2D()>.35f?YSim::EActionAnim::Jog:YSim::EActionAnim::Idle;
        }
        Display.FacingYawRad=Track.Facing;
        const float Target=FMath::RadiansToDegrees(Track.Facing);
        const float Facing=HasStep?FMath::FixedTurn(float(GetActorRotation().Yaw),Target,685.f*FMath::Min(.087f,Dt)):Target;
        SetActorLocationAndRotation(FVector(Display.Pos.X,Display.Pos.Y,Display.Pos.Z)*100.,FRotator(0,Facing,0));
        SelectionRingComp->SetVisibility(false);
        PoseRig(Display,false,Dt);
        return;
    }
    if(Performance.GoalPair.Active && Variants.Num()==4 && !Keeper){
        // Match positions stay frozen until the kick-off. Only the two presentation
        // actors run to a common point, play a shared take and then return on restart.
        const auto& Pair=Performance.GoalPair;
        auto Display=SimP;
        Display.Pos=Pair.Actor;Display.Vel=Pair.Motion;
        Display.AnimState=YSim::EActionAnim::Celebrate;
        Display.StrikeType=Display.WindTicks=0;
        Display.SkillTimer=Display.BraceTime=Display.SettleTime=Display.AirLeapTimer=0.f;
        Display.FacingYawRad=Pair.Facing;
        const float Facing=FMath::FixedTurn(float(GetActorRotation().Yaw),FMath::RadiansToDegrees(Pair.Facing),
                                            FMath::Min(Dt,.074f)*485.f);
        SetActorLocationAndRotation(FVector(Pair.Actor.X,Pair.Actor.Y,0.)*100.,FRotator(0,Facing,0));
        SelectionRingComp->SetVisibility(false);
        PoseRig(Display,false,Dt);
        return;
    }
    const FVector SimLocation(SimP.Pos.X * 100.f, SimP.Pos.Y * 100.f, SimP.Pos.Z * 100.f);

	if(Variants.Num()==4)
    {
        SelectionRingComp->SetVisibility(bIsHumanControlled);
        // AI targets can reverse while momentum still carries the player forward.
        // Limit visual yaw only, leaving the physical trajectory and contact frame intact.
        float Facing=FMath::RadiansToDegrees(SimP.FacingYawRad);
        const bool Preparing=SimP.StrikeType && (SimP.WindTicks || SimP.StrikeSerial!=LastStrike);
        const auto Form=SimP.WindTicks?SimP.PendingStrike.Style:SimP.LastAccuracy.Style;
        const float ApproachBias=FPlayerStrikePlant::Bearing(Form,SimP.Profile.LeftFoot);
        if(Preparing && ApproachBias!=0.f){
            const auto& Delivery=SimP.ExitVelocity;
            const float Aim=SimP.WindTicks && Delivery.Len2D()>.001f ?
                FMath::RadiansToDegrees(FMath::Atan2(Delivery.Y,Delivery.X)):Facing;
            Facing=Performance.StrikePlant.Evaluate(Form,SimP.Profile.LeftFoot,SimP.WindTicks,SimP.WindLength,
                HasStep?float(GetActorRotation().Yaw):Facing,Aim);
        }else{
            Performance.StrikePlant.LastTicks=0;
            if(SimP.StrikeType && (SimP.AnimState==YSim::EActionAnim::KickShoot || SimP.AnimState==YSim::EActionAnim::KickPass))
                Facing=FMath::UnwindDegrees(Facing+ApproachBias);
        }
        const bool Turning=SimP.SkillTimer>0 && SimP.ActiveSkillType==2 && SimP.SkillFrame>=19;
        if(OfficialRole==INDEX_NONE && HasStep && !Keeper && !Preparing && !Turning && SimP.AnimState!=YSim::EActionAnim::SlideTackle &&
           (SimLocation-LastRoot).Size2D()<75.){
            // Separate the new tactical target from the direction that still carries weight.
            const float Pace=SimP.Vel.Len2D();
            const FVector ToBall=LiveBall-SimLocation;
            if(Performance.Defending && !bHasBall && Pace<4.6f && ToBall.Size2D()<1200. && ToBall.Size2D()>55.){
                Facing=ToBall.Rotation().Yaw;
            }else if(Pace>1.1f && !bHasBall){
                const float TravelYaw=FMath::RadiansToDegrees(FMath::Atan2(SimP.Vel.Y,SimP.Vel.X));
                const float Lead=FMath::Clamp(FMath::FindDeltaAngleDegrees(TravelYaw,Facing),-22.f,22.f);
                Facing=TravelYaw+Lead;
            }
            if(!bHasBall && Performance.SharedContact && !Performance.Air.Active && SimP.SkillTimer<=0.f){
                const float Follow=Performance.Contest.Interaction.RunningLane()*FMath::SmoothStep(1.25f,2.28f,Pace);
                if(Follow>.001f){
                    const float Travel=FMath::RadiansToDegrees(FMath::Atan2(SimP.Vel.Y,SimP.Vel.X));
                    const float Open=FMath::Clamp(FMath::FindDeltaAngleDegrees(Travel,Facing),-5.3f,5.3f);
                    Facing+=Follow*FMath::FindDeltaAngleDegrees(Facing,Travel+Open);
                }
            }
            const float PivotRate=310.f+SimP.Profile.Agility*1.45f;
            Facing=FMath::FixedTurn(float(GetActorRotation().Yaw),Facing,PivotRate*FMath::Clamp(Dt,0.f,.05f));
        }
        if(Keeper && HasStep && !Preparing && (SimP.RecoverTime>0.f || SimP.ReboundWindow>0.f || Recovery>0.f) &&
           (SimLocation-LastRoot).Size2D()<75. &&
           SimP.AnimState!=YSim::EActionAnim::GKDiveLeft && SimP.AnimState!=YSim::EActionAnim::GKDiveRight){
            const float From=GetActorRotation().Yaw;
            Facing=FMath::UnwindDegrees(From+FPlayerKeeperStop::RecoveryTurn(SimP.RecoverTime,
                FMath::FindDeltaAngleDegrees(From,Facing),Dt));
        }
        if(Performance.Air.Active && Performance.Air.Winner){
            const auto& N=Performance.Air.Normal;
            const float Target=FMath::RadiansToDegrees(FMath::Atan2(N.Y,N.X));
            const float Difference=FMath::FindDeltaAngleDegrees(float(GetActorRotation().Yaw),Target);
            Facing=FMath::UnwindDegrees(float(GetActorRotation().Yaw)+
                FMath::Clamp(Difference,-445.f*Dt,445.f*Dt)*(1.f-FMath::SmoothStep(.01f,.21f,Performance.Air.Position())));
        }
        const auto& Trap=Performance.Receipt;
        if((Trap.Primed || Trap.Active) && !Preparing && !Performance.Air.Active && !Keeper && HasStep){
            // Open gradually to the passing lane. Limit extra rotation even on a cut.
            const float Angle=FMath::RadiansToDegrees(FMath::Atan2(Trap.Relative.Y,Trap.Relative.X));
            const float Aim=Facing+FMath::Clamp(FMath::FindDeltaAngleDegrees(Facing,Angle),-78.f,78.f)*.86f*Trap.Step();
            Facing=FMath::FixedTurn(float(GetActorRotation().Yaw),Aim,FMath::Min(Dt,.05f)*408.f);
        }
        if(Performance.Corner.Active){
            // During a corner the solver already supplies the timed, curved flight.
            // Never issue a second strike. Only project the final step onto the spot.
            auto Delivery=SimP;
            Performance.Corner.Project(Delivery);
            const auto& Approach=Performance.Corner;
            const float Base=FMath::RadiansToDegrees(FMath::Atan2(Approach.Forward.Y,Approach.Forward.X));
            const float Plant=Base+Approach.Angle(SimP.Profile.LeftFoot);
            const float Following=FMath::SmoothStep(.026f,.31f,Approach.Age);
            Facing=FMath::UnwindDegrees(Plant+Following*FMath::FindDeltaAngleDegrees(Plant,Facing));
            SetActorLocationAndRotation(SimLocation,FRotator(0,Facing,0));
            PoseRig(Delivery,false,Dt);
        }else{
            // Propagate to the body, portrait and kit once per solved pose.
            const auto& StepBack=Performance.Contest.Check;
            if(Performance.SharedContact && StepBack.Moving() && !bHasBall && !Keeper &&
               !Preparing && !Performance.Air.Active && !Trap.Primed && !Trap.Active){
                auto Passer=SimP;
                Passer.Pos+=StepBack.Shift;
                Passer.Vel+=StepBack.Rate;
                const FVector Lean(StepBack.Shift.X,StepBack.Shift.Y,0.);
                SetActorLocationAndRotation(SimLocation+Lean*100.,FRotator(0,Facing,0));
                PoseRig(Passer,false,Dt);
            }else{
                SetActorLocationAndRotation(SimLocation,FRotator(0,Facing,0));
                PoseRig(SimP,bHasBall,Dt);
            }
        }
        return;
    }
    SetActorLocation(SimLocation);
    float ExtraYawDeg = 0.f;
	float BodyPitchDeg = 0.f;
	float BodyRollDeg = 0.f;
	float BodyBobZ = 0.f;

	const float Spd = SimP.Vel.Len2D();
	const float SwingAmp = FMath::Clamp(Spd * 5.8f, 0.f, 48.f);
	float LegLPitch = FMath::Sin(SimP.StridePhase) * SwingAmp;
	float LegRPitch = -LegLPitch;
	float ArmLPitch = -LegLPitch * 0.75f;
	float ArmRPitch = LegLPitch * 0.75f;

	if (Spd > 0.5f)
	{
		BodyPitchDeg = -FMath::Clamp(Spd * 1.6f, 0.f, 14.f); // Forward athletic sprint lean
		BodyBobZ = FMath::Abs(FMath::Sin(SimP.StridePhase)) * FMath::Clamp(Spd * 0.75f, 0.f, 6.5f);
	}

	switch (SimP.AnimState)
	{
	case YSim::EActionAnim::KickPass:
	case YSim::EActionAnim::KickShoot:
	{
		const float KickBoost = (SimP.AnimState == YSim::EActionAnim::KickShoot) ? 68.f : 44.f;
		LegRPitch = KickBoost * FMath::Sin(SimP.AnimTimer * 11.f);
		ArmLPitch = 30.f;
		BodyPitchDeg = -8.f;
		break;
	}
	case YSim::EActionAnim::SlideTackle:
		// Pivot is at the boot plane. Keep the rotated hip above the turf
		// and the trailing heel grazing the surface at every body scale.
		BodyPitchDeg = 72.f;
		BodyBobZ = bUsingArticulatedParts ? -4.f * BodyPivot->GetRelativeScale3D().Z : 12.f;
		LegRPitch = 21.f;
		LegLPitch = 7.f;
		break;
	case YSim::EActionAnim::GKDiveLeft:
		BodyRollDeg = -78.f;
		BodyBobZ = 30.f;
		ArmLPitch = 155.f;
		ArmRPitch = 155.f;
		break;
	case YSim::EActionAnim::GKDiveRight:
		BodyRollDeg = 78.f;
		BodyBobZ = 30.f;
		ArmLPitch = 155.f;
		ArmRPitch = 155.f;
		break;
	case YSim::EActionAnim::SkillMarseilleTurn:
		SkillSpinAngle += Dt * 900.f;
		ExtraYawDeg = SkillSpinAngle;
		BodyBobZ = 8.f;
		break;
	case YSim::EActionAnim::SkillRainbowFlick:
		BodyBobZ = 22.f * FMath::Sin(SimP.AnimTimer * 7.5f);
		LegLPitch = -55.f;
		LegRPitch = 55.f;
		break;
	case YSim::EActionAnim::SkillDoubleTouch:
	case YSim::EActionAnim::SkillStepOver:
		BodyRollDeg = FMath::Sin(SimP.AnimTimer * 22.f) * 14.f;
		LegLPitch = FMath::Sin(SimP.AnimTimer * 26.f) * 42.f;
		LegRPitch = -LegLPitch;
		break;
	case YSim::EActionAnim::Celebrate:
		BodyBobZ = FMath::Abs(FMath::Sin(SimP.AnimTimer * 10.f)) * 28.f;
		ArmLPitch = 145.f;
		ArmRPitch = 145.f;
		break;
	default:
		SkillSpinAngle = 0.f;
		break;
	}

	const float YawDeg = FMath::RadiansToDegrees(SimP.FacingYawRad) + ExtraYawDeg;
	SetActorRotation(FRotator(0.f, YawDeg, 0.f));
	BodyPivot->SetRelativeLocation(FVector(0.f, 0.f, BodyBobZ));
	BodyPivot->SetRelativeRotation(FRotator(BodyPitchDeg, 0.f, BodyRollDeg));

	if (bUsingArticulatedParts)
	{
		LeftLegPivot->SetRelativeRotation(FRotator(LegLPitch, 0.f, 0.f));
		RightLegPivot->SetRelativeRotation(FRotator(LegRPitch, 0.f, 0.f));
		LeftArmPivot->SetRelativeRotation(FRotator(ArmLPitch, 0.f, 8.f));
		RightArmPivot->SetRelativeRotation(FRotator(ArmRPitch, 0.f, -8.f));
	}

	SelectionRingComp->SetVisibility(bIsHumanControlled || bHasBall);
	if (bIsHumanControlled)
	{
		SelectionRingComp->SetRelativeScale3D(FVector(1.45f, 1.45f, 0.02f));
	}
	else if (bHasBall)
	{
		SelectionRingComp->SetRelativeScale3D(FVector(1.05f, 1.05f, 0.02f));
	}
}

bool AFootballPlayerActor::UseBodyFit() const
{
    return AdaptiveBody && !(Face.Style && !Face.Style->Portrait.IsEmpty()
        && (!Face.Requested.IsNone() || (!Performance.Observed && Face.Roster.IsNone() && !BodyFit.ExplicitFrame)));
}

void AFootballPlayerActor::FitSkeleton(TArray<FTransform>& Bones) const
{
    if(UseBodyFit()) Performance.Binding.FitToPlayer(Bones,BodyFit);
}

bool AFootballPlayerActor::SetPlayerBodyProfile(float Inseam,float Reach,float GirthBias,float ShoulderBias,const TArray<float>& Frame)
{
    if(!AdaptiveBody || (!Frame.IsEmpty() && Frame.Num()!=6) || !FMath::IsFinite(Inseam) ||
       !FMath::IsFinite(Reach) || !FMath::IsFinite(GirthBias) || !FMath::IsFinite(ShoulderBias))return false;
    for(float V:Frame)if(!FMath::IsFinite(V))return false;
    BodyFit=FPlayerProportions::Make(BodyHeightM,BodyMassKg,Keeper,Inseam,Reach,GirthBias,ShoulderBias);
    BodyFit.ExplicitFrame=Frame.Num()==6;
    for(int32 J=0;J<Frame.Num();++J)BodyFit.Shape[J]=FPlayerProportions::Bound(Frame[J]);
    LastPose.Reset(); BlendFrom.Reset(); PriorContest.Reset(); Transition=0; Performance.HasSwing=false;
    Replant[0]=Replant[1]=0; Locked[0]=Locked[1]=false;
    Face.LastId=MIN_int32;
    if(BodyFit.ExplicitFrame && Face.Requested.IsNone())Athlete->SetRelativeScale3D(BodyPivot->GetRelativeScale3D());
    return true;
}

void AFootballPlayerActor::PrepareRig(bool GK,FLinearColor Tint,FVector Size)
{
    ResetGarment();
    Performance=FPlayerPresentation{};
    ThrowHeld=false;ThrowAge=2;AirVisible=false;
    SkillBaseFoot=SkillBaseId=SkillBaseFrame=-1;
    SeenContact=0;ContactAge=1;RecoveryLoad=ContactSign=0;
    Keeper=GK;HasStep=false;Brake=BrakeHold=Cut=0;LastSection=-1;
    FilteredAccel=LastVelocity=FVector::ZeroVector;
    LastPose.Reset(); BlendFrom.Reset(); PriorContest.Reset(); Transition=0; ActiveMotion=NAME_None;
    Replant[0]=Replant[1]=0;Locked[0]=Locked[1]=false;
    Variants.Reset(); Motions.Reset(); Detail=-1;
    Previous=YSim::EActionAnim::Idle; Recovery=Cycle=0; LastStrike=0;
    AccuracyLogged=0;CurrentDampness=-1.f;
    Face.LastIndex=Face.LastId=MIN_int32;
    Face.Roster=Face.Requested=NAME_None;
    Face.Channels.Reset();
    LookMaterials.Reset();
    if(Groom)Groom->SetVisibility(false);
    ShowProp(NAME_None,0);
    CastReady=FPackageName::DoesPackageExist(TEXT("/Game/MatchPlayers/Performance/Keeper34Match_LOD3"));
    const int32 CompleteBody=MatchBodySet::Active();
    AdaptiveBody=CompleteBody>0;
    CastReady|=AdaptiveBody;
    const bool Fitted=CastReady && FPackageName::DoesPackageExist(TEXT("/Game/MatchPlayers/Performance/Keeper37Match_LOD0"))
        && FPackageName::DoesPackageExist(TEXT("/Game/MatchPlayers/Performance/Outfield37Match_LOD0"));
    const bool Portrait=CastReady && !Fitted && FPackageName::DoesPackageExist(TEXT("/Game/MatchPlayers/Performance/Keeper36Match_LOD0"))
        && FPackageName::DoesPackageExist(TEXT("/Game/MatchPlayers/Performance/Outfield36Match_LOD0"));
    for(int32 L=0;L<4;++L)
    {
        const FString Key=FString::Printf(TEXT("%s%dMatch_LOD%d"),GK?TEXT("Keeper"):TEXT("Outfield"),AdaptiveBody?CompleteBody:L==0 && Fitted?37:L==0 && Portrait?36:CastReady?34:32,L);
        auto* Mesh=LoadObject<USkeletalMesh>(nullptr,*FString::Printf(TEXT("/Game/MatchPlayers/%s%s.%s"),
            CastReady?TEXT("Performance/"):TEXT(""),*Key,*Key));
        if(!Mesh) break;
        Variants.Add(Mesh);
    }
    TArray<FString> Names;
    FString(TEXT("Move_Ready Move_Walk Move_Jog Move_Sprint Control_Carry_R Control_Stop_R Pass_Inside_R Pass_Long_R Shot_Drive_R Def_Slide_R Recover_Slide_R GK_Penalty GK_Save_L GK_Save_R GK_Fly_L GK_Fly_R GK_Rise_R GK_Rise_L GK_Catch Control_Double_R Control_Carry_L Control_Stop_L Pass_Inside_L Pass_Long_L Shot_Drive_L Control_Double_L Take25_01R Take25_01L Take25_02 Take25_03 Duel_Shoulder_L Duel_Shoulder_R V32Turn V32Flick V32Step V32Hook V32Cut V32Chain V32Miss V32Reach V32RecoverR V32RecoverL V32Save V32Short V32Head V32Finish V32Shield")).ParseIntoArrayWS(Names);
    for(auto& K:Names)
        if(auto* Clip=LoadObject<UAnimSequence>(nullptr,*FString::Printf(TEXT("/Game/MatchPlayers/A_%s.A_%s"),*K,*K)))
            Motions.Add(FName(*K),Clip);
    const bool Ready=Variants.Num()==4 && Motions.Num()==Names.Num();
    BodyPivot->SetVisibility(!Ready,true);
    Athlete->SetVisibility(Ready);
    if(!Ready){Variants.Reset();UE_LOG(LogTemp,Warning,TEXT("Personmodel incomplete"));return;}
    const double Reference = 2.*Variants[0]->GetImportedBounds().BoxExtent.Z;
    const double Fit = Reference>145. && Reference<215. ? 180./Reference : 1.;
    BodyPivot->SetRelativeScale3D(AdaptiveBody?FVector(Size.Z*Fit):FVector(Size.X,Size.Y,Size.Z*Fit));
    Athlete->SetRelativeScale3D(BodyPivot->GetRelativeScale3D());
    UE_LOG(LogTemp,Display,TEXT("Size46 player=%s base=%.3f target=%.2f fitted=%.3f far=%.3f"),
           *Variants[0]->GetName(),Reference,180.*Size.Z,Reference*Size.Z*Fit,
           2.*Variants.Last()->GetImportedBounds().BoxExtent.Z*Size.Z*Fit);
    Athlete->SetSkeletalMeshAsset(Variants[0]);
    Athlete->SetAnimationMode(EAnimationMode::AnimationSingleNode);
    Athlete->SetComponentTickEnabled(false);
    Athlete->EmptyOverrideMaterials();
    const int32 Legacy=Athlete->GetMaterialIndex(TEXT("Kit"));
    Uniform=Legacy==INDEX_NONE ? nullptr : Athlete->CreateDynamicMaterialInstance(Legacy);
    if(Uniform) Uniform->SetVectorParameterValue(TEXT("Club"),Tint);
    auto Local=[this](FName Bone,FVector Point){
        FTransform Bind=FTransform::Identity;
        for(int I=Athlete->GetBoneIndex(Bone);I!=INDEX_NONE;I=Variants[0]->GetRefSkeleton().GetParentIndex(I))
            Bind=Bind*Athlete->GetRefPoseTransform(I);
        return Bind.InverseTransformPosition(Point);
    };
    for(int S=0;S<2;++S)
    {
        double X=S?-20.1927:20.1927;
        FootBind[S]=FTransform::Identity;
        for(int I=Athlete->GetBoneIndex(S?TEXT("foot_r"):TEXT("foot_l"));I!=INDEX_NONE;I=Variants[0]->GetRefSkeleton().GetParentIndex(I))
            FootBind[S]=FootBind[S]*Athlete->GetRefPoseTransform(I);
        Palm[S]=Local(S?TEXT("hand_r"):TEXT("hand_l"),{S?-49.4:49.4,24.9,106.5});
        OutsideLocal[S]=Local(S?TEXT("foot_r"):TEXT("foot_l"),{S?-25.2927:25.2927,12.4,5.2});
        Sole[S]=Local(S?TEXT("ball_r"):TEXT("ball_l"),{X,14.5,1.1});
        HeelLocal[S]=Local(S?TEXT("foot_r"):TEXT("foot_l"),{X,-6.2,4.8});
        KickToeLocal[S]=Local(S?TEXT("foot_r"):TEXT("foot_l"),{X,22.6,4.7});
        ToeLocal[S]=Local(S?TEXT("ball_r"):TEXT("ball_l"),{X,22.6,4.7});
    }
    TrapChest=Local(TEXT("spine_03"),{0.,14.6,135.7});
    TrapThigh[0]=Local(TEXT("thigh_l"),{12.2,12.1,73.7});
    TrapThigh[1]=Local(TEXT("thigh_r"),{-12.2,12.1,73.7});
    MouthLocal=Local(TEXT("head"),{0.,14.6,162.2});
    Forehead=Local(TEXT("head"),{0.,14.,172.5});
    InsideLocal[0]=Local(TEXT("foot_l"),{15.0927,12.4,5.2});
    DriveLocal[0]=Local(TEXT("foot_l"),{20.1927,13.2,8.8});
    InsideLocal[1]=Local(TEXT("foot_r"),{-15.0927,12.4,5.2});
    DriveLocal[1]=Local(TEXT("foot_r"),{-20.1927,13.2,8.8});
    UE_LOG(LogTemp,Display,TEXT("Personmodel ready GK=%d kit=%d V32 rig near=%s far=%s"),GK,Uniform!=nullptr,
        *Variants[0]->GetName(),*Variants.Last()->GetName());
}

bool AFootballPlayerActor::BootEnds(int S,FVector& Heel,FVector& Toe) const
{
    if(Detail<0 || S<0 || S>1) return false;
    Heel=Athlete->GetSocketTransform(S?TEXT("foot_r"):TEXT("foot_l")).TransformPosition(HeelLocal[S]);
    Toe=Athlete->GetSocketTransform(S?TEXT("ball_r"):TEXT("ball_l")).TransformPosition(ToeLocal[S]);
    return true;
}

void AFootballPlayerActor::PoseRig(const YSim::FSimPlayer& P,bool Carry,float Dt)
{
    using State=YSim::EActionAnim;
    auto* PC=GetWorld()->GetFirstPlayerController();
    float Dist=PC && PC->PlayerCameraManager ? FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(),GetActorLocation()) : 0;
    const float Limits[]={1000,2300,4500};
    int L=FMath::Max(0,Detail);
    while(L<3 && Dist>Limits[L]+120) ++L;
    while(L>0 && Dist<Limits[L-1]-120) --L;
    // The live camera can be across the pitch when this pose is recorded.
    // Keep the face, headset, pockets and watch for the reverse shot.
    if (OfficialRole==0 && OfficialState.Gesture==YSim::Laws::Signal::VideoReview) L=0;
    bool Changed=L!=Detail;
    if(Changed)
    {
        Detail=L;
        Athlete->EmptyOverrideMaterials();
        Athlete->SetSkeletalMeshAsset(Variants[L]);
        Performance.Binding.Init(Variants[L]->GetRefSkeleton());
        // Distant skinned meshes still cast VSM shadows. Avoid rebuilding their
        // ray tracing acceleration structures beyond the two near-detail tiers.
        Athlete->SetVisibleInRayTracing(L<2);
        if(Uniform) Athlete->SetMaterial(Athlete->GetMaterialIndex(TEXT("Kit")),Uniform);
    }
    const FName RosterKey=P.Profile.PortraitKey.empty()?NAME_None:FName(UTF8_TO_TCHAR(P.Profile.PortraitKey.c_str()));
    const bool NewIdentity=Face.Roster!=RosterKey;
    Face.Roster=RosterKey;
    ApplyIdentity(P.Profile.Id,P.Index,Changed || NewIdentity);
    const bool Left=P.Profile.LeftFoot;
    const auto Action=P.AnimState;
    const bool Hit=P.StrikeSerial!=LastStrike || Performance.Corner.Marker;
    const bool Strike=P.StrikeType && (Hit || P.WindTicks || Action==State::KickShoot || Action==State::KickPass);
    LastStrike=P.StrikeSerial;
    const float Speed=P.Vel.Len2D();
    const FVector V(P.Vel.X,P.Vel.Y,0), Root=GetActorLocation();
    double Travel=(Root-LastRoot).Size2D();
    if(!HasStep || Travel>FMath::Max(75.f,Dt*1450.f)){
        Performance.HasSwing=false;
        Replant[0]=Replant[1]=0;Locked[0]=Locked[1]=false;
        FilteredAccel=FVector::ZeroVector;
        LastVelocity=V;
        Brake=BrakeHold=Cut=0;Travel=0;HasStep=true;
    }
    const float SafeDt=FMath::Clamp(Dt,.008f,.075f);
    const FVector Acc=((V-LastVelocity)/SafeDt).GetClampedToMaxSize(11.);
    FilteredAccel=FMath::Lerp(FilteredAccel,Acc,1.-FMath::Exp(-11.*SafeDt));
    const float OldSpeed=LastVelocity.Size2D();
    const bool FreeRun=!Keeper && !Strike && P.Pos.Z<.04f && Action!=State::SlideTackle &&
        Recovery<=0 && P.SkillTimer<=0 && P.SettleTime<=0;
    // The simulation owns the impulse. Drive the after-step from its event time,
    // never from the number of rendered frames.
    if(P.BodyContacts!=SeenContact){
        SeenContact=P.BodyContacts;
        ContactSign=P.ShoulderSide>0?1.f:-1.f;
        // A loaded outside leg can absorb the impulse sooner than an airborne one.
        const int Outside=ContactSign>0?0:1;
        Support=Locked[Outside]?1.f:Locked[1-Outside]?0.f:.35f;
        RecoveryRate=FMath::Clamp(1.17f+.22f*Support-.74f*P.ImpactLoad+
            (P.Profile.Strength-70.f)*.002f+(P.Stamina-75.f)*.001f,.72f,1.45f);
        ContactAge=P.BraceTime>0?(.46f-P.BraceTime)*RecoveryRate:1.f;
    }else ContactAge=FMath::Min(1.f,ContactAge+Dt*RecoveryRate);
    if(!FreeRun || Travel>70.) ContactAge=1;
    Severity=FMath::Clamp((.08f+1.32f*P.ImpactLoad)*(1.f-.26f*Support),0.f,1.f);
    RecoveryLoad=Severity*FMath::SmoothStep(.02f,.18f,ContactAge)*(1.f-FMath::SmoothStep(.31f,.72f,ContactAge));
    const float Slow=(OldSpeed-Speed)/SafeDt;
    if(FreeRun && OldSpeed>3.f && Slow>6.f) BrakeHold=.22f;
    else BrakeHold=FMath::Max(0.f,BrakeHold-SafeDt);
    const float SideAccel=FVector::DotProduct(FilteredAccel,GetActorRightVector());
    const float WantedCut=FreeRun?FMath::SmoothStep(1.4f,4.4f,Speed)*FMath::Clamp(SideAccel/9.f,-1.f,1.f):0.f;
    Cut=FMath::FInterpTo(Cut,WantedCut,SafeDt,13.f);
    const float Desired=FreeRun && BrakeHold>0 && Slow>-.8f?FMath::SmoothStep(0.f,.12f,BrakeHold):0.f;
    Brake=FreeRun?FMath::FInterpTo(Brake,Desired,SafeDt,Desired>Brake?16.f:10.f):0.f;
    LastVelocity=V; LastRoot=Root;
    const bool Authored=!Keeper && Speed>=3.1f && Speed<=5.75f;
    const bool Fast=!Keeper && Speed>6.4f;
    const float SprintStride=FMath::Lerp(308.f,363.f,FMath::SmoothStep(6.1f,8.5f,Speed));
    Performance.Strides.Prepare(GetActorTransform().InverseTransformVectorNoScale(V));
    const bool FieldStride=(Performance.Observed || P.Index==22) && Performance.Strides.IsValid() && !Keeper && !Carry;
    const float Stride=(FieldStride?Performance.Strides.Length:Fast?SprintStride:Speed>6.4f?280.f:Authored?238.f:Speed>2.4f?202.f:140.f)*Athlete->GetRelativeScale3D().Y*(UseBodyFit()?BodyFit.Leg:1.f);
    const float Rate=Speed>.35f?float(FMath::Min(Travel,double(Dt*1200.f)))/Stride:Dt*.68f;
    // Continue alternating support through the last short steps even as travel tends to zero.
    const float Quick=FMath::Max(Brake,.6f*FMath::Abs(Cut));
    Cycle=FMath::Frac(Cycle+FMath::Lerp(Rate,FMath::Max(Rate,SafeDt*2.65f),Quick));
    const FName Take(Left?TEXT("Take25_01L"):TEXT("Take25_01R"));
    int Section=0;
    FName Key=Speed>6.4f?TEXT("Move_Sprint"):Speed>2.4f?TEXT("Move_Jog"):Speed>.35f?TEXT("Move_Walk"):Keeper?TEXT("GK_Penalty"):TEXT("Move_Ready");
    float Time=-1, Alpha=0, Marker=0;
    if(Authored && !Carry){Key=Take;Time=Cycle*34.f/60.f;Section=1;}
    if(Strike)
    {
        Section=2;
        if(Left) Key=P.StrikeType==1?TEXT("Pass_Inside_L"):P.StrikeType==2?TEXT("Pass_Long_L"):TEXT("Shot_Drive_L");
        else Key=P.StrikeType==1?TEXT("Pass_Inside_R"):P.StrikeType==2?TEXT("Pass_Long_R"):TEXT("Shot_Drive_R");
        Marker=(P.StrikeType==1?23.f:P.StrikeType==2?36.f:26.f)/60.f;
        if(!Keeper && !Left && P.StrikeType==1 && P.Profile.RoleCode==3){
            Key=TEXT("V32Short");Marker=25.f/60.f;
        }
        if(P.StrikeType==2 && !Keeper){
            Key=P.WideCross && !Left?FName(TEXT("Take25_02")):Take;
            Marker=156.f/60.f;
        }
        if(!Keeper && !Left && P.StrikeType==3 && (P.Profile.RoleCode==1 || P.Profile.RoleCode==5)){
            Key=TEXT("V32Finish");Marker=47.f/60.f;
        }
        const float T=Hit?0.f:P.WindTicks?-P.WindTicks/60.f:.31f-P.AnimTimer;
        Time=Marker+T;
        Alpha=FMath::SmoothStep(0.f,1.f,T<0?1.f+T*60.f/FMath::Max(1,P.WindLength):1.f-T/.31f);
        Recovery=0;
    }
    else if(Action==State::SlideTackle || Action==State::GKDiveLeft || Action==State::GKDiveRight)
    {
        Previous=Action; Recovery=.55f;
        if(Action==State::SlideTackle){Key=TEXT("Def_Slide_R"); Time=.5f-.97f*P.AnimTimer;}
        else {
            const bool LSide=Action==State::GKDiveLeft;
            Key=P.LowSave?(LSide?TEXT("GK_Save_L"):TEXT("GK_Save_R")):(LSide?TEXT("GK_Fly_L"):TEXT("GK_Fly_R"));
            Time=P.DiveLead>0 ? .667f+(.32f-P.AnimTimer) : .667f-P.AnimTimer;
        }
    }
    else if(Keeper && (P.ScoopTime>0 || (P.ReboundWindow>0 && P.TouchCooldown<=0 && !LiveBall.IsNearlyZero() && FVector::Dist2D(LiveBall,Root)<180. && LiveBall.Z<72.)))
    {
        Section=4;Recovery=0;Key=TEXT("V32Save");
        const float Approach=FMath::Clamp(float((FVector::Dist2D(LiveBall,Root)-62.)/118.),0.f,1.f);
        Time=(P.ScoopTime>0?144.f+(.46f-P.ScoopTime)*53.f:143.f-21.f*Approach)/60.f;
    }
    else if(Recovery>0)
    {
        Key=Previous==State::SlideTackle?TEXT("Recover_Slide_R"):Previous==State::GKDiveLeft?TEXT("GK_Rise_L"):TEXT("GK_Rise_R");
        Recovery=FMath::Max(0.f,Recovery-Dt); Cycle=1-Recovery/.55f;
    }
    else if(Keeper && Carry && P.HoldTime>0 && Speed<=.35f){Key=TEXT("GK_Catch"); Time=.30f;}
    else if(Carry && P.SettleTime>0){
        Section=3;
        Key=Keeper?FName(TEXT("GK_Catch")):Take;
        Time=(Keeper?.30f:98.f/60.f)+(.13f-P.SettleTime);
    }
    else if(!Keeper && P.SkillTimer>0)
    {
        Section=6;
        Time=P.SkillFrame/60.f;
        switch(P.ActiveSkillType){
            case 2:Key=TEXT("V32Turn");break;
            case 3:Key=TEXT("V32Flick");break;
            case 4:Key=TEXT("V32Step");break;
            case 5:Key=TEXT("V32Hook");break;
            default:
                if(Left)Key=TEXT("Control_Double_L");
                else{
                    Key=P.Profile.RoleCode==4?TEXT("V32Cut"):TEXT("V32Chain");
                    Time+=82.f/60.f;
                }
        }
    }
    else if(!Keeper && RecoveryLoad>.16f && Severity>.49f && Speed>.35f){
        Section=7;Key=ContactSign>0?TEXT("V32RecoverR"):TEXT("V32RecoverL");
        Time=72.f/60.f+ContactAge;
    }
    else if(!Keeper && P.SkillMiss>0 && !Left){
        Section=7;Key=TEXT("V32Miss");Time=104.f/60.f+.22f-P.SkillMiss;
    }
    else if(!Keeper && P.AirLeapTimer>0 && P.bAirClearPose){
        Section=7;Key=TEXT("V32Head");Time=39.f/60.f+.56f-P.AirLeapTimer;
    }
    else if(!Keeper && Action==State::KickPass && !P.StrikeType && P.TackleCooldown>0 && P.AnimTimer>0){
        Section=7;Key=TEXT("V32Reach");Time=17.f/60.f+.22f-P.AnimTimer;
    }
    else if(Carry && !Keeper && Speed>.35f && !Fast)
    {
        Section=1;
        Key=Speed>2.4f?Take:FName(Left?TEXT("Control_Carry_L"):TEXT("Control_Carry_R"));
        TapInterval=FMath::Max(.10f,P.TapPeriod);
        const float Phase=FMath::Clamp(1.f-P.NextTap/TapInterval,0.f,1.f);
        // Phase-lock the slow carry to its authored outside-foot contact. At speed,
        // retain distance-driven running and only bias timing close to a tap.
        const float PhaseError=FMath::UnwindRadians((11.f/34.f-Cycle)*2.f*PI)/(2.f*PI);
        const float Bias=FMath::Clamp(PhaseError,-.08f,.08f)*FMath::Square(1.f-Phase);
        Time=Speed>2.4f?FMath::Frac(Cycle+Bias+1.f)*34.f/60.f:16.f/60.f+.105f*FMath::Sin(2.f*PI*Phase);
        if(!Left && Speed<2.4f && P.BraceTime>0 && P.ImpactLoad<=.55f){
            Key=TEXT("V32Shield");Time=79.f/60.f+.46f-P.BraceTime;
        }
    }
    if(Section<2 && FreeRun && Brake>.28f && Speed<6.45f){
        // Stay on one locomotion cycle across the jog/walk thresholds.
        Key=TEXT("Move_Jog");Section=5;Time=-1;
    }
    Performance.Choose(P,LiveBall,GetActorTransform(),Keeper,Carry,Strike,Hit,Cycle,Brake,Cut,
        ContactAge,RecoveryLoad,LastTap,SafeDt,Recovery,Section);
    const bool Kick=Strike && !Performance.Throwing && !Performance.OnCue;
    if(CastReady && L==0 && !UseBodyFit())
        Face.Evaluate(Athlete,Performance,Speed,RecoveryLoad,P.Profile.Strength,P.Stamina,Action==State::Celebrate);
    if(CastReady && Face.Style && !Face.Style->Portrait.IsEmpty()){
        const auto EffortFace=Performance.SharedContact && Action!=State::Celebrate ?
            PlayerContact::Expression::Read(Performance.Contest.Interaction) : PlayerContact::Expression{};
        const float Breath=Speed*.087f+Performance.Fatigue*.28f+.10f+EffortFace.Exhale*.70f+EffortFace.Jaw*.34f;
        Face.Express(Groom,Performance.Clock,FMath::Clamp(Breath,.1f,1.f),
            Action==State::Celebrate?.84f:0.f,FMath::Clamp(-Performance.GazeYaw/60.f,-.77f,.77f),false,
            FMath::Clamp(Performance.GazePitch/42.f,-.73f,.61f),FMath::Max3(Performance.Flinch,RecoveryLoad,EffortFace.Tension));
    }
    // Quantize uniform updates. Distant geometry uses the same dye and weather values.
    if(CastReady)UpdateSurface(FMath::Clamp(Performance.Water*.82f+Performance.Snow*.16f+
        .26f*Performance.Fatigue+.075f*FMath::SmoothStep(2.f,8.f,Speed),0.f,1.f));
    LastTap=P.NextTap;
    auto* Clip=Motions.FindChecked(Key).Get();
    const bool NewClip=Changed || ActiveMotion!=Key;
    bool Switch=NewClip || LastSection!=Section || Performance.MotionName!=Performance.PreviousName ||
        (Performance.Clip && Performance.Mirrored!=Performance.PreviousMirror);
    if(Performance.IsStride && Performance.WasStride && !Changed)Switch=false;
    // During a ground finish the fallback locomotion sequence changes, but the
    // full-body track is still the same. Do not start a second entry blend.
    if(Performance.Rising && !Changed)Switch=false;
    if(Performance.Contest.Full && Performance.OnCue && !Changed &&
       Performance.MotionName==Performance.PreviousName && Performance.Mirrored==Performance.PreviousMirror)Switch=false;
    LastSection=Section;
    ActiveMotion=Key;
    if(NewClip)Athlete->SetAnimation(Clip);
    if(Switch && Section==3)Time=Keeper?.30f:98.f/60.f;
    auto Evaluate=[this](float Seconds){
        Athlete->SetPosition(FMath::Max(0.f,Seconds),false);
        Athlete->TickAnimation(0,false);
        Athlete->RefreshBoneTransforms();
    };
    auto* Mesh=CastChecked<UMatchPoseMesh>(Athlete);
    FVector SupportFrom=GetActorLocation();
    if(!Kick || (Hit && P.WindLength<=0))FootPlant.Armed=false;
    else if(P.WindTicks>0 && (!FootPlant.Armed || Switch || P.WindTicks==P.WindLength)){
        FVector Heel;
        BootEnds(Left,Heel,SupportFrom);
        if(Switch || P.WindTicks==P.WindLength)FootPlant.Armed=false;
    }
    const auto& Incident=Performance.Contest.Interaction.Event;
    if(Performance.SharedContact && Performance.Contest.Full && Incident.Age<.52f &&
       Incident.Part==PlayerContact::Role::Challenger && Incident.Approach!=PlayerContact::Strike::Auto &&
       Performance.MotionName==Performance.PreviousName && !Changed){
        // Carry the foot-to-ball alignment over the whistle while the same
        // aerial take lands. Dropping it in one frame moved the hips by 31 cm.
        FVector Old=Athlete->GetComponentLocation()-GetActorLocation();
        Old.Z=0.;
        Athlete->SetWorldLocation(GetActorLocation()+Old.GetClampedToMaxSize2D(32.)*FMath::Exp(-11.f*SafeDt));
    }else Athlete->SetRelativeLocation(FVector(Performance.RunIn,0,0));
    if(Kick)
    {
        auto Touch=[&](){return Athlete->GetSocketTransform(Left?TEXT("foot_l"):TEXT("foot_r")).TransformPosition(StrikePoint(!Left,P.StrikeType));};
        const FVector Centre(P.ContactBall.X*100,P.ContactBall.Y*100,P.ContactBall.Z*100);
        if(Switch || Hit || P.WindTicks==P.WindLength || P.WindTicks==2)
        {
            if(Performance.Clip)Mesh->Adjust=[&](TArray<FTransform>& Bones){
                Performance.Apply(Bones,Performance.Clip->Marker());
                FitSkeleton(Bones);
            };
            Evaluate(Marker);
            Mesh->Adjust=nullptr;
            FVector Point=Touch();
            double Gap=FMath::Sqrt(FMath::Max(0.,121.-FMath::Square(Centre.Z-Point.Z)));
            const auto Style=P.WindTicks?P.PendingStrike.Style:P.LastAccuracy.Style;
            // The plant point is specified in the delivery's basis. A heel or
            // cross-behind kick can face a very different direction from the ball.
            FVector Expected=Centre;
            double ToFinish=0.;
            if(P.WindTicks>0){
                const double Aim=P.ExitVelocity.Len2D()>.001f?FMath::Atan2(double(P.ExitVelocity.Y),double(P.ExitVelocity.X)):
                    double(P.FacingYawRad);
                const FQuat Release(FVector::UpVector,Aim);
                const bool FromArc=Performance.Corner.Active;
                Expected=GetActorLocation()+Release.RotateVector(FromArc?FVector(47.,0.,0.):FVector(44.,Left?-16.:16.,0.));
                ToFinish=FMath::DegreesToRadians(FMath::FindDeltaAngleDegrees(double(GetActorRotation().Yaw),
                    FMath::RadiansToDegrees(Aim)+(FromArc?Performance.Corner.EndAngle(Left):FPlayerStrikePlant::Bearing(Style,Left))));
            }
            // First align the measured part of the boot. Reusing a point directly in
            // front of the foot pushes the sole, outside edge or heel through the ball.
            const FVector Normal=ContactNormal(!Left,Athlete->GetSocketTransform(Left?TEXT("foot_l"):TEXT("foot_r")));
            const FVector ToBall=Normal.IsNearlyZero()?GetActorForwardVector()*Gap:Normal*11.;
            const FVector Reach=FQuat(FVector::UpVector,ToFinish).RotateVector(Point-Athlete->GetComponentLocation()+ToBall);
            const double Limit=Style==YSim::EStrikeTechnique::SlideShot?100.:
                (Performance.Clip && Performance.Clip->HasBootPatch?31.:26.);
            Correction=(Expected-GetActorLocation()-Reach).GetClampedToMaxSize2D(Limit);
            Correction.Z=0;
            if(!Hit && P.WindTicks>0 && Performance.Clip && Performance.Clip->HasBootPatch &&
               !FPlayerStrikePlant::GroundFall(Style) && !Keeper){
                // Evaluate(Marker) has already produced the authored support. Take
                // its mirrored, height-adjusted position as well as the boot patch.
                FVector Heel,Toe;
                if(BootEnds(Left,Heel,Toe)){
                    const FVector Base=Centre-(Expected-GetActorLocation());
                    const FVector StandAt=Base+Correction+
                        FQuat(FVector::UpVector,ToFinish).RotateVector(Toe-Athlete->GetComponentLocation());
                    if(!FootPlant.Armed || FootPlant.Name!=Performance.MotionName || FootPlant.Left!=Left){
                        FootPlant.Name=Performance.MotionName;
                        FootPlant.Left=Left;
                        FootPlant.Ticks=FMath::Max(5,P.WindTicks);
                        FootPlant.Start=Locked[Left]?Anchor[Left]:SupportFrom;
                        if(FVector::Dist2D(FootPlant.Start,StandAt)>94.)
                            FootPlant.Start=StandAt+(FootPlant.Start-StandAt).GetClampedToMaxSize2D(66.);
                        FootPlant.End=StandAt;
                        FootPlant.Armed=true;
                    }else if(P.WindTicks>=4 && FVector::Dist2D(FootPlant.End,StandAt)<9.){
                        FootPlant.End=StandAt;
                    }
                }
            }
        }
        // Match the planted step slightly before the strike. Release the heel
        // naturally after contact while keeping the original launch and ball path.
        float PlantAlpha=Performance.Clip && Performance.Clip->HasBootPatch && P.WindTicks?
            FMath::SmoothStep(0.f,1.f,1.f-(P.WindTicks-1.f)/FMath::Max(1.f,P.WindLength-1.f)):Alpha;
        if(P.WindTicks && P.PendingStrike.Style==YSim::EStrikeTechnique::SlideShot){
            const float Progress=1.f-float(P.WindTicks)/FMath::Max(1,P.WindLength);
            // Move the hip under the falling body before the knee straightens.
            PlantAlpha=FMath::SmoothStep(0.f,.805f,Progress)*(1.f+.046f*(1.f-FMath::SmoothStep(.775f,1.f,Progress)));
        }
        Athlete->SetWorldLocation(GetActorLocation()+Correction*PlantAlpha+GetActorForwardVector()*Performance.RunIn*(1.f-PlantAlpha));
        if(Hit) UE_LOG(LogTemp,Verbose,TEXT("RawMarker %d error_cm %.2f shift %.1f ball_z %.2f foot_z %.2f left %d"),P.StrikeType,FMath::Abs(FVector::Dist(Touch(),Centre)-11.),Correction.Size(),Centre.Z,Touch().Z,Left);
    }
    if(OfficialRole==INDEX_NONE && !Performance.Air.Active && !Strike && !Performance.Throwing && ThrowAge>1.f && !Performance.OnCue && !Changed && !Switch && L==3 && !Performance.Contest.InUse() && !Carry && !Keeper && P.BraceTime<=0 && RecoveryLoad<=0 && (GFrameCounter+P.Index)%2){
        Performance.HasSwing=false;
        return;
    }
    Mesh->Adjust=[&](TArray<FTransform>& Bones){
        const bool Authored=Performance.Apply(Bones);
        FitSkeleton(Bones);
        if(Authored && !Performance.UpperOnly && !Performance.IsStride && UseBodyFit() && OfficialRole==INDEX_NONE)
            Performance.Binding.FitGround(Performance.Clip,Performance.Frame,Performance.MirrorSample(),false,
                FMath::SmoothStep(.65f,1.f,Performance.Weight),BodyFit,Bones);
        if(Performance.OnCue && Keeper && UseBodyFit() && Performance.Clip && !Performance.Clip->Cradle.IsEmpty())
            Performance.Binding.FitPresentationCatch(Performance.Clip,Performance.Frame,Performance.MirrorSample(),
                Athlete->GetComponentTransform().GetScale3D().Z,BodyFit.Hand,Bones);
        SolvePose(Bones,P,Switch,Hit,Kick,Carry,Dt,Kick?Alpha:0.f);
        if(Performance.SharedContact && Performance.Contest.Interaction.InUse() &&
           !Performance.Contest.Full && OfficialRole==INDEX_NONE){
            const auto& RefPose=Variants[Detail]->GetRefSkeleton();
            PriorContest.SetNumUninitialized(Bones.Num());
            for(int I=0;I<Bones.Num();++I){
                const int Parent=RefPose.GetParentIndex(I);
                PriorContest[I]=Parent<0?Bones[I]:Bones[I].GetRelativeTransform(Bones[Parent]);
            }
        }else PriorContest.Reset();
        if (OfficialRole!=INDEX_NONE) OfficialPose(Bones,SafeDt);
        // Retain the visible centre of the pelvis only near a jump. A sudden
        // change of clip must not rewrite a planted player's previous support.
        if(Performance.Air.Active || Performance.Air.Load>.01f || Performance.Air.Ready>0.f){
            const int RecordedHip=Athlete->GetBoneIndex(TEXT("pelvis"));
            if(Bones.IsValidIndex(RecordedHip))
                Performance.Air.LastHipZ=float(Athlete->GetComponentTransform().TransformPosition(Bones[RecordedHip].GetLocation()).Z
                    -GetActorLocation().Z+100.*P.Pos.Z);
        }else Performance.Air.LastHipZ=-1.f;
    };
    Evaluate(Time<0?Cycle*Clip->GetPlayLength():Time);
    Mesh->Adjust=nullptr;
    if(CastReady && L==0 && UseBodyFit()){
        Face.Evaluate(Athlete,Performance,Speed,RecoveryLoad,P.Profile.Strength,P.Stamina,Action==State::Celebrate,&BodyFit);
        Mesh->PublishBodyShapes();
    }
    PublishGarment();
    UpdateThrow(Hit,SafeDt);
    UpdateAerialBall();
    ShowProp(Performance.MotionName,Performance.Frame);
    if (OfficialRole!=INDEX_NONE) OfficialEquipment(SafeDt);
#if WITH_EDITOR
    if(Keeper && Performance.Observed && Performance.Stop.Marker){
        // Report after mesh evaluation. Anisotropic player scale does not
        // commute with wrist rotation. A pre-socket FK reading can differ
        // from the rendered palm even when the IK target is exact.
        FVector Shown=LiveBall;
        PresentationBall(Shown);
        const bool Held=Performance.Stop.Cradling;
        const double LeftGap=FVector::Dist(Shown,ReviewGlove(0))-12.205;
        const double RightGap=FVector::Dist(Shown,ReviewGlove(1))-12.205;
        UE_LOG(LogTemp,Display,TEXT("SaveContact44 player=%d clip=%s left=%.3f right=%.3f held=%d error=%.3f delta=%.3f"),
            P.Index,*Performance.MotionName.ToString(),LeftGap,RightGap,int(Held),
            Held?FMath::Max(FMath::Abs(LeftGap),FMath::Abs(RightGap)):FMath::Min(FMath::Abs(LeftGap),FMath::Abs(RightGap)),
            (LiveBall-Shown).Size());
    }
    if(Performance.Trapping && Performance.Receipt.Marker){
        const FVector Site=PresentationTrapSite(Performance.MotionName,Performance.Receipt.Left);
        UE_LOG(LogTemp,Display,TEXT("Receipt41 actor=%d key=%s left=%d error_cm=%.3f gap_cm=%.3f speed=%.3f"),
            P.Index,*Performance.MotionName.ToString(),int(Performance.Receipt.Left),FVector::Dist(Site,LiveBall)-11.,
            FVector::Dist2D(LiveBall,GetActorLocation()),Performance.Receipt.Incoming.Len());
    }
    if(Kick && P.Index==9 && FParse::Param(FCommandLine::Get(),TEXT("StrikeReview37"))){
        const FTransform Shoe=Athlete->GetSocketTransform(Left?TEXT("foot_l"):TEXT("foot_r"));
        const FVector Point=Shoe.TransformPosition(StrikePoint(!Left,P.StrikeType));
        const FVector Centre=FVector(P.ContactBall.X,P.ContactBall.Y,P.ContactBall.Z)*100.;
        const FVector ToCentre=Centre-Point;
        const FVector Surface=ContactNormal(!Left,Shoe)*11.;
        FVector Rear=FVector::ZeroVector,Front=FVector::ZeroVector;
        BootEnds(Left,Rear,Front);
        const FVector Base=(Rear+Front)*.5;
        const int32 Tick=P.WindTicks?-P.WindTicks:Hit?0:FMath::RoundToInt((.31f-P.AnimTimer)*60.f);
        UE_LOG(LogTemp,Display,TEXT("StrikeFit37 %s %d %d %.3f %.3f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f"),
            *CurrentPresentation().ToString(),int(Left),Tick,ToCentre.Size()-11.,(Surface-ToCentre).Size(),
            Point.X,Point.Y,Point.Z,Base.X,Base.Y,Base.Z,GetActorRotation().Yaw,Correction.X,Correction.Y,Correction.Z);
        if(Tick>=-9 && Tick<=12){
            const auto LocalPoint=[&](FName J){return GetActorTransform().InverseTransformPosition(Athlete->GetSocketLocation(J));};
            const FVector Torso=LocalPoint(TEXT("neck_01"))-LocalPoint(TEXT("pelvis"));
            const FVector LeftHand=LocalPoint(TEXT("hand_l"))-LocalPoint(TEXT("upperarm_l"));
            const FVector RightHand=LocalPoint(TEXT("hand_r"))-LocalPoint(TEXT("upperarm_r"));
            const FVector Swing=Left?LeftHand:RightHand,Counter=Left?RightHand:LeftHand;
            if(Tick==0){
                // Compare the deterministic estimate with the *final* post-IK rig.
                // Take ankle length readings before non-uniform actor scaling.
                const auto Joint=[&](FName J){
                    return Athlete->GetSocketTransform(J,RTS_Component).GetLocation();
                };
                auto Degrees=[](FVector A,FVector B){
                    return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(
                        FVector::DotProduct(A.GetSafeNormal(),B.GetSafeNormal()),-1.,1.)));
                };
                const FName Boot=Left?TEXT("foot_l"):TEXT("foot_r");
                const FVector KneeJoint=Joint(Left?TEXT("calf_l"):TEXT("calf_r"));
                const FVector LegTop=Joint(Left?TEXT("thigh_l"):TEXT("thigh_r"))-KneeJoint;
                const FVector LegBase=Joint(Boot)-KneeJoint;
                const FVector StandAt=(LocalPoint(Left?TEXT("foot_r"):TEXT("foot_l"))+
                    LocalPoint(Left?TEXT("ball_r"):TEXT("ball_l")))*.5;
                const FVector MassAt=LocalPoint(TEXT("pelvis"))*.62+LocalPoint(TEXT("spine_03"))*.38;
                const auto J=YSim::FitStrikeJoints(P.LastAccuracy.Style,P.Profile.HeightM,P.Profile.WeightKg,
                    44.f,16.f,(P.ContactBall.Z-P.Pos.Z)*100.f,P.ExitVelocity.Len2D(),
                    P.Stamina,P.ImpactLoad,P.ShoulderSide);
                if(J.Valid)UE_LOG(LogTemp,Display,TEXT("Fit43 %s %d %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f"),
                    *CurrentPresentation().ToString(),int(Left),(MassAt-StandAt).Size2D(),J.PlantCm,
                    Degrees(Torso,FVector::UpVector),J.TrunkDeg,
                    Degrees(LocalPoint(TEXT("thigh_l"))-LocalPoint(TEXT("thigh_r")),
                        LocalPoint(TEXT("upperarm_l"))-LocalPoint(TEXT("upperarm_r"))),J.TwistDeg,
                    Degrees(LegTop,LegBase),J.KneeDeg,
                    (LegTop-LegBase).Size()/FMath::Max(.1,LegBase.Size()+LegTop.Size()),J.LegRatio,
                    FMath::Max(0.,(Left?1.:-1.)*(LocalPoint(Boot)-StandAt).Y),J.CrossCm);
            }
            UE_LOG(LogTemp,Display,TEXT("Body40 %s %d %d %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f"),
                *CurrentPresentation().ToString(),int(Left),Tick,Rear.X,Rear.Y,Rear.Z,Front.X,Front.Y,Front.Z,
                FMath::RadiansToDegrees(FMath::Atan2(Torso.X,Torso.Z)),
                FMath::RadiansToDegrees(FMath::Atan2((Left?1.:-1.)*Torso.Y,Torso.Z)),
                Swing.X,Swing.Z,Counter.X,Counter.Z);
        }
    }
    if(Keeper && FParse::Param(FCommandLine::Get(),TEXT("KeeperGather37"))){
        const FVector A=Athlete->GetSocketTransform(TEXT("hand_l")).TransformPosition(Palm[0]);
        const FVector C=Athlete->GetSocketTransform(TEXT("hand_r")).TransformPosition(Palm[1]);
        UE_LOG(LogTemp,Display,TEXT("Glove37 clip=%s stature=%.2f hold=%.3f z_cm=%.2f L=%.3f R=%.3f span=%.2f"),
            *CurrentPresentation().ToString(),P.Profile.HeightM,P.HoldTime,LiveBall.Z,
            FVector::Dist(A,LiveBall)-12.205,FVector::Dist(C,LiveBall)-12.205,FVector::Dist(A,C));
    }
    if(P.SkillTimer>0){
        const auto Track=YSim::SkillTrack(P.ActiveSkillType);
        if(P.SkillFrame==Track.First || (Track.Second && P.SkillFrame==Track.Second)){
            const bool TouchLeft=(P.ActiveSkillType==1 && Left)!=(P.SkillFrame==Track.Second);
            if(FParse::Param(FCommandLine::Get(),TEXT("Cut26"))){
                UE_LOG(LogTemp,Display,TEXT("Lock34 frame=%d support=%d posZ=%.2f ground=%d recover=%.2f section=%d detail=%d skill=%d"),
                    P.SkillFrame,SkillBaseFoot,P.Pos.Z,Performance.Grounded,Recovery,LastSection,Detail,int(P.ActiveSkillType));
            }
            const FVector Point=P.ActiveSkillType==2?
                Athlete->GetSocketTransform(TouchLeft?TEXT("ball_l"):TEXT("ball_r")).TransformPosition(Sole[!TouchLeft]):
                Athlete->GetSocketTransform(TouchLeft?TEXT("foot_l"):TEXT("foot_r")).TransformPosition(InsideLocal[!TouchLeft]);
            const FVector BallAtHit=FVector(P.SkillContact.X,P.SkillContact.Y,P.SkillContact.Z)*100.;
            UE_LOG(LogTemp,Display,TEXT("Touch32 id=%d frame=%d footL=%d error_cm=%.3f"),int(P.ActiveSkillType),P.SkillFrame,int(TouchLeft),FMath::Abs((Point-BallAtHit).Size()-11.));
        }
    }
#endif
#if WITH_EDITOR
    // Collect actual rendered samples separately from scripted routes, including failed locks.
    static const bool ProfileRun=FParse::Param(FCommandLine::Get(),TEXT("Side25"));
    if(ProfileRun && Speed>2.f){
        auto Point=[&](FName Name){return GetActorTransform().InverseTransformPosition(Athlete->GetSocketLocation(Name));};
        const FVector Spine=Point(TEXT("neck_01"))-Point(TEXT("pelvis"));
        const FVector LegL=Point(TEXT("calf_l"))-Point(TEXT("thigh_l"));
        const FVector LegR=Point(TEXT("calf_r"))-Point(TEXT("thigh_r"));
        UE_LOG(LogTemp,Display,TEXT("Form25 %llu %.3f %.3f %.3f %.3f %.3f %.3f"),(unsigned long long)GFrameCounter,Speed,Cycle,
            FMath::RadiansToDegrees(FMath::Atan2(Spine.X,Spine.Z)),FMath::RadiansToDegrees(FMath::Atan2(LegL.X,-LegL.Z)),FMath::RadiansToDegrees(FMath::Atan2(LegR.X,-LegR.Z)),
            FMath::Abs(Point(TEXT("foot_l")).X-Point(TEXT("foot_r")).X));
    }
    static const bool CutReview=FParse::Param(FCommandLine::Get(),TEXT("Cut26"));
    if(CutReview && !Keeper){
        auto Point=[&](FName Name){return GetActorTransform().InverseTransformPosition(Athlete->GetSocketLocation(Name));};
        const FVector Back=Point(TEXT("neck_01"))-Point(TEXT("pelvis"));
        UE_LOG(LogTemp,Display,TEXT("Body26 %llu %d %.3f %.3f %.3f %.3f %.3f %.3f %.3f %s"),(unsigned long long)GFrameCounter,P.Index,Speed,GetActorRotation().Yaw,
            Back.Y,Point(TEXT("pelvis")).Z,Point(TEXT("upperarm_l")).X-Point(TEXT("upperarm_r")).X,Point(TEXT("hand_l")).X-Point(TEXT("hand_r")).X,P.BraceTime,*Key.ToString());
    }
    static const bool Survey=FParse::Param(FCommandLine::Get(),TEXT("StadiumSeason"));
    if(Survey && Performance.Observed && (Switch || Hit || (P.SettleTime>0 && LastSection==3 && Performance.SupportAge<=SafeDt))){
        const FName PlayerTrack=CurrentPresentation();
        UE_LOG(LogTemp,Display,TEXT("Live34 frame=%llu minute=%.3f player=%d motion=%s sample=%.2f mirror=%d role=%d speed=%.2f hit=%d section=%d"),
            (unsigned long long)GFrameCounter,Performance.Time,P.Index,*PlayerTrack.ToString(),
            Performance.Clip?Performance.Frame:Time*60.f,Performance.Clip && Performance.Mirrored,
            int(P.Profile.RoleCode),Speed,Hit,LastSection);
    }
    if(Survey && P.Index<22 && AccuracyLogged!=P.AccuracySerial){
        AccuracyLogged=P.AccuracySerial;
        const auto& A=P.LastAccuracy;
        const auto& C=P.LastStrikeContext;
        UE_LOG(LogTemp,Display,TEXT("Accuracy34 clock=%.3f actor=%d id=%u style=%s tier=%d difficulty=%.4f balance=%.4f contact=%.4f turn=%.2f shift=%.2f height=%.2f extra=%.3f applied=%.3f relief=%.2f"),
            Performance.Time,P.Index,P.AccuracySerial,UTF8_TO_TCHAR(YSim::StrikePose(A.Style).Name),int(A.Tier),
            A.Difficulty,A.Instability,A.Contact,C.TurnDeg,C.OffsetCm,C.HeightErrorCm,A.ExtraHalfAngleDeg,A.AppliedDeg,A.Relief);
    }
    if(Survey && P.Index<22 && Detail<2 && !Keeper && !Strike && Speed>2.4f && !Recovery && !Changed){
        for(int S=0;S<2;++S){
            FVector Heel,Tip;
            if(BootEnds(S,Heel,Tip) && Tip.Z<6.2){
                if(Locked[S] && Replant[S]<=0)
                    UE_LOG(LogTemp,Display,TEXT("Support33 %llu %d %d %.2f %.2f %.3f %.3f"),(unsigned long long)GFrameCounter,P.Index,S,Tip.X,Tip.Y,RecoveryLoad,P.BraceTime);
                UE_LOG(LogTemp,Display,TEXT("Stance25 %llu %d %d %.2f %.2f %.2f %.2f %.2f"),(unsigned long long)GFrameCounter,P.Index,S,Tip.X,Tip.Y,Tip.Z,Root.X,Root.Y);
            }
        }
    }
#endif
    if(Hit && Kick)
    {
        const FVector Point=Athlete->GetSocketTransform(Left?TEXT("foot_l"):TEXT("foot_r")).TransformPosition(StrikePoint(!Left,P.StrikeType));
        const FVector Centre=FVector(P.ContactBall.X,P.ContactBall.Y,P.ContactBall.Z)*100.;
        UE_LOG(LogTemp,Display,TEXT("BootMarker %d error_cm %.2f shift %.1f ball_z %.2f foot_z %.2f left %d"),P.StrikeType,FMath::Abs((Point-Centre).Size()-11.),Correction.Size(),Centre.Z,Point.Z,Left);
    }
}

// Component-space analytic chains. Blend local transforms first so joints keep their lengths.
void AFootballPlayerActor::SolvePose(TArray<FTransform>& B,const YSim::FSimPlayer& P,bool Switch,bool Hit,bool Strike,bool Carry,float Dt,float Alpha)
{
    const bool PriorStep=Performance.HasSwing;
    Performance.HasSwing=false;
    const auto& Ref=Variants[Detail]->GetRefSkeleton();
    if(B.Num()!=Ref.GetNum() || B.IsEmpty()) return;
    const float Speed=P.Vel.Len2D();
    const float Drive=(!Keeper && !Performance.OnCue && !Performance.Throwing && !Performance.Rising && !Strike && !Recovery && P.Pos.Z<.04f && LastSection<2 &&
        (ActiveMotion==TEXT("Move_Sprint") || ActiveMotion==TEXT("Move_Jog") ||
         ActiveMotion==TEXT("Take25_01R") || ActiveMotion==TEXT("Take25_01L")))?
        FMath::SmoothStep(3.2f,7.2f,Speed)*(Carry?.83f:1.f)*(Performance.IsStride?.63f:1.f):0.f;
    if(P.Relaxed<=0 && !Performance.Contest.InUse() && !Performance.Clip && Detail>1 && Brake<.05f && FMath::Abs(Cut)<.08f && Drive<=0 && !Strike && !Carry && !Keeper && P.BraceTime<=0 && RecoveryLoad<=0 && P.AirLeapTimer<=0 && !P.bInCornerBoxReady && !Switch && Transition<=0 && (!UseBodyFit() || !BodyFit.HasLengths())){
        // No full FK/IK pass for distant locomotion. Preserve the local pose for the next transition.
        const auto Raw=Athlete->GetBoneSpaceTransformsView();
        if(Raw.Num()==B.Num()){
            LastPose.Reset(B.Num()); LastPose.Append(Raw.GetData(),Raw.Num());
            Replant[0]=Replant[1]=0;Locked[0]=Locked[1]=false;
            return;
        }
    }
    if(Switch && LastPose.Num()==B.Num())
    {
        const bool Entry=Performance.Contest.Full && Performance.Contest.Interaction.Event.Age<.12f;
        BlendFrom=Entry && PriorContest.Num()==B.Num()?PriorContest:LastPose;
        Duration=Performance.Contest.Full?Performance.Contest.Entry:LastSection==4?.075f:Strike?FMath::Min(.11f,FMath::Max(.016f,P.WindTicks/60.f)):Keeper?.17f:.135f;
        Transition=Duration;
    }
    if(Performance.Stop.Diving && !Performance.Stop.Cradling)
        Transition=FMath::Min(Transition,FMath::Max(0.f,-Performance.Stop.Beat));
    if(Performance.MotionName==TEXT("KeeperGather") && Performance.Gather.Grip>.01f && !Performance.Stop.Cradling)
        Transition=FMath::Min(Transition,.12f*(1.f-Performance.Gather.Grip));
    if(Performance.Trapping && (Performance.Receipt.Marker || Performance.Receipt.Primed))
        Transition=FMath::Min(Transition,FMath::Max(0.f,Performance.Receipt.Lead));
    if(Performance.Air.Active)Transition=FMath::Min(Transition,FMath::Max(0.f,-Performance.Air.Position()));
    Transition=(Hit || (Switch && LastSection==3))?0.f:FMath::Max(0.f,Transition-Dt);
    LastPose.SetNum(B.Num());
    for(int I=B.Num()-1;I>=0;--I)
    {
        const int Parent=Ref.GetParentIndex(I);
        LastPose[I]=Parent<0?B[I]:B[I].GetRelativeTransform(B[Parent]);
        if(Transition>0 && BlendFrom.Num()==B.Num())
            LastPose[I].BlendWith(BlendFrom[I],FMath::SmoothStep(0.f,1.f,Transition/Duration));
    }
    auto FK=[&](int Start){
        for(int I=Start;I<B.Num();++I){
            int Parent=Ref.GetParentIndex(I);
            B[I]=Parent<0?LastPose[I]:LastPose[I]*B[Parent];
        }
    };
    if(Transition>0) FK(0);
    if(P.Relaxed<=0 && !Performance.Contest.InUse() && !Performance.Clip && Detail>1 && Brake<.05f && FMath::Abs(Cut)<.08f && Drive<=0 && !Strike && !Carry && !Keeper && P.BraceTime<=0 && RecoveryLoad<=0 && P.AirLeapTimer<=0 && !P.bInCornerBoxReady){Replant[0]=Replant[1]=0;Locked[0]=Locked[1]=false;return;}
    // Keep the transition history independent of IK offsets to prevent feedback drift.
    TArray<FTransform,TInlineAllocator<64>> Local;
    Local.Append(LastPose.GetData(),B.Num());
    auto Update=[&](int Start){
        for(int I=Start;I<B.Num();++I){
            int Parent=Ref.GetParentIndex(I);
            B[I]=Parent<0?Local[I]:Local[I]*B[Parent];
        }
    };
    auto Bone=[&](FName Name){return Athlete->GetBoneIndex(Name);};
    const int Hip=Bone(TEXT("pelvis")), Chest=Bone(TEXT("spine_02"));
    if(Hip<0 || Chest<0) return;
    const FTransform World=Athlete->GetComponentTransform();
    // Component X points to the player's left. Use the actual elbow excursion as the
    // driver so the clavicles, arm swing and wrists stay in phase across clip changes.
    auto BendJoint=[&](int Joint,const FVector& Axis,double Angle){
        if(Joint<=0 || FMath::Abs(Angle)<.0001) return;
        const FVector ParentAxis=B[Ref.GetParentIndex(Joint)].GetRotation().UnrotateVector(Axis);
        Local[Joint].SetRotation((FQuat(ParentAxis,Angle)*Local[Joint].GetRotation()).GetNormalized());
    };
    if(Performance.Air.Load>.01f && !Performance.Air.Active && Performance.Grounded && !Carry && !Strike && !Recovery){
        const double Pre=Performance.Air.Load;
        BendJoint(Chest,FVector::ForwardVector,-.085*Pre);
        BendJoint(Bone(TEXT("neck_01")),FVector::ForwardVector,.19*Pre);
        BendJoint(Bone(TEXT("upperarm_l")),FVector::RightVector,-.16*Pre);
        BendJoint(Bone(TEXT("upperarm_r")),FVector::RightVector,.16*Pre);
        Local[Hip].AddToTranslation(B[Ref.GetParentIndex(Hip)].InverseTransformVector(FVector(0,0,-4.*Pre)));
        Update(Hip);
    }
    if(Keeper && P.ReboundWindow>0.f && !Performance.Air.Active && !Performance.Grounded &&
       !Strike && !Performance.Throwing && !Performance.OnCue){
        // While lying on the shoulder the longitudinal spine axis is close
        // to horizontal. Let the eyes lead and the rib cage turn last.
        const int WatchNeck=Bone(TEXT("neck_01")),WatchHead=Bone(TEXT("head"));
        if(WatchNeck>0 && WatchHead>0){
            const double Open=1.-FMath::SmoothStep(1.83,2.13,double(P.ReboundWindow));
            const double Angle=FMath::DegreesToRadians(Performance.GazeYaw)*Open;
            const FVector LongAxis=(B[WatchNeck].GetLocation()-B[Hip].GetLocation()).GetSafeNormal();
            if(!LongAxis.IsNearlyZero()){
                BendJoint(WatchHead,LongAxis,Angle*.68);
                BendJoint(WatchNeck,LongAxis,Angle*.37);
                BendJoint(Chest,FVector::UpVector,Angle*.16);
                Update(Chest);
            }
        }
    }
    if(Performance.Grounded && !Recovery && P.Pos.Z<.04f && !ActorHasTag(TEXT("PenaltyRegret")) &&
        (Performance.Observed || !LiveBall.IsNearlyZero()) && LastSection!=4 && !P.bInCornerBoxReady){
        const double Yaw=FMath::DegreesToRadians(Performance.GazeYaw);
        const double Pitch=FMath::DegreesToRadians(Performance.GazePitch*(1.f-P.Relaxed)-33.f*P.Relaxed);
        BendJoint(Chest,FVector::ForwardVector,-.09*P.Relaxed);
        const double Breath=FMath::Sin(Performance.Clock*(2.85+Performance.Fatigue*2.6)+P.Index*2.2);
        const int Neck=Bone(TEXT("neck_01")),Head=Bone(TEXT("head"));
        BendJoint(Chest,FVector::ForwardVector,Breath*(.009+.008*Performance.Fatigue));
        BendJoint(Chest,FVector::UpVector,Yaw*.10);
        BendJoint(Neck,FVector::UpVector,Yaw*.39);
        BendJoint(Neck,FVector::ForwardVector,Pitch*.32);
        BendJoint(Head,FVector::UpVector,Yaw*.37);
        BendJoint(Head,FVector::ForwardVector,Pitch*.34);
        Update(Chest);
    }
    if(Strike && Performance.Clip && !Performance.Throwing && !Performance.OnCue && !Recovery){
        const auto Delivery=P.WindTicks?P.PendingStrike.Style:P.LastAccuracy.Style;
        if(Delivery!=YSim::EStrikeTechnique::Auto){
            const float Beat=Hit?0.f:P.WindTicks?-float(P.WindTicks):(.31f-P.AnimTimer)*60.f;
            const auto& Touch=P.WindTicks?P.PendingStrike:P.LastStrikeContext;
            const float PressureAtImpact=FMath::Max(Touch.Impact,P.BraceTime>0.f?P.ImpactLoad:0.f);
            const auto CounterSwing=FPlayerStrikeBalance::Sample(Delivery,Beat,P.ExitVelocity.Len2D(),
                Performance.Fatigue,PressureAtImpact,P.ShoulderSide);
            const double Sign=P.Profile.LeftFoot?-1.:1.;
            // The weights are finite pulses in sample time. Upper-body motion never
            // feeds back into the next frame's pose or displaces the planted boot.
            const int Waist=Bone(TEXT("spine_01"));
            BendJoint(Waist,FVector::ForwardVector,-.45*CounterSwing.Flex);
            BendJoint(Chest,FVector::ForwardVector,-.55*CounterSwing.Flex);
            BendJoint(Waist,FVector::RightVector,.39*Sign*CounterSwing.Lean);
            BendJoint(Chest,FVector::RightVector,.61*Sign*CounterSwing.Lean);
            BendJoint(Waist,FVector::UpVector,.35*Sign*CounterSwing.Twist);
            BendJoint(Chest,FVector::UpVector,.65*Sign*CounterSwing.Twist);
            for(int S=0;S<2;++S){
                const double HandSide=S?-1.:1.;
                const bool Supporting=(S==int(P.Profile.LeftFoot));
                const int Blade=Bone(S?TEXT("clavicle_r"):TEXT("clavicle_l"));
                const int Arm=Bone(S?TEXT("upperarm_r"):TEXT("upperarm_l"));
                const int Elbow=Bone(S?TEXT("lowerarm_r"):TEXT("lowerarm_l"));
                const double Spread=Supporting?CounterSwing.Reach:CounterSwing.Open;
                const double Arc=Supporting?-.65*CounterSwing.Sweep:CounterSwing.Sweep;
                BendJoint(Blade,FVector::RightVector,-.25*HandSide*Spread);
                BendJoint(Blade,FVector::UpVector,HandSide*Arc*.31);
                BendJoint(Arm,FVector::RightVector,-.75*HandSide*Spread);
                BendJoint(Arm,FVector::ForwardVector,Arc);
                BendJoint(Elbow,FVector::ForwardVector,(Supporting?.53:1.)*CounterSwing.Elbow);
            }
            const int Neck=Bone(TEXT("neck_01"));
            BendJoint(Neck,FVector::RightVector,-.83*Sign*CounterSwing.Lean);
            BendJoint(Neck,FVector::UpVector,-.65*Sign*CounterSwing.Twist);
            BendJoint(Neck,FVector::ForwardVector,.54*CounterSwing.Flex+CounterSwing.LiftEyes);
            Update(Waist>0?Waist:Chest);
        }
    }
    if(ActorHasTag(TEXT("PenaltyRegret"))){
        BendJoint(Chest,FVector::ForwardVector,-.21);
        BendJoint(Bone(TEXT("neck_01")),FVector::ForwardVector,-.36);
        BendJoint(Bone(TEXT("clavicle_l")),FVector::RightVector,.12);
        BendJoint(Bone(TEXT("clavicle_r")),FVector::RightVector,-.12);
        Update(Chest);
    }
    // Procedural aerial header / defensive headed clearance pose (V3.1 rig, zero extra assets needed)
    if(!Performance.Clip && P.AirLeapTimer>0.f && ActiveMotion!=TEXT("V32Head") && P.AnimState==YSim::EActionAnim::Header){
        const float T=FMath::Clamp(1.f-P.AirLeapTimer/FMath::Max(0.1f,P.AirLeapDuration),0.f,1.f);
        const float Arch=FMath::Sin(T*PI);
        const float Snap=T<0.44f?(-0.34f*FMath::SmoothStep(0.05f,0.44f,T)):(P.bAirClearPose?0.28f*FMath::SmoothStep(0.44f,0.68f,T):-0.46f*FMath::SmoothStep(0.44f,0.62f,T)*(1.f-FMath::SmoothStep(0.66f,0.98f,T)));
        const double PitchSpine=P.bAirClearPose?(Arch*0.30):(-Snap);
        BendJoint(Bone(TEXT("spine_01")),FVector::ForwardVector,PitchSpine*0.55);
        BendJoint(Chest,FVector::ForwardVector,PitchSpine*0.75);
        BendJoint(Bone(TEXT("neck_01")),FVector::ForwardVector,P.bAirClearPose?(Arch*0.26):(Snap*0.85));
        // Flare arms for mid-air balance without clipping
        BendJoint(Bone(TEXT("upperarm_l")),FVector::RightVector,-0.48*Arch);
        BendJoint(Bone(TEXT("upperarm_r")),FVector::RightVector,0.48*Arch);
        BendJoint(Bone(TEXT("lowerarm_l")),FVector::ForwardVector,0.35*Arch);
        BendJoint(Bone(TEXT("lowerarm_r")),FVector::ForwardVector,0.35*Arch);
        Update(Hip);
    }
    // Subtle corner-kick box jostling / alert ready posture before delivery
    if(P.bInCornerBoxReady && P.AirLeapTimer<=0.f && Speed<0.6f){
        const float Sway=FMath::Sin(P.JostlePhase);
        BendJoint(Bone(TEXT("spine_01")),FVector::ForwardVector,-0.10);
        BendJoint(Chest,FVector::UpVector,0.065*Sway);
        BendJoint(Bone(TEXT("upperarm_l")),FVector::RightVector,-0.16);
        BendJoint(Bone(TEXT("upperarm_r")),FVector::RightVector,0.16);
        Update(Hip);
    }
    if(Drive>.02f && P.BraceTime<=0){
        const double Power=Drive*(1.-.5*Brake)*(1.-.65*RecoveryLoad);
        for(int S=0;S<2;S++){
            const int Clav=Bone(S?TEXT("clavicle_r"):TEXT("clavicle_l"));
            const int Arm=Bone(S?TEXT("upperarm_r"):TEXT("upperarm_l"));
            const int Elbow=Bone(S?TEXT("lowerarm_r"):TEXT("lowerarm_l"));
            const int Hand=Bone(S?TEXT("hand_r"):TEXT("hand_l"));
            if(Clav<0 || Arm<0 || Elbow<0 || Hand<0) continue;
            const double Sign=S?-1.:1.;
            const auto SwingVector=B[Elbow].GetLocation()-B[Arm].GetLocation();
            const double Forward=FMath::Clamp(SwingVector.Y/21.,-1.,1.);
            const double Lead=FMath::Clamp((B[Hand].GetLocation().Y-B[Arm].GetLocation().Y-15.)/33.,-1.,1.);
            BendJoint(Clav,FVector::UpVector,Sign*.094*Forward*Power);
            BendJoint(Clav,FVector::RightVector,-Sign*(.056+.048*Forward)*Power);
            BendJoint(Arm,FVector::ForwardVector,.092*Forward*Power);
            BendJoint(Arm,FVector::RightVector,-Sign*(.062+.08*FMath::Abs(Cut))*Power);
            BendJoint(Elbow,FVector::ForwardVector,(.145*Lead+.046)*Power);
            BendJoint(Hand,FVector::ForwardVector,-.10*Lead*Power);
        }
        BendJoint(Bone(TEXT("spine_03")),FVector::UpVector,-.06*Cut*Power);
    }
    if(Drive>0){
        // Mesh forward is +Y. Spread the lean over the lumbar and thoracic joints.
        auto Swing=[&](int Joint,double Angle){
            if(Joint<=0) return;
            const auto Axis=B[Ref.GetParentIndex(Joint)].GetRotation().UnrotateVector(FVector::ForwardVector);
            Local[Joint].SetRotation((FQuat(Axis,Angle*Drive)*Local[Joint].GetRotation()).GetNormalized());
        };
        Swing(Bone(TEXT("spine_01")),-.122);
        Swing(Chest,-.076);
        Swing(Bone(TEXT("neck_01")),.133);
        // Open the airborne leg while the opposite boot remains available to the stance solver.
        const int Feet[]={Bone(TEXT("foot_l")),Bone(TEXT("foot_r"))};
        if(Feet[0]>0 && Feet[1]>0){
            for(int S=0;S<2;S++){
                const int Foot=Feet[S], Knee=Ref.GetParentIndex(Foot), Thigh=Ref.GetParentIndex(Knee);
                const double Split=B[Foot].GetLocation().Y-B[Feet[1-S]].GetLocation().Y;
                const double Lift=World.TransformPosition(B[Foot].TransformPosition(HeelLocal[S])).Z;
                const double Free=FMath::SmoothStep(5.,16.,Lift);
                const double Open=FMath::SmoothStep(12.,93.,FMath::Abs(Split));
                Swing(Thigh,(Split>0?.161:-.255)*Open*Free);
                Swing(Foot,(Split>0?-.145:.148)*Open*Free);
            }
        }
        Update(Hip);
        if(P.Relaxed<=0 && !Performance.Contest.InUse() && !Performance.Clip && Detail>1 && Brake<.05f && FMath::Abs(Cut)<.08f && !Carry && P.BraceTime<=0 && RecoveryLoad<=0){Replant[0]=Replant[1]=0;Locked[0]=Locked[1]=false;return;}
    }
    int Foot[2]={Bone(TEXT("foot_l")),Bone(TEXT("foot_r"))};
    auto Aim=[&](int Joint,int End,FVector Target){
        const FVector O=B[Joint].GetLocation();
        const auto D=FQuat::FindBetweenVectors(B[End].GetLocation()-O,Target-O);
        const auto Q= D*B[Joint].GetRotation();
        Local[Joint].SetRotation((B[Ref.GetParentIndex(Joint)].GetRotation().Inverse()*Q).GetNormalized());
        // Only the chain is read before Update(End) propagates to toes or fingers.
        B[Joint]=Local[Joint]*B[Ref.GetParentIndex(Joint)];
        B[End]=Local[End]*B[Joint];
    };
    auto Solve=[&](int End,FVector Target){
        const int Knee=Ref.GetParentIndex(End),Thigh=Ref.GetParentIndex(Knee);
        const FVector Root=B[Thigh].GetLocation(),Mid=B[Knee].GetLocation(),Tip=B[End].GetLocation();
        const auto Rot=B[End].GetRotation();
        const double A=(Mid-Root).Size(),C=(Tip-Mid).Size();
        const FVector Axis=(Target-Root).GetSafeNormal();
        if(Axis.IsNearlyZero() || A<1 || C<1) return;
        const double D=FMath::Clamp((Target-Root).Size(),FMath::Abs(A-C)+.01,A+C-.005);
        const double X=(A*A-C*C+D*D)/(2*D);
        FVector Bend=FVector::VectorPlaneProject(Mid-Root,(Tip-Root).GetSafeNormal());
        Bend=FVector::VectorPlaneProject(Bend,Axis).GetSafeNormal();
        if(Bend.IsNearlyZero()){
            // A nearly extended knee has no stable bend normal.
            Bend=FVector::VectorPlaneProject(FVector::RightVector,Axis).GetSafeNormal();
            if(Bend.IsNearlyZero())return;
        }
        const double Arc=FMath::Sqrt(FMath::Max(0.,A*A-X*X));
        // A planted boot keeps its target. The knee still has one angular
        // degree of freedom about the hip-to-ankle line. Give the runner beside
        // it room to pass without shortening either leg segment.
        if(Arc>2. && Performance.SharedContact && !Keeper && !Strike && !Performance.OnCue &&
           !Performance.Trapping && !Performance.Air.Active && !Performance.Throwing && !Recovery &&
           P.SkillTimer<=0.f && Performance.Contest.Interaction.Guard()>.01f &&
           (End==Foot[0] || End==Foot[1])){
            const auto& Pressure=Performance.Contest.Interaction;
            const FVector Hinge=World.TransformPosition(Root+Axis*X)-GetActorLocation();
            const double Radius=World.TransformVector(Bend*Arc).Size();
            for(const auto& S:Pressure.Sides){
                if(S.Guard<.01f || S.Distance>.97f || S.Kind==PlayerContact::Shape::Low)continue;
                const FVector N(S.Normal.X,S.Normal.Y,0.);
                const FVector Normal=World.InverseTransformVectorNoScale(N);
                const FVector Projection=FVector::VectorPlaneProject(Normal,Axis);
                const double Span=Projection.Size();
                const double Frontal=S.Front>.2f && !S.Parallel?.92:0.;
                const double Amount=FMath::Max(Frontal,FMath::SmoothStep(.23,.81,FMath::Abs(double(S.Side))))*S.Guard;
                if(Span<.1 || Amount<.001)continue;
                const double Limit=S.Distance*50.-S.Width*50.-9.95;
                const double Projected=FVector::DotProduct(Hinge,N)+Radius*FVector::DotProduct(Bend,Projection);
                if(Projected<Limit)continue;
                const double Along=FVector::DotProduct(Bend,Projection)/Span;
                const double To=FMath::Clamp(Along-(Projected-Limit)/FMath::Max(.2,Radius*Span),-.95,1.);
                const double Change=FMath::Clamp(FMath::Acos(To)-FMath::Acos(FMath::Clamp(Along,-1.,1.)),0.,.68)*Amount;
                const double Turn=FVector::DotProduct(FVector::CrossProduct(Axis,Bend),Projection)>0.?-1.:1.;
                Bend=FQuat(Axis,Turn*Change).RotateVector(Bend);
            }
        }
        Aim(Thigh,Knee,Root+Axis*X+Bend*Arc);
        B[End]=Local[End]*B[Knee];
        Aim(Knee,End,Root+Axis*D);
        Local[End].SetRotation((B[Knee].GetRotation().Inverse()*Rot).GetNormalized());
        Update(End);
    };
    using State=YSim::EActionAnim;
#include "PlayerContactPose.inl"
#include "PlayerContactSupport.inl"
    if(Performance.OnCue){
        if(Keeper && P.Distribution.Visible() && Performance.Clip &&
           (Performance.MotionName==TEXT("Underarm") || Performance.MotionName==TEXT("KeeperThrow")))
        {
            // Fit one glove during the arm swing. The physics step may have
            // moved the free ball by the time the release pose is rendered.
            const auto& Delivery=P.Distribution;
            const int PalmSide=P.Profile.LeftFoot?0:1;
            const int WristIndex=Bone(PalmSide?TEXT("hand_r"):TEXT("hand_l"));
            if(WristIndex>0 && (Delivery.Holding() || Delivery.Contact()))
            {
                const auto& Release=Delivery.AtRelease;
                const FVector Centre=Delivery.Contact()?FVector(Release.X,Release.Y,Release.Z)*100.:LiveBall;
                const FVector PalmSite=World.TransformPosition(B[WristIndex].TransformPosition(Palm[PalmSide]));
                FVector Site=PalmSite;
                if(Delivery.Frame>=Delivery.Marker()-4 && UseBodyFit())
                {
                    float Weights[11]{};
                    ContactWeights(Weights);
                    FVector Registered;
                    if(Performance.Binding.Surface(Performance.Clip,0,B,Performance.MirrorSample(),Weights,Registered))
                        Site=FMath::Lerp(PalmSite,World.TransformPosition(Registered),
                            FMath::SmoothStep(-4.,0.,double(Delivery.Frame-Delivery.Marker())));
                }
                const FVector Offset=Site-Centre;
                const FVector PalmDelta=Offset.GetSafeNormal()*(11.-Offset.Size());
                Solve(WristIndex,B[WristIndex].GetLocation()+
                    World.InverseTransformVector(PalmDelta.GetClampedToMaxSize(17.)));
            }
        }
        // The lead foot of the runner already clears the bent knee. Only the
        // trailing boot changes height during the measured airborne interval.
        const auto& Contact=Performance.Contest;
        const auto& Reach=Contact.AnkleCm;
        const FVector AnchorDelta(Reach.X,Reach.Y,Reach.Z);
        const int SwingBoot=Foot[Contact.LeftBoot?0:1];
        if(Contact.Full && SwingBoot>0 && AnchorDelta.SizeSquared()>.000004){
            const FVector Move=World.InverseTransformVector(AnchorDelta);
            Solve(SwingBoot,B[SwingBoot].GetLocation()+Move);
        }
        const int Trail=Foot[Contact.Mirror?0:1];
        if(Contact.Full && Trail>0 && FMath::Abs(Contact.TrailCm)>.002f){
            const FVector Lift=World.InverseTransformVector(FVector(0.,0.,Contact.TrailCm));
            Solve(Trail,B[Trail].GetLocation()+Lift);
        }
        ProtectSoles();
        Locked[0]=Locked[1]=false;Replant[0]=Replant[1]=0;
        return;
    }
    if(Performance.Throwing){
        // Bring the palms around the same ball, allowing the elbows to bend. Work
        // in world centimetres so larger characters still grip the 22 cm ball.
        const int Hands[]={Bone(TEXT("hand_l")),Bone(TEXT("hand_r"))};
        const float T=Performance.Frame-Performance.Clip->Marker();
        if(Hands[0]>0 && Hands[1]>0 && T<7.f){
            const FVector A=World.TransformPosition(B[Hands[0]].TransformPosition(Palm[0]));
            const FVector C=World.TransformPosition(B[Hands[1]].TransformPosition(Palm[1]));
            // The reference sphere is relative to the moving root. Retain its arc
            // around the head, then use the same palm spacing for short and tall actors.
            const auto Sample=FPlayerMotionBank::Get().At(*Performance.Clip,
                FMath::Min(Performance.Frame,Performance.Clip->Marker()),Performance.Mirrored);
            FVector Center=(A+C-ThrowGrip(0)-ThrowGrip(1))*.5;
            if(Performance.Clip->HasBall){
                const FVector Reference=World.TransformPosition(Sample.ReviewBall-Sample.Root);
                Center+=(Reference-Center).GetClampedToMaxSize(7.);
            }
            const FVector Head=World.TransformPosition(B[Bone(TEXT("head"))].GetLocation());
            // Keep a free channel above the forehead when swinging through.
            const double Ahead=FVector::DotProduct(Center-Head,GetActorForwardVector());
            if(FMath::Abs(Ahead)<21. && Center.Z>Head.Z-8.)
                Center.Z=FMath::Max(Center.Z,Head.Z+24.-FMath::Square(Ahead)*.025);
            const double Contact=1.-FMath::SmoothStep(0.f,7.f,T);
            for(int K=0;K<2;K++){
                const FVector Grip=Center+ThrowGrip(K);
                const FVector Error=World.InverseTransformVector(Grip-(K?C:A));
                Solve(Hands[K],B[Hands[K]].GetLocation()+Error.GetClampedToMaxSize(24.)*Contact);
            }
        }
    }
    if(Performance.Clip && Performance.Air.Active && P.AirLeapTimer>0.f){
        const auto& Air=Performance.Air;
        const double Lift=Air.Lift(P.AirLeapDuration);
        const int Skull=Bone(TEXT("head"));
        const bool UseHands=Keeper && Air.Winner;
        if(Skull>0){
            const FVector Base=GetActorLocation()-FVector(0,0,P.Pos.Z*100.);
            const FVector Forward=GetActorForwardVector();
            const FVector Drift(Air.Shift.X*100.,Air.Shift.Y*100.,0.);
            const double Stretch=FMath::Clamp(1.0-double(P.Profile.HeightM)*.18,.6,.75);
            const double ClaimIn=UseHands && Air.Claim?FMath::SmoothStep(.018,.34,double(Air.Position())):0.;
            // Keep the ascent in one frame of reference. The simulation supplies
            // the leap altitude, so remove the clip's duplicate pelvis rise.
            const double ClipRise=FMath::Clamp(B[Hip].GetLocation().Z-90.,0.,70.);
            const double SimLift=double(P.Pos.Z)*100.;
            const double Weight=FMath::SmoothStep(0.,.53,Lift);
            const double Advance=Lift*Lift*(1.-ClaimIn);
            FVector Offset=Drift*(Stretch*Advance);
            // Two players may aim for the same high ball. Keep the elevated
            // shoulder pair on opposite sides of the contest line. The winning
            // forehead still owns the ball pose. The loser yields earlier.
            if(!UseHands && Performance.SharedContact){
                const auto& Contest=Performance.Contest.Interaction;
                const FVector AtHip=World.TransformPosition(B[Hip].GetLocation())-GetActorLocation();
                for(const auto& Lane:Contest.Sides){
                    if(Lane.Guard<=.001 || Lane.Distance>1.22f)continue;
                    const FVector N(Lane.Normal.X,Lane.Normal.Y,0.);
                    const double Demand=FVector::DotProduct(AtHip+Offset,N);
                    const double Shoulder=FMath::Abs(FVector::DotProduct(N,GetActorRightVector()));
                    const double Edge=18.5+9.4*Shoulder+1.35*BodyFit.Shape[0]+(Air.Winner?-1.9:2.4);
                    const double Supply=Lane.Distance*50.-Lane.Width*50.-Edge;
                    const double Pressure=FMath::SmoothStep(.0,.56,double(Lane.Guard));
                    Offset-=N*FMath::Clamp(Demand-Supply,0.,26.)*Pressure;
                }
            }
            Offset.Z=(100.*P.AirLeapHeight*Lift-SimLift)-ClipRise*World.GetScale3D().Z*Weight;
            const FVector Fore=World.TransformPosition(B[Skull].TransformPosition(Forehead));
            const double Wanted=100.*Air.Aim.Z-(UseHands?34.:5.);
            Offset.Z+=FMath::Clamp(Wanted-Fore.Z-Offset.Z,-36.,32.)*Advance;
            if(Air.LastHipZ>12.f && Dt>.0001f && Dt<.16f){
                const double RelativeHip=World.TransformPosition(B[Hip].GetLocation()).Z-Base.Z;
                const double SpeedLimit=FMath::Clamp(FMath::Sqrt(19.62*P.AirLeapHeight)+1.15,3.55,4.85);
                // Track a realistic centre of mass even when the jump was
                // awarded in a single game tick after a late deflection.
                const double MaxVertical=Dt*100.*SpeedLimit;
                Offset.Z=FMath::Clamp(RelativeHip+Offset.Z,Air.LastHipZ-MaxVertical,
                                      Air.LastHipZ+MaxVertical)-RelativeHip;
            }
            // The sampled head and hands are always used for the contact point,
            // including the scaled-down and tall variants of a player.
            Local[Hip].AddToTranslation(B[Ref.GetParentIndex(Hip)].InverseTransformVector(World.InverseTransformVector(Offset)));
            Update(Hip);
            if(UseHands){
                const int Hands[]={Bone(TEXT("hand_l")),Bone(TEXT("hand_r"))};
                if(Hands[0]>0 && Hands[1]>0){
                    const FVector L=World.TransformPosition(B[Hands[0]].TransformPosition(Palm[0]));
                    const FVector R=World.TransformPosition(B[Hands[1]].TransformPosition(Palm[1]));
                    FVector Centre=Base+Forward*42.+Drift*(Stretch*Advance);
                    Centre.Z=100.*Air.Aim.Z;
                    if(Air.Claim){
                        const FVector Protect=Base+Forward*32.+FVector(0,0,121.*World.GetScale3D().Z);
                        Centre=FMath::Lerp(Centre,Protect,ClaimIn);
                    }
                    const double Strength=FMath::SmoothStep(-.145,-.018,double(Air.Position()))*
                        (Air.Claim?1.:1.-FMath::SmoothStep(.006,.16,double(Air.Position())));
                    const FVector Along=GetActorRightVector();
                    // Both wrists belong to the same ball. Project that ball into
                    // the reachable volume of the two arms before solving either
                    // elbow. No reach correction can stretch the arm or turn the
                    // torso at the last instant on a tall catch.
                    FVector Offsets[2],Shoulders[2];
                    double ReachCm[2];
                    for(int S=0;S<2;++S){
                        const int H=Hands[S],Bend=Ref.GetParentIndex(H),Top=Ref.GetParentIndex(Bend);
                        const FVector Relative=Air.Claim?ThrowGrip(S):
                            Along*(S?4.5:-4.5)-Forward*FMath::Sqrt(121.-4.5*4.5);
                        Offsets[S]=B[H].GetLocation()+World.InverseTransformVector(Relative)-World.InverseTransformPosition(S?R:L);
                        Shoulders[S]=B[Top].GetLocation();
                        ReachCm[S]=FVector::Dist(Shoulders[S],B[Bend].GetLocation())+
                            FVector::Dist(B[Bend].GetLocation(),B[H].GetLocation())-.11;
                    }
                    const FVector Initial=World.InverseTransformPosition(Centre);
                    FVector Accessible=Initial;
                    // Palm positions and shoulder spheres use the same unscaled
                    // component space, including for non-uniform body scales.
                    for(int Pass=0;Pass<3;++Pass)for(int S=0;S<2;++S){
                        const FVector Ray=Accessible+Offsets[S]-Shoulders[S];
                        Accessible+=Ray.GetClampedToMaxSize(ReachCm[S])-Ray;
                    }
                    Accessible=Initial+(Accessible-Initial).GetClampedToMaxSize(13.);
                    for(int S=0;S<2;++S){
                        const FVector From=B[Hands[S]].GetLocation();
                        const FVector Shift=Accessible+Offsets[S]-From;
                        Solve(Hands[S],From+Shift.GetClampedToMaxSize(45.)*Strength);
                    }
                }
            }
        }
        if(!UseHands)ShapeContest(true);
        Replant[0]=Replant[1]=0;Locked[0]=Locked[1]=false;
        return;
    }

    if(Performance.Clip && !Keeper && P.AirLeapTimer>0 && P.AnimState==State::Header){
        // SimCore already supplies altitude. Retain the torso arc and knee tuck
        // from the clip without adding a second jump on top of the player's Z.
        const double U=1.-P.AirLeapTimer/FMath::Max(.01f,P.AirLeapDuration);
        const double Arc=FMath::Sin(UE_DOUBLE_PI*FMath::Clamp(U,0.,1.));
        FVector Offset(0,0,-FMath::Clamp(B[Hip].GetLocation().Z-90.,0.,40.)*FMath::Min(1.,3.*Arc));
        const int Head=Bone(TEXT("head"));
        if(Head>0 && !LiveBall.IsNearlyZero()){
            const FVector Fore=B[Head].TransformPosition(Forehead)+Offset;
            const FVector Between=World.TransformVector(Fore-World.InverseTransformPosition(LiveBall));
            const double Snap=(1.-FMath::SmoothStep(.055,.24,FMath::Abs(U-.47)))*
                (1.-FMath::SmoothStep(24.,64.,Between.Size()));
            Offset+=World.InverseTransformVector((Between.GetSafeNormal()*11.-Between).GetClampedToMaxSize(12.)*Snap);
        }
        Local[Hip].AddToTranslation(B[Ref.GetParentIndex(Hip)].InverseTransformVector(Offset));
        Update(Hip);
    }
    if(ActorHasTag(TEXT("PenaltyRitual"))){
        // V3.1: X is anatomical left, Y forward. Reference frames pin the
        // elbow hinge and thumb, independently of the locomotion clip's twist.
        const double Lift=FMath::Clamp(double(P.HoldTime),0.,1.);
        BendJoint(Chest,FVector::ForwardVector,-.045*Lift);
        BendJoint(Bone(TEXT("neck_01")),FVector::ForwardVector,-.12-.19*Lift);
        Update(Chest);
        auto Bind=[&](int I){
            FTransform T=FTransform::Identity;
            for(;I>=0;I=Ref.GetParentIndex(I)) T=T*Ref.GetRefBonePose()[I];
            return T;
        };
        const int Head=Bone(TEXT("head"));
        if(Head<=0) return;
        const FTransform RestHead=Bind(Head);
        const FVector Lips=B[Head].TransformPosition(RestHead.InverseTransformPosition({0,14.65,160.2}));
        const FVector Normal=(B[Head].GetRotation()*RestHead.GetRotation().Inverse()).RotateVector(FVector::RightVector);
        const FVector Centre=FMath::Lerp(FVector(0,36,115),Lips+Normal*11.05,Lift);
        LiveBall=World.TransformPosition(Centre);
        auto Basis=[](FVector U,FVector V){return FRotationMatrix::MakeFromXY(U,V).ToQuat();};
        for(int S=0;S<2;S++){
            const double Sign=S?-1.:1.;
            const int Hand=Bone(S?TEXT("hand_r"):TEXT("hand_l"));
            if(Hand<=0) continue;
            const int Elbow=Ref.GetParentIndex(Hand),Arm=Ref.GetParentIndex(Elbow);
            const FTransform A0=Bind(Arm),E0=Bind(Elbow),H0=Bind(Hand);
            const FVector Upper=E0.GetLocation()-A0.GetLocation(),Lower=H0.GetLocation()-E0.GetLocation();
            const FVector Shoulder=B[Arm].GetLocation();
            const FVector Out=FVector(Sign,-.14,-.46+.25*Lift).GetSafeNormal();
            const FVector Fingers=FVector::VectorPlaneProject(FVector(0,1.-.37*Lift,.48+.52*Lift),Out).GetSafeNormal();
            const FVector Thumb=FVector::CrossProduct(Out,Fingers)*Sign;
            const FQuat Turn=Basis(Fingers,Thumb)*Basis({5*Sign,8.9,-5.5},{-2.9*Sign,6,3.3}).Inverse();
            const FVector Wrist=Centre+Out*13.15-Fingers*7.7;
            const FVector Axis=(Wrist-Shoulder).GetSafeNormal();
            const double A=Upper.Size(),C=Lower.Size();
            const double D=FMath::Clamp((Wrist-Shoulder).Size(),FMath::Abs(A-C)+.01,A+C-.01);
            const double Along=(A*A-C*C+D*D)/(2*D);
            // Explicit pole below and outside each shoulder. Never infer the
            // flexion sign from a near-straight arm or a previous frame.
            const FVector Pole=FVector::VectorPlaneProject({Sign*.34,.08,-1},Axis).GetSafeNormal();
            const FVector U=Axis*Along+Pole*FMath::Sqrt(FMath::Max(0.,A*A-Along*Along));
            const FVector V=Axis*D-U;
            auto Orient=[&](int I,const FQuat& Q){
                Local[I].SetRotation((B[Ref.GetParentIndex(I)].GetRotation().Inverse()*Q).GetNormalized());
                B[I]=Local[I]*B[Ref.GetParentIndex(I)];
            };
            Orient(Arm,Basis(U,V)*Basis(Upper,Lower).Inverse()*A0.GetRotation());
            Orient(Elbow,Basis(V,U)*Basis(Lower,Upper).Inverse()*E0.GetRotation());
            Orient(Hand,Turn*H0.GetRotation());
            Update(Hand);
            if(FParse::Param(FCommandLine::Get(),TEXT("ShootoutReview")))
                UE_LOG(LogTemp,Display,TEXT("Grip27 side=%d lift=%.3f drop=%.2f outside=%.2f reachError=%.3f lipGap=%.2f"),
                    S,Lift,-U.Z,Sign*U.X,(B[Hand].GetLocation()-Wrist).Size(),World.TransformVector(Lips-Centre).Size()-11.);
        }
    }
    const bool Diving=P.AnimState==State::GKDiveLeft || P.AnimState==State::GKDiveRight;
    auto& Stop=Performance.Stop;
    if(Keeper && (Stop.Diving || Stop.Cradling) && !Performance.Throwing &&
       !Performance.Air.Active && !Strike && !LiveBall.IsNearlyZero()){
        Locked[0]=Locked[1]=false;Replant[0]=Replant[1]=0;
        const int Hands[]={Bone(TEXT("hand_l")),Bone(TEXT("hand_r"))};
        if(Hands[0]<1 || Hands[1]<1)return;
        const int Lead=Stop.Side>0;
        const bool Two=Stop.Cradling;
        // An unreachable miss still gets a lunge. Do not snap to an
        // unawarded prediction at full extension or chase a shot in the net.
        const double EndRange=1.-FMath::SmoothStep(1.47,1.84,double(Stop.Expected));
        const double EndHeight=1.-FMath::SmoothStep(1.19,1.4,double(Stop.Lift)/FMath::Max(1.5f,P.Profile.HeightM));
        const double Reach=Stop.Touched?1.:EndRange*EndHeight;
        const double Close=Two?1.:Stop.Grasp()*Reach;
        const double Power=Two?1.:Stop.Travel()*(.42+.58*Reach);
        // The trailing hand can already be on its way to catch a high
        // ball within reach. Use only the flight estimate before the touch.
        // A parry releases it smoothly, even when the SIM tick crosses the marker.
        const double Twin=Two?1.:(1.-FMath::SmoothStep(1.13,1.43,double(Stop.Expected)))*
            FMath::SmoothStep(.73,1.14,double(Stop.Lift))*FMath::SmoothStep(-.15,-.015,double(Stop.Beat))*
            (1.-FMath::SmoothStep(.0,.092,double(Stop.Beat)))*Reach;
        const double TimeHeld=Two?FMath::Max(0.,1.15-double(P.HoldTime)):0.;
        // Before release, the ball may still be metres away. Project the hands
        // to the interception plane after the keeper has finished closing down.
        // A deflected shot must leave the glove freely. Only a secure carry
        // follows LiveBall into the chest.
        const FVector Expected=GetActorLocation()+GetActorForwardVector()*(100.*Stop.Depth)+
            GetActorRightVector()*(100.*Stop.Side*Stop.Expected)+FVector(0.,0.,100.*Stop.Lift);
        const FVector Predicted(P.DiveTarget.X*100.,P.DiveTarget.Y*100.,P.DiveTarget.Z*100.);
        const FVector At=Two?LiveBall:Stop.Touched?Predicted:Expected;
        const auto Pad=[&](int S){return World.TransformPosition(B[Hands[S]].TransformPosition(Palm[S]));};
        const auto Position=[&](int K){return World.TransformPosition(B[K].GetLocation());};
        FVector AimAt[2],HandPoint[2];
        int Upper[2];
        double Arm[2];
        for(int S=0;S<2;++S){
            const int H=Hands[S],Elbow=Ref.GetParentIndex(H);
            Upper[S]=Ref.GetParentIndex(Elbow);
            Arm[S]=FVector::Dist(B[Upper[S]].GetLocation(),B[Elbow].GetLocation())+
                FVector::Dist(B[Elbow].GetLocation(),B[H].GetLocation());
        }
        const FVector ElbowLine=(Position(Upper[1])-Position(Upper[0])).GetSafeNormal();
        // The upper hand comes down on the ball as the torso rolls. For a far
        // one-handed save, leave the trailing arm free to break the landing.
        for(int S=0;S<2;++S){
            const FVector Away=(Pad(S)-At).GetSafeNormal();
            const FVector Front=-GetActorForwardVector();
            const FVector Grip=((S?1.:-1.)*ElbowLine+.23*Front-FVector::UpVector*.19).GetSafeNormal();
            const double Holding=1.-FMath::SmoothStep(.16,.43,TimeHeld);
            const FVector TargetGrip=FMath::Lerp(ThrowGrip(S).GetSafeNormal(),Grip,Holding).GetSafeNormal();
            FVector Normal=FMath::Lerp((Away+Front*.23).GetSafeNormal(),TargetGrip,Twin).GetSafeNormal();
            if(Normal.IsNearlyZero())Normal=Front;
            AimAt[S]=At+Normal*12.205;
            HandPoint[S]=B[Hands[S]].GetLocation()+World.InverseTransformVector(AimAt[S]-Pad(S));
        }
        // Starting the jump or dropping into a crouch moves both shoulders.
        // The projection below translates the torso only as far as needed
        // to reach the wrist target with the measured upper and lower arm.
        const double Pulse=Stop.Diving?Stop.Travel():0.;
        const double EaseOut=Two?1.-FMath::SmoothStep(.02,.28,TimeHeld):1.;
        FVector Offset=FVector::ZeroVector;
        if(Stop.Broad()){
            const double Vertical=FMath::Clamp((Stop.Lift-(P.LowSave?.52:1.51)*P.Profile.HeightM/1.80)*100.,-22.,38.);
            const double Span=Stop.Expected*100.-(P.LowSave?100.:79.);
            Offset=World.InverseTransformVector((GetActorRightVector()*
                (Stop.Side*FMath::Clamp(Span,-29.,71.)*.74)+FVector::UpVector*Vertical)*Pulse*EaseOut);
        }
        const double MinZ=FMath::Max(20.-Position(Hip).Z,21.-Position(Bone(TEXT("neck_01"))).Z);
        auto Project=[&](int S){
            const FVector Radius=HandPoint[S]-B[Upper[S]].GetLocation()-Offset;
            const double Distance=Radius.Size();
            if(Distance<=Arm[S]-.26)return;
            const double Shift=FMath::Min(103.,Distance-Arm[S]+.26);
            Offset+=Radius*(Shift/Distance);
        };
        if(Power>.001){
            Project(Lead);
            if(Twin>.001){
                const FVector Single=Offset;
                for(int J=0;J<3;++J){
                    Project(1-Lead);
                    Project(Lead);
                }
                Offset=FMath::Lerp(Single,Offset,Twin);
            }
        }
        FVector Shift=World.TransformVector(Offset);
        Shift.Z=FMath::Clamp(Shift.Z,FMath::Max(MinZ,Stop.Broad()?-30.:-12.),Stop.Broad()?52.:19.);
        Shift=Shift.GetClampedToMaxSize2D(Stop.Broad()?86.:43.);
        Shift*=Power;
        // Keep the offset across changes from dive to recovery and at a secure
        // catch. It is a fresh body displacement, never a cumulative IK output.
        Local[0].AddToTranslation(World.InverseTransformVector(Shift));
        Update(0);
        for(int S=0;S<2;++S){
            if(S!=Lead && Twin<=.001)continue;
            const int H=Hands[S];
            const FVector Difference=World.InverseTransformVector(AimAt[S]-Pad(S));
            Solve(H,B[H].GetLocation()+Difference.GetClampedToMaxSize(106.)*(S==Lead?Close:Close*Twin));
        }
        return;
    }
    if(Keeper && Performance.MotionName==TEXT("KeeperGather") && Performance.Gather.Tracking){
        Locked[0]=Locked[1]=false;Replant[0]=Replant[1]=0;
        // Preserve the wrist surface from the 60 Hz glove solve. Move the arm
        // chain in world centimetres so different heights still meet the same ball.
        const double Gain=Performance.Gather.Grip;
        if(Gain>.001 && !LiveBall.IsNearlyZero()){
            const int Hands[]={Bone(TEXT("hand_l")),Bone(TEXT("hand_r"))};
            if(Hands[0]<1 || Hands[1]<1)return;
            FVector Offsets[2];
            const double HeightScale=World.GetScale3D().Z;
            const bool Registered=UseBodyFit() && Performance.Clip &&
                Performance.Binding.GloveOffset(Performance.Clip,Performance.Frame,Performance.MirrorSample(),0,HeightScale,BodyFit.Hand,B,Offsets[0]) &&
                Performance.Binding.GloveOffset(Performance.Clip,Performance.Frame,Performance.MirrorSample(),1,HeightScale,BodyFit.Hand,B,Offsets[1]);
            const FVector Want[]={Registered?LiveBall:LiveBall+ThrowGrip(0)*(12.205/12.065),
                                  Registered?LiveBall:LiveBall+ThrowGrip(1)*(12.205/12.065)};
            auto Position=[&](int S){
                return World.TransformPosition(Registered?B[Hands[S]].GetLocation()+Offsets[S]:
                    B[Hands[S]].TransformPosition(Palm[S]));
            };
            // Predict unreachable wrists before elbow IK. A keeper lowers the
            // shoulders as a pair, then reaches independently through each
            // clavicle. Do not lengthen the bones or slide the supporting knee.
            FVector WristGoals[2];
            FQuat WristRot[2];
            int Upper[2];
            double ChainLength[2];
            for(int S=0;S<2;++S){
                const int H=Hands[S],Elbow=Ref.GetParentIndex(H);
                Upper[S]=Ref.GetParentIndex(Elbow);
                WristRot[S]=B[H].GetRotation();
                WristGoals[S]=B[H].GetLocation()+World.InverseTransformVector(
                    (Want[S]-Position(S)).GetClampedToMaxSize(38.))*Gain;
                ChainLength[S]=FVector::Dist(B[Upper[S]].GetLocation(),B[Elbow].GetLocation())+
                    FVector::Dist(B[Elbow].GetLocation(),B[H].GetLocation());
            }
            auto ToGlove=[&](int S){return WristGoals[S]-B[Upper[S]].GetLocation();};
            auto Shortfall=[&](int S){
                return FMath::Max(0.,ToGlove(S).Size()-ChainLength[S]+.28);
            };
            if(Shortfall(0)+Shortfall(1)>.001){
                const int LowerSpine=Bone(TEXT("spine_01"));
                auto CloseRange=[&](int Pivot,int S,double Amount,double Limit){
                    if(Pivot<=Hip || Amount<=.01)return;
                    const FVector Radius=B[Upper[S]].GetLocation()-B[Pivot].GetLocation();
                    const FVector Arc=FVector::CrossProduct(Radius,ToGlove(S).GetSafeNormal());
                    if(Arc.Size()<1.)return;
                    BendJoint(Pivot,Arc.GetSafeNormal(),FMath::Min(Limit,Amount/Arc.Size()));
                    Update(Pivot);
                };
                const int Far=Shortfall(1)>Shortfall(0)?1:0;
                CloseRange(LowerSpine,Far,Shortfall(Far)*.76,.145);
                for(int S=0;S<2;++S){
                    const int Blade=Ref.GetParentIndex(Upper[S]);
                    CloseRange(Blade,S,Shortfall(S),.245);
                }
            }
            for(int S=0;S<2;++S){
                const int H=Hands[S];
                Solve(H,WristGoals[S]);
                Local[H].SetRotation((B[Ref.GetParentIndex(H)].GetRotation().Inverse()*WristRot[S]).GetNormalized());
                Update(H);
                if(P.ScoopTime>.44f)
                    UE_LOG(LogTemp,Display,TEXT("Catch25 hand %d gap_cm %.2f"),S,FVector::Dist(Position(S),LiveBall)-(Registered?0.:11.));
            }
#if WITH_EDITOR
            if(Gain>.99 && (FParse::Param(FCommandLine::Get(),TEXT("StadiumSeason")) ||
                            FParse::Param(FCommandLine::Get(),TEXT("KeeperGather37")))){
                if(Registered){
                    UE_LOG(LogTemp,Display,TEXT("Hold59 live id=%d sample=%.3f left_mm=%.4f right_mm=%.4f"),
                        P.Index,Performance.Frame,10.*FVector::Dist(Position(0),LiveBall),10.*FVector::Dist(Position(1),LiveBall));
                }
                UE_LOG(LogTemp,Display,TEXT("Collect37 id=%d frame=%.2f z=%.2f hold=%.3f left_cm=%.3f right_cm=%.3f"),
                    P.Index,Performance.Frame,LiveBall.Z,P.HoldTime,FVector::Dist(Position(0),Want[0]),FVector::Dist(Position(1),Want[1]));
            }
#endif
        }
        return;
    }
    if(Keeper && (Diving || LastSection==4 || (Carry && P.HoldTime>0)))
    {
        Replant[0]=Replant[1]=0;Locked[0]=Locked[1]=false;
        const FVector Predicted=FVector(P.DiveTarget.X,P.DiveTarget.Y,P.DiveTarget.Z)*100.;
        const FVector Target=World.InverseTransformPosition(Diving && P.DiveLead>0?Predicted:LiveBall);
        if(!LiveBall.IsNearlyZero() && Target.Size()<280)
        {
            const double Side=FMath::Clamp(Target.X/150.,-1.,1.);
            Local[Chest].ConcatenateRotation(FQuat(FVector::UpVector,-Side*.075));
            Local[Chest].NormalizeRotation(); Update(Chest);
            const double Reach=Diving?1.-FMath::SmoothStep(.025,.215,FMath::Abs(double(P.AnimTimer)-.32)):1.;
            if(Diving && P.DiveLead>0 && Reach>0){
                // Move the airborne body along the predicted interception arc, not the departing ball.
                const int SideIndex=P.AnimState==State::GKDiveRight;
                const int Glove=Bone(SideIndex?TEXT("hand_r"):TEXT("hand_l"));
                if(Glove>=0){
                    const FVector Delta=Target-B[Glove].TransformPosition(Palm[SideIndex]);
                    FVector Offset=(Delta-Delta.GetSafeNormal()*11.).GetClampedToMaxSize(55.)*Reach;
                    Offset.Z=FMath::Clamp(Offset.Z,-26.,22.);
                    Local[0].AddToTranslation(Offset);
                    Update(0);
                }
            }
            for(int S=0;S<2;S++){
                const int Hand=Bone(S?TEXT("hand_r"):TEXT("hand_l"));
                if(Hand<0) continue;
                const FVector Delta=Target-B[Hand].TransformPosition(Palm[S]);
                const bool Scoop=LastSection==4 && !Diving;
                const FVector Cradle=Scoop?FVector(S?-9.8:9.8,-5.,0.):FVector(S?-9.:9.,-5.,0.);
                const FVector Offset=Delta+(Diving?-Delta.GetSafeNormal()*11.:Cradle);
                Solve(Hand,B[Hand].GetLocation()+Offset.GetClampedToMaxSize(Scoop?40.:22.)*(1.-FMath::SmoothStep(38.,95.,Offset.Size()))*Reach);
                if(Scoop && P.ScoopTime>0){
                    // Allow the glove to roll onto the ball when the elbow is near extension.
                    const FVector FromWrist=Target-B[Hand].GetLocation();
                    const FVector Pad=B[Hand].TransformVector(Palm[S]);
                    const double R=Pad.Size(),D=FromWrist.Size();
                    const FVector Axis=FromWrist.GetSafeNormal();
                    const FVector SideDir=FVector::VectorPlaneProject(Pad,Axis).GetSafeNormal();
                    if(R>1 && D>1 && !SideDir.IsNearlyZero()){
                        const double X=FMath::Clamp((R*R+D*D-121.)/(2.*D),-R,R);
                        const FVector Goal=Axis*X+SideDir*FMath::Sqrt(FMath::Max(0.,R*R-X*X));
                        const FQuat Roll=FQuat::FindBetweenVectors(Pad,Goal);
                        const FQuat Turn=FQuat::Slerp(FQuat::Identity,Roll,FMath::Min(1.,.46/FMath::Max(.001,Roll.GetAngle())));
                        const auto Parent=Ref.GetParentIndex(Hand);
                        Local[Hand].SetRotation((B[Parent].GetRotation().Inverse()*Turn*B[Hand].GetRotation()).GetNormalized());
                        Update(Hand);
                    }
                }
                if(P.ScoopTime>.44f)
                    UE_LOG(LogTemp,Display,TEXT("Catch25 hand %d gap_cm %.2f"),S,World.TransformVector(Target-B[Hand].TransformPosition(Palm[S])).Size()-11.);
                if(Diving && P.DiveLead>0 && FMath::Abs(P.AnimTimer-.32f)<.009f)
                    UE_LOG(LogTemp,Display,TEXT("Glove24 side %d gap %.2f"),S,(Target-B[Hand].TransformPosition(Palm[S])).Size()-11.);

            }
        }
        return;
    }
    if(!Performance.Grounded || Recovery>0 || P.AnimState==State::SlideTackle || (P.Pos.Z>.04f && P.SkillTimer<=0)){
        if(Performance.Air.Active || Performance.Air.Ready>.015f || P.AirLeapTimer>0.f)ShapeContest(true);
        ProtectSoles();
        Replant[0]=Replant[1]=0;Locked[0]=Locked[1]=false;return;
    }
    int Toe[2]={Bone(TEXT("ball_l")),Bone(TEXT("ball_r"))};
    // Horizontal acceleration drives a small centre-of-mass shift, with a counter-turn at the shoulders.
    if(P.BraceTime>0 && !Strike && !Keeper && !Recovery){
        const auto* Clip=Motions.FindChecked(P.ShoulderSide>0?FName(TEXT("Duel_Shoulder_R")):FName(TEXT("Duel_Shoulder_L"))).Get();
        const double Age=(.46-P.BraceTime)*FMath::Max(1.f,RecoveryRate);
        const float Weight=FMath::SmoothStep(0.,.065,Age)*(1.-FMath::SmoothStep(.18,.46,Age))*(.21+.79*Severity);
        FAnimExtractContext ContactTime(.245+FMath::Min(Age,.46));
        static const FName Upper[]={TEXT("spine_01"),TEXT("spine_02"),TEXT("spine_03"),TEXT("clavicle_l"),TEXT("clavicle_r"),
            TEXT("upperarm_l"),TEXT("upperarm_r"),TEXT("lowerarm_l"),TEXT("lowerarm_r"),TEXT("neck_01")};
        for(FName Name:Upper){
            const int I=Bone(Name),SI=Clip->GetSkeleton()->GetReferenceSkeleton().FindBoneIndex(Name);
            if(I<0 || SI<0) continue;
            FTransform Pose=Local[I];
            Clip->GetBoneTransform(Pose,FSkeletonPoseBoneIndex(SI),ContactTime,false);
            Local[I].SetRotation(FQuat::Slerp(Local[I].GetRotation(),Pose.GetRotation(),Weight).GetNormalized());
        }
    }
    const float CatchStep=RecoveryLoad*FMath::SmoothStep(.11f,.25f,ContactAge);
    const float Plant=Strike?0.f:FMath::Max3(Brake,FMath::Abs(Cut)*.65f,CatchStep);
    if(RecoveryLoad>0){
        // Outside foot catches the fall. The free arm opens before the ribs return over the hip.
        const double Return=FMath::SmoothStep(.28f,.48f,ContactAge);
        const double Lean=ContactSign*RecoveryLoad*(.255-.36*Return);
        BendJoint(Bone(TEXT("spine_01")),FVector::RightVector,Lean*.6);
        BendJoint(Chest,FVector::RightVector,Lean*.4);
        BendJoint(Bone(TEXT("neck_01")),FVector::RightVector,-Lean*.72);
        const bool HitRight=ContactSign>0;
        BendJoint(Bone(HitRight?TEXT("upperarm_l"):TEXT("upperarm_r")),FVector::RightVector,-ContactSign*.67*RecoveryLoad);
        BendJoint(Bone(HitRight?TEXT("clavicle_l"):TEXT("clavicle_r")),FVector::RightVector,-ContactSign*.16*RecoveryLoad);
        BendJoint(Bone(HitRight?TEXT("lowerarm_r"):TEXT("lowerarm_l")),FVector::ForwardVector,.48*RecoveryLoad);
        BendJoint(Bone(HitRight?TEXT("upperarm_r"):TEXT("upperarm_l")),FVector::ForwardVector,.26*RecoveryLoad);
    }
    if(Plant>.01f){
        // Counter-rotate the rib cage, keeping the head level through the plant.
        const auto Axis=B[Ref.GetParentIndex(Chest)].GetRotation().UnrotateVector(FVector::UpVector);
        Local[Chest].SetRotation((FQuat(Axis,.16*Cut)*Local[Chest].GetRotation()).GetNormalized());
    }
    const FVector Balance=World.InverseTransformVectorNoScale(FilteredAccel);
    const double Load=FMath::Clamp(Balance.Size2D()/10.,0.,1.)*(Strike?0.:1.);
    const FVector TiltAxis=FVector::CrossProduct(FVector::UpVector,Balance).GetSafeNormal();
    if(Load>.001){
        const int Parent=Ref.GetParentIndex(Hip);
        const auto Q=FQuat(TiltAxis,.055*Load)*B[Hip].GetRotation();
        Local[Hip].SetRotation((B[Parent].GetRotation().Inverse()*Q).GetNormalized());
        const FVector LocalAxis=B[Ref.GetParentIndex(Chest)].GetRotation().UnrotateVector(TiltAxis);
        Local[Chest].SetRotation((FQuat(LocalAxis,.12*Load)*Local[Chest].GetRotation()).GetNormalized());
        const int Neck=Bone(TEXT("neck_01"));
        if(Neck>=0){
            const auto Axis=B[Ref.GetParentIndex(Neck)].GetRotation().UnrotateVector(TiltAxis);
            Local[Neck].SetRotation((FQuat(Axis,-.09*Load)*Local[Neck].GetRotation()).GetNormalized());
        }
    }
    // Pre-contact clips have a true unweighted run-in. The committed side
    // uses the current ball, even for a first touch on the weaker foot.
    const auto& Arrival=Performance.Receipt;
    using TrapSite=FPlayerFirstTouch::EPart;
    const bool Touching=Performance.Trapping && !Strike && !Keeper && !Performance.Throwing && !Recovery;
    const int Taking=Arrival.Left?0:1;
    const bool TakingFoot=Touching && FPlayerFirstTouch::ContactLeg(Arrival.Part);
    const FVector MeetBall=Arrival.Active?LiveBall:FVector(Arrival.Intercept.X,Arrival.Intercept.Y,Arrival.Intercept.Z)*100.;
    const double ContactAmount=Touching?Arrival.Grip():0.;
    const int Torso=Bone(TEXT("spine_03"));
    const int TrapHip=Touching && Arrival.Part==TrapSite::Thigh?Bone(Taking?TEXT("thigh_r"):TEXT("thigh_l")):-1;
    float Clothing[11]{};
    const bool HaveSkin=Touching && UseBodyFit() && Performance.Clip && !Performance.Clip->Surfaces.IsEmpty();
    if(HaveSkin)ContactWeights(Clothing);
    auto BodySite=[&](){
        FVector Registered;
        if(HaveSkin && Performance.Binding.Surface(Performance.Clip,0,B,Performance.MirrorSample(),Clothing,Registered))
            return Registered;
        return TrapHip>0?B[TrapHip].TransformPosition(TrapThigh[Taking]):
            B[Torso].TransformPosition(TrapChest);
    };
    if(Touching){
        const double Set=Arrival.Step(),Yield=Arrival.Active?
            FMath::SmoothStep(0.,.102,double(Arrival.Age))*(1.-FMath::SmoothStep(.102,.245,double(Arrival.Age))):0.;
        const double Open=(.07+.11*Arrival.Impact)*Set;
        BendJoint(Bone(TEXT("upperarm_l")),FVector::RightVector,-Open);
        BendJoint(Bone(TEXT("upperarm_r")),FVector::RightVector,Open);
        const double ChestYield=TakingFoot?.023:.088;
        BendJoint(Chest,FVector::ForwardVector,ChestYield*(.48*Set-1.85*Yield));
        BendJoint(Bone(TEXT("neck_01")),FVector::ForwardVector,(-.01*Set+.07*Yield));
        Update(Chest);
        if(!TakingFoot && Torso>0 && ContactAmount>.001){
            // Align the thigh or sternum around its anatomical hinge. A chest
            // receive leans into the delivery, then folds to take speed off it.
            const int Joint=TrapHip>0?TrapHip:Bone(TEXT("spine_01"));
            if(Joint>0){
                // Open the waist on a cross-body ball. Keep the narrow,
                // upright trap for a ball delivered straight to the chest.
                const double Wide=FMath::SmoothStep(38.,75.,FVector::Dist2D(MeetBall,GetActorLocation()));
                const double Limit=TrapHip>0?.71+.08*Wide:.38+.18*Wide;
                const FVector Proximal=B[Joint].GetLocation();
                const FVector Here=BodySite()-Proximal;
                const FVector Toward=World.InverseTransformPosition(MeetBall)-Proximal;
                if(!Toward.IsNearlyZero() && !Here.IsNearlyZero()){
                    const FQuat Roll=FQuat::FindBetweenVectors(Here,Toward);
                    const FVector Axis=Roll.GetRotationAxis();
                    BendJoint(Joint,Axis,FMath::Min(Limit,Roll.GetAngle())*ContactAmount);
                    Update(Joint);
                }
            }
        }
    }
    FVector Goals[2];
    double Sink=0;
    int GroundFoot=-1;
    double PlantWeight=0;
    if(P.SkillTimer>0 && !Strike && !Performance.Throwing){
        const auto Mark=YSim::SkillTrack(P.ActiveSkillType);
        const bool Second=Mark.Second && P.SkillFrame>(Mark.First+Mark.Second)/2;
        const int DeltaFrames=P.SkillFrame-(Second?Mark.Second:Mark.First);
        const bool LeftTap=(P.ActiveSkillType==1 && P.Profile.LeftFoot)!=Second;
        GroundFoot=LeftTap?1:0;
        // Plant before the load, keep pressure through contact and roll away gradually.
        PlantWeight=1.-FMath::SmoothStep(3.,8.,FMath::Abs(double(DeltaFrames)));
        if(PlantWeight<=0) GroundFoot=-1;
    }
    if(GroundFoot<0) SkillBaseFoot=-1;
    const bool Walking=!Keeper && !Strike && !Carry && !Touching && P.SkillTimer<=0 && P.SettleTime<=0 &&
        !Performance.Throwing && !Performance.Air.Active && !P.bInCornerBoxReady && Dt>0.f && Dt<=.075f;
    for(int S=0;S<2;S++){
        if(Foot[S]<0 || Toe[S]<0) return;
        auto& F=B[Foot[S]];
        Goals[S]=F.GetLocation();
        const auto Track=YSim::SkillTrack(P.ActiveSkillType);
        const bool Second=Track.Second && P.SkillFrame>(Track.First+Track.Second)/2;
        const int ErrorFrames=FMath::Abs(P.SkillFrame-(Second?Track.Second:Track.First));
        const bool SkillFoot=P.SkillTimer>0 && ErrorFrames<=4 && S==int((P.ActiveSkillType==1 && P.Profile.LeftFoot)==Second);
        if(Touching && S==Taking && (TakingFoot || TrapHip>0)){
            Replant[S]=0;Locked[S]=false;
            if(!TakingFoot || ContactAmount<.001)continue;
            const bool SoleDown=Arrival.Part==TrapSite::Sole;
            FVector Contact;
            if(!HaveSkin || !Performance.Binding.Surface(Performance.Clip,0,B,Performance.MirrorSample(),Clothing,Contact))
                Contact=SoleDown?B[Toe[S]].TransformPosition(Sole[S]):
                    F.TransformPosition(Arrival.Part==TrapSite::Intercept?KickToeLocal[S]:InsideLocal[S]);
            const FVector FootToBall=MeetBall-World.TransformPosition(Contact);
            // Use the top of the ball under the sole. For the instep, allow
            // the ankle to withdraw along the incoming path, preserving height.
            FVector Out=FootToBall.GetSafeNormal2D();
            if(Out.IsNearlyZero())Out=GetActorForwardVector();
            const double Rise=FMath::Clamp(FootToBall.Z,-6.8,6.6);
            const FVector Normal=SoleDown?-11.*FVector::UpVector:
                Out*FMath::Sqrt(121.-Rise*Rise)+Rise*FVector::UpVector;
            FVector Offset=FootToBall-Normal;
            const bool FrontEdge=Arrival.Part==TrapSite::Through || Arrival.Part==TrapSite::Intercept;
            // A loose ball at the player's side may be stationary as the
            // runner brakes. Give the instep the same reach as an interception.
            const double Loose=1.-FMath::SmoothStep(.8,4.2,double(Arrival.Incoming.Len2D()));
            const double Cap=SoleDown?43.:FrontEdge?68.:61.+7.*Loose;
            Offset=Offset.GetClampedToMaxSize(Cap)*ContactAmount;
            Goals[S]+=World.InverseTransformVector(Offset);
#if WITH_EDITOR
            if(Arrival.Marker && (FParse::Param(FCommandLine::Get(),TEXT("FirstTouch41")) ||
                                  FParse::Param(FCommandLine::Get(),TEXT("CaptureActions34"))))
                UE_LOG(LogTemp,Display,TEXT("Arrival49 part=%d reach=%.2f travel=%.2f axis=%.2f"),
                    int(Arrival.Part),(FootToBall-Normal).Size(),Offset.Size(),Cap);
#endif
            if(Offset.Size2D()>.1){
                const int Shin=Ref.GetParentIndex(Foot[S]),Top=Ref.GetParentIndex(Shin);
                const FVector From=B[Top].GetLocation(),Mid=B[Shin].GetLocation();
                const double Radius=FVector::Dist(From,Mid)+FVector::Dist(Mid,F.GetLocation())-.82;
                const double H=FMath::Sqrt(FMath::Max(0.,Radius*Radius-(Goals[S]-From).SizeSquared2D()));
                Sink=FMath::Min(Sink,FMath::Clamp(Goals[S].Z+H-From.Z,-14.,0.));
            }
            continue;
        }
        const bool Active=SkillFoot || (!Touching && S==int(!P.Profile.LeftFoot));
        if(Active && S!=GroundFoot && !Performance.Throwing &&
            (Strike || SkillFoot || (Carry && P.SettleTime>0 && LiveBall.Z<52. && !LiveBall.IsNearlyZero()))){
            Replant[S]=0;Locked[S]=false;
            const FVector Point=SkillFoot && P.ActiveSkillType!=2?F.TransformPosition(InsideLocal[S]):
                Strike?F.TransformPosition(StrikePoint(S,P.StrikeType)):B[Toe[S]].TransformPosition(Sole[S]);
            const FVector ContactAim=SkillFoot && !ErrorFrames?FVector(P.SkillContact.X,P.SkillContact.Y,P.SkillContact.Z)*100.:LiveBall;
            FVector Center=World.InverseTransformPosition(Strike?FVector(P.ContactBall.X,P.ContactBall.Y,P.ContactBall.Z)*100.:ContactAim);
            FVector Delta=World.TransformVector(Point-Center);
            if(Strike && Performance.Clip && Performance.Clip->HasBootPatch){
                // Adapt the vertical arc to the settled ball. Only enforce the surface
                // normal on impact. The departing leg is free of the old contact point.
                const FVector N=ContactNormal(S,F*World);
                const double Beat=Performance.Frame-Performance.Clip->Marker();
                const auto Technique=P.WindTicks?P.PendingStrike.Style:P.LastAccuracy.Style;
                const auto& Sampled=YSim::StrikePose(Technique);
                const double Height=P.ContactBall.Z*100.-GetActorLocation().Z-
                    Sampled.HeightCm*World.GetScale3D().Z;
                const double Envelope=1.-FMath::SmoothStep(0.,6.,FMath::Abs(Beat));
                FVector Error=FVector::UpVector*(FMath::Clamp(Height,-20.,20.)*Envelope);
                if(Hit || (Beat>=-.001 && Beat<=.001)){
                    if(Delta.Size()<38. && !N.IsNearlyZero())Error=-N*11.-Delta;
                }else if(P.WindTicks>0){
                    // Prevent scuffing the sphere early, without a magnetic pull on
                    // a distant foot. The contact normal supplies a fallback at zero.
                    const FVector Distance=Delta+Error;
                    const double Minimum=11.+.58*FMath::SmoothStep(0.,2.,FMath::Abs(Beat));
                    if(Distance.SizeSquared()<Minimum*Minimum)
                        Error+=(Distance.IsNearlyZero()?-N:Distance.GetSafeNormal())*Minimum-Distance;
                }
                Goals[S]+=World.InverseTransformVector(Error.GetClampedToMaxSize(21.));
            }else if(Delta.Size()<(SkillFoot?46.:35.) && !Delta.IsNearlyZero()){
                const FVector Error=Delta.GetSafeNormal()*11.-Delta;
                const float Strength=SkillFoot?1.f-FMath::SmoothStep(0.f,5.f,float(ErrorFrames)):Strike?Alpha:.85f;
                Goals[S]+=World.InverseTransformVector(Error.GetClampedToMaxSize(SkillFoot?21.:Strike?12.:10.))*Strength;
            }
            continue;
        }
        const FVector Heel=World.TransformPosition(F.TransformPosition(HeelLocal[S]));
        const FVector Tip=World.TransformPosition(B[Toe[S]].TransformPosition(ToeLocal[S]));
        const double H=FMath::Min(Heel.Z,Tip.Z);
        // Carry the support through a single plant step. Pinning a shoe from
        // the previous stride until release can put it behind the other leg.
        if(Strike && FootPlant.Armed && S==int(P.Profile.LeftFoot) &&
           !Performance.Throwing && !Performance.OnCue){
            const double Beat=P.WindTicks?-double(P.WindTicks):Hit?0.:(.31-P.AnimTimer)*60.;
            // Leave the heel free for the pivot. At the end of the follow-through
            // transfer the actual low toe to the regular stance solver.
            if(Beat<=7. && (Beat<1. || H<9.5)){
                const double Width=FVector::Dist2D(FootPlant.Start,FootPlant.End);
                const double Rise=FMath::Clamp((Beat+FootPlant.Ticks)/FMath::Max(1.,FootPlant.Ticks-3.),0.,1.);
                const double Travel=FMath::SmoothStep(.06,.93,Rise);
                const double Air=FMath::SmoothStep(0.,.34,Rise)*(1.-FMath::SmoothStep(.61,1.,Rise));
                const double Arc=FMath::SmoothStep(2.,11.,Width)*FMath::Min(12.,3.8+.135*Width)*Air;
                const FVector PlantAt=FMath::Lerp(FootPlant.Start,FootPlant.End,Travel);
                FVector Change=(PlantAt-Tip).GetClampedToMaxSize2D(39.);
                const double Ground=FMath::Clamp(4.65-H,-7.,6.);
                Change.Z=Ground+Arc;
                Goals[S]+=World.InverseTransformVector(Change);
                Locked[S]=Arc<.7 && (Rise>=.91 || Rise<=.07);
                Anchor[S]=Tip+Change;
                Replant[S]=0;
                continue;
            }
            FootPlant.Armed=false;
        }
        if(S==GroundFoot){
            if(SkillBaseFoot!=S || SkillBaseId!=P.ActiveSkillType || P.SkillFrame<SkillBaseFrame ||
               (SkillBase-GetActorLocation()).Size2D()>104.){
                // Land at a reachable support under the expected hip, not at a
                // raised toe's current position. Never re-acquire halfway through load.
                const int Until=(Second?Track.Second:Track.First)-P.SkillFrame;
                const FVector Predict=GetActorLocation()+FVector(P.Vel.X,P.Vel.Y,0.)*
                    FMath::Clamp(double(Until)*100./60.,0.,11.7);
                const FVector Side=GetActorRightVector()*(S?1.:-1.);
                const FVector Direction=GetActorForwardVector();
                const double Width=FMath::Clamp(FVector::DotProduct(Tip-Predict,Side),13.,25.);
                const double Front=FMath::Clamp(FVector::DotProduct(Tip-Predict,Direction),8.,32.);
                SkillBase=Predict+Side*Width+Direction*Front;
                SkillBaseFoot=S;SkillBaseId=P.ActiveSkillType;
            }
            SkillBaseFrame=P.SkillFrame;
            Replant[S]=0;Locked[S]=false;
            FVector Delta=(SkillBase-Tip).GetClampedToMaxSize2D(74.);
            Delta.Z=FMath::Clamp(4.55-H,-58.,5.);
            Goals[S]+=World.InverseTransformVector(Delta)*PlantWeight;
            // Preserve shin/thigh lengths. Lower the centre of mass only by the
            // missing vertical reach instead of pulling the striking foot down.
            const int Knee=Ref.GetParentIndex(Foot[S]),Thigh=Ref.GetParentIndex(Knee);
            const FVector Upper=B[Thigh].GetLocation(), Mid=B[Knee].GetLocation();
            const double Radius=FVector::Dist(Upper,Mid)+FVector::Dist(Mid,F.GetLocation())-1.7;
            const double Height=FMath::Sqrt(FMath::Max(0.,Radius*Radius-(Goals[S]-Upper).SizeSquared2D()));
            Sink=FMath::Min(Sink,FMath::Clamp(Height+Goals[S].Z-Upper.Z,-17.,0.));
            if(PlantWeight>.98){Anchor[S]=SkillBase;Anchor[S].Z=Tip.Z+Delta.Z;Locked[S]=true;}
            continue;
        }
        // Use the same world-space forefoot pivot across walk, braking and ready.
        const FVector Origin=GetActorLocation();
        const bool Stepping=Speed>.35f || Brake>.28f;
        const double Lift=Stepping?8.7:7.;
        if(Strike) Replant[S]=0;
        const bool Saving=RecoveryLoad>.04f || P.BraceTime>0;
        // Lift the boot before releasing a retreating support point. The IK
        // chain must still be able to reach the last world-space pivot.
        if(!Strike && Locked[S] && Stepping && Replant[S]<=0 && Tip.Z<Lift+4.){
            const double Gap2D=(Anchor[S]-Tip).Size2D();
            const double Rear=-FVector::DotProduct(Anchor[S]-Origin,GetActorForwardVector());
            if(Gap2D>(Saving?23.:29.) || Rear>(Saving?28.:35.)){
                Replant[S]=.14f;
                ReleasePoint[S]=Anchor[S];
                Locked[S]=false;
            }
        }
        const bool OffFloor=Tip.Z>Lift || H>7.5;
        // Raw toe height used to clear the lock before we could see that the
        // ankle was 30 cm from its last pivot. Keep the first lifted frame
        // continuous even when the hip is stationary during a quick turn.
        if(!Strike && Locked[S] && Replant[S]<=0){
            const double Distance=FVector::Dist2D(Anchor[S],Tip);
            if(Distance>34. || (OffFloor && Distance>7.)){
                Replant[S]=.14f;
                ReleasePoint[S]=Anchor[S];
                Locked[S]=false;
            }
        }
        if(OffFloor)Locked[S]=false;
        // Compute the airborne target before release. Applying the braking
        // correction only after release would move it up to 27 cm in one tick.
        FVector SwingOffset=FVector::ZeroVector;
        if(!Locked[S] && Plant>.01f && Stepping){
            const double Free=FMath::SmoothStep(6.,16.,Tip.Z)*Plant;
            // Shorten airborne steps and widen the base on the outside leg.
            const double Side=S?1.:-1.;
            const double Spread=3.+FMath::Max(0.,-Side*Cut)*7.+
                (Side*ContactSign<0?CatchStep*18.:0.);
            const FVector Expected=Origin+GetActorRightVector()*Side*(13.+Spread)+
                GetActorForwardVector()*FMath::Clamp(double(Speed)*3.,0.,15.);
            FVector CorrectionToStep=(Expected-World.TransformPosition(F.GetLocation())).GetClampedToMaxSize2D(27.);
            CorrectionToStep.Z=FMath::Clamp(13.-H,-16.,3.);
            SwingOffset=CorrectionToStep*Free;
        }
        if(Replant[S]>0){
            // A long frame cannot consume both toe-off and landing at once. Use the
            // elapsed time at playing frame rates and retain a visible flight phase on hitches.
            const float Swift=FMath::SmoothStep(3.7f,7.f,Speed);
            Replant[S]=FMath::Max(0.f,Replant[S]-FMath::Min(.052f,Dt*(1.f+.39f*Swift)));
            const float T=1.f-Replant[S]/.14f;
            const float Cross=FMath::SmoothStep(.12f,.95f,T);
            FVector Shift=FMath::Lerp(ReleasePoint[S]-Tip,SwingOffset,double(Cross));
            Shift.Z=FMath::Max(SwingOffset.Z*Cross,4.65+9.*FMath::Sin(PI*T)-H);
            Goals[S]+=World.InverseTransformVector(Shift);
            if(T<1.f){
                if(T>.93f && Tip.Z+Shift.Z<6.2){
                    Replant[S]=0;
                    Anchor[S]=Tip+Shift; Locked[S]=true;
                }
                continue;
            }
            Goals[S]=F.GetLocation();
        }
        const double Land=Strike?6.15:6.62;
        if(!Locked[S] && Tip.Z<Land && H<Land){
            // If the prior swing already touched the ground, the plant begins
            // there, not a full stride farther on when the new clip starts.
            const FVector& Contact=Performance.LastToe[S];
            const bool Down=Walking && PriorStep && Contact.Z<6.35 && FVector::Dist2D(Origin,Contact)<52. &&
                FVector::Dist2D(Tip,Contact)<29.;
            Anchor[S]=Down?Contact:Tip;
            Locked[S]=true;
        }
        if(Locked[S]){
            FVector Shift=Anchor[S]-Tip;
            const FVector DesiredAnkle=World.TransformPosition(Goals[S])+Shift;
            const double Behind=-FVector::DotProduct(DesiredAnkle-Origin,GetActorForwardVector());
            const double Reach=(DesiredAnkle-Origin).Size2D();
            const double Roll=Stepping?FMath::Max(FMath::SmoothStep(39.,58.,Behind),
                                  FMath::SmoothStep(52.,69.,Reach)):0.;
            if(!Strike && !Keeper && GroundFoot<0 && Stepping && Speed>1.2f && Behind>3.5){
                // Take the final push around the anchored forefoot. Rotate the
                // shin-to-boot chain before solving, so the sole cannot translate
                // with a rising heel. Heel-first touchdown remains untouched.
                const double Back=FMath::SmoothStep(3.5,27.,Behind);
                const double Push=Back*FMath::SmoothStep(1.2,4.8,double(Speed))*
                    (1.-.55*Brake)*(1.-.42*RecoveryLoad);
                const FVector Axis=FVector::CrossProduct(FVector::UpVector,Tip-Heel).GetSafeNormal();
                const double Current=FMath::Atan2(Heel.Z-Tip.Z,FVector::Dist2D(Heel,Tip));
                const double Radians=FMath::Clamp(Push*.32-FMath::Max(0.,Current),0.,.32);
                if(Radians>.001 && !Axis.IsNearlyZero() && Current>-.14){
                    const FVector Pivot=World.InverseTransformPosition(Tip);
                    const FVector Relative=F.GetLocation()-Pivot;
                    const FQuat Q(World.InverseTransformVectorNoScale(Axis).GetSafeNormal(),Radians);
                    Goals[S]+=Q.RotateVector(Relative)-Relative;
                    const int Parent=Ref.GetParentIndex(Foot[S]);
                    const FQuat Rot=(B[Parent].GetRotation().Inverse()*Q*F.GetRotation()).GetNormalized();
                    Local[Foot[S]].SetRotation(Rot);
                }
            }
            const double Blend=1.-FMath::SmoothStep(Saving?7.4:6.5,Lift,Tip.Z);
            Shift=Shift.GetClampedToMaxSize2D(36.);
            Shift.Z=(FMath::Clamp(4.65-H,-3.,4.)+Roll*7.)*Blend;
            // Keep the horizontal pivot through the *whole* loaded phase.
            // Fading it the instant the uncorrected gait starts lifting the
            // toe causes the last visible ground frame to skate with the hip.
            if(Strike) {Shift.X*=Blend;Shift.Y*=Blend;}
            Goals[S]+=World.InverseTransformVector(Shift);
            Sink=FMath::Min(Sink,Shift.Z*.6);
            if(Roll>.68){
                if(!Strike){ReleasePoint[S]=Anchor[S];Replant[S]=.14f;}
                Locked[S]=false;
            }
        }else{
            Goals[S]+=World.InverseTransformVector(SwingOffset);
        }
    }
    if(Walking){
        // A high-rate render must not skip the entire swing as the raw take
        // or brake changes. Guard only a free boot, before the two-bone solve.
        for(int S=0;S<2;++S){
            if(Locked[S])continue;
            const FVector Offset=World.TransformVector(Goals[S]-B[Foot[S]].GetLocation());
            const FVector Front=(B[Toe[S]]*World).TransformPosition(ToeLocal[S])+Offset;
            const FVector Back=(B[Foot[S]]*World).TransformPosition(HeelLocal[S])+Offset;
            const FVector& From=Performance.LastToe[S];
            FVector Delta=FVector::ZeroVector;
            if(PriorStep){
                const FVector Travel=Front-From;
                const double Limit=(466.+Speed*204.)*Dt;
                Delta=Travel.GetClampedToMaxSize2D(Limit)-Travel;
                const double ZSpan=Dt*(375.+Speed*49.);
                Delta.Z=FMath::Clamp(Travel.Z,-ZSpan,ZSpan)-Travel.Z;
                // A swinging boot should clear the pitch while travelling
                // through. Let the heel roll and the toe land as it slows.
                const double Pace=(Travel+Delta).Size2D()/FMath::Max(.004,double(Dt));
                const double Lift=FMath::SmoothStep(165.,485.,Pace)*FMath::SmoothStep(1.,4.,double(Speed));
                Delta.Z=FMath::Max(Delta.Z,4.45+4.2*Lift-Front.Z);
            }
            Delta.Z=FMath::Max(Delta.Z,3.9-FMath::Min(Front.Z,Back.Z));
            Goals[S]+=World.InverseTransformVector(Delta);
        }
    }
    if(Walking && !Recovery && Performance.SharedContact && !Performance.OnCue &&
       Performance.Contest.Interaction.Guard()>.001f){
        const auto& Zone=Performance.Contest.Interaction;
        for(int S=0;S<2;++S){
            if(Locked[S] || GroundFoot==S)continue;
            const FVector Offset=World.TransformVector(Goals[S]-B[Foot[S]].GetLocation());
            const FVector Nose=(B[Toe[S]]*World).TransformPosition(ToeLocal[S])+Offset;
            const FVector Back=(B[Foot[S]]*World).TransformPosition(HeelLocal[S])+Offset;
            for(const auto& Guard:Zone.Sides){
                if(Guard.Kind==PlayerContact::Shape::Low || Guard.Guard<=.01f || Guard.Distance>1.08f)continue;
                const FVector N(Guard.Normal.X,Guard.Normal.Y,0.);
                const double Limit=Guard.Distance*50.-Guard.Width*50.-7.12;
                const double Edge=FMath::Max(FVector::DotProduct(Nose-GetActorLocation(),N),
                                             FVector::DotProduct(Back-GetActorLocation(),N));
                const double Lateral=FMath::SmoothStep(.29,.78,FMath::Abs(double(Guard.Side)));
                const double Frontal=Guard.Front>.1f && !Guard.Parallel?.93:0.;
                const double Retreat=FMath::Clamp(Edge-Limit,0.,15.5)*FMath::Max(Lateral,Frontal)*Guard.Guard;
                if(Retreat>.01)Goals[S]-=World.InverseTransformVector(N*Retreat);
            }
        }
    }
    FVector PelvisDelta(Balance.X*.28-Cut*2.2+ContactSign*CatchStep*6.,Balance.Y*.28-Brake*2.,-Load*3.1-Plant*5.3+Sink);
    if(Touching && ContactAmount>.001){
        if(TakingFoot){
            // Settle the body behind a far delivery before extending the shin.
            const int Bend=Ref.GetParentIndex(Foot[Taking]),Start=Ref.GetParentIndex(Bend);
            const FVector Centre=B[Start].GetLocation();
            const FVector Gap=Goals[Taking]-Centre;
            const double Need=FMath::Clamp(Gap.Size2D()-32.,0.,23.);
            PelvisDelta+=Gap.GetSafeNormal2D()*(Need*ContactAmount);
            // Measure the residual after the step. Keep both bone lengths fixed.
            // Drop through the knee before paying out the last few cm of reach.
            const FVector KneeAt=B[Bend].GetLocation();
            const double Radius=FVector::Dist(Centre,KneeAt)+FVector::Dist(KneeAt,B[Foot[Taking]].GetLocation())-.75;
            const FVector ToFoot=Gap-PelvisDelta;
            const double Miss=FMath::Clamp(ToFoot.Size()-Radius,0.,12.)*ContactAmount;
            if(Miss>0.)PelvisDelta+=ToFoot.GetSafeNormal()*Miss;
        }else if(Torso>0){
            const FVector Ray=MeetBall-World.TransformPosition(BodySite());
            const FVector Delta=Ray.GetSafeNormal()*(Ray.Size()-11.);
            const FVector Want=World.InverseTransformVector(Delta);
            // The last step closes a wide pass. Stop at a reachable split
            // stance, lowering the body enough to retain the stance foot.
            const double Wide=FMath::SmoothStep(38.,75.,FVector::Dist2D(MeetBall,GetActorLocation()));
            FVector Gift=Want.GetClampedToMaxSize2D(23.+15.*Wide);
            Gift.Z=FMath::Clamp(Want.Z,-19.-5.*Wide,5.);
#if WITH_EDITOR
            if(Arrival.Marker && (FParse::Param(FCommandLine::Get(),TEXT("FirstTouch41")) ||
                                  FParse::Param(FCommandLine::Get(),TEXT("CaptureActions34"))))
                UE_LOG(LogTemp,Display,TEXT("UpperReceive50 player=%d thigh=%d xy=%.2f z=%.2f limit_cm=%.2f"),
                    P.Index,int(TrapHip>0),Want.Size2D(),Want.Z,(Gift-Want).Size());
#endif
            PelvisDelta=FMath::Lerp(PelvisDelta,Gift,ContactAmount);
        }
    }
    // Reach is measured in the unscaled skeleton, not at the actor origin. Keep a little
    // knee flex under the current load instead of stretching the heel along the grass.
    if(!Strike && !Keeper && GroundFoot<0 && !(Touching && ContactAmount>.01 && !TakingFoot)){
        double Need=0.;
        for(int S=0;S<2;++S)if(Locked[S] && Replant[S]<=0){
            const int K=Ref.GetParentIndex(Foot[S]);
            const FVector Top=B[Ref.GetParentIndex(K)].GetLocation(),Mid=B[K].GetLocation();
            const double Length=FVector::Dist(Top,Mid)+FVector::Dist(Mid,B[Foot[S]].GetLocation())-.42;
            const FVector Delta=Top+PelvisDelta-Goals[S];
            const double Height=FMath::Sqrt(FMath::Max(0.,Length*Length-Delta.SizeSquared2D()));
            Need=FMath::Max(Need,Delta.Z-Height);
        }
        Performance.SupportFlex=FMath::Clamp(FMath::Max(float(Need),Performance.SupportFlex-35.f*Dt),0.f,6.4f);
        PelvisDelta.Z-=Performance.SupportFlex;
    }else Performance.SupportFlex=0.f;
    const bool FreeShoulder=!Strike && !Keeper && !Recovery && P.SkillTimer<=0.f && !Performance.Throwing &&
        !Performance.Air.Active && !Performance.OnCue;
    if(FreeShoulder && Performance.SharedContact && !Performance.Trapping){
        const auto& Contact=Performance.Contest.Interaction;
        double Yield=0.,Across=0.;
        FVector BackStep=FVector::ZeroVector;
        for(const auto& Wing:Contact.Sides){
            if(!Carry && !Wing.Parallel && Wing.Guard>.05f && Wing.Front>.18f && Wing.Distance<.93f &&
               Wing.Kind!=PlayerContact::Shape::Low){
                const FVector N(Wing.Normal.X,Wing.Normal.Y,0.);
                // In a head-on stop sink into the stance, withdrawing the
                // centre of mass. Sole anchors continue to own the planted legs.
                const double Push=FMath::Clamp((.86-Wing.Distance)*24.,.0,6.1)*Wing.Guard;
                const double Forward=FVector::DotProduct(World.TransformPosition(B[Hip].GetLocation())-GetActorLocation(),N);
                const double Share=Wing.Rival==Contact.Sides[1].Rival && Wing.Rival==Contact.Sides[0].Rival?.5:1.;
                BackStep-=N*FMath::Max(0.,Push+FMath::Min(1.,Forward))*Share;
            }
            const double Effort=FMath::Min(double(Wing.Guard),Wing.Press+Wing.Impact*.35);
            const double Relative=FMath::Clamp(Wing.Height*4.,0.,1.);
            Yield=FMath::Max(Yield,Effort*(1.65+Relative*2.83+Wing.Weight*1.25+Wing.Impact));
            Across+=Wing.Side*Effort*Wing.Weight*2.3;
        }
        // Positive component X points to the player's left. Keep the goals of
        // both feet where they were while the hips yield to one or two loads.
        PelvisDelta+=World.InverseTransformVector(BackStep.GetClampedToMaxSize(6.75));
        PelvisDelta.Z-=Yield;
        PelvisDelta.X+=FMath::Clamp(Across,-2.,2.);
    }
    const auto& Marking=Performance.Jostle;
    const double Protect=FreeShoulder?double(Marking.Guard):0.;
    const double Settle=FreeShoulder?double(Marking.Press):0.;
    if(Protect>.0001 || Settle>.0001){
        // The head stays level while the taller player drops a shoulder and
        // flexes the outside leg to meet a lower challenge.
        const double Braced=Settle*(2.1+2.6*FMath::Max(0.f,Marking.Dip)+1.1*P.ImpactLoad*(P.BraceTime>0));
        PelvisDelta.Z-=Braced;
        BendJoint(Bone(TEXT("spine_01")),FVector::ForwardVector,-.039*Protect);
        BendJoint(Bone(TEXT("neck_01")),FVector::ForwardVector,.077*Protect);
    }
    Local[Hip].AddToTranslation(B[Ref.GetParentIndex(Hip)].InverseTransformVector(PelvisDelta));
    const double Lean=(P.Profile.LeftFoot?-1.:1.)*Alpha;
    Local[Chest].ConcatenateRotation(FQuat(FVector::UpVector,.055*Lean));
    Local[Chest].NormalizeRotation();
    Update(Hip);
    // Leave the raised leg free to yield with the thigh. Restoring its old
    // ankle after moving the pelvis would rotate the femur off the ball.
    // Transfer control back to the gait as the knee comes down.
    if(TrapHip>0 && ContactAmount>.001)
        Goals[Taking]=FMath::Lerp(Goals[Taking],B[Foot[Taking]].GetLocation(),ContactAmount);
    for(int S=0;S<2;S++) if(!Goals[S].Equals(B[Foot[S]].GetLocation(),.01)) Solve(Foot[S],Goals[S]);
    if(Walking){
        for(int S=0;S<2;++S)
            Performance.LastToe[S]=(B[Toe[S]]*World).TransformPosition(ToeLocal[S]);
        Performance.HasSwing=true;
    }
    if(Protect>.0001 || Settle>.0001){
        // Midway between the two simulation centres is the sleeve contact
        // plane. Both actors use the same plane, independent of update order.
        const FVector N(Marking.Bearing.X,Marking.Bearing.Y,0.);
        const double Flank=FVector::DotProduct(N,GetActorRightVector());
        const double FaceOn=1.-FMath::SmoothStep(.21,.62,FMath::Abs(Flank));
        const bool Right=Flank>0.;
        const FVector Toward=Right?GetActorRightVector():-GetActorRightVector();
        const FVector Front=GetActorForwardVector();
        const double ContactLine=Marking.Distance*50.;
        const double ShoulderWidth=7.5;
        const auto Place=[&](int J){return World.TransformPosition(B[J].GetLocation());};
        const int Active=Bone(Right?TEXT("upperarm_r"):TEXT("upperarm_l"));
        const int Lumbar=Bone(TEXT("spine_01")),Neck=Bone(TEXT("neck_01"));
        if(Active>0 && Lumbar>0 && Neck>0 && FaceOn<1.){
            const FVector Base=Place(Lumbar),Shoulder=Place(Active);
            const double Shelf=FMath::Clamp(ContactLine-ShoulderWidth,19.,22.4);
            // A runner can still be unwinding a 20 degree cut. Measure the
            // seam towards the other body in world space, not at actor yaw.
            const double Pre=FMath::SmoothStep(.65,.95,FMath::Abs(Flank));
            const double Lateral=FVector::DotProduct(Shoulder-GetActorLocation(),FMath::Lerp(Toward,N,Pre));
            const double DistancePerRadian=FMath::Max(20.,(Shoulder.Z-Base.Z)*FMath::Abs(Flank));
            const double Tilt=FMath::Clamp((Shelf-Lateral)/DistancePerRadian,-.17,.19);
            const double Work=FMath::Max(Settle,Protect*FMath::SmoothStep(22.,25.,Lateral));
            const double Roll=(Right?-1.:1.)*Tilt*Work*Pre;
            BendJoint(Lumbar,FVector::RightVector,Roll*.68);
            BendJoint(Chest,FVector::RightVector,Roll*.32);
            BendJoint(Neck,FVector::RightVector,-Roll*.79);
            Update(Lumbar);
        }
        for(int S=0;S<2;++S){
            const bool Inside=bool(S)==Right;
            const double Shield=Inside?Protect:Protect*FaceOn;
            if(Shield<=.0001)continue;
            const int Hand=Bone(S?TEXT("hand_r"):TEXT("hand_l"));
            if(Hand<1)continue;
            const int Elbow=Ref.GetParentIndex(Hand),Arm=Ref.GetParentIndex(Elbow);
            const FVector Out=(S?1.:-1.)*GetActorRightVector();
            const FVector Shoulder=Place(Arm),FromElbow=Place(Elbow),FromWrist=Place(Hand);
            const FVector Origin=GetActorLocation();
            const double FrontBack=FaceOn*FVector::DotProduct(N,Front);
            const double Loading=Settle*(1.-FaceOn);
            // Retain the runner's swing on a glancing pass, bend the leading
            // elbow during compression and fold the wrist toward the ribs.
            const double SetBack=4.9+1.6*Marking.Ahead+3.3*FrontBack;
            const double Raise=.36+.54*Loading+.31*FaceOn;
            const double ChestDepth=FVector::DotProduct(Shoulder-Origin,Front);
            const double Tuck=FMath::Clamp(ContactLine-5.7,22.,28.);
            const double Trunk=FVector::DotProduct(Place(Chest)-Origin,Out);
            const double Width=FMath::Max(Trunk+19.95,Tuck);
            // Rotation only. Never shorten a forearm or stretch a sleeve.
            auto Direct=[&](int RootJoint,int TipJoint,const FVector& Raw,double X,double Y,double Mix,double Margin){
                const FVector Pivot=Place(RootJoint);
                const FVector Start=Place(TipJoint);
                const double Len=FMath::Max(2.,FVector::Dist(Pivot,Start));
                const FVector Natural=Raw-Pivot;
                const double Back=FMath::Lerp(FVector::DotProduct(Natural,Front),X-FVector::DotProduct(Pivot-Origin,Front),Mix);
                const double Z=FMath::Lerp(Natural.Z,Y,Mix);
                const FVector Axis=(Front*Back+FVector::UpVector*Z).GetSafeNormal();
                const double From=FVector::DotProduct(Pivot-Origin,Out);
                const double Curve=FMath::Lerp(FVector::DotProduct(Natural,Out),Margin-From,Shield);
                const double Span=FMath::Clamp(Curve,-.68*Len,.68*Len);
                const FVector Spot=Pivot+Out*Span+Axis*FMath::Sqrt(FMath::Max(.1,Len*Len-Span*Span));
                Aim(RootJoint,TipJoint,World.InverseTransformPosition(Spot));
            };
            Direct(Arm,Elbow,FromElbow,ChestDepth-SetBack,-24.,Shield*(.37+Loading*.5+.42*FaceOn),Width);
            B[Hand]=Local[Hand]*B[Elbow];
            const double Reach=FVector::DotProduct(Place(Elbow)-Origin,Front)+23.-9.*FrontBack;
            Direct(Elbow,Hand,FromWrist,Reach,-9.+12.*Raise,Shield*(.55+Loading*.32+.42*FaceOn),
                FMath::Clamp(Width-6.2-1.9*Loading,13.,23.));
            Update(Hand);
        }
    }
    ShapeContest(false);
    ProtectSoles();
}

FVector AFootballPlayerActor::ContactNormal(int Side,const FTransform& Transform) const
{
    if(!Performance.Clip || !Performance.Clip->HasBootPatch)return FVector::ZeroVector;
    auto N=Performance.Clip->BootNormal;
    if(Performance.Mirrored)N.X=-N.X;
    return Transform.TransformVectorNoScale(FootBind[Side].InverseTransformVectorNoScale(N)).GetSafeNormal();
}

FVector AFootballPlayerActor::StrikePoint(int Side,int Type) const
{
    if(Performance.Clip && Performance.Clip->HasBootPatch){
        auto P=Performance.Clip->BootPoint;
        if(Performance.Mirrored)P.X=-P.X;
        return FootBind[Side].InverseTransformPosition(P);
    }
    if(Performance.Clip && Performance.Clip->Sites.Num()){
        const FName N=Performance.Clip->Sites[0];
        if(N==TEXT("sock_foot_instep_r") || N==TEXT("sock_foot_instep_l"))return DriveLocal[Side];
        if(N==TEXT("sock_foot_outside_r") || N==TEXT("sock_foot_outside_l"))return OutsideLocal[Side];
        if(N==TEXT("sock_foot_toe_r") || N==TEXT("sock_foot_toe_l"))return KickToeLocal[Side];
        if(N==TEXT("sock_foot_heel_r") || N==TEXT("sock_foot_heel_l"))return HeelLocal[Side];
        return InsideLocal[Side];
    }
    return Type==3 && ActiveMotion!=TEXT("V32Finish") ? DriveLocal[Side]:InsideLocal[Side];
}

void AFootballPlayerActor::ContactWeights(float* Weights) const
{
    static const FName Keys[]={TEXT("MT_ShoulderWidth"),TEXT("MT_ChestDepth"),TEXT("MT_WaistGirth"),
        TEXT("MT_ThighMuscle"),TEXT("MT_CalfMuscle"),TEXT("MT_ArmMuscle"),
        TEXT("Cloth_ShortDrive_l"),TEXT("Cloth_ShortDrive_r"),TEXT("Cloth_HipPull_l"),
        TEXT("Cloth_HipPull_r"),TEXT("Cloth_DampDrape")};
    for(int32 I=0;I<11;++I){
        const FName* Key=Face.Channels.Find(Keys[I]);
        Weights[I]=Key?Athlete->GetMorphTarget(*Key):I<6?BodyFit.Shape[I]:0.f;
    }
}

bool AFootballPlayerActor::PresentationContact(FName Take,int32 EventIndex,bool bMirror,FVector& Point,FVector& Outward) const
{
    Point=Outward=FVector::ZeroVector;
    if(!Athlete || Detail<0 || !UseBodyFit())return false;
    const FFootballClip* C=FPlayerMotionBank::Get().Find(Take);
    float Weights[11]{};
    ContactWeights(Weights);
    if(!Performance.Binding.Surface(C,EventIndex,Athlete->GetComponentSpaceTransforms(),bMirror,
                                    Weights,Point,&Outward))return false;
    const FTransform& Transform=Athlete->GetComponentTransform();
    Point=Transform.TransformPosition(Point);
    Outward=Transform.TransformVectorNoScale(Outward).GetSafeNormal();
    return true;
}

FVector AFootballPlayerActor::PresentationTrapSite(FName Technique,bool Left) const
{
    if(!Athlete || Detail<0)return GetActorLocation();
    const bool Actual=Technique==Performance.MotionName && Performance.Trapping && Performance.Clip;
    FVector Point,Outward;
    if(PresentationContact(Actual?Performance.Clip->Name:Technique,0,Actual?Performance.MirrorSample():Left,
                           Point,Outward))return Point;
    const int32 S=Left?0:1;
    if(Technique==TEXT("Chest") || Technique==TEXT("ChestTurn"))
        return Athlete->GetSocketTransform(TEXT("spine_03")).TransformPosition(TrapChest);
    if(Technique==TEXT("Thigh"))
        return Athlete->GetSocketTransform(Left?TEXT("thigh_l"):TEXT("thigh_r")).TransformPosition(TrapThigh[S]);
    if(Technique==TEXT("SoleTrap"))
        return Athlete->GetSocketTransform(Left?TEXT("ball_l"):TEXT("ball_r")).TransformPosition(Sole[S]);
    return Athlete->GetSocketTransform(Left?TEXT("foot_l"):TEXT("foot_r")).TransformPosition(
        Technique==TEXT("InterceptGo")?KickToeLocal[S]:InsideLocal[S]);
}

FVector AFootballPlayerActor::PresentationPoint(FName Bone) const
{
    return Athlete && Detail>=0 ? Athlete->GetSocketLocation(Bone):GetActorLocation();
}

bool AFootballPlayerActor::PlayPresentation(FName Name,bool Mirror,float Rate,float StartSeconds)
{
    const FFootballClip* C=FPlayerMotionBank::Get().Find(Name);
    if(!C || !FMath::IsFinite(Rate) || !FMath::IsFinite(StartSeconds) ||
       StartSeconds<0 || StartSeconds*60.f>=C->Frames)return false;
    Performance.StartCue(Name,Mirror,Rate,StartSeconds*60.f);
    return true;
}

float AFootballPlayerActor::PresentationEventSeconds(FName Name,int32 Contact) const
{
    const auto* C=FPlayerMotionBank::Get().Find(Name);
    return C && C->Contacts.IsValidIndex(Contact)?C->Contacts[Contact]/60.f:-1.f;
}

bool AFootballPlayerActor::PresentationGloveCenters(FVector& LeftCenter,FVector& RightCenter) const
{
    LeftCenter=RightCenter=FVector::ZeroVector;
    if(!Athlete || !Keeper || !UseBodyFit() || Detail<0)return false;
    const auto* C=FPlayerMotionBank::Get().Find(Performance.MotionName);
    if(!C || C->Cradle.IsEmpty() || Performance.Frame<C->CradleStart-.001 ||
       Performance.Frame>C->CradleStart+C->Cradle.Num()-1+.001)return false;
    const auto& Binding=Performance.Binding;
    const auto& B=Athlete->GetComponentSpaceTransforms();
    const auto& WorldTransform=Athlete->GetComponentTransform();
    FVector Result[2];
    for(int32 I=0;I<2;++I){
        FVector Offset;
        if(!Binding.GloveOffset(C,Performance.Frame,Performance.Mirrored,I,WorldTransform.GetScale3D().Z,
                                BodyFit.Hand,B,Offset))return false;
        Result[I]=WorldTransform.TransformPosition(B[Binding.Wrist[I]].GetLocation()+Offset);
    }
    LeftCenter=Result[0];RightCenter=Result[1];
    return true;
}

bool AFootballPlayerActor::SamplePresentation(FName Name,float Seconds,bool Mirror,bool ApplyRoot)
{
    return SampleAuthoredPose(Name,Seconds,Mirror,ApplyRoot,true);
}

bool AFootballPlayerActor::SampleAuthoredPose(FName Name,float Seconds,bool Mirror,bool ApplyRoot,bool AlignHands,const FPlayerGreetingPose* Greeting)
{
    const auto& Bank=FPlayerMotionBank::Get();
    const auto* C=Bank.Find(Name);
    if(!C || Variants.Num()!=4 || !FMath::IsFinite(Seconds))return false;
    if(Detail!=0){
        Detail=0;
        Face.LastId=MIN_int32;
        Athlete->EmptyOverrideMaterials();
        Athlete->SetSkeletalMeshAsset(Variants[0]);
        Athlete->SetVisibleInRayTracing(true);
        if(Uniform) Athlete->SetMaterial(Athlete->GetMaterialIndex(TEXT("Kit")),Uniform);
        if(!Performance.Binding.Init(Variants[0]->GetRefSkeleton()))return false;
    }
    if(ActiveMotion!=TEXT("Move_Ready")){
        ActiveMotion=TEXT("Move_Ready");
        Athlete->SetAnimation(Motions.FindChecked(ActiveMotion));
    }
    const auto Sample=Bank.At(*C,Seconds*60.f,Mirror);
    ApplyIdentity(0,Keeper?11:0,Face.Channels.IsEmpty());
    Performance.Clock=Seconds;
    Performance.MotionName=Name;
    Performance.Frame=Seconds*60.f;
    Performance.Mirrored=Mirror;
    if(CastReady && !UseBodyFit())Face.Evaluate(Athlete,Performance,0.f,0.f,78.f,85.f,false);
    if(CastReady)Face.Express(Groom,Seconds,.14f,Performance.MotionName.ToString().StartsWith(TEXT("Cheer"))?.81f:0.f,0.f);
    auto* Mesh=CastChecked<UMatchPoseMesh>(Athlete);
    Mesh->SetRelativeLocation(ApplyRoot ? Mesh->GetRelativeRotation().RotateVector(
        Greeting?Greeting->Root:Sample.Root*Mesh->GetRelativeScale3D()):FVector::ZeroVector);
    Mesh->SetPosition(0,false);
    Mesh->TickAnimation(0,false);
    bool Applied=false;
    Mesh->Adjust=[&](TArray<FTransform>& B){
        Applied=Performance.Binding.Apply(Sample,B,true);
        if(!Applied)return;
        FitSkeleton(B);
        if(Greeting){Applied=Greeting->Write(Performance.Binding,Mirror,B);return;}
        if(AlignHands && UseBodyFit())
            Performance.Binding.FitGround(C,Performance.Frame,Mirror,ApplyRoot,1.,BodyFit,B);
        if(AlignHands && Keeper && UseBodyFit() && !C->Cradle.IsEmpty())
            Performance.Binding.FitPresentationCatch(C,Performance.Frame,Mirror,
                Athlete->GetComponentTransform().GetScale3D().Z,BodyFit.Hand,B);
    };
    Mesh->RefreshBoneTransforms();
    Mesh->Adjust=nullptr;
    if(CastReady && UseBodyFit()){
        const float Speed=C->StrideCM>0.f ? C->StrideCM*.6f/FMath::Max(1,C->Frames-1) : 0.f;
        Face.Evaluate(Athlete,Performance,Speed,0.f,78.f,85.f,false,&BodyFit);
        Mesh->PublishBodyShapes();
    }
    ShowProp(Name,Seconds*60.f);
    return Applied;
}

// Identity and small accessories are independent of player statistics and player control.
bool AFootballPlayerActor::SetPerformanceProfile(FName ProfileId)
{
    if(!ProfileId.IsNone() && !FMatchLook::Find(0,0,ProfileId))return false;
    const auto* Selected=ProfileId.IsNone()?nullptr:FMatchLook::Find(0,0,ProfileId);
    if(Selected && !Selected->Portrait.IsEmpty())
        Athlete->SetRelativeScale3D(Selected->PreviewSize);
    else if(Face.Style && !Face.Style->Portrait.IsEmpty())
        Athlete->SetRelativeScale3D(BodyPivot->GetRelativeScale3D());
    Face.Requested=ProfileId;
    const int Id=FMath::Max(0,Face.LastId),Index=FMath::Max(0,Face.LastIndex);
    Face.LastId=MIN_int32;
    ApplyIdentity(Id,Index,true);
    return true;
}

bool AFootballPlayerActor::SetPresentationNumber(int32 Number)
{
    if(Number < -1 || Number>99)return false;
    if(Fabric && Number!=NumberOverride && Number>0)
    {
        auto* Print=MatchPrint::Make(PrintedName,Number);
        if (!Print) return false;
        Fabric->SetTextureParameterValue(TEXT("Lettering"),Print);
    }
    NumberOverride=Number;
    if(Uniform)Uniform->SetScalarParameterValue(TEXT("Squad"),Number>=0?Number:FMatchLook::PreviewNumber(Face.LastIndex));
    return true;
}

void AFootballPlayerActor::UpdateSurface(float Value)
{
    if(FMath::Abs(Value-CurrentDampness)<.035f && !(Value==0.f && CurrentDampness>0.f))return;
    CurrentDampness=Value;
    if(Fabric)Fabric->SetScalarParameterValue(TEXT("Wetness"),Value);
    if(Uniform)Uniform->SetScalarParameterValue(TEXT("Wetness"),Value);
    if(auto* Material=Face.PortraitFinish.Get())
        Material->SetScalarParameterValue(TEXT("Wetness"),Value);
    for(auto& Item:LookMaterials)
        if(Item.Value && Item.Key!=TEXT("Eye") && Item.Key!=TEXT("Iris_Brown"))
            Item.Value->SetScalarParameterValue(TEXT("Wetness"),Value);
}

static FString MatchHairPath(FName Style,bool Far)
{
    const FString NewLabel=TEXT("Groom35_")+Style.ToString();
    const FString Label=!Far && FPackageName::DoesPackageExist(TEXT("/Game/MatchPlayers/Performance/")+NewLabel)?
        NewLabel:TEXT("Groom34_")+Style.ToString();
    return FString::Printf(TEXT("/Game/MatchPlayers/Performance/%s.%s"),*Label,*Label);
}

// Retain only the active look or its likely replacement per actor. No
// process-wide bench cache. The streamable handle is dropped at EndPlay.
void AFootballPlayerActor::WarmAppearance(const YSim::FSimPlayerProfile& Profile,int32 Slot)
{
    const FName Key=Profile.PortraitKey.empty()?NAME_None:FName(UTF8_TO_TCHAR(Profile.PortraitKey.c_str()));
    WarmLook(Profile.Id,Slot,Key);
}

void AFootballPlayerActor::WarmLook(int32 Id,int32 Slot,FName Key)
{
    if (!CastReady || (WarmId==Id && Key==WarmRoster)) return;
    WarmRoster=Key;
    WarmId=Id;
    AppearanceWarmup.Reset();
    const FMatchLook* Look=FMatchLook::Find(Id,Slot,Key);
    if (!Look) return;
    TArray<FSoftObjectPath> Paths;
    if (!Look->Portrait.IsEmpty())
    {
        if (!HairCache.FindRef(Look->Name) && FPackageName::DoesPackageExist(Look->Portrait))
            Paths.Emplace(Look->Portrait+TEXT(".")+Look->Name.ToString());
    }
    else if (Look->Hair!=TEXT("Bald") && !Look->Hair.IsNone())
    {
        if (!HairCache.FindRef(Look->Hair)) Paths.Emplace(MatchHairPath(Look->Hair,false));
        if (!HairCache.FindRef(TEXT("DistantCrop"))) Paths.Emplace(MatchHairPath(TEXT("Buzz"),true));
    }
    if (Paths.IsEmpty()) return;
    AppearanceWarmup=UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths);
#if WITH_EDITOR
    if (FParse::Param(FCommandLine::Get(),TEXT("Report54")))
        UE_LOG(LogTemp,Display,TEXT("Warm60 slot=%d id=%d look=%s mesh=%s handle=%d"),
            Slot,Id,*Look->Name.ToString(),*Paths[0].GetAssetName(),int(AppearanceWarmup.IsValid()));
#endif
}

void AFootballPlayerActor::ApplyIdentity(int Id,int Index,bool Changed)
{
    if(!CastReady || Detail<0)return;
    const bool Fresh=Face.LastId!=Id || Face.LastIndex!=Index;
    if(!Fresh && !Changed)return;
    Face.LastId=Id;Face.LastIndex=Index;
    if(Uniform)Uniform->SetScalarParameterValue(TEXT("Squad"),NumberOverride>=0?NumberOverride:FMatchLook::PreviewNumber(Index));
    CurrentDampness=-1.f;
    const FName Key=Face.Requested.IsNone()?Face.Roster:Face.Requested;
    const bool WasFitted=Face.Style && !Face.Style->Portrait.IsEmpty();
    const auto* NewStyle=FMatchLook::Find(Id,Index,Key);
    const bool KeepPortrait=!Fresh && WasFitted && NewStyle==Face.Style && Groom &&
        Groom->GetSkeletalMeshAsset() && Groom->GetSkeletalMeshAsset()==HairCache.FindRef(NewStyle->Name).Get() &&
        Groom->IsVisible();
    if(!KeepPortrait)
    {
        Face.EyeKeys.Reset();
        Face.PortraitFinish.Reset();
        if(Groom)Groom->ClearMorphTargets();
    }
    Face.Style=NewStyle;
    if (Face.Requested.IsNone() && Index>=0 && Index<22 && (Performance.Observed || !Face.Roster.IsNone() || (AdaptiveBody && BodyFit.ExplicitFrame)))
        Athlete->SetRelativeScale3D(BodyPivot->GetRelativeScale3D());
    else if(Face.Style && !Face.Style->Portrait.IsEmpty())Athlete->SetRelativeScale3D(Face.Style->PreviewSize);
    else if(WasFitted)Athlete->SetRelativeScale3D(BodyPivot->GetRelativeScale3D());
    if(!Face.Style){FitGarment();return;}
    const auto& Look=*Face.Style;
    Athlete->ClearMorphTargets();
    Face.Bind(Detail==0 || AdaptiveBody?Variants[Detail].Get():nullptr);
    if(Detail>0 && UseBodyFit()){
        static const FName Dimensions[]={TEXT("MT_ShoulderWidth"),TEXT("MT_ChestDepth"),TEXT("MT_WaistGirth"),
            TEXT("MT_ThighMuscle"),TEXT("MT_CalfMuscle"),TEXT("MT_ArmMuscle")};
        for(int32 I=0;I<6;++I){
            const float V=(Look.Portrait.IsEmpty() || BodyFit.ExplicitFrame)?BodyFit.Shape[I]:
                FMath::Lerp(Look.Build[I],BodyFit.Shape[I],.36f);
            for(auto It=Face.Channels.CreateConstKeyIterator(Dimensions[I]);It;++It)
                Athlete->SetMorphTarget(It.Value(),V,true);
        }
    }
    auto Skin=[&](FName Slot){
        const int32 K=Athlete->GetMaterialIndex(Slot);
        if(K==INDEX_NONE)return;
        auto& Inst=LookMaterials.FindOrAdd(Slot);
        if(!Inst)Inst=Athlete->CreateDynamicMaterialInstance(K);
        else Athlete->SetMaterial(K,Inst);
        if(!Inst)return;
        if(Slot==TEXT("Eye") || Slot==TEXT("Iris_Brown"))Inst->SetVectorParameterValue(TEXT("Iris"),Look.Iris);
        if(Slot==TEXT("Boot"))Inst->SetVectorParameterValue(TEXT("Upper"),
            OfficialRole!=INDEX_NONE ? FLinearColor(.012f,.018f,.027f) : Look.Upper);
        if(Slot==TEXT("Hair"))Inst->SetVectorParameterValue(TEXT("HairTone"),Look.HairColour);
        if(Slot==TEXT("Skin") || Slot==TEXT("Complexion"))
            Inst->SetVectorParameterValue(TEXT("SkinTone"),Look.Complexion);
        if(Slot==TEXT("Complexion")){
            Inst->SetVectorParameterValue(TEXT("BeardTint"),Look.Beard);
            Inst->SetVectorParameterValue(TEXT("Zones"),Look.Zones);
        }
    };
    Skin(TEXT("Skin")); Skin(TEXT("Complexion")); Skin(TEXT("Eye")); Skin(TEXT("Iris_Brown")); Skin(TEXT("Hair")); Skin(TEXT("Boot"));
    if(!Groom){
        Groom=NewObject<USkeletalMeshComponent>(this);
        Groom->SetupAttachment(Athlete);
        Groom->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Groom->SetGenerateOverlapEvents(false);
        Groom->RegisterComponent();
    }
    // Restore the shared head first on every substitution / tier change.
    // Only hide its face, brows and eyes once the entire replacement is loaded.
    Athlete->ShowAllMaterialSections(0);
    FitGarment();
    if(!Look.Portrait.IsEmpty())
    {
        auto& Mesh=HairCache.FindOrAdd(Look.Name);
        if(!Mesh && FPackageName::DoesPackageExist(Look.Portrait))
            Mesh=LoadObject<USkeletalMesh>(nullptr,*(Look.Portrait+TEXT(".")+Look.Name.ToString()));
        if(Mesh && Mesh->GetSkeleton()==Variants[Detail]->GetSkeleton() &&
            Athlete->GetMaterialIndex(TEXT("Complexion"))!=INDEX_NONE)
        {
            for(FName Slot:{FName(TEXT("Complexion")),FName(TEXT("Hair")),FName(TEXT("Eye")),FName(TEXT("Iris_Brown"))})
            {
                const int32 I=Athlete->GetMaterialIndex(Slot);
                if(I!=INDEX_NONE)Athlete->ShowMaterialSection(I,I,false,0);
            }
            // Changing the body tier requires a new bone map, not a new
            // portrait mesh, morph lookup or dynamic material instance.
            if(!KeepPortrait)
            {
                Groom->SetSkeletalMeshAsset(Mesh);
                Face.BindPortrait(Groom);
            }
            Groom->SetLeaderPoseComponent(Athlete,true,false);
            Groom->SetComponentTickEnabled(false);
            Groom->SetVisibleInRayTracing(Detail==0);
            Groom->SetVisibility(true);
            if(Fresh)
                UE_LOG(LogTemp,Display,TEXT("FiveStar bound mesh=%s card=%d slot=%d tier=%d"),*Mesh->GetName(),Id,Index,Detail);
            return;
        }
        UE_LOG(LogTemp,Warning,TEXT("FiveStar fallback %s tier=%d"),*Look.Name.ToString(),Detail);
    }
    const FName HairId=Look.Hair==TEXT("Bald")?NAME_None:Detail>1?FName(TEXT("Buzz")):Look.Hair;
    if(!HairId.IsNone()){
        const bool Far=Detail>1;
        auto& Asset=HairCache.FindOrAdd(Far?FName(TEXT("DistantCrop")):HairId);
        if(!Asset){
            Asset=LoadObject<USkeletalMesh>(nullptr,*MatchHairPath(HairId,Far));
        }
        if(Asset){
            if(Groom->GetSkeletalMeshAsset()!=Asset){
                Groom->SetSkeletalMeshAsset(Asset);
                Groom->SetLeaderPoseComponent(Athlete,true,false);
                Groom->SetComponentTickEnabled(false);
            }
            Groom->SetVisibleInRayTracing(Detail==0);
            Groom->SetVisibility(true);
            auto& Colour=LookMaterials.FindOrAdd(Far?FName(TEXT("DistantFibre")):FName(TEXT("Fibre")));
            if(!Colour){ Groom->EmptyOverrideMaterials(); Colour=Groom->CreateDynamicMaterialInstance(0); }
            if(Colour){
                Colour->SetVectorParameterValue(TEXT("HairTone"),Look.HairColour);
                if(!Far)Colour->SetVectorParameterValue(TEXT("SkinTone"),Look.Complexion);
                for(int N=0;N<Groom->GetNumMaterials();N++)Groom->SetMaterial(N,Colour);
            }
        }else Groom->SetVisibility(false);
    }else Groom->SetVisibility(false);
    if(Detail==0 && Face.Channels.Num()>0){
        UE_LOG(LogTemp,Verbose,TEXT("Cast34 profile=%s morphs=%d style=%s"),*Look.Name.ToString(),Face.Channels.Num(),*Look.Hair.ToString());
    }
}

void AFootballPlayerActor::ShowProp(FName Key,float Time)
{
    const bool Yellow=Key==TEXT("RefYellow") && Time>=17 && Time<90;
    const bool Red=Key==TEXT("RefRed") && Time>=15 && Time<85;
    const bool Bottle=Key==TEXT("WaterBreak") && Time>=5 && Time<69;
    const bool Whistle=Time>=3 && Time<=27 && (Key==TEXT("RefWhistle") || Key==TEXT("RefGoal") ||
        Key==TEXT("RefSpot") || Key==TEXT("RefOffside"));
    const bool Flag=Key==TEXT("CheerFlag");
    if(!Yellow && !Red && !Bottle && !Whistle && !Flag){
        if(HeldItem && HeldItem->IsVisible())HeldItem->SetVisibility(false,true);
        return;
    }
    if(!HeldItem){
        HeldItem=NewObject<UStaticMeshComponent>(this);
        HeldItem->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        HeldItem->SetGenerateOverlapEvents(false);
        HeldItem->SetCanEverAffectNavigation(false);
        HeldItem->SetupAttachment(RootScene);
        HeldItem->RegisterComponent();
    }
    const FName Kind=Bottle?TEXT("Hydration"):Whistle?TEXT("Whistle"):Flag?TEXT("Flag"):Red?TEXT("Red"):TEXT("Yellow");
    if(PropName!=Kind){
        PropName=Kind;
        const FString Model=Yellow || Red?FString(TEXT("Card")):Kind.ToString();
        const FString Path=FString::Printf(TEXT("/Game/MatchPlayers/Performance/Field36_%s"),*Model);
        UStaticMesh* Source=nullptr;
        if(FPackageName::DoesPackageExist(Path))Source=LoadObject<UStaticMesh>(nullptr,*(Path+TEXT(".Field36_")+Model));
        const bool Detailed=Source!=nullptr;
        if(!Source && !Whistle && !Flag)Source=LoadObject<UStaticMesh>(nullptr,Bottle?
            TEXT("/Engine/BasicShapes/Cylinder.Cylinder"):TEXT("/Engine/BasicShapes/Cube.Cube"));
        HeldItem->EmptyOverrideMaterials();
        HeldItem->SetStaticMesh(Source);
        if(Source && (Yellow || Red || !Detailed)){
            auto* Surface=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/MatchPlayers/Performance/M_34_Card.M_34_Card"));
            if(auto* Paint=HeldItem->CreateDynamicMaterialInstance(0,Surface))
                Paint->SetVectorParameterValue(TEXT("Accent"),Bottle?FLinearColor(.026,.45,.85):
                    Red?FLinearColor(.88,.008,.004):FLinearColor(.97,.69,.004));
        }
        HeldItem->SetWorldScale3D(Detailed?FVector::OneVector:Bottle?FVector(.065,.065,.24):FVector(.084,.005,.121));
    }
    if(!HeldItem->GetStaticMesh()){HeldItem->SetVisibility(false);return;}
    if(!HeldItem->IsVisible())HeldItem->SetVisibility(true);
    const bool Left=Performance.Mirrored;
    const FVector Forward=GetActorForwardVector(),Right=GetActorRightVector()*(Left?-1.:1.);
    const FTransform Hand=Athlete->GetSocketTransform(Left?TEXT("hand_l"):TEXT("hand_r"));
    const FVector PalmCenter=Hand.TransformPosition(Palm[Left?0:1]);
    const FVector Finger=(PalmCenter-Hand.GetLocation()).GetSafeNormal();
    if(Flag){
        const FVector Foot=GetActorLocation()+Forward*50.+Right*43.;
        const double Sway=2.1*FMath::Sin(Time*.095f);
        const FVector Top=(FVector::UpVector*117.-Right*(1.+Sway)).GetSafeNormal();
        HeldItem->SetWorldLocationAndRotation(Foot,FRotationMatrix::MakeFromZX(Top,Right).Rotator());
    }else if(Bottle || Whistle){
        const FVector Mouth=Athlete->GetSocketTransform(TEXT("head")).TransformPosition(MouthLocal);
        if(Whistle){
            const FTransform Jaw=Athlete->GetSocketTransform(TEXT("head"));
            const FVector Aim=(Mouth-Jaw.GetLocation()).GetSafeNormal2D();
            const float Lip=FMath::SmoothStep(3.f,9.f,Time)*(1.f-FMath::SmoothStep(17.f,27.f,Time));
            const FVector SupportPalm=Athlete->GetSocketTransform(Left?TEXT("hand_r"):TEXT("hand_l")).TransformPosition(Palm[Left?1:0]);
            const FVector Tip=FMath::Lerp(SupportPalm+Right*4.-Forward*4.+FVector::UpVector*2.,Mouth,Lip);
            HeldItem->SetWorldLocationAndRotation(Tip,FRotationMatrix::MakeFromYZ(Aim.IsNearlyZero()?Forward:Aim,FVector::UpVector).Rotator());
        }else{
            const float Drink=FMath::SmoothStep(11.f,29.f,Time)*(1.f-FMath::SmoothStep(53.f,67.f,Time));
            const FVector Grip=PalmCenter-Right*2.7;
            const FVector Axis=(Mouth-Grip).GetSafeNormal();
            const FVector Up=FMath::Lerp(FVector::UpVector,Axis,Drink).GetSafeNormal();
            // Seat the nozzle over the lip only once the arm reaches the mouth.
            const double Seal=FMath::Clamp(1.-FMath::Abs((Mouth-Grip).Size()-13.3)/4.,0.,1.);
            const FVector Centre=FMath::Lerp(Grip,Mouth-Axis*13.3,Seal*Drink);
            HeldItem->SetWorldLocationAndRotation(Centre,FRotationMatrix::MakeFromZ(Up).Rotator());
        }
    }else if(OfficialRole==0 && (Yellow || Red)){
        // Grip the bottom edge of the 8.4 x 12.1 cm card. The wrist turns
        // during the lift; the raised face must stay toward the player.
        const double Raise=FMath::SmoothStep(129.,179.,PalmCenter.Z-GetActorLocation().Z);
        const auto Up=FMath::Lerp(Finger,FVector::UpVector,Raise).GetSafeNormal();
        const auto Grip=PalmCenter+Up*(5.4+3.5*Raise)+Forward*(1.4*Raise);
        HeldItem->SetWorldLocationAndRotation(Grip,FRotationMatrix::MakeFromZY(Up,Forward).Rotator());
    }else{
        HeldItem->SetWorldLocationAndRotation(PalmCenter+Finger*5.4,
            FRotationMatrix::MakeFromZY(Finger,Forward).Rotator());
    }
}

FVector AFootballPlayerActor::ThrowGrip(int Side) const
{
    return (GetActorRightVector()*(Side?1.:-1.)-GetActorForwardVector()*.23-FVector::UpVector*.19).GetSafeNormal()*12.065;
}

void AFootballPlayerActor::UpdateAerialBall()
{
    AirVisible=false;
    auto& Air=Performance.Air;
    if(!Air.Active || !Air.Winner || Performance.OnCue || !Performance.Clip || !Athlete)return;
    FVector Site;
    const FVector Normal(Air.Normal.X,Air.Normal.Y,Air.Normal.Z);
    [[maybe_unused]] double LeftGap=0.,RightGap=0.;
    if(Keeper){
        const FVector Left=Athlete->GetSocketTransform(TEXT("hand_l")).TransformPosition(Palm[0]);
        const FVector Right=Athlete->GetSocketTransform(TEXT("hand_r")).TransformPosition(Palm[1]);
        if(Air.Claim){
            const FVector Mid=(Left+Right-ThrowGrip(0)-ThrowGrip(1))*.5;
            // The palm markers sit behind the padding. Choose the near surface
            // of the glove as a last resort when a tall reach exceeds arm span.
            Site=Mid-Normal*11.;
            LeftGap=FVector::Dist(Mid,Left)-ThrowGrip(0).Size();
            RightGap=FVector::Dist(Mid,Right)-ThrowGrip(1).Size();
        }else{
            // Midpoint of the fists lies on a chord. Solve the sphere centre
            // on the normal to this chord, accounting for actual glove spacing.
            const FVector Half=(Right-Left)*.5;
            FVector Toward=FVector::VectorPlaneProject(Normal,Half.GetSafeNormal()).GetSafeNormal();
            if(Toward.IsNearlyZero())Toward=Normal;
            const FVector Meet=(Left+Right)*.5+Toward*FMath::Sqrt(FMath::Max(0.,121.-Half.SizeSquared()));
            Site=Meet-Normal*11.;
            LeftGap=FVector::Dist(Meet,Left)-11.;
            RightGap=FVector::Dist(Meet,Right)-11.;
        }
    }else Site=Athlete->GetSocketTransform(TEXT("head")).TransformPosition(Forehead);
    YSim::Vec3 Centre;
    AirVisible=Air.Display({float(Site.X*.01),float(Site.Y*.01),float(Site.Z*.01)},
        {float(LiveBall.X*.01),float(LiveBall.Y*.01),float(LiveBall.Z*.01)},Centre);
    if(AirVisible)AirBall=FVector(Centre.X,Centre.Y,Centre.Z)*100.;
#if WITH_EDITOR
    if(Performance.Observed && AirVisible && Air.Marker){
        UE_LOG(LogTemp,Display,TEXT("AirContact36 actor=%d clip=%s delay_ms=%.1f z_cm=%.1f offset_cm=%.2f gap_cm=%.3f L=%.2f R=%.2f"),
            Performance.Scorer,*Performance.MotionName.ToString(),Air.Age*1000.,AirBall.Z,
            FVector::Dist(AirBall,LiveBall),Keeper?FMath::Max(FMath::Abs(LeftGap),FMath::Abs(RightGap)):FVector::Dist(AirBall,Site)-11.,LeftGap,RightGap);
    }
#endif
}


void AFootballPlayerActor::UpdateThrow(bool Released,float Dt)
{
    ThrowHeld=false;
    ThrowAge+=Dt;
    if(Performance.Throwing){
        const auto L=Athlete->GetSocketTransform(TEXT("hand_l")).TransformPosition(Palm[0]);
        const auto R=Athlete->GetSocketTransform(TEXT("hand_r")).TransformPosition(Palm[1]);
        HandBall=(L+R-ThrowGrip(0)-ThrowGrip(1))*.5;
        if(Released){
            ThrowAge=0;
            ThrowOffset=HandBall-LiveBall;
#if WITH_EDITOR
            UE_LOG(LogTemp,Display,TEXT("Throw34 L=%.2f R=%.2f height=%.2f"),FVector::Dist(L,HandBall)-ThrowGrip(0).Size(),
                FVector::Dist(R,HandBall)-ThrowGrip(1).Size(),HandBall.Z);
#endif
        }else if(Performance.Frame<Performance.Clip->Marker() || Performance.Phase==YSim::EMatchPhase::SetPiece){
            ThrowHeld=true;ThrowAge=2;
        }
    }
    if(Performance.Owner!=-1 || Performance.Phase!=YSim::EMatchPhase::LivePlay)ThrowAge=2;
}
bool AFootballPlayerActor::PresentationBall(FVector& Position) const
{
    if(Keeper && Performance.Clip && (Performance.MotionName==TEXT("Underarm") ||
        Performance.MotionName==TEXT("KeeperThrow")))return false;
    if(AirVisible){Position=AirBall;return true;}
    const auto& Contact=Performance.Contest.Interaction.Event;
    if(Keeper && Contact.Stopped() && Contact.Part==PlayerContact::Role::Receiver &&
       Contact.Why==PlayerContact::Cause::KeeperChallenge && Performance.MotionName==TEXT("Basket")){
        FVector GloveL,GloveR;
        if(PresentationGloveCenters(GloveL,GloveR)){
            Position=(GloveL+GloveR)*.5;
            return true;
        }
    }
    if(Performance.Corner.Active){
        YSim::Vec3 Shown(float(LiveBall.X*.01),float(LiveBall.Y*.01),float(LiveBall.Z*.01));
        if(Performance.Corner.Present(Shown)){
            Position=FVector(Shown.X,Shown.Y,Shown.Z)*100.;
            return true;
        }
    }
    if(Keeper && Performance.Deflection){
        YSim::Vec3 V(float(LiveBall.X*.01),float(LiveBall.Y*.01),float(LiveBall.Z*.01));
        if(Performance.Stop.Show(V)){
            Position=FVector(V.X,V.Y,V.Z)*100.;
            return true;
        }
    }
    if(ThrowHeld){ Position=HandBall;return true; }
    if(ThrowAge>=.47f)return false;
    // A throw is represented as a pass in the current simulation. The handoff
    // rejoins the exact ball path at the end of the arc or on a new possession.
    const double U=FMath::Clamp(double(ThrowAge)/.47,0.,1.);
    Position=LiveBall+ThrowOffset*(1.-FMath::SmoothStep(0.,1.,U));
    Position.Z+=45.*FMath::Sin(UE_DOUBLE_PI*U)*(1.-U);
    return true;
}

TArray<FName> AFootballPlayerActor::PresentationLibrary() const
{
    TArray<FName> Names;
    FPlayerMotionBank::Get().List(Names);
    return Names;
}

TArray<FName> AFootballPlayerActor::PresentationRoles(FName Name) const
{
    const auto& Bank=FPlayerMotionBank::Get();
    TArray<FName> Roles;
    if(!Bank.Find(Name))return Roles;
    Roles.Add(Name);
    for(int Id=2;Id<=5;++Id){
        const FName Role(*FString::Printf(TEXT("%s_%d"),*Name.ToString(),Id));
        if(!Bank.Find(Role))break;
        Roles.Add(Role);
    }
    if(Name==TEXT("Take25_02") && Bank.Find(TEXT("Take25_02_Blocker")))Roles.Add(TEXT("Take25_02_Blocker"));
    return Roles;
}

float AFootballPlayerActor::PresentationDuration(FName Name) const
{
    const auto* C=FPlayerMotionBank::Get().Find(Name);
    return C?(C->Frames-1)/60.f:0.f;
}

FName AFootballPlayerActor::PresentationEventSite(FName Name,int32 Contact,bool Mirror) const
{
    const auto* C=FPlayerMotionBank::Get().Find(Name);
    if(!C || !C->Sites.IsValidIndex(Contact))return NAME_None;
    if(!Mirror)return C->Sites[Contact];
    FString Site=C->Sites[Contact].ToString();
    if(Site.EndsWith(TEXT("_l")))Site[Site.Len()-1]='r';
    else if(Site.EndsWith(TEXT("_r")))Site[Site.Len()-1]='l';
    return FName(*Site);
}

bool AFootballPlayerActor::PresentationGuide(FName Name,float Seconds,bool Mirror,FVector& RootOffset,
                                            FVector& BallOffset,bool& HasBall) const
{
    RootOffset=BallOffset=FVector::ZeroVector;
    HasBall=false;
    const auto& Bank=FPlayerMotionBank::Get();
    const auto* C=Bank.Find(Name);
    if(!C || !FMath::IsFinite(Seconds))return false;
    const auto Value=Bank.At(*C,Seconds*60.f,Mirror);
    RootOffset={Value.Root.Y,-Value.Root.X,Value.Root.Z};
    HasBall=C->HasBall;
    if(HasBall)BallOffset={Value.ReviewBall.Y,-Value.ReviewBall.X,Value.ReviewBall.Z};
    return true;
}

#if WITH_EDITOR
FVector AFootballPlayerActor::ReviewStrike(bool Left) const
{
    return Athlete->GetSocketTransform(Left?TEXT("foot_l"):TEXT("foot_r")).TransformPosition(StrikePoint(!Left,2));
}

FVector AFootballPlayerActor::ReviewGlove(int Side) const
{
    return Athlete->GetSocketTransform(Side==1?TEXT("hand_r"):TEXT("hand_l")).TransformPosition(Palm[Side]);
}
#endif

#include "PlayerContactReadback.inl"
