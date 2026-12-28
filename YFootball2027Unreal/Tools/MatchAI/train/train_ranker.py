"""Offline candidate ranker with BC KL regularization, bounded coach bias, and Q_mix calibration."""

from __future__ import annotations

from dataclasses import dataclass
from typing import Sequence
import math

import numpy as np
import torch
import torch.nn as nn
import torch.nn.functional as F

try:
    from .dataset import CandidateNormStats, DecisionRecord, NormStats, fit_candidate_norm_stats, fit_norm_stats
    from .schema import CANDIDATE_FEATURE_DIM, FEATURE_DIM
    from .train_bc import CandidateMLPHead
except ImportError:  # pragma: no cover
    from dataset import CandidateNormStats, DecisionRecord, NormStats, fit_candidate_norm_stats, fit_norm_stats  # type: ignore
    from schema import CANDIDATE_FEATURE_DIM, FEATURE_DIM  # type: ignore
    from train_bc import CandidateMLPHead  # type: ignore


COACH_BIAS_LIMIT = 0.02


def compose_q1(
    p_execute: float,
    v_success: float,
    v_failure: float,
    v_curr: float,
    fatigue_cost: float = 0.0,
    foul_risk: float = 0.0,
    offside_risk: float = 0.0,
    coach_bias: float = 0.0,
    *,
    w_fatigue: float = 0.01,
    w_foul: float = 0.04,
    w_offside: float = 0.04,
) -> float:
    """Compose Q(s, a) matching PolicyRanker.h with strict coach_bias in [-0.02, 0.02]."""
    if not (-COACH_BIAS_LIMIT <= coach_bias <= COACH_BIAS_LIMIT):
        raise ValueError(f"coach_bias={coach_bias} violates [-{COACH_BIAS_LIMIT}, {COACH_BIAS_LIMIT}]")
    if not (0.0 <= p_execute <= 1.0):
        raise ValueError(f"p_execute={p_execute} out of [0, 1]")
    for name, val in (
        ("v_success", v_success),
        ("v_failure", v_failure),
        ("v_curr", v_curr),
        ("fatigue_cost", fatigue_cost),
        ("foul_risk", foul_risk),
        ("offside_risk", offside_risk),
    ):
        if not math.isfinite(val):
            raise ValueError(f"Non-finite {name}: {val}")
    expected_next = p_execute * v_success + (1.0 - p_execute) * v_failure
    return float(
        expected_next
        - v_curr
        - w_fatigue * fatigue_cost
        - w_foul * foul_risk
        - w_offside * offside_risk
        + coach_bias
    )


def fit_legacy_score_znorm(train_records: Sequence[DecisionRecord]) -> tuple[float, float]:
    """Fit mean/std of legacy_score on TRAIN legal candidates only for Q_mix scaling."""
    vals: list[float] = []
    for r in train_records:
        for i in range(r.cand_legacy_scores.shape[0]):
            if bool(r.cand_legal[i]) and math.isfinite(float(r.cand_legacy_scores[i])):
                vals.append(float(r.cand_legacy_scores[i]))
    if not vals:
        return 0.0, 1.0
    arr = np.asarray(vals, dtype=np.float64)
    mean = float(arr.mean())
    std = float(arr.std())
    if std < 1e-5:
        std = 1.0
    return mean, std


def compute_q_mix(
    legacy_score: float,
    q_learned: float,
    legacy_mean: float,
    legacy_std: float,
    c_mix: float,
) -> float:
    """Blend z-normalized legacy score with learned Q using bounded confidence c_mix in [0, 1]."""
    c = max(0.0, min(1.0, float(c_mix)))
    z_legacy = (float(legacy_score) - float(legacy_mean)) / max(float(legacy_std), 1e-5)
    return float((1.0 - c) * z_legacy + c * float(q_learned))


def kl_divergence_masked(
    policy_logits: torch.Tensor,
    ref_logits: torch.Tensor,
    legal_mask: torch.Tensor,
) -> torch.Tensor:
    """Compute KL(pi || pi_ref) over legal candidates only."""
    m = legal_mask.bool()
    p_log = F.log_softmax(policy_logits.masked_fill(~m, -1e9), dim=-1)
    q_log = F.log_softmax(ref_logits.masked_fill(~m, -1e9), dim=-1)
    p = torch.exp(p_log)
    # Zero out illegal entries explicitly to avoid 0 * inf.
    diff = torch.where(m, p * (p_log - q_log), torch.zeros_like(p))
    return diff.sum(dim=-1).mean()


@dataclass
class RankerArtifacts:
    ranker_head: CandidateMLPHead
    norm: NormStats
    cand_norm: CandidateNormStats
    legacy_score_mean: float
    legacy_score_std: float
    kl_beta: float
    metrics: dict[str, float]


