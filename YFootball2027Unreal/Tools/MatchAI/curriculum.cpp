// Headless curriculum scenario runner for S5 (T1 -> T2 -> T3).
// Read-only consumer of FSimMatchWorld public APIs across dry/rain/snow surfaces.
#include "SimCore/SimMatchCore.h"
#include "Tools/MatchAI/Fixtures.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

using namespace YSim;

namespace
{
constexpr float kPi = 3.14159265358979323846f;

struct SurfaceSpec
{
    const char* name;
    float water;
    float snow;
};

constexpr std::array<SurfaceSpec, 3> kSurfaces = {{
    {"dry", 0.0f, 0.0f},
    {"rain", 0.8f, 0.0f},
    {"snow", 0.0f, 0.7f},
}};

enum class StageKind
{
    PassReceive,
    OneVOne,
    TwoVOne,
    ThreeVTwo,
    Outlets,
    Keeper,
    Match7v7,
    Match11v11,
};

struct StageSpec
{
    StageKind kind;
    const char* name;
    const char* setup_tag;
    int max_steps;
    bool require_full_time;
    int duration_minutes;
};

constexpr std::array<StageSpec, 8> kStages = {{
    {StageKind::PassReceive, "drill_pass_receive", "2v1_light", 600, false, 2},
    {StageKind::OneVOne, "drill_1v1", "1v1_plus_gks", 720, false, 2},
    {StageKind::TwoVOne, "drill_2v1", "2v1_plus_gks", 900, false, 2},
    {StageKind::ThreeVTwo, "drill_3v2", "3v2_plus_gks", 1080, false, 2},
    {StageKind::Outlets, "drill_outlets", "5v4_high_press", 1200, false, 2},
    {StageKind::Keeper, "drill_keeper", "1v2_keeper_shot_pressure", 1200, false, 2},
    {StageKind::Match7v7, "match_7v7", "7v7_via_4_sent_off_per_side", 45000, true, 2},
    {StageKind::Match11v11, "match_11v11", "11v11_standard", 45000, true, 2},
}};

struct RunResult
{
    const char* stage = "";
    const char* setup_tag = "";
    const char* surface = "";
    uint32_t seed = 0;
    int steps = 0;
    int clock_ticks = 0;
    int home_goals = 0;
    int away_goals = 0;
    int shots = 0;
    int passes = 0;
    int passes_completed = 0;
    uint64_t ball_events = 0;
    uint32_t decisions = 0;
    uint32_t anomaly_mask = 0;
    float ball_travel_m = 0.f;
    float max_ball_speed_mps = 0.f;
    int nan_count = 0;
    int runaway_count = 0;
    bool complete = false;
    bool passed = false;
};

bool FiniteVec3(const Vec3& v)
{
    return std::isfinite(v.X) && std::isfinite(v.Y) && std::isfinite(v.Z);
}

void ParkInactive(FSimMatchWorld& w, int idx)
{
    auto& p = w.Players[idx];
    p.bSentOff = true;
    p.Pos = {0.f, (idx < 11 ? 45.f : -45.f), 0.f};
    p.Vel = {};
}

void PlacePlayer(FSimMatchWorld& w, int idx, float x, float y, float yaw_rad)
{
    auto& p = w.Players[idx];
    p.bSentOff = false;
    p.Pos = {x, y, 0.f};
    p.Vel = {};
    p.FacingYawRad = yaw_rad;
}

void GiveBallTo(FSimMatchWorld& w, int idx)
{
    w.Ball.OwnerIdx = idx;
    w.Ball.LastTouchPlayerIdx = idx;
    w.Ball.LastTouchTeam = (idx >= 0 && idx < 11) ? 0 : 1;
    w.Ball.Pos = w.Players[idx].Pos;
    w.Ball.Pos.Z = BallRadius;
    w.Ball.Vel = {};
    w.Ball.Spin = {};
}

void ClearToBench(FSimMatchWorld& w)
{
    for (int i = 0; i < 22; ++i)
    {
        ParkInactive(w, i);
    }
}

void ConfigureStage(FSimMatchWorld& w, const StageSpec& stage)
{
    if (stage.kind == StageKind::Match11v11)
    {
        return;
    }
    if (stage.kind == StageKind::Match7v7)
    {
        // Keep SimCore's 11v11 storage invariant while running 7v7 (GK + 6 outfield/side).
        constexpr std::array<int, 4> kBenchSlots = {4, 7, 8, 10};
        for (int slot : kBenchSlots)
        {
            ParkInactive(w, slot);
            ParkInactive(w, 11 + slot);
        }
        return;
    }

    w.Phase = EMatchPhase::LivePlay;
    w.SetPieceType = ESetPieceType::None;
    w.HomeAttackDir = 1;
    ClearToBench(w);

    switch (stage.kind)
    {
    case StageKind::PassReceive:
        PlacePlayer(w, 0, -49.5f, 0.f, 0.f);
        PlacePlayer(w, 6, 4.f, 8.f, 0.f);
        PlacePlayer(w, 9, 20.f, -2.f, 0.f);
        PlacePlayer(w, 11, 50.f, 0.f, kPi);
        PlacePlayer(w, 13, 30.f, -14.f, kPi);
        GiveBallTo(w, 6);
        break;
    case StageKind::OneVOne:
        PlacePlayer(w, 0, -49.5f, 0.f, 0.f);
        PlacePlayer(w, 9, 24.f, 2.f, 0.f);
        PlacePlayer(w, 11, 50.f, 0.f, kPi);
        PlacePlayer(w, 13, 34.f, 0.f, kPi);
        GiveBallTo(w, 9);
        break;
    case StageKind::TwoVOne:
        PlacePlayer(w, 0, -49.5f, 0.f, 0.f);
        PlacePlayer(w, 9, 22.f, 6.f, 0.f);
        PlacePlayer(w, 10, 22.f, -6.f, 0.f);
        PlacePlayer(w, 11, 50.f, 0.f, kPi);
        PlacePlayer(w, 13, 34.f, 0.f, kPi);
        GiveBallTo(w, 9);
        break;
    case StageKind::ThreeVTwo:
        PlacePlayer(w, 0, -49.5f, 0.f, 0.f);
        PlacePlayer(w, 8, 18.f, 12.f, 0.f);
        PlacePlayer(w, 9, 21.f, 0.f, 0.f);
        PlacePlayer(w, 10, 18.f, -12.f, 0.f);
        PlacePlayer(w, 11, 50.f, 0.f, kPi);
        PlacePlayer(w, 12, 34.f, 6.f, kPi);
        PlacePlayer(w, 13, 34.f, -6.f, kPi);
        GiveBallTo(w, 9);
        break;
    case StageKind::Outlets:
        PlacePlayer(w, 0, -49.5f, 0.f, 0.f);
        PlacePlayer(w, 2, -39.f, 11.f, 0.f);
        PlacePlayer(w, 3, -39.f, -11.f, 0.f);
        PlacePlayer(w, 4, -29.f, -22.f, 0.f);
        PlacePlayer(w, 6, -24.f, 4.f, 0.f);
        PlacePlayer(w, 11, 50.f, 0.f, kPi);
        PlacePlayer(w, 18, -32.f, 12.f, kPi);
        PlacePlayer(w, 19, -31.f, 2.f, kPi);
        PlacePlayer(w, 20, -32.f, -10.f, kPi);
        PlacePlayer(w, 21, -22.f, -16.f, kPi);
        GiveBallTo(w, 0);
        break;
    case StageKind::Keeper:
        PlacePlayer(w, 0, -49.5f, 0.f, 0.f);
        PlacePlayer(w, 2, -35.f, -11.f, kPi);
        PlacePlayer(w, 11, 50.f, 0.f, kPi);
        PlacePlayer(w, 20, -28.f, 3.f, kPi);
        GiveBallTo(w, 20);
        break;
    case StageKind::Match7v7:
    case StageKind::Match11v11:
        break;
    }
}

bool ParseU32(const char* text, uint32_t& out)
{
    if (!text || *text < '0' || *text > '9') return false;
    errno = 0;
    char* end = nullptr;
    const unsigned long val = std::strtoul(text, &end, 10);
    if (errno || end == text || *end || val > UINT32_MAX) return false;
    out = static_cast<uint32_t>(val);
    return true;
}

bool ParseIntPos(const char* text, int& out)
{
    if (!text || *text < '0' || *text > '9') return false;
    errno = 0;
    char* end = nullptr;
    const long val = std::strtol(text, &end, 10);
    if (errno || end == text || *end || val < 1 || val > 100000) return false;
    out = static_cast<int>(val);
    return true;
}

bool ListContains(const std::string& filter, const char* name)
{
    if (filter.empty() || filter == "all") return true;
    size_t pos = 0;
    while (pos <= filter.size())
    {
        const size_t comma = filter.find(',', pos);
        const std::string tok = (comma == std::string::npos)
            ? filter.substr(pos)
            : filter.substr(pos, comma - pos);
        if (tok == name) return true;
        if (comma == std::string::npos) break;
        pos = comma + 1;
    }
    return false;
}

RunResult RunOne(const StageSpec& stage, const SurfaceSpec& surface, uint32_t seed,
                 const Squads* squads)
{
    FSimMatchConfig cfg;
    cfg.RandomSeed = seed;
    cfg.RealDurationMinutes = stage.duration_minutes;
    cfg.DifficultyTier = 2;
    cfg.bHumanControlsHome = false;

    FSimMatchWorld world;
    if (squads)
    {
        start(world, cfg, squads->at({433, 100}), squads->at({433, 101}));
    }
    else
    {
        world.Initialize(cfg, {}, {}, {}, {});
        world.bAutoResumeHalfTime = true;
    }
    world.SetSurface(surface.water, surface.snow);
    ConfigureStage(world, stage);

    RunResult res;
    res.stage = stage.name;
    res.setup_tag = stage.setup_tag;
    res.surface = surface.name;
    res.seed = seed;

    Vec3 prev_ball = world.Ball.Pos;
    while (world.Phase != EMatchPhase::FullTime && res.steps < stage.max_steps)
    {
        world.Step(SimFixedDt, {});
        ++res.steps;
        res.anomaly_mask |= world.AnomalyMask();

        if (!FiniteVec3(world.Ball.Pos) || !FiniteVec3(world.Ball.Vel))
        {
            ++res.nan_count;
            break;
        }
        if (std::fabs(world.Ball.Pos.X) > 120.f || std::fabs(world.Ball.Pos.Y) > 90.f ||
            std::fabs(world.Ball.Pos.Z) > 60.f)
        {
            ++res.runaway_count;
            break;
        }
        for (int i = 0; i < 22; ++i)
        {
            const auto& p = world.Players[i];
            if (p.bSentOff) continue;
            if (!FiniteVec3(p.Pos) || !FiniteVec3(p.Vel) || !std::isfinite(p.Stamina))
            {
                ++res.nan_count;
                break;
            }
            if (std::fabs(p.Pos.X) > 120.f || std::fabs(p.Pos.Y) > 90.f)
            {
                ++res.runaway_count;
                break;
            }
        }
        if (res.nan_count > 0 || res.runaway_count > 0) break;

        const Vec3 delta = world.Ball.Pos - prev_ball;
        const float step_dist = std::sqrt(delta.X * delta.X + delta.Y * delta.Y + delta.Z * delta.Z);
        if (step_dist < 8.f) // ignore instant kickoff/reset teleports
        {
            res.ball_travel_m += step_dist;
        }
        const float spd = std::sqrt(world.Ball.Vel.X * world.Ball.Vel.X +
                                    world.Ball.Vel.Y * world.Ball.Vel.Y +
                                    world.Ball.Vel.Z * world.Ball.Vel.Z);
        res.max_ball_speed_mps = std::max(res.max_ball_speed_mps, spd);
        prev_ball = world.Ball.Pos;
    }

    res.clock_ticks = world.Clock().Ticks;
    res.home_goals = world.HomeGoals;
    res.away_goals = world.AwayGoals;
    res.shots = world.TeamStats[0].Shots + world.TeamStats[1].Shots;
    res.passes = world.TeamStats[0].PassesAttempted + world.TeamStats[1].PassesAttempted;
    res.passes_completed = world.TeamStats[0].PassesCompleted + world.TeamStats[1].PassesCompleted;
    res.ball_events = world.BallEventSerial();
    res.decisions = world.GetTacticalState().DecisionSerial;
    res.complete = stage.require_full_time
        ? (world.Phase == EMatchPhase::FullTime)
        : (res.steps == stage.max_steps || world.Phase == EMatchPhase::FullTime ||
           world.HomeGoals + world.AwayGoals > 0);
    res.passed = (res.nan_count == 0 && res.runaway_count == 0 && res.complete);
    return res;
}

void PrintUsage(const char* prog)
{
    std::fprintf(stderr,
        "usage: %s [--rosters PATH] [--seed U32] [--seeds N] [--stages CSV|all] "
        "[--surfaces dry,rain,snow|all] [--out PATH]\n",
        prog);
}
} // namespace

