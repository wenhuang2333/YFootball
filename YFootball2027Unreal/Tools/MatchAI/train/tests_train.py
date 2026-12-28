"""Comprehensive unit tests for YFootball2027 MatchAI offline training pipeline."""

from __future__ import annotations

import hashlib
import json
import math
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

import numpy as np
import torch

TRAIN_DIR = Path(__file__).resolve().parent
if str(TRAIN_DIR) not in sys.path:
    sys.path.insert(0, str(TRAIN_DIR))

import calibrate  # noqa: E402
import dataset  # noqa: E402
import export_model  # noqa: E402
import schema  # noqa: E402
import selfplay  # noqa: E402
import train_bc  # noqa: E402
import train_ranker  # noqa: E402
import train_value  # noqa: E402


def _make_synthetic_obs(seed: int, *, left_foot_even: bool = True) -> dict:
    rng = np.random.default_rng(seed)
    players = []
    for i in range(schema.NUM_PLAYERS):
        p = {
            "slot": i % 11,
            "is_gk": (i % 11) == 0,
            "sent_off": False,
            "left_foot": left_foot_even if (i % 2 == 0) else (not left_foot_even),
            "role_code": i % 7,
            "role_detail": 0,
            "pos_x": float(rng.uniform(-50.0, 50.0)),
            "pos_y": float(rng.uniform(-32.0, 32.0)),
            "vel_x": float(rng.uniform(-6.0, 6.0)),
            "vel_y": float(rng.uniform(-6.0, 6.0)),
            "facing_x": float(rng.uniform(-1.0, 1.0)),
            "facing_y": float(rng.uniform(-1.0, 1.0)),
            "stamina": float(rng.uniform(40.0, 100.0)),
            "coarse_ability_bucket": float(rng.choice([0.2, 0.4, 0.6, 0.8])),
        }
        if i < schema.OWN_PLAYER_COUNT:
            p["proficiency_mul"] = 1.0
            for st in schema.OWN_STATS_ORDER:
                p[st] = float(rng.uniform(50.0, 92.0))
            p["assigned_task"] = i % 19
        players.append(p)
    return {
        "mirrored_y": False,
        "half": 1,
        "clock_ticks": int(rng.integers(0, 18000)),
        "added_seconds": 0,
        "match_minutes": float(rng.uniform(0.0, 45.0)),
        "own_goals": int(rng.integers(0, 3)),
        "opp_goals": int(rng.integers(0, 3)),
        "own_sent_off": 0,
        "opp_sent_off": 0,
        "water": float(rng.choice([0.0, 0.6])),
        "loose_snow": float(rng.choice([0.0, 0.5])),
        "difficulty_tier": 2,
        "is_official": True,
        "actor_slot": int(rng.integers(0, 11)),
        "actor_team": 0,
        "decision_context": 0,
        "restart_type": 0,
        "on_ball_sec": float(rng.uniform(0.0, 3.0)),
        "nearest_opp_dist": float(rng.uniform(1.0, 15.0)),
        "pressure": float(rng.uniform(0.0, 1.0)),
        "offside_line_x": float(rng.uniform(10.0, 40.0)),
        "pre_scanned_for_actor": True,
        "own_phase": 1,
        "own_style": 0,
        "own_mentality": 55.0,
        "own_pressing": 58.0,
        "own_tempo": 52.0,
        "own_width": 54.0,
        "own_risk": 0.4,
        "own_direct": 0.3,
        "own_wide": 0.5,
        "own_recycles": 1,
        "ball_pos": [float(rng.uniform(-45.0, 45.0)), float(rng.uniform(-30.0, 30.0)), float(rng.uniform(0.1, 2.0))],
        "ball_vel": [float(rng.uniform(-10.0, 10.0)), float(rng.uniform(-10.0, 10.0)), float(rng.uniform(-2.0, 5.0))],
        "ball_spin": [float(rng.uniform(-5.0, 5.0)), float(rng.uniform(-5.0, 5.0)), float(rng.uniform(-5.0, 5.0))],
        "ball_situation": 1,
        "ball_holder_rel": 9,
        "ball_advantage": 0,
        "home_share_heuristic": float(rng.uniform(0.2, 0.8)),
        "ball_contested": False,
        "ball_stable": True,
        "players": players,
    }


