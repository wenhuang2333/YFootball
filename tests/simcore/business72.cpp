#include "Data/ClubEconomy.h"
#include <cassert>
#include <cstdio>
using namespace ClubEconomy;

int main()
{
    static_assert(CompanyCount>=36 && InviteLimit==10);
    std::array<bool,CompanyCount> Active{},Seen{},Last{};
    bool Repeated=false;
    for(int Year=2026;Year<2126;++Year)
    {
        Active[Orbit]=(Year<2029);
        auto Draw=DrawInvites(315,Year,Active);
        assert(Draw==DrawInvites(315,Year,Active));
        std::array<bool,CompanyCount> Season{};
        for(int I:Draw)
        {
            assert(I>=0 && I<CompanyCount && !Season[I] && !Active[I]);
            Repeated|=Last[I];
            Seen[I]=Season[I]=true;
        }
        assert(Season!=Last);
        Last=Season;
    }
    assert(Repeated);
    Active.fill(true);
    Active[Shield]=false;
    const auto Limited=DrawInvites(315,2050,Active);
    assert(Limited[0]==Shield && Limited[1]==-1);
    int Tasks=0;
    for (int I=0;I<CompanyCount;++I)
    {
        assert(Seen[I]);
        for(int Months:{3,12,36})
        {
            const int Limit=Ceiling(I,Months,315);
            assert(Opening(I,Months)>0 && Opening(I,Months)<=Limit && Limit<=MaxAsk(I,Months));
            assert((Target(I,Grade(Months))>0)==Objective(I));
        }
        if(!Objective(I)) continue;
        ++Tasks;
        MatchFacts F{1,3,0,10,2,1,1,2,55.f,false,false};
        if(I==Counterplay) F.Possession=44.f;
        assert(Progress(I,0,F)>0);
        F.Forfeit=true;
        assert(Progress(I,1,F)==1);
    }
    assert(Tasks==13);
    MatchFacts Draw{};
    Draw.Possession=55;
    assert(Progress(Shutout,0,Draw)==0 && Progress(Wall,0,Draw)==1);
    assert(Progress(Road,0,Draw)==1 && Progress(Control,0,Draw)==1);
    Draw.Home=true;
    assert(Progress(Road,0,Draw)==0);
    MatchFacts Won{1,2,1,9,2,1,1,1,45.f,false,false};
    assert(Progress(Margin,0,Won)==0 && Progress(Volume,0,Won)==0);
    assert(Progress(Counterplay,0,Won)==0 && Progress(Control,0,Won)==0);
    assert(Progress(Goals,3,Won)==5 && Progress(Prospect,1,Won)==2 && Progress(Defender,1,Won)==2);
    assert(Progress(Apex,2,Won)==2 && Progress(Ensemble,2,Won)==2);
    std::puts("PASS 100 seasons, 36 partners, 108 offers, 13 objectives and forfeit exclusions");
}
