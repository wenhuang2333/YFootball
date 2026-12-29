#include "Match3D/FootballMatchManager.h"
#include "Match3D/VenueTour.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"

namespace VenueFilm
{
// Local metres. Each pair of campus shots can use different streamed levels.
struct Route
{
    const TCHAR *Id,*School,*Training;
    double Start,Turn,Radius,Height;
    FVector RoadA,RoadB,RoadAim;
    FVector StreetA,StreetB,StreetAim;
    FVector Corner,End,Look;
    FVector TrackA,TrackB,Target;
    FVector SchoolA,SchoolB,SchoolAim;
    FVector TrainingA,TrainingB,TrainingAim;
};
static const Route Routes[]={
    {TEXT("old_trafford"),TEXT("carrington"),TEXT("carrington"),-62,68,243,187,
        {149,-56,7},{148,-24,4},{158,28,1},
        {127,-26,5},{121,-8,3},{103,10,4},
        {-47,30,4},{-39,17,2},{28,-21,11},
        {32,-27,8},{-13,-30,14},{-26,41,21},
        {-105,-129,104},{-32,-156,87},{38,-27,5},
        {4,-98,28},{66,-92,14},{41,-30,2}},
    {TEXT("bernabeu"),TEXT("valdebebas"),TEXT("valdebebas"),52,56,348,215,
        {65,212,65},{31,206,49},{9,177,1.2},
        {28,122,25},{11,116,16},{-2,104,2.5},
        {51,31,3},{42,12,7},{-24,-7,14},
        {11,-21,4},{-22,10,8},{0,35,41},
        {97,325,286},{-28,221,167},{45,-9,2},
        {89,40,15},{131,52,19},{158,-40,3}},
    {TEXT("camp_nou"),TEXT("la_masia"),TEXT("la_masia"),164,-76,326,202,
        {-40,322,8},{-15,324,5},{30,325,1},
        {23,152,7},{14,147,4},{0,128,4},
        {-49,-30,1.6},{-32,-24,5},{11,33,18},
        {26,28,13},{-31,26,5},{0,-41,19},
        {6,217,178},{116,205,124},{225,-30,4},
        {164,-169,51},{273,-132,28},{266,-31,3}},
    {TEXT("munich"),TEXT("bayern"),TEXT("saebener"),218,-83,370,189,
        {-168,182,9},{-141,199,5},{-80,252,0},
        {-180,18,12},{-171,28,8},{-142,38,7},
        {39,-30,3},{50,4,8},{-25,14,17},
        {-47,-9,1.5},{-19,0,4},{51,0,12},
        {-176,-224,155},{95,-205,107},{8,-25,5},
        {-110,129,72},{17,106,34},{5,0,2}},
    {TEXT("san_siro"),TEXT("interello"),TEXT("appiano"),-85,72,302,186,
        {116,112,9},{88,112,6},{-26,120,1},
        {151,31,9},{145,15,5},{124,-9,4},
        {-43,22,4},{-50,-11,6},{32,-6,21},
        {19,-26,8},{-35,-28,16},{6,48,30},
        {133,185,146},{-68,179,91},{29,23,3},
        {-127,58,48},{-89,-42,31},{-9,12,3}},
    {TEXT("wembley"),TEXT("st_georges"),TEXT("st_georges"),-142,74,391,224,
        {143,-214,9},{170,-214,6},{248,-205,1},
        {17,-178,16},{13,-163,12},{5,-130,11},
        {44,29,5},{12,31,1.8},{-46,-12,11},
        {-32,-14,6},{28,-9,12},{0,44,29},
        {-452,-340,253},{-178,-398,176},{-104,-22,5},
        {-58,196,92},{98,133,53},{0,4,3}},
    {TEXT("maracana"),TEXT("ninho"),TEXT("ninho"),110,89,406,242,
        {-202,-60,9},{-203,-34,5},{-213,28,1},
        {-200,26,9},{-191,16,6},{-165,0,4},
        {46,-24,3},{16,-31,7},{-36,27,9},
        {-50,9,5},{-18,18,15},{36,-32,20},
        {313,261,195},{12,286,163},{73,8,4},
        {132,89,64},{81,-79,35},{-6,5,3}}
};
static const Route* Find(const FString& Id)
{
    for (const auto& R:Routes) if (R.Id==Id) return &R;
    return nullptr;
}
}

