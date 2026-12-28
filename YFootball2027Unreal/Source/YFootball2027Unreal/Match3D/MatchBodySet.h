#pragma once
#include "PlayerMotionBank.h"
#include "Misc/PackageName.h"

// Both the reveal and the match must select a complete, activated generation.
// In particular, a partial FBX import must never switch just the keeper.
namespace MatchBodySet
{
inline int32 Active()
{
    static const int32 Generation=[]() {
        const FPlayerMotionBank& Bank=FPlayerMotionBank::Get();
        if(!Bank.Find(TEXT("HeadLay_Drive")))return 0;
        for(const int32 Version:{58,57,56}){
            if(Version>56 && Bank.BodySet()<Version)continue;
            bool Complete=true;
            for(const TCHAR* Kind:{TEXT("Outfield"),TEXT("Keeper")})
                for(int32 Tier=0;Tier<4;++Tier)
                    Complete&=FPackageName::DoesPackageExist(FString::Printf(
                        TEXT("/Game/MatchPlayers/Performance/%s%dMatch_LOD%d"),Kind,Version,Tier));
            if(Complete)return Version;
        }
        return 0;
    }();
    return Generation;
}
}
