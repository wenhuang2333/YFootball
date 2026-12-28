"""Canonical ObservationSchemaV1 definition, FNV-1a 64 hash, leakage guard, and Y-mirroring.

This module is the single Python source of truth for observation feature ordering,
data types, normalization rules, action-family mappings, and forbidden leakage fields.
Run directly (`python3 schema.py`) to print the exact OBSERVATION_SCHEMA_V1_HASH that
S1 C++ `SimCore/PolicyInterface.h` must lock identically.
"""

from __future__ import annotations

from dataclasses import dataclass
from enum import IntEnum
from typing import Any, Mapping, Sequence
import copy
import json

import numpy as np


OBSERVATION_SCHEMA_V1_VERSION = 1
NUM_PLAYERS = 22
OWN_PLAYER_COUNT = 11
MAX_POLICY_CANDIDATES = 64

# Canonical FNV-1a 64-bit parameters
FNV1A_64_OFFSET = 0xCBF29CE484222325
FNV1A_64_PRIME = 0x100000001B3
FNV1A_64_MASK = 0xFFFFFFFFFFFFFFFF


# --- C++ SimCore enum mirrors (MatchTactics.h) ---

class EChoice(IntEnum):
    WAIT = 0
    CARRY = 1
    PROTECT = 2
    TAKE_ON = 3
    PASS = 4
    LAYOFF = 5
    THROUGH = 6
    SWITCH = 7
    LOFT = 8
    CROSS = 9
    CUTBACK = 10
    CLEAR = 11
    SHOOT = 12


class EDecisionContext(IntEnum):
    OPEN_PLAY = 0
    RESTART = 1
    HEADER = 2
    KEEPER = 3


class ESetPieceType(IntEnum):
    NONE = 0
    KICK_OFF = 1
    THROW_IN = 2
    CORNER_KICK = 3
    GOAL_KICK = 4
    FREE_KICK = 5


class ETeamPhase(IntEnum):
    BUILD_UP = 0
    ADVANCE = 1
    FINAL_THIRD = 2
    COUNTER = 3
    COUNTER_PRESS = 4
    RECOVER = 5
    BLOCK = 6
    CONTEST = 7


class EPlayStyle(IntEnum):
    POSSESSION = 0
    LONG_BALL = 1
    QUICK_COUNTER = 2
    WING_PLAY = 3
    BALANCED = 4


class EBallSituation(IntEnum):
    DEAD = 0
    CONTROLLED = 1
    KEEPER_HANDS = 2
    GROUND_PASS = 3
    LOOSE = 4
    BODY_DUEL = 5
    AERIAL = 6
    SHOT = 7
    REBOUND = 8


ACTION_FAMILIES: tuple[str, ...] = (
    "shot",
    "ground_pass",
    "through",
    "loft_cross",
    "carry",
    "clear",
    "keeper_dist",
)
ACTION_FAMILY_INDEX: dict[str, int] = {name: i for i, name in enumerate(ACTION_FAMILIES)}


def map_action_family(action: int, context: int = int(EDecisionContext.OPEN_PLAY)) -> str:
    """Map (EChoice, EDecisionContext) to one of the 7 canonical calibration families."""
    if int(context) == int(EDecisionContext.KEEPER) and int(action) != int(EChoice.CLEAR):
        return "keeper_dist"
    a = int(action)
    if a == int(EChoice.SHOOT):
        return "shot"
    if a in (int(EChoice.PASS), int(EChoice.LAYOFF), int(EChoice.CUTBACK)):
        return "ground_pass"
    if a == int(EChoice.THROUGH):
        return "through"
    if a in (int(EChoice.SWITCH), int(EChoice.LOFT), int(EChoice.CROSS)):
        return "loft_cross"
    if a in (int(EChoice.CARRY), int(EChoice.PROTECT), int(EChoice.TAKE_ON), int(EChoice.WAIT)):
        return "carry"
    if a == int(EChoice.CLEAR):
        return "clear"
    raise ValueError(f"Unknown EChoice value: {action}")


