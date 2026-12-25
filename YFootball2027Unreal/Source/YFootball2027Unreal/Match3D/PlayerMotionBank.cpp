#include "PlayerMotionBank.h"
#include "ReferenceSkeleton.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/Crc.h"

namespace
{
    // Unaligned reads (UTF-8 header has a variable length).
    template<class T> T ReadMotion(const uint8* Data)
    {
        T V;
        FMemory::Memcpy(&V,Data,sizeof(T));
        return V;
    }
    FQuat ReadJoint(const uint8* Bytes,bool Mirror)
    {
        constexpr double K=1./32767.;
        const double Reflect=Mirror?-K:K;
        return FQuat(ReadMotion<int16>(Bytes)*K,ReadMotion<int16>(Bytes+2)*Reflect,
                     ReadMotion<int16>(Bytes+4)*Reflect,ReadMotion<int16>(Bytes+6)*K);
    }
}
const FPlayerMotionBank& FPlayerMotionBank::Get()
{
    static const FPlayerMotionBank Shared=[]{
        FPlayerMotionBank Bank;
        if(!Bank.Load()){
            UE_LOG(LogTemp,Error,TEXT("PlayerMotionBank: invalid or missing performance data; using skeletal sequences"));
            return FPlayerMotionBank();
        }
        return Bank;
    }();
    return Shared;
}

bool FPlayerMotionBank::Load()
{
    const FString File=FPaths::ProjectContentDir()/TEXT("PlayerPerformance/Match.yfp");
    if(!FFileHelper::LoadFileToArray(Data,*File) || Data.Num()<8 ||
       FMemory::Memcmp(Data.GetData(),"YFP1",4))return false;
    const int32 Size=ReadMotion<int32>(Data.GetData()+4);
    if(Size<=0 || Size>Data.Num()-8)return false;
    FUTF8ToTCHAR Decoded(reinterpret_cast<const ANSICHAR*>(Data.GetData()+8),Size);
    TSharedPtr<FJsonObject> Meta;
    auto Reader=TJsonReaderFactory<>::Create(FString(Decoded.Length(),Decoded.Get()));
    if(!FJsonSerializer::Deserialize(Reader,Meta) || !Meta ||
        Meta->GetIntegerField(TEXT("version"))!=1 || Meta->GetIntegerField(TEXT("fps"))!=60)return false;
    Stride=Meta->GetIntegerField(TEXT("stride"));
    for(const auto& J:Meta->GetArrayField(TEXT("bones")))Joints.Add(FName(*J->AsString()));
    Data.RemoveAt(0,Size+8,EAllowShrinking::No);
    if(Joints.Num()!=53 || Stride!=36+8*Joints.Num() || Data.Num()%Stride ||
        FCrc::MemCrc32(Data.GetData(),Data.Num())!=uint32(Meta->GetNumberField(TEXT("crc"))))return false;
    for(const auto& Entry:Meta->GetObjectField(TEXT("clips"))->Values)
    {
        const auto& V=Entry.Value->AsObject();
        FFootballClip C;
        C.Name=FName(*Entry.Key);
        C.Offset=V->GetIntegerField(TEXT("offset"));
        C.Frames=V->GetIntegerField(TEXT("frames"));
        C.HasBall=V->GetBoolField(TEXT("ball"));
        C.Loop=V->GetBoolField(TEXT("loop"));
        double Travel=0;
        if(V->TryGetNumberField(TEXT("stride"),Travel) && Travel>40. && Travel<500.)C.StrideCM=Travel;
        if(C.Frames<2 || C.Offset<0 || C.Offset>Data.Num()/Stride-C.Frames || Clips.Contains(C.Name))return false;
        for(const auto& Hit:V->GetArrayField(TEXT("hits"))){
            const auto& Pair=Hit->AsArray();
            if(Pair.Num()!=2 || Pair[0]->AsNumber()<0 || Pair[0]->AsNumber()>=C.Frames)return false;
            C.Contacts.Add(int32(Pair[0]->AsNumber()));
            C.Sites.Add(FName(*Pair[1]->AsString()));
        }
        const TArray<TSharedPtr<FJsonValue>>* Patch=nullptr;
        if(V->TryGetArrayField(TEXT("patch"),Patch)){
            if(Patch->Num()!=6 || C.Sites.IsEmpty() || Clips.Contains(C.Name))return false;
            double K[6];
            for(int I=0;I<6;I++)
                if(!(*Patch)[I]->TryGetNumber(K[I]) || !FMath::IsFinite(K[I]))return false;
            C.BootPoint={K[0],K[1],K[2]};
            C.BootNormal={K[3],K[4],K[5]};
            if(C.BootPoint.Size()>65. || FMath::Abs(C.BootNormal.SizeSquared()-1.)>.002)return false;
            C.HasBootPatch=true;
        }
        const FName Key=C.Name;
        Clips.Add(Key,MoveTemp(C));
    }
    UE_LOG(LogTemp,Display,TEXT("PlayerMotionBank ready tracks=%d joints=%d samples=%d bytes=%d"),Clips.Num(),Joints.Num(),Data.Num()/Stride,Data.Num());
    return Clips.Num()>0;
}

