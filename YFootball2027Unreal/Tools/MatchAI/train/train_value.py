"""Value model V(s) in [-1, 1] and short-horizon risk head P_concede_4s.

Strictly enforces a single explicit primary objective (`goal_diff` vs `wdl`),
optional potential-based shaping `r' = r + exp(-dt/6.0) * Phi(s') - Phi(s)` for ablation,
and hard rejection of exploitable reward proxy terms (pass/shot/stoppage/possession counts).
"""

from __future__ import annotations

from dataclasses import dataclass
from pathlib import Path
from typing import Any, Literal, Mapping, Sequence
import argparse
import json
import math

import numpy as np
import torch
import torch.nn as nn
import torch.nn.functional as F

try:
    from .dataset import DecisionRecord, NormStats, fit_norm_stats, load_jsonl_traces, split_by_match
    from .schema import FEATURE_DIM, FIELD_INDEX, OBSERVATION_SCHEMA_V1_HASH_HEX, assert_no_forbidden_reward_terms
except ImportError:  # pragma: no cover
    from dataset import DecisionRecord, NormStats, fit_norm_stats, load_jsonl_traces, split_by_match  # type: ignore
    from schema import FEATURE_DIM, FIELD_INDEX, OBSERVATION_SCHEMA_V1_HASH_HEX, assert_no_forbidden_reward_terms  # type: ignore


PrimaryObjective = Literal["goal_diff", "wdl"]
SHAPING_TAU_SEC = 6.0


def compute_terminal_target(
    goal_diff: float,
    objective: PrimaryObjective,
) -> float:
    """Compute single primary scalar objective in [-1, +1]."""
    if not math.isfinite(goal_diff):
        raise ValueError(f"Non-finite goal_diff: {goal_diff}")
    if objective == "goal_diff":
        return float(max(-1.0, min(1.0, goal_diff / 3.0)))
    if objective == "wdl":
        if goal_diff > 0.0:
            return 1.0
        if goal_diff < 0.0:
            return -1.0
        return 0.0
    raise ValueError(f"Unsupported primary objective: {objective!r} (expected 'goal_diff' or 'wdl')")


def potential_shaped_reward(
    base_reward: float,
    phi_curr: float,
    phi_next: float,
    delta_t_sec: float,
    *,
    done: bool = False,
    tau_sec: float = SHAPING_TAU_SEC,
    extra_reward_terms: Mapping[str, float] | None = None,
) -> float:
    """Compute Ng-Harada-Russell potential-based reward shaping with physical-time decay.

    r' = r + exp(-dt / 6.0) * Phi(s') - Phi(s), with Phi(terminal) = 0.
    Explicitly rejects forbidden proxy reward terms.
    """
    if extra_reward_terms:
        assert_no_forbidden_reward_terms(extra_reward_terms)
    if delta_t_sec < 0.0 or not math.isfinite(delta_t_sec):
        raise ValueError(f"Invalid delta_t_sec: {delta_t_sec}")
    if tau_sec <= 0.0 or not math.isfinite(tau_sec):
        raise ValueError(f"Invalid tau_sec: {tau_sec}")
    gamma = math.exp(-delta_t_sec / tau_sec)
    eff_next = 0.0 if done else phi_next
    return float(base_reward + gamma * eff_next - phi_curr)


def validate_reward_config(reward_terms: Mapping[str, float]) -> None:
    """Validate that a reward term dictionary contains no forbidden exploit terms."""
    assert_no_forbidden_reward_terms(reward_terms)


