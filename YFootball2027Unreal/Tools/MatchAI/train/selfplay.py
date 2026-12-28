"""Self-play policy pool orchestrator with hard <=25% self ratio and anomaly gate.

Supports invoking a configurable headless eval/rollout CLI binary via subprocess
as well as a deterministic synthetic dry-run adapter for unit tests and offline checks.
"""

from __future__ import annotations

from dataclasses import dataclass, field
from typing import Any, Callable, Mapping, Sequence
import argparse
import json
import subprocess

import numpy as np


REQUIRED_STYLES: tuple[str, ...] = ("Possession", "LongBall", "QuickCounter", "WingPlay")
REQUIRED_WEATHERS: tuple[str, ...] = ("dry", "rain", "snow")
MAX_SELF_PLAY_FRACTION = 0.25

ANOMALY_NAMES: tuple[str, ...] = (
    "infinite_backpass",
    "suicide_short_pass",
    "shot_spam",
    "extra_play_exploit",
    "keeper_blunder_spike",
)


@dataclass(frozen=True)
class OpponentEntry:
    name: str
    kind: str  # "self" | "legacy" | "champion" | "style"
    weight: float
    style: str = "Balanced"
    roster_tier: str = "balanced"  # "weak" | "balanced" | "strong"
    weather: str = "dry"
    policy_dir: str = ""


@dataclass(frozen=True)
class PoolMatchTask:
    match_id: str
    seed: int
    lineup_pair: str
    opponent: OpponentEntry
    weather: str
    roster_tier: str
    swap_sides: bool


@dataclass
class AnomalyThresholds:
    max_infinite_backpass_rate: float = 0.02
    max_suicide_short_pass_rate: float = 0.03
    max_shot_spam_rate: float = 0.02
    max_extra_play_exploit_rate: float = 0.0
    max_keeper_blunder_spike_ratio: float = 1.25


@dataclass
class PoolEvalSummary:
    candidate_name: str
    accepted: bool
    rejected_reasons: list[str]
    total_matches: int
    self_play_fraction: float
    mean_goal_diff: float
    anomaly_rates: dict[str, float]
    by_opponent_kind: dict[str, float]
    by_weather: dict[str, float]
    by_style: dict[str, float]


def validate_opponent_pool(pool: Sequence[OpponentEntry]) -> float:
    """Hard-enforce self-play <= 25% and coverage of legacy, 4 styles, weak/strong, dry/rain/snow."""
    if not pool:
        raise ValueError("Opponent pool must not be empty")
    total_w = sum(e.weight for e in pool)
    if total_w <= 0.0 or any(e.weight < 0.0 for e in pool):
        raise ValueError("Opponent weights must be non-negative with positive sum")

    self_w = sum(e.weight for e in pool if e.kind == "self")
    self_frac = self_w / total_w
    if self_frac > MAX_SELF_PLAY_FRACTION + 1e-9:
        raise ValueError(
            f"Self-play fraction {self_frac:.3f} exceeds hard cap {MAX_SELF_PLAY_FRACTION:.2f}"
        )

    kinds = {e.kind for e in pool}
    if "legacy" not in kinds:
        raise ValueError("Opponent pool must include at least one 'legacy' baseline entry")

    styles = {e.style for e in pool if e.kind == "style"}
    missing_styles = set(REQUIRED_STYLES) - styles
    if missing_styles:
        raise ValueError(f"Opponent pool missing required styles: {sorted(missing_styles)}")

    tiers = {e.roster_tier for e in pool}
    for req_tier in ("weak", "strong"):
        if req_tier not in tiers:
            raise ValueError(f"Opponent pool missing required roster_tier: {req_tier}")

    weathers = {e.weather for e in pool}
    missing_weathers = set(REQUIRED_WEATHERS) - weathers
    if missing_weathers:
        raise ValueError(f"Opponent pool missing required weathers: {sorted(missing_weathers)}")

    return float(self_frac)


