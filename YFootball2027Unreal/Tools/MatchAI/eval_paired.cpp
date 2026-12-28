// Paired fixed-seed evaluation harness for S6 (S6-01).
// Supports:
//   --compare-mode team-vs  : single-team IPolicy (legacy|analytic|model) vs legacy in same match
//   --compare-mode match-ab : match-wide config flags (S3 templates / S4 bundle) ON vs OFF per (seed, swap)
// Strictly separates hard_fallbacks from expected unsupported_context_fallbacks.
#include "SimCore/PolicyInterface.h"
#include "SimCore/PolicyModelLoader.h"
#include "SimCore/PolicyValue.h"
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
#include <vector>

using namespace YSim;

namespace
{
class FTeamScopedDelegatePolicy final : public IPolicy
{
public:
    FTeamScopedDelegatePolicy(const IPolicy* inner, int new_team)
        : Inner_(inner), NewTeam_(new_team)
    {
    }

    uint64_t PolicyHash() const override
    {
        return Inner_ ? (Inner_->PolicyHash() ^ 0x5445414D53434F50ull) : 0x4C45474143595630ull;
    }

    uint64_t ExpectedSchemaHash() const override
    {
        return Inner_ ? Inner_->ExpectedSchemaHash() : ObservationSchemaV1Hash;
    }

