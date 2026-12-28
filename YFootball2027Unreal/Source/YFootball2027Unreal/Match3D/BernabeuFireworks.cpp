#include "Match3D/BernabeuShow.h"
#include "Match3D/BernabeuCanopy.h"
#include "Match3D/MatchdayAtmosphere.h"
#include "Match3D/FootballMatchManager.h"
#include "Data/YFootballGameInstance.h"
#include "Components/PointLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "ProfilingDebugging/CsvProfiler.h"

namespace MadridFire
{
// The stream contains one strip per burning star. The shader samples a delayed
// ballistic trajectory along each strip. No per-frame vertex uploads or actors.
struct FStrips
{
    TArray<FVector> P;
    TArray<FVector2D> Shape, Velocity, Timing, Burn;
    TArray<FColor> Tint;
    TArray<int32> Indices;
    void Trace(FVector Center,FVector StartVelocity,float Delay,float Life,float Tail,int Kind,FColor RGB,int Steps)
    {
        int32 I=P.Num();
        for(int J=0;J<=Steps;++J)
        {
            const float T=float(J)/Steps;
            for(int S:{-1,1})
            {
                P.Add(Center+FVector(T*.15,S*.07,.001));
                Shape.Emplace(T,S*.5+.5);
                Velocity.Emplace(StartVelocity.X,StartVelocity.Y);
                Timing.Emplace(StartVelocity.Z,Delay);
                Burn.Emplace(Life,4.*Kind+Tail);
                Tint.Add(RGB);
            }
            if(J) {Indices.Append({I,I+1,I+2,I+1,I+3,I+2}); I+=2;}
        }
    }
};
struct FShell
{
    FVector Center; float At,Size; int Shape;
};
// Height in centimetres. The lowest firework is above the closed fabric.
// Main colours are warm gold, ivory and blue. The trophy has a final gold fan.
inline TArray<FShell> Layout(int Mode)
{
    if(Mode==0) return {
        {{-6060,2270,10960},.89f,1560,1},{{6060,-2270,10960},1.16f,1560,1},
        {{-2640,-910,12770},1.76f,2040,0},{{2950,1210,11950},2.14f,1810,2},
        {{740,-2410,14210},2.87f,2550,3}};
    if(Mode==1) return {
        {{-3230,420,11150},.62f,1430,1},{{3030,-530,11830},.84f,1510,1},
        {{120,-390,13260},1.39f,2230,0}};
    return {
        {{-6140,-3200,10870},.94f,1740,1},{{5340,3240,11930},1.28f,1960,1},
        {{1500,-1950,12500},1.86f,2110,2},{{-2970,410,12860},2.27f,2390,0},
        {{6020,-2750,11700},2.85f,1550,3},{{-6050,2780,12600},3.19f,1950,3},
        {{535,50,15250},3.83f,2860,0},{{4380,-1780,12390},4.41f,2320,2},
        {{-3520,1580,13570},4.59f,2260,1},{{-490,-2260,15500},5.19f,3170,3},
        {{5300,2320,12300},5.58f,2150,3},{{-5820,-2680,11800},5.73f,2340,3}};
}
static FColor Hue(int Shape,int Layer,int J)
{
    if(Shape==1 && !Layer) return J%4?FColor(35,91,255):FColor(93,175,255);
    if(Shape==2 && !Layer) return J%3?FColor(159,82,255):FColor(255,154,94);
    if(Shape==3) return J%4?FColor(255,134,20):FColor(255,211,62);
    if(Layer) return J%2?FColor(255,234,149):FColor(255,245,214);
    return J%3?FColor(255,121,29):FColor(255,203,92);
}
static FStrips Build(int Mode,bool bDrift)
{
    FStrips Out;
    // Reserve once at level load. No vertex allocation, effects spawning or
    // lighting component registration on the scoring frame.
    const int32 Capacity=Mode==2?36192:Mode==1?10912:16464;
    Out.P.Reserve(Capacity);Out.Indices.Reserve(Capacity*3);
    Out.Shape.Reserve(Capacity);Out.Velocity.Reserve(Capacity);
    Out.Timing.Reserve(Capacity);Out.Burn.Reserve(Capacity);Out.Tint.Reserve(Capacity);
    FRandomStream R(9401+Mode*971);
    const auto Shells=Layout(Mode);
    for(int I=0;I<Shells.Num();++I)
    {
        const auto& S=Shells[I];
        const float Travel=FMath::Min(.95f,S.At-.026f);
        const FVector Launch(S.Center.X*.98,(I&1)?4660.:-4660.,7720.);
        const FVector V=(S.Center-Launch+FVector(0,0,490.*Travel*Travel))/Travel;
        Out.Trace(Launch,V,S.At-Travel,Travel,.194,1,FColor(255,172,54),8);
        for(int Layer=0;Layer<2;++Layer)
        {
            const int Count=Layer?38:(S.Shape==3?128:101);
            for(int J=0;J<Count;++J)
            {
                // A perturbed Fibonacci sphere plus a secondary short, bright core.
                double A=J*2.39996323+R.FRandRange(-.092,.092);
                double Z=1.-2.*(J+.5)/Count;
                double Radius=FMath::Sqrt(1.-Z*Z);
                FVector Star(Radius*FMath::Cos(A),Radius*FMath::Sin(A),Z);
                if(S.Shape==2 && !Layer)
                {
                    A=2.*UE_DOUBLE_PI*J/Count;
                    Star={FMath::Cos(A),.615*FMath::Sin(A),.789*FMath::Sin(A)+R.FRandRange(-.038f,.038f)};
                }
                if(S.Shape==3 && !Layer) Star.Z=.25+.694*Z;
                const float Speed=S.Size*R.FRandRange(.81f,1.19f)*(Layer?.596f:1.18f);
                const float Life=R.FRandRange(.85f,1.28f)*(Layer?.751f:(S.Shape==3?1.94f:1.493f));
                const float Tail=Layer?.095f:(S.Shape==3?.52f:.275f);
                const float Birth=S.At+R.FRandRange(-.029f,.051f);
                Out.Trace(S.Center,Star*Speed,Birth,Life,Tail,
                    Layer?2:0,Hue(S.Shape,Layer,J),Layer?3:7);
                if(!Layer && J%5==1)
                {
                    const float BreakAt=.744;
                    const FVector Split=S.Center+Star*Speed*((1.-FMath::Exp(-.83*BreakAt))/.83)-FVector(0,0,490.*BreakAt*BreakAt);
                    const double Gain=bDrift?FMath::Exp(-.83*BreakAt):.38;
                    Out.Trace(Split,Star*(Speed*Gain)+R.VRand()*260.-FVector(0,0,bDrift?980.*BreakAt:571.),
                        Birth+BreakAt,Life*.572f,.112f,bDrift?6:2,Hue(S.Shape,1,J),4);
                }
            }
        }
        // Radial afterglow and a thin drifting smoke cloud, on separate timescales.
        Out.Trace(S.Center,FVector::ZeroVector,S.At,.332f,.016f,3,Hue(S.Shape,0,I),1);
        for(int J=0;J<5;++J)
            Out.Trace(S.Center+R.VRand()*330.,R.VRand()*235.,S.At+.084f*J,2.789f,.11f,4,Hue(S.Shape,0,J),1);
    }
    // Cold spark jets at the edge of the playing area, even under a closed roof.
    // The trajectories point away from the markings. No collision components.
    for(int K=0;K<8;++K)
    {
        const int SX=(K&1)?1:-1,SY=(K&2)?1:-1;
        const FVector Base(5492*SX,(K&4?1920:3210)*SY,42);
        const int Count=Mode==2?92:Mode?39:61;
        for(int J=0;J<Count;++J)
        {
            const double Speed=R.FRandRange(671.f,1271.f);
            const float Delay=.06f*(K%4)+R.FRandRange(0.f,Mode==2?4.86f:Mode?1.04f:2.19f);
            const FVector Trajectory(SX*R.FRandRange(0,76),SY*R.FRandRange(-152,179),Speed);
            Out.Trace(Base,Trajectory,Delay,R.FRandRange(.54f,1.12f),R.FRandRange(.09f,.22f),5,Hue(3,0,J),4);
        }
    }
    return Out;
}
}
void ABernabeuShow::PrepareCelebration()
{
    if(!BurstFinish) return;
    for(int Mode=0;Mode<3;++Mode)
    {
        const auto Strips=MadridFire::Build(Mode,MembraneFinish!=nullptr);
        auto* C=NewObject<UProceduralMeshComponent>(this);
        C->SetMobility(EComponentMobility::Movable);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetCanEverAffectNavigation(false);
        C->SetCastShadow(false);
        C->SetVisibleInRayTracing(false);
        C->SetVisibility(false);
        C->SetBoundsScale(2.49f);
        auto* M=UMaterialInstanceDynamic::Create(BurstFinish,this);
        M->SetScalarParameterValue(TEXT("Age"),-1);
        C->SetMaterial(0,M);
        C->CreateMeshSection(0,Strips.P,Strips.Indices,TArray<FVector>(),Strips.Shape,Strips.Velocity,
            Strips.Timing,Strips.Burn,Strips.Tint,TArray<FProcMeshTangent>(),false);
        C->RegisterComponent();Bursts.Add(C);Fire.Add(M);
        UE_LOG(LogTemp,Display,TEXT("MADRID54 ready cue=%d vertices=%d triangles=%d"),Mode,Strips.P.Num(),Strips.Indices.Num()/3);
    }
    for(int I=0;I<4;++I)
    {
        auto* Light=NewObject<UPointLightComponent>(this);
        Light->SetMobility(EComponentMobility::Movable);
        Light->SetWorldLocation(FVector(I&1?5550:-5550,I&2?3370:-3370,7320));
        Light->SetIntensityUnits(ELightUnits::Candelas);
        Light->SetSourceRadius(270);
        Light->SetAttenuationRadius(6040);
        Light->SetCastShadows(false);
        Light->SetIntensity(0);
        Light->RegisterComponent();Reflected.Add(Light);
    }
}
void ABernabeuShow::PlayCelebration(EMadridCelebration Cue)
{
    const int I=int32(Cue);
    if(!Fire.IsValidIndex(I)) return;
    if(const auto* S=GetGameInstance()->GetSubsystem<UBernabeuSettings>(); S && !S->bEffects) return;
    StopCelebration();
    Active=Cue;Age=0;
    LastBreeze=LastMist=LastEvening=-1.f;
    Fire[I]->SetScalarParameterValue(TEXT("Age"),0.f);
    Bursts[I]->SetVisibility(true);
    UE_LOG(LogTemp,Display,TEXT("MADRID54 play cue=%d roof=%.3f live=%d"),I,Progress,bLive);
}
void ABernabeuShow::StopCelebration()
{
    if(Age<0) return;
    if(Bursts.IsValidIndex(int32(Active))) Bursts[int(Active)]->SetVisibility(false);
    for(UPointLightComponent* Light:Reflected) Light->SetIntensity(0);
    if(Climate.IsValid()) Climate->SetRadiance(0,FLinearColor::Black);
    Age=-1;
    UE_LOG(LogTemp,Display,TEXT("MADRID54 stop cue=%d"),int32(Active));
}
void ABernabeuShow::UpdateCelebration(float Dt)
{
    if(Age<0) return;
    CSV_SCOPED_TIMING_STAT_EXCLUSIVE(MadridFirework);
    static const float Length[]={5.99f,4.58f,8.94f};
    const int Cue=int32(Active);
    Age+=Dt;
    if(Age>=Length[Cue]){StopCelebration();return;}
    const FVector WeatherMix=Atmosphere.IsValid()?Atmosphere->ExteriorMix():FVector::ZeroVector;
    const float Breeze=float(WeatherMix.X);
    const float Damp=FMath::Min(1.f,float(WeatherMix.Y+.81*WeatherMix.Z));
    const float Dusk=Climate.IsValid()?Climate->Evening():0.f;
    Fire[Cue]->SetScalarParameterValue(TEXT("Age"),Age);
    if(LastBreeze!=Breeze)
    {
        LastBreeze=Breeze;
        Fire[Cue]->SetScalarParameterValue(TEXT("Wind"),Breeze);
    }
    if(MembraneFinish && Damp!=LastMist)
    {
        LastMist=Damp;
        Fire[Cue]->SetScalarParameterValue(TEXT("Damp"),Damp);
    }
    if(MembraneFinish && Dusk!=LastEvening)
    {
        LastEvening=Dusk;
        Fire[Cue]->SetScalarParameterValue(TEXT("Dusk"),Dusk);
    }
    static const TArray<MadridFire::FShell> Layouts[]={MadridFire::Layout(0),MadridFire::Layout(1),MadridFire::Layout(2)};
    float Glow=0;
    FLinearColor Color(1,.52,.12);
    for(const auto& S:Layouts[Cue])
    {
        const float T=Age-S.At;
        const float Env=FMath::SmoothStep(-.08f,.059f,T)*(1.f-FMath::SmoothStep(.06f,.798f,T));
        if(Env>Glow)
        {
            Glow=Env;Color=S.Shape==1?FLinearColor(.171,.391,1):S.Shape==2?FLinearColor(.62,.273,1):FLinearColor(1,.462,.079);
        }
    }
    const float Cushion=FMath::SmoothStep(0.f,.488f,Age)*(1.f-FMath::SmoothStep(Length[Cue]-.958f,Length[Cue],Age));
    const float Opening=float(1.-MadridRoof::Curve(Progress));
    const float Through=FMath::Lerp(.057f,1.f,Opening)*(1.f-.214f*Damp);
    // Preserve the indoor LED response while the external flash is screened
    // by the closed canopy. The field jets are a separate in-arena effect.
    if(Climate.IsValid()) Climate->SetRadiance(.171f*Cushion+(.354f+.469f*Through)*Glow,Color);
    for(UPointLightComponent* Light:Reflected)
    {
        Light->SetIntensity(Through*(1420.f*Glow+278.f*Cushion));
        Light->SetLightColor(Color);
    }
}
void ABernabeuShow::OnCeremonyStart()
{
    LastHomeGoals=LastAwayGoals=0;
    bFinal=bAwarded=false;
    bool Major=bOpeningAtEveryMatch;
    if(auto* GI=Cast<UYFootballGameInstance>(GetGameInstance()))
    {
        Major|=GI->CurrentRoundIndex==0;
        for(const auto& Fix:GI->UserCupFixtures)
        {
            if(Fix.DayOfSeason!=GI->CalendarDayOfSeason) continue;
            const FString Name=Fix.RoundName.TrimStartAndEnd();
            bFinal=Name==TEXT("决赛") || Name.Equals(TEXT("Final"),ESearchCase::IgnoreCase);
            Major|=bFinal || Name.StartsWith(TEXT("半决赛")) || Name.StartsWith(TEXT("Semi-final"),ESearchCase::IgnoreCase);
            break;
        }
    }
    UE_LOG(LogTemp,Display,TEXT("MADRID54 fixture major=%d final=%d away=%d"),Major,bFinal,bSwap);
    if(Major) PlayCelebration(EMadridCelebration::Opening);
}
void ABernabeuShow::OnScoring(int32 Home,int32 Away,bool FinalWhistle,int32 ShootoutWinner)
{
    const bool Scored=bAllScorers || bFinal ? Home>LastHomeGoals || Away>LastAwayGoals :
        (bSwap?Away>LastAwayGoals:Home>LastHomeGoals);
    if(Scored)
    {
        UE_LOG(LogTemp,Display,TEXT("MADRID54 goal %d-%d away=%d"),Home,Away,bSwap);
        PlayCelebration(EMadridCelebration::Goal);
    }
    LastHomeGoals=Home;LastAwayGoals=Away;
    // A tied final needs an explicit decision from the on-field shootout.
    const bool Decided=Home!=Away || ShootoutWinner==0 || ShootoutWinner==1;
    if(FinalWhistle && bFinal && !bAwarded && Decided)
    {
        bAwarded=true;
        UE_LOG(LogTemp,Display,TEXT("MADRID54 final ceremony regulation=%d-%d shootoutWinner=%d"),Home,Away,ShootoutWinner);
        PlayCelebration(EMadridCelebration::Trophy);
    }
}

