// Include inside SiroFlow54, after FWalker. rotaia.inl is included at file scope.
// The timetable drives the animation directly. Cuts, negative start times, frame
// drops and repeated arrivals do not reset the feet, wardrobe, or passenger IDs.
namespace Axum
{
    constexpr double Deck=74.7, Tread=51., Warning=25.2, Tile=23.95;
    constexpr double Rail=-.075; // metres in the district
    constexpr double Calf=41.5, Femur=43., Reach=84.29;

    struct FPart
    {
        // Transform of a Walk joint in its person's local UE frame.
        double X=0., Y=0., Z=0., Pitch=0., Yaw=0., Roll=0.;
        FPart Child(double DX,double DY,double DZ) const
        {
            const double C=std::cos(Rad*Pitch), S=std::sin(Rad*Pitch);
            const double U=std::cos(Rad*Yaw), V=std::sin(Rad*Yaw);
            const double A=std::cos(Rad*Roll), B=std::sin(Rad*Roll);
            const double Down=A*DZ-B*DY, Across=B*DZ+A*DY;
            const double Forward=C*DX-S*Down;
            return {X+U*Forward-V*Across,Y+V*Forward+U*Across,Z+S*DX+C*Down};
        }
    };

    // Source axes in the vehicle, centimetres from the rail centre. +X is out
    // through the doors, +Y is the driver's end. Z is the surface under a shoe.
    struct FPrint
    {
        double X=0., Y=0., Z=0., Angle=0., Pitch=0.;
    };
    struct FKey
    {
        double Time=0., Facing=0., Hip=0.;
        FPrint Feet[2];
        int Moving=0;
    };

    inline double Mix(double A,double B,double U) { return A+(B-A)*U; }

    inline FPrint Swing(const FPrint& A,const FPrint& B,double U)
    {
        const double DZ=B.Z-A.Z;
        const bool Stair=std::abs(DZ)>10.;
        const double H=Smooth(Stair ? (DZ>0. ? (U-.23)/.74 : (U-.04)/.73) : U);
        const double Wave=std::sin(Pi*U);
        const double Lift=Wave*Wave;
        FPrint F{Mix(A.X,B.X,H),Mix(A.Y,B.Y,H),A.Z,Mix(A.Angle,B.Angle,Smooth(U))};
        // Do not interpolate diagonally through a riser. The toe has to pass
        // both the 52.3 cm steel lip and 74.4 cm sill before the sole comes down.
        if (DZ>10.)
        {
            const double Mid=std::min(B.Z,Tread);
            F.Z+=std::max(0.,Mid-A.Z)*Smooth(U/.35);
            F.Z+=(B.Z-std::max(A.Z,Mid))*Smooth((U-(A.Z<Tread ? .29 : 0.))/(A.Z<Tread ? .34 : .31));
            F.Z+=7.7*Lift;
            F.Pitch=7.*Lift;
        }
        else if (DZ< -10.)
        {
            const double Mid=std::max(B.Z,Tread);
            F.Z-=(A.Z-std::min(A.Z,Mid))*Smooth((U-(B.Z<Tread ? .34 : .66))/(B.Z<Tread ? .29 : .34));
            F.Z-=std::max(0.,Mid-B.Z)*Smooth((U-.61)/.39);
            F.Z+=7.7*Lift;
            F.Pitch=-5.5*Lift;
        }
        else
        {
            F.Z=Mix(A.Z,B.Z,Smooth(U))+Lift*(3.55+1.86*std::min(1.,std::abs(A.X-B.X)/47.));
            F.Pitch=6.*Lift*(2.*U-1.);
        }
        return F;
    }

    inline void Aim(FPart& J,double Elevation,double Lateral)
    {
        // X-axis bend plane followed by the thigh/shin flexion. Resolve the
        // composed rotation as UE pitch/yaw/roll, including lateral foot plants.
        const double S=std::sin(Elevation), C=std::cos(Elevation);
        const double U=std::sin(Lateral), V=std::cos(Lateral);
        J.Pitch=Deg*std::asin(std::clamp(V*S,-1.,1.));
        J.Yaw=Deg*std::atan2(-U*S,C);
        J.Roll=Deg*std::atan2(-U,V*C);
    }

    inline double Lower(double A,double B)
    {
        // Smooth the transition into full extension without stretching either leg.
        const double Band=1.35;
        const double Weight=std::max(0.,Band-std::abs(A-B))/Band;
        return std::min(A,B)-.25*Band*Weight*Weight;
    }
    inline void Leg(FPart& Hip,FPart& Knee,const FPart& Ankle)
    {
        const double X=Ankle.X-Hip.X, Y=Ankle.Y-Hip.Y, H=Hip.Z-Ankle.Z;
        const double S=std::hypot(Y,H), D=std::hypot(X,S);
        const double Base=std::atan2(X,S), Plane=std::atan2(Y,H);
        const auto Bend=[D](double A,double B) {
            return std::acos(std::clamp((D*D+A*A-B*B)/(2.*A*D),-1.,1.));
        };
        Aim(Hip,Base+Bend(Femur,Calf),Plane);
        Knee=Hip.Child(0.,0.,-Femur);
        Aim(Knee,Base-Bend(Calf,Femur),Plane);
    }
}

