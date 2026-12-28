#include "VenueTour.h"
#include "Match3D/FootballMatchManager.h"
#include "Match3D/SupporterSection.h"
#include "Animation/AnimSequence.h"
#include "Animation/MorphTarget.h"
#include "Camera/PlayerCameraManager.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Engine/LevelStreamingDynamic.h"
#include "Engine/SkeletalMesh.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "UnrealClient.h"

TConstArrayView<FTourPlace> FVenueTour::Places()
{
    static const FTourPlace All[] = {
        {TEXT("old_trafford"), TEXT("老特拉福德"), TEXT(""), -1, {}, 75},
        {TEXT("carrington"), TEXT("卡灵顿训练基地"), TEXT(""), 0, {42,-32}, 165, {-6,-20,-153}},
        {TEXT("bernabeu"), TEXT("伯纳乌"), TEXT("/Game/Bernabeu/L_Bernabeu"), -1, {}, 75},
        {TEXT("valdebebas"), TEXT("巴尔德贝巴斯"), TEXT("/Game/Bernabeu/L_Valdebebas"), 2, {128,0}, 480, {46,50,-160}},
        {TEXT("camp_nou"), TEXT("诺坎普"), TEXT("/Game/CampNou/Streaming/L_CampNou"), -1, {}, 75},
        {TEXT("la_masia"), TEXT("拉玛西亚"), TEXT("/Game/CampNou/Streaming/L_LaMasia"), 4, {263,-31}, 425, {107,-114,17}},
        {TEXT("munich"), TEXT("慕尼黑安联球场"), TEXT("/Game/MunichArena/L_MunichArena"), -1, {}, 75},
        {TEXT("saebener"), TEXT("塞贝纳大街训练中心"), TEXT("/Game/MunichArena/L_SaebenerStrasse"), 6, {}, 205, {0,98,-90}},
        {TEXT("bayern"), TEXT("拜仁青训园区"), TEXT("/Game/MunichArena/L_FCBayernCampus"), 6, {}, 300, {78,-108,53}},
        {TEXT("wembley"), TEXT("温布利"), TEXT("/Game/WembleyPark/Maps/L_Wembley_Geometry"), -1, {}, 75},
        {TEXT("st_georges"), TEXT("圣乔治公园"), TEXT("/Game/WembleyPark/Maps/L_StGeorgesPark_Geometry"), 9, {}, 515, {-420,-112,42}},
        {TEXT("san_siro"), TEXT("圣西罗"), TEXT("/Game/SanSiro/L_SanSiro"), -1, {}, 75},
        {TEXT("appiano"), TEXT("阿皮亚诺训练中心"), TEXT("/Game/SanSiro/L_Appiano"), 11, {}, 185, {-68,24,-118}},
        {TEXT("interello"), TEXT("因特雷洛青训基地"), TEXT("/Game/SanSiro/L_Interello"), 11, {}, 235, {74,48,49}},
        {TEXT("maracana"), TEXT("马拉卡纳"), TEXT("/Game/Rio2027/Maracana/Streaming/L_MaracanaRio"), -1, {}, 75},
        {TEXT("ninho"), TEXT("弗拉门戈训练基地"), TEXT("/Game/Rio2027/Ninho/Streaming/L_NinhoRio"), 14, {}, 500, {196,59,180}}
    };
    return MakeArrayView(All);
}

bool AFootballMatchManager::EnterTour(bool Academy)
{
    if(CurrentMode!=EAppViewMode::HubStadiumVista && CurrentMode!=EAppViewMode::YouthAcademy3D) return false;
    EnsureSceneActorsSpawned();
    auto Visit=MakeShared<FVenueTour>();
    if(!MainCameraActor || !Visit->Start(*this,SelectGround(false),Academy)) return false;
    Tour=Visit;
    CurrentMode=EAppViewMode::VenueTour;
    return true;
}

void AFootballMatchManager::ExitTour()
{
    if(!Tour) return;
    const bool Academy=Tour->ReturnToAcademy;
    Tour->Stop();
    Tour.Reset();
    if(Academy) EnterAcademy3DMode();
    else EnterHubMode();
    UpdateVenue();
    UpdateCamera(0.f);
}

