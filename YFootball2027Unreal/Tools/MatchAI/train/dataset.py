"""Whole-match NDJSON/JSONL dataset loader, split guard, mirror augmentation, and train-only normalization."""

from __future__ import annotations

from dataclasses import dataclass
from pathlib import Path
from typing import Any, Mapping, Sequence
import json

import numpy as np

try:
    from .schema import (
        CANDIDATE_FEATURE_DIM,
        EDecisionContext,
        FEATURE_DIM,
        FEATURE_NAMES,
        MAX_POLICY_CANDIDATES,
        ZSCORE_MASK,
        assert_no_leakage,
        encode_candidate_features,
        encode_observation_v1,
        map_action_family,
        mirror_candidate_y,
        mirror_observation_y,
    )
except ImportError:  # pragma: no cover
    from schema import (  # type: ignore
        CANDIDATE_FEATURE_DIM,
        EDecisionContext,
        FEATURE_DIM,
        FEATURE_NAMES,
        MAX_POLICY_CANDIDATES,
        ZSCORE_MASK,
        assert_no_leakage,
        encode_candidate_features,
        encode_observation_v1,
        map_action_family,
        mirror_candidate_y,
        mirror_observation_y,
    )


@dataclass
class DecisionRecord:
    """Normalized decision example from either v1 decision traces or S5 full candidate traces."""

    match_id: str
    split_key: str
    seed: int
    lineup_pair: str
    step: int
    half: int
    clock_ticks: int
    actor: int
    actor_team: int
    context: int
    obs_features: np.ndarray        # float32[FEATURE_DIM]
    obs_mask: np.ndarray            # float32[FEATURE_DIM] (1=present, 0=missing)
    cand_features: np.ndarray       # float32[K, CANDIDATE_FEATURE_DIM]
    cand_mask: np.ndarray           # float32[K, CANDIDATE_FEATURE_DIM]
    cand_legal: np.ndarray          # bool[K]
    cand_ids: np.ndarray            # int64[K]
    cand_legacy_scores: np.ndarray  # float32[K]
    cand_actions: np.ndarray        # int64[K]
    cand_families: list[str]
    selected_idx: int               # index inside [0..K-1]
    legacy_idx: int                 # index inside [0..K-1]
    team_ovr: float = 75.0
    opp_ovr: float = 75.0
    water: float = 0.0
    loose_snow: float = 0.0
    pressure: float = 0.0
    dist_to_target: float = 0.0
    executed_success: float | None = None
    concede_4s: float | None = None
    goal_diff_terminal: float | None = None
    wdl_terminal: float | None = None
    delta_t_sec: float = 1.0
    next_obs_features: np.ndarray | None = None
    done: bool = False
    mirrored: bool = False
    raw_obs: dict[str, Any] | None = None
    raw_candidates: list[dict[str, Any]] | None = None


@dataclass
class NormStats:
    """Train-only standardization parameters."""

    mean: np.ndarray       # float32[D]
    std: np.ndarray        # float32[D]
    zscore_mask: np.ndarray  # bool[D]
    fit_match_ids: tuple[str, ...]

    def transform(self, x: np.ndarray, valid_mask: np.ndarray | None = None) -> np.ndarray:
        out = x.astype(np.float32, copy=True)
        z = self.zscore_mask
        if out.ndim == 1:
            out[z] = (out[z] - self.mean[z]) / self.std[z]
            if valid_mask is not None:
                out = np.where(valid_mask > 0.5, out, 0.0).astype(np.float32)
            return out
        out[:, z] = (out[:, z] - self.mean[None, z]) / self.std[None, z]
        if valid_mask is not None:
            out = np.where(valid_mask > 0.5, out, 0.0).astype(np.float32)
        return out

    def to_dict(self) -> dict[str, Any]:
        return {
            "mean": [float(v) for v in self.mean],
            "std": [float(v) for v in self.std],
            "zscore_mask": [bool(v) for v in self.zscore_mask],
            "fit_match_ids": list(self.fit_match_ids),
        }


def _compute_split_key(
    match_id: str | None,
    seed: int,
    lineup_pair: str,
) -> str:
    if match_id:
        return str(match_id)
    return f"seed={seed}|lineup={lineup_pair}"