def assert_disjoint_seed_lineup_pools(
    train_seeds: Sequence[int],
    eval_seeds: Sequence[int],
    train_lineups: Sequence[str],
    eval_lineups: Sequence[str],
) -> None:
    """Strictly separate training and evaluation seed & lineup pools."""
    seed_overlap = set(train_seeds) & set(eval_seeds)
    if seed_overlap:
        raise ValueError(f"Train/eval seed pool overlap detected: {sorted(seed_overlap)}")
    lineup_overlap = set(train_lineups) & set(eval_lineups)
    if lineup_overlap:
        raise ValueError(f"Train/eval lineup pool overlap detected: {sorted(lineup_overlap)}")


def default_opponent_pool(
    candidate_dir: str = "",
    champion_dirs: Sequence[str] = (),
) -> list[OpponentEntry]:
    """Default compliant pool: 20% self, 20% legacy, 20% champions, 40% 4 styles (weak/strong, dry/rain/snow)."""
    pool: list[OpponentEntry] = [
        OpponentEntry("self_mirror", "self", 0.20, "Balanced", "balanced", "dry", candidate_dir),
        OpponentEntry("legacy_baseline", "legacy", 0.20, "Balanced", "weak", "dry", ""),
        OpponentEntry("style_possession", "style", 0.10, "Possession", "strong", "dry", ""),
        OpponentEntry("style_longball", "style", 0.10, "LongBall", "weak", "rain", ""),
        OpponentEntry("style_quickcounter", "style", 0.10, "QuickCounter", "strong", "snow", ""),
        OpponentEntry("style_wingplay", "style", 0.10, "WingPlay", "balanced", "rain", ""),
    ]
    if champion_dirs:
        per_champ = 0.20 / len(champion_dirs)
        for i, d in enumerate(champion_dirs):
            pool.append(OpponentEntry(f"champion_{i}", "champion", per_champ, "Balanced", "strong", "dry", d))
    else:
        pool.append(OpponentEntry("champion_prev_legacy", "champion", 0.20, "Balanced", "strong", "dry", ""))
    return pool


def build_pool_schedule(
    pool: Sequence[OpponentEntry],
    seeds: Sequence[int],
    lineup_pairs: Sequence[str],
    *,
    num_pairs: int,
    rng_seed: int = 2027,
) -> list[PoolMatchTask]:
    """Build deterministic paired match schedule respecting exact <=25% self-play cap."""
    validate_opponent_pool(pool)
    if not seeds or not lineup_pairs or num_pairs <= 0:
        raise ValueError("seeds, lineup_pairs must be non-empty and num_pairs > 0")

    total_w = sum(e.weight for e in pool)
    non_self_indices = [i for i, e in enumerate(pool) if e.kind != "self"]
    if not non_self_indices:
        raise ValueError("Opponent pool must include at least one non-self entry")
    if num_pairs < len(non_self_indices):
        raise ValueError(
            f"Infeasible num_pairs={num_pairs}: need at least {len(non_self_indices)} pairs to cover all non-self entries"
        )

    raw_counts = [int(round(num_pairs * (e.weight / total_w))) for e in pool]
    max_self_pairs = int(np.floor(MAX_SELF_PLAY_FRACTION * num_pairs + 1e-9))
    for i, e in enumerate(pool):
        if e.kind == "self":
            if raw_counts[i] > max_self_pairs:
                raw_counts[i] = max_self_pairs
        elif raw_counts[i] < 1:
            raw_counts[i] = 1

    # Distribute surplus/deficit across non-self entries with strict iteration bound.
    diff = num_pairs - sum(raw_counts)
    self_indices = [i for i, e in enumerate(pool) if e.kind == "self"]
    cursor = 0
    max_iters = abs(diff) + len(pool) * 2 + 1
    while diff != 0 and cursor < max_iters:
        if diff > 0:
            raw_counts[non_self_indices[cursor % len(non_self_indices)]] += 1
            diff -= 1
        else:
            # Prefer trimming self entries first, then non-self entries strictly above 1.
            trimmed = False
            for idx in self_indices:
                if raw_counts[idx] > 0:
                    raw_counts[idx] -= 1
                    diff += 1
                    trimmed = True
                    break
            if not trimmed:
                idx = non_self_indices[cursor % len(non_self_indices)]
                if raw_counts[idx] > 1:
                    raw_counts[idx] -= 1
                    diff += 1
        cursor += 1
    if diff != 0:
        raise ValueError(
            f"Failed to construct feasible schedule for num_pairs={num_pairs} (residual diff={diff})"
        )

    # Verify integer schedule keeps self <= 25%.
    total_self_pairs = sum(c for c, e in zip(raw_counts, pool) if e.kind == "self")
    if total_self_pairs / num_pairs > MAX_SELF_PLAY_FRACTION + 1e-9:
        raise ValueError(f"Scheduled self pairs {total_self_pairs}/{num_pairs} > 0.25")

    rng = np.random.default_rng(rng_seed)
    tasks: list[PoolMatchTask] = []
    pair_idx = 0
    for entry, cnt in zip(pool, raw_counts):
        for _ in range(cnt):
            s = int(seeds[int(rng.integers(0, len(seeds)))])
            lp = str(lineup_pairs[int(rng.integers(0, len(lineup_pairs)))])
            for swap in (False, True):
                tasks.append(PoolMatchTask(
                    match_id=f"sp_{pair_idx}_{1 if swap else 0}_{entry.name}_s{s}",
                    seed=s,
                    lineup_pair=lp,
                    opponent=entry,
                    weather=entry.weather,
                    roster_tier=entry.roster_tier,
                    swap_sides=swap,
                ))
            pair_idx += 1
    return tasks