FFootballPoseSample FPlayerMotionBank::At(const FFootballClip& C,float Frame,bool Mirror) const
{
    const float T=FMath::Clamp(Frame,0.f,float(C.Frames-1));
    const int32 I=FMath::FloorToInt(T);
    FFootballPoseSample S;
    S.A=Data.GetData()+(C.Offset+I)*Stride;
    S.B=I+1<C.Frames?S.A+Stride:S.A;
    S.Alpha=T-I;
    S.Mirror=Mirror;
    auto Read=[&](int32 K){
        return FMath::Lerp(ReadMotion<float>(S.A+K),ReadMotion<float>(S.B+K),S.Alpha);
    };
    const float H=Mirror?-1.f:1.f;
    S.Root=FVector(H*Read(0),Read(4),Read(8));
    S.Pelvis=FVector(H*Read(12),Read(16),Read(20));
    S.ReviewBall=FVector(H*Read(24),Read(28),Read(32));
    return S;
}

FQuat FFootballPoseSample::Rotation(int Index) const
{
    const int32 K=36+Index*8;
    const FQuat Start=ReadJoint(A+K,Mirror);
    if(Alpha<.0001f)return Start.GetNormalized();
    return FQuat::FastLerp(Start,ReadJoint(B+K,Mirror),Alpha).GetNormalized();
}

bool FFootballRigBinding::Init(const FReferenceSkeleton& Ref)
{
    Joints.Reset();
    const auto& Bank=FPlayerMotionBank::Get();
    if(Bank.Count()==0)return false;
    Root=Ref.FindBoneIndex(TEXT("root"));
    Pelvis=Ref.FindBoneIndex(TEXT("pelvis"));
    const int Spine=Ref.FindBoneIndex(TEXT("spine_01"));
    if(Root<0 || Pelvis<0 || Spine<0)return false;
    int32 Found=0;
    for(int32 I=0;I<Ref.GetNum();++I){
        FJoint& J=Joints.AddDefaulted_GetRef();
        J.Parent=Ref.GetParentIndex(I);
        J.Rest=Ref.GetRefBonePose()[I];
        const FName Name=Ref.GetBoneName(I);
        FString Other=Name.ToString();
        if(Other.EndsWith(TEXT("_l")))Other[Other.Len()-1]='r';
        else if(Other.EndsWith(TEXT("_r")))Other[Other.Len()-1]='l';
        J.Track[0]=Bank.Joints.IndexOfByKey(Name);
        J.Track[1]=Bank.Joints.IndexOfByKey(FName(*Other));
        if(J.Track[0]>=0 && J.Track[1]>=0)++Found;
        J.Upper=I==Spine || (J.Parent>=0 && Joints[J.Parent].Upper);
        const FQuat Parent=J.Parent>=0?Joints[J.Parent].Bind:FQuat::Identity;
        J.InverseParent=Parent.Inverse();
        const FVector ParentScale=J.Parent<0 ? FVector::OneVector : Joints[J.Parent].BindScale;
        J.BindScale=ParentScale*J.Rest.GetScale3D();
        if(I==Pelvis){
            if(ParentScale.GetAbsMin()<UE_SMALL_NUMBER)return false;
            // The UE importer can retain the metre-to-centimetre conversion
            // above pelvis. Samples are already in cm, including on mirrored rigs.
            PelvisUnit=FVector::OneVector/ParentScale;
        }
        J.Bind=(Parent*J.Rest.GetRotation()).GetNormalized();
    }
    if(Found!=Bank.Joints.Num()){
        UE_LOG(LogTemp,Error,TEXT("PlayerMotionBank bone mismatch %d/%d"),Found,Bank.Joints.Num());
        Joints.Reset();
        return false;
    }
    return true;
}