#if WITH_EDITOR
void ABernabeuShow::AuditEventRouting()
{
    // A transient starter-only audit. Never mutate the football simulation.
    if(bLive || !FParse::Param(FCommandLine::Get(),TEXT("YFUseStarterDB"))) return;
    auto* GI=CastChecked<UYFootballGameInstance>(GetGameInstance());
    TGuardValue<int32> Guard(GI->CurrentRoundIndex,3);
    const auto Original=GI->UserCupFixtures;
    GI->UserCupFixtures.Reset();
    bSwap=false;
    StopCelebration();
    OnCeremonyStart();
    bool Ok=!bFinal && !IsCelebrating();
    OnScoring(0,1,false);Ok&=!IsCelebrating();
    OnScoring(1,1,false);Ok&=IsCelebrating() && Active==EMadridCelebration::Goal;
    StopCelebration();
    OnScoring(1,1,false);Ok&=!IsCelebrating();
    OnScoring(1,2,true);Ok&=!IsCelebrating();
    bSwap=true;
    OnCeremonyStart();
    OnScoring(0,1,false);Ok&=IsCelebrating() && Active==EMadridCelebration::Goal;
    StopCelebration();
    GI->CurrentRoundIndex=0;
    OnCeremonyStart();Ok&=IsCelebrating() && Active==EMadridCelebration::Opening;
    StopCelebration();
    GI->CurrentRoundIndex=3;
    FCupCalendarFixture Cup;
    Cup.DayOfSeason=GI->CalendarDayOfSeason;
    Cup.RoundName=TEXT("半决赛");
    GI->UserCupFixtures={Cup};
    OnCeremonyStart();Ok&=IsCelebrating() && !bFinal;
    StopCelebration();
    GI->UserCupFixtures[0].RoundName=TEXT("决赛");
    OnCeremonyStart();Ok&=bFinal && IsCelebrating() && Active==EMadridCelebration::Opening;
    StopCelebration();
    OnScoring(0,0,true);Ok&=!IsCelebrating();
    OnScoring(1,0,false);Ok&=IsCelebrating() && Active==EMadridCelebration::Goal;
    OnScoring(1,0,true);Ok&=IsCelebrating() && Active==EMadridCelebration::Trophy;
    StopCelebration();
    OnScoring(1,0,true);Ok&=!IsCelebrating();
    for(int32 Winner:{0,1})
    {
        OnCeremonyStart();
        StopCelebration();
        OnScoring(0,0,false,Winner);Ok&=!IsCelebrating();
        OnScoring(0,0,true,-1);Ok&=!IsCelebrating();
        OnScoring(0,0,true,Winner);Ok&=IsCelebrating() && Active==EMadridCelebration::Trophy;
        StopCelebration();
        OnScoring(0,0,true,Winner);Ok&=!IsCelebrating();
    }
    GI->UserCupFixtures=Original;
    bSwap=bFinal=bAwarded=false;
    LastHomeGoals=LastAwayGoals=0;
    if(Ok) {UE_LOG(LogTemp,Display,TEXT("MADRID54 simulated event routing PASS"));}
    else {UE_LOG(LogTemp,Error,TEXT("MADRID54 simulated event routing failed"));}
}
#endif