def _make_synthetic_s5_records(num_matches: int = 8, decisions_per_match: int = 12) -> list[dataset.DecisionRecord]:
    rng = np.random.default_rng(12345)
    recs: list[dataset.DecisionRecord] = []
    for m in range(num_matches):
        seed = 3000 + m
        lineup_pair = f"LP_{m // 2}"
        match_id = f"match_{m:03d}"
        gd = float(rng.integers(-3, 4))
        team_ovr = float(rng.choice([62.0, 74.0, 86.0]))
        for d in range(decisions_per_match):
            ctx = int(schema.EDecisionContext.KEEPER) if d == 0 else int(schema.EDecisionContext.OPEN_PLAY)
            obs = _make_synthetic_obs(seed * 100 + d)
            obs["decision_context"] = ctx
            actions = [int(schema.EChoice.PASS), int(schema.EChoice.THROUGH), int(schema.EChoice.CLEAR), int(schema.EChoice.SHOOT)]
            cands = []
            for cid, act in enumerate(actions):
                safety = float(rng.uniform(0.1, 0.95))
                cands.append({
                    "id": cid,
                    "action": act,
                    "receiver": 5 if act in (4, 6) else -1,
                    "target": [float(rng.uniform(-20.0, 50.0)), float(rng.uniform(-25.0, 25.0)), 0.11],
                    "power": float(rng.uniform(0.3, 0.9)),
                    "safety": safety,
                    "legacy_score": float(safety * 2.0 + rng.normal(0.0, 0.2)),
                    "travel_sec": float(rng.uniform(0.2, 1.8)),
                    "lane_open": float(rng.uniform(0.1, 1.0)),
                    "receiver_gap": float(rng.uniform(0.5, 8.0)),
                    "defender_margin": float(rng.uniform(-2.0, 5.0)),
                    "continuation_delta": 0.0,
                    "has_continuation": False,
                    "skill": 0,
                    "variant": cid % 3,
                    "chip": False,
                    "legal": cid != 3 or d % 2 == 0,
                    "is_emergency_fallback": act == int(schema.EChoice.CLEAR),
                    "post_processed": False,
                })
            legal_ids = [c["id"] for c in cands if c["legal"]]
            selected_id = int(legal_ids[int(rng.integers(0, len(legal_ids)))])
            prob = 1.0 / (1.0 + math.exp(-(cands[selected_id]["safety"] * 4.0 - 2.0)))
            success = 1.0 if rng.random() < prob else 0.0
            row = {
                "match_id": match_id,
                "seed": seed,
                "lineup_pair": lineup_pair,
                "step": d * 120,
                "half": 1 if d < decisions_per_match // 2 else 2,
                "clock_ticks": d * 120,
                "actor": 0 if ctx == 3 else 9,
                "actor_team": 0,
                "context": ctx,
                "obs": obs,
                "candidates": cands,
                "selected_id": selected_id,
                "legacy_id": legal_ids[0],
                "team_ovr": team_ovr,
                "opp_ovr": 75.0,
                "executed_success": success,
                "concede_4s_flag": 1.0 if (obs["pressure"] > 0.7 and rng.random() < 0.3) else 0.0,
                "goal_diff_terminal": gd,
                "delta_t_sec": 1.2,
                "next_obs": _make_synthetic_obs(seed * 100 + d + 50),
                "done": d == decisions_per_match - 1,
            }
            recs.append(dataset._build_record_from_s5_row(row, {}, match_id))
    return recs


