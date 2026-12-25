#!/usr/bin/env python3
"""YFootball2027 Attribute System v2.1 Pipeline:
- 216→232 deep attrs (928B), 26→30 server visible attrs, 28→32 UE5 stats.
- Peak → Lv.1 inverse scaling into strict non-overlapping star bands:
    1★: 42~56 | 2★: 57~62 | 3★: 63~68 | 4★: 69~73 | 5★: 74~78 (active)
    NOTE: history_player.xlsx was removed 2026-12-20 (schema reserved for admin upload).
  Preserves original star tier from peak potential (explicit cols: 星级, 原巅峰总评, Lv1缩放系数).
- Targeted wrong-profile peak fixes on top superstars while preserving iconic outlier identities.
- Rebalanced growth_v2 simulation table (Lv.1 → BaseCap → MaxLv Fame14 + BT5) for audit report.
"""
from __future__ import annotations

import argparse
import collections
import json
import math
import os
import shutil
import struct
from pathlib import Path
import openpyxl

ROOT = Path(os.environ.get("YF_PROJECT_ROOT", Path(__file__).resolve().parents[1]))
CAL_PATH = ROOT / "data/star5_calibration_v2.json"
BACKUP_DIR = ROOT / "data/backup_pre_attr_v2"
NOW_XLSX = ROOT / "data/now_player.xlsx"
HIST_XLSX = ROOT / "data/history_player.xlsx"
STARTER_JSON = ROOT / "YFootball2027Unreal/Content/Data/starter_database.json"
AUDIT_JSON = ROOT / "data/attr_v2_audit_report.json"

COL_TO_CODE = {
    "速度": "PAC", "爆发": "ACC", "体能": "STA", "精力": "ENG",
    "精力抗消耗能力": "E_END", "精力恢复速率": "E_REC", "力量": "STR",
    "灵活": "AGI", "平衡": "BAL", "弹跳": "JMP",
    "第一脚触球": "FTC", "控球": "BCT", "盘带": "DRB", "技术": "TEC", "护球": "BPR",
    "短传": "SPA", "长传": "LPA", "直塞": "THB", "传中": "CRO", "定位球传递": "SPD",
    "终结": "FIN", "射门力量": "SHP", "远射": "LSH", "凌空": "VOL", "头球": "HDG", "点球": "PEN",
    "抢断": "TCK", "滑铲": "SLT", "拦截": "INT", "盯人": "MRK", "解围": "CLR", "防守头球": "DHD",
    "任意球": "FKK", "角球": "CRN", "手抛球": "LTH",
    "视野": "VIS", "预判": "ANT", "决策": "DEC", "集中": "CON", "镇定": "CMP",
    "无球跑动": "OFB", "位置感": "POS", "团队合作": "TMW", "工作投入": "WRK", "侵略性": "AGG", "勇敢": "BRV",
    "灵气": "FLR", "创造力": "CRT", "稳定性": "CST", "抗压能力": "PRS", "领导力": "LDR", "纪律性": "DSC",
    "门将站位": "GKP", "门将反应": "GKR", "门将扑救": "GKD", "门将手型": "GKH", "门将高空": "GKA",
    "门将一对一": "GK1", "门将击球": "GKJ", "门将出球": "GKU", "门将出击": "GKS", "门将指挥": "GKC",
    "射门倾向": "T_SHO", "盘带倾向": "T_DRB", "直塞倾向": "T_THB", "传中倾向": "T_CRO",
    "长传倾向": "T_LPA", "冒险传球倾向": "T_RSK", "前插倾向": "T_FWD", "回撤倾向": "T_DRP",
    "持球倾向": "T_HLD", "压迫倾向": "T_PRS", "战术自由度": "T_FRD", "犯规倾向": "T_FUL",
    "风险偏好": "P_RSK", "情绪稳定": "P_EMO", "职业性": "P_PRO", "野心": "P_AMB",
    "团队意识": "P_TMO", "自信": "P_CNF", "大赛倾向": "P_BIG", "服从战术": "P_TAC",
    # New v2.0 raw base columns
    "脚下力量": "FWP", "防守意识": "DAW", "防守参与度": "DEN", "守门员扑救": "GKSAV",
}

TRAIT_TEND_IDX = [(0, 0), (1, 4), (2, 1), (3, 6), (4, 0), (5, 3), (6, 10)]
TRAIT_NAMES = ["重炮手", "长球专家", "惊人突破", "疾速子弹", "内切突破", "提前传中手", "魔术师"]

NEW_RAW_COLS = ["脚下力量", "防守意识", "防守参与度", "守门员扑救", "原总评", "星级", "原巅峰总评", "Lv1缩放系数"]

# Wrong-profile peak fixes ONLY (preserve iconic superstar outlier spikes!)
PEAK_FIXES_ACTIVE = {
    "Erling Haaland": {"LSH": 78, "FIN": 93, "SHP": 94, "CMP": 84, "VOL": 84, "HDG": 84, "OFB": 88, "ANT": 76, "PAC": 88, "ACC": 86, "STR": 88, "JMP": 79, "FWP": 92},
    "Kylian Mbappé": {"SHP": 87, "PAC": 92, "FIN": 89},
    "Victor Osimhen": {"LSH": 73, "FIN": 85, "SHP": 84},
    "Lionel Messi": {"SHP": 75},
}

# Ability codes inverse-scaled from Peak -> Lv.1 (keep energy, tendencies, personality untouched)
SCALE_CODES = {
    "PAC", "ACC", "STA", "STR", "AGI", "BAL", "JMP",
    "FTC", "BCT", "DRB", "TEC", "BPR",
    "SPA", "LPA", "THB", "CRO", "SPD",
    "FIN", "SHP", "LSH", "VOL", "HDG", "PEN",
    "TCK", "SLT", "INT", "MRK", "CLR", "DHD", "FKK", "CRN", "LTH",
    "VIS", "ANT", "DEC", "CON", "CMP", "OFB", "POS", "TMW", "WRK", "AGG", "BRV", "FLR", "CRT", "CST", "PRS", "LDR", "DSC",
    "GKP", "GKR", "GKD", "GKH", "GKA", "GK1", "GKJ", "GKU", "GKS", "GKC",
    "FWP", "DAW", "DEN", "GKSAV",
}
CODE_TO_COL = {v: k for k, v in COL_TO_CODE.items()}

BANDS_ACTIVE = {1: (42, 56), 2: (57, 62), 3: (63, 68), 4: (69, 73), 5: (74, 78)}
BANDS_HISTORY = {1: (42, 56), 2: (57, 62), 3: (63, 68), 4: (69, 73), 5: (74, 81)}
MAX_LEVEL_BY_STAR = {1: 35, 2: 48, 3: 62, 4: 80, 5: 99}
MUL_BY_STAR = {1: 7500, 2: 8800, 3: 10000, 4: 11500, 5: 13000}

def star_from_peak_ovr(peak_ovr: int) -> int:
    if peak_ovr >= 80: return 5
    if peak_ovr >= 75: return 4
    if peak_ovr >= 70: return 3
    if peak_ovr >= 65: return 2
    return 1

def target_lv1_ovr(peak_ovr: int, star: int, is_hist: bool) -> int:
    lo, hi = (BANDS_HISTORY if is_hist else BANDS_ACTIVE)[star]
    if not is_hist:
        p0, p1 = {1: (48, 64), 2: (65, 69), 3: (70, 74), 4: (75, 79), 5: (80, 87)}[star]
        if star == 5:
            # Ensure active 5★ peak 87 (Haaland) lands cleanly at Lv.1 = 77 (within 76-78)
            return {80: 74, 81: 74, 82: 75, 83: 75, 84: 76, 85: 76, 86: 77, 87: 77}.get(min(87, max(80, peak_ovr)), 77)
    else:
        p0, p1 = {1: (48, 64), 2: (65, 69), 3: (70, 74), 4: (75, 79), 5: (80, 90)}[star]
    t = 0.0 if p1 <= p0 else max(0.0, min(1.0, (peak_ovr - p0) / (p1 - p0)))
    return int(max(lo, min(hi, round(lo + t * (hi - lo)))))

def scale_raw_floor35(r: dict[str, float], k: float, floor: float = 35.0) -> dict[str, float]:
    out = dict(r)
    for c in SCALE_CODES:
        if c in out and out[c] > floor:
            out[c] = float(max(1, min(99, round(floor + (out[c] - floor) * k))))
    return out

