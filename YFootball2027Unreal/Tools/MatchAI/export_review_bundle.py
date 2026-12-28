#!/usr/bin/env python3
"""Anonymized blind-review bundle exporter for MatchAI S6 (S6-03).

Generates:
  - blind_bundle.json  (anonymized clips; zero old/new/baseline/candidate labels)
  - blind_bundle.html  (standalone reviewer UI; zero unblinding labels)
  - rubric_reviewer_<i>.csv  (>=3 reviewers, 5-point scale rubric)
  - blind_key.json     (SEPARATE key file mapping clip_id -> ground-truth arm)
"""

from __future__ import annotations

import argparse
import csv
import html
import json
import random
import statistics
from pathlib import Path
from typing import Any, Sequence

RUBRIC_DIMS: tuple[str, ...] = (
    "attack_intent_1_5",
    "defensive_shape_1_5",
    "keeper_sanity_1_5",
    "overall_realism_1_5",
)

RUBRIC_LABELS_ZH: dict[str, str] = {
    "attack_intent_1_5": "进攻意图",
    "defensive_shape_1_5": "防守站位",
    "keeper_sanity_1_5": "门将合理性",
    "overall_realism_1_5": "整体真实感",
}

STYLE_LABELS: dict[int, str] = {
    0: "Possession",
    1: "LongBall",
    2: "QuickCounter",
    3: "WingPlay",
    4: "Balanced",
}


def _build_entries_from_eval_csv(csv_path: Path, max_pairs: int | None) -> list[dict[str, Any]]:
    with csv_path.open("r", encoding="utf-8") as fh:
        rows = list(csv.DictReader(fh))
    if max_pairs is not None:
        rows = rows[: max(1, max_pairs * 2)]

    entries: list[dict[str, Any]] = []
    for row in rows:
        seed = int(row["seed"])
        swap = int(row["swap"])
        surface = str(row["surface"])
        style = int(row["style"])
        assembly = str(row["assembly"])

        for arm_label, prefix in (("alpha_src", "new"), ("beta_src", "old")):
            true_arm = "A" if prefix == "new" else "B"  # decoded only in blind_key.json
            goals_for = int(row[f"{prefix}_goals"])
            other_prefix = "old" if prefix == "new" else "new"
            goals_against = int(row[f"{other_prefix}_goals"])
            entries.append({
                "payload": {
                    "surface": surface,
                    "style": STYLE_LABELS.get(style, f"Style-{style}"),
                    "goals_for": goals_for,
                    "goals_against": goals_against,
                    "shots": int(row[f"{prefix}_shots"]),
                    "xg": round(float(row[f"{prefix}_xg"]), 3),
                    "passes": int(row[f"{prefix}_passes"]),
                    "pass_pct": round(float(row[f"{prefix}_pass_pct"]), 1),
                    "offside": int(row[f"{prefix}_offside"]),
                    "fouls": int(row[f"{prefix}_fouls"]),
                    "keeper_near_loss": int(row[f"{prefix}_keeper_near_loss"]),
                    "backpass_alarms": int(row[f"{prefix}_backpass_alarms"]),
                    "max_added_ticks": int(row["max_added_ticks"]),
                },
                "secret": {
                    "seed": seed,
                    "leg_index": swap,
                    "assembly": assembly,
                    "source_file": csv_path.name,
                    "arm_tag": "cand" if true_arm == "A" else "ref",
                    "arm_name": "candidate_arm" if true_arm == "A" else "reference_arm",
                    "internal_id": f"{seed}:{swap}:{arm_label}",
                },
            })
    return entries