def train_ranker(
    train_records: Sequence[DecisionRecord],
    val_records: Sequence[DecisionRecord],
    q_targets_train: Sequence[np.ndarray],
    *,
    bc_ref_head: CandidateMLPHead | None = None,
    norm: NormStats | None = None,
    cand_norm: CandidateNormStats | None = None,
    kl_beta: float = 0.25,
    hidden_dims: Sequence[int] = (32,),
    epochs: int = 12,
    lr: float = 2e-3,
    weight_decay: float = 1e-3,
    seed: int = 2027,
) -> RankerArtifacts:
    """Train offline candidate ranker with KL regularization against BC/legacy distribution."""
    if len(train_records) != len(q_targets_train):
        raise ValueError("train_records and q_targets_train must have equal length")

    torch.manual_seed(seed)
    np.random.seed(seed)
    gen = torch.Generator(device="cpu").manual_seed(seed)

    val_keys = {r.split_key for r in val_records}
    if norm is None:
        norm = fit_norm_stats(train_records, forbidden_split_keys=val_keys)
    if cand_norm is None:
        cand_norm = fit_candidate_norm_stats(train_records, forbidden_split_keys=val_keys)
    leg_mean, leg_std = fit_legacy_score_znorm(train_records)

    in_dim = FEATURE_DIM + CANDIDATE_FEATURE_DIM
    ranker = CandidateMLPHead(in_dim, hidden_dims=hidden_dims, activation="relu")
    if bc_ref_head is not None:
        ranker.load_state_dict(bc_ref_head.state_dict())
        bc_ref_head.eval()

    max_k = max(r.cand_features.shape[0] for r in train_records)
    x = np.zeros((len(train_records), max_k, in_dim), dtype=np.float32)
    legal = np.zeros((len(train_records), max_k), dtype=bool)
    q_tgt = np.zeros((len(train_records), max_k), dtype=np.float32)
    ref_sc = np.full((len(train_records), max_k), -1e9, dtype=np.float32)

    for i, (r, qt) in enumerate(zip(train_records, q_targets_train)):
        obs_n = norm.transform(r.obs_features, r.obs_mask)
        k = r.cand_features.shape[0]
        if qt.shape[0] != k:
            raise ValueError(f"q_targets_train[{i}] len {qt.shape[0]} != candidates {k}")
        x[i, :k, :FEATURE_DIM] = obs_n[None, :]
        x[i, :k, FEATURE_DIM:] = cand_norm.transform(r.cand_features, r.cand_mask)
        legal[i, :k] = r.cand_legal
        q_tgt[i, :k] = qt.astype(np.float32)
        z_leg = (r.cand_legacy_scores - leg_mean) / leg_std
        ref_sc[i, :k] = np.where(r.cand_legal, z_leg, -1e9)

    tx = torch.from_numpy(x)
    tm = torch.from_numpy(legal)
    tq = torch.from_numpy(q_tgt)
    tref = torch.from_numpy(ref_sc)
    if bc_ref_head is not None:
        with torch.no_grad():
            tref = bc_ref_head(tx)

    opt = torch.optim.AdamW(ranker.parameters(), lr=lr, weight_decay=weight_decay)
    last_loss = 0.0
    last_kl = 0.0
    for _ in range(epochs):
        ranker.train()
        perm = torch.randperm(tx.shape[0], generator=gen)
        acc_l = 0.0
        acc_kl = 0.0
        batches = 0
        for s in range(0, tx.shape[0], 64):
            idx = perm[s:s + 64]
            xb, mb, qb, rb = tx[idx], tm[idx], tq[idx], tref[idx]
            opt.zero_grad()
            logits = ranker(xb)
            # Expected Q maximization + KL anchor to BC/legacy policy.
            probs = F.softmax(logits.masked_fill(~mb, -1e9), dim=-1)
            q_safe = torch.where(mb, qb, torch.zeros_like(qb))
            expected_q = (probs * q_safe).sum(dim=-1).mean()
            kl = kl_divergence_masked(logits, rb, mb)
            loss = -expected_q + kl_beta * kl
            loss.backward()
            torch.nn.utils.clip_grad_norm_(ranker.parameters(), max_norm=5.0)
            opt.step()
            acc_l += float(loss.item())
            acc_kl += float(kl.item())
            batches += 1
        last_loss = acc_l / max(batches, 1)
        last_kl = acc_kl / max(batches, 1)

    return RankerArtifacts(
        ranker_head=ranker,
        norm=norm,
        cand_norm=cand_norm,
        legacy_score_mean=leg_mean,
        legacy_score_std=leg_std,
        kl_beta=float(kl_beta),
        metrics={
            "train_loss": float(last_loss),
            "train_kl": float(last_kl),
            "legacy_score_mean": float(leg_mean),
            "legacy_score_std": float(leg_std),
            "kl_beta": float(kl_beta),
        },
    )