def solve_lv1_raw(r_peak: dict[str, float], pos: str, flags: set[str], h: float, w: float, wk: int,
                  peak_ovr_ref: int, target_ovr: int) -> tuple[dict[str, float], float, float]:
    d_pk, _ = derive_deep_232(r_peak, flags, h, w, wk)
    offset = peak_ovr_ref - role_score_v2(pos, d_pk)
    def eval_k(k: float):
        rk = scale_raw_floor35(r_peak, k)
        dk, _ = derive_deep_232(rk, flags, h, w, wk)
        exact = role_score_v2(pos, dk) + offset
        return int(clip(math.floor(exact + 0.5))), exact, rk
    lo_k, hi_k = 0.20, 1.15
    best = None
    for _ in range(20):
        mid = 0.5 * (lo_k + hi_k)
        ov, ex, rk = eval_k(mid)
        if best is None or abs(ex - target_ovr) < abs(best[1] - target_ovr):
            best = (ov, ex, mid, rk)
        if ex < target_ovr:
            lo_k = mid
        else:
            hi_k = mid
    ov, ex, mid, rk = best
    if ov != target_ovr:
        step = 0.005 if ov < target_ovr else -0.005
        for m in range(1, 40):
            kk = max(0.15, min(1.20, mid + step * m))
            ov2, _, rk2 = eval_k(kk)
            if ov2 == target_ovr:
                return rk2, round(kk, 4), offset
            if (ov < target_ovr and ov2 > target_ovr) or (ov > target_ovr and ov2 < target_ovr):
                break
    return rk, round(mid, 4), offset

def load_go_links() -> list[tuple[int, int]]:
    txt = (ROOT / "server/football-server/cmd/server/mapping.go").read_text(encoding="utf-8")
    line = [l for l in txt.splitlines() if l.startswith("var links = ")][0]
    body = line.split("{{", 1)[1].rsplit("}}", 1)[0]
    pairs = [tuple(int(x.strip()) for x in s.split(",")) for s in body.split("}, {")]
    assert len(pairs) == 232
    return pairs

def gain_v2(pt: float, bp: int = 10000) -> float:
    return (min(pt, 4.0) + 0.60*min(max(0.0, pt - 4.0), 4.0)
            + 0.24*min(max(0.0, pt - 8.0), 8.0) + 0.05*max(0.0, pt - 16.0)) * bp / 10000.0

def simulate_growth_v2(r_lv1: dict[str, float], pos: str, flags: set[str], h: float, w: float, wk: int,
                       offset: float, star: int, level: int, bt: int, links: list[tuple[int, int]]):
    mul = MUL_BY_STAR[star]
    budget = ((level - 1) * (star + 1)) // 2
    d0, v0 = derive_deep_232(r_lv1, flags, h, w, wk)
    keys = [5, 6, 14, 15, 16, 17, 22, 23, 24, 25, 26, 27, 29] if pos == "GK" else list(range(22)) + [26, 27, 28]
    alloc = [0.0] * 30
    g = [0.0] * 31
    def score():
        dd = [0.0] * 232
        for j, (l0, l1) in enumerate(links):
            x = d0[j]
            if j < 128 or j > 147:
                x = clip(x + (g[l0] + 0.35 * g[l1]) * mul / 10000.0 + 0.8 * bt)
            dd[j] = x
        return role_score_v2(pos, dd)
    for _ in range(budget):
        base = score()
        best = -1
        best_gain = 1e-6
        for k in keys:
            if round(v0[k] + g[k] * mul / 10000.0 + 0.6 * bt) >= 99:
                continue
            alloc[k] += 1.0
            g[k] = gain_v2(alloc[k])
            delta = score() - base
            alloc[k] -= 1.0
            g[k] = gain_v2(alloc[k])
            if delta > best_gain:
                best_gain = delta
                best = k
        if best < 0:
            break
        alloc[best] += 1.0
        g[best] = gain_v2(alloc[best])
    vs = [int(clip(round(v0[i] + g[i] * mul / 10000.0 + 0.6 * bt))) for i in range(30)]
    ovr = int(clip(math.floor(score() + offset + 0.5)))
    return ovr, vs

def build_ue_stats(r_lv1: dict[str, float], vis_new: dict[str, int]) -> dict[str, int]:
    """Maps Lv.1 raw dict + v2.0 computed visible traits into all 32 UE5 FPlayerMatchStats keys."""
    def iv(code: str) -> int:
        return int(clip(round(r_lv1[code])))
    return {
        "speed": iv("PAC"), "burst": iv("ACC"), "stamina": iv("STA"), "strength": iv("STR"),
        "agility": iv("AGI"), "balance": iv("BAL"), "jumping": iv("JMP"),
        "foot_power": vis_new["foot_power"],
        "first_touch": iv("FTC"), "ball_control": iv("BCT"), "dribbling": iv("DRB"),
        "short_pass": iv("SPA"), "long_pass": iv("LPA"), "through_pass": iv("THB"), "crossing": iv("CRO"),
        "finishing": iv("FIN"), "shot_power": iv("SHP"), "long_shot": iv("LSH"), "heading": iv("HDG"),
        "tackling": iv("TCK"), "sliding": iv("SLT"), "interception": iv("INT"), "marking": iv("MRK"),
        "def_awareness": vis_new["def_awareness"], "def_engagement": vis_new["def_engagement"],
        "vision": iv("VIS"), "positioning": int(clip(round(0.65 * r_lv1["OFB"] + 0.35 * r_lv1["ANT"]))),
        "gk_awareness": iv("GKP"), "gk_catching": iv("GKH"), "gk_reflexes": iv("GKR"), "gk_reach": iv("GKD"),
        "gk_saving": vis_new["gk_saving"],
    }

def clip(x: float, lo: float = 1.0, hi: float = 99.0) -> float:
    return lo if x < lo else (hi if x > hi else x)

def f32(x: float) -> float:
    return struct.unpack("<f", struct.pack("<f", float(x)))[0]

def compute_raw_new_formula(r: dict[str, float]) -> dict[str, float]:
    return {
        "FWP": float(int(round(clip(0.48*r["SHP"] + 0.22*r["STR"] + 0.14*r["JMP"] + 0.10*r["CLR"] + 0.06*r["LPA"])))),
        "DAW": float(int(round(clip(0.22*r["POS"] + 0.28*r["INT"] + 0.22*r["MRK"] + 0.12*r["DEC"] + 0.08*r["TMW"] + 0.08*r["CON"])))),
        "DEN": float(int(round(clip(0.28*r["WRK"] + 0.22*r["T_PRS"] + 0.18*r["AGG"] + 0.14*r["BRV"] + 0.10*r["TCK"] + 0.08*r["STA"])))),
        "GKSAV": float(int(round(clip(0.35*r["GKD"] + 0.30*r["GKH"] + 0.18*r["GKR"] + 0.12*r["GKJ"] + 0.05*r["GKP"])))),
    }

