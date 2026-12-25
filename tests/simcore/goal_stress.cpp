// Continuous coordinates and oblique velocities including shots near the seam.
// Record minimum ball-centre-to-strand distance, not just ball travel.
#include "SimCore/SimMatchCore.cpp"
#include <random>
#include <cstdio>
#include <cassert>
using namespace YSim;
// The ray goes towards the back, so neither the open mouth nor the ground
// needs a cap. Use half-open projected edges for shared seams and foldbacks.
static bool InsideNet(Vec3 P,const FGoalNet& Net)
{
    int Crossings=0;
    auto Triangle=[&](Vec3 A,Vec3 B,Vec3 C)
    {
        if((A.Y>P.Y)==(B.Y>P.Y) && (B.Y>P.Y)==(C.Y>P.Y))return;
        if((A.Z>P.Z)==(B.Z>P.Z) && (B.Z>P.Z)==(C.Z>P.Z))return;
        auto Area=[&](Vec3 S,Vec3 T)
        {
            return (double(S.Y)-P.Y)*(double(T.Z)-P.Z)-(double(T.Y)-P.Y)*(double(S.Z)-P.Z);
        };
        const double U=Area(B,C),V=Area(C,A),W=Area(A,B);
        if((U>0 || V>0 || W>0) && (U<0 || V<0 || W<0))return;
        if(U+V+W!=0 && (A.X*U+B.X*V+C.X*W)/(U+V+W)>P.X)++Crossings;
    };
    const auto& X=Net.Points;
    for(const auto& Q:Goal::Model().Cells)
    {
        Triangle(X[Q.A],X[Q.B],X[Q.C]);
        Triangle(X[Q.A],X[Q.C],X[Q.D]);
    }
    return Crossings%2!=0;
}
int main()
{
    std::mt19937 Rng(3327);
    auto Uniform=[&](float A,float B){return std::uniform_real_distribution<float>(A,B)(Rng);};
    int Scored=0,Hit=0,Escaped=0;
    float Gap=1,Peak=0,BoardExtent=0;
    constexpr int Trials=360;
    for(int I=0;I<Trials;++I)
    {
        FSimBall Ball;
        Ball.Pos={52.12f,Uniform(-3.56f,3.56f),Uniform(.11f,2.4f)};
        Ball.Vel={Uniform(4,51),Uniform(-24,24),Uniform(-15,18)};
        if(I%4==0)Ball.Pos.Z=BallRadius;
        if(I%6==0)Ball.Pos.Y=3.38f;
        if(I%9==0)Ball.Pos.Z=2.17f;
        Ball.Spin={Uniform(-30,30),Uniform(-30,30),Uniform(-30,30)};
        FGoalNet Net;
        for(int J=0;J<78;++J)
        {
            AdvanceBall(Ball,1.f/120,.3f,0,false,&Net);
            if(!Net.End && J>17)break;
            if(!Net.End)continue;
            const auto P=Ball.Pos-Vec3{PitchHalfX,0,0};
            assert(std::isfinite(P.Len()) && std::isfinite(Ball.Vel.Len()));
            if(P.X<0)break;
            assert(std::abs(P.Y)<5.2f && P.Z<3.9f && P.Z>=BallRadius && P.X<3.9f);
            if(Net.Points.empty())continue;
            if(!InsideNet(P,Net)){++Escaped;break;}
            const auto& G=Goal::Model();
            const auto& Points=Net.Points;
            for(size_t K=0;K<Points.size();++K)
            {
                Peak=std::max(Peak,(Points[K]-G.Knots[K].Rest).Len());
                if(Points[K].Z<1.23f)BoardExtent=std::max(BoardExtent,Points[K].X);
            }
            for(const auto& C:G.Cords)
            {
                const Vec3 A=Points[C.A],D=Points[C.B]-A;
                if((P-A).Len()>.4f)continue;
                const float T=std::clamp(Goal::Dot(P-A,D)/std::max(.0000001f,Goal::Dot(D,D)),0.f,1.f);
                Gap=std::min(Gap,(A+D*T-P).Len());
            }
        }
        if(Net.End)++Scored;
        if(Net.Touched)++Hit;
    }
    printf("trials %d scored %d hit %d escaped %d min_centre_to_cord_m %.5f peak_m %.3f\n",Trials,Scored,Hit,Escaped,Gap,Peak);
    // Old Trafford: the inside face of the rear advertising board is at 56.005 m.
    const float Clearance=56.005f-PitchHalfX-BoardExtent-.006f;
    printf("min_rear_board_clearance_m %.4f\n",Clearance);
    assert(Clearance>0);
    assert(Escaped==0 && Gap>BallRadius+Goal::CordRadius-.0005f && Hit>300 && Hit<=Scored);
}
