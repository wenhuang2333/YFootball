#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SimCore/SimMatchCore.h"
#include "PlayerPerformance.h"
#include "PlayerAppearance.h"
#include "FootballPlayerActor.generated.h"

class UStaticMeshComponent;
class UMaterialInstanceDynamic;

UCLASS()
class YFOOTBALL2027UNREAL_API AFootballPlayerActor : public AActor
{
	GENERATED_BODY()

public:
	AFootballPlayerActor();

	void ConfigureAppearance(int32 InTeam, bool bIsGK, float HeightM, float WeightKg,
		const FLinearColor& PrimaryKitColor, const FLinearColor& SecondaryKitColor);
	void SyncFromSim(const YSim::FSimPlayer& SimP, bool bIsHumanControlled, bool bHasBall, float Dt);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<USceneComponent> RootScene;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<USceneComponent> BodyPivot;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> TorsoHeadComp;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<USceneComponent> LeftLegPivot;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> LeftLegComp;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<USceneComponent> RightLegPivot;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> RightLegComp;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<USceneComponent> LeftArmPivot;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> LeftArmComp;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<USceneComponent> RightArmPivot;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> RightArmComp;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> SelectionRingComp;

    void ObserveMatch(const YSim::FSimMatchWorld& World,int32 Player,float Dt,const FVector& PreviousDisplay=FVector::ZeroVector)
    { Performance.Observe(World,Player,Dt,PreviousDisplay); }
    bool AerialImpact() const { return AirVisible && Performance.Air.Marker; }
    UFUNCTION(BlueprintCallable, Category="Match|Presentation")
    bool SetPerformanceProfile(FName ProfileId);
    UFUNCTION(BlueprintCallable, Category="Match|Presentation")
    bool SetPresentationNumber(int32 Number);
    UFUNCTION(BlueprintCallable, Category="Match|Presentation")
    bool PlayPresentation(FName Name, bool Mirror=false,float Rate=1.f,float StartSeconds=0.f);
    UFUNCTION(BlueprintCallable, Category="Match|Presentation")
    void StopPresentation() { Performance.Cue=NAME_None; }
    // For replays and dedicated performers. This only modifies the skeletal component.
    UFUNCTION(BlueprintCallable, Category="Match|Presentation")
    bool SamplePresentation(FName Name, float Seconds, bool Mirror=false, bool ApplyRoot=false);
    UFUNCTION(BlueprintPure, Category="Match|Presentation")
    FName CurrentPresentation() const { return Performance.MotionName.IsNone()?ActiveMotion:Performance.MotionName; }
    UFUNCTION(BlueprintPure, Category="Match|Presentation")
    float PresentationEventSeconds(FName Name,int32 Contact=0) const;
    UFUNCTION(BlueprintCallable, Category="Match|Presentation")
    TArray<FName> PresentationLibrary() const;
    // Roles share the first performer's origin and timeline during a replay.
    UFUNCTION(BlueprintPure, Category="Match|Presentation")
    TArray<FName> PresentationRoles(FName Name) const;
    UFUNCTION(BlueprintPure, Category="Match|Presentation")
    float PresentationDuration(FName Name) const;
    UFUNCTION(BlueprintPure, Category="Match|Presentation")
    FName PresentationEventSite(FName Name,int32 Contact=0,bool Mirror=false) const;
    // Relative to an unscaled director origin (+X forward, +Y right), in cm.
    UFUNCTION(BlueprintPure, Category="Match|Presentation")
    bool PresentationGuide(FName Name,float Seconds,bool Mirror,FVector& RootOffset,FVector& BallOffset,bool& HasBall) const;
    UFUNCTION(BlueprintPure, Category="Match|Presentation")
    FVector PresentationPoint(FName Bone) const;
    FVector PresentationTrapSite(FName Technique,bool Left) const;
    FVector LiveBall=FVector::ZeroVector;
    // Only the visual ball actor reads this override while a throw is in the hands.
    bool PresentationBall(FVector& Position) const;
    bool BootEnds(int Side,FVector& Heel,FVector& Toe) const;
#if WITH_EDITOR
    FVector ReviewStrike(bool Left) const;
    FVector ReviewGlove(int Side) const;
    bool ReceivingImpact() const {return Performance.Trapping && Performance.Receipt.Marker;}
    bool KeeperImpact()const{return Keeper && Performance.Stop.Marker;}
    bool CornerImpact()const{return Performance.Corner.Marker;}
    bool Supporting(int Side)const{return Side>=0 && Side<2 && Locked[Side] && Replant[Side]<=0;}
#endif
private:
    UPROPERTY() TObjectPtr<class USkeletalMeshComponent> Athlete;
    UPROPERTY() TArray<TObjectPtr<class USkeletalMesh>> Variants;
    UPROPERTY() TMap<FName,TObjectPtr<class UAnimSequence>> Motions;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Uniform;
    FPlayerPresentation Performance;
    FMatchFace Face;
    bool CastReady=false;
    int32 NumberOverride=-1;
    float CurrentDampness=-1.f;
    void UpdateSurface(float Value);
    UPROPERTY() TObjectPtr<class USkeletalMeshComponent> Groom;
    UPROPERTY() TMap<FName,TObjectPtr<class USkeletalMesh>> HairCache;
    UPROPERTY() TMap<FName,TObjectPtr<UMaterialInstanceDynamic>> LookMaterials;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> HeldItem;
    FName PropName;
    void ApplyIdentity(int Id,int Index,bool Changed);
    void ShowProp(FName Key,float Time);
    FVector StrikePoint(int Side, int Type) const;
    FVector OutsideLocal[2],KickToeLocal[2],Forehead,MouthLocal;
    FTransform FootBind[2];
    FVector ContactNormal(int Side,const FTransform& Transform) const;
    FVector ThrowGrip(int Side) const;
    FVector ThrowOffset=FVector::ZeroVector,HandBall=FVector::ZeroVector;
    float ThrowAge=2;
    FVector AirBall=FVector::ZeroVector;
    bool AirVisible=false;
    void UpdateAerialBall();
    bool ThrowHeld=false;
    void UpdateThrow(bool Released,float Dt);
    FVector HeelLocal[2],ToeLocal[2],InsideLocal[2],DriveLocal[2];
    FVector TrapThigh[2],TrapChest=FVector::ZeroVector;
    struct FSupportStep {
        FName Name;
        FVector Start=FVector::ZeroVector,End=FVector::ZeroVector;
        int32 Ticks=0;
        bool Armed=false,Left=false;
    } FootPlant;
    FVector Correction=FVector::ZeroVector;
    bool Keeper=false,HasStep=false;
    FVector LastRoot{},LastVelocity{},FilteredAccel{};
    int LastSection=-1;
    TArray<FTransform> LastPose,BlendFrom;
    float Severity=0, RecoveryRate=1, Support=0, ContactAge=1, RecoveryLoad=0, ContactSign=0;
    uint32 SeenContact=0;
    float Brake=0, BrakeHold=0, Cut=0;
    float Transition=0,Duration=.14f;
    FVector Palm[2],Sole[2],Anchor[2];
    float Replant[2]{};
    FVector ReleasePoint[2]{};
    // Foot opposite the touch, locked to a pitch-space pivot through the skill.
    FVector SkillBase=FVector::ZeroVector;
    int32 SkillBaseFoot=-1, SkillBaseId=-1, SkillBaseFrame=-1;
    bool Locked[2]={false,false};
    void SolvePose(TArray<FTransform>& Bones,const YSim::FSimPlayer& P,bool Switch,bool Hit,bool Strike,bool Carry,float Dt,float Alpha);
    FName ActiveMotion;
    int Detail=-1;
    uint32 LastStrike=0,AccuracyLogged=0;
    float Cycle=0,Recovery=0,LastTap=0,TapInterval=.18f;
    YSim::EActionAnim Previous=YSim::EActionAnim::Idle;
    void PrepareRig(bool GK,FLinearColor Tint,FVector Size);
    void PoseRig(const YSim::FSimPlayer& P,bool Carry,float Dt);
	bool bUsingArticulatedParts = false;
	float SkillSpinAngle = 0.f;
	void ApplyTeamTint(UStaticMeshComponent* Comp, const FLinearColor& KitCol);
};