def _render_html(clips: Sequence[dict[str, Any]], reviewers: int) -> str:
    rows_html = []
    for c in clips:
        cid = html.escape(str(c["clip_id"]))
        sf = html.escape(str(c["surface"]))
        st = html.escape(str(c["style"]))
        rows_html.append(
            f'<tr data-surface="{sf}">'
            f'<td class="mono">{cid}</td>'
            f'<td>{sf}</td>'
            f'<td>{st}</td>'
            f'<td>{c["goals_for"]} - {c["goals_against"]}</td>'
            f'<td>{c["shots"]} ({c["xg"]:.2f})</td>'
            f'<td>{c["passes"]} ({c["pass_pct"]:.1f}%)</td>'
            f'<td>{c["offside"]} / {c["fouls"]}</td>'
            f'<td>{c["keeper_near_loss"]} / {c["backpass_alarms"]}</td>'
            f'</tr>'
        )

    table_body = "\n".join(rows_html)
    rubric_zh = " / ".join(f"{RUBRIC_LABELS_ZH[d]} (1-5)" for d in RUBRIC_DIMS)
    return f"""<!doctype html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>MatchAI 盲评数据包</title>
<style>
  :root {{
    --bg: #0f1419; --panel: #161d25; --line: #27323f;
    --ink: #e8eef4; --muted: #8fa0b2; --accent: #38bdf8;
  }}
  body {{ margin: 0; font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", sans-serif;
         background: var(--bg); color: var(--ink); padding: 24px; }}
  .card {{ background: var(--panel); border: 1px solid var(--line); border-radius: 10px;
           padding: 18px 20px; margin-bottom: 18px; }}
  h1 {{ margin: 0 0 8px 0; font-size: 20px; }}
  p {{ margin: 6px 0; color: var(--muted); font-size: 13px; }}
  .mono {{ font-family: ui-monospace, SFMono-Regular, Menlo, monospace; color: var(--accent); }}
  table {{ width: 100%; border-collapse: collapse; font-size: 13px; }}
  th, td {{ padding: 8px 10px; border-bottom: 1px solid var(--line); text-align: left; }}
  th {{ color: var(--muted); font-weight: 600; }}
  select {{ background: var(--bg); color: var(--ink); border: 1px solid var(--line);
            border-radius: 6px; padding: 4px 8px; }}
</style>
</head>
<body>
  <div class="card">
    <h1>MatchAI 匿名盲评汇总（S6）</h1>
    <p>片段总数：{len(clips)} | 独立评审人数：{reviewers} | 评分项（5 分制，中位数目标 ≥ 4）：{rubric_zh}</p>
    <p>请在各自对应的 rubric CSV 文件中按 <span class="mono">clip_id</span> 独立填写分数与备注。</p>
    <label>场地筛选：
      <select id="surfFilter" onchange="filterRows()">
        <option value="all">全部</option>
        <option value="dry">dry</option>
        <option value="rain">rain</option>
        <option value="snow">snow</option>
      </select>
    </label>
  </div>
  <div class="card">
    <table id="clipTable">
      <thead>
        <tr>
          <th>clip_id</th><th>场地</th><th>风格</th><th>比分</th>
          <th>射门 (xG)</th><th>传球 (成功率)</th><th>越位/犯规</th><th>门前丢球/倒脚警报</th>
        </tr>
      </thead>
      <tbody>
        {table_body}
      </tbody>
    </table>
  </div>
<script>
function filterRows() {{
  const val = document.getElementById('surfFilter').value;
  document.querySelectorAll('#clipTable tbody tr').forEach(tr => {{
    tr.style.display = (val === 'all' || tr.dataset.surface === val) ? '' : 'none';
  }});
}}
</script>
</body>
</html>
"""


