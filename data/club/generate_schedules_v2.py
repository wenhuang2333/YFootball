#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
YFootball2027 2026/27 全量赛事赛程与确定性模拟管线（v2）
覆盖：
  - 12 个核心联赛（6 顶级：英/西/意/德/法/中超 + 6 次级：英冠/西乙/意乙/德乙/法乙/中甲）
  - 19 项洲际/国内杯赛与超级杯：
      901 欧冠 (36队 2026-27官方名单，8轮瑞士轮+附加赛+淘汰赛)
      902 欧联 (36队，含2026-27官方五大联赛12队)
      903 欧协联 (36队，含2026-27官方五大联赛5队)
      904 欧洲超级杯 (2队)
      101 亚冠精英 (32队：东/西亚各16队 8轮瑞士轮+淘汰赛；含海港20478/国安16679)
      703 亚冠二级 (32队：8组×4双循环+淘汰赛；含申花21557)
      911/912/913 英格兰足总杯/联赛杯/社区盾
      921/922 西班牙国王杯/西超杯
      931/932 德国杯 (德甲18+德乙18=36队)/德超杯
      941/942 法国杯/法超杯
      951/952 意大利杯/意超杯
      961/962 中国足协杯 (中超16+中甲16=32队)/中国足协超级杯
  - 严格复用 season_calendar.py 的奇数日联赛/偶数日杯赛规则，硬校验「同队同日绝不双赛」
  - 输出 CSV 到 data/club/schedule/ + 运行时统一 JSON 到 YFootball2027Unreal/Content/Data/season_schedules_v2.json
