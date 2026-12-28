// Headless training & data collection environment for S5 (T0 -> T3).
// Provides FTrainEnv (Reset/Step/SaveSnapshot/LoadSnapshot/ReplayFile),
// --mode collect (JSONL compatible with Tools/MatchAI/train/dataset.py),
// --mode test-snapshot (bit-for-bit resume verification), and --mode interactive.
#include "SimCore/PolicyInterface.h"
#include "SimCore/PolicyModelLoader.h"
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
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

using namespace YSim;

namespace
{
// Exact 707-feature name ordering matching Tools/MatchAI/train/schema.py.
const std::array<const char*, 30> kOwnStatsOrder = {{
    "speed", "burst", "strength", "balance", "agility",
    "dribbling", "ball_control", "first_touch",
    "short_pass", "long_pass", "through_pass", "crossing",
    "finishing", "long_shot", "shot_power", "foot_power",
    "heading", "jumping", "vision", "positioning",
    "tackling", "interception", "marking", "def_awareness", "def_engagement",
    "gk_awareness", "gk_catching", "gk_reflexes", "gk_reach", "gk_saving",
}};

std::vector<std::string> BuildFeatureNamesV1()
{
    std::vector<std::string> names;
    names.reserve(ObservationFeatureDimV1);
    const char* head[] = {
        // Match context (13)
        "mirrored_y", "half", "clock_ticks", "added_seconds", "match_minutes",
        "own_goals", "opp_goals", "own_sent_off", "opp_sent_off",
        "water", "loose_snow", "difficulty_tier", "is_official",
        // Actor & decision context (9)
        "actor_slot", "actor_team", "decision_context", "restart_type",
        "on_ball_sec", "nearest_opp_dist", "pressure", "offside_line_x",
        "pre_scanned_for_actor",
        // Own tactics (10)
        "own_phase", "own_style", "own_mentality", "own_pressing", "own_tempo",
        "own_width", "own_risk", "own_direct", "own_wide", "own_recycles",
        // Ball state (15)
        "ball_pos_x", "ball_pos_y", "ball_pos_z",
        "ball_vel_x", "ball_vel_y", "ball_vel_z",
        "ball_spin_x", "ball_spin_y", "ball_spin_z",
        "ball_situation", "ball_holder_rel", "ball_advantage",
        "home_share_heuristic", "ball_contested", "ball_stable",
    };
    for (const char* s : head) names.emplace_back(s);

    const char* base_fields[] = {
        "slot", "is_gk", "sent_off", "left_foot", "role_code", "role_detail",
        "pos_x", "pos_y", "vel_x", "vel_y", "facing_x", "facing_y", "stamina",
    };
    for (int i = 0; i < 22; ++i)
    {
        char prefix[8];
        std::snprintf(prefix, sizeof(prefix), "p%02d_", i);
        for (const char* bf : base_fields) names.emplace_back(std::string(prefix) + bf);
        if (i < 11)
        {
            names.emplace_back(std::string(prefix) + "proficiency_mul");
            for (const char* st : kOwnStatsOrder) names.emplace_back(std::string(prefix) + st);
            names.emplace_back(std::string(prefix) + "assigned_task");
        }
        names.emplace_back(std::string(prefix) + "coarse_ability_bucket");
    }
    return names;
}

const char* ActionFamilyName(EActionFamilyV1 fam)
{
    switch (fam)
    {
    case EActionFamilyV1::Shot: return "shot";
    case EActionFamilyV1::GroundPass: return "ground_pass";
    case EActionFamilyV1::Through: return "through";
    case EActionFamilyV1::LoftCross: return "loft_cross";
    case EActionFamilyV1::Carry: return "carry";
    case EActionFamilyV1::Clear: return "clear";
    case EActionFamilyV1::KeeperDist: return "keeper_dist";
    }
    return "carry";
}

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
    const float clean = (f == 0.f) ? 0.f : f;
    uint32_t bits = 0;
    std::memcpy(&bits, &clean, sizeof(bits));
    return Fnv1aMix(h, bits);
}

struct CapturedDecision
{
    uint32_t world_step = 0;
    int half = 1;
    int clock_ticks = 0;
    int actor = -1;
    int actor_team = 0;
    EDecisionContext context = EDecisionContext::OpenPlay;
    std::array<float, ObservationFeatureDimV1> obs_vec{};
    float pressure = 0.f;
    float water = 0.f;
    float loose_snow = 0.f;
    std::vector<FPolicyCandidateView> cands;
    uint32_t selected_id = 0;
    uint32_t legacy_id = 0;
    uint32_t shot_id = 0;
    int prev_team_passes_done = 0;
    int prev_team_sot = 0;
    int prev_team_goals = 0;
    int prev_opp_goals = 0;
    int executed_label = -1; // resolved later
    int concede_4s = 0;
    float dt_sec = 1.f;
    int last_team_pass_check_step = 0;
    Vec3 ball_pos_at_dec{};
};

