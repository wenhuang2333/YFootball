#pragma once
// Linea 16, Piazza Axum. Portable C++17, Blender metres, seconds and radians.
// Keep one FTrack per simulation. AtTime is stateless and safe for replay.
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace SiroRail
{
struct FPose
{
    double X=0., Y=0., DX=0., DY=1.; // unit forward. Right is (DY,-DX)
};
struct FSample : FPose
{
    double K=0.; // signed curvature in 1/metres, positive to the left
};
struct FBogie : FPose
{
    double S=0., H=0.; // the two axles are at track chainages S +/- H
};
struct FState
{
    FPose Body;
    FBogie Front, Rear;
    double S=0., Speed=0., Door=0., Accel=0.;
};

namespace Detail
{
constexpr double Pi=3.14159265358979323846;
struct FPoint
{
    double X,Y;
    FPoint operator+(FPoint B) const { return {X+B.X,Y+B.Y}; }
    FPoint operator-(FPoint B) const { return {X-B.X,Y-B.Y}; }
    FPoint operator*(double A) const { return {X*A,Y*A}; }
    double Norm() const { return std::sqrt(X*X+Y*Y); }
    FPoint Unit() const { return *this*(1./Norm()); }
    FPoint Left() const { return {-Y,X}; }
    double Cross(FPoint B) const { return X*B.Y-Y*B.X; }
    double Dot(FPoint B) const { return X*B.X+Y*B.Y; }
};
inline FPoint World(double U,double V)
{
    const double C=std::cos(.35), S=std::sin(.35);
    return {U*C-V*S,U*S+V*C};
}
inline double Wrap(double Value,double Period)
{
    if(Value>=0. && Value<Period)return Value;
    const double R=std::fmod(Value,Period);
    return R<0. ? R+Period : R;
}
struct FArc
{
    FPoint P,D;
    double S,L,K;
    FPoint Position(double U) const
    {
        return K==0. ? P+D*U : P+D*(std::sin(K*U)/K)+D.Left()*((1.-std::cos(K*U))/K);
    }
};
// Fillet the original six-segment approaches in ss_district.py, keeping all
// tangents. A minimal arc length softens the almost collinear joints.
struct FPlan
{
    std::vector<FArc> Arcs;
    FPoint P={-156.,-39.}, D={0.,1.};
    double Length=0., ReturnStart=0., ReturnEnd=0.;
    void LineTo(FPoint Q)
    {
        const double L=(Q-P).Norm();
        D=(Q-P)*(1./L);
        Arcs.push_back({P,D,Length,L,0.});
        Length+=L;
        P=Q;
    }
    void Turn(double Angle,double Radius=24.)
    {
        const double L=std::abs(Angle)*Radius;
        Arcs.push_back({P,D,Length,L,Angle/L});
        P=Arcs.back().Position(L);
        D=D*std::cos(Angle)+D.Left()*std::sin(Angle);
        Length+=L;
    }
    void Approach(const std::array<FPoint,7>& Corners)
    {
        for(std::size_t I=1;I+1<Corners.size();++I)
        {
            const FPoint A=(Corners[I]-Corners[I-1]).Unit(), B=(Corners[I+1]-Corners[I]).Unit();
            const double Angle=std::atan2(A.Cross(B),A.Dot(B));
            const double Radius=std::max(24.,5./std::abs(Angle));
            LineTo(Corners[I]-A*(Radius*std::tan(.5*std::abs(Angle))));
            Turn(Angle,Radius);
        }
        LineTo(Corners.back());
    }
    FPlan()
    {
        LineTo({-156.,-23.});
        Turn(Pi);
        Approach({{{-204.,-23.},{-204.,-54.},{-198.,-102.},{-193.,-118.},
                   {-169.,-159.},World(-235.,-174.),World(-235.,-650.)}});
        ReturnStart=Length;
        // On the city grid, fan from u=-235 to -256, turn under v=-689.686,
        // then from u=-208 back to -229. No reversal, side shift or teleport.
        const double A=std::acos(1.-21./48.);
        Turn(-A);Turn(A);Turn(Pi);Turn(A);Turn(-A);
        ReturnEnd=Length;
        Approach({{World(-229.,-650.),World(-229.,-174.),{-163.,-159.},
                   {-167.,-118.},{-162.,-102.},{-156.,-54.},{-156.,-39.}}});
    }
};

// A periodic uniform cubic B-spline over the fillets removes jumps in
// curvature. Invert physical arc length on each span, not the spline parameter.
struct FCubic
{
    FPoint A,B,C,D;
    double S,L;
    FPoint Position(double T) const { return ((A*T+B)*T+C)*T+D; }
    FPoint Velocity(double T) const { return (A*(3.*T)+B*2.)*T+C; }
    double LengthTo(double T) const
    {
        const double M=.5*T,H=M*.77459666924148337704;
        return T*(5.*(Velocity(M-H).Norm()+Velocity(M+H).Norm())+8.*Velocity(M).Norm())/18.;
    }
    double Parameter(double DS) const
    {
        double T=DS/L;
        for(int I=0;I<2;++I)T+=(DS-LengthTo(T))/Velocity(T).Norm();
        return T;
    }
};

// Quintic speed transitions. Both acceleration and jerk vanish at either end.
inline double Ease(double T)
{
    T=std::clamp(T,0.,1.);
    return T*T*T*(10.+T*(6.*T-15.));
}
struct FRun
{
    double T0,T1,S0,S1,V0,V1;
    double Distance(double U) const
    {
        return S0+(T1-T0)*U*(V0+(V1-V0)*U*U*U*(2.5+U*(U-3.)));
    }
};
} // namespace Detail

class FTrack
{
    using FPoint=Detail::FPoint;
    std::vector<Detail::FCubic> Pieces;
    std::vector<Detail::FRun> Runs;
    double Total=0., EndTime=0., SouthIn=0., SouthOut=0.;
    void RunTo(double End,double Speed)
    {
        const double Start=Runs.empty() ? 0. : Runs.back().S1;
        const double Prev=Runs.empty() ? 0. : Runs.back().V1;
        const double Until=EndTime+2.*(End-Start)/(Prev+Speed);
        Runs.push_back({EndTime,Until,Start,End,Prev,Speed});
        EndTime=Until;
    }
    void Straight(double Start,double End)
    {
        RunTo(Start+121.,10.9);
        RunTo(End-115.,10.9);
        RunTo(End,4.12);
    }
    const Detail::FCubic& Locate(double& S) const
    {
        S=Detail::Wrap(S,Total);
        auto I=std::size_t(S*double(Pieces.size())/Total);
        if(I>=Pieces.size())I=Pieces.size()-1;
        while(I && S<Pieces[I].S)--I;
        while(I+1<Pieces.size() && S>=Pieces[I+1].S)++I;
        return Pieces[I];
    }
    FPoint Point(double S) const
    {
        const auto& C=Locate(S);
        return C.Position(C.Parameter(S-C.S));
    }
    // Solve for fixed Euclidean axle spacing. The centre of a truck is the
    // chord midpoint, slightly inside a curve, not a point on the rail.
    FBogie Bogie(double S,double Wheelbase) const
    {
        double H=.5*Wheelbase;
        for(int I=0;;++I)
        {
            const FPoint F=Point(S+H), R=Point(S-H);
            const double Delta=(F-R).Norm()-Wheelbase;
            if(std::abs(Delta)<1.e-11 || I==5)
            {
                const FPoint Mid=(F+R)*.5, D=(F-R).Unit();
                return {{Mid.X,Mid.Y,D.X,D.Y},S,H};
            }
            H-=.5*Delta;
        }
    }
public:
    static constexpr double StopSeconds=13.;
    FTrack()
    {
        const Detail::FPlan Plan;
        const auto N=std::size_t(std::ceil(Plan.Length/1.45));
        std::vector<FPoint> Points;
        Points.reserve(N);
        auto J=Plan.Arcs.begin();
        for(std::size_t I=0;I<N;++I)
        {
            const double S=Plan.Length*double(I)/double(N);
            while(S>J->S+J->L)++J;
            Points.push_back(J->Position(S-J->S));
        }
        Pieces.reserve(N);
        for(std::size_t I=0;I<N;++I)
        {
            const FPoint P=Points[(I+N-1)%N], Q=Points[I], R=Points[(I+1)%N], U=Points[(I+2)%N];
            auto& C=Pieces.emplace_back(Detail::FCubic{(U-P+(Q-R)*3.)*(1./6.),
                (P+R-Q*2.)*.5,(R-P)*.5,(P+Q*4.+R)*(1./6.),Total,0.});
            C.L=C.LengthTo(1.);
            Total+=C.L;
        }
        const auto Station=[&](double S)
        {
            const double I=S*double(N)/Plan.Length;
            const auto& C=Pieces[std::size_t(I)];
            return C.S+C.LengthTo(I-std::floor(I));
        };
        SouthIn=Station(Plan.ReturnStart);
        SouthOut=Station(Plan.ReturnEnd);
        EndTime=StopSeconds;
        // Slow through the platforms, road junctions and the two turnbacks.
        // Accelerate only once the last axle has cleared the approach curve.
        RunTo(17.,4.00);RunTo(99.,4.00);
        RunTo(116.,4.98);RunTo(143.,4.98);RunTo(162.,4.12);
        RunTo(247.,4.12);RunTo(274.,6.15);RunTo(282.,6.15);RunTo(309.,4.12);
        RunTo(SouthIn-462.,4.12);
        Straight(SouthIn-462.,SouthIn-9.);
        RunTo(SouthOut+9.,4.12);
        Straight(SouthOut+9.,SouthOut+462.);
        RunTo(SouthOut+489.,4.12);RunTo(SouthOut+535.,7.35);
        RunTo(Total-140.,7.35);RunTo(Total-94.,4.12);
        RunTo(Total-54.,4.12);RunTo(Total-39.,5.05);
        RunTo(Total-27.,5.05);RunTo(Total,0.);
    }
    double Length() const { return Total; }
    double Period() const { return EndTime; }
    double LoopBegin() const { return SouthIn; }
    double LoopEnd() const { return SouthOut; }
    FSample AtDistance(double S) const
    {
        const auto& C=Locate(S);
        const double T=C.Parameter(S-C.S);
        const FPoint P=C.Position(T), V=C.Velocity(T), D=V.Unit();
        const double K=D.Cross(C.A*(6.*T)+C.B*2.)/V.Dot(V);
        return {{P.X,P.Y,D.X,D.Y},K};
    }
    // First arrival in this cycle. Zero is arrival, not departure.
    double TimeAtDistance(double S) const
    {
        if(S<=0.)return 0.;
        if(S>=Total)return EndTime;
        for(const auto& Run:Runs)if(S<=Run.S1)
        {
            double A=0., B=1.;
            for(int I=0;I<48;++I)
            {
                const double M=(A+B)*.5;
                if(Run.Distance(M)<S)A=M;
                else B=M;
            }
            return Run.T0+.5*(A+B)*(Run.T1-Run.T0);
        }
        return EndTime;
    }
    FState AtTime(double Seconds,double HalfPivot=3.78,double Wheelbase=1.625) const
    {
        const double T=Detail::Wrap(Seconds,EndTime);
        FState V;
        V.Door=Detail::Ease(T-.4)*Detail::Ease(StopSeconds-.4-T);
        if(T>StopSeconds)
        {
            for(const auto& Run:Runs)if(T<=Run.T1)
            {
                const double U=(T-Run.T0)/(Run.T1-Run.T0);
                V.S=std::clamp(Run.Distance(U),0.,Total);
                V.Speed=Run.V0+(Run.V1-Run.V0)*Detail::Ease(U);
                V.Accel=(Run.V1-Run.V0)*30.*U*U*(1.-U)*(1.-U)/(Run.T1-Run.T0);
                break;
            }
        }
        // Keep the body rigid as well. The arc between its trucks is longer
        // than the distance between their pivots on a tight curve.
        HalfPivot=std::clamp(HalfPivot,1.,6.);
        Wheelbase=std::clamp(Wheelbase,.5,3.);
        double H=HalfPivot;
        for(int I=0;;++I)
        {
            V.Front=Bogie(V.S+H,Wheelbase);
            V.Rear=Bogie(V.S-H,Wheelbase);
            const FPoint F={V.Front.X,V.Front.Y},R={V.Rear.X,V.Rear.Y};
            const double Delta=(F-R).Norm()-2.*HalfPivot;
            if(std::abs(Delta)<1.e-10 || I==8)
            {
                const FPoint Mid=(F+R)*.5, D=(F-R).Unit();
                V.Body={Mid.X,Mid.Y,D.X,D.Y};
                break;
            }
            H-=.5*Delta;
        }
        return V;
    }
};
} // namespace SiroRail