class ValueRiskNet(nn.Module):
    """<=2 hidden-layer MLP outputting V(s) in [-1, 1] and concede-4s logit."""

    def __init__(
        self,
        input_dim: int = FEATURE_DIM,
        hidden_dims: Sequence[int] = (32,),
        activation: Literal["none", "relu", "tanh", "sigmoid"] = "tanh",
    ) -> None:
        super().__init__()
        if len(hidden_dims) > 1:
            raise ValueError(
                f"PolicyModelLoader.h supports <=2 linear layers (<=1 hidden layer), got hidden_dims={list(hidden_dims)}"
            )
        act_cls: type[nn.Module] = {
            "none": nn.Identity,
            "relu": nn.ReLU,
            "tanh": nn.Tanh,
            "sigmoid": nn.Sigmoid,
        }[activation]
        layers: list[nn.Module] = []
        d = int(input_dim)
        for h in hidden_dims:
            layers.append(nn.Linear(d, int(h)))
            layers.append(act_cls())
            d = int(h)
        self.input_dim = int(input_dim)
        self.hidden_dims = tuple(int(h) for h in hidden_dims)
        self.activation_name = activation
        self.trunk = nn.Sequential(*layers)
        self.value_head = nn.Linear(d, 1)
        self.risk_head = nn.Linear(d, 1)

    def forward(self, x: torch.Tensor) -> tuple[torch.Tensor, torch.Tensor]:
        h = self.trunk(x)
        v = torch.tanh(self.value_head(h)).squeeze(-1)          # [-1, 1]
        risk_logit = self.risk_head(h).squeeze(-1)              # P_concede_4s logit
        return v, risk_logit

    def predict_value_and_risk(self, x: torch.Tensor) -> tuple[torch.Tensor, torch.Tensor]:
        v, risk_logit = self.forward(x)
        return v, torch.sigmoid(risk_logit)

    def export_tensors(self, prefix: str = "value") -> dict[str, np.ndarray]:
        out: dict[str, np.ndarray] = {}
        linears = [m for m in self.trunk if isinstance(m, nn.Linear)]
        for i, layer in enumerate(linears):
            out[f"{prefix}.fc{i}.weight"] = layer.weight.detach().cpu().numpy().astype(np.float32)
            out[f"{prefix}.fc{i}.bias"] = layer.bias.detach().cpu().numpy().astype(np.float32)
        out[f"{prefix}.v.weight"] = self.value_head.weight.detach().cpu().numpy().astype(np.float32)
        out[f"{prefix}.v.bias"] = self.value_head.bias.detach().cpu().numpy().astype(np.float32)
        out[f"{prefix}.risk.weight"] = self.risk_head.weight.detach().cpu().numpy().astype(np.float32)
        out[f"{prefix}.risk.bias"] = self.risk_head.bias.detach().cpu().numpy().astype(np.float32)
        return out

    def export_spec(self, prefix: str = "value") -> dict[str, Any]:
        linears = [m for m in self.trunk if isinstance(m, nn.Linear)]
        trunk_layers = [
            {
                "weight": f"{prefix}.fc{i}.weight",
                "bias": f"{prefix}.fc{i}.bias",
                "activation": self.activation_name,
            }
            for i in range(len(linears))
        ]
        return {
            "name": "value_and_risk",
            "input_dim": self.input_dim,
            "output_dim": 2,
            "hidden_dims": list(self.hidden_dims),
            "activation": self.activation_name,
            "trunk_layers": trunk_layers,
            "value_layer": {"weight": f"{prefix}.v.weight", "bias": f"{prefix}.v.bias", "activation": "tanh"},
            "risk_layer": {"weight": f"{prefix}.risk.weight", "bias": f"{prefix}.risk.bias", "activation": "sigmoid"},
        }


@dataclass
class ValueArtifacts:
    model: ValueRiskNet
    norm: NormStats
    objective: PrimaryObjective
    use_shaping: bool
    metrics: dict[str, float]