// Pure read-only capture adapter used under EPolicyMode::Shadow (never alters execution or RNG).
class FShadowCapturePolicy final : public IPolicy
{
public:
    explicit FShadowCapturePolicy(std::vector<CapturedDecision>* sink, const FSimMatchWorld* world_ref)
        : Sink_(sink), World_(world_ref) {}

    uint64_t PolicyHash() const override { return 0x534841444F574341ull; }
    uint64_t ExpectedSchemaHash() const override { return ObservationSchemaV1Hash; }

    bool Choose(const FObservationV1& obs,
                const FPolicyCandidateView* candidates,
                std::size_t count,
                FPolicyProposal& out) const override
    {
        if (!candidates || count == 0) return false;
        uint32_t legacy_id = candidates[0].Id;
        for (std::size_t i = 0; i < count; ++i)
        {
            if (candidates[i].bIsLegacySelected) { legacy_id = candidates[i].Id; break; }
        }
        out.CandidateId = legacy_id;
        out.EstimatedExecuteProb = 0.5f;
        out.EstimatedQ = 0.f;
        out.Confidence = 0.f;
        out.ElapsedUs = 1.f;

        if (Sink_ && World_)
        {
            CapturedDecision rec;
            rec.world_step = World_->WorldStep();
            rec.half = obs.Half;
            rec.clock_ticks = obs.ClockTicks;
            rec.actor = obs.Actor;
            rec.actor_team = obs.ActorTeam;
            rec.context = obs.Context;
            rec.pressure = obs.Pressure;
            rec.water = obs.Water;
            rec.loose_snow = obs.LooseSnow;
            rec.ball_pos_at_dec = obs.BallPos;
            rec.shot_id = World_->ActiveShotId();
            rec.legacy_id = legacy_id;
            rec.selected_id = legacy_id;
            rec.prev_team_passes_done = World_->TeamStats[obs.ActorTeam].PassesCompleted;
            rec.prev_team_sot = World_->TeamStats[obs.ActorTeam].ShotsOnTarget;
            rec.prev_team_goals = (obs.ActorTeam == 0) ? World_->HomeGoals : World_->AwayGoals;
            rec.prev_opp_goals = (obs.ActorTeam == 0) ? World_->AwayGoals : World_->HomeGoals;
            rec.last_team_pass_check_step = static_cast<int>(rec.world_step);
            ExtractObservationFeaturesV1(obs, rec.obs_vec);
            rec.cands.assign(candidates, candidates + count);
            Sink_->push_back(std::move(rec));
        }
        return true;
    }

private:
    std::vector<CapturedDecision>* Sink_ = nullptr;
    const FSimMatchWorld* World_ = nullptr;
};

struct FEnvConfig
{
    uint32_t seed = 2027;
    int minutes = 2;
    int difficulty = 2;
    int hard_limit_ticks = 0;
    float water = 0.f;
    float snow = 0.f;
    FTeamTactics home_tactics{};
    FTeamTactics away_tactics{};
    std::vector<FSimPlayerProfile> home_players;
    std::vector<FSimPlayerProfile> away_players;
    std::vector<std::pair<float, float>> home_anchors;
    std::vector<std::pair<float, float>> away_anchors;
    std::string match_id;
    std::string lineup_pair = "simcore_defaults";
};

struct FTrainSnapshot
{
    FSimMatchWorld world;
    FEnvConfig cfg;
    uint32_t step = 0;
    uint64_t state_hash = 0;
};

uint64_t ComputeWorldHash(const FSimMatchWorld& w)
{
    uint64_t h = 14695981039346656037ull;
    h = Fnv1aMix(h, w.WorldStep());
    h = Fnv1aMix(h, static_cast<uint64_t>(w.Half));
    h = Fnv1aMix(h, static_cast<uint64_t>(w.Clock().Ticks));
    h = Fnv1aMix(h, static_cast<uint64_t>(w.Phase));
    h = Fnv1aMix(h, static_cast<uint64_t>(w.HomeGoals));
    h = Fnv1aMix(h, static_cast<uint64_t>(w.AwayGoals));
    h = Fnv1aMix(h, static_cast<uint64_t>(w.GetTacticalState().DecisionSerial));
    h = Fnv1aMix(h, w.BallEventSerial());
    h = Fnv1aMix(h, static_cast<uint64_t>(w.Ball.OwnerIdx + 10));
    h = Fnv1aMix(h, static_cast<uint64_t>(w.Ball.LastTouchPlayerIdx + 10));
    h = Fnv1aFloat(h, w.Ball.Pos.X);
    h = Fnv1aFloat(h, w.Ball.Pos.Y);
    h = Fnv1aFloat(h, w.Ball.Pos.Z);
    h = Fnv1aFloat(h, w.Ball.Vel.X);
    h = Fnv1aFloat(h, w.Ball.Vel.Y);
    h = Fnv1aFloat(h, w.Ball.Vel.Z);
    for (const auto& p : w.Players)
    {
        h = Fnv1aFloat(h, p.Pos.X);
        h = Fnv1aFloat(h, p.Pos.Y);
        h = Fnv1aFloat(h, p.Vel.X);
        h = Fnv1aFloat(h, p.Vel.Y);
        h = Fnv1aFloat(h, p.Stamina);
    }
    return h;
}

