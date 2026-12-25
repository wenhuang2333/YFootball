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
	};
	return Items;
}
inline const FYFootballVenue& Get(const FString& Id)
{
	for (const auto& Item : All()) if (Item.Id == Id) return Item;
	return All()[0];
}
inline FString Away(const FString& UserHome, int32 Host)
{
	for (const auto& Item : All()) if (Item.Hosts.Contains(Host)) return Item.Id;
	const auto& Grounds = All();
	const int32 Count = Grounds.Num();
	const int32 Start = FMath::Max(Host, 0) % Count;
	return Grounds[Start].Id != UserHome ? Grounds[Start].Id : Grounds[(Start+1)%Count].Id;
}
}
