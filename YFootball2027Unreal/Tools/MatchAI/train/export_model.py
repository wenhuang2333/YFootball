"""Model bundle exporter emitting schema.json + weights.bin (YFMW v1 LE) + weights.sha256.

Matches `SimCore/PolicyModelLoader.h` byte-for-byte:
- `weights.bin`:
  - magic `b"YFMW"` (4B)
  - version `u32 LE` = 1
  - endian_check `u32 LE` = 0x01020304
  - tensor_count `u32 LE`
  - per-tensor descriptor:
    `(name_len u32 LE, name utf-8 bytes, dims[4] u32 LE, byte_offset u64 LE, byte_len u64 LE)`
    where `byte_offset` is relative to start of file and 4-byte aligned (>= dataStart).
  - optional 0..3 byte zero-padding after descriptors for 4-byte alignment
  - contiguous LE float32 payloads (`[out_dim, in_dim, 1, 1]` weights, `[out_dim, 1, 1, 1]` biases)
- `schema.json`:
  - exact 13 strict keys required by `PolicyModelLoader::Detail::FSchemaJsonParser`
- `weights.sha256`:
  - standard 64-char lowercase hex SHA-256 + `  weights.bin\\n`

Hard-rejects NaN/Inf weights, invalid dims, unknown keys, or uncalibrated bundles
unless `--allow-uncalibrated-dev` / `allow_uncalibrated_dev=True` is explicitly passed.
"""

from __future__ import annotations

from dataclasses import dataclass
from pathlib import Path
from typing import Any, Mapping, Sequence
import argparse
import hashlib
import json
import math
import struct

import numpy as np

try:
    from .schema import FEATURE_NAMES, OBSERVATION_SCHEMA_V1_HASH_HEX
except ImportError:  # pragma: no cover
    from schema import FEATURE_NAMES, OBSERVATION_SCHEMA_V1_HASH_HEX  # type: ignore


YFMW_MAGIC = b"YFMW"
YFMW_VERSION = 1
YFMW_ENDIAN_CHECK = 0x01020304
MAX_TENSOR_COUNT = 1024
MAX_TENSOR_NAME_LEN = 128
MAX_WEIGHTS_BYTES = 16 * 1024 * 1024
MAX_HEAD_LAYERS = 2
VALID_ACTIVATIONS = frozenset({"none", "relu", "tanh", "sigmoid"})


@dataclass(frozen=True)
class YfmwTensor:
    name: str
    dims: tuple[int, int, int, int]
    byte_offset: int
    byte_len: int
    data: np.ndarray


def _pad4_dims(shape: tuple[int, ...]) -> tuple[int, int, int, int]:
    if len(shape) == 0 or len(shape) > 4:
        raise ValueError(f"Unsupported tensor rank {len(shape)} for shape {shape}")
    dims = [int(d) for d in shape] + [1] * (4 - len(shape))
    if any(d <= 0 for d in dims):
        raise ValueError(f"YFMW dims must all be > 0, got {dims}")
    return (dims[0], dims[1], dims[2], dims[3])


def fold_candidate_norm_into_tensors(
    tensors: Mapping[str, np.ndarray],
    prefix: str,
    obs_dim: int,
    cand_mean: Sequence[float],
    cand_std: Sequence[float],
) -> dict[str, np.ndarray]:
    """Fold candidate feature affine standardization into layer 0 weights/bias (zero C++ change).

    Satisfies:
      W_obs @ x_obs + (W_cand / std) @ x_cand + (b - W_cand @ (mean / std))
        == W_obs @ x_obs + W_cand @ ((x_cand - mean) / std) + b
    """
    out = {k: np.array(v, copy=True) for k, v in tensors.items()}
    w_key = f"{prefix}.fc0.weight"
    b_key = f"{prefix}.fc0.bias"
    if w_key not in out or b_key not in out:
        raise ValueError(f"Missing layer-0 tensors {w_key}/{b_key} for candidate norm folding")

    mean = np.asarray(cand_mean, dtype=np.float64)
    std = np.asarray(cand_std, dtype=np.float64)
    if mean.shape != std.shape or mean.ndim != 1:
        raise ValueError(f"Invalid cand_mean/cand_std shapes: {mean.shape}, {std.shape}")
    if not np.all(np.isfinite(mean)) or not np.all(np.isfinite(std)) or np.any(std <= 0.0):
        raise ValueError("cand_mean/cand_std must be finite with strictly positive std")

    w = out[w_key].astype(np.float64)
    b = out[b_key].astype(np.float64)
    cand_dim = mean.shape[0]
    if w.ndim != 2 or w.shape[1] != obs_dim + cand_dim:
        raise ValueError(f"{w_key} shape {w.shape} incompatible with obs_dim={obs_dim} + cand_dim={cand_dim}")
    if b.shape != (w.shape[0],):
        raise ValueError(f"{b_key} shape {b.shape} != ({w.shape[0]},)")

    w_cand = w[:, obs_dim:]
    b_fold = b - w_cand @ (mean / std)
    w_fold = w.copy()
    w_fold[:, obs_dim:] = w_cand / std[None, :]

    if not np.all(np.isfinite(w_fold)) or not np.all(np.isfinite(b_fold)):
        raise ValueError(f"Non-finite weights produced while folding candidate norm for {prefix}")
    out[w_key] = w_fold.astype(np.float32)
    out[b_key] = b_fold.astype(np.float32)
    return out