int main(int argc, char** argv)
{
    std::string rosters_path;
    std::string stages_filter = "all";
    std::string surfaces_filter = "all";
    std::string out_path;
    uint32_t base_seed = 2027;
    int num_seeds = 1;

    for (int i = 1; i < argc; ++i)
    {
        if (std::strcmp(argv[i], "--rosters") == 0 && i + 1 < argc)
            rosters_path = argv[++i];
        else if (std::strcmp(argv[i], "--seed") == 0 && i + 1 < argc)
        {
            if (!ParseU32(argv[++i], base_seed)) { PrintUsage(argv[0]); return 2; }
        }
        else if (std::strcmp(argv[i], "--seeds") == 0 && i + 1 < argc)
        {
            if (!ParseIntPos(argv[++i], num_seeds)) { PrintUsage(argv[0]); return 2; }
        }
        else if (std::strcmp(argv[i], "--stages") == 0 && i + 1 < argc)
            stages_filter = argv[++i];
        else if (std::strcmp(argv[i], "--surfaces") == 0 && i + 1 < argc)
            surfaces_filter = argv[++i];
        else if (std::strcmp(argv[i], "--out") == 0 && i + 1 < argc)
            out_path = argv[++i];
        else
        {
            PrintUsage(argv[0]);
            return 2;
        }
    }

    Squads loaded_squads;
    const Squads* squads_ptr = nullptr;
    if (!rosters_path.empty())
    {
        loaded_squads = load(rosters_path.c_str());
        squads_ptr = &loaded_squads;
    }

    std::FILE* out = stdout;
    if (!out_path.empty())
    {
        out = std::fopen(out_path.c_str(), "w");
        if (!out)
        {
            std::fprintf(stderr, "failed to open output: %s\n", out_path.c_str());
            return 2;
        }
    }

    int total = 0;
    int passed = 0;
    int failed = 0;
    int total_nans = 0;
    int total_runaways = 0;
    const char* lineups_tag = squads_ptr ? "rosters_file" : "simcore_defaults";

    for (const auto& stage : kStages)
    {
        if (!ListContains(stages_filter, stage.name)) continue;
        for (const auto& surface : kSurfaces)
        {
            if (!ListContains(surfaces_filter, surface.name)) continue;
            for (int si = 0; si < num_seeds; ++si)
            {
                const uint32_t seed = base_seed + static_cast<uint32_t>(si) * 1009u;
                const RunResult r = RunOne(stage, surface, seed, squads_ptr);
                ++total;
                if (r.passed) ++passed; else ++failed;
                total_nans += r.nan_count;
                total_runaways += r.runaway_count;

                std::fprintf(out,
                    "{\"kind\":\"curriculum_run\",\"stage\":\"%s\",\"setup\":\"%s\","
                    "\"surface\":\"%s\",\"water\":%.2f,\"snow\":%.2f,\"seed\":%u,"
                    "\"lineups\":\"%s\",\"steps\":%d,\"clock_ticks\":%d,"
                    "\"home_goals\":%d,\"away_goals\":%d,\"shots\":%d,"
                    "\"passes\":%d,\"passes_completed\":%d,\"ball_events\":%llu,"
                    "\"decisions\":%u,\"anomaly_mask\":%u,"
                    "\"ball_travel_m\":%.3f,\"max_ball_speed_mps\":%.3f,"
                    "\"nan_count\":%d,\"runaway_count\":%d,"
                    "\"complete\":%s,\"pass\":%s}\n",
                    r.stage, r.setup_tag, r.surface, surface.water, surface.snow, r.seed,
                    lineups_tag, r.steps, r.clock_ticks,
                    r.home_goals, r.away_goals, r.shots,
                    r.passes, r.passes_completed, static_cast<unsigned long long>(r.ball_events),
                    r.decisions, r.anomaly_mask,
                    r.ball_travel_m, r.max_ball_speed_mps,
                    r.nan_count, r.runaway_count,
                    r.complete ? "true" : "false",
                    r.passed ? "true" : "false");
            }
        }
    }

    std::fprintf(out,
        "{\"kind\":\"summary\",\"total\":%d,\"passed\":%d,\"failed\":%d,"
        "\"nans\":%d,\"runaways\":%d,\"lineups\":\"%s\"}\n",
        total, passed, failed, total_nans, total_runaways, lineups_tag);

    if (out != stdout)
    {
        if (std::fclose(out) != 0) return 3;
    }
    return (total > 0 && failed == 0) ? 0 : 1;
}
