#pragma once
#include <cmath>
#include <array>
#include <algorithm>

// All routes are in metres in UE axes, relative to their own ground.
// Each end is tangent to both straights. The road flares into the turning heads.
namespace ManchesterRoutes
{
constexpr double Pi=3.141592653589793;
struct Pose { double X,Y,Z,Yaw,Speed; double Travel=0, Braking=0; };
struct Circuit
{
    double X,Y,Z,Half,Radius,Speed;
    int Count;
    bool NorthSouth;
    double Length() const { return 4*Half+2*Pi*Radius; }
    Pose Sample(double distance) const
    {
        const double h=2*Half, a=Pi*Radius;
        double s=std::fmod(distance,Length());
        if(s<0)s+=Length();
        const double dir=s<h+a?1.:-1.;
        if(dir<0)s-=h+a;
        double x=s-Half,y=-Radius,angle=0;
        if(s>=h)
        {
            angle=(s-h)/Radius;
            x=Half+Radius*std::sin(angle);
            y=-Radius*std::cos(angle);
        }
        if(dir<0)angle+=Pi;
        return NorthSouth?Pose{X-dir*y,Y+dir*x,Z,angle+Pi/2,Speed}
                         :Pose{X+dir*x,Y+dir*y,Z,angle,Speed};
    }
};
// Keep companions on the same route through a full lap. Offset the members
// about their group centre, so each gap at the join of the lap is also safe.
inline int PartySize(int n,int index)
{
    const int block=index/6*6;
    const int size=index%6<2?2:index%6<5?3:1;
    const int first=block+(index%6<2?0:index%6<5?2:5);
    return std::min(size,n-first);
}
inline double Partner(const Circuit& c,int i)
{
    const int at=i%6<2?i%6:i%6<5?i%6-2:0;
    return at-(PartySize(c.Count,i)-1)*.5;
}
inline Pose Walker(const Circuit& c,double clock,int row,int index)
{
    const double step=c.Length()/c.Count;
    const double side=Partner(c,index);
    const double phase=4.39*(index-side)+row*1.267;
    const double pace=std::min(2.09,step*.918);
    const double s=clock*c.Speed+index*step+side*(pace-step);
    const double w=2*Pi*(c.Count<12?2:3)/c.Length();
    const double beat=.746*clock+.38*phase;
    const double q=s+.124*std::sin(w*s+row*.76)/w+
        .16*std::sin(beat)+.032*std::sin(1.18*clock+phase+side);
    Pose p=c.Sample(q);
    const double d=c.Half-std::abs(c.NorthSouth?p.Y-c.Y:p.X-c.X);
    const double a=std::clamp(d/3.2,0.,1.);
    const double room=a*a*(3.-2.*a);
    const double lane=.071*std::sin(phase*1.73)+.054*std::sin(s*.51+phase)+.157*side;
    const double offset=room*lane;
    const double slope=.054*.51*std::cos(s*.51+phase)*room-
        ((c.NorthSouth?p.Y-c.Y:p.X-c.X)*(c.NorthSouth?std::sin(p.Yaw):std::cos(p.Yaw))>0?1.:-1.)*lane*6.*a*(1.-a)/3.2;
    p.X-=std::sin(p.Yaw)*offset;
    p.Y+=std::cos(p.Yaw)*offset;
    p.Yaw+=std::atan(slope);
    p.Travel=q;
    p.Speed=c.Speed*(1.+.124*std::cos(w*s+row*.76))+.11936*std::cos(beat)+
            .03776*std::cos(1.18*clock+phase+side);
    return p;
}
constexpr Circuit Plaza[]={
    {104,-8,.016,12.42,1.15,1.29,23,false},
    {104.12,7.75,.016,12.55,1.15,1.15,22,false},
    {118.62,0,.016,15.82,1.15,1.36,30,false},
    {105.65,31,.016,14.83,1.15,1.08,23,false},
    {105.65,-31,.016,14.83,1.15,1.17,24,false},
    {103.88,-16,.016,12.57,1.15,1.09,19,false},
    {108.42,12.75,.016,8.03,.95,1.04,14,false}
};
constexpr Circuit Campus[]={
    {-52,-2,.253,15.8,.98,1.34,16,false},
    {-42.27,6,.184,5.54,.978,1.15,8,false},
    {-54,-6.805,.184,16.,.847,1.26,10,false},
    {-73.38,-3,.184,19.,.93,1.27,13,true}
};
constexpr Circuit Road(bool campus)
{
    return campus?Circuit{-90,-2,.108,19,3.84,3.1,5,true}
                 :Circuit{157.29,0,-.013,47,4.58,6.3,13,true};
}
inline Pose Car(bool campus,double clock,int index)
{
    const Circuit c=Road(campus);
    const double straight=2*c.Half/c.Speed;
    const double bend=Pi*c.Radius/(campus?2.3:2.82);
    const double half=straight+bend;
    // Smooth acceleration out of the turn, coast, then brake before the next one.
    // Drivers ease off a fraction early or late. Headway modulation is
    // bounded and feeds wheel travel, yaw, brake power and translation equally.
    const double reaction=.481*clock+index*1.706;
    const double local=clock+.108*std::sin(reaction)+2*half*(index+.063*std::sin(index*5.38))/c.Count;
    const double t=std::fmod(local,2*half);
    const double u=std::fmod(t,half);
    const double k=1.-Pi*c.Radius/bend/c.Speed;
    const double a=2*Pi*u/straight;
    const bool line=u<straight;
    const double s=line?c.Speed*(u-k*std::sin(a)*straight/(2*Pi)):2*c.Half+(u-straight)*Pi*c.Radius/bend;
    Pose p=c.Sample(s+(t>=half?c.Length()/2:0.));
    p.Travel=std::floor(local/half)*c.Length()/2+s;
    p.Speed=(line?c.Speed*(1.-k*std::cos(a)):Pi*c.Radius/bend)*(1.+.051948*std::cos(reaction));
    // The derivative of the straight-line speed gives independent brake lamps.
    // Let the light fall away gradually as the driver comes off the pedal.
    const double brake=line?std::clamp(-std::sin(a)*2.7-.14+.096*std::sin(reaction),0.,1.):0.;
    p.Braking=brake*brake*(3.-2.*brake);
    if(!campus && line)
    {
        const double m=std::clamp((std::abs(p.Y)-34.)/13.,0.,1.);
        p.X=c.X+(p.X-c.X)*(2.73+1.85*m*m*(3.-2.*m))/c.Radius;
        const double slope=1.85*6*m*(1-m)/13.*(p.Y<0?-1.:1.);
        p.Yaw-=std::atan(slope)*(t>=half?-1.:1.);
    }
    return p;
}

// Carrington pitch A. Two separated warm-up lanes leave the hurdle and
// slalom lines free. Each group circulates without walking through the wall.
inline Pose Runner(double metres,int index)
{
    const Circuit ring{45.,-29.4,.15,10.7,3.74+1.51*(index&1),3.32,3,false};
    const double travel=metres+4.88+index/2*ring.Length()/3.+(index&1)*.48;
    Pose p=ring.Sample(travel);
    p.Travel=travel;
    return p;
}

// Six unevenly spaced lateral gates on A and B. The return is clear of
// the ladders and the main running circuit. Arc length sampling keeps the
// planted feet moving at the same speed on a straight and between gates.
struct Drill
{
    static constexpr int Parts=768;
    std::array<double,Parts+1> Arc{};
    const Circuit Lane{51.94,-20.92,.15,7.38,1.355,2.17,1,false};
    Pose Shape(double t) const
    {
        const double u=t*Lane.Length();
        Pose p=Lane.Sample(u);
        if(u>=2*Lane.Half+Pi*Lane.Radius && u<=4*Lane.Half+Pi*Lane.Radius)
        {
            const double a=std::clamp((Lane.Half-std::abs(p.X-Lane.X))/1.38,0.,1.);
            p.Y+=1.31*std::cos(Pi*(p.X-46.)/2.35)*a*a*(3.-2.*a);
        }
        return p;
    }
    Drill()
    {
        Pose a=Shape(0.);
        for(int i=1;i<=Parts;++i)
        {
            const Pose b=Shape(double(i)/Parts);
            Arc[i]=Arc[i-1]+std::hypot(b.X-a.X,b.Y-a.Y);
            a=b;
        }
    }
    Pose At(double metres,bool second) const
    {
        const double d=std::fmod(metres,Arc.back());
        const auto j=std::upper_bound(Arc.begin(),Arc.end(),d)-Arc.begin();
        const double t=(j-1+(d-Arc[j-1])/(Arc[j]-Arc[j-1]))/Parts;
        Pose p=Shape(t);
        const auto a=Shape(t-.0017),b=Shape(t+.0017);
        p.Yaw=std::atan2(b.Y-a.Y,b.X-a.X);
        if(second)p.Y+=64.;
        p.Travel=metres;
        return p;
    }
};
inline Pose Weave(double metres,bool second)
{
    static const Drill lane;
    return lane.At(metres,second);
}
}
