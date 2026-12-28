#include "PlayingSurface.h"
#include "FootballPlayerActor.h"
#include "FootballMatchManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace PitchField
{
    constexpr int W=896,H=592;
    constexpr double CellsPerMetre=8.;
}
APlayingSurface::APlayingSurface()
{
    PrimaryActorTick.bCanEverTick=false;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
    RootComponent->SetMobility(EComponentMobility::Static);
    Blades=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Blades"));
    Drifts=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Drifts"));
    Drops=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Drops"));
    Mud=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Mud"));
    Chaff=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Chaff"));
    for (auto* C:{Blades.Get(),Drifts.Get(),Drops.Get(),Mud.Get(),Chaff.Get()})
    {
        C->SetupAttachment(RootComponent);
        C->SetMobility((C==Blades.Get()||C==Drifts.Get())?EComponentMobility::Static:EComponentMobility::Movable);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetCanEverAffectNavigation(false);
        C->SetCastShadow(false);
        C->SetVisibleInRayTracing(false);
        C->bAffectDistanceFieldLighting=false;
    }
    Blades->SetCullDistances(260,440);
    Drifts->SetCullDistances(550,890);
}
void APlayingSurface::Bind(UMaterialInstanceDynamic* M)
{
    using namespace PitchField;
    if (!Impressions)
    {
        Impressions=UTexture2D::CreateTransient(W,H,PF_B8G8R8A8);
        Impressions->SRGB=false;
        Impressions->NeverStream=true;
        Impressions->Filter=TF_Bilinear;
        Impressions->AddressX=TA_Clamp;
        Impressions->AddressY=TA_Clamp;
        Impressions->UpdateResource();
        Micro=UTexture2D::CreateTransient(512,512,PF_B8G8R8A8);
        Micro->SRGB=false; Micro->NeverStream=true;
        Micro->Filter=TF_Bilinear; Micro->AddressX=TA_Clamp; Micro->AddressY=TA_Clamp;
        Micro->UpdateResource();
        ResetPitch();
    }
    M->SetTextureParameterValue(TEXT("Imprints"),Impressions);
    M->SetTextureParameterValue(TEXT("ContactDetail"),Micro);
    Materials.AddUnique(M);
}
void APlayingSurface::Upload()
{
    using namespace PitchField;
    if (ChangedField.Width()<=0 || ChangedField.Height()<=0) return;
    // One packed sub-rectangle, with aligned row stride and zero source
    // offsets on Metal. The render thread owns this copy until completion.
    const int X=ChangedField.Min.X & ~63, Y=ChangedField.Min.Y;
    const int Width=FMath::Min(W,(ChangedField.Max.X+63)&~63)-X;
    const int Height=ChangedField.Height();
    const uint32 Stride=Width*sizeof(FColor);
    auto* Region=new FUpdateTextureRegion2D(X,Y,0,0,Width,Height);
    uint8* Copy=static_cast<uint8*>(FMemory::Malloc(Stride*Height));
    if(Width==W) FMemory::Memcpy(Copy,Field.GetData()+Y*W,Stride*Height);
    else for(int I=0; I<Height; ++I)
        FMemory::Memcpy(Copy+I*Stride,Field.GetData()+(Y+I)*W+X,Stride);
    UploadedBytes+=Stride*Height;
    ++UploadCount;
    ChangedField=FIntRect(W,H,0,0);
    Impressions->UpdateTextureRegions(0,1,Region,Stride,sizeof(FColor),Copy,
        [](uint8* Data,const FUpdateTextureRegion2D* Rect){FMemory::Free(Data);delete Rect;});
}
void APlayingSurface::ResetPitch()
{
    Clock=0;Marks.Reset();Bits.Reset();LastCenter={-99999,-99999};
    Drops->ClearInstances();Chaff->ClearInstances();Mud->ClearInstances();
    Field.Init(FColor::White,PitchField::W*PitchField::H);
    RecoverRows.Init(FIntPoint(PitchField::W,0),PitchField::H);
    ChangedField=FIntRect(0,0,PitchField::W,PitchField::H);
    UploadedBytes=0; UploadCount=0;
    FMemory::Memzero(ToStep); FMemory::Memzero(Left);FMemory::Memzero(Planted);
    WasRolling=false;LastLanding=0;PreviousHalf=0;LastMinute=-1;Elapsed=Recovery=0;
    for (UMaterialInstanceDynamic* M:Materials) M->SetScalarParameterValue(TEXT("Progress"),0.f);
    if (Impressions) Upload();
}
// RGB stores remaining turf cover, elastic rebound and loose snow. White is pristine.
void APlayingSurface::Stroke(FVector2D A,FVector2D B,bool Ball,bool Slide,float Wet)
{
    using namespace PitchField;
    if (FVector2D::DistSquared(A,B)>25.) return;
    Print(A,B,Ball?2:(Slide?1:0),Wet);
    const int N=FMath::Max(1,FMath::CeilToInt((B-A).Size()*CellsPerMetre));
    const float Radius=Ball?1.05f:Slide?3.4f:1.38f;
    for (int I=1;I<=N;++I)
    {
        const auto P=(A+(B-A)*(double(I)/N))*CellsPerMetre+FVector2D(W*.5,H*.5);
        const int CX=FMath::FloorToInt(P.X), CY=FMath::FloorToInt(P.Y);
        const int Range=FMath::CeilToInt(Radius);
        for (int Y=FMath::Max(0,CY-Range);Y<=FMath::Min(H-1,CY+Range);++Y)
        for (int X=FMath::Max(0,CX-Range);X<=FMath::Min(W-1,CX+Range);++X)
        {
            const float K=1.f-float(FVector2D::Distance(P,FVector2D(X+.5,Y+.5)))/Radius;
            if (K<=0) continue;
            auto& Span=RecoverRows[Y];
            Span.X=FMath::Min(Span.X,X);
            Span.Y=FMath::Max(Span.Y,X+1);
            ChangedField.Min=ChangedField.Min.ComponentMin(FIntPoint(X,Y));
            ChangedField.Max=ChangedField.Max.ComponentMax(FIntPoint(X+1,Y+1));
            auto& V=Field[Y*W+X];
            const auto Lower=[K](int Old,float Amount){return uint8(FMath::Max(0,Old-FMath::RoundToInt(K*Amount)));};
            V.R=Lower(V.R,Ball?.25f:(Slide?32.f:12.f)*(1+Wet));
            V.G=Lower(V.G,Ball?60:165);
            V.B=Lower(V.B,Ball?190:238);
        }
    }
}
FVector APlayingSurface::RecentContact() const
{
    int Best=0,Score=0;
    for (int I=0;I<Field.Num();++I)
    {
        const auto& V=Field[I];
        const int Weight=(255-V.B)*2+(255-V.R);
        if (Weight>Score) {Best=I;Score=Weight;}
    }
    using namespace PitchField;
    return Score ? FVector((Best%W+.5-W*.5)*12.5,(Best/W+.5-H*.5)*12.5,0) : FVector::ZeroVector;
}
// Keep a bounded, world-space history even in broadcast view. Rasterize only at ground level.
void APlayingSurface::Print(FVector2D A,FVector2D B,int Kind,float Wet,bool Emit)
{
    const double D=(B-A).Size();
    if (D>5. || D<.001) return;
    const FVector2D Dir=(B-A)/D;
    const FVector2D Mid=(A+B)*50.;
    if (Marks.Num()>=2048) Marks.RemoveAt(0,256,EAllowShrinking::No);
    Marks.Add({Mid,Dir,float(D*50.),Clock,Kind});
    if (!Emit || FVector2D::DistSquared(EyeXY,Mid)>1500.*1500. || EyeHeight>950.f) return;
    const double Pool=FMath::Clamp((.5+.25*FMath::Sin(.017*Mid.X+.0038*Mid.Y)+.25*FMath::Sin(.021*Mid.Y)-.59)*3.6,0.,1.);
    const float Film=Wet*Wet*(.34f+.66f*Pool);
    const int Count=Kind==1?30:(Wet>.15f?FMath::RoundToInt((Kind==2?22.f:28.f)*Film):0);
    for (int I=0;I<Count && Bits.Num()<144;++I)
    {
        const int Material=Kind==1 ? (Wet>.35f && I%3==0?0:1+I%2) : 0;
        const FVector2D Side(-Dir.Y,Dir.X);
        const FVector2D Origin=Mid+Side*Random.FRandRange(-6,6)+Dir*Random.FRandRange(-D*38,D*38);
        const FVector2D Speed=Dir*Random.FRandRange(Kind==2?-134:-63,Kind==1?240:62)+Side*Random.FRandRange(-145,145);
        Bits.Add({FVector(Origin,2.5),FVector(Speed,Random.FRandRange(52,Kind==1?298:88+128*Film)),Random.FRandRange(.38f,1.05f),Material});
    }
}
void APlayingSurface::Particles(float Dt)
{
    if (Bits.IsEmpty()) return;
    UInstancedStaticMeshComponent* Parts[]={Drops.Get(),Mud.Get(),Chaff.Get()};
    TArray<FTransform> Transforms[3];
    for (int I=Bits.Num()-1;I>=0;--I)
    {
        auto& B=Bits[I];
        B.Pos+=B.Vel*Dt;B.Pos.Z-=490.*Dt*Dt;B.Vel.Z-=980.*Dt;
        if (B.Pos.Z<1.) {Bits.RemoveAtSwap(I,1,EAllowShrinking::No);continue;}
        FVector Size=B.Kind==0?FVector(1.6,.43,.43):(B.Kind==1?FVector(2.3,1.35,.9):FVector(4.3,.65,.33));
        auto Rotation=B.Vel.Rotation();
        if (B.Kind) Rotation.Pitch+=B.Pos.Z*7.;
        Transforms[B.Kind].Emplace(Rotation,B.Pos,Size*(B.Scale*.02));
    }
    for(int I=0;I<3;++I)
    {
        auto* C=Parts[I];
        if(C->GetInstanceCount()==Transforms[I].Num())
        {
            if (!Transforms[I].IsEmpty()) C->BatchUpdateInstancesTransforms(0,Transforms[I],true,true,true);
        }
        else
        {
            C->ClearInstances();
            if(!Transforms[I].IsEmpty()) C->AddInstances(Transforms[I],false,true,false);
        }
    }
}
void APlayingSurface::Detail(bool Force)
{
    constexpr int N=512;
    constexpr float Step=.625f;
    const FVector2D Center(FMath::GridSnap(EyeXY.X,40.),FMath::GridSnap(EyeXY.Y,40.));
    if(EyeHeight>600.f || (!Force && Center==LastCenter)) return;
    LastCenter=Center;
    TArray<FColor> Pixels;
    Pixels.Init(FColor::White,N*N);
    for(const auto& M:Marks)
    {
        const float Age=Clock-M.Born;
        if (Age>13.f && M.Kind!=1) continue;
        const auto O=(M.At-Center)/Step+FVector2D(N/2,N/2);
        const double L=M.Kind==0?14.:M.Half;
        if(FMath::Max(FMath::Abs(O.X-256.),FMath::Abs(O.Y-256.))>257.+(L+15.)/Step) continue;
        const int Radius=FMath::CeilToInt((L+15.)/Step);
        const int X0=FMath::FloorToInt(O.X),Y0=FMath::FloorToInt(O.Y);
        const float Fade=FMath::Clamp(1.f-Age/13.f,0.f,1.f);
        for(int Y=FMath::Max(0,Y0-Radius);Y<=FMath::Min(N-1,Y0+Radius);++Y)
        for(int X=FMath::Max(0,X0-Radius);X<=FMath::Min(N-1,X0+Radius);++X)
        {
            const FVector2D V=(FVector2D(X+.5,Y+.5)-O)*Step;
            const double U=V.X*M.Dir.X+V.Y*M.Dir.Y;
            const double Side=FMath::Abs(V.Y*M.Dir.X-V.X*M.Dir.Y);
            float Strength=0;double Edge=0;
            if (M.Kind==0)
            {
                // Longitudinal sections and cleat pairs measured from Personmodel/src/mesh.py.
                constexpr double Axis[]={-6.3,-5.6,-3.3,.6,4.2,8.5,12.3,15.,18.2,20.6,22.2,22.7};
                constexpr double Widths[]={1.7,3.2,4.1,4.3,4.3,4.5,5.1,5.4,5.,4.1,2.5,.9};
                const double Along=U*14.45/FMath::Clamp(double(M.Half),12.,17.)+8.2;
                if(Along<Axis[0] || Along>Axis[11]) continue;
                int J=1;while(J<11 && Axis[J]<Along) ++J;
                double Width=FMath::Lerp(Widths[J-1],Widths[J],(Along-Axis[J-1])/(Axis[J]-Axis[J-1]));
                const double Cap=FMath::Min(Along-Axis[0],Axis[11]-Along);
                Width*=FMath::Sqrt(FMath::Clamp(Cap/1.6,0.,1.));
                const double Arch=FMath::Exp(-FMath::Square((Along-5.)/4.));
                Width-=.88*Arch;
                Strength=(.59-.22*Arch)*FMath::SmoothStep(-.75,1.05,Width-Side+.36*FMath::PerlinNoise2D(V*.32));
                for(double Stud:{-3.2,1.3,11.4,15.3,18.5})
                    Strength=FMath::Max(Strength,float(1.-FMath::SmoothStep(.25,1.68,FMath::Square(Along-Stud)+FMath::Square(Side-(Stud<2?2.2:3.2)))));
            }
            else
            {
                const double End=FMath::Max(0.,FMath::Abs(U)-L);
                Edge=FMath::PerlinNoise2D((V+M.At)*.185);
                const float Width=M.Kind==1?(8.f+6.f*Edge+3.f*FMath::PerlinNoise2D((V+M.At)*.49))*(1.-.32*FMath::Abs(U)/(L+15.)):3.6f;
                Strength=FMath::Clamp(float(1.-(Side*Side+End*End)/(Width*Width)),0.f,1.f);
            }
            auto& C=Pixels[Y*N+X];
            if (M.Kind==1) C.R=FMath::Min(C.R,uint8(255-Strength*FMath::Clamp(179.+125.*Edge,92.,245.)));
            C.G=FMath::Min(C.G,uint8(255-Strength*Fade*210));
            const float Press=Strength*Fade;
            const float Old=1.f-C.B/255.f;
            const float Compaction=FMath::Max(Press,Old)+.16f*FMath::Min(Press,Old)*(1.f-FMath::Max(Press,Old));
            C.B=uint8(255*(1.f-FMath::Clamp(Compaction,0.f,1.f)));
        }
    }
    auto* Region=new FUpdateTextureRegion2D(0,0,0,0,N,N);
    auto* Copy=static_cast<uint8*>(FMemory::Malloc(N*N*4));
    FMemory::Memcpy(Copy,Pixels.GetData(),N*N*4);
    Micro->UpdateTextureRegions(0,1,Region,N*4,4,Copy,
        [](uint8* Data,const FUpdateTextureRegion2D* Rect){FMemory::Free(Data);delete Rect;});
    for(UMaterialInstanceDynamic* M:Materials) M->SetVectorParameterValue(TEXT("FootCenter"),FLinearColor(Center.X,Center.Y,1,1));
}
#if WITH_EDITOR
void APlayingSurface::ReviewContact(int Kind)
{
    if(Kind==3) {Print({1.42,3.07},{1.58,3.13},0,1,true);}
    else if(Kind==0)
    {
        for(int I=-1;I<=1;++I)
        {
            const FVector2D At(1.5+(I==0?.1:-.1),3.1+I*.48);
            Print(At-FVector2D(0,.065),At+FVector2D(0,.065),0,1,false);
        }
    }
    else
    {
        Print({1.02,3.1},{1.96,3.1},Kind,1,true);
        if(Kind==1) Print({1.2,3.22},{1.72,3.17},Kind,1,true);

    }
    Detail(true);
}
#endif