# --- Forbidden leakage / unimplemented-feature blacklist ---

LEAKAGE_BLACKLIST: frozenset[str] = frozenset({
    "rng_state",
    "future_rng",
    "opp_destination",
    "opp_outlet",
    "opp_opening",
    "opp_scanning",
    "pending_shot_target",
    "home_share_as_prob",
    "injury",
    "var",
    "fast_sim_score",
    "kickoff_chem_multiplier",
})

# Additional forbidden reward keys (pass/shot/stoppage/possession exploits)
FORBIDDEN_REWARD_TERMS: frozenset[str] = frozenset({
    "pass_count",
    "passes",
    "shot_count",
    "shots",
    "stoppage_ticks",
    "added_ticks",
    "extra_play_ticks",
    "possession_duration",
    "possession_ticks",
    "possession_sec",
    "skill_count",
    "trick_count",
    "backpass_count",
})


def assert_no_leakage(feature_names: Sequence[str]) -> None:
    """Raise ValueError if any forbidden leakage field appears in feature_names."""
    bad: list[str] = []
    for raw in feature_names:
        low = str(raw).strip().lower()
        if low in LEAKAGE_BLACKLIST:
            bad.append(raw)
            continue
        # Catch prefixed/suffixed variants (e.g. "obs.rng_state", "opp_destination_x").
        # Explicitly note `home_share_heuristic` is legal because it is labeled heuristic.
        for token in LEAKAGE_BLACKLIST:
            if token == "var":
                # Match exact segment "var" rather than unrelated substrings like "variant".
                parts = low.replace(".", "_").replace("-", "_").split("_")
                if "var" in parts:
                    bad.append(raw)
                    break
            elif token in low:
                bad.append(raw)
                break
        # Block opponent hidden assigned_task leakage structurally.
        if low.startswith("opp_") and "assigned_task" in low:
            bad.append(raw)
        elif low.startswith("p") and len(low) >= 4 and low[1:3].isdigit():
            try:
                pidx = int(low[1:3])
                if pidx >= OWN_PLAYER_COUNT and (
                    "assigned_task" in low
                    or "proficiency_mul" in low
                    or any(f"_{st}" in low for st in OWN_STATS_ORDER)
                ):
                    bad.append(raw)
            except ValueError:
                pass
    if bad:
        unique_bad = sorted(set(bad))
        raise ValueError(f"Leakage blacklist violation in feature_names: {unique_bad}")


def assert_no_forbidden_reward_terms(reward_terms: Mapping[str, Any] | Sequence[str]) -> None:
    """Raise ValueError if reward configuration includes exploitable proxy terms."""
    keys = list(reward_terms.keys()) if isinstance(reward_terms, Mapping) else list(reward_terms)
    bad: list[str] = []
    for raw in keys:
        low = str(raw).strip().lower()
        if low in FORBIDDEN_REWARD_TERMS:
            if isinstance(reward_terms, Mapping):
                val = reward_terms[raw]
                if isinstance(val, (int, float)) and float(val) == 0.0:
                    continue
            bad.append(raw)
    if bad:
        raise ValueError(f"Forbidden reward term(s) detected: {sorted(set(bad))}")


@dataclass(frozen=True)
class FeatureSpec:
    name: str
    dtype: str  # "float32" | "int32" | "bool"
    norm: str   # "zscore" | "none"
    group: str
    mirror_mode: str = "none"  # "none" | "negate" | "flip_bool"


OWN_STATS_ORDER: tuple[str, ...] = (
    "speed", "burst", "strength", "balance", "agility",
    "dribbling", "ball_control", "first_touch",
    "short_pass", "long_pass", "through_pass", "crossing",
    "finishing", "long_shot", "shot_power", "foot_power",
    "heading", "jumping", "vision", "positioning",
    "tackling", "interception", "marking", "def_awareness", "def_engagement",
    "gk_awareness", "gk_catching", "gk_reflexes", "gk_reach", "gk_saving",
)


