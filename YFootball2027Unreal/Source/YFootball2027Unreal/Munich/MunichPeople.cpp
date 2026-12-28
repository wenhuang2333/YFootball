#include "Munich/MunichPeople.h"
#include "Munich/MunichMetro.h"
#include "EngineUtils.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

// Begin portable route geometry. Coordinates match ma_district.py in metres.
// The route test extracts this same implementation, without an editor process.
namespace MunichWalking
{
constexpr double Tau=6.283185307179586;
constexpr int Styles=8;
constexpr int Tiers=2;
constexpr int Channels=6;
enum class Area { Esplanade, Ring, Gallery, Metro, Bridge, StationWalk };
struct Point
{
    double X=0.,Y=0.,Z=0.;
    Point operator+(Point B)const{return {X+B.X,Y+B.Y,Z+B.Z};}
    Point operator-(Point B)const{return {X-B.X,Y-B.Y,Z-B.Z};}
    Point operator*(double T)const{return {X*T,Y*T,Z*T};}
    double Size()const{return std::sqrt(X*X+Y*Y+Z*Z);}
    double XY()const{return std::sqrt(X*X+Y*Y);}
    Point Horizontal()const
    {
        double D=std::max(.000001,XY());
        return {X/D,Y/D,0.};
    }
    Point Left()const{return {-Y,X,0.};}
};
static Point Local(double X,double Y,double Angle,double U,double V,double Z)
{
    return {X+std::cos(Angle)*U-std::sin(Angle)*V,Y+std::sin(Angle)*U+std::cos(Angle)*V,Z};
}
static double Wrap(double D,double Len){return D-std::floor(D/Len)*Len;}
static double Unit(std::uint32_t I)
{
    I^=I>>16; I*=0x7feb352dU; I^=I>>15; I*=0x846ca68bU; I^=I>>16;
    return double(I>>8)/16777216.;
}
struct Sample
{
    Point P,Tangent;
};
struct Route
{
    Area Zone;
    int Index;
    double Speed,Spacing;
    bool Pairs,Sheltered;
    std::vector<Point> Knots;
    std::vector<double> Lengths;
    double Len=0.;
    Route(Area Where,int Id,double Pace,double Gap,bool WithFriend,bool Dry)
        :Zone(Where),Index(Id),Speed(Pace),Spacing(Gap),Pairs(WithFriend),Sheltered(Dry){}
    void Append(Point P)
    {
        if(!Knots.empty())
        {
            double D=(P-Knots.back()).Size();
            if(D<.0001)return;
            Len+=D;
        }
        Knots.push_back(P); Lengths.push_back(Len);
    }
    void Close(){Append(Knots.front());}
    // The walking rhythm is driven by cumulative arc length. Distinct tangents
    // at the seams are interpolated across adjacent segments to avoid yaw snaps.
    Sample At(double Distance) const
    {
        const double U=Wrap(Distance,Len);
        const int N=int(Knots.size())-1;
        const int J=std::clamp(int(std::upper_bound(Lengths.begin(),Lengths.end(),U)-Lengths.begin()),1,N);
        const int I=J-1;
        const double T=(U-Lengths[I])/(Lengths[J]-Lengths[I]);
        const Point A=Knots[I],B=Knots[J];
        const Point Forward=(B-A).Horizontal();
        Point D=Forward;
        if(T<.5)D=D+(A-Knots[I?I-1:N-1]).Horizontal()*(1.-2.*T);
        else D=D+(Knots[J<N?J+1:1]-B).Horizontal()*(2.*T-1.);
        return {A+(B-A)*T,D.Horizontal()};
    }
    // A closed two-way route avoids spawning in sight or teleporting at an end.
    void ReturnLoop(const std::vector<Point>& Spine,double Radius)
    {
        std::vector<Point> Units;
        for(int J=0;J<int(Spine.size());++J)
            Units.push_back((Spine[std::min(int(Spine.size())-1,J+1)]-Spine[std::max(0,J-1)]).Horizontal());
        for(int Dir:{1,-1})
        {
            for(int J=0;J<int(Spine.size());++J)
            {
                const int I=Dir>0?J:int(Spine.size())-1-J;
                Append(Spine[I]+Units[I].Left()*(Radius*Dir));
            }
            const int End=Dir>0?int(Spine.size())-1:0;
            const Point D=Units[End]*Dir;
            for(int J=1;J<24;++J)
            {
                const double A=J*Tau/48.;
                Append(Spine[End]+(D.Left()*std::cos(A)+D*std::sin(A))*Radius);
            }
        }
        Close();
    }
};
static double Line(int K,double U)
{
    return 23.*K+std::sin(U*.026+K*.9)*11.+std::sin(U*.039-K)*7.;
}
static Point Deck(int K,double U)
{
    return Local(-191.,69.,2.535,U,Line(K,U),3.82+.015*(K+2)+.005);
}
static Point Radial(double W,double A,double H)
{
    const double X=std::cos(A),Y=std::sin(A);
    const double Scale=std::pow(std::pow(std::abs(X),3.2)+std::pow(std::abs(Y),3.2),-1./3.2);
    return {(128.+W)*Scale*X,(112.5+W)*Scale*Y,H};
}

static std::vector<Route> Plan()
{
    std::vector<Route> Paths;
    for(int K=0;K<3;++K)
    {
        Route R(Area::Esplanade,K,1.23+.088*K,4.62+.38*K,true,false);
        // Portals alternate with the security gates; no walking through bars.
        // The two service cores on the third path occupy its centre, so that
        // route turns back in the forecourt of the first lift lobby.
        std::vector<Point> Spine;
        const double Y=62.-28.*K;
        for(int I=0;I<66;++I)Spine.push_back({-139.-.5*I,Y,3.805});
        const Point A=Spine.back(),B=Deck(K,0.);
        const double Len=(B-A).Size();
        const Point H=A+Point{-1.,0.,0.}*(.42*Len);
        const Point Q=B-(Deck(K,.02)-B).Horizontal()*(.36*Len);
        for(int I=1;I<80;++I)
        {
            const double U=I/80.,V=1.-U;
            Point P=A*(V*V*V)+H*(3.*U*V*V)+Q*(3.*U*U*V)+B*(U*U*U);
            P.Z=3.805+(B.Z-3.805)*std::clamp((U-.94)/.06,0.,1.);
            Spine.push_back(P);
        }
        for(int I=0;I<=(K==2?109:1076);++I)Spine.push_back(Deck(K,.5*I));
        R.ReturnLoop(Spine,1.68);
        Paths.push_back(std::move(R));
    }
    for(int I=0;I<4;++I)
    {
        const bool Interior=I==3;
        Route R(Interior?Area::Gallery:Area::Ring,I,Interior?.92:1.08+.096*I,
                Interior?9.7:6.23+.34*I,!Interior,Interior || I==0);
        const double W=Interior?-22.64:-4.77+5.38*I;
        for(int J=0;J<1320;++J)R.Append(Radial(W,(I%2?-1.:1.)*Tau*J/1320.,Interior?3.809:3.804));
        R.Close();
        Paths.push_back(std::move(R));
    }
    for(int S:{-1,1})
    {
        Route R(Area::Metro,S,.99+.063*S,5.47,false,true);
        std::vector<Point> Spine;
        for(int I=0;I<=280;++I)Spine.push_back(Local(-584.,781.,2.522,-64.+I*.5,S*9.,-.691));
        R.ReturnLoop(Spine,1.514);
        Paths.push_back(std::move(R));
    }
    // Level bridge. Route passes between the support posts at y=0 and ±3.
    Route R(Area::Bridge,0,1.25,4.15,false,false);
    std::vector<Point> Spine;
    for(int I=0;I<=130;++I)Spine.push_back({144.+.5*I,0.,3.804});
    R.ReturnLoop(Spine,1.5);
    Paths.push_back(std::move(R));
    // The elevated, railed connection between the U6 concourse and the deck.
    // Set the two bends back from the handrails using a quadratic easing arc.
    Route Link(Area::StationWalk,0,1.32,4.28,false,false);
    Spine.clear();
    const Point Stops[4]={Local(-191.,69.,2.535,543.,0.,3.825),
        {-692.,477.,3.825},{-585.,616.,3.825},{-509.,722.,3.825}};
    Point P=Stops[0]+(Stops[1]-Stops[0]).Horizontal()*5.;
    auto Straight=[&](Point End)
    {
        const int N=std::max(1,int((End-P).Size()*2.));
        for(int J=0;J<N;++J)Spine.push_back(P+(End-P)*(double(J)/N));
        P=End;
    };
    for(int I=1;I<=2;++I)
    {
        const Point A=Stops[I]-(Stops[I]-Stops[I-1]).Horizontal()*6.74;
        const Point B=Stops[I]+(Stops[I+1]-Stops[I]).Horizontal()*6.74;
        Straight(A);
        for(int J=0;J<36;++J)
        {
            const double T=J/36.,U=1.-T;
            Spine.push_back(A*(U*U)+Stops[I]*(2.*U*T)+B*(T*T));
        }
        P=B;
    }
    Straight(Stops[3]-(Stops[3]-Stops[2]).Horizontal()*3.3);
    Link.ReturnLoop(Spine,1.12);
    Paths.push_back(std::move(Link));
    // Side paths serve the parking lobbies. The outermost paths break at
    // the lift cores. Keep a clear turning circle before each glazed wall.
    auto ParkingWalk=[&](int K,double First,double Last,double Spacing,bool Pairs)
    {
        Route Side(Area::Esplanade,K,1.17+.054*K,Spacing,Pairs,false);
        std::vector<Point> Segment;
        for(double U=First;U<=Last;U+=.5)Segment.push_back(Deck(K,U));
        Side.ReturnLoop(Segment,1.54);
        Paths.push_back(std::move(Side));
    };
    ParkingWalk(-1,10.,534.,7.8,true);
    ParkingWalk(-2,11.,184.,8.5,true);
    ParkingWalk(2,77.,184.,7.34,false);
    return Paths;
}
struct Visitor
{
    int Trail=0,Style=0;
    double Origin=0.,Offset=0.,Shift=0.,Scale=1.,Dye=0.,Phase=0.,Threshold=0.,Cover=0.;
    Point Waiting,Facing;
};
static std::vector<Visitor> CastWalkers(const std::vector<Route>& Routes)
{
    std::vector<Visitor> Result;
    std::uint32_t Seed=3917;
    auto Draw=[&](){return Unit(++Seed);};
    auto Dress=[&](Visitor& V)
    {
        V.Style=int(Draw()*6.);
        V.Dye=Draw();
        V.Phase=Draw();
        const double Size=Draw();
        V.Scale=.882+.163*Size;
        // Youth kits carry smaller proportions most often beside a companion.
        // Keep an identical random sequence across density and weather changes.
        if(V.Style==2 && V.Offset!=0.)V.Scale=.739+.112*Size;
        if(V.Style==3)V.Scale=.845+.128*Size;
        if(V.Style==5)V.Scale=.886+.109*Size;
        V.Cover=Draw();
    };
    for(int R=0;R<int(Routes.size());++R)
    {
        const Route& Path=Routes[R];
        const int Count=int(Path.Len/Path.Spacing);
        const double Step=Path.Len/Count;
        for(int I=0;I<Count;++I)
        {
            Visitor V;V.Trail=R;
            V.Origin=Step*(I+.36+.196*(2.*Draw()-1.));
            V.Threshold=Draw();
            const bool Pair=Path.Pairs && Draw()<.44;
            V.Offset=Pair?-.52:0.;
            V.Shift=(2.*Draw()-1.)*(Path.Zone==Area::Metro?.098:.194);
            Dress(V);Result.push_back(V);
            if(Pair)
            {
                const int Other=V.Style;
                V.Origin+=(2.*Draw()-1.)*.37;
                V.Offset=.52;
                Dress(V);
                if(V.Style==Other)
                {
                    V.Style=(Other+1)%6;
                    if(Other==2)V.Scale+=.126;
                }
                Result.push_back(V);
            }
        }
    }
    // Small groups chat by the security lanes and face the ticket desks.
    // Keep the centre lanes clear, even at maximum density in the rain.
    for(double Y:{-8.,20.,48.,76.})
    {
        for(int Queue=-3;Queue<=3;++Queue)
        {
            for(int I=0;I<4;++I)
            {
                Visitor V;V.Trail=-1;V.Threshold=Draw();Dress(V);
                V.Waiting={-171.7-2.12*I+.43*std::sin(Queue)+.47*Draw(),
                           Y+Queue*2.21+.67*(Draw()-.5)+.22*std::cos(I*.78),3.805};
                const double A=(Draw()-.5)*1.08+((I==2 && Queue%2)?1.3:0.);
                V.Facing={std::cos(A),std::sin(A),0.};
                Result.push_back(V);
            }
        }
    }
    for(int S:{1,-1})
    {
        for(int I=0;I<13;++I)
        {
            Visitor V;V.Trail=-2;V.Threshold=Draw();Dress(V);
            V.Waiting=Radial(-21.37+.18*std::cos(I*3.641),(S>0?0.:Tau*.5)+(I-6)*.022+.0041*std::sin(I*1.66),3.809);
            V.Facing=Point{double(S),.41*std::sin(I*1.19),0.}.Horizontal();
            Result.push_back(V);
        }
    }
    // Opposite U6 platform. Sheltered waiting passengers are separate from
    // the circulating pedestrians and never approach the unused track.
    for(int I=0;I<14;++I)
    {
        Visitor V;V.Trail=-2;V.Threshold=Draw();Dress(V);
        V.Waiting=Local(-584.,781.,2.522,-51.+7.42*I+.52*Draw(),-11.421,-.691);
        const double A=2.522-Tau*.25+.34*(Draw()-.5);
        V.Facing={std::cos(A),std::sin(A),0.};
        Result.push_back(V);
    }
    return Result;
}

struct Pose
{
    Point Position,Heading;
    double Stride,Glance,Energy;
};
static Pose Locate(const Visitor& V,const std::vector<Route>& Routes,double Time,double Rate,bool Depart,bool Umbrellas)
{
    if(V.Trail<0)
    {
        const double U=Time*(.17+.08*V.Dye)+V.Phase*Tau;
        const double A=.107*std::sin(U);
        const double Dir=(V.Trail==-1 && Depart)?-1.:1.;
        const Point Facing=(V.Facing*std::cos(A)+V.Facing.Left()*std::sin(A))*Dir;
        return {V.Waiting+Facing*.041*std::sin(U*.93),Facing,V.Phase,.37*std::sin(U*1.87),0.};
    }
    const Route& R=Routes[V.Trail];
    const double Dir=Depart?-1.:1.;
    const double Travel=Time*R.Speed*Rate;
    // A group shares its speed modulation and headway. Derivative remains
    // positive, and phase uses integrated displacement including the modulation.
    auto Progress=[&](double X){return X+.72*std::sin(.101*X+R.Index*.31);};
    const double Motion=Progress(V.Origin+Dir*Travel);
    Sample P=R.At(Motion);
    double Shift=V.Offset*(Umbrellas?1.418:1.)+V.Shift;
    Shift+=(R.Zone==Area::Metro?.046:.104)*std::sin(.13*Motion+V.Dye*Tau);
    if(R.Zone==Area::StationWalk)Shift*=.38;
    if(R.Zone==Area::Esplanade)
    {
        // Both directions close ranks through the 5.6 m gaps separating
        // security gates. Ease lateral motion before reaching the turnstile.
        const double T=std::clamp((9.-std::abs(P.P.X+164.))/5.,0.,1.);
        const double Target=V.Offset*(Umbrellas?1.321:1.)-.374;
        Shift+=(Target-Shift)*(T*T*(3.-2.*T));
    }
    const Point Foot=P.P+P.Tangent.Left()*Shift;
    const double Phase=Wrap(V.Phase+Dir*(Motion-Progress(V.Origin))/(1.32*V.Scale),1.);
    return {Foot,P.Tangent*Dir,Phase,.26*std::sin(V.Dye*Tau+Time*.83)+.12*std::cos(Time*.361+V.Origin),1.};
}
// The six doors nearest the review camera and the remaining twelve use the
// same absolute train clock. Never integrate the weather-dependent walk clock
// into a vehicle attachment. check_ma_exchange compares this pure function
// against MunichTransit::Sample itself, including the two reversals.
struct Shuttle
{
    double Offset,Phase;
};
static Shuttle Service(double Clock)
{
    constexpr double A=1.021,Ramp=11.,Cruise=5.,Ride=2.*Ramp+Cruise,Wait=12.,Stop=20.;
    constexpr double Reach=A*Ramp*(Ramp+Cruise),Half=Wait+2.*Ride+Stop;
    const double T=Wrap(Clock-8.,2.*Half),U=Wrap(T,Half);
    const double Sign=T<Half?1.:-1.;
    if(U<Stop)return {0.,T};
    const double V=U-Stop;
    if(V>=Ride && V<Ride+Wait)return {Reach*Sign,T};
    const double R=V>=Ride+Wait?2.*Ride+Wait-V:V;
    const double K=std::min(R,Ride-R);
    const double D=K<Ramp?A*.5*K*K:A*Ramp*(K-Ramp*.5);
    return {Sign*(R<Ride*.5?D:Reach-D),T};
}
struct Exchange
{
    Visitor Person;
    int Door,Party;
    double X,Side,Exit,Enter,Speed,WaitX,Move;
};
static std::vector<Exchange> TransferList()
{
    std::vector<Exchange> Result;
    constexpr double Cars[]={-47.55,-28.2,-9.4,9.4,28.2,47.55};
    for(int Door=0;Door<18;++Door)
    {
        const int Car=Door/3;
        const double Bay=5.85*(Door%3-1)-((Car==0 || Car==5)?.47:0.);
        const double X=Cars[Car]+(Car==0?-Bay:Bay);
        for(int Party=0;Party<2;++Party)
        {
            std::uint32_t Seed=87024+Door*53+Party*19;
            auto Draw=[&](){return Unit(++Seed);};
            Visitor V;V.Style=int(6.*Draw());V.Dye=Draw();V.Phase=Draw();
            V.Scale=V.Style==2?.765:V.Style==1?.863+.027*Draw():.86+.061*Draw();
            V.Threshold=Door==8?.021:.85*Unit(3923+Door);
            V.Cover=1.;
            const bool Main=Door==8;
            Result.push_back({V,Door,Party,X,Door%2?1.:-1.,
                Main?2.68:2.64+2.21*Draw(),Main?10.12:8.78+3.17*Draw(),
                Main?1.02:.96+.193*Draw(),Main?2.14:1.82+.51*Draw(),23.+45.*Draw()});
        }
    }
    return Result;
}
static double Ease(double A,double B,double T)
{
    const double F=std::clamp((T-A)/(B-A),0.,1.);
    return F*F*(3.-2.*F);
}
struct TransferPose
{
    Pose Walk;
    double X,Y;
    bool Boarding,Alighting,Doorway,OnTrain;
};
static TransferPose TransferAt(const Exchange& Rider,const Shuttle& Train)
{
    constexpr double Hold=5.278,StartTurn=6.164,Radius=.452,Lane=StartTurn+Radius;
    const double U=Wrap(Train.Phase-Rider.Party*86.,172.);
    const double Side=Rider.Side;
    const double Straight=StartTurn-Hold,Arc=Radius*Tau*.25;
    const double Length=Straight+Arc+(Rider.WaitX-Radius);
    const double V=Rider.Speed,Accel=.41;
    const double Duration=Length/V+Accel;
    const double Exit=Rider.Exit,Enter=86.+Rider.Enter;
    const double Across=2.*Rider.WaitX/V+Accel;
    const bool Out=U>=Exit && U<Exit+Duration;
    const bool In=U>=Enter && U<Enter+Duration;
    double X=0.,Y=Hold,Az=Tau*.25,Speed=0.,Distance=0.;
    auto Motion=[&](double Time,double Span)
    {
        const double T=std::clamp(Time,0.,Span);
        const double A=std::min(T,Span-T);
        Speed=std::min(1.,A/Accel);
        const double D=V*(A<Accel?.5*A*A/Accel:A-.5*Accel);
        return T<.5*Span?D:V*(Span-Accel)-D;
    };
    if(Out || In)
    {
        const double D=Motion(U-(Out?Exit:Enter),Duration);
        const double S=Out?D:Length-D;
        const double Turn=std::clamp((S-Straight)/Radius,0.,Tau*.25);
        const double Sign=Out?Side:-Side;
        Y=Hold+std::min(S,Straight)+Radius*std::sin(Turn);
        X=Sign*(Radius*(1.-std::cos(Turn))+std::max(0.,S-Straight-Arc));
        Az=Tau*.25-Sign*Turn+(In?Tau*.5:0.);
        // Align double support on opposite sides of the 15 cm horizontal gap.
        Distance=(Out?1.:-1.)*(S-(5.895-Hold));
    }
    else if(U>=Exit+Duration && U<Enter)
    {
        const double T=U-Rider.Move;
        const double D=Motion(T,Across);
        X=Side*(Rider.WaitX-D);Y=Lane;
        const double SignAngle=Side>0.?0.:Tau*.5;
        const double InAngle=Side>0.?Tau*.5:0.;
        const double Watch=Tau*.75+.23*std::sin(U*.63+Rider.Person.Phase*Tau);
        auto Turn=[&](double A,double B,double F){return A+std::atan2(std::sin(B-A),std::cos(B-A))*F;};
        if(T<0.)Az=Turn(Turn(SignAngle,Watch,Ease(Exit+Duration,Exit+Duration+1.06,U)),InAngle,Ease(-1.,0.,T));
        else Az=Turn(Turn(InAngle,Watch,Ease(Across,Across+1.,T)),SignAngle,Ease(Enter-1.,Enter,U));
        Distance=D;
    }
    else
    {
        X=Train.Offset;
        if(U>Enter)Az=Tau*(.75+.5*Ease(108.,110.6,U));
    }
    const double Phase=Wrap(.019+Distance/(1.32*Rider.Person.Scale),1.);
    const double Z=-1.644+.953+.046*Ease(6.44,6.18,Y)-.011*Ease(5.61,5.38,Y);
    const Point P=Local(-584.,781.,2.522,Rider.X+X,Y,Z);
    const Point Heading={std::cos(Az+2.522),std::sin(Az+2.522),0.};
    const double Glance=.187*std::sin(U*Tau*21./172.+Rider.Person.Phase*Tau);
    return {{P,Heading,Phase,Glance,Speed},Rider.X+X,Y,In,Out,Y>5.47 && Y<6.17,Y<=5.47};
}
} // End portable route geometry.

