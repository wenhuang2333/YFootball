#pragma once
#include <algorithm>
#include <cstddef>
#include <cmath>

// The attacker's left and the receiver's right need not be interchangeable.
// Evaluate 16 neighbours, once per incident, from 2916 offline skin projections.
namespace ContactFit
{
enum class Take { Shoulder, Push, Shirt, Frontal };
#include "PlayerContactEnvelope.inl"
constexpr int MassN=sizeof(Tapers)/sizeof(Tapers[0]);
constexpr int HeightN=sizeof(Heights)/sizeof(Heights[0]);
static_assert(sizeof(Separation[0][0])/sizeof(short)==MassN*HeightN);
static_assert(sizeof(Separation)/sizeof(Separation[0])==size_t(Take::Frontal)+1);
struct Shape
{
    float Stature=180.f,Girth=0.f;
};
inline Shape Make(float Metres,float Kg)
{
    const float H=std::clamp(Metres,1.50f,2.20f);
    const float Scale=H/1.80f;
    return {H*100.f,std::clamp((Kg/(75.f*Scale*Scale)-1.f)/.169f,-1.f,1.f)};
}
struct Axis
{
    int Base;
    float Fraction;
};
template<typename Number,std::size_t Size>
inline Axis Bracket(const Number(&Knots)[Size],float Value)
{
    int I=0;
    while(I+2<int(Size) && Value>Knots[I+1])++I;
    const float Fraction=(Value-float(Knots[I]))/float(Knots[I+1]-Knots[I]);
    return {I,std::clamp(Fraction,0.f,1.f)};
}
struct Footprint
{
    int Index[4];
    float Weight[4];
    explicit Footprint(Shape S){
        const auto H=Bracket(Heights,S.Stature);
        const auto M=Bracket(Tapers,S.Girth);
        for(int I=0;I<4;++I){
            Index[I]=(H.Base+(I>>1))*MassN+M.Base+(I&1);
            Weight[I]=((I&2)?H.Fraction:1.f-H.Fraction)*((I&1)?M.Fraction:1.f-M.Fraction);
        }
    }
};
inline float OffsetCm(Take Key,Shape First,Shape Second)
{
    const Footprint A(First),B(Second);
    float Distance=0.f;
    const auto& Values=Separation[int(Key)];
    for(int I=0;I<4;++I)for(int J=0;J<4;++J)
        Distance+=A.Weight[I]*B.Weight[J]*float(Values[A.Index[I]][B.Index[J]]);
    return Distance*.01f;
}
#include "PlayerContactInstep.inl"
struct ReachCm
{
    float Forward=0.f,Right=0.f,Up=0.f;
};
inline ReachCm InstepTarget(Shape A,Shape B)
{
    const auto U=Bracket(Heights,A.Stature);
    const auto V=Bracket(Heights,B.Stature);
    ReachCm Foot;
    for(int I=0;I<2;++I)for(int J=0;J<2;++J){
        const auto& Step=Instep[U.Base+I][V.Base+J];
        const float Scale=(I?U.Fraction:1.f-U.Fraction)*(J?V.Fraction:1.f-V.Fraction)*.01f;
        Foot.Forward+=float(Step[0])*Scale;
        Foot.Right+=float(Step[1])*Scale;
        Foot.Up+=float(Step[2])*Scale;
    }
    return Foot;
}
struct Passage
{
    float LeadCm=0.f,TrailCm=0.f;
};
inline Passage Cross(Shape Tackler,Shape Runner)
{
    const auto A=Bracket(Heights,Tackler.Stature);
    const auto B=Bracket(Heights,Runner.Stature);
    Passage Out;
    for(int I=0;I<2;++I)for(int J=0;J<2;++J){
        const auto& Row=Sliding[A.Base+I][B.Base+J];
        const float Scale=(I?A.Fraction:1.f-A.Fraction)*(J?B.Fraction:1.f-B.Fraction)*.01f;
        Out.LeadCm+=float(Row[0])*Scale;
        Out.TrailCm+=float(Row[1])*Scale;
    }
    return Out;
}
}
