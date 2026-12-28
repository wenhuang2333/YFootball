#pragma once
#include "ForecastFixture.h"

struct BoxFixture
{
    int key{}, seed{}, field{}, tier{}, clubs[2]{}, boards[2]{};
    BoxFixture(FSimMatchWorld &w, const Squads &sides, int g, int offset, bool grid)
    {
        const int n = g / 2, swap = g % 2;
        const int club[] = {100,101,173,109,108,102};
        const int board[] = {433,4123,4213,4231,4222,442,352,343,532};
        if (!grid)
        {
            key = forecastFixture(w, sides, g, true, boards, offset);
            clubs[swap] = club[n%6]; clubs[1-swap] = club[(n+3)%6];
            seed = int(w.Config.RandomSeed);
            field = n/9%3;
            tier = w.Config.DifficultyTier;
            return;
        }
        // Cycle through all 15 pairings. Opponents, formation, weather and
        // difficulty do not all move in lockstep, unlike the development set.
        int k = 0;
        for(int a=0;a<6;a++) for(int j=a+1;j<6;j++,k++) if(k == n%15)
        { clubs[swap] = club[a]; clubs[1-swap] = club[j]; }
        seed = offset + n * 13649;
        key = seed + swap;
        field = (n + n/15)%3;
        tier = (n/3 + n%3 + n/21)%7;
        boards[swap] = board[(n*4+n/9)%9]; boards[1-swap] = board[(n*5+2*(n/15)+4)%9];
        FSimMatchConfig cfg;
        cfg.RandomSeed = seed;
        cfg.RealDurationMinutes = 10;
        cfg.DifficultyTier = tier;
        cfg.Tactics[swap].Style = EPlayStyle((n+n/15)%5);
        cfg.Tactics[1-swap].Style = EPlayStyle((n/5+2+n/15)%5);
        start(w,cfg,sides.at({boards[0],clubs[0]}),sides.at({boards[1],clubs[1]}));
        w.SetSurface(field==1?.8f:0.f,field==2?.7f:0.f);
    }
};
