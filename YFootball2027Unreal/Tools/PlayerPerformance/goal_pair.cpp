// A goal is supplied by the simulation. The performance may only depict its outcome.
#include "Match3D/PlayerGoalPair.h"
#include <cassert>
#include <cstdio>
#include <cmath>
using namespace YSim;
int main()
{
    FSimMatchWorld W{};
    for(int i=0;i<22;++i){
        auto& p=W.Players[i];
        p.Index=i;p.Profile.Id=i+1;p.Team=i/11;
        p.Profile.HeightM=1.8f;p.Profile.WeightKg=75;p.Pos={15.f,float(i),0};
    }
    W.SetPieceTeam=1;
    W.Players[7].Pos={-1.4f,.6f,0};W.Players[8].Pos={2.f,.8f,0};
    W.Ball.LastTouchPlayerIdx=7;
    FPlayerGoalPair A,B;
    A.Plan(W,7);assert(!A.Active);
    W.Phase=EMatchPhase::GoalScored;
    A.Plan(W,7);B.Plan(W,8);
    assert(A.Active && !A.Partner && B.Active && B.Partner);
    assert(A.Friend==B.Friend && B.Scorer==A.Scorer);
    W.Timeline.emplace_back();
    auto& Event=W.Timeline.back();Event.Type="GOAL";Event.Team=0;Event.PlayerId=8;
    Event.AssistPlayerId=9;
    // Last ricochet off a defender must not relabel this goal.
    W.Ball.LastTouchPlayerIdx=13;
    assert(FPlayerGoalPair::GoalPlayer(W)==7);
    int cases=0;
    for(float D:{.9f,1.5f,3.8f,5.f,7.3f})for(int direction:{-1,1})for(int hz:{24,30,60,120}){
        W.Players[8].Pos=W.Players[7].Pos+Vec3(0.f,D*direction,0.f);
        A.Plan(W,7);B.Plan(W,8);
        assert(A.Active && B.Active && A.Friend==8 && A.Scorer==7);
        for(int i=0;i<=hz*5/2;++i){
            float t=float(i)/hz;
            A.Advance(t,-2.f,60.f);B.Advance(t,-2.f,60.f);
            assert(A.RunSpeed<5.5f && B.RunSpeed<5.5f);
            assert(A.Frame==B.Frame && A.Close()==B.Close());
            if(i==0)assert((B.Actor-W.Players[8].Pos).Len2D()<1.e-5f);
            if(A.Close()){
                assert(std::abs((B.Actor-A.Actor).Len2D()-std::hypot(.6f,.02f))<1.e-5f);
                assert(A.RunSpeed<.0001f);
            }
        }
        assert(A.Frame==84 && !A.Partner && B.Partner);
        ++cases;
    }
    W.Players[8].Pos={2.f,.8f,0};
    W.Players[17].Pos={.5f,.6f,0};
    A.Plan(W,7);assert(!A.Active);
    W.Players[17].bSentOff=true;A.Plan(W,7);assert(A.Active);
    W.Players[8].bSentOff=true;A.Plan(W,7);assert(!A.Active);
    W.Players[8].bSentOff=false;W.Players[7].Profile.HeightM=1.94f;
    A.Plan(W,8);assert(!A.Active);
    W.Players[7].Profile.HeightM=1.8f;
    W.Players[7].LastAccuracy.Style=EStrikeTechnique::SlideShot;
    A.Plan(W,8);assert(!A.Active);
    std::printf("Goal pair: %d timing and approach cases, blocked route, deflection, height, dismissal and fall passed.\n",cases);
}
