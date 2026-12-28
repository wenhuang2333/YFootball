"""Per-action-family x bucket calibration for P_execute with Brier/ECE gate.

Calibrates execution probability separately across the 7 canonical action families
(`shot`, `ground_pass`, `through`, `loft_cross`, `carry`, `clear`, `keeper_dist`)
stratified by (distance, pressure, weather) buckets using logistic regression +
Platt/Isotonic calibration and Beta(1,1) smoothing `(s+1)/(n+2)` for small buckets.
"""

from __future__ import annotations

from dataclasses import dataclass, field
from pathlib import Path
from typing import Any, Literal, Sequence
import argparse
import json

import numpy as np
from sklearn.isotonic import IsotonicRegression
from sklearn.linear_model import LogisticRegression

try:
    from .dataset import DecisionRecord, load_jsonl_traces, split_by_match
    from .schema import ACTION_FAMILIES
except ImportError:  # pragma: no cover
    from dataset import DecisionRecord, load_jsonl_traces, split_by_match  # type: ignore
    from schema import ACTION_FAMILIES  # type: ignore


CalibrationMethod = Literal["platt", "isotonic"]


def beta_smooth(successes: float, attempts: float, alpha: float = 1.0, beta: float = 1.0) -> float:
    """Small-bucket Beta smoothing; defaults to Laplace `(s + 1) / (n + 2)`."""
    if attempts < 0 or successes < 0 or successes > attempts + 1e-9:
        raise ValueError(f"Invalid counts: successes={successes}, attempts={attempts}")
    return float((successes + alpha) / (attempts + alpha + beta))


def brier_score(probs: np.ndarray, labels: np.ndarray) -> float:
    p = np.clip(np.asarray(probs, dtype=np.float64), 0.0, 1.0)
    y = np.asarray(labels, dtype=np.float64)
    if p.size == 0:
        return 1.0
    return float(np.mean((p - y) ** 2))


def expected_calibration_error(
    probs: np.ndarray,
    labels: np.ndarray,
    n_bins: int = 10,
) -> tuple[float, list[dict[str, float]]]:
    """Compute ECE and reliability curve table over [0, 1]."""
    p = np.clip(np.asarray(probs, dtype=np.float64), 0.0, 1.0)
    y = np.asarray(labels, dtype=np.float64)
    if p.size == 0:
        return 1.0, []
    edges = np.linspace(0.0, 1.0, n_bins + 1)
    ece = 0.0
    table: list[dict[str, float]] = []
    n_total = float(p.size)
    for b in range(n_bins):
        lo, hi = edges[b], edges[b + 1]
        if b < n_bins - 1:
            sel = (p >= lo) & (p < hi)
        else:
            sel = (p >= lo) & (p <= hi)
        cnt = int(sel.sum())
        if cnt == 0:
            continue
        conf = float(p[sel].mean())
        emp = float(y[sel].mean())
        ece += (cnt / n_total) * abs(emp - conf)
        table.append({
            "bin_lo": float(lo),
            "bin_hi": float(hi),
            "count": float(cnt),
            "mean_pred": conf,
            "empirical_rate": emp,
            "abs_gap": abs(emp - conf),
        })
    return float(ece), table


def distance_bucket(dist_m: float) -> str:
    if dist_m < 10.0:
        return "short"
    if dist_m < 24.0:
        return "mid"
    return "long"


def pressure_bucket(pressure: float) -> str:
    if pressure < 0.33:
        return "low"
    if pressure < 0.67:
        return "med"
    return "high"


def weather_bucket(water: float, loose_snow: float) -> str:
    if loose_snow >= 0.2:
        return "snow"
    if water >= 0.2:
        return "rain"
    return "dry"


def make_bucket_key(family: str, dist_m: float, pressure: float, water: float, loose_snow: float) -> str:
    return f"{family}|{distance_bucket(dist_m)}|{pressure_bucket(pressure)}|{weather_bucket(water, loose_snow)}"


