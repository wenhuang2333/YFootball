#pragma once
#include <cmath>
#include <algorithm>

namespace Shootout27 {
enum class Result { Goal, Wide, Saved, Retake, Offence };

// Both teams supply an equally sized ordered list. Slot zero is the keeper.
inline int OrderedSlot(int first,int keeper,int size,int eligible,int taken) {
    // Honour the selected starter and include the goalkeeper once per cycle.
    int turn=taken%eligible;
    if(!turn) return first;
    if(first!=keeper && turn==eligible-1) return keeper;
    for(int k=1;k<size;++k){
        int next=(first+k)%size;
        if(next!=keeper && --turn==0) return next;
    }
    return first;
}
struct Series {
    int First=0, Eligible=11, Kicks[2]{}, Goals[2]{}, Winner=-1;
    int Team() const { return First ^ ((Kicks[0]+Kicks[1])&1); }
    int Slot() const { return (Kicks[Team()]+1)%Eligible; }
    bool Record(Result R) {
        if(Winner!=-1 || R==Result::Retake) return false;
        const int T=Team();
        ++Kicks[T];
        Goals[T]+=R==Result::Goal;
        for(int I=0;I<2;++I){
            const int Other=1-I;
            if(Kicks[0]<=5 && Kicks[1]<=5){
                if(Goals[I]>Goals[Other]+5-Kicks[Other]) Winner=I;
            } else if(Kicks[0]==Kicks[1] && Goals[I]>Goals[Other]) Winner=I;
        }
        return true;
    }
};

struct Point { float X,Y,Z; };
struct Kick {
    float Aim, Height, Reach;
    int Style;
    bool Left;
    static constexpr int Impact=180, Contact=205, Line=207, End=342;
    Result Outcome() const {
        if(std::abs(Aim)>3.55f || Height>2.33f) return Result::Wide;
        return std::abs(Aim*25/27-Reach)<.72f && Height<2.04f ? Result::Saved : Result::Goal;
    }
    Point Ball(int Frame) const {
        const bool Save=Outcome()==Result::Saved;
        float T=std::max(0,Frame-Impact)/60.f;
        const float Stop=Save?25.f/60:Outcome()==Result::Goal?(Line-Impact)/60.f:.8f;
        const float U=std::min(T,Stop), V=std::max(0.f,T-Stop);
        const float S=U*60/27, Speed=(Height-.11f)/.45f+4.905f*.45f;
        float Z=.11f+Speed*U-4.905f*U*U;
        float X=41.5f+11.15f*S, Y=Aim*S;
        // Successful shots hand off to FGoalFlight at Line.
        if(V>0 && Outcome()!=Result::Goal){
            if(Save){
                X-=4.8f*(1-std::exp(-2.7f*V));
                Y+=(Aim>=0?1.f:-1.f)*2.4f*(1-std::exp(-3*V));
            }
            Z+=V*((Save?1.f:-.6f)-4.905f*V);
        }
        if(Outcome()==Result::Goal) Y=std::clamp(Y,-3.55f,3.55f);
        return {X,Y,std::max(.11f,Z)};
    }
    Point Run(int Frame) const {
        const float Duration=Style==0?65.f:Style==1?89.f:109.f;
        float T=std::clamp(1+(Frame-Impact)/Duration,0.f,1.f);
        if(Style==2) T-=.105f*std::sin(6.2831853f*T);
        const float R=1-T*T*(1.5f-.5f*T);
        float Follow=std::clamp((Frame-Impact)/31.f,0.f,1.f);
        return {41.06f-(Style==0?2.6f:4.05f)*R+.85f*Follow*(2-Follow),
            (Left?1.f:-1.f)*(.16f+(Style==0?.5f:Style==1?1.96f:2.4f)*R*R),0};
    }
};
}