def derive_deep_232(r: dict[str, float], flags: set[str], height_cm: float, weight_kg: float, weak_star: int = 3) -> tuple[list[float], list[float]]:
    """Exact parity with Go server mapping.go derive() v2.0 (232 deep, 30 visible)."""
    H_norm = max(20.0, clip(50.0 + (height_cm - 180.0) * 2.0))
    W_norm = max(20.0, clip(50.0 + (weight_kg - 76.0) * 1.8))
    wf = float(50 + 12 * (weak_star - 1))
    fl = lambda s: 1.0 if s in flags else 0.0

    # Domain 0..215 (exact match to doc/12 v1.0 & mapping.go)
    d = [
        # 0..23 Shooting
        0.65*r["FIN"] + 0.25*r["CMP"] + 0.10*r["TEC"],
        0.50*r["FIN"] + 0.30*r["TEC"] + 0.20*r["CMP"],
        0.45*r["FIN"] + 0.40*r["CMP"] + 0.15*r["DEC"],
        0.75*r["SHP"] + 0.15*r["FIN"] + 0.10*r["STR"],
        0.50*wf + 0.30*r["FIN"] + 0.20*r["TEC"],
        0.45*r["TEC"] + 0.30*r["LSH"] + 0.25*r["FIN"] + 8*fl("远距离弧线球"),
        0.45*r["LSH"] + 0.35*r["SHP"] + 0.20*r["TEC"] + 10*fl("落叶球射门"),
        0.50*r["SHP"] + 0.30*r["LSH"] + 0.20*r["TEC"] + 12*fl("电梯球"),
        0.65*r["LSH"] + 0.20*r["TEC"] + 0.15*r["SHP"] + 6*fl("远射"),
        0.60*r["VOL"] + 0.20*r["BAL"] + 0.20*r["TEC"] + 6*fl("杂技般进球"),
        0.45*r["VOL"] + 0.35*r["FTC"] + 0.20*r["FIN"],
        0.40*r["FIN"] + 0.30*r["AGI"] + 0.30*r["BAL"],
        0.70*r["HDG"] + 0.20*r["CMP"] + 0.10*r["OFB"] + 6*fl("头球"),
        0.55*r["HDG"] + 0.25*r["STR"] + 0.20*r["JMP"],
        0.45*r["HDG"] + 0.35*r["BRV"] + 0.20*r["AGI"],
        0.45*r["ANT"] + 0.35*r["OFB"] + 0.20*r["ACC"],
        0.65*r["PEN"] + 0.25*r["CMP"] + 0.10*r["SHP"] + 8*fl("点球专家"),
        0.50*r["PEN"] + 0.30*r["CMP"] + 0.20*r["FLR"],
        0.45*r["TEC"] + 0.35*r["FIN"] + 0.20*r["CMP"] + 10*fl("吊射控制"),
        0.50*r["TEC"] + 0.30*r["FLR"] + 0.20*r["LSH"] + 10*fl("外部弧线球"),
        0.40*r["BAL"] + 0.35*r["CMP"] + 0.25*r["FIN"],
        0.40*r["FIN"] + 0.30*r["BAL"] + 0.30*r["BCT"],
        0.45*r["FIN"] + 0.35*r["FTC"] + 0.20*r["VOL"] + 8*fl("一脚射门"),
        0.55*r["OFB"] + 0.30*r["ANT"] + 0.15*r["ACC"],
        # 24..47 Passing
        0.70*r["SPA"] + 0.20*r["TEC"] + 0.10*r["CMP"],
        0.50*r["SPA"] + 0.35*r["FTC"] + 0.15*r["DEC"] + 10*fl("一脚传球"),
        0.45*r["SPA"] + 0.35*r["BPR"] + 0.20*r["STR"],
        0.45*r["SPA"] + 0.35*r["TMW"] + 0.20*r["OFB"],
        0.55*r["THB"] + 0.30*r["VIS"] + 0.15*r["SPA"] + 8*fl("直传球"),
        0.45*r["THB"] + 0.35*r["LPA"] + 0.20*r["VIS"] + 8*fl("挑球过顶"),
        0.65*r["LPA"] + 0.25*r["VIS"] + 0.10*r["SHP"] + 8*fl("精准长传"),
        0.55*r["LPA"] + 0.30*r["CLR"] + 0.15*r["SHP"],
        0.55*r["CRO"] + 0.25*r["TEC"] + 0.20*r["SHP"] + 8*fl("低空传球"),
        0.55*r["CRO"] + 0.30*r["VIS"] + 0.15*r["LPA"] + 8*fl("提前传中手"),
        0.45*r["CRO"] + 0.35*r["SPA"] + 0.20*r["DEC"],
        0.60*r["CRO"] + 0.25*r["LPA"] + 0.15*r["TEC"] + 8*fl("精确横传球"),
        0.45*r["TEC"] + 0.30*r["LPA"] + 0.25*r["FLR"] + 10*fl("外部弧线球"),
        0.45*r["CRT"] + 0.35*r["FLR"] + 0.20*r["VIS"] + 10*fl("不看球员传球"),
        0.55*wf + 0.30*r["SPA"] + 0.15*r["LPA"],
        0.45*r["CMP"] + 0.35*r["SPA"] + 0.20*r["PRS"],
        0.55*r["VIS"] + 0.30*r["DEC"] + 0.15*r["ANT"],
        0.50*r["THB"] + 0.30*r["TEC"] + 0.20*r["SPA"],
        0.50*r["LPA"] + 0.35*r["TEC"] + 0.15*r["SPD"],
        0.40*r["VIS"] + 0.35*r["LPA"] + 0.25*r["DEC"],
        0.45*r["SPA"] + 0.35*r["CMP"] + 0.20*r["BCT"],
        0.60*r["LTH"] + 0.30*r["STR"] + 0.10*r["STA"] + 10*fl("长距离投掷"),
        0.65*r["LTH"] + 0.20*r["VIS"] + 0.15*r["DEC"],
        0.60*r["CRN"] + 0.25*r["SPD"] + 0.15*r["TEC"],
        # 48..71 Dribbling
        0.70*r["FTC"] + 0.20*r["BCT"] + 0.10*r["TEC"],
        0.55*r["FTC"] + 0.25*r["BCT"] + 0.20*r["BAL"],
        0.50*r["FTC"] + 0.30*r["TEC"] + 0.20*r["BAL"],
        0.55*r["BCT"] + 0.30*r["DRB"] + 0.15*r["AGI"] + 6*fl("足底控球"),
        0.45*r["DRB"] + 0.35*r["PAC"] + 0.20*r["ACC"] + 6*fl("磕球过人"),
        0.45*r["AGI"] + 0.35*r["BCT"] + 0.20*r["DRB"] + 8*fl("向后切球并转身"),
        0.55*r["DRB"] + 0.25*r["FLR"] + 0.20*r["AGI"] + 6*fl("惊人突破"),
        0.45*r["DRB"] + 0.35*r["ACC"] + 0.20*r["AGI"] + 8*fl("内切突破"),
        0.50*r["DRB"] + 0.30*r["AGI"] + 0.20*r["TEC"] + 12*fl("两次触球"),
        0.45*r["BCT"] + 0.35*r["BAL"] + 0.20*r["FLR"] + 12*fl("施丹式转身"),
        0.45*r["DRB"] + 0.35*r["FLR"] + 0.20*r["CMP"] + 8*fl("插花假动作"),
        0.60*r["BPR"] + 0.25*r["STR"] + 0.15*r["BAL"],
        0.50*r["BCT"] + 0.30*r["AGI"] + 0.20*r["ANT"],
        0.55*r["BCT"] + 0.30*r["BAL"] + 0.15*r["CON"],
        0.45*wf + 0.35*r["DRB"] + 0.20*r["AGI"],
        0.60*r["BAL"] + 0.40*r["AGI"],
        0.50*r["BCT"] + 0.30*r["BAL"] + 0.20*r["FTC"],
        0.45*r["BPR"] + 0.35*r["BAL"] + 0.20*r["STR"],
        0.50*r["VIS"] + 0.30*r["BCT"] + 0.20*r["DRB"],
        0.50*r["AGI"] + 0.30*r["TEC"] + 0.20*r["FLR"] + 8*fl("魔术师"),
        0.50*r["ACC"] + 0.35*r["DRB"] + 0.15*r["AGI"],
        0.50*r["BCT"] + 0.30*r["AGI"] + 0.20*r["CMP"],
        0.45*r["FLR"] + 0.35*r["TEC"] + 0.20*r["AGI"] + 10*fl("脚后跟磕球变向"),
        0.40*r["BPR"] + 0.35*r["AGI"] + 0.25*r["DRB"],
        # 72..99 Physical
        0.75*r["ACC"] + 0.15*r["AGI"] + 0.10*r["BAL"],
        0.55*r["ACC"] + 0.45*r["PAC"] + 6*fl("疾速子弹"),
        0.85*r["PAC"] + 0.15*r["ACC"],
        0.50*r["PAC"] + 0.35*r["DRB"] + 0.15*r["BCT"],
        0.60*r["PAC"] + 0.25*r["WRK"] + 0.15*r["STA"],
        0.50*r["BAL"] + 0.30*r["AGI"] + 0.20*r["STR"],
        0.65*r["AGI"] + 0.25*r["BAL"] + 0.10*(100 - H_norm),
        0.50*r["AGI"] + 0.35*r["BAL"] + 0.15*r["ACC"],
        0.55*r["AGI"] + 0.30*r["ACC"] + 0.15*r["BAL"],
        0.55*r["BAL"] + 0.30*r["AGI"] + 0.15*r["POS"],
        0.70*r["JMP"] + 0.20*H_norm + 0.10*r["STR"] + 6*fl("空中优势"),
        0.60*r["JMP"] + 0.20*r["ACC"] + 0.20*H_norm,
        0.45*r["STR"] + 0.35*r["BAL"] + 0.20*W_norm,
        0.60*r["STR"] + 0.25*W_norm + 0.15*r["AGG"],
        0.50*r["BAL"] + 0.35*r["STR"] + 0.15*W_norm,
        0.55*r["AGI"] + 0.25*r["STA"] + 0.20*r["BRV"],
        0.50*r["STR"] + 0.30*r["BAL"] + 0.20*r["BPR"],
        0.75*r["STA"] + 0.25*r["E_END"],
        0.65*r["STA"] + 0.25*r["WRK"] + 0.10*r["E_END"],
        0.70*r["STA"] + 0.30*r["E_REC"],
        0.65*r["STA"] + 0.20*r["P_PRO"] + 0.15*r["PRS"] + 8*fl("战斗精神"),
        0.70*r["E_END"] + 0.30*r["STA"],
        0.70*r["E_REC"] + 0.30*r["STA"],
        0.50*r["BAL"] + 0.30*r["STR"] + 0.20*r["STA"],
        0.55*r["STR"] + 0.25*r["BAL"] + 0.20*W_norm,
        0.60*r["STA"] + 0.25*r["E_END"] + 0.15*r["P_PRO"],
        0.65*r["STA"] + 0.20*r["BRV"] + 0.15*r["STR"],
        0.55*r["BAL"] + 0.30*r["AGI"] + 0.15*r["BRV"],
        # 100..127 Defending
        0.75*r["TCK"] + 0.15*r["ANT"] + 0.10*r["STR"],
        0.50*r["TCK"] + 0.30*r["STR"] + 0.20*r["PAC"],
        0.55*r["TCK"] + 0.25*r["AGI"] + 0.20*r["DSC"],
        0.70*r["SLT"] + 0.20*r["ANT"] + 0.10*r["TCK"] + 8*fl("飞身铲球"),
        0.60*r["SLT"] + 0.20*H_norm + 0.20*r["ACC"] + 8*fl("飞身铲球"),
        0.50*r["SLT"] + 0.35*r["DSC"] + 0.15*r["CMP"],
        0.65*r["INT"] + 0.25*r["ANT"] + 0.10*r["POS"] + 8*fl("截球"),
        0.55*r["INT"] + 0.30*r["ANT"] + 0.15*r["ACC"],
        0.45*r["INT"] + 0.35*r["BRV"] + 0.20*r["POS"] + 10*fl("封堵"),
        0.45*r["CLR"] + 0.35*r["POS"] + 0.20*r["BAL"],
        0.65*r["MRK"] + 0.20*r["AGI"] + 0.15*r["CON"] + 8*fl("盯人"),
        0.50*r["MRK"] + 0.30*r["ANT"] + 0.20*r["PAC"],
        0.50*r["POS"] + 0.30*r["CON"] + 0.20*r["TMW"],
        0.50*r["POS"] + 0.30*r["DEC"] + 0.20*r["INT"],
        0.45*r["WRK"] + 0.35*r["TMW"] + 0.20*r["AGG"] + 6*fl("压迫"),
        0.50*r["MRK"] + 0.30*r["POS"] + 0.20*r["DEC"],
        0.55*r["DHD"] + 0.25*r["STR"] + 0.20*r["POS"],
        0.60*r["DHD"] + 0.25*r["CLR"] + 0.15*r["JMP"],
        0.50*r["CLR"] + 0.30*r["AGI"] + 0.20*r["BRV"] + 10*fl("杂技般解围"),
        0.65*r["CLR"] + 0.20*r["SHP"] + 0.15*r["CMP"],
        0.50*r["MRK"] + 0.30*r["CON"] + 0.20*r["DHD"],
        0.45*r["JMP"] + 0.35*r["BRV"] + 0.20*r["CON"],
        0.45*r["DSC"] + 0.35*r["DEC"] + 0.20*r["TCK"],
        0.55*r["DSC"] + 0.25*r["CON"] + 0.20*r["BAL"],
        0.45*r["CMP"] + 0.35*r["DSC"] + 0.20*r["TCK"],
        0.45*r["WRK"] + 0.30*r["AGG"] + 0.25*r["ACC"],
        0.50*r["POS"] + 0.30*r["TMW"] + 0.20*r["STA"],
        0.50*r["PAC"] + 0.30*r["WRK"] + 0.20*r["POS"],
        # 128..147 Tendencies + Personality
        r["T_SHO"], r["T_DRB"], r["T_THB"], r["T_CRO"], r["T_LPA"], r["T_RSK"],
        r["T_FWD"], r["T_DRP"], r["T_HLD"], r["T_PRS"], r["T_FRD"], r["T_FUL"],
        r["P_RSK"], r["P_EMO"], r["P_PRO"], r["P_AMB"], r["P_TMO"], r["P_CNF"], r["P_BIG"], r["P_TAC"],
        # 148..167 Mental/AI
        0.55*r["OFB"] + 0.25*r["VIS"] + 0.20*r["DEC"],
        0.50*r["OFB"] + 0.35*r["ANT"] + 0.15*r["CON"],
        0.45*r["TMW"] + 0.35*r["DEC"] + 0.20*r["OFB"],
        0.50*r["OFB"] + 0.30*r["TMW"] + 0.20*r["WRK"],
        0.50*r["OFB"] + 0.30*r["POS"] + 0.20*r["DEC"],
        0.45*r["TMW"] + 0.35*r["POS"] + 0.20*r["SPA"],
        0.50*r["ANT"] + 0.30*r["DEC"] + 0.20*r["CON"],
        0.45*r["P_AMB"] + 0.35*r["PRS"] + 0.20*r["BRV"],
        0.50*r["CMP"] + 0.30*r["DEC"] + 0.20*r["SPA"],
        0.45*r["PRS"] + 0.35*r["P_BIG"] + 0.20*r["CMP"],
        0.50*r["PRS"] + 0.30*r["P_EMO"] + 0.20*r["CMP"],
        0.55*r["P_EMO"] + 0.45*r["DSC"],
        0.65*r["LDR"] + 0.20*r["POS"] + 0.15*r["TMW"] + 8*fl("队长"),
        0.60*r["LDR"] + 0.25*r["PRS"] + 0.15*r["BRV"] + 8*fl("队长"),
        0.50*r["P_CNF"] + 0.30*r["CMP"] + 0.20*r["FIN"],
        0.50*r["CMP"] + 0.35*r["PRS"] + 0.15*r["PEN"],
        0.45*r["CON"] + 0.35*r["P_PRO"] + 0.20*r["ACC"] + 12*fl("超级候补"),
        0.55*r["P_TAC"] + 0.25*r["TMW"] + 0.20*r["DEC"],
        0.50*r["STA"] + 0.30*r["DEC"] + 0.20*r["P_PRO"],
        0.55*r["CON"] + 0.45*r["CST"],
        # 168..187 Set pieces
        0.65*r["FKK"] + 0.25*r["TEC"] + 0.10*r["CMP"],
        0.50*r["FKK"] + 0.35*r["SHP"] + 0.15*r["LSH"] + 6*fl("重炮手"),
        0.50*r["FKK"] + 0.30*r["DEC"] + 0.20*r["TEC"],
        0.55*r["FKK"] + 0.30*r["TEC"] + 0.15*r["LSH"] + 8*fl("落叶球射门"),
        0.55*r["SPD"] + 0.30*r["CRO"] + 0.15*r["VIS"],
        0.55*r["CRN"] + 0.30*r["CRO"] + 0.15*r["SHP"],
        0.60*r["CRN"] + 0.25*r["SPD"] + 0.15*r["TEC"],
        0.55*r["CRN"] + 0.30*r["LPA"] + 0.15*r["CRO"],
        0.55*r["CRN"] + 0.30*r["TEC"] + 0.15*r["FLR"],
        0.65*r["PEN"] + 0.25*r["FIN"] + 0.10*r["CMP"],
        0.45*r["PEN"] + 0.35*r["FLR"] + 0.20*r["CMP"],
        0.55*r["PEN"] + 0.35*r["SHP"] + 0.10*r["BRV"],
        0.50*r["VOL"] + 0.30*r["ANT"] + 0.20*r["SHP"],
        0.50*r["LSH"] + 0.35*r["SHP"] + 0.15*r["VOL"] + 8*fl("重炮手"),
        0.45*r["VOL"] + 0.35*r["AGI"] + 0.20*r["FLR"] + 12*fl("杂技般进球"),
        0.45*r["FLR"] + 0.35*r["TEC"] + 0.20*r["FIN"] + 10*fl("脚跟绝技"),
        0.40*r["FLR"] + 0.30*r["AGI"] + 0.30*(100 - r["DSC"]) + 15*fl("假摔"),
        0.50*r["FLR"] + 0.35*r["TEC"] + 0.15*r["CRO"] + 15*fl("插花脚"),
        0.50*r["VIS"] + 0.35*r["DEC"] + 0.15*r["ANT"],
        0.65*r["LTH"] + 0.25*r["STR"] + 0.10*r["SPD"],
        # 188..215 GK
        0.70*r["GKP"] + 0.20*r["CON"] + 0.10*r["ANT"],
        0.65*r["GKP"] + 0.25*r["DEC"] + 0.10*r["VIS"],
        0.55*r["GKD"] + 0.30*r["GKR"] + 0.15*r["AGI"],
        0.60*r["GKD"] + 0.25*H_norm + 0.15*r["JMP"],
        0.55*r["GKD"] + 0.25*r["JMP"] + 0.20*H_norm,
        0.50*r["GKD"] + 0.30*r["GKR"] + 0.20*r["GKA"],
        0.75*r["GKR"] + 0.15*r["ANT"] + 0.10*r["AGI"],
        0.55*r["GKR"] + 0.30*r["AGI"] + 0.15*r["GKD"],
        0.75*r["GKH"] + 0.15*r["CMP"] + 0.10*r["STR"],
        0.70*r["GKH"] + 0.20*r["CON"] + 0.10*r["GKP"],
        0.50*r["GKH"] + 0.30*r["GKJ"] + 0.20*r["DEC"],
        0.55*r["GK1"] + 0.30*r["GKS"] + 0.15*r["DEC"],
        0.55*r["GK1"] + 0.25*H_norm + 0.20*r["BRV"],
        0.60*r["GKS"] + 0.25*r["PAC"] + 0.15*r["ACC"],
        0.65*r["GKA"] + 0.20*r["JMP"] + 0.15*H_norm,
        0.65*r["GKJ"] + 0.20*r["STR"] + 0.15*r["BRV"],
        0.50*r["GKR"] + 0.30*r["ANT"] + 0.20*r["CMP"] + 12*fl("守门员扑点球"),
        0.55*r["GKD"] + 0.30*r["ACC"] + 0.15*r["GKR"] + 8*fl("守门员扑点球"),
        0.50*r["GKP"] + 0.30*r["AGI"] + 0.20*r["PAC"],
        0.45*r["GKU"] + 0.35*r["FTC"] + 0.20*r["CMP"],
        0.55*r["GKU"] + 0.35*r["SPA"] + 0.10*r["VIS"],
        0.60*r["GKU"] + 0.25*r["LPA"] + 0.15*r["SHP"] + 10*fl("守门员踢低球"),
        0.55*r["GKU"] + 0.30*r["SHP"] + 0.15*r["LPA"] + 8*fl("守门员踢高球"),
        0.55*r["GKU"] + 0.30*r["STR"] + 0.15*r["VIS"] + 10*fl("守门员长距离投掷"),
        0.70*r["GKC"] + 0.20*r["LDR"] + 0.10*r["POS"],
        0.65*r["GKC"] + 0.25*r["GKP"] + 0.10*r["DEC"],
        0.60*r["GKC"] + 0.25*r["GKA"] + 0.15*r["BRV"],
        0.50*r["AGI"] + 0.30*r["GKU"] + 0.20*r["DEC"],
        # 216..231 NEW Domain 9 (4x4: FootPower, DefAwareness, DefEngagement, GKSaving)
        0.55*r["FWP"] + 0.25*r["SPA"] + 0.20*r["SHP"],                          # 216 PH_PassDriveVel
        0.50*r["FWP"] + 0.30*r["TEC"] + 0.20*r["LPA"] + 6*fl("外部弧线球"),      # 217 PH_PassSpinTorque
        0.55*r["FWP"] + 0.25*r["CLR"] + 0.20*r["STR"],                          # 218 PH_ClearanceDist
        0.60*r["FWP"] + 0.25*r["SHP"] + 0.15*r["JMP"],                          # 219 PH_StrikeKickForce
        0.50*r["DAW"] + 0.25*r["ANT"] + 0.25*r["DEC"],                          # 220 DF_PressStepTiming
        0.50*r["DAW"] + 0.25*r["POS"] + 0.25*r["CON"],                          # 221 DF_LineDropSync
        0.45*r["DAW"] + 0.30*r["TMW"] + 0.25*r["POS"],                          # 222 DF_ChannelCover
        0.50*r["DAW"] + 0.20*r["TMW"] + 0.15*r["T_DRP"] + 0.15*r["P_TAC"],      # 223 DF_NonDefDropRole
        0.50*r["DEN"] + 0.30*r["INT"] + 0.20*r["ANT"],                          # 224 DF_ActiveIntercept
        0.50*r["DEN"] + 0.25*r["AGG"] + 0.25*r["STR"],                          # 225 DF_BodyDuelCommit
        0.45*r["DEN"] + 0.30*r["WRK"] + 0.25*r["T_PRS"] + 6*fl("压迫"),          # 226 DF_CoopPressDrive
        0.50*r["DEN"] + 0.25*r["WRK"] + 0.25*r["STA"],                          # 227 DF_TrackBackDrive
        0.55*r["GKSAV"] + 0.25*r["GKR"] + 0.20*r["GKD"],                        # 228 GK_SaveSuccessRate
        0.50*r["GKSAV"] + 0.30*r["GKH"] + 0.10*r["GKP"] + 0.10*r["CMP"],        # 229 GK_SecureCatchHold
        0.50*r["GKSAV"] + 0.25*r["GKJ"] + 0.25*r["GKD"],                        # 230 GK_DeflectOutDanger
        0.50*r["GKSAV"] + 0.25*r["GKH"] + 0.15*r["GKP"] + 0.10*(0.5*r["CON"] + 0.5*r["CST"]),  # 231 GK_ErrorBlunderProof
    ]
    assert len(d) == 232

    # Apply one +8 per tendency when traits hit
    matched = set()
    for n, j in TRAIT_TEND_IDX:
        if TRAIT_NAMES[n] in flags and j not in matched:
            d[128 + j] += 8.0
            matched.add(j)

    # Clamp & float32 round-trip for exact binary parity
    d = [f32(clip(x)) for x in d]

    # Visible V01..V30 (0-indexed 0..29)
    v = [
        0.65*r["FIN"] + 0.20*r["CMP"] + 0.15*r["VOL"],              # V01 射门终结
        0.85*r["SHP"] + 0.15*r["STR"],                              # V02 射门力量
        0.65*r["LSH"] + 0.35*r["TEC"],                              # V03 远射弧线
        0.60*r["HDG"] + 0.40*r["JMP"],                              # V04 头球争顶
        0.65*r["OFB"] + 0.35*r["ANT"],                              # V05 进攻跑位
        0.70*r["SPA"] + 0.15*r["DEC"] + 0.15*r["TMW"],              # V06 地面短传
        0.75*r["LPA"] + 0.25*r["VIS"],                              # V07 长传转移
        0.50*r["THB"] + 0.35*r["VIS"] + 0.15*r["CRT"],              # V08 穿透直塞
        0.75*r["CRO"] + 0.25*r["TEC"],                              # V09 边路传中
        0.40*r["FKK"] + 0.30*r["CRN"] + 0.30*r["PEN"],              # V10 定位球
        0.55*r["BCT"] + 0.45*r["FTC"],                              # V11 停球控球
        0.75*r["DRB"] + 0.25*r["FLR"],                              # V12 突破盘带
        0.70*r["BPR"] + 0.30*r["STR"],                              # V13 身体护球
        0.55*r["AGI"] + 0.45*r["BAL"],                              # V14 敏捷平衡
        r["PAC"],                                                   # V15 冲刺速度
        r["ACC"],                                                   # V16 起步爆发
        0.75*r["STA"] + 0.25*r["E_END"],                            # V17 体能耐力
        r["STR"],                                                   # V18 对抗力量
        0.65*r["TCK"] + 0.35*r["SLT"],                              # V19 抢断断球
        0.65*r["MRK"] + 0.35*r["POS"],                              # V20 贴身盯人
        0.65*r["INT"] + 0.35*r["ANT"],                              # V21 预判拦截
        0.60*r["CLR"] + 0.40*r["DHD"],                              # V22 防线解围
        0.75*r["GKD"] + 0.15*r["JMP"] + 0.10*r["GKR"],              # V23 门将飞扑 (renamed!)
        r["GKR"],                                                   # V24 门将反应
        0.65*r["GKP"] + 0.20*r["GKA"] + 0.15*r["GKC"],              # V25 门将选位
        0.45*r["GKS"] + 0.35*r["GK1"] + 0.20*r["GKU"],              # V26 门将出击
        0.30*d[216] + 0.22*d[217] + 0.22*d[218] + 0.26*d[219],      # V27 脚下力量
        0.26*d[220] + 0.26*d[221] + 0.26*d[222] + 0.22*d[223],      # V28 防守意识
        0.26*d[224] + 0.24*d[225] + 0.28*d[226] + 0.22*d[227],      # V29 防守参与度
        0.34*d[228] + 0.26*d[229] + 0.22*d[230] + 0.18*d[231],      # V30 守门员扑救
    ]
    return d, v