def _build_observation_v1_specs() -> tuple[FeatureSpec, ...]:
    specs: list[FeatureSpec] = [
        # Match context (13)
        FeatureSpec("mirrored_y", "bool", "none", "match", "flip_bool"),
        FeatureSpec("half", "int32", "zscore", "match"),
        FeatureSpec("clock_ticks", "int32", "zscore", "match"),
        FeatureSpec("added_seconds", "int32", "zscore", "match"),
        FeatureSpec("match_minutes", "float32", "zscore", "match"),
        FeatureSpec("own_goals", "int32", "zscore", "match"),
        FeatureSpec("opp_goals", "int32", "zscore", "match"),
        FeatureSpec("own_sent_off", "int32", "none", "match"),
        FeatureSpec("opp_sent_off", "int32", "none", "match"),
        FeatureSpec("water", "float32", "none", "match"),
        FeatureSpec("loose_snow", "float32", "none", "match"),
        FeatureSpec("difficulty_tier", "int32", "zscore", "match"),
        FeatureSpec("is_official", "bool", "none", "match"),
        # Actor & decision context (9)
        FeatureSpec("actor_slot", "int32", "none", "actor"),
        FeatureSpec("actor_team", "int32", "none", "actor"),
        FeatureSpec("decision_context", "int32", "none", "actor"),
        FeatureSpec("restart_type", "int32", "none", "actor"),
        FeatureSpec("on_ball_sec", "float32", "zscore", "actor"),
        FeatureSpec("nearest_opp_dist", "float32", "zscore", "actor"),
        FeatureSpec("pressure", "float32", "none", "actor"),
        FeatureSpec("offside_line_x", "float32", "zscore", "actor"),
        FeatureSpec("pre_scanned_for_actor", "bool", "none", "actor"),
        # Own team tactics snapshot — NEVER opponent Plan (10)
        FeatureSpec("own_phase", "int32", "none", "own_tactics"),
        FeatureSpec("own_style", "int32", "none", "own_tactics"),
        FeatureSpec("own_mentality", "float32", "zscore", "own_tactics"),
        FeatureSpec("own_pressing", "float32", "zscore", "own_tactics"),
        FeatureSpec("own_tempo", "float32", "zscore", "own_tactics"),
        FeatureSpec("own_width", "float32", "zscore", "own_tactics"),
        FeatureSpec("own_risk", "float32", "zscore", "own_tactics"),
        FeatureSpec("own_direct", "float32", "zscore", "own_tactics"),
        FeatureSpec("own_wide", "float32", "zscore", "own_tactics"),
        FeatureSpec("own_recycles", "int32", "zscore", "own_tactics"),
        # Ball state — HomeShare explicitly heuristic, NOT calibrated probability (15)
        FeatureSpec("ball_pos_x", "float32", "zscore", "ball"),
        FeatureSpec("ball_pos_y", "float32", "zscore", "ball", "negate"),
        FeatureSpec("ball_pos_z", "float32", "zscore", "ball"),
        FeatureSpec("ball_vel_x", "float32", "zscore", "ball"),
        FeatureSpec("ball_vel_y", "float32", "zscore", "ball", "negate"),
        FeatureSpec("ball_vel_z", "float32", "zscore", "ball"),
        FeatureSpec("ball_spin_x", "float32", "zscore", "ball", "negate"),
        FeatureSpec("ball_spin_y", "float32", "zscore", "ball"),
        FeatureSpec("ball_spin_z", "float32", "zscore", "ball", "negate"),
        FeatureSpec("ball_situation", "int32", "none", "ball"),
        FeatureSpec("ball_holder_rel", "int32", "none", "ball"),
        FeatureSpec("ball_advantage", "int32", "none", "ball"),
        FeatureSpec("home_share_heuristic", "float32", "none", "ball"),
        FeatureSpec("ball_contested", "bool", "none", "ball"),
        FeatureSpec("ball_stable", "bool", "none", "ball"),
    ]

    # 22 players: 0..10 own (full 30 assembled stats + task), 11..21 opp (visible only)
    for i in range(NUM_PLAYERS):
        prefix = f"p{i:02d}"
        grp = "own_player" if i < OWN_PLAYER_COUNT else "opp_player"
        specs.extend([
            FeatureSpec(f"{prefix}_slot", "int32", "none", grp),
            FeatureSpec(f"{prefix}_is_gk", "bool", "none", grp),
            FeatureSpec(f"{prefix}_sent_off", "bool", "none", grp),
            FeatureSpec(f"{prefix}_left_foot", "bool", "none", grp, "flip_bool"),
            FeatureSpec(f"{prefix}_role_code", "int32", "none", grp),
            FeatureSpec(f"{prefix}_role_detail", "int32", "none", grp),
            FeatureSpec(f"{prefix}_pos_x", "float32", "zscore", grp),
            FeatureSpec(f"{prefix}_pos_y", "float32", "zscore", grp, "negate"),
            FeatureSpec(f"{prefix}_vel_x", "float32", "zscore", grp),
            FeatureSpec(f"{prefix}_vel_y", "float32", "zscore", grp, "negate"),
            FeatureSpec(f"{prefix}_facing_x", "float32", "none", grp),
            FeatureSpec(f"{prefix}_facing_y", "float32", "none", grp, "negate"),
            FeatureSpec(f"{prefix}_stamina", "float32", "zscore", grp),
        ])
        if i < OWN_PLAYER_COUNT:
            specs.append(FeatureSpec(f"{prefix}_proficiency_mul", "float32", "none", grp))
            for stat_name in OWN_STATS_ORDER:
                specs.append(FeatureSpec(f"{prefix}_{stat_name}", "float32", "zscore", grp))
            specs.append(FeatureSpec(f"{prefix}_assigned_task", "int32", "none", grp))
        specs.append(FeatureSpec(f"{prefix}_coarse_ability_bucket", "float32", "none", grp))

    return tuple(specs)


