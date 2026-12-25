#pragma once

#include "SimCore/Pitch.h"
#include <algorithm>
#include <vector>

namespace YSim
{
// Metres, viewed from the pitch. Both ends share one topology. The west
// instance is a half turn, including the sign of the ball's angular velocity.
namespace Goal
{
inline float Dot(Vec3 A, Vec3 B) { return A.X*B.X + A.Y*B.Y + A.Z*B.Z; }
inline Vec3 Turn(Vec3 A, int End) { return {End*A.X,End*A.Y,A.Z}; }
constexpr float PostRadius=.06f;
// The law specifies the clear opening. Tubes and the attachments run on their axes.
constexpr float PostY=GoalHalfY+PostRadius, BarZ=GoalHeightZ+PostRadius;
constexpr int Width=60, Height=20, Depth=18;
constexpr float TopDepth=1.94f, TailHeight=2.39f;
constexpr float CordRadius=.0032f;
constexpr float BallKg=.43f, KnotKg=.00135f;

struct Knot { Vec3 Rest; float Mobility; };
struct Cord { int A,B; float Length; bool Border; };
struct Cell { int A,B,C,D; };
struct Pattern
{
    std::vector<Knot> Knots;
    std::vector<Cord> Cords;
    std::vector<Cell> Cells;

