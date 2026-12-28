// Natural releases and matched branches at the first pre-wind pressure observation.
#include "ForecastFixture.h"
#include <cstdio>
#include <memory>
#include <cmath>
#include <cstdlib>

static float gap(const FSimMatchWorld &w, int team, Vec3 point) {
    float d = 150;
    for (auto &p : w.Players)
        if (p.Team != team && !p.bSentOff)
            d = std::min(d, (p.Pos - point).Len2D());
    return d;
}
static int outlets(const FSimMatchWorld &w, int actor) {
    int count = 0;
    auto start = w.Ball.Pos;
    for (auto &p : w.Players) {
        if (p.Team != actor / 11 || p.Index == actor || p.bSentOff || p.Profile.bIsGK)
            continue;
        auto path = p.Pos - start;
        float d = path.Len2D();
        if (d < 4 || d > 18 || gap(w, p.Team, p.Pos) < 2)
            continue;
        bool clear = true;
        for (auto &o : w.Players)
            if (o.Team != p.Team && !o.bSentOff) {
                float f = Vec3::Dot2D(o.Pos - start, path) / (d * d);
                if (f > 0 && f < 1 && (o.Pos - start - path * f).Len2D() < 1.2f)
                    clear = false;
            }
        count += clear;
    }
    return count;
}
static bool protectedCentre(const FSimMatchWorld &w, int team, int dir) {
    // An outfielder between the ball and own goal, inside the central 16m.
    for (auto &p : w.Players)
        if (p.Team == team && !p.bSentOff && !p.Profile.bIsGK && std::abs(p.Pos.Y) < 8 &&
            (w.Ball.Pos.X - p.Pos.X) * dir > 1)
            return true;
    return false;
}
struct Kick {
    int actor, type, receiver, action, offers;
    float x, y, gain, targetY, pressure, room, safety;
};
static Kick readKick(const FSimMatchWorld &w, int i, int dir) {
    const auto &p = w.Players[i];
    auto b = w.Ball.Pos;
    auto c = w.GetTacticalState().Choices[i];
    return {i,
            p.Clearance                      ? 2
            : c.Receiver >= 0 && !c.Lofted() ? 0
                                             : 1,
            c.Receiver,
            int(c.Action),
            outlets(w, i),
            b.X * dir,
            b.Y * dir,
            (c.Target.X - b.X) * dir,
            c.Target.Y * dir,
            gap(w, p.Team, b),
            gap(w, p.Team, c.Target),
            c.Safety};
}
// Optional observation only. Keep chapter 50 CSV columns and the simulation RNG unchanged.
static std::ofstream trace;
static void observe(FSimMatchWorld w, int key, int tick, int mode, int actor, int prior, Kick k = {}) {
#ifdef YF_BUILDOUT_REVIEW
    // 0/1/2 at first pressure, 3/4 at clearance decision, 5/6 at historical pressure.
    constexpr int stage[] = {2, 3, 4, 2, 4, 2, 4};
    if (mode >= 0)
        w.BuildoutReview = stage[mode];
#endif
    int t = actor / 11, dir = t ? -w.HomeAttackDir : w.HomeAttackDir;
    const auto &a = w.Players[actor].Profile;
    const int style = int(w.Config.Tactics[t].Style);
    const float skill = (a.ShortPass + a.Vision + a.BallControl) / 3.f;
    const bool record = trace.is_open() && mode == -1 && k.pressure < 3;
    auto logFrame = [&](int step, const char *event) {
        if (!record) return;
        int central = 0, behind = 0;
        float nearest = 100;
        for (auto &p : w.Players) if (p.Team == t && !p.Profile.bIsGK && !p.bSentOff) {
            if ((w.Ball.Pos.X-p.Pos.X)*dir <= 1) continue;
            ++behind;
            central += std::abs(p.Pos.Y)<8;
            nearest = std::min(nearest, std::abs(p.Pos.Y));
        }
        trace << key << ',' << tick << ',' << t << ',' << step << ',' << event << ','
              << w.MatchMinutes << ',' << (t?-1:1)*(w.HomeGoals-w.AwayGoals) << ','
              << int(w.Coaches[t].Move) << ',' << int(w.Coaches[1-t].Move) << ','
              << w.Ball.Pos.X*dir << ',' << w.Ball.Pos.Y*dir << ',' << behind << ',' << central
              << ',' << nearest << ',' << w.GetTacticalState().Control.Holder << '\n';
    };
    logFrame(0, "kick");
    bool chain = true;
    int release = mode < 0 ? 0 : -1, first = -1, stable = -1, when = -1, dead = -1, shot = -1, loss = -1,
        exposed = -1, third = -1, second = -1;
    float net = -1, progress = 0;
    if (mode >= 0)
        k = readKick(w, actor, dir);
    for (int n = 0; n <= 240; ++n) {
        if (n || mode >= 0) {
            int i = w.Ball.OwnerIdx;
            const auto &p = w.Players[i < 0 ? 0 : i];
            bool kick = i >= 0 && i / 11 == t && !p.Profile.bIsGK && p.WindTicks > 0 && p.StrikeType != 3 &&
                        p.StrikeRestart == ESetPieceType::None;
            unsigned serial = p.StrikeSerial;
            Kick next{};
            if (kick && release < 0 && n <= 90 && loss < 0)
                next = readKick(w, i, dir);
            w.Step(SimFixedDt, {});
            if (kick && p.StrikeSerial != serial && loss < 0) {
                if (release < 0 && n <= 90) {
                    release = n;
                    k = next;
                } else if (release >= 0 && chain && second < 0 && stable == i && i != k.actor)
                    second = i;
                else
                    chain = false;
            }
        }
        if (shot < 0 && w.TeamStats[1 - t].Shots > prior)
            { shot = n; logFrame(n, "shot"); }
        if (w.Phase != EMatchPhase::LivePlay) {
            dead = n;
            break;
        }
        const auto &c = w.GetTacticalState().Control;
        if (c.Stable && c.Holder >= 0 && c.Holder / 11 != t && loss < 0)
            { loss = n; logFrame(n, "loss"); }
        if (loss >= 0 && n == loss + 30 && w.GetTacticalState().Possession == 1 - t)
            { exposed = !protectedCentre(w, t, dir); logFrame(n, "cover"); }
        if (release < 0)
            continue;
        if (first < 0 && c.Holder >= 0)
            first = c.Holder;
        if (!c.Stable || c.Holder < 0)
            continue;
        if (stable < 0) {
            stable = c.Holder;
            when = n - release;
            net = std::hypot(PitchHalfX + w.Ball.Pos.X * dir, w.Ball.Pos.Y);
            progress = w.Ball.Pos.X * dir - k.x;
        } else if (chain && loss < 0 && c.Holder != stable) {
            if (second >= 0 && c.Holder != k.actor)
                third = c.Holder;
            chain = false;
        }
    }
    printf("%d,%.2f,", style, skill);
    printf("%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%.3f,%.3f,%.3f,%.3f,%.6f,%.3f,%.4f,%d,%d,%d,%.3f,%.3f,%d,%d,%d,%d,%"
           "d,%d\n",
           key, tick, mode, t, release, k.actor, k.type, k.receiver, k.action, k.offers, k.x, k.y, k.gain,
           k.targetY, k.pressure, k.room, k.safety, first, stable, when, net, progress, second, third, loss,
           exposed, shot, dead);
}
// A separate factorial check. The focal club alone changes its passing
// attributes and style. Pair each cell with its reversed fixture.
static int styleFixture(FSimMatchWorld &w, const Squads &teams, int g) {
    const int block = g / 20, style = g / 4 % 5, boost = g / 2 % 2, swap = g % 2;
    const int clubs[] = {100, 101, 173, 109, 108, 102};
    const int board[] = {433, 4231, 352, 442};
    auto focal = teams.at({board[block], clubs[block]});
    const auto &other = teams.at({board[(block + 1) % 4], clubs[(block + 3) % 6]});
    if (boost)
        for (size_t i = 1; i < focal.players.size(); ++i) {
            auto &p = focal.players[i];
            p.ShortPass += 15;
            p.Vision += 15;
            p.BallControl += 15;
        }
    FSimMatchConfig cfg;
    cfg.RandomSeed = 9350003 + 13649 * block;
    cfg.RealDurationMinutes = 6;
    cfg.DifficultyTier = 3;
    cfg.Tactics[swap].Style = EPlayStyle(style);
    cfg.Tactics[1 - swap].Style = EPlayStyle::Balanced;
    start(w, cfg, swap ? other : focal, swap ? focal : other);
    return g;
}

