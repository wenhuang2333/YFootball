#include "Match3D/PlayerContactWallTrial.h"
#include "Match3D/PlayerContactWall.h"
#include <cassert>
#include <cstdio>
int main(){
    using namespace YWallTrial;
    using Performer=PlayerContact::WallResponse;
    unsigned total=0;
    for(const int Skip:{1,2,3,4})for(int G=0;G<Count;++G){
        WMatch W;Prepare(W,G);
        Performer Actors[4],Other[4];
        int lanes=0,jump=0,hit=0,flinch=0;
        for(int t=0;t<Length;++t){
            Play(W,G,t);
            if(t%Skip)continue;
            const auto Head=W.BallEventSerial();
            const auto Ball=W.Ball.Pos;
            const auto Log=W.Ref.Log.size();
            for(int k=0;k<4;++k)
                Actors[k].Read(W,W.Players[Role(k)],Skip/60.f);
            for(int k=3;k>=0;--k){
                auto& S=Actors[k];auto& E=Other[k];
                const auto& P=W.Players[Role(k)];
                E.Read(W,P,Skip/60.f);
                assert(S.Base==E.Base && S.Hit==E.Hit && S.Slot==E.Slot && S.Frame==E.Frame);
                if(t<Release){
                    assert(S.Slot==k && S.Hit<0 && S.Base==Performer::Action::Set);
                    lanes|=1<<k;
                }
                if(P.InRestartWall && P.WallFrame>=0){
                    assert(S.Base==Performer::Action::Jump && S.Frame==P.WallFrame);
                    jump|=1<<k;
                }
                if(S.Recoil>0){
                    assert(t>=Release && S.Hit==P.Index && G<3);
                    hit|=1<<k;
                }
                if(S.Hush>0){
                    assert(S.Hit!=P.Index && S.Recoil<=0 && S.Hit>=0);
                    flinch|=1<<k;
                }
                if(t>=Release+81)assert(!S.Active());
                ++total;
            }
            assert(W.Ref.Log.size()==Log && Head==W.BallEventSerial() && (W.Ball.Pos-Ball).Len()<.00001f);
        }
        std::printf("fps=%d shot=%d roles=%x jumpers=%x recoil=%x neighbours=%x\n",60/Skip,G,lanes,jump,hit,flinch);
        std::fflush(stdout);
        assert(lanes==15 && jump==(G==0?15:G==3?12:0));
        assert(hit==(G==0?2:G==1?4:G==2?1:0));
        assert(flinch==(G==0?5:G==1?10:G==2?2:0));
    }
    std::printf("Wall read only, %u observations.\n",total);
}