struct FPassenger
{
    FPlace Place;
    FWalker Walker;
    Axum::FPart Parts[11];
    Axum::FKey Keys[24];
    int Count=0, Group=0, Door=0;
    double Delay=0.;

    void Plan(int Cohort,int Portal)
    {
        using namespace Axum;
        Group=Cohort;
        Door=Portal;
        const int Id=Cohort*2+Portal;
        constexpr int Style[]={0,1,2,0,1,2,1,0};
        constexpr double Size[]={.969,.934,.948,.955,.942,.966,.923,.977};
        Walker.Style=Style[Id];
        Walker.Scale=Size[Id];
        Walker.Phase=1.716*Id;
        Delay=Portal*.112+.026*(Cohort%3);
        // Offset the path between the hanging straps and between the studs
        // of the tactile paving. At the stop this is y=-44.406 / -39.276 m.
        const double Lane=Portal ? -27.6 : -540.6;
        const double Cabin=Lane+(Portal ? 3.3 : 2.);
        const double Mirror=(Portal^(Cohort&1)) ? -1. : 1.;
        const double Half=9.*Walker.Scale;
        Count=1;
        auto& Start=Keys[0];
        Start={};
        Start.Time=1.46;
        for (int J=0;J<2;++J) Start.Feet[J]={24.,Cabin+(J?-Half:Half),Deck,0.};
        auto Step=[&](double T,int Foot,double X,double Y,double Z,double Shoe,double Facing)
        {
            FKey K=Keys[Count-1];
            K.Time=T;
            K.Moving=Mirror<0. ? 1-Foot : Foot;
            K.Feet[K.Moving]={X,(X<113.3?Cabin:Lane)+Mirror*Y,Z,Mirror*Shoe};
            K.Facing=Mirror*Facing;
            Keys[Count++]=K;
        };
        // Disembark. The exposed bottom nosing is only eight centimetres
        // deep and level with the platform. Step across that gap, not onto it.
        Step(1.83,0,43., Half, Deck,0.,0.);
        Step(2.50,1,85.5,-Half,Tread,0.,0.);
        Step(3.28,0,145.5,Half,Warning,0.,0.);
        Step(3.88,1,192.,-Half,Tile,7.,8.);
        Step(4.27,0,188.,30.,Tile,70.,43.);
        Step(4.65,1,224.,64.,Tile,93.,87.);
        Step(5.02,0,193.,94.,Tile,147.,121.);
        Step(5.34,1,211.,114.+Half,Tile,180.,159.);
        Step(5.64,0,203.,114.-Half,Tile,180.,180.);
        Keys[Count]=Keys[Count-1];
        Keys[Count++].Time=5.98;
        // The arriving and waiting groups use opposite sides of each opening.
        // The player facing the landing turns on stationary, independent feet.
        Step(6.29,0,223.,75.,Tile,251.,215.);
        Step(6.66,1,185.5,44.,Tile,268.,258.);
        Step(7.07,0,217.,-8.,Tile,236.,246.);
        Step(7.39,1,191.,Half,Tile,180.,209.);
        Step(7.72,0,155.,-Half,Warning,180.,180.);
        Step(8.39,1,96.2,Half,Tread,180.,180.);
        Step(9.18,0,48.,-Half,Deck,180.,180.);
        Step(9.79,1,25.,Half,Deck,180.,180.);
        Step(10.10,0,32.,-10.,Deck,235.,213.);
        Step(10.43,1,13.,3.,Deck,267.,254.);
        Step(10.76,0,31.,9.,Deck,350.,308.);
        Step(11.09,1,24.,-Half,Deck,360.,341.);
        Step(11.38,0,24.,Half,Deck,360.,360.);
        // Anticipate the change in support height. Waiting for the heel to
        // touch the next stair before moving the hips produces an abrupt drop.
        for (int I=0;I<Count;++I)
        {
            auto& K=Keys[I];
            const auto& L=K.Feet[0];
            const auto& R=K.Feet[1];
            const double DX=(L.X-R.X)*.5+Half*std::sin(Rad*K.Facing);
            const double DY=(L.Y-R.Y)*.5-Half*std::cos(Rad*K.Facing);
            const double LegLength=Reach*Walker.Scale;
            const double Vertical=std::sqrt(LegLength*LegLength-DX*DX-DY*DY);
            K.Hip=std::min(L.Z,R.Z)+std::min(91.44*Walker.Scale,Vertical+8.5*Walker.Scale-.51);
        }
    }

