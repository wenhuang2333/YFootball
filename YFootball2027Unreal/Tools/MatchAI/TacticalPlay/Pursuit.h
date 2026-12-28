#pragma once
// Read-only. A new ball event (including a bounce), foot contact or dead
// ball always breaks the observation. Keep true ETA changes separately from
// switches by players who can only close down, not intercept the flight.
struct Pursuit
{
    struct Track
    {
        int previous = -1, first = -1, next = -1, since = 0;
        bool chasing = false;
        float x = 0, y = 0;
    } side[2];
    void observe(const FSimMatchWorld &w, FILE *csv, int key, int tick, uint64_t before)
    {
        const auto &state = w.GetTacticalState();
        const auto &r = state.Control;
        for (int team = 0; team < 2; ++team)
        {
            auto &a = side[team];
            const auto &b = state.Team[team];
            const auto &claim = r.Claim[team];
            if (w.Phase != EMatchPhase::LivePlay || r.Holder >= 0 || w.Ball.OwnerIdx >= 0 || b.Chaser < 0 ||
                w.BallEventSerial() != before)
            {
                a = {};
                continue;
            }
            if (a.first < 0)
            {
                a.first = b.Chaser;
                a.since = tick;
                a.next = b.Second;
                a.chasing = claim.ClosingOnly;
                a.x = b.ChasePoint.X;
                a.y = b.ChasePoint.Y;
            }
            else if (a.first != b.Chaser)
            {
                int reversal = a.previous == b.Chaser && tick - a.since <= 12;
                const auto &p = w.Players[b.Chaser];
                const auto &q = w.Players[a.first];
                auto oldTarget = Vec3(a.x, a.y, 0);
                std::fprintf(csv, "%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%.3f,%.2f,%.2f,%.2f,%.2f\n", key, tick,
                             team, int(r.Kind), a.previous, a.first, b.Chaser, a.next, b.Second, int(a.chasing),
                             int(claim.ClosingOnly), tick - a.since, reversal, int(r.Contested), claim.ContactSec,
                             (oldTarget - b.ChasePoint).Len2D(), (q.Pos - w.Ball.Pos).Len2D(),
                             (p.Pos - w.Ball.Pos).Len2D(), (p.Pos - q.Pos).Len2D());
                a.previous = a.first;
                a.since = tick;
                a.first = b.Chaser;
                a.next = b.Second;
                a.chasing = claim.ClosingOnly;
            }
            else
                a.chasing = claim.ClosingOnly;
            a.x = b.ChasePoint.X;
            a.y = b.ChasePoint.Y;
        }
    }
};

// A tackle statistic and a change of possession need not happen together.
// Use the same post-step sample on old versions without a tackle contact event.
struct Recoveries
{
    int counted[2]{};
    struct Entry
    {
        int team, tick, actor, event, holder;
        float x, y;
    };
    std::vector<Entry> open;
    void observe(const FSimMatchWorld &w, FILE *csv, int key, int tick, uint64_t before)
    {
        for (int t = 0; t < 2; ++t)
        {
            const int total = w.TeamStats[t].Tackles;
            assert(total >= counted[t]);
            if (total == counted[t]) continue;
            int actor = -1, event = 0;
            for (auto i = before + 1; i <= w.BallEventSerial(); ++i)
            {
                const auto *e = w.BallEventAt(i);
                assert(e);
                if (e->Actor >= 0 && e->Actor / 11 == t &&
                    (e->Kind == Kind::DuelSqueeze || e->Kind == Kind::GroundTouch))
                {
                    actor = e->Actor;
                    event = int(e->Kind);
                }
            }
            const float dir = t ? -w.HomeAttackDir : w.HomeAttackDir;
            while (counted[t] < total)
            {
                open.push_back({t, tick, actor, event, w.Ball.OwnerIdx, dir * w.Ball.Pos.X, dir * w.Ball.Pos.Y});
                counted[t]++;
            }
        }
        const auto &r = w.GetTacticalState().Control;
        const bool dead = w.Phase != Phase::LivePlay;
        const int stable = !dead && r.Stable && r.Holder == w.Ball.OwnerIdx ? r.Holder : -1;
        for (auto it = open.begin(); it != open.end();)
        {
            const auto &e = *it;
            if (dead || stable >= 0 || tick >= e.tick + 120)
            {
                std::fprintf(csv, "%d,%d,%d,%d,%d,%d,%.2f,%.2f,%d,%d,%d\n", key, e.tick, e.team, e.actor, e.event,
                             e.holder, e.x, e.y, stable, tick - e.tick, int(dead));
                it = open.erase(it);
            }
            else
                ++it;
        }
    }
};

// Count changes of steering target rather than assuming a player's body
// instantaneously reverses. The same observation runs in both match builds.
struct DistantRuns
{
    struct Turn
    {
        int start = 0, possession = -1;
        Vec3 first, reverse;
        float distance = 0, jump = 0;
    };
    struct Athlete
    {
        Turn pending;
        Vec3 previous;
        bool active = false, checked = false;
    };
    Athlete history[22]{};
    void observe(const FSimMatchWorld &w, FILE *csv, int key, int tick)
    {
        const auto &state = w.GetTacticalState();
        const auto active = [](const auto &s, int index, unsigned now)
        {
            if constexpr (requires { s.CheckRunUntil; }) return s.CheckRunUntil[index] > now;
            return false;
        };
        for (const auto &p : w.Players)
        {
            if (p.Profile.bIsGK) continue;
            const int i = p.Index;
            auto &h = history[i];
            if (w.Phase != Phase::LivePlay || p.bSentOff || i == w.Ball.OwnerIdx || p.WindTicks || p.StunTimer > 0)
            {
                h = {};
                continue;
            }
            const Vec3 newer = p.CachedAITarget, prior = h.previous;
            const bool then = h.active, checking = active(state, i, w.WorldStep());
            h.previous = newer;
            h.active = true;
            if (checking && !h.checked)
            {
                std::fprintf(csv, "%d,%d,%d,%d,1,0,%.2f,%.2f\n", key, tick, p.Team, i, (p.Pos - w.Ball.Pos).Len2D(),
                             (state.Orders[i].Target - p.Pos).Len2D());
            }
            h.checked = checking;
            auto &a = h.pending;
            if (a.start && (tick - a.start > 15 || a.possession != state.Possession)) a = {};
            if (!then || (!a.start && newer.X == prior.X && newer.Y == prior.Y)) continue;
            const auto D = newer - p.Pos;
            if (Vec3::Dot2D(D, D) < 6.25f) continue;
            if (a.start)
            {
                const auto E = D.Norm2D();
                if (Vec3::Dot2D(a.first, E) > .75f && Vec3::Dot2D(a.reverse, E) < -.55f)
                {
                    std::fprintf(csv, "%d,%d,%d,%d,2,%d,%.2f,%.2f\n", key, a.start, p.Team, i, tick - a.start,
                                 a.distance, a.jump);
                    a = {};
                }
            }
            const Vec3 old = prior - p.Pos, gap = p.Pos - w.Ball.Pos;
            if (a.start || Vec3::Dot2D(gap, gap) < 196.f || Vec3::Dot2D(old, old) < 6.25f ||
                Vec3::Dot2D(p.Vel, p.Vel) < 2.1025f || Vec3::Dot2D(old, D) >= 0.f)
                continue;
            const auto first = old.Norm2D(), next = D.Norm2D();
            if (Vec3::Dot2D(first, next) < -.55f)
                a = {tick, state.Possession, first, next, gap.Len2D(), (prior - newer).Len2D()};
        }
    }
};