class FTrainEnv
{
public:
    FSimMatchWorld world;
    FEnvConfig cfg;

    void Reset(const FEnvConfig& in_cfg, const IPolicy* policy = nullptr,
               EPolicyMode mode = EPolicyMode::Off)
    {
        cfg = in_cfg;
        FSimMatchConfig mc;
        mc.RandomSeed = cfg.seed;
        mc.RealDurationMinutes = cfg.minutes;
        mc.DifficultyTier = cfg.difficulty;
        mc.bHumanControlsHome = false;
        mc.ExtraPlayHardLimitTicks = cfg.hard_limit_ticks;
        mc.Tactics[0] = cfg.home_tactics;
        mc.Tactics[1] = cfg.away_tactics;
        mc.PolicyMode = mode;
        mc.Policy = policy;
        mc.bTraceDecisions = (mode != EPolicyMode::Off);
        world.Initialize(mc, cfg.home_players, cfg.away_players,
                         cfg.home_anchors, cfg.away_anchors);
        world.bAutoResumeHalfTime = true;
        world.SetSurface(cfg.water, cfg.snow);
    }

    void Step() { world.Step(SimFixedDt, {}); }
    bool Done() const { return world.Phase == EMatchPhase::FullTime; }

    FTrainSnapshot SaveSnapshot() const
    {
        FTrainSnapshot s;
        s.world = world;
        s.cfg = cfg;
        s.step = world.WorldStep();
        s.state_hash = ComputeWorldHash(world);
        return s;
    }

    void LoadSnapshot(const FTrainSnapshot& s)
    {
        world = s.world;
        cfg = s.cfg;
    }

    bool SaveReplayFile(const std::string& path) const
    {
        std::FILE* fp = std::fopen(path.c_str(), "w");
        if (!fp) return false;
        std::fprintf(fp, "YF_SNAP_V1\n");
        std::fprintf(fp, "seed %u\nminutes %d\ndifficulty %d\nhard_limit %d\nwater %.6f\nsnow %.6f\ntarget_step %u\nschema_hash 0x%016llx\n",
                     cfg.seed, cfg.minutes, cfg.difficulty, cfg.hard_limit_ticks,
                     cfg.water, cfg.snow, world.WorldStep(),
                     static_cast<unsigned long long>(ObservationSchemaV1Hash));
        std::fprintf(fp, "home_tactics %d %.4f %.4f %.4f %.4f\n",
                     static_cast<int>(cfg.home_tactics.Style), cfg.home_tactics.Mentality,
                     cfg.home_tactics.Pressing, cfg.home_tactics.Tempo, cfg.home_tactics.Width);
        std::fprintf(fp, "away_tactics %d %.4f %.4f %.4f %.4f\n",
                     static_cast<int>(cfg.away_tactics.Style), cfg.away_tactics.Mentality,
                     cfg.away_tactics.Pressing, cfg.away_tactics.Tempo, cfg.away_tactics.Width);
        std::fprintf(fp, "expected_hash 0x%016llx\n",
                     static_cast<unsigned long long>(ComputeWorldHash(world)));
        return std::fclose(fp) == 0;
    }

