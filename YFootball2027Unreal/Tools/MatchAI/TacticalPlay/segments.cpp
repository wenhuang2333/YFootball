// Re-run the chosen matches from kickoff using the same fixture and seed.
// Emit the live state every tick without changing controls or random draws.
#include "ForecastFixture.h"
#ifdef YF_AREA_GRID
#include "BoxFixture.h"
#endif
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <string>
#include <vector>
// Old review inputs predate temporary treatment off the pitch.
template<class Player>
static bool absentFromPlay(const Player& p)
{
    if constexpr (requires { p.Unavailable(); }) return p.Unavailable();
    else return p.bSentOff;
}

struct ClipWindow
{
    int number, at, start, end;
    FILE *out;
    int count = 0;
    bool anchor = false;
};
static int cm(float v)
{
    return int(std::round(v * 100.f));
}

static void frame(const FSimMatchWorld &w, FILE *out, int t, uint64_t cursor, unsigned choice)
{
    const auto &ai = w.GetTacticalState();
    const auto &r = ai.Control;
    const auto &b = w.Ball;
    std::fprintf(out, "[%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,[", t, cm(w.MatchMinutes),
                 int(w.Phase), int(w.SetPieceType), w.HomeGoals, w.AwayGoals, w.HomeAttackDir, cm(b.Pos.X), cm(b.Pos.Y),
                 cm(b.Pos.Z), b.OwnerIdx, b.LastTouchPlayerIdx, cm(b.Vel.Len()), int(r.Kind), int(r.Stable),
                 int(r.Contested), r.Advantage, cm(r.HomeShare), ai.Possession, cm(ai.Transition), cm(r.Point.X),
                 cm(r.Point.Y));
    for (int k = 0; k < 2; k++)
    {
        const auto &p = ai.Team[k];
        const auto &claim = r.Claim[k];
        const auto &law = w.Ref.Lines[k];
        const bool kicked = law.Active && law.Step == w.WorldStep();
        const auto &look = p.Look;
        const int viewer = look.Active == w.WorldStep() + 1u ? look.Viewer : -1;
        int recent = 0;
        if (viewer >= 0)
            for (int i = 0; i < 11; ++i)
                if (look.Visible(k * 11 + i, w.WorldStep())) recent |= 1 << i;
        const int angle = int(std::round(1000.f * std::atan2(look.Direction.Y, look.Direction.X)));
        const int field = int(std::round(1000.f * std::acos(look.Cosine)));
        std::fprintf(out, "%s[%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d]",
                     k ? "," : "", int(p.Phase), p.Presser, p.Cover, p.Chaser, p.Second, p.Receiver,
                     cm(kicked ? law.Line : p.Line), cm(p.ChasePoint.X), cm(p.ChasePoint.Y), cm(claim.ContactSec),
                     int(claim.ClosingOnly), p.Scanning, p.Outlet, int(w.Coaches[k].Move), cm(p.Risk), cm(p.Press),
                     cm(p.Tempo), int(p.StepUntil), p.Sprinter, int(kicked), viewer, angle, field, int(look.Checking),
                     recent, recent & look.Behind, p.Bending);
    }
    std::fputs("],[", out);
    for (int i = 0; i < 22; ++i)
    {
        const auto &p = w.Players[i];
        const auto &o = ai.Orders[i];
        std::fprintf(out, "%s[%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d]", i ? "," : "", cm(p.Pos.X), cm(p.Pos.Y),
                     cm(p.FacingYawRad), cm(p.Vel.X), cm(p.Vel.Y), cm(o.Target.X), cm(o.Target.Y), int(o.Job),
                     o.Opponent, cm(p.Stamina), int(absentFromPlay(p)), int(p.WindTicks), cm(p.SettleTime),
                     cm(p.CachedAITarget.X), cm(p.CachedAITarget.Y), int(ai.CheckRunUntil[i] > w.WorldStep()));
    }
    std::fputs("],[", out);
    for (auto n = cursor + 1; n <= w.BallEventSerial(); ++n)
    {
        const auto *e = w.BallEventAt(n);
        assert(e);
        const auto *shot = w.ShotChainAt(e->ShotId);
        int xg = shot && shot->LaunchEventId == n ? int(std::round(shot->XG * 1000.f)) : -1;
        std::fprintf(out, "%s[%d,%d,%d,%d]", n == cursor + 1 ? "" : ",", int(e->Kind), e->Actor, int(e->KeeperClass),
                     xg);
    }
    std::fputs("],[", out);
    for (auto n = choice + 1; n <= ai.DecisionSerial; ++n)
    {
        const auto *e = w.DecisionAt(n);
        assert(e);
        const auto &c = e->Proposed;
        std::fprintf(out, "%s[%d,%d,%d,%d,%d,%d]", n == choice + 1 ? "" : ",", e->Actor, int(c.Action), c.Receiver,
                     cm(c.Target.X), cm(c.Target.Y), cm(c.Safety));
    }
    std::fputs("]]\n", out);
}

int main(int argc, char **argv)
{
    if (argc != 5) return 2;
    const auto teams = load(argv[1]);
    std::ifstream in(argv[2]);
    const int offset = std::atoi(argv[3]);
    const std::string folder = argv[4];
    std::map<int, std::vector<ClipWindow>> jobs;
    int id = 0, key = 0, focus = 0, start = 0, end = 0;
    while (in >> id >> key >> focus >> start >> end)
    {
        auto *out = std::fopen((folder + "/" + std::to_string(id) + ".jsonl").c_str(), "w");
        if (!out)
        {
            std::perror("open clip");
            return 2;
        }
        assert(start > 0 && start <= focus && end >= focus);
        jobs[key].push_back({id, focus, start, end, out});
    }
    assert(!jobs.empty() && in.eof());
    for (auto &[seed, clips] : jobs)
    {
        FSimMatchWorld w;
#ifdef YF_AREA_GRID
        const int index = seed - offset;
        const int g = index / 13649 * 2 + index % 13649;
        const int actual = BoxFixture(w,teams,g,offset,true).key;
#else
        const int index = seed - offset - 5013377;
        const int g = index / 13649 * 2 + index % 13649;
        int boards[2]{};
        const int actual = forecastFixture(w, teams, g, true, boards, offset);
#endif
        assert(seed == actual);
        const int last =
            std::max_element(clips.begin(), clips.end(), [](auto &a, auto &b) { return a.end < b.end; })->end;
        for (int t = 1; t <= last && w.Phase != EMatchPhase::FullTime; ++t)
        {
            const auto cursor = w.BallEventSerial();
            const auto choice = w.GetTacticalState().DecisionSerial;
            w.Step(SimFixedDt, {});
            for (auto &c : clips)
            {
                if (t < c.start || t > c.end) continue;
                ++c.count;
                if (t == c.at) c.anchor = w.BallEventSerial() > cursor || w.GetTacticalState().DecisionSerial > choice;
                if (t == c.at)
                    for (const auto &team : w.GetTacticalState().Team)
                        if (team.StepUntil > w.WorldStep() || team.Bending >= 0) c.anchor = true;
                if (t == c.at)
                    for (const auto until : w.GetTacticalState().CheckRunUntil)
                        if (until > w.WorldStep()) c.anchor = true;
                frame(w, c.out, t, cursor, choice);
            }
        }
        for (auto &c : clips)
        {
            assert(c.count > 0 && c.anchor);
            std::fclose(c.out);
            std::printf("clip %d key %d step %d frames %d\n", c.number, seed, c.at, c.count);
        }
    }
}
