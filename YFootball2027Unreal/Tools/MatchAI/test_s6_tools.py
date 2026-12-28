#!/usr/bin/env python3
"""Unit tests for S6 tooling: eval_paired.py, export_review_bundle.py, rollback_policy.sh."""

from __future__ import annotations

import csv
import hashlib
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
EVAL_PY = HERE / "eval_paired.py"
REVIEW_PY = HERE / "export_review_bundle.py"
ROLLBACK_SH = HERE / "rollback_policy.sh"

CSV_HEADER = [
    "seed", "swap", "assembly", "surface", "style", "home_goals", "away_goals",
    "new_goals", "old_goals", "new_shots", "old_shots", "new_xg", "old_xg",
    "new_passes", "old_passes", "new_pass_pct", "old_pass_pct",
    "new_offside", "old_offside", "new_fouls", "old_fouls",
    "new_keeper_near_loss", "old_keeper_near_loss",
    "new_backpass_alarms", "old_backpass_alarms",
    "max_added_ticks", "static_ball_alarms", "rapid_shot_alarms", "new_fallbacks",
]


def _make_row(seed: int, swap: int, **overrides: object) -> dict[str, object]:
    row: dict[str, object] = {
        "seed": seed, "swap": swap, "assembly": "standardized",
        "surface": "dry" if seed % 2 == 0 else "rain", "style": 4,
        "home_goals": 2, "away_goals": 1, "new_goals": 2, "old_goals": 1,
        "new_shots": 8, "old_shots": 6, "new_xg": 1.4, "old_xg": 0.9,
        "new_passes": 100, "old_passes": 95, "new_pass_pct": 82.0, "old_pass_pct": 80.0,
        "new_offside": 1, "old_offside": 1, "new_fouls": 2, "old_fouls": 2,
        "new_keeper_near_loss": 1, "old_keeper_near_loss": 1,
        "new_backpass_alarms": 1, "old_backpass_alarms": 1,
        "max_added_ticks": 1200, "static_ball_alarms": 0, "rapid_shot_alarms": 0,
        "new_fallbacks": 0,
    }
    row.update(overrides)
    return row


def _write_csv(path: Path, rows: list[dict[str, object]]) -> None:
    with path.open("w", encoding="utf-8", newline="") as fh:
        w = csv.DictWriter(fh, fieldnames=CSV_HEADER)
        w.writeheader()
        w.writerows(rows)


def _run_eval(csv_path: Path, extra: list[str] | None = None) -> dict[str, object]:
    cmd = [sys.executable, str(EVAL_PY), str(csv_path), "--n-boot", "500", *(extra or [])]
    res = subprocess.run(cmd, capture_output=True, text=True, check=True)
    return json.loads(res.stdout)


def _write_bundle(bundle_dir: Path, payload: bytes = b"YFMWtestweights", obs_hash: str = "0xC9B32526DDF9A1A1") -> str:
    bundle_dir.mkdir(parents=True, exist_ok=True)
    sha = hashlib.sha256(payload).hexdigest()
    (bundle_dir / "weights.bin").write_bytes(payload)
    (bundle_dir / "weights.sha256").write_text(f"{sha}  weights.bin\n", encoding="utf-8")
    (bundle_dir / "schema.json").write_text(
        json.dumps({"version": 1, "weights_sha256": sha, "observation_schema_hash": obs_hash}),
        encoding="utf-8",
    )
    return sha