def fnv1a_64(data: bytes) -> int:
    """Compute standard FNV-1a 64-bit hash (matches C++ PolicyModelLoader::ComputeFNV1a64)."""
    h = FNV1A_64_OFFSET
    for b in data:
        h ^= b
        h = (h * FNV1A_64_PRIME) & FNV1A_64_MASK
    return h


def canonical_schema_text(specs: Sequence[FeatureSpec]) -> str:
    """Canonical ASCII schema descriptor string hashed to produce OBSERVATION_SCHEMA_V1_HASH."""
    lines = [f"YF_OBS_V{OBSERVATION_SCHEMA_V1_VERSION}"]
    for s in specs:
        lines.append(f"{s.name}:{s.dtype}:{s.norm}")
    return "\n".join(lines)


OBSERVATION_V1_SPECS: tuple[FeatureSpec, ...] = _build_observation_v1_specs()
FEATURE_NAMES: tuple[str, ...] = tuple(s.name for s in OBSERVATION_V1_SPECS)
FEATURE_DIM: int = len(FEATURE_NAMES)
FIELD_INDEX: dict[str, int] = {name: i for i, name in enumerate(FEATURE_NAMES)}
ZSCORE_MASK: np.ndarray = np.array([s.norm == "zscore" for s in OBSERVATION_V1_SPECS], dtype=bool)
NEGATE_INDICES: np.ndarray = np.array(
    [i for i, s in enumerate(OBSERVATION_V1_SPECS) if s.mirror_mode == "negate"], dtype=np.int64
)
FLIP_BOOL_INDICES: np.ndarray = np.array(
    [i for i, s in enumerate(OBSERVATION_V1_SPECS) if s.mirror_mode == "flip_bool"], dtype=np.int64
)

# Enforce blacklist on the canonical schema itself at import time.
assert_no_leakage(FEATURE_NAMES)

