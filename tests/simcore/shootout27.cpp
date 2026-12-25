#include "SimCore/Shootout27.h"
#include <cassert>
#include <cstdio>
using namespace Shootout27;
int main(){
    for(int first:{0,1}){
        Series s{first};
        assert(!s.Record(Result::Retake) && s.Slot()==1 && s.Team()==first);
        for(int i=0;i<6;i++){
            assert(s.Winner==-1);
            s.Record(i%2?Result::Saved:Result::Goal);
        }
        assert(s.Winner==first && !s.Record(Result::Goal));
        for(int n=2;n<=11;n++){
            Series t{first,n};
            for(int i=0;i<44;i++){
                assert(t.Slot()==(i/2+1)%n && t.Team()==(first^(i%2)));
                assert(t.Record(Result::Goal) && t.Winner<0);
            }
            t.Record(Result::Offence);assert(t.Winner<0);
            t.Record(Result::Goal);assert(t.Winner==1-first);
        }
        for(int mask=0;mask<4096;mask++){
            Series m{first};
            for(int i=0;i<12 && m.Winner<0;i++){
                m.Record(mask&(1<<i)?Result::Goal:Result::Wide);
                int a=m.Goals[0]-m.Goals[1];
                if(i<10) assert((m.Winner<0)==(a<=5-m.Kicks[1] && -a<=5-m.Kicks[0]));
                else assert((m.Winner<0)==(i==10 || a==0));
            }
        }
    }
    for(int style=0;style<3;style++) for(bool left:{true,false}){
        Kick k{3.2f,1.7f,-2,style,left};
        for(int f=1;f<=180;f++){
            assert(k.Run(f).X>=k.Run(f-1).X && k.Ball(f).X==41.5f && k.Ball(f).Z==.11f);
        }
        assert(k.Outcome()==Result::Goal && k.Ball(207).X>52.61f && k.Ball(206).X<52.61f);
        assert(std::abs(k.Run(180).X-41.06f)<.001f);
        k.Aim=-2;assert(k.Outcome()==Result::Saved);
        for(int f=0;f<342;f++) assert(k.Ball(f).X<52.5f && k.Ball(f).Z>=.11f);
        k.Aim=3.8f;assert(k.Outcome()==Result::Wide);
        k.Aim=0;k.Height=2.4f;assert(k.Outcome()==Result::Wide);
    }
    puts("PASS 8192 sequences, early wins, retakes, tied pairs, rotation, both feet, 3 approaches and goal/save/miss");
}