class TestS6Tools(unittest.TestCase):
    def test_eval_paired_guardrails_pass_and_reject(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            p = Path(td) / "eval.csv"
            base_rows = [_make_row(2000 + s, sw) for s in range(6) for sw in (0, 1)]
            _write_csv(p, base_rows)
            ok = _run_eval(p)
            self.assertEqual(ok["verdict"], "PASS_IMPROVED")
            self.assertTrue(ok["guardrails_check"]["passed"])

            cases = [
                ("static_ball_alarms", {"static_ball_alarms": 1}, "static_ball_alarms"),
                ("rapid_shot_alarms", {"rapid_shot_alarms": 2}, "rapid_shot_alarms"),
                ("max_added_ticks", {"max_added_ticks": 15000}, "max_added_ticks"),
                ("keeper_near_loss", {"new_keeper_near_loss": 3, "old_keeper_near_loss": 1}, "keeper_near_loss_ratio"),
                ("backpass_alarms", {"new_backpass_alarms": 4, "old_backpass_alarms": 1}, "backpass_alarm_ratio"),
                ("new_fallbacks", {"new_fallbacks": 2}, "hard_fallbacks_per_leg"),
            ]
            for label, override, token in cases:
                with self.subTest(case=label):
                    rows = [_make_row(2000 + s, sw) for s in range(6) for sw in (0, 1)]
                    rows[0].update(override)
                    _write_csv(p, rows)
                    rep = _run_eval(p)
                    self.assertEqual(rep["verdict"], "REJECT_ANOMALY")
                    self.assertFalse(rep["guardrails_check"]["passed"])
                    self.assertTrue(any(token in f for f in rep["guardrails_check"]["failures"]))

            # Custom relaxed threshold permits configured ceiling
            rows = [_make_row(2000 + s, sw) for s in range(6) for sw in (0, 1)]
            rows[0]["max_added_ticks"] = 15000
            _write_csv(p, rows)
            relaxed = _run_eval(p, ["--max-added-ticks", "20000"])
            self.assertEqual(relaxed["verdict"], "PASS_IMPROVED")

    def test_export_review_bundle_anonymity_and_scoring(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            csv_path = Path(td) / "eval.csv"
            out_dir = Path(td) / "bundle"
            _write_csv(csv_path, [_make_row(3000 + s, sw) for s in range(4) for sw in (0, 1)])
            res = subprocess.run(
                [sys.executable, str(REVIEW_PY), "export", "--eval-csv", str(csv_path),
                 "--out-dir", str(out_dir), "--seed", "77", "--max-pairs", "4", "--reviewers", "3"],
                capture_output=True, text=True, check=True,
            )
            info = json.loads(res.stdout)
            self.assertEqual(info["clip_count"], 16)
            self.assertEqual(len(info["rubric_csvs"]), 3)

            pub_json = (out_dir / "blind_bundle.json").read_text(encoding="utf-8")
            pub_html = (out_dir / "blind_bundle.html").read_text(encoding="utf-8")
            for forbidden in ("new_goals", "old_goals", "candidate_arm", "reference_arm", "baseline", "arm_tag", "source_file"):
                self.assertNotIn(forbidden, pub_json)
                self.assertNotIn(forbidden, pub_html)
            for word in ('"old"', '"new"'):
                self.assertNotIn(word, pub_json)

            key_data = json.loads((out_dir / "blind_key.json").read_text(encoding="utf-8"))
            self.assertEqual(len(key_data["clips"]), 16)

            # Fill scores: candidate >= 4, reference == 2 -> score passes
            for rp_str in info["rubric_csvs"]:
                rp = Path(rp_str)
                with rp.open("r", encoding="utf-8") as fh:
                    rows = list(csv.DictReader(fh))
                for row in rows:
                    val = "4" if key_data["clips"][row["clip_id"]]["arm_name"] == "candidate_arm" else "2"
                    for d in ("attack_intent_1_5", "defensive_shape_1_5", "keeper_sanity_1_5", "overall_realism_1_5"):
                        row[d] = val
                with rp.open("w", encoding="utf-8", newline="") as fh:
                    w = csv.DictWriter(fh, fieldnames=list(rows[0].keys()))
                    w.writeheader()
                    w.writerows(rows)

            sc = subprocess.run(
                [sys.executable, str(REVIEW_PY), "score", "--key-json", str(out_dir / "blind_key.json"),
                 "--rubrics", *info["rubric_csvs"]],
                capture_output=True, text=True, check=True,
            )
            sc_data = json.loads(sc.stdout)
            self.assertTrue(sc_data["passed"])
            self.assertEqual(sc_data["arms"]["candidate_arm"]["overall_median"], 4.0)
            self.assertEqual(sc_data["arms"]["reference_arm"]["overall_median"], 2.0)

    def test_rollback_policy_modes_and_tamper_rejection(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            state = root / "active_policy.json"
            bundle = root / "policy_v1"
            sha = _write_bundle(bundle)

            # Valid enabled activation
            subprocess.run(
                ["bash", str(ROLLBACK_SH), "--state-file", str(state), "--mode", "enabled",
                 "--bundle-dir", str(bundle), "--expected-schema-hash", "0xC9B32526DDF9A1A1"],
                capture_output=True, text=True, check=True,
            )
            doc = json.loads(state.read_text(encoding="utf-8"))
            self.assertEqual(doc["mode"], "enabled")
            self.assertEqual(doc["weights_sha256"], sha)

            # Wrong schema hash rejected without clobbering active state
            bad_schema = subprocess.run(
                ["bash", str(ROLLBACK_SH), "--state-file", str(state), "--mode", "shadow",
                 "--bundle-dir", str(bundle), "--expected-schema-hash", "0xDEADBEEF"],
                capture_output=True, text=True,
            )
            self.assertNotEqual(bad_schema.returncode, 0)
            self.assertEqual(json.loads(state.read_text(encoding="utf-8"))["mode"], "enabled")

            # Tampered weights rejected without clobbering active state
            tampered = root / "policy_tampered"
            _write_bundle(tampered)
            (tampered / "weights.bin").write_bytes(b"TAMPERED_DATA")
            bad_sha = subprocess.run(
                ["bash", str(ROLLBACK_SH), "--state-file", str(state), "--mode", "enabled",
                 "--bundle-dir", str(tampered)],
                capture_output=True, text=True,
            )
            self.assertNotEqual(bad_sha.returncode, 0)
            self.assertEqual(json.loads(state.read_text(encoding="utf-8"))["mode"], "enabled")

            # Missing file rejected
            missing = root / "policy_missing"
            missing.mkdir()
            bad_miss = subprocess.run(
                ["bash", str(ROLLBACK_SH), "--state-file", str(state), "--mode", "enabled",
                 "--bundle-dir", str(missing)],
                capture_output=True, text=True,
            )
            self.assertNotEqual(bad_miss.returncode, 0)

            # Rollback to off creates .bak and resets pointers to null
            subprocess.run(
                ["bash", str(ROLLBACK_SH), "--state-file", str(state), "--mode", "off"],
                capture_output=True, text=True, check=True,
            )
            off_doc = json.loads(state.read_text(encoding="utf-8"))
            self.assertEqual(off_doc["mode"], "off")
            self.assertIsNone(off_doc["policy_dir"])
            self.assertTrue((root / "active_policy.json.bak").exists())


if __name__ == "__main__":
    unittest.main()