def _build_record_from_v1_decision(
    row: Mapping[str, Any],
    header: Mapping[str, Any],
    result: Mapping[str, Any],
    fallback_match_id: str,
) -> DecisionRecord:
    seed = int(header.get("seed", row.get("seed", 0)))
    lineup_pair = str(header.get("lineup_pair", header.get("lineups", "simcore_defaults")))
    match_id = str(header.get("match_id", row.get("match_id", fallback_match_id)))
    split_key = _compute_split_key(match_id if match_id else None, seed, lineup_pair)

    context = int(row.get("context", EDecisionContext.OPEN_PLAY))
    action = int(row.get("action", 0))
    ball = row.get("ball", [0.0, 0.0, 0.0])
    target = row.get("target", [0.0, 0.0, 0.0])
    obs_dict: dict[str, Any] = {
        "half": row.get("half", 1),
        "clock_ticks": row.get("clock_ticks", 0),
        "actor_slot": row.get("actor", -1),
        "actor_team": row.get("actor_team", 0),
        "decision_context": context,
        "ball_pos": list(ball) if isinstance(ball, (list, tuple)) else [0.0, 0.0, 0.0],
        "water": header.get("water", 0.0),
        "loose_snow": header.get("loose_snow", 0.0),
    }
    cand_dict: dict[str, Any] = {
        "id": 0,
        "action": action,
        "receiver": row.get("receiver", -1),
        "target": list(target) if isinstance(target, (list, tuple)) else [0.0, 0.0, 0.0],
        "power": row.get("power", 0.0),
        "safety": row.get("safety", 0.0),
        "legacy_score": row.get("score", 0.0),
        "skill": row.get("skill", 0),
        "chip": bool(row.get("chip", False)),
        "legal": True,
    }
    obs_vec, obs_mask = encode_observation_v1(obs_dict)
    c_vec, c_mask = encode_candidate_features(cand_dict, context=context)
    dx = float(cand_dict["target"][0]) - float(obs_dict["ball_pos"][0])
    dy = float(cand_dict["target"][1]) - float(obs_dict["ball_pos"][1])

    hg = result.get("home_goals")
    ag = result.get("away_goals")
    gd: float | None = None
    wdl: float | None = None
    if hg is not None and ag is not None:
        diff = float(hg) - float(ag)
        if int(row.get("actor_team", 0)) == 1:
            diff = -diff
        gd = diff
        wdl = 1.0 if diff > 0 else (-1.0 if diff < 0 else 0.0)

    return DecisionRecord(
        match_id=match_id,
        split_key=split_key,
        seed=seed,
        lineup_pair=lineup_pair,
        step=int(row.get("step", 0)),
        half=int(row.get("half", 1)),
        clock_ticks=int(row.get("clock_ticks", 0)),
        actor=int(row.get("actor", -1)),
        actor_team=int(row.get("actor_team", 0)),
        context=context,
        obs_features=obs_vec,
        obs_mask=obs_mask,
        cand_features=c_vec[None, :],
        cand_mask=c_mask[None, :],
        cand_legal=np.array([True], dtype=bool),
        cand_ids=np.array([0], dtype=np.int64),
        cand_legacy_scores=np.array([float(cand_dict["legacy_score"])], dtype=np.float32),
        cand_actions=np.array([action], dtype=np.int64),
        cand_families=[map_action_family(action, context)],
        selected_idx=0,
        legacy_idx=0,
        team_ovr=float(header.get("home_ovr", 75.0)),
        opp_ovr=float(header.get("away_ovr", 75.0)),
        water=float(header.get("water", 0.0)),
        loose_snow=float(header.get("loose_snow", 0.0)),
        dist_to_target=float(np.hypot(dx, dy)),
        goal_diff_terminal=gd,
        wdl_terminal=wdl,
        raw_obs=obs_dict,
        raw_candidates=[cand_dict],
    )