    bool VerifyReplayFile(const std::string& path, uint64_t& out_expected, uint64_t& out_replayed) const
    {
        std::ifstream in(path);
        if (!in.is_open()) return false;
        std::string magic;
        if (!(in >> magic) || magic != "YF_SNAP_V1") return false;
        FEnvConfig rcfg = cfg;
        uint32_t target_step = 0;
        uint64_t schema_hash = 0;
        out_expected = 0;
        std::string key;
        while (in >> key)
        {
            if (key == "seed") in >> rcfg.seed;
            else if (key == "minutes") in >> rcfg.minutes;
            else if (key == "difficulty") in >> rcfg.difficulty;
            else if (key == "hard_limit") in >> rcfg.hard_limit_ticks;
            else if (key == "water") in >> rcfg.water;
            else if (key == "snow") in >> rcfg.snow;
            else if (key == "target_step") in >> target_step;
            else if (key == "schema_hash") in >> std::hex >> schema_hash >> std::dec;
            else if (key == "expected_hash") in >> std::hex >> out_expected >> std::dec;
            else if (key == "home_tactics")
            {
                int st = 0;
                in >> st >> rcfg.home_tactics.Mentality >> rcfg.home_tactics.Pressing
                   >> rcfg.home_tactics.Tempo >> rcfg.home_tactics.Width;
                rcfg.home_tactics.Style = static_cast<EPlayStyle>(st);
            }
            else if (key == "away_tactics")
            {
                int st = 0;
                in >> st >> rcfg.away_tactics.Mentality >> rcfg.away_tactics.Pressing
                   >> rcfg.away_tactics.Tempo >> rcfg.away_tactics.Width;
                rcfg.away_tactics.Style = static_cast<EPlayStyle>(st);
            }
        }
        if (schema_hash != ObservationSchemaV1Hash) return false;
        FTrainEnv replay_env;
        replay_env.Reset(rcfg, nullptr, EPolicyMode::Off);
        for (uint32_t t = 0; t < target_step && !replay_env.Done(); ++t)
        {
            replay_env.Step();
        }
        out_replayed = ComputeWorldHash(replay_env.world);
        return out_replayed == out_expected;
    }
};

float MeanOvr(const FSimMatchWorld& w, int team)
{
    double sum = 0.0;
    for (int i = 0; i < 11; ++i) sum += w.Players[team * 11 + i].Profile.OVR;
    return static_cast<float>(sum / 11.0);
}

int Bucketize(float val, float step, int max_bucket)
{
    if (!std::isfinite(val) || val <= 0.f) return 0;
    return std::clamp(static_cast<int>(val / step), 0, max_bucket);
}

int ModeTestSnapshot(const Squads* squads, const std::string& tmp_snap_path)
{
    FEnvConfig cfg;
    cfg.seed = 2027;
    cfg.minutes = 2;
    if (squads)
    {
        const auto& h = squads->at({433, 100});
        const auto& a = squads->at({433, 101});
        cfg.home_players = h.players; cfg.home_anchors = h.board;
        cfg.away_players = a.players; cfg.away_anchors = a.board;
    }
    FTrainEnv env;
    env.Reset(cfg);
    for (int i = 0; i < 600 && !env.Done(); ++i) env.Step();

    const FTrainSnapshot snap = env.SaveSnapshot();
    const bool disk_saved = env.SaveReplayFile(tmp_snap_path);
    if (!disk_saved)
    {
        std::fprintf(stderr, "failed to save replay file %s\n", tmp_snap_path.c_str());
        return 1;
    }

    // Branch A: run 200 steps forward from snapshot
    for (int i = 0; i < 200 && !env.Done(); ++i) env.Step();
    const uint64_t hash_a = ComputeWorldHash(env.world);
    const int goals_a_h = env.world.HomeGoals, goals_a_a = env.world.AwayGoals;
    const unsigned dec_a = env.world.GetTacticalState().DecisionSerial;

    // Branch B: restore in-memory snapshot and re-run 200 steps
    env.LoadSnapshot(snap);
    for (int i = 0; i < 200 && !env.Done(); ++i) env.Step();
    const uint64_t hash_b = ComputeWorldHash(env.world);

    // Branch C: replay from disk header to snap.step
    uint64_t disk_exp = 0, disk_rep = 0;
    const bool disk_ok = env.VerifyReplayFile(tmp_snap_path, disk_exp, disk_rep);

    const bool mem_ok = (hash_a == hash_b && goals_a_h == env.world.HomeGoals &&
                         goals_a_a == env.world.AwayGoals &&
                         dec_a == env.world.GetTacticalState().DecisionSerial);

    std::printf(
        "{\"kind\":\"snapshot_test\",\"mem_resume_ok\":%s,\"disk_replay_ok\":%s,"
        "\"snap_step\":%u,\"hash_branch_a\":\"0x%016llx\",\"hash_branch_b\":\"0x%016llx\","
        "\"disk_expected\":\"0x%016llx\",\"disk_replayed\":\"0x%016llx\","
        "\"score\":\"%d-%d\",\"decisions\":%u}\n",
        mem_ok ? "true" : "false", disk_ok ? "true" : "false",
        snap.step,
        static_cast<unsigned long long>(hash_a),
        static_cast<unsigned long long>(hash_b),
        static_cast<unsigned long long>(disk_exp),
        static_cast<unsigned long long>(disk_rep),
        goals_a_h, goals_a_a, dec_a);
    return (mem_ok && disk_ok) ? 0 : 1;
}