bool FVenueTour::Start(AFootballMatchManager& Manager,const FString& Home,bool Academy)
{
    ReturnToAcademy=Manager.GetViewMode()==EAppViewMode::YouthAcademy3D;
    auto* Mesh=LoadObject<USkeletalMesh>(nullptr,TEXT("/Game/VenueTour/V002/Manager.Manager"));
    if(!Mesh) return false;
    const TCHAR* Names[]={TEXT("Idle"),TEXT("Walk"),TEXT("Run")};
    for(int K=0;K<3;++K)
    {
        Clips[K].Reset(LoadObject<UAnimSequence>(nullptr,*FString::Printf(TEXT("/Game/VenueTour/V001/%s.%s"),Names[K],Names[K])));
        if(!Clips[K] || Clips[K]->GetSkeleton()!=Mesh->GetSkeleton()) return false;
    }
    Body=NewObject<UPoseableMeshComponent>(&Manager);
    Body->SetSkinnedAssetAndUpdate(Mesh);
    Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Body->SetCanEverAffectNavigation(false);
    Body->SetVisibility(false);
    Body->bPerBoneMotionBlur=true; // keep skeletal velocities for temporal AA
    Body->RegisterComponent();
    const auto& Targets=Mesh->GetMorphTargets();
    Body->MorphTargetWeights.Init(0.f,Targets.Num());
    for(int I=0;I<Targets.Num();++I)
    {
        const FString Name=Targets[I]->GetName();
        const int32 Channel=Name.Contains(TEXT("TourBlink"))?1:
            Name.Contains(TEXT("TourGaze_Yaw"))?2:Name.Contains(TEXT("TourGaze_PitchNeg"))?3:0;
        FaceChannels.Add(Channel);
        UE_LOG(LogTemp,Display,TEXT("TOUR expression %s channel=%d"),*Name,Channel);
    }
    TourCamera=Manager.MainCameraActor->GetCameraComponent();
    auto& Settings=TourCamera->PostProcessSettings;
    OverrideBlur=Settings.bOverride_MotionBlurAmount;
    SavedBlur=Settings.MotionBlurAmount;
    SavedFov=TourCamera->FieldOfView;
    Settings.bOverride_MotionBlurAmount=true;
    Settings.MotionBlurAmount=0.f;
    for(int I=0;I<Places().Num();++I)
        if(Home==Places()[I].Key) Index=I;
    const int32 Requested=Index+(Academy?1:0);
    Choose(Available(Requested)?Requested:0);
    return true;
}

void FVenueTour::Stop()
{
    for(auto& Item:Hidden) if(Item.IsValid()) Item->SetActorHiddenInGame(false);
    Hidden.Reset();
    if(TourCamera.IsValid())
    {
        auto& Settings=TourCamera->PostProcessSettings;
        Settings.bOverride_MotionBlurAmount=OverrideBlur;
        Settings.MotionBlurAmount=SavedBlur;
        TourCamera->SetFieldOfView(SavedFov);
        TourCamera.Reset();
    }
    if(Body.IsValid()) Body->DestroyComponent();
    Stations.Clear();
}

void FVenueTour::Choose(int32 Destination)
{
    if(!Places().IsValidIndex(Destination) || !Body.IsValid()) return;
    Index=Destination;
    Body->SetVisibility(false);
    Stations.Clear();
    Menu=Ready=Failed=Running=false;
    Input=FVector2D::ZeroVector;
    Hint.Reset();
    Centre=FVector(Place().Centre*100.,0.)+(Place().Campus()?AFootballMatchManager::AcademyWorldOffset:FVector::ZeroVector);
#if WITH_EDITOR
    Frames=WaitFrames=0;
#endif
}

void FVenueTour::PairedGround()
{
    const int32 Other=Place().Campus()?Place().Stadium:Index+1;
    if(Available(Other)) Choose(Other);
    else Menu=true;
}

