#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
YFootball2027 2026/27 联赛、俱乐部与杯赛资格种子数据（单一事实源）
涵盖：
  - 110 德甲（现有 18 队真名 + 18 枚队徽；其中 3 队有真实球员，15 队需生成占位阵容）
  - 310 德乙（新增 18 队，2026-27 真实名单，占位阵容，实力对标意乙 346）
  - 130 中超（新增 12 队 + 复用 101/703 中 4 队已有真实球员 = 16 队）
  - 330 中甲（新增 16 队，2026 真实名单，占位阵容，实力低于中超）
  - 901 欧冠 / 902 欧联 / 903 欧协联（2026-27 uefa.com 官方参赛名单）
  - 101 亚冠精英 / 703 亚冠二级（2026-27 扩军 32 队东西亚各 16 队赛制与中超名额）
  - 961 中国足协杯（32 队：中超 16 + 中甲 16）/ 962 中国足协超级杯（2 队）
"""

# ---------------------------------------------------------------------------
# 1. 新增联赛定义（同步写入 league.csv 与 leagues_v2.json）
# ---------------------------------------------------------------------------
NEW_LEAGUES = [
    {
        "league_id": "130",
        "league_en": "Chinese Super League",
        "league_cn": "中国足球超级联赛",
        "league_ja": "中国スーパーリーグ",
        "continent": "亚洲及大洋洲",
        "country": "中国",
        "country_code": "CHN",
        "tier": 1,
        "wiki": "Chinese Super League",
        "colors": ("#C8102E", "#F5B800"),
        "short": "CSL",
    },
    {
        "league_id": "310",
        "league_en": "2. Bundesliga",
        "league_cn": "德国足球乙级联赛",
        "league_ja": "2. ブンデスリーガ",
        "continent": "欧洲",
        "country": "德国",
        "country_code": "GER",
        "tier": 2,
        "wiki": "2. Bundesliga",
        "colors": ("#D20515", "#1C1C1C"),
        "short": "BL2",
    },
    {
        "league_id": "330",
        "league_en": "China League One",
        "league_cn": "中国足球甲级联赛",
        "league_ja": "中国甲級リーグ",
        "continent": "亚洲及大洋洲",
        "country": "中国",
        "country_code": "CHN",
        "tier": 2,
        "wiki": "China League One",
        "colors": ("#005BAC", "#E60012"),
        "short": "CL1",
    },
]

# 赛事徽标（欧洲/亚洲洲际 + 六国国内杯赛与超级杯，共 17 项；另 101/703 为既有亚冠目录）
COMP_LOGOS = [
    ("901", "欧洲冠军联赛", "UEFA Champions League", "UEFA Champions League", ("#0B1F52", "#FFFFFF"), "UCL"),
    ("902", "欧足联欧洲联赛", "UEFA Europa League", "UEFA Europa League", ("#F36F21", "#1B1B1B"), "UEL"),
    ("903", "欧足联协会联赛", "UEFA Conference League", "UEFA Conference League", ("#00BE14", "#111111"), "UECL"),
    ("904", "欧洲超级杯", "UEFA Super Cup", "UEFA Super Cup", ("#182952", "#26C6DA"), "USC"),
    ("911", "英格兰足总杯", "FA Cup", "FA Cup", ("#C8102E", "#FFFFFF"), "FAC"),
    ("912", "英格兰联赛杯", "EFL Cup", "EFL Cup", ("#007A53", "#FFFFFF"), "EFL"),
    ("913", "英格兰社区盾", "FA Community Shield", "FA Community Shield", ("#D71920", "#FFFFFF"), "CS"),
    ("921", "西班牙国王杯", "Copa del Rey", "Copa del Rey", ("#1D2951", "#F5B800"), "CDR"),
    ("922", "西班牙超级杯", "Supercopa de España", "Supercopa de España", ("#C60B1E", "#FFC400"), "SCE"),
    ("931", "德国杯", "DFB-Pokal", "DFB-Pokal", ("#111111", "#D4AF37"), "DFB"),
    ("932", "德国超级杯", "Franz Beckenbauer Supercup", "Franz Beckenbauer Supercup", ("#1C1C1C", "#C5A059"), "DFL"),
    ("941", "法国杯", "Coupe de France", "Coupe de France", ("#002654", "#ED2939"), "CDF"),
    ("942", "法国超级杯", "Trophée des Champions", "Trophée des Champions", ("#1E2235", "#D4AF37"), "TDC"),
    ("951", "意大利杯", "Coppa Italia", "Coppa Italia", ("#008C45", "#CD212A"), "CI"),
    ("952", "意大利超级杯", "Supercoppa Italiana", "Supercoppa Italiana", ("#0066CC", "#FFFFFF"), "SCI"),
    ("961", "中国足协杯", "Chinese FA Cup", "Chinese FA Cup", ("#B71C1C", "#FFD54F"), "CFAC"),
    ("962", "中国足协超级杯", "Chinese FA Super Cup", "Chinese FA Super Cup", ("#8E0000", "#FFE082"), "CFSC"),
]

# ---------------------------------------------------------------------------
# 2. 德甲 110 已有 18 队实力参考（均值目标对标意甲 116）
#    （多特 126 / 勒沃库森 128 / 法兰克福 226 已有真实球员，保留真实球员不动）
#    strength_tier: 1=ELITE, 2=BIG, 3=UPPER_MID, 4=MID, 5=LOWER, 6=PROMOTED
#    target_lv1_ovr: 对应全队 Lv.1 核心平均 OVR（对标意甲 5★ 74-77、4★ 69-73、3★ 63-68、2★ 57-62）
# ---------------------------------------------------------------------------
BUNDESLIGA_STRENGTH = {
    "127":  (1, 71.5, "拜仁慕尼黑"),      # Bayern Munich (real players missing -> placeholder)
    "9109": (2, 68.5, "RB莱比锡"),        # RB Leipzig
    "9113": (2, 67.5, "斯图加特"),        # VfB Stuttgart
    "9107": (3, 65.5, "霍芬海姆"),        # TSG Hoffenheim
    "9105": (3, 65.5, "弗赖堡"),          # SC Freiburg
    "9111": (3, 64.5, "门兴格拉德巴赫"),  # Borussia Mönchengladbach
    "9102": (4, 64.0, "柏林联合"),        # Union Berlin
    "9110": (4, 64.0, "美因茨"),          # Mainz 05
    "9103": (4, 63.5, "云达不莱梅"),      # Werder Bremen
    "9101": (4, 63.0, "奥格斯堡"),        # FC Augsburg
    "9108": (4, 63.0, "科隆"),            # 1. FC Köln
    "9106": (5, 62.5, "汉堡"),            # Hamburger SV
    "184":  (5, 61.5, "沙尔克04"),        # Schalke 04 (Promoted)
    "9104": (6, 60.5, "埃尔弗斯贝格"),    # SV Elversberg (Promoted)
    "9112": (6, 60.5, "帕德博恩"),        # SC Paderborn (Promoted)
}

# ---------------------------------------------------------------------------
# 3. 复用 club.csv 中已存在的 4 支中超俱乐部（保留原 team_id 与真实球员！）
#    它们在中超 `130` 赛程里参赛，同时在亚冠精英 `101` / 亚冠二级 `703` 中引用
# ---------------------------------------------------------------------------
CSL_EXISTING_MAP = {
    "20478": ("101", "上海海港", "Shanghai Port FC"),
    "21557": ("101", "上海申花", "Shanghai Shenhua FC"),
    "22049": ("101", "成都蓉城", "Chengdu Rongcheng FC"),
    "16679": ("703", "北京国安", "Beijing Guoan FC"),
}

# ---------------------------------------------------------------------------
# 4. 新增俱乐部：中超其余 12 队 (9301..9312)
#    字段: (team_id, team_cn, team_en, wiki_title, (primary_hex, secondary_hex), monogram, target_lv1_ovr)
#    中超整体水平低于五大联赛（真实 4 队参考约 51-58 Lv.1 均值，新 12 队 49-56 Lv.1，远低于意甲/德甲 60-72）
# ---------------------------------------------------------------------------
NEW_CSL_CLUBS = [
    ("9301", "山东泰山", "Shandong Taishan FC", "Shandong Taishan F.C.", ("#F26522", "#1A1A1A"), "SDT", 54.5),
    ("9302", "天津津门虎", "Tianjin Jinmen Tiger FC", "Tianjin Jinmen Tiger F.C.", ("#00338D", "#FFFFFF"), "TJT", 52.0),
    ("9303", "浙江队", "Zhejiang FC", "Zhejiang Professional F.C.", ("#007A33", "#FFFFFF"), "ZJF", 52.8),
    ("9304", "云南玉昆", "Yunnan Yukun FC", "Yunnan Yukun F.C.", ("#FF5A00", "#111111"), "YYK", 51.5),
    ("9305", "青岛西海岸", "Qingdao West Coast FC", "Qingdao West Coast F.C.", ("#0052A5", "#FFFFFF"), "QWC", 50.8),
    ("9306", "河南队", "Henan FC", "Henan F.C.", ("#C8102E", "#1A1A1A"), "HNF", 51.2),
    ("9307", "大连英博", "Dalian Yingbo FC", "Dalian Yingbo F.C.", ("#0066B3", "#FFFFFF"), "DYB", 53.0),
    ("9308", "深圳新鹏城", "Shenzhen Peng City FC", "Shenzhen Peng City F.C.", ("#56B4E9", "#0B2545"), "SPC", 50.5),
    ("9309", "武汉三镇", "Wuhan Three Towns FC", "Wuhan Three Towns F.C.", ("#003E8A", "#FFFFFF"), "WTT", 50.0),
    ("9310", "青岛海牛", "Qingdao Hainiu FC", "Qingdao Hainiu F.C.", ("#F57C00", "#1A1A1A"), "QHN", 49.5),
    ("9311", "辽宁铁人", "Liaoning Tieren FC", "Liaoning Tieren F.C.", ("#B71C1C", "#212121"), "LNT", 49.8),
    ("9312", "重庆铜梁龙", "Chongqing Tonglianglong FC", "Chongqing Tonglianglong F.C.", ("#D50000", "#111111"), "CQT", 49.8),
]

# ---------------------------------------------------------------------------
# 5. 新增俱乐部：2026-27 德乙 18 队 (9201..9218) — 实力对标意乙 346（约 55-61 Lv.1）
# ---------------------------------------------------------------------------
NEW_BL2_CLUBS = [
    ("9201", "沃尔夫斯堡", "VfL Wolfsburg", "VfL Wolfsburg", ("#65B32E", "#FFFFFF"), "WOB", 60.5),
    ("9202", "海登海姆", "1. FC Heidenheim", "1. FC Heidenheim", ("#E2001A", "#003882"), "FCH", 59.5),
    ("9203", "圣保利", "FC St. Pauli", "FC St. Pauli", ("#624839", "#FFFFFF"), "STP", 59.0),
    ("9204", "波鸿", "VfL Bochum", "VfL Bochum", ("#005CA9", "#FFFFFF"), "BOC", 58.8),
    ("9205", "柏林赫塔", "Hertha BSC", "Hertha BSC", ("#005CA9", "#FFFFFF"), "BSC", 59.0),
    ("9206", "汉诺威96", "Hannover 96", "Hannover 96", ("#188A38", "#111111"), "H96", 58.2),
    ("9207", "纽伦堡", "1. FC Nürnberg", "1. FC Nürnberg", ("#8A102B", "#FFFFFF"), "FCN", 57.8),
    ("9208", "凯泽斯劳滕", "1. FC Kaiserslautern", "1. FC Kaiserslautern", ("#C41E3A", "#FFFFFF"), "FCK", 57.5),
    ("9209", "马格德堡", "1. FC Magdeburg", "1. FC Magdeburg", ("#005BA4", "#FFFFFF"), "FCM", 57.2),
    ("9210", "卡尔斯鲁厄", "Karlsruher SC", "Karlsruher SC", ("#0052A5", "#FFFFFF"), "KSC", 57.2),
    ("9211", "荷尔斯泰因基尔", "Holstein Kiel", "Holstein Kiel", ("#0055A4", "#E2001A"), "KSV", 58.0),
    ("9212", "达姆施塔特", "SV Darmstadt 98", "SV Darmstadt 98", ("#004A99", "#FFFFFF"), "SVD", 57.5),
    ("9213", "菲尔特", "SpVgg Greuther Fürth", "SpVgg Greuther Fürth", ("#00843D", "#FFFFFF"), "SGF", 56.8),
    ("9214", "布伦瑞克", "Eintracht Braunschweig", "Eintracht Braunschweig", ("#FFCC00", "#003E8A"), "EBS", 56.2),
    ("9215", "比勒费尔德", "Arminia Bielefeld", "Arminia Bielefeld", ("#004E9A", "#111111"), "DSC", 56.5),
    ("9216", "德累斯顿迪纳摩", "Dynamo Dresden", "Dynamo Dresden", ("#FFD200", "#111111"), "SGD", 56.4),
    ("9217", "科特布斯", "FC Energie Cottbus", "FC Energie Cottbus", ("#D20515", "#FFFFFF"), "FCE", 55.6),
    ("9218", "奥斯纳布吕克", "VfL Osnabrück", "VfL Osnabrück", ("#663399", "#FFFFFF"), "OSN", 55.6),
]

# ---------------------------------------------------------------------------
# 6. 新增俱乐部：2026 中甲 16 队 (9401..9416) — 实力低于中超（约 45-49 Lv.1）
# ---------------------------------------------------------------------------
NEW_CL1_CLUBS = [
    ("9401", "长春亚泰", "Changchun Yatai FC", "Changchun Yatai F.C.", ("#D50000", "#FFD600"), "CCY", 48.8),
    ("9402", "梅州客家", "Meizhou Hakka FC", "Meizhou Hakka F.C.", ("#C62828", "#FFFFFF"), "MZH", 48.5),
    ("9403", "广东广州豹", "Guangdong GZ-Power FC", "Guangdong GZ-Power F.C.", ("#E65100", "#111111"), "GZP", 48.6),
    ("9404", "南通支云", "Nantong Zhiyun FC", "Nantong Zhiyun F.C.", ("#0D47A1", "#FFFFFF"), "NTZ", 48.2),
    ("9405", "延边龙鼎", "Yanbian Longding FC", "Yanbian Longding F.C.", ("#B71C1C", "#111111"), "YBL", 47.0),
    ("9406", "石家庄功夫", "Shijiazhuang Gongfu FC", "Shijiazhuang Gongfu F.C.", ("#1565C0", "#FFFFFF"), "SJG", 47.2),
    ("9407", "定南赣联", "Jiangxi Dingnan United FC", "Jiangxi Dingnan United F.C.", ("#00695C", "#FFFFFF"), "JDU", 46.8),
    ("9408", "大连鲲城", "Dalian K'un City FC", "Dalian K'un City F.C.", ("#0277BD", "#FFFFFF"), "DKC", 46.8),
    ("9409", "陕西联合", "Shaanxi Union FC", "Shaanxi Union F.C.", ("#C62828", "#FFEB3B"), "SXU", 47.6),
    ("9410", "南京城市", "Nanjing City FC", "Nanjing City F.C.", ("#1B5E20", "#FFFFFF"), "NJC", 47.0),
    ("9411", "苏州东吴", "Suzhou Dongwu FC", "Suzhou Dongwu F.C.", ("#283593", "#FFD600"), "SZD", 46.8),
    ("9412", "宁波职业", "Ningbo Professional FC", "Shanghai Jiading Huilong F.C.", ("#004D40", "#FFFFFF"), "NBP", 46.4),
    ("9413", "佛山南狮", "Foshan Nanshi FC", "Foshan Nanshi F.C.", ("#D84315", "#FFD54F"), "FNS", 46.2),
    ("9414", "深圳青年人", "Shenzhen Juniors FC", "Shenzhen Juniors F.C.", ("#0288D1", "#FFFFFF"), "SZJ", 46.6),
    ("9415", "广西恒宸", "Guangxi Hengchen FC", "Guangxi Hengchen F.C.", ("#AD1457", "#FFFFFF"), "GXH", 45.8),
    ("9416", "无锡吴钩", "Wuxi Wugo FC", "Wuxi Wugo F.C.", ("#1565C0", "#E53935"), "WXW", 45.8),
]

# ---------------------------------------------------------------------------
# 7. 新增 8 支 2026-27 欧冠非五大联赛直通/资格赛俱乐部 (9501..9508，归入 65542 欧洲合集)
#    使 901 欧冠 36 队与 uefa.com 2026-27 官方名单 100% 吻合
# ---------------------------------------------------------------------------
NEW_UCL_OTHER_CLUBS = [
    ("9501", "布拉格斯拉维亚", "SK Slavia Prague", "SK Slavia Prague", ("#E30613", "#FFFFFF"), "SLA", 61.5),
    ("9502", "顿涅茨克矿工", "FC Shakhtar Donetsk", "FC Shakhtar Donetsk", ("#F57C00", "#111111"), "SHK", 62.5),
    ("9503", "林茨", "LASK", "LASK", ("#111111", "#FFFFFF"), "LSK", 59.5),
    ("9504", "维京", "Viking FK", "Viking FK", ("#003366", "#FFFFFF"), "VIK", 58.0),
    ("9505", "博德闪耀", "FK Bodø/Glimt", "FK Bodø/Glimt", ("#FFD200", "#111111"), "BOD", 60.5),
    ("9506", "雅典AEK", "AEK Athens FC", "AEK Athens F.C.", ("#F9C400", "#111111"), "AEK", 60.5),
    ("9507", "萨巴赫", "Sabah FK", "Sabah FC (Azerbaijan)", ("#1B2A4A", "#E91E63"), "SBH", 57.5),
    ("9508", "布拉迪斯拉发", "ŠK Slovan Bratislava", "ŠK Slovan Bratislava", ("#0099DC", "#FFFFFF"), "SLO", 58.5),
]

# ---------------------------------------------------------------------------
# 8. 2026-27 欧冠（901）/ 欧联（902）/ 欧协联（903）真实五大联赛参赛 team_id
# ---------------------------------------------------------------------------
UCL_2026_27_TEAMS = [
    # England (5)
    "101", "103", "173", "100", "107",       # Arsenal, Liverpool, Man City, Man Utd, Aston Villa (UEL holder)
    # Spain (5)
    "108", "109", "267", "172", "194",       # Barcelona, Real Madrid, Villarreal, Atletico, Real Betis
    # Italy (4)
    "4219", "119", "327", "125",             # Como, Inter, Napoli, Roma
    # Germany (4)
    "127", "126", "9109", "9113",            # Bayern, Dortmund, RB Leipzig, Stuttgart
    # France (3)
    "114", "182", "213",                     # PSG (UCL holder), Lens, Lille
    # Other UEFA existing in club.csv (7)
    "118", "117", "192", "193", "269", "130", "197",  # PSV, Feyenoord, Porto, Sporting, Brugge, Galatasaray, Fenerbahce
    # Other UEFA added (8)
    "9501", "9502", "9503", "9504", "9505", "9506", "9507", "9508",
]

UEL_2026_27_TOP5 = [
    # England (3): Bournemouth, Crystal Palace (UECL holder), Sunderland
    "4071", "382", "396",
    # Spain (2): Real Sociedad, Celta Vigo
    "196", "195",
    # Italy (2): AC Milan, Juventus
    "121", "120",
    # Germany (2): TSG Hoffenheim, Bayer Leverkusen (Frankfurt host venue note)
    "9107", "128",
    # France (3): Lyon, Marseille, Rennes
    "181", "113", "218",
]

UECL_2026_27_TOP5 = [
    # England (1): Brighton
    "377",
    # Spain (1): Getafe
    "362",
    # Italy (1): Atalanta
    "234",
    # Germany (1): SC Freiburg
    "9105",
    # France (1): AS Monaco
    "112",
]

# 2026-27 亚冠精英（101, 扩军至 32 队：东西亚各 16 队）中的中国参赛队：
# 上海海港 (20478, 中超冠军直通)、北京国安 (16679, 足协杯冠军直通)
ACLE_2026_27_CHN = ["20478", "16679"]
# 2026-27 亚冠二级（703, 32 队）中的中国参赛队：
# 上海申花 (21557)
ACL2_2026_27_CHN = ["21557"]
