#include "Match3D/FootballMatchManager.h"
#include "Match3D/VenueTour.h"
#include "Data/FootballVenues.h"
#include "Data/YFootballGameInstance.h"
#include "Match3D/FootballPitchActor.h"
#include "Match3D/FootballGoal.h"
#include "Match3D/PlayingSurface.h"
#include "Match3D/SupporterSection.h"
#include "Facility3D/YouthAcademyActor.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/LevelStreamingDynamic.h"
#include "Engine/World.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Level.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "UObject/Package.h"
#include "EngineUtils.h"
#include "UnrealClient.h"
#include "Match3D/MatchdayAtmosphere.h"
#include "Match3D/BernabeuCapture.h"

void AFootballMatchManager::SetOriginalGroundVisible(bool bVisible)
{
    // The shared goals follow the shared pitch, including the moving strands.
    const bool bCampus = (Tour && Tour->Place().Campus()) || CurrentMode == EAppViewMode::YouthAcademy3D;
    for(TActorIterator<AFootballGoal> It(GetWorld()); It; ++It)
        if(It->GetLevel()==GetWorld()->PersistentLevel) It->SetActorHiddenInGame(!bVisible && bCampus);
	if (bVisible)
	{
		for (auto& Weak : OriginalComponents)
			if (auto* Component = Weak.Get()) Component->SetVisibility(true);
		for (auto& Weak : OriginalHiddenCasters)
			if (auto* Component = Weak.Get()) Component->SetCastHiddenShadow(true);
		OriginalHiddenCasters.Reset();
		OriginalComponents.Reset();
		return;
	}
	// On campus the shared match pitch would be a floating rectangle beyond the terrain.
	// Only touch the shared components on subsequent changes between streamed grounds.
	for (int32 I=OriginalComponents.Num()-1; I>=0 && !bCampus; --I)
	{
		auto* C = OriginalComponents[I].Get();
		if (!C || !C->GetStaticMesh()) continue;
		if (C->GetOwner()->IsA<APlayingSurface>() || C->GetStaticMesh()->GetName()==TEXT("MatchPitch") ||
			(C->GetOwner()==PitchActor && !C->GetStaticMesh()->GetName().StartsWith(TEXT("ot_"))))
		{
			C->SetVisibility(true);
			OriginalComponents.RemoveAtSwap(I);
		}
	}
	if (!bCampus && !OriginalComponents.IsEmpty()) return;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		AActor* Actor = *It;
		if (Actor->GetLevel() != GetWorld()->PersistentLevel || Actor->ActorHasTag(TEXT("StadiumClouds"))) continue;
		if (!Actor->IsA<AStaticMeshActor>() && !Actor->IsA<ASupporterSection>() &&
			Actor != PitchActor && Actor != AcademyActor && !(bCampus && Actor->IsA<APlayingSurface>())) continue;
		TInlineComponentArray<UStaticMeshComponent*> Parts(Actor);
		for (auto* Part : Parts)
		{
			if (!Part->GetStaticMesh() || !Part->IsVisible()) continue;
			const FString Name = Part->GetStaticMesh()->GetName();
			if (!bCampus && (Name == TEXT("MatchPitch") || (Actor == PitchActor && !Name.StartsWith(TEXT("ot_"))))) continue;
			if (Part->bCastHiddenShadow)
			{
				OriginalHiddenCasters.Add(Part);
				Part->SetCastHiddenShadow(false);
			}
			OriginalComponents.Add(Part);
			Part->SetVisibility(false);
		}
	}
}

FString AFootballMatchManager::SelectGround(bool bFixture)
{
	auto* GI = Cast<UYFootballGameInstance>(GetGameInstance());
	if (!GI) return TEXT("old_trafford");
#if WITH_EDITOR
	FString Override;
	if (FParse::Value(FCommandLine::Get(),TEXT("YFVenue="),Override)) return YFVenues::Get(Override).Id;
	if (FParse::Param(FCommandLine::Get(),TEXT("StadiumSeason"))) return TEXT("old_trafford");
#endif
	if (bFixture)
    {
        const int64 Stamp=GI->MatchRequestTicks ? GI->MatchRequestTicks : FDateTime::UtcNow().GetTicks();
        GI->MatchRequestTicks=0;
        return GI->ResolveMatchVenue(GI->ActiveOpponentClubId,Stamp);
    }
	return GI->HomeVenue;
}

