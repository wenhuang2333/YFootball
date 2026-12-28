#include "../../Source/YFootball2027Unreal/Match3D/ManchesterRoutes.h"
#include <cstdio>
#include <cassert>
using namespace ManchesterRoutes;
int main(){
 double spacing=1000;
 for(int f=0;f<6000;f++)for(int i=0;i<6;i++){
    const double metres=f*.05*3.32;
    const auto p=Runner(metres,i);
    assert(p.X>27 && p.X<62 && p.Y>-36 && p.Y<-23.7);
    const auto q=Runner(metres+.005,i);
    assert(std::abs(std::hypot(q.X-p.X,q.Y-p.Y)-.005)<1e-5);
    for(int j=0;j<i;j++){
        const auto c=Runner(metres,j);
        spacing=std::min(spacing,std::hypot(p.X-c.X,p.Y-c.Y));
    }
 }
 printf("warm-up nearest %.3f m\n",spacing);
 assert(spacing>1.49);
 for(bool ca:{false,true}){
    auto c=Road(ca);
    double nearest=1e6, maxSpeed=0; int braking=0;
    for(int f=0;f<12000;f++){
      for(int i=0;i<c.Count;i++){
        auto p=Car(ca,.01*f,i), q=Car(ca,.01*f+.01,i), next=Car(ca,.01*f,(i+1)%c.Count);
        double d=std::hypot(p.X-q.X,p.Y-q.Y);
        maxSpeed=std::max(d*100,maxSpeed);
        assert(d<.12);
        assert(p.Braking>=0 && p.Braking<=1);
        assert(std::abs(p.Braking-q.Braking)<.04);
        if(p.Braking>.5){assert(q.Speed<p.Speed);++braking;}
        assert((q.X-p.X)*std::cos(p.Yaw)+(q.Y-p.Y)*std::sin(p.Yaw)>.999*d);
        nearest=std::min(nearest,std::hypot(p.X-next.X,p.Y-next.Y));
      }
    }
    printf("campus=%d min following %.3f, max speed %.3f m/s\n",ca,nearest,maxSpeed);
    assert(nearest>5.3 && braking>0 && braking<c.Count*12000/2);
    for(int i=0;i<6000;i++){
        auto p=Car(ca,i*.01,0);
        fprintf(stderr,"%d car 0 %.4f %.4f %.4f %.4f\n",ca,p.X,p.Y,p.Z,p.Yaw);
    }
    double personal=1e6;
    int n=0;
    for(const auto& w:ca?std::initializer_list<Circuit>{Campus[0],Campus[1],Campus[2],Campus[3]}:std::initializer_list<Circuit>{Plaza[0],Plaza[1],Plaza[2],Plaza[3],Plaza[4],Plaza[5],Plaza[6]}){
        assert(w.Length()/w.Count>2);
        for(double s=0;s<w.Length();s+=.1){
            auto p=w.Sample(s);
            fprintf(stderr,"%d walk %d %.4f %.4f %.4f %.4f\n",ca,n,p.X,p.Y,p.Z,p.Yaw);
        }
        for(int i=0;i<w.Count;i++){
            for(int tick=0;tick<2400;tick++){
                auto a=Walker(w,tick*.05,n,i),b=Walker(w,tick*.05,n,(i+1)%w.Count);
                auto c=Walker(w,tick*.05+.001,n,i);
                double step=std::hypot(c.X-a.X,c.Y-a.Y)*1000.;
                assert(step>.67 && step<2.1);
                assert((c.X-a.X)*std::cos(a.Yaw)+(c.Y-a.Y)*std::sin(a.Yaw)>.00098*step);
                personal=std::min(personal,std::hypot(b.X-a.X,b.Y-a.Y));
            }
        }
        n++;
    }
    printf("campus=%d nearest walking neighbours %.3f m\n",ca,personal);
    assert(personal>1.25);
 }
}
