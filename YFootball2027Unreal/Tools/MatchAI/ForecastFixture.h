#pragma once
#include "Fixtures.h"
// Holdout pairs keep the RNG seed, pitch and difficulty, reversing clubs and tactics.
inline int forecastFixture(FSimMatchWorld &w, const Squads &teams, int game, bool hold, int *formations = nullptr,
                           int seedOffset = 0) {
    const bool swap = hold && game % 2;
    const int i = hold ? game / 2 : game;
    const int clubs[] = {100, 101, 173, 109, 108, 102};
    const int boards[] = {433, 4123, 4213, 4231, 4222, 442, 352, 343, 532};
    const int seed = seedOffset + (hold ? 5013377 + i * 13649 : 821917 + i * 13649);
    FSimMatchConfig cfg;
    cfg.RandomSeed = seed;
    cfg.RealDurationMinutes = hold ? 10 : 6;
    cfg.DifficultyTier = (i / 3) % 7;
    cfg.Tactics[0].Style = EPlayStyle(i % 4);
    cfg.Tactics[1].Style = EPlayStyle((i / 4 + 1) % 4);

    const int homeBoard = boards[i % 9], awayBoard = boards[(i / 9 + i + 3) % 9];
    if (formations) {
        formations[swap] = homeBoard;
        formations[!swap] = awayBoard;
    }
    const auto &home = teams.at({homeBoard, clubs[i % 6]});
    const auto &away = teams.at({awayBoard, clubs[(i % 6 + 3) % 6]});
    if (swap)
        std::swap(cfg.Tactics[0], cfg.Tactics[1]);
    start(w, cfg, swap ? away : home, swap ? home : away);
    const int weather = (i / 9) % 3;
    w.SetSurface(weather == 1 ? .8f : 0, weather == 2 ? .7f : 0);
    return seed + int(swap); // unique file key, not the swap's RNG seed
}
