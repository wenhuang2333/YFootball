#pragma once
#include "CoreMinimal.h"

struct FReferenceSkeleton;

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
    int32 Stride=0;
};

// Cached per rig/LOD. Match by name and change basis through both bind frames.
// The compact player bank retains 60 Hz source timing, including finger joints.
struct FFootballRigBinding
{
    bool Init(const FReferenceSkeleton& Ref);
    bool Apply(const FFootballPoseSample& Sample,TArray<FTransform>& Bones,bool RootYaw,
               float Weight=1.f,bool UpperOnly=false,const FStrideBlend* Mix=nullptr) const;
    struct FJoint {
        int32 Parent, Track[2];
        FTransform Rest;
        FQuat Bind, InverseParent;
        FVector BindScale;
        bool Upper;
    };
    TArray<FJoint> Joints;
    FVector PelvisUnit=FVector::OneVector;
    int32 Root=INDEX_NONE,Pelvis=INDEX_NONE;
};
