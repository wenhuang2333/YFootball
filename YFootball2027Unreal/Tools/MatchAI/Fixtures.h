#pragma once
#include <fstream>
#include <map>
#include <cassert>
#include "SimCore/SimMatchCore.h"
using namespace YSim;
struct Lineup {
    std::vector<FSimPlayerProfile> players;
    std::vector<std::pair<float,float>> board;
};
using Squads=std::map<std::pair<int,int>,Lineup>;
inline Squads load(const char* file){
    Squads squads;
    std::ifstream data(file);
    int board,club;
    while(data>>board>>club){
        FSimPlayerProfile p;
        float x,y,first,range,sliding,mark;
        data>>x>>y>>p.Pos>>p.RoleCode>>p.Id>>p.OVR>>p.HeightM>>p.WeightKg>>p.LeftFoot
            >>p.Speed>>p.Burst>>p.StaminaStat>>p.Strength>>p.Agility>>p.Balance>>p.Jumping>>p.FootPower>>first
            >>p.BallControl>>p.Dribbling>>p.ShortPass>>p.LongPass>>p.ThroughPass>>p.Crossing>>p.Finishing
            >>p.ShotPower>>range>>p.Heading>>p.Tackling>>sliding>>p.Interception>>mark>>p.DefAwareness
            >>p.DefEngagement>>p.Vision>>p.Positioning>>p.GKAwareness>>p.GKCatching>>p.GKReflexes>>p.GKReach>>p.GKSaving
            >>p.bHasDoubleTouch>>p.bHasMarseilleTurn>>p.bHasRainbowFlick>>p.bHasLongShot>>p.bHasCurveShot
            >>p.bHasOutsideCurve>>p.bHasPinpointCross>>p.bHasPinpointLong>>p.bHasPenaltySpec>>p.bHasGKPenalty>>p.bHasHeadingSkill;
        bool quick,beats,longBall,shoot,pace,tricks,inside,early;
        data>>quick>>beats>>longBall>>shoot>>pace>>tricks>>inside>>early>>p.Name;
        assert(data);
#ifndef YF_BASELINE
        p.FirstTouch=first; p.LongShot=range; p.Sliding=sliding; p.Marking=mark;
        p.Traits={quick,beats,longBall,shoot,pace,tricks,inside,early};
#endif
        auto& team=squads[{board,club}];
        team.board.emplace_back(x,y);
        team.players.push_back(p);
    }
    assert(squads.size()==54);
    for(const auto& [key,s]:squads) assert(s.players.size()==11);
    return squads;
}
inline void start(FSimMatchWorld& world, FSimMatchConfig cfg,const Lineup& a, const Lineup& b){
    cfg.bHumanControlsHome=false;
    world.Initialize(cfg,a.players,b.players,a.board,b.board);
    world.bAutoResumeHalfTime=true;
}