def role_score_v1(pos: str, D: list[float]) -> float:
    FIN = 0.26*D[0] + 0.16*D[2] + 0.14*D[3] + 0.14*D[22] + 0.12*D[23] + 0.10*D[9] + 0.08*D[20]
    RNG = 0.35*D[8] + 0.25*D[5] + 0.20*D[3] + 0.10*D[6] + 0.10*D[181]
    AER = 0.28*D[12] + 0.22*D[13] + 0.22*D[82] + 0.16*D[116] + 0.12*D[84]
    CRE = 0.28*D[28] + 0.22*D[40] + 0.18*D[29] + 0.16*D[37] + 0.16*D[41]
    PAS = 0.30*D[24] + 0.22*D[25] + 0.18*D[30] + 0.15*D[39] + 0.15*D[44]
    CRO = 0.30*D[35] + 0.25*D[32] + 0.25*D[33] + 0.20*D[34]
    CAR = 0.22*D[48] + 0.20*D[51] + 0.20*D[54] + 0.16*D[59] + 0.12*D[53] + 0.10*D[65]
    DUE = 0.28*D[100] + 0.22*D[101] + 0.18*D[103] + 0.18*D[85] + 0.14*D[124]
    REA = 0.30*D[106] + 0.24*D[107] + 0.20*D[108] + 0.14*D[113] + 0.12*D[154]
    MAR = 0.28*D[110] + 0.24*D[111] + 0.18*D[112] + 0.16*D[126] + 0.14*D[120]
    PRS = 0.28*D[125] + 0.24*D[90] + 0.20*D[114] + 0.16*D[76] + 0.12*D[127]
    PHY = 0.25*D[74] + 0.22*D[72] + 0.20*D[89] + 0.18*D[86] + 0.15*D[78]
    MEN = 0.24*D[157] + 0.22*D[167] + 0.20*D[158] + 0.18*D[160] + 0.16*D[165]
    GKP = 0.20*D[194] + 0.18*D[191] + 0.16*D[188] + 0.14*D[196] + 0.12*D[199] + 0.10*D[202] + 0.10*D[208]
    table = {
        "GK": GKP*74 + PAS*14 + CRE*5 + AER*3 + MEN*4,
        "CB": DUE*24 + REA*18 + MAR*16 + AER*14 + PAS*8 + PHY*8 + PRS*5 + MEN*4 + CAR*2 + CRO*1,
        "LB": DUE*18 + MAR*13 + REA*12 + CRO*12 + PHY*12 + PAS*10 + PRS*8 + CAR*8 + AER*4 + MEN*3,
        "RB": DUE*18 + MAR*13 + REA*12 + CRO*12 + PHY*12 + PAS*10 + PRS*8 + CAR*8 + AER*4 + MEN*3,
        "LWB": CRO*17 + PHY*16 + DUE*15 + PRS*11 + REA*10 + CAR*10 + PAS*9 + MAR*7 + AER*3 + MEN*2,
        "RWB": CRO*17 + PHY*16 + DUE*15 + PRS*11 + REA*10 + CAR*10 + PAS*9 + MAR*7 + AER*3 + MEN*2,
        "DMF": DUE*20 + REA*20 + PAS*16 + MAR*12 + CRE*9 + PHY*9 + PRS*7 + AER*4 + CAR*2 + MEN*1,
        "CMF": PAS*22 + CRE*18 + CAR*12 + DUE*12 + REA*11 + PHY*8 + MAR*6 + PRS*5 + FIN*3 + CRO*2 + RNG*1,
        "AMF": CRE*28 + PAS*18 + CAR*16 + FIN*12 + CRO*6 + RNG*5 + PRS*4 + DUE*3 + REA*3 + PHY*3 + MAR*2,
        "LMF": CRO*20 + CAR*16 + PAS*13 + PHY*12 + CRE*10 + PRS*8 + DUE*8 + REA*6 + MAR*4 + FIN*2 + MEN*1,
        "RMF": CRO*20 + CAR*16 + PAS*13 + PHY*12 + CRE*10 + PRS*8 + DUE*8 + REA*6 + MAR*4 + FIN*2 + MEN*1,
        "LWF": CAR*22 + CRO*18 + FIN*15 + PHY*12 + CRE*10 + PAS*8 + PRS*6 + DUE*3 + REA*3 + MAR*2 + MEN*1,
        "RWF": CAR*22 + CRO*18 + FIN*15 + PHY*12 + CRE*10 + PAS*8 + PRS*6 + DUE*3 + REA*3 + MAR*2 + MEN*1,
        "SS": FIN*30 + CRE*20 + CAR*14 + PHY*9 + PAS*8 + RNG*5 + CRO*4 + PRS*4 + DUE*2 + REA*2 + MAR*1 + AER*1,
        "CF": FIN*34 + AER*13 + PHY*12 + CAR*10 + PAS*8 + CRE*7 + RNG*6 + PRS*5 + DUE*2 + REA*2 + MAR*1,
    }
    return table.get(pos, 0.0) / 100.0

