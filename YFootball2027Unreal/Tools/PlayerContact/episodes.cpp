#include "episodes.h"
#include <cstdio>
#include <cstdlib>
int main(int argc,char** argv)
{
    if(argc<3)return 2;
    using namespace YContactEpisodes;
    const int Count=std::atoi(argv[2]);
    Archive Source(argv[1],argc>3?std::atoi(argv[3]):0);
    auto Playback=std::make_unique<World>();
    for(int I=0;I<Count;++I){
        Window At;
        if(!Source.Next(*Playback,At))return 3;
        for(int T=0;T<Frames;++T){
            if(T)Archive::Advance(*Playback);
            if(T==Lead && !At.Match(*Playback))return 4;
        }
        std::printf("cue %d seed %d tick %d step %u kind %d cause %d actors %d %d %d gap %.3f m\n",
            I,At.Source,At.Tick,At.Beat,int(At.Scene),int(At.Reason),At.Owner,At.Other,At.Third,At.Range);
        std::fflush(stdout);
    }
    return 0;
}
