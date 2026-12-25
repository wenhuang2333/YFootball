#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
只为欧战（901/902/903）补写「联赛阶段逐场结果」，不重生成任何既有赛程/结果文件。

背景：`cup_defs.py` 的联赛阶段只落了一张终局积分榜（901/902/903_*_积分榜.csv），
网页端因此无法按比赛日滚动计算小组积分。这里用**现有赛程**的联赛阶段对阵 + 生成时同一
随机通道（`<comp>:lp:<0 基轮次>:<场序>`）重放 `sim_goals`，逐场比分与积分榜严格对账后才写出：

    <comp_id>_<赛事名>_联赛阶段结果.csv   列：比赛日,轮次,主队,客队,比分

为什么不直接跑 `generate_schedules.py`：当前生成器与仓内既有数据已漂移（重跑会改动 12 个
既有文件），会破坏既有存档。本脚本只做「补数据」，不动其它文件。

用法：
    cd new_data/club && python3 generate_lp_results.py
退出码 0 表示三张积分榜逐队对账全部一致。
"""
import collections
import csv
import os
import sys

import cup_defs as cd
from cup_engine import SeededRandom, sim_goals

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "schedule")

EURO = [
    ("901", "欧洲冠军联赛", 8),
    ("902", "欧足联欧洲联赛", 8),
    ("903", "欧足联协会联赛", 6),
]


def read_csv(path):
    with open(path, encoding="utf-8-sig") as f:
        return [r for r in csv.DictReader(f) if r.get("主队")]


def write_csv(path, header, rows):
    with open(path, "w", encoding="utf-8-sig", newline="") as f:
        w = csv.writer(f)
        w.writerow(header)
        w.writerows(rows)


def name_index():
    idx = collections.defaultdict(list)
    for sid, v in cd.CLUBS.items():
        idx[v["cn"]].append(sid)
    # 同名取 id 最小者（现有赛程里 36 队没有重名，保底确定性）
    return {k: sorted(v)[0] for k, v in idx.items()}


def table_of(comp_id, cn):
    path = os.path.join(OUT, f"{comp_id}_{cn}_积分榜.csv")
    out = {}
    with open(path, encoding="utf-8-sig") as f:
        for r in csv.DictReader(f):
            out[r["球队"].strip()] = tuple(int(r[k]) for k in ("场次", "胜", "平", "负", "进球", "失球", "积分"))
    return out


def build(comp_id, cn, rounds_n, names):
    schedule = read_csv(os.path.join(OUT, f"{comp_id}_{cn}_赛程.csv"))
    by_round = collections.defaultdict(list)
    day_of_round = {}
    for r in schedule:
        rn = r["轮次"].strip()
        if not rn.startswith("联赛阶段"):
            continue
        ri = int(rn.split("第")[-1].replace("轮", ""))
        by_round[ri].append((r["主队"].strip(), r["客队"].strip()))
        day_of_round.setdefault(ri, int(r["比赛日"]))

    rows = []
    stats = collections.defaultdict(lambda: [0, 0, 0, 0, 0, 0])
    for ri in range(1, rounds_n + 1):
        for ti, (hn, an) in enumerate(by_round[ri]):
            h, a = names[hn], names[an]
            # simulate() 用 0 基轮次索引生成 seed —— 这是与既有积分榜对上的唯一口径
            gh, ga = sim_goals(SeededRandom(cd.SEED, f"{comp_id}:lp:{ri - 1}:{ti}"),
                               h, a, cd.STRENGTH)
            rows.append([day_of_round[ri], f"联赛阶段第{ri}轮", hn, an, f"{gh}-{ga}"])
            sh, sa = stats[h], stats[a]
            sh[0] += 1
            sa[0] += 1
            sh[4] += gh
            sh[5] += ga
            sa[4] += ga
            sa[5] += gh
            if gh > ga:
                sh[1] += 1
                sa[3] += 1
            elif gh < ga:
                sa[1] += 1
                sh[3] += 1
            else:
                sh[2] += 1
                sa[2] += 1

    target = table_of(comp_id, cn)
    bad = []
    for name, t in target.items():
        s = stats[names[name]]
        calc = (s[0], s[1], s[2], s[3], s[4], s[5], s[1] * 3 + s[2])
        if calc != t:
            bad.append((name, t, calc))
    return rows, bad


def main():
    names = name_index()
    failed = False
    for comp_id, cn, rounds_n in EURO:
        rows, bad = build(comp_id, cn, rounds_n, names)
        if bad:
            failed = True
            print(f"[FAIL] {comp_id} {cn}: {len(bad)} 队与积分榜不一致")
            for name, t, calc in bad[:5]:
                print(f"   {name}: 积分榜 {t} / 重放 {calc}")
            continue
        path = os.path.join(OUT, f"{comp_id}_{cn}_联赛阶段结果.csv")
        write_csv(path, ["比赛日", "轮次", "主队", "客队", "比分"], rows)
        print(f"[OK] {comp_id} {cn}: {len(rows)} 场逐场结果 → {os.path.basename(path)}（36 队对账一致）")
    if failed:
        sys.exit(1)


if __name__ == "__main__":
    main()