int ModeCollect(const Squads* squads, uint32_t base_seed, int num_matches,
                int minutes, int hard_limit_ticks, const std::string& out_path)
{
    static const std::vector<std::string> feat_names = BuildFeatureNamesV1();
    if (feat_names.size() != ObservationFeatureDimV1)
    {
        std::fprintf(stderr, "internal error: feature name count %zu != %zu\n",
                     feat_names.size(), ObservationFeatureDimV1);
        return 3;
    }

    std::FILE* out = stdout;
    if (!out_path.empty())
    {
        out = std::fopen(out_path.c_str(), "w");
        if (!out) { std::fprintf(stderr, "failed to open %s\n", out_path.c_str()); return 2; }
    }

    struct Surf { float water, snow; };
    constexpr std::array<Surf, 3> kSurfs = {{{0.f, 0.f}, {0.8f, 0.f}, {0.f, 0.7f}}};
    constexpr std::array<int, 6> kClubs = {100, 101, 173, 109, 108, 102};
    constexpr std::array<EPlayStyle, 4> kStyles = {
        EPlayStyle::Possession, EPlayStyle::LongBall,
        EPlayStyle::QuickCounter, EPlayStyle::WingPlay,
    };

    int total_decisions = 0;
    for (int m = 0; m < num_matches; ++m)
    {
        FEnvConfig cfg;
        cfg.seed = base_seed + static_cast<uint32_t>(m) * 1009u;
        cfg.minutes = minutes;
        cfg.hard_limit_ticks = hard_limit_ticks;
        const auto& sf = kSurfs[m % kSurfs.size()];
        cfg.water = sf.water;
        cfg.snow = sf.snow;
        cfg.home_tactics.Style = kStyles[m % kStyles.size()];
        cfg.away_tactics.Style = kStyles[(m + 1) % kStyles.size()];
        char mid[64];
        std::snprintf(mid, sizeof(mid), "m_%04d_s%u", m, cfg.seed);
        cfg.match_id = mid;

        if (squads)
        {
            const int hc = kClubs[m % kClubs.size()];
            const int ac = kClubs[(m + 1 + (m / 6)) % kClubs.size()];
            const auto& h = squads->at({433, hc});
            const auto& a = squads->at({433, ac});
            cfg.home_players = h.players; cfg.home_anchors = h.board;
            cfg.away_players = a.players; cfg.away_anchors = a.board;
            char lp[64];
            std::snprintf(lp, sizeof(lp), "433_%d_vs_433_%d", hc, ac);
            cfg.lineup_pair = lp;
        }
        else
        {
            cfg.lineup_pair = "simcore_defaults";
        }

        FTrainEnv env;
        std::vector<CapturedDecision> captured;
        captured.reserve(512);
        FShadowCapturePolicy cap(&captured, &env.world);
        env.Reset(cfg, &cap, EPolicyMode::Shadow);

        uint64_t anom_cursor = 0;
        uint32_t anom_union = 0;
        int keeper_near_losses = 0;
        int infinite_backpasses = 0;
        const int max_steps = 45000;
        int steps = 0;

        // Track goal events by world step for exact 4s concede labeling.
        struct GoalMark { uint32_t step; int scoring_team; };
        std::vector<GoalMark> goal_marks;
        int last_hg = 0, last_ag = 0;

        while (!env.Done() && steps < max_steps)
        {
            const std::size_t prev_cap = captured.size();
            env.Step();
            ++steps;
            if (env.world.HomeGoals > last_hg)
            {
                goal_marks.push_back({env.world.WorldStep(), 0});
                last_hg = env.world.HomeGoals;
            }
            if (env.world.AwayGoals > last_ag)
            {
                goal_marks.push_back({env.world.WorldStep(), 1});
                last_ag = env.world.AwayGoals;
            }
            // Resolve execution outcome labels cheaply as match progresses.
            for (std::size_t i = 0; i < prev_cap; ++i)
            {
                auto& d = captured[i];
                if (d.executed_label >= 0) continue;
                const uint32_t age = env.world.WorldStep() - d.world_step;
                if (age > 240u) { d.executed_label = 0; continue; }
                const auto* sel = static_cast<const FPolicyCandidateView*>(nullptr);
                for (const auto& c : d.cands) if (c.Id == d.selected_id) { sel = &c; break; }
                if (!sel) { d.executed_label = 0; continue; }
                const EActionFamilyV1 fam = MapActionFamilyV1(sel->Action, d.context);
                if (fam == EActionFamilyV1::Shot)
                {
                    const int tg = (d.actor_team == 0) ? env.world.HomeGoals : env.world.AwayGoals;
                    if (tg > d.prev_team_goals || env.world.TeamStats[d.actor_team].ShotsOnTarget > d.prev_team_sot)
                        d.executed_label = 1;
                }
                else if (fam == EActionFamilyV1::GroundPass || fam == EActionFamilyV1::Through ||
                         fam == EActionFamilyV1::LoftCross || fam == EActionFamilyV1::KeeperDist)
                {
                    if (env.world.TeamStats[d.actor_team].PassesCompleted > d.prev_team_passes_done)
                        d.executed_label = 1;
                }
                else if (fam == EActionFamilyV1::Carry)
                {
                    if (age >= 36u && env.world.Ball.OwnerIdx == d.actor)
                        d.executed_label = 1;
                }
                else // Clear
                {
                    if (age >= 120u) d.executed_label = 1;
                }
            }
            while (anom_cursor < env.world.AnomalySerial())
            {
                const auto* rec = env.world.AnomalyAt(++anom_cursor);
                if (!rec) break;
                anom_union |= rec->Flags;
                if (rec->Flags & static_cast<uint32_t>(EAnomalyFlags::KeeperNearLoss)) ++keeper_near_losses;
                if (rec->Flags & static_cast<uint32_t>(EAnomalyFlags::InfiniteBackPass)) ++infinite_backpasses;
            }
        }

        const float home_ovr = MeanOvr(env.world, 0);
        const float away_ovr = MeanOvr(env.world, 1);

        // Compute dt_sec and concede_4s using full-match trace.
        for (std::size_t i = 0; i < captured.size(); ++i)
        {
            auto& d = captured[i];
            if (d.executed_label < 0) d.executed_label = 0;
            for (const auto& gm : goal_marks)
            {
                if (gm.step >= d.world_step && gm.step - d.world_step <= 240u &&
                    gm.scoring_team == (1 - d.actor_team))
                {
                    d.concede_4s = 1;
                    break;
                }
            }
            float next_dt = 2.f;
            for (std::size_t j = i + 1; j < captured.size(); ++j)
            {
                if (captured[j].actor_team == d.actor_team)
                {
                    next_dt = static_cast<float>(captured[j].world_step - d.world_step) * SimFixedDt;
                    break;
                }
            }
            d.dt_sec = std::clamp(next_dt, SimFixedDt, 15.f);
        }

        std::fprintf(out,
            "{\"kind\":\"header\",\"schema\":1,\"observation_schema_hash\":\"0x%016llx\","
            "\"match_id\":\"%s\",\"seed\":%u,\"lineup_pair\":\"%s\","
            "\"water\":%.2f,\"loose_snow\":%.2f,\"home_ovr\":%.2f,\"away_ovr\":%.2f,"
            "\"home_style\":%d,\"away_style\":%d,\"hard_limit_ticks\":%d}\n",
            static_cast<unsigned long long>(ObservationSchemaV1Hash),
            cfg.match_id.c_str(), cfg.seed, cfg.lineup_pair.c_str(),
            cfg.water, cfg.snow, home_ovr, away_ovr,
            static_cast<int>(cfg.home_tactics.Style), static_cast<int>(cfg.away_tactics.Style),
            cfg.hard_limit_ticks);

        for (const auto& d : captured)
        {
            const int own_g = (d.actor_team == 0) ? env.world.HomeGoals : env.world.AwayGoals;
            const int opp_g = (d.actor_team == 0) ? env.world.AwayGoals : env.world.HomeGoals;
            const int gd = own_g - opp_g;
            const float wdl = (gd > 0) ? 1.f : ((gd < 0) ? -1.f : 0.f);
            const EActionFamilyV1 sel_fam = [&]()
            {
                for (const auto& c : d.cands) if (c.Id == d.selected_id) return MapActionFamilyV1(c.Action, d.context);
                return EActionFamilyV1::Carry;
            }();

            std::fprintf(out,
                "{\"kind\":\"s5_decision\",\"match_id\":\"%s\",\"seed\":%u,\"lineup_pair\":\"%s\","
                "\"step\":%u,\"half\":%d,\"clock_ticks\":%d,\"actor\":%d,\"actor_team\":%d,"
                "\"context\":%d,\"selected_id\":%u,\"legacy_id\":%u,\"shot_id\":%u,"
                "\"action_family\":\"%s\",\"executed_success\":%d,\"concede_4s\":%d,"
                "\"goal_diff_terminal\":%d,\"wdl_terminal\":%.1f,\"dt_sec\":%.4f,"
                "\"team_ovr\":%.2f,\"opp_ovr\":%.2f,\"pressure\":%.4f,\"obs\":{",
                cfg.match_id.c_str(), cfg.seed, cfg.lineup_pair.c_str(),
                d.world_step, d.half, d.clock_ticks, d.actor, d.actor_team,
                static_cast<int>(d.context), d.selected_id, d.legacy_id, d.shot_id,
                ActionFamilyName(sel_fam), d.executed_label, d.concede_4s,
                gd, wdl, d.dt_sec,
                (d.actor_team == 0) ? home_ovr : away_ovr,
                (d.actor_team == 0) ? away_ovr : home_ovr,
                d.pressure);

            for (std::size_t fi = 0; fi < ObservationFeatureDimV1; ++fi)
            {
                const float fv = std::isfinite(d.obs_vec[fi]) ? d.obs_vec[fi] : 0.f;
                std::fprintf(out, "%s\"%s\":%.5g", fi > 0 ? "," : "", feat_names[fi].c_str(), fv);
            }
            std::fprintf(out, "},\"candidates\":[");
            for (std::size_t ci = 0; ci < d.cands.size(); ++ci)
            {
                const auto& c = d.cands[ci];
                const EActionFamilyV1 cfam = MapActionFamilyV1(c.Action, d.context);
                const float dx = c.CanonicalTarget.X - d.ball_pos_at_dec.X;
                const float dy = c.CanonicalTarget.Y - d.ball_pos_at_dec.Y;
                const float dist = std::sqrt(dx * dx + dy * dy);
                std::fprintf(out,
                    "%s{\"id\":%u,\"action\":%d,\"family\":\"%s\",\"receiver\":%d,"
                    "\"target\":[%.4f,%.4f,%.4f],\"target_x\":%.4f,\"target_y\":%.4f,\"target_z\":%.4f,"
                    "\"power\":%.4f,\"safety\":%.4f,\"legacy_score\":%.4f,\"travel_sec\":%.4f,"
                    "\"lane_open\":%.4f,\"receiver_gap\":%.4f,\"defender_margin\":%.4f,"
                    "\"continuation_delta\":%.4f,\"has_continuation\":%s,"
                    "\"skill\":%u,\"variant\":%u,\"chip\":%s,\"legal\":%s,"
                    "\"is_emergency_fallback\":%s,\"post_processed\":%s,"
                    "\"bucket_keys\":{\"dist_bin\":%d,\"pressure_bin\":%d,\"wet\":%d,\"snow\":%d}}",
                    ci > 0 ? "," : "",
                    c.Id, static_cast<int>(c.Action), ActionFamilyName(cfam), c.ReceiverRel,
                    c.CanonicalTarget.X, c.CanonicalTarget.Y, c.CanonicalTarget.Z,
                    c.CanonicalTarget.X, c.CanonicalTarget.Y, c.CanonicalTarget.Z,
                    c.Power, c.Safety, c.LegacyScore, c.TravelSec,
                    c.LaneOpen, c.ReceiverGap, c.DefenderMargin,
                    c.ContinuationDelta, c.bHasContinuation ? "true" : "false",
                    static_cast<unsigned>(c.Skill), static_cast<unsigned>(c.Variant),
                    c.bChip ? "true" : "false", c.bLegal ? "true" : "false",
                    c.bIsEmergencyFallback ? "true" : "false",
                    c.bPostProcessed ? "true" : "false",
                    Bucketize(dist, 10.f, 5), Bucketize(d.pressure, 0.25f, 3),
                    d.water > 0.2f ? 1 : 0, d.loose_snow > 0.2f ? 1 : 0);
            }
            std::fprintf(out, "]}\n");
            ++total_decisions;
        }

        const int extra_ticks = env.world.Clock().Ticks -
            (env.world.PeriodEnd() - env.world.PeriodStart()) * (40 * env.cfg.minutes);
        std::fprintf(out,
            "{\"kind\":\"outcome\",\"match_id\":\"%s\",\"seed\":%u,\"complete\":%s,"
            "\"steps\":%d,\"home_goals\":%d,\"away_goals\":%d,\"shots\":%d,\"passes\":%d,"
            "\"decisions\":%zu,\"anomalies\":%u,\"extra_play_ticks\":%d,"
            "\"keeper_near_losses\":%d,\"infinite_backpasses\":%d}\n",
            cfg.match_id.c_str(), cfg.seed, env.Done() ? "true" : "false",
            steps, env.world.HomeGoals, env.world.AwayGoals,
            env.world.TeamStats[0].Shots + env.world.TeamStats[1].Shots,
            env.world.TeamStats[0].PassesAttempted + env.world.TeamStats[1].PassesAttempted,
            captured.size(), anom_union, std::max(0, extra_ticks),
            keeper_near_losses, infinite_backpasses);
    }

    std::fprintf(stderr, "train_env collect: %d matches, %d decisions\n", num_matches, total_decisions);
    if (out != stdout) return std::fclose(out) == 0 ? 0 : 3;
    return 0;
}

