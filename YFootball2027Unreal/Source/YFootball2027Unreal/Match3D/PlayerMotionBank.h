#pragma once
#include "CoreMinimal.h"
#include "PlayerProportions.h"
#include "PlayerTurfFit.h"

struct FReferenceSkeleton;

// A contact triangle is reduced offline to one point per influencing bone.
// Offsets are expressed relative to the rest joint, in mesh axes and cm.
struct FFootballSkinTerm
{
    struct FDelta { int32 Index=0; FVector Offset=FVector::ZeroVector; };
    int32 Track=0;
    double Weight=0.;
    FVector Offset=FVector::ZeroVector;
    TArray<FDelta> Changes;
};
struct FFootballContactSkin
{
    FVector Direction=FVector::ZeroVector;
    TArray<FFootballSkinTerm> Terms;
};

// Two wrist-to-centre offsets at three different fitted glove sizes, measured in cm.
struct FFootballGloveSample
{
    FVector Relative[2][3];
};

// Game code supplies the event and clock. Motion samples never feed back into SimCore.
struct FFootballClip
{
    FName Name;
    int32 Offset=0, Frames=0;
    bool Loop=false, HasBall=false;
    float StrideCM=0;
    // Surface patch in bind-space centimetres. The measured normal points from boot to ball.
    FVector BootPoint=FVector::ZeroVector;
    FVector BootNormal=FVector::ZeroVector;
    bool HasBootPatch=false;
    TArray<int32> Contacts;
    TArray<FName> Sites;
    TArray<FFootballContactSkin> Surfaces;
    int32 CradleStart=INDEX_NONE;
    TArray<FFootballGloveSample> Cradle;
    struct FTurfFrame { int32 First=0,Last=0; float Base=0.f; };
    int32 FloorStart=INDEX_NONE;
    TArray<FTurfFrame> FloorFrames;
    TArray<FPlayerTurfFit::FPoint> FloorPoints;
    float Marker() const { return Contacts.IsEmpty()?0.f:float(Contacts[0]); }
};

struct FFootballPoseSample
{
    const uint8* A=nullptr;
    const uint8* B=nullptr;
    float Alpha=0;
    bool Mirror=false;
    FVector Root, Pelvis, ReviewBall;
    FQuat Rotation(int Index) const;
};

// Adjacent headings and pace bands share the same left/right support phase.
// Quaternions are blended in local space before running forward kinematics.
struct FStrideBlend
{
    const FFootballClip* Clips[4]{};
    float Weights[4]{};
    int Count=0;
    float Length=0, Phase=0;
    void Prepare(const FVector& LocalVelocity);
    bool IsValid() const { return Count>0 && Length>0; }
};

class FPlayerMotionBank
{
public:
    static const FPlayerMotionBank& Get();
    const FFootballClip* Find(FName Key) const { return Clips.Find(Key); }
    FFootballPoseSample At(const FFootballClip& Clip,float Frame,bool Mirror=false) const;
    int32 BodySet() const {return BodyGeneration;}
    int32 Count() const {return Clips.Num();}
    void List(TArray<FName>& Names) const {
        Clips.GenerateKeyArray(Names);
        Names.Sort(FNameLexicalLess());
    }
private:
    friend struct FFootballRigBinding;
    bool Load();
    TArray<uint8> Data;
    TArray<FName> Joints;
    TMap<FName,FFootballClip> Clips;
    int32 Stride=0, BodyGeneration=0;
};

// Cached per rig/LOD. Match by name and change basis through both bind frames.
// The compact player bank retains 60 Hz source timing, including finger joints.
struct FFootballRigBinding
{
    bool Init(const FReferenceSkeleton& Ref);
    bool Apply(const FFootballPoseSample& Sample,TArray<FTransform>& Bones,bool RootYaw,
               float Weight=1.f,bool UpperOnly=false,const FStrideBlend* Mix=nullptr) const;
    // Post bank evaluation, pre IK. Operate once in component space, never on a cached fitted frame.
    void FitToPlayer(TArray<FTransform>& Bones,const FPlayerProportions& Body) const;
    enum class ESize : uint8 { Unity,Leg,Reach,Boot,Head,Trunk,Hand };
    struct FJoint {
        ESize Segment=ESize::Unity, Volume=ESize::Unity;
        int32 Parent, Track[2];
        FTransform Rest;
        FQuat Bind, InverseParent;
        FVector BindScale;
        bool Upper;
    };
    TArray<FJoint> Joints;
    int32 ByTrack[2][53]{};
    bool Surface(const FFootballClip* Take,int32 Event,const TArray<FTransform>& Bones,
                 bool Mirror,const float* Shapes,FVector& Point,FVector* Normal=nullptr) const;
    int32 Ankle[2]{INDEX_NONE,INDEX_NONE};
    void FitGround(const FFootballClip* Take,double Frame,bool Mirror,bool Travel,double Strength,
                   const FPlayerProportions& Body,TArray<FTransform>& Bones) const;
    int32 Wrist[2]{INDEX_NONE,INDEX_NONE};
    bool GloveOffset(const FFootballClip* Take,double Frame,bool Mirror,int32 Side,
                     double Scale,double Hand,const TArray<FTransform>& Bones,FVector& Offset) const;
    void FitPresentationCatch(const FFootballClip* Take,double Frame,bool Mirror,
                              double Scale,double Hand,TArray<FTransform>& Bones) const;
    FVector PelvisUnit=FVector::OneVector;
    int32 Root=INDEX_NONE,Pelvis=INDEX_NONE;
};
