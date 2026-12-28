#!/usr/bin/env python3
"""Paired bootstrap 95% CI, power estimate, stratified tables, and guardrail evaluator (S6-01)."""

from __future__ import annotations

import argparse
import csv
import json
import math
from collections import defaultdict
from pathlib import Path
from typing import Any

import numpy as np


def _bootstrap_mean_ci(
    values: np.ndarray,
    n_boot: int = 10000,
    alpha: float = 0.05,
    seed: int = 2027,
) -> tuple[float, float, float]:
    if values.size == 0:
        return 0.0, 0.0, 0.0
    mean = float(np.mean(values))
    if values.size == 1 or float(np.std(values)) == 0.0:
        return mean, mean, mean
    rng = np.random.default_rng(seed)
    idx = rng.integers(0, values.size, size=(n_boot, values.size))
    boot_means = np.mean(values[idx], axis=1)
    lo = float(np.quantile(boot_means, alpha / 2.0))
    hi = float(np.quantile(boot_means, 1.0 - alpha / 2.0))
    return mean, lo, hi


def _power_sample_size(values: np.ndarray, delta: float, z_alpha: float = 1.959964, z_beta: float = 0.841621) -> int | None:
    if values.size < 2 or delta <= 0.0:
        return None
    var = float(np.var(values, ddof=1))
    if var <= 0.0:
        return 0
    return int(math.ceil(((z_alpha + z_beta) ** 2) * var / (delta * delta)))


def _summarize_group(rows: list[dict[str, Any]], n_boot: int, delta: float, seed: int) -> dict[str, Any]:
    # Cluster by (seed, assembly, surface, style) so swapped home/away legs form 1 paired sample.
    clusters: dict[tuple[int, str, str, int], list[dict[str, Any]]] = defaultdict(list)
    for r in rows:
        key = (r["seed"], r["assembly"], r["surface"], r["style"])
        clusters[key].append(r)

    gd_diffs = []
    wdl_diffs = []
    for cl in clusters.values():
        gd_diffs.append(float(np.mean([x["new_goals"] - x["old_goals"] for x in cl])))
        wdl_pts = []
        for x in cl:
            diff = x["new_goals"] - x["old_goals"]
            wdl_pts.append(1.0 if diff > 0 else (0.0 if diff == 0 else -1.0))
        wdl_diffs.append(float(np.mean(wdl_pts)))

    gd_arr = np.asarray(gd_diffs, dtype=np.float64)
    wdl_arr = np.asarray(wdl_diffs, dtype=np.float64)
    gd_m, gd_lo, gd_hi = _bootstrap_mean_ci(gd_arr, n_boot=n_boot, seed=seed)
    wdl_m, wdl_lo, wdl_hi = _bootstrap_mean_ci(wdl_arr, n_boot=n_boot, seed=seed + 1)

    def mean_delta(new_k: str, old_k: str) -> float:
        return float(np.mean([x[new_k] - x[old_k] for x in rows]))

    def sum_ratio(new_k: str, old_k: str) -> float | None:
        ns = sum(x[new_k] for x in rows)
        os_ = sum(x[old_k] for x in rows)
        if os_ == 0:
            return None if ns > 0 else 1.0
        return float(ns / os_)

    return {
        "legs": len(rows),
        "pairs": len(clusters),
        "goal_diff": {"mean": round(gd_m, 4), "ci95_lo": round(gd_lo, 4), "ci95_hi": round(gd_hi, 4)},
        "wdl_score": {"mean": round(wdl_m, 4), "ci95_lo": round(wdl_lo, 4), "ci95_hi": round(wdl_hi, 4)},
        "power_n_for_delta": {"delta": delta, "pairs_needed_gd": _power_sample_size(gd_arr, delta)},
        "guardrails_delta": {
            "shots": round(mean_delta("new_shots", "old_shots"), 4),
            "xg": round(mean_delta("new_xg", "old_xg"), 4),
            "passes": round(mean_delta("new_passes", "old_passes"), 4),
            "pass_pct": round(mean_delta("new_pass_pct", "old_pass_pct"), 4),
            "offside": round(mean_delta("new_offside", "old_offside"), 4),
            "fouls": round(mean_delta("new_fouls", "old_fouls"), 4),
            "keeper_near_loss": round(mean_delta("new_keeper_near_loss", "old_keeper_near_loss"), 4),
            "backpass_alarms": round(mean_delta("new_backpass_alarms", "old_backpass_alarms"), 4),
        },
        "anomalies": {
            "keeper_near_loss_ratio": sum_ratio("new_keeper_near_loss", "old_keeper_near_loss"),
            "backpass_alarm_ratio": sum_ratio("new_backpass_alarms", "old_backpass_alarms"),
            "static_ball_alarms": int(sum(x["static_ball_alarms"] for x in rows)),
            "rapid_shot_alarms": int(sum(x["rapid_shot_alarms"] for x in rows)),
            "max_added_ticks": int(max((x["max_added_ticks"] for x in rows), default=0)),
            "new_fallbacks": int(sum(x["new_fallbacks"] for x in rows)),
            "new_hard_fallbacks": int(sum(x["new_hard_fallbacks"] for x in rows)),
            "new_unsupported_fallbacks": int(sum(x["new_unsupported_fallbacks"] for x in rows)),
        },
    }


