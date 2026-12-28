// Branch from the tick BEFORE each signal. The main match never consumes a branch result.
#include "ForecastFixture.h"
#include <cstdio>
#include <algorithm>
#include <sstream>
#ifndef YF_TRANSITION_REVIEW
#error Build both translation units with -DYF_TRANSITION_REVIEW for paired replay
#endif

struct Event {
    int signal, closed, winner, call;
};
// Sample only the baseline cohort. No observation is passed into the solver.
static unsigned observe(FSimMatchWorld w, int key, Event e, int mode, unsigned cohort = 0,
                        FILE *trace = nullptr, bool live = false) {
    w.TransitionReview = mode;
    w.BuildoutReview = mode == 2 ? 4 : 0;
    const auto old = w.GetTacticalState();
    const auto startPlayers = w.Players;
    const int side = old.Possession;
    const int shots[] = {w.HomeShots, w.AwayShots};
    const int goals[] = {w.HomeGoals, w.AwayGoals};
    const auto ball = w.Ball.Pos;
    const int dir = w.HomeAttackDir * (side == 0 ? 1 : -1);
    std::array<FAssignment, 22> signal{};
    bool turn[22]{}, brake[22]{}, flip[22]{}, back[22]{};
    float progress[22]{};
    int winner = -1, close = -1, lost = 0, stop = 0, call = -1, near = 0, changed = 0;
    float contact = 0, other = 0, control = 0, speed = 0;
    int firstPass = 0;
    struct Sample {
        float x, y, along;
        int job;
    };
    Sample paths[22][32]{};
    int last = 0;
    for (int i = 0; i < 22; i++) {
        const auto &p = startPlayers[i];
        paths[i][0] = {p.Pos.X, p.Pos.Y, p.Vel.Len2D(), int(old.Orders[i].Job)};
    }
    for (int n = 0; n <= 120; ++n) {
        w.Step(SimFixedDt, {});
        if (w.Phase != EMatchPhase::LivePlay) {
            stop = 1;
            break;
        }
        const auto &a = w.GetTacticalState();
        const auto &r = a.Control;
        if (!n) {
            signal = a.Orders;
            call = r.Advantage;

            near = r.NearReception;
            const int t = e.call;
            contact = r.Claim[t].ContactSec;
            other = r.Claim[1 - t].ContactSec;
            control = r.Claim[t].ControlSec;
            speed = w.Ball.Vel.Len2D();
        }
        if (close >= 0 && !firstPass && winner >= 0 && a.Possession == winner && a.Team[winner].Passer >= 0 &&
            a.Team[winner].PassAge <= SimFixedDt && w.Ball.OwnerIdx == a.Team[winner].Passer)
            firstPass =
                (a.Team[winner].Destination.X - w.Ball.Pos.X) * (winner ? -1 : 1) * w.HomeAttackDir > 1.f
                    ? 1
                    : -1;
        if (a.Possession != side)
            lost = 1;
        for (int i = 0; i < 22; i++) {
            const auto &p = startPlayers[i];
            const auto &now = w.Players[i];
            const auto v = p.Vel.Norm2D();
            if (n == e.closed - e.signal)
                back[i] = old.Orders[i].Job != signal[i].Job && old.Orders[i].Job == a.Orders[i].Job;
            if (n > 30)
                continue;
            const float along = Vec3::Dot2D(v, now.Vel);
            last = n + 1;
            paths[i][last] = {now.Pos.X, now.Pos.Y, along, int(a.Orders[i].Job)};
            if (p.Vel.Len2D() < 2.f)
                continue;
            if (!n)
                flip[i] = Vec3::Dot2D(v, signal[i].Target - p.Pos) < -1.f;
            if (n <= e.closed - e.signal && along < p.Vel.Len2D() - 1.f)
                brake[i] = true;
            if (along < -1.f)
                turn[i] = true;
            progress[i] = Vec3::Dot2D(v, now.Pos - p.Pos);
        }
        if (close < 0 && r.Stable) {
            winner = r.Holder / 11;
            close = n;
        }
        if (n == e.closed - e.signal)
            changed = lost;
    }
    if (!mode || live)
        assert(close == e.closed - e.signal && winner == e.winner && call == e.call);
    int count = 0, reverse = 0, slow = 0, against = 0, far = 0, farTurn = 0;
    float meters = 0, carry = 0;
    int fixedSlow = 0, fixedTurn = 0, fixedFlip = 0;
    for (int i = 0; i < 22; i++) {
        if ((!mode || live) && back[i])
            cohort |= 1u << i;
        if (cohort & (1u << i)) {
            if (trace && mode != 1) {
                for (int n = 0; n <= last; n++) {
                    const auto &s = paths[i][n];
                    fprintf(trace, "%d,%d,%d,%d,%d,%.3f,%.3f,%.3f,%d\n", key, e.signal, mode, i, n - 1, s.x,
                            s.y, s.along, s.job);
                }
            }
            fixedSlow += brake[i];
            fixedTurn += turn[i];
            fixedFlip += flip[i];
            carry += progress[i];
        }
        if (back[i]) {
            count++;
            reverse += turn[i];
            slow += brake[i];
            against += flip[i];
        }
        if (i % 11 && (startPlayers[i].Pos - ball).Len2D() > 12 && startPlayers[i].Vel.Len2D() >= 2) {
            far += flip[i];
            farTurn += turn[i];
            meters += progress[i];
        }
    }
    printf("%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%.4f,%d,%d,%d,%d,%.3f,%.3f,%.3f,%.3f,%.3f,%"
           "d,%d,%d,%.4f,%d,%u\n",
           key, e.signal, mode, side, call, near, winner, close, changed, count, against, slow, reverse, far,
           farTurn, lost, stop, w.HomeShots - shots[0], meters, w.AwayShots - shots[1],
           w.HomeGoals - goals[0], w.AwayGoals - goals[1], e.winner, (w.Ball.Pos.X - ball.X) * dir, contact,
           other, control, speed, fixedSlow, fixedTurn, fixedFlip, carry, firstPass, cohort);
    return cohort;
}
int main(int argc, char **argv) {
    assert(argc == 5 || argc == 6);
    FILE *trace = nullptr;
    std::ofstream longRead(argv[4]);
    longRead << "key,signal,delay,original,adjusted,refWinner,near\n";
    if (argc == 6) {
        trace = fopen(argv[5], "w");
        assert(trace);
        fprintf(trace, "key,signal,mode,slot,offset,x,y,along,task\n");
    }
    auto teams = load(argv[1]);
    std::ifstream file(argv[2]);
    assert(file);
    std::string row;
    std::map<int, std::map<int, Event>> events;
    while (getline(file, row)) {
        std::replace(row.begin(), row.end(), ',', ' ');
        std::istringstream in(row);
        int key, opened, holder, last, edge;
        std::string kind;
        Event e{};
        if (in >> key >> kind >> opened >> holder >> last >> edge >> e.signal >> e.call >> e.closed >>
                e.winner &&
            kind == "ground" && e.call >= 0 && e.winner >= 0)
            events[key][e.signal] = e;
    }
    assert(!events.empty());
    puts("key,signal,mode,side,call,near,winner,delay,changed,back,against,slow,reverse,farAgainst,farTurn,"
         "lost,stop,homeShots,meters,awayShots,homeGoals,awayGoals,refWinner,dx,contact,other,control,speed,"
         "fixedSlow,fixedTurn,fixedFlip,carry,firstPass,mask");
    const std::string run(argv[3]);
    const bool live = run == "live" || run == "live-holdout";
    const bool hold = run == "holdout" || run == "live-holdout";
    for (int game = 0; game < (hold ? 24 : 108); game++) {
        FSimMatchWorld w;
        int key = forecastFixture(w, teams, game, hold);
        // Signals from the new clock must come from the same unmodified match.
        w.TransitionReview = live ? 2 : 0;
        w.BuildoutReview = live ? 4 : 0;
        int tick = 1;
        for (auto [step, e] : events[key]) {
            while (tick < step) {
                w.Step(SimFixedDt, {});
                tick++;
            }
            if (e.closed - e.signal >= 15) {
                // Compare only the first read against the original outcome.
                // Later decisions are not part of this one-tick diagnostic.
                auto branch = w;
                branch.TransitionReview = 2;
                branch.BuildoutReview = 4;
                branch.Step(SimFixedDt, {});
                const auto &r = branch.GetTacticalState().Control;
                if (live) assert(r.Advantage == e.call);
                longRead << key << ',' << step << ',' << e.closed - step << ',' << e.call << ','
                         << r.Advantage << ',' << e.winner << ',' << r.NearReception << '\n';
                continue;
            }
            if (live) {
                observe(w, key, e, 2, 0, nullptr, true);
                continue;
            }
            auto mask = observe(w, key, e, 0, 0, trace);
            observe(w, key, e, 1, mask);
            observe(w, key, e, 2, mask, trace);
        }
        events.erase(key);
        fflush(stdout);
    }
    assert(events.empty());
    longRead.close();
    if (!longRead) return 1;
    if (trace && fclose(trace) != 0)
        return 1;
}
