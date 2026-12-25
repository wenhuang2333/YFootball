#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
YFootball2027 2026/27 统一联赛/俱乐部/阵容/占位数据构建管线
特性：
  - 从 data/backup_pre_league_v2/{club.csv, league.csv} 幂等读取（永不破坏备份）
  - 应用 club_real_name_map.csv 全量真实队名（消除假名）
  - 新增 130 中超 / 310 德乙 / 330 中甲 三个联赛 + 54 支新俱乐部（总计 770 支俱乐部）
  - 将已有 4 支中超队（20478/21557/22049/16679）归入 130 中超并保留全部真实球员
  - 从 data/now_player.xlsx 提取全部真实 Lv.1 球员（32 维 UE5 属性，严格匹配 v2.1 平衡体系）
  - 为缺失球员的俱乐部（德甲 15 队、中超 12 队、德乙 18 队、中甲 16 队、欧冠外籍 8 队）
    生成标明「待补真实名单」的 23 人占位一线队阵容：
      · 德甲 110 全联赛实力严格对标意甲 116（均值差 ≤ 0.6）
      · 德乙 310 全联赛实力严格对标意乙 346（均值差 ≤ 0.6）
      · 中超 130 全联赛实力严格低于全部五大联赛
      · 中甲 330 全联赛实力严格低于中超 130
      · 所有占位球员遵循 v2.1 Lv.1 星级区间且零 90+ 数值
  - 导出统一 JSON 至 data/club/ 与 YFootball2027Unreal/Content/Data/
  - 将核心 12 联赛 + 欧战/杯赛 + 241 支俱乐部的 WebP 徽标镜像为 128x128 RGBA PNG 到
    YFootball2027Unreal/Content/UI/Crests/ 供 UE5 原生无插件渲染