def _truncate_candidates_deterministic(
    raw_cands: list[dict[str, Any]],
    selected_id: int,
    legacy_id: int,
    cap: int = MAX_POLICY_CANDIDATES,
) -> list[dict[str, Any]]:
    """Deterministic truncation matching S1 priority: legacy > selected > fallback > post_processed > score > id."""
    if len(raw_cands) <= cap:
        return raw_cands

    def priority_key(item: tuple[int, dict[str, Any]]) -> tuple[int, int, int, int, float, int]:
        pos, c = item
        cid = int(c.get("id", pos))
        is_legacy = 1 if cid == legacy_id else 0
        is_selected = 1 if cid == selected_id else 0
        is_fb = 1 if bool(c.get("is_emergency_fallback", c.get("is_fallback", False))) else 0
        is_pp = 1 if bool(c.get("post_processed", False)) else 0
        score = float(c.get("legacy_score", c.get("score", -1e9)))
        return (-is_legacy, -is_selected, -is_fb, -is_pp, -score, cid)

    ranked = sorted(enumerate(raw_cands), key=priority_key)
    kept_positions = sorted(pos for pos, _ in ranked[:cap])
    return [raw_cands[pos] for pos in kept_positions]


def _build_record_from_s5_row(
    row: Mapping[str, Any],
    header: Mapping[str, Any],
    fallback_match_id: str,
    *,
    reject_truncated: bool = False,
) -> DecisionRecord:
    raw_obs = dict(row.get("obs", {}))
    # Guard against forbidden keys accidentally packed into observation dict.
    assert_no_leakage(list(raw_obs.keys()))
    if "feature_names" in row:
        assert_no_leakage(list(row["feature_names"]))

    seed = int(row.get("seed", header.get("seed", 0)))
    lineup_pair = str(row.get("lineup_pair", header.get("lineup_pair", "default")))
    match_id = str(row.get("match_id", header.get("match_id", fallback_match_id)))
    split_key = _compute_split_key(match_id if match_id else None, seed, lineup_pair)

    context = int(row.get("context", raw_obs.get("decision_context", EDecisionContext.OPEN_PLAY)))
    raw_cands = list(row.get("candidates", []))
    if not raw_cands:
        raise ValueError(f"S5 decision row in match {match_id} has empty candidates[]")

    selected_id = int(row.get("selected_id", raw_cands[0].get("id", 0)))
    legacy_id = int(row.get("legacy_id", selected_id))

    if len(raw_cands) > MAX_POLICY_CANDIDATES:
        if reject_truncated:
            raise ValueError(
                f"S5 decision row in match {match_id} has {len(raw_cands)} candidates > {MAX_POLICY_CANDIDATES}"
            )
        raw_cands = _truncate_candidates_deterministic(raw_cands, selected_id, legacy_id, MAX_POLICY_CANDIDATES)

    obs_vec, obs_mask = encode_observation_v1(raw_obs)
    k = len(raw_cands)
    c_feats = np.zeros((k, CANDIDATE_FEATURE_DIM), dtype=np.float32)
    c_masks = np.zeros((k, CANDIDATE_FEATURE_DIM), dtype=np.float32)
    c_legal = np.zeros(k, dtype=bool)
    c_ids = np.zeros(k, dtype=np.int64)
    c_legacy = np.zeros(k, dtype=np.float32)
    c_actions = np.zeros(k, dtype=np.int64)
    c_families: list[str] = []

    selected_idx = -1
    legacy_idx = -1

    for i, c in enumerate(raw_cands):
        cid = int(c.get("id", i))
        c_ids[i] = cid
        c_legal[i] = bool(c.get("legal", True))
        act = int(c.get("action", 0))
        c_actions[i] = act
        c_families.append(map_action_family(act, context))
        c_legacy[i] = float(c.get("legacy_score", c.get("score", 0.0)))
        fv, fm = encode_candidate_features(c, context=context)
        c_feats[i] = fv
        c_masks[i] = fm
        if cid == selected_id:
            selected_idx = i
        if cid == legacy_id:
            legacy_idx = i

    if selected_idx < 0:
        raise ValueError(f"S5 row in match {match_id} missing selected_id={selected_id} in candidates[]")
    if legacy_idx < 0:
        raise ValueError(f"S5 row in match {match_id} missing legacy_id={legacy_id} in candidates[]")
    if not c_legal[selected_idx]:
        raise ValueError(
            f"S5 row in match {match_id} has illegal selected_id={selected_id} (refusing silent redirect)"
        )

    bx = float(obs_vec[FEATURE_NAMES.index("ball_pos_x")])
    by = float(obs_vec[FEATURE_NAMES.index("ball_pos_y")])
    sel_c = raw_cands[selected_idx]
    tx = float(sel_c.get("target_x", sel_c.get("target", [bx, by, 0.0])[0]))
    ty = float(sel_c.get("target_y", sel_c.get("target", [bx, by, 0.0])[1]))

    gd_raw = row.get("goal_diff_terminal")
    gd = float(gd_raw) if gd_raw is not None else None
    wdl_raw = row.get("wdl_terminal")
    if wdl_raw is not None:
        wdl = float(wdl_raw)
    elif gd is not None:
        wdl = 1.0 if gd > 0 else (-1.0 if gd < 0 else 0.0)
    else:
        wdl = None

    exec_raw = row.get("executed_success")
    if exec_raw is None and isinstance(row.get("outcome"), Mapping):
        exec_raw = row["outcome"].get("executed_success")
    c4_raw = row.get("concede_4s_flag", row.get("concede_4s"))
    if c4_raw is None and isinstance(row.get("outcome"), Mapping):
        c4_raw = row["outcome"].get("concede_4s")

    next_obs_vec: np.ndarray | None = None
    if isinstance(row.get("next_obs"), Mapping):
        assert_no_leakage(list(row["next_obs"].keys()))
        next_obs_vec, _ = encode_observation_v1(row["next_obs"])

    return DecisionRecord(
        match_id=match_id,
        split_key=split_key,
        seed=seed,
        lineup_pair=lineup_pair,
        step=int(row.get("step", 0)),
        half=int(row.get("half", raw_obs.get("half", 1))),
        clock_ticks=int(row.get("clock_ticks", raw_obs.get("clock_ticks", 0))),
        actor=int(row.get("actor", raw_obs.get("actor_slot", -1))),
        actor_team=int(row.get("actor_team", raw_obs.get("actor_team", 0))),
        context=context,
        obs_features=obs_vec,
        obs_mask=obs_mask,
        cand_features=c_feats,
        cand_mask=c_masks,
        cand_legal=c_legal,
        cand_ids=c_ids,
        cand_legacy_scores=c_legacy,
        cand_actions=c_actions,
        cand_families=c_families,
        selected_idx=selected_idx,
        legacy_idx=legacy_idx,
        team_ovr=float(row.get("team_ovr", header.get("home_ovr", 75.0))),
        opp_ovr=float(row.get("opp_ovr", header.get("away_ovr", 75.0))),
        water=float(raw_obs.get("water", header.get("water", 0.0))),
        loose_snow=float(raw_obs.get("loose_snow", header.get("loose_snow", 0.0))),
        pressure=float(raw_obs.get("pressure", row.get("pressure", 0.0))),
        dist_to_target=float(np.hypot(tx - bx, ty - by)),
        executed_success=float(exec_raw) if exec_raw is not None else None,
        concede_4s=float(c4_raw) if c4_raw is not None else None,
        goal_diff_terminal=gd,
        wdl_terminal=wdl,
        delta_t_sec=float(row.get("delta_t_sec", row.get("dt_sec", 1.0))),
        next_obs_features=next_obs_vec,
        done=bool(row.get("done", False)),
        raw_obs=raw_obs,
        raw_candidates=raw_cands,
    )


