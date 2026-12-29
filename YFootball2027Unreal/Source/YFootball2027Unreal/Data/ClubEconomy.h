#pragma once
#include "Data/SeasonPartners.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace ClubEconomy
{
struct Gate
{
    int Count[3]{};
    int64_t Income[3]{};
    int Crowd() const { return Count[0]+Count[1]+Count[2]; }
    int64_t Net() const { return Income[0]+Income[1]+Income[2]; }
};

// A reserved place consumes a seat before general admission opens.
// Monthly and season passes recognise earnings over 2 and 19 home games.
// The club keeps 15% after venue, operations and competition costs.
inline Gate Forecast(int Seats,int Single,int Monthly,int Season,int Lift)
{
    Gate Result;
    int Left=Seats;
    const int Price[]={Single,Monthly,Season},Games[]={1,2,19};
    const double Share[]={.55,.20,.25},Reference[]={24.,42.,342.};
    const double Elasticity[]={.56,.49,.42};
    for (int I=2;I>=0;--I)
    {
        if (!Price[I]) continue;
        const double Demand=.88*(1.+Lift*.01)*std::exp(Elasticity[I]*(1.-Price[I]/Reference[I]));
        Result.Count[I]=std::min(Left,int(std::round(Seats*Share[I]*Demand)));
        Left-=Result.Count[I];
        Result.Income[I]=int64_t(std::round(.15*Price[I]*Result.Count[I]/Games[I]));
    }
    return Result;
}
inline int Grade(int Months) { return Months==36?3:Months==12?2:1; }
inline int Base(int Index,int Months)
{
    if (Index<0 || Index>=CompanyCount) return 0;
    return Fees[Index]*(Months==3?88:Months==36?120:100)/100;
}
inline int MaxAsk(int Index,int Months) { return Base(Index,Months)*13/1000*100; }
inline int Opening(int Index,int Months) { return Base(Index,Months)/100*100; }
inline int Ceiling(int Index,int Months,int Seed)
{
    unsigned X=unsigned(Seed)*2654435761u+unsigned(Index)*937u+unsigned(Months)*2191u;
    X=(X^(X>>16))*2246822519u;
    return Base(Index,Months)*(106+int((X^(X>>13))%23))/10000*100;
}
inline int Counter(int Offered,int Ask,int Limit)
{
    if (Ask<=Limit) return Ask;
    return std::min(Limit, Offered+std::max(100, (Limit-Offered)/200*100));
}

inline int StrikeLimit(int Fee) { return Fee>=22000?2:3; }
inline int DamagePct(int Fee) { return Fee>=22000?80:50; }
inline int64_t PrincipalDue(int64_t Principal,int64_t Left) {return std::min(Left,(Principal+11)/12);}
inline int64_t Interest(int64_t Left,int Rate) { return (Left*Rate+50)/100; }
}
