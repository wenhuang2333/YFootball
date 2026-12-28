#pragma once
// Measure outcomes, never feed them back into Play. A subsequent first
// touch, stable control and an attacking shot are three different events.
struct Passage
{
    int key, begin, team, rest, action, from, target;
    float dir, x, y, targetX, targetY, length, speed, height, pressure, room;
    int guards, wide;
    int event = 0, actor = -1, contact = -1, stable = -1, after = -1;
    float where = 0, across = 0;
    int exposure = -1, against = -1, forUs = -1, goal = -1;
};
struct Sequences
{
    FILE *passes;
    FILE *stills;
    int key, stationary = 0;
    Vec3 stillAt{};
    int last = -1, home = -1, away = -1;
    float nearby = 0;
    std::vector<Passage> open;
    Sequences(FILE *p, FILE *s, int k) : passes(p), stills(s), key(k) { open.reserve(8); }
    static float gap(const FSimMatchWorld &w, Vec3 at, int team)
    {
        float best = 99;
        for (const auto &p : w.Players)
            if (!p.bSentOff && (team < 0 || p.Team != team)) best = std::min(best, (p.Pos - at).Len2D());
        return best;
    }
    void ball(const FSimMatchWorld &w, int tick, const FBallEvent &e, bool launch, bool shot, int restart)
    {
        const int a = e.Actor, side = a < 0 ? -1 : a / 11;
        for (auto &p : open)
        {
            if (!p.event && e.Kind != Kind::GroundBounce && e.Kind != Kind::PostOrBar)
            {
                p.event = int(e.Kind);
                p.actor = a;
                p.contact = tick - p.begin;
            }
            if (shot)
            {
                int &shotTime = side == p.team ? p.forUs : p.against;
                if (shotTime < 0) shotTime = tick - p.begin;
            }
            if (e.Kind == Kind::GoalLineCross && p.goal < 0 && e.Position.X * p.dir < 0) p.goal = tick - p.begin;
        }
        if (!launch || shot || a < 0) return;
        const auto &state = w.GetTacticalState();
        const auto &c = state.Choices[a];
        const auto &plan = state.Team[side];
        const float dir = side ? -float(w.HomeAttackDir) : float(w.HomeAttackDir);
        const float x = e.Position.X * dir;
        int guard = 0, wide = 0;
        for (auto &q : w.Players)
            if (q.Team == side && q.Slot && !q.bSentOff && q.Index != a)
            {
                guard += q.Pos.X * dir < x - 5.f && std::fabs(q.Pos.Y) < 16.f;
                wide += q.Pos.Y * e.Position.Y < 0.f && std::fabs(q.Pos.Y) > 18.f;
            }
        const bool pass = e.Kind != Kind::KickClear && plan.Passer == a;
        const Vec3 aim = pass ? plan.Destination : c.Target;
        const int to = pass ? plan.Receiver : c.Receiver;
        open.push_back({key, tick, side, restart, int(c.Action), a, to, dir, x, e.Position.Y * dir, aim.X * dir,
                        aim.Y * dir, (aim - e.Position).Len2D(), e.PostVel.Len2D(), e.PostVel.Z,
                        gap(w, e.Position, side), to < 0 ? 99 : gap(w, w.Players[to].Pos, side), guard, wide});
    }
    void finish(Passage p, int tick)
    {
        std::fprintf(passes,
                     "%d,%d,%d,%d,%d,%d,%d,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%d,%d,%d,%d,%d,%d,%d,%.2f,%.2f,"
                     "%d,%d,%d,%d,%d\n",
                     p.key, p.begin, p.team, p.rest, p.action, p.from, p.target, p.x, p.y, p.targetX, p.targetY,
                     p.length, p.speed, p.height, p.pressure, p.room, p.guards, p.wide, p.event, p.actor, p.contact,
                     p.stable, p.after, p.where, p.across, p.exposure, p.against, p.forUs, p.goal, tick - p.begin);
    }
    void update(const FSimMatchWorld &w, int tick)
    {
        const bool live = w.Phase == Phase::LivePlay;
        const auto &state = w.GetTacticalState();
        const auto &c = state.Control;
        const auto &b = w.Ball;
        if (live && b.OwnerIdx < 0 && b.Vel.Len2D() < .15f && b.Pos.Z <= BallRadius + .02f)
        {
            if (!stationary)
            {
                stillAt = b.Pos;
                last = b.LastTouchPlayerIdx;
                nearby = gap(w, b.Pos, -1);
                home = state.Team[0].Chaser;
                away = state.Team[1].Chaser;
            }
            ++stationary;
        }
        else
        {
            if (stationary >= 24)
                std::fprintf(stills, "%d,%d,%d,%.2f,%.2f,%d,%.2f,%d,%d,%d,%d\n", key, tick - stationary, stationary,
                             stillAt.X, stillAt.Y, last, nearby, home, away, b.OwnerIdx, int(w.Phase));
            stationary = 0;
        }
        auto it = open.begin();
        while (it != open.end())
        {
            auto &p = *it;
            int dt = tick - p.begin;
            if (live && dt > 0 && c.Stable && c.Holder >= 0)
            {
                if (p.stable < 0)
                {
                    p.stable = c.Holder;
                    p.after = dt;
                    p.where = b.Pos.X * p.dir;
                    p.across = b.Pos.Y * p.dir;
                }
                if (c.Holder / 11 != p.team && b.Pos.X * p.dir <= -PitchHalfX + 23.f && p.exposure < 0) p.exposure = dt;
            }
            if (!live || dt >= 240)
            {
                finish(p, tick);
                it = open.erase(it);
            }
            else
                ++it;
        }
    }
};