int main(int argc, char **argv) {
    assert(argc >= 3);
    if (const char *path = std::getenv("YF_COACH_TRACE")) {
        trace.open(path);
        assert(trace);
        trace << "key,tick,team,step,event,minute,margin,move,rival,x,y,behind,central,minAbsY,holder\n";
    }
    auto teams = load(argv[1]);
#ifdef YF_BUILDOUT_REVIEW
    // Recreate the pre-chapter-50 world before branching at the published
    // pressure ticks. Resolve all player actions normally in both branches.
    if (argc == 5) {
        std::ifstream input(argv[4]);
        assert(input);
        int key, tick, previous = -1, n = 0;
        FSimMatchWorld w;
        while (input >> key >> tick) {
            if (previous != key) {
                const bool reversed = key >= 5013377;
                const int offset = key - (reversed ? 5013377 : 821917);
                const int game = reversed ? 2 * (offset / 13649) + offset % 13649 : offset / 13649;
                w = FSimMatchWorld{};
                const int actual = forecastFixture(w, teams, game, reversed);
                assert(actual == key);
                w.BuildoutReview = 0;
                previous = key;
                n = 0;
            }
            assert(tick > n && tick < 100000);
            while (n + 1 < tick) {
                w.Step(SimFixedDt, {});
                ++n;
            }
            const int i = w.Ball.OwnerIdx;
            assert(i >= 0);
            for (int m : {5, 6})
                observe(w, key, tick, m, i, w.TeamStats[1 - i / 11].Shots);
        }
        return 0;
    }
#endif
    const bool fresh = std::string(argv[2]) == "fresh";
    const bool uncoached = std::string(argv[2]) == "base-main" || std::string(argv[2]) == "base-hold";
    const bool hold = fresh || std::string(argv[2]) == "hold" || std::string(argv[2]) == "base-hold";
    const bool styles = std::string(argv[2]) == "styles";
    int games = argc > 3 ? atoi(argv[3]) : styles ? 80 : hold ? 24 : 108;
    assert(!styles || (games > 0 && games <= 80));
    puts("style,skill,key,tick,mode,team,release,actor,type,receiver,action,offers,x,y,gain,targetY,pressure,room,safety,"
         "first,stable,when,net,progress,second,third,loss,exposed,shot,dead");
    for (int g = 0; g < games; g++) {
        FSimMatchWorld w;
        int key = styles ? styleFixture(w, teams, g) : forecastFixture(w, teams, g, hold, nullptr, fresh ? 6000000 : 0);
        if (uncoached) {
            w.Config.bAdaptiveCoach = false;
            // Only base-main and base-hold target the archived chapter 51 data.
            // The same observer must compile against earlier match cores.
            [](auto& cfg) {
                if constexpr (requires { cfg.bContextualPlay; }) cfg.bContextualPlay = false;
            }(w.Config);
        }
        int last = -1, n = 0;
#ifdef YF_BUILDOUT_REVIEW
        w.BuildoutReview = 2;
        auto decision = std::make_unique<FSimMatchWorld>();
        int decisionTick = -1;
#endif
        while (w.Phase != EMatchPhase::FullTime && ++n < 100000) {
            int i = w.Ball.OwnerIdx;
            const auto &p = w.Players[i < 0 ? 0 : i];
            int t = p.Team, dir = t ? -w.HomeAttackDir : w.HomeAttackDir;
            bool deep =
                w.Phase == EMatchPhase::LivePlay && i >= 0 && !p.Profile.bIsGK && w.Ball.Pos.X * dir < -30;
            if (!deep || i != last)
                last = -1;
            int prior = w.TeamStats[1 - t].Shots;
            if (!styles && deep && !p.WindTicks && last < 0 && gap(w, t, w.Ball.Pos) < 3 &&
                w.GetTacticalState().Possession == t) {
                last = i;
                observe(w, key, n, 0, i, prior);
#ifdef YF_BUILDOUT_REVIEW
                observe(w, key, n, 1, i, prior);
                observe(w, key, n, 2, i, prior);
#endif
            }
            bool kick =
                deep && p.WindTicks > 0 && p.StrikeType != 3 && p.StrikeRestart == ESetPieceType::None;
#ifdef YF_BUILDOUT_REVIEW
            if (!styles && i >= 0 && !p.Profile.bIsGK && !p.WindTicks && p.DecisionTimer <= SimFixedDt &&
                w.Phase == EMatchPhase::LivePlay && w.Ball.Pos.X * dir < -26) {
                *decision = w;
                decisionTick = n;
            }
#endif
            auto serial = p.StrikeSerial;
            Kick k{};
            if (kick)
                k = readKick(w, i, dir);
            w.Step(SimFixedDt, {});
            if (kick && serial != p.StrikeSerial && (!styles || t == g % 2)) {
                observe(w, key, n, -1, i, prior, k);
#ifdef YF_BUILDOUT_REVIEW
                if (k.type == 2 && decisionTick > 0 && n - decisionTick < 90 && decision->Ball.OwnerIdx == i) {
                    // Re-run the last decision, keeping the original wind-up and RNG.
                    observe(*decision, key, decisionTick, 3, i, prior);
                    observe(*decision, key, decisionTick, 4, i, prior);
                }
#endif
            }
        }
        assert(w.Phase == EMatchPhase::FullTime && w.MatchMinutes == 90);
        fflush(stdout);
    }
}