void AFootballMatchManager::CoverStream(bool Hide)
{
    if (auto* Viewport=GetWorld()->GetGameViewport())
    {
        if (Hide && !Viewport->bDisableWorldRendering)
        {
            Viewport->bDisableWorldRendering=true;
            HiddenDuringStream=true;
        }
        if (!Hide && HiddenDuringStream)
        {
            Viewport->bDisableWorldRendering=false;
            HiddenDuringStream=false;
        }
    }
}

void AFootballMatchManager::StartFlight(const FString& From,const FString& To)
{
    FlightFrom=From;
    FlightTo=From==To || From.IsEmpty()?FString():To;
    FlightProgress=0.f;
    FlightPackages.Reset();
    if(FlightTo.IsEmpty()) return;
    // UE5 AsyncLoading2 reports -1 for GetAsyncLoadPercentage. Observe the hard
    // dependencies of the source map, not the transient level-instance name.
    const FString Path=Tour ? FString(Tour->Place().Map) : YFVenues::Get(To).Stadium;
    if(!Path.IsEmpty())
    {
        auto& Registry=FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
        Registry.GetDependencies(FName(*Path),FlightPackages,UE::AssetRegistry::EDependencyCategory::Package,
            UE::AssetRegistry::EDependencyQuery::Hard);
        FlightPackages.RemoveAll([](FName Name){return !Name.ToString().StartsWith(TEXT("/Game/"));});
    }
}

bool AFootballMatchManager::AdvanceFlight(bool Ready,float Dt)
{
    // Weighted milestones. Interpolate changes in reported work, never extrapolate.
    const bool Arrived=Ready && (!Tour || Tour->Ready || Tour->Failed);
    if (Arrived && FlightProgress>=1.f)
    {
        FlightTo.Reset();
        return true;
    }
    float Done=.06f;
    if(Ready) Done=Arrived?1.f:.94f;
    else if(VenueLevel)
    {
        if(const auto* Level=VenueLevel->GetLoadedLevel())
        {
            int Total=0, Registered=0;
            for(const AActor* Actor:Level->Actors)
                if(Actor && Actor->GetRootComponent())
                {
                    ++Total;
                    Registered+=Actor->GetRootComponent()->IsRegistered();
                }
            Done=.62f+.28f*Registered/FMath::Max(1,Total);
        }
        else
        {
            int Loaded=0;
            for(FName Name:FlightPackages)
                if(auto* Package=FindPackage(nullptr,*Name.ToString())) Loaded+=Package->IsFullyLoaded();
            Done+=.54f*Loaded/FMath::Max(1,FlightPackages.Num());
        }
    }
    FlightProgress=FMath::FInterpConstantTo(FlightProgress,FMath::Max(FlightProgress,Done),FMath::Min(Dt,.1f),1.1f);
#if WITH_EDITOR
    if(FParse::Param(FCommandLine::Get(),TEXT("WorldReview")))
        UE_LOG(LogTemp,Display,TEXT("WORLD route %s %s progress=%.4f ready=%.4f"),*FlightFrom,*FlightTo,FlightProgress,Done);
#endif
    return false;
}

