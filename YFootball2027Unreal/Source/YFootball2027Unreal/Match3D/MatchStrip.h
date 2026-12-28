#pragma once
#include "CoreMinimal.h"

struct FMatchStrip
{
    FString Key;
    FLinearColor Colour=FLinearColor::White;
    FLinearColor Ink=FLinearColor::White;
    FLinearColor Trim=FLinearColor::Black;
    FLinearColor Keeper=FLinearColor::Yellow;
    static bool Select(const FString& First,const FString& Second,bool FirstVisiting,FMatchStrip& One,FMatchStrip& Two);
    static FString Club(const struct FFootballClubInfo& Info);
};