struct FMunichPeopleFlow
{
    std::vector<MunichWalking::Route> Paths=MunichWalking::Plan();
    std::vector<MunichWalking::Visitor> People=MunichWalking::CastWalkers(Paths);
    std::vector<MunichWalking::Exchange> Transfers=MunichWalking::TransferList();
    TWeakObjectPtr<AMunichMetro> Metro;
    double NextSearch=-1.;
    struct FGroup
    {
        TArray<FTransform> Transforms;
        TArray<float> Custom;
    };
    FGroup Groups[MunichWalking::Styles*MunichWalking::Tiers];
    double LastTime=-1.,Clock=0.;
    int32 LastWeather=-1;
    float LastWind=-1.f;
};

bool AMunichPeople::PrepareFigures()
{
    using namespace MunichWalking;
    if(!GetWorld() || !WalkingFabric || !DistantFabric ||
       NearFigures.Num()!=Styles || StreetFigures.Num()!=Styles)return false;
    const bool bReady=Flow.IsValid() && Fabrics.Num()==Tiers && ClothingGroups.Num()==Styles*Tiers
        && IsValid(Fabrics[0]) && IsValid(Fabrics[1])
        && !ClothingGroups.ContainsByPredicate([](const TObjectPtr<UInstancedStaticMeshComponent>& Entry){
            return !IsValid(Entry) || !Entry->IsRegistered();
        });
    if(bReady)return true;
    for(int I=0;I<Styles;++I)
        if(!IsValid(NearFigures[I]) || !IsValid(StreetFigures[I]))return false;
    for(auto& Entry:ClothingGroups)if(IsValid(Entry))Entry->DestroyComponent();
    ClothingGroups.Reset();
    Fabrics.Reset();
    Flow=MakeShared<FMunichPeopleFlow>();
    for(int T=0;T<Tiers;++T)
    {
        auto* Fabric=UMaterialInstanceDynamic::Create(T==0?WalkingFabric.Get():DistantFabric.Get(),this);
        Fabric->SetFlags(RF_Transient);
        Fabrics.Add(Fabric);
        for(int I=0;I<Styles;++I)
        {
            auto* Group=NewObject<UInstancedStaticMeshComponent>(this,NAME_None,RF_Transient);
            Group->SetupAttachment(GetRootComponent());
            Group->SetMobility(EComponentMobility::Movable);
            Group->SetCanEverAffectNavigation(false);
            Group->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Group->SetGenerateOverlapEvents(false);
            Group->SetVisibleInRayTracing(false);
            Group->SetAffectDistanceFieldLighting(false);
            Group->SetReceivesDecals(false);
            Group->SetStaticMesh(T==0?NearFigures[I].Get():StreetFigures[I].Get());
            Group->SetNumCustomDataFloats(Channels);
            Group->SetMaterial(0,Fabric);
            Group->SetCastShadow(true);
            Group->SetEvaluateWorldPositionOffset(true);
            Group->SetBoundsScale(1.52f);
            Group->RegisterComponent();
            ClothingGroups.Add(Group);
        }
    }
    UE_LOG(LogTemp,Display,TEXT("Munich walkers prepared routes=%d visitors=%d tiers=%d"),
        int(Flow->Paths.size()),int(Flow->People.size()),Tiers);
    return true;
}