OBSERVATION_SCHEMA_V1_CANONICAL: str = canonical_schema_text(OBSERVATION_V1_SPECS)
OBSERVATION_SCHEMA_V1_HASH: int = fnv1a_64(OBSERVATION_SCHEMA_V1_CANONICAL.encode("utf-8"))
OBSERVATION_SCHEMA_V1_HASH_HEX: str = f"0x{OBSERVATION_SCHEMA_V1_HASH:016X}"


# Candidate feature vector (appended to observation features inside candidate-scoring heads).
CANDIDATE_FEATURE_SPECS: tuple[FeatureSpec, ...] = (
    FeatureSpec("cand_action", "int32", "none", "candidate"),
    FeatureSpec("cand_action_family", "int32", "none", "candidate"),
    FeatureSpec("cand_receiver_rel", "int32", "none", "candidate"),
    FeatureSpec("cand_target_x", "float32", "zscore", "candidate"),
    FeatureSpec("cand_target_y", "float32", "zscore", "candidate", "negate"),
    FeatureSpec("cand_target_z", "float32", "zscore", "candidate"),
    FeatureSpec("cand_power", "float32", "none", "candidate"),
    FeatureSpec("cand_safety", "float32", "none", "candidate"),
    FeatureSpec("cand_legacy_score", "float32", "zscore", "candidate"),
    FeatureSpec("cand_travel_sec", "float32", "zscore", "candidate"),
    FeatureSpec("cand_lane_open", "float32", "none", "candidate"),
    FeatureSpec("cand_receiver_gap", "float32", "zscore", "candidate"),
    FeatureSpec("cand_defender_margin", "float32", "zscore", "candidate"),
    FeatureSpec("cand_continuation_delta", "float32", "zscore", "candidate"),
    FeatureSpec("cand_has_continuation", "bool", "none", "candidate"),
    FeatureSpec("cand_skill", "int32", "none", "candidate"),
    FeatureSpec("cand_variant", "int32", "none", "candidate"),
    FeatureSpec("cand_chip", "bool", "none", "candidate"),
    FeatureSpec("cand_is_emergency_fallback", "bool", "none", "candidate"),
    FeatureSpec("cand_post_processed", "bool", "none", "candidate"),
)
CANDIDATE_FEATURE_NAMES: tuple[str, ...] = tuple(s.name for s in CANDIDATE_FEATURE_SPECS)
CANDIDATE_FEATURE_DIM: int = len(CANDIDATE_FEATURE_NAMES)
assert_no_leakage(CANDIDATE_FEATURE_NAMES)


def _negate_zero_safe(v: float) -> float:
    return 0.0 if v == 0.0 else -v


