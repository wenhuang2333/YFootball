#pragma once
// The sampled street centre lines use the Madrid project projection (OSM).
// Metres, north = X, west = Y. Keep this solver independent of the renderer.
#include <array>
#include <algorithm>
#include <cmath>
namespace MadridRoad
{
constexpr double Half=360., Loop=2.*Half, Span=42.;
constexpr double Board=29.;
inline double Phase(double Clock) {return std::fmod(Clock+8., Span);}
inline int Signal(double P) {return P<16.?0:(P<19.?1:2);}
inline double Ramp(double X){X=std::clamp(X,0.,1.);return X*X*(3.-2.*X);}
struct LaneSample {double Y,Angle;};
struct Node {double X,Y;};
template<size_t N> inline LaneSample Follow(const Node (&Line)[N],double X,double Lateral)
{
    size_t I=1;
    while(I<N-1 && Line[I].X<X) ++I;
    const auto& A=Line[I-1]; const auto& B=Line[I];
    double Slope=(B.Y-A.Y)/(B.X-A.X);
    double Y=A.Y+(X-A.X)*Slope;
    // A short parabolic easement at the sampled joins prevents snapped headings.
    if(I+1<N && B.X-X<3.)
    {
        const double Next=(Line[I+1].Y-B.Y)/(Line[I+1].X-B.X);
        double F=(3.+X-B.X)/6.;
        Y+=3.*(Next-Slope)*F*F; Slope+=(Next-Slope)*F;
    }
    if(I>1 && X-A.X<3.)
    {
        const double Previous=(A.Y-Line[I-2].Y)/(A.X-Line[I-2].X);
        double F=(3.+A.X-X)/6.;
        Y+=3.*(Slope-Previous)*F*F; Slope+=(Previous-Slope)*F;
    }
    return {Y+Lateral,std::atan(Slope)};
}
inline LaneSample At(double X,int Lane)
{
    static constexpr Node East[]={{-440,186.8},{-321.6,186.1},{-193.9,185.2},{-166.8,184.6},{-86.5,185.3},{-72,184.8},
        {-58.1,184.5},{-45.9,184.4},{114.4,182.4},{137.1,182.5},{280.4,181.6},{294.7,181.6},{353.3,182.5},{367.2,182.9}};
    static constexpr Node West[]={{-440,199.2},{-334.7,199},{-226.2,197.9},{-194,197.6},{-181,197.3},{-152.8,197.5},
        {-71,197.3},{-58.3,197.6},{-48.3,197.4},{136.5,197.5},{153.1,197.6},{280.5,195.4},{366.9,195.3}};
    static constexpr Node Service[]={{-440,176.3},{-321.5,176.1},{-210.5,175.9},{-193.9,176.1},{-163.9,175.4},
        {-86.9,175.4},{-74.8,175.6},{-45.8,175.2},{-14.6,175.2},{16.,174.18},{42.,174.18},
        {76.,174.27},{122.1,173.8},{148.4,173.8},{268.5,173.7},{296.,173.9},{362.8,173.}};
    if(Lane==6) return Follow(Service,X,0.);
    const double Shift=((Lane%3)-1)*3.29;
    return Lane<3?Follow(East,X,Shift):Follow(West,X,Shift);
}
struct Vehicle
{
    int Lane=1, Leader=-1;
    double X=0., Speed=0., Cruise=9., Accel=0., Dist=0., Advance=0., AtStop=-1.;
    double Turning=0., BendLimit=0., Brake=0., LastProbe=-1000.;
    double FromStop=-1.,DockX=Board;
    bool Served=false;
    bool Bus() const {return Lane==6;}
    int Direction() const {return Lane<3 || Bus()?1:-1;}
    double Length() const {return Bus()?12.02:4.81;}
    double Spacing(const Vehicle& B) const
    {
        double D=Direction()*(B.X-X);
        return D<0.?D+Loop:D;
    }
    double Doors() const {return AtStop<0.?0.:Ramp(AtStop/.66)*Ramp((7.-AtStop)/.89);}
};
// Each lane is ordered once at load. There is no passing on a given lane.
// Frame rate independent car following, queue clearance and transit dwell.
template<class Vehicles> void Advance(Vehicles& Fleet,double& Clock,double Dt,double Wet,double Pace)
{
    while(Dt>0.)
    {
        const double Step=std::min(Dt,.04); Dt-=Step; Clock+=Step;
        const int Light=Signal(Phase(Clock));
        for(auto& Car:Fleet)
        {
            const auto& Front=Fleet[Car.Leader];
            if(Car.FromStop>=0.) Car.FromStop+=Step;
            double Gap=Car.Spacing(Front)-.5*(Front.Length()+Car.Length()), Lead=Front.Speed;
            double Safety=1.21, MaxMove=std::max(0.,Gap-.82);
            const double Approach=Car.Direction()*((Car.Direction()>0?25.:35.)-Car.X)-.5*Car.Length();
            if(!Car.Bus() && Approach>0. && Approach<Gap &&
               (Light==2 || (Light==1 && Approach>Car.Speed*Car.Speed/(5.98-Wet))))
            {
                Gap=Approach; Lead=0.; MaxMove=std::max(0.,Gap-.09);
            }
            if(Car.Bus() && !Car.Served && Car.X<=Board+.01)
            {
                const double Distance=Board-Car.X;
                if(Distance<Gap-1.)
                {
                    MaxMove=std::min(MaxMove,std::max(0.,Distance));
                    Gap=Distance+.15; Safety=.118; Lead=0.;
                    if(Distance<=.076 && Car.Speed<.39)
                    {
                        if(Car.AtStop<0.) Car.AtStop=0.;
                        MaxMove=0.; Car.AtStop+=Step;
                        Car.FromStop=Car.AtStop;
                        Car.DockX=Car.X;
                        if(Car.AtStop>=7.) { Car.Served=true;Car.AtStop=-1.; }
                    }
                }
            }
            const double Braking=(Car.Bus()?1.63:2.35)*(1.-.23*Wet);
            const double Power=Car.Bus()?1.31:1.84;
            // Track the curvature ahead at half-metre stations. Wheel angle
            // follows the actual wheelbase. Ease into bends before the nose
            // reaches them and increase wet braking distance without lane swaps.
            if(std::abs(Car.X-Car.LastProbe)>.5)
            {
                Car.LastProbe=Car.X;
                const double L=Car.Bus()?6.56:2.907;
                const double Sign=Car.Direction();
                const double Heading=At(Car.X-.5*L*Sign,Car.Lane).Angle;
                const double FrontHeading=At(Car.X+.5*L*Sign,Car.Lane).Angle;
                const double Ahead=At(Car.X+Sign*(L+6.),Car.Lane).Angle;
                Car.Turning=FrontHeading-Heading;
                Car.BendLimit=std::max(std::abs(Car.Turning)/L,std::abs(Ahead-FrontHeading)/(6.+.5*L));
            }
            const double CurveSpeed=Car.BendLimit>.0006?std::sqrt((1.31-.43*Wet)/Car.BendLimit):100.;
            const double MaxSpeed=std::max(.25,std::min(CurveSpeed,Car.Cruise*(1.-.233*Wet)*Pace));
            const double Desired=Safety+std::max(0.,Car.Speed*(1.19+.4*Wet)
                +Car.Speed*(Car.Speed-Lead)/(2.*std::sqrt(Power*Braking)));
            const double R=Car.Speed/MaxSpeed, D=Desired/std::max(.01,Gap);
            Car.Accel=std::max(-4.7,Power*(1.-R*R*R*R-D*D));
            Car.Advance=std::clamp(Car.Speed*Step+.5*Car.Accel*Step*Step,0.,MaxMove);
            const double Pedal=std::max(Ramp((-Car.Accel-.24)/.85),1.-Ramp((Car.Speed-.14)/.53));
            Car.Brake+=std::clamp(Pedal-Car.Brake,-Step*6.,Step*12.);
        }
        for(auto& Car:Fleet)
        {
            Car.Speed=std::clamp(Car.Speed+Car.Accel*Step,0.,2.*Car.Advance/Step);
            Car.X+=Car.Direction()*Car.Advance;
            Car.Dist+=Car.Advance;
            if(Car.X>Half){Car.X-=Loop;Car.Served=false;Car.FromStop=-1.;}
            if(Car.X<-Half)Car.X+=Loop;
        }
    }
}
template<class Vehicles> bool Link(Vehicles& Fleet,int Count)
{
    for(auto& Car:Fleet)
    {
        double Shortest=Loop;
        for(int I=0;I<Count;++I)
        {
            auto& B=Fleet[I];
            if(Car.Lane==B.Lane && &Car!=&B && Car.Spacing(B)<Shortest) {Shortest=Car.Spacing(B);Car.Leader=I;}
        }
        if(Shortest==Loop || Shortest<Car.Length()+.82) return false;
    }
    return true;
}
struct Crossing {double X,Y,Velocity;};
struct Passenger {double X,Y,Z,Yaw,Distance,Speed;};
// Distances and clearances are in metres. Phase never resets at a tangent
// point. Repeated passes therefore preserve planted feet, even across a wrap.
struct Footstep {double X,Y,Yaw,Distance,Speed;};
inline double Random01(unsigned int I)
{
    unsigned int A=I*1664525u+1013904223u;
    A^=A>>16; A*=2246822519u; A^=A>>13;
    return double(A&65535u)/65535.;
}
constexpr double Pi=3.14159265358979323846;
inline Footstep LoopStep(double Distance,double Straight,double Radius,double Speed)
{
    const double Curve=Pi*Radius,Length=2.*(Straight+Curve);
    double D=std::fmod(Distance,Length);
    if(D<0.)D+=Length;
    if(D<Straight)return {D,-Radius,0.,Distance,Speed};
    if(D<Straight+Curve)
    {
        const double A=(D-Straight)/Radius;
        return {Straight+Radius*std::sin(A),-Radius*std::cos(A),A,Distance,Speed};
    }
    if(D<2.*Straight+Curve)return {2.*Straight+Curve-D,Radius,Pi,Distance,Speed};
    const double A=Pi+(D-2.*Straight-Curve)/Radius;
    return {Radius*std::sin(A),-Radius*std::cos(A),A,Distance,Speed};
}
inline Footstep PlazaWalk(int First,int Count,int J,double Elapsed,double Straight,double Radius,double Rate)
{
    const int Id=First+J,Pair=First+J/2;
    const double Pitch=2.*(Straight+Pi*Radius)/Count;
    // Common acceleration, spacing and stagger are different in each pair.
    const double Group=.049+.136*Random01(Pair+500);
    const double Stagger=(J%2?-Group:Group)+.083*(Random01(Id)-.5);
    const double Wave=.866*Elapsed+Pair*1.477;
    const double Drift=.144*std::sin(Wave)+.186*(Random01(Pair+331)-.5);
    const double Distance=Elapsed+(J+Stagger)*Pitch+Drift;
    const double V=(1.+.124704*std::cos(Wave))*std::abs(Rate);
    auto P=LoopStep(Distance,Straight,Radius,V);
    // Follow the tangent as the pair changes its lateral offset.
    const double Width=Radius<.83?.118:Radius<1.46?.213:.294;
    const double B=Id*73.7+Elapsed*.597;
    const double Side=Width*(.42*std::sin(B)+1.16*(Random01(Id+320)-.5));
    P.X-=.5*Straight+Side*std::sin(P.Yaw); P.Y+=Side*std::cos(P.Yaw);
    P.Yaw+=.251*Width*std::cos(B);
    if(Rate<0.){P.X=-P.X;P.Yaw=Pi-P.Yaw;}
    return P;
}
// Two readers per entrance, 3.18 m apart. The group slows down on approach,
// turns behind the doors and emerges from the other passage. The queue moves
// towards the exit after the final whistle, without skipping a step in view.
inline Footstep Gate(int First,int J,double Seconds,double Leaving)
{
    constexpr double Straight=1.99,Radius=1.59,Length=2.*(Straight+Pi*Radius);
    const double Mean=.889+.206*Random01(First);
    const double S=Mean*Seconds+Length*((J+.024*Random01(First+J))*.125+Random01(First+4));
    const double A=(S-1.213)*(2.*Pi/Length);
    const double P=.563*(2.*Leaving-1.);
    auto Step=LoopStep(S-P*Length/(2.*Pi)*std::sin(A),Straight,Radius,Mean*(1.-P*std::cos(A)));
    const double Side=Random01(First+10)<.5?-1.:1.;
    const double Yaw=Pi*.5+Step.Yaw;
    return {-Side*Step.Y,105.177+Step.X,Side<0.?Pi-Yaw:Yaw,Step.Distance,Step.Speed};
}
// The street-level landing begins 19.05 m south of the local origin.
// The lower landing and its return path are inside the screened passage.
inline double EntranceLevel(double X)
{
    return -.222+.013*Ramp((X-15.)/.99)-2.846*Ramp((-X-22.64)/2.47);
}
// Twelve riders belong to each physical coach. They approach on the footpath,
// wait in pairs, board through three real vestibules and stay aboard until
// that vehicle completes its loop. Use the same coordinate frame as the bus.
inline Passenger Rider(const Vehicle& Bus,int I)
{
    constexpr double NorthToWest=1.5707963267948966;
    const double Side=I/3%2==0?1.:-1.;
    const int Row=I/6;
    const double Base=I%3==0?-4.87:I%3==1?.04:4.959;
    const double Walkway=171.883-Row*.796;
    const double InBus=.288-Row*.764;
    const double Cross=174.18+InBus-Walkway;
    if(Bus.Served)
    {
        const auto Lane=At(Bus.X,6);
        const double X=Base+Side*.315;
        return {Bus.X+X*std::cos(Lane.Angle)-InBus*std::sin(Lane.Angle),
                Lane.Y+X*std::sin(Lane.Angle)+InBus*std::cos(Lane.Angle),.022,
                Lane.Angle+NorthToWest+Side*.594,Cross,0.};
    }
    const double D=std::max(0.,(Board-13.-Bus.X)*.17);
    const double Remain=D<1.?.5*D*D:D-.5;
    // Spread pairs along the pavement, then line up with the open leaves.
    // The rear queue stands to one side until the two people leaving the
    // bus clear the ramp. The second row is fully inside before door close.
    const bool Rear=I%3==0;
    const double Duration=Rear?2.242:2.68;
    const double Delay=Rear?2.642+Row*1.057:.81+Row*1.196;
    const double U=std::clamp((Bus.AtStop-Delay-(Side>0.?0.:.121))/Duration,0.,1.);
    const double Step=Ramp(U);
    const double Align=Ramp(Step*3.74);
    const double Along=Board+(Bus.X-Board)*Align;
    const double Queue=Rear?1.39+Side*.452:Side*.502;
    const double X=Along+Base+Queue*(1.-Align)+Side*.315*Align-Remain;
    // Maintain independent access lanes through the landing and between
    // shelter benches and the moving passengers along the platform edge.
    const double Fan=Ramp((X+15.)/32.);
    const double AlignBay=Ramp((X-20.1)/3.75);
    const double Path=Walkway-(1.-Fan)*1.221-.322*Fan*(1.-AlignBay);
    const double Y=Path+Step*Cross;
    const double StartAngle=.037*(1.-Fan)+.107*(1.-AlignBay)*Fan;
    const double Angle=NorthToWest*(1.-Ramp(Remain/1.24))+.594*Side*Ramp((Step-.816)/.184)+StartAngle;
    const double Height=EntranceLevel(X)+.231*Ramp((Y-172.575)/.513);
    const double Pace=Bus.Speed*.17*std::min(1.,D)+Cross*6.*U*(1.-U)/Duration;
    return {X,Y,Height,Angle,Step*Cross-Remain,Pace};
}

// Two people leave at the rear. One clock drives each transfer, including
// the stop duration, the edge of the kerb and the walk back to the entrance.
// A bus may pull away while the pedestrians are still on the pavement.
inline Passenger Alight(const Vehicle& Bus,int J)
{
    const double Initial=J?.288:-.476;
    constexpr double Base=-4.87, Lip=172.113, Speed=1.421;
    if(Bus.FromStop<0.)
    {
        if(Bus.Served) return {-26.-J,171.7,-3.068,Pi,0.,0.};
        const auto Lane=At(Bus.X,6);
        return {Bus.X+Base*std::cos(Lane.Angle)-Initial*std::sin(Lane.Angle),
            Lane.Y+Base*std::sin(Lane.Angle)+Initial*std::cos(Lane.Angle),.022,Lane.Angle-Pi*.5,0.,0.};
    }
    const double Clock=Bus.FromStop-.712-J*.734;
    const double Duration=J?1.826:1.431;
    const double U=std::clamp(Clock/Duration,0.,1.);
    const double Walk=std::max(0.,Clock-Duration+.186);
    const double Offset=Speed*(Walk<.472?.5*Walk*Walk/.472:Walk-.236);
    const double X=Bus.DockX+Base-Offset;
    const double H=174.18+Initial-Lip;
    const double Drift=.357*Ramp((16.-X)/30.);
    const double Y=174.18+Initial-H*Ramp(U)-Drift;
    const double Z=EntranceLevel(X)+.231*Ramp((Y-172.575)/.513);
    const double Turn=Ramp((Clock-Duration+.39)/.676);
    return {X,Y,Z,-.5*Pi*(1.+Turn),Offset+H*Ramp(U),
            H*6.*U*(1.-U)/Duration+Speed*std::min(1.,Walk/.472)};
}
// Walkers spill out of two refuges after the amber clearance interval. Their
// return is on the following cycle. Nothing teleports across a traffic lane.
inline Crossing Zebra(int I,double Seconds)
{
    double Clock=Seconds+8.;
    bool North=((int(std::floor(Clock/Span))+(I&1))&1)!=0;
    double T=std::fmod(Clock,Span);
    double Row=(int(std::floor(Clock/Span))&1)?2-I/4:I/4, File=(I/2)%2;
    // First out crosses all the way to the back of the opposite refuge.
    double A=177.99-(North?Row:2.-Row)*.62, B=203.16+(North?2.-Row:Row)*.65;
    double Duration=16.72;
    double Start=21.65+Row*.49+.19*File;
    double Ease=.42;
    double U=std::clamp(T-Start,0.,Duration);
    double M=std::min(U,Duration-U);
    double S=(B-A)/(Duration-Ease), D=M<Ease?.5*M*M/Ease:M-.5*Ease;
    double F=U>Duration*.5?(B-A)-S*D:S*D;
    double Side=1.-Ramp(M/1.12);
    double X=28.21+File*.89+((I&1)?2.03:0.)+.072*std::sin(I*2.37+Clock*.99)+Side*.024*Row;
    return {X,North?A+F:B-F,(North?S:-S)*std::min(1.,M/Ease)};
}
}
