#include "SimCore/TrainingDrillCore.h"
#include <cassert>
#include <cstdio>
#include <set>
using namespace YDrill;
int main(){
    int orders=0;
    for(int size=1;size<=18;++size) for(int eligible=1;eligible<=std::min(11,size);++eligible)
    for(int start=0;start<size;++start) for(int keeper=0;keeper<size;++keeper){
        std::set<int> seen;
        for(int i=0;i<eligible;++i){
            int j=Shootout27::OrderedSlot(start,keeper,size,eligible,i);
            assert(j>=0 && j<size && seen.insert(j).second);
            assert(j==Shootout27::OrderedSlot(start,keeper,size,eligible,i+eligible));
        }
        assert(seen.count(start) && (eligible==1 || seen.count(keeper)));
        ++orders;
    }
    printf("PASS %d orders including custom starter, goalkeeper, reduced numbers and restart\n",orders);
    YSim::FSimPlayerProfile shooter{},keeper{};
    FRng rng(712);
    int counts[8]={},cases=0;
    for(bool attack:{true,false}) for(bool left:{true,false}) for(float hold:{0.f,4.99f,5.f,7.f})
    for(int x=-6;x<=6;++x) for(int y=-5;y<=1;++y){
        auto swipe=EvaluatePenaltySwipe(0,0,x*50,y*50,hold,200,attack);
        assert(swipe.bTimedOut==(hold>=5) && swipe.HoldSec<=5 && swipe.TargetY*x>=0);
        assert(swipe.Power>=.12f && swipe.Power<=1.25f);
        shooter.LeftFoot=left;
        for(int i=0;i<8;++i){
            auto shot=ResolvePenaltyKick(shooter,keeper,swipe,swipe.TargetY*.8f,swipe.TargetZ,.9f,rng);
            ++counts[int(shot.Outcome)];
            assert(!shot.Trajectory.empty() && shot.Trajectory.size()>int(shot.FlightSec*60));
            for(auto point:shot.Trajectory) assert(std::isfinite(point.X+point.Y+point.Z));
            ++cases;
        }
    }
    printf("PASS %d combinations incl. timeout, attack, defence, direction, both feet\n",cases);
    for(int i=0;i<8;i++){printf("%s %d\n",PenaltyOutcomeCN(EPenaltyOutcome(i)),counts[i]);assert(counts[i]>0);}
}