def pack_yfmw_bytes(tensors: Mapping[str, np.ndarray]) -> tuple[bytes, str]:
    """Serialize float32 tensors into YFMW v1 LE binary bytes and return (bytes, sha256_hex)."""
    if len(tensors) > MAX_TENSOR_COUNT:
        raise ValueError(f"tensor_count {len(tensors)} exceeds cap {MAX_TENSOR_COUNT}")

    items: list[tuple[str, bytes, tuple[int, int, int, int], np.ndarray]] = []
    seen_names: set[str] = set()
    for name, raw_arr in tensors.items():
        if not name or name in seen_names:
            raise ValueError(f"Invalid or duplicate tensor name: {name!r}")
        name_bytes = name.encode("utf-8")
        if len(name_bytes) > MAX_TENSOR_NAME_LEN:
            raise ValueError(f"Tensor name exceeds {MAX_TENSOR_NAME_LEN} bytes: {name!r}")
        if any(b < 0x20 for b in name_bytes):
            raise ValueError(f"Control byte in tensor name: {name!r}")
        seen_names.add(name)

        arr = np.asarray(raw_arr, dtype="<f4")
        if not np.all(np.isfinite(arr)):
            raise ValueError(f"Non-finite (NaN/Inf) weight detected in tensor {name!r}")
        dims = _pad4_dims(arr.shape)
        expected_elems = dims[0] * dims[1] * dims[2] * dims[3]
        if arr.size != expected_elems:
            raise ValueError(f"Tensor {name!r} element count {arr.size} != dims product {expected_elems}")
        items.append((name, name_bytes, dims, np.ascontiguousarray(arr, dtype="<f4")))

    # Compute exact descriptor table end so payloads start 4-byte aligned.
    header_size = 16  # magic(4) + version(4) + endian(4) + tensor_count(4)
    for _, name_bytes, _, _ in items:
        header_size += 4 + len(name_bytes) + 16 + 16  # name_len + name + dims[4] + offset(u64) + len(u64)
    pad_bytes = (4 - (header_size & 3)) & 3
    data_cursor = header_size + pad_bytes

    desc_parts: list[bytes] = [
        YFMW_MAGIC,
        struct.pack("<III", YFMW_VERSION, YFMW_ENDIAN_CHECK, len(items)),
    ]
    data_parts: list[bytes] = []

    for _, name_bytes, dims, arr in items:
        raw = arr.tobytes(order="C")
        byte_len = len(raw)
        desc_parts.append(struct.pack("<I", len(name_bytes)))
        desc_parts.append(name_bytes)
        desc_parts.append(struct.pack("<IIIIQQ", dims[0], dims[1], dims[2], dims[3], data_cursor, byte_len))
        data_parts.append(raw)
        data_cursor += byte_len

    if data_cursor > MAX_WEIGHTS_BYTES:
        raise ValueError(f"YFMW bundle {data_cursor} bytes exceeds cap {MAX_WEIGHTS_BYTES}")

    if pad_bytes:
        desc_parts.append(b"\x00" * pad_bytes)

    blob = b"".join(desc_parts) + b"".join(data_parts)
    sha_hex = hashlib.sha256(blob).hexdigest()
    return blob, sha_hex