def role_score_v2(pos: str, D: list[float]) -> float:
    """RoleProfile v3.0: 17 dimensions (adds FPW/DAW/DEN, upgrades GKP with D[228..231])."""
    FIN = 0.26*D[0] + 0.16*D[2] + 0.14*D[3] + 0.14*D[22] + 0.12*D[23] + 0.10*D[9] + 0.08*D[20]
    RNG = 0.35*D[8] + 0.25*D[5] + 0.20*D[3] + 0.10*D[6] + 0.10*D[181]
    AER = 0.28*D[12] + 0.22*D[13] + 0.22*D[82] + 0.16*D[116] + 0.12*D[84]
    CRE = 0.28*D[28] + 0.22*D[40] + 0.18*D[29] + 0.16*D[37] + 0.16*D[41]
    PAS = 0.30*D[24] + 0.22*D[25] + 0.18*D[30] + 0.15*D[39] + 0.15*D[44]
    CRO = 0.30*D[35] + 0.25*D[32] + 0.25*D[33] + 0.20*D[34]
    CAR = 0.22*D[48] + 0.20*D[51] + 0.20*D[54] + 0.16*D[59] + 0.12*D[53] + 0.10*D[65]
    DUE = 0.28*D[100] + 0.22*D[101] + 0.18*D[103] + 0.18*D[85] + 0.14*D[124]
    REA = 0.30*D[106] + 0.24*D[107] + 0.20*D[108] + 0.14*D[113] + 0.12*D[154]
    MAR = 0.28*D[110] + 0.24*D[111] + 0.18*D[112] + 0.16*D[126] + 0.14*D[120]
    PRS = 0.28*D[125] + 0.24*D[90] + 0.20*D[114] + 0.16*D[76] + 0.12*D[127]
    PHY = 0.25*D[74] + 0.22*D[72] + 0.20*D[89] + 0.18*D[86] + 0.15*D[78]
    MEN = 0.24*D[157] + 0.22*D[167] + 0.20*D[158] + 0.18*D[160] + 0.16*D[165]
    GKP = (0.12*D[194] + 0.10*D[191] + 0.16*D[188] + 0.06*D[196] + 0.12*D[199] + 0.10*D[202] + 0.10*D[208]
           + 0.08*D[228] + 0.06*D[229] + 0.05*D[230] + 0.05*D[231])
    FPW = 0.30*D[216] + 0.22*D[217] + 0.22*D[218] + 0.26*D[219]
    DAW = 0.26*D[220] + 0.26*D[221] + 0.26*D[222] + 0.22*D[223]
    DEN = 0.26*D[224] + 0.24*D[225] + 0.28*D[226] + 0.22*D[227]
    table = {
        "GK":  GKP*72 + PAS*12 + CRE*5 + AER*3 + MEN*4 + FPW*3 + DAW*1,
        "CB":  DUE*19 + REA*14 + MAR*12 + AER*12 + PAS*6 + PHY*7 + PRS*3 + MEN*4 + CAR*2 + CRO*1 + FPW*4 + DAW*10 + DEN*6,
        "LB":  DUE*14 + MAR*10 + REA*10 + CRO*11 + PHY*11 + PAS*8 + PRS*6 + CAR*7 + AER*3 + MEN*3 + FPW*4 + DAW*7 + DEN*6,
        "RB":  DUE*14 + MAR*10 + REA*10 + CRO*11 + PHY*11 + PAS*8 + PRS*6 + CAR*7 + AER*3 + MEN*3 + FPW*4 + DAW*7 + DEN*6,
        "LWB": CRO*15 + PHY*14 + DUE*12 + PRS*8 + REA*8 + CAR*9 + PAS*8 + MAR*6 + AER*3 + MEN*2 + FPW*5 + DAW*5 + DEN*5,
        "RWB": CRO*15 + PHY*14 + DUE*12 + PRS*8 + REA*8 + CAR*9 + PAS*8 + MAR*6 + AER*3 + MEN*2 + FPW*5 + DAW*5 + DEN*5,
        "DMF": DUE*16 + REA*16 + PAS*13 + MAR*9 + CRE*8 + PHY*7 + PRS*5 + AER*3 + CAR*2 + MEN*1 + FPW*5 + DAW*9 + DEN*6,
        "CMF": PAS*20 + CRE*16 + CAR*12 + DUE*9 + REA*8 + PHY*7 + MAR*3 + PRS*4 + FIN*3 + CRO*2 + RNG*1 + FPW*5 + DAW*5 + DEN*5,
        "AMF": CRE*27 + PAS*18 + CAR*16 + FIN*12 + CRO*6 + RNG*4 + PRS*2 + DUE*1 + REA*1 + PHY*3 + MAR*0 + FPW*4 + DAW*3 + DEN*3,
        "LMF": CRO*20 + CAR*16 + PAS*13 + PHY*11 + CRE*10 + PRS*6 + DUE*4 + REA*3 + MAR*2 + FIN*2 + MEN*1 + FPW*4 + DAW*4 + DEN*4,
        "RMF": CRO*20 + CAR*16 + PAS*13 + PHY*11 + CRE*10 + PRS*6 + DUE*4 + REA*3 + MAR*2 + FIN*2 + MEN*1 + FPW*4 + DAW*4 + DEN*4,
        "LWF": CAR*22 + CRO*18 + FIN*15 + PHY*11 + CRE*10 + PAS*8 + PRS*4 + DUE*1 + REA*1 + MAR*0 + MEN*1 + FPW*3 + DAW*2 + DEN*4,
        "RWF": CAR*22 + CRO*18 + FIN*15 + PHY*11 + CRE*10 + PAS*8 + PRS*4 + DUE*1 + REA*1 + MAR*0 + MEN*1 + FPW*3 + DAW*2 + DEN*4,
        "SS":  FIN*30 + CRE*20 + CAR*14 + PHY*8 + PAS*8 + RNG*5 + CRO*4 + PRS*2 + DUE*0 + REA*0 + MAR*0 + AER*1 + FPW*4 + DAW*2 + DEN*2,
        "CF":  FIN*34 + AER*13 + PHY*11 + CAR*10 + PAS*8 + CRE*7 + RNG*5 + PRS*3 + DUE*0 + REA*0 + MAR*0 + FPW*5 + DAW*1 + DEN*3,
    }
    return table.get(pos, 0.0) / 100.0