def check_anomaly_alarms(
    anomaly_rates: Mapping[str, float],
    thresholds: AnomalyThresholds = AnomalyThresholds(),
) -> list[str]:
    """Return rejection reasons for any triggered anomaly alarm."""
    reasons: list[str] = []
    if anomaly_rates.get("infinite_backpass", 0.0) > thresholds.max_infinite_backpass_rate:
        reasons.append(f"infinite_backpass={anomaly_rates['infinite_backpass']:.4f}")
    if anomaly_rates.get("suicide_short_pass", 0.0) > thresholds.max_suicide_short_pass_rate:
        reasons.append(f"suicide_short_pass={anomaly_rates['suicide_short_pass']:.4f}")
    if anomaly_rates.get("shot_spam", 0.0) > thresholds.max_shot_spam_rate:
        reasons.append(f"shot_spam={anomaly_rates['shot_spam']:.4f}")
    if anomaly_rates.get("extra_play_exploit", 0.0) > thresholds.max_extra_play_exploit_rate:
        reasons.append(f"extra_play_exploit={anomaly_rates['extra_play_exploit']:.4f}")
    if anomaly_rates.get("keeper_blunder_spike", 0.0) > thresholds.max_keeper_blunder_spike_ratio:
        reasons.append(f"keeper_blunder_spike={anomaly_rates['keeper_blunder_spike']:.4f}")
    return reasons


def run_cli_match(
    cli_binary: str,
    candidate_dir: str,
    task: PoolMatchTask,
    *,
    timeout_sec: float = 60.0,
) -> dict[str, Any]:
    """Invoke headless rollout/eval CLI binary cleanly via subprocess."""
    cmd = [
        cli_binary,
        "--seed", str(task.seed),
        "--lineup-pair", task.lineup_pair,
        "--weather", task.weather,
        "--style", task.opponent.style,
        "--opponent-kind", task.opponent.kind,
        "--opponent-dir", task.opponent.policy_dir,
        "--candidate-dir", candidate_dir,
        "--swap-sides", "1" if task.swap_sides else "0",
    ]
    proc = subprocess.run(
        cmd,
        check=True,
        capture_output=True,
        text=True,
        timeout=timeout_sec,
    )
    return json.loads(proc.stdout.strip().splitlines()[-1])


def synthetic_match_adapter(
    task: PoolMatchTask,
    *,
    injected_anomalies: Mapping[str, float] | None = None,
) -> dict[str, Any]:
    """Deterministic synthetic rollout adapter for dry-run / unit tests."""
    rng = np.random.default_rng(task.seed + (100003 if task.swap_sides else 0))
    gd = float(rng.integers(-2, 4))
    anoms = {k: 0.0 for k in ANOMALY_NAMES}
    if injected_anomalies:
        anoms.update({k: float(v) for k, v in injected_anomalies.items()})
    return {
        "match_id": task.match_id,
        "goal_diff": gd,
        "anomalies": anoms,
    }


