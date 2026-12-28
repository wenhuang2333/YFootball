// Throughput & latency benchmark for PolicyMode::{Off, Shadow, Enabled} (S6-02).
// Supports --policy-kind legacy|analytic|model (via FAnalyticValuePolicy / FHybridModelPolicy).
// Reports steps/sec, per-step P50/P95/P99 (vs <1.8 ms), per-decision policy P50/P95/P99 (vs <0.20 ms),
// hard_fallbacks vs unsupported_context_fallbacks, truncation, and peak RSS.
#include "SimCore/PolicyInterface.h"
#include "SimCore/PolicyModelLoader.h"
#include "SimCore/PolicyValue.h"
#include "SimCore/SimMatchCore.h"
#include "Tools/MatchAI/Fixtures.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <sys/resource.h>
#include <vector>

using namespace YSim;

namespace
{
class FBenchLegacyPolicy final : public IPolicy
{
public:
    uint64_t PolicyHash() const override { return 0x42454E43484C4547ull; }
    uint64_t ExpectedSchemaHash() const override { return ObservationSchemaV1Hash; }

    bool Choose(const FObservationV1&,
                const FPolicyCandidateView* candidates,
                std::size_t count,
                FPolicyProposal& out) const override
    {
        if (!candidates || count == 0) return false;
        uint32_t id = candidates[0].Id;
        float best_score = -1e30f;
        for (std::size_t i = 0; i < count; ++i)
        {
            if (candidates[i].bIsLegacySelected)
            {
                id = candidates[i].Id;
                best_score = candidates[i].LegacyScore;
                break;
            }
            if (candidates[i].bLegal && candidates[i].LegacyScore > best_score)
            {
                best_score = candidates[i].LegacyScore;
                id = candidates[i].Id;
            }
        }
        out.CandidateId = id;
        out.EstimatedExecuteProb = 0.5f;
        out.EstimatedQ = best_score;
        out.Confidence = 1.f;
        return true;
    }
};

double Percentile(std::vector<double>& v, double p)
{
    if (v.empty()) return 0.0;
    const double idx = p * static_cast<double>(v.size() - 1);
    const std::size_t lo = static_cast<std::size_t>(std::floor(idx));
    const std::size_t hi = std::min(lo + 1, v.size() - 1);
    const double frac = idx - static_cast<double>(lo);
    return v[lo] + frac * (v[hi] - v[lo]);
}

const char* FallbackName(EFallbackReason fb)
{
    switch (fb)
    {
    case EFallbackReason::None: return "None";
    case EFallbackReason::PolicyOff: return "PolicyOff";
    case EFallbackReason::ShadowMode: return "ShadowMode";
    case EFallbackReason::NullPolicy: return "NullPolicy";
    case EFallbackReason::NulloptReturned: return "NulloptReturned";
    case EFallbackReason::CandidatesTruncated: return "CandidatesTruncated";
    case EFallbackReason::LegacyMissingInList: return "LegacyMissingInList";
    case EFallbackReason::UnknownCandidateId: return "UnknownCandidateId";
    case EFallbackReason::CandidateIllegal: return "CandidateIllegal";
    case EFallbackReason::NonFiniteValue: return "NonFiniteValue";
    case EFallbackReason::BudgetExceeded: return "BudgetExceeded";
    case EFallbackReason::SchemaMismatch: return "SchemaMismatch";
    case EFallbackReason::AutoCircuitBreak: return "AutoCircuitBreak";
    case EFallbackReason::UnsupportedContext: return "UnsupportedContext";
    }
    return "Unknown";
}

bool IsHardFallback(EFallbackReason fb)
{
    return fb != EFallbackReason::None &&
           fb != EFallbackReason::PolicyOff &&
           fb != EFallbackReason::ShadowMode &&
           fb != EFallbackReason::UnsupportedContext;
}

struct ModeReport
{
    const char* mode_name = "";
    int matches = 0;
    uint64_t total_steps = 0;
    uint64_t total_goals = 0;
    uint64_t total_decisions = 0;
    uint64_t traced_decisions = 0;
    uint64_t truncated = 0;
    uint64_t hard_fallbacks = 0;
    uint64_t unsupported_fallbacks = 0;
    double wall_sec = 0.0;
    double step_p50_us = 0.0, step_p95_us = 0.0, step_p99_us = 0.0;
    double pol_p50_us = 0.0, pol_p95_us = 0.0, pol_p99_us = 0.0;
    std::array<uint64_t, 14> fallback_counts{};
};

ModeReport RunMode(EPolicyMode mode, const char* mode_name, const IPolicy* policy,
                   int matches, int minutes, uint32_t base_seed, int hard_limit_ticks,
                   bool enable_templates, const Squads* squads)
{
    ModeReport rep;
    rep.mode_name = mode_name;
    rep.matches = matches;
    std::vector<double> step_us;
    std::vector<double> pol_us;
    step_us.reserve(static_cast<std::size_t>(matches) * 14000u);
    pol_us.reserve(static_cast<std::size_t>(matches) * 250u);

    const auto wall_start = std::chrono::steady_clock::now();
    for (int m = 0; m < matches; ++m)
    {
        FSimMatchConfig cfg;
        cfg.RandomSeed = base_seed + static_cast<uint32_t>(m) * 1009u;
        cfg.RealDurationMinutes = minutes;
        cfg.DifficultyTier = 2;
        cfg.bHumanControlsHome = false;
        cfg.ExtraPlayHardLimitTicks = hard_limit_ticks;
        cfg.bEnableTeamShapeTemplates = enable_templates;
        cfg.PolicyMode = mode;
        cfg.Policy = (mode == EPolicyMode::Off) ? nullptr : policy;
        cfg.bTraceDecisions = (mode != EPolicyMode::Off);

        FSimMatchWorld w;
        if (squads)
        {
            const auto& h = squads->at({433, (m % 2 == 0) ? 100 : 101});
            const auto& a = squads->at({433, (m % 2 == 0) ? 101 : 100});
            w.Initialize(cfg, h.players, a.players, h.board, a.board);
        }
        else
        {
            w.Initialize(cfg, {}, {}, {}, {});
        }
        w.bAutoResumeHalfTime = true;

        uint64_t trace_cursor = 0;
        int steps = 0;
        while (w.Phase != EMatchPhase::FullTime && steps < 45000)
        {
            const auto t0 = std::chrono::steady_clock::now();
            w.Step(SimFixedDt, {});
            const auto t1 = std::chrono::steady_clock::now();
            ++steps;
            step_us.push_back(std::chrono::duration<double, std::micro>(t1 - t0).count());

            while (trace_cursor < w.DecisionTraceSerial())
            {
                const auto* tr = w.DecisionTraceAt(++trace_cursor);
                if (!tr) break;
                ++rep.traced_decisions;
                if (tr->Truncated) ++rep.truncated;
                const auto fi = static_cast<std::size_t>(tr->Fallback);
                if (fi < rep.fallback_counts.size()) ++rep.fallback_counts[fi];
                if (tr->Fallback == EFallbackReason::UnsupportedContext) ++rep.unsupported_fallbacks;
                else if (IsHardFallback(tr->Fallback)) ++rep.hard_fallbacks;
                if (tr->ElapsedUs > 0.f) pol_us.push_back(static_cast<double>(tr->ElapsedUs));
            }
        }
        rep.total_steps += static_cast<uint64_t>(steps);
        rep.total_goals += static_cast<uint64_t>(w.HomeGoals + w.AwayGoals);
        rep.total_decisions += static_cast<uint64_t>(w.GetTacticalState().DecisionSerial);
    }
    const auto wall_end = std::chrono::steady_clock::now();
    rep.wall_sec = std::chrono::duration<double>(wall_end - wall_start).count();

    std::sort(step_us.begin(), step_us.end());
    std::sort(pol_us.begin(), pol_us.end());
    rep.step_p50_us = Percentile(step_us, 0.50);
    rep.step_p95_us = Percentile(step_us, 0.95);
    rep.step_p99_us = Percentile(step_us, 0.99);
    rep.pol_p50_us = Percentile(pol_us, 0.50);
    rep.pol_p95_us = Percentile(pol_us, 0.95);
    rep.pol_p99_us = Percentile(pol_us, 0.99);
    return rep;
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
    std::string out_path;
    uint32_t base_seed = 2027;
    int matches = 20;
    int minutes = 2;
    int hard_limit = 0;
    float c_max = 0.5f;
    bool enable_templates = false;
    bool allow_uncalibrated = false;

    for (int i = 1; i < argc; ++i)
    {
        if (std::strcmp(argv[i], "--rosters") == 0 && i + 1 < argc) rosters_path = argv[++i];
        else if (std::strcmp(argv[i], "--policy-dir") == 0 && i + 1 < argc) policy_dir = argv[++i];
        else if (std::strcmp(argv[i], "--policy-kind") == 0 && i + 1 < argc) policy_kind = argv[++i];
        else if (std::strcmp(argv[i], "--out") == 0 && i + 1 < argc) out_path = argv[++i];
        else if (std::strcmp(argv[i], "--enable-templates") == 0) enable_templates = true;
        else if (std::strcmp(argv[i], "--allow-uncalibrated") == 0) allow_uncalibrated = true;
        else if (std::strcmp(argv[i], "--seed") == 0 && i + 1 < argc)
        {
            if (!ParseU32(argv[++i], base_seed)) return 2;
        }
        else if (std::strcmp(argv[i], "--matches") == 0 && i + 1 < argc)
        {
            if (!ParseIntRange(argv[++i], 1, 1000, matches)) return 2;
        }
        else if (std::strcmp(argv[i], "--minutes") == 0 && i + 1 < argc)
        {
            if (!ParseIntRange(argv[++i], 1, 10, minutes)) return 2;
        }
        else if (std::strcmp(argv[i], "--hard-limit-ticks") == 0 && i + 1 < argc)
        {
            if (!ParseIntRange(argv[++i], 0, 20000, hard_limit)) return 2;
        }
        else if (std::strcmp(argv[i], "--c-max") == 0 && i + 1 < argc)
        {
            if (!ParseFloatRange(argv[++i], 0.f, 1.f, c_max)) return 2;
        }
        else
        {
            std::fprintf(stderr,
                "usage: %s [--rosters PATH] [--policy-kind legacy|analytic|model] [--policy-dir DIR] "
                "[--c-max F] [--allow-uncalibrated] [--enable-templates] [--hard-limit-ticks TICKS] "
                "[--seed U32] [--matches N] [--minutes M] [--out JSON]\n", argv[0]);
            return 2;
        }
    }

    if (!policy_dir.empty() && policy_kind == "legacy") policy_kind = "model";
    if (policy_kind != "legacy" && policy_kind != "analytic" && policy_kind != "model")
    {
        std::fprintf(stderr, "invalid --policy-kind: %s\n", policy_kind.c_str());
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
    FBenchLegacyPolicy legacy_pol;
    PolicyValue::FAnalyticValueConfig acfg;
    acfg.RankWeights.CMax = c_max;
    PolicyValue::FAnalyticValuePolicy analytic_pol(acfg);
    PolicyValue::FHybridPolicyConfig hcfg;
    hcfg.Analytic = acfg;
    hcfg.bRequireCalibrated = !allow_uncalibrated;
    std::unique_ptr<PolicyValue::FHybridModelPolicy> hybrid_pol;
    const IPolicy* active_pol = &legacy_pol;

    if (policy_kind == "analytic")
    {
        active_pol = &analytic_pol;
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
        hybrid_pol = std::make_unique<PolicyValue::FHybridModelPolicy>(&model, hcfg);
        if (!hybrid_pol->IsValid())
        {
            std::fprintf(stderr, "hybrid policy invalid: %s\n", hybrid_pol->ValidationError());
            return 1;
        }
        active_pol = hybrid_pol.get();
    }

    const ModeReport off = RunMode(EPolicyMode::Off, "off", nullptr, matches, minutes, base_seed, hard_limit, enable_templates, squads);
    const ModeReport shadow = RunMode(EPolicyMode::Shadow, "shadow", active_pol, matches, minutes, base_seed, hard_limit, enable_templates, squads);
    const ModeReport enabled = RunMode(EPolicyMode::Enabled, "enabled", active_pol, matches, minutes, base_seed, hard_limit, enable_templates, squads);

    struct rusage ru{};
    getrusage(RUSAGE_SELF, &ru);
#if defined(__APPLE__)
    const double peak_rss_mb = static_cast<double>(ru.ru_maxrss) / (1024.0 * 1024.0);
#else
    const double peak_rss_mb = static_cast<double>(ru.ru_maxrss) / 1024.0;
#endif

    const bool shadow_exact = (off.total_steps == shadow.total_steps &&
                               off.total_goals == shadow.total_goals &&
                               off.total_decisions == shadow.total_decisions);
    const bool step_budget_ok = (enabled.step_p99_us < 1800.0);
    const bool pol_budget_ok = (enabled.pol_p99_us < 200.0);

    std::FILE* out = stdout;
    if (!out_path.empty())
    {
        out = std::fopen(out_path.c_str(), "w");
        if (!out) { std::fprintf(stderr, "failed to open %s\n", out_path.c_str()); return 2; }
    }

    auto emit_mode = [&](const ModeReport& m, bool trailing_comma)
    {
        const double sps = m.wall_sec > 0.0 ? static_cast<double>(m.total_steps) / m.wall_sec : 0.0;
        const double trunc_rate = m.traced_decisions > 0
            ? static_cast<double>(m.truncated) / static_cast<double>(m.traced_decisions) : 0.0;
        std::fprintf(out,
            "    \"%s\": {\"matches\":%d,\"steps\":%llu,\"goals\":%llu,\"decisions\":%llu,"
            "\"traced_decisions\":%llu,\"truncated\":%llu,\"truncation_rate\":%.6f,"
            "\"hard_fallbacks\":%llu,\"unsupported_context_fallbacks\":%llu,"
            "\"wall_sec\":%.4f,\"steps_per_sec\":%.1f,"
            "\"step_p50_us\":%.3f,\"step_p95_us\":%.3f,\"step_p99_us\":%.3f,\"step_p99_ms\":%.4f,"
            "\"policy_p50_us\":%.3f,\"policy_p95_us\":%.3f,\"policy_p99_us\":%.3f,\"policy_p99_ms\":%.4f,"
            "\"fallbacks\":{",
            m.mode_name, m.matches,
            static_cast<unsigned long long>(m.total_steps),
            static_cast<unsigned long long>(m.total_goals),
            static_cast<unsigned long long>(m.total_decisions),
            static_cast<unsigned long long>(m.traced_decisions),
            static_cast<unsigned long long>(m.truncated), trunc_rate,
            static_cast<unsigned long long>(m.hard_fallbacks),
            static_cast<unsigned long long>(m.unsupported_fallbacks),
            m.wall_sec, sps,
            m.step_p50_us, m.step_p95_us, m.step_p99_us, m.step_p99_us / 1000.0,
            m.pol_p50_us, m.pol_p95_us, m.pol_p99_us, m.pol_p99_us / 1000.0);
        bool first = true;
        for (std::size_t i = 0; i < m.fallback_counts.size(); ++i)
        {
            if (m.fallback_counts[i] == 0) continue;
            std::fprintf(out, "%s\"%s\":%llu", first ? "" : ",",
                         FallbackName(static_cast<EFallbackReason>(i)),
                         static_cast<unsigned long long>(m.fallback_counts[i]));
            first = false;
        }
        std::fprintf(out, "}}%s\n", trailing_comma ? "," : "");
    };

    std::fprintf(out, "{\n");
    std::fprintf(out, "  \"policy_kind\": \"%s\", \"matches\": %d, \"minutes\": %d, \"seed\": %u, \"hard_limit_ticks\": %d, \"templates\": %s,\n",
                 policy_kind.c_str(), matches, minutes, base_seed, hard_limit, enable_templates ? "true" : "false");
    std::fprintf(out, "  \"peak_rss_mb\": %.2f,\n", peak_rss_mb);
    std::fprintf(out, "  \"shadow_matches_off\": %s,\n", shadow_exact ? "true" : "false");
    std::fprintf(out, "  \"budgets\": {\"step_p99_lt_1_8ms\": %s, \"policy_p99_lt_0_20ms\": %s},\n",
                 step_budget_ok ? "true" : "false", pol_budget_ok ? "true" : "false");
    std::fprintf(out, "  \"modes\": {\n");
    emit_mode(off, true);
    emit_mode(shadow, true);
    emit_mode(enabled, false);
    std::fprintf(out, "  }\n}\n");

    if (out != stdout) return std::fclose(out) == 0 ? 0 : 3;
    return (shadow_exact && step_budget_ok && pol_budget_ok) ? 0 : 1;
}
