// Observer over real deterministic 22-player fixtures. Does not manufacture
// possession, collisions, referee signals, or changes to gameplay decisions.
#include "Fixtures.h"
#include "Match3D/PlayerContactFrame.h"
#include <cstdlib>
#include <cstdio>
#include <chrono>
#include <set>
#include <string>
#include <tuple>
namespace D=PlayerContact;
using namespace YSim;
using Key=std::tuple<unsigned,int,int>;
struct Counts
{
    int ticks=0,players=0,pressure=0,pinched=0,dual=0,impacts=0;
    int first=0,other=0,visible=0,delayed=0,observed=0,signals=0;
    float minGap=99.f,maxGap=0.f;
    std::array<bool,22> in{},hasEvent{};
    std::array<unsigned,22> begin{};
    std::set<Key> shown;
    D::Director reader;
    double ns=0.;
    void check(const FSimMatchWorld& w,int rate,std::ofstream& stats)
    {
        auto before=std::chrono::steady_clock::now();
        reader.Update(w,float(rate)*SimFixedDt);
        ns+=std::chrono::duration<double,std::nano>(std::chrono::steady_clock::now()-before).count();
        ++ticks;
        bool close=false,three=false;
        int calls=0;
        for(int i=0;i<22;++i){
            const auto& p=w.Players[i];
            const auto& a=reader.Frame[i];
            const auto& l=a.Sides[0];const auto& r=a.Sides[1];
            const auto& e=a.Event;
            if(p.bSentOff && !w.ShowingDismissal(i)){
                assert(!a.InUse());continue;
            }
            if(a.InUse())++players;
            if(a.Guard()>.2f)close=true;
            bool both=l.Rival!=r.Rival && a.Crowd()>.43f;
            if(both){
                assert(D::Valid(l.Rival) && D::Valid(r.Rival));
                three=true;
                if(!in[i])++dual;
            }
            in[i]=both;
            if(std::max(l.Impact,r.Impact)>.001f)++impacts;
            for(const auto& x:a.Sides){
                assert(x.Press>=0 && x.Guard>=0 && x.Guard<=1.001f && x.Press<=1.001f);
                assert(std::isfinite(x.Distance) && std::isfinite(x.Impact));
            }
            if(e.Part==D::Role::Witness)++observed;
            if(e.Part==D::Role::Receiver)++other;
            if(e.Involved()){
                const auto& partner=reader.Frame[e.Peer].Event;
                assert(i!=e.Peer && w.Players[e.Peer].Team!=p.Team);
                assert(i==partner.Peer && e.Part!=partner.Part && e.Step==partner.Step && e.Why==partner.Why);
                assert(e.Contact==(e.Why!=Laws::Reason::DangerousPlay));
                assert(e.Benefit || w.Reacting());
                assert(std::abs(e.Age-partner.Age)<.001f);
            }
            if(e.Part==D::Role::Challenger){
                ++first;++calls;
                if(!hasEvent[i] || e.Step!=begin[i]){
                    const bool distinct=shown.emplace(e.Step,i,e.Peer).second;
                    assert(distinct);
                    const auto& opponent=reader.Frame[e.Peer].Event;
                    int eyes=0;
                    for(const auto& f:reader.Frame)eyes+=int(f.Event.Part==D::Role::Witness && f.Event.Step==e.Step);
                    if(!e.Benefit)assert(eyes<=2);
                    ++visible;delayed+=int(w.WorldStep()>e.Step+rate);
                    const float gap=(e.Start-opponent.Start).Len2D();
                    minGap=std::min(gap,minGap);maxGap=std::max(gap,maxGap);
                    stats<<w.Config.RandomSeed<<','<<rate<<','<<w.Half<<','<<w.WorldStep()<<','<<e.Step<<','
                       <<int(e.Why)<<','<<int(e.Benefit)<<','<<int(e.Reckless)<<','<<int(e.Serious)<<','
                       <<i<<','<<e.Peer<<','<<eyes<<','<<gap<<','<<e.Angle<<','<<e.Sign<<','<<e.Closing<<','
                       <<e.Speed<<','<<opponent.Speed<<','<<e.Strength<<','
                       <<p.Profile.HeightM<<','<<w.Players[e.Peer].Profile.HeightM<<'\n';
                }
                begin[i]=e.Step;
            }
            hasEvent[i]=e.Part==D::Role::Challenger;
        }
        assert(first==other);
        signals+=int(calls!=0);
        pressure+=close;pinched+=three;
    }
};
int main(int argc,char** argv)
{
    if(argc<4)return 2;
    auto rosters=load(argv[1]);
    const std::string dest=argv[2];
    std::ofstream games(dest+"/survey.csv"),events(dest+"/events.csv"),missing(dest+"/missed.csv");
    assert(games && events && missing);
    games<<"seed,stride,steps,ticks,active_slots,guard_ticks,pinch_ticks,pinches,impact_slots,decisions,shown,per_role_frames,witness_frames,late,missed,us_per_read\n";
    events<<"seed,stride,half,world,step,type,advantage,reckless,serious,actor,receiver,witnesses,gap,angle,side,closing,speed,other_speed,intensity,height,other_height\n";
    missing<<"seed,stride,step,type,call,actor,receiver\n";
    const int clubs[]={100,101,173,109,108,102};
    const int n=std::atoi(argv[3]);int startIndex=argc>4?std::atoi(argv[4]):0;
    for(int k=startIndex;k<startIndex+n;++k){
        FSimMatchConfig cfg;cfg.RealDurationMinutes=10;cfg.RandomSeed=2027u+3343u*k;
        cfg.DifficultyTier=2;cfg.Tactics[0].Style=EPlayStyle(k%4);cfg.Tactics[1].Style=EPlayStyle((k/4+1)%4);
        FSimMatchWorld w;
        start(w,cfg,rosters.at({433,clubs[k%6]}),rosters.at({433,clubs[(k%6)^1]}));
        int steps=0;std::array<Counts,3> result{};
        while(w.Phase!=EMatchPhase::FullTime && steps<108000){
            ++steps;w.Step(SimFixedDt,{});
            w.AcknowledgeBallEvents(w.BallEventSerial());
            for(int i=0;i<3;++i)if(!(steps%(i+1)))result[i].check(w,i+1,events);
        }
        assert(w.Phase==EMatchPhase::FullTime);
        for(int i=0;i<3;++i){
            const auto& c=result[i];
            int all=0,lost=0;
            for(const auto& d:w.Ref.Log){
                const auto& f=d.F;
                if(!D::IsFoul(f.Why) || (d.Outcome!=D::Ruling::Stop && d.Outcome!=D::Ruling::Advantage))continue;
                ++all;
                if(!c.shown.count({f.Step,f.Offender,f.Victim})){
                    ++lost;
                    missing<<cfg.RandomSeed<<','<<i+1<<','<<f.Step<<','<<int(f.Why)<<','<<int(d.Outcome)
                           <<','<<f.Offender<<','<<f.Victim<<'\n';
                }
            }
            games<<cfg.RandomSeed<<','<<i+1<<','<<steps<<','<<c.ticks<<','<<c.players<<','<<c.pressure<<','
                <<c.pinched<<','<<c.dual<<','<<c.impacts<<','<<all<<','<<c.visible<<','<<c.first<<','<<c.observed<<','
                <<c.delayed<<','<<lost<<','<<c.ns*.001/c.ticks<<'\n';
            if(i==0)std::printf("seed %u step %d pinch %d incident %d/%d missed %d reads_us %.3f\n",cfg.RandomSeed,steps,c.dual,c.visible,all,lost,c.ns*.001/c.ticks);
        }
        games.flush();events.flush();missing.flush();std::fflush(stdout);
    }
}
