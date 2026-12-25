// Joint geometry reconstructed from the released performance bank. In component
// space X points left, Y forward and Z up. Canonical right-foot take, in cm.
// This compact solve runs once on release without waiting for the render thread.
struct FStrikeJointFit
{
    float PlantCm=0, TrunkDeg=0, TwistDeg=0, KneeDeg=0, LegRatio=0, CrossCm=0;
    float BeyondReachCm=0;
    bool Valid=false;
};
namespace StrikeFK
{
struct Point
{
    float X=0,Y=0,Z=0;
    Point operator+(Point P)const{return {X+P.X,Y+P.Y,Z+P.Z};}
    Point operator-(Point P)const{return {X-P.X,Y-P.Y,Z-P.Z};}
    Point operator*(float A)const{return {X*A,Y*A,Z*A};}
    float Size2()const{return X*X+Y*Y+Z*Z;}
    float Len()const{return std::sqrt(Size2());}
    Point Scale(float H,float V)const{return {X*H,Y*H,Z*V};}
};
inline float Angle(float Cos){return std::acos(std::clamp(Cos,-1.f,1.f))*57.295779513f;}
inline float Between(Point A,Point B)
{
    return Angle((A.X*B.X+A.Y*B.Y+A.Z*B.Z)/std::max(.00001f,A.Len()*B.Len()));
}
// BendJoint applies the world component axes in X, Y, Z order, first
// at the chest and then in the parent waist's coordinate system.
struct Rotation
{
    float Cx,Sx,Cy,Sy,Cz,Sz;
    Rotation(float X,float Y,float Z):Cx(std::cos(X)),Sx(std::sin(X)),Cy(std::cos(Y)),
        Sy(std::sin(Y)),Cz(std::cos(Z)),Sz(std::sin(Z)){}
    Point Apply(Point U)const
    {
        Point V{U.X,Cx*U.Y-Sx*U.Z,Sx*U.Y+Cx*U.Z};
        Point W{Cy*V.X+Sy*V.Z,V.Y,-Sy*V.X+Cy*V.Z};
        return {Cz*W.X-Sz*W.Y,Sz*W.X+Cz*W.Y,W.Z};
    }
};
struct Rig
{
    EStrikeTechnique Style;
    Point HipToAnkle, PlantToFoot, Patch, Normal, HipAxis, ShoulderAxis;
    Point PelvisToWaist, WaistToChest, ChestToNeck, ChestToWeight, PlantToPelvis;
    float Upper,Lower;
};
inline constexpr Rig Rigs[]={
    {},
#define YF_JOINTS(Name,...) {EStrikeTechnique::Name,__VA_ARGS__},
#include "SimCore/StrikeJoints.inl"
#undef YF_JOINTS
};
static_assert([]{
    if(sizeof(Rigs)/sizeof(Rig)!=int(EStrikeTechnique::Count))return false;
    for(int I=1;I<int(EStrikeTechnique::Count);++I)if(int(Rigs[I].Style)!=I)return false;
    return true;
}());
} // namespace StrikeFK

inline FStrikeJointFit FitStrikeJoints(EStrikeTechnique Style, float HeightM, float WeightKg,
    float Forward, float Right, float Z, float Speed, float Stamina, float Impact, float Shoulder)
{
    using namespace StrikeFK;
    FStrikeJointFit J;
    if(Style==EStrikeTechnique::Auto || Style>=EStrikeTechnique::Count ||
       !std::isfinite(HeightM+WeightKg+Forward+Right+Z+Speed+Stamina+Impact+Shoulder))return J;
    const auto& P=StrikePose(Style);
    // Jumping headers have no striking leg. Inverted and sliding takes
    // have a separate trajectory and cannot be treated as upright kicks.
    if(P.Family==EStrikeFamily::Heading || P.Family==EStrikeFamily::Acrobatic)return J;
    const Rig& A=Rigs[int(Style)];
    const float V=std::clamp(HeightM,1.50f,2.20f)/1.8f;
    const float H=std::clamp(std::sqrt(std::max(0.f,WeightKg)/(75.f*V)),.88f,1.16f);
    const float Bearing=StrikeStanceDeg(Style,false)*.01745329252f;
    const float Co=std::cos(Bearing),Si=std::sin(Bearing);
    const Point At{Si*Forward-Co*Right,Co*Forward+Si*Right,Z};
    // The foot scales with its owner but the radius of the ball is fixed.
    // First take the same horizontal plant correction as the 3D subject.
    // Then use the ankle to meet the remaining error, preserving bone lengths.
    Point D=At-(A.Patch.Scale(H,V)+A.Normal*11.f);
    const float Slide=StrikeUnit(31.f/std::max(.001f,std::hypot(D.X,D.Y)));
    D.X*=1.f-Slide; D.Y*=1.f-Slide;
    const float Adjust=D.Len();
    D=D.Scale(1.f/H,1.f/V)*StrikeUnit(21.f/std::max(.001f,Adjust));
    const Point Ankle=A.HipToAnkle+D;
    const float Reach=Ankle.Len();
    const float Length=A.Upper+A.Lower;
    J.LegRatio=StrikeUnit(Reach/Length);
    J.KneeDeg=Angle((A.Upper*A.Upper+A.Lower*A.Lower-Ankle.Size2())/(2.f*A.Upper*A.Lower));
    J.BeyondReachCm=std::max(0.f,Adjust-21.f)+std::max(0.f,Reach-Length)*V;
    J.CrossCm=std::max(0.f,(A.PlantToFoot.X+D.X)*H);
    // Evaluate the shared balance curves exactly at the contact marker.
    const auto B=FStrikeBalance::Sample(Style,0,Speed,1.f-FStrikeBalance::Ramp(23,76,Stamina),Impact,Shoulder);
    const Rotation Waist(-.45f*B.Flex,.39f*B.Lean,.35f*B.Twist);
    const Rotation Chest(-.55f*B.Flex,.61f*B.Lean,.65f*B.Twist);
    const Point Torso=A.PelvisToWaist+Waist.Apply(A.WaistToChest);
    const Point Neck=Torso+Waist.Apply(Chest.Apply(A.ChestToNeck));
    const Point BetweenShoulders=Torso+Waist.Apply(Chest.Apply(A.ChestToWeight));
    const Point Support=A.PlantToPelvis+BetweenShoulders*.38f;
    J.PlantCm=std::hypot(Support.X,Support.Y)*H;
    J.TrunkDeg=Between(Neck.Scale(H,V),{0,0,1});
    J.TwistDeg=Between(A.HipAxis.Scale(H,V),Waist.Apply(Chest.Apply(A.ShoulderAxis)).Scale(H,V));
    J.Valid=std::isfinite(J.PlantCm+J.TrunkDeg+J.TwistDeg+J.KneeDeg+J.LegRatio+J.CrossCm+J.BeyondReachCm);
    return J;
}