def load_jsonl_traces(
    paths: Sequence[str | Path],
    *,
    require_complete_v1: bool = False,
    reject_truncated: bool = False,
) -> list[DecisionRecord]:
    """Load one or more NDJSON/JSONL trace files (supports both v1 and S5 candidate formats)."""
    records: list[DecisionRecord] = []
    for p_raw in paths:
        path = Path(p_raw)
        rows: list[dict[str, Any]] = []
        with path.open("r", encoding="utf-8") as fh:
            for line_no, line in enumerate(fh, start=1):
                s = line.strip()
                if not s:
                    continue
                try:
                    rows.append(json.loads(s))
                except json.JSONDecodeError as exc:
                    raise ValueError(f"Malformed JSON at {path}:{line_no}: {exc}") from exc

        header: dict[str, Any] = {}
        result: dict[str, Any] = {}
        v1_decisions: list[dict[str, Any]] = []
        fallback_match_id = path.stem

        for row in rows:
            kind = row.get("kind")
            if kind == "header":
                header = row
            elif kind == "result":
                result = row
            elif kind == "decision" and "candidates" not in row:
                v1_decisions.append(row)
            elif "candidates" in row:
                records.append(
                    _build_record_from_s5_row(row, header, fallback_match_id, reject_truncated=reject_truncated)
                )

        if v1_decisions:
            if require_complete_v1 and not bool(result.get("complete", False)):
                raise ValueError(f"Incomplete v1 trace rejected: {path}")
            for row in v1_decisions:
                records.append(
                    _build_record_from_v1_decision(row, header, result, fallback_match_id)
                )
    return records


