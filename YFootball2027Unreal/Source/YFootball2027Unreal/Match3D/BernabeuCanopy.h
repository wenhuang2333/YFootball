#pragma once

#include <cmath>

// The membrane vertices and the axes of the trusses are affine functions of
// slide, *after* the time curve. Shared by the UE runtime and the metric test.
namespace MadridRoof
{
struct Point
{
    double X,Y,Z;
    Point operator+(Point B) const {return {X+B.X,Y+B.Y,Z+B.Z};}
    Point operator-(Point B) const {return {X-B.X,Y-B.Y,Z-B.Z};}
    Point operator*(double T) const {return {X*T,Y*T,Z*T};}
    double Norm() const {return std::sqrt(X*X+Y*Y+Z*Z);}
    Point Cross(Point V) const {return {Y*V.Z-Z*V.Y,Z*V.X-X*V.Z,X*V.Y-Y*V.X};}
};
struct Face
{
    Point P[4];
    Point Normal() const {return (P[1]-P[0]).Cross(P[3]-P[0]);}
};
constexpr int FaceCount(int Part) {return Part?3552:2128;}
constexpr double Curve(double U) {return U*U*(3.-2.*U);}
constexpr double Unit=138.; // One eighth of the 1104 cm change of pitch.

template<class Sink>
void Build(int Part,double Slide,Sink&& Submit)
{
    const double Step=108.+Slide*1104.;
    auto Quad=[&](Point A,Point B,Point C,Point D){Submit(Face{{A,B,C,D}});};
    auto Beam=[&](Point P,Point Q,double Width)
    {
        const Point U{Width,0.,0.};
        const Point Axis=(Q-P).Cross(U);
        const Point W=Axis*(Width/Axis.Norm());
        Quad(P+U+W,P-U+W,Q-U+W,Q+U+W);
        Quad(P-U-W,P+U-W,Q+U-W,Q-U-W);
        Quad(P+U-W,P+U+W,Q+U+W,Q+U-W);
        Quad(P-U+W,P-U-W,Q-U-W,Q-U+W);
    };
    for(int Side=-1;Side<=1;Side+=2)
    {
        auto Station=[&](double J,double T,double Height)
        {
            return Point{Side*(6060.-J*Step),T*4250.,7240.+225.*(1.-T*T)+Height};
        };
        for(int J=0;J<6;++J)
        {
            if(Part==1) for(int Edge=-1;Edge<=1;Edge+=2)
                Beam(Station(J,Edge,-206.),Station(J,Edge,-266.),29.);
            for(int K=0;K<24;++K)
            {
                const double T=K/12.-1.,U=(K+1)/12.-1.;
                if(Part==1)
                {
                    Beam(Station(J,T,0.),Station(J,U,0.),19.);
                    Beam(Station(J,T,-205.),Station(J,U,-205.),13.);
                    Beam(Station(J,T,K%2?-205.:0.),Station(J,U,K%2?0.:-205.),8.);
                }
                else if(J<5)
                {
                    auto Skin=[&](int L,double Y)
                    {
                        return Station(J+L/8.,Y,9.+(32.+95.*Slide)*std::sin(3.141592653589793*L/8.));
                    };
                    if(!J) Quad(Station(0,T,9.),Station(0,U,9.),{Side*6060.,U*4250.,6890.},{Side*6060.,T*4250.,6890.});
                    for(int L=0;L<8;++L)
                    {
                        if(K==0 || K==23)
                        {
                            const double Edge=K?1.:-1.;
                            const auto A=Skin(L,Edge),B=Skin(L+1,Edge);
                            Quad(A,B,{B.X,B.Y,6975.},{A.X,A.Y,6975.});
                        }
                        if(Side>0) Quad(Skin(L,U),Skin(L+1,U),Skin(L+1,T),Skin(L,T));
                        else Quad(Skin(L,T),Skin(L+1,T),Skin(L+1,U),Skin(L,T));
                    }
                }
            }
        }
    }
}
}