void AMunichPeople::ApplyFrame(const FMunichFrame& Frame)
{
    using namespace MunichWalking;
    if(!PrepareFigures())return;
    const bool bSnow=Frame.Weather==EMunichWeather::Snow;
    const bool bRain=Frame.Weather==EMunichWeather::Rain;
    const bool bWind=Frame.Weather==EMunichWeather::Wind;
    const float Gust=FMath::Clamp(float(Frame.Wind.Size())*.0012f,0.f,1.f);
    const bool bEnvironmentChanged=Flow->LastWeather!=int(Frame.Weather);
    if(bEnvironmentChanged || FMath::Abs(Gust-Flow->LastWind)>.025f)
    {
        for(auto& Mat:Fabrics)
        {
            Mat->SetScalarParameterValue(TEXT("Rain"),bRain?1.f:0.f);
            Mat->SetScalarParameterValue(TEXT("Snow"),bSnow?1.f:0.f);
            Mat->SetScalarParameterValue(TEXT("Gust"),Gust);
        }
        Flow->LastWeather=int(Frame.Weather);
        Flow->LastWind=Gust;
    }
    const double Rate=bSnow?.784:bRain?.932:bWind?.976:1.;
    const double Dir=Frame.bDeparting?-1.:1.;
    // Integrate changes in weather without teleporting people. Absolute seeks
    // use the selected rate from frame zero and can be replayed in the editor.
    if(Frame.bReset || Flow->LastTime<0. || Frame.Seconds<Flow->LastTime)
        Flow->Clock=Frame.Seconds*Rate*Dir;
    else Flow->Clock+=(Frame.Seconds-Flow->LastTime)*Rate*Dir;
    Flow->LastTime=Frame.Seconds;
    const double Density=FMath::Clamp(Frame.Crowd,0.f,1.f);
    const FVector Eye=GetActorTransform().InverseTransformPosition(Frame.Eye);
    // At pitch level the stands and the service ring block the entire district.
    // Continue advancing the clock but do not submit any external geometry.
    const bool bInBowl=Frame.bHasEye && Eye.Z>=-20. && Eye.Z<3420. &&
        FMath::Abs(Eye.X)<7450. && FMath::Abs(Eye.Y)<5030.;
    for(auto& G:Flow->Groups)
    {
        G.Transforms.Reset();
        G.Custom.Reset();
    }
    BoardingCount=AlightingCount=DoorwayCount=OnTrainCount=0;
    PedestrianCount=0;
    UmbrellaCount=0;
    NearCount=0;
    if(Density>0. && !bInBowl)
    {
        auto Submit=[&](const Visitor& V,const Pose& P,bool Umbrella,bool bTrain)
        {
            const FVector Spot(P.Position.X*100.,-P.Position.Y*100.,P.Position.Z*100.);
            const double D2=Frame.bHasEye?FVector::DistSquared(Spot,Eye):1.e8;
            if(Frame.bHasEye && D2>82000.*82000.)return false;
            const bool Detailed=D2<2220.*2220.;
            int Style=V.Style;
            if(Umbrella)Style=6+int(V.Phase>.51);
            else if(!bTrain && Style==2 && (bSnow || bRain || bWind))Style=V.Dye>.47?1:4;
            const int Slot=Style+(Detailed?0:Styles);
            auto& Batch=Flow->Groups[Slot];
            const double Heading=std::atan2(-P.Heading.Y,P.Heading.X);
            Batch.Transforms.Emplace(FQuat(FVector::UpVector,Heading),Spot,FVector(V.Scale));
            Batch.Custom.Append({float(P.Stride),float(P.Heading.X*V.Scale),float(-P.Heading.Y*V.Scale),
                                 float(P.Energy),float(V.Dye),float(P.Glance)});
            ++PedestrianCount;
            if(Umbrella)++UmbrellaCount;
            if(Detailed)++NearCount;
            return true;
        };
        for(const Visitor& V:Flow->People)
        {
            if(V.Threshold>=Density)continue;
            const bool Covered=V.Trail==-2 || (V.Trail>=0 && Flow->Paths[V.Trail].Sheltered);
            const bool CanOpen=!Covered && (bRain || bSnow);
            const bool Umbrella=CanOpen && V.Cover<(bSnow?.134:.623);
            const Pose P=Locate(V,Flow->Paths,Flow->Clock*Dir,1.,Frame.bDeparting,CanOpen);
            Submit(V,P,Umbrella,false);
        }
        if(!Flow->Metro.IsValid() && (Frame.bReset || Frame.Seconds>=Flow->NextSearch))
        {
            Flow->NextSearch=Frame.Seconds+1.;
            for(TActorIterator<AMunichMetro> It(GetWorld());It;++It)
            {
                if(It->GetLevel()!=GetLevel())continue;
                Flow->Metro=*It;
                break;
            }
        }
        const AMunichMetro* Metro=Flow->Metro.Get();
        if(Metro && !Metro->IsHidden() && Metro->Parts.Num()==7 && Metro->Clothes.Num()>=10)
        {
            const Shuttle Train=Service(Frame.Seconds);
            for(const MunichWalking::Exchange& Rider:Flow->Transfers)
            {
                if(Rider.Person.Threshold>=Density)continue;
                const TransferPose P=TransferAt(Rider,Train);
                if(!Submit(Rider.Person,P.Walk,false,true))continue;
                BoardingCount+=int(P.Boarding);
                AlightingCount+=int(P.Alighting);
                DoorwayCount+=int(P.Doorway);
                OnTrainCount+=int(P.OnTrain);
            }
        }
    }
    for(int Index=0;Index<ClothingGroups.Num();++Index)
    {
        auto* Group=ClothingGroups[Index].Get();
        const auto& Batch=Flow->Groups[Index];
        const int32 N=Batch.Transforms.Num();
        if(Group->GetInstanceCount()!=N)
        {
            Group->ClearInstances();
            if(N)Group->AddInstances(Batch.Transforms,false,false,false);
        }
        else if(N)Group->BatchUpdateInstancesTransforms(0,Batch.Transforms,false,false,true);
        if(N)
        {
            Group->SetCustomData(0,N-1,Batch.Custom,false);
            Group->MarkRenderStateDirty();
        }
    }
    if(Frame.bReset || bEnvironmentChanged)
        UE_LOG(LogTemp,Display,TEXT("Munich walkers time=%.2f visible=%d near=%d umbrellas=%d rain=%d snow=%d departing=%d boarding=%d alighting=%d doorway=%d ontrain=%d"),
            Frame.Seconds,PedestrianCount,NearCount,UmbrellaCount,int(bRain),int(bSnow),int(Frame.bDeparting),
            BoardingCount,AlightingCount,DoorwayCount,OnTrainCount);
}