    bool Choose(const FObservationV1& obs,
                const FPolicyCandidateView* candidates,
                std::size_t count,
                FPolicyProposal& out) const override
    {
        if (!candidates || count == 0) return false;
        if (obs.ActorTeam != NewTeam_ || !Inner_)
        {
            for (std::size_t i = 0; i < count; ++i)
            {
                if (candidates[i].bIsLegacySelected)
                {
                    out.CandidateId = candidates[i].Id;
                    out.EstimatedExecuteProb = 0.5f;
                    out.EstimatedQ = candidates[i].LegacyScore;
                    out.Confidence = 0.f;
                    return true;
                }
            }
            return false;
        }
        return Inner_->Choose(obs, candidates, count, out);
    }

private:
    const IPolicy* Inner_ = nullptr;
    int NewTeam_ = 0;
};

struct S4Flags
{
    bool templates = false;
    bool shot_attr = false;
    bool keeper_safe = false;
    bool direct_fk = false;
    bool struct_pen = false;
    bool struct_corner = false;
    bool any() const
    {
        return templates || shot_attr || keeper_safe || direct_fk || struct_pen || struct_corner;
    }
};

struct LegStats
{
    int goals[2]{0, 0};
    int shots[2]{0, 0};
    float xg[2]{0.f, 0.f};
    int passes[2]{0, 0};
    float pass_pct[2]{0.f, 0.f};
    int offside[2]{0, 0};
    int fouls[2]{0, 0};
    int keeper_near_loss[2]{0, 0};
    int backpass_alarms[2]{0, 0};
    int max_added_ticks = 0;
    int static_ball_alarms = 0;
    int rapid_shot_alarms = 0;
    uint32_t hard_fallbacks = 0;
    uint32_t unsupported_fallbacks = 0;
};

struct PairRow
{
    uint32_t seed = 0;
    int swap = 0;
    const char* assembly = "";
    const char* surface = "";
    int style = 4;
    int home_goals = 0, away_goals = 0;
    int new_goals = 0, old_goals = 0;
    int new_shots = 0, old_shots = 0;
    float new_xg = 0.f, old_xg = 0.f;
    int new_passes = 0, old_passes = 0;
    float new_pass_pct = 0.f, old_pass_pct = 0.f;
    int new_offside = 0, old_offside = 0;
    int new_fouls = 0, old_fouls = 0;
    int new_keeper_near_loss = 0, old_keeper_near_loss = 0;
    int new_backpass_alarms = 0, old_backpass_alarms = 0;
    int max_added_ticks = 0;
    int static_ball_alarms = 0;
    int rapid_shot_alarms = 0;
    uint32_t new_hard_fallbacks = 0;
    uint32_t new_unsupported_fallbacks = 0;
};

bool IsHardFallback(EFallbackReason fb)
{
    return fb != EFallbackReason::None &&
           fb != EFallbackReason::PolicyOff &&
           fb != EFallbackReason::ShadowMode &&
           fb != EFallbackReason::UnsupportedContext;
}

void ApplyHomeChemistry(std::vector<FSimPlayerProfile>& players, float chem_score)
{
    const float scale = 1.f + (0.5f * std::floor(chem_score / 20.f)) / 100.f;
    for (auto& p : players)
    {
        p.ShortPass *= scale;
        p.LongPass *= scale;
        p.ThroughPass *= scale;
        p.Crossing *= scale;
        p.Vision *= scale;
    }
}

LegStats RunMatchCore(uint32_t seed, int swap, const char* assembly,
                      float water, float snow, int style_idx, int minutes, int hard_limit_ticks,
                      const S4Flags& flags, const Squads* squads,
                      const IPolicy* active_policy, bool use_policy_for_match)
{
    FSimMatchConfig cfg;
    cfg.RandomSeed = seed;
    cfg.RealDurationMinutes = minutes;
    cfg.DifficultyTier = 2;
    cfg.bHumanControlsHome = false;
    cfg.ExtraPlayHardLimitTicks = hard_limit_ticks;
    cfg.bEnableTeamShapeTemplates = flags.templates;
    cfg.bEnableShotChainAttribution = flags.shot_attr;
    cfg.bEnableKeeperSafeExit = flags.keeper_safe;
    cfg.bEnableDirectFreeKick = flags.direct_fk;
    cfg.bEnableStructuredPenalty = flags.struct_pen;
    cfg.bEnableStructuredCorner = flags.struct_corner;

    if (std::strcmp(assembly, "raw") == 0)
    {
        cfg.Tactics[0].Style = static_cast<EPlayStyle>(style_idx);
        cfg.Tactics[1] = FTeamTactics{};
    }
    else
    {
        cfg.Tactics[0] = FTeamTactics{};
        cfg.Tactics[1] = FTeamTactics{};
        cfg.Tactics[0].Style = static_cast<EPlayStyle>(style_idx);
        cfg.Tactics[1].Style = static_cast<EPlayStyle>(style_idx);
    }

    if (use_policy_for_match && active_policy)
    {
        cfg.PolicyMode = EPolicyMode::Enabled;
        cfg.Policy = active_policy;
        cfg.bTraceDecisions = true;
    }
    else
    {
        cfg.PolicyMode = EPolicyMode::Off;
        cfg.Policy = nullptr;
    }

    FSimMatchWorld w;
    if (squads)
    {
        const auto& h_base = squads->at({433, swap == 0 ? 100 : 101});
        const auto& a_base = squads->at({433, swap == 0 ? 101 : 100});
        std::vector<FSimPlayerProfile> h_p = h_base.players;
        if (std::strcmp(assembly, "raw") == 0) ApplyHomeChemistry(h_p, 60.f);
        w.Initialize(cfg, h_p, a_base.players, h_base.board, a_base.board);
    }
    else
    {
        w.Initialize(cfg, {}, {}, {}, {});
    }
    w.bAutoResumeHalfTime = true;
    w.SetSurface(water, snow);

    LegStats ls;
    uint64_t anom_cursor = 0;
    uint64_t trace_cursor = 0;
    int steps = 0;
    while (w.Phase != EMatchPhase::FullTime && steps < 45000)
    {
        w.Step(SimFixedDt, {});
        ++steps;
        const int reg_end = (w.PeriodEnd() - w.PeriodStart()) * (40 * minutes);
        if (w.Clock().Ticks > reg_end) ls.max_added_ticks = std::max(ls.max_added_ticks, w.Clock().Ticks - reg_end);
        while (anom_cursor < w.AnomalySerial())
        {
            const auto* rec = w.AnomalyAt(++anom_cursor);
            if (!rec) break;
            int actor_team = -1;
            if (const auto* ev = w.BallEventAt(rec->TriggerEventId))
            {
                if (ev->Actor >= 0 && ev->Actor < 22) actor_team = ev->Actor / 11;
            }
            if (rec->Flags & static_cast<uint32_t>(EAnomalyFlags::KeeperNearLoss))
            {
                if (actor_team == 0 || actor_team == 1) ++ls.keeper_near_loss[actor_team];
                else ++ls.keeper_near_loss[0];
            }
            if (rec->Flags & static_cast<uint32_t>(EAnomalyFlags::InfiniteBackPass))
            {
                if (actor_team == 0 || actor_team == 1) ++ls.backpass_alarms[actor_team];
                else ++ls.backpass_alarms[0];
            }
            if (rec->Flags & static_cast<uint32_t>(EAnomalyFlags::BallStaticUnclaimed)) ++ls.static_ball_alarms;
            if (rec->Flags & static_cast<uint32_t>(EAnomalyFlags::RapidShotBurst)) ++ls.rapid_shot_alarms;
        }
        if (use_policy_for_match)
        {
            while (trace_cursor < w.DecisionTraceSerial())
            {
                const auto* tr = w.DecisionTraceAt(++trace_cursor);
                if (!tr) break;
                if (tr->Fallback == EFallbackReason::UnsupportedContext)
                    ++ls.unsupported_fallbacks;
                else if (IsHardFallback(tr->Fallback))
                    ++ls.hard_fallbacks;
            }
        }
    }

    ls.goals[0] = w.HomeGoals;
    ls.goals[1] = w.AwayGoals;
    for (int t = 0; t < 2; ++t)
    {
        ls.shots[t] = w.TeamStats[t].Shots;
        ls.xg[t] = w.TeamStats[t].XG;
        ls.passes[t] = w.TeamStats[t].PassesAttempted;
        ls.pass_pct[t] = w.TeamStats[t].GetPassAccuracyPct();
        ls.offside[t] = w.TeamStats[t].Offsides;
        ls.fouls[t] = w.TeamStats[t].Fouls;
    }
    return ls;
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

bool ParseFloatRange(const char* text, float lo, float hi, float& out)
{
    errno = 0;
    char* end = nullptr;
    const float v = std::strtof(text, &end);
    if (errno || end == text || *end || !std::isfinite(v) || v < lo || v > hi) return false;
    out = v;
    return true;
}
} // namespace

int main(int argc, char** argv)
{
    std::string rosters_path;
    std::string policy_dir;
    std::string policy_kind = "legacy";
    std::string compare_mode = "team-vs";
    std::string out_path;
    std::string surface = "dry";
    std::string assembly = "standardized";
    uint32_t base_seed = 2027;
    int pairs = 8;
    int minutes = 2;
    int hard_limit = 0;
    int style_idx = 4;
    float c_max = 0.5f;
    bool allow_uncalibrated = false;
    S4Flags flags;

    for (int i = 1; i < argc; ++i)
    {
        if (std::strcmp(argv[i], "--rosters") == 0 && i + 1 < argc) rosters_path = argv[++i];
        else if (std::strcmp(argv[i], "--policy-dir") == 0 && i + 1 < argc) policy_dir = argv[++i];
        else if (std::strcmp(argv[i], "--policy-kind") == 0 && i + 1 < argc) policy_kind = argv[++i];
        else if (std::strcmp(argv[i], "--compare-mode") == 0 && i + 1 < argc) compare_mode = argv[++i];
        else if (std::strcmp(argv[i], "--out") == 0 && i + 1 < argc) out_path = argv[++i];
        else if (std::strcmp(argv[i], "--surface") == 0 && i + 1 < argc) surface = argv[++i];
        else if (std::strcmp(argv[i], "--assembly") == 0 && i + 1 < argc) assembly = argv[++i];
        else if (std::strcmp(argv[i], "--enable-templates") == 0) flags.templates = true;
        else if (std::strcmp(argv[i], "--enable-shot-attribution") == 0) flags.shot_attr = true;
        else if (std::strcmp(argv[i], "--enable-keeper-safe-exit") == 0) flags.keeper_safe = true;
        else if (std::strcmp(argv[i], "--enable-direct-fk") == 0) flags.direct_fk = true;
        else if (std::strcmp(argv[i], "--enable-struct-pen") == 0) flags.struct_pen = true;
        else if (std::strcmp(argv[i], "--enable-struct-corner") == 0) flags.struct_corner = true;
        else if (std::strcmp(argv[i], "--allow-uncalibrated") == 0) allow_uncalibrated = true;
        else if (std::strcmp(argv[i], "--seed") == 0 && i + 1 < argc)
        {
            if (!ParseU32(argv[++i], base_seed)) return 2;
        }
        else if (std::strcmp(argv[i], "--pairs") == 0 && i + 1 < argc)
        {
            if (!ParseIntRange(argv[++i], 1, 2000, pairs)) return 2;
        }
        else if (std::strcmp(argv[i], "--minutes") == 0 && i + 1 < argc)
        {
            if (!ParseIntRange(argv[++i], 1, 10, minutes)) return 2;
        }
        else if (std::strcmp(argv[i], "--hard-limit-ticks") == 0 && i + 1 < argc)
        {
            if (!ParseIntRange(argv[++i], 0, 20000, hard_limit)) return 2;
        }
        else if (std::strcmp(argv[i], "--style") == 0 && i + 1 < argc)
        {
            if (!ParseIntRange(argv[++i], 0, 4, style_idx)) return 2;
        }
        else if (std::strcmp(argv[i], "--c-max") == 0 && i + 1 < argc)
        {
            if (!ParseFloatRange(argv[++i], 0.f, 1.f, c_max)) return 2;
        }
        else
        {
            std::fprintf(stderr,
                "usage: %s [--rosters PATH] [--policy-kind legacy|analytic|model] [--policy-dir DIR] "
                "[--compare-mode team-vs|match-ab] [--c-max F] [--allow-uncalibrated] "
                "[--enable-templates] [--enable-shot-attribution] [--enable-keeper-safe-exit] "
                "[--enable-direct-fk] [--enable-struct-pen] [--enable-struct-corner] "
                "[--seed U32] [--pairs N] [--minutes M] [--surface dry|rain|snow|all] "
                "[--assembly standardized|raw|both] [--style 0..4] [--hard-limit-ticks TICKS] [--out CSV]\n",
                argv[0]);
            return 2;
        }
    }

    if (policy_kind != "legacy" && policy_kind != "analytic" && policy_kind != "model")
    {
        std::fprintf(stderr, "invalid --policy-kind: %s\n", policy_kind.c_str());
        return 2;
    }
    if (compare_mode != "team-vs" && compare_mode != "match-ab")
    {
        std::fprintf(stderr, "invalid --compare-mode: %s\n", compare_mode.c_str());
        return 2;
    }
    if (!policy_dir.empty() && policy_kind == "legacy") policy_kind = "model";
    if (surface != "dry" && surface != "rain" && surface != "snow" && surface != "all")
    {
        std::fprintf(stderr, "invalid --surface: %s\n", surface.c_str());
        return 2;
    }
    if (assembly != "standardized" && assembly != "raw" && assembly != "both")
    {
        std::fprintf(stderr, "invalid --assembly: %s\n", assembly.c_str());
        return 2;
    }

    Squads loaded;
    const Squads* squads = nullptr;
    if (!rosters_path.empty())
    {
        loaded = load(rosters_path.c_str());
        squads = &loaded;
    }

    PolicyModelLoader::FPolicyModel model;
    PolicyValue::FAnalyticValueConfig analytic_cfg;
    analytic_cfg.RankWeights.CMax = c_max;
    PolicyValue::FAnalyticValuePolicy analytic_pol(analytic_cfg);

    PolicyValue::FHybridPolicyConfig hybrid_cfg;
    hybrid_cfg.Analytic = analytic_cfg;
    hybrid_cfg.bRequireCalibrated = !allow_uncalibrated;
    std::unique_ptr<PolicyValue::FHybridModelPolicy> hybrid_pol;
    const IPolicy* inner_pol = nullptr;

    if (policy_kind == "analytic")
    {
        inner_pol = &analytic_pol;
    }
    else if (policy_kind == "model")
    {
        if (policy_dir.empty())
        {
            std::fprintf(stderr, "--policy-dir is required for --policy-kind model\n");
            return 2;
        }
        PolicyModelLoader::FLoadOptions opts;
        opts.bVerifySchemaHash = true;
        opts.bRequireCalibrated = !allow_uncalibrated;
        std::string err;
        if (!model.LoadFromDirectory(policy_dir, ObservationSchemaV1Hash, opts, &err))
        {
            std::fprintf(stderr, "failed to load policy bundle %s: %s\n", policy_dir.c_str(), err.c_str());
            return 1;
        }
        hybrid_pol = std::make_unique<PolicyValue::FHybridModelPolicy>(&model, hybrid_cfg);
        if (!hybrid_pol->IsValid())
        {
            std::fprintf(stderr, "hybrid policy rejected bundle: %s\n", hybrid_pol->ValidationError());
            return 1;
        }
        inner_pol = hybrid_pol.get();
    }

    std::FILE* out = stdout;
    if (!out_path.empty())
    {
        out = std::fopen(out_path.c_str(), "w");
        if (!out) { std::fprintf(stderr, "failed to open %s\n", out_path.c_str()); return 2; }
    }

    std::fprintf(out,
        "seed,swap,assembly,surface,style,home_goals,away_goals,new_goals,old_goals,"
        "new_shots,old_shots,new_xg,old_xg,new_passes,old_passes,new_pass_pct,old_pass_pct,"
        "new_offside,old_offside,new_fouls,old_fouls,new_keeper_near_loss,old_keeper_near_loss,"
        "new_backpass_alarms,old_backpass_alarms,max_added_ticks,static_ball_alarms,"
        "rapid_shot_alarms,new_fallbacks,new_hard_fallbacks,new_unsupported_fallbacks\n");

    struct SurfDef { const char* name; float water; float snow; };
    constexpr std::array<SurfDef, 3> kAllSurfs = {{
        {"dry", 0.f, 0.f}, {"rain", 0.8f, 0.f}, {"snow", 0.f, 0.7f},
    }};
    const S4Flags zero_flags;

    for (int p = 0; p < pairs; ++p)
    {
        const uint32_t seed = base_seed + static_cast<uint32_t>(p) * 1009u;
        const SurfDef sf = (surface == "all") ? kAllSurfs[p % 3]
            : (surface == "rain") ? kAllSurfs[1]
            : (surface == "snow") ? kAllSurfs[2] : kAllSurfs[0];
        const char* asm_name = (assembly == "both") ? ((p % 5 == 4) ? "raw" : "standardized") : assembly.c_str();

        for (int swap = 0; swap < 2; ++swap)
        {
            PairRow r;
            r.seed = seed;
            r.swap = swap;
            r.assembly = asm_name;
            r.surface = sf.name;
            r.style = style_idx;

            if (compare_mode == "match-ab")
            {
                const LegStats on = RunMatchCore(seed, swap, asm_name, sf.water, sf.snow,
                                                 style_idx, minutes, hard_limit, flags, squads,
                                                 inner_pol, inner_pol != nullptr);
                const LegStats off = RunMatchCore(seed, swap, asm_name, sf.water, sf.snow,
                                                  style_idx, minutes, hard_limit, zero_flags, squads,
                                                  nullptr, false);
                const int side = swap;
                r.home_goals = on.goals[0];
                r.away_goals = on.goals[1];
                r.new_goals = on.goals[side];
                r.old_goals = off.goals[side];
                r.new_shots = on.shots[side];
                r.old_shots = off.shots[side];
                r.new_xg = on.xg[side];
                r.old_xg = off.xg[side];
                r.new_passes = on.passes[side];
                r.old_passes = off.passes[side];
                r.new_pass_pct = on.pass_pct[side];
                r.old_pass_pct = off.pass_pct[side];
                r.new_offside = on.offside[side];
                r.old_offside = off.offside[side];
                r.new_fouls = on.fouls[side];
                r.old_fouls = off.fouls[side];
                r.new_keeper_near_loss = on.keeper_near_loss[side];
                r.old_keeper_near_loss = off.keeper_near_loss[side];
                r.new_backpass_alarms = on.backpass_alarms[side];
                r.old_backpass_alarms = off.backpass_alarms[side];
                r.max_added_ticks = on.max_added_ticks;
                r.static_ball_alarms = on.static_ball_alarms;
                r.rapid_shot_alarms = on.rapid_shot_alarms;
                r.new_hard_fallbacks = on.hard_fallbacks;
                r.new_unsupported_fallbacks = on.unsupported_fallbacks;
            }
            else
            {
                const int new_team = swap;
                const int old_team = 1 - swap;
                FTeamScopedDelegatePolicy scoped(inner_pol, new_team);
                const LegStats ls = RunMatchCore(seed, swap, asm_name, sf.water, sf.snow,
                                                 style_idx, minutes, hard_limit, flags, squads,
                                                 inner_pol ? &scoped : nullptr, inner_pol != nullptr);
                r.home_goals = ls.goals[0];
                r.away_goals = ls.goals[1];
                r.new_goals = ls.goals[new_team];
                r.old_goals = ls.goals[old_team];
                r.new_shots = ls.shots[new_team];
                r.old_shots = ls.shots[old_team];
                r.new_xg = ls.xg[new_team];
                r.old_xg = ls.xg[old_team];
                r.new_passes = ls.passes[new_team];
                r.old_passes = ls.passes[old_team];
                r.new_pass_pct = ls.pass_pct[new_team];
                r.old_pass_pct = ls.pass_pct[old_team];
                r.new_offside = ls.offside[new_team];
                r.old_offside = ls.offside[old_team];
                r.new_fouls = ls.fouls[new_team];
                r.old_fouls = ls.fouls[old_team];
                r.new_keeper_near_loss = ls.keeper_near_loss[new_team];
                r.old_keeper_near_loss = ls.keeper_near_loss[old_team];
                r.new_backpass_alarms = ls.backpass_alarms[new_team];
                r.old_backpass_alarms = ls.backpass_alarms[old_team];
                r.max_added_ticks = ls.max_added_ticks;
                r.static_ball_alarms = ls.static_ball_alarms;
                r.rapid_shot_alarms = ls.rapid_shot_alarms;
                r.new_hard_fallbacks = ls.hard_fallbacks;
                r.new_unsupported_fallbacks = ls.unsupported_fallbacks;
            }

            std::fprintf(out,
                "%u,%d,%s,%s,%d,%d,%d,%d,%d,%d,%d,%.4f,%.4f,%d,%d,%.2f,%.2f,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%u,%u,%u\n",
                r.seed, r.swap, r.assembly, r.surface, r.style,
                r.home_goals, r.away_goals, r.new_goals, r.old_goals,
                r.new_shots, r.old_shots, r.new_xg, r.old_xg,
                r.new_passes, r.old_passes, r.new_pass_pct, r.old_pass_pct,
                r.new_offside, r.old_offside, r.new_fouls, r.old_fouls,
                r.new_keeper_near_loss, r.old_keeper_near_loss,
                r.new_backpass_alarms, r.old_backpass_alarms,
                r.max_added_ticks, r.static_ball_alarms, r.rapid_shot_alarms,
                r.new_hard_fallbacks, r.new_hard_fallbacks, r.new_unsupported_fallbacks);
        }
    }

    if (out != stdout) return std::fclose(out) == 0 ? 0 : 3;
    return 0;
}