def mirror_observation_y(obs: Mapping[str, Any] | np.ndarray) -> dict[str, Any] | np.ndarray:
    """Mirror an ObservationV1 dict or flat feature array across Y=0.

    Matches C++ `YSim::MirrorObservationY`:
      - mirrored_y = not mirrored_y
      - ball_pos.y = -y, ball_vel.y = -vy, ball_spin.x = -sx, ball_spin.z = -sz
      - for each player: pos_y = -pos_y, vel_y = -vel_y, facing_y = -facing_y,
                         left_foot = not left_foot
    """
    if isinstance(obs, np.ndarray):
        out = obs.copy()
        if out.ndim == 1:
            if out.shape[0] != FEATURE_DIM:
                raise ValueError(f"Expected vector dim {FEATURE_DIM}, got {out.shape[0]}")
            out[NEGATE_INDICES] = -out[NEGATE_INDICES]
            out[NEGATE_INDICES] = np.where(out[NEGATE_INDICES] == 0.0, 0.0, out[NEGATE_INDICES])
            out[FLIP_BOOL_INDICES] = 1.0 - out[FLIP_BOOL_INDICES]
            return out
        if out.ndim == 2:
            if out.shape[1] != FEATURE_DIM:
                raise ValueError(f"Expected feature dim {FEATURE_DIM}, got {out.shape[1]}")
            out[:, NEGATE_INDICES] = -out[:, NEGATE_INDICES]
            out[:, NEGATE_INDICES] = np.where(
                out[:, NEGATE_INDICES] == 0.0, 0.0, out[:, NEGATE_INDICES]
            )
            out[:, FLIP_BOOL_INDICES] = 1.0 - out[:, FLIP_BOOL_INDICES]
            return out
        raise ValueError(f"Unsupported array ndim={out.ndim}")

    # Structured dict path
    out_d: dict[str, Any] = copy.deepcopy(dict(obs))
    out_d["mirrored_y"] = not bool(out_d.get("mirrored_y", False))

    if "ball_pos_y" in out_d:
        out_d["ball_pos_y"] = _negate_zero_safe(float(out_d["ball_pos_y"]))
    if "ball_vel_y" in out_d:
        out_d["ball_vel_y"] = _negate_zero_safe(float(out_d["ball_vel_y"]))
    if "ball_spin_x" in out_d:
        out_d["ball_spin_x"] = _negate_zero_safe(float(out_d["ball_spin_x"]))
    if "ball_spin_z" in out_d:
        out_d["ball_spin_z"] = _negate_zero_safe(float(out_d["ball_spin_z"]))

    for vec_key, idxs in (
        ("ball_pos", (1,)),
        ("ball_vel", (1,)),
        ("ball_spin", (0, 2)),
    ):
        vec = out_d.get(vec_key)
        if isinstance(vec, list) and len(vec) >= 3:
            for idx in idxs:
                vec[idx] = _negate_zero_safe(float(vec[idx]))
        elif isinstance(vec, dict):
            axes = ("x", "y", "z")
            for idx in idxs:
                ax = axes[idx]
                if ax in vec:
                    vec[ax] = _negate_zero_safe(float(vec[ax]))

    players = out_d.get("players")
    if isinstance(players, list):
        for p in players:
            if not isinstance(p, dict):
                continue
            for k in ("pos_y", "vel_y", "facing_y"):
                if k in p:
                    p[k] = _negate_zero_safe(float(p[k]))
            if "left_foot" in p:
                p["left_foot"] = not bool(p["left_foot"])

    # Flat dict keys (e.g., p00_pos_y, p00_left_foot)
    for spec in OBSERVATION_V1_SPECS:
        if spec.name in out_d:
            if spec.mirror_mode == "negate":
                out_d[spec.name] = _negate_zero_safe(float(out_d[spec.name]))
            elif spec.mirror_mode == "flip_bool" and spec.name != "mirrored_y":
                out_d[spec.name] = not bool(out_d[spec.name])

    return out_d


def mirror_candidate_y(cand: Mapping[str, Any]) -> dict[str, Any]:
    """Mirror a candidate target coordinate across Y=0 to stay aligned with mirrored obs."""
    out = copy.deepcopy(dict(cand))
    if "target_y" in out:
        out["target_y"] = _negate_zero_safe(float(out["target_y"]))
    tgt = out.get("target")
    if isinstance(tgt, list) and len(tgt) >= 2:
        tgt[1] = _negate_zero_safe(float(tgt[1]))
    elif isinstance(tgt, dict) and "y" in tgt:
        tgt["y"] = _negate_zero_safe(float(tgt["y"]))
    return out


def _as_float(value: Any) -> float | None:
    if value is None:
        return None
    if isinstance(value, bool):
        return 1.0 if value else 0.0
    try:
        v = float(value)
    except (TypeError, ValueError):
        return None
    if not np.isfinite(v):
        return None
    return v


def _extract_vec3(obs: Mapping[str, Any], key: str, idx: int, flat_key: str) -> Any:
    if flat_key in obs:
        return obs[flat_key]
    vec = obs.get(key)
    if isinstance(vec, (list, tuple)) and len(vec) > idx:
        return vec[idx]
    if isinstance(vec, Mapping):
        ax = ("x", "y", "z")[idx]
        if ax in vec:
            return vec[ax]
        ax_up = ax.upper()
        if ax_up in vec:
            return vec[ax_up]
    return None