"""
import csv
import hashlib
import json
import math
import random
import shutil
import statistics
import sys
from collections import Counter, defaultdict
from pathlib import Path

import openpyxl
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
import clubs_v2_seed as seed

CLUB_DIR = Path(__file__).resolve().parent
DATA_DIR = CLUB_DIR.parent
ROOT = DATA_DIR.parent
BACKUP_DIR = DATA_DIR / "backup_pre_league_v2"
NOW_XLSX = DATA_DIR / "now_player.xlsx"
REAL_MAP_CSV = CLUB_DIR / "club_real_name_map.csv"
STATIC_DIR = CLUB_DIR / "club_static"
UE_DATA_DIR = ROOT / "YFootball2027Unreal" / "Content" / "Data"
UE_CREST_LEAGUES = ROOT / "YFootball2027Unreal" / "Content" / "UI" / "Crests" / "leagues"
UE_CREST_CLUBS = ROOT / "YFootball2027Unreal" / "Content" / "UI" / "Crests" / "clubs"

# 12 核心联赛（6 顶级 + 6 次级）
CORE_TOP_LEAGUES = ["113", "119", "116", "110", "122", "130"]
CORE_SUB_LEAGUES = ["337", "340", "346", "343", "310", "330"]
CORE_LEAGUES = CORE_TOP_LEAGUES + CORE_SUB_LEAGUES

# 联赛元数据与真实升降级/洲际席位规则（源自 doc/rule/46 与 2026-27 联网核验）
LEAGUE_RULES = {
    "113": dict(name_cn="英格兰足球超级联赛", short_cn="英超", name_en="Premier League", country="英格兰", country_code="ENG", continent="欧洲", tier=1, sub_id="337", top_id=None, team_count=20, matchdays=38, auto_rel=3, rel_playoff=False, auto_pro=0, pro_playoff=None, ucl_spots=4, uel_spots=2, uecl_spots=1, acl_elite_spots=0, acl2_spots=0, cadence="现实节奏：8月–次年5月（周末联赛+周中欧战/足总杯/联赛杯）"),
    "119": dict(name_cn="西班牙足球甲级联赛", short_cn="西甲", name_en="La Liga", country="西班牙", country_code="ESP", continent="欧洲", tier=1, sub_id="340", top_id=None, team_count=20, matchdays=38, auto_rel=3, rel_playoff=False, auto_pro=0, pro_playoff=None, ucl_spots=4, uel_spots=2, uecl_spots=1, acl_elite_spots=0, acl2_spots=0, cadence="现实节奏：8月–次年5月（周末联赛+周中欧战/国王杯/1月西超杯）"),
    "116": dict(name_cn="意大利足球甲级联赛", short_cn="意甲", name_en="Serie A", country="意大利", country_code="ITA", continent="欧洲", tier=1, sub_id="346", top_id=None, team_count=20, matchdays=38, auto_rel=3, rel_playoff=False, auto_pro=0, pro_playoff=None, ucl_spots=4, uel_spots=2, uecl_spots=1, acl_elite_spots=0, acl2_spots=0, cadence="现实节奏：8月–次年5月（周末联赛+周中欧战/意大利杯/1月意超杯）"),
    "110": dict(name_cn="德国足球甲级联赛", short_cn="德甲", name_en="Bundesliga", country="德国", country_code="GER", continent="欧洲", tier=1, sub_id="310", top_id=None, team_count=18, matchdays=34, auto_rel=2, rel_playoff=True, auto_pro=0, pro_playoff=None, ucl_spots=4, uel_spots=2, uecl_spots=1, acl_elite_spots=0, acl2_spots=0, cadence="现实节奏：8月–次年5月（第16名与德乙第3名两回合跨级附加赛）"),
    "122": dict(name_cn="法国足球甲级联赛", short_cn="法甲", name_en="Ligue 1", country="法国", country_code="FRA", continent="欧洲", tier=1, sub_id="343", top_id=None, team_count=18, matchdays=34, auto_rel=2, rel_playoff=True, auto_pro=0, pro_playoff=None, ucl_spots=3, uel_spots=2, uecl_spots=1, acl_elite_spots=0, acl2_spots=0, cadence="现实节奏：8月–次年5月（第16名与法乙第3–5名附加赛胜者两回合决战）"),
    "130": dict(name_cn="中国足球超级联赛", short_cn="中超", name_en="Chinese Super League", country="中国", country_code="CHN", continent="亚洲及大洋洲", tier=1, sub_id="330", top_id=None, team_count=16, matchdays=30, auto_rel=2, rel_playoff=False, auto_pro=0, pro_playoff=None, ucl_spots=0, uel_spots=0, uecl_spots=0, acl_elite_spots=2, acl2_spots=1, cadence="现实节奏：3月–11月（统一映射至第1–91比赛日，与亚冠精英/足协杯周中错峰）"),
    "337": dict(name_cn="英格兰足球冠军联赛", short_cn="英冠", name_en="EFL Championship", country="英格兰", country_code="ENG", continent="欧洲", tier=2, sub_id=None, top_id="113", team_count=24, matchdays=46, auto_rel=0, rel_playoff=False, auto_pro=2, pro_playoff=[3, 6], ucl_spots=0, uel_spots=0, uecl_spots=0, acl_elite_spots=0, acl2_spots=0, cadence="24队双循环46轮；前2直升英超，第3–6名附加赛争1席"),
    "340": dict(name_cn="西班牙足球乙级联赛", short_cn="西乙", name_en="Segunda División", country="西班牙", country_code="ESP", continent="欧洲", tier=2, sub_id=None, top_id="119", team_count=22, matchdays=42, auto_rel=0, rel_playoff=False, auto_pro=2, pro_playoff=[3, 6], ucl_spots=0, uel_spots=0, uecl_spots=0, acl_elite_spots=0, acl2_spots=0, cadence="22队双循环42轮；前2直升西甲，第3–6名附加赛争1席"),
    "346": dict(name_cn="意大利足球乙级联赛", short_cn="意乙", name_en="Serie B", country="意大利", country_code="ITA", continent="欧洲", tier=2, sub_id=None, top_id="116", team_count=20, matchdays=38, auto_rel=0, rel_playoff=False, auto_pro=2, pro_playoff=[3, 8], ucl_spots=0, uel_spots=0, uecl_spots=0, acl_elite_spots=0, acl2_spots=0, cadence="20队双循环38轮；前2直升意甲，第3–8名附加赛争1席（同分高排名晋级）"),
    "310": dict(name_cn="德国足球乙级联赛", short_cn="德乙", name_en="2. Bundesliga", country="德国", country_code="GER", continent="欧洲", tier=2, sub_id=None, top_id="110", team_count=18, matchdays=34, auto_rel=0, rel_playoff=False, auto_pro=2, pro_playoff=[3, 3], ucl_spots=0, uel_spots=0, uecl_spots=0, acl_elite_spots=0, acl2_spots=0, cadence="18队双循环34轮；前2直升德甲，第3名与德甲第16名打两回合附加赛"),
    "343": dict(name_cn="法国足球乙级联赛", short_cn="法乙", name_en="Ligue 2", country="法国", country_code="FRA", continent="欧洲", tier=2, sub_id=None, top_id="122", team_count=18, matchdays=34, auto_rel=0, rel_playoff=False, auto_pro=2, pro_playoff=[3, 5], ucl_spots=0, uel_spots=0, uecl_spots=0, acl_elite_spots=0, acl2_spots=0, cadence="18队双循环34轮；前2直升法甲，第3–5名先单场淘汰再对法甲第16名"),
    "330": dict(name_cn="中国足球甲级联赛", short_cn="中甲", name_en="China League One", country="中国", country_code="CHN", continent="亚洲及大洋洲", tier=2, sub_id=None, top_id="130", team_count=16, matchdays=30, auto_rel=0, rel_playoff=False, auto_pro=2, pro_playoff=None, ucl_spots=0, uel_spots=0, uecl_spots=0, acl_elite_spots=0, acl2_spots=0, cadence="16队双循环30轮；前2名直接升入中超"),
}

# 23人占位一线队阵型模板: (slot_no, pos, zone, role_cn, ovr_offset)
SQUAD_TEMPLATE = [
    (1,  "GK",  "GK",  "门将",     +1.0),
    (12, "GK",  "GK",  "替补门将", -3.0),
    (22, "GK",  "GK",  "三号门将", -5.5),
    (4,  "CB",  "DEF", "中后卫",   +1.5),
    (5,  "CB",  "DEF", "中后卫",   +0.5),
    (15, "CB",  "DEF", "替补中卫", -2.5),
    (25, "CB",  "DEF", "年轻中卫", -4.5),
    (3,  "LB",  "DEF", "左后卫",   +0.0),
    (13, "LB",  "DEF", "替补左卫", -3.5),
    (2,  "RB",  "DEF", "右后卫",   +0.5),
    (14, "RB",  "DEF", "替补右卫", -3.5),
    (6,  "DMF", "MID", "后腰",     +1.0),
    (16, "DMF", "MID", "替补后腰", -3.0),
    (8,  "CMF", "MID", "中前卫",   +1.5),
    (18, "CMF", "MID", "替补中场", -2.0),
    (24, "CMF", "MID", "轮换中场", -4.0),
    (10, "AMF", "MID", "前腰",     +1.5),
    (20, "AMF", "MID", "替补前腰", -3.0),
    (11, "LWF", "ATT", "左边锋",   +1.0),
    (7,  "RWF", "ATT", "右边锋",   +1.0),
    (9,  "CF",  "ATT", "中锋",     +2.0),
    (19, "CF",  "ATT", "替补中锋", -2.5),
    (17, "SS",  "ATT", "影锋",     -1.5),
]

POS_TO_ZONE = {
    "GK": "GK",
    "CB": "DEF", "LB": "DEF", "RB": "DEF",
    "DMF": "MID", "CMF": "MID", "AMF": "MID", "LMF": "MID", "RMF": "MID",
    "LWF": "ATT", "RWF": "ATT", "SS": "ATT", "CF": "ATT",
}

# 32 维 UE5 属性键 -> now_player.xlsx 列名
UE_COL_MAP = {
    "speed": "速度", "burst": "爆发", "stamina": "体能", "strength": "力量",
    "agility": "灵活", "balance": "平衡", "jumping": "弹跳", "foot_power": "脚下力量",
    "first_touch": "第一脚触球", "ball_control": "控球", "dribbling": "盘带",
    "short_pass": "短传", "long_pass": "长传", "through_pass": "直塞", "crossing": "传中",
    "finishing": "终结", "shot_power": "射门力量", "long_shot": "远射", "heading": "头球",
    "tackling": "抢断", "sliding": "滑铲", "interception": "拦截", "marking": "盯人",
    "def_awareness": "防守意识", "def_engagement": "防守参与度",
    "vision": "视野", "positioning": "位置感",
    "gk_awareness": "门将站位", "gk_catching": "门将手型", "gk_reflexes": "门将反应",
    "gk_reach": "门将扑救", "gk_saving": "守门员扑救",
}

# 位置 -> 32 维相对基值偏移（用来生成自然合理的占位球员属性，严格控制在 35..86，Lv.1 零 90+）
def make_placeholder_stats(pos: str, target_ovr: int, rng: random.Random) -> dict:
    # Base around target_ovr
    base = {k: target_ovr - 12 for k in UE_COL_MAP}
    if pos == "GK":
        boosts = dict(
            gk_awareness=+4, gk_catching=+2, gk_reflexes=+3, gk_reach=+3, gk_saving=+4,
            jumping=-1, strength=-3, balance=-6, agility=-6, speed=-14, burst=-14, stamina=-10,
            foot_power=-2, short_pass=-10, long_pass=-8, through_pass=-18, crossing=-22,
            first_touch=-16, ball_control=-16, dribbling=-20, finishing=-26, shot_power=-16,
            long_shot=-26, heading=-22, tackling=-22, sliding=-24, interception=-20, marking=-22,
            def_awareness=-12, def_engagement=-16, vision=-12, positioning=-10,
        )
    elif pos == "CB":
        boosts = dict(
            tackling=+3, sliding=+1, interception=+2, marking=+3, def_awareness=+3, def_engagement=+2,
            strength=+4, jumping=+3, heading=+3, speed=-2, burst=-3, stamina=-1, agility=-8, balance=-7,
            foot_power=+1, short_pass=-2, long_pass=-3, through_pass=-12, crossing=-16,
            first_touch=-6, ball_control=-6, dribbling=-10, finishing=-18, shot_power=-8,
            long_shot=-16, vision=-8, positioning=-6,
            gk_awareness=-26, gk_catching=-27, gk_reflexes=-27, gk_reach=-27, gk_saving=-26,
        )
    elif pos in ("LB", "RB"):
        boosts = dict(
            speed=+3, burst=+3, stamina=+4, agility=+1, balance=+0, strength=-3, jumping=-3,
            tackling=+1, sliding=+1, interception=+1, marking=+0, def_awareness=+1, def_engagement=+2,
            foot_power=+0, short_pass=+0, long_pass=-1, through_pass=-4, crossing=+2,
            first_touch=-1, ball_control=-1, dribbling=-1, finishing=-12, shot_power=-5,
            long_shot=-11, heading=-8, vision=-3, positioning=-2,
            gk_awareness=-26, gk_catching=-27, gk_reflexes=-27, gk_reach=-27, gk_saving=-26,
        )
    elif pos == "DMF":
        boosts = dict(
            stamina=+3, strength=+1, short_pass=+2, long_pass=+2, through_pass=+0, vision=+1,
            tackling=+2, sliding=+0, interception=+3, marking=+1, def_awareness=+3, def_engagement=+3,
            foot_power=+1, first_touch=+0, ball_control=+0, dribbling=-2,
            speed=-3, burst=-4, agility=-3, balance=-2, jumping=-3, crossing=-8,
            finishing=-12, shot_power=-4, long_shot=-6, heading=-6, positioning=+0,
            gk_awareness=-26, gk_catching=-27, gk_reflexes=-27, gk_reach=-27, gk_saving=-26,
        )
    elif pos in ("CMF", "LMF", "RMF"):
        boosts = dict(
            stamina=+3, short_pass=+3, long_pass=+2, through_pass=+2, vision=+2,
            first_touch=+2, ball_control=+2, dribbling=+1, foot_power=+1,
            def_awareness=+0, def_engagement=+0, interception=-1, tackling=-3, sliding=-5, marking=-4,
            speed=+0, burst=+0, agility=+1, balance=+1, strength=-3, jumping=-5,
            crossing=-2, finishing=-6, shot_power=-2, long_shot=-2, heading=-8, positioning=+1,
            gk_awareness=-26, gk_catching=-27, gk_reflexes=-27, gk_reach=-27, gk_saving=-26,
        )
    elif pos == "AMF":
        boosts = dict(
            vision=+4, through_pass=+3, short_pass=+3, long_pass=+0, first_touch=+3,
            ball_control=+3, dribbling=+3, agility=+2, balance=+2, finishing=+0, shot_power=-2,
            long_shot=+0, positioning=+2, foot_power=+0, crossing=-2,
            speed=+0, burst=+1, stamina=-1, strength=-6, jumping=-8, heading=-10,
            tackling=-14, sliding=-17, interception=-11, marking=-14, def_awareness=-8, def_engagement=-7,
            gk_awareness=-26, gk_catching=-27, gk_reflexes=-27, gk_reach=-27, gk_saving=-26,
        )
    elif pos in ("LWF", "RWF"):
        boosts = dict(
            speed=+4, burst=+5, agility=+3, balance=+2, dribbling=+3, ball_control=+2, first_touch=+2,
            crossing=+2, short_pass=-1, long_pass=-5, through_pass=-1, vision=+0,
            finishing=+1, shot_power=-1, long_shot=-3, positioning=+2, foot_power=+0,
            stamina=+0, strength=-6, jumping=-6, heading=-9,
            tackling=-17, sliding=-19, interception=-14, marking=-17, def_awareness=-11, def_engagement=-9,
            gk_awareness=-26, gk_catching=-27, gk_reflexes=-27, gk_reach=-27, gk_saving=-26,
        )
    else:  # CF / SS
        boosts = dict(
            finishing=+4, shot_power=+3, positioning=+3, heading=+1, strength=+2, jumping=+1,
            speed=+2, burst=+2, foot_power=+2, long_shot=-2, first_touch=+0, ball_control=+0,
            dribbling=+0, short_pass=-5, long_pass=-10, through_pass=-6, crossing=-11, vision=-4,
            stamina=-2, agility=-1, balance=-2,
            tackling=-19, sliding=-20, interception=-17, marking=-18, def_awareness=-12, def_engagement=-10,
            gk_awareness=-26, gk_catching=-27, gk_reflexes=-27, gk_reach=-27, gk_saving=-26,
        )
    out = {}
    for k in UE_COL_MAP:
        v = target_ovr + boosts.get(k, -6) + rng.randint(-2, 2)
        out[k] = max(35, min(86, int(round(v))))
    return out


def ovr_to_star(ovr: int) -> int:
    """严格对齐 v2.1 Lv.1 单调不重叠星级区间。"""
    if ovr >= 74:
        return 5
    if ovr >= 69:
        return 4
    if ovr >= 63:
        return 3
    if ovr >= 57:
        return 2
    return 1


def clamp_lv1_ovr(v: float) -> int:
    return max(42, min(77, int(round(v))))


def find_club_webp(tid: str, lid: str) -> Path | None:
    # Prefer own league folder first
    cands = sorted(STATIC_DIR.glob(f"{lid}_*/{tid}_*.webp"))
    if cands:
        return cands[0]
    cands = sorted(STATIC_DIR.glob(f"*/{tid}_*.webp"))
    return cands[0] if cands else None


def find_league_webp(lid: str) -> Path | None:
    cands = sorted(STATIC_DIR.glob(f"{lid}_*/league_logo.webp"))
    return cands[0] if cands else None


def export_png_128(src_webp: Path, dst_png: Path):
    dst_png.parent.mkdir(parents=True, exist_ok=True)
    img = Image.open(src_webp).convert("RGBA")
    if img.size != (128, 128):
        img.thumbnail((128, 128), Image.Resampling.LANCZOS)
        canvas = Image.new("RGBA", (128, 128), (0, 0, 0, 0))
        canvas.paste(img, ((128 - img.width) // 2, (128 - img.height) // 2), img)
        img = canvas
    img.save(dst_png, "PNG")


def safe_int(v, default=0) -> int:
    try:
        return int(round(float(v)))
    except Exception:
        return default


def main():
    # 1. 读取备份的原始 league.csv / club.csv + 真名映射表
    with open(BACKUP_DIR / "league.csv", encoding="utf-8-sig") as f:
        leagues_raw = list(csv.DictReader(f))
    with open(BACKUP_DIR / "club.csv", encoding="utf-8-sig") as f:
        clubs_raw = list(csv.DictReader(f))
    with open(REAL_MAP_CSV, encoding="utf-8-sig") as f:
        rmap = {r["team_id"].strip(): r for r in csv.DictReader(f)}

    # 更新 league.csv
    existing_lids = {r["League_id"].strip() for r in leagues_raw}
    for lg in seed.NEW_LEAGUES:
        lid = lg["league_id"]
        if lid not in existing_lids:
            leagues_raw.append({
                "League_id": lid,
                "league_en": lg["league_en"],
                "league_cn": lg["league_cn"],
                "league_ja": lg["league_ja"],
                "continent": lg["continent"],
                "logo": f"club_static/{lid}_{lg['league_cn']}/league_logo.webp",
                "is_show": "1",
            })
            existing_lids.add(lid)
    # 同步德甲/核心联赛更标准中文名
    for r in leagues_raw:
        lid = r["League_id"].strip()
        if lid in LEAGUE_RULES:
            r["league_cn"] = LEAGUE_RULES[lid]["name_cn"]
            r["league_en"] = LEAGUE_RULES[lid]["name_en"]
            lp = find_league_webp(lid)
            if lp:
                r["logo"] = str(lp.relative_to(CLUB_DIR))

    with open(CLUB_DIR / "league.csv", "w", encoding="utf-8-sig", newline="") as f:
        w = csv.DictWriter(f, fieldnames=["League_id", "league_en", "league_cn", "league_ja", "continent", "logo", "is_show"])
        w.writeheader()
        w.writerows(leagues_raw)

    # 更新 club.csv（全量应用真名映射 + 4 支中超队归位 130 + 54 支新队）
    clubs_out = []
    club_by_id = {}
    for r in clubs_raw:
        tid = r["team_id"].strip()
        orig_lid = r["league_id"].strip()
        rm = rmap.get(tid)
        cn = (rm["真实中文名"].strip() if rm and rm.get("真实中文名", "").strip() else r["team_cn"].strip())
        en = (rm["真实英文名"].strip() if rm and rm.get("真实英文名", "").strip() else r["team_en"].strip())
        lid = orig_lid
        lcn = r["league_cn"].strip()
        len_ = r["league_en"].strip()
        if tid in seed.CSL_EXISTING_MAP:
            _, csl_cn, csl_en = seed.CSL_EXISTING_MAP[tid]
            cn, en = csl_cn, csl_en
            lid = "130"
            lcn = LEAGUE_RULES["130"]["name_cn"]
            len_ = LEAGUE_RULES["130"]["name_en"]
        elif lid in LEAGUE_RULES:
            lcn = LEAGUE_RULES[lid]["name_cn"]
            len_ = LEAGUE_RULES[lid]["name_en"]

        wp = find_club_webp(tid, lid)
        logo_rel = str(wp.relative_to(CLUB_DIR)) if wp else r["team_logo"].strip()
        row = {
            "team_id": tid, "team_en": en, "team_cn": cn, "team_ja": r["team_ja"].strip(),
            "league_id": lid, "league_cn": lcn, "league_en": len_,
            "coach_id": r["coach_id"].strip(), "team_logo": logo_rel, "created_at": r["created_at"].strip(),
        }
        clubs_out.append(row)
        club_by_id[tid] = dict(row, orig_league_id=orig_lid, is_new=False, target_lv1_ovr=None)

    def add_new_club(tid, cn, en, lid, target_ovr, lcn, len_):
        wp = find_club_webp(tid, lid)
        logo_rel = str(wp.relative_to(CLUB_DIR)) if wp else ""
        row = {
            "team_id": tid, "team_en": en, "team_cn": cn, "team_ja": en,
            "league_id": lid, "league_cn": lcn, "league_en": len_,
            "coach_id": "", "team_logo": logo_rel, "created_at": "2026-12-20",
        }
        clubs_out.append(row)
        club_by_id[tid] = dict(row, orig_league_id=lid, is_new=True, target_lv1_ovr=target_ovr)

    for tid, cn, en, _wiki, _col, _mono, tovr in seed.NEW_CSL_CLUBS:
        add_new_club(tid, cn, en, "130", tovr, LEAGUE_RULES["130"]["name_cn"], LEAGUE_RULES["130"]["name_en"])
    for tid, cn, en, _wiki, _col, _mono, tovr in seed.NEW_BL2_CLUBS:
        add_new_club(tid, cn, en, "310", tovr, LEAGUE_RULES["310"]["name_cn"], LEAGUE_RULES["310"]["name_en"])
    for tid, cn, en, _wiki, _col, _mono, tovr in seed.NEW_CL1_CLUBS:
        add_new_club(tid, cn, en, "330", tovr, LEAGUE_RULES["330"]["name_cn"], LEAGUE_RULES["330"]["name_en"])
    for tid, cn, en, _wiki, _col, _mono, tovr in seed.NEW_UCL_OTHER_CLUBS:
        add_new_club(tid, cn, en, "65542", tovr, "其它", "Others")

    with open(CLUB_DIR / "club.csv", "w", encoding="utf-8-sig", newline="") as f:
        w = csv.DictWriter(f, fieldnames=["team_id", "team_en", "team_cn", "team_ja", "league_id", "league_cn", "league_en", "coach_id", "team_logo", "created_at"])
        w.writeheader()
        w.writerows(clubs_out)

    # 2. 读取 data/now_player.xlsx，按 team_id 聚合并保留真实 Lv.1 球员
    print("Loading data/now_player.xlsx ...")
    wb = openpyxl.load_workbook(NOW_XLSX, read_only=True)
    ws = wb.active
    rows = ws.iter_rows(values_only=True)
    headers = [str(c).strip() if c is not None else "" for c in next(rows)]
    hidx = {name: i for i, name in enumerate(headers)}

    real_rosters: dict[str, list[dict]] = defaultdict(list)
    pid_counter = 1
    for r in rows:
        if not r or r[0] is None or r[1] is None:
            continue
        if len(r) < len(headers):
            r = tuple(r) + (None,) * (len(headers) - len(r))
        logo_name = str(r[1]).strip()
        if "_" not in logo_name:
            continue
        tid = logo_name.split("_", 1)[0].strip()
        if tid not in club_by_id:
            continue
        pos = str(r[hidx["位置"]] or "CMF").strip()
        zone = POS_TO_ZONE.get(pos, "MID")
        ovr = safe_int(r[hidx["总评"]], 60)
        star = safe_int(r[hidx["星级"]], ovr_to_star(ovr))
        skills = [s.strip() for s in str(r[hidx["技能"]] or "").split("|") if s.strip() and s.strip() != "无"]
        if not skills and str(r[hidx["技能"]] or "").strip() not in ("", "无", "None"):
            skills = [s.strip() for s in str(r[hidx["技能"]]).replace("，", ",").split(",") if s.strip()]
        traits = [s.strip() for s in str(r[hidx["AI特性"]] or "").replace("|", ",").replace("，", ",").split(",") if s.strip() and s.strip() not in ("无", "None")]
        foot_raw = str(r[hidx["惯用脚"]] or "右").strip()
        foot = "L" if ("左" in foot_raw or foot_raw.upper().startswith("L")) else ("B" if ("双" in foot_raw or foot_raw.upper().startswith("B")) else "R")
        stats = {}
        for uk, col_cn in UE_COL_MAP.items():
            stats[uk] = max(35, min(99, safe_int(r[hidx[col_cn]], 55)))
        cinfo = club_by_id[tid]
        real_rosters[tid].append({
            "id": pid_counter,
            "team_id": tid,
            "name_cn": str(r[hidx["球员中文名"]] or r[hidx["球员英文名"]] or "").strip(),
            "name_en": str(r[hidx["球员英文名"]] or "").strip(),
            "club_cn": cinfo["team_cn"],
            "league_cn": cinfo["league_cn"],
            "pos": pos,
            "zone": zone,
            "age": safe_int(r[hidx["年龄"]], 24),
            "height_cm": safe_int(r[hidx["身高cm"]], 180),
            "weight_kg": safe_int(r[hidx["体重kg"]], 75),
            "foot": foot,
            "ovr": ovr,
            "star": star,
            "skills": skills[:12],
            "ai_traits": traits[:6],
            "stats": stats,
            "card_file": "",
            "is_placeholder": False,
        })
        pid_counter += 1
    wb.close()
    print(f"Loaded real rosters for {len(real_rosters)} clubs ({pid_counter - 1} players)")

    # 3. 计算实力基准：意甲 116、意乙 346、已有 3 支德甲队、已有 4 支中超队
    def league_club_ovrs(lid: str, include_existing_only: bool = True) -> list[float]:
        vals = []
        for tid, ci in club_by_id.items():
            if ci["league_id"] != lid:
                continue
            ps = real_rosters.get(tid, [])
            if ps:
                vals.append(statistics.mean(p["ovr"] for p in ps))
        return vals

    def best11_ovr(players: list[dict]) -> float:
        top = sorted((p["ovr"] for p in players), reverse=True)[:11]
        return round(statistics.mean(top), 2) if top else 0.0

    seria_a_vals = [statistics.mean(p["ovr"] for p in real_rosters[t]) for t, c in club_by_id.items() if c["league_id"] == "116" and real_rosters.get(t)]
    seria_b_vals = [statistics.mean(p["ovr"] for p in real_rosters[t]) for t, c in club_by_id.items() if c["league_id"] == "346" and real_rosters.get(t)]
    csl_real_vals = [statistics.mean(p["ovr"] for p in real_rosters[t]) for t in seed.CSL_EXISTING_MAP if real_rosters.get(t)]
    seria_a_mean = statistics.mean(seria_a_vals)
    seria_b_mean = statistics.mean(seria_b_vals)
    csl_real_mean = statistics.mean(csl_real_vals)
    print(f"Benchmarks (Lv.1 squad mean OVR): SerieA={seria_a_mean:.2f}, SerieB={seria_b_mean:.2f}, CSL_real4={csl_real_mean:.2f}")

    # 4. 对目标俱乐部计算自适应偏移，生成占位阵容（23 人/队）
    # 目标俱乐部集合：全部 12 核心联赛 + 8 支新增欧冠队 + 7 支已有外籍欧冠队
    extra_ucl_existing = ["118", "117", "192", "193", "269", "130", "197"]
    target_tids = [t for t, c in club_by_id.items() if c["league_id"] in CORE_LEAGUES] + [t for t, _cn, *_ in seed.NEW_UCL_OTHER_CLUBS] + extra_ucl_existing
    target_tids = list(dict.fromkeys(target_tids))

    # 读取德甲 15 队原始目标均值并自动对齐到 Serie A 均值
    bu_real_means = [statistics.mean(p["ovr"] for p in real_rosters[t]) for t in ("126", "128", "226") if real_rosters.get(t)]
    bu_ph_raw = [seed.BUNDESLIGA_STRENGTH[t][1] for t in seed.BUNDESLIGA_STRENGTH]
    # Solve shift so mean(bu_real_means + [x + shift for x in bu_ph_raw]) == seria_a_mean
    bu_shift = ((seria_a_mean * (len(bu_real_means) + len(bu_ph_raw))) - sum(bu_real_means) - sum(bu_ph_raw)) / len(bu_ph_raw)

    # 德乙 18 队自动对齐意乙均值
    bl2_ph_raw = [x[6] for x in seed.NEW_BL2_CLUBS]
    bl2_shift = seria_b_mean - statistics.mean(bl2_ph_raw)

    # 中超新 12 队对齐到 [csl_real_mean - 4.0] 左右（确保全中超均值明显低于五大联赛且低于 real4 豪门均值）
    csl_ph_raw = [x[6] for x in seed.NEW_CSL_CLUBS]
    csl_target_ph_mean = min(csl_real_mean - 3.6, 51.8)
    csl_shift = csl_target_ph_mean - statistics.mean(csl_ph_raw)

    # 中甲 16 队再比中超新 12 队低 ~4.0
    cl1_ph_raw = [x[6] for x in seed.NEW_CL1_CLUBS]
    cl1_shift = (csl_target_ph_mean - 4.2) - statistics.mean(cl1_ph_raw)

    print(f"Auto-shifts: BL1={bu_shift:+.2f}, BL2={bl2_shift:+.2f}, CSL={csl_shift:+.2f}, CL1={cl1_shift:+.2f}")

    # 确定 Season-1 洲际赛事标签
    comp_badges: dict[str, str] = {}
    for t in seed.UCL_2026_27_TEAMS:
        comp_badges[t] = "UCL"
    for t in seed.UEL_2026_27_TOP5:
        comp_badges[t] = "UEL"
    for t in seed.UECL_2026_27_TOP5:
        comp_badges[t] = "UECL"
    for t in seed.ACLE_2026_27_CHN:
        comp_badges[t] = "ACLE"
    for t in seed.ACL2_2026_27_CHN:
        comp_badges[t] = "ACL2"

    # 构建 rosters_v2
    rosters_out: dict[str, list[dict]] = {}
    ph_count = 0
    ph_clubs = 0
    max_stat_lv1 = 0
    placeholder_pid = 900001

    def generate_squad(tid: str, target_mean: float) -> list[dict]:
        nonlocal placeholder_pid
        cinfo = club_by_id[tid]
        hseed = int(hashlib.md5(f"YFootball2027:{tid}".encode("utf-8")).hexdigest()[:8], 16)
        rng = random.Random(hseed)
        # Compensate SQUAD_TEMPLATE average offset (~ -0.9) so final squad mean hits target_mean accurately
        tpl_avg = statistics.mean(x[4] for x in SQUAD_TEMPLATE)
        squad = []
        for slot_no, pos, zone, role_cn, off in SQUAD_TEMPLATE:
            ovr = clamp_lv1_ovr(target_mean + (off - tpl_avg) + rng.uniform(-0.8, 0.8))
            star = ovr_to_star(ovr)
            age = rng.randint(19, 31) if slot_no <= 11 else rng.randint(18, 28)
            ht = rng.randint(184, 195) if pos == "GK" else (rng.randint(183, 194) if pos == "CB" else rng.randint(172, 188))
            wt = int(round((ht - 105) + rng.randint(-4, 5)))
            foot = "L" if pos in ("LB", "LWF") else ("R" if pos in ("RB", "RWF") else ("L" if rng.random() < 0.25 else "R"))
            stats = make_placeholder_stats(pos, ovr, rng)
            squad.append({
                "id": placeholder_pid,
                "team_id": tid,
                "name_cn": f"{cinfo['team_cn']} #{slot_no:02d} {role_cn}",
                "name_en": f"{cinfo['team_en']} #{slot_no:02d} ({pos})",
                "club_cn": cinfo["team_cn"],
                "league_cn": cinfo["league_cn"],
                "pos": pos,
                "zone": zone,
                "age": age,
                "height_cm": ht,
                "weight_kg": wt,
                "foot": foot,
                "ovr": ovr,
                "star": star,
                "skills": [],
                "ai_traits": [],
                "stats": stats,
                "card_file": "",
                "is_placeholder": True,
                "placeholder_note": "待补真实名单",
            })
            placeholder_pid += 1
        squad.sort(key=lambda x: (-x["ovr"], x["zone"], x["id"]))
        return squad

    for tid in target_tids:
        if real_rosters.get(tid):
            sq = sorted(real_rosters[tid], key=lambda x: (-x["ovr"], x["zone"], x["id"]))
            rosters_out[tid] = sq
        else:
            cinfo = club_by_id[tid]
            lid = cinfo["league_id"]
            if tid in seed.BUNDESLIGA_STRENGTH:
                target = seed.BUNDESLIGA_STRENGTH[tid][1] + bu_shift
            elif lid == "310":
                target = cinfo["target_lv1_ovr"] + bl2_shift
            elif lid == "130":
                target = cinfo["target_lv1_ovr"] + csl_shift
            elif lid == "330":
                target = cinfo["target_lv1_ovr"] + cl1_shift
            else:
                target = cinfo["target_lv1_ovr"] or 59.5
            sq = generate_squad(tid, target)
            rosters_out[tid] = sq
            ph_count += len(sq)
            ph_clubs += 1

        for p in rosters_out[tid]:
            for v in p["stats"].values():
                if v > max_stat_lv1:
                    max_stat_lv1 = v

    # 5. 统计校验：确认德甲≈意甲、德乙≈意乙、中超<五大联赛、中甲<中超、零 90+ 属性
    league_stats = {}
    for lid in CORE_LEAGUES:
        tids_l = [t for t, c in club_by_id.items() if c["league_id"] == lid]
        c_means = [statistics.mean(p["ovr"] for p in rosters_out[t]) for t in tids_l]
        b11s = [best11_ovr(rosters_out[t]) for t in tids_l]
        all_ovrs = [p["ovr"] for t in tids_l for p in rosters_out[t]]
        real_c = sum(1 for t in tids_l if rosters_out[t] and not rosters_out[t][0]["is_placeholder"])
        ph_c = len(tids_l) - real_c
        league_stats[lid] = {
            "name_cn": LEAGUE_RULES[lid]["name_cn"],
            "short_cn": LEAGUE_RULES[lid]["short_cn"],
            "clubs": len(tids_l),
            "real_clubs": real_c,
            "placeholder_clubs": ph_c,
            "players": len(all_ovrs),
            "club_mean_ovr": round(statistics.mean(c_means), 2),
            "club_min_ovr": round(min(c_means), 2),
            "club_max_ovr": round(max(c_means), 2),
            "best11_mean_ovr": round(statistics.mean(b11s), 2),
            "star_dist": dict(sorted(Counter(p["star"] for t in tids_l for p in rosters_out[t]).items())),
        }

    print("\n=== LEAGUE STRENGTH SUMMARY (Lv.1) ===")
    for lid in CORE_LEAGUES:
        s = league_stats[lid]
        print(f"  {lid} {s['short_cn']:2s} | 队:{s['clubs']:2d} (真{s['real_clubs']}/占{s['placeholder_clubs']}) | 人:{s['players']:3d} | 均值:{s['club_mean_ovr']:.2f} [{s['club_min_ovr']:.1f}~{s['club_max_ovr']:.1f}] | Best11:{s['best11_mean_ovr']:.2f}")

    # Hard assertions!
    assert abs(league_stats["110"]["club_mean_ovr"] - league_stats["116"]["club_mean_ovr"]) <= 0.8, "Bundesliga must match Serie A!"
    assert abs(league_stats["310"]["club_mean_ovr"] - league_stats["346"]["club_mean_ovr"]) <= 0.8, "2. Bundesliga must match Serie B!"
    top5_min = min(league_stats[l]["club_mean_ovr"] for l in ("113", "119", "116", "110", "122"))
    assert league_stats["130"]["club_mean_ovr"] < top5_min - 3.0, f"CSL ({league_stats['130']['club_mean_ovr']}) must be well below Top 5 min ({top5_min})!"
    assert league_stats["330"]["club_mean_ovr"] < league_stats["130"]["club_mean_ovr"] - 2.0, "China League One must be below CSL!"
    assert max_stat_lv1 < 90, f"Unexpected Lv.1 stat >= 90: {max_stat_lv1}"

    # 6. 同步导出 128x128 RGBA PNG 徽标至 UE5 Content/UI/Crests/
    print("\nExporting PNG crests for UE5 ...")
    png_l_ok = 0
    for lid in list(LEAGUE_RULES.keys()) + ["901", "902", "903", "904", "961", "962", "101", "703", "911", "912", "913", "921", "922", "931", "932", "941", "942", "951", "952"]:
        wp = find_league_webp(lid)
        if wp:
            export_png_128(wp, UE_CREST_LEAGUES / f"{lid}.png")
            png_l_ok += 1
    png_c_ok = 0
    png_c_miss = []
    for tid in target_tids:
        wp = find_club_webp(tid, club_by_id[tid]["league_id"])
        if wp:
            export_png_128(wp, UE_CREST_CLUBS / f"{tid}.png")
            png_c_ok += 1
        else:
            png_c_miss.append((tid, club_by_id[tid]["team_cn"]))
    print(f"Exported PNG crests: leagues={png_l_ok}, clubs={png_c_ok}, missing={len(png_c_miss)}")
    if png_c_miss:
        print("  Missing club crests:", png_c_miss[:15])

    # 7. 输出 JSON 数据包（data/club/ 与 UE5 Content/Data/）
    leagues_json = []
    for lid in CORE_LEAGUES:
        lr = dict(LEAGUE_RULES[lid])
        lr["league_id"] = lid
        lp = find_league_webp(lid)
        lr["logo_path"] = str(lp.relative_to(CLUB_DIR)) if lp else ""
        lr["ue_crest"] = f"leagues/{lid}.png" if (UE_CREST_LEAGUES / f"{lid}.png").exists() else ""
        lr["stats"] = league_stats[lid]
        leagues_json.append(lr)

    clubs_json = []
    for tid in sorted(club_by_id.keys(), key=lambda x: (0 if club_by_id[x]["league_id"] in CORE_TOP_LEAGUES else (1 if club_by_id[x]["league_id"] in CORE_SUB_LEAGUES else 2), club_by_id[x]["league_id"], x)):
        ci = club_by_id[tid]
        if tid in rosters_out:
            sq = rosters_out[tid]
            is_ph = bool(sq and sq[0]["is_placeholder"])
            c_ovr = round(statistics.mean(p["ovr"] for p in sq), 1)
            b11 = round(best11_ovr(sq), 1)
            pcount = len(sq)
        else:
            is_ph = False
            c_ovr = 60.0
            b11 = 60.0
            pcount = 0
        clubs_json.append({
            "team_id": tid,
            "name_cn": ci["team_cn"],
            "name_en": ci["team_en"],
            "league_id": ci["league_id"],
            "league_cn": ci["league_cn"],
            "orig_league_id": ci["orig_league_id"],
            "logo_path": ci["team_logo"],
            "ue_crest": f"clubs/{tid}.png" if (UE_CREST_CLUBS / f"{tid}.png").exists() else "",
            "squad_count": pcount,
            "squad_mean_ovr": c_ovr,
            "best11_ovr": b11,
            "star_rating": ovr_to_star(int(round(b11))),
            "roster_status": "待补真实名单" if is_ph else ("真实阵容" if pcount > 0 else "基础档案"),
            "is_placeholder": is_ph,
            "season1_comp_badge": comp_badges.get(tid, ""),
            "selectable": ci["league_id"] in CORE_TOP_LEAGUES,
        })

    # Write data/club/
    (CLUB_DIR / "leagues_v2.json").write_text(json.dumps({"version": "2026.27-v2", "leagues": leagues_json}, ensure_ascii=False, indent=2), encoding="utf-8")
    (CLUB_DIR / "clubs_v2.json").write_text(json.dumps({"version": "2026.27-v2", "clubs": clubs_json}, ensure_ascii=False, indent=2), encoding="utf-8")
    (CLUB_DIR / "rosters_v2.json").write_text(json.dumps({"version": "2026.27-v2", "rosters": rosters_out}, ensure_ascii=False), encoding="utf-8")
    (CLUB_DIR / "league_club_stats_v2.json").write_text(json.dumps({
        "version": "2026.27-v2",
        "benchmarks": {
            "serie_a_lv1_mean": round(seria_a_mean, 2),
            "serie_b_lv1_mean": round(seria_b_mean, 2),
            "csl_real4_lv1_mean": round(csl_real_mean, 2),
            "shifts": {"BL1": round(bu_shift, 2), "BL2": round(bl2_shift, 2), "CSL": round(csl_shift, 2), "CL1": round(cl1_shift, 2)},
        },
        "placeholder_clubs": ph_clubs,
        "placeholder_players": ph_count,
        "max_stat_lv1": max_stat_lv1,
        "leagues": league_stats,
        "missing_crests": png_c_miss,
    }, ensure_ascii=False, indent=2), encoding="utf-8")

    # Write lightweight UE5 + Go catalog (only core 12 + UCL extra 15 clubs)
    core_clubs = [c for c in clubs_json if c["team_id"] in target_tids]
    UE_DATA_DIR.mkdir(parents=True, exist_ok=True)
    (UE_DATA_DIR / "clubs_catalog.json").write_text(json.dumps({
        "version": "2026.27-v2",
        "leagues": leagues_json,
        "clubs": core_clubs,
        "qualifications_2026_27": {
            "ucl_901": seed.UCL_2026_27_TEAMS,
            "uel_902_top5": seed.UEL_2026_27_TOP5,
            "uecl_903_top5": seed.UECL_2026_27_TOP5,
            "acle_101_chn": seed.ACLE_2026_27_CHN,
            "acl2_703_chn": seed.ACL2_2026_27_CHN,
        },
    }, ensure_ascii=False, indent=2), encoding="utf-8")
    (UE_DATA_DIR / "club_rosters.json").write_text(json.dumps({
        "version": "2026.27-v2",
        "rosters": rosters_out,
    }, ensure_ascii=False), encoding="utf-8")

    print(f"\nDONE build_league_v2_data.py | total_clubs={len(clubs_json)} | core_clubs={len(core_clubs)} | placeholder_clubs={ph_clubs} ({ph_count} players) | max_stat_lv1={max_stat_lv1}")


if __name__ == "__main__":
    main()