def _load_rows(path: Path) -> list[dict[str, Any]]:
    rows: list[dict[str, Any]] = []
    with path.open("r", encoding="utf-8") as fh:
        for r in csv.DictReader(fh):
            fb = int(r["new_fallbacks"])
            hard_fb = int(r["new_hard_fallbacks"]) if "new_hard_fallbacks" in r and r["new_hard_fallbacks"] != "" else fb
            unsup_fb = int(r["new_unsupported_fallbacks"]) if "new_unsupported_fallbacks" in r and r["new_unsupported_fallbacks"] != "" else 0
            rows.append({
                "seed": int(r["seed"]),
                "swap": int(r["swap"]),
                "assembly": r["assembly"],
                "surface": r["surface"],
                "style": int(r["style"]),
                "home_goals": int(r["home_goals"]),
                "away_goals": int(r["away_goals"]),
                "new_goals": int(r["new_goals"]),
                "old_goals": int(r["old_goals"]),
                "new_shots": int(r["new_shots"]),
                "old_shots": int(r["old_shots"]),
                "new_xg": float(r["new_xg"]),
                "old_xg": float(r["old_xg"]),
                "new_passes": int(r["new_passes"]),
                "old_passes": int(r["old_passes"]),
                "new_pass_pct": float(r["new_pass_pct"]),
                "old_pass_pct": float(r["old_pass_pct"]),
                "new_offside": int(r["new_offside"]),
                "old_offside": int(r["old_offside"]),
                "new_fouls": int(r["new_fouls"]),
                "old_fouls": int(r["old_fouls"]),
                "new_keeper_near_loss": int(r["new_keeper_near_loss"]),
                "old_keeper_near_loss": int(r["old_keeper_near_loss"]),
                "new_backpass_alarms": int(r["new_backpass_alarms"]),
                "old_backpass_alarms": int(r["old_backpass_alarms"]),
                "max_added_ticks": int(r["max_added_ticks"]),
                "static_ball_alarms": int(r["static_ball_alarms"]),
                "rapid_shot_alarms": int(r["rapid_shot_alarms"]),
                "new_fallbacks": fb,
                "new_hard_fallbacks": hard_fb,
                "new_unsupported_fallbacks": unsup_fb,
            })
    return rows


def _check_guardrails(
    overall: dict[str, Any],
    *,
    max_static_ball_alarms: int,
    max_rapid_shot_alarms: int,
    max_added_ticks: int,
    max_keeper_near_loss_ratio: float,
    max_backpass_alarm_ratio: float,
    max_hard_fallbacks_per_leg: float,
) -> dict[str, Any]:
    anom = overall["anomalies"]
    legs = max(1, int(overall["legs"]))
    failures: list[str] = []

    if int(anom["static_ball_alarms"]) > max_static_ball_alarms:
        failures.append(
            f"static_ball_alarms={anom['static_ball_alarms']} > {max_static_ball_alarms}"
        )
    if int(anom["rapid_shot_alarms"]) > max_rapid_shot_alarms:
        failures.append(
            f"rapid_shot_alarms={anom['rapid_shot_alarms']} > {max_rapid_shot_alarms}"
        )
    if int(anom["max_added_ticks"]) > max_added_ticks:
        failures.append(
            f"max_added_ticks={anom['max_added_ticks']} > {max_added_ticks}"
        )

    k_ratio = anom["keeper_near_loss_ratio"]
    if k_ratio is None or float(k_ratio) > max_keeper_near_loss_ratio:
        failures.append(
            f"keeper_near_loss_ratio={k_ratio} > {max_keeper_near_loss_ratio}"
        )

    b_ratio = anom["backpass_alarm_ratio"]
    if b_ratio is None or float(b_ratio) > max_backpass_alarm_ratio:
        failures.append(
            f"backpass_alarm_ratio={b_ratio} > {max_backpass_alarm_ratio}"
        )

    hard_fb_per_leg = float(anom["new_hard_fallbacks"]) / float(legs)
    unsup_fb_per_leg = float(anom["new_unsupported_fallbacks"]) / float(legs)
    if hard_fb_per_leg > max_hard_fallbacks_per_leg:
        failures.append(
            f"hard_fallbacks_per_leg={hard_fb_per_leg:.4f} > {max_hard_fallbacks_per_leg}"
        )

    return {
        "passed": len(failures) == 0,
        "failures": failures,
        "thresholds": {
            "max_static_ball_alarms": max_static_ball_alarms,
            "max_rapid_shot_alarms": max_rapid_shot_alarms,
            "max_added_ticks": max_added_ticks,
            "max_keeper_near_loss_ratio": max_keeper_near_loss_ratio,
            "max_backpass_alarm_ratio": max_backpass_alarm_ratio,
            "max_hard_fallbacks_per_leg": max_hard_fallbacks_per_leg,
        },
        "observed": {
            "hard_fallbacks_per_leg": round(hard_fb_per_leg, 4),
            "unsupported_fallbacks_per_leg": round(unsup_fb_per_leg, 4),
        },
    }


