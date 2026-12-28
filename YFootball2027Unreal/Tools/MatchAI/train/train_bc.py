"""Legal-masked Behavioral Cloning trainer with separate outfield and keeper MLP heads.

Conforms strictly to PolicyModelLoader.h topology limits (linear or <=2 hidden-layer MLP
with activation in {none, relu, tanh, sigmoid}) and deterministic CPU seeding.
"""

from __future__ import annotations

from dataclasses import dataclass
from typing import Literal, Sequence
import argparse
import json
from pathlib import Path

import numpy as np
import torch
import torch.nn as nn
import torch.nn.functional as F

try:
    from .dataset import (
        CandidateNormStats,
        DecisionRecord,
        NormStats,
        augment_with_mirrors,
        compute_team_strength_weights,
        fit_candidate_norm_stats,
        fit_norm_stats,
        load_jsonl_traces,
        split_by_match,
    )
    from .schema import (
        CANDIDATE_FEATURE_DIM,
        EDecisionContext,
        FEATURE_DIM,
        OBSERVATION_SCHEMA_V1_HASH_HEX,
    )
except ImportError:  # pragma: no cover
    from dataset import (  # type: ignore
        CandidateNormStats,
        DecisionRecord,
        NormStats,
        augment_with_mirrors,
        compute_team_strength_weights,
        fit_candidate_norm_stats,
        fit_norm_stats,
        load_jsonl_traces,
        split_by_match,
    )
    from schema import (  # type: ignore
        CANDIDATE_FEATURE_DIM,
        EDecisionContext,
        FEATURE_DIM,
        OBSERVATION_SCHEMA_V1_HASH_HEX,
    )


ActivationName = Literal["none", "relu", "tanh", "sigmoid"]


def _make_activation(name: ActivationName) -> nn.Module:
    if name == "relu":
        return nn.ReLU()
    if name == "tanh":
        return nn.Tanh()
    if name == "sigmoid":
        return nn.Sigmoid()
    if name == "none":
        return nn.Identity()
    raise ValueError(f"Unsupported activation: {name}")


class CandidateMLPHead(nn.Module):
    """Per-candidate scalar scorer: linear or <=2 hidden-layer MLP matching PolicyModelLoader.h."""

    def __init__(
        self,
        input_dim: int,
        hidden_dims: Sequence[int] = (32,),
        activation: ActivationName = "relu",
    ) -> None:
        super().__init__()
        if len(hidden_dims) > 1:
            raise ValueError(
                f"PolicyModelLoader.h supports <=2 linear layers (<=1 hidden layer), got hidden_dims={list(hidden_dims)}"
            )
        if activation not in ("none", "relu", "tanh", "sigmoid"):
            raise ValueError(f"Unsupported activation: {activation}")
        self.input_dim = int(input_dim)
        self.output_dim = 1
        self.hidden_dims = tuple(int(h) for h in hidden_dims)
        self.activation_name: ActivationName = activation

        layers: list[nn.Module] = []
        in_d = self.input_dim
        for h_d in self.hidden_dims:
            layers.append(nn.Linear(in_d, h_d))
            layers.append(_make_activation(activation))
            in_d = h_d
        layers.append(nn.Linear(in_d, 1))
        self.net = nn.Sequential(*layers)

    def forward(self, x: torch.Tensor) -> torch.Tensor:
        return self.net(x).squeeze(-1)

    def linear_layers(self) -> list[nn.Linear]:
        return [m for m in self.net if isinstance(m, nn.Linear)]

    def export_tensors(self, prefix: str) -> dict[str, np.ndarray]:
        out: dict[str, np.ndarray] = {}
        for i, layer in enumerate(self.linear_layers()):
            out[f"{prefix}.fc{i}.weight"] = layer.weight.detach().cpu().numpy().astype(np.float32)
            out[f"{prefix}.fc{i}.bias"] = layer.bias.detach().cpu().numpy().astype(np.float32)
        return out

    def export_spec(self, name: str, prefix: str) -> dict[str, object]:
        linears = self.linear_layers()
        if len(linears) > 2:
            raise ValueError(f"PolicyModelLoader.h supports at most 2 layers per head, got {len(linears)}")
        tensor_names: list[dict[str, object]] = []
        for i, layer in enumerate(linears):
            tensor_names.append({
                "weight": f"{prefix}.fc{i}.weight",
                "bias": f"{prefix}.fc{i}.bias",
                "input_dim": int(layer.in_features),
                "output_dim": int(layer.out_features),
                "activation": self.activation_name if i < len(linears) - 1 else "none",
            })
        return {
            "name": name,
            "input_dim": self.input_dim,
            "output_dim": self.output_dim,
            "layers": tensor_names,
        }