bool FVenueTour::Prepare(AFootballMatchManager& Manager)
{
    if(*Place().Map && !Manager.VenueLevel) return false;
    // Decorative crowds use separate actors. Keep ticket counts and component visibility intact.
    for(TActorIterator<ASupporterSection> It(Manager.GetWorld());It;++It)
    {
        if(It->IsHidden()) continue;
        Hidden.Add(*It);
        It->SetActorHiddenInGame(true);
    }
#if WITH_EDITOR
    if((FParse::Param(FCommandLine::Get(),TEXT("TourBake")) || FParse::Param(FCommandLine::Get(),TEXT("TourSurvey"))) &&
        FParse::Param(FCommandLine::Get(),TEXT("VenueTourReview")))
        if(!Floor.Survey(Manager.GetWorld(),Place(),Centre,Manager.VenueLevel?Manager.VenueLevel->GetLoadedLevel():nullptr)) return false;
#endif
    if(!Floor.Load(Place(),Centre)) return false;
#if WITH_EDITOR
    if(FParse::Param(FCommandLine::Get(),TEXT("TourBake")) && FParse::Param(FCommandLine::Get(),TEXT("VenueTourReview")))
    {
        Reset();
        return Ready;
    }
#endif
    Stations.Arrange(Manager,Floor,Centre,Place());
#if WITH_EDITOR
    if(FParse::Param(FCommandLine::Get(),TEXT("VenueTourReview")) && !Stations.Audit(Floor,Place().Key))
        UE_LOG(LogTemp,Error,TEXT("TRAINING audit failed %s"),Place().Key);
#endif
    Reset();
    if(!Ready) return false;
    UE_LOG(LogTemp,Display,TEXT("TOUR centre %s pos=%s"),Place().Key,*Centre.ToString());
    UE_LOG(LogTemp,Display,TEXT("TOUR ready %s spawn=%s bones=%d"),Place().Key,*Point.ToString(),Body->BoneSpaceTransforms.Num());
    return true;
}

void FVenueTour::Reset()
{
    if(Floor.Heights.IsEmpty() || Failed || !Body.IsValid()) return;
    Point=Centre+FVector(-1550,-1780,0);
    if(!Floor.Height(Point,Point.Z,2) || Stations.Blocks(Point,40.,false))
    {
        Point=Centre;
        if(!Floor.Height(Point,Point.Z,2) || Stations.Blocks(Point,40.,false)) return;
    }
    Menu=false;
    Ready=Cut=true;
    Input=FVector2D::ZeroVector;
    Body->SetVisibility(true);
    Speed=Phase=Breath=Gait=Stride=0.f;
    Running=false;
    NoticeTime=0.f; Hint.Reset();
    Facing=Yaw=34.f;
    Pitch=-10.f;
    Zoom=Arm=388.f;
}

void FVenueTour::VisitStation(int32 Station)
{
    if(!Ready || !FTrainingStations::Names().IsValidIndex(Station)) return;
    float Angle;
    FVector Dest;
    if(!Stations.Approach(Station,Dest,Angle) || !Floor.Height(Dest,Dest.Z,2) || Stations.Blocks(Dest,40.,false))
    {
        Hint=TEXT("此处暂时没有可用的训练区");
        NoticeTime=2.f;
        Menu=false;
        return;
    }
    Arrive(Dest,Angle,FTrainingStations::Names()[Station]);
}