    void Pose(double Age,double Headway,const SiroRail::FState& Car,double Bend)
    {
        using namespace Axum;
        const double T=Age<Headway ? std::min(5.81,Age-Delay) : std::max(5.81,Age-Headway-Delay);
        int I=1;
        while (I<Count-1 && T>Keys[I].Time) ++I;
        const auto& Prev=Keys[I-1];
        const auto& Next=Keys[I];
        const double U=Sat((T-Prev.Time)/(Next.Time-Prev.Time));
        const double Blend=Smooth(U);
        const double Scale=Walker.Scale;
        const double Facing=Mix(Prev.Facing,Next.Facing,Blend);
        const double C=std::cos(Rad*Facing), S=std::sin(Rad*Facing);
        const double Wave=std::sin(Pi*U);
        const double Load=I==10 ? 0. : Wave*Wave;
        const double Support=(Next.Moving ? -1. : 1.)*Load;
        const auto Centre=[&](double FPrint::*Field)
        {
            return .5*Mix(Prev.Feet[0].*Field + Prev.Feet[1].*Field,
                          Next.Feet[0].*Field + Next.Feet[1].*Field,Blend);
        };
        const double X=Centre(&FPrint::X)+2.05*S*Support;
        const double Y=Centre(&FPrint::Y)-2.05*C*Support;
        const double Z=Centre(&FPrint::Z);
        const auto& B=Car.Body;
        Place={B.X+.01*(X*B.DY+Y*B.DX),B.Y+.01*(Y*B.DY-X*B.DX),Rail+.01*Z,
               std::atan2(-B.DX,B.DY)+Rad*Facing};
        const double Breath=std::sin(Walker.Phase+2.*Pi*109.*Age/(4.*Headway));
        const double Grade=std::abs(Prev.Feet[Next.Moving].Z-Next.Feet[Next.Moving].Z);
        const double Climb=Load*Sat(Grade/20.);
        double Height=(Mix(Prev.Hip,Next.Hip,Blend)-Z)/Scale+.19*Breath-1.56*Load+1.35*Climb;
        for (int J=0;J<2;++J)
        {
            FPrint F=Prev.Feet[J];
            if (J==Next.Moving && I!=10) F=Swing(F,Next.Feet[J],U);
            const double DX=(F.X-X)/Scale, DY=(F.Y-Y)/Scale;
            auto& Foot=Parts[9+J];
            Foot={C*DX+S*DY,S*DX-C*DY,(F.Z-Z+.045)/Scale+8.5,F.Pitch,Facing-F.Angle,0.};
            const double Lateral=Foot.Y-(J?9.:-9.);
            const double Limit=Reach*Reach-Foot.X*Foot.X-Lateral*Lateral;
            Height=Lower(Height,Foot.Z+std::sqrt(std::max(0.,Limit)));
        }
        const double Advance=std::clamp((Parts[9].X-Parts[10].X)/48.,-1.,1.);
        auto& Torso=Parts[0];
        Torso={0.,0.,Height,-1.6-5.5*Climb-1.55*Load+Bend,
               .79*Breath+2.94*Advance-.18*(Next.Facing-Prev.Facing)*Load,
               .82*Support+.36*Breath+Car.Accel*1.54};
        for (int J=0;J<2;++J)
        {
            const double Side=J ? 1. : -1.;
            auto& Hip=Parts[1+J];
            Hip={0.,9.*Side,Height};
            Leg(Hip,Parts[3+J],Parts[9+J]);
            auto& Upper=Parts[5+J];
            Upper=Torso.Child(0.,20.*Side,51.);
            Upper.Pitch=-5.3+13.*Advance*Side+.93*Breath+Climb;
            Upper.Roll=-Side*(1.95+1.18*Climb);
            auto& Lower=Parts[7+J];
            Lower=Upper.Child(0.,0.,-31.);
            Lower.Pitch=Upper.Pitch+18.+16.*Climb-2.*Advance*Side;
            Lower.Roll=Side*1.1;
        }
    }
};

struct FBoarding
{
    std::vector<FPassenger> People;
    void Prepare()
    {
        People.resize(8);
        for (int Group=0;Group<4;++Group)
            for (int Door=0;Door<2;++Door) People[2*Group+Door].Plan(Group,Door);
    }
    void Update(double Time,const SiroRail::FTrack& Track)
    {
        // Three occupied trams and one waiting pair. Each group spends one
        // headway ashore, then an entire three-headway trip aboard the next car.
        const double H=Track.Period()/3.;
        for (int Group=0;Group<4;++Group)
        {
            const double Age=Wrap(Time-H*Group,4.*H);
            const auto Car=Track.AtTime(std::max(0.,Age-H));
            const double Bend=Car.Speed*Car.Speed*Track.AtDistance(Car.S).K*2.7;
            for (int Door=0;Door<2;++Door) People[2*Group+Door].Pose(Age,H,Car,Bend);
        }
    }
};