def _extract_value_arrays(
    records: Sequence[DecisionRecord],
    norm: NormStats,
    objective: PrimaryObjective,
    *,
    use_shaping: bool,
    phi_fn: callable | None = None,
) -> tuple[np.ndarray, np.ndarray, np.ndarray, np.ndarray]:
    xs: list[np.ndarray] = []
    vs: list[float] = []
    rs: list[float] = []
    rm: list[float] = []
    for r in records:
        if r.goal_diff_terminal is None:
            continue
        x_n = norm.transform(r.obs_features, r.obs_mask)
        target_v = compute_terminal_target(r.goal_diff_terminal, objective)
        if use_shaping and r.next_obs_features is not None and phi_fn is not None:
            phi_s = float(phi_fn(x_n))
            x_next = norm.transform(r.next_obs_features)
            phi_n = float(phi_fn(x_next))
            target_v = max(-1.0, min(1.0, potential_shaped_reward(target_v, phi_s, phi_n, r.delta_t_sec, done=r.done)))
        xs.append(x_n)
        vs.append(target_v)
        if r.concede_4s is not None:
            rs.append(float(r.concede_4s))
            rm.append(1.0)
        else:
            rs.append(0.0)
            rm.append(0.0)
    if not xs:
        return (
            np.zeros((0, FEATURE_DIM), dtype=np.float32),
            np.zeros(0, dtype=np.float32),
            np.zeros(0, dtype=np.float32),
            np.zeros(0, dtype=np.float32),
        )
    return (
        np.stack(xs, axis=0).astype(np.float32),
        np.array(vs, dtype=np.float32),
        np.array(rs, dtype=np.float32),
        np.array(rm, dtype=np.float32),
    )


def train_value_model(
    train_records: Sequence[DecisionRecord],
    val_records: Sequence[DecisionRecord],
    *,
    objective: PrimaryObjective = "goal_diff",
    use_shaping: bool = False,
    reward_terms: Mapping[str, float] | None = None,
    norm: NormStats | None = None,
    hidden_dims: Sequence[int] = (32,),
    epochs: int = 16,
    lr: float = 2e-3,
    batch_size: int = 64,
    risk_loss_weight: float = 0.5,
    seed: int = 2027,
) -> ValueArtifacts:
    """Train ValueRiskNet on CPU with explicit objective switch and shaping toggle."""
    if objective not in ("goal_diff", "wdl"):
        raise ValueError(f"Unsupported objective: {objective}")
    if reward_terms is not None:
        validate_reward_config(reward_terms)

    torch.manual_seed(seed)
    np.random.seed(seed)
    gen = torch.Generator(device="cpu").manual_seed(seed)

    val_keys = {r.split_key for r in val_records}
    if norm is None:
        norm = fit_norm_stats(train_records, forbidden_split_keys=val_keys)

    # Zero-initialized potential proxy when shaping ablation is enabled without external Phi.
    model = ValueRiskNet(FEATURE_DIM, hidden_dims=hidden_dims, activation="tanh")

    def phi_proxy(x_norm: np.ndarray) -> float:
        # Simple bounded heuristic potential from ball_pos_x progress (never reads hidden intent).
        return float(0.1 * math.tanh(float(x_norm[FIELD_INDEX["ball_pos_x"]])))

    x_tr, v_tr, r_tr, rm_tr = _extract_value_arrays(
        train_records, norm, objective, use_shaping=use_shaping, phi_fn=phi_proxy if use_shaping else None
    )
    x_va, v_va, r_va, rm_va = _extract_value_arrays(
        val_records, norm, objective, use_shaping=False, phi_fn=None
    )

    if x_tr.shape[0] == 0:
        return ValueArtifacts(
            model=model,
            norm=norm,
            objective=objective,
            use_shaping=use_shaping,
            metrics={"train_loss": 0.0, "val_v_mse": 0.0, "val_risk_bce": 0.0, "n_train": 0.0, "n_val": 0.0},
        )

    tx = torch.from_numpy(x_tr)
    tv = torch.from_numpy(v_tr)
    tr_risk = torch.from_numpy(r_tr)
    tr_rm = torch.from_numpy(rm_tr)

    opt = torch.optim.AdamW(model.parameters(), lr=lr, weight_decay=1e-4)
    last_loss = 0.0
    for _ in range(epochs):
        model.train()
        perm = torch.randperm(tx.shape[0], generator=gen)
        acc = 0.0
        batches = 0
        for s in range(0, tx.shape[0], batch_size):
            idx = perm[s:s + batch_size]
            opt.zero_grad()
            pred_v, pred_risk_logit = model(tx[idx])
            v_loss = F.mse_loss(pred_v, tv[idx])
            rm_b = tr_rm[idx]
            if float(rm_b.sum().item()) > 0.0:
                raw_bce = F.binary_cross_entropy_with_logits(pred_risk_logit, tr_risk[idx], reduction="none")
                r_loss = (raw_bce * rm_b).sum() / torch.clamp(rm_b.sum(), min=1.0)
            else:
                r_loss = torch.tensor(0.0)
            loss = v_loss + risk_loss_weight * r_loss
            loss.backward()
            torch.nn.utils.clip_grad_norm_(model.parameters(), max_norm=5.0)
            opt.step()
            acc += float(loss.item())
            batches += 1
        last_loss = acc / max(batches, 1)

    model.eval()
    val_v_mse = 0.0
    val_risk_bce = 0.0
    if x_va.shape[0] > 0:
        with torch.no_grad():
            pv, pr_logit = model(torch.from_numpy(x_va))
            val_v_mse = float(F.mse_loss(pv, torch.from_numpy(v_va)).item())
            vrm = torch.from_numpy(rm_va)
            if float(vrm.sum().item()) > 0.0:
                raw = F.binary_cross_entropy_with_logits(pr_logit, torch.from_numpy(r_va), reduction="none")
                val_risk_bce = float(((raw * vrm).sum() / torch.clamp(vrm.sum(), min=1.0)).item())

    return ValueArtifacts(
        model=model,
        norm=norm,
        objective=objective,
        use_shaping=use_shaping,
        metrics={
            "train_loss": float(last_loss),
            "val_v_mse": float(val_v_mse),
            "val_risk_bce": float(val_risk_bce),
            "n_train": float(x_tr.shape[0]),
            "n_val": float(x_va.shape[0]),
            "objective_is_goal_diff": 1.0 if objective == "goal_diff" else 0.0,
            "use_shaping": 1.0 if use_shaping else 0.0,
        },
    )