def masked_cross_entropy_loss(
    logits: torch.Tensor,
    legal_mask: torch.Tensor,
    target_idx: torch.Tensor,
    sample_weights: torch.Tensor | None = None,
) -> torch.Tensor:
    """Legal-masked cross-entropy over variable-length candidate lists [B, K].

    Illegal slots receive `-1e9` logit masking so they get zero softmax probability
    and zero gradient contribution.
    """
    if logits.ndim != 2 or legal_mask.shape != logits.shape:
        raise ValueError("logits and legal_mask must share shape [B, K]")
    if not torch.all(legal_mask.any(dim=1)):
        raise ValueError("Every decision row must have at least one legal candidate")

    masked_logits = logits.masked_fill(~legal_mask.bool(), -1e9)
    log_probs = F.log_softmax(masked_logits, dim=-1)
    nll = -log_probs.gather(1, target_idx.long().unsqueeze(1)).squeeze(1)
    if sample_weights is not None:
        w = sample_weights.float()
        return (nll * w).sum() / torch.clamp(w.sum(), min=1e-8)
    return nll.mean()


def _collate_bc_batch(
    records: Sequence[DecisionRecord],
    norm: NormStats,
    cand_norm: CandidateNormStats | None = None,
) -> tuple[torch.Tensor, torch.Tensor, torch.Tensor, torch.Tensor]:
    max_k = max(r.cand_features.shape[0] for r in records)
    in_dim = FEATURE_DIM + CANDIDATE_FEATURE_DIM
    x = np.zeros((len(records), max_k, in_dim), dtype=np.float32)
    legal = np.zeros((len(records), max_k), dtype=bool)
    targets = np.zeros(len(records), dtype=np.int64)
    weights = compute_team_strength_weights(records)

    for i, r in enumerate(records):
        obs_n = norm.transform(r.obs_features, r.obs_mask)
        k = r.cand_features.shape[0]
        obs_rep = np.broadcast_to(obs_n[None, :], (k, FEATURE_DIM))
        if cand_norm is not None:
            c_in = cand_norm.transform(r.cand_features, r.cand_mask)
        else:
            c_in = np.where(r.cand_mask > 0.5, r.cand_features, 0.0)
        x[i, :k, :FEATURE_DIM] = obs_rep
        x[i, :k, FEATURE_DIM:] = c_in
        legal[i, :k] = r.cand_legal
        targets[i] = r.selected_idx

    return (
        torch.from_numpy(x),
        torch.from_numpy(legal),
        torch.from_numpy(targets),
        torch.from_numpy(weights),
    )


def _train_single_head(
    head: CandidateMLPHead,
    train_recs: Sequence[DecisionRecord],
    val_recs: Sequence[DecisionRecord],
    norm: NormStats,
    cand_norm: CandidateNormStats | None,
    *,
    epochs: int,
    lr: float,
    weight_decay: float,
    batch_size: int,
    seed: int,
) -> dict[str, float]:
    if not train_recs:
        return {"train_loss": 0.0, "val_loss": 0.0, "val_acc": 0.0, "n_train": 0.0, "n_val": 0.0}

    gen = torch.Generator(device="cpu").manual_seed(seed)
    opt = torch.optim.AdamW(head.parameters(), lr=lr, weight_decay=weight_decay)

    x_tr, m_tr, y_tr, w_tr = _collate_bc_batch(train_recs, norm, cand_norm)
    n_tr = x_tr.shape[0]

    last_loss = 0.0
    for _ in range(epochs):
        head.train()
        perm = torch.randperm(n_tr, generator=gen)
        epoch_loss = 0.0
        batches = 0
        for start in range(0, n_tr, batch_size):
            idx = perm[start:start + batch_size]
            xb = x_tr[idx]
            mb = m_tr[idx]
            yb = y_tr[idx]
            wb = w_tr[idx]
            opt.zero_grad()
            logits = head(xb)
            loss = masked_cross_entropy_loss(logits, mb, yb, wb)
            loss.backward()
            torch.nn.utils.clip_grad_norm_(head.parameters(), max_norm=5.0)
            opt.step()
            epoch_loss += float(loss.item())
            batches += 1
        last_loss = epoch_loss / max(batches, 1)

    head.eval()
    val_loss = 0.0
    val_acc = 0.0
    if val_recs:
        x_va, m_va, y_va, _ = _collate_bc_batch(val_recs, norm, cand_norm)
        with torch.no_grad():
            logits_va = head(x_va)
            val_loss = float(masked_cross_entropy_loss(logits_va, m_va, y_va).item())
            masked_va = logits_va.masked_fill(~m_va, -1e9)
            preds = masked_va.argmax(dim=-1)
            val_acc = float((preds == y_va).float().mean().item())

    return {
        "train_loss": float(last_loss),
        "val_loss": float(val_loss),
        "val_acc": float(val_acc),
        "n_train": float(len(train_recs)),
        "n_val": float(len(val_recs)),
    }