bool FFootballRigBinding::Apply(const FFootballPoseSample& S,TArray<FTransform>& Bones,
                               bool RootYaw,float Weight,bool UpperOnly,const FStrideBlend* Mix) const
{
    if(!S.A || Joints.IsEmpty() || Joints.Num()!=Bones.Num() || Weight<=0.f)return false;
    FFootballPoseSample Others[3];
    FVector PelvisOffset=S.Pelvis;
    const int Count=Mix?Mix->Count:0;
    if(Count>1){
        PelvisOffset*=Mix->Weights[0];
        for(int N=1;N<Count;N++){
            const auto* C=Mix->Clips[N];
            Others[N-1]=FPlayerMotionBank::Get().At(*C,Mix->Phase*(C->Frames-1));
            PelvisOffset+=Others[N-1].Pelvis*Mix->Weights[N];
        }
    }
    if(Weight<1.f){
        for(int I=Bones.Num()-1;I>=0;--I){
            const FJoint& J=Joints[I];
            if((!UpperOnly || J.Upper) && J.Parent>=0)Bones[I]=Bones[I].GetRelativeTransform(Bones[J.Parent]);
        }
    }
    for(int I=0;I<Bones.Num();++I){
        const FJoint& J=Joints[I];
        if(UpperOnly && !J.Upper)continue;
        FTransform Local=J.Rest;
        const int N=J.Track[S.Mirror?1:0];
        if(N>=0 && (I!=Root || RootYaw)){
            FQuat Q=S.Rotation(N);
            if(Count>1){
                FQuat Blended=Q*double(Mix->Weights[0]);
                for(int K=1;K<Count;K++){
                    const FQuat Other=Others[K-1].Rotation(N);
                    Blended+=Other*double((Q|Other)<0.?-Mix->Weights[K]:Mix->Weights[K]);
                }
                Q=Blended.GetNormalized();
            }
            Local.SetRotation((J.InverseParent*Q*J.Bind).GetNormalized());
        }
        if(I==Pelvis)Local.AddToTranslation(J.InverseParent.RotateVector(PelvisOffset)*PelvisUnit);
        if(Weight<1.f)Local.BlendWith(Bones[I],1.f-Weight);
        Bones[I]=J.Parent<0?Local:Local*Bones[J.Parent];
    }
    return true;
}

void FStrideBlend::Prepare(const FVector& LocalVelocity)
{
    Count=0;Length=0;
    const float Speed=LocalVelocity.Size2D();
    if(Speed<.22f)return;
    // Cache the immutable addresses only after the complete bank has been loaded.
    struct FField {
        const FFootballClip* Samples[3][8]{};
        FField(){
            static const TCHAR* Tiers[]={TEXT("Walk"),TEXT("Jog"),TEXT("Sprint")};
            for(int T=0;T<3;T++)for(int I=0;I<8;I++){
                const FString Name=FString::Printf(TEXT("Stride%s%d"),Tiers[T],I);
                Samples[T][I]=FPlayerMotionBank::Get().Find(FName(*Name));
            }
        }
    };
    static const FField Table;
    const double Heading=FMath::Atan2(LocalVelocity.Y,LocalVelocity.X)*(4./UE_DOUBLE_PI)+8.;
    const int First=FMath::FloorToInt(Heading);
    const float U=Heading-First;
    const int Pace=Speed<3.8f?0:1;
    const float V=Pace?FMath::SmoothStep(4.55f,7.05f,Speed):FMath::SmoothStep(1.46f,3.35f,Speed);
    float Total=0;
    for(int T=0;T<2;T++)for(int I=0;I<2;I++){
        const float Gain=(I?U:1.f-U)*(T?V:1.f-V);
        if(Gain<.002f)continue;
        const auto* C=Table.Samples[Pace+T][(First+I)&7];
        if(!C || C->StrideCM<=0){Count=0;Length=0;return;}
        Length+=C->StrideCM*Gain;Total+=Gain;
        Clips[Count]=C;Weights[Count]=Gain;
        if(Count>0 && Gain>Weights[0]){
            Swap(Clips[Count],Clips[0]);
            Swap(Weights[Count],Weights[0]);
        }
        ++Count;
    }
    if(Count>0){
        Length/=Total;
        for(int K=0;K<Count;K++)Weights[K]/=Total;
    }
}