def main() -> None:
    parser = argparse.ArgumentParser(description="Train V(s) and P_concede_4s value/risk model")
    parser.add_argument("--data", nargs="+", required=True)
    parser.add_argument("--out", required=True)
    parser.add_argument("--objective", choices=["goal_diff", "wdl"], default="goal_diff")
    parser.add_argument("--shaping", action="store_true", help="Enable potential-based shaping ablation")
    parser.add_argument("--epochs", type=int, default=16)
    parser.add_argument("--seed", type=int, default=2027)
    args = parser.parse_args()

    recs = load_jsonl_traces(args.data)
    tr, va, _ = split_by_match(recs, seed=args.seed)
    art = train_value_model(tr, va, objective=args.objective, use_shaping=args.shaping, epochs=args.epochs, seed=args.seed)

    out_dir = Path(args.out)
    out_dir.mkdir(parents=True, exist_ok=True)
    torch.save({
        "schema_hash": OBSERVATION_SCHEMA_V1_HASH_HEX,
        "objective": art.objective,
        "use_shaping": art.use_shaping,
        "state_dict": art.model.state_dict(),
        "norm": art.norm.to_dict(),
        "metrics": art.metrics,
    }, out_dir / "value_checkpoint.pt")
    (out_dir / "value_metrics.json").write_text(json.dumps(art.metrics, indent=2), encoding="utf-8")
    print(json.dumps(art.metrics, indent=2))


if __name__ == "__main__":
    main()