void FVenueTour::VisitWalkway()
{
    if(!Ready) return;
    const FVector Route=Place().Walkway;
    const FVector Target=Centre+FVector((Route.X-Place().Centre.X)*100.,(Route.Y-Place().Centre.Y)*100.,0.);
    // Prefer the designed approach, then search nearby for body and camera clearance.
    // Never put the manager into an isolated patch among the modelled walls.
    auto Land=[&](FVector P,float Heading)
    {
        if(!Floor.Height(P,P.Z,3) || Stations.Blocks(P,48.,false)) return false;
        const auto Axis=FRotator(0,Heading,0).Vector();
        for(int J=-8;J<=8;++J)
        {
            double H;
            const FVector Q=P+Axis*(J*50.);
            if(!Floor.Height(Q,H,1) || FMath::Abs(H-P.Z)>19. || Stations.Blocks(Q,35.,false)) return false;
        }
        Arrive(P,Heading,Place().Campus()?TEXT("园区步道"):TEXT("场边"));
        return true;
    };
    for(int Rad=0;Rad<=24;++Rad)
        for(int X=-Rad;X<=Rad;++X) for(int Y=-Rad;Y<=Rad;++Y)
        {
            if(FMath::Max(FMath::Abs(X),FMath::Abs(Y))!=Rad) continue;
            const FVector Spot=Target+FVector(X*75.,Y*75.,0.);
            if(Land(Spot,float(Route.Z)) || Land(Spot,float(Route.Z+25.)) || Land(Spot,float(Route.Z-25.))) return;
        }
    Menu=false;
    Hint=TEXT("步道暂时无法通行");
    NoticeTime=2.f;
}

void FVenueTour::Arrive(const FVector& P,float Heading,const TCHAR* Label)
{
    Point=P;
#if WITH_EDITOR
    if(FParse::Param(FCommandLine::Get(),TEXT("VenueTourReview")))
        UE_LOG(LogTemp,Display,TEXT("TOUR arrive %s name=%s pos=%s"),Place().Key,Label,*P.ToString());
#endif
    Cut=true;
    Menu=Running=false;
    Input=FVector2D::ZeroVector;
    Facing=Yaw=Heading;
    Pitch=-10.f;
    Zoom=Arm=368.f;
    Speed=Gait=Stride=Phase=0;
    Hint=Label;
    NoticeTime=1.5f;
}

void FVenueTour::Control(APlayerController& PC,float Dt)
{
    auto Just=[&](const FKey& Key){ return PC.WasInputKeyJustPressed(Key); };
    auto Held=[&](const FKey& Key){ return PC.IsInputKeyDown(Key)?1.f:0.f; };
    if(Just(EKeys::M)) Menu=!Menu;
    Input=FVector2D::ZeroVector;
    if(Just(EKeys::G)) { VisitWalkway(); return; }
    const int32 Station=FTrainingStations::Shortcut(PC);
    if(Station!=INDEX_NONE) { VisitStation(Station); return; }
    if(Menu) return;
    if(Just(EKeys::F)) { PairedGround(); return; }
    if(!Ready) return;
    if(Just(EKeys::R)) { Reset(); return; }
    if(Just(EKeys::LeftControl) || Just(EKeys::RightControl)) Running=!Running;
    Input=FVector2D(Held(EKeys::W)-Held(EKeys::S),Held(EKeys::D)-Held(EKeys::A)).GetSafeNormal();
    float DX=0,DY=0;
    if(Held(EKeys::RightMouseButton)) PC.GetInputMouseDelta(DX,DY);
    Yaw=FRotator::NormalizeAxis(Yaw+DX*.36f+(Held(EKeys::Right)-Held(EKeys::Left))*105.f*Dt);
    Pitch=FMath::Clamp(Pitch+DY*.31f+(Held(EKeys::Up)-Held(EKeys::Down))*60.f*Dt,-48.f,14.f);
    Zoom=FMath::Clamp(Zoom+36.f*(int(Just(EKeys::MouseScrollDown))-int(Just(EKeys::MouseScrollUp))),134.f,650.f);
}

