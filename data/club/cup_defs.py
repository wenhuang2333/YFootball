#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
杯赛赛制定义与生成：按现实赛制为五大联赛（含德国）+ 欧战生成赛程与模拟结果。

赛制来源：2025/26 赛季现行规则（欧冠/欧联/欧协联 36 队联赛阶段 8 轮 + 附加赛两回合 + 淘汰赛；
各国国内杯赛按现实轮次结构；超级杯按现实参赛资格）。参赛队从 club.csv 的联赛池中按规则选取，
对阵为「符合规则的随机抽签」；找不到现实数据的赛事（如德国杯缺德甲球队）按说明用欧洲合集补足。

输出（写入 schedule/）：
- <id>_<赛事名>_赛程.csv  结构（含名次/胜者占位符）
- <id>_<赛事名>_结果.csv  模拟结果（决赛榜 / 联赛阶段积分榜）
- cup.csv                杯赛登记表（赛事 id / 类型 / 赛制 / 参赛队 / 比赛日 / 文件）
"""
import csv
import os
from collections import defaultdict

import season_calendar
from cup_engine import (OUT, SEASON_NO, SeededRandom, load_clubs, load_strength, read_csv,
                        sim_goals, sim_knockout_single, sim_tie_two_legs, group_table, write_csv,
                        single_rr, parity_orient)

CLUBS = load_clubs()
STRENGTH = load_strength(CLUBS)
SEED = 20262027          # 赛季种子（固定 → 完全可复现）

# 联赛池：现实里的「顶级/次级」划分（游戏内数据）
POOLS = {
    "ENG1": "113", "ENG2": "337",
    "ESP1": "119", "ESP2": "340",
    "ITA1": "116", "ITA2": "346",
    "FRA1": "122", "FRA2": "343",
    "EUR": "65542",       # 欧洲「其它」合集（含未授权德甲等）
}
COUNTRY = {"ENG1": "英格兰", "ENG2": "英格兰", "ESP1": "西班牙", "ESP2": "西班牙",
           "ITA1": "意大利", "ITA2": "意大利", "FRA1": "法国", "FRA2": "法国",
           "EUR": "欧洲"}
# 同国回避用：联赛 id → 国家代码
LEAGUE_COUNTRY = {"113": "ENG", "337": "ENG", "119": "ESP", "340": "ESP", "116": "ITA", "346": "ITA",
                  "122": "FRA", "343": "FRA", "125": "NED", "128": "POR", "476": "TUR", "566": "BEL",
                  "518": "SCO", "473": "SUI", "549": "DEN", "65542": "OTH"}

# 欧战名额（按 2025/26 现实名额；德国因数据缺失由欧洲合集补足）
UEFA_QUOTA = [
    ("113", 4, 2, 1), ("119", 4, 2, 1), ("116", 4, 2, 1), ("122", 3, 2, 1),
    ("125", 2, 1, 1), ("128", 2, 1, 1), ("476", 2, 1, 1), ("566", 1, 1, 1),
    ("518", 1, 1, 1), ("473", 1, 1, 1), ("549", 1, 1, 1),
]


def pool_ids(key, order=None):
    lid = POOLS[key]
    ids = [t for t, v in CLUBS.items() if v["league"] == lid]
    ids.sort(key=lambda t: (-STRENGTH[t][4], t))
    return ids


def name_of(sid):
    return CLUBS[sid]["cn"] if sid in CLUBS else str(sid)


# ======================= 结构描述 =======================


class Tie:
    """一场对阵：h/a 可以是球队 id（str）或占位符 token（'W:<round>:<idx>' / 'R:<comp>:<n>'）。"""

    def __init__(self, h, a, note="", legs=1, neutral=False, straight_pens=False):
        self.h, self.a, self.note, self.legs, self.neutral = h, a, note, legs, neutral
        self.straight_pens = straight_pens      # 90 分钟平局直接点球（无加时）
        self.winner = None
        self.linked = None      # 两回合的另一回合（共用结果）
        self.result = None      # (gh, ga, note) 或 ((g1h,g1a),(g2h,g2a),note) 或 "轮空"

    def label_h(self, ctx):
        return ctx.label(self.h)

    def label_a(self, ctx):
        return ctx.label(self.a)


class Round:
    def __init__(self, name, md, ties, note="", stage=""):
        self.name, self.md, self.ties, self.note, self.stage = name, md, ties, note, stage


class Comp:
    def __init__(self, cid, cn, en, country, typ, teams, desc, rounds, lp_table=None, window=""):
        self.id, self.cn, self.en, self.country, self.typ = cid, cn, en, country, typ
        self.teams, self.desc, self.rounds, self.lp_table = teams, desc, rounds, lp_table
        self.window = window
        self.md_count = max([r.md for r in rounds], default=0)


class Ctx:
    """占位符渲染与解析上下文。"""

    def __init__(self, comp):
        self.comp = comp
        self.winners = {}     # (round_index, tie_index) -> sid
        self.losers = {}
        self.ranks = {}       # rank token -> sid

    def label(self, tok):
        if isinstance(tok, str) and tok.startswith("W:"):
            _, r, i = tok.split(":")
            r, i = int(r), int(i)
            if (r, i) in self.winners:
                return name_of(self.winners[(r, i)])
            return f"{self.comp.rounds[r].name}第{i + 1}场胜者"
        if isinstance(tok, str) and tok.startswith("L:"):
            _, r, i = tok.split(":")
            r, i = int(r), int(i)
            if (r, i) in self.losers:
                return name_of(self.losers[(r, i)])
            return f"{self.comp.rounds[r].name}第{i + 1}场负者"
        if isinstance(tok, str) and tok.startswith("R:"):
            return tok.split(":", 2)[2]
        return name_of(tok)

    def resolve(self, tok):
        if isinstance(tok, str) and tok.startswith("W:"):
            _, r, i = tok.split(":")
            return self.winners[(int(r), int(i))]
        if isinstance(tok, str) and tok.startswith("L:"):
            _, r, i = tok.split(":")
            return self.losers[(int(r), int(i))]
        if isinstance(tok, str) and tok.startswith("R:"):
            return self.ranks[tok]
        return tok


# ======================= 抽签工具 =======================


def draw_pairs(rng, teams, avoid_same_country=False, avoid=None):
    """随机抽签配对；avoid_same_country 时尽量避免同国对阵（重试若干次）。"""
    best, best_bad = None, 10 ** 9
    for _ in range(60):
        t = rng.shuffle(teams)
        pairs = [(t[i], t[i + 1]) for i in range(0, len(t) - 1, 2)]
        bad = 0
        if avoid_same_country:
            for h, a in pairs:
                if LEAGUE_COUNTRY.get(CLUBS.get(h, {}).get("league", ""), h) == \
                   LEAGUE_COUNTRY.get(CLUBS.get(a, {}).get("league", ""), a):
                    bad += 1
        if avoid:
            bad += sum(1 for h, a in pairs if (h, a) in avoid or (a, h) in avoid)
        if bad < best_bad:
            best, best_bad = pairs, bad
        if bad == 0:
            break
    return best


def home_away_by_seed(pairs, rng):
    """首回合主场：按能力弱者在先（现实里低级别球队主场）——用能力排名决定。"""
    out = []
    for h, a in pairs:
        if STRENGTH.get(h, (0, 0, 0, 0, 0))[4] <= STRENGTH.get(a, (0, 0, 0, 0, 0))[4]:
            out.append((h, a))
        else:
            out.append((a, h))
    return out


# ======================= 联赛阶段（欧冠/欧联/欧协联） =======================


def _cc(t):
    return LEAGUE_COUNTRY.get(CLUBS[t]["league"], t)


def _self_conf(cyc):
    return sum(1 for i in range(len(cyc)) if _cc(cyc[i]) == _cc(cyc[(i + 1) % len(cyc)]))


def _pair_conf(a, b):
    """二部环 (a_i-b_i, a_i-b_{i+1}) 的同国对阵数。"""
    n = len(a)
    return sum(1 for i in range(n)
               if _cc(a[i]) == _cc(b[i]) or _cc(a[i]) == _cc(b[(i + 1) % n]))


def _repair(seq, score, rng, iters=6000):
    """随机交换爬山：在排列空间里最小化同国对阵数（欧冠抽签同国回避规则）。"""
    cur = list(seq)
    cs = score(cur)
    best, bs = list(cur), cs
    for _ in range(iters):
        if bs == 0:
            break
        i, j = rng.next_int(len(cur)), rng.next_int(len(cur))
        cur[i], cur[j] = cur[j], cur[i]
        ns = score(cur)
        if ns <= cs:
            cs = ns
        else:
            cur[i], cur[j] = cur[j], cur[i]
        if cs < bs:
            best, bs = list(cur), cs
    return best, bs


def build_league_phase(ids, seed_channel, rounds=8, pot_count=4):
    """36 队 4 档各 9 队：每队与每档 2 队交手（1 主 1 客），同国回避，8 个比赛日。

    构造（保证 4 主 4 客，无需搜索）：
    - 同档：档内球队成一环，环上边顺向定向 → 每队 1 主 1 客；
    - 跨档：档 p、q 组成二部环 (a_i-b_i, a_i-b_{i+1})，两条边反向定向 → 每队 1 主 1 客。
    同国回避（欧冠抽签规则）用「随机交换爬山」在档内与跨档排列上求解，先固定低档再逐档求解。
    最后对 8-正则图做 1-因子分解得到 8 个比赛日。
    """
    assert len(ids) % pot_count == 0
    per = len(ids) // pot_count
    rng = SeededRandom(SEED, seed_channel + ":lp")
    pots = [rng.shuffle(ids[i * per:(i + 1) * per]) for i in range(pot_count)]
    fixed, total_conf = [], 0
    for qi in range(pot_count):
        r2 = SeededRandom(SEED + qi * 977, seed_channel + f":pot{qi}")
        if qi == 0:
            cand, c = _repair(pots[0], _self_conf, r2)
        else:
            def score(seq, fixed=fixed, qi=qi):
                return _self_conf(seq) + sum(_pair_conf(f, seq) for f in fixed)
            cand, c = _repair(pots[qi], score, r2)
        fixed.append(cand)
        total_conf += c if qi == 0 else c - sum(_pair_conf(f, cand) for f in fixed[:-1])
    # 组装边（含主客定向：pair 中前者主场）
    edges, orient = [], {}
    for pi in range(pot_count):
        cyc = fixed[pi]
        for i in range(per):
            h, a = cyc[i], cyc[(i + 1) % per]
            edges.append((h, a))
            orient[(h, a)] = True
    for pi in range(pot_count):
        for qi in range(pi + 1, pot_count):
            a, b = fixed[pi], fixed[qi]
            for i in range(per):
                edges.append((a[i], b[i]))                   # a_i 主场
                orient[(a[i], b[i])] = True
                edges.append((b[(i + 1) % per], a[i]))       # b_{i+1} 主场
                orient[(b[(i + 1) % per], a[i])] = True
    deg = defaultdict(int)
    for u, v in edges:
        deg[u] += 1
        deg[v] += 1
    assert len(edges) == len(ids) * rounds // 2 and set(deg.values()) == {rounds}, "联赛阶段边构造异常"
    sched = factorize(edges, rounds, SeededRandom(SEED, seed_channel + ":sch"))
    if sched is None:
        raise RuntimeError("联赛阶段赛程分解失败：" + seed_channel)
    out = []
    for row in sched:
        fixed_row = []
        for u, v in row:
            if (u, v) in orient:
                fixed_row.append((u, v))
            elif (v, u) in orient:
                fixed_row.append((v, u))
            else:
                raise RuntimeError("主客定向缺失")
        out.append(fixed_row)
    return out, total_conf


def perfect_matching(rem, rng, node_limit=400000):
    """随机 DFS 求完美匹配（最少候选顶点优先 + 随机邻居顺序 + 节点上限）。"""
    verts = set(rem)
    match, nodes = {}, [0]

    def dfs():
        if not verts:
            return True
        if nodes[0] > node_limit:
            return None
        nodes[0] += 1
        u = min(verts, key=lambda x: (len(rem[x] & verts), rng.next_double()))
        cands = list(rem[u] & verts)
        rng.shuffle(cands)
        verts.discard(u)
        for v in cands:
            if v not in verts:
                continue
            verts.discard(v)
            match[u], match[v] = v, u
            r = dfs()
            if r:
                return True
            if r is None:
                return None
            del match[u], match[v]
            verts.add(v)
        verts.add(u)
        return False

    if dfs() is True:
        return match
    return None


def build_league_phase_six(ids, seed_channel):
    """欧协联联赛阶段：36 队 6 档 × 6 队，每队每档 1 对手（共 6 场、3 主 3 客），同国回避，6 个比赛日。

    档对 1-2 / 3-4 / 5-6 内各 1 主 1 客（与 2025/26 欧协联赛制一致）；主客与同国回避用随机交换爬山求解。
    """
    per, pots_n = 6, 6
    assert len(ids) == per * pots_n
    for attempt in range(200):
        rng = SeededRandom(SEED + attempt, seed_channel + ":lp6")
        pots = [rng.shuffle(ids[i * per:(i + 1) * per]) for i in range(pots_n)]
        # 对手结构：档内 1 个（完美匹配）+ 每两个档之间 1 个（二部完美匹配）
        edges = []
        for p in range(pots_n):
            for i in range(per // 2):
                edges.append((pots[p][i], pots[p][per - 1 - i]))
        for p in range(pots_n):
            for q in range(p + 1, pots_n):
                for i in range(per):
                    edges.append((pots[p][i], pots[q][i]))
        # 同国回避：随机交换爬山
        def conf(pl):
            bad = 0
            for p in range(pots_n):
                for i in range(per // 2):
                    if _cc(pl[p][i]) == _cc(pl[p][per - 1 - i]):
                        bad += 1
            for p in range(pots_n):
                for q in range(p + 1, pots_n):
                    for i in range(per):
                        if _cc(pl[p][i]) == _cc(pl[q][i]):
                            bad += 1
            return bad
        best, bs = [list(x) for x in pots], conf(pots)
        cur, cs = [list(x) for x in pots], bs
        for _ in range(8000):
            if bs == 0:
                break
            p = rng.next_int(pots_n)
            i, j = rng.next_int(per), rng.next_int(per)
            cur[p][i], cur[p][j] = cur[p][j], cur[p][i]
            ns = conf(cur)
            if ns <= cs:
                cs = ns
            else:
                cur[p][i], cur[p][j] = cur[p][j], cur[p][i]
            if cs < bs:
                best, bs = [list(x) for x in cur], cs
        if bs:
            continue
        pots = best
        edges = []
        for p in range(pots_n):
            for i in range(per // 2):
                edges.append((pots[p][i], pots[p][per - 1 - i]))
        for p in range(pots_n):
            for q in range(p + 1, pots_n):
                for i in range(per):
                    edges.append((pots[p][i], pots[q][i]))
        # 主客定向：每队 3 主 3 客，且档对 (1,2)/(3,4)/(5,6) 内各 1 主 1 客
        pairs = [(0, 1), (2, 3), (4, 5)]
        pot_of = {}
        for pi, pl in enumerate(pots):
            for t in pl:
                pot_of[t] = pi
        orient = {}
        for u, v in edges:
            orient[(u, v)] = True          # 初值：先到先主
        def score_orient(or_):
            home = defaultdict(int)
            cons = defaultdict(int)
            for (u, v), hv in or_.items():
                h = u if hv else v
                home[h] += 1
            bad = sum(abs(home[t] - 3) for t in ids)
            for a, b in pairs:
                grp = defaultdict(int)
                for (u, v), hv in or_.items():
                    pu, pv = pot_of[u], pot_of[v]
                    for t, other in ((u, v), (v, u)):
                        pt, po = pot_of[t], pot_of[other]
                        if (pt in (a, b)) and (po in (a, b)) and pt != po or \
                           (pt in (a, b) and po == (b if pt == a else a)):
                            pass
                    # 档对内的约束：对每支球队，其与 a/b 两档的两场比赛必须 1 主 1 客
                for t in ids:
                    if pot_of[t] not in (a, b):
                        pass
                # 直接按「球队 → 档对内的两场」统计
                for t in ids:
                    cnt_home = 0
                    n = 0
                    for (u, v), hv in or_.items():
                        if t not in (u, v):
                            continue
                        o = v if u == t else u
                        if pot_of[o] in (a, b) and pot_of[t] not in (a, b):
                            n += 1
                            cnt_home += 1 if (hv and u == t) or (not hv and v == t) else 0
                        elif pot_of[t] in (a, b) and pot_of[o] in (a, b):
                            n += 1
                            cnt_home += 1 if (hv and u == t) or (not hv and v == t) else 0
                    if n == 2 and cnt_home != 1:
                        bad += 1
            return bad
        best_o, bs_o = dict(orient), score_orient(orient)
        keys = list(orient.keys())
        for _ in range(20000):
            if bs_o == 0:
                break
            k = keys[rng.next_int(len(keys))]
            orient[k] = not orient[k]
            ns = score_orient(orient)
            if ns <= bs_o:
                bs_o = ns
            else:
                orient[k] = not orient[k]
            if bs_o < bs_o + 1 and ns < bs_o:
                pass
        if bs_o > 0:
            continue
        # 组装有向边并按 6-正则图分解为 6 个比赛日
        directed = []
        for (u, v), hv in orient.items():
            directed.append((u, v) if hv else (v, u))
        sched = factorize(directed, 6, SeededRandom(SEED + attempt, seed_channel + ":sch6"))
        if sched is None:
            continue
        om = {(u, v): True for (u, v) in directed}
        out = []
        for row in sched:
            r2 = []
            for u, v in row:
                if (u, v) in om:
                    r2.append((u, v))
                elif (v, u) in om:
                    r2.append((v, u))
                else:
                    raise RuntimeError("欧协联主客定向缺失")
            out.append(r2)
        return out, 0
    raise RuntimeError("欧协联联赛阶段抽签失败：" + seed_channel)


def factorize(edges, rounds, rng, attempts=40):
    """把 rounds-正则图分解为 rounds 个完美匹配（= 每个比赛日每队踢一场）。"""
    adj = defaultdict(set)
    for u, v in edges:
        adj[u].add(v)
        adj[v].add(u)
    for _ in range(attempts):
        rem = {k: set(v) for k, v in adj.items()}
        out, ok = [], True
        for _r in range(rounds):
            m = perfect_matching(rem, rng)
            if not m:
                ok = False
                break
            row = [(u, v) for u, v in m.items() if u < v]
            out.append(row)
            for u, v in m.items():
                rem[u].discard(v)
        if ok and all(not s for s in rem.values()):
            return out
    return None


# ======================= 淘汰赛生成 =======================


def build_ko_rounds(round_specs, ctx, seed_channel):
    """round_specs: [dict(name, md, new=[(pool_key, count|'all', order)], carry=True/False,
                        legs=1, neutral=False, note='')]
    逐轮生成对阵：carry=True 时带入上一轮胜者；参赛队数为奇数时抽签产生 1 个轮空。"""
    rounds = []
    carry = []          # 上一轮胜者 token 列表
    for ri, spec in enumerate(round_specs):
        entrants = []
        if spec.get("carry", True) and ri > 0:
            entrants += [f"W:{ri - 1}:{i}" for i in range(len(rounds[-1].ties))]
        for pool_key, cnt, order in spec.get("new", []):
            ids = pool_ids(pool_key)
            if order == "weak":
                ids = ids[::-1]
            if cnt != "all":
                ids = ids[:cnt]
            entrants += ids
        if spec.get("extra"):
            entrants += spec["extra"]
        rng = SeededRandom(SEED, f"{seed_channel}:ko{ri}")
        bye = None
        if len(entrants) % 2 == 1:
            # 轮空：从「种子」里抽（能力最强者先轮空，现实中种子队受保护）
            seeded = sorted(entrants, key=lambda t: -STRENGTH.get(t, (0, 0, 0, 0, 0))[4]) \
                if not any(isinstance(t, str) and ":" in str(t) for t in entrants) else entrants
            bye = seeded[0]
            entrants = [t for t in entrants if t is not bye]
        pairs = draw_pairs(rng, entrants,
                           avoid_same_country=spec.get("avoid_same_country", False))
        pairs = home_away_by_seed(pairs, rng)
        ties = []
        for k, (h, a) in enumerate(pairs):
            note = spec.get("note", "")
            if spec.get("home_first_leg", False):
                note = (note + "；两回合" if note else "两回合")
            ties.append(Tie(h, a, note=note, legs=spec.get("legs", 1), neutral=spec.get("neutral", False)))
        if bye is not None:
            ties.append(Tie(bye, "BYE", note="轮空（抽签产生）"))
        rounds.append(Round(spec["name"], spec["md"], ties, note=spec.get("round_note", ""),
                            stage=spec.get("stage", "")))
    return rounds


# ======================= 杯赛登记表 =======================


def cup_defs():
    """返回 [(comp_id, cn, en, country, typ, desc, window, builder_fn)]"""
    D = []
    # ---------------- 欧战：36 队联赛阶段 8 轮 + 附加赛两回合 + 淘汰赛两回合 + 决赛 ----------------
    for cid, cn, en, qual in [
        ("901", "欧洲冠军联赛", "UEFA Champions League", "UCL"),
        ("902", "欧足联欧洲联赛", "UEFA Europa League", "UEL"),
        ("903", "欧足联协会联赛", "UEFA Conference League", "UECL"),
    ]:
        D.append((cid, cn, en, "欧洲", "洲际俱乐部杯赛",
                  "36队联赛阶段8轮（每队4主4客、4档各2队、同国回避）：排名1-8直接进1/8决赛，"
                  "9-24名打淘汰赛附加赛（两回合）；1/8决赛/1/4决赛/半决赛均两回合，决赛单场中立场，"
                  "共17个比赛日（2024/25起欧战新赛制）",
                  "联赛阶段第1-8轮：9月-1月周中；附加赛：2月；1/8-半决赛：3-5月；决赛：5月底",
                  ("league_phase", qual)))
    # ---------------- 欧洲超级杯 ----------------
    D.append(("904", "欧洲超级杯", "UEFA Super Cup", "欧洲", "洲际俱乐部杯赛",
              "欧冠冠军 vs 欧联杯冠军，单场决胜（中立场，平局加时/点球），1 个比赛日",
              "赛季揭幕战（8月中）", ("super_uefa", None)))
    # ---------------- 英格兰 ----------------
    D.append(("911", "英格兰足总杯", "FA Cup", "英格兰", "国内杯赛",
              "44队单场淘汰：英冠(24队)第1轮进入 → 第2轮英超(20队)加入（32队）→ 第3/4轮 → "
              "半决赛/决赛中立场单场决胜（平局加时/点球，重赛已取消），共6轮6个比赛日",
              "第1轮11月；第2轮1月；第3轮1月底；第4轮2月；半决赛3月；决赛5月中",
              ("ko", "ENG")))
    D.append(("912", "英格兰联赛杯", "EFL Cup", "英格兰", "国内杯赛",
              "44队单场淘汰：英冠(24队)第1轮进入 → 第2轮英超(20队)加入（32队）→ 第3/4轮 → "
              "半决赛两回合 → 决赛中立场单场，共6轮7个比赛日",
              "第1轮8月；第2轮8月底；第3/4轮9-10月；半决赛1月；决赛3月中",
              ("ko", "ENG_CUP")))
    D.append(("913", "英格兰社区盾", "FA Community Shield", "英格兰", "超级杯",
              "英超冠军 vs 足总杯冠军，单场决胜（中立场，平局直接点球），1 个比赛日",
              "赛季揭幕战（8月初）", ("super_dom", "ENG")))
    # ---------------- 西班牙 ----------------
    D.append(("921", "西班牙国王杯", "Copa del Rey", "西班牙", "国内杯赛",
              "42队单场淘汰：西乙(22队)预选轮进入 → 西甲(20队)第2轮加入（31队+1轮空=32）→ "
              "1/8决赛/1/4决赛 → 半决赛两回合 → 决赛中立场单场，共6轮7个比赛日",
              "预选轮10月；第2轮11月；1/8决赛1月；1/4决赛2月；半决赛3-4月；决赛4月底",
              ("ko", "ESP")))
    D.append(("922", "西班牙超级杯", "Supercopa de España", "西班牙", "超级杯",
              "4队：西甲冠军/亚军 + 国王杯冠军/亚军，半决赛+决赛单场（中立场），共2个比赛日",
              "1月中（海外中立场）", ("super_four", "ESP")))
    # ---------------- 德国（游戏内无德甲数据，按说明用欧洲合集补足） ----------------
    D.append(("931", "德国杯", "DFB-Pokal", "德国", "国内杯赛",
              "32队单场淘汰（游戏数据仅 3 支德国球队：勒沃库森/多特蒙德/法兰克福，"
              "按「找不到数据就随机」用欧洲合集 65542 补足至 32 队）：第1轮/第2轮/1/4决赛/"
              "半决赛/决赛单场，共5轮5个比赛日（现实为 64 队 6 轮，此处按可用球队缩编）",
              "第1轮8月；第2轮10月；1/4决赛12月；半决赛2月；决赛5月（柏林）",
              ("ko", "GER")))
    D.append(("932", "德国超级杯", "DFL-Supercup", "德国", "超级杯",
              "德国杯冠军 vs 德国排名最高球队（游戏内无德甲，取欧洲合集德国球队能力最强者），"
              "单场决胜，1 个比赛日",
              "赛季揭幕战（8月中）", ("super_dom", "GER")))
    # ---------------- 法国 ----------------
    D.append(("941", "法国杯", "Coupe de France", "法国", "国内杯赛",
              "36队单场淘汰：法乙(18队)第1轮进入 → 法甲(18队)第2轮加入（27队+1轮空）→ "
              "第3轮/1/4决赛 → 半决赛 → 决赛中立场单场（全程单场、平局加时/点球），共6轮6个比赛日",
              "第1轮11月；第2轮12月；第3轮1月；1/4决赛2月；半决赛3月；决赛5月底",
              ("ko", "FRA")))
    D.append(("942", "法国超级杯", "Trophée des Champions", "法国", "超级杯",
              "法甲冠军 vs 法国杯冠军，单场决胜（多在中立/海外场地），1 个比赛日",
              "赛季揭幕战（8月初）", ("super_dom", "FRA")))
    # ---------------- 意大利（五大联赛补齐） ----------------
    D.append(("951", "意大利杯", "Coppa Italia", "意大利", "国内杯赛",
              "40队：意乙(20队)预选轮进入 → 第一轮加入 12 支意甲 → 1/8决赛加入 5 支意甲种子 → "
              "1/4决赛 → 半决赛两回合 → 决赛单场，共6轮7个比赛日（现实为 40 队结构，"
              "此处按 16 强种子口径缩编）",
              "预选轮8月；第一轮8月底；1/8决赛12月；1/4决赛1月；半决赛2-3月；决赛5月",
              ("ko", "ITA")))
    D.append(("952", "意大利超级杯", "Supercoppa Italiana", "意大利", "超级杯",
              "4队：意甲冠军/亚军 + 意大利杯冠军/亚军，半决赛+决赛单场（中立场），共2个比赛日",
              "1月中（海外中立场）", ("super_four", "ITA")))
    return D


# ======================= 参赛池与上一赛季 =======================


def pool_by_league(lid):
    ids = [t for t, v in CLUBS.items() if v["league"] == lid]
    ids.sort(key=lambda t: (-STRENGTH[t][4], t))
    return ids


def league_pools():
    """club.csv 中所有真实联赛池（排除「其它」合集）。"""
    out = defaultdict(list)
    for t, v in CLUBS.items():
        if v["league"] in ("65542", "65550", "65543"):
            continue
        out[v["league"]].append(t)
    return {k: sorted(v, key=lambda t: (-STRENGTH[t][4], t)) for k, v in out.items()}


def sim_match_rng(channel):
    return SeededRandom(SEED, channel)


def sim_league_table(ids, channel):
    """双循环联赛模拟 → 积分榜（random 抽签符合规则）。"""
    rng = SeededRandom(SEED, channel + ":draw")
    order = rng.shuffle(ids)
    n = len(order)
    if n < 4:
        return []
    rounds, _ = single_rr(n)
    matches = []
    for ri, pairs in enumerate(parity_orient(rounds)):
        for a, b in pairs:
            h, aw = order[a], order[b]
            gh, ga = sim_goals(SeededRandom(SEED, f"{channel}:m{ri}:{h}:{aw}"), h, aw, STRENGTH)
            matches.append((h, aw, gh, ga))
    return group_table(matches)


MAX_PER_COUNTRY = 4


def _fill_quota(pool, used, need):
    """补足 36 队：同国最多 MAX_PER_COUNTRY（与欧战同国回避抽签相容），按能力优先。"""
    cnt = defaultdict(int)
    for t in pool:
        cnt[LEAGUE_COUNTRY.get(CLUBS[t]["league"], "OTH")] += 1
    rest = [t for t in CLUBS if t not in used]
    rest.sort(key=lambda t: (-STRENGTH[t][4], t))
    for t in rest:
        if len(pool) >= need:
            break
        cc = LEAGUE_COUNTRY.get(CLUBS[t]["league"], "OTH")
        if cc == "OTH" or cnt[cc] >= MAX_PER_COUNTRY:
            continue
        pool.append(t)
        used.add(t)
        cnt[cc] += 1
    if len(pool) < need:      # 兜底：仍有缺口时放宽国家上限
        for t in rest:
            if len(pool) >= need:
                break
            if t in used:
                continue
            pool.append(t)
            used.add(t)
    return pool


def strength_qualifiers(which, used=None):
    """首赛季（无历史成绩）按能力分配欧战名额。"""
    need, idx = 36, {"UCL": 0, "UEL": 1, "UECL": 2}[which]
    used = set(used or [])
    pool = []
    for lid, u, e, c in UEFA_QUOTA:
        take = (u, e, c)[idx]
        for t in pool_by_league(lid):
            if take <= 0:
                break
            if t in used:
                continue
            pool.append(t)
            used.add(t)
            take -= 1
    return _fill_quota(pool, used, need)[:need]


def season_qualifiers(prior_tables, which, used=None):
    """按上一赛季联赛名次分配欧战名额（现实口径：联赛名次 + 杯赛冠军）。"""
    need, idx = 36, {"UCL": 0, "UEL": 1, "UECL": 2}[which]
    used = set(used or [])
    pool = []
    for lid, u, e, c in UEFA_QUOTA:
        take = (u, e, c)[idx]
        for row in prior_tables.get(lid, []):
            if take <= 0:
                break
            t = row["sid"]
            if t in used:
                continue
            pool.append(t)
            used.add(t)
            take -= 1
    return _fill_quota(pool, used, need)[:need]


# ======================= 欧战结构 =======================


def build_euro(comp_id, cn, en, qual, participants, channel, desc, window):
    comp = Comp(comp_id, cn, en, "欧洲", "洲际俱乐部杯赛", 36, desc, [], window=window)
    if comp_id == "903":        # 欧协联：6 档 × 6 队、每队 6 场
        lp, conflicts = build_league_phase_six(participants, channel)
        comp.lp_rounds = 6
    else:
        lp, conflicts = build_league_phase(participants, channel)
        comp.lp_rounds = 8
    comp.same_country_conflicts = conflicts
    rounds = []
    for k, row in enumerate(lp, 1):
        lp_note = "联赛阶段（每队 6 场 3 主 3 客）" if comp_id == "903" else "联赛阶段（每队 8 场 4 主 4 客）"
        rounds.append(Round(f"联赛阶段第{k}轮", k,
                            [Tie(h, a, note=lp_note) for h, a in row],
                            stage="lp"))
    # 附加赛：9v24 / 10v23 / … / 16v17，两回合（名次靠后者先主）
    n_lp = len(lp)                     # 联赛阶段轮数（欧冠/欧联 8，欧协联 6）
    i_po1, i_po2 = n_lp, n_lp + 1
    po = [(f"R:{comp_id}:联赛阶段第{8 + j}名", f"R:{comp_id}:联赛阶段第{25 - j}名") for j in range(1, 9)]
    l1 = [Tie(h, a, note="两回合；名次靠前者次回合主场", legs=2) for h, a in po]
    l2 = [Tie(a, h, note="两回合次回合", legs=2) for h, a in po]
    for x, y in zip(l1, l2):
        x.linked, y.linked = y, x
    rounds.append(Round("淘汰赛附加赛·首回合", i_po1 + 1, l1, stage="po"))
    rounds.append(Round("淘汰赛附加赛·次回合", i_po2 + 1, l2, stage="po"))
    # 1/8 决赛：联赛阶段第 k 名 vs 附加赛第 (9-k) 场胜者，种子队次回合主场
    i_r16a, i_r16b = n_lp + 2, n_lp + 3
    r16 = [(f"R:{comp_id}:联赛阶段第{k}名", f"W:{i_po2}:{8 - k}") for k in range(1, 9)]
    l1 = [Tie(h, a, note="两回合；联赛阶段前 8 名次回合主场", legs=2) for h, a in r16]
    l2 = [Tie(a, h, note="两回合次回合", legs=2) for h, a in r16]
    for x, y in zip(l1, l2):
        x.linked, y.linked = y, x
    rounds.append(Round("1/8决赛·首回合", i_r16a + 1, l1, stage="ko"))
    rounds.append(Round("1/8决赛·次回合", i_r16b + 1, l2, stage="ko"))
    i_qfa, i_qfb = n_lp + 4, n_lp + 5
    qf = [(f"W:{i_r16b}:{2 * i}", f"W:{i_r16b}:{2 * i + 1}") for i in range(4)]
    l1 = [Tie(h, a, note="两回合", legs=2) for h, a in qf]
    l2 = [Tie(a, h, note="两回合次回合", legs=2) for h, a in qf]
    for x, y in zip(l1, l2):
        x.linked, y.linked = y, x
    rounds.append(Round("1/4决赛·首回合", i_qfa + 1, l1, stage="ko"))
    rounds.append(Round("1/4决赛·次回合", i_qfb + 1, l2, stage="ko"))
    i_sfa, i_sfb = n_lp + 6, n_lp + 7
    sf = [(f"W:{i_qfb}:{2 * i}", f"W:{i_qfb}:{2 * i + 1}") for i in range(2)]
    l1 = [Tie(h, a, note="两回合", legs=2) for h, a in sf]
    l2 = [Tie(a, h, note="两回合次回合", legs=2) for h, a in sf]
    for x, y in zip(l1, l2):
        x.linked, y.linked = y, x
    rounds.append(Round("半决赛·首回合", i_sfa + 1, l1, stage="ko"))
    rounds.append(Round("半决赛·次回合", i_sfb + 1, l2, stage="ko"))
    rounds.append(Round("决赛", n_lp + 9,
                        [Tie(f"W:{i_sfb}:0", f"W:{i_sfb}:1", note="单场决胜（中立场，平局加时/点球）", neutral=True)],
                        stage="ko"))
    comp.rounds = rounds
    return comp


# ======================= 国内杯赛结构 =======================


def domestic_specs(ctry):
    """返回 (round_specs, 参赛队数, 说明) —— 按各国现实赛制缩编到游戏可用球队。"""
    if ctry == "ENG":
        return [
            dict(name="第1轮", md=1, new=[("ENG2", "all", "strong")]),
            dict(name="第2轮", md=2, new=[("ENG1", "all", "strong")], note="英超球队加入"),
            dict(name="第3轮", md=3), dict(name="第4轮", md=4),
            dict(name="半决赛", md=5, neutral=True), dict(name="决赛", md=6, neutral=True),
        ], 44, ("44队6个比赛日（对应足总杯：英冠先入、英超第 3 轮加入，2024/25 起正赛取消重赛、平局加时+点球；"
                "半决赛/决赛在温布利中立）")
    if ctry == "ENG_CUP":
        return [
            dict(name="第1轮", md=1, new=[("ENG2", "all", "strong")]),
            dict(name="第2轮", md=2, new=[("ENG1", "all", "strong")], note="英超球队加入"),
            dict(name="第3轮", md=3), dict(name="第4轮", md=4),
            dict(name="半决赛·首回合", md=5, legs=2), dict(name="半决赛·次回合", md=6, legs=2),
            dict(name="决赛", md=7, neutral=True),
        ], 44, ("44队7个比赛日（对应联赛杯：英冠/英超分轮加入，除半决赛外单场、90 分钟平局直接点球；"
                "半决赛两回合、总比分平直接点球；决赛在温布利）")
    if ctry == "ESP":
        # 2025/26 改制：预赛轮改两回合；首/次轮地理就近配对；半决赛仍是唯一两回合轮次
        return [
            dict(name="预赛轮·首回合", md=1, new=[("ESP2", "all", "strong")], legs=2, note="西乙 22 队先打预赛轮（2025/26 起两回合）"),
            dict(name="预赛轮·次回合", md=2, legs=2),
            dict(name="首轮", md=3, new=[("ESP1", "all", "strong")], note="西甲球队加入（现实为 32 强加入）"),
            dict(name="16强", md=4), dict(name="1/4决赛", md=5),
            dict(name="半决赛·首回合", md=6, legs=2), dict(name="半决赛·次回合", md=7, legs=2),
            dict(name="决赛", md=8, neutral=True),
        ], 42, ("42队8个比赛日（对应 2025/26 国王杯 116 队赛制：预赛轮两回合→首轮/次轮→32强→16强→1/4决赛→半决赛两回合→决赛；"
                "低级别球队主场，仅决赛中立场；游戏内按西甲/西乙队数缩编）")
    if ctry == "FRA":
        return [
            dict(name="第1轮", md=1, new=[("FRA2", "all", "strong")]),
            dict(name="第2轮", md=2, new=[("FRA1", "all", "strong")], note="法甲球队加入"),
            dict(name="第3轮", md=3), dict(name="第4轮", md=4),
            dict(name="半决赛", md=5), dict(name="决赛", md=6, neutral=True),
        ], 36, ("36队6个比赛日（对应法国杯：法乙第 7 轮加入、法甲 64 强加入，全部单场无重赛，平局加时+点球；"
                "半决赛非中立场（抽签/低级别球队主场），仅决赛在法兰西大球场）")
    if ctry == "ITA":
        # 2025/26 真实赛制（44 队）：预赛轮 → 32强(Trentaduesimi) → 16强(Sedicesimi)
        # → 1/8决赛(Ottavi，8 支意甲种子加入) → 1/4决赛 → 半决赛两回合 → 决赛（罗马）
        return [
            dict(name="预赛轮", md=1, new=[("ITA2", 4, "weak")], note="意乙 4 队先打预赛轮（现实为 4 支意乙+4 支意丙，游戏内以意乙 4 队替代）"),
            dict(name="32强", md=2, new=[("ITA1", 12, "weak"), ("ITA2", 16, "strong")],
                 note="意甲 12 支非种子 + 意乙 16 支加入"),
            dict(name="16强", md=3),
            dict(name="1/8决赛", md=4, new=[("ITA1", 8, "strong")], note="意甲 8 支种子（含卫冕冠军）加入"),
            dict(name="1/4决赛", md=5),
            dict(name="半决赛·首回合", md=6, legs=2), dict(name="半决赛·次回合", md=7, legs=2),
            dict(name="决赛", md=8, neutral=True),
        ], 40, ("40队8个比赛日（对应 2025/26 意大利杯 44 队赛制：预赛轮→32强(Trentaduesimi)→16强(Sedicesimi)"
                "→1/8决赛(Ottavi，8 支意甲种子加入)→1/4决赛→半决赛两回合→决赛；低签号/意甲队主场，"
                "仅决赛在罗马奥林匹克球场中立。游戏内意甲 20 + 意乙 20 = 40 队：预赛轮 4 支意乙（2 场），"
                "32 强 30 队 15 场，16 强 15 队 + 1 轮空凑满 16（现实 32 强为 32 队，差额因缺少 4 支意丙队）")
    if ctry == "GER":
        ids = pool_by_league("65542")
        for lid in ("566", "473", "549"):       # 补足 32 队（欧洲合集 29 + 比甲/瑞士超/丹超各 1）
            ids += pool_by_league(lid)[:1]
        return [
            dict(name="第1轮", md=1, ids=ids),
            dict(name="第2轮", md=2), dict(name="1/4决赛", md=3),
            dict(name="半决赛", md=4), dict(name="决赛", md=5, neutral=True),
        ], 32, ("32队5个比赛日（对应德国杯 64 队 6 轮全单场、平局加时+点球；半决赛非中立场（低级别/先抽出的队主场），"
                "仅决赛固定在柏林；游戏内缺德甲：欧洲合集 29 队 + 比甲/瑞士超/丹超各 1 队补足 32）")
    raise ValueError(ctry)


def build_domestic(comp_id, cn, en, ctry, desc, window, channel):
    specs, n_teams, _ = domestic_specs(ctry)
    comp = Comp(comp_id, cn, en, COUNTRY.get(ctry if ctry != "ENG_CUP" else "ENG1", ctry),
                "国内杯赛", n_teams, desc, [], window=window)
    rounds, carry = [], []
    for ri, spec in enumerate(specs):
        if spec["name"].endswith("·次回合"):      # 次回合：沿用首回合对阵（主客互换），两轮共用一个结果
            l1 = rounds[-1]
            ties = []
            for x in l1.ties:
                if x.a == "BYE":
                    y = Tie("BYE", "BYE", note="轮空（直接晋级）")
                else:
                    y = Tie(x.a, x.h, note="两回合次回合", legs=2)
                x.linked, y.linked = y, x
                ties.append(y)
            rounds.append(Round(spec["name"], spec["md"], ties, stage="ko"))
            carry = [f"W:{ri}:{i}" for i in range(len(ties))]
            continue
        entrants = list(carry)
        for pool_key, cnt, order in spec.get("new", []):
            ids = pool_ids(pool_key)
            if order == "weak":
                ids = ids[::-1]
            if cnt != "all":
                ids = ids[:cnt]
            entrants += ids
        if spec.get("ids"):
            entrants += spec["ids"]
        rng = SeededRandom(SEED, f"{channel}:r{ri}")
        bye = None
        if len(entrants) % 2 == 1:
            real = [t for t in entrants if not (isinstance(t, str) and ":" in t)]
            if real:      # 有真实球队时，轮空给能力最强者（现实里种子队受保护）
                bye = max(real, key=lambda t: STRENGTH.get(t, (0, 0, 0, 0, 0))[4])
            else:         # 整轮都是上一轮胜者占位符时，轮空名额按种子抽签决定
                bye = entrants[rng.next_int(len(entrants))]
            entrants = [t for t in entrants if t is not bye]
        if len(set(entrants)) != len(entrants):      # 防守：同一轮不得出现重复球队
            raise RuntimeError(f"{comp_id} {spec['name']} 参赛队重复："
                               + str([t for t in set(entrants) if entrants.count(t) > 1][:5]))
        pairs = draw_pairs(rng, entrants, avoid_same_country=False)
        pairs = home_away_by_seed(pairs, rng)
        ties = [Tie(h, a, note=spec.get("note", ""), legs=spec.get("legs", 1),
                    neutral=spec.get("neutral", False),
                    straight_pens=spec.get("straight_pens", False)) for h, a in pairs]
        if bye is not None:
            ties.append(Tie(bye, "BYE", note="轮空（抽签产生，直接晋级）"))
        rounds.append(Round(spec["name"], spec["md"], ties, stage="ko"))
        carry = [f"W:{ri}:{i}" for i in range(len(ties))]
    comp.rounds = rounds
    return comp


# ======================= 模拟 =======================


def simulate_prior():
    """上一赛季模拟：联赛名次（决定本季欧战名额）+ 国内杯赛/欧战冠军（决定超级杯对阵）。"""
    tables = {lid: sim_league_table(ids, f"prior:lg:{lid}") for lid, ids in league_pools().items()}
    euro, used = {}, set()
    for qual in ("UCL", "UEL", "UECL"):
        ids = strength_qualifiers(qual, used=used)
        used |= set(ids)
        comp = build_euro({"UCL": "901", "UEL": "902", "UECL": "903"}[qual], qual, qual, qual,
                          ids, f"prior:euro:{qual}", "", "")
        ctx = simulate(comp)
        euro[qual] = comp.rounds[-1].ties[0].winner
    cups = {}
    for cid, ctry, ch in (("911", "ENG", "prior:eng:fa"), ("912", "ENG_CUP", "prior:eng:efl"),
                          ("921", "ESP", "prior:esp"), ("941", "FRA", "prior:fra"),
                          ("951", "ITA", "prior:ita"), ("931", "GER", "prior:ger")):
        comp = build_domestic(cid, cid, cid, ctry, "", "", ch)
        ctx = simulate(comp)
        fin = comp.rounds[-1].ties[0]
        fh, fa = ctx.resolve(fin.h), ctx.resolve(fin.a)
        cups[ctry] = dict(winner=fin.winner, runner=fa if fin.winner == fh else fh)
    return dict(tables=tables, euro=euro, cups=cups)


def simulate(comp, ctx=None):
    ctx = ctx or Ctx(comp)
    lp_matches = []
    for ri, rd in enumerate(comp.rounds):
        if rd.stage == "lp":
            for ti, tie in enumerate(rd.ties):
                gh, ga = sim_goals(SeededRandom(SEED, f"{comp.id}:lp:{ri}:{ti}"), tie.h, tie.a, STRENGTH)
                tie.result = (gh, ga, "联赛阶段")
                tie.winner = tie.h if gh > ga else (tie.a if ga > gh else None)
                lp_matches.append((tie.h, tie.a, gh, ga))
            continue
        if lp_matches and comp.lp_table is None:
            comp.lp_table = group_table(lp_matches)          # 联赛阶段结束 → 名次占位符可解析
            for row in comp.lp_table:
                ctx.ranks[f"R:{comp.id}:联赛阶段第{row['rank']}名"] = row["sid"]
        for ti, tie in enumerate(rd.ties):
            if tie.winner is not None and tie.result is not None:
                continue
            if tie.a == "BYE" or tie.h == "BYE":
                w = ctx.resolve(tie.h) if tie.a == "BYE" else ctx.resolve(tie.a)
                tie.winner, tie.result = w, "轮空"
                ctx.winners[(ri, ti)] = w
                ctx.losers[(ri, ti)] = None
                continue
            h, a = ctx.resolve(tie.h), ctx.resolve(tie.a)
            if tie.legs == 2 and tie.linked is not None:
                rng = SeededRandom(SEED, f"{comp.id}:ko:{ri}:{ti}")
                (g1h, g1a), (g2h, g2a), w, note = sim_tie_two_legs(rng, h, a, STRENGTH)
                tie.result = ((g1h, g1a), (g2h, g2a), note)
                tie.linked.result = tie.result
                tie.winner = tie.linked.winner = w
                ctx.winners[(ri, ti)] = w
                ctx.winners[(ri + 1, ti)] = w
            else:
                rng = SeededRandom(SEED, f"{comp.id}:ko:{ri}:{ti}")
                gh, ga, w, note = sim_knockout_single(rng, h, a, STRENGTH, neutral=tie.neutral,
                                                      straight_pens=getattr(tie, "straight_pens", False))
                tie.result = (gh, ga, note)
                tie.winner = w
                ctx.winners[(ri, ti)] = w
            ctx.losers[(ri, ti)] = a if tie.winner == h else h
    if lp_matches:
        table = group_table(lp_matches)
        comp.lp_table = table
        for row in table:
            ctx.ranks[f"R:{comp.id}:联赛阶段第{row['rank']}名"] = row["sid"]
    comp.ctx = ctx
    return ctx


# ======================= 输出 =======================


def score_text(tie):
    r = tie.result
    if r is None:
        return ""
    if r == "轮空":
        return "轮空"
    if isinstance(r, tuple) and len(r) == 3 and isinstance(r[0], tuple):
        (g1h, g1a), (g2h, g2a), note = r
        return f"{g1h}-{g1a} / {g2h}-{g2a}（总 {g1h + g2a}-{g1a + g2h}）"
    gh, ga, note = r
    return f"{gh}-{ga}"


def final_score_text(tie, ctx):
    """决赛比分按冠军视角（冠军进球-亚军进球）。"""
    r = tie.result
    if r is None or r == "轮空":
        return ""
    gh, ga, note = r
    fh, fa = ctx.resolve(tie.h), ctx.resolve(tie.a)
    if tie.winner == fa:
        gh, ga = ga, gh
    return f"{gh}-{ga}" + (f"（{note}）" if note in ("加时", "点球决胜") else "")


def comp_pool(comp):
    """赛事可能出现的球队全集（用于总日程冲突检查）。"""
    out = set()
    for rd in comp.rounds:
        for tie in rd.ties:
            for t in (tie.h, tie.a):
                if not (isinstance(t, str) and ":" in t):
                    out.add(t)
    return out


def write_schedule(comp, day_map):
    rows = []
    for ri, rd in enumerate(comp.rounds, 1):
        md = day_map[(comp.id, ri)]
        for tie in rd.ties:
            if tie.a == "BYE":
                rows.append([md, rd.name, "", "", f"轮空：{comp.ctx.label(tie.h)}（直接晋级）"])
                continue
            if tie.h == "BYE":
                rows.append([md, rd.name, "", "", f"轮空：{comp.ctx.label(tie.a)}（直接晋级）"])
                continue
            note = tie.note or ""
            rows.append([md, rd.name, comp.ctx.label(tie.h), comp.ctx.label(tie.a), note])
    fname = f"{comp.id}_{comp.cn}_赛程.csv"
    write_csv(os.path.join(OUT, fname), ["比赛日", "轮次", "主队", "客队", "备注"], rows)
    return fname, len(comp.rounds)


def write_result(comp, day_map):
    rows = []
    for ri, rd in enumerate(comp.rounds, 1):
        if rd.stage == "lp":
            continue
        md = day_map[(comp.id, ri)]
        for tie in rd.ties:
            if tie.result == "轮空":
                continue
            if tie.result is None:
                continue
            h = name_of(comp.ctx.resolve(tie.h))
            a = name_of(comp.ctx.resolve(tie.a))
            rows.append([md, rd.name, h, a, score_text(tie), name_of(tie.winner)])
    fname = f"{comp.id}_{comp.cn}_结果.csv"
    write_csv(os.path.join(OUT, fname), ["比赛日", "轮次", "主队", "客队", "比分", "晋级/冠军"], rows)
    return fname


def write_lp_result(comp, day_map):
    """欧战联赛阶段逐场结果：让后端能按比赛日滚动计算积分榜（不再只给一张终局榜）。"""
    rows = []
    for ri, rd in enumerate(comp.rounds, 1):
        if rd.stage != "lp":
            continue
        md = day_map[(comp.id, ri)]
        for tie in rd.ties:
            if not tie.result or tie.result == "轮空":
                continue
            gh, ga, _note = tie.result
            rows.append([md, rd.name, name_of(comp.ctx.resolve(tie.h)),
                         name_of(comp.ctx.resolve(tie.a)), f"{gh}-{ga}"])
    if not rows:
        return None
    fname = f"{comp.id}_{comp.cn}_联赛阶段结果.csv"
    write_csv(os.path.join(OUT, fname), ["比赛日", "轮次", "主队", "客队", "比分"], rows)
    return fname


def write_lp_table(comp):
    if not comp.lp_table:
        return None
    rows = []
    for r in comp.lp_table:
        rows.append([r["rank"], name_of(r["sid"]), r["p"], r["w"], r["d"], r["l"], r["gf"], r["ga"], r["gd"], r["pts"]])
    fname = f"{comp.id}_{comp.cn}_积分榜.csv"
    write_csv(os.path.join(OUT, fname),
              ["排名", "球队", "场次", "胜", "平", "负", "进球", "失球", "净胜球", "积分"], rows)
    return fname


# ======================= 组装 =======================


def build_current(prior):
    """构建本季全部新增杯赛（结构 + 模拟结果）。"""
    comps, used = [], set()
    for cid, cn, en, qual in (("901", "欧洲冠军联赛", "UEFA Champions League", "UCL"),
                              ("902", "欧足联欧洲联赛", "UEFA Europa League", "UEL"),
                              ("903", "欧足联协会联赛", "UEFA Conference League", "UECL")):
        ids = season_qualifiers(prior["tables"], qual, used=used)
        used |= set(ids)
        if cid == "903":
            desc = ("36队联赛阶段6轮（6档各6队、每队每档1对手共6场3主3客、同国回避）：排名1-8直接进1/8决赛，"
                    "9-24名打淘汰赛附加赛（两回合）；1/8决赛/1/4决赛/半决赛均两回合，决赛单场中立场，"
                    "共15个比赛日（2024/25起欧战新赛制，欧协联为6档6场）")
        else:
            desc = ("36队联赛阶段8轮（4档各9队、每队每档2对手共8场4主4客、同国回避）：排名1-8直接进1/8决赛，"
                    "9-24名打淘汰赛附加赛（两回合，9-16名种子次回合主场）；1/8决赛/1/4决赛/半决赛均两回合，"
                    "决赛单场中立场，共17个比赛日（2024/25起欧战新赛制）")
        comp = build_euro(cid, cn, en, qual, ids, f"euro:{qual}", desc,
                          "联赛阶段第1-8轮：9月-1月周中；附加赛：2月；1/8-半决赛：3-5月；决赛：5月底")
        simulate(comp)
        comps.append(comp)
    # 欧洲超级杯：上赛季欧冠冠军 vs 欧联杯冠军
    sup = Comp("904", "欧洲超级杯", "UEFA Super Cup", "欧洲", "洲际俱乐部杯赛", 2,
               "欧冠冠军 vs 欧联杯冠军，单场决胜（中立球场，90 分钟平局直接点球、无加时），1 个比赛日",
               [], window="赛季揭幕战（8月中）")
    sup.rounds = [Round("决赛", 1, [Tie(prior["euro"]["UCL"], prior["euro"]["UEL"],
                                       note="单场决胜（中立场，90 分钟平局直接点球、无加时）",
                                       neutral=True, straight_pens=True)])]
    simulate(sup)
    comps.append(sup)
    # 国内杯赛
    dom = [("911", "英格兰足总杯", "FA Cup", "ENG", "第1轮11月；第2轮1月；第3轮1月底；第4轮2月；半决赛3月；决赛5月中"),
           ("912", "英格兰联赛杯", "EFL Cup", "ENG_CUP", "第1轮8月；第2轮8月底；第3/4轮9-10月；半决赛1月；决赛3月中"),
           ("921", "西班牙国王杯", "Copa del Rey", "ESP", "预选轮10月；第2轮11月；1/8决赛1月；1/4决赛2月；半决赛3-4月；决赛4月底"),
           ("941", "法国杯", "Coupe de France", "FRA", "第1轮11月；第2轮12月；第3轮1月；1/4决赛2月；半决赛3月；决赛5月底"),
           ("951", "意大利杯", "Coppa Italia", "ITA", "预选轮8月；第一轮8月底；1/8决赛12月；1/4决赛1月；半决赛2-3月；决赛5月"),
           ("931", "德国杯", "DFB-Pokal", "GER", "第1轮8月；第2轮10月；1/4决赛12月；半决赛2月；决赛5月（柏林）")]
    for cid, cn, en, ctry, window in dom:
        comp = build_domestic(cid, cn, en, ctry, "", window, f"cur:{ctry}")
        simulate(comp)
        comps.append(comp)
    # 超级杯（国内）
    def champ(lid):
        return prior["tables"][lid][0]["sid"]

    def runner(lid):
        return prior["tables"][lid][1]["sid"]

    def cup(c):
        return prior["cups"][c]

    def shield_pair(lid, ck):
        """联赛冠军 vs 杯赛冠军；同队包揽双冠 → 联赛亚军顶上（社区盾/法超杯/德超杯一致规则）。"""
        a, b = champ(lid), cup(ck)["winner"]
        return [a, b] if a != b else [a, runner(lid)]

    ger_opp = max([t for t, v in CLUBS.items()
                   if v["league"] == "65542" and t != cup("GER")["winner"]],
                  key=lambda t: STRENGTH[t][4])
    specs = [
        ("913", "英格兰社区盾", "FA Community Shield", "英格兰", shield_pair("113", "ENG"), True,
         "英超冠军 vs 足总杯冠军（同队双冠则由英超亚军顶上），单场决胜（中立球场，平局直接点球）"),
        ("942", "法国超级杯", "Trophée des Champions", "法国", shield_pair("122", "FRA"), True,
         "法甲冠军 vs 法国杯冠军（同队双冠则由法甲亚军顶上），单场决胜（中立场，平局直接点球、无加时）"),
        ("932", "德国超级杯", "DFL-Supercup (Franz Beckenbauer Supercup)", "德国",
         [cup("GER")["winner"], ger_opp], False,
         "德国杯冠军 vs 德国最强球队（游戏内无德甲数据，现实为德甲冠军；同队双冠由德甲亚军顶上），"
         "单场决胜（杯赛冠军主场，非中立场；平局直接点球）"),
    ]
    for cid, cn, en, ctry, pair, neutral, desc in specs:
        comp = Comp(cid, cn, en, ctry, "超级杯", 2, desc + "，1 个比赛日",
                    [Round("决赛", 1, [Tie(pair[0], pair[1], note="单场决胜" + ("（中立场）" if neutral else "（杯赛冠军主场）")
                                           + "，平局直接点球",
                                           neutral=neutral, straight_pens=True)])], window="赛季揭幕战（8月中）")
        simulate(comp)
        comps.append(comp)
    four = [("922", "西班牙超级杯", "Supercopa de España", "西班牙", "113" if False else "119", "ESP", "1月中（海外中立场）"),
            ("952", "意大利超级杯", "Supercoppa Italiana", "意大利", "116", "ITA", "1月中（海外中立场）")]
    for cid, cn, en, ctry, lid, ck, window in four:
        # 4 队 = 联赛冠军/亚军 + 杯赛冠军/亚军；同一队占据两个名额 → 由联赛第 3（必要时第 4）名递补
        pair, seen = [], set()
        for t in (champ(lid), runner(lid), cup(ck)["winner"], cup(ck)["runner"]):
            if t not in seen:
                pair.append(t)
                seen.add(t)
        for row in prior["tables"][lid][2:]:
            if len(pair) >= 4:
                break
            if row["sid"] not in seen:
                pair.append(row["sid"])
                seen.add(row["sid"])
        pair = pair[:4]
        rng = SeededRandom(SEED, f"cur:{ck}:super")
        sf = [(pair[0], pair[3]), (pair[1], pair[2])]
        sf = [(h, a) if rng.next_int(2) == 0 else (a, h) for h, a in sf]
        comp = Comp(cid, cn, en, ctry, "超级杯", 4,
                    "4队：联赛冠军 vs 杯赛亚军、杯赛冠军 vs 联赛亚军（同队占据两名额时由联赛第3/4名递补），"
                    "半决赛+决赛单场（中立场，平局加时/点球），共2个比赛日",
                    [Round("半决赛", 1, [Tie(h, a, note="单场决胜（中立场）", neutral=True) for h, a in sf]),
                     Round("决赛", 2, [Tie("W:0:0", "W:0:1", note="单场决胜（中立场）", neutral=True)])],
                    window=window)
        simulate(comp)
        comps.append(comp)
    return comps


def main(league_rounds=None, league_names=None):
    prior = simulate_prior()
    comps = build_current(prior)
    for comp in comps:
        comp.pool = comp_pool(comp)
    # ---- 赛季总日程：联赛奇数日（周末）+ 杯赛偶数日（周中），同队同日不双赛 ----
    if league_rounds is None:      # 独立运行兜底：从已写出的联赛赛程文件推断轮数
        league_rounds, league_names = {}, {}
        lp = league_pools()
        for fn in sorted(os.listdir(OUT)):
            if not fn.endswith("_赛程.csv"):
                continue
            lid = fn.split("_")[0]
            if lid not in lp:
                continue
            with open(os.path.join(OUT, fn), encoding="utf-8-sig") as f:
                rows = [r for r in csv.DictReader(f) if r.get("主队")]
            league_rounds[lid] = max((int(r["比赛日"]) for r in rows), default=0)
        _lg_cn = {}
        for r in read_csv("club.csv"):
            _lg_cn.setdefault(r["league_id"].strip(), r["league_cn"].strip())
        league_names = {lid: _lg_cn.get(lid, lid) for lid in league_rounds}
    day_map, cal_rows = season_calendar.build_calendar(comps, max(league_rounds.values(), default=0))
    season_calendar.write_calendar(day_map, comps, league_names, league_rounds,
                                   max(league_rounds.values(), default=0))
    cup_rows, finals = [], []
    for comp in comps:
        sfile, mds = write_schedule(comp, day_map)
        write_result(comp, day_map)
        write_lp_result(comp, day_map)
        lp = write_lp_table(comp)
        fin = comp.rounds[-1].ties[0]
        fh, fa = comp.ctx.resolve(fin.h), comp.ctx.resolve(fin.a)
        finals.append([comp.id, comp.cn, comp.typ, name_of(fin.winner),
                       name_of(fa if fin.winner == fh else fh), final_score_text(fin, comp.ctx),
                       f"{comp.teams}队 / {mds}轮"])
        cup_rows.append([comp.id, comp.cn, comp.en, comp.country, comp.typ, comp.teams, mds,
                         comp.desc, comp.window, sfile, lp or ""])
    write_csv(os.path.join(OUT, "cup.csv"),
              ["comp_id", "comp_cn", "comp_en", "country", "comp_type", "teams", "matchdays",
               "format", "window", "schedule_file", "table_file"], cup_rows)
    write_csv(os.path.join(OUT, "02_杯赛决赛榜.csv"),
              ["comp_id", "赛事", "类型", "冠军", "亚军", "决赛比分", "规模"], finals)
    # 本季联赛积分榜（拟真模拟，供赛季预览/对账）
    lg_rows = []
    for lid, ids in sorted(league_pools().items()):
        for row in sim_league_table(ids, f"cur:lg:{lid}"):
            lg_rows.append([lid, row["rank"], name_of(row["sid"]), row["p"], row["w"], row["d"],
                            row["l"], row["gf"], row["ga"], row["gd"], row["pts"]])
    write_csv(os.path.join(OUT, "01_联赛积分榜.csv"),
              ["League_id", "排名", "球队", "场次", "胜", "平", "负", "进球", "失球", "净胜球", "积分"], lg_rows)
    print(f"[cup] 生成 {len(comps)} 项杯赛赛程/结果 + cup.csv + 00_赛季日程总表.csv"
          f" + 01_联赛积分榜.csv + 02_杯赛决赛榜.csv")
    for r in finals:
        print(f"  {r[0]:>4} {r[1]:<12} 冠军 {r[3]}（决赛 {r[5]} vs {r[4]}）")


if __name__ == "__main__":
    main()