def _cal_features_for_record(rec: DecisionRecord) -> np.ndarray:
    c = rec.cand_features[rec.selected_idx]
    power = float(c[6])
    safety = float(c[7])
    lane_open = float(c[10])
    rec_gap = float(c[11])
    def_margin = float(c[12])
    chip = float(c[17])
    return np.array([
        rec.dist_to_target / 40.0,
        rec.pressure,
        rec.water,
        rec.loose_snow,
        power,
        safety,
        lane_open,
        rec_gap / 10.0,
        def_margin / 10.0,
        chip,
    ], dtype=np.float64)


@dataclass
class FamilyCalibrator:
    family: str
    method: CalibrationMethod
    base_lr: LogisticRegression | None
    platt_lr: LogisticRegression | None
    isotonic: IsotonicRegression | None
    bucket_smoothed_rate: dict[str, float]
    bucket_counts: dict[str, int]
    fallback_rate: float
    small_bucket_threshold: int

    def predict_proba(self, x: np.ndarray, bucket_key: str | None = None) -> float:
        x2 = np.asarray(x, dtype=np.float64).reshape(1, -1)
        if self.base_lr is None:
            if bucket_key and bucket_key in self.bucket_smoothed_rate:
                return float(self.bucket_smoothed_rate[bucket_key])
            return float(self.fallback_rate)

        raw_p = float(self.base_lr.predict_proba(x2)[0, 1])
        if self.method == "isotonic" and self.isotonic is not None:
            cal_p = float(self.isotonic.predict([raw_p])[0])
        elif self.platt_lr is not None:
            eps = 1e-6
            logit = np.log(np.clip(raw_p, eps, 1.0 - eps) / np.clip(1.0 - raw_p, eps, 1.0 - eps))
            cal_p = float(self.platt_lr.predict_proba(np.array([[logit]]))[0, 1])
        else:
            cal_p = raw_p

        if bucket_key and bucket_key in self.bucket_counts:
            n = self.bucket_counts[bucket_key]
            if n < self.small_bucket_threshold:
                # Blend small-bucket Beta-smoothed empirical rate with model calibration.
                w = float(n) / float(max(self.small_bucket_threshold, 1))
                b_rate = self.bucket_smoothed_rate[bucket_key]
                cal_p = w * cal_p + (1.0 - w) * b_rate
        return float(np.clip(cal_p, 1e-4, 1.0 - 1e-4))


@dataclass
class CalibrationReport:
    method: CalibrationMethod
    calibrated: bool
    overall_brier: float
    overall_ece: float
    brier_threshold: float
    ece_threshold: float
    n_train: int
    n_val: int
    per_family: dict[str, dict[str, Any]]
    reliability_table: list[dict[str, float]]
    bucket_table: dict[str, dict[str, float]]
    calibrators: dict[str, FamilyCalibrator] = field(repr=False, default_factory=dict)

    def predict_execute_prob(self, rec: DecisionRecord) -> float:
        fam = rec.cand_families[rec.selected_idx]
        bkey = make_bucket_key(fam, rec.dist_to_target, rec.pressure, rec.water, rec.loose_snow)
        cal = self.calibrators.get(fam)
        if cal is None:
            return 0.5
        return cal.predict_proba(_cal_features_for_record(rec), bucket_key=bkey)

    def to_json_dict(self) -> dict[str, Any]:
        return {
            "method": self.method,
            "calibrated": self.calibrated,
            "overall_brier": self.overall_brier,
            "overall_ece": self.overall_ece,
            "brier_threshold": self.brier_threshold,
            "ece_threshold": self.ece_threshold,
            "n_train": self.n_train,
            "n_val": self.n_val,
            "per_family": self.per_family,
            "reliability_table": self.reliability_table,
            "bucket_table": self.bucket_table,
        }