def export_bundle(
    eval_csv: Path,
    out_dir: Path,
    *,
    seed: int = 2027,
    max_pairs: int | None = 6,
    reviewers: int = 3,
) -> dict[str, Any]:
    if reviewers < 3:
        raise ValueError("S6 blind review requires at least 3 independent reviewers")
    out_dir.mkdir(parents=True, exist_ok=True)
    raw_entries = _build_entries_from_eval_csv(eval_csv, max_pairs)
    rng = random.Random(seed)
    rng.shuffle(raw_entries)

    clips: list[dict[str, Any]] = []
    key_map: dict[str, dict[str, Any]] = {}
    for idx, entry in enumerate(raw_entries, start=1):
        clip_id = f"CLIP_{idx:03d}"
        pub = {"clip_id": clip_id}
        pub.update(entry["payload"])
        clips.append(pub)
        key_map[clip_id] = dict(entry["secret"])

    bundle_json = out_dir / "blind_bundle.json"
    bundle_html = out_dir / "blind_bundle.html"
    key_json = out_dir / "blind_key.json"

    bundle_json.write_text(
        json.dumps(
            {
                "bundle_version": 1,
                "rubric_dimensions": list(RUBRIC_DIMS),
                "target_median": 4.0,
                "reviewers": reviewers,
                "clips": clips,
            },
            indent=2,
            ensure_ascii=False,
        )
        + "\n",
        encoding="utf-8",
    )
    bundle_html.write_text(_render_html(clips, reviewers), encoding="utf-8")
    key_json.write_text(
        json.dumps(
            {
                "warning": "RESTRICTED: do NOT share with reviewers until scoring completes.",
                "shuffle_seed": seed,
                "source_csv": str(eval_csv),
                "clips": key_map,
            },
            indent=2,
        )
        + "\n",
        encoding="utf-8",
    )

    rubric_paths: list[str] = []
    for ri in range(1, reviewers + 1):
        rp = out_dir / f"rubric_reviewer_{ri}.csv"
        with rp.open("w", encoding="utf-8", newline="") as fh:
            w = csv.writer(fh)
            w.writerow(["clip_id", "reviewer", *RUBRIC_DIMS, "notes"])
            for c in clips:
                w.writerow([c["clip_id"], f"R{ri}", "", "", "", "", ""])
        rubric_paths.append(str(rp))

    return {
        "bundle_json": str(bundle_json),
        "bundle_html": str(bundle_html),
        "key_json": str(key_json),
        "rubric_csvs": rubric_paths,
        "clip_count": len(clips),
    }


def score_blind_reviews(key_json: Path, rubric_csvs: Sequence[Path], target_median: float = 4.0) -> dict[str, Any]:
    key_data = json.loads(key_json.read_text(encoding="utf-8"))["clips"]
    scores: dict[str, dict[str, list[float]]] = {
        "candidate_arm": {d: [] for d in RUBRIC_DIMS},
        "reference_arm": {d: [] for d in RUBRIC_DIMS},
    }
    for rp in rubric_csvs:
        with rp.open("r", encoding="utf-8") as fh:
            for row in csv.DictReader(fh):
                cid = row["clip_id"]
                if cid not in key_data:
                    continue
                arm = key_data[cid]["arm_name"]
                for d in RUBRIC_DIMS:
                    raw = row.get(d, "").strip()
                    if raw:
                        scores[arm][d].append(float(raw))

    summary: dict[str, Any] = {}
    for arm, dim_map in scores.items():
        all_vals: list[float] = []
        per_dim: dict[str, float | None] = {}
        for d, vals in dim_map.items():
            per_dim[d] = statistics.median(vals) if vals else None
            all_vals.extend(vals)
        med = statistics.median(all_vals) if all_vals else None
        summary[arm] = {"medians": per_dim, "overall_median": med}

    cand_med = summary["candidate_arm"]["overall_median"]
    passed = cand_med is not None and cand_med >= target_median
    return {"target_median": target_median, "passed": passed, "arms": summary}


def main() -> int:
    ap = argparse.ArgumentParser(description="Export anonymized blind-review package (S6-03)")
    sub = ap.add_subparsers(dest="cmd", required=True)

    p_exp = sub.add_parser("export")
    p_exp.add_argument("--eval-csv", type=Path, required=True)
    p_exp.add_argument("--out-dir", type=Path, required=True)
    p_exp.add_argument("--seed", type=int, default=2027)
    p_exp.add_argument("--max-pairs", type=int, default=6)
    p_exp.add_argument("--reviewers", type=int, default=3)

    p_sc = sub.add_parser("score")
    p_sc.add_argument("--key-json", type=Path, required=True)
    p_sc.add_argument("--rubrics", type=Path, nargs="+", required=True)
    p_sc.add_argument("--target-median", type=float, default=4.0)

    args = ap.parse_args()
    if args.cmd == "export":
        res = export_bundle(
            args.eval_csv,
            args.out_dir,
            seed=args.seed,
            max_pairs=args.max_pairs,
            reviewers=args.reviewers,
        )
        print(json.dumps(res, indent=2))
        return 0
    res = score_blind_reviews(args.key_json, args.rubrics, target_median=args.target_median)
    print(json.dumps(res, indent=2))
    return 0 if res["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