def encode_observation_v1(obs: Mapping[str, Any]) -> tuple[np.ndarray, np.ndarray]:
    """Encode a structured or flat ObservationV1 dict to (float32[D], valid_mask[D]).

    Missing or non-finite values are encoded as 0.0 with valid_mask == 0.0.
    Leakage fields (e.g. rng_state, opp_destination) are never read into the vector.
    """
    vec = np.zeros(FEATURE_DIM, dtype=np.float32)
    mask = np.zeros(FEATURE_DIM, dtype=np.float32)

    def set_val(name: str, raw: Any) -> None:
        val = _as_float(raw)
        if val is not None:
            idx = FIELD_INDEX[name]
            vec[idx] = np.float32(val)
            mask[idx] = 1.0

    # Match context
    for name in (
        "mirrored_y", "half", "clock_ticks", "added_seconds", "match_minutes",
        "own_goals", "opp_goals", "own_sent_off", "opp_sent_off",
        "water", "loose_snow", "difficulty_tier", "is_official",
        "actor_slot", "actor_team", "decision_context", "restart_type",
        "on_ball_sec", "nearest_opp_dist", "pressure", "offside_line_x",
        "pre_scanned_for_actor",
        "own_phase", "own_style", "own_mentality", "own_pressing", "own_tempo",
        "own_width", "own_risk", "own_direct", "own_wide", "own_recycles",
        "ball_situation", "ball_holder_rel", "ball_advantage",
        "home_share_heuristic", "ball_contested", "ball_stable",
    ):
        if name in obs:
            set_val(name, obs[name])

    # Common aliases from decision_trace v1 rows
    if "context" in obs and "decision_context" not in obs:
        set_val("decision_context", obs["context"])
    if "actor" in obs and "actor_slot" not in obs:
        set_val("actor_slot", obs["actor"])

    # Ball vec3 fields
    for base, flat_prefix in (
        ("ball_pos", "ball_pos"),
        ("ball_vel", "ball_vel"),
        ("ball_spin", "ball_spin"),
    ):
        for axis_i, axis_c in enumerate(("x", "y", "z")):
            flat_name = f"{flat_prefix}_{axis_c}"
            val = _extract_vec3(obs, base, axis_i, flat_name)
            if val is None and base == "ball_pos":
                val = _extract_vec3(obs, "ball", axis_i, flat_name)
            if val is not None:
                set_val(flat_name, val)

    # Players (structured list or flat keys)
    players = obs.get("players")
    for i in range(NUM_PLAYERS):
        prefix = f"p{i:02d}"
        pdict: Mapping[str, Any] | None = None
        if isinstance(players, list) and i < len(players) and isinstance(players[i], Mapping):
            pdict = players[i]

        base_fields = (
            "slot", "is_gk", "sent_off", "left_foot", "role_code", "role_detail",
            "pos_x", "pos_y", "vel_x", "vel_y", "facing_x", "facing_y", "stamina",
        )
        for fn in base_fields:
            flat_name = f"{prefix}_{fn}"
            if flat_name in obs:
                set_val(flat_name, obs[flat_name])
            elif pdict is not None and fn in pdict:
                set_val(flat_name, pdict[fn])

        if i < OWN_PLAYER_COUNT:
            for fn in ("proficiency_mul",) + OWN_STATS_ORDER + ("assigned_task",):
                flat_name = f"{prefix}_{fn}"
                if flat_name in obs:
                    set_val(flat_name, obs[flat_name])
                elif pdict is not None and fn in pdict:
                    set_val(flat_name, pdict[fn])

        bucket_flat = f"{prefix}_coarse_ability_bucket"
        if bucket_flat in obs:
            set_val(bucket_flat, obs[bucket_flat])
        elif pdict is not None and "coarse_ability_bucket" in pdict:
            set_val(bucket_flat, pdict["coarse_ability_bucket"])

    return vec, mask