def parse_flags(skill_str, trait_str) -> set[str]:
    out = set()
    for s in (skill_str, trait_str):
        if not s: continue
        for tok in str(s).replace("；", ";").replace(",", ";").split(";"):
            t = tok.strip()
            if t: out.add(t)
    return out

def process_workbook(src_path: Path, sheet_name: str, cal_map: dict, apply: bool, label: str,
                     is_hist: bool, links: list[tuple[int, int]]):
    # Read from backup if already applied once (ensures idempotency!)
    backup_path = BACKUP_DIR / src_path.name
    read_path = backup_path if backup_path.exists() else src_path

    wb = openpyxl.load_workbook(read_path)
    ws = wb[sheet_name]
    headers = [cell.value for cell in ws[1]]
    base_len = len(headers)
    # Remove any prior appended columns if re-running from an already-updated file
    if "脚下力量" in headers:
        base_len = headers.index("脚下力量")
        headers = headers[:base_len]
    ci = {k: i for i, k in enumerate(headers)}

    delta_hist = collections.Counter()
    pos_deltas = collections.defaultdict(list)
    star_ranges = collections.defaultdict(lambda: [999, -1, 0])
    spot_checks = []
    progression_samples = []
    cal_hits = 0
    valid_rows = 0
    out_range = 0
    nan_count = 0
    lookup_map = {}

    if apply:
        for offset_i, name in enumerate(NEW_RAW_COLS, start=1):
            ws.cell(row=1, column=base_len + offset_i, value=name)

    scale_col_indices = [(CODE_TO_COL[c], ci[CODE_TO_COL[c]] + 1, c) for c in sorted(SCALE_CODES) if c in CODE_TO_COL and CODE_TO_COL[c] in ci]
    sample_names = {
        "Erling Haaland", "Kylian Mbappé", "Lamine Yamal", "Federico Valverde", "Rodri",
        "Virgil van Dijk", "Gabriel Magalhães", "T. Alexander-Arnold", "Thibaut Courtois",
        "Jan Oblak", "David Raya", "Victor Osimhen", "Lionel Messi", "Harry Kane",
        "Declan Rice", "N'Golo Kanté", "Paolo Maldini", "Roberto Carlos", "Gianluigi Buffon",
        "Pelé", "Diego Maradona", "Adriano", "Andrea Pirlo",
    }
    sample_seen_star = set()

    for row_idx in range(2, ws.max_row + 1):
        vals = [ws.cell(row=row_idx, column=c + 1).value for c in range(base_len)]
        cn = vals[ci["球员中文名"]]
        if not cn:
            continue
        en = str(vals[ci["球员英文名"]] or "")
        pos = str(vals[ci["位置"]] or "")
        raw_ovr_val = vals[ci["总评"]]
        if raw_ovr_val is None:
            continue
        old_ovr = int(round(float(raw_ovr_val)))
        r_peak = {}
        for col_name, code in COL_TO_CODE.items():
            if col_name in ci:
                v = vals[ci[col_name]]
                r_peak[code] = float(v) if v is not None else 50.0
        # Formula defaults for the 4 new raw base traits at PEAK
        f_new = compute_raw_new_formula(r_peak)
        cal_key = f"{en}|{pos}"
        if cal_key in cal_map:
            c = cal_map[cal_key]
            r_peak["FWP"] = float(c["fwp"])
            r_peak["DAW"] = float(c["daw"])
            r_peak["DEN"] = float(c["den"])
            r_peak["GKSAV"] = float(c["gksav"])
            cal_hits += 1
        else:
            r_peak.update(f_new)

        # Targeted wrong-profile peak corrections (preserve iconic superstar spikes!)
        if not is_hist and en in PEAK_FIXES_ACTIVE:
            for code, val in PEAK_FIXES_ACTIVE[en].items():
                r_peak[code] = float(val)

        flags = parse_flags(vals[ci["技能"]], vals[ci["AI特性"]])
        height_cm = float(vals[ci["身高cm"]] or 180.0)
        weight_kg = float(vals[ci["体重kg"]] or 75.0)
        weak_star = int(float(vals[ci["弱脚等级"]] or 3))

        # Anchor peak OVR from RoleProfile v3.0 delta vs v1, then lock star from peak potential
        d_pk, _ = derive_deep_232(r_peak, flags, height_cm, weight_kg, weak_star)
        s1_pk = role_score_v1(pos, d_pk)
        s2_pk = role_score_v2(pos, d_pk)
        peak_v2_ovr = int(clip(math.floor(old_ovr + (s2_pk - s1_pk) + 0.5), 1, 99))
        # Preserve star tier from original peak OVR (never demote Haaland/Mbappé/Yamal!)
        star = star_from_peak_ovr(old_ovr)
        t_lv1 = target_lv1_ovr(old_ovr, star, is_hist)

        # Solve Peak -> Lv.1 inverse scaling factor k with floor 35
        r_lv1, k_val, offset = solve_lv1_raw(r_peak, pos, flags, height_cm, weight_kg, weak_star, old_ovr, t_lv1)
        d_lv1, v_lv1 = derive_deep_232(r_lv1, flags, height_cm, weight_kg, weak_star)
        for x in d_lv1 + v_lv1:
            if math.isnan(x) or math.isinf(x):
                nan_count += 1
            if x < 0.0 or x > 120.0:
                out_range += 1

        new_ovr = int(clip(math.floor(role_score_v2(pos, d_lv1) + offset + 0.5), 1, 99))
        # Guard strict non-overlapping star band after float rounding
        b_lo, b_hi = (BANDS_HISTORY if is_hist else BANDS_ACTIVE)[star]
        new_ovr = int(max(b_lo, min(b_hi, new_ovr)))
        delta = new_ovr - old_ovr
        delta_hist[delta] += 1
        pos_deltas[pos].append(delta)
        sr = star_ranges[star]
        if new_ovr < sr[0]: sr[0] = new_ovr
        if new_ovr > sr[1]: sr[1] = new_ovr
        sr[2] += 1
        valid_rows += 1

        vis_new = {
            "foot_power": int(math.floor(clip(v_lv1[26]) + 1e-9)),
            "def_awareness": int(math.floor(clip(v_lv1[27]) + 1e-9)),
            "def_engagement": int(math.floor(clip(v_lv1[28]) + 1e-9)),
            "gk_saving": int(math.floor(clip(v_lv1[29]) + 1e-9)),
        }
        ue_stats = build_ue_stats(r_lv1, vis_new)
        club = str(vals[ci["俱乐部"]] or "")
        prev = lookup_map.get((en, pos))
        row_info = {
            "name_cn": str(cn), "name_en": en, "pos": pos, "club": club,
            "star": star, "old_ovr": old_ovr, "peak_v2_ovr": peak_v2_ovr,
            "new_ovr": new_ovr, "delta": delta, "k_lv1": k_val,
            "raw_new_peak": {k: int(r_peak[k]) for k in ("FWP", "DAW", "DEN", "GKSAV")},
            "raw_new": {k: int(r_lv1[k]) for k in ("FWP", "DAW", "DEN", "GKSAV")},
            "vis_new": vis_new,
            "ue_stats": ue_stats,
            "max_ue_stat": max(ue_stats.values()),
            "calibrated": cal_key in cal_map,
            "note": cal_map[cal_key]["note"] if cal_key in cal_map else "",
        }
        if prev is None or (prev["club"] == "无俱乐部" and club != "无俱乐部") or peak_v2_ovr > prev["peak_v2_ovr"]:
            lookup_map[(en, pos)] = row_info

        if apply:
            # Write scaled Lv.1 ability columns
            for _, col_1idx, code in scale_col_indices:
                ws.cell(row=row_idx, column=col_1idx, value=int(clip(round(r_lv1[code]))))
            ws.cell(row=row_idx, column=ci["总评"] + 1, value=new_ovr)
            ws.cell(row=row_idx, column=base_len + 1, value=int(r_lv1["FWP"]))
            ws.cell(row=row_idx, column=base_len + 2, value=int(r_lv1["DAW"]))
            ws.cell(row=row_idx, column=base_len + 3, value=int(r_lv1["DEN"]))
            ws.cell(row=row_idx, column=base_len + 4, value=int(r_lv1["GKSAV"]))
            ws.cell(row=row_idx, column=base_len + 5, value=old_ovr)
            ws.cell(row=row_idx, column=base_len + 6, value=star)
            ws.cell(row=row_idx, column=base_len + 7, value=peak_v2_ovr)
            ws.cell(row=row_idx, column=base_len + 8, value=k_val)

        want_sample = (en in sample_names and (cal_key in cal_map) and len([x for x in spot_checks if x["name_en"] == en]) == 0)
        want_low_star = (not is_hist and star < 5 and star not in sample_seen_star and not club.startswith("Dummy") and pos in ("CF", "CMF", "CB", "GK"))
        if want_sample or want_low_star:
            if want_low_star:
                sample_seen_star.add(star)
            bcap = 10 + 5 * star
            mlv = MAX_LEVEL_BY_STAR[star]
            o1, v1 = simulate_growth_v2(r_lv1, pos, flags, height_cm, weight_kg, weak_star, offset, star, 1, 0, links)
            ob, vb = simulate_growth_v2(r_lv1, pos, flags, height_cm, weight_kg, weak_star, offset, star, bcap, 0, links)
            om, vm = simulate_growth_v2(r_lv1, pos, flags, height_cm, weight_kg, weak_star, offset, star, mlv, 5, links)
            row_info_sim = dict(row_info)
            row_info_sim.pop("ue_stats", None)
            row_info_sim["sim"] = {
                "lv1": {"ovr": o1, "max_vis": max(v1), "fin": v1[0], "shp": v1[1], "lsh": v1[2], "fwp": v1[26], "daw": v1[27], "den": v1[28], "gks": v1[29]},
                f"lv{bcap}": {"ovr": ob, "max_vis": max(vb), "fin": vb[0], "shp": vb[1], "lsh": vb[2], "fwp": vb[26], "daw": vb[27], "den": vb[28], "gks": vb[29]},
                f"lv{mlv}_bt5": {"ovr": om, "max_vis": max(vm), "fin": vm[0], "shp": vm[1], "lsh": vm[2], "fwp": vm[26], "daw": vm[27], "den": vm[28], "gks": vm[29]},
                "base_cap": bcap, "max_lv": mlv,
            }
            if want_sample:
                spot_checks.append(row_info_sim)
            progression_samples.append(row_info_sim)

    if apply:
        wb.save(src_path)
    wb.close()

    # Assert strict non-overlapping monotonic star bands!
    ordered_stars = sorted(star_ranges.keys())
    for i in range(len(ordered_stars) - 1):
        s_lo, s_hi = ordered_stars[i], ordered_stars[i + 1]
        assert star_ranges[s_lo][1] < star_ranges[s_hi][0], (
            f"{label} star band overlap! {s_lo}★ max={star_ranges[s_lo][1]} >= {s_hi}★ min={star_ranges[s_hi][0]}"
        )

    print(f"\n=== {label} ({src_path.name}) | apply={apply} ===")
    print(f"valid_rows={valid_rows}, calibrated_row_hits={cal_hits}, nan={nan_count}, extreme_oob={out_range}")
    print("Lv.1 OVR by star [min, max, count]:", {s: star_ranges[s] for s in ordered_stars})
    print("Mean (Lv.1 - Peak) delta by pos:", {p: round(sum(xs)/len(xs), 3) for p, xs in sorted(pos_deltas.items())})
    for sc in progression_samples:
        sm = sc["sim"]
        bc, ml = sm["base_cap"], sm["max_lv"]
        print(f"  {sc['star']}★ {sc['pos']:3s} {sc['name_en']:21s} pk={sc['old_ovr']} k={sc['k_lv1']:.3f} | "
              f"Lv1={sm['lv1']['ovr']} -> Lv{bc}={sm[f'lv{bc}']['ovr']} -> Lv{ml}+BT5={sm[f'lv{ml}_bt5']['ovr']} | "
              f"maxUE1={sc['max_ue_stat']} maxV99={sm[f'lv{ml}_bt5']['max_vis']}")
    return lookup_map, {
        "valid_rows": valid_rows, "calibrated_row_hits": cal_hits, "nan": nan_count,
        "star_ranges": {str(s): star_ranges[s] for s in ordered_stars},
        "delta_hist": dict(sorted(delta_hist.items())),
        "mean_delta_by_pos": {p: round(sum(xs)/len(xs), 3) for p, xs in sorted(pos_deltas.items())},
        "spot_checks": spot_checks,
        "progression_samples": progression_samples,
    }