def mirror_record(rec: DecisionRecord) -> DecisionRecord:
    """Create a Y-mirrored copy of a DecisionRecord matching C++ MirrorObservationY."""
    if rec.raw_obs is not None and rec.raw_candidates is not None:
        m_obs = mirror_observation_y(rec.raw_obs)
        assert isinstance(m_obs, dict)
        m_vec, m_mask = encode_observation_v1(m_obs)
        m_cands = [mirror_candidate_y(c) for c in rec.raw_candidates]
        c_feats = np.zeros_like(rec.cand_features)
        c_masks = np.zeros_like(rec.cand_mask)
        for i, c in enumerate(m_cands):
            fv, fm = encode_candidate_features(c, context=rec.context)
            c_feats[i] = fv
            c_masks[i] = fm
    else:
        m_obs = None
        m_cands = None
        m_vec = mirror_observation_y(rec.obs_features)
        assert isinstance(m_vec, np.ndarray)
        m_mask = rec.obs_mask.copy()
        c_feats = rec.cand_features.copy()
        c_feats[:, 4] = np.where(c_feats[:, 4] == 0.0, 0.0, -c_feats[:, 4])  # cand_target_y
        c_masks = rec.cand_mask.copy()

    m_next: np.ndarray | None = None
    if rec.next_obs_features is not None:
        mn = mirror_observation_y(rec.next_obs_features)
        assert isinstance(mn, np.ndarray)
        m_next = mn

    return DecisionRecord(
        match_id=rec.match_id,
        split_key=rec.split_key,
        seed=rec.seed,
        lineup_pair=rec.lineup_pair,
        step=rec.step,
        half=rec.half,
        clock_ticks=rec.clock_ticks,
        actor=rec.actor,
        actor_team=rec.actor_team,
        context=rec.context,
        obs_features=m_vec,
        obs_mask=m_mask,
        cand_features=c_feats,
        cand_mask=c_masks,
        cand_legal=rec.cand_legal.copy(),
        cand_ids=rec.cand_ids.copy(),
        cand_legacy_scores=rec.cand_legacy_scores.copy(),
        cand_actions=rec.cand_actions.copy(),
        cand_families=list(rec.cand_families),
        selected_idx=rec.selected_idx,
        legacy_idx=rec.legacy_idx,
        team_ovr=rec.team_ovr,
        opp_ovr=rec.opp_ovr,
        water=rec.water,
        loose_snow=rec.loose_snow,
        pressure=rec.pressure,
        dist_to_target=rec.dist_to_target,
        executed_success=rec.executed_success,
        concede_4s=rec.concede_4s,
        goal_diff_terminal=rec.goal_diff_terminal,
        wdl_terminal=rec.wdl_terminal,
        delta_t_sec=rec.delta_t_sec,
        next_obs_features=m_next,
        done=rec.done,
        mirrored=not rec.mirrored,
        raw_obs=m_obs,
        raw_candidates=m_cands,
    )


def augment_with_mirrors(records: Sequence[DecisionRecord]) -> list[DecisionRecord]:
    """Return original + Y-mirrored records (call on TRAIN split only if desired)."""
    out = list(records)
    out.extend(mirror_record(r) for r in records)
    return out


