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

namespace
{
bool ReadTurfTable(const TArray<TSharedPtr<FJsonValue>>& Rows,FFootballClip& Take)
{
    using FArray = TArray<TSharedPtr<FJsonValue>>;
    auto Finite=[](const TSharedPtr<FJsonValue>& V,double& X){
        return V.IsValid() && V->Type==EJson::Number && V->TryGetNumber(X) && FMath::IsFinite(X);
    };
    double Start=0.;
    if(Rows.Num()<2 || !Finite(Rows[0],Start) || Start<0. || Start+Rows.Num()-1>Take.Frames ||
       Start!=int32(Start))return false;
    Take.FloorStart=int32(Start);
    Take.FloorFrames.Reserve(Rows.Num()-1);
    for(int32 I=1;I<Rows.Num();++I){
        const FArray* Items=nullptr;
        if(!Rows[I].IsValid() || !Rows[I]->TryGetArray(Items) ||
           Items->IsEmpty() || Items->Num()>129)return false;
        auto& Row=Take.FloorFrames.AddDefaulted_GetRef();
        double Z=0.;
        if(!Finite((*Items)[0],Z) || FMath::Abs(Z)>32.)return false;
        Row.Base=float(Z);
        Row.First=Take.FloorPoints.Num();
        for(int32 J=1;J<Items->Num();++J){
            const FArray* Terms=nullptr;
            const auto& Item=(*Items)[J];
            if(!Item.IsValid() || !Item->TryGetArray(Terms) || Terms->Num()<2 ||
               Terms->Num()>26 || (Terms->Num()&1))return false;
            double Id=0.,Height=0.;
            if(!Finite((*Terms)[0],Id) || Id<0. || Id>4. || int32(Id)!=Id ||
               !Finite((*Terms)[1],Height) || FMath::Abs(Height)>64.)return false;
            auto& Point=Take.FloorPoints.AddDefaulted_GetRef();
            Point.Part=uint8(Id);
            Point.Height=float(Height);
            int32 Previous=-1;
            for(int32 K=2;K<Terms->Num();K+=2){
                double Axis=0.,Coeff=0.;
                if(!Finite((*Terms)[K],Axis) || Axis<0. || Axis>=12. || int32(Axis)!=Axis ||
                   Axis<=Previous || !Finite((*Terms)[K+1],Coeff) || FMath::Abs(Coeff)>256.)return false;
                Previous=int32(Axis);
                Point.Delta[Previous]=float(Coeff);
            }
        }
        Row.Last=Take.FloorPoints.Num();
    }
    return !Take.FloorPoints.IsEmpty();
}

bool ReadGloveTable(const TArray<TSharedPtr<FJsonValue>>& Rows,FFootballClip& Take)
{
    double First=0.;
    if(!Take.HasBall || Take.Contacts.IsEmpty() || Rows.Num()<3 ||
       !Rows[0].IsValid() || !Rows[0]->TryGetNumber(First) || First!=Take.Contacts[0] ||
       First+Rows.Num()-1>Take.Frames)return false;
    Take.CradleStart=int32(First);
    Take.Cradle.Reserve(Rows.Num()-1);
    for(int32 I=1;I<Rows.Num();++I){
        const TArray<TSharedPtr<FJsonValue>>* Row=nullptr;
        if(!Rows[I].IsValid() || !Rows[I]->TryGetArray(Row) || Row->Num()!=18)return false;
        auto& Sample=Take.Cradle.AddDefaulted_GetRef();
        int32 J=0;
        for(auto& Side:Sample.Relative){
            for(FVector& V:Side){
                for(int32 Axis=0;Axis<3;++Axis){
                    const auto& N=(*Row)[J++];
                    double D=0.;
                    if(!N.IsValid() || !N->TryGetNumber(D) || !FMath::IsFinite(D))return false;
                    V[Axis]=D;
                }
                if(V.SizeSquared()>=2500.)return false;
            }
        }
    }
    return true;
}

bool ReadTouchSkin(const TArray<TSharedPtr<FJsonValue>>& Values, FFootballClip& Take)
{
    if(Values.Num()!=Take.Contacts.Num() || !Take.HasBall)return false;
    auto Number=[](const TSharedPtr<FJsonValue>& V,double& D){
        return V.IsValid() && V->TryGetNumber(D) && FMath::IsFinite(D);
    };
    auto Vector=[&](const TArray<TSharedPtr<FJsonValue>>& Row,int32 I,FVector& Out){
        return Number(Row[I],Out.X) && Number(Row[I+1],Out.Y) && Number(Row[I+2],Out.Z);
    };
    for(const auto& Hit:Values){
        const auto& Row=Hit->AsArray();
        if(Row.Num()!=2 || Row[0]->AsArray().Num()!=3)return false;
        auto& Surface=Take.Surfaces.AddDefaulted_GetRef();
        if(!Vector(Row[0]->AsArray(),0,Surface.Direction) ||
           FMath::Abs(Surface.Direction.SizeSquared()-1.)>.001)return false;
        const auto& Terms=Row[1]->AsArray();
        if(Terms.IsEmpty() || Terms.Num()>8)return false;
        double Total=0.;
        for(const auto& Weight:Terms){
            const auto& Data=Weight->AsArray();
            if(Data.Num()<5 || Data.Num()>49 || (Data.Num()-5)%4!=0)return false;
            auto& T=Surface.Terms.AddDefaulted_GetRef();
            double Index=0.;
            if(!Number(Data[0],Index) || Index<0 || Index>=53 || Index!=int32(Index) ||
               !Number(Data[1],T.Weight) || T.Weight<=0. || T.Weight>1.00001 ||
               !Vector(Data,2,T.Offset) || T.Offset.Size()>110.)return false;
            T.Track=int32(Index);
            Total+=T.Weight;
            for(int32 I=5;I<Data.Num();I+=4){
                auto& Change=T.Changes.AddDefaulted_GetRef();
                if(!Number(Data[I],Index) || Index<0 || Index>=11 || Index!=int32(Index) ||
                   !Vector(Data,I+1,Change.Offset) || Change.Offset.Size()>12.)return false;
                Change.Index=int32(Index);
            }
        }
        if(FMath::Abs(Total-1.)>.0001)return false;
    }
    return true;
}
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
    Meta->TryGetNumberField(TEXT("body_set"),BodyGeneration);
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
        const TArray<TSharedPtr<FJsonValue>>* Registered=nullptr;
        if(V->TryGetArrayField(TEXT("contact_skin"),Registered)){
            if(!ReadTouchSkin(*Registered,C))return false;
        }else if(BodyGeneration>=57 && C.HasBall && !C.Sites.IsEmpty())return false;
        const TArray<TSharedPtr<FJsonValue>>* Holds=nullptr;
        if(V->HasField(TEXT("cradle")) &&
           (!V->TryGetArrayField(TEXT("cradle"),Holds) || !ReadGloveTable(*Holds,C)))return false;
        const TArray<TSharedPtr<FJsonValue>>* Ground=nullptr;
        if(V->HasField(TEXT("floor")) &&
           (!V->TryGetArrayField(TEXT("floor"),Ground) || !ReadTurfTable(*Ground,C)))return false;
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
    Ankle[0]=Ref.FindBoneIndex(TEXT("foot_l"));
    Ankle[1]=Ref.FindBoneIndex(TEXT("foot_r"));
    Wrist[0]=Ref.FindBoneIndex(TEXT("hand_l"));
    Wrist[1]=Ref.FindBoneIndex(TEXT("hand_r"));
    const int Spine=Ref.FindBoneIndex(TEXT("spine_01"));
    if(Root<0 || Pelvis<0 || Spine<0)return false;
    int32 Found=0;
    for(int32 I=0;I<Ref.GetNum();++I){
        FJoint& J=Joints.AddDefaulted_GetRef();
        J.Parent=Ref.GetParentIndex(I);
        J.Rest=Ref.GetRefBonePose()[I];
        const FName Name=Ref.GetBoneName(I);
        FString Other=Name.ToString();
        const FString Stem=Other.EndsWith(TEXT("_l")) || Other.EndsWith(TEXT("_r")) ? Other.LeftChop(2) : Other;
        if(Stem==TEXT("thigh")) J.Volume=ESize::Leg;
        else if(Stem==TEXT("calf")) J.Segment=J.Volume=ESize::Leg;
        else if(Stem==TEXT("foot")) { J.Segment=ESize::Leg; J.Volume=ESize::Boot; }
        else if(Stem==TEXT("ball")) J.Segment=J.Volume=ESize::Boot;
        else if(Stem.StartsWith(TEXT("spine_")) || Stem==TEXT("neck_01") || Stem==TEXT("clavicle")) J.Segment=ESize::Trunk;
        else if(Stem==TEXT("head")) { J.Segment=ESize::Trunk; J.Volume=ESize::Head; }
        else if(Stem==TEXT("upperarm")) J.Volume=ESize::Reach;
        else if(Stem==TEXT("lowerarm")) J.Segment=J.Volume=ESize::Reach;
        else if(Stem==TEXT("hand")){J.Segment=ESize::Reach;J.Volume=ESize::Hand;}
        else if(Stem.StartsWith(TEXT("thumb_")) || Stem.StartsWith(TEXT("index_")) ||
                Stem.StartsWith(TEXT("middle_")) || Stem.StartsWith(TEXT("ring_")) ||
                Stem.StartsWith(TEXT("pinky_")))J.Segment=J.Volume=ESize::Hand;
        if(Other.EndsWith(TEXT("_l")))Other[Other.Len()-1]='r';
        else if(Other.EndsWith(TEXT("_r")))Other[Other.Len()-1]='l';
        J.Track[0]=Bank.Joints.IndexOfByKey(Name);
        J.Track[1]=Bank.Joints.IndexOfByKey(FName(*Other));
        if(J.Track[0]>=0 && J.Track[1]>=0){
            ++Found;
            for(int32 Side=0;Side<2;++Side)ByTrack[Side][J.Track[Side]]=I;
        }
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

void FFootballRigBinding::FitToPlayer(TArray<FTransform>& Bones,const FPlayerProportions& Body) const
{
    if(!Body.HasLengths() || Joints.Num()!=Bones.Num() || !Joints.IsValidIndex(Pelvis))return;
    // Uniform component scales preserve the local axes at elbows and knees. In particular
    // a long forearm does not also stretch a goalkeeper's glove, finger or ball radius.
    const double Ratios[]={1.,Body.Leg,Body.Arm,Body.Boot,Body.Head,Body.Trunk,Body.Hand};
    TArray<FVector,TInlineAllocator<64>> Offset;
    Offset.SetNumUninitialized(Bones.Num());
    for(int32 I=0;I<Bones.Num();++I){
        const FJoint& J=Joints[I];
        const int32 P=J.Parent;
        const FVector V=Bones[I].GetTranslation();
        FVector Move=P<0?FVector::ZeroVector:Offset[P];
        if(I==Pelvis) Move.Z+=Body.PelvisLift(float(V.Z-Bones[Root].GetTranslation().Z));
        else if(P>=0 && J.Segment!=ESize::Unity)
            Move+=(V-Bones[P].GetTranslation()+Offset[P])*(Ratios[int32(J.Segment)]-1.);
        Offset[I]=Move;
        Bones[I].AddToTranslation(Move);
        if(J.Volume!=ESize::Unity)
            Bones[I].MultiplyScale3D(FVector(Ratios[int32(J.Volume)]));
    }
}

bool FFootballRigBinding::Surface(const FFootballClip* Take,int32 Event,const TArray<FTransform>& Bones,
                                bool Mirror,const float* Shapes,FVector& Point,FVector* Normal) const
{
    if(!Take || !Take->Surfaces.IsValidIndex(Event) || Joints.IsEmpty() || Joints.Num()!=Bones.Num())return false;
    const auto& Registered=Take->Surfaces[Event];
    FVector Sum=FVector::ZeroVector;
    for(const auto& T:Registered.Terms){
        const int32 Index=ByTrack[Mirror?1:0][T.Track];
        if(!Joints.IsValidIndex(Index))return false;
        const FJoint& J=Joints[Index];
        if(J.BindScale.GetAbsMin()<UE_SMALL_NUMBER)return false;
        FVector Local=T.Offset;
        for(const auto& Change:T.Changes){
            // Swap only unilateral shorts and hip correctives. Frame controls are bilateral.
            const int32 K=Mirror && Change.Index>=6 && Change.Index<10 ? (Change.Index^1) : Change.Index;
            Local+=Change.Offset*Shapes[K];
        }
        if(Mirror)Local.X*=-1.;
        Sum+=Bones[Index].TransformPosition(J.Bind.UnrotateVector(Local)/J.BindScale)*T.Weight;
    }
    if(Normal){
        const int32 Index=ByTrack[Mirror?1:0][Registered.Terms[0].Track];
        FVector A=Registered.Direction;
        if(Mirror)A.X*=-1.;
        *Normal=Bones[Index].TransformVectorNoScale(Joints[Index].Bind.UnrotateVector(A)).GetSafeNormal();
    }
    Point=Sum;
    return true;
}
