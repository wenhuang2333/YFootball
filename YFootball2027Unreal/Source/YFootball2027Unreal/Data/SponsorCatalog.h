#pragma once
#include "CoreMinimal.h"
#include "Data/ClubEconomy.h"

namespace YFPartner
{
struct Brand
{
    const TCHAR *Name,*Mark,*Slot,*Product,*Story,*Right;
    int Art;
};
inline constexpr Brand Brands[]={
    {TEXT("星际云科技"),TEXT("ORBIT"),TEXT("胸前主赞"),TEXT("Orbit One  ·  运动传感器"),TEXT("通过可穿戴设备跟踪每一次变向与冲刺，给教练提供个性化训练建议。"),TEXT("球队在训练中佩戴传感器，并在球衣胸前展示星际云标识。"),0},
    {TEXT("极速能量饮"),TEXT("VOLT"),TEXT("衣袖赞助"),TEXT("Volt 02  ·  电解质运动饮料"),TEXT("用柑橘风味和电解质配方主打短时爆发，面向城市运动爱好者。"),TEXT("主场补水区供应联名饮料，球衣袖口展示闪电标识。"),1},
    {TEXT("欧陆航空"),TEXT("AERIS"),TEXT("主场冠名"),TEXT("Aeris Club  ·  球迷包机"),TEXT("将航班和主场门票连接起来，为异地球迷提供比赛日往返服务。"),TEXT("主场使用双冠名，欧陆航空在赛前发布球迷航班计划。"),2},
    {TEXT("绿茵保险"),TEXT("HAVEN"),TEXT("社区伙伴"),TEXT("Haven XI  ·  青少年运动保障"),TEXT("为社区联赛提供意外保障，球队每一次胜利都能为青训营吸引关注。"),TEXT("以一线队胜场作为社区推广指标，每月复核。"),3},
    {TEXT("凌锋体育"),TEXT("APEX"),TEXT("球鞋伙伴"),TEXT("Apex S9  ·  轻量竞速球鞋"),TEXT("将短跑鞋的支撑设计带到足球场，用得分手的表现展示新鞋。"),TEXT("赞助射手训练装备，以同一球员单场进球最高数考核。"),4},
    {TEXT("北港酒业"),TEXT("NORTH"),TEXT("贵宾包厢"),TEXT("North 12  ·  橡木桶典藏"),TEXT("在贵宾包厢经营赛后接待，预算较高，但频繁的商务安排会占用恢复时间。"),TEXT("球队参加赛后商务接待，北港获得贵宾区独家展示权。"),5},
    {TEXT("守界手套"),TEXT("GRIP"),TEXT("门将装备"),TEXT("G1 守门手套"),TEXT("掌面加厚，主打近距离扑救。"),TEXT("首发门将使用试验款手套，承担适应新掌面的代价。"),3},
    {TEXT("铁磐防护"),TEXT("BASTION"),TEXT("防护装备"),TEXT("铠盾护胫板"),TEXT("强化护具让后卫更敢于身体接触。"),TEXT("全队比赛使用硬壳系列，灵活性有所损失。"),3},
    {TEXT("海风织造"),TEXT("SILK"),TEXT("边路训练"),TEXT("侧风训练背心"),TEXT("边路阵地战专用的传中训练服。"),TEXT("训练资源向边路传中倾斜，减少中路传切训练。"),9},
    {TEXT("跃阶弹材"),TEXT("VAULT"),TEXT("弹性鞋垫"),TEXT("轻簧鞋垫"),TEXT("新型弹性材料偏重空中争顶。"),TEXT("全队试穿弹性鞋垫，需适应落地重心。"),4},
    {TEXT("远弧实验室"),TEXT("ARC"),TEXT("远射器材"),TEXT("弧线测速球"),TEXT("以球速和射程为主的训练器材商。"),TEXT("每周增加远射练习，减少近距离终结练习。"),10},
    {TEXT("迅轨跑鞋"),TEXT("RUSH"),TEXT("短跑装备"),TEXT("起跑钉纹鞋"),TEXT("为短距离冲刺设计的前掌支撑。"),TEXT("球员采用爆发型起跑方案，承担耐力损耗。"),4},
    {TEXT("青苔草业"),TEXT("MOSS"),TEXT("控球训练"),TEXT("密植训练草毯"),TEXT("低滚速草毯强调脚下细腻控制。"),TEXT("球队安排小场传控训练，长传练习相应缩短。"),11},
    {TEXT("明镜光学"),TEXT("PRISM"),TEXT("视野训练"),TEXT("全景训练镜"),TEXT("眼动反馈帮助球员提早发现传球线路。"),TEXT("使用全景分析镜练习组织，减少个人突破训练。"),12},
    {TEXT("猎隼分析"),TEXT("TALON"),TEXT("压迫分析"),TEXT("逼抢热区终端"),TEXT("用抢断热区帮助球队压缩对方空间。"),TEXT("球队训练主动上抢，承担当面盯人松动的风险。"),0},
    {TEXT("芽点教育"),TEXT("SPROUT"),TEXT("新秀培养"),TEXT("新人课堂"),TEXT("面向年轻球员的课后训练平台。"),TEXT("为 21 岁及以下球员增加专项训练。"),9},
    {TEXT("长青运动"),TEXT("EVER"),TEXT("老将计划"),TEXT("职业延续课程"),TEXT("为职业后期球员制作低冲击训练方案。"),TEXT("30 岁及以上球员参加技术复习和负荷管理。"),0},
    {TEXT("轻氧营养"),TEXT("OXY"),TEXT("补给方案"),TEXT("轻量训练餐"),TEXT("训练餐适合连续作战时维持精力。"),TEXT("训练日切换为低负荷菜单。"),1},
    {TEXT("星眠家居"),TEXT("LUNA"),TEXT("睡眠恢复"),TEXT("深眠舱"),TEXT("通过延长休息时间管理球员体力。"),TEXT("每天安排固定休息时段，压缩训练时间。"),13},
    {TEXT("叠浪健身"),TEXT("ECHO"),TEXT("加练计划"),TEXT("二练训练站"),TEXT("为同一日的第二次训练提供专项器材。"),TEXT("球员完成首练后才能启用加练课程。"),10},
    {TEXT("净界安防"),TEXT("LOCK"),TEXT("守门挑战"),TEXT("球门安全网"),TEXT("用获胜且零封的表现宣传安防服务。"),TEXT("只有零失球并获胜的比赛计入。"),3},
    {TEXT("行途客运"),TEXT("ROAM"),TEXT("客场出行"),TEXT("远征大巴"),TEXT("面向随队出征的球迷经营长途客运。"),TEXT("只考核客场不败场次，主场不计。"),14},
    {TEXT("经纬数据"),TEXT("GRID"),TEXT("控场挑战"),TEXT("传控数据板"),TEXT("关注球队有效控球和比赛结果。"),TEXT("控球率至少 55% 且不败才计入。"),0},
    {TEXT("双星影像"),TEXT("TWIN"),TEXT("胜差挑战"),TEXT("双机位转播"),TEXT("为大比分胜利制作赛后专题。"),TEXT("按常规及加时净胜球统计，点球大战不增加胜差。"),12},
    {TEXT("鸣雷音响"),TEXT("BOOM"),TEXT("射门挑战"),TEXT("看台音箱"),TEXT("用反复攻门带动看台互动。"),TEXT("单场至少 10 次射门且有进球才达标。"),15},
    {TEXT("城垒建材"),TEXT("WALL"),TEXT("防守挑战"),TEXT("球场围挡"),TEXT("以稳固的防守表现推广耐用材料。"),TEXT("只要不失球就达标，零比零也计入。"),11},
    {TEXT("流火传媒"),TEXT("FLARE"),TEXT("进球集锦"),TEXT("进球速剪台"),TEXT("进球越多，视频团队就有越多精彩素材。"),TEXT("累计当期所有正式赛进球，不含点球大战。"),0},
    {TEXT("新芽公益"),TEXT("SEED"),TEXT("青年射手"),TEXT("青训奖学金"),TEXT("为青训与年轻球员争取上场机会。"),TEXT("只统计比赛时 21 岁及以下的射手进球。"),9},
    {TEXT("后盾汽配"),TEXT("AXLE"),TEXT("后卫挑战"),TEXT("后桥稳定器"),TEXT("主打后排球员在定位球中的进攻价值。"),TEXT("按球员卡登记的后卫位置统计进球。"),10},
    {TEXT("合奏唱片"),TEXT("CHORD"),TEXT("多人破门"),TEXT("球迷合唱企划"),TEXT("每位进球者都为合唱企划新增一个声部。"),TEXT("按单场不同进球球员数的最高值考核。"),15},
    {TEXT("逆风快递"),TEXT("SWIFT"),TEXT("反击挑战"),TEXT("极速配送"),TEXT("少控球、高效率的球队最适合品牌宣传。"),TEXT("控球率低于 45% 并获胜才计入。"),14},
    {TEXT("金穗票务"),TEXT("TIX"),TEXT("票务分销"),TEXT("联营售票台"),TEXT("借助渠道扩大客源，同时收取服务分成。"),TEXT("全部票种参与渠道分销并扣除佣金。"),16},
    {TEXT("筑场工程"),TEXT("SPAN"),TEXT("场馆施工"),TEXT("预制座席模块"),TEXT("模块化工法降低看台扩建报价。"),TEXT("以部分比赛奖金交换工程折扣。"),11},
    {TEXT("启航书院"),TEXT("ATLAS"),TEXT("基地课程"),TEXT("青训教室"),TEXT("俱乐部以一线队教学时段换取基地建设支持。"),TEXT("对全部青训基地升级提供折扣。"),9},
    {TEXT("环城通勤"),TEXT("LOOP"),TEXT("公共交通"),TEXT("球迷联运票"),TEXT("平价单场票可以换来额外的地铁接驳。"),TEXT("以单场票 24 欧元为界联动全部票种需求。"),14},
    {TEXT("途眼球探"),TEXT("TRACE"),TEXT("球探网络"),TEXT("远程考察仪"),TEXT("缩短球探奔波时间，球队为此让出部分奖金。"),TEXT("缩短新派遣球探的行程，已出发的球探不受影响。"),12}
};
static_assert(UE_ARRAY_COUNT(Brands)==ClubEconomy::CompanyCount);
inline FString Id(int I,int Term) {return FString::Printf(TEXT("partner_%d_%d"),I,ClubEconomy::Grade(Term));}

// The contract and the spirit list use exactly the same description.
inline FString Effect(int I,int Term)
{
    using namespace ClubEconomy;
    const int N=Grade(Term), T=Target(I,N);
    switch (I)
    {
        case Orbit:return FString::Printf(TEXT("训练经验 +%d%%，训练精力消耗 +%d%%"),N*5,N*5+5);
        case Volt:return FString::Printf(TEXT("比赛冲刺速度 +%d，视野 −%d"),N,N);
        case Aeris:return FString::Printf(TEXT("主场冠名「欧陆航空」，购票需求 +%d%%"),N*4);
        case Haven:return FString::Printf(TEXT("每期至少赢得 %d 场比赛"),T);
        case Apex:return FString::Printf(TEXT("每期至少一名球员单场进 %d 球"),T);
        case North:return FString::Printf(TEXT("比赛突破盘带、平衡、预判拦截各 −%d"),N==3?2:1);
        case Glove:return FString::Printf(TEXT("门将反应 +%d，接球 −%d"),2*N,N);
        case Shield:return FString::Printf(TEXT("对抗 +%d，抢断 +%d，敏捷 −%d"),2*N,N,2*N);
        case Flank:return FString::Printf(TEXT("传中 +%d，地面短传 −%d"),3*N,N);
        case Spring:return FString::Printf(TEXT("弹跳 +%d，头球 +%d，平衡 −%d"),2*N,N,2*N);
        case Range:return FString::Printf(TEXT("远射 +%d，射门力量 +%d，终结 −%d"),3*N,N,2*N);
        case Stride:return FString::Printf(TEXT("起步爆发 +%d，体能 −%d"),3*N,2*N);
        case Touch:return FString::Printf(TEXT("控球 +%d，停球 +%d，长传 −%d"),2*N,N,2*N);
        case Optic:return FString::Printf(TEXT("视野 +%d，直塞 +%d，盘带 −%d"),2*N,N,2*N);
        case Press:return FString::Printf(TEXT("预判拦截 +%d，防守参与 +%d，盯人 −%d"),2*N,N,2*N);
        case Junior:return FString::Printf(TEXT("21 岁及以下训练经验 +%d%%，训练消耗 +%d%%"),12*N,6*N);
        case Veteran:return FString::Printf(TEXT("30 岁及以上训练消耗 −%d%%，经验 −%d%%"),15*N,5*N);
        case Light:return FString::Printf(TEXT("训练消耗 −%d%%，训练经验 −%d%%"),10*N,5*N);
        case Rest:return FString::Printf(TEXT("每日恢复 +%d，训练经验 −%d%%"),N,4*N);
        case Double:return FString::Printf(TEXT("当日第二练经验 +%d%%，消耗 +%d%%"),20*N,15*N);
        case Shutout:return FString::Printf(TEXT("每期零封获胜 %d 场"),T);
        case Road:return FString::Printf(TEXT("每期客场不败 %d 场"),T);
        case Control:return FString::Printf(TEXT("每期控球率至少 55%% 且不败 %d 场"),T);
        case Margin:return FString::Printf(TEXT("每期净胜至少两球 %d 场"),T);
        case Volume:return FString::Printf(TEXT("每期至少 10 次射门并破门 %d 场"),T);
        case Wall:return FString::Printf(TEXT("每期零封 %d 场，平局也计入"),T);
        case Goals:return FString::Printf(TEXT("每期累计进 %d 球"),T);
        case Prospect:return FString::Printf(TEXT("每期 21 岁及以下球员合计进 %d 球"),T);
        case Defender:return FString::Printf(TEXT("每期后卫合计进 %d 球"),T);
        case Ensemble:return FString::Printf(TEXT("每期至少一次单场 %d 人破门"),T);
        case Counterplay:return FString::Printf(TEXT("每期控球率低于 45%% 取胜 %d 场"),T);
        case GateShare:return FString::Printf(TEXT("购票需求 +%d%%，票务净收入 −%d%%"),8*N,5*N);
        case Build:return FString::Printf(TEXT("球场扩建成本 −%d%%，比赛奖金 −%d%%"),10*N,5*N);
        case Academy:return FString::Printf(TEXT("青训升级成本 −%d%%，训练经验 −%d%%"),12*N,4*N);
        case Transit:return FString::Printf(TEXT("单场票 ≤ €24 时需求 +%d%%，否则 −%d%%"),10*N,5*N);
        case Scout:return FString::Printf(TEXT("新派遣球探行程 −%d 天，比赛奖金 −%d%%"),2*N,4*N);
        default:return {};
    }
}
}