void FVenueTour::Move(float Dt)
{
    const bool Moving=!Input.IsNearlyZero() && !Menu;
    if(Menu) Speed=0.f;
    const FVector Direction=Moving?FRotator(0,Yaw,0).RotateVector(FVector(Input,0)):FVector::ZeroVector;
    if(Moving) Facing=FMath::FixedTurn(Facing,float(Direction.Rotation().Yaw),Dt*620.f);
    Speed=FMath::FInterpConstantTo(Speed,Moving?(Running?378.f:142.f):0.f,Dt,Moving?960.f:1550.f);
    const FVector Start=Point;
    // Subdivide hitches, slide along fences and reject jumps between unrelated levels.
    const int Steps=FMath::Max(1,FMath::CeilToInt(Speed*Dt/8.f));
    const FVector Delta=FRotator(0,Facing,0).Vector()*(Speed*Dt/Steps);
    for(int N=0;N<Steps && Speed>0;++N)
    {
        auto Try=[&](FVector D)
        {
            if(D.SizeSquared()<1.e-8) return false;
            FVector Next=Point+D;
            const FVector Local=Next-Centre;
            if(!Place().Campus() && FMath::Abs(Local.X)>5200 && FMath::Abs(Local.X)<5600 && FMath::Abs(Local.Y)<415) return false;
            if(Stations.Blocks(Next,34.,false) || !Floor.Height(Next,Next.Z) || FMath::Abs(Next.Z-Point.Z)>19) return false;
            Point=Next;
            return true;
        };
        if(!Try(Delta) && !Try({Delta.X,0,0}) && !Try({0,Delta.Y,0})) break;
    }
    const float Distance=FVector::Dist2D(Start,Point);
    const float Actual=Distance/FMath::Max(.0001f,Dt);
    NoticeTime-=Dt;
    if(NoticeTime<=0) Hint=Moving && Speed>50 && Actual<12?TEXT("前方无法通行，试试沿边绕行"):TEXT("");
    Gait=FMath::FInterpConstantTo(Gait,FMath::Clamp(Actual/142.f,0.f,1.f),Dt,8.f);
    Stride=FMath::FInterpConstantTo(Stride,FMath::Clamp((Actual-142.f)/236.f,0.f,1.f),Dt,6.f);
    Phase=FMath::Frac(Phase+Distance/FMath::Lerp(142.f,252.f,Stride));
    Breath=FMath::Frac(Breath+Dt*.5f);
}

void FVenueTour::Expression(float Dt)
{
    // Sample the independent 240-frame eye cycle in the manager source at 60 Hz.
    // No link to foot phase: stopping or walking does not restart a blink.
    ExpressionTime=FMath::Fmod(ExpressionTime+Dt,4.f);
    const float Frame=1.f+ExpressionTime*60.f;
    auto Weight=[Frame](float Start,float Peak,float End,float Height)
    {
        if(Frame<=Start || Frame>=End) return 0.f;
        const float T=Frame<Peak?(Frame-Start)/(Peak-Start):(End-Frame)/(End-Peak);
        return Height*T*T*(3.f-2.f*T);
    };
    const float Values[]={0.f,Weight(73,77.6f,85,.98f)+Weight(216,220,227,.97f),
        Weight(36,51,77,.084f),Weight(66,72,86,.042f)};
    const auto& Morphs=Body->GetSkinnedAsset()->GetMorphTargets();
    if(Morphs.Num()!=FaceChannels.Num() || Morphs.Num()!=Body->MorphTargetWeights.Num()) return;
    Body->ActiveMorphTargets.Reset();
    for(int32 I=0;I<Morphs.Num();++I)
    {
        float& Value=Body->MorphTargetWeights[I];
        Value=Values[FaceChannels[I]];
        if(Value>.0001f) Body->ActiveMorphTargets.Add(Morphs[I].Get(),I);
    }
}

