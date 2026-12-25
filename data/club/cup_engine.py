#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
杯赛/欧战赛制引擎：按现实赛制生成赛程结构、按球队能力做确定性模拟、输出决赛榜与积分榜。

设计要点
- 数据源：club.csv（球队）+ player.csv（球员 overall/position）→ 俱乐部攻/中/防/门能力代理值。
  能力代理值与后端 SeasonService.fastSimFixture 的期望进球模型同口径（见 sim_goals），
  因此本表模拟出的杯赛结果与游戏内 AI 快速模拟的结果量级一致。
- 确定性：全部随机数来自 SeededRandom(seed, channel)，同参数可完全复现；禁止无种子随机。
- 赛制：见 CUP_DEFS；参赛队按现实规则从各国联赛池中选取，对阵为「符合规则的随机抽签」。
- 输出：<comp_id>_<赛事名>_赛程.csv（结构，含名次占位符）+ _结果.csv（模拟决赛榜/积分榜）。
"""
import csv
import math
import os
from collections import defaultdict

BASE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(BASE, "schedule")
SEASON_NO = 1

# ======================= 确定性随机 =======================


class SeededRandom:
    """xorshift64* —— 跨平台确定性（不依赖 Python 版本内建 random 的实现细节）。"""

    def __init__(self, seed, channel=""):
        h = 0x9E3779B97F4A7C15
        for ch in str(channel):
            h = (h ^ ord(ch)) * 0x100000001B3 & 0xFFFFFFFFFFFFFFFF
        self.s = (h ^ (seed * 0x2545F4914F6CDD1D)) & 0xFFFFFFFFFFFFFFFF or 0x1234567

    def next_u64(self):
        x = self.s
        x ^= x >> 12
        x ^= x << 25 & 0xFFFFFFFFFFFFFFFF
        x ^= x >> 27
        self.s = x & 0xFFFFFFFFFFFFFFFF
        return x * 0x2545F4914F6CDD1D & 0xFFFFFFFFFFFFFFFF

    def next_double(self):
        return (self.next_u64() >> 11) / float(1 << 53)

    def next_int(self, n):
        return int(self.next_double() * n) % n if n > 0 else 0

    def shuffle(self, seq):
        a = list(seq)
        for i in range(len(a) - 1, 0, -1):
            j = self.next_int(i + 1)
            a[i], a[j] = a[j], a[i]
        return a

    def poisson(self, lam):
        """Knuth 抽样（与后端 sampleGoals 同法，截断 8 球）。"""
        l = math.exp(-lam)
        p, k = 1.0, 0
        while True:
            k += 1
            p *= self.next_double()
            if p <= l or k >= 9:
                return k - 1


# ======================= 数据装载 =======================


def read_csv(name):
    with open(os.path.join(BASE, name), encoding="utf-8-sig") as f:
        return [r for r in csv.DictReader(f) if list(r.values())[0].strip()]


def load_clubs():
    """team_id -> {cn, en, league_id}"""
    out = {}
    for r in read_csv("club.csv"):
        out[r["team_id"].strip()] = {
            "cn": r["team_cn"].strip(), "en": r["team_en"].strip(), "league": r["league_id"].strip(),
        }
    return out


ATT_POS = {"CF", "SS", "LWF", "RWF", "LMF", "RMF"}
MID_POS = {"AMF", "CMF", "DMF"}
DEF_POS = {"CB", "LB", "RB"}


def load_strength(clubs):
    """按位置分组取「主力级」球员 overall 均值，得到攻/中/防/门代理能力（0-100）。"""
    squad = defaultdict(list)
    player_csv = os.path.join(BASE, "..", "player", "player.csv")
    with open(player_csv, encoding="utf-8-sig") as f:
        for r in csv.DictReader(f):
            cid = r["club_id"].strip()
            if cid not in clubs:
                continue
            try:
                ovr = float(r["overall"])
            except ValueError:
                continue
            squad[cid].append((r["position"].strip(), ovr))
    strength = {}
    for cid in clubs:
        ps = sorted(squad.get(cid, []), key=lambda x: -x[1])
        if not ps:
            strength[cid] = (60.0, 60.0, 60.0, 60.0, 60.0)
            continue
        att = [v for p, v in ps if p in ATT_POS][:3]
        mid = [v for p, v in ps if p in MID_POS][:4]
        dfn = [v for p, v in ps if p in DEF_POS][:4]
        gks = [v for p, v in ps if p == "GK"][:1]
        mean = lambda xs, d: (sum(xs) / len(xs)) if xs else d
        a, m, d, g = mean(att, 60.0), mean(mid, 60.0), mean(dfn, 60.0), mean(gks, 60.0)
        best11 = [v for _, v in ps[:11]]
        strength[cid] = (a, m, d, g, sum(best11) / len(best11))
    return strength


def overall_of(sid, strength):
    return strength.get(sid, (60, 60, 60, 60, 60))[4]


# ======================= 比赛模拟（与后端 fastSimFixture 同口径） =======================


def clamp_goals(v):
    return max(0.25, min(3.6, v))


CLASS_DIV = 20.0     # 全队综合实力差 → 期望进球修正（数据生成校准：让强队在淘汰赛更少爆冷，
                     # 取值 20 时强强对话/黑马概率与近十年欧战结果分布接近；后端引擎仍用 /55 口径）


def expected_goals(atk, opp_def, opp_gk, home=True, class_diff=0.0):
    base = 1.32 if home else 1.18
    return clamp_goals(base * (1 + (atk - (opp_def + opp_gk) / 2.0) / 55.0 + class_diff / CLASS_DIV))


def sim_goals(rng, sid_h, sid_a, strength, neutral=False):
    ah, mh, dh, gh, oh = strength.get(sid_h, (60, 60, 60, 60, 60))
    aa, ma, da, ga, oa = strength.get(sid_a, (60, 60, 60, 60, 60))
    dq = oh - oa
    eh = expected_goals(ah, da, ga, home=not neutral, class_diff=dq)
    ea = expected_goals(aa, dh, gh, home=neutral, class_diff=-dq)
    return rng.poisson(eh), rng.poisson(ea)


def sim_extra_time(rng, sid_h, sid_a, strength):
    """加时：30 分钟（约 1/3 场）期望进球，双方各半。"""
    ah, _, dh, gh, oh = strength.get(sid_h, (60, 60, 60, 60, 60))
    aa, _, da, ga, oa = strength.get(sid_a, (60, 60, 60, 60, 60))
    eh = expected_goals(ah, da, ga, home=True, class_diff=oh - oa) * 0.33
    ea = expected_goals(aa, dh, gh, home=False, class_diff=oa - oh) * 0.33
    return rng.poisson(eh), rng.poisson(ea)


def sim_penalties(rng, sid_h, sid_a, strength):
    """点球决胜：能力略高者胜率略高（55% ~ 70%）。"""
    oh, oa = overall_of(sid_h, strength), overall_of(sid_a, strength)
    p = 0.5 + max(-0.18, min(0.18, (oh - oa) / 120.0))
    return rng.next_double() < p


def sim_knockout_single(rng, sid_h, sid_a, strength, neutral=False, straight_pens=False):
    """单场淘汰：90 分钟 → 加时 → 点球；straight_pens=True 时 90 分钟平局直接点球（无加时）。"""
    gh, ga = sim_goals(rng, sid_h, sid_a, strength, neutral=neutral)
    note = "单场决胜"
    if gh == ga:
        if straight_pens:       # 欧洲超级杯/社区盾/法超杯/德超杯/意超杯：无加时
            note = "点球决胜"
            win_h = sim_penalties(rng, sid_h, sid_a, strength)
            return gh, ga, (sid_h if win_h else sid_a), note
        xh, xa = sim_extra_time(rng, sid_h, sid_a, strength)
        gh, ga = gh + xh, ga + xa
        note = "加时"
        if gh == ga:
            note = "点球决胜"
            win_h = sim_penalties(rng, sid_h, sid_a, strength)
            return gh, ga, (sid_h if win_h else sid_a), note
    return gh, ga, (sid_h if gh > ga else sid_a), note


def sim_tie_two_legs(rng, sid_h1, sid_a1, strength):
    """两回合淘汰（第一回合 sid_h1 主场）：总比分 → 加时 → 点球。返回两回合比分与晋级者。"""
    g1h, g1a = sim_goals(rng, sid_h1, sid_a1, strength)
    g2h, g2a = sim_goals(rng, sid_a1, sid_h1, strength)
    agg_h = g1h + g2a      # sid_h1 两回合总进球
    agg_a = g1a + g2h
    note = "两回合"
    if agg_h == agg_a:
        xh, xa = sim_extra_time(rng, sid_a1, sid_h1, strength)   # 次回合主队为 sid_a1
        g2h, g2a = g2h + xh, g2a + xa
        agg_h, agg_a = g1h + g2a, g1a + g2h
        note = "两回合+加时"
        if agg_h == agg_a:
            note = "两回合+点球"
            win_h = sim_penalties(rng, sid_h1, sid_a1, strength)
            return (g1h, g1a), (g2h, g2a), (sid_h1 if win_h else sid_a1), note
    return (g1h, g1a), (g2h, g2a), (sid_h1 if agg_h > agg_a else sid_a1), note


# ======================= 循环赛工具（与 generate_schedules.py 同源） =======================


def single_rr(n):
    arr = list(range(n)) + ([None] if n % 2 else [])
    m = len(arr)
    rounds, byes = [], []
    for r in range(m - 1):
        rot = arr[1:]
        rot = rot[r:] + rot[:r]
        seq = [arr[0]] + rot
        pairs, bye = [], None
        for i in range(m // 2):
            a, b = seq[i], seq[m - 1 - i]
            if a is None:
                bye = b
            elif b is None:
                bye = a
            else:
                pairs.append((a, b))
        rounds.append(pairs)
        byes.append(bye)
    return rounds, byes


def parity_orient(pairs_list):
    out = []
    for pairs in pairs_list:
        row = []
        for a, b in pairs:
            lo, hi = (a, b) if a < b else (b, a)
            row.append((lo, hi) if (lo + hi) % 2 == 1 else (hi, lo))
        out.append(row)
    return out


def group_table(matches):
    """matches: [(sid_h, sid_a, gh, ga)] → 积分榜行列表（按现实排序规则）。"""
    t = {}
    for h, a, gh, ga in matches:
        for s in (h, a):
            t.setdefault(s, dict(p=0, w=0, d=0, l=0, gf=0, ga=0, pts=0))
        t[h]["p"] += 1
        t[a]["p"] += 1
        t[h]["gf"] += gh
        t[h]["ga"] += ga
        t[a]["gf"] += ga
        t[a]["ga"] += gh
        if gh > ga:
            t[h]["w"] += 1
            t[h]["pts"] += 3
            t[a]["l"] += 1
        elif gh < ga:
            t[a]["w"] += 1
            t[a]["pts"] += 3
            t[h]["l"] += 1
        else:
            t[h]["d"] += 1
            t[a]["d"] += 1
            t[h]["pts"] += 1
            t[a]["pts"] += 1
    rows = []
    for sid, v in t.items():
        rows.append(dict(sid=sid, p=v["p"], w=v["w"], d=v["d"], l=v["l"], gf=v["gf"], ga=v["ga"],
                         gd=v["gf"] - v["ga"], pts=v["pts"]))
    rows.sort(key=lambda r: (-r["pts"], -r["gd"], -r["gf"], r["sid"]))
    for i, r in enumerate(rows, 1):
        r["rank"] = i
    return rows


def write_csv(path, header, rows):
    with open(path, "w", encoding="utf-8-sig", newline="") as f:
        w = csv.writer(f)
        w.writerow(header)
        w.writerows(rows)
