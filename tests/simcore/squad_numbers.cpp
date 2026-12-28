#include "../../YFootball2027Unreal/Source/YFootball2027Unreal/Data/SquadNumbers.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <iostream>
#include <numeric>
#include <random>
#include <set>
#include <vector>
int main(){
    using namespace YFSquadNumbers;
    std::vector<int> active(23), kit(42);
    std::iota(active.begin(),active.end(),0);
    auto refresh=[&]{
        std::vector<int> next(kit.size());
        Reconcile(active,kit,int(kit.size()),next);
        std::set<int> unique;
        for(int i:active){assert(Valid(next[i]));assert(unique.insert(next[i]).second);}
        assert(std::count(next.begin(),next.end(),0)==int(kit.size()-active.size()));
        kit=next;
    };
    refresh();
    assert(kit[22]==23);
    assert(Assign(kit,42,19,99,-1));
    assert(!Assign(kit,42,10,99,-1));
    assert(Assign(kit,42,10,99,19) && kit[19]==11 && kit[10]==99);
    assert(!Assign(kit,42,10,100,-1) && !Assign(kit,42,10,0,-1) && !Assign(kit,42,31,15,14));
    std::swap(active[10],active[15]);refresh();assert(kit[10]==99);
    active[15]=30;refresh();assert(!kit[10] && !std::count(kit.begin(),kit.end(),99));
    assert(Assign(kit,42,2,99,-1));
    active[15]=10;refresh();assert(kit[2]==99 && kit[10]!=99);
    kit[1]=kit[0];kit[2]=-1;kit[3]=100;refresh();
    kit.erase(kit.begin()+14);active.erase(std::find(active.begin(),active.end(),14));
    for(int& i: active) if(i>14)--i;
    refresh();assert(kit[18]==11);
    std::mt19937 rng(68);
    for(int loop=0;loop<50000;++loop){
        std::shuffle(active.begin(),active.end(),rng);
        int pick=int(rng()%kit.size());
        if(!kit[pick]) active.back()=pick;
        auto old=kit;
        refresh();
        for(int i:active)assert(!old[i] || kit[i]==old[i]);
        int n=1+int(rng()%99);
        auto it=std::find(kit.begin(),kit.end(),n);
        assert(Assign(kit,int(kit.size()),active.front(),n,it==kit.end()?-1:int(it-kit.begin())));
    }
    std::cout<<"OK 50000 roster edits, release, swaps, locker, corrupt/missing numbers\n";
}