def main() -> int:
    ap = argparse.ArgumentParser(description="Evaluate paired MatchAI CSV with bootstrap 95% CI")
    ap.add_argument("csv_path", type=Path)
    ap.add_argument("--n-boot", type=int, default=10000)
    ap.add_argument("--delta", type=float, default=0.25)
    ap.add_argument("--seed", type=int, default=2027)
    ap.add_argument("--max-static-ball-alarms", type=int, default=0)
    ap.add_argument("--max-rapid-shot-alarms", type=int, default=0)
    ap.add_argument("--max-added-ticks", type=int, default=12000)
    ap.add_argument("--max-keeper-near-loss-ratio", type=float, default=1.05)
    ap.add_argument("--max-backpass-alarm-ratio", type=float, default=1.05)
    ap.add_argument("--max-hard-fallbacks-per-leg", "--max-fallbacks-per-leg", dest="max_hard_fallbacks_per_leg", type=float, default=0.0)
    ap.add_argument("--out", type=Path, default=None)
    args = ap.parse_args()

    rows = _load_rows(args.csv_path)
    if not rows:
        print(json.dumps({"error": "empty csv"}))
        return 2

    overall = _summarize_group(rows, args.n_boot, args.delta, args.seed)
    by_assembly: dict[str, Any] = {}
    for asm in sorted({r["assembly"] for r in rows}):
        by_assembly[asm] = _summarize_group([r for r in rows if r["assembly"] == asm], args.n_boot, args.delta, args.seed)
    by_surface: dict[str, Any] = {}
    for sf in sorted({r["surface"] for r in rows}):
        by_surface[sf] = _summarize_group([r for r in rows if r["surface"] == sf], args.n_boot, args.delta, args.seed)
    by_style: dict[str, Any] = {}
    for st in sorted({r["style"] for r in rows}):
        by_style[str(st)] = _summarize_group([r for r in rows if r["style"] == st], args.n_boot, args.delta, args.seed)

    guardrails_check = _check_guardrails(
        overall,
        max_static_ball_alarms=args.max_static_ball_alarms,
        max_rapid_shot_alarms=args.max_rapid_shot_alarms,
        max_added_ticks=args.max_added_ticks,
        max_keeper_near_loss_ratio=args.max_keeper_near_loss_ratio,
        max_backpass_alarm_ratio=args.max_backpass_alarm_ratio,
        max_hard_fallbacks_per_leg=args.max_hard_fallbacks_per_leg,
    )

    ci_lo = overall["goal_diff"]["ci95_lo"]
    ci_hi = overall["goal_diff"]["ci95_hi"]
    guard_ok = bool(guardrails_check["passed"])
    if not guard_ok:
        verdict = "REJECT_ANOMALY"
    elif ci_lo > 0.0:
        verdict = "PASS_IMPROVED"
    elif ci_hi < 0.0:
        verdict = "REJECT_REGRESSED"
    else:
        verdict = "INCONCLUSIVE"

    report = {
        "source_csv": str(args.csv_path),
        "n_boot": args.n_boot,
        "verdict": verdict,
        "guardrails_check": guardrails_check,
        "overall": overall,
        "by_assembly": by_assembly,
        "by_surface": by_surface,
        "by_style": by_style,
    }
    text = json.dumps(report, indent=2)
    if args.out is not None:
        args.out.write_text(text + "\n", encoding="utf-8")
    else:
        print(text)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
