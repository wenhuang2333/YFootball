// Standalone regression checks. Numerical skin points in this test are proxies.
// The separate UE actor trace measures the posed forehead or actual glove positions.
#include "Match3D/PlayerAirContact.h"
#include "SimCore/SimMatchCore.cpp"
#include <cassert>
#include <cstdio>
#include <vector>
#include <array>
using namespace YSim;
using Air=FPlayerAirContact;
static float Quantile(std::vector<float> V,float q){
    std::sort(V.begin(),V.end());
    assert(!V.empty());
    return V[size_t(q*(V.size()-1))];
}
static void Goalkeeper(){
    FSimMatchWorld W;W.Phase=EMatchPhase::LivePlay;
    FSimPlayer& P=W.Players[0];P.Profile.bIsGK=true;P.Index=0;P.Profile.HeightM=1.89;
    P.Pos={-48.f,0,0};
    auto& B=W.Ball;
    B.OwnerIdx=-1;B.Pos={-46.f,0,2.5f};B.Vel={-17.f,0,.5f};
    Air A;
    A.Observe(W,P,SimFixedDt);
    B.OwnerIdx=0;B.LastTouchPlayerIdx=0;
    P.AirLeapTimer=P.AirLeapDuration=.56f;
    B.Pos={-47.68f,0,1.25f};B.Vel={};
    int seen=0;
    for(int f=0;f<34;f++){
        A.Observe(W,P,SimFixedDt);
        if(A.Marker)seen++;
        Vec3 Display;
        bool show=A.Display(P.Pos+Vec3(.44f,0,2.45f),B.Pos,Display);
        assert(show && A.Claim && A.Active);
        if(f==33)assert((Display-B.Pos).Len()<1.e-4f);
        P.AirLeapTimer-=SimFixedDt;
    }
    assert(seen==1);
    W.Phase=EMatchPhase::SetPiece;
    A.Observe(W,P,SimFixedDt);
    Vec3 Display;
    assert(!A.Display({},B.Pos,Display));
}
// After the unmodified match set, exercise controlled high deliveries in both
// directions. These are starting conditions only. They grant nobody the ball.
static void Cross(FSimMatchWorld& w,int j,int side){
    w.Phase=EMatchPhase::LivePlay;
    const float attack=(side?-1.f:1.f)*w.HomeAttackDir;
    auto& p=w.Players[(1-side)*11];
    auto& b=w.Ball;
    p.Pos={attack*49.1f,0,0};p.Vel={};p.TouchCooldown=0;
    p.FacingYawRad=side?0:3.14159265f;
    b.OwnerIdx=-1;
    b.LastTouchTeam=side;
    b.LastTouchPlayerIdx=side*11+7;
    b.Pos={attack*47.2f,(j%2?-1.f:1.f)*4.55f,2.60f+(j%4)*.12f};
    b.Vel={6.28f*attack,(j%2?1.f:-1.f)*(11.6f+j%6),-.04f};
    b.Spin={0.f,-1.f,1.1f};
}
static void Sample(int HZ){
    int Started=0,Contests=0,Headers=0,Punches=0,Catches=0,Forwards=0,Rejected=0;
    float MaxDiff=0.f;
    int predictions=0,prepared=0,early=0,unmatched=0;
    int estimates=0,neutral=0;
    // Keep live occurrence rates separate from the controlled deliveries
    // below. Use the same visible trajectory checks for all events.
    std::vector<float> Apexs,Events,Speeds,Intervals,Turns,Shifts;
    constexpr int ordinary=64,crosses=32;
    for(int j=0;j<ordinary+crosses;j++){
        if(j==ordinary){
            printf("LIVE fps=%d matches=%d started=%d contacts=%d headers=%d catches=%d punches=%d\n",
                HZ,ordinary,Started,Contests,Headers,Catches,Punches);
        }
        FSimMatchWorld W;
        FSimMatchConfig Cfg;Cfg.bHumanControlsHome=false;Cfg.RandomSeed=83271+1027*j;
        Cfg.RealDurationMinutes=2;Cfg.DifficultyTier=2;
        W.Initialize(Cfg,{},{},{},{});W.bAutoResumeHalfTime=true;
        if(j>=ordinary)Cross(W,j-ordinary,j%2);
        constexpr int N=22;
        std::array<Air,N> contact{};
        Vec3 shown=W.Ball.Pos;
        const float Dt=1.f/HZ;
        for(int t=0;t<420*HZ && W.Phase!=EMatchPhase::FullTime;++t){
            W.Step(Dt,{});
            int count=0;
            Vec3 next=W.Ball.Pos;
            for(const auto& P:W.Players){
                auto& a=contact[P.Index];
                const bool was=a.Active,prevwin=was && a.Winner;
                const float old=a.PreviousTimer;
                const bool winner=P.Index==W.Ball.LastTouchPlayerIdx;
                if(winner && old>.28f && P.AirLeapTimer<=.28f && P.AirLeapTimer>.2f)
                    Apexs.push_back((W.Ball.Pos-P.Pos).Len2D());
                const float before=a.Ready;
                a.Observe(W,P,Dt,&shown);
                assert(a.Ready>=0 && a.Ready<=1.f);
                if(W.Phase!=EMatchPhase::LivePlay || W.Ball.OwnerIdx>=0 || a.Active)assert(!a.Ready);
                if(a.Ready>=.65f && before<.65f)predictions++;
                if(a.Ready>=.1f)estimates++;
                if(before>=.65f && a.Ready<.65f && a.Active)prepared++;
                if(before>=.65f && a.Ready<.65f && !a.Active)unmatched++;
                if(a.Ready>.65f && a.Arrival<.125f)neutral++;
                if(a.Marker && a.LeadIn>=.65f)early++;
                if(P.AirLeapTimer>old+.09f && winner){
                    if(a.Active)Started++;
                    else Rejected++;
                }
                const Vec3 site=Vec3(P.Pos.X,P.Pos.Y,a.Aim.Z)+a.Shift+Vec3(.14f,0,-.04f);
                Vec3 pos;
                if(a.Display(site,W.Ball.Pos,pos)){
                    ++count;
                    assert(a.Winner && winner);
                    assert(pos.Z>=BallRadius && std::isfinite(pos.Len()));
                    assert(a.Claim?W.Ball.OwnerIdx==P.Index:W.Ball.OwnerIdx<0);
                    if(a.Marker){
                        assert(a.Released && a.ExitTime==a.Age);
                        Contests++;Catches+=int(a.Claim);Punches+=int(a.Punch);
                        Headers+=int(!P.Profile.bIsGK);
                        MaxDiff=std::max(MaxDiff,std::fabs((pos-site).Len()-BallRadius));
                        Events.push_back((W.Ball.Pos-site).Len());
                        Intervals.push_back(a.Age);
                    }
                    next=pos;
                    const float speed=(pos-shown).Len()/Dt;
                    Speeds.push_back(speed);
                    if(speed>45.f)printf("OUTLIER %d %d %d %d age %.3f speed %.2f jump %.2f shown %.2f claim %d prev %d\n",HZ,j,t,P.Index,a.Age,speed,P.Pos.Z,(pos-W.Ball.Pos).Len(),int(a.Claim),int(prevwin));
                    if(a.Released && !a.Claim && !a.Marker){
                        if(Vec3::Dot2D(pos-shown,W.Ball.Vel)>=0)Forwards++;
                        else Turns.push_back(speed);
                    }
                    if(prevwin)Shifts.push_back((pos-W.Ball.Pos).Len());
                    if(t%29==0){
                        const int Last=W.Ball.LastTouchPlayerIdx;const int Before=W.Ball.OwnerIdx;
                        W.Ball.LastTouchPlayerIdx=0;W.Ball.OwnerIdx=0;
                        if(P.Index!=0){
                            auto copy=a;
                            copy.Observe(W,P,Dt);
                            assert(!copy.Display(site,W.Ball.Pos,pos));
                        }
                        W.Ball.LastTouchPlayerIdx=Last;W.Ball.OwnerIdx=Before;
                    }
                }
            }
            assert(count<=1);
            shown=next;
        }
        assert(W.Phase==EMatchPhase::FullTime);
    }
    printf("HZ %d start %d skip %d contact %d header %d catch %d punch %d markers_max_cm %.5f previous_apex_n %zu old_apex_median %.3f at_contact_median %.3f age_median %.3f speed_med %.2f speed_p95 %.2f max %.2f forwards %d reverse %zu displacement_med %.3f\n",
        HZ,Started,Rejected,Contests,Headers,Catches,Punches,MaxDiff*100,Apexs.size(),Quantile(Apexs,.5),
        Quantile(Events,.5f),Quantile(Intervals,.5f),Quantile(Speeds,.5f),Quantile(Speeds,.95f),Quantile(Speeds,1.f),Forwards,Turns.size(),Quantile(Shifts,.5f));
    printf("PREP %d hz %d full starts %d launches %d aborted %d early contacts %d partial samples %d near samples\n",
        HZ,predictions,prepared,unmatched,early,estimates,neutral);
    assert(!Speeds.empty() && std::all_of(Speeds.begin(),Speeds.end(),[](float n){return std::isfinite(n);}));
    assert(Quantile(Speeds,.95f)<39.f && Quantile(Speeds,1.f)<58.f);
    assert(Turns.empty() && Catches>0 && Punches>0);
    assert(MaxDiff<1.e-4f && Contests<=Started && Headers>85 && Contests>Started*.75f);
}
static void CrossMatrix(int hz){
    for(int side:{0,1}){
        unsigned high=0,caught=0,parried=0,handled=0;
        float fastest=0.f,worst=0.f;
        for(int j=0;j<72;++j){
            FSimMatchWorld w;
            FSimMatchConfig cfg;cfg.RandomSeed=2381+809*j;cfg.bHumanControlsHome=false;
            w.Initialize(cfg,{},{},{},{});
            Cross(w,j,side);
            const float attack=(side?-1.f:1.f)*w.HomeAttackDir;
            auto& p=w.Players[(1-side)*11];
            auto& b=w.Ball;
            Air a;
            const float dt=1.f/hz;
            Vec3 last=b.Pos;
            bool won=false;
            for(int n=0;n<hz;++n){
                w.Step(dt,{});
                a.Observe(w,p,dt,&last);
                if(!won && a.Active && a.Winner){won=true;high++;}
                Vec3 out=b.Pos;
                const Vec3 site=Vec3(p.Pos.X,p.Pos.Y,a.Aim.Z)+a.Shift+Vec3(-attack*.33f,0,-.05f);
                if(a.Display(site,b.Pos,out)){
                    assert(a.Winner && a.Active);
                    fastest=std::max(fastest,(out-last).Len()/dt);
                    if(a.Marker){
                        caught+=a.Claim;parried+=a.Punch;
                        handled++;
                        worst=std::max(worst,std::abs((out-site).Len()-BallRadius));
                        assert(a.Claim?(b.OwnerIdx==p.Index):(b.OwnerIdx<0));
                    }
                }
                last=out;
            }
        }
        assert(high==handled && caught && parried && caught+parried==handled);
        assert(worst<1.e-4f && fastest<58.f);
        printf("cross fps=%d team=%d trials=72 started=%u contacts=%u claims=%u punches=%u fastest=%.3f worst_mm=%.4f\n",hz,side,high,handled,caught,parried,fastest,worst*1000.f);
    }
}
int main(){
    Goalkeeper();
    for(int Hz:{60,30,120,24})CrossMatrix(Hz);
    for(int Hz:{60,30,120,24})Sample(Hz);
}