    Pattern()
    {
        // Only construct the skin. At a crease the two panels actually use
        // the same indices, including the two back corners of the roof.
        constexpr int Row=Width+1, Layer=Row*(Height+1);
        std::vector<int> Id((Depth+1)*Layer,-1);
        for(int I=0;I<=Depth;++I)
        for(int J=0;J<=Width;++J)
        for(int K=0;K<=Height;++K)
        {
            if(I!=Depth && J!=0 && J!=Width && K!=Height) continue;
            const float U=float(I)/Depth,V=2.f*J/Width-1.f,W=float(K)/Height;
            const float Middle=1.f-V*V, Sag=4.f*U*(1.f-U);
            Vec3 P{U*(GoalDepthX+(TopDepth-GoalDepthX)*W + .14f*W*(1-W)*Middle),
                   V*(PostY+.035f*Sag*W),
                   W*(BarZ+U*(TailHeight-BarZ)-.04f*U*Middle-.048f*Sag)};
            const bool BackCorner=I==Depth && (J==0 || J==Width);
            const bool Pin=I==0 || K==0 || (BackCorner && K==Height);
            const bool Rim=K==Height && (I==Depth || J==0 || J==Width);
            const int N=I*Layer+K*Row+J;
            const int A=Id[N]=int(Knots.size());
            Knots.push_back({P,Pin?0.f:Rim?.4f:1.f});
            for(int D:{1,Row,Layer})
            {
                if((D==1&&!J)||(D==Row&&!K)||(D==Layer&&!I)) continue;
                const int B=Id[N-D];
                if(B<0) continue;
                const bool Border=K==0 || I==0 || (Rim && D!=Row) || (BackCorner && D==Row);
                Cords.push_back({A,B,(P-Knots[B].Rest).Len(),Border});
                for(int E:{1,Row})
                {
                    if(E>=D || (E==1&&!J) || (E==Row&&!K)) continue;
                    const int C=Id[N-E-D], F=Id[N-E];
                    if(C>=0 && F>=0) Cells.push_back({A,B,C,F});
                }
            }
        }
    }
};
inline const Pattern& Model() { static const Pattern Net; return Net; }

// Closest material point on a cell triangle, expressed in barycentric weights.
// Cell interiors seal the gaps between cords for the 22 cm ball only.
inline Vec3 Weights(Vec3 P,Vec3 A,Vec3 B,Vec3 C)
{
    const Vec3 AB=B-A, AC=C-A;
    const float U=Dot(AB,P-A),V=Dot(AC,P-A);
    if(U<=0 && V<=0) return {1,0,0};
    const float S=Dot(AB,P-B), T=Dot(AC,P-B);
    if(S>=0 && T<=S) return {0,1,0};
    const float Z=U*T-S*V;
    if(Z<=0 && U>=0 && S<=0){float K=U/std::max(1.e-12f,U-S);return {1-K,K,0};}
    const float G=Dot(AB,P-C), H=Dot(AC,P-C);
    if(H>=0 && G<=H) return {0,0,1};
    const float Y=G*V-U*H;
    if(Y<=0 && V>=0 && H<=0){float K=V/std::max(1.e-12f,V-H);return {1-K,0,K};}
    const float X=S*H-G*T;
    if(X<=0 && T>=S && G>=H){float K=(T-S)/std::max(1.e-12f,(T-S)+(G-H));return {0,1-K,K};}
    return Vec3{X,Y,Z}*(1.f/std::max(1.e-15f,X+Y+Z));
}
} // namespace Goal

// Position-based cord constraints. All state is per ball path, never global.
// Idle matches and intercepted-ball forecasts do not allocate a net.
struct FGoalNet
{
    int End=0;
    std::vector<Vec3> Points,Velocity,Previous;
    float Quiet=0;
    bool Touched=false;
    void Reset()
    {
        End=0; Touched=false; Quiet=0;
        Points.clear();Velocity.clear();Previous.clear();
    }
    void Enter(int Side)
    {
        Reset();
        End=Side;
    }
    void Wake()
    {
        const auto& Rest=Goal::Model().Knots;
        Points.reserve(Rest.size());
        for(const auto& K:Rest) Points.push_back(K.Rest);
        Velocity.resize(Rest.size()); Previous.resize(Rest.size());
    }
    void Solve(Vec3& Pos,Vec3& Vel,Vec3& Spin,float Dt)
    {
        using namespace Goal;
        Vec3 P=Turn(Pos,End)-Vec3{PitchHalfX,0,0}, V=Turn(Vel,End), Omega=Turn(Spin,End);
        constexpr float R=BallRadius+CordRadius;
        if(Points.empty())
        {
            if(P.X<0 || (P.X<TopDepth-R && std::fabs(P.Y)<PostY-R && P.Z<TailHeight-.10f-R))return;
            Wake();
        }
        const auto& G=Model();
        const int Count=int(Points.size());
        const float Air=std::exp(-11.f*Dt);
        float Peak=0;
        for(int I=0;I<Count;++I)
        {
            const auto& K=G.Knots[I];
            Previous[I]=Points[I];
            if(K.Mobility==0) continue;
            // Pre-tension about the catenary at rest, with heavier suspension cords.
            const Vec3 Pull=(K.Rest-Points[I])*(K.Mobility<1?395.f:120.f);
            Points[I]+=(Velocity[I]*Air*(Goal::Dot(K.Rest-Points[I],Velocity[I])>0 ? 1.f-55.f*Dt : 1.f)+Pull*Dt)*Dt;
        }
        // Interleave stretch and non-penetration. Move both the ball and the
        // local triangle according to their inverse masses. Slack cords buckle.
        constexpr float InvBall=KnotKg/BallKg;
        const Vec3 Free=P;
        float Load=0, Pocket=0;
        Vec3 Drag{};
        for(int Pass=0;Pass<3;++Pass)
        {
            for(const auto& L:G.Cords)
            {
                const Vec3 D=Points[L.B]-Points[L.A];
                const float D2=Dot(D,D);
                const float Limit=L.Length*(L.Border?1.f:1.073f);
                if(D2<Limit*Limit) continue;
                const float A=G.Knots[L.A].Mobility,B=G.Knots[L.B].Mobility;
                const Vec3 Correction=D*((1.f-Limit/std::sqrt(D2))/(A+B+.28f));
                Points[L.A]+=Correction*A;
                Points[L.B]+=Correction*(-B);
            }
            for(auto& Point:Points) Point.Z=std::max(0.f,Point.Z);
            auto Contact=[&](int I,int J,int K)
            {
                auto& A=Points[I]; auto& B=Points[J]; auto& C=Points[K];
                const Vec3 W=Weights(P,A,B,C);
                const Vec3 Gap=P-(A*W.X+B*W.Y+C*W.Z);
                const float D2=Dot(Gap,Gap);
                if(D2>=R*R || D2<1.e-14f)return;
                const float L=std::sqrt(D2);
                const Vec3 N=Gap*(1.f/L);
                const float X=W.X*G.Knots[I].Mobility,Y=W.Y*G.Knots[J].Mobility,Z=W.Z*G.Knots[K].Mobility;
                const float InvMass=InvBall+W.X*X+W.Y*Y+W.Z*Z;
                float Impulse=(R-L)/InvMass;
                // The turf limits how far each strand can be driven down.
                // Transfer the remaining load to the ball and the free axes.
                const float PushZ=N.Z*Impulse;
                const bool FloorA=A.Z<PushZ*X, FloorB=B.Z<PushZ*Y, FloorC=C.Z<PushZ*Z;
                if(FloorA || FloorB || FloorC)
                {
                    const float Blocked=W.X*(FloorA?X:0)+W.Y*(FloorB?Y:0)+W.Z*(FloorC?Z:0);
                    const float Travel=(FloorA?A.Z*W.X:0)+(FloorB?B.Z*W.Y:0)+(FloorC?C.Z*W.Z:0);
                    Impulse=(R-L-N.Z*Travel)/(InvMass-N.Z*N.Z*Blocked);
                }
                const Vec3 Jn=N*Impulse;
                P+=Jn*InvBall;
                A+=Jn*(-X); B+=Jn*(-Y); C+=Jn*(-Z);
                A.Z=std::max(0.f,A.Z);B.Z=std::max(0.f,B.Z);C.Z=std::max(0.f,C.Z);
                // Relative surface velocity includes the moving fabric and spin.
                const Vec3 Relative=V+Vec3::Cross(Omega,N*(-BallRadius))
                    -(Velocity[I]*W.X+Velocity[J]*W.Y+Velocity[K]*W.Z);
                const Vec3 Slip=Relative-N*Dot(Relative,N);
                const float DV=Impulse*InvBall/Dt;
                const Vec3 Friction=Slip*(-.32f*DV/std::max(1.f,Slip.Len()));
                Drag+=Friction;
                Omega+=Vec3::Cross(N,Friction)*(-1.5f/BallRadius);
                Load+=DV;
                const Vec3 Rest=G.Knots[I].Rest*W.X+G.Knots[J].Rest*W.Y+G.Knots[K].Rest*W.Z;
                Pocket=std::max(Pocket,(P-Rest).Len()-BallRadius);
            };
            // A second contact on a grounded fold can push the ball back into
            // the first. Recheck the contact manifold without retensioning the cords.
            const int Sweeps=Pass==2 && Load>0 && P.Z<R ? 3 : 1;
            for(int Sweep=0;Sweep<Sweeps;++Sweep)
            {
                for(const auto& Q:G.Cells)
                {
                    const Vec3 Diff=P-Points[Q.A];
                    if(Dot(Diff,Diff)>.42f*.42f) continue;
                    Contact(Q.A,Q.B,Q.C);
                    Contact(Q.A,Q.C,Q.D);
                }
                P.Z=std::max(BallRadius,P.Z);
            }
        }
        for(int I=0;I<Count;++I)
        {
            Points[I].Z=std::max(0.f,Points[I].Z);
            Velocity[I]=(Points[I]-Previous[I])*(1.f/Dt);
            const Vec3 Offset=Points[I]-G.Knots[I].Rest;
            Peak=std::max(Peak,Dot(Offset,Offset)+Dt*Dt*Dot(Velocity[I],Velocity[I]));
        }
        if(Load>0)
        {
            Touched=true;
            Pos=Turn(P+Vec3(PitchHalfX,0,0),End);
            // Energy lost in the many fibres rubbing over the ball increases
            // with the length of fabric drawn around it. Fade out on release.
            // Let the pocket open and travel with the ball. Near full extension
            // the taut fibres remove energy progressively, without a hard stop.
            const float Stretch=std::max(0.f,Pocket-.87f);
            const float Loss=std::min(Load,Dt*(8.5f*std::clamp(Pocket/.42f,0.f,1.f)+3900.f*Stretch*Stretch));
            Vel=Turn((V+(P-Free)*(1.f/Dt)+Drag)*std::exp(-Loss),End);
            Spin=Turn(Omega*std::exp(-1.5f*Loss),End);
        }
        Quiet=Peak<.000004f?Quiet+Dt:0;
        if(Quiet>.12f) {Points.clear(); Velocity.clear(); Previous.clear();}
    }
};
}