class TestMatchAITrainPipeline(unittest.TestCase):
    def test_fnv1a_hash_stability_and_schema_integrity(self) -> None:
        # Standard FNV-1a 64 vectors
        self.assertEqual(schema.fnv1a_64(b""), 0xCBF29CE484222325)
        self.assertEqual(schema.fnv1a_64(b"foobar"), 0x85944171F73967E8)
        recomputed = schema.fnv1a_64(schema.OBSERVATION_SCHEMA_V1_CANONICAL.encode("utf-8"))
        self.assertEqual(recomputed, schema.OBSERVATION_SCHEMA_V1_HASH)
        self.assertEqual(len(schema.FEATURE_NAMES), schema.FEATURE_DIM)
        self.assertEqual(len(set(schema.FEATURE_NAMES)), schema.FEATURE_DIM)
        self.assertIn("home_share_heuristic", schema.FEATURE_NAMES)
        self.assertNotIn("home_share_as_prob", schema.FEATURE_NAMES)
        # Ensure opponent slots expose no hidden task or detailed passing stats
        for i in range(schema.OWN_PLAYER_COUNT, schema.NUM_PLAYERS):
            self.assertNotIn(f"p{i:02d}_assigned_task", schema.FEATURE_NAMES)
            self.assertNotIn(f"p{i:02d}_short_pass", schema.FEATURE_NAMES)

    def test_leakage_blacklist_rejection(self) -> None:
        schema.assert_no_leakage(schema.FEATURE_NAMES)
        schema.assert_no_leakage(["home_share_heuristic", "cand_variant", "ball_pos_x"])
        for forbidden in sorted(schema.LEAKAGE_BLACKLIST):
            with self.assertRaises(ValueError, msg=f"Failed to reject {forbidden}"):
                schema.assert_no_leakage(["ball_pos_x", forbidden])
        # Also catch prefixed forms & all opponent private stat/task leakage
        with self.assertRaises(ValueError):
            schema.assert_no_leakage(["obs.rng_state"])
        with self.assertRaises(ValueError):
            schema.assert_no_leakage(["p11_assigned_task"])
        with self.assertRaises(ValueError):
            schema.assert_no_leakage(["p11_proficiency_mul"])
        for st in schema.OWN_STATS_ORDER:
            with self.assertRaises(ValueError, msg=f"Failed to reject p21_{st}"):
                schema.assert_no_leakage([f"p21_{st}"])

    def test_mirror_symmetry_involution(self) -> None:
        obs = _make_synthetic_obs(99)
        m1 = schema.mirror_observation_y(obs)
        assert isinstance(m1, dict)
        self.assertTrue(m1["mirrored_y"])
        self.assertAlmostEqual(m1["ball_pos"][1], -obs["ball_pos"][1])
        self.assertAlmostEqual(m1["ball_vel"][1], -obs["ball_vel"][1])
        self.assertAlmostEqual(m1["ball_spin"][0], -obs["ball_spin"][0])
        self.assertAlmostEqual(m1["ball_spin"][2], -obs["ball_spin"][2])
        self.assertAlmostEqual(m1["ball_spin"][1], obs["ball_spin"][1])
        for i in range(schema.NUM_PLAYERS):
            self.assertAlmostEqual(m1["players"][i]["pos_y"], -obs["players"][i]["pos_y"])
            self.assertAlmostEqual(m1["players"][i]["vel_y"], -obs["players"][i]["vel_y"])
            self.assertAlmostEqual(m1["players"][i]["facing_y"], -obs["players"][i]["facing_y"])
            self.assertEqual(m1["players"][i]["left_foot"], not obs["players"][i]["left_foot"])
        m2 = schema.mirror_observation_y(m1)
        self.assertEqual(m2, obs)

        vec, _ = schema.encode_observation_v1(obs)
        vm1 = schema.mirror_observation_y(vec)
        assert isinstance(vm1, np.ndarray)
        vm2 = schema.mirror_observation_y(vm1)
        np.testing.assert_allclose(vm2, vec, atol=0.0, rtol=0.0)
        # Encoded mirrored dict matches mirrored flat vector bit-for-bit
        vm_from_dict, _ = schema.encode_observation_v1(m1)
        np.testing.assert_allclose(vm1, vm_from_dict, atol=1e-6)

    def test_whole_match_split_disjointness_and_v1_loader(self) -> None:
        recs = _make_synthetic_s5_records(num_matches=10, decisions_per_match=6)
        tr, va, te = dataset.split_by_match(recs, train_frac=0.6, val_frac=0.2, seed=42)
        self.assertTrue(tr and va and te)
        dataset.assert_disjoint_splits(tr, va, te)

        # Tampering one record's match/seed pair into val must raise
        with self.assertRaises(ValueError):
            dataset.assert_disjoint_splits(tr, va + [tr[0]], te)

        # Test v1 NDJSON trace loading compatibility
        with tempfile.TemporaryDirectory() as td:
            p = Path(td) / "v1_trace.jsonl"
            lines = [
                json.dumps({"kind": "header", "schema": 1, "seed": 2027, "real_duration_minutes": 2, "lineups": "simcore_defaults"}),
                json.dumps({"kind": "decision", "serial": 1, "step": 10, "half": 1, "clock_ticks": 10, "actor": 9, "context": 0, "action": 4, "receiver": 7, "score": 1.2, "safety": 0.8, "power": 0.5, "skill": 0, "chip": False, "target": [10.0, 2.0, 0.11], "ball": [0.0, 0.0, 0.11]}),
                json.dumps({"kind": "result", "complete": True, "steps": 100, "home_goals": 2, "away_goals": 1, "decisions": 1}),
            ]
            p.write_text("\n".join(lines) + "\n", encoding="utf-8")
            v1_recs = dataset.load_jsonl_traces([p], require_complete_v1=True)
            self.assertEqual(len(v1_recs), 1)
            self.assertEqual(v1_recs[0].goal_diff_terminal, 1.0)
            self.assertEqual(v1_recs[0].cand_families, ["ground_pass"])
            self.assertEqual(v1_recs[0].obs_mask[schema.FIELD_INDEX["ball_pos_x"]], 1.0)
            self.assertEqual(v1_recs[0].obs_mask[schema.FIELD_INDEX["ball_spin_x"]], 0.0)

    def test_train_only_norm_stats(self) -> None:
        recs = _make_synthetic_s5_records(num_matches=6, decisions_per_match=4)
        tr, va, _ = dataset.split_by_match(recs, train_frac=0.5, val_frac=0.25, seed=7)
        # Put an extreme outlier in val; norm stats fit on train must be unaffected.
        va_copy = [r for r in va]
        va_copy[0].obs_features[schema.FIELD_INDEX["ball_pos_x"]] = 999999.0
        norm = dataset.fit_norm_stats(tr, forbidden_split_keys={r.split_key for r in va_copy})
        self.assertLess(abs(float(norm.mean[schema.FIELD_INDEX["ball_pos_x"]])), 100.0)
        self.assertLess(float(norm.std[schema.FIELD_INDEX["ball_pos_x"]]), 100.0)
        with self.assertRaises(ValueError):
            dataset.fit_norm_stats(tr + va_copy[:1], forbidden_split_keys={va_copy[0].split_key})

    def test_dataset_gt64_deterministic_truncation_and_illegal_label_reject(self) -> None:
        obs = _make_synthetic_obs(777)
        cands = []
        for i in range(72):
            cands.append({
                "id": i,
                "action": int(schema.EChoice.CARRY),
                "target": [float(i), 0.0, 0.11],
                "power": 0.5,
                "safety": 0.5,
                "legacy_score": 10.0 - 0.1 * i,
                "legal": True,
                "is_emergency_fallback": False,
                "post_processed": False,
            })
        # Place legacy_id, selected_id, and emergency fallback past index 64 with low legacy_score.
        cands[69]["is_emergency_fallback"] = True
        cands[69]["action"] = int(schema.EChoice.CLEAR)
        cands[70]["legacy_score"] = -50.0
        cands[71]["legacy_score"] = -60.0
        row = {
            "match_id": "trunc_m",
            "seed": 777,
            "lineup_pair": "LP_t",
            "step": 1,
            "half": 1,
            "clock_ticks": 1,
            "actor": 9,
            "actor_team": 0,
            "context": 0,
            "obs": obs,
            "candidates": cands,
            "selected_id": 71,
            "legacy_id": 70,
        }
        rec = dataset._build_record_from_s5_row(row, {}, "trunc_m")
        self.assertEqual(len(rec.cand_ids), schema.MAX_POLICY_CANDIDATES)
        kept = set(int(x) for x in rec.cand_ids)
        self.assertIn(69, kept)
        self.assertIn(70, kept)
        self.assertIn(71, kept)
        self.assertEqual(int(rec.cand_ids[rec.selected_idx]), 71)
        self.assertEqual(int(rec.cand_ids[rec.legacy_idx]), 70)

        # reject_truncated=True must raise instead of truncating
        with self.assertRaises(ValueError):
            dataset._build_record_from_s5_row(row, {}, "trunc_m", reject_truncated=True)

        # Illegal selected_id must raise instead of silently redirecting to index 0
        bad_row = dict(row)
        bad_cands = [dict(c) for c in cands[:4]]
        bad_cands[2]["legal"] = False
        bad_row["candidates"] = bad_cands
        bad_row["selected_id"] = 2
        bad_row["legacy_id"] = 0
        with self.assertRaises(ValueError):
            dataset._build_record_from_s5_row(bad_row, {}, "trunc_m")

    def test_bc_masked_loss_and_separate_heads(self) -> None:
        logits = torch.tensor([[1.0, 2.0, 1000.0], [0.5, -0.5, 50.0]], requires_grad=True)
        legal = torch.tensor([[True, True, False], [True, True, False]])
        targets = torch.tensor([1, 0])
        loss = train_bc.masked_cross_entropy_loss(logits, legal, targets)
        self.assertTrue(torch.isfinite(loss))
        loss.backward()
        assert logits.grad is not None
        # Illegal column receives zero gradient.
        self.assertAlmostEqual(float(logits.grad[0, 2].item()), 0.0, places=6)
        self.assertAlmostEqual(float(logits.grad[1, 2].item()), 0.0, places=6)

        recs = _make_synthetic_s5_records(num_matches=6, decisions_per_match=6)
        tr, va, _ = dataset.split_by_match(recs, train_frac=0.6, val_frac=0.2, seed=11)
        art1 = train_bc.train_bc(tr, va, hidden_dims=(16,), activation="relu", epochs=2, seed=123)
        art2 = train_bc.train_bc(tr, va, hidden_dims=(16,), activation="relu", epochs=2, seed=123)
        self.assertAlmostEqual(art1.metrics["outfield"]["val_loss"], art2.metrics["outfield"]["val_loss"], places=6)
        self.assertGreater(art1.metrics["keeper"]["n_train"], 0.0)

    def test_calibration_beta_smoothing_and_gate(self) -> None:
        self.assertAlmostEqual(calibrate.beta_smooth(0.0, 0.0), 0.5)
        self.assertAlmostEqual(calibrate.beta_smooth(1.0, 1.0), 2.0 / 3.0)
        recs = _make_synthetic_s5_records(num_matches=16, decisions_per_match=10)
        tr, va, _ = dataset.split_by_match(recs, train_frac=0.6, val_frac=0.2, seed=21)

        rep_pass = calibrate.fit_calibrators(tr, va, method="platt", brier_threshold=0.50, ece_threshold=0.50)
        self.assertTrue(rep_pass.calibrated)
        self.assertTrue(rep_pass.reliability_table)
        self.assertEqual(set(rep_pass.per_family.keys()), set(schema.ACTION_FAMILIES))

        rep_fail = calibrate.fit_calibrators(tr, va, method="isotonic", brier_threshold=0.001, ece_threshold=0.001)
        self.assertFalse(rep_fail.calibrated)

        # Verify val labels are NEVER used to fit calibrators: flipping val labels leaves predictions identical.
        import copy
        va_flipped = [copy.copy(r) for r in va]
        for r in va_flipped:
            if r.executed_success is not None:
                r.executed_success = 1.0 - float(r.executed_success)
        rep_iso_orig = calibrate.fit_calibrators(tr, va, method="isotonic", brier_threshold=0.5, ece_threshold=0.5)
        rep_iso_flip = calibrate.fit_calibrators(tr, va_flipped, method="isotonic", brier_threshold=0.5, ece_threshold=0.5)
        for r_orig, r_flip in zip(va, va_flipped):
            self.assertAlmostEqual(
                rep_iso_orig.predict_execute_prob(r_orig),
                rep_iso_flip.predict_execute_prob(r_flip),
                places=12,
            )

    def test_value_objectives_shaping_and_forbidden_rewards(self) -> None:
        self.assertAlmostEqual(train_value.compute_terminal_target(6.0, "goal_diff"), 1.0)
        self.assertAlmostEqual(train_value.compute_terminal_target(-1.5, "goal_diff"), -0.5)
        self.assertAlmostEqual(train_value.compute_terminal_target(0.1, "wdl"), 1.0)
        self.assertAlmostEqual(train_value.compute_terminal_target(0.0, "wdl"), 0.0)
        self.assertAlmostEqual(train_value.compute_terminal_target(-2.0, "wdl"), -1.0)

        shaped = train_value.potential_shaped_reward(0.0, 0.2, 0.5, 6.0, done=False)
        self.assertAlmostEqual(shaped, math.exp(-1.0) * 0.5 - 0.2, places=6)
        shaped_done = train_value.potential_shaped_reward(1.0, 0.2, 0.5, 1.0, done=True)
        self.assertAlmostEqual(shaped_done, 0.8, places=6)

        for bad_term in ("pass_count", "shot_count", "stoppage_ticks", "possession_duration"):
            with self.assertRaises(ValueError):
                train_value.potential_shaped_reward(0.0, 0.0, 0.0, 1.0, extra_reward_terms={bad_term: 0.1})

        recs = _make_synthetic_s5_records(num_matches=6, decisions_per_match=5)
        tr, va, _ = dataset.split_by_match(recs, train_frac=0.6, val_frac=0.2, seed=5)
        art = train_value.train_value_model(tr, va, objective="goal_diff", use_shaping=True, epochs=2, seed=5)
        with torch.no_grad():
            x = torch.from_numpy(np.stack([r.obs_features for r in va], axis=0))
            v, risk = art.model.predict_value_and_risk(x)
            self.assertTrue(bool(torch.all((v >= -1.0) & (v <= 1.0))))
            self.assertTrue(bool(torch.all((risk >= 0.0) & (risk <= 1.0))))

    def test_ranker_bounds_and_q_mix(self) -> None:
        q = train_ranker.compose_q1(0.55, 0.30, -0.18, 0.04, fatigue_cost=0.10, foul_risk=0.05, coach_bias=0.005)
        self.assertAlmostEqual(q, 0.046, places=6)
        with self.assertRaises(ValueError):
            train_ranker.compose_q1(0.5, 0.1, -0.1, 0.0, coach_bias=0.021)
        with self.assertRaises(ValueError):
            train_ranker.compose_q1(0.5, 0.1, -0.1, 0.0, coach_bias=-0.021)

        recs = _make_synthetic_s5_records(num_matches=6, decisions_per_match=5)
        tr, va, _ = dataset.split_by_match(recs, train_frac=0.6, val_frac=0.2, seed=9)
        q_targets = [np.linspace(-0.1, 0.2, r.cand_features.shape[0], dtype=np.float32) for r in tr]
        art = train_ranker.train_ranker(tr, va, q_targets, hidden_dims=(16,), epochs=2, seed=9)
        self.assertTrue(math.isfinite(art.metrics["train_loss"]))
        qm = train_ranker.compute_q_mix(1.5, 0.2, art.legacy_score_mean, art.legacy_score_std, 0.5)
        self.assertTrue(math.isfinite(qm))

    def test_selfplay_pool_enforcement_and_anomaly_rejection(self) -> None:
        pool = selfplay.default_opponent_pool()
        frac = selfplay.validate_opponent_pool(pool)
        self.assertLessEqual(frac, 0.25)

        # >25% self-play must be rejected
        bad_pool = list(pool)
        bad_pool[0] = selfplay.OpponentEntry("self_mirror", "self", 0.50, "Balanced", "balanced", "dry", "")
        with self.assertRaises(ValueError):
            selfplay.validate_opponent_pool(bad_pool)

        # Overlapping train/eval seed or lineup pools must be rejected
        with self.assertRaises(ValueError):
            selfplay.assert_disjoint_seed_lineup_pools([1, 2], [2, 3], ["A"], ["B"])
        with self.assertRaises(ValueError):
            selfplay.assert_disjoint_seed_lineup_pools([1], [2], ["A"], ["A"])

        tasks = selfplay.build_pool_schedule(pool, [100, 101], ["EV_1"], num_pairs=20, rng_seed=3)
        # Infeasible num_pairs (< len(non_self_indices)) must raise cleanly instead of looping forever.
        with self.assertRaises(ValueError):
            selfplay.build_pool_schedule(pool, [100, 101], ["EV_1"], num_pairs=5, rng_seed=3)
        # Small feasible num_pairs (== len(non_self_indices)) must also terminate and keep self <= 25%.
        min_tasks = selfplay.build_pool_schedule(pool, [100, 101], ["EV_1"], num_pairs=6, rng_seed=3)
        self.assertEqual(len(min_tasks), 12)
        self.assertLessEqual(sum(1 for t in min_tasks if t.opponent.kind == "self") / len(min_tasks), 0.25)
        ok_summary = selfplay.evaluate_candidate("cand_ok", pool, tasks)
        self.assertTrue(ok_summary.accepted)
        self.assertLessEqual(ok_summary.self_play_fraction, 0.25)

        for anom in selfplay.ANOMALY_NAMES:
            bad_val = 2.0 if anom == "keeper_blunder_spike" else 0.1
            bad_summary = selfplay.evaluate_candidate(
                f"cand_{anom}",
                pool,
                tasks,
                runner=lambda t, k=anom, v=bad_val: selfplay.synthetic_match_adapter(t, injected_anomalies={k: v}),
            )
            self.assertFalse(bad_summary.accepted, msg=f"Should reject on {anom}")
            self.assertTrue(any(anom in r for r in bad_summary.rejected_reasons))

    def test_yfmw_export_roundtrip_nan_rejection_and_cal_gate(self) -> None:
        # 2-layer MLP head (1 hidden + 1 output) matching PolicyModelLoader.h kMaxHeadLayers=2
        in_dim = schema.FEATURE_DIM + schema.CANDIDATE_FEATURE_DIM
        head = train_bc.CandidateMLPHead(in_dim, hidden_dims=(8,), activation="relu")
        tensors = head.export_tensors("outfield")
        heads = [head.export_spec("outfield", "outfield")]
        mean = [0.0] * schema.FEATURE_DIM
        std = [1.0] * schema.FEATURE_DIM

        with tempfile.TemporaryDirectory() as td:
            # Uncalibrated export rejected unless explicitly allowed
            with self.assertRaises(ValueError):
                export_model.export_model_bundle(
                    Path(td) / "blocked", tensors, heads,
                    norm_mean=mean, norm_std=std, calibrated=False,
                )

            out_dir = Path(td) / "bundle"
            res = export_model.export_model_bundle(
                out_dir, tensors, heads,
                norm_mean=mean, norm_std=std,
                calibration_brier=0.14, calibrated=True,
                confidence_table=[0.0, 0.5, 1.0],
            )
            blob = Path(res["weights_bin"]).read_bytes()
            sha_file = Path(res["weights_sha256"]).read_text(encoding="utf-8").strip().split()[0]
            schema_json = json.loads(Path(res["schema_json"]).read_text(encoding="utf-8"))
            self.assertEqual(hashlib.sha256(blob).hexdigest(), sha_file)
            self.assertEqual(schema_json["weights_sha256"], sha_file)
            self.assertEqual(schema_json["observation_schema_hash"], schema.OBSERVATION_SCHEMA_V1_HASH_HEX)
            self.assertEqual(len(schema_json), 13)  # exact PolicyModelLoader.h strict key count

            parsed = export_model.parse_yfmw_bytes(blob)
            self.assertEqual(set(parsed.keys()), set(tensors.keys()))
            for k, orig in tensors.items():
                np.testing.assert_allclose(parsed[k].data.reshape(orig.shape), orig, atol=0.0, rtol=0.0)

            # NaN rejection
            bad_tensors = dict(tensors)
            bad_w = bad_tensors["outfield.fc0.weight"].copy()
            bad_w[0, 0] = np.nan
            bad_tensors["outfield.fc0.weight"] = bad_w
            with self.assertRaises(ValueError):
                export_model.pack_yfmw_bytes(bad_tensors)

    def test_candidate_norm_folding_equivalence(self) -> None:
        recs = _make_synthetic_s5_records(num_matches=6, decisions_per_match=6)
        tr, va, _ = dataset.split_by_match(recs, train_frac=0.6, val_frac=0.2, seed=31)
        norm = dataset.fit_norm_stats(tr, forbidden_split_keys={r.split_key for r in va})
        cand_norm = dataset.fit_candidate_norm_stats(tr, forbidden_split_keys={r.split_key for r in va})

        # Confirm fit_candidate_norm_stats rejects non-train leakage
        with self.assertRaises(ValueError):
            dataset.fit_candidate_norm_stats(tr + va[:1], forbidden_split_keys={va[0].split_key})

        art = train_bc.train_bc(tr, va, norm=norm, cand_norm=cand_norm, hidden_dims=(16,), activation="relu", epochs=3, seed=31)
        raw_tensors = art.outfield_head.export_tensors("outfield")
        folded_tensors = export_model.fold_candidate_norm_into_tensors(
            raw_tensors, "outfield", schema.FEATURE_DIM, cand_norm.mean.tolist(), cand_norm.std.tolist()
        )
        # Reconstruct folded head and verify exact equivalence on RAW candidate features vs NORMALIZED training input.
        folded_head = train_bc.CandidateMLPHead(schema.FEATURE_DIM + schema.CANDIDATE_FEATURE_DIM, hidden_dims=(16,), activation="relu")
        with torch.no_grad():
            folded_head.linear_layers()[0].weight.copy_(torch.from_numpy(folded_tensors["outfield.fc0.weight"]))
            folded_head.linear_layers()[0].bias.copy_(torch.from_numpy(folded_tensors["outfield.fc0.bias"]))
            folded_head.linear_layers()[1].weight.copy_(torch.from_numpy(folded_tensors["outfield.fc1.weight"]))
            folded_head.linear_layers()[1].bias.copy_(torch.from_numpy(folded_tensors["outfield.fc1.bias"]))

        art.outfield_head.eval()
        folded_head.eval()
        max_err = 0.0
        for r in va[:10]:
            obs_n = norm.transform(r.obs_features, r.obs_mask)
            c_raw = np.where(r.cand_mask > 0.5, r.cand_features, 0.0)
            c_n = cand_norm.transform(r.cand_features, r.cand_mask)
            x_norm = np.concatenate([np.broadcast_to(obs_n[None, :], (c_n.shape[0], schema.FEATURE_DIM)), c_n], axis=1)
            x_raw = np.concatenate([np.broadcast_to(obs_n[None, :], (c_raw.shape[0], schema.FEATURE_DIM)), c_raw], axis=1)
            with torch.no_grad():
                y_norm = art.outfield_head(torch.from_numpy(x_norm.astype(np.float32)))
                y_fold = folded_head(torch.from_numpy(x_raw.astype(np.float32)))
                max_err = max(max_err, float(torch.max(torch.abs(y_norm - y_fold)).item()))
        self.assertLess(max_err, 1e-4)


if __name__ == "__main__":
    unittest.main()