bool AFootballMatchManager::BeginFilm(const FString& Id)
{
    if (CurrentMode!=EAppViewMode::HubStadiumVista || Tour) return false;
    EnsureSceneActorsSpawned();
    auto Visit=MakeShared<FVenueTour>();
    if (!MainCameraActor || !Visit->SelectFilm(Id,0)) return false;
    Visit->Film=true;
    Visit->TourCamera=MainCameraActor->GetCameraComponent();
    auto* Cam=Visit->TourCamera.Get();
    Visit->SavedFov=Cam->FieldOfView;
    Visit->OverrideBlur=Cam->PostProcessSettings.bOverride_MotionBlurAmount;
    Visit->SavedBlur=Cam->PostProcessSettings.MotionBlurAmount;
    Tour=Visit;
    CurrentMode=EAppViewMode::VenueTour;
    return true;
}

bool FVenueTour::SelectFilm(const FString& Key,int32 Scene)
{
    const auto* R=VenueFilm::Find(Key);
    if (!R || Scene<0 || Scene>=6 || Body.IsValid()) return false;
    const FString Level=Scene==4?R->School:Scene==5?R->Training:R->Id;
    for (int I=0;I<Places().Num();++I)
    {
        if (Level!=Places()[I].Key) continue;
        // Continuous cuts on the same level must not flash a loading card.
        Ready=Ready && Index==I;
        if(!Ready) Warmup=12;
        Index=I;
        FilmVenue=Key;
        FilmShot=Scene;
        ShotTime=0;
        Outside=FilmShot<2;
        Cut=true;
        return true;
    }
    return false;
}

void FVenueTour::Roll(AFootballMatchManager& Manager,float Dt,bool Visible)
{
    // Position the next camera before the streamed level starts registering
    // components. Never warm a stadium from the previous academy camera.
    if (!Visible && !Cut) return;
    const auto& R=*VenueFilm::Find(FilmVenue);
    const double U=FMath::Clamp(ShotTime/8.,0.,1.);
    const double T=.35*U+.65*U*U*(3.-2.*U);
    FVector Eye,Aim;
    float Fov=66;
    switch(FilmShot)
    {
        case 0:
        {
            const double Angle=FMath::DegreesToRadians(R.Start+T*R.Turn);
            Eye=FVector(FMath::Cos(Angle),FMath::Sin(Angle),0)*R.Radius*(1.-.24*T);
            Eye.Z=R.Height*(1.-.28*T);
            Aim={0,0,10}; Fov=60+6*T; break;
        }
        case 1:
            if(U<.5) { Eye=FMath::Lerp(R.RoadA,R.RoadB,U*2.); Aim=R.RoadAim; Fov=64; }
            else { Eye=FMath::Lerp(R.StreetA,R.StreetB,U*2.-1.); Aim=R.StreetAim; Fov=70; }
            break;
        case 2: Eye=FMath::Lerp(R.Corner,R.End,T); Aim=R.Look; Fov=82-9*T; break;
        case 3: Eye=FMath::Lerp(R.TrackA,R.TrackB,T); Aim=R.Target; Fov=78+7*T; break;
        case 4: Eye=FMath::Lerp(R.SchoolA,R.SchoolB,T); Aim=R.SchoolAim; Fov=76-8*T; break;
        default: Eye=FMath::Lerp(R.TrainingA,R.TrainingB,T); Aim=R.TrainingAim; Fov=68+6*T; break;
    }
    // Preload the Munich bowl from above before exposing the full district.
    // Expand the visible footprint during the opaque warm-up only. Leave the
    // final three frames at the actual shot transform to settle temporal history.
    if (Warmup>3 && FilmShot==0 && FilmVenue==TEXT("munich"))
    {
        const double Approach=FMath::SmoothStep(3.,12.,double(Warmup));
        Eye.Z+=320.*Approach;
        Fov*=1.-.8*Approach;
    }
    const FVector Offset=Place().Campus()?Manager.AcademyWorldOffset:FVector::ZeroVector;
    Manager.MainCameraActor->SetActorLocationAndRotation(Eye*100.+Offset,(Aim-Eye).Rotation());
    TourCamera->SetFieldOfView(Fov);
    if (!Visible) return;
    if (Cut)
    {
        auto* PC=Manager.GetWorld()->GetFirstPlayerController();
        if (PC && PC->PlayerCameraManager) PC->PlayerCameraManager->SetGameCameraCutThisFrame();
        Cut=false;
        UE_LOG(LogTemp,Display,TEXT("WORLD film %s shot=%d site=%s"),*FilmVenue,FilmShot,Place().Key);
    }
    if(Warmup>0) {--Warmup;return;}
    Ready=true;
    const float Before=ShotTime;
    ShotTime+=FMath::Min(.15f,Dt);
    if(FilmShot==1 && Before<4 && ShotTime>=4) Cut=true;
    if (ShotTime>=8.f)
    {
        if (FilmShot==5) Manager.ExitTour();
        else SelectFilm(FilmVenue,FilmShot+1);
    }
}
