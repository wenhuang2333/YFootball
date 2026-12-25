#define WITH_EDITOR 1
#include <cassert>
#include <cstdio>
#include "Match3D/RestartReview.h"
#include "Match3D/PlayerCornerFoot.h"
#include "SimCore/SimMatchCore.cpp"
int main(){
 using R=FRestartReview;
 for(int i=0;i<R::Count;++i)for(int hz:{24,30,60,120}){
    R::World w;
    assert(R::Prepare(w,i)>=0);
    int j=w.Ball.OwnerIdx;
    FPlayerCornerFoot shot;
    const auto& p=w.Players[j];
    const auto spot=w.SetPieceSpot;
    int events=0,pending=0;
    float furthest=0;
    for(int t=0;t<5*hz;++t){
      w.Step(1.f/hz,{});
      auto check=w.Ball.Pos;const auto action=p.AnimState;
      shot.Observe(w,p,1.f/hz);
      auto visible=check;
      const bool moved=shot.Present(visible);
      if(shot.Active){
        auto pose=p;
        shot.Project(pose);
        if(shot.Armed)++pending;
        if(shot.Marker){
            ++events;
            assert(pose.WindTicks==0 && pose.StrikeType==2);
            assert(pose.LastAccuracy.Style==shot.Style);
            assert((visible-spot).Len()<.0001f);
            auto cancelled=shot;
            auto stale=w;
            stale.Ball.LastTouchPlayerIdx=(j+1)%22;
            cancelled.Observe(stale,p,1.f/hz);
            assert(!cancelled.Active && !cancelled.Present(visible));
        }
      }
      if(moved)furthest=std::max(furthest,(visible-check).Len());
      if(!shot.Active || shot.Age>=.17f)assert(!moved);
      assert((w.Ball.Pos-check).Len()==0 && p.AnimState==action);
    }
    if(i<4)printf("%d/%d lead %d hit %d beyond %.3f\n",i,hz,pending,events,furthest);
    assert(events==int(i<4) && !shot.Active);
 }
}