def assert_disjoint_splits(
    train: Sequence[DecisionRecord],
    val: Sequence[DecisionRecord],
    test: Sequence[DecisionRecord],
) -> None:
    """Assert zero overlap in both match_id and (seed, lineup_pair) across splits."""
    def keys(rs: Sequence[DecisionRecord]) -> tuple[set[str], set[tuple[int, str]]]:
        return (
            {r.split_key for r in rs},
            {(r.seed, r.lineup_pair) for r in rs},
        )

    tk, tp = keys(train)
    vk, vp = keys(val)
    xk, xp = keys(test)

    for a_name, a, b_name, b in (
        ("train", tk, "val", vk),
        ("train", tk, "test", xk),
        ("val", vk, "test", xk),
    ):
        overlap = a & b
        if overlap:
            raise ValueError(f"Split leakage between {a_name} and {b_name} on match/split keys: {overlap}")
    for a_name, a, b_name, b in (
        ("train", tp, "val", vp),
        ("train", tp, "test", xp),
        ("val", vp, "test", xp),
    ):
        overlap = a & b
        if overlap:
            raise ValueError(f"Split leakage between {a_name} and {b_name} on (seed, lineup_pair): {overlap}")


def split_by_match(
    records: Sequence[DecisionRecord],
    train_frac: float = 0.7,
    val_frac: float = 0.15,
    seed: int = 2027,
) -> tuple[list[DecisionRecord], list[DecisionRecord], list[DecisionRecord]]:
    """Deterministic whole-match split grouped strictly by (seed, lineup_pair) / match_id.

    Guarantees zero match_id and zero (seed, lineup_pair) overlap across train/val/test.
    """
    if not (0.0 < train_frac < 1.0 and 0.0 <= val_frac < 1.0 and train_frac + val_frac < 1.0):
        raise ValueError("Invalid split fractions; require train_frac > 0, val_frac >= 0, sum < 1")

    # Group by (seed, lineup_pair) via union so distinct match_ids sharing the same pair stay together.
    groups: dict[tuple[int, str], list[DecisionRecord]] = {}
    for r in records:
        groups.setdefault((r.seed, r.lineup_pair), []).append(r)

    group_keys = sorted(groups.keys())
    if len(group_keys) < 3 and val_frac > 0.0:
        raise ValueError(f"Need at least 3 distinct match groups to split train/val/test, got {len(group_keys)}")

    rng = np.random.default_rng(seed)
    order = rng.permutation(len(group_keys))
    shuffled = [group_keys[int(i)] for i in order]

    n = len(shuffled)
    n_train = max(1, int(round(n * train_frac)))
    n_val = max(1, int(round(n * val_frac))) if val_frac > 0.0 else 0
    if n_train + n_val >= n:
        n_train = max(1, n - n_val - 1)
    if n_train + n_val >= n:
        n_val = max(0, n - n_train - 1)

    train_keys = set(shuffled[:n_train])
    val_keys = set(shuffled[n_train:n_train + n_val])
    test_keys = set(shuffled[n_train + n_val:])

    train = [r for k in train_keys for r in groups[k]]
    val = [r for k in val_keys for r in groups[k]]
    test = [r for k in test_keys for r in groups[k]]
    assert_disjoint_splits(train, val, test)
    return train, val, test


def fit_norm_stats(
    train_records: Sequence[DecisionRecord],
    *,
    forbidden_split_keys: set[str] | None = None,
    min_std: float = 1e-5,
) -> NormStats:
    """Fit z-score normalization statistics on TRAIN records only (masked missing values excluded)."""
    if not train_records:
        raise ValueError("Cannot fit NormStats on empty train_records")
    if forbidden_split_keys:
        leaked = {r.split_key for r in train_records} & forbidden_split_keys
        if leaked:
            raise ValueError(f"Non-train split keys passed into fit_norm_stats: {leaked}")

    x = np.stack([r.obs_features for r in train_records], axis=0).astype(np.float64)
    m = np.stack([r.obs_mask for r in train_records], axis=0).astype(np.float64)

    count = np.maximum(m.sum(axis=0), 0.0)
    mean = np.zeros(FEATURE_DIM, dtype=np.float64)
    std = np.ones(FEATURE_DIM, dtype=np.float64)

    valid_cols = (count > 0.0) & ZSCORE_MASK
    mean[valid_cols] = (x[:, valid_cols] * m[:, valid_cols]).sum(axis=0) / count[valid_cols]
    diff = (x[:, valid_cols] - mean[None, valid_cols]) * m[:, valid_cols]
    var = (diff * diff).sum(axis=0) / np.maximum(count[valid_cols], 1.0)
    col_std = np.sqrt(var)
    std[valid_cols] = np.where(col_std < min_std, 1.0, col_std)

    fit_ids = tuple(sorted({r.split_key for r in train_records}))
    return NormStats(
        mean=mean.astype(np.float32),
        std=std.astype(np.float32),
        zscore_mask=ZSCORE_MASK.copy(),
        fit_match_ids=fit_ids,
    )