void APlayingSurface::Advance(float Seconds,float Rain,float Snow)
{
    if (!Impressions) return;
    // Skip both batches above their maximum draw height, including in shadow passes.
    // Keep the contact history alive during broadcast shots and replays.
    float Height=0.f;
    if (GetWorld()->GetNumPlayerControllers()==1)
    {
        if (const auto* PC=GetWorld()->GetFirstPlayerController())
        {
            FVector Eye; FRotator View;
            PC->GetPlayerViewPoint(Eye,View);
            Height=FMath::Abs(Eye.Z);
            const auto Look=Eye+View.Vector()*FMath::Clamp(Height,45.f,120.f);
            EyeXY={Look.X,Look.Y};
        }
    }
    const bool ShowGrass=Height<(Blades->IsVisible()?525.f:460.f);
    const bool ShowSnow=Snow>.028f && Height<(Drifts->IsVisible()?980.f:915.f);
    if (Blades->IsVisible()!=ShowGrass) Blades->SetVisibility(ShowGrass);
    if (Drifts->IsVisible()!=ShowSnow) Drifts->SetVisibility(ShowSnow);
    EyeHeight=Height;
    if (!Manager.IsValid() || !Manager->IsMatchPaused()) Particles(Seconds);
    // A forced refresh later in this frame will also pick up the new
    // camera centre. Do not rasterize that same patch twice.
    const bool Advancing=Manager.IsValid() && Manager->GetViewMode()==EAppViewMode::Live3DMatch &&
        !Manager->IsMatchPaused() && InGame && Elapsed+Seconds>=.125f &&
        Manager->GetSimWorld().Phase==YSim::EMatchPhase::LivePlay &&
        Manager->GetSimWorld().MatchMinutes>LastMinute;
    if ((ShowGrass || ShowSnow) && !Advancing) Detail(false);
    if (!Manager.IsValid())
    {
        TActorIterator<AFootballMatchManager> It(GetWorld());
        if (!It) return;
        Manager=*It;
    }
    if (Manager->GetViewMode()!=EAppViewMode::Live3DMatch)
    {
        if (InGame) { ResetPitch(); InGame=false; }
        return;
    }
    if (Manager->IsMatchPaused()) return;
    const auto& W=Manager->GetSimWorld();
    if (!InGame || W.MatchMinutes<LastMinute-.05f) {ResetPitch();InGame=true;}
    Elapsed+=Seconds;
    if (Elapsed<.125f) return;
    if (W.Phase!=YSim::EMatchPhase::LivePlay || (W.MatchMinutes==LastMinute && W.Clock().Announced<0))
    {
        PreviousHalf=0;WasRolling=false;LastLanding=W.Ball.LandingSerial;Elapsed=0;
        return;
    }
    Clock+=Elapsed; Recovery+=Elapsed;Elapsed=0;
    if (Recovery>=.5f)
    {
        Recovery=0;
        const int Refill=Snow>.1f?10:32;
        for(int Y=0;Y<PitchField::H;++Y)
        {
            auto& Span=RecoverRows[Y];
            if (Span.X>=Span.Y) continue;
            ChangedField.Min=ChangedField.Min.ComponentMin(FIntPoint(Span.X,Y));
            ChangedField.Max=ChangedField.Max.ComponentMax(FIntPoint(Span.Y,Y+1));
            FIntPoint Next(PitchField::W,0);
            for(int X=Span.X; X<Span.Y; ++X)
            {
                auto& V=Field[Y*PitchField::W+X];
                V.G=uint8(FMath::Min(255,V.G+21));
                V.B=uint8(FMath::Min(255,V.B+Refill));
                if(V.G!=255 || V.B!=255)
                {
                    Next.X=FMath::Min(X,Next.X);
                    Next.Y=X+1;
                }
            }
            Span=Next;
        }
    }
    // Preserve short-lived bounces between 8 Hz turf samples. Never draw the aerial chord.
    const auto& B=W.Ball;
    const bool Landed=B.LandingSerial!=LastLanding;
    const bool Rolling=B.Pos.Z<=YSim::BallRadius+.006f && FMath::Abs(B.Vel.Z)<.35f;
    if (W.Half==PreviousHalf && Landed)
    {
        const FVector2D At(B.LandingPos.X,B.LandingPos.Y);
        FVector2D Dir(B.LandingVel.X,B.LandingVel.Y);
        if(!Dir.Normalize()) Dir={1.,0.};
        const double R=FMath::Clamp(-.012*B.LandingVel.Z,.025,.095);
        Stroke(At-Dir*R,At+Dir*R,true,false,Rain);
    }
    LastLanding=B.LandingSerial;
    for (int I=0;I<=22;++I)
    {
        const bool Ball=I==22;
        const auto& Pos=Ball?W.Ball.Pos:W.Players[I].Pos;
        const FVector2D P(Pos.X,Pos.Y);
        if (W.Half==PreviousHalf && (Ball?(Rolling && WasRolling && !Landed):Pos.Z<.18f) && FVector2D::DistSquared(Last[I],P)>.001)
        {
            const bool Slide=!Ball && W.Players[I].AnimState==YSim::EActionAnim::SlideTackle;
            const double D=(P-Last[I]).Size();
            FVector Heel,Toe;
            if (Ball || Slide) Stroke(Last[I],P,Ball,Slide,Rain);
            else if (auto* Model=Manager->AthleteAt(I); Model && D<5. && Model->BootEnds(0,Heel,Toe))
            {
                for(int S=0;S<2;++S)
                {
                    if(S) Model->BootEnds(S,Heel,Toe);
                    bool& Down=Planted[I*2+S];
                    const double H=FMath::Min(Heel.Z,Toe.Z);
                    if(!Down && H<6.)
                    {
                        Stroke(FVector2D(Heel)*.01,FVector2D(Toe)*.01,false,false,Rain);
                        Down=true;
                    }
                    if(H>7.8) Down=false;
                }
            }
            else if (D<5.)
            {
                const FVector2D Dir=(P-Last[I])/D;
                const double Stride=FMath::Clamp(.4+D*.44,.42,1.14);
                for (; ToStep[I]<D; ToStep[I]+=Stride)
                {
                    const FVector2D Sole=Last[I]+Dir*ToStep[I]+FVector2D(-Dir.Y,Dir.X)*(Left[I]?.094:-.094);
                    Stroke(Sole-Dir*.065,Sole+Dir*.065,false,false,Rain);
                    Left[I]=!Left[I];
                }
                ToStep[I]-=D;
            }
        }
        Last[I]=P;
    }
    if (int(W.MatchMinutes/15)!=int(LastMinute/15))
    {
        int Touched=0;
        for (const auto& V:Field) Touched+=V.R<255;
        UE_LOG(LogTemp,Display,TEXT("Surface59 uploads=%d bytes=%llu fullBytes=%llu"),UploadCount,
            (unsigned long long)UploadedBytes,(unsigned long long)UploadCount*PitchField::W*PitchField::H*4ull);
        UE_LOG(LogTemp,Display,TEXT("Turf minute %.2f worn cells %d"),W.MatchMinutes,Touched);
    }
    if (ShowGrass || ShowSnow) Detail(true);
    WasRolling=Rolling;PreviousHalf=W.Half;LastMinute=W.MatchMinutes;
    for (UMaterialInstanceDynamic* M:Materials) M->SetScalarParameterValue(TEXT("Progress"),LastMinute/90.f);
    Upload();
}
