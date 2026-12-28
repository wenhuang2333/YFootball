// Use the same view and projection as the replay director. No renderer needed.
#include "Match3D/ReplayLens.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <sstream>

using namespace YSim;
using namespace ReplayLens;
static float Screen(const FMatchView& View,Vec3 At,float Aspect)
{
    assert(std::fabs(View.Eye.X)<56.1f && std::fabs(View.Eye.Y)<36.5f);
    const auto P=Project(View,At,Aspect);
    return P.Z<.1f?10.f:std::max(std::fabs(P.X),std::fabs(P.Y));
}

int main(int argc,char** argv)
{
    std::setbuf(stdout,nullptr);
    int routes=0,previous=0,miss=0,checks=0;
    float limit=0.f;
    if (argc==2)
    {
        // Measured release and crossing endpoints. Only events on one shot
        // sequence are paired. These are not rendered frame measurements.
        std::ifstream file(argv[1]);
        std::string row;
        std::getline(file,row);
        Vec3 from;
        int source=-1,step=-1;
        while(std::getline(file,row))
        {
            std::replace(row.begin(),row.end(),',',' ');
            std::istringstream stream(row);
            int seed,half,tick,at,kind;
            Vec3 p;
            if(!(stream>>seed>>half>>tick>>at>>kind>>p.X>>p.Y>>p.Z)) return 2;
            if(kind==3 || kind==4 || kind==8 || kind==9) { source=seed; step=at; from=p; }
            if(kind!=22 || source!=seed || at-step>=140) continue;
            ++routes;
            const int d=p.X<0?-1:1;
            constexpr float a=16.f/9.f;
            GoalAngles options;
            options.Add(from,d,.3f,a); options.Add(p,d,.7f,a);
            previous+=Screen(ReplayLens::GoalAngle(from,d,from.Y<0?-1:1,.3f,a),from,a)>=1.f;
            const float offset=Screen(ReplayLens::Goal(from,d,options.Choose(),.3f,a),from,a);
            miss+=offset>=1.f;
            limit=std::max(limit,offset);
            source=-1;
        }
        std::printf("endpoints=%d same-side-misses=%d selected-misses=%d max=%.3f\n",routes,previous,miss,limit);
        assert(routes>0 && miss==0);
    }
    int avoided=0;
    for (int end:{-1,1}) for (int side:{-1,1})
    for (int offset=1;offset<=30;++offset)
    {
        const Vec3 p(end*(PitchHalfX+.12f),side*(GoalHalfY-.01f*offset),.75f);
        GoalAngles pick;
        pick.Add(p,end,.7f,16.f/9.f);
        if (std::fabs(pick.Post[0]-pick.Post[1])<=.05f) continue;
        ++avoided;
        assert(pick.Post[pick.Choose()>0]<pick.Post[pick.Choose()<0]);
    }
    assert(avoided>0);
    std::printf("goal frame risks avoided=%d\n",avoided);
    std::array<Vec3,26> actors{};
    Pair impact{{16.f,3.f,0},{16.55f,3.18f,0}};
    actors[0]={16.27f,-2.f,0};
    assert(!ClearSight({16.f,-7.f,0},impact,actors,1,1,2));
    assert(ClearSight({16.f,-7.f,0},impact,actors,0,1,2));
    actors[0].X+=2.f;
    assert(ClearSight({16.f,-7.f,0},impact,actors,1,1,2));
    assert(!ClearSight({16.f,-24.f,0},impact,actors,1,1,2));
    int lines=0;
    float extent=0,angle=0;
    for(float aspect:{4.f/3.f,16.f/9.f,21.f/9.f,32.f/9.f}) for(int side:{-1,1})
        for (float a:{-34.f,-19.2f,-8.f,0.f,8.f,19.f,34.f})
            for (float b:{-34.f,-19.f,-8.f,0.f,8.f,19.f,34.f})
                for (float reference:{0.f,3.f,24.f,44.f,51.f}) for (float dx:{-.24f,0.f,.001f,.12f,.63f,1.35f,8.2f,26.f,50.f})
                    for (int ball=0;ball<2;++ball)
                    {
                        const float x=reference+dx;
                        if (x<0 || x>52.5f) continue;
                        Laws::LineFrame line;
                        line.Involved=9;line.Defender=16;line.Passer=5;
                        line.Players[9]={x*side,a,0};line.Players[16]={reference*side,b,0};
                        line.Edge[9]=x;line.Edge[16]=reference;
                        line.Line=reference;line.Direction=float(side);
                        line.BallSetsLine=ball;line.Ball={reference*side,b,2.4f};
                        auto s=Offside(line,aspect);
                        assert(s.View.Eye.Z>=14 && s.View.Eye.Z<=67 && std::fabs(s.View.Eye.Y)<34);
                        assert(s.FirstY>=-34 && s.LastY<=34);
                        assert(s.FirstY<=std::min(a,ReferenceY(line)) && s.LastY>=std::max(a,ReferenceY(line)));
                        for (float Y:{s.FirstY,s.LastY}) assert(Project(s.View,{reference*side,Y,.015f},aspect).Z>.2f);
                        for (float h:{0.f,2.f}) for (int index:{9,16})
                        {
                            if (reference==0 && index==16) continue;
                            const auto p=line.Players[index];
                            extent=std::max(extent,Screen(s.View,{p.X,p.Y,h},aspect));
                        }
                        auto p=Project(s.View,{x*side,a,.015f},aspect);
                        auto q=Project(s.View,{reference*side,a,.015f},aspect);
                        if (dx!=0.f) assert(dx*s.Toward*(p.X-q.X)>0.f);
                        if (dx==0.f) assert(std::fabs(p.X-q.X)<.0001f);
                        angle=std::max(angle,s.View.Fov);
                        ++lines;
                    }
    std::printf("line views=%d screen=%.4f fov=%.2f\n",lines,extent,angle);
    assert(extent<.82f && angle<155.f);
    int eyes=0;
    for (int role=0;role<=3;++role)
        for(float aspect:{4.f/3.f,16.f/9.f,21.f/9.f})
            for (float x:{-52.5f,-35.f,0.f,35.f,52.5f}) for (float y:{-34.f,0.f,34.f})
            {
                const Vec3 positions[]={{12,-6,0},{24,34.76f,0},{-24,-34.76f,0},{-1.6f,36.12f,0}};
                auto o=positions[role]; const auto target=Vec3(x,y,1);
                const auto first=FromOfficial(o,role,target,aspect,false);
                assert(first.Eye.Z>1.65f && first.Eye.Z<1.75f);
                if ((target-o).Len2D()>3.f) for (float h:{0.f,2.14f})
                {
                    ++eyes;
                    assert(Screen(first,{x,y,h},aspect)<1.f);
                }
            }
    std::printf("replay observer projections=%d, sightline exclusion passed\n",eyes);
    float foul=0;
    for (float a:{4.f/3,16.f/9,21.f/9})
        for (float x:{-51.f,-13.f,0.f,13.f,51.f}) for (float y:{-33.f,0.f,33.f})
            for (int i=0;i<24;i++)
            {
                const Vec3 spot(x,y,.11f);
                const Vec3 dir(std::cos(i*.261799388f),std::sin(i*.261799388f),0);
                const Vec3 start=spot-dir*6.f;
                if (std::fabs(start.X)>PitchHalfX || std::fabs(start.Y)>PitchHalfY) continue;
                Pair before{start-dir*1.92f,start+dir*1.92f},contact{spot-dir*.28f,spot+dir*.28f};
                std::array<Vec3,26> bodies{};
                bodies[0]=spot+Vec3(-dir.Y,dir.X,0)*2.4f;
                const auto camera=Contact(spot,before,contact,bodies,1u,1,2);
                assert(std::fabs(Vec3::Dot2D(camera.Side,dir))<.9f);
                for (int j=0;j<=40;++j)
                {
                    const float t=j/40.f;
                    const auto view=camera.View(spot,1.f-t,t*.7f,a);
                    for (float h:{0.f,2.f}) for (int who:{0,1})
                    {
                        const auto mark=(who?before.First:before.Second)*(1.f-t)+(who?contact.First:contact.Second)*t;
                        foul=std::max(foul,Screen(view,{mark.X,mark.Y,h},a));
                        ++checks;
                    }
                }
            }
    std::printf("two-player projections=%d max=%.3f\n",checks,foul);
    assert(foul<1.f && checks>60000);
}