def evaluate_candidate(
    candidate_name: str,
    pool: Sequence[OpponentEntry],
    tasks: Sequence[PoolMatchTask],
    *,
    runner: Callable[[PoolMatchTask], dict[str, Any]] | None = None,
    thresholds: AnomalyThresholds = AnomalyThresholds(),
) -> PoolEvalSummary:
    """Evaluate candidate across scheduled pool tasks and reject on ANY anomaly alarm."""
    validate_opponent_pool(pool)
    if not tasks:
        raise ValueError("Empty task list")
    run_fn = runner or synthetic_match_adapter

    n_self = sum(1 for t in tasks if t.opponent.kind == "self")
    self_frac = n_self / len(tasks)
    if self_frac > MAX_SELF_PLAY_FRACTION + 1e-9:
        raise ValueError(f"Executed self-play fraction {self_frac:.3f} exceeds {MAX_SELF_PLAY_FRACTION:.2f}")

    gds: list[float] = []
    anom_totals = {k: 0.0 for k in ANOMALY_NAMES}
    by_kind: dict[str, list[float]] = {}
    by_weather: dict[str, list[float]] = {}
    by_style: dict[str, list[float]] = {}

    for task in tasks:
        res = run_fn(task)
        gd = float(res["goal_diff"])
        gds.append(gd)
        by_kind.setdefault(task.opponent.kind, []).append(gd)
        by_weather.setdefault(task.weather, []).append(gd)
        by_style.setdefault(task.opponent.style, []).append(gd)
        a_map = res.get("anomalies", {})
        for k in ANOMALY_NAMES:
            anom_totals[k] += float(a_map.get(k, 0.0))

    anom_rates = {k: v / len(tasks) for k, v in anom_totals.items()}
    rejected = check_anomaly_alarms(anom_rates, thresholds=thresholds)
    return PoolEvalSummary(
        candidate_name=candidate_name,
        accepted=len(rejected) == 0,
        rejected_reasons=rejected,
        total_matches=len(tasks),
        self_play_fraction=float(self_frac),
        mean_goal_diff=float(np.mean(gds)),
        anomaly_rates=anom_rates,
        by_opponent_kind={k: float(np.mean(vs)) for k, vs in by_kind.items()},
        by_weather={k: float(np.mean(vs)) for k, vs in by_weather.items()},
        by_style={k: float(np.mean(vs)) for k, vs in by_style.items()},
    )


def main() -> None:
    parser = argparse.ArgumentParser(description="Self-play policy pool orchestrator")
    parser.add_argument("--candidate-dir", required=True)
    parser.add_argument("--cli-binary", default="", help="Headless eval CLI binary (empty => --dry-run)")
    parser.add_argument("--pairs", type=int, default=20)
    parser.add_argument("--dry-run", action="store_true")
    parser.add_argument("--seed", type=int, default=2027)
    args = parser.parse_args()

    train_seeds = list(range(1000, 1100))
    eval_seeds = list(range(2000, 2100))
    train_lineups = ["L_train_a", "L_train_b"]
    eval_lineups = ["L_eval_x", "L_eval_y"]
    assert_disjoint_seed_lineup_pools(train_seeds, eval_seeds, train_lineups, eval_lineups)

    pool = default_opponent_pool(candidate_dir=args.candidate_dir)
    tasks = build_pool_schedule(pool, eval_seeds, eval_lineups, num_pairs=args.pairs, rng_seed=args.seed)

    if args.dry_run or not args.cli_binary:
        runner: Callable[[PoolMatchTask], dict[str, Any]] = synthetic_match_adapter
    else:
        runner = lambda t: run_cli_match(args.cli_binary, args.candidate_dir, t)

    summary = evaluate_candidate("candidate", pool, tasks, runner=runner)
    print(json.dumps(summary.__dict__, indent=2))


if __name__ == "__main__":
    main()
