#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
按比赛日（轮次）生成各联赛/杯赛整赛季赛程表，输出到 club/schedule/。
- 联赛：主客双循环（特殊赛制除外：苏超/瑞士/K1 三循环+分档，丹麦 22+10，MLS 东西岸，阿根廷分组+附加赛，哥伦比亚单循环+季后赛，马来西亚 13 队轮空）
- 联赛具体对阵：按固定种子抽签随机（规则不变、可复现）——见 draw_order()
- 杯赛：小组赛（蛇形分档，非洲杯/亚预赛用真实分组）+ 淘汰赛名次占位对阵
- 新增杯赛（欧战 36 队联赛阶段 / 五大联赛国内杯赛 / 超级杯）：见 cup_defs.py，含模拟结果与决赛榜
- 亚冠精英/二级、亚预赛分组、非洲杯分组、阿根廷赛制等按 2024/25–2025/26 真实赛制联网核实
凡由排名决定的对阵一律用名次占位符（如“A组第1”），使用时按实际积分榜对位。
"""
import csv
import os
from collections import defaultdict, Counter

BASE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(BASE, "schedule")
os.makedirs(OUT, exist_ok=True)

from season_calendar import league_day   # 联赛占奇数比赛日（周末），杯赛占偶数比赛日（周中）

ROUND_COUNT = {}          # 联赛 id → 轮数（供赛季总日程编排）


def read_csv(name):
    with open(os.path.join(BASE, name), encoding="utf-8-sig") as f:
        return [r for r in csv.DictReader(f) if list(r.values())[0].strip()]


LEAGUES = {r["League_id"].strip(): {"cn": r["league_cn"].strip(), "en": r["league_en"].strip()}
           for r in read_csv("league.csv") if r["League_id"].strip()}
TEAMS = {}
for r in read_csv("club.csv"):
    TEAMS.setdefault(r["league_id"].strip(), []).append(
        (r["team_id"].strip(), r["team_cn"].strip(), r["team_en"].strip()))


def nm_list(lid):
    """按表顺序返回显示名列表；中文重名时追加英文名消歧。"""
    return nm_by_ids(lid, [t[0] for t in TEAMS[lid]])


DISPLAY = {}
for _lid, _teams in TEAMS.items():
    _cnt = Counter(cn for _, cn, _ in _teams)
    for _tid, _cn, _en in _teams:
        DISPLAY[_tid] = _cn if _cnt[_cn] == 1 else f"{_cn}（{_en}）"


def nm_by_ids(lid, ids):
    return [DISPLAY[t] for t in ids]


def draw_order(lid, ids=None):
    """抽签顺序：把球队表顺序按固定种子打乱 → 具体对阵随机但完全可复现，赛制与比赛日布局不变。"""
    src = ids if ids is not None else [t[0] for t in TEAMS[lid]]
    return _shuffled(src, f"draw:{lid}")


def _shuffled(ids, channel):
    from cup_engine import SeededRandom
    return SeededRandom(20262027, channel).shuffle(ids)


# ---------- 循环赛工具 ----------
def single_rr(n):
    """n 队单循环：rounds=[[(i,j),...],...]（i,j 为 0..n-1 索引），奇数队每轮 1 队轮空。"""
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


def assign_homes(rounds, byes):
    out = []
    for r, pairs in enumerate(rounds):
        row = [(a, b) if (r + k) % 2 == 0 else (b, a) for k, (a, b) in enumerate(pairs)]
        out.append((row, byes[r]))
    return out


def parity_orient(pairs_list):
    """按下标和的奇偶定向（适用于偶数队单循环，度数为奇数时主客差恒为±1）。"""
    out = []
    for pairs in pairs_list:
        row = []
        for a, b in pairs:
            lo, hi = (a, b) if a < b else (b, a)
            row.append((lo, hi) if (lo + hi) % 2 == 1 else (hi, lo))
        out.append(row)
    return out


def euler_orient(pairs_list):
    """把各轮配对沿欧拉环交替定向，返回同结构的 (home,away)。
    每队度数均为偶数时，定向后每队主=客=场数/2（恒精确可行）。"""
    edges = []
    for ri, pairs in enumerate(pairs_list):
        for k, (a, b) in enumerate(pairs):
            edges.append((ri, k, a, b))
    adj = defaultdict(list)
    for ei, (_, _, a, b) in enumerate(edges):
        adj[a].append(ei)
        adj[b].append(ei)
    used = [False] * len(edges)
    orient = {}
    for v0 in list(adj):
        while any(not used[e] for e in adj[v0]):
            st = [(v0, -1)]
            path = []
            while st:
                v, _ = st[-1]
                nxt = next((e for e in adj[v] if not used[e]), None)
                if nxt is None:
                    path.append(st.pop())
                else:
                    used[nxt] = True
                    _, _, x, y = edges[nxt]
                    st.append((y if x == v else x, nxt))
            path.reverse()
            for i in range(1, len(path)):
                ei = path[i][1]
                _, _, x, y = edges[ei]
                orient[ei] = (x, y) if x == path[i - 1][0] else (y, x)
    out = [[None] * len(p) for p in pairs_list]
    for ei, (ri, k, a, b) in enumerate(edges):
        out[ri][k] = orient[ei]
    return out


def double_rr(n):
    """主客双循环：单循环+镜像。偶数队 2(n-1) 轮；奇数队 2n 轮（每轮1队轮空）。"""
    first = assign_homes(*single_rr(n))
    second = [([(h, a) for (a, h) in p], b) for p, b in first]
    return first + second


def rows_new():
    return []


def add_round(rows, md, label, matches, note="", bye=None):
    for h, a in matches:
        rows.append([md, label, h, a, note])
    if bye is not None:
        rows.append([md, label, "", "", f"轮空：{bye}"])


def ko_row(rows, md, label, home, away, note=""):
    rows.append([md, label, home, away, note])


def group_stage_rows(rows, letter, group_ids, id2nm, double=False):
    """小组赛（组内循环，从比赛日1开始），返回比赛日数。"""
    n = len(group_ids)
    gnm = [id2nm[t] for t in group_ids]
    sched = assign_homes(*single_rr(n))
    if double:
        sched += [([(h, a) for (a, h) in p], b) for p, b in sched]
    for k, (pairs, bye) in enumerate(sched, 1):
        add_round(rows, k, f"{letter}组第{k}轮", [(gnm[a], gnm[b]) for a, b in pairs],
                  bye=gnm[bye] if bye is not None else None)
    return len(sched)


results = []


def finish(lid, typ, desc, rows, fname):
    mds = max(r[0] for r in rows) if rows else 0
    # 联赛比赛日映射到总日程的奇数日（周末），杯赛由 season_calendar 分配偶数日（周中）
    mapped = [[league_day(r[0])] + list(r[1:]) if typ == "联赛" else list(r) for r in rows]
    with open(os.path.join(OUT, fname), "w", encoding="utf-8-sig", newline="") as f:
        w = csv.writer(f)
        w.writerow(["比赛日", "轮次", "主队", "客队", "备注"])
        w.writerows(mapped)
    ROUND_COUNT[lid] = mds
    results.append((lid, LEAGUES[lid]["cn"], typ, len(TEAMS.get(lid, [])), mds, desc, fname))


def std_league_file(lid, extra=""):
    nm = nm_by_ids(lid, draw_order(lid))
    n = len(nm)
    rl = double_rr(n)
    rows = rows_new()
    for md, (pairs, bye) in enumerate(rl, 1):
        add_round(rows, md, f"第{md}轮", [(nm[a], nm[b]) for a, b in pairs],
                  bye=nm[bye] if bye is not None else None)
    mds = len(rl)
    tail = "，每轮1队轮空" if n % 2 else ""
    finish(lid, "联赛", f"{n}队主客双循环，共{mds}个比赛日{tail}{extra}", rows,
           f"{lid}_{LEAGUES[lid]['cn']}_赛程.csv")


for lid, extra in [
    ("113", ""), ("116", ""), ("119", ""), ("122", ""), ("125", ""), ("128", ""),
    ("337", ""), ("340", ""), ("343", ""), ("346", ""), ("476", ""),
    ("566", "（游戏内18队；现实2025/26比甲为16队30轮+附加赛，此处按游戏队数编排）"),
    ("149", ""), ("588", ""), ("266", ""), ("269", ""),
    ("287", ""), ("585", ""), ("777", ""),
    ("635", "（现实USL Championship为分区赛制，此处按双循环简化）"),
    ("759", "（现实马来西亚超13队赛制，每轮1队轮空）"),
]:
    std_league_file(lid, extra)


# ---------- 三循环+分档（33+5）：苏超 / 瑞士 / K1 ----------
def group_split_rounds(n_groups_teams, count, double=False):
    """组内按名次对位的分档轮次（索引0=组内第1名），返回 count 轮 [(a,b),...]。"""
    rounds, _ = single_rr(n_groups_teams)
    sched = assign_homes(rounds, [None] * len(rounds))
    if double:
        sched = sched + [([(h, a) for (a, h) in p], None) for p, b in sched]
    return [p for p, _ in sched][:count]


def triple_split_file(lid, top_label, bot_label):
    nm = nm_by_ids(lid, draw_order(lid))
    base = double_rr(12)
    first = base[:11]                      # 第三循环沿用第一循环主客，名次大体均衡
    base = base + first                    # 22 + 11 = 33
    sp_top = group_split_rounds(6, 5)
    sp_bot = group_split_rounds(6, 5)
    rows = rows_new()
    md = 0
    for pairs, bye in base:
        md += 1
        add_round(rows, md, f"第{md}轮", [(nm[a], nm[b]) for a, b in pairs])
    top = [f"常规赛第{k}名" for k in range(1, 7)]
    bot = [f"常规赛第{k}名" for k in range(7, 13)]
    for k, (tp, bp) in enumerate(zip(sp_top, sp_bot), 1):
        md += 1
        add_round(rows, md, f"第{md}轮（{top_label}）", [(top[a], top[b]) for a, b in tp],
                  note="对阵按常规赛名次排定")
        add_round(rows, md, f"第{md}轮（{bot_label}）", [(bot[a], bot[b]) for a, b in bp],
                  note="对阵按常规赛名次排定")
    finish(lid, "联赛",
           f"12队：常规赛33轮（三循环）+{top_label}/{bot_label}各5轮（组内单循环，按名次对位），共38个比赛日",
           rows, f"{lid}_{LEAGUES[lid]['cn']}_赛程.csv")


triple_split_file("518", "争冠组", "保级组")
triple_split_file("473", "冠军组", "降级组")
triple_split_file("694", "Final Round争冠组", "Final Round保级组")

# ---------- 丹麦：22 轮 + 冠军组/降级组组内双循环 10 轮 ----------
nm = nm_by_ids("549", draw_order("549"))
rows = rows_new()
md = 0
for pairs, bye in double_rr(12):
    md += 1
    add_round(rows, md, f"第{md}轮", [(nm[a], nm[b]) for a, b in pairs])
top = [f"常规赛第{k}名" for k in range(1, 7)]
bot = [f"常规赛第{k}名" for k in range(7, 13)]
for k, (tp, bp) in enumerate(zip(group_split_rounds(6, 10, double=True),
                                 group_split_rounds(6, 10, double=True)), 1):
    md += 1
    add_round(rows, md, f"第{md}轮（冠军组）", [(top[a], top[b]) for a, b in tp], note="对阵按常规赛名次排定")
    add_round(rows, md, f"第{md}轮（降级组）", [(bot[a], bot[b]) for a, b in bp], note="对阵按常规赛名次排定")
finish("549", "联赛",
       "12队：常规赛22轮（双循环）+冠军组/降级组各10轮（组内双循环，按名次对位），共32个比赛日",
       rows, "549_丹麦联赛_赛程.csv")

# ---------- MLS：东西岸各15队，岸内双循环30个比赛日+跨岸6+季后赛6 ----------
ids603 = [t[0] for t in TEAMS["603"]]
EAST = ["5736", "5832", "4148", "5737", "4151", "4152", "5738", "4156", "5739", "4157",
        "5061", "4158", "5062", "4159", "4165"]
WEST = ["5740", "4150", "4153", "4154", "4164", "5741", "4155", "5742", "4160", "4161",
        "6084", "4162", "4163", "5903", "4166"]
assert set(EAST + WEST) == set(ids603) and len(EAST) == len(WEST) == 15
EAST, WEST = draw_order("603", EAST), draw_order("603", WEST)
ne, nw = nm_by_ids("603", EAST), nm_by_ids("603", WEST)
rows = rows_new()
md = 0
for k in range(30):  # 各岸双循环30个比赛日，每轮每岸1队轮空
    md += 1
    ep, eb = double_rr(15)[k]
    wp, wb = double_rr(15)[k]
    add_round(rows, md, f"第{md}轮（东岸）", [(ne[a], ne[b]) for a, b in ep], bye=ne[eb])
    add_round(rows, md, f"第{md}轮（西岸）", [(nw[a], nw[b]) for a, b in wp], bye=nw[wb])
for k in range(6):   # 跨岸：东_i vs 西_{(i+k)%15}，主客交替
    md += 1
    ms = [(ne[i], nw[(i + k) % 15]) if k % 2 == 0 else (nw[(i + k) % 15], ne[i]) for i in range(15)]
    add_round(rows, md, f"第{md}轮（跨岸）", ms)
seeds = {"东岸": [f"东岸第{k}名种子" for k in range(1, 9)], "西岸": [f"西岸第{k}名种子" for k in range(1, 9)]}
for leg, note in ((1, "三场两胜制·第1场"), (2, "三场两胜制·第2场"), (3, "三场两胜制·第3场（必要时）")):
    md += 1
    for tag, s in seeds.items():
        for a, b in ((0, 7), (3, 4), (1, 6), (2, 5)):
            ko_row(rows, md, f"季后赛第一轮（{tag}）", s[a], s[b], note=note + "；对阵按常规赛名次")
md += 1
for tag in ("东岸", "西岸"):
    ko_row(rows, md, f"分区半决赛（{tag}）", f"{tag}第1/8名胜者", f"{tag}第4/5名胜者", note="单场决胜")
    ko_row(rows, md, f"分区半决赛（{tag}）", f"{tag}第2/7名胜者", f"{tag}第3/6名胜者", note="单场决胜")
md += 1
ko_row(rows, md, "分区决赛（东岸）", "东岸半决赛1胜者", "东岸半决赛2胜者", note="单场决胜")
ko_row(rows, md, "分区决赛（西岸）", "西岸半决赛1胜者", "西岸半决赛2胜者", note="单场决胜")
md += 1
ko_row(rows, md, "MLS杯总决赛", "东岸冠军", "西岸冠军", note="单场决胜")
finish("603", "联赛",
       "30队东/西岸各15队：岸内双循环30个比赛日（每队28场、轮空2次）+跨岸6轮=常规赛36个比赛日，另季后赛6个比赛日（第一轮三场两胜、其余单场，对阵按名次），共42个比赛日",
       rows, "603_美国联赛_赛程.csv")

# ---------- 阿根廷：A/B组各15队，组内单循环15个比赛日+德比轮+附加赛 ----------
ids152 = [t[0] for t in TEAMS["152"]]
ZA, ZB = draw_order("152", ids152[:15]), draw_order("152", ids152[15:])
na, nb = nm_by_ids("152", ZA), nm_by_ids("152", ZB)
rows = rows_new()
md = 0
ra, byes15 = single_rr(15)
sched_a = euler_orient(ra)          # 组内14场，欧拉定向保证每队7主7客
sched_b = euler_orient(ra[::-1])
byes_b = byes15[::-1]
for k in range(15):
    md += 1
    add_round(rows, md, f"第{md}轮（A组）", [(na[a], na[b]) for a, b in sched_a[k]], bye=na[byes15[k]])
    add_round(rows, md, f"第{md}轮（B组）", [(nb[a], nb[b]) for a, b in sched_b[k]], bye=nb[byes_b[k]])
md += 1
add_round(rows, md, "第16轮（跨组德比轮）",
          [(na[i], nb[i]) if i % 2 == 0 else (nb[i], na[i]) for i in range(15)], note="跨组对阵，主客交替")
for md, label, ms in [
    (17, "附加赛1/4决赛（单场）", [("A组第1", "B组第4"), ("B组第1", "A组第4"), ("A组第2", "B组第3"), ("B组第2", "A组第3")]),
    (18, "附加赛半决赛（单场）", [("1/4决赛1胜者", "1/4决赛2胜者"), ("1/4决赛3胜者", "1/4决赛4胜者")]),
    (19, "附加赛决赛（单场）", [("半决赛1胜者", "半决赛2胜者")]),
]:
    for h, a in ms:
        ko_row(rows, md, label, h, a, note="对阵按小组名次排定")
finish("152", "联赛",
       "30队分A/B组各15队：组内单循环15个比赛日（每队14场、轮空1次）+跨组德比1轮+附加赛3轮，共19个比赛日；现实每年Apertura与Clausura两届同构赛事，本表为一届结构",
       rows, "152_阿根廷联赛_赛程.csv")

# ---------- 哥伦比亚：单循环19轮+季后赛两回合 ----------
nm = nm_by_ids("576", draw_order("576"))
rows = rows_new()
rounds20, _ = single_rr(20)
for md, pairs in enumerate(parity_orient(rounds20), 1):   # 单循环19轮，主客差恒±1
    add_round(rows, md, f"第{md}轮", [(nm[a], nm[b]) for a, b in pairs])
for md, label, ms in [
    (20, "1/4决赛·首回合", [("第1名种子", "第8名种子"), ("第2名种子", "第7名种子"), ("第3名种子", "第6名种子"), ("第4名种子", "第5名种子")]),
    (21, "1/4决赛·次回合", [("第8名种子", "第1名种子"), ("第7名种子", "第2名种子"), ("第6名种子", "第3名种子"), ("第5名种子", "第4名种子")]),
    (22, "半决赛·首回合", [("1/4决赛1胜者", "1/4决赛4胜者"), ("1/4决赛2胜者", "1/4决赛3胜者")]),
    (23, "半决赛·次回合", [("1/4决赛4胜者", "1/4决赛1胜者"), ("1/4决赛3胜者", "1/4决赛2胜者")]),
    (24, "决赛·首回合", [("半决赛1胜者", "半决赛2胜者")]),
    (25, "决赛·次回合", [("半决赛2胜者", "半决赛1胜者")]),
]:
    for h, a in ms:
        ko_row(rows, md, label, h, a, note="对阵按常规赛名次排定")
finish("576", "联赛",
       "20队：单循环19轮+季后赛6轮（1/4决赛/半决赛/决赛均主客两回合，按名次对位），共25个比赛日；现实为Apertura/Clausura双赛事制，本表为一届结构",
       rows, "576_哥伦比亚联赛_赛程.csv")

# ================= 杯赛 =================
def cup_with_groups(lid, typ, group_map, double, ko_plan, desc, note_group=""):
    """group_map: 组名->team_id列表；ko_plan: [(md,label,[(h,a),...],note),...]"""
    ids = [t[0] for t in TEAMS[lid]]
    id2nm = dict(zip(ids, nm_list(lid)))
    rows = rows_new()
    for letter, g in group_map.items():
        group_stage_rows(rows, letter, g, id2nm, double=double)
    for md, label, ms, note in ko_plan:
        for h, a in ms:
            ko_row(rows, md, label, h, a, note)
    finish(lid, typ, desc, rows, f"{lid}_{LEAGUES[lid]['cn']}_赛程.csv")


def snake(ids, k):
    groups = [[] for _ in range(k)]
    for i, tid in enumerate(ids):
        g = i % (2 * k)
        groups[g if g < k else 2 * k - 1 - g].append(tid)
    return groups


def L(ids, letter_list):
    return {letter: grp for letter, grp in zip(letter_list, ids)}


# 欧洲杯
ids = [t[0] for t in TEAMS["200"]]
euro_r16 = [("A组第1", "C组第3"), ("C组第1", "A组第3"), ("E组第1", "B组第3"), ("F组第1", "D组第3"),
            ("B组第1", "F组第2"), ("D组第1", "E组第2"), ("A组第2", "B组第2"), ("C组第2", "D组第2")]
euro_ko = [
    (4, "1/8决赛", euro_r16, "每组前2名+4个最佳第3名晋级，对阵按规程名次对位"),
    (5, "1/4决赛", [("1/8决赛1胜者", "1/8决赛2胜者"), ("1/8决赛3胜者", "1/8决赛4胜者"),
                    ("1/8决赛5胜者", "1/8决赛6胜者"), ("1/8决赛7胜者", "1/8决赛8胜者")], "单场决胜"),
    (6, "半决赛", [("1/4决赛1胜者", "1/4决赛2胜者"), ("1/4决赛3胜者", "1/4决赛4胜者")], "单场决胜"),
    (7, "决赛", [("半决赛1胜者", "半决赛2胜者")], "单场决胜；欧洲杯无季军赛"),
]
cup_with_groups("200", "国家队杯赛", L(snake(ids, 6), "ABCDEF"), False, euro_ko,
                "24队蛇形分6组×4：小组赛3轮（每组前2+4个最佳第3晋级）+1/8决赛/1/4决赛/半决赛/决赛各1个比赛日，共7个比赛日（欧洲杯赛制）",
                note_group="分组为按队伍表顺序蛇形编排（虚拟抽签）")

# 美洲杯
ids = [t[0] for t in TEAMS["210"]]
copa_ko = [
    (4, "1/4决赛", [("A组第1", "B组第2"), ("C组第1", "D组第2"), ("B组第1", "A组第2"), ("D组第1", "C组第2")], "单场决胜"),
    (5, "半决赛", [("1/4决赛1胜者", "1/4决赛2胜者"), ("1/4决赛3胜者", "1/4决赛4胜者")], "单场决胜"),
    (6, "季军赛", [("半决赛1负者", "半决赛2负者")], "单场决胜"),
    (7, "决赛", [("半决赛1胜者", "半决赛2胜者")], "单场决胜"),
]
cup_with_groups("210", "国家队杯赛", L(snake(ids, 4), "ABCD"), False, copa_ko,
                "16队蛇形分4组×4：小组赛3轮（每组前2晋级）+1/4决赛/半决赛/季军赛/决赛各1个比赛日，共7个比赛日（美洲杯赛制）",
                note_group="分组为按队伍表顺序蛇形编排（虚拟抽签）")

# 非洲杯（2025 摩洛哥真实分组，已联网核实）
afcon_groups = L([
    ["81952", "82987", "83003", "88045"],   # A 摩洛哥/马里/赞比亚/科摩罗
    ["81954", "81957", "82961", "87984"],   # B 埃及/南非/安哥拉/津巴布韦
    ["81955", "81953", "88069", "88068"],   # C 尼日利亚/突尼斯/乌干达/坦桑尼亚
    ["81958", "87982", "88041", "87981"],   # D 塞内加尔/刚果（金）/贝宁/博茨瓦纳
    ["82960", "82964", "88047", "88067"],   # E 阿尔及利亚/布基纳法索/赤道几内亚/苏丹
    ["82971", "81956", "87983", "88059"],   # F 科特迪瓦/喀麦隆/加蓬/莫桑比克
], "ABCDEF")
cup_with_groups("221", "国家队杯赛", afcon_groups, False, [
    (4, "1/8决赛", euro_r16, "每组前2名+4个最佳第3名晋级，对阵按规程名次对位"),
    (5, "1/4决赛", [("1/8决赛1胜者", "1/8决赛2胜者"), ("1/8决赛3胜者", "1/8决赛4胜者"),
                    ("1/8决赛5胜者", "1/8决赛6胜者"), ("1/8决赛7胜者", "1/8决赛8胜者")], "单场决胜"),
    (6, "半决赛", [("1/4决赛1胜者", "1/4决赛2胜者"), ("1/4决赛3胜者", "1/4决赛4胜者")], "单场决胜"),
    (7, "季军赛", [("半决赛1负者", "半决赛2负者")], "单场决胜"),
    (8, "决赛", [("半决赛1胜者", "半决赛2胜者")], "单场决胜"),
], "24队6组×4（2025摩洛哥非洲杯真实分组）：小组赛3轮（每组前2+4个最佳第3晋级）+1/8决赛/1/4决赛/半决赛/季军赛/决赛，共8个比赛日")

# 亚冠精英联赛（东/西亚区各12队：联赛阶段8轮+1/8决赛两回合+决赛周，已联网核实）
nm = nm_list("101")
ids101 = [t[0] for t in TEAMS["101"]]
EAST101 = {"17877", "22049", "18756", "16666", "22297", "21332",
           "22157", "16543", "20478", "21557", "20558", "16542"}
ze = [t for t in ids101 if t in EAST101]
zw = [t for t in ids101 if t not in EAST101]
assert len(ze) == len(zw) == 12
rows = rows_new()
for zone, tag in ((ze, "东区"), (zw, "西区")):
    znm = [nm[ids101.index(t)] for t in zone]
    rounds, _ = single_rr(12)
    sched = euler_orient(rounds[:8])   # 联赛阶段 8 场，欧拉定向保证每队 4主4客
    hc = Counter()
    for pairs in sched:
        for h, _ in pairs:
            hc[h] += 1
    assert all(v == 4 for v in hc.values()), (tag, hc)
    for k, pairs in enumerate(sched, 1):
        add_round(rows, k, f"联赛阶段第{k}轮（{tag}）", [(znm[a], znm[b]) for a, b in pairs])
e_seed = [f"东区联赛阶段第{k}名" for k in range(1, 9)]
w_seed = [f"西区联赛阶段第{k}名" for k in range(1, 9)]
r16_1 = [(e_seed[7 - i], e_seed[i]) for i in range(4)] + [(w_seed[7 - i], w_seed[i]) for i in range(4)]
r16_2 = [(e_seed[i], e_seed[7 - i]) for i in range(4)] + [(w_seed[i], w_seed[7 - i]) for i in range(4)]
for md, label, ms, note in [
    (9, "1/8决赛·首回合", r16_1, "区内种子对位（1v8/2v7/3v6/4v5），低名次先主"),
    (10, "1/8决赛·次回合", r16_2, "高名次次回合主场"),
    (11, "决赛周1/4决赛（单场）", [("1/8决赛1胜者", "1/8决赛5胜者"), ("1/8决赛2胜者", "1/8决赛6胜者"),
                                   ("1/8决赛3胜者", "1/8决赛7胜者"), ("1/8决赛4胜者", "1/8决赛8胜者")], "跨区单场决胜"),
    (12, "决赛周半决赛（单场）", [("1/4决赛1胜者", "1/4决赛2胜者"), ("1/4决赛3胜者", "1/4决赛4胜者")], "单场决胜"),
    (13, "决赛（单场）", [("半决赛1胜者", "半决赛2胜者")], "单场决胜"),
]:
    for h, a in ms:
        ko_row(rows, md, label, h, a, note)
finish("101", "洲际俱乐部杯赛",
       "24队东/西亚区各12队：联赛阶段8轮（区内对手，每队4主4客）+1/8决赛两回合（区内按名次对位）+决赛周1/4决赛/半决赛/决赛单场，共13个比赛日（2024/25起亚冠精英赛制）",
       rows, "101_亚足联冠军精英联赛_赛程.csv")

# 亚冠二级联赛（32队8组×4主客双循环6轮+淘汰赛，已联网核实）
ids = [t[0] for t in TEAMS["703"]]
r16_2l = [("A组第1", "B组第2"), ("B组第1", "A组第2"), ("C组第1", "D组第2"), ("D组第1", "C组第2"),
          ("E组第1", "F组第2"), ("F组第1", "E组第2"), ("G组第1", "H组第2"), ("H组第1", "G组第2")]
cup_with_groups("703", "洲际俱乐部杯赛", L(snake(ids, 8), "ABCDEFGH"), True, [
    (7, "1/8决赛·首回合", r16_2l, "组首名对邻组次名，次名先主"),
    (8, "1/8决赛·次回合", [(b, a) for a, b in r16_2l], "首名次回合主场"),
    (9, "1/4决赛·首回合", [("1/8决赛1胜者", "1/8决赛2胜者"), ("1/8决赛3胜者", "1/8决赛4胜者"),
                            ("1/8决赛5胜者", "1/8决赛6胜者"), ("1/8决赛7胜者", "1/8决赛8胜者")], "两回合"),
    (10, "1/4决赛·次回合", [("1/8决赛2胜者", "1/8决赛1胜者"), ("1/8决赛4胜者", "1/8决赛3胜者"),
                             ("1/8决赛6胜者", "1/8决赛5胜者"), ("1/8决赛8胜者", "1/8决赛7胜者")], "两回合"),
    (11, "半决赛·首回合", [("1/4决赛1胜者", "1/4决赛2胜者"), ("1/4决赛3胜者", "1/4决赛4胜者")], "两回合"),
    (12, "半决赛·次回合", [("1/4决赛2胜者", "1/4决赛1胜者"), ("1/4决赛4胜者", "1/4决赛3胜者")], "两回合"),
    (13, "决赛（单场）", [("半决赛1胜者", "半决赛2胜者")], "单场决胜"),
], "32队8组×4：小组赛主客双循环6轮（每组前2晋级）+1/8决赛/1/4决赛/半决赛两回合（6轮）+决赛单场，共13个比赛日（2024/25起亚冠二级赛制）",
    note_group="分组为按队伍表顺序蛇形编排（虚拟抽签）")

# 亚足联亚洲预选赛（18队，2026周期第三轮真实分组）
q_groups = L([
    ["49207", "50336", "50184", "50178", "54903", "50164"],  # A 伊朗/乌兹别克斯坦/阿联酋/卡塔尔/吉尔吉斯斯坦/朝鲜
    ["49205", "50162", "50163", "50174", "54909", "50165"],  # B 韩国/伊拉克/约旦/阿曼/巴勒斯坦/科威特
    ["49204", "49209", "49208", "50154", "49206", "54902"],  # C 日本/澳大利亚/沙特阿拉伯/巴林/中国/印度尼西亚
], "ABC")
cup_with_groups("192", "国家队预选赛", q_groups, True, [
    (11, "第四轮第1比赛日", [("A组第3", "A组第4"), ("B组第3", "C组第3")], "第1组：A3/A4/B4；第2组：B3/C3/C4（单循环，按第三轮名次）"),
    (12, "第四轮第2比赛日", [("A组第4", "B组第4"), ("C组第3", "C组第4")], "各组第3场比赛日轮换出场"),
    (13, "第四轮第3比赛日", [("B组第4", "A组第3"), ("C组第4", "B组第3")], "各组第1名晋级世界杯，第2名进入附加赛"),
    (14, "AFC附加赛·首回合", [("第四轮第1组第2", "第四轮第2组第2")], "胜者进入洲际附加赛"),
    (15, "AFC附加赛·次回合", [("第四轮第2组第2", "第四轮第1组第2")], "胜者进入洲际附加赛"),
], "18队（第三轮真实分组A/B/C各6队）：组内主客双循环10轮+第四轮2组×3队单循环3轮+AFC附加赛两回合2轮，共15个比赛日（2026世界杯亚洲区赛制）")

# ================= 新增杯赛（欧战 + 五大联赛国内杯赛/超级杯） =================
import cup_defs
cup_defs.main(league_rounds=ROUND_COUNT,
              league_names={lid: LEAGUES[lid]["cn"] for lid in ROUND_COUNT})
CUP_ROWS = read_csv(os.path.join("schedule", "cup.csv"))

# ================= 总览 =================
with open(os.path.join(OUT, "00_赛程总览.csv"), "w", encoding="utf-8-sig", newline="") as f:
    w = csv.writer(f)
    w.writerow(["League_id", "赛事名称", "类型", "参赛队数", "比赛日数", "赛制说明", "赛程文件"])
    for r in read_csv("league.csv"):
        lid = r["League_id"].strip()
        if not lid:
            continue
        cn = r["league_cn"].strip()
        if lid in ("65542", "65550", "65543"):
            w.writerow([lid, cn, "非赛事合集", len(TEAMS.get(lid, [])), 0,
                        "游戏内未分配联赛/杯赛的球队合集（欧洲合集含德甲等未授权球队），无赛程", ""])
            continue
        for item in results:
            if item[0] == lid:
                w.writerow([lid, cn, item[2], item[3], item[4], item[5], item[6]])
                break
    for r in CUP_ROWS:      # 新增杯赛（欧战/国内杯赛/超级杯，赛制与模拟结果见 cup.csv 与 *_结果.csv）
        w.writerow([r["comp_id"], r["comp_cn"], r["comp_type"], r["teams"], r["matchdays"],
                    r["format"] + "｜参赛与结果见 " + r["schedule_file"] + "，模拟决赛榜见 02_杯赛决赛榜.csv",
                    r["schedule_file"]])

print(f"生成 {len(results)} 个赛程文件 + {len(CUP_ROWS)} 项杯赛 + 00_赛程总览.csv")
for lid, cn, typ, n, m, d, fname in results:
    print(f"{lid:>6} {cn:<24} {typ:<9} {n:>3}队 {m:>3}比赛日  {fname}")
for r in CUP_ROWS:
    print(f"{r['comp_id']:>6} {r['comp_cn']:<24} {r['comp_type']:<9} {r['teams']:>3}队 {r['matchdays']:>3}比赛日  {r['schedule_file']}")
