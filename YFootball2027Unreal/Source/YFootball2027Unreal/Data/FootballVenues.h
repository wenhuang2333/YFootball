#pragma once
#include "CoreMinimal.h"

// VenueId is persisted as home_venue. Add geometry-only streaming levels here.
// MatchPitch, atmosphere, players and the match simulation stay in L_MainStadium.
// Academy coordinates are relative to its own level; shift it to +1200 m at load.
struct FYFootballVenue
{
	FString Id, Label, Stadium, Academy;
	TArray<int32> Hosts;
	FVector AcademyOffset = FVector(0,120000,0);
};

namespace YFVenues
{
inline const TArray<FYFootballVenue>& All()
{
	static const TArray<FYFootballVenue> Items = {
		{TEXT("old_trafford"), TEXT("老特拉福德"), TEXT(""), TEXT(""), {100}},
		{TEXT("bernabeu"), TEXT("伯纳乌"), TEXT("/Game/Bernabeu/L_Bernabeu"), TEXT("/Game/Bernabeu/L_Valdebebas"), {109}},
        {TEXT("camp_nou"), TEXT("诺坎普"), TEXT("/Game/CampNou/Live/Streaming/L_CampNouLive"), TEXT("/Game/CampNou/Live/Streaming/L_LaMasiaLive"), {108}},
        {TEXT("munich"), TEXT("安联球场"), TEXT("/Game/MunichArena/L_MunichArena"), TEXT("/Game/MunichArena/L_SaebenerStrasse"), {127}},
        {TEXT("san_siro"), TEXT("梅阿查（圣西罗）"), TEXT("/Game/SanSiro/L_SanSiro"), TEXT("/Game/SanSiro/L_Appiano"), {119,121}},
        {TEXT("wembley"), TEXT("温布利"), TEXT("/Game/WembleyPark/Maps/L_Wembley_Geometry"), TEXT("/Game/WembleyPark/Maps/L_StGeorgesPark_Geometry"), {}},
        {TEXT("maracana"), TEXT("马拉卡纳"), TEXT("/Game/Rio2027/Maracana/Day/V018/Baia01/L_RioGeometry"), TEXT("/Game/Rio2027/Ninho/Streaming/L_NinhoRio"), {}},
	};
	return Items;
}
inline const FYFootballVenue& Get(const FString& Id)
{
	for (const auto& Item : All()) if (Item.Id == Id) return Item;
	return All()[0];
}
inline FString Locked(int32 Club)
{
    for (const auto& Ground : All()) if (Ground.Hosts.Contains(Club)) return Ground.Id;
    return {};
}
inline FString Away(const FString& Home, int32 Host, int64 KickoffTicks)
{
    const FString Fixed=Locked(Host);
    if (!Fixed.IsEmpty() && Fixed!=Home) return Fixed;
    FRandomStream Random(HashCombine(GetTypeHash(KickoffTicks),GetTypeHash(Host)));
    int32 Pick = Random.RandRange(0,All().Num()-2);
    for (const auto& Ground : All()) if (Ground.Id!=Home && Pick--==0) return Ground.Id;
    return All().Last().Id;
}
}