// Keep the active match and Slate alive. Only one geometry sublevel may be visible.
bool AFootballMatchManager::UpdateVenue()
{
	const bool Academy = Tour ? Tour->Place().Campus() : CurrentMode == EAppViewMode::YouthAcademy3D;
	const FString Id = Tour ? FString(Tour->Place().Key) : CurrentMode == EAppViewMode::Live3DMatch && !bTrainingSandbox ? FixtureVenue : SelectGround(false);
	const auto& Venue = YFVenues::Get(Id);
	FString Path = Tour ? FString(Tour->Place().Map) : Academy ? Venue.Academy : Venue.Stadium;
    if (Tour && Tour->Film)
    {
        const auto& Host=YFVenues::Get(Tour->FilmVenue);
        if(!Academy) Path=Host.Stadium;
        else if(Tour->FilmVenue==TEXT("camp_nou")) Path=Host.Academy;
    }
	if (RequestedGround != Path)
	{
		if (VenueLevel)
		{
			if (VenueLevel->IsLevelVisible()) DepartingGround=VenueLevel;
            VenueLevel->SetShouldBeVisible(false);
			VenueLevel->SetShouldBeLoaded(false);
			VenueLevel->SetIsRequestingUnloadAndRemoval(true);
			VenueLevel = nullptr;
		}
		RequestedGround = Path;
        PresentedGround = TEXT("<loading>");
		if (!Path.IsEmpty() && FPackageName::DoesPackageExist(Path))
		{
			bool Success = false;
			VenueLevel = ULevelStreamingDynamic::LoadLevelInstance(this,Path,Academy ? (Tour ? AcademyWorldOffset : Venue.AcademyOffset) : FVector::ZeroVector,
				FRotator::ZeroRotator,Success);
			if (!Success) VenueLevel = nullptr;
		}
		if (!VenueLevel && !Path.IsEmpty()) UE_LOG(LogTemp,Warning,TEXT("Venue unavailable %s, using original ground"), *Path);
		if (!VenueLevel) SetOriginalGroundVisible(true);
		UE_LOG(LogTemp,Display,TEXT("Venue requested %s %s"),*Id,*Path);
	}
	if (VenueLevel && VenueLevel->GetLevelStreamingState() == ELevelStreamingState::FailedToLoad)
	{
		UE_LOG(LogTemp,Warning,TEXT("Venue load failed %s"),*Path);
		VenueLevel->SetIsRequestingUnloadAndRemoval(true);
		VenueLevel = nullptr;
		SetOriginalGroundVisible(true);
	}
	if (!Path.IsEmpty() && !VenueLevel && (Tour || (CurrentMode==EAppViewMode::Live3DMatch && !bTrainingSandbox)))
    {
        if (Tour) ExitTour();
        else EnterHubMode();
        if (auto* GI=Cast<UYFootballGameInstance>(GetGameInstance()))
            GI->OnAuthCompleted.Broadcast(false,TEXT("球场文件不可用，已返回大厅，本场未结算"));
        return false;
    }
    if (DepartingGround.IsValid() && DepartingGround->IsLevelVisible()) return false;
    if (VenueLevel && !VenueLevel->IsLevelVisible()) return false;
	if (PresentedGround != RequestedGround)
	{
		if (VenueLevel) SetOriginalGroundVisible(false);
		PresentedGround = RequestedGround;
		UE_LOG(LogTemp,Display,TEXT("Venue ready %s streamed=%d suppressed=%d"),*Id,VenueLevel!=nullptr,OriginalComponents.Num());
	}
	return true;
}