def parse_yfmw_bytes(blob: bytes) -> dict[str, YfmwTensor]:
    """Parse and strictly validate YFMW v1 LE bytes (mirroring PolicyModelLoader.h)."""
    if len(blob) < 16:
        raise ValueError("YFMW blob shorter than 16-byte header")
    if blob[:4] != YFMW_MAGIC:
        raise ValueError(f"Invalid YFMW magic: {blob[:4]!r}")
    version, endian, tensor_count = struct.unpack_from("<III", blob, 4)
    if version != YFMW_VERSION:
        raise ValueError(f"Unsupported YFMW version: {version}")
    if endian != YFMW_ENDIAN_CHECK:
        raise ValueError(f"YFMW endian mismatch: 0x{endian:08X}")
    if tensor_count > MAX_TENSOR_COUNT:
        raise ValueError(f"YFMW tensor_count {tensor_count} exceeds cap {MAX_TENSOR_COUNT}")

    cursor = 16
    raw_descs: list[tuple[str, tuple[int, int, int, int], int, int]] = []
    seen: set[str] = set()
    for _ in range(tensor_count):
        if len(blob) - cursor < 4:
            raise ValueError("Truncated YFMW descriptor name_len")
        (name_len,) = struct.unpack_from("<I", blob, cursor)
        cursor += 4
        if name_len == 0 or name_len > MAX_TENSOR_NAME_LEN:
            raise ValueError(f"Invalid YFMW name_len: {name_len}")
        if len(blob) - cursor < name_len + 32:
            raise ValueError("Truncated YFMW descriptor payload")
        name_bytes = blob[cursor:cursor + name_len]
        cursor += name_len
        if any(b < 0x20 for b in name_bytes):
            raise ValueError("Control character in YFMW tensor name")
        name = name_bytes.decode("utf-8")
        if name in seen:
            raise ValueError(f"Duplicate YFMW tensor name: {name}")
        seen.add(name)

        d0, d1, d2, d3, byte_offset, byte_len = struct.unpack_from("<IIIIQQ", blob, cursor)
        cursor += 32
        dims = (d0, d1, d2, d3)
        if any(d == 0 for d in dims):
            raise ValueError(f"Zero dimension in tensor {name}: {dims}")
        expected_len = d0 * d1 * d2 * d3 * 4
        if byte_len != expected_len:
            raise ValueError(f"Tensor {name} byte_len {byte_len} != expected {expected_len}")
        if (byte_offset & 3) != 0:
            raise ValueError(f"Tensor {name} byte_offset {byte_offset} not 4-byte aligned")
        if byte_offset > len(blob) or byte_len > len(blob) - byte_offset:
            raise ValueError(f"Tensor {name} out of file bounds")
        raw_descs.append((name, dims, byte_offset, byte_len))

    data_start = cursor
    ranges = sorted((off, off + ln) for _, _, off, ln in raw_descs)
    prev_end = data_start
    for begin, end in ranges:
        if begin < prev_end:
            raise ValueError("YFMW tensor payload overlaps header or another tensor")
        prev_end = end

    out: dict[str, YfmwTensor] = {}
    for name, dims, byte_offset, byte_len in raw_descs:
        arr = np.frombuffer(blob, dtype="<f4", count=byte_len // 4, offset=byte_offset).copy()
        if not np.all(np.isfinite(arr)):
            raise ValueError(f"Non-finite float32 weight in tensor {name}")
        # Squeeze trailing singleton dims? Keep full 4D or reshape to dims directly.
        out[name] = YfmwTensor(
            name=name,
            dims=dims,
            byte_offset=byte_offset,
            byte_len=byte_len,
            data=arr.reshape(dims),
        )
    return out


def _validate_heads(heads: Sequence[Mapping[str, Any]], tensors: Mapping[str, np.ndarray]) -> list[dict[str, Any]]:
    out_heads: list[dict[str, Any]] = []
    seen_names: set[str] = set()
    for head in heads:
        name = str(head["name"])
        if not name or name in seen_names:
            raise ValueError(f"Invalid or duplicate head name: {name!r}")
        seen_names.add(name)
        in_dim = int(head["input_dim"])
        out_dim = int(head["output_dim"])
        layers = list(head["layers"])
        if not layers or len(layers) > MAX_HEAD_LAYERS:
            raise ValueError(f"Head {name!r} must have 1..{MAX_HEAD_LAYERS} layers, got {len(layers)}")

        clean_layers: list[dict[str, Any]] = []
        expected_in = in_dim
        for layer in layers:
            w_name = str(layer["weight"])
            b_name = str(layer["bias"])
            l_in = int(layer["input_dim"])
            l_out = int(layer["output_dim"])
            act = str(layer["activation"])
            if act not in VALID_ACTIVATIONS:
                raise ValueError(f"Unsupported activation {act!r} in head {name!r}")
            if l_in != expected_in:
                raise ValueError(f"Layer input_dim {l_in} != expected {expected_in} in head {name!r}")
            if w_name not in tensors or b_name not in tensors:
                raise ValueError(f"Head {name!r} references missing tensor(s): {w_name}, {b_name}")
            w_dims = _pad4_dims(np.asarray(tensors[w_name]).shape)
            b_dims = _pad4_dims(np.asarray(tensors[b_name]).shape)
            if w_dims != (l_out, l_in, 1, 1):
                raise ValueError(f"Weight {w_name} dims {w_dims} != ({l_out}, {l_in}, 1, 1)")
            if b_dims != (l_out, 1, 1, 1):
                raise ValueError(f"Bias {b_name} dims {b_dims} != ({l_out}, 1, 1, 1)")
            clean_layers.append({
                "weight": w_name,
                "bias": b_name,
                "input_dim": l_in,
                "output_dim": l_out,
                "activation": act,
            })
            expected_in = l_out
        if expected_in != out_dim:
            raise ValueError(f"Head {name!r} final output_dim {expected_in} != {out_dim}")
        out_heads.append({
            "name": name,
            "input_dim": in_dim,
            "output_dim": out_dim,
            "layers": clean_layers,
        })
    return out_heads


def export_model_bundle(
    out_dir: str | Path,
    tensors: Mapping[str, np.ndarray],
    heads: Sequence[Mapping[str, Any]],
    *,
    norm_mean: Sequence[float],
    norm_std: Sequence[float],
    feature_names: Sequence[str] = FEATURE_NAMES,
    sim_version: str = "baseline_34a0a74",
    observation_schema_hash: str = OBSERVATION_SCHEMA_V1_HASH_HEX,
    legacy_score_mean: float = 0.0,
    legacy_score_std: float = 1.0,
    calibration_brier: float = 1.0,
    calibrated: bool = False,
    confidence_table: Sequence[float] = (0.0,),
    allow_uncalibrated_dev: bool = False,
) -> dict[str, str]:
    """Write schema.json, weights.bin, and weights.sha256 matching PolicyModelLoader.h."""
    if not calibrated and not allow_uncalibrated_dev:
        raise ValueError(
            "Refusing to export uncalibrated model (calibrated=False). "
            "Pass --allow-uncalibrated-dev / allow_uncalibrated_dev=True for dev bundles only."
        )

    feat_list = [str(f) for f in feature_names]
    mean_list = [float(v) for v in norm_mean]
    std_list = [float(v) for v in norm_std]
    if not feat_list or len(feat_list) != len(mean_list) or len(feat_list) != len(std_list):
        raise ValueError("feature_names, norm_mean, and norm_std must be non-empty and equal length")
    for i, (m, s) in enumerate(zip(mean_list, std_list)):
        if not math.isfinite(m) or not math.isfinite(s) or s <= 0.0:
            raise ValueError(f"Invalid norm stat at index {i}: mean={m}, std={s}")
    if not math.isfinite(legacy_score_mean) or not math.isfinite(legacy_score_std) or legacy_score_std <= 0.0:
        raise ValueError("Invalid legacy_score_mean/std")
    if not math.isfinite(calibration_brier) or calibration_brier < 0.0:
        raise ValueError(f"Invalid calibration_brier: {calibration_brier}")
    conf_list = [float(v) for v in confidence_table]
    if any((not math.isfinite(c)) or c < 0.0 or c > 1.0 for c in conf_list):
        raise ValueError("confidence_table entries must be finite floats in [0, 1]")

    clean_heads = _validate_heads(heads, tensors)
    weights_blob, sha_hex = pack_yfmw_bytes(tensors)

    # Exact 13 keys expected by PolicyModelLoader::Detail::FSchemaJsonParser (no extras!).
    schema_obj: dict[str, Any] = {
        "version": YFMW_VERSION,
        "sim_version": str(sim_version),
        "observation_schema_hash": str(observation_schema_hash),
        "feature_names": feat_list,
        "norm_mean": mean_list,
        "norm_std": std_list,
        "legacy_score_mean": float(legacy_score_mean),
        "legacy_score_std": float(legacy_score_std),
        "weights_sha256": sha_hex,
        "calibration_brier": float(calibration_brier),
        "calibrated": bool(calibrated),
        "confidence_table": conf_list,
        "heads": clean_heads,
    }

    target = Path(out_dir)
    target.mkdir(parents=True, exist_ok=True)
    schema_path = target / "schema.json"
    weights_path = target / "weights.bin"
    sha_path = target / "weights.sha256"

    weights_path.write_bytes(weights_blob)
    sha_path.write_text(f"{sha_hex}  weights.bin\n", encoding="utf-8")
    schema_path.write_text(json.dumps(schema_obj, indent=2), encoding="utf-8")

    return {
        "schema_json": str(schema_path),
        "weights_bin": str(weights_path),
        "weights_sha256": str(sha_path),
        "sha256_hex": sha_hex,
    }


def main() -> None:
    import torch

    try:
        from .schema import CANDIDATE_FEATURE_DIM, FEATURE_DIM
        from .train_bc import CandidateMLPHead
    except ImportError:  # pragma: no cover
        from schema import CANDIDATE_FEATURE_DIM, FEATURE_DIM  # type: ignore
        from train_bc import CandidateMLPHead  # type: ignore

    parser = argparse.ArgumentParser(description="Export trained BC checkpoint to YFMW bundle")
    parser.add_argument("--bc-checkpoint", required=True)
    parser.add_argument("--calibration", required=True, help="JSON output from calibrate.py")
    parser.add_argument("--out", required=True, help="Output bundle directory")
    parser.add_argument("--sim-version", default="baseline_34a0a74")
    parser.add_argument("--legacy-score-mean", type=float, default=0.0)
    parser.add_argument("--legacy-score-std", type=float, default=1.0)
    parser.add_argument("--allow-uncalibrated-dev", action="store_true")
    args = parser.parse_args()

    ckpt = torch.load(args.bc_checkpoint, map_location="cpu", weights_only=False)
    cal = json.loads(Path(args.calibration).read_text(encoding="utf-8"))

    hidden_dims = ckpt.get("hidden_dims", [32])
    if len(hidden_dims) > 1:
        # Enforce PolicyModelLoader.h kMaxHeadLayers = 2 (1 hidden layer + output layer).
        raise ValueError(
            f"PolicyModelLoader.h allows at most 2 linear layers per head (<=1 hidden layer), got hidden_dims={hidden_dims}"
        )
    activation = ckpt.get("activation", "relu")
    in_dim = FEATURE_DIM + CANDIDATE_FEATURE_DIM

    of_head = CandidateMLPHead(in_dim, hidden_dims=hidden_dims, activation=activation)
    gk_head = CandidateMLPHead(in_dim, hidden_dims=hidden_dims, activation=activation)
    of_head.load_state_dict(ckpt["outfield"])
    gk_head.load_state_dict(ckpt["keeper"])

    tensors: dict[str, np.ndarray] = {}
    tensors.update(of_head.export_tensors("outfield"))
    tensors.update(gk_head.export_tensors("keeper"))
    cand_norm = ckpt.get("cand_norm")
    if cand_norm is not None:
        tensors = fold_candidate_norm_into_tensors(
            tensors, "outfield", FEATURE_DIM, cand_norm["mean"], cand_norm["std"]
        )
        tensors = fold_candidate_norm_into_tensors(
            tensors, "keeper", FEATURE_DIM, cand_norm["mean"], cand_norm["std"]
        )
    heads = [
        of_head.export_spec("outfield", "outfield"),
        gk_head.export_spec("keeper", "keeper"),
    ]

    norm = ckpt["norm"]
    res = export_model_bundle(
        args.out,
        tensors,
        heads,
        norm_mean=norm["mean"],
        norm_std=norm["std"],
        sim_version=args.sim_version,
        observation_schema_hash=ckpt.get("schema_hash", OBSERVATION_SCHEMA_V1_HASH_HEX),
        legacy_score_mean=args.legacy_score_mean,
        legacy_score_std=args.legacy_score_std,
        calibration_brier=float(cal.get("overall_brier", 1.0)),
        calibrated=bool(cal.get("calibrated", False)),
        confidence_table=[0.0, 0.5, 1.0],
        allow_uncalibrated_dev=args.allow_uncalibrated_dev,
    )
    print(json.dumps(res, indent=2))


if __name__ == "__main__":
    main()