int ModeInteractive(const Squads* squads, uint32_t seed, int minutes)
{
    FEnvConfig cfg;
    cfg.seed = seed;
    cfg.minutes = minutes;
    if (squads)
    {
        const auto& h = squads->at({433, 100});
        const auto& a = squads->at({433, 101});
        cfg.home_players = h.players; cfg.home_anchors = h.board;
        cfg.away_players = a.players; cfg.away_anchors = a.board;
    }
    FTrainEnv env;
    env.Reset(cfg);

    std::string line;
    while (std::getline(std::cin, line))
    {
        std::istringstream iss(line);
        std::string cmd;
        if (!(iss >> cmd)) continue;
        if (cmd == "quit") break;
        if (cmd == "reset")
        {
            uint32_t new_seed = seed;
            if (iss >> new_seed) cfg.seed = new_seed;
            env.Reset(cfg);
        }
        else if (cmd == "step")
        {
            int n = 1;
            iss >> n;
            n = std::clamp(n, 1, 600);
            for (int i = 0; i < n && !env.Done(); ++i) env.Step();
        }
        else
        {
            std::printf("{\"ok\":false,\"error\":\"unknown_cmd\"}\n");
            std::fflush(stdout);
            continue;
        }
        std::printf("{\"ok\":true,\"step\":%u,\"half\":%d,\"clock_ticks\":%d,\"score\":\"%d-%d\","
                    "\"decisions\":%u,\"done\":%s,\"hash\":\"0x%016llx\"}\n",
                    env.world.WorldStep(), env.world.Half, env.world.Clock().Ticks,
                    env.world.HomeGoals, env.world.AwayGoals,
                    env.world.GetTacticalState().DecisionSerial,
                    env.Done() ? "true" : "false",
                    static_cast<unsigned long long>(ComputeWorldHash(env.world)));
        std::fflush(stdout);
    }
    return 0;
}

