#pragma once
#include "Data/FootballVenues.h"

namespace YFWorldMap
{
struct Site
{
    const TCHAR* Key;
    const TCHAR* City;
    FVector2D Location; // longitude, latitude
    FVector2D LabelOffset;
    const TCHAR* Description;
    const TCHAR* Spirit;
};
inline const Site Sites[]={
    {TEXT("old_trafford"),TEXT("曼彻斯特"),{-2.29,53.46},{-72,-20},TEXT("从运河一侧飞抵红色看台，穿过东广场，再到卡灵顿的训练场边。"),TEXT("")},
    {TEXT("bernabeu"),TEXT("马德里"),{-3.69,40.45},{-100,33},TEXT("沿城市大道靠近银色外墙，从草坪仰望屋顶，最后探访巴尔德贝巴斯。"),TEXT("")},
    {TEXT("camp_nou"),TEXT("巴塞罗那"),{2.12,41.38},{-48,98},TEXT("环绕层叠的看台，从边线看向球门，再去拉玛西亚寻找青训的起点。"),TEXT("")},
    {TEXT("munich"),TEXT("慕尼黑"),{11.62,48.22},{89,39},TEXT("越过宽阔的步行广场，近看球场外壳，再走访拜仁青训园区与塞贝纳大街。"),TEXT("")},
    {TEXT("san_siro"),TEXT("米兰"),{9.12,45.48},{45,98},TEXT("绕过角塔与屋顶桁架，走进两支球队共用的看台，再访因特雷洛与阿皮亚诺。"),TEXT("")},
    {TEXT("wembley"),TEXT("伦敦"),{-.28,51.56},{64,-29},TEXT("沿奥林匹克大道向拱门推进，从场内回看屋顶，再飞往圣乔治公园。"),TEXT("")},
    {TEXT("maracana"),TEXT("里约热内卢"),{-43.23,-22.91},{0,0},TEXT("俯瞰城市里的椭圆球场，沿外环和草坪低飞，最后抵达弗拉门戈训练基地。"),TEXT("")}
};
inline const Site& Get(const FString& Key)
{
    for(const auto& S:Sites) if(Key==S.Key) return S;
    return Sites[0];
}
}
