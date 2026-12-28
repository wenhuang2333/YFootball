#pragma once
#include "PlayerProportions.h"
#include <array>

// Heights in the unscaled skeletal component (cm), evaluated at the authored
// 60 Hz samples, prior to the gameplay ball/foot pins. The five channels are
// trunk incl. sleeves, left/right palm or glove, left/right boot.
struct FPlayerTurfFit
{
    using FChannels = std::array<double,5>;
    using FParameters = std::array<double,12>;
    struct FPoint
    {
        std::array<float,12> Delta{};
        float Height=0;
        unsigned char Part=0;
        double Z(const FParameters& Weights) const
        {
            double Value=Height;
            for(unsigned I=0;I<Weights.size();++I) Value+=Weights[I]*Delta[I];
            return Value;
        }
    };
    static FParameters Parameters(const FPlayerProportions& In)
    {
        return {In.Leg-1.,In.Boot-1.,In.Arm-1.,In.Hand-1.,In.Head-1.,In.Trunk-1.,
            In.Shape[0],In.Shape[1],In.Shape[2],In.Shape[3],In.Shape[4],In.Shape[5]};
    }
    static constexpr FChannels Above() {return {9.,9.,9.,9.,9.};}
    static FChannels Resolve(const FChannels* At)
    {
        const FChannels& Prev=At[-1]; const FChannels& Now=At[0]; const FChannels& Next=At[1];
        FChannels Out{};
        for(unsigned I=0;I<Out.size();++I){
            const double Pad=I==0?.055:.064;
            auto Positive=[Pad](double H){return std::max(Pad-H,0.);};
            const double Minimum=Positive(Now[I]);
            Out[I]=std::max(Minimum,.25*(Positive(Prev[I])+2.*Minimum+Positive(Next[I])));
        }
        // Only a narrow impulse (rolling over a shoulder or elbow) needs
        // an extended ramp. A long forearm plant retains its normal load.
        auto Lift=[&](int I){return std::max(.055-At[I][0],0.);};
        auto Impulse=[&](int I){
            const double D=2.*Lift(I)-Lift(I-1)-Lift(I+1);
            const double S=std::clamp((D-.56)/.72,0.,1.);
            return Lift(I)*S*S*(3.-2.*S);
        };
        constexpr double Share[]={0.,.852,.50,.146};
        for(int I=1;I<=3;++I)Out[0]=std::max(Out[0],Share[I]*std::max(Impulse(I),Impulse(-I)));
        const double Initial=Out[0];
        for(unsigned Iter=0;Iter<2;++Iter){
            double Brace=0.;
            for(unsigned J=1;J<5;++J){
                const double U=std::clamp((2.1-Now[J])/1.95,0.,1.);
                double Lower=U*U*(3.-2.*U)*Out[0];
                if(J<3) Lower=std::min(Lower,.19*Out[0]+.065);
                const double Shift=std::max(Out[J]-Out[0],-Lower);
                if(J<3)Brace=std::max(Brace,-Shift);
                if(Iter)Out[J]=Shift;
            }
            if(!Iter)Out[0]=Initial+.43*Brace;
        }
        return Out;
    }
};
