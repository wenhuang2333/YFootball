#include "SimCore/SimMatchCore.cpp"
#include <cassert>
#include <cstdio>
#include <chrono>
#include <string_view>
using namespace YSim;
struct Path
{
    const char* Name;
    Vec3 Position, Velocity, Spin;
    int Panel; // 1 back, 2 sides, 3 roof, 0 no contact
};
struct Stats
{
    float Peak=0,Last=0,Incident=0,First=0,After=0,Delay=0;
    float Back=0,Side=0,Roof=0;
    int Wrap=0,Wide=0,DeepFrames=0;
    Vec3 Final{};
};
static Stats Shoot(const Path& Shot,int Sign,bool Detail)
{
    auto& Model=Goal::Model();
    FSimMatchWorld W;
    std::vector<FSimPlayerProfile> Squad(11);
    std::vector<std::pair<float,float>> Anchors(11);
    W.Initialize({},Squad,Squad,Anchors,Anchors);
    for(auto& Player:W.Players)Player.Pos={0,22,0};
    W.Phase=EMatchPhase::LivePlay;
    W.Ball={};
    W.Ball.Pos=Goal::Turn(Shot.Position,Sign);
    W.Ball.Vel=Goal::Turn(Shot.Velocity,Sign);
    W.Ball.Spin=Goal::Turn(Shot.Spin,Sign);
    Stats S;
    int Touch=-1;
    // The fade now follows the celebration. Check the first kickoff tick, even for slow entries.
    const int Count=Detail?240:55;
    for(int I=0;I<Count;++I)
    {
        const float Before=W.Ball.Vel.Len();
        W.Step(SimFixedDt,{});
        const auto& B=W.Ball;const auto& Net=W.GoalNet;
        const auto P=Goal::Turn(B.Pos,Sign)-Vec3(PitchHalfX,0,0);
        if(I<50)S.Final=P;
        if(Net.Touched && Touch<0)
        {
            S.Incident=Before;S.First=B.Vel.Len();Touch=I;
        }
        if(I==Touch+12 && Touch>=0) S.After=B.Vel.Len();
        if(Net.End)
        {
            assert(Net.End==Sign && W.Phase==EMatchPhase::GoalScored);
            assert(W.HomeGoals==(Sign>0) && W.AwayGoals==(Sign<0));
            assert(P.Z>=.109f && std::isfinite(B.Vel.Len()) && B.Vel.Len()<Shot.Velocity.Len()+6.f);
            if(P.X>3.75f || (P.X>.10f && (std::abs(P.Y)>5.1f || P.Z>3.85f)))
            {
                printf("ESCAPE %s %d t %.3f xyz %.3f %.3f %.3f v %.3f %.3f %.3f\n",Shot.Name,Sign,I/60.,P.X,P.Y,P.Z,B.Vel.X,B.Vel.Y,B.Vel.Z);
                std::fflush(stdout);assert(false);
            }
        }
        float Peak=0;int Near=0,Wide=0;
        for(size_t J=0;J<Net.Points.size();++J)
        {
            const auto& K=Model.Knots[J];
            const auto D=Net.Points[J]-K.Rest;
            const float L=D.Len();
            assert(std::isfinite(L) && (K.Mobility!=0 || L==0));
            if(K.Rest.X>1.93f)S.Back=std::max(S.Back,D.X);
            if(std::abs(K.Rest.Y)>=3.655f)S.Side=std::max(S.Side,std::abs(D.Y));
            if(K.Rest.Z>2.30f)S.Roof=std::max(S.Roof,D.Z);
            Peak=std::max(Peak,L);
            if(L>.35f)++Wide;
            if((Net.Points[J]-P).Len()<.176f)++Near;
        }
        if(Peak>S.Peak){S.Peak=Peak;S.Delay=(I-Touch)/60.f;S.Wide=Wide;}
        if(Peak>.65f)++S.DeepFrames;
        S.Wrap=std::max(S.Wrap,Near);
        if(I==135) S.Last=Peak;
        if(Shot.Panel==0)assert(!Net.Touched);
        if(I>25 && Shot.Panel>0)assert(W.HomeGoals+W.AwayGoals==1);
        if(Detail && W.HomeGoals+W.AwayGoals>0 && W.Phase!=EMatchPhase::GoalScored)
        {
            assert(W.Phase==EMatchPhase::KickOffWait && I>135);
            assert(!Net.End && Net.Points.empty() && !Net.Touched);
            break;
        }
    }
    if(Detail)printf("%s,%d,%.3f,%.3f,%.3f,%.4f,%.4f,%d,%.4f,%.4f,%.4f,%.4f\n",
        Shot.Name,Sign,S.Incident,S.First,S.After,S.Peak,S.Delay,S.Wrap,S.Back,S.Side,S.Roof,S.Last);
    if(!Shot.Panel){assert(S.Peak==0 && !W.GoalNet.End);return S;}
    if(Touch<0 || S.Peak<.02f){printf("NO CONTACT %s %d peak %.4f\n",Shot.Name,Sign,S.Peak);std::fflush(stdout);}
    assert(Touch>=0 && S.Peak>.02f);
    if(Detail)
    {
        assert(W.Phase==EMatchPhase::KickOffWait && !W.GoalNet.End && W.GoalNet.Points.empty());
        assert(S.Wrap>=2 && S.Peak>S.Last && S.After<S.Incident);
        assert((Shot.Panel==1?S.Back:Shot.Panel==2?S.Side:S.Roof)>.045f);
        if(std::string_view(Shot.Name)=="drive")
        {
            assert(S.Peak>1.15f && S.Wide>220 && S.DeepFrames>=15);
            fprintf(stderr,"drive end %d knots_over_35cm_at_peak %d frames_over_65cm %d\n",Sign,S.Wide,S.DeepFrames);
        }
    }
    return S;
}
int main()
{
    const auto Start=std::chrono::steady_clock::now();
    const auto& G=Goal::Model();
    assert(G.Knots.size()==3099 && G.Cells.size()==3000 && G.Cords.size()==6098);
    const Path Tests[]={
        {"drive",{51.15f,0,1.22f},{30,0,1},{0,7,4},1},
        {"low",{51.3f,1.2f,.11f},{26,-1,0},{0,12,0},1},
        {"side",{51.75f,2.1f,1.32f},{16,15,0},{-4,2,14},2},
        {"roof",{51.5f,-.5f,1.75f},{18,2,6.5f},{0,-4,-14},3},
        {"corner",{51.2f,2.34f,1.45f},{27,10,6},{-6,5,11},1},
        {"roll",{52.1f,0,.11f},{5,0,0},{0,20,0},1},
        {"hard",{51.15f,0,1.22f},{48,0,1},{0,7,4},1},
        {"soft",{51.15f,0,1.22f},{12,0,1},{0,7,4},1},
        {"drop",{51.7f,.1f,2.1f},{15,5,-9},{9,8,16},1},
        {"spin",{51.4f,-1.3f,.4f},{21,6,5},{18,4,23},1},
        {"stop",{52.42f,0,.11f},{1.85f,0,0},{},0},
        {"wide",{51,4.15f,1.1f},{43,0,0},{},0},
        {"high",{51,0,2.91f},{39,0,0},{},0},
        {"post",{51,3.66f,1},{39,0,0},{},0},
        {"bar",{51,0,2.44f},{42,0,.2f},{},0}
    };
    puts("name,end,before_mps,first_mps,after_200ms,peak_m,lag_s,knots_near,back,side,top,late_m");
    float Fast=0,Slow=0;
    for(auto& Test:Tests)
    {
        const auto A=Shoot(Test,1,true),B=Shoot(Test,-1,true);
        assert(std::fabs(A.Peak-B.Peak)<.002f);
        if(Test.Velocity.X==48)Fast=A.Peak;
        if(Test.Velocity.X==12)Slow=A.Peak;
    }
    assert(Fast>Slow+.15f);
    for(int End:{1,-1})for(int I=0;I<24;++I)
    {
        const float Y=(I%2?1.f:-1.f)*(I%4<2?3.21f:1.14f);
        const float Z=I%3==0?.11f:I%3==1?2.08f:1.35f;
        const float Speed=I%5==0?48.f:12.f+I;
        Shoot({"sweep",{52.29f,Y,Z},{Speed,Y*(.38f+I%6),float(I%9)-3},{-16,11,22},1},End,false);
    }
    // A keeper spill and a clean goal must enter at their own residual speeds.
    YDrill::FPenaltyShotResolution R;R.ActualY=2.25f;R.ActualZ=.99f;
    R.Trajectory={{52,2.14f,1},{52.5f,2.25f,.99f}};
    const auto Clean=YDrill::PenaltyAtLine(R);
    R.bKeeperSpill=true;
    const auto Spill=YDrill::PenaltyAtLine(R);
    assert(Spill.Vel.Len()<Clean.Vel.Len()*.6f);
    FGoalFlight A,B;A.Start(Spill,1);B.Start(Spill,1);
    for(int I=1;I<=120;++I) A.AdvanceTo(I/120.f);
    for(int I=1;I<=30;++I) B.AdvanceTo(I/30.f);
    assert((A.Ball.Pos-B.Ball.Pos).Len()<1.e-5f && A.Net.Touched && B.Net.Touched);
    fprintf(stderr,"PASS 30 mirrored fixtures + 48 sweeps, pinned seams, restarts, glove spill and frame rates in %.2fs\n",
        std::chrono::duration<double>(std::chrono::steady_clock::now()-Start).count());
}