void FVenueTour::Pose(float Dt)
{
    auto& Local=Body->BoneSpaceTransforms;
    const auto& Rest=Body->GetSkinnedAsset()->GetRefSkeleton().GetRefBonePose();
    if(Local.Num()!=Rest.Num()) return;
    const int Pelvis=Body->GetBoneIndex(TEXT("pelvis"));
    double TranslationScale=1.;
    for(int I=0;I<Local.Num();++I)
    {
        auto Sample=[&](int K,float T)
        {
            FTransform V=Rest[I];
            Clips[K]->GetBoneTransform(V,FSkeletonPoseBoneIndex(I),FAnimExtractContext(double(T)*Clips[K]->GetPlayLength()),false);
            return V;
        };
        FTransform V=Gait<1.f?Sample(0,Breath):Rest[I];
        if(Gait>0.f)
        {
            FTransform Step=Stride<1.f?Sample(1,Phase):Sample(2,Phase);
            if(Stride>0.f && Stride<1.f) Step.BlendWith(Sample(2,Phase),Stride);
            V.BlendWith(Step,Gait);
        }
        // FBX stores the metre-to-centimetre conversion on the bind root, while
        // the in-place animation tracks carry unit scale. These clips have no scale keys.
        V.SetScale3D(Rest[I].GetScale3D());
        // Some importers fold that conversion into local translations instead.
        // Choose the unit once at the pelvis, upstream of every animated limb.
        if(I==Pelvis)
        {
            const double Ratio=Rest[I].GetLocation().Size()/FMath::Max(.0001,V.GetLocation().Size());
            TranslationScale=Ratio>50.?100.:Ratio<.02?.01:1.;
        }
        V.SetTranslation(V.GetTranslation()*TranslationScale);
        Local[I]=V;
    }
    FVector Location=Point;
    Location.Z=FMath::FInterpTo(Body->GetComponentLocation().Z,Point.Z,Dt,26.f);
    if(Cut || FMath::Abs(Location.Z-Point.Z)>18.) Location.Z=Point.Z;
    Body->SetWorldLocationAndRotation(Location,FRotator(0,Facing-90,0));
    Expression(Dt);
    // Publish exactly this step to the renderer. The arm follows the same step and
    // temporal AA gets a valid previous pose, except after a teleport.
    Body->RefreshBoneTransforms(nullptr);
    if(Cut) Body->ClearMotionVector();
}

void FVenueTour::Camera(AFootballMatchManager& Manager,float Dt)
{
    const FRotator Look(Pitch,Yaw,0);
    const float Portrait=1.f-FMath::Clamp((Zoom-134.f)/132.f,0.f,1.f);
    const FVector Pivot=Body->GetComponentLocation()+FVector(0,0,116.f+36.f*Portrait);
    // Offset over the right shoulder to leave the working face of the drill visible.
    const FVector Right=FRotator(0,Yaw,0).RotateVector(FVector::RightVector);
    FVector Target=Pivot;
    for(float S=8.f;S<=48.f-32.f*Portrait;S+=8.f)
    {
        const FVector Slide=Pivot+Right*S;
        double H;
        if(Stations.Blocks(Slide,16.,true) || !Floor.Height(Slide,H,0)) break;
        Target=Slide;
    }
    const FVector Back=-Look.Vector();
    float Length=Zoom;
    for(float S=24;S<Zoom;S+=12)
    {
        double Z;
        if(Stations.Blocks(Target+Back*S,16.,true) || !Floor.Height(Target+Back*S,Z,0)) { Length=FMath::Max(58.f,S-18.f); break; }
    }
    Arm=FMath::Min(Length,FMath::FInterpTo(Arm,Length,Dt,9.f));
    FVector Eye=Target+Back*Arm;
    Eye.Z=FMath::Max(Eye.Z,Point.Z+45);
    auto* CameraActor=Manager.MainCameraActor.Get();
    CameraActor->GetCameraComponent()->SetFieldOfView(73.f);
    CameraActor->SetActorLocationAndRotation(Eye,(Target-Eye).Rotation());
    if(Cut)
    {
        auto* PC=Manager.GetWorld()->GetFirstPlayerController();
        if(PC && PC->PlayerCameraManager) PC->PlayerCameraManager->SetGameCameraCutThisFrame();
        Cut=false;
    }
    Body->SetVisibility(Arm>73.f);
}

void FVenueTour::Tick(AFootballMatchManager& Manager,float Dt,bool Visible)
{
    if(Visible && !Ready && !Failed) Failed=!Prepare(Manager);
#if WITH_EDITOR
    if(FParse::Param(FCommandLine::Get(),TEXT("VenueTourReview"))) Review(Manager,Dt);
#endif
    if(!Ready || !Visible || !Body.IsValid()) return;
    Dt=FMath::Clamp(Dt,0.f,.1f);
    Move(Dt);
    Pose(Dt);
    Camera(Manager,Dt);
}