@dataclass
class BCArtifacts:
    outfield_head: CandidateMLPHead
    keeper_head: CandidateMLPHead
    norm: NormStats
    cand_norm: CandidateNormStats
    metrics: dict[str, dict[str, float]]


def train_bc(
    train_records: Sequence[DecisionRecord],
    val_records: Sequence[DecisionRecord],
    *,
    norm: NormStats | None = None,
    cand_norm: CandidateNormStats | None = None,
    hidden_dims: Sequence[int] = (32,),
    activation: ActivationName = "relu",
    epochs: int = 12,
    lr: float = 3e-3,
    weight_decay: float = 1e-3,
    batch_size: int = 64,
    seed: int = 2027,
    mirror_augment: bool = False,
) -> BCArtifacts:
    """Train separate outfield and keeper BC heads on CPU with deterministic seeding."""
    torch.manual_seed(seed)
    np.random.seed(seed)

    tr = augment_with_mirrors(train_records) if mirror_augment else list(train_records)
    val_keys = {r.split_key for r in val_records}
    if norm is None:
        norm = fit_norm_stats(tr, forbidden_split_keys=val_keys)
    if cand_norm is None:
        cand_norm = fit_candidate_norm_stats(tr, forbidden_split_keys=val_keys)

    in_dim = FEATURE_DIM + CANDIDATE_FEATURE_DIM
    outfield_head = CandidateMLPHead(in_dim, hidden_dims=hidden_dims, activation=activation)
    keeper_head = CandidateMLPHead(in_dim, hidden_dims=hidden_dims, activation=activation)

    tr_gk = [r for r in tr if r.context == int(EDecisionContext.KEEPER)]
    tr_of = [r for r in tr if r.context != int(EDecisionContext.KEEPER)]
    va_gk = [r for r in val_records if r.context == int(EDecisionContext.KEEPER)]
    va_of = [r for r in val_records if r.context != int(EDecisionContext.KEEPER)]

    m_of = _train_single_head(
        outfield_head, tr_of, va_of, norm, cand_norm,
        epochs=epochs, lr=lr, weight_decay=weight_decay, batch_size=batch_size, seed=seed,
    )
    m_gk = _train_single_head(
        keeper_head, tr_gk, va_gk, norm, cand_norm,
        epochs=epochs, lr=lr, weight_decay=weight_decay, batch_size=batch_size, seed=seed + 1,
    )

    return BCArtifacts(
        outfield_head=outfield_head,
        keeper_head=keeper_head,
        norm=norm,
        cand_norm=cand_norm,
        metrics={"outfield": m_of, "keeper": m_gk},
    )


def main() -> None:
    parser = argparse.ArgumentParser(description="Train YFootball2027 legal-masked BC heads")
    parser.add_argument("--data", nargs="+", required=True, help="NDJSON/JSONL trace paths")
    parser.add_argument("--out", required=True, help="Output directory for checkpoint & metrics")
    parser.add_argument("--hidden", type=int, nargs="*", default=[32], help="<=1 hidden dim (<=2 linear layers for PolicyModelLoader.h)")
    parser.add_argument("--activation", choices=["none", "relu", "tanh", "sigmoid"], default="relu")
    parser.add_argument("--epochs", type=int, default=12)
    parser.add_argument("--lr", type=float, default=3e-3)
    parser.add_argument("--batch-size", type=int, default=64)
    parser.add_argument("--seed", type=int, default=2027)
    parser.add_argument("--mirror", action="store_true", help="Enable Y-mirroring on train split")
    args = parser.parse_args()

    recs = load_jsonl_traces(args.data)
    tr, va, _ = split_by_match(recs, seed=args.seed)
    artifacts = train_bc(
        tr, va,
        hidden_dims=args.hidden,
        activation=args.activation,
        epochs=args.epochs,
        lr=args.lr,
        batch_size=args.batch_size,
        seed=args.seed,
        mirror_augment=args.mirror,
    )
    out_dir = Path(args.out)
    out_dir.mkdir(parents=True, exist_ok=True)
    torch.save({
        "schema_hash": OBSERVATION_SCHEMA_V1_HASH_HEX,
        "outfield": artifacts.outfield_head.state_dict(),
        "keeper": artifacts.keeper_head.state_dict(),
        "hidden_dims": list(args.hidden),
        "activation": args.activation,
        "norm": artifacts.norm.to_dict(),
        "cand_norm": artifacts.cand_norm.to_dict(),
        "metrics": artifacts.metrics,
    }, out_dir / "bc_checkpoint.pt")
    (out_dir / "bc_metrics.json").write_text(
        json.dumps(artifacts.metrics, indent=2), encoding="utf-8"
    )
    print(json.dumps(artifacts.metrics, indent=2))


if __name__ == "__main__":
    main()
