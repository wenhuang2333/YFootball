#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
赛季总日程编排：把联赛与杯赛放到同一条「比赛日」时间轴上，且同一俱乐部同一比赛日绝不双赛。

规则
- 联赛占奇数比赛日（周末）：第 r 轮 → 第 2r-1 比赛日；杯赛占偶数比赛日（周中）。
- 杯赛按「轮次波次」排序（超级杯揭幕 → 欧战联赛阶段/国内杯赛早期轮次交替 → 欧战淘汰赛 → 决赛），
  同一波次内不同赛事若参赛队不重叠则共用同一比赛日（欧战三大杯参赛队互斥，故可同日）。
- 贪心分配：每轮取「不早于本赛事上一轮、且当日无本方球队已排赛」的最早偶数比赛日。
"""
import csv
import os
from collections import defaultdict

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "schedule")


def league_day(round_no):
    """联赛第 r 轮 → 比赛日（奇数）。"""
    return 2 * round_no - 1


# 各赛事的「波次」排布：欧战联赛阶段 8 轮 → 附加赛 → 1/8 → 1/4 → 半决赛 → 决赛
EURO_WAVES = {1: 0, 2: 1, 3: 2, 4: 3, 5: 4, 6: 5, 7: 6, 8: 7,      # 联赛阶段第 1-8 轮
              9: 9, 10: 10,                                          # 附加赛两回合
              11: 12, 12: 13,                                        # 1/8 决赛两回合
              13: 15, 14: 16,                                        # 1/4 决赛两回合
              15: 18, 16: 19,                                        # 半决赛两回合
              17: 21}                                                # 决赛
DOM_WAVE_START = {"911": 2, "912": 1, "921": 2, "941": 2, "951": 2, "931": 3}


def comp_wave(comp_id, round_idx):
    """返回 (wave, 同波次内排序权重)。"""
    if comp_id in ("901", "902", "903"):
        return EURO_WAVES.get(round_idx, round_idx), 0
    if comp_id == "904":
        return -2, 0                     # 欧超杯：赛季揭幕（先于欧战联赛阶段）
    if comp_id in ("913", "942", "932"):
        return -2, 1                     # 各国社区盾/超级杯：同为揭幕战
    if comp_id in ("922", "952"):
        return 10 + round_idx, 2          # 西超杯/意超杯：1 月中
    return DOM_WAVE_START.get(comp_id, 4) + 2 * (round_idx - 1), 1


def build_calendar(comps, league_max_round):
    """comps: 已构建好的 Comp 列表（需有 .id/.rounds/.pool）。返回 (day_map, rows)。"""
    slots = []
    for comp in comps:
        for ri, rd in enumerate(comp.rounds, 1):
            w, ww = comp_wave(comp.id, ri)
            slots.append((w, ww, comp.id, ri, rd.name, set(comp.pool)))
    slots.sort(key=lambda s: (s[0], s[1], s[2], s[3]))
    season_last = max(3, 2 * league_max_round - 1)
    max_wave = max((s[0] for s in slots), default=1)

    def wave_day(w):
        """波次 → 不早于的比赛日（把杯赛波次均匀铺满整个赛季）。"""
        span = max(0, season_last - 4)
        return 2 + 2 * int(round(w * span / (2.0 * max_wave)))
    booked = defaultdict(set)          # day -> 已排赛球队
    last_day = defaultdict(int)        # comp_id -> 本赛事上一轮比赛日
    day_map, rows = {}, []
    for _w, _ww, cid, ri, rname, pool in slots:
        d = max(2, last_day[cid] + 2, wave_day(_w))
        if d % 2:
            d += 1
        while pool & booked[d]:
            d += 2
        booked[d] |= pool
        last_day[cid] = d
        day_map[(cid, ri)] = d
        rows.append([d, cid, rname, len(pool)])
    rows.sort(key=lambda r: (r[0], r[1]))
    return day_map, rows


def write_calendar(day_map, comps, league_names, league_rounds, league_max_round):
    """输出 00_赛季日程总表.csv：比赛日 → 赛事/轮次（联赛与杯赛共用一条时间轴）。"""
    rows = []
    for lid, rounds in league_rounds.items():
        for r in range(1, rounds + 1):
            rows.append([league_day(r), lid, league_names[lid], f"第{r}轮", "联赛（周末）"])
    by_id = {c.id: c for c in comps}
    for (cid, ri), d in day_map.items():
        comp = by_id[cid]
        rows.append([d, cid, comp.cn, comp.rounds[ri - 1].name,
                     "杯赛（周中）" if comp.typ != "超级杯" else "超级杯"])
    rows.sort(key=lambda r: (r[0], str(r[1])))
    with open(os.path.join(OUT, "00_赛季日程总表.csv"), "w", encoding="utf-8-sig", newline="") as f:
        w = csv.writer(f)
        w.writerow(["比赛日", "赛事id", "赛事名称", "轮次", "编排"])
        w.writerows(rows)
    return rows