bool ParseU32(const char* text, uint32_t& out)
{
    if (!text || *text < '0' || *text > '9') return false;
    errno = 0;
    char* end = nullptr;
    const unsigned long v = std::strtoul(text, &end, 10);
    if (errno || end == text || *end || v > UINT32_MAX) return false;
    out = static_cast<uint32_t>(v);
    return true;
}

bool ParseIntRange(const char* text, int lo, int hi, int& out)
{
    if (!text || *text < '0' || *text > '9') return false;
    errno = 0;
    char* end = nullptr;
    const long v = std::strtol(text, &end, 10);
    if (errno || end == text || *end || v < lo || v > hi) return false;
    out = static_cast<int>(v);
    return true;
}
} // namespace

int main(int argc, char** argv)
{
    std::string mode = "test-snapshot";
    std::string rosters_path;
    std::string out_path;
    std::string snap_path = "/tmp/yf_train_env_snap.txt";
    uint32_t seed = 2027;
    int matches = 6;
    int minutes = 2;
    int hard_limit = 0;

    for (int i = 1; i < argc; ++i)
    {
        if (std::strcmp(argv[i], "--mode") == 0 && i + 1 < argc) mode = argv[++i];
        else if (std::strcmp(argv[i], "--rosters") == 0 && i + 1 < argc) rosters_path = argv[++i];
        else if (std::strcmp(argv[i], "--out") == 0 && i + 1 < argc) out_path = argv[++i];
        else if (std::strcmp(argv[i], "--snap-path") == 0 && i + 1 < argc) snap_path = argv[++i];
        else if (std::strcmp(argv[i], "--seed") == 0 && i + 1 < argc)
        {
            if (!ParseU32(argv[++i], seed)) return 2;
        }
        else if (std::strcmp(argv[i], "--matches") == 0 && i + 1 < argc)
        {
            if (!ParseIntRange(argv[++i], 1, 5000, matches)) return 2;
        }
        else if (std::strcmp(argv[i], "--minutes") == 0 && i + 1 < argc)
        {
            if (!ParseIntRange(argv[++i], 1, 10, minutes)) return 2;
        }
        else if (std::strcmp(argv[i], "--extra-hard-limit") == 0 && i + 1 < argc)
        {
            if (!ParseIntRange(argv[++i], 0, 20000, hard_limit)) return 2;
        }
        else
        {
            std::fprintf(stderr,
                "usage: %s --mode collect|test-snapshot|interactive [--rosters PATH] "
                "[--seed U32] [--matches N] [--minutes M] [--extra-hard-limit TICKS] "
                "[--snap-path PATH] [--out PATH]\n", argv[0]);
            return 2;
        }
    }

    Squads loaded;
    const Squads* squads = nullptr;
    if (!rosters_path.empty())
    {
        loaded = load(rosters_path.c_str());
        squads = &loaded;
    }

    if (mode == "test-snapshot") return ModeTestSnapshot(squads, snap_path);
    if (mode == "collect") return ModeCollect(squads, seed, matches, minutes, hard_limit, out_path);
    if (mode == "interactive") return ModeInteractive(squads, seed, minutes);
    std::fprintf(stderr, "unknown mode: %s\n", mode.c_str());
    return 2;
}