def check_all_60_identity():
    d60 = [60.0] * 232
    for pos in ["GK","CB","LB","RB","LWB","RWB","DMF","CMF","AMF","LMF","RMF","LWF","RWF","SS","CF"]:
        s = role_score_v2(pos, d60)
        assert abs(s - 60.0) < 1e-4, f"All-60 deep roleScore failed for {pos}: {s}"
    r = {code: 60.0 for code in COL_TO_CODE.values()}
    d, v = derive_deep_232(r, set(), 180.0, 75.0, 3)
    for idx in range(216, 232):
        assert abs(d[idx] - 60.0) < 1e-4, f"All-60 raw->deep failed at D[{idx}]: {d[idx]}"
    for idx in range(26, 30):
        assert abs(v[idx] - 60.0) < 1e-4, f"All-60 raw->vis failed at V[{idx}]: {v[idx]}"
    print("All-60 identity check PASSED for all 15 roles and D[216..231], V[26..29]!")

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--apply", action="store_true", help="Write backups, updated xlsx files, starter_database.json, and audit report")
    args = ap.parse_args()

    check_all_60_identity()
    cal = json.loads(CAL_PATH.read_text(encoding="utf-8"))

    if args.apply:
        BACKUP_DIR.mkdir(parents=True, exist_ok=True)
        for p in (NOW_XLSX, STARTER_JSON):
            dst = BACKUP_DIR / p.name
            if p.exists() and not dst.exists():
                shutil.copy2(p, dst)
                print(f"Backed up {p.name} -> {dst}")

    links = load_go_links()
    active_map, active_stats = process_workbook(NOW_XLSX, "now_player", cal["active"], args.apply, "ACTIVE", False, links)
    if HIST_XLSX.exists():
        hist_map, hist_stats = process_workbook(HIST_XLSX, "history_player", cal.get("history", {}), args.apply, "HISTORY", True, links)
    else:
        hist_map, hist_stats = {}, {"status": "removed_reserved_for_admin_upload", "rows": 0}
        print("\n=== HISTORY skipped (history_player.xlsx absent; reserved for admin upload) ===")

    # Update starter_database.json (read from backup if exists for idempotency)
    sd_src = (BACKUP_DIR / STARTER_JSON.name) if (BACKUP_DIR / STARTER_JSON.name).exists() else STARTER_JSON
    sd = json.loads(sd_src.read_text(encoding="utf-8"))
    sd_delta_hist = collections.Counter()
    sd_star_ranges = collections.defaultdict(lambda: [999, -1, 0])
    sd_ge90 = []
    sd_missing = 0
    for p in sd["players"]:
        key = (p["name_en"], p["pos"])
        info = active_map.get(key)
        if not info:
            sd_missing += 1
            continue
        old = p["ovr"]
        p["ovr"] = info["new_ovr"]
        p["star"] = info["star"]
        p["stats"] = dict(info["ue_stats"])
        sd_delta_hist[info["new_ovr"] - old] += 1
        sr = sd_star_ranges[info["star"]]
        sr[0] = min(sr[0], info["new_ovr"])
        sr[1] = max(sr[1], info["new_ovr"])
        sr[2] += 1
        hi = [(k, v) for k, v in p["stats"].items() if v >= 90]
        if hi:
            sd_ge90.append((p["name_en"], p["pos"], p["ovr"], hi))
    ordered_sd_stars = sorted(sd_star_ranges.keys())
    for i in range(len(ordered_sd_stars) - 1):
        sl, sh = ordered_sd_stars[i], ordered_sd_stars[i + 1]
        assert sd_star_ranges[sl][1] < sd_star_ranges[sh][0], f"starter_database star overlap: {sl}★ max={sd_star_ranges[sl][1]} >= {sh}★ min={sd_star_ranges[sh][0]}"
    assert not sd_ge90, f"Unexpected Lv.1 stats >= 90 in starter_database: {sd_ge90}"
    sd["version"] = "2027.3"
    print(f"\n=== STARTER_DATABASE ({len(sd['players'])} players) | missing={sd_missing} | stats>=90={len(sd_ge90)} ===")
    print("Lv.1 OVR by star [min, max, count]:", {s: sd_star_ranges[s] for s in ordered_sd_stars})
    haaland = next(p for p in sd["players"] if p["name_en"] == "Erling Haaland")
    print("Haaland in starter_database v2.1 (Lv.1):", json.dumps(haaland, ensure_ascii=False))

    if args.apply:
        STARTER_JSON.write_text(json.dumps(sd, ensure_ascii=False, indent=2), encoding="utf-8")
        # Also write Go parity test vector
        r_test = {code: 60.0 for code in COL_TO_CODE.values()}
        r_test.update({"FWP": 91.0, "DAW": 47.0, "DEN": 52.0, "GKSAV": 40.0, "SHP": 89.0, "STR": 82.0, "JMP": 70.0, "FIN": 86.0})
        d_vec, v_vec = derive_deep_232(r_test, {"重炮手", "一脚射门"}, 195.0, 87.0, 4)
        audit = {
            "version": "2.1-lv1-inverse",
            "deep_count": 232,
            "deep_blob_bytes": 928,
            "visible_count": 30,
            "ue_stats_count": 32,
            "bands_active": BANDS_ACTIVE,
            "peak_fixes_active": PEAK_FIXES_ACTIVE,
            "active": active_stats,
            "history_status": "removed_reserved_for_admin_upload",
            "starter_database": {
                "count": len(sd["players"]),
                "missing": sd_missing,
                "stats_ge_90": len(sd_ge90),
                "star_ranges": {str(s): sd_star_ranges[s] for s in ordered_sd_stars},
                "delta_hist": dict(sorted(sd_delta_hist.items())),
                "haaland": haaland,
            },
            "parity_vector": {
                "d_216_231": [round(x, 4) for x in d_vec[216:]],
                "v_26_29": [int(math.floor(clip(x) + 1e-9)) for x in v_vec[26:]],
                "cf_role_score_v2": round(role_score_v2("CF", d_vec), 4),
            },
        }
        AUDIT_JSON.write_text(json.dumps(audit, ensure_ascii=False, indent=2), encoding="utf-8")
        print(f"Wrote {STARTER_JSON} and {AUDIT_JSON}")

if __name__ == "__main__":
    main()