#if WITH_EDITOR
// Deterministic, in-memory camera route. No level writes or score settlement.
void AFootballMatchManager::ReviewBernabeu()
{
	if (!MainCameraActor) return;
	auto* GI = CastChecked<UYFootballGameInstance>(GetGameInstance());
	// The camera route must not advance while the old level is still on screen.
	if (FParse::Param(FCommandLine::Get(),TEXT("Bern37Review")) && VenueFrame>0 &&
		(PresentedGround!=RequestedGround || (VenueLevel && !VenueLevel->IsLevelVisible()))) return;
	const int32 N = ++VenueFrame;
    const bool Detail=FParse::Param(FCommandLine::Get(),TEXT("Bern38Review"));
	if (N == 1)
	{
		GI->HomeVenue = TEXT("bernabeu");
		FLeagueFixture Sample;
		Sample.Round = GI->CurrentRoundIndex+1;
		Sample.HomeClubId = GI->UserClubNumericId;
		Sample.AwayClubId = 100;
		GI->LeagueFixtures = {Sample};
		GI->UserCupFixtures.Reset();
		int32 Opponent = 0;
		check(GI->ResolveMatchVenue(Opponent) == TEXT("bernabeu") && Opponent == 100);
		Swap(GI->LeagueFixtures[0].HomeClubId,GI->LeagueFixtures[0].AwayClubId);
		check(GI->ResolveMatchVenue(Opponent) != GI->HomeVenue && Opponent == 100);
		FCupCalendarFixture Cup;
		Cup.DayOfSeason = GI->CalendarDayOfSeason;
		Cup.HomeToken = TEXT("109");
		Cup.bIsHome = false;
		GI->UserCupFixtures = {Cup};
		check(GI->ResolveMatchVenue(Opponent) != GI->HomeVenue && Opponent == 109);
		UE_LOG(LogTemp,Display,TEXT("Venue home, league and cup checks passed"));
	}
	if (N == 48) FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("BernRegister.png"),true,false);
	if (N == 95) EnterAcademy3DMode();
	if (N == 155) { GI->HomeVenue = TEXT("old_trafford"); EnterHubMode(); }
	if (N == 195)
	{
		FLeagueFixture Test;
		Test.Round = GI->CurrentRoundIndex+1;
		Test.HomeClubId = 109;
		Test.AwayClubId = GI->UserClubNumericId;
		GI->LeagueFixtures = {Test};
		GI->UserCupFixtures.Reset();
		StartLiveMatch(false);
		UE_LOG(LogTemp,Display,TEXT("Venue fixture host=%d venue=%s players=%d"),GI->ActiveOpponentClubId,*FixtureVenue,PlayerActors.Num());
	}
	const bool Climate=FParse::Param(FCommandLine::Get(),TEXT("Bern40Review"));
    if(Climate && N==368) BernabeuCapture::Request(TEXT("MadridProbe"));
    if (N == (Climate?1030:(Detail?490:390))) EnterHubMode();
	struct FShot { int32 To; const TCHAR* File; FVector Eye, Target; float Fov; };
	if (FParse::Param(FCommandLine::Get(),TEXT("Bern37Review")))
	{
		if(Climate && N>=480 && N<1030)
        {
            static const EGroundWeather Modes[]={EGroundWeather::Clear, EGroundWeather::Wind, EGroundWeather::Rain,
                EGroundWeather::Snow, EGroundWeather::Overcast, EGroundWeather::Clear};
            static const TCHAR* Names[]={TEXT("Sun"),TEXT("Wind"),TEXT("Rain"),TEXT("Snow"),TEXT("Cloud"),TEXT("Night")};
            const int32 Index=(N-480)/90, F=(N-480)%90;
            if(Index>=6) return;
            if(F==0)
                for(TActorIterator<AMatchdayAtmosphere> It(GetWorld());It;++It)
                {
                    It->SetNight(Index==5);
                    It->SetWeather(Modes[Index]);
                }
            const FVector Road(7900,17910,211), Home(-11630,8030,1040);
            const FVector Eye=F<69?Road:Home;
            const FVector Aim=F<69?FVector(-1500,18430,117):FVector(-16430,3800,1180);
            MainCameraActor->SetActorLocationAndRotation(Eye,(Aim-Eye).Rotation());
            MainCameraActor->GetCameraComponent()->FieldOfView=F<69?54:62;
            if(F==65 || F==86)
                FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/FString::Printf(TEXT("Madrid%s%s.png"),
                    F==65?TEXT("Road"):TEXT("Homes"),Names[Index]),false,false);
            return;
        }
        const FShot Extra[] = {
            {13,TEXT("MadridRoadA"),{7900,17910,211},{-1500,18430,117},54},
            {21,TEXT("MadridRoadB"),{7900,17910,211},{-1500,18430,117},54},
            {39,TEXT("MadridHomes"),{-11630,8030,1040},{-16430,3800,1180},62},
            {64,TEXT("MadridDetail"),{2450,12470,165},{1625,10550,270},75},
            {146,TEXT("MadridDugout"),{11910,122760,165},{11510,123550,114},72},
            {222,TEXT("MadridLightOpen"),{4700,3400,510},{-1230,-820,940},82},
            {249,TEXT("MadridLightHalf"),{4700,3400,510},{-1230,-820,940},82},
            {267,TEXT("MadridLightClosed"),{4700,3400,510},{-1230,-820,940},82},
            {406,TEXT("MadridFaces"),{410,4030,245},{720,4350,195},48},
            {427,TEXT("MadridSideline"),{-2050,3640,340},{-1440,4390,223},52},
            {452,TEXT("MadridRoadC"),{7900,17910,211},{-1500,18430,117},54},
            {478,TEXT("MadridRoofInside"),{1160,-2050,80},{-740,1080,6120},91}
        };
        if(Detail)
        {
            for(const auto& S:Extra)
            {
                if(N>S.To || N<=S.To-9) continue;
                MainCameraActor->SetActorLocationAndRotation(S.Eye,(S.Target-S.Eye).Rotation());
                MainCameraActor->GetCameraComponent()->FieldOfView=S.Fov;
                if(N==S.To-1) FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/FString(S.File)+TEXT(".png"),false,false);
                return;
            }
        }
        const FShot Madrid[] = {
			{28,TEXT("MadridCity"),{24300,31100,21100},{0,0,2700},59},
			{49,TEXT("MadridStreet"),{-9300,12150,330},{-17000,2800,890},74},
			{72,TEXT("MadridPlaza"),{1280,11150,235},{3390,10480,443},78},
			{94,TEXT("MadridBoulevard"),{8840,19870,2590},{-2600,17400,55},60},
			{113,TEXT("MadridCampus"),{9700,152500,28600},{0,119100,200},86},
			{124,TEXT("MadridSchool"),{17600,106100,2090},{24100,99600,450},66},
			{137,TEXT("MadridTraining"),{8950,124000,780},{15800,116000,250},73},
			{154,TEXT("MadridEntry"),{3100,125600,490},{0,123100,575},69},
			{194,TEXT("MadridOriginal"),{24300,31100,21100},{0,0,2700},59},
			{215,TEXT("MadridOpen"),{11600,13900,20400},{0,0,4300},63},
			{241,TEXT("MadridHalf"),{11600,13900,20400},{0,0,4300},63},
			{276,TEXT("MadridClosed"),{11600,13900,20400},{0,0,4300},63},
			{301,TEXT("MadridUpper"),{2200,1600,3730},{0,-4640,5450},63},
			{317,TEXT("MadridFansA"),{120,3040,375},{1240,4710,335},58},
			{332,TEXT("MadridFansB"),{120,3040,375},{1240,4710,335},58},
			{349,TEXT("MadridReopened"),{11600,13900,20400},{0,0,4300},63},
			{361,TEXT("MadridHalo"),{1350,980,4010},{0,-4640,5660},56},
			{374,TEXT("MadridCorner"),{5030,3090,240},{-1600,-700,1440},86},
			{389,TEXT("MadridLive"),{0,0,0},{0,0,0},0},
			{Climate?1080:(Detail?540:440),TEXT("MadridReturn"),{0,3680,1920},{0,-3800,1960},91}
		};
		for (const auto& S : Madrid)
		{
			if (N>S.To) continue;
			if (S.Fov>0)
			{
				MainCameraActor->SetActorLocationAndRotation(S.Eye,(S.Target-S.Eye).Rotation());
				MainCameraActor->GetCameraComponent()->FieldOfView=S.Fov;
			}
			if (N==S.To-3) FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/FString(S.File)+TEXT(".png"),false,false);
			break;
		}
		return;
	}
	const FShot Shots[] = {
		{34,TEXT("BernCity"),{24300,31100,21100},{0,0,2700},59},
		{64,TEXT("BernBowl"),{0,3680,1920},{0,-3800,1960},91},
		{79,TEXT("BernWide"),{6650,2820,2700},{-970,0,875},91},
		{94,TEXT("BernCorner"),{5030,3090,240},{-1600,-700,1440},86},
		{124,TEXT("BernCampus"),{9700,152500,28600},{0,119100,200},86},
		{154,TEXT("BernEntry"),{3100,125600,490},{0,123100,575},69},
		{194,TEXT("BernOriginal"),{24300,31100,21100},{0,0,2700},59},
		{389,TEXT("BernLive"),{0,0,0},{0,0,0},0},
		{430,TEXT("BernReturn"),{0,3680,1920},{0,-3800,1960},91}
	};
	for (const auto& S : Shots)
	{
		if (N>S.To) continue;
		if (S.Fov>0)
		{
			MainCameraActor->SetActorLocationAndRotation(S.Eye,(S.Target-S.Eye).Rotation());
			MainCameraActor->GetCameraComponent()->FieldOfView = S.Fov;
		}
		if (N==S.To-3) FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/FString(S.File)+TEXT(".png"),false,false);
		break;
	}
}
#endif