"""
import csv
import json
import os
import sys
from collections import defaultdict
from pathlib import Path

CLUB_DIR = Path(__file__).resolve().parent
ROOT = CLUB_DIR.parent.parent
OUT = CLUB_DIR / "schedule"
UE_DATA = ROOT / "YFootball2027Unreal" / "Content" / "Data"

sys.path.insert(0, str(CLUB_DIR))
import clubs_v2_seed as seed
import cup_engine as ce
import season_calendar as sc

SEED = 20262027
CORE_LEAGUES = ["113", "119", "116", "110", "122", "130", "337", "340", "346", "343", "310", "330"]

# 同国回避映射（联赛 -> 国家代码）
LEAGUE_COUNTRY = {
    "113": "ENG", "337": "ENG", "119": "ESP", "340": "ESP",
    "116": "ITA", "346": "ITA", "110": "GER", "310": "GER",
    "122": "FRA", "343": "FRA", "130": "CHN", "330": "CHN",
    "125": "NED", "128": "POR", "476": "TUR", "566": "BEL",
    "518": "SCO", "473": "SUI", "549": "DEN", "266": "JPN",
    "269": "JPN", "694": "KOR", "585": "THA", "759": "MAS",
    "65542": "OTH",
}

# 扩展波次表（含亚冠与足协杯）
EXT_DOM_WAVE_START = {
    "911": 2, "912": 1, "921": 2, "931": 3, "941": 2, "951": 2, "961": 2,
    "703": 1,
}


def ext_comp_wave(comp_id: str, round_idx: int):
    if comp_id in ("901", "902", "903"):
        return sc.EURO_WAVES.get(round_idx, round_idx), 0
    if comp_id == "101":
        # 亚冠精英：8 轮瑞士轮 + R16(2回合) + QF + SF + F
        acle_waves = {1: 0, 2: 1, 3: 2, 4: 3, 5: 4, 6: 5, 7: 6, 8: 7, 9: 11, 10: 12, 11: 15, 12: 18, 13: 21}
        return acle_waves.get(round_idx, round_idx), 0
    if comp_id == "703":
        # 亚冠二级：6 轮小组 + R16(2) + QF(2) + SF(2) + F
        acl2_waves = {1: 0, 2: 1, 3: 2, 4: 3, 5: 4, 6: 5, 7: 11, 8: 12, 9: 14, 10: 15, 11: 17, 12: 18, 13: 21}
        return acl2_waves.get(round_idx, round_idx), 1
    if comp_id == "904":
        return -2, 0
    if comp_id in ("913", "942", "932", "962"):
        return -2, 1
    if comp_id in ("922", "952"):
        return 10 + round_idx, 2
    return EXT_DOM_WAVE_START.get(comp_id, 4) + 2 * (round_idx - 1), 1


def build_double_rr(team_ids: list[str], rng: ce.SeededRandom) -> list[list[tuple[str, str]]]:
    """标准圆桌法双循环赛程生成器，返回 rounds[r] = [(home_id, away_id), ...]"""
    teams = rng.shuffle(list(team_ids))
    if len(teams) % 2 == 1:
        teams.append(None)
    n = len(teams)
    half = n // 2
    first_leg = []
    cur = list(teams)
    for r in range(n - 1):
        pairs = []
        for i in range(half):
            a, b = cur[i], cur[n - 1 - i]
            if a is None or b is None:
                continue
            if (r + i) % 2 == 0:
                pairs.append((a, b))
            else:
                pairs.append((b, a))
        first_leg.append(pairs)
        cur = [cur[0]] + [cur[-1]] + cur[1:-1]
    second_leg = [[(b, a) for (a, b) in rnd] for rnd in first_leg]
    return first_leg + second_leg


def build_swiss_rounds(teams: list[str], rounds_n: int, country_of: dict, rng: ce.SeededRandom) -> list[list[tuple[str, str]]]:
    """为 36/16 队瑞士轮生成 rounds_n 轮对阵（尽量同国回避、每队不重复对手、主客均衡）。"""
    n = len(teams)
    assert n % 2 == 0 and n > rounds_n
    used_pairs = set()
    home_cnt = {t: 0 for t in teams}
    all_rounds = []

    for r in range(rounds_n):
        best_pairs = None
        for _attempt in range(80):
            pool = rng.shuffle(list(teams))
            pairs = []
            ok = True
            while pool:
                a = pool.pop(0)
                # Prefer not played before AND different country
                cand_idx = None
                fallback_idx = None
                for i, b in enumerate(pool):
                    key = (a, b) if a < b else (b, a)
                    if key in used_pairs:
                        continue
                    if fallback_idx is None:
                        fallback_idx = i
                    if country_of.get(a, a) != country_of.get(b, b):
                        cand_idx = i
                        break
                pick = cand_idx if cand_idx is not None else fallback_idx
                if pick is None:
                    ok = False
                    break
                b = pool.pop(pick)
                if home_cnt[a] <= home_cnt[b]:
                    pairs.append((a, b))
                else:
                    pairs.append((b, a))
            if ok:
                best_pairs = pairs
                break
        if best_pairs is None:
            # Deterministic fallback ignoring repeat constraint for final edge slot
            pool = list(teams)
            best_pairs = [(pool[2 * i], pool[2 * i + 1]) for i in range(n // 2)]
        for a, b in best_pairs:
            used_pairs.add((a, b) if a < b else (b, a))
            home_cnt[a] += 1
        all_rounds.append(best_pairs)
    return all_rounds


def make_strength_map(clubs_by_id: dict, rosters: dict) -> dict:
    """从 rosters_v2.json 构建 (atk, mid, def, gk, best11) 实力代理值。"""
    out = {}
    for tid, ci in clubs_by_id.items():
        ps = rosters.get(tid, [])
        if not ps:
            base = float(ci.get("squad_mean_ovr", 58.0))
            out[tid] = (base, base, base, base, base)
            continue
        ps_sorted = sorted(ps, key=lambda x: -x["ovr"])
        att = [p["ovr"] for p in ps_sorted if p["zone"] == "ATT"][:3]
        mid = [p["ovr"] for p in ps_sorted if p["zone"] == "MID"][:4]
        dfn = [p["ovr"] for p in ps_sorted if p["zone"] == "DEF"][:4]
        gks = [p["ovr"] for p in ps_sorted if p["zone"] == "GK"][:1]
        mean = lambda xs, d: (sum(xs) / len(xs)) if xs else d
        b11 = sum(p["ovr"] for p in ps_sorted[:11]) / max(1, min(11, len(ps_sorted)))
        out[tid] = (mean(att, b11), mean(mid, b11), mean(dfn, b11), mean(gks, b11), b11)
    return out


def main():
    clubs_doc = json.loads((CLUB_DIR / "clubs_v2.json").read_text(encoding="utf-8"))
    leagues_doc = json.loads((CLUB_DIR / "leagues_v2.json").read_text(encoding="utf-8"))
    rosters_doc = json.loads((CLUB_DIR / "rosters_v2.json").read_text(encoding="utf-8"))

    clubs_by_id = {c["team_id"]: c for c in clubs_doc["clubs"]}
    rosters = rosters_doc["rosters"]
    strength = make_strength_map(clubs_by_id, rosters)
    leagues_by_id = {l["league_id"]: l for l in leagues_doc["leagues"]}
    name_of = lambda tid: clubs_by_id[tid]["name_cn"] if tid in clubs_by_id else str(tid)
    country_of = {tid: LEAGUE_COUNTRY.get(ci.get("orig_league_id") if ci.get("league_id") in ("101", "703") else ci["league_id"], "OTH") for tid, ci in clubs_by_id.items()}
    for tid in seed.CSL_EXISTING_MAP:
        country_of[tid] = "CHN"
    for tid in ("9501", "9502", "9503", "9504", "9505", "9506", "9507", "9508"):
        country_of[tid] = f"UEFA_{tid}"

    # 1. 生成 12 核心联赛双循环赛程 + 模拟初始积分榜（供预览）
    OUT.mkdir(parents=True, exist_ok=True)
    league_schedules = {}     # lid -> list of rounds [{round, matchday, matches: [[h,a],...]}]
    league_rounds_count = {}
    league_names = {}
    standings_csv_rows = []
    overview_rows = []
    booked_global = defaultdict(set)  # matchday -> set of team_id

    for lid in CORE_LEAGUES:
        linfo = leagues_by_id[lid]
        tids = [t for t, c in clubs_by_id.items() if c["league_id"] == lid]
        tids.sort()
        rng = ce.SeededRandom(SEED, f"league_{lid}")
        rr = build_double_rr(tids, rng)
        league_rounds_count[lid] = len(rr)
        league_names[lid] = linfo["name_cn"]

        csv_rows = []
        rnd_objs = []
        for r_idx, pairs in enumerate(rr, 1):
            md = sc.league_day(r_idx)
            m_list = []
            for h, a in pairs:
                assert h not in booked_global[md] and a not in booked_global[md], f"League double-book {lid} md={md} {h}/{a}"
                booked_global[md].add(h)
                booked_global[md].add(a)
                csv_rows.append([md, f"第{r_idx}轮", name_of(h), name_of(a), ""])
                m_list.append([h, a])
            rnd_objs.append({"round": r_idx, "name": f"第{r_idx}轮", "matchday": md, "matches": m_list})
        league_schedules[lid] = rnd_objs

        fname = f"{lid}_{linfo['name_cn']}_赛程.csv"
        with open(OUT / fname, "w", encoding="utf-8-sig", newline="") as f:
            w = csv.writer(f)
            w.writerow(["比赛日", "轮次", "主队", "客队", "备注"])
            w.writerows(csv_rows)
        overview_rows.append([lid, linfo["name_cn"], "联赛", len(tids), len(rr), f"{len(tids)}队主客双循环，共{len(rr)}个比赛日", fname])

        # Season preview standings (all zeros for Season 1 start; separate simulated reference in 01_联赛积分榜.csv)
        sim_rng = ce.SeededRandom(SEED, f"sim_league_{lid}")
        tbl = {t: [0, 0, 0, 0, 0, 0] for t in tids}  # p,w,d,l,gf,ga
        for rnd in rnd_objs:
            for h, a in rnd["matches"]:
                gh, ga = ce.sim_goals(sim_rng, h, a, strength)
                tbl[h][0] += 1; tbl[a][0] += 1
                tbl[h][4] += gh; tbl[h][5] += ga
                tbl[a][4] += ga; tbl[a][5] += gh
                if gh > ga: tbl[h][1] += 1; tbl[a][3] += 1
                elif gh < ga: tbl[a][1] += 1; tbl[h][3] += 1
                else: tbl[h][2] += 1; tbl[a][2] += 1
        ranked = sorted(tids, key=lambda t: (-(tbl[t][1] * 3 + tbl[t][2]), -(tbl[t][4] - tbl[t][5]), -tbl[t][4], t))
        for pos, t in enumerate(ranked, 1):
            p_, w_, d_, l_, gf, ga = tbl[t]
            standings_csv_rows.append([lid, pos, name_of(t), p_, w_, d_, l_, gf, ga, gf - ga, w_ * 3 + d_])

    league_max_round = max(league_rounds_count.values())

    # 2. 构建 19 项杯赛/洲际/超级杯（全部使用真实 team_id 池，无虚构重复球队）
    def pool_sorted(lid: str) -> list[str]:
        tids = [t for t, c in clubs_by_id.items() if c["league_id"] == lid]
        tids.sort(key=lambda t: (-strength[t][4], t))
        return tids

    def fill_unique(base: list[str], candidates: list[str], target_n: int, exclude: set) -> list[str]:
        out = []
        seen = set(exclude)
        for t in base + candidates:
            if t not in seen and t in clubs_by_id:
                out.append(t)
                seen.add(t)
                if len(out) == target_n:
                    break
        return out

    used_uefa = set()
    ucl_teams = fill_unique(seed.UCL_2026_27_TEAMS, [], 36, set())
    used_uefa |= set(ucl_teams)

    other_eur_lids = ["125", "128", "476", "566", "518", "473", "549", "113", "119", "116", "110", "122"]
    eur_cands = []
    for ol in other_eur_lids:
        eur_cands.extend(pool_sorted(ol))
    uel_teams = fill_unique(seed.UEL_2026_27_TOP5, eur_cands, 36, used_uefa)
    used_uefa |= set(uel_teams)
    uecl_teams = fill_unique(seed.UECL_2026_27_TOP5, eur_cands, 36, used_uefa)

    # 亚冠精英 32 队：东亚 16 + 西亚 16（中国：海港20478 + 国安16679）
    east_lids = ["266", "694", "585", "759", "269"]
    east_pool = [t for lid in east_lids for t in pool_sorted(lid)]
    # Add existing East Asian clubs from 101/703
    east_101_703 = [t for t in pool_sorted("101") + pool_sorted("703") if any(k in clubs_by_id[t]["name_en"] for k in ("Buriram", "Johor", "Vissel", "Pohang", "Gamba", "Ratchaburi", "Machida", "Hiroshima", "Seoul", "Gangwon", "Ulsan", "Melbourne", "Bangkok", "Lion City", "Daejeon"))]
    west_101_703 = [t for t in pool_sorted("101") + pool_sorted("703") if t not in east_101_703 and t not in ("20478", "21557", "22049", "16679")]
    acle_east = fill_unique(seed.ACLE_2026_27_CHN + east_101_703, east_pool, 16, {"21557"})
    acle_west = fill_unique(west_101_703, [], 16, set(acle_east) | {"21557"})
    acle_teams = acle_east + acle_west
    assert len(acle_east) == 16 and len(acle_west) == 16, f"ACLE size mismatch: {len(acle_east)}/{len(acle_west)}"

    # 亚冠二级 32 队（含申花 21557；与亚冠精英严格互斥）
    acl2_pool = [t for t in pool_sorted("703") + pool_sorted("101") + east_pool if t not in acle_teams]
    acl2_teams = fill_unique(seed.ACL2_2026_27_CHN + ["22049"], acl2_pool, 32, set(acle_teams))
    assert len(acl2_teams) == 32, f"ACL2 size mismatch: {len(acl2_teams)}"

    # 国内杯赛定义
    cup_specs = [
        dict(cid="901", cn="欧洲冠军联赛", en="UEFA Champions League", country="欧洲", typ="洲际俱乐部杯赛",
             mode="swiss_uefa", teams=ucl_teams, swiss_rounds=8,
             desc="2026-27 官方36队瑞士轮8轮（4主4客、同国回避）：前8直通16强，9-24两回合附加赛，1/8-半决赛两回合，决赛中立场单场"),
        dict(cid="902", cn="欧足联欧洲联赛", en="UEFA Europa League", country="欧洲", typ="洲际俱乐部杯赛",
             mode="swiss_uefa", teams=uel_teams, swiss_rounds=8,
             desc="36队瑞士轮8轮（含2026-27五大联赛12队）：前8直通16强，9-24两回合附加赛，淘汰赛两回合+决赛单场"),
        dict(cid="903", cn="欧足联协会联赛", en="UEFA Conference League", country="欧洲", typ="洲际俱乐部杯赛",
             mode="swiss_uefa", teams=uecl_teams, swiss_rounds=6,
             desc="36队瑞士轮6轮（含2026-27五大联赛5队）：前8直通16强，9-24两回合附加赛，淘汰赛两回合+决赛单场"),
        dict(cid="904", cn="欧洲超级杯", en="UEFA Super Cup", country="欧洲", typ="超级杯",
             mode="super2", teams=["114", "107"], straight_pens=True,
             desc="欧冠卫冕冠军(巴黎圣日耳曼) vs 欧联卫冕冠军(阿斯顿维拉)，单场中立场，90分钟平局直接点球"),
        dict(cid="101", cn="亚足联冠军精英联赛", en="AFC Champions League Elite", country="亚洲", typ="洲际俱乐部杯赛",
             mode="swiss_acle", east=acle_east, west=acle_west, teams=acle_teams, swiss_rounds=8,
             desc="2026-27扩军32队（东/西亚各16队，各区8轮瑞士轮4主4客、同国回避）：各区前8进16强两回合，1/4至决赛集中赛会单场决胜；中国代表：上海海港、北京国安"),
        dict(cid="703", cn="亚足联冠军二级联赛", en="AFC Champions League Two", country="亚洲", typ="洲际俱乐部杯赛",
             mode="group_ko", teams=acl2_teams,
             desc="32队分8组×4双循环6轮：每组前2进16强，1/8至半决赛两回合，决赛单场决胜；中国代表：上海申花"),
        dict(cid="911", cn="英格兰足总杯", en="FA Cup", country="英格兰", typ="国内杯赛",
             mode="ko_single", teams=pool_sorted("113") + pool_sorted("337"),
             desc="44队（英超20+英冠24），单场淘汰至决赛（加时+点球）"),
        dict(cid="912", cn="英格兰联赛杯", en="EFL Cup", country="英格兰", typ="国内杯赛",
             mode="ko_single", teams=pool_sorted("113") + pool_sorted("337"), two_leg_sf=True,
             desc="44队（英超20+英冠24），单场淘汰，半决赛两回合，决赛单场"),
        dict(cid="913", cn="英格兰社区盾", en="FA Community Shield", country="英格兰", typ="超级杯",
             mode="super2", teams=["101", "173"], straight_pens=True,
             desc="英超冠军 vs 足总杯冠军，单场中立场直接点球"),
        dict(cid="921", cn="西班牙国王杯", en="Copa del Rey", country="西班牙", typ="国内杯赛",
             mode="ko_single", teams=pool_sorted("119") + pool_sorted("340"), two_leg_sf=True,
             desc="42队（西甲20+西乙22），半决赛两回合，其余单场淘汰"),
        dict(cid="922", cn="西班牙超级杯", en="Supercopa de España", country="西班牙", typ="超级杯",
             mode="super4", teams=pool_sorted("119")[:4],
             desc="4队（联赛/杯赛冠亚军递补），半决赛+决赛单场加时点球"),
        dict(cid="931", cn="德国杯", en="DFB-Pokal", country="德国", typ="国内杯赛",
             mode="ko_single", teams=pool_sorted("110") + pool_sorted("310"),
             desc="36队（2026-27德甲18+德乙18真实完整阵容池），单场淘汰至柏林决赛"),
        dict(cid="932", cn="德国超级杯", en="DFL-Supercup", country="德国", typ="超级杯",
             mode="super2", teams=["127", "126"], straight_pens=True,
             desc="德甲冠军 vs 德国杯冠军，单场平局直接点球"),
        dict(cid="941", cn="法国杯", en="Coupe de France", country="法国", typ="国内杯赛",
             mode="ko_single", teams=pool_sorted("122") + pool_sorted("343"),
             desc="36队（法甲18+法乙18），单场淘汰至法兰西大球场决赛"),
        dict(cid="942", cn="法国超级杯", en="Trophée des Champions", country="法国", typ="超级杯",
             mode="super2", teams=["114", "181"], straight_pens=True,
             desc="法甲冠军 vs 法国杯冠军，单场平局直接点球"),
        dict(cid="951", cn="意大利杯", en="Coppa Italia", country="意大利", typ="国内杯赛",
             mode="ko_single", teams=pool_sorted("116") + pool_sorted("346"), two_leg_sf=True,
             desc="40队（意甲20+意乙20），半决赛两回合，其余单场淘汰"),
        dict(cid="952", cn="意大利超级杯", en="Supercoppa Italiana", country="意大利", typ="超级杯",
             mode="super4", teams=pool_sorted("116")[:4],
             desc="4队（联赛/杯赛冠亚军递补），半决赛+决赛单场加时点球"),
        dict(cid="961", cn="中国足协杯", en="Chinese FA Cup", country="中国", typ="国内杯赛",
             mode="ko_single", teams=pool_sorted("130") + pool_sorted("330"), cfa_mode=True,
             desc="32队（中超16+中甲16完整职业队池；现实含中乙/业余80队），5轮单场淘汰，前两轮平局直接点球，1/4决赛起加时+点球"),
        dict(cid="962", cn="中国足协超级杯", en="Chinese FA Super Cup", country="中国", typ="超级杯",
             mode="super2", teams=["20478", "16679"], straight_pens=False,
             desc="2025中超冠军(上海海港) vs 2025足协杯冠军(北京国安)，单场决胜（加时+点球）"),
    ]

    # 先构建每项杯赛的「轮次骨架」（含真实队赛程阶段 + 占位符淘汰赛阶段）
    def build_cup_rounds(spec: dict):
        cid = spec["cid"]
        rng = ce.SeededRandom(SEED, f"cup_{cid}")
        rounds = []  # list of dict(name, stage, matches: [[h_tok, a_tok, note]], legs=1)
        if spec["mode"] == "swiss_uefa":
            sw = build_swiss_rounds(spec["teams"], spec["swiss_rounds"], country_of, rng)
            for ri, pairs in enumerate(sw, 1):
                rounds.append({"name": f"联赛阶段第{ri}轮", "stage": "league", "matches": [[h, a, ""] for h, a in pairs]})
            rounds.extend([
                {"name": "淘汰赛附加赛·首回合", "stage": "ko", "matches": [[f"R:第{24-i}名", f"R:第{9+i}名", "两回合"] for i in range(8)]},
                {"name": "淘汰赛附加赛·次回合", "stage": "ko", "matches": [[f"R:第{9+i}名", f"R:第{24-i}名", "两回合"] for i in range(8)]},
                {"name": "1/8决赛·首回合", "stage": "ko", "matches": [[f"R:附加赛胜者{i+1}", f"R:第{i+1}名", "两回合"] for i in range(8)]},
                {"name": "1/8决赛·次回合", "stage": "ko", "matches": [[f"R:第{i+1}名", f"R:附加赛胜者{i+1}", "两回合"] for i in range(8)]},
                {"name": "1/4决赛·首回合", "stage": "ko", "matches": [[f"R:1/8胜者{2*i+1}", f"R:1/8胜者{2*i+2}", "两回合"] for i in range(4)]},
                {"name": "1/4决赛·次回合", "stage": "ko", "matches": [[f"R:1/8胜者{2*i+2}", f"R:1/8胜者{2*i+1}", "两回合"] for i in range(4)]},
                {"name": "半决赛·首回合", "stage": "ko", "matches": [[f"R:1/4胜者{2*i+1}", f"R:1/4胜者{2*i+2}", "两回合"] for i in range(2)]},
                {"name": "半决赛·次回合", "stage": "ko", "matches": [[f"R:1/4胜者{2*i+2}", f"R:1/4胜者{2*i+1}", "两回合"] for i in range(2)]},
                {"name": "决赛", "stage": "final", "matches": [["R:半决赛胜者1", "R:半决赛胜者2", "单场中立场"]]},
            ])
        elif spec["mode"] == "swiss_acle":
            sw_e = build_swiss_rounds(spec["east"], 8, country_of, rng)
            sw_w = build_swiss_rounds(spec["west"], 8, country_of, rng)
            for ri in range(8):
                ms = [[h, a, "东亚区"] for h, a in sw_e[ri]] + [[h, a, "西亚区"] for h, a in sw_w[ri]]
                rounds.append({"name": f"分区联赛第{ri+1}轮", "stage": "league", "matches": ms})
            rounds.extend([
                {"name": "1/8决赛·首回合", "stage": "ko", "matches": [[f"R:东亚第{8-i}名", f"R:东亚第{i+1}名", "两回合"] for i in range(4)] + [[f"R:西亚第{8-i}名", f"R:西亚第{i+1}名", "两回合"] for i in range(4)]},
                {"name": "1/8决赛·次回合", "stage": "ko", "matches": [[f"R:东亚第{i+1}名", f"R:东亚第{8-i}名", "两回合"] for i in range(4)] + [[f"R:西亚第{i+1}名", f"R:西亚第{8-i}名", "两回合"] for i in range(4)]},
                {"name": "1/4决赛", "stage": "ko", "matches": [[f"R:1/8胜者{2*i+1}", f"R:1/8胜者{2*i+2}", "集中赛会单场"] for i in range(4)]},
                {"name": "半决赛", "stage": "ko", "matches": [[f"R:1/4胜者{2*i+1}", f"R:1/4胜者{2*i+2}", "集中赛会单场"] for i in range(2)]},
                {"name": "决赛", "stage": "final", "matches": [["R:半决赛胜者1", "R:半决赛胜者2", "集中赛会单场"]]},
            ])
        elif spec["mode"] == "group_ko":
            shuffled = rng.shuffle(list(spec["teams"]))
            groups = [shuffled[4 * i:4 * i + 4] for i in range(8)]
            g_legs = [build_double_rr(g, ce.SeededRandom(SEED, f"acl2_g{gi}")) for gi, g in enumerate(groups)]
            for ri in range(6):
                ms = []
                for gi in range(8):
                    for h, a in g_legs[gi][ri]:
                        ms.append([h, a, f"{chr(65+gi)}组"])
                rounds.append({"name": f"小组赛第{ri+1}轮", "stage": "group", "matches": ms})
            rounds.extend([
                {"name": "1/8决赛·首回合", "stage": "ko", "matches": [[f"R:{chr(65+(i+1)%8)}组第2", f"R:{chr(65+i)}组第1", "两回合"] for i in range(8)]},
                {"name": "1/8决赛·次回合", "stage": "ko", "matches": [[f"R:{chr(65+i)}组第1", f"R:{chr(65+(i+1)%8)}组第2", "两回合"] for i in range(8)]},
                {"name": "1/4决赛·首回合", "stage": "ko", "matches": [[f"R:1/8胜者{2*i+1}", f"R:1/8胜者{2*i+2}", "两回合"] for i in range(4)]},
                {"name": "1/4决赛·次回合", "stage": "ko", "matches": [[f"R:1/8胜者{2*i+2}", f"R:1/8胜者{2*i+1}", "两回合"] for i in range(4)]},
                {"name": "半决赛·首回合", "stage": "ko", "matches": [[f"R:1/4胜者{2*i+1}", f"R:1/4胜者{2*i+2}", "两回合"] for i in range(2)]},
                {"name": "半决赛·次回合", "stage": "ko", "matches": [[f"R:1/4胜者{2*i+2}", f"R:1/4胜者{2*i+1}", "两回合"] for i in range(2)]},
                {"name": "决赛", "stage": "final", "matches": [["R:半决赛胜者1", "R:半决赛胜者2", "单场决胜"]]},
            ])
        elif spec["mode"] == "super2":
            h, a = spec["teams"]
            note = "单场直接点球" if spec.get("straight_pens") else "单场加时+点球"
            rounds.append({"name": "决赛", "stage": "final", "matches": [[h, a, note]]})
        elif spec["mode"] == "super4":
            t = spec["teams"]
            rounds.append({"name": "半决赛", "stage": "ko", "matches": [[t[0], t[3], "单场中立场"], [t[1], t[2], "单场中立场"]]})
            rounds.append({"name": "决赛", "stage": "final", "matches": [["R:半决赛胜者1", "R:半决赛胜者2", "单场中立场"]]})
        else:  # ko_single (supports non-power-of-2 via Round 1 play-in to 32!)
            teams = list(spec["teams"])
            n = len(teams)
            # Determine next power of 2 <= n
            p2 = 1
            while p2 * 2 <= n:
                p2 *= 2
            play_in_games = n - p2
            sh = rng.shuffle(teams)
            r_idx = 1
            if play_in_games > 0:
                ms = []
                for i in range(play_in_games):
                    ms.append([sh[2 * i], sh[2 * i + 1], "单场淘汰"])
                rounds.append({"name": f"第{r_idx}轮（资格轮）", "stage": "ko", "matches": ms})
                r_idx += 1
            # Remaining bracket from p2 down to 2
            rem = p2
            while rem >= 2:
                if rem == 2:
                    rounds.append({"name": "决赛", "stage": "final", "matches": [["R:半决赛胜者1", "R:半决赛胜者2", "单场决胜"]]})
                elif rem == 4 and spec.get("two_leg_sf"):
                    rounds.append({"name": "半决赛·首回合", "stage": "ko", "matches": [["R:1/4胜者1", "R:1/4胜者2", "两回合"], ["R:1/4胜者3", "R:1/4胜者4", "两回合"]]})
                    rounds.append({"name": "半决赛·次回合", "stage": "ko", "matches": [["R:1/4胜者2", "R:1/4胜者1", "两回合"], ["R:1/4胜者4", "R:1/4胜者3", "两回合"]]})
                else:
                    lbl = "1/16决赛" if rem == 32 else ("1/8决赛" if rem == 16 else ("1/4决赛" if rem == 8 else ("半决赛" if rem == 4 else f"第{r_idx}轮")))
                    note = "单场直接点球" if (spec.get("cfa_mode") and rem >= 16) else "单场淘汰"
                    if r_idx == 1 and play_in_games == 0:
                        ms = [[sh[2 * i], sh[2 * i + 1], note] for i in range(rem // 2)]
                    else:
                        ms = [[f"R:上轮胜者{2*i+1}", f"R:上轮胜者{2*i+2}", note] for i in range(rem // 2)]
                    rounds.append({"name": lbl, "stage": "ko", "matches": ms})
                rem //= 2
                r_idx += 1
        return rounds

    # 3. 统一比赛日排程（偶数日杯赛，与所有联赛奇数日天然不冲突；同一池队不同杯赛间严格避免同日双赛！）
    built_cups = []
    slots = []
    for spec in cup_specs:
        rds = build_cup_rounds(spec)
        spec["rounds"] = rds
        built_cups.append(spec)
        for ri, rd in enumerate(rds, 1):
            w, ww = ext_comp_wave(spec["cid"], ri)
            slots.append((w, ww, spec["cid"], ri, rd["name"], set(spec["teams"])))
    slots.sort(key=lambda s: (s[0], s[1], s[2], s[3]))

    season_last = max(3, 2 * league_max_round - 1)
    max_wave = max((s[0] for s in slots), default=1)

    def wave_day(w):
        span = max(0, season_last - 4)
        return max(2, 2 + 2 * int(round(w * span / (2.0 * max_wave))))

    booked_cup = defaultdict(set)
    last_day = defaultdict(int)
    day_map = {}
    for w, _ww, cid, ri, _rname, pool in slots:
        d = max(2, last_day[cid] + 2, wave_day(w))
        if d % 2:
            d += 1
        while pool & booked_cup[d]:
            d += 2
        booked_cup[d] |= pool
        last_day[cid] = d
        day_map[(cid, ri)] = d

    # 4. 校验全局零双赛（合并联赛奇数日 + 杯赛偶数日）
    for d, pool in booked_cup.items():
        assert d % 2 == 0, f"Cup on odd matchday {d}!"
        assert not (pool & booked_global[d]), f"Double-booking across league/cup on day {d}!"
        booked_global[d] |= pool

    # 5. 输出全部杯赛 CSV、cup.csv、00_赛季日程总表.csv、00_赛程总览.csv、01_联赛积分榜.csv、02_杯赛决赛榜.csv
    cup_csv_rows = []
    finals_rows = []
    timeline_rows = []
    for lid, rcount in league_rounds_count.items():
        for r in range(1, rcount + 1):
            timeline_rows.append([sc.league_day(r), lid, league_names[lid], f"第{r}轮", "联赛（周末）"])

    cups_json = []
    for spec in built_cups:
        cid = spec["cid"]
        cn = spec["cn"]
        fname = f"{cid}_{cn}_赛程.csv"
        csv_rows = []
        rnd_json = []
        for ri, rd in enumerate(spec["rounds"], 1):
            md = day_map[(cid, ri)]
            rd["matchday"] = md
            timeline_rows.append([md, cid, cn, rd["name"], "超级杯" if spec["typ"] == "超级杯" else "杯赛（周中）"])
            for h, a, note in rd["matches"]:
                csv_rows.append([md, rd["name"], name_of(h) if h in clubs_by_id else h, name_of(a) if a in clubs_by_id else a, note])
            rnd_json.append({"round": ri, "name": rd["name"], "stage": rd["stage"], "matchday": md, "matches": rd["matches"]})
        with open(OUT / fname, "w", encoding="utf-8-sig", newline="") as f:
            w = csv.writer(f)
            w.writerow(["比赛日", "轮次", "主队", "客队", "备注"])
            w.writerows(csv_rows)

        md_span = max((rd["matchday"] for rd in spec["rounds"]), default=0)
        cup_csv_rows.append([cid, cn, spec["en"], spec["country"], spec["typ"], len(spec["teams"]), len(spec["rounds"]), spec["desc"], f"比赛日 2–{md_span}", fname, ""])
        overview_rows.append([cid, cn, spec["typ"], len(spec["teams"]), len(spec["rounds"]), spec["desc"], fname])

        # Quick representative final sim for 02_杯赛决赛榜.csv
        frng = ce.SeededRandom(SEED, f"final_{cid}")
        if spec["mode"] == "super2":
            h, a = spec["teams"]
            gh, ga, win, note = ce.sim_knockout_single(frng, h, a, strength, neutral=True, straight_pens=spec.get("straight_pens", False))
            ru = a if win == h else h
        else:
            top2 = sorted(spec["teams"], key=lambda t: (-strength[t][4], t))[:2]
            gh, ga, win, note = ce.sim_knockout_single(frng, top2[0], top2[1], strength, neutral=True)
            ru = top2[1] if win == top2[0] else top2[0]
        score = f"{gh}-{ga}" if win == (spec["teams"][0] if spec["mode"] == "super2" else top2[0]) else f"{ga}-{gh}"
        if note in ("加时", "点球决胜"):
            score += f"（{note}）"
        finals_rows.append([cid, cn, spec["typ"], name_of(win), name_of(ru), score, f"{len(spec['teams'])}队 / {len(spec['rounds'])}轮"])

        cups_json.append({
            "comp_id": cid,
            "name_cn": cn,
            "name_en": spec["en"],
            "country": spec["country"],
            "type": spec["typ"],
            "mode": spec["mode"],
            "team_count": len(spec["teams"]),
            "teams": spec["teams"],
            "east_teams": spec.get("east", []),
            "west_teams": spec.get("west", []),
            "rounds_count": len(spec["rounds"]),
            "format": spec["desc"],
            "ue_crest": f"leagues/{cid}.png" if (ROOT / "YFootball2027Unreal/Content/UI/Crests/leagues" / f"{cid}.png").exists() else "",
            "rounds": rnd_json,
        })

    timeline_rows.sort(key=lambda r: (r[0], str(r[1])))
    with open(OUT / "cup.csv", "w", encoding="utf-8-sig", newline="") as f:
        w = csv.writer(f)
        w.writerow(["comp_id", "comp_cn", "comp_en", "country", "comp_type", "teams", "matchdays", "format", "window", "schedule_file", "table_file"])
        w.writerows(cup_csv_rows)
    with open(OUT / "00_赛程总览.csv", "w", encoding="utf-8-sig", newline="") as f:
        w = csv.writer(f)
        w.writerow(["League_id", "赛事名称", "类型", "参赛队数", "比赛日数", "赛制说明", "赛程文件"])
        w.writerows(overview_rows)
    with open(OUT / "00_赛季日程总表.csv", "w", encoding="utf-8-sig", newline="") as f:
        w = csv.writer(f)
        w.writerow(["比赛日", "赛事id", "赛事名称", "轮次", "编排"])
        w.writerows(timeline_rows)
    with open(OUT / "01_联赛积分榜.csv", "w", encoding="utf-8-sig", newline="") as f:
        w = csv.writer(f)
        w.writerow(["League_id", "排名", "球队", "场次", "胜", "平", "负", "进球", "失球", "净胜球", "积分"])
        w.writerows(standings_csv_rows)
    with open(OUT / "02_杯赛决赛榜.csv", "w", encoding="utf-8-sig", newline="") as f:
        w = csv.writer(f)
        w.writerow(["comp_id", "赛事", "类型", "冠军", "亚军", "决赛比分", "规模"])
        w.writerows(finals_rows)

    # 6. 写出运行时统一赛程 JSON
    UE_DATA.mkdir(parents=True, exist_ok=True)
    sched_out = {
        "version": "2026.27-v2",
        "max_matchday": max(r[0] for r in timeline_rows),
        "league_schedules": league_schedules,
        "cups": cups_json,
    }
    (UE_DATA / "season_schedules_v2.json").write_text(json.dumps(sched_out, ensure_ascii=False), encoding="utf-8")
    (CLUB_DIR / "season_schedules_v2.json").write_text(json.dumps(sched_out, ensure_ascii=False), encoding="utf-8")

    # Summary print
    print(f"DONE generate_schedules_v2.py | leagues={len(league_schedules)} | cups={len(cups_json)} | max_matchday={sched_out['max_matchday']} | zero_double_bookings=PASS")
    for c in cups_json:
        mds = [r["matchday"] for r in c["rounds"]]
        print(f"  [{c['comp_id']}] {c['name_cn']}: {c['team_count']}队 / {c['rounds_count']}轮 | matchdays {min(mds)}–{max(mds)}")


if __name__ == "__main__":
    main()