@dataclass
class CandidateNormStats:
    """Train-only standardization parameters for candidate features (folded into W0[:, 707:] on export)."""

    mean: np.ndarray  # float32[CANDIDATE_FEATURE_DIM]
    std: np.ndarray   # float32[CANDIDATE_FEATURE_DIM]
    fit_match_ids: tuple[str, ...]

    def transform(self, cand_feats: np.ndarray, cand_mask: np.ndarray | None = None) -> np.ndarray:
        out = cand_feats.astype(np.float32, copy=True)
        if cand_mask is not None:
            out = np.where(cand_mask > 0.5, out, 0.0).astype(np.float32)
        if out.ndim == 1:
            return ((out - self.mean) / self.std).astype(np.float32)
        return ((out - self.mean[None, :]) / self.std[None, :]).astype(np.float32)

    def to_dict(self) -> dict[str, Any]:
        return {
            "mean": [float(v) for v in self.mean],
            "std": [float(v) for v in self.std],
            "fit_match_ids": list(self.fit_match_ids),
        }


def fit_candidate_norm_stats(
    train_records: Sequence[DecisionRecord],
    *,
    forbidden_split_keys: set[str] | None = None,
    min_std: float = 1e-3,
) -> CandidateNormStats:
    """Fit mean/std over legal TRAIN candidate features only (safe std >= min_std)."""
    if not train_records:
        raise ValueError("Cannot fit CandidateNormStats on empty train_records")
    if forbidden_split_keys:
        leaked = {r.split_key for r in train_records} & forbidden_split_keys
        if leaked:
            raise ValueError(f"Non-train split keys passed into fit_candidate_norm_stats: {leaked}")

    rows: list[np.ndarray] = []
    masks: list[np.ndarray] = []
    for r in train_records:
        legal_idx = np.flatnonzero(r.cand_legal)
        if legal_idx.size == 0:
            continue
        rows.append(r.cand_features[legal_idx])
        masks.append(r.cand_mask[legal_idx])

    if not rows:
        return CandidateNormStats(
            mean=np.zeros(CANDIDATE_FEATURE_DIM, dtype=np.float32),
            std=np.ones(CANDIDATE_FEATURE_DIM, dtype=np.float32),
            fit_match_ids=tuple(sorted({r.split_key for r in train_records})),
        )

    c_all = np.concatenate(rows, axis=0).astype(np.float64)
    m_all = np.concatenate(masks, axis=0).astype(np.float64)
    # Use masked entries as 0.0 to match C++ raw masked candidate input convention on export folding.
    c_zero = np.where(m_all > 0.5, c_all, 0.0)
    mean = c_zero.mean(axis=0)
    std = c_zero.std(axis=0)
    std = np.where(std < min_std, 1.0, std)

    return CandidateNormStats(
        mean=mean.astype(np.float32),
        std=std.astype(np.float32),
        fit_match_ids=tuple(sorted({r.split_key for r in train_records})),
    )


def compute_team_strength_weights(
    records: Sequence[DecisionRecord],
    n_bins: int = 4,
) -> np.ndarray:
    """Inverse-frequency stratified sample weights by team OVR bucket (prevents OVR-only shortcuts)."""
    if not records:
        return np.zeros(0, dtype=np.float32)
    ovrs = np.array([r.team_ovr for r in records], dtype=np.float32)
    lo, hi = float(ovrs.min()), float(ovrs.max())
    if hi - lo < 1e-6:
        return np.ones(len(records), dtype=np.float32)
    edges = np.linspace(lo, hi + 1e-4, n_bins + 1)
    bins = np.clip(np.digitize(ovrs, edges) - 1, 0, n_bins - 1)
    counts = np.bincount(bins, minlength=n_bins).astype(np.float64)
    active_bins = int((counts > 0).sum())
    weights = np.zeros(len(records), dtype=np.float64)
    for b in range(n_bins):
        if counts[b] > 0:
            weights[bins == b] = len(records) / (active_bins * counts[b])
    return weights.astype(np.float32)
