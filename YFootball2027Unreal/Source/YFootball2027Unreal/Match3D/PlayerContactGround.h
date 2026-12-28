#pragma once
#include <algorithm>

// Skinning is affine on each set of equal influences. Dotting the convex
// hull with a plane measures the lowest point, including every projecting stud.
// There is no heightfield allocation, triangle sweep or query to the renderer.
namespace ContactGround
{
struct Point {float X,Y,Z;};
struct Cluster {int Side,Begin,Count;Point Weights;};
#include "PlayerContactSoles.inl"
struct Plane
{
    double X=0,Y=0,Z=0,Height=0;
    double Linear(const Point& P)const{return X*double(P.X)+Y*double(P.Y)+Z*double(P.Z);}
};
inline double Low(int Side,const Plane (&Bones)[3])
{
    double Base=1.e6;
    for(const auto& G:Groups){
        if(G.Side!=Side)continue;
        Plane Axis;
        const float W[3]={G.Weights.X,G.Weights.Y,G.Weights.Z};
        for(int I=0;I<3;++I)if(W[I]>0.f){
            const auto& A=Bones[I];
            const auto& P=Rest[Side][I];
            Axis.X+=W[I]*A.X; Axis.Y+=W[I]*A.Y; Axis.Z+=W[I]*A.Z;
            Axis.Height+=W[I]*(A.Height-A.Linear(P));
        }
        for(int K=G.Begin;K<G.Begin+G.Count;++K)Base=std::min(Base,Axis.Linear(Cloud[K])+Axis.Height);
    }
    return Base;
}
}