def fit_calibrators(
    train_records: Sequence[DecisionRecord],
    val_records: Sequence[DecisionRecord],
    *,
    method: CalibrationMethod = "platt",
    brier_threshold: float = 0.22,
    ece_threshold: float = 0.08,
    small_bucket_threshold: int = 20,
    min_family_samples: int = 16,
    min_val_samples: int = 10,
) -> CalibrationReport:
    """Fit per-family logistic + Platt/Isotonic calibrators and gate on OOS Brier & ECE."""
    if method not in ("platt", "isotonic"):
        raise ValueError(f"Unsupported calibration method: {method}")

    tr_labeled = [r for r in train_records if r.executed_success is not None]
    va_labeled = [r for r in val_records if r.executed_success is not None]

    calibrators: dict[str, FamilyCalibrator] = {}
    per_family: dict[str, dict[str, Any]] = {}
    bucket_table: dict[str, dict[str, float]] = {}

    for fam in ACTION_FAMILIES:
        fam_tr = [r for r in tr_labeled if r.cand_families[r.selected_idx] == fam]
        fam_va = [r for r in va_labeled if r.cand_families[r.selected_idx] == fam]

        # Build Beta-smoothed bucket stats on train split.
        b_succ: dict[str, float] = {}
        b_cnt: dict[str, int] = {}
        for r in fam_tr:
            bk = make_bucket_key(fam, r.dist_to_target, r.pressure, r.water, r.loose_snow)
            b_succ[bk] = b_succ.get(bk, 0.0) + float(r.executed_success)
            b_cnt[bk] = b_cnt.get(bk, 0) + 1
        b_rate: dict[str, float] = {}
        for bk, cnt in b_cnt.items():
            rate = beta_smooth(b_succ[bk], float(cnt))
            b_rate[bk] = rate
            bucket_table[bk] = {
                "successes": float(b_succ[bk]),
                "attempts": float(cnt),
                "beta_smoothed_rate": rate,
            }

        succ_total = float(sum(float(r.executed_success) for r in fam_tr))
        fallback_rate = beta_smooth(succ_total, float(len(fam_tr)))

        base_lr: LogisticRegression | None = None
        platt_lr: LogisticRegression | None = None
        isotonic: IsotonicRegression | None = None

        if len(fam_tr) >= min_family_samples:
            # Split an internal calibration subset strictly inside train_records (NEVER touch val!).
            tr_groups = sorted({r.split_key for r in fam_tr})
            if len(tr_groups) >= 3:
                n_cal_grp = max(1, len(tr_groups) // 4)
                cal_grp_set = set(tr_groups[-n_cal_grp:])
                sub_tr = [r for r in fam_tr if r.split_key not in cal_grp_set]
                sub_cal = [r for r in fam_tr if r.split_key in cal_grp_set]
            else:
                cut = max(8, int(round(len(fam_tr) * 0.7)))
                sub_tr = fam_tr[:cut]
                sub_cal = fam_tr[cut:]

            x_full = np.stack([_cal_features_for_record(r) for r in fam_tr], axis=0)
            y_full = np.array([1 if float(r.executed_success) >= 0.5 else 0 for r in fam_tr], dtype=np.int64)
            if np.unique(y_full).size >= 2:
                y_sub_tr = np.array([1 if float(r.executed_success) >= 0.5 else 0 for r in sub_tr], dtype=np.int64)
                y_sub_cal = np.array([1 if float(r.executed_success) >= 0.5 else 0 for r in sub_cal], dtype=np.int64)
                if len(sub_tr) >= 8 and len(sub_cal) >= 6 and np.unique(y_sub_tr).size >= 2 and np.unique(y_sub_cal).size >= 2:
                    x_sub_tr = np.stack([_cal_features_for_record(r) for r in sub_tr], axis=0)
                    x_sub_cal = np.stack([_cal_features_for_record(r) for r in sub_cal], axis=0)
                    base_lr = LogisticRegression(C=1.0, max_iter=300, solver="lbfgs")
                    base_lr.fit(x_sub_tr, y_sub_tr)
                    cal_raw = base_lr.predict_proba(x_sub_cal)[:, 1]
                    if method == "platt":
                        eps = 1e-6
                        logits = np.log(
                            np.clip(cal_raw, eps, 1.0 - eps) / np.clip(1.0 - cal_raw, eps, 1.0 - eps)
                        ).reshape(-1, 1)
                        platt_lr = LogisticRegression(C=1.0, max_iter=200, solver="lbfgs")
                        platt_lr.fit(logits, y_sub_cal)
                    else:
                        isotonic = IsotonicRegression(y_min=1e-4, y_max=1.0 - 1e-4, out_of_bounds="clip")
                        isotonic.fit(cal_raw, y_sub_cal.astype(np.float64))
                else:
                    # Not enough held-out train diversity for secondary fit: keep single logistic model only.
                    base_lr = LogisticRegression(C=1.0, max_iter=300, solver="lbfgs")
                    base_lr.fit(x_full, y_full)

        cal = FamilyCalibrator(
            family=fam,
            method=method,
            base_lr=base_lr,
            platt_lr=platt_lr,
            isotonic=isotonic,
            bucket_smoothed_rate=b_rate,
            bucket_counts=b_cnt,
            fallback_rate=fallback_rate,
            small_bucket_threshold=small_bucket_threshold,
        )
        calibrators[fam] = cal

        if fam_va:
            preds = np.array([
                cal.predict_proba(
                    _cal_features_for_record(r),
                    bucket_key=make_bucket_key(fam, r.dist_to_target, r.pressure, r.water, r.loose_snow),
                )
                for r in fam_va
            ], dtype=np.float64)
            labels = np.array([float(r.executed_success) for r in fam_va], dtype=np.float64)
            fam_brier = brier_score(preds, labels)
            fam_ece, fam_rel = expected_calibration_error(preds, labels, n_bins=10)
        else:
            fam_brier = 1.0
            fam_ece = 1.0
            fam_rel = []

        per_family[fam] = {
            "n_train": len(fam_tr),
            "n_val": len(fam_va),
            "brier": fam_brier,
            "ece": fam_ece,
            "fallback_rate": fallback_rate,
            "has_logistic_model": base_lr is not None,
            "reliability_table": fam_rel,
        }

    # Overall out-of-sample metrics on validation split ONLY.
    if va_labeled:
        va_preds = np.array([
            calibrators[r.cand_families[r.selected_idx]].predict_proba(
                _cal_features_for_record(r),
                bucket_key=make_bucket_key(
                    r.cand_families[r.selected_idx],
                    r.dist_to_target,
                    r.pressure,
                    r.water,
                    r.loose_snow,
                ),
            )
            for r in va_labeled
        ], dtype=np.float64)
        va_labels = np.array([float(r.executed_success) for r in va_labeled], dtype=np.float64)
        overall_brier = brier_score(va_preds, va_labels)
        overall_ece, reliability_table = expected_calibration_error(va_preds, va_labels, n_bins=10)
    else:
        overall_brier = 1.0
        overall_ece = 1.0
        reliability_table = []

    calibrated = (
        len(va_labeled) >= min_val_samples
        and np.isfinite(overall_brier)
        and np.isfinite(overall_ece)
        and overall_brier <= brier_threshold
        and overall_ece <= ece_threshold
    )

    return CalibrationReport(
        method=method,
        calibrated=bool(calibrated),
        overall_brier=float(overall_brier),
        overall_ece=float(overall_ece),
        brier_threshold=float(brier_threshold),
        ece_threshold=float(ece_threshold),
        n_train=len(tr_labeled),
        n_val=len(va_labeled),
        per_family=per_family,
        reliability_table=reliability_table,
        bucket_table=bucket_table,
        calibrators=calibrators,
    )


def main() -> None:
    parser = argparse.ArgumentParser(description="Calibrate P_execute per action family")
    parser.add_argument("--data", nargs="+", required=True)
    parser.add_argument("--out", required=True, help="Output JSON report path")
    parser.add_argument("--method", choices=["platt", "isotonic"], default="platt")
    parser.add_argument("--brier-threshold", type=float, default=0.22)
    parser.add_argument("--ece-threshold", type=float, default=0.08)
    parser.add_argument("--seed", type=int, default=2027)
    args = parser.parse_args()

    recs = load_jsonl_traces(args.data)
    tr, va, _ = split_by_match(recs, seed=args.seed)
    report = fit_calibrators(
        tr, va,
        method=args.method,
        brier_threshold=args.brier_threshold,
        ece_threshold=args.ece_threshold,
    )
    out_path = Path(args.out)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_text(json.dumps(report.to_json_dict(), indent=2), encoding="utf-8")
    print(json.dumps({
        "calibrated": report.calibrated,
        "overall_brier": report.overall_brier,
        "overall_ece": report.overall_ece,
    }, indent=2))


if __name__ == "__main__":
    main()
