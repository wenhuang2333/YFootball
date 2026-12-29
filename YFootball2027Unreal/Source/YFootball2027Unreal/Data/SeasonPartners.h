#pragma once
#include <algorithm>
#include <array>
#include <cstdint>

namespace ClubEconomy
{
// Stable save identifiers. Append a company, never reorder existing contracts.
enum Partner : int
{
    Orbit,Volt,Aeris,Haven,Apex,North,
    Glove,Shield,Flank,Spring,Range,Stride,Touch,Optic,Press,
    Junior,Veteran,Light,Rest,Double,
    Shutout,Road,Control,Margin,Volume,Wall,Goals,Prospect,Defender,Ensemble,Counterplay,
    GateShare,Build,Academy,Transit,Scout,CompanyCount
};
inline constexpr int InviteLimit=10;
inline constexpr int Fees[]={
    22000,11000,16000,8500,19500,32000,
    12600,16800,14300,15100,17000,16400,15200,18100,14600,
    12300,13600,17600,12700,20900,
    23100,18900,20100,24500,19600,15600,20800,27800,31000,24400,22700,
    10200,14600,9800,12700,16100
};
static_assert(sizeof(Fees)/sizeof(Fees[0])==CompanyCount);
inline bool Objective(int I) {return I==Haven || I==Apex || (I>=Shutout && I<=Counterplay);}
inline int Target(int I,int N)
{
    switch (I)
    {
        case Haven:case Road:case Control:case Volume:case Wall:return N;
        case Apex:case Ensemble:return N==3?3:2;
        case Goals:return 2*N+1;
        case Shutout:case Margin:case Prospect:case Defender:case Counterplay:return N==3?2:1;
        default:return 0;
    }
}
struct MatchFacts
{
    int Result=0,For=0,Against=0,Shots=0,Best=0,Young=0,Back=0,Scorers=0;
    float Possession=50.f;
    bool Home=false,Forfeit=false;
};
inline int Progress(int I,int Previous,const MatchFacts& F)
{
    if (F.Forfeit) return Previous;
    const bool Won=F.Result>0;
    switch (I)
    {
        case Haven:return Previous+int(Won);
        case Apex:return std::max(Previous,F.Best);
        case Shutout:return Previous+int(Won && F.Against==0);
        case Road:return Previous+int(!F.Home && F.Result>=0);
        case Control:return Previous+int(F.Possession>=55 && F.Result>=0);
        case Margin:return Previous+int(F.For-F.Against>=2);
        case Volume:return Previous+int(F.Shots>=10 && F.For>0);
        case Wall:return Previous+int(F.Against==0);
        case Goals:return Previous+F.For;
        case Prospect:return Previous+F.Young;
        case Defender:return Previous+F.Back;
        case Ensemble:return std::max(Previous,F.Scorers);
        case Counterplay:return Previous+int(Won && F.Possession<45.f);
        default:return Previous;
    }
}

// One deterministic draw per career and season. Existing long contracts live
// outside the new invitation list and keep their original settlement dates.
inline std::array<int,InviteLimit> DrawInvites(uint32_t Seed,int Year,const std::array<bool,CompanyCount>& Active)
{
    std::array<int,CompanyCount> Pool{};
    int Count=0;
    for (int I=0;I<CompanyCount;++I) if (!Active[I]) Pool[Count++]=I;
    uint32_t State=Seed^uint32_t(Year)*2654435761u;
    std::array<int,InviteLimit> Draw;
    Draw.fill(-1);
    for (int I=0;I<InviteLimit && Count;++I)
    {
        State=State*1664525u+1013904223u;
        const int J=int((uint64_t(State)*Count)>>32);
        Draw[I]=Pool[J];
        Pool[J]=Pool[--Count];
    }
    return Draw;
}
}