#if WITH_EDITOR
#include "InputKeyEventArgs.h"
#include "Engine/GameViewportClient.h"
#include "Data/YFootballGameInstance.h"
void FVenueTour::Review(AFootballMatchManager& Manager,float Dt)
{
    auto* PC=Manager.GetWorld()->GetFirstPlayerController();
    auto* GI=CastChecked<UYFootballGameInstance>(Manager.GetGameInstance());
    const TCHAR* Args=FCommandLine::Get();
    FString Report;
    if(!FParse::Value(Args,TEXT("TourReport="),Report)) return;
    const bool Bake=FParse::Param(Args,TEXT("TourBake"));
    const bool Portrait=!Bake && Index==0 && FParse::Param(Args,TEXT("TourPortrait"));
    int32 Last=Places().Num()-1;
    FParse::Value(Args,TEXT("TourEnd="),Last);
    Last=FMath::Min(Places().Num()-1,Last);
    // Batch production of the floor grids runs without input or picture capture.
    if(Bake)
    {
        if(!Ready && !Failed && ++WaitFrames<1800) return;
        if(!Ready) UE_LOG(LogTemp,Error,TEXT("TOUR FAILED %s survey"),Place().Key);
        if(Index<Last) Choose(Index+1);
        else
        {
            UE_LOG(LogTemp,Display,TEXT("TOUR COMPLETE floor generation"));
            FPlatformMisc::RequestExit(false);
        }
        return;
    }
    auto Key=[&](FKey K,bool Pressed)
    {
        FInputKeyEventArgs Event(PC->GetWorld()->GetGameViewport()->Viewport,FInputDeviceId::CreateFromInternalId(0),
            K,Pressed?IE_Pressed:IE_Released,Pressed?1.f:0.f,false,FPlatformTime::Cycles64());
        PC->InputKey(Event);
    };
    if(PendingPair!=INDEX_NONE)
    {
        if(Index!=PendingPair)
        {
            if(++Frames>452)
            {
                UE_LOG(LogTemp,Error,TEXT("TOUR pair failed %s"),Place().Key);
                FPlatformMisc::RequestExit(false);
            }
            return;
        }
        Key(EKeys::F,false);
        PendingPair=INDEX_NONE;
        UE_LOG(LogTemp,Display,TEXT("TOUR pair reached %s"),Place().Key);
    }
    auto Shot=[&](const FString& Label)
    {
        const auto Head=Body->GetBoneLocationByName(TEXT("head"),EBoneSpaces::WorldSpace);
        const auto& Bones=Body->BoneSpaceTransforms;
        UE_LOG(LogTemp,Display,TEXT("TOUR rig %s scale=%.2f pelvis=%.4f head_cm=%.2f"),Place().Key,
            Bones[0].GetScale3D().Z,Bones[1].GetLocation().Z,Head.Z-Point.Z);
        FScreenshotRequest::RequestScreenshot(Report/(FString(Place().Key)+TEXT("_")+Label+TEXT(".png")),true,false);
        UE_LOG(LogTemp,Display,TEXT("TOUR shot %s %s pos=%s speed=%.1f run=%d phase=%.2f head=%s foot=%s"),Place().Key,*Label,
            *Point.ToString(),Speed,Running,Phase,*Body->GetBoneLocationByName(TEXT("head"),EBoneSpaces::WorldSpace).ToString(),
            *Body->GetBoneLocationByName(TEXT("foot_l"),EBoneSpaces::WorldSpace).ToString());
    };
    if(!Ready && !Failed && ++WaitFrames<1800) return;
    if(Frames>460){UE_LOG(LogTemp,Error,TEXT("TOUR exit timeout")); FPlatformMisc::RequestExit(false); return;}
    const int N=++Frames;
    if(N==1) Samples.Reset();
    else Samples.Add(1000.f*Dt);
    if(!Ready)
    {
        UE_LOG(LogTemp,Error,TEXT("TOUR FAILED %s visible=%d"),Place().Key,Failed);
    }
    else
    {
        if(N==1)
        {
            StartTime=FPlatformTime::Seconds();
            check(!Manager.EnterTour(false));
            for(TActorIterator<ASupporterSection> It(Manager.GetWorld());It;++It) check(It->IsHidden());
        }
        if(N==26) Shot(TEXT("idle"));
        {
            if(N==30) Key(EKeys::W,true);
            if(N==54) Shot(TEXT("walk"));
            if(N==58) Key(EKeys::LeftControl,true);
            if(N==62) Key(EKeys::LeftControl,false);
            if(N==85) Shot(TEXT("run"));
            if(N==90) Key(EKeys::RightControl,true);
            if(N==92) Key(EKeys::RightControl,false);
            if(N==100) Key(EKeys::W,false);
            if(N==110) { Yaw=Facing+158.f; Zoom=251.f; Pitch=-5.f; Cut=true; }
            if(N==135) Shot(TEXT("front"));
            if(N==139) Key(EKeys::M,true);
            if(N==141) Key(EKeys::M,false);
            if(N==146 && (Index==0 || Index==7)) Shot(TEXT("menu"));
            if(N==150) Key(EKeys::Escape,true);
            if(N==152) Key(EKeys::Escape,false);
            if(N==155) Key(EKeys::R,true);
            if(N==157) Key(EKeys::R,false);
            if(N==160) UE_LOG(LogTemp,Display,TEXT("TOUR reset %s pos=%s menu=%d gait=%.2f"),Place().Key,*Point.ToString(),Menu,Gait);
        }
        const bool Details=FParse::Param(Args,TEXT("TourDetails"));
        if(Details && N>=166)
        {
            const int K=(N-166)/30;
            const int Frame=(N-166)%30;
            if(K<FTrainingStations::NumStations)
            {
                const FKey* Digits[]={&EKeys::One,&EKeys::Two,&EKeys::Three,&EKeys::Four,&EKeys::Five,&EKeys::Six};
                if(Frame==0 || Frame==2) Key(*Digits[K],Frame==0);
                if(Frame==20)
                {
                    FVector Entry; float Angle;
                    if(!Stations.Approach(K,Entry,Angle) || !Point.Equals(Entry,1.) || Menu || Running)
                        UE_LOG(LogTemp,Error,TEXT("TRAINING shortcut failed %s %d"),Place().Key,K+1);
                    Shot(FString::Printf(TEXT("station%d"),K+1));
                }
            }
        }
        if(Details)
        {
            if(N==347 || N==349) Key(EKeys::G,N==347);
            if(N==358) Key(EKeys::W,true);
            if(N==375) Shot(TEXT("walkway"));
            if(N==379) Key(EKeys::W,false);
        }
        if(Portrait)
        {
            if(N==388)
            {
                Yaw=Facing+172.f;
                Zoom=134.f;
                Pitch=-1.5f;
                ExpressionTime=0.f;
                Cut=true;
            }
            if(N==414) Shot(TEXT("portrait"));
        }
        if(N<(Portrait?423:Details?388:168)) return;
        Samples.Sort();
        UE_LOG(LogTemp,Display,TEXT("TOUR timing %s median_ms=%.2f p95_ms=%.2f peak_ms=%.2f"),
            Place().Key,Samples[Samples.Num()/2],Samples[Samples.Num()*95/100],Samples.Last());
        UE_LOG(LogTemp,Display,TEXT("TOUR sample %s frames=%d seconds=%.3f dt=%.4f day=%d"),Place().Key,N,FPlatformTime::Seconds()-StartTime,Dt,GI->CalendarDayOfSeason);
    }
    if(Index<Last)
    {
        if(!Place().Campus() && Available(Index+1))
        {
            PendingPair=Index+1;
            Key(EKeys::F,true);
            return;
        }
        Choose(Index+1);
        return;
    }
    if(Menu) Menu=false;
    Key(EKeys::Escape,true);
    UE_LOG(LogTemp,Display,TEXT("TOUR returning home=%s day=%d"),*GI->HomeVenue,GI->CalendarDayOfSeason);
}
#endif