def encode_candidate_features(
    cand: Mapping[str, Any],
    context: int = int(EDecisionContext.OPEN_PLAY),
) -> tuple[np.ndarray, np.ndarray]:
    """Encode a single candidate dict to (float32[CANDIDATE_FEATURE_DIM], valid_mask)."""
    vec = np.zeros(CANDIDATE_FEATURE_DIM, dtype=np.float32)
    mask = np.zeros(CANDIDATE_FEATURE_DIM, dtype=np.float32)
    idx_map = {s.name: i for i, s in enumerate(CANDIDATE_FEATURE_SPECS)}

    def set_val(name: str, raw: Any) -> None:
        val = _as_float(raw)
        if val is not None:
            i = idx_map[name]
            vec[i] = np.float32(val)
            mask[i] = 1.0

    action = cand.get("action", EChoice.WAIT)
    set_val("cand_action", action)
    set_val("cand_action_family", ACTION_FAMILY_INDEX[map_action_family(int(action), context)])
    set_val("cand_receiver_rel", cand.get("receiver", -1))

    tgt_x = _extract_vec3(cand, "target", 0, "target_x")
    tgt_y = _extract_vec3(cand, "target", 1, "target_y")
    tgt_z = _extract_vec3(cand, "target", 2, "target_z")
    set_val("cand_target_x", tgt_x)
    set_val("cand_target_y", tgt_y)
    set_val("cand_target_z", tgt_z)

    for src, dst in (
        ("power", "cand_power"),
        ("safety", "cand_safety"),
        ("legacy_score", "cand_legacy_score"),
        ("score", "cand_legacy_score"),
        ("travel_sec", "cand_travel_sec"),
        ("lane_open", "cand_lane_open"),
        ("receiver_gap", "cand_receiver_gap"),
        ("defender_margin", "cand_defender_margin"),
        ("continuation_delta", "cand_continuation_delta"),
        ("has_continuation", "cand_has_continuation"),
        ("skill", "cand_skill"),
        ("variant", "cand_variant"),
        ("chip", "cand_chip"),
        ("is_emergency_fallback", "cand_is_emergency_fallback"),
        ("is_fallback", "cand_is_emergency_fallback"),
        ("post_processed", "cand_post_processed"),
    ):
        if dst == "cand_legacy_score" and src == "score" and "legacy_score" in cand:
            continue
        if dst == "cand_is_emergency_fallback" and src == "is_fallback" and "is_emergency_fallback" in cand:
            continue
        if src in cand:
            set_val(dst, cand[src])

    return vec, mask


def schema_metadata_dict() -> dict[str, Any]:
    """Return JSON-serializable schema summary."""
    return {
        "schema_version": OBSERVATION_SCHEMA_V1_VERSION,
        "observation_schema_hash": OBSERVATION_SCHEMA_V1_HASH,
        "observation_schema_hash_hex": OBSERVATION_SCHEMA_V1_HASH_HEX,
        "feature_dim": FEATURE_DIM,
        "feature_names": list(FEATURE_NAMES),
        "feature_dtypes": [s.dtype for s in OBSERVATION_V1_SPECS],
        "feature_norms": [s.norm for s in OBSERVATION_V1_SPECS],
        "candidate_feature_dim": CANDIDATE_FEATURE_DIM,
        "candidate_feature_names": list(CANDIDATE_FEATURE_NAMES),
        "action_families": list(ACTION_FAMILIES),
        "leakage_blacklist": sorted(LEAKAGE_BLACKLIST),
        "forbidden_reward_terms": sorted(FORBIDDEN_REWARD_TERMS),
    }


def main() -> None:
    meta = {
        "schema_version": OBSERVATION_SCHEMA_V1_VERSION,
        "observation_schema_hash_hex": OBSERVATION_SCHEMA_V1_HASH_HEX,
        "observation_schema_hash_u64": OBSERVATION_SCHEMA_V1_HASH,
        "feature_dim": FEATURE_DIM,
        "candidate_feature_dim": CANDIDATE_FEATURE_DIM,
        "action_families": list(ACTION_FAMILIES),
    }
    print(json.dumps(meta, indent=2))


if __name__ == "__main__":
    main()
