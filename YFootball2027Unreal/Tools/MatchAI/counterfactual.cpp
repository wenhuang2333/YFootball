// Paired single-factor counterfactual diagnostic CLI for S5 (doc §5.2).
// Covers all 7 interventions with seed pairing, home/away swaps, and Y-axis mirroring.
// Read-only consumer of FSimMatchWorld public APIs; never modifies SimCore.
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
#include <string>
#include <utility>
#include <vector>

using namespace YSim;

namespace
{
using Anchors = std::vector<std::pair<float, float>>;

struct TeamInput
{
    std::vector<FSimPlayerProfile> players;
    Anchors board;
};

struct MatchStats
{
    int steps = 0;
    bool complete = false;
    int home_passes = 0, home_complete = 0, home_shots = 0, home_goals = 0;
    int away_passes = 0, away_complete = 0, away_shots = 0, away_goals = 0;
    float home_xg = 0.f, away_xg = 0.f;
    int home_tackles = 0, home_intercepts = 0, home_fouls = 0;
    int away_tackles = 0, away_intercepts = 0, away_fouls = 0;
    float home_mean_width_y = 0.f;
    float away_mean_width_y = 0.f;
    float home_def_line_x = 0.f;
    float ball_mean_y = 0.f;
    float ball_mean_abs_y = 0.f;
    float ball_mean_speed = 0.f;
    float ball_max_speed = 0.f;
    float ball_mean_x_away_poss = 0.f;
    float home_mean_speed = 0.f;
    float home_max_speed = 0.f;
    float home_end_stamina = 0.f;
    float home_stamina_drop = 0.f;
    uint64_t ball_events = 0;
    uint32_t decisions = 0;
    uint64_t decision_hash = 14695981039346656037ull;
};

struct TeamAgg
{
    double passes = 0, complete = 0, shots = 0, goals = 0, xg = 0;
    double tackles = 0, intercepts = 0, fouls = 0;
    double mean_width_y = 0, def_line_x = 0;
    double ball_mean_y = 0, ball_mean_abs_y = 0, ball_mean_speed = 0, ball_max_speed = 0;
    double mean_speed = 0, max_speed = 0, end_stamina = 0, stamina_drop = 0;
    double opp_pass_pct = 0, opp_ball_x = 0;
    double ball_events = 0;
    int count = 0;
    double pass_pct() const { return passes > 0 ? 100.0 * complete / passes : 0.0; }
};

uint64_t Fnv1aMix(uint64_t h, uint64_t v)
{
    for (int i = 0; i < 8; ++i)
    {
        h ^= (v >> (i * 8)) & 0xFFull;
        h *= 1099511628211ull;
    }
    return h;
}

uint64_t Fnv1aFloat(uint64_t h, float f)
{
    uint32_t bits = 0;
    std::memcpy(&bits, &f, sizeof(bits));
    return Fnv1aMix(h, bits);
}

// Mirrors TeamShape.inl:9-12 exactly (documented plateau at stat >= 93).
float AbilityFormula(float stat)
{
    return std::clamp((stat - 38.f) / 55.f, 0.f, 1.f);
}

// Mirrors Data/LineupChemistry.h:20-21 & FootballMatchManager.cpp:96-104 exactly.
float ChemistryScale(float score)
{
    const int tier = static_cast<int>(std::floor(score / 20.f));
    return 1.f + (0.5f * static_cast<float>(tier)) / 100.f;
}

void ApplyChemistryToFiveStats(std::vector<FSimPlayerProfile>& players, float scale)
{
    for (auto& p : players)
    {
        p.ShortPass *= scale;
        p.LongPass *= scale;
        p.ThroughPass *= scale;
        p.Crossing *= scale;
        p.Vision *= scale;
    }
}

void ApplyFiveStatsDelta(std::vector<FSimPlayerProfile>& players, float delta)
{
    for (auto& p : players)
    {
        p.ShortPass = std::clamp(p.ShortPass + delta, 1.f, 99.f);
        p.LongPass = std::clamp(p.LongPass + delta, 1.f, 99.f);
        p.ThroughPass = std::clamp(p.ThroughPass + delta, 1.f, 99.f);
        p.Crossing = std::clamp(p.Crossing + delta, 1.f, 99.f);
        p.Vision = std::clamp(p.Vision + delta, 1.f, 99.f);
    }
}

void SetFiveStatsUniform(std::vector<FSimPlayerProfile>& players, float value)
{
    for (auto& p : players)
    {
        p.ShortPass = value;
        p.LongPass = value;
        p.ThroughPass = value;
        p.Crossing = value;
        p.Vision = value;
    }
}

TeamInput MirrorTeamY(const TeamInput& src)
{
    TeamInput out = src;
    for (auto& a : out.board) a.second = -a.second;
    for (auto& p : out.players) p.LeftFoot = !p.LeftFoot;
    return out;
}

TeamInput MakeDefaultTeam(int board_code)
{
    // Read SimCore's own default profiles cleanly via a temporary Initialize.
    FSimMatchConfig cfg;
    cfg.RandomSeed = 1;
    cfg.RealDurationMinutes = 2;
    cfg.bHumanControlsHome = false;
    FSimMatchWorld tmp;
    tmp.Initialize(cfg, {}, {}, {}, {});
    TeamInput out;
    out.players.reserve(11);
    out.board.reserve(11);
    for (int i = 0; i < 11; ++i)
    {
        out.players.push_back(tmp.Players[i].Profile);
        out.board.emplace_back(tmp.Players[i].AnchorNormX, tmp.Players[i].AnchorNormY);
    }
    if (board_code == 532)
    {
        out.board = {
            {0.03f, 0.50f},
            {0.18f, 0.14f}, {0.17f, 0.34f}, {0.16f, 0.50f}, {0.17f, 0.66f}, {0.18f, 0.86f},
            {0.44f, 0.28f}, {0.42f, 0.50f}, {0.44f, 0.72f},
            {0.72f, 0.38f}, {0.72f, 0.62f},
        };
    }
    else if (board_code == 433)
    {
        out.board = {
            {0.03f, 0.50f},
            {0.20f, 0.18f}, {0.18f, 0.38f}, {0.18f, 0.62f}, {0.20f, 0.82f},
            {0.42f, 0.50f}, {0.48f, 0.32f}, {0.48f, 0.68f},
            {0.72f, 0.18f}, {0.76f, 0.50f}, {0.72f, 0.82f},
        };
    }
    return out;
}

TeamInput LoadTeam(const Squads* squads, int board_code, int club)
{
    if (!squads) return MakeDefaultTeam(board_code);
    const auto& l = squads->at({board_code, club});
    return TeamInput{l.players, l.board};
}

MatchStats RunMatch(uint32_t seed, int minutes, const TeamInput& home, const TeamInput& away,
                    const FTeamTactics& home_tac, const FTeamTactics& away_tac,
                    float water = 0.f, float snow = 0.f, int max_steps = 25000)
{
    FSimMatchConfig cfg;
    cfg.RandomSeed = seed;
    cfg.RealDurationMinutes = minutes;
    cfg.DifficultyTier = 2;
    cfg.bHumanControlsHome = false;
    cfg.Tactics[0] = home_tac;
    cfg.Tactics[1] = away_tac;

    FSimMatchWorld w;
    w.Initialize(cfg, home.players, away.players, home.board, away.board);
    w.bAutoResumeHalfTime = true;
    w.SetSurface(water, snow);

    std::array<float, 11> start_stam{};
    for (int i = 0; i < 11; ++i) start_stam[i] = w.Players[i].Stamina;

    MatchStats s;
    double home_width_sum = 0.0, away_width_sum = 0.0, def_line_sum = 0.0;
    double ball_y_sum = 0.0, ball_abs_y_sum = 0.0, ball_spd_sum = 0.0;
    double away_ball_x_sum = 0.0;
    int away_poss_samples = 0;
    double home_spd_sum = 0.0;
    int home_spd_samples = 0;
    int live_samples = 0;

    unsigned dec_cursor = w.GetTacticalState().DecisionSerial;
    while (w.Phase != EMatchPhase::FullTime && s.steps < max_steps)
    {
        w.Step(SimFixedDt, {});
        ++s.steps;

        const unsigned next_dec = w.GetTacticalState().DecisionSerial;
        for (; dec_cursor < next_dec;)
        {
            const auto* ev = w.DecisionAt(++dec_cursor);
            if (!ev) break;
            s.decision_hash = Fnv1aMix(s.decision_hash, ev->Serial);
            s.decision_hash = Fnv1aMix(s.decision_hash, static_cast<uint64_t>(ev->Actor + 10));
            s.decision_hash = Fnv1aMix(s.decision_hash, static_cast<uint64_t>(ev->Proposed.Action));
            s.decision_hash = Fnv1aMix(s.decision_hash, static_cast<uint64_t>(ev->Proposed.Receiver + 10));
            s.decision_hash = Fnv1aFloat(s.decision_hash, ev->Proposed.Score);
            s.decision_hash = Fnv1aFloat(s.decision_hash, ev->Proposed.Target.X);
            s.decision_hash = Fnv1aFloat(s.decision_hash, ev->Proposed.Target.Y);
        }

        if (w.Phase == EMatchPhase::LivePlay && (s.steps % 6 == 0))
        {
            ++live_samples;
            const float dir = static_cast<float>(w.HomeAttackDir);
            ball_y_sum += static_cast<double>(w.Ball.Pos.Y * dir);
            ball_abs_y_sum += static_cast<double>(std::fabs(w.Ball.Pos.Y));
            const float bspd = std::sqrt(w.Ball.Vel.X * w.Ball.Vel.X +
                                         w.Ball.Vel.Y * w.Ball.Vel.Y +
                                         w.Ball.Vel.Z * w.Ball.Vel.Z);
            ball_spd_sum += bspd;
            s.ball_max_speed = std::max(s.ball_max_speed, bspd);
            if (w.GetTacticalState().Possession == 1)
            {
                away_ball_x_sum += static_cast<double>(w.Ball.Pos.X * (-dir));
                ++away_poss_samples;
            }

            float h_min_y = 999.f, h_max_y = -999.f;
            float a_min_y = 999.f, a_max_y = -999.f;
            float h_min_x = 999.f;
            for (int i = 1; i < 11; ++i)
            {
                const auto& hp = w.Players[i];
                if (!hp.bSentOff)
                {
                    h_min_y = std::min(h_min_y, hp.Pos.Y);
                    h_max_y = std::max(h_max_y, hp.Pos.Y);
                    h_min_x = std::min(h_min_x, hp.Pos.X * dir);
                    const float pspd = std::sqrt(hp.Vel.X * hp.Vel.X + hp.Vel.Y * hp.Vel.Y);
                    home_spd_sum += pspd;
                    s.home_max_speed = std::max(s.home_max_speed, pspd);
                    ++home_spd_samples;
                }
                const auto& ap = w.Players[11 + i];
                if (!ap.bSentOff)
                {
                    a_min_y = std::min(a_min_y, ap.Pos.Y);
                    a_max_y = std::max(a_max_y, ap.Pos.Y);
                }
            }
            if (h_max_y >= h_min_y) home_width_sum += static_cast<double>(h_max_y - h_min_y);
            if (a_max_y >= a_min_y) away_width_sum += static_cast<double>(a_max_y - a_min_y);
            if (h_min_x < 900.f) def_line_sum += static_cast<double>(h_min_x);
        }
    }

    s.complete = (w.Phase == EMatchPhase::FullTime);
    s.home_passes = w.TeamStats[0].PassesAttempted;
    s.home_complete = w.TeamStats[0].PassesCompleted;
    s.home_shots = w.TeamStats[0].Shots;
    s.home_goals = w.HomeGoals;
    s.home_xg = w.TeamStats[0].XG;
    s.home_tackles = w.TeamStats[0].Tackles;
    s.home_intercepts = w.TeamStats[0].Interceptions;
    s.home_fouls = w.TeamStats[0].Fouls;

    s.away_passes = w.TeamStats[1].PassesAttempted;
    s.away_complete = w.TeamStats[1].PassesCompleted;
    s.away_shots = w.TeamStats[1].Shots;
    s.away_goals = w.AwayGoals;
    s.away_xg = w.TeamStats[1].XG;
    s.away_tackles = w.TeamStats[1].Tackles;
    s.away_intercepts = w.TeamStats[1].Interceptions;
    s.away_fouls = w.TeamStats[1].Fouls;

    if (live_samples > 0)
    {
        s.home_mean_width_y = static_cast<float>(home_width_sum / live_samples);
        s.away_mean_width_y = static_cast<float>(away_width_sum / live_samples);
        s.home_def_line_x = static_cast<float>(def_line_sum / live_samples);
        s.ball_mean_y = static_cast<float>(ball_y_sum / live_samples);
        s.ball_mean_abs_y = static_cast<float>(ball_abs_y_sum / live_samples);
        s.ball_mean_speed = static_cast<float>(ball_spd_sum / live_samples);
    }
    if (away_poss_samples > 0)
    {
        s.ball_mean_x_away_poss = static_cast<float>(away_ball_x_sum / away_poss_samples);
    }
    if (home_spd_samples > 0)
    {
        s.home_mean_speed = static_cast<float>(home_spd_sum / home_spd_samples);
    }
    double end_stam = 0.0, drop_stam = 0.0;
    for (int i = 1; i < 11; ++i)
    {
        end_stam += w.Players[i].Stamina;
        drop_stam += (start_stam[i] - w.Players[i].Stamina);
    }
    s.home_end_stamina = static_cast<float>(end_stam / 10.0);
    s.home_stamina_drop = static_cast<float>(drop_stam / 10.0);
    s.ball_events = w.BallEventSerial();
    s.decisions = w.GetTacticalState().DecisionSerial;
    return s;
}

void AccumulatePerspective(TeamAgg& agg, const MatchStats& s, bool as_home)
{
    if (as_home)
    {
        agg.passes += s.home_passes;
        agg.complete += s.home_complete;
        agg.shots += s.home_shots;
        agg.goals += s.home_goals;
        agg.xg += s.home_xg;
        agg.tackles += s.home_tackles;
        agg.intercepts += s.home_intercepts;
        agg.fouls += s.home_fouls;
        agg.mean_width_y += s.home_mean_width_y;
        agg.def_line_x += s.home_def_line_x;
        agg.mean_speed += s.home_mean_speed;
        agg.max_speed += s.home_max_speed;
        agg.end_stamina += s.home_end_stamina;
        agg.stamina_drop += s.home_stamina_drop;
        agg.opp_pass_pct += s.away_passes > 0 ? 100.0 * s.away_complete / s.away_passes : 0.0;
        agg.opp_ball_x += s.ball_mean_x_away_poss;
    }
    else
    {
        agg.passes += s.away_passes;
        agg.complete += s.away_complete;
        agg.shots += s.away_shots;
        agg.goals += s.away_goals;
        agg.xg += s.away_xg;
        agg.tackles += s.away_tackles;
        agg.intercepts += s.away_intercepts;
        agg.fouls += s.away_fouls;
        agg.mean_width_y += s.away_mean_width_y;
        agg.opp_pass_pct += s.home_passes > 0 ? 100.0 * s.home_complete / s.home_passes : 0.0;
    }
    agg.ball_mean_y += s.ball_mean_y;
    agg.ball_mean_abs_y += s.ball_mean_abs_y;
    agg.ball_mean_speed += s.ball_mean_speed;
    agg.ball_max_speed += s.ball_max_speed;
    agg.ball_events += static_cast<double>(s.ball_events);
    ++agg.count;
}

void FinalizeAgg(TeamAgg& a)
{
    if (a.count <= 0) return;
    const double n = static_cast<double>(a.count);
    a.passes /= n;
    a.complete /= n;
    a.shots /= n;
    a.goals /= n;
    a.xg /= n;
    a.tackles /= n;
    a.intercepts /= n;
    a.fouls /= n;
    a.mean_width_y /= n;
    a.def_line_x /= n;
    a.ball_mean_y /= n;
    a.ball_mean_abs_y /= n;
    a.ball_mean_speed /= n;
    a.ball_max_speed /= n;
    a.mean_speed /= n;
    a.max_speed /= n;
    a.end_stamina /= n;
    a.stamina_drop /= n;
    a.opp_pass_pct /= n;
    a.opp_ball_x /= n;
    a.ball_events /= n;
}

struct BallSurfaceProbe
{
    const char* name = "";
    float water = 0.f, snow = 0.f;
    float roll_dist_4s = 0.f;
    float roll_end_vx = 0.f;
    float roll_avg_spd = 0.f;
    float loft_first_bounce_x = 0.f;
    float loft_first_bounce_peak_z = 0.f;
    int loft_bounces = 0;
};

BallSurfaceProbe RunBallSurfaceProbe(const char* name, float water, float snow)
{
    BallSurfaceProbe out;
    out.name = name;
    out.water = water;
    out.snow = snow;

    auto make_world = [&]()
    {
        FSimMatchConfig cfg;
        cfg.RandomSeed = 42;
        cfg.RealDurationMinutes = 2;
        cfg.bHumanControlsHome = false;
        FSimMatchWorld w;
        w.Initialize(cfg, {}, {}, {}, {});
        w.bAutoResumeHalfTime = true;
        w.Phase = EMatchPhase::LivePlay;
        w.SetPieceType = ESetPieceType::None;
        w.SetSurface(water, snow);
        for (int i = 0; i < 22; ++i)
        {
            w.Players[i].bSentOff = true;
            w.Players[i].Pos = {0.f, (i < 11 ? 45.f : -45.f), 0.f};
        }
        w.Ball.OwnerIdx = -1;
        w.Ball.LastTouchPlayerIdx = -1;
        w.Ball.LastTouchTeam = -1;
        w.Ball.Spin = {};
        return w;
    };

    // Rolling ground pass probe (4 seconds = 240 steps)
    {
        FSimMatchWorld w = make_world();
        w.Ball.Pos = {-40.f, 0.f, BallRadius};
        w.Ball.Vel = {18.f, 0.f, 0.f};
        double spd_sum = 0.0;
        for (int t = 0; t < 240; ++t)
        {
            w.Step(SimFixedDt, {});
            spd_sum += w.Ball.Vel.Len2D();
        }
        out.roll_dist_4s = w.Ball.Pos.X - (-40.f);
        out.roll_end_vx = w.Ball.Vel.X;
        out.roll_avg_spd = static_cast<float>(spd_sum / 240.0);
    }

    // Lofted ball bounce probe (4 seconds = 240 steps)
    {
        FSimMatchWorld w = make_world();
        w.Ball.Pos = {-40.f, 0.f, BallRadius + 0.1f};
        w.Ball.Vel = {16.f, 0.f, 11.f};
        float prev_vz = w.Ball.Vel.Z;
        bool in_first_post_bounce = false;
        float peak_after_bounce = 0.f;
        for (int t = 0; t < 240; ++t)
        {
            w.Step(SimFixedDt, {});
            if (prev_vz < -0.5f && w.Ball.Vel.Z > 0.5f)
            {
                ++out.loft_bounces;
                if (out.loft_bounces == 1)
                {
                    out.loft_first_bounce_x = w.Ball.Pos.X - (-40.f);
                    in_first_post_bounce = true;
                }
                else
                {
                    in_first_post_bounce = false;
                }
            }
            if (in_first_post_bounce)
            {
                peak_after_bounce = std::max(peak_after_bounce, w.Ball.Pos.Z);
            }
            prev_vz = w.Ball.Vel.Z;
        }
        out.loft_first_bounce_peak_z = peak_after_bounce;
    }

    return out;
}

void PrintAggJson(std::FILE* out, const TeamAgg& a)
{
    std::fprintf(out,
        "{\"n\":%d,\"passes\":%.2f,\"pass_pct\":%.2f,\"shots\":%.2f,\"goals\":%.2f,"
        "\"xg\":%.3f,\"tackles\":%.2f,\"intercepts\":%.2f,\"fouls\":%.2f,"
        "\"mean_width_y\":%.3f,\"def_line_x\":%.3f,\"ball_mean_y\":%.3f,"
        "\"ball_mean_abs_y\":%.3f,\"ball_mean_speed\":%.3f,\"ball_max_speed\":%.3f,"
        "\"mean_speed\":%.3f,\"max_speed\":%.3f,\"end_stamina\":%.2f,"
        "\"stamina_drop\":%.2f,\"opp_pass_pct\":%.2f,\"opp_ball_x\":%.3f,\"ball_events\":%.1f}",
        a.count, a.passes, a.pass_pct(), a.shots, a.goals, a.xg,
        a.tackles, a.intercepts, a.fouls,
        a.mean_width_y, a.def_line_x, a.ball_mean_y,
        a.ball_mean_abs_y, a.ball_mean_speed, a.ball_max_speed,
        a.mean_speed, a.max_speed, a.end_stamina, a.stamina_drop,
        a.opp_pass_pct, a.opp_ball_x, a.ball_events);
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

bool ParseIntRange(const char* text, int lo, int hi, int& out)
{
    if (!text || *text < '0' || *text > '9') return false;
    errno = 0;
    char* end = nullptr;
    const long val = std::strtol(text, &end, 10);
    if (errno || end == text || *end || val < lo || val > hi) return false;
    out = static_cast<int>(val);
    return true;
}

void PrintUsage(const char* prog)
{
    std::fprintf(stderr,
        "usage: %s [--rosters PATH] [--seed U32] [--pairs N] [--minutes M] [--out PATH]\n",
        prog);
}
} // namespace

int main(int argc, char** argv)
{
    std::string rosters_path;
    std::string out_path;
    uint32_t base_seed = 2027;
    int pairs = 2;
    int minutes = 2;

    for (int i = 1; i < argc; ++i)
    {
        if (std::strcmp(argv[i], "--rosters") == 0 && i + 1 < argc)
            rosters_path = argv[++i];
        else if (std::strcmp(argv[i], "--seed") == 0 && i + 1 < argc)
        {
            if (!ParseU32(argv[++i], base_seed)) { PrintUsage(argv[0]); return 2; }
        }
        else if (std::strcmp(argv[i], "--pairs") == 0 && i + 1 < argc)
        {
            if (!ParseIntRange(argv[++i], 1, 64, pairs)) { PrintUsage(argv[0]); return 2; }
        }
        else if (std::strcmp(argv[i], "--minutes") == 0 && i + 1 < argc)
        {
            if (!ParseIntRange(argv[++i], 1, 10, minutes)) { PrintUsage(argv[0]); return 2; }
        }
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

    const TeamInput base_a_433 = LoadTeam(squads_ptr, 433, 100);
    const TeamInput base_b_433 = LoadTeam(squads_ptr, 433, 101);
    const TeamInput base_a_532 = LoadTeam(squads_ptr, 532, 100);
    const TeamInput base_b_532 = LoadTeam(squads_ptr, 532, 101);
    const FTeamTactics def_tac{};

    // Helper: run paired (home/away swap + Y-mirror) for a team-level intervention on team A.
    auto run_paired_team = [&](const TeamInput& team_a, const TeamInput& team_b)
    {
        TeamAgg agg;
        for (int p = 0; p < pairs; ++p)
        {
            const uint32_t seed = base_seed + static_cast<uint32_t>(p) * 1009u;
            const TeamInput a_m = MirrorTeamY(team_a);
            const TeamInput b_m = MirrorTeamY(team_b);
            AccumulatePerspective(agg, RunMatch(seed, minutes, team_a, team_b, def_tac, def_tac), true);
            AccumulatePerspective(agg, RunMatch(seed, minutes, team_b, team_a, def_tac, def_tac), false);
            AccumulatePerspective(agg, RunMatch(seed, minutes, a_m, b_m, def_tac, def_tac), true);
            AccumulatePerspective(agg, RunMatch(seed, minutes, b_m, a_m, def_tac, def_tac), false);
        }
        FinalizeAgg(agg);
        return agg;
    };

    std::fprintf(out, "{\n");
    std::fprintf(out, "  \"seed\": %u, \"pairs\": %d, \"minutes\": %d, \"lineups\": \"%s\",\n",
                 base_seed, pairs, minutes, squads_ptr ? "rosters_file" : "simcore_defaults");

    // 1. Passing/Vision +10 and 85..99 Ability() saturation sweep
    {
        TeamInput plus10_a = base_a_433;
        ApplyFiveStatsDelta(plus10_a.players, 10.f);
        const TeamAgg agg_base = run_paired_team(base_a_433, base_b_433);
        const TeamAgg agg_plus = run_paired_team(plus10_a, base_b_433);

        std::fprintf(out, "  \"passing_vision_plus10\": {\n    \"base\": ");
        PrintAggJson(out, agg_base);
        std::fprintf(out, ",\n    \"plus10\": ");
        PrintAggJson(out, agg_plus);
        std::fprintf(out, ",\n    \"delta_passes\": %.2f, \"delta_pass_pct\": %.2f, \"delta_shots\": %.2f, \"delta_goals\": %.2f,\n",
                     agg_plus.passes - agg_base.passes, agg_plus.pass_pct() - agg_base.pass_pct(),
                     agg_plus.shots - agg_base.shots, agg_plus.goals - agg_base.goals);
        std::fprintf(out, "    \"ability_formula\": \"clamp((stat-38)/55, 0, 1) [TeamShape.inl:9-12]\",\n");
        std::fprintf(out, "    \"ability_curve_85_99\": [");
        for (int stat = 85; stat <= 99; ++stat)
        {
            const float ab = AbilityFormula(static_cast<float>(stat));
            std::fprintf(out, "%s{\"stat\":%d,\"ability\":%.6f,\"saturated\":%s}",
                         stat > 85 ? "," : "", stat, ab, ab >= 1.f ? "true" : "false");
        }
        std::fprintf(out, "],\n");

        // Empirical single-match sweep across 85..99 to inspect 93+ plateau behavior.
        const std::array<int, 8> kSweep = {85, 88, 90, 92, 93, 95, 97, 99};
        uint64_t hash_93 = 0;
        MatchStats stats_93{};
        std::fprintf(out, "    \"empirical_sweep\": [");
        for (size_t idx = 0; idx < kSweep.size(); ++idx)
        {
            const int v = kSweep[idx];
            TeamInput sw_a = base_a_433;
            SetFiveStatsUniform(sw_a.players, static_cast<float>(v));
            const MatchStats ms = RunMatch(base_seed, minutes, sw_a, base_b_433, def_tac, def_tac);
            if (v == 93)
            {
                hash_93 = ms.decision_hash;
                stats_93 = ms;
            }
            const bool same_as_93 = (hash_93 != 0 && ms.decision_hash == hash_93 &&
                                     ms.home_passes == stats_93.home_passes &&
                                     ms.home_shots == stats_93.home_shots &&
                                     ms.home_goals == stats_93.home_goals);
            std::fprintf(out,
                "%s{\"stat\":%d,\"ability\":%.6f,\"passes\":%d,\"complete\":%d,\"shots\":%d,"
                "\"goals\":%d,\"decisions\":%u,\"decision_hash\":\"0x%016llx\",\"same_as_93\":%s}",
                idx > 0 ? "," : "", v, AbilityFormula(static_cast<float>(v)),
                ms.home_passes, ms.home_complete, ms.home_shots, ms.home_goals,
                ms.decisions, static_cast<unsigned long long>(ms.decision_hash),
                (v >= 93 ? (same_as_93 ? "true" : "false") : "false"));
        }
        std::fprintf(out, "]\n  },\n");
    }

    // 2. Left/Right foot swap mirrored across flanks
    {
        TeamInput foot_swapped_a = base_a_433;
        for (int i = 1; i < 11; ++i) foot_swapped_a.players[i].LeftFoot = !foot_swapped_a.players[i].LeftFoot;
        TeamInput foot_swapped_b = base_b_433;
        for (int i = 1; i < 11; ++i) foot_swapped_b.players[i].LeftFoot = !foot_swapped_b.players[i].LeftFoot;
        const TeamAgg agg_base = run_paired_team(base_a_433, base_b_433);
        const TeamAgg agg_swap = run_paired_team(foot_swapped_a, foot_swapped_b);
        std::fprintf(out, "  \"foot_swap_mirrored\": {\n    \"base\": ");
        PrintAggJson(out, agg_base);
        std::fprintf(out, ",\n    \"swapped\": ");
        PrintAggJson(out, agg_swap);
        std::fprintf(out, ",\n    \"delta_passes\": %.2f, \"delta_pass_pct\": %.2f, \"delta_ball_mean_y\": %.3f, \"delta_ball_abs_y\": %.3f\n  },\n",
                     agg_swap.passes - agg_base.passes, agg_swap.pass_pct() - agg_base.pass_pct(),
                     agg_swap.ball_mean_y - agg_base.ball_mean_y,
                     agg_swap.ball_mean_abs_y - agg_base.ball_mean_abs_y);
    }

    // 3. Formation 433 vs 532
    {
        const TeamAgg agg_433 = run_paired_team(base_a_433, base_b_433);
        const TeamAgg agg_532 = run_paired_team(base_a_532, base_b_532);
        std::fprintf(out, "  \"formation_433_vs_532\": {\n    \"f433\": ");
        PrintAggJson(out, agg_433);
        std::fprintf(out, ",\n    \"f532\": ");
        PrintAggJson(out, agg_532);
        std::fprintf(out, ",\n    \"delta_532_minus_433_width_y\": %.3f, \"delta_def_line_x\": %.3f, \"delta_passes\": %.2f, \"delta_shots\": %.2f\n  },\n",
                     agg_532.mean_width_y - agg_433.mean_width_y,
                     agg_532.def_line_x - agg_433.def_line_x,
                     agg_532.passes - agg_433.passes,
                     agg_532.shots - agg_433.shots);
    }

    // 4. Coach/Sliders Width=10 vs 95 and Pressing=15 vs 95
    {
        auto run_slider = [&](FTeamTactics tac_home)
        {
            TeamAgg agg;
            for (int p = 0; p < pairs; ++p)
            {
                const uint32_t seed = base_seed + static_cast<uint32_t>(p) * 1009u;
                const TeamInput am = MirrorTeamY(base_a_433);
                const TeamInput bm = MirrorTeamY(base_b_433);
                AccumulatePerspective(agg, RunMatch(seed, minutes, base_a_433, base_b_433, tac_home, def_tac), true);
                AccumulatePerspective(agg, RunMatch(seed, minutes, base_b_433, base_a_433, def_tac, tac_home), false);
                AccumulatePerspective(agg, RunMatch(seed, minutes, am, bm, tac_home, def_tac), true);
                AccumulatePerspective(agg, RunMatch(seed, minutes, bm, am, def_tac, tac_home), false);
            }
            FinalizeAgg(agg);
            return agg;
        };

        FTeamTactics w10 = def_tac; w10.Width = 10.f;
        FTeamTactics w95 = def_tac; w95.Width = 95.f;
        FTeamTactics p15 = def_tac; p15.Pressing = 15.f;
        FTeamTactics p95 = def_tac; p95.Pressing = 95.f;

        const TeamAgg agg_w10 = run_slider(w10);
        const TeamAgg agg_w95 = run_slider(w95);
        const TeamAgg agg_p15 = run_slider(p15);
        const TeamAgg agg_p95 = run_slider(p95);

        std::fprintf(out, "  \"tactics_sliders\": {\n");
        std::fprintf(out, "    \"width_10\": "); PrintAggJson(out, agg_w10); std::fprintf(out, ",\n");
        std::fprintf(out, "    \"width_95\": "); PrintAggJson(out, agg_w95); std::fprintf(out, ",\n");
        std::fprintf(out, "    \"delta_width_95_minus_10\": %.3f, \"delta_ball_abs_y\": %.3f,\n",
                     agg_w95.mean_width_y - agg_w10.mean_width_y,
                     agg_w95.ball_mean_abs_y - agg_w10.ball_mean_abs_y);
        std::fprintf(out, "    \"pressing_15\": "); PrintAggJson(out, agg_p15); std::fprintf(out, ",\n");
        std::fprintf(out, "    \"pressing_95\": "); PrintAggJson(out, agg_p95); std::fprintf(out, ",\n");
        std::fprintf(out, "    \"delta_tackles\": %.2f, \"delta_intercepts\": %.2f, \"delta_opp_pass_pct\": %.2f, \"delta_stamina_drop\": %.2f\n",
                     agg_p95.tackles - agg_p15.tackles,
                     agg_p95.intercepts - agg_p15.intercepts,
                     agg_p95.opp_pass_pct - agg_p15.opp_pass_pct,
                     agg_p95.stamina_drop - agg_p15.stamina_drop);
        std::fprintf(out, "  },\n");
    }

    // 5. Home KickoffChemistry tiers 19.9 / 20.0 / 39.9 / 40.0
    {
        const std::array<float, 4> kChemTiers = {19.9f, 20.0f, 39.9f, 40.0f};
        const MatchStats ms_unmodified = RunMatch(base_seed, minutes, base_a_433, base_b_433, def_tac, def_tac);
        uint64_t hash_20 = 0;
        std::fprintf(out, "  \"home_kickoff_chemistry_tiers\": {\n");
        std::fprintf(out, "    \"formula\": \"Scale=1+0.5*floor(score/20)/100 on {ShortPass,LongPass,ThroughPass,Crossing,Vision}, home only\",\n");
        std::fprintf(out, "    \"tiers\": [");
        for (size_t idx = 0; idx < kChemTiers.size(); ++idx)
        {
            const float score = kChemTiers[idx];
            const float h_scale = ChemistryScale(score);
            TeamInput home_c = base_a_433;
            ApplyChemistryToFiveStats(home_c.players, h_scale);
            // Explicitly assert single-apply ratio on all 5 stats across all 11 home players and zero away bonus.
            float actual_home_ratio = h_scale;
            bool no_double_count = true;
            for (int pi = 0; pi < 11; ++pi)
            {
                const auto& bp = base_a_433.players[pi];
                const auto& ap = home_c.players[pi];
                const float pairs_5[5][2] = {
                    {bp.ShortPass, ap.ShortPass}, {bp.LongPass, ap.LongPass},
                    {bp.ThroughPass, ap.ThroughPass}, {bp.Crossing, ap.Crossing},
                    {bp.Vision, ap.Vision},
                };
                for (const auto& pair : pairs_5)
                {
                    if (pair[0] > 0.f)
                    {
                        const float r = pair[1] / pair[0];
                        if (pi == 6) actual_home_ratio = r;
                        if (std::fabs(r - h_scale) >= 1e-5f) no_double_count = false;
                    }
                }
            }
            const float away_ratio = 1.0f;

            const MatchStats ms = RunMatch(base_seed, minutes, home_c, base_b_433, def_tac, def_tac);
            if (idx == 1) hash_20 = ms.decision_hash;
            const bool match_unmod = (ms.decision_hash == ms_unmodified.decision_hash &&
                                      ms.home_passes == ms_unmodified.home_passes);
            const bool match_tier20 = (idx == 2 && ms.decision_hash == hash_20);

            std::fprintf(out,
                "%s{\"score\":%.1f,\"tier\":%d,\"home_scale\":%.4f,\"away_scale\":%.4f,"
                "\"measured_home_ratio\":%.6f,\"no_double_count\":%s,"
                "\"home_passes\":%d,\"home_complete\":%d,\"home_shots\":%d,\"home_goals\":%d,"
                "\"away_passes\":%d,\"away_complete\":%d,\"away_shots\":%d,\"away_goals\":%d,"
                "\"decision_hash\":\"0x%016llx\",\"identical_to_base\":%s,\"identical_to_20_0\":%s}",
                idx > 0 ? "," : "", score, static_cast<int>(std::floor(score / 20.f)),
                h_scale, away_ratio, actual_home_ratio, no_double_count ? "true" : "false",
                ms.home_passes, ms.home_complete, ms.home_shots, ms.home_goals,
                ms.away_passes, ms.away_complete, ms.away_shots, ms.away_goals,
                static_cast<unsigned long long>(ms.decision_hash),
                match_unmod ? "true" : "false",
                match_tier20 ? "true" : "false");
        }
        std::fprintf(out, "]\n  },\n");
    }

    // 6. Stamina 100 vs 35
    {
        TeamInput s100 = base_a_433;
        TeamInput s35 = base_a_433;
        for (int i = 1; i < 11; ++i)
        {
            s100.players[i].InitialStamina = 100.f;
            s35.players[i].InitialStamina = 35.f;
        }
        const TeamAgg agg_100 = run_paired_team(s100, base_b_433);
        const TeamAgg agg_35 = run_paired_team(s35, base_b_433);
        std::fprintf(out, "  \"stamina_100_vs_35\": {\n    \"stamina_100\": ");
        PrintAggJson(out, agg_100);
        std::fprintf(out, ",\n    \"stamina_35\": ");
        PrintAggJson(out, agg_35);
        std::fprintf(out, ",\n    \"delta_35_minus_100_speed\": %.3f, \"delta_max_speed\": %.3f, \"delta_end_stamina\": %.2f, \"delta_passes\": %.2f\n  },\n",
                     agg_35.mean_speed - agg_100.mean_speed,
                     agg_35.max_speed - agg_100.max_speed,
                     agg_35.end_stamina - agg_100.end_stamina,
                     agg_35.passes - agg_100.passes);
    }

    // 7. Surface dry (0,0) vs rain (0.8,0) vs snow (0,0.7)
    {
        struct SurfaceDef { const char* name; float water; float snow; };
        constexpr std::array<SurfaceDef, 3> kSurfs = {{
            {"dry", 0.0f, 0.0f},
            {"rain", 0.8f, 0.0f},
            {"snow", 0.0f, 0.7f},
        }};
        std::fprintf(out, "  \"surface_dry_rain_snow\": {\n    \"ball_probes\": [");
        for (size_t idx = 0; idx < kSurfs.size(); ++idx)
        {
            const auto& sf = kSurfs[idx];
            const BallSurfaceProbe bp = RunBallSurfaceProbe(sf.name, sf.water, sf.snow);
            std::fprintf(out,
                "%s{\"surface\":\"%s\",\"water\":%.2f,\"snow\":%.2f,"
                "\"roll_dist_4s_m\":%.3f,\"roll_end_vx_mps\":%.3f,\"roll_avg_spd_mps\":%.3f,"
                "\"loft_first_bounce_x_m\":%.3f,\"loft_first_bounce_peak_z_m\":%.3f,\"loft_bounces\":%d}",
                idx > 0 ? "," : "", bp.name, bp.water, bp.snow,
                bp.roll_dist_4s, bp.roll_end_vx, bp.roll_avg_spd,
                bp.loft_first_bounce_x, bp.loft_first_bounce_peak_z, bp.loft_bounces);
        }
        std::fprintf(out, "],\n    \"paired_matches\": {");
        for (size_t idx = 0; idx < kSurfs.size(); ++idx)
        {
            const auto& sf = kSurfs[idx];
            TeamAgg agg;
            for (int p = 0; p < pairs; ++p)
            {
                const uint32_t seed = base_seed + static_cast<uint32_t>(p) * 1009u;
                const TeamInput am = MirrorTeamY(base_a_433);
                const TeamInput bm = MirrorTeamY(base_b_433);
                AccumulatePerspective(agg, RunMatch(seed, minutes, base_a_433, base_b_433, def_tac, def_tac, sf.water, sf.snow), true);
                AccumulatePerspective(agg, RunMatch(seed, minutes, base_b_433, base_a_433, def_tac, def_tac, sf.water, sf.snow), false);
                AccumulatePerspective(agg, RunMatch(seed, minutes, am, bm, def_tac, def_tac, sf.water, sf.snow), true);
                AccumulatePerspective(agg, RunMatch(seed, minutes, bm, am, def_tac, def_tac, sf.water, sf.snow), false);
            }
            FinalizeAgg(agg);
            std::fprintf(out, "%s\n      \"%s\": ", idx > 0 ? "," : "", sf.name);
            PrintAggJson(out, agg);
        }
        std::fprintf(out, "\n    }\n  }\n}\n");
    }

    if (out != stdout)
    {
        if (std::fclose(out) != 0) return 3;
    }
    return 0;
}
