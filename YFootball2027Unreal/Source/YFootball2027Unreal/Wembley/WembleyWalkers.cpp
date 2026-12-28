#include "WembleyWalkers.h"
#include "WembleyLife.h"
#include "WembleyFrame.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"

namespace WembleyPromenade
{
    enum EPart : int32
    {
        Head, Head1, Head2, Head3, Jacket, Jacket1, Jacket2, Jacket3,
        Thigh, Calf, Shoe, Upper, Sleeve, Palm, Umbrella,
        FarBody, FarThigh, FarCalf, FarShoe, FarUpper, FarSleeve, FarPalm,
        PartsTotal
    };
    const TCHAR* const Keys[]={
        TEXT("WalkHead0"),TEXT("WalkHead1"),TEXT("WalkHead2"),TEXT("WalkHead3"),
        TEXT("WalkCoat0"),TEXT("WalkCoat1"),TEXT("WalkCoat2"),TEXT("WalkCoat3"),
        TEXT("WalkThigh"),TEXT("WalkCalf"),TEXT("WalkShoe"),TEXT("WalkUpper"),
        TEXT("WalkSleeve"),TEXT("WalkPalm"),TEXT("WalkBrolly"),TEXT("WalkFarBody"),
        TEXT("WalkFarThigh"),TEXT("WalkFarCalf"),TEXT("WalkFarShoe"),
        TEXT("WalkFarUpper"),TEXT("WalkFarSleeve"),TEXT("WalkFarPalm")
    };
    static_assert(UE_ARRAY_COUNT(Keys)==PartsTotal);
    // Region in WalkCloth: head, outerwear, trousers, shoes, hand, canopy.
    constexpr float Garment[]={1,1,1,1,2,2,2,2,3,3,4,2,2,5,6,2,3,3,4,2,2,5};
    static_assert(UE_ARRAY_COUNT(Garment)==PartsTotal);
    constexpr double Pi=3.14159265358979323846;
    static double Smooth(double X)
    {
        X=FMath::Clamp(X,0.,1.);
        return X*X*(3.-2.*X);
    }
    static FLinearColor Color(uint32 Packed)
    {
        return FLinearColor::FromSRGBColor(FColor((Packed>>16)&255,(Packed>>8)&255,Packed&255));
    }
    static FQuat Heading(const FVector& Right)
    {
        return FQuat(FVector::UpVector,FMath::Atan2(-Right.X,Right.Y));
    }
}

void FWembleyWalkers::Init(AWembleyLife& Owner,const FWembleyFrame& Frame)
{
    using namespace WembleyPromenade;
    for (FBatch& Part:Parts) if (Part.Mesh.IsValid()) Part.Mesh->DestroyComponent();
    Routes.Reset(); Visitors.Reset(); Parts.Reset(); Active=0;
    UMaterialInterface* Material=Owner.Material(TEXT("WalkCloth"));
    if (!Material) return;
    for (int32 I=0;I<PartsTotal;++I)
    {
        if (!Owner.Mesh(Keys[I]))
        {
            UE_LOG(LogTemp,Warning,TEXT("Wembley walk missing %s"),Keys[I]);
            return;
        }
    }
    for (int32 I=0;I<PartsTotal;++I)
    {
        UInstancedStaticMeshComponent* C=NewObject<UInstancedStaticMeshComponent>(&Owner,NAME_None,RF_Transient);
        C->SetupAttachment(Owner.GetRootComponent());
        C->SetMobility(EComponentMobility::Movable);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetCanEverAffectNavigation(false);
        C->SetVisibleInRayTracing(false);
        C->bAffectDistanceFieldLighting=false;
        C->SetCastShadow(I<FarBody);
        C->SetStaticMesh(Owner.Mesh(Keys[I]));
        C->SetMaterial(0,Material);
        C->SetHasPerInstancePrevTransforms(true);
        C->SetNumCustomDataFloats(7);
        C->RegisterComponent();
        Parts.AddDefaulted_GetRef().Mesh=C;
    }
    const bool bRail=!Frame.bPark && Owner.bStreetLife && Owner.LibraryMeshes.FindRef(TEXT("RY_Shuttle")).Get()!=nullptr;
    RoutesAndVisitors(Frame.bPark,bRail);
    UE_LOG(LogTemp,Display,TEXT("Wembley walk ready loops=%d visitors=%d parts=%d park=%d"),
           Routes.Num(),Visitors.Num(),Parts.Num(),int(Frame.bPark));
}

void FWembleyWalkers::RoutesAndVisitors(bool bPark,bool bRail)
{
    using namespace WembleyPromenade;
    FRandomStream Random(bPark?2012:1948);
    constexpr uint32 Wardrobe[]={
        0x28354c,0xa53242,0x192e39,0x594634,0xbdb9ae,0x243c53,0x395d55,
        0x8a1b32,0x697348,0x655052,0xc48c36,0x273145,0x627285,0x315555,
        0xbe1c32,0x7e6e60,0x2c2932,0x683850,0xd5c6ae,0x244679,0xe5dfd5
    };
    constexpr uint32 Canopies[]={0x212733,0x283c59,0x742a38,0xc7b59e,0x20333c,0x386158,0x38333d};
    constexpr float Skin[]={.96f,.78f,.58f,.31f,.19f,.91f,.62f,.75f,.86f};
    auto Outfit=[&]() {return Color(Wardrobe[Random.RandRange(0,UE_ARRAY_COUNT(Wardrobe)-1)]);};
    auto Population=[&](FLoop& Track,int32 Packs,bool bPairs)
    {
        const int32 Num=Track.Feet.Num();
        check(Num%2==0 && Num>=8);
        Track.DriftCycles=FMath::Max(1,FMath::RoundToInt(Num/33.));
        for (int32 J=0;J<Num;++J)
        {
            const FVector Along=(Track.Feet[(J+1)%Num].Point-Track.Feet[(J+Num-1)%Num].Point).GetSafeNormal2D();
            Track.Feet[J].Right=FVector(-Along.Y,Along.X,0);
        }
        // Everyone on one line advances at the same mean rate. Jitter is
        // bounded within each slot. Pairs fall in behind one another at rails.
        const double Gap=double(Num)/Packs;
        const double Offset=Random.FRandRange(0.f,float(Gap));
        for (int32 J=0;J<Packs;++J)
        {
            const bool Duo=bPairs && Random.FRand()<.54f;
            const double Start=Offset+Gap*(J+Random.FRandRange(-.224f,.224f));
            const float Rank=Random.FRand();
            const double Phase=Random.FRand()*2.*Pi;
            const float Local=Random.FRandRange(-1.f,1.f);
            for (int32 I=0;I<=int32(Duo);++I)
            {
                FPed& P=Visitors.AddDefaulted_GetRef();
                P.Path=Routes.Num()-1;
                P.Head=Random.RandRange(0,3);
                P.Coat=Random.RandRange(0,3);
                P.Offset=Start-(I?1.43:0.);
                P.Phase=Phase;
                P.Rank=Rank;
                P.Scale=Random.FRandRange(.93f,1.077f)*(P.Head==1?.975f:1.f);
                P.Side=Duo?(I?1.f:-1.f):0.f;
                P.Distance=Local*(Duo?8.f:22.f);
                P.Tone=Skin[Random.RandRange(0,UE_ARRAY_COUNT(Skin)-1)];
                P.Cloth=Outfit();
                P.Denim=Color(Random.FRand()<.45f?0x353232:0x8797ae);
                P.Umbrella=I?2.f:Random.FRand();
                P.Canopy=Color(Canopies[Random.RandRange(0,UE_ARRAY_COUNT(Canopies)-1)]);
            }
        }
    };
    // Each point in a lane marks the centre of a tread or a free paving
    // contact. World coordinates are converted once at construction.
    auto Oval=[&](FVector A,FVector B,double R,int32 Packs,float Pace,bool Outside,bool Stairs,bool Paired)
    {
        FLoop& Track=Routes.AddDefaulted_GetRef();
        Track.Pace=Pace;
        Track.bOutside=Outside;
        Track.bNarrow=R<.86;
        const FVector Along=(B-A).GetSafeNormal2D(),Across(-Along.Y,Along.X,0);
        const int32 Turns=FMath::Max(4,FMath::RoundToInt(R*Pi/.564));
        auto Add=[&](FVector V,double Spread)
        {
            if (Stairs)
            {
                // Thread the fixed bollards at Y=193, then fan out onto
                // Olympic Way. Keep 48 actual tread centres on both branches.
                V.X+=FMath::Sign(V.X)*1.022*Smooth(1.-FMath::Abs(V.Y-193.)/5.);
                Spread*=Smooth((FMath::Abs(V.Y-193.)-1.3)/4.);
                if (V.Y<131.) Spread*=Smooth((V.Y-127.)/4.);
                if (V.Y>=184.14) V.Z=V.Y<=375.25?-.004:-.020;
                if (V.Y>=133. && V.Y<159.)
                {
                    // The translucent panels stand 31 mm above the granite deck.
                    const double D=FMath::Abs(V.Y-(145.+3.*FMath::Clamp(FMath::RoundToInt((V.Y-145.)/3.),0,4)));
                    V.Z=D<.73?8.021:7.999;
                }
                if (V.Y<143.) V.Z=FMath::Abs(V.Y-138.5)<.205 ||
                    FMath::Abs(V.Y-130.3)<.205 || FMath::Abs(V.Y-131.1)<.205?8.026:8.002;
            }
            else if (!bPark && FMath::Abs(V.X)>19. && FMath::Abs(V.X)<28.)
            {
                // The two information boards project onto the wide pavement.
                // Narrow each group and guide it around its own side.
                const double Divert=Smooth((6.-FMath::Abs(V.Y-237.25))/4.6);
                V.X+=FMath::Sign(V.X)*(FMath::Abs(V.X)<23.42?-.48:.52)*Divert;
                Spread*=1.-Divert;
            }
            if (bPark && FMath::Abs(V.Y-107.)<.91 && (V.X<-455.96 || FMath::Abs(V.X+433.)<1.04)
                && V.X>-458.) V.Z=.132;
            if (bPark && V.X>-423. && V.X<-417. && FMath::Abs(V.Y-107.)<=3.9) V.Z=.11;
            if (bPark && V.X>=69. && V.X<71.
                && FMath::Abs(V.Y-(47.+94.*FMath::RoundToInt((V.Y-47.)/94.)))<1.44) V.Z=.058;
            Track.Feet.Add({FVector(V.X,-V.Y,V.Z)*100.,FVector::ZeroVector,float(Spread)});
        };
        TArray<FVector> Spine;
        auto Straight=[&](FVector P,FVector Q)
        {
            const int32 N=FMath::Max(1,FMath::RoundToInt(FVector::Dist2D(P,Q)/.636));
            for (int32 J=0;J<N;++J) Spine.Add(FMath::Lerp(P,Q,(J+.5)/N));
        };
        if (Stairs)
        {
            Straight(A,FVector(A.X,159.,8.02));
            double Y=159.;
            for (int32 Level=0;Level<4;++Level)
            {
                for (int32 I=0;I<12;++I)
                {
                    Spine.Emplace(A.X,Y+(I+.5)*.38,8.012-Level*2.-I/6.);
                }
                Y+=4.56;
                if (Level<3)
                {
                    const double Z=6.003-Level*2.;
                    Straight(FVector(A.X,Y,Z),FVector(A.X,Y+2.3,Z));
                    Y+=2.3;
                }
            }
            Straight(FVector(A.X,Y,-.003),B);
        }
        else Straight(A,B);
        for (int32 S:{1,-1})
        {
            for (int32 I=0;I<Spine.Num();++I)
            {
                const int32 J=S==1?I:Spine.Num()-I-1;
                const double Spread=Smooth(FMath::Min(J,Spine.Num()-J-1)*.19);
                Add(Spine[J]+Across*(R*S),Spread);
            }
            for (int32 I=0;I<Turns;++I)
            {
                const double U=Pi*(I+.5)/Turns;
                Add((S==1?B:A)+(Across*FMath::Cos(U)+Along*FMath::Sin(U))*(R*S),0.);
            }
        }
        Population(Track,Packs,Paired);
    };
    if (bPark)
    {
        Oval({-456.24,107,.112},{-425.3,107,.112},.46,6,1.51f,false,false,false);
        Oval({-420.55,91,.08},{-420.55,123,.08},1.32,9,1.78f,true,false,true);
        for (int32 S:{-1,1}) Oval({-413.9,107.+S*14.73,.081},{-352.2,107.+S*14.73,.081},.8,10,1.82f,true,false,false);
        Oval({-55,134.36,4.63},{55,134.36,4.63},.749,14,1.69f,false,false,false);
        Oval({-62.4,50,.023},{-62.4,93.5,.023},.93,8,1.88f,true,false,false);
        Oval({69,-98,.049},{69,143,.049},.72,27,1.94f,true,false,false);
        Oval({-358,-263,.047},{-358,24,.047},.71,29,1.78f,true,false,false);
    }
    else
    {
        for (int32 S:{-1,1})
        {
            for (int32 J=0;J<3;++J)
            {
                const double X=S*(2.5+5.*J);
                const double Y=J==0?140.6:130.;
                const double End=J==0?882.:(J==1?676.:483.);
                Oval({X,Y,8.02},{X,End,-.011},1.203,FMath::RoundToInt((End-Y)*.315),
                     Random.FRandRange(1.72f,2.11f),true,true,true);
            }
            Oval({S*21.23,211.,-.005},{S*21.23,365.,-.005},1.,36,1.84f,true,false,false);
            Oval({S*25.83,213.,-.02},{S*25.83,363.,-.02},1.18,32,1.98f,true,false,true);
            Oval({S*34.78,224.,-.02},{S*34.78,276.,-.02},.6,17,1.58f,true,false,false);
        }
        // Exact lower-concourse superellipse from wem_interior.course(31).
        // Leave one metre free at the bins and stay inside the queue rails.
        const double Power=2./(5.6-2.5*31./41.);
        auto Signed=[&](double X){return FMath::Sign(X)*FMath::Pow(FMath::Abs(X),Power);};
        for (int32 S:{-1,1})
        {
            FLoop& Track=Routes.AddDefaulted_GetRef();
            Track.Pace=S>0?1.77f:1.91f;
            Track.bNarrow=true;
            auto At=[&](int32 J)
            {
                const double T=S*2.*Pi*J/1024.;
                return FVector((64.+33.*31./41.)*Signed(FMath::Cos(T)),
                              -(43.+32.*31./41.)*Signed(FMath::Sin(T)),4.16);
            };
            const double Offset=S>0?1.824:2.94;
            TArray<FVector> Ring;
            TArray<double> Dist;
            for (int32 J=0;J<=1024;++J)
            {
                const FVector T=(At(J+1)-At(J-1)).GetSafeNormal2D();
                Ring.Add(At(J)+FVector(-T.Y,T.X,0)*(Offset*S));
                Dist.Add(J?Dist.Last()+FVector::Dist2D(Ring[J],Ring[J-1]):0.);
            }
            const int32 N=2*FMath::RoundToInt(Dist.Last()/1.256);
            int32 Seg=0;
            for (int32 J=0;J<N;++J)
            {
                const double Q=Dist.Last()*J/N;
                while (Q>Dist[Seg+1]) ++Seg;
                const double W=(Q-Dist[Seg])/(Dist[Seg+1]-Dist[Seg]);
                Track.Feet.Add({100.*FMath::Lerp(Ring[Seg],Ring[Seg+1],W),FVector::ZeroVector,1.f});
            }
            Population(Track,79,false);
        }
        // Public apron between the shop signs and Engineers Way. The south
        // promenade is between the service ring and the raised lay-bys.
        // Append the routes last to preserve the original avenue seed order.
        for (int32 S:{-1,1})
        {
            Oval({S*70.1,193.,-.08},{S*113.4,193.,-.08},1.12,14,S>0?1.69f:1.82f,true,false,true);
            Oval({S*64.1,-158.1,-.08},{S*153.2,-158.1,-.08},1.2,21,S>0?1.93f:1.76f,true,false,true);
        }
        if (bRail)
        {
            // W010 only. Append after all eighteen legacy routes so their
            // visitor attributes, step phases and lanes stay reproducible.
            FLoop& Route=Routes.AddDefaulted_GetRef();
            Route.Pace=1.84f;
            Route.bOutside=Route.bNarrow=Route.bStation=true;
            // Blender metres. Follow the original station deck, RY_Platform
            // six-tread flight and RY_EastWalk's folded pedestrian bridge.
            constexpr double West=-173.92, East=-145.72, Top=2.016;
            constexpr double Landing=1.4, Run=(East-West-2.*Landing)/3.;
            constexpr double South=-195.686, Back=-186.03, North=-184.70;
            constexpr double Corner=1.37, Lane=.44, Bend=-194.45, Radius=2.65;
            constexpr double Deck=-196.54, End=-272.60, TurnY=-181.31;
            auto Append=[&](double X,double Y,double Z,double Gradient=0.)
            {
                Route.Feet.Add({FVector(X,-Y,Z)*100.,FVector::ZeroVector,1.f,float(Gradient)});
            };
            for (int32 S:{1,-1})
            {
                const int32 Begin=Route.Feet.Num();
                const double D=Lane*S;
                for (int32 J=0;J<150;++J)
                {
                    const double X=FMath::Lerp(End,-178.,(J+.5)/150.);
                    const double Y=FMath::Lerp(Deck,South,Smooth((X+208.)/16.))+D;
                    Append(X,Y,Y+203.<6.14?.9635:.95);
                }
                for (int32 J=0;J<6;++J) Append(-178.+(J+.5)*.372,South+D,.9392-.164*J);
                // The first contact sits above five raised corduroy strips.
                for (int32 J=0;J<3;++J) Append(FMath::Lerp(-175.746,West,(J+.5)/3.),South+D,J?-.018:-.0145);
                auto Ramp=[&](bool bBack)
                {
                    const double Base=bBack?-.076:-.021;
                    const double Rise=(Top-Base)/3.;
                    for (int32 Section=0;Section<5;++Section)
                    {
                        const bool bFlat=Section%2!=0;
                        const int32 CountSteps=bFlat?2:14;
                        for (int32 J=0;J<CountSteps;++J)
                        {
                            const int32 K=bBack?4-Section:Section;
                            const double U=((bBack?CountSteps-1-J:J)+.5)/CountSteps;
                            const double X=West+((K+1)/2)*Run+(K/2)*Landing+U*(bFlat?Landing:Run);
                            const double Y=bBack?FMath::Lerp(North,Back,(X-West)/(East-West))-D:South+D;
                            Append(X,Y,Base+Rise*((K+1)/2+(bFlat?0.:U))+.003,bFlat?0.:Rise/Run);
                        }
                    }
                };
                Ramp(false);
                const int32 ArcSteps=S>0?3:5;
                for (int32 Arc=0;Arc<2;++Arc)
                {
                    for (int32 J=0;J<ArcSteps;++J)
                    {
                        const double A=(Arc+(J+.5)/ArcSteps)*.5*Pi;
                        Append(East+(Corner-D)*FMath::Sin(A),(Arc?Back-Corner:South+Corner)-
                               (Corner-D)*FMath::Cos(A),Top+.003);
                    }
                    if (!Arc)
                        for (int32 J=0;J<11;++J)
                            Append(East+Corner-D,FMath::Lerp(South+Corner,Back-Corner,(J+.5)/11.),Top+.003);
                }
                Ramp(true);
                for (int32 J=0;J<33;++J) Append(FMath::Lerp(West,Bend,(J+.5)/33.),North-D,-.073);
                const int32 BendSteps=S>0?9:7;
                for (int32 J=0;J<BendSteps;++J)
                {
                    const double A=.5*Pi*(J+.5)/BendSteps;
                    Append(Bend-(Radius+D)*FMath::Sin(A),North+Radius-(Radius+D)*FMath::Cos(A),-.073);
                }
                for (int32 J=0;J<2;++J)
                    Append(Bend-Radius-D,FMath::Lerp(North+Radius,TurnY,(J+.5)/2.),-.073);
                if (S<0)
                    for (int32 A=Begin,B=Route.Feet.Num()-1;A<B;++A,--B) Route.Feet.Swap(A,B);
                // Both bends stay on pedestrian paving. Neither uses a
                // despawn, a train door or an active South Way traffic lane.
                for (int32 J=0;J<4;++J)
                {
                    const double A=(J+.5)*Pi/4.;
                    if (S>0) Append(Bend-Radius-Lane*FMath::Cos(A),TurnY+Lane*FMath::Sin(A),-.073);
                    else Append(End-Lane*FMath::Sin(A),Deck-Lane*FMath::Cos(A),.95);
                }
            }
            const int32 First=Visitors.Num();
            Population(Route,74,false);
            // A denser group walks out toward the stadium at the start.
            // Remap the initial offsets only. The wave then flows continuously.
            const double N=Route.Feet.Num();
            for (int32 J=First;J<Visitors.Num();++J)
            {
                const double U=FMath::Fmod(Visitors[J].Offset+N,N)/N;
                const double Q=U<.72?.5*U/.72:.5+.5*(U-.72)/.28;
                Visitors[J].Offset=FMath::Fmod(Q+.94,1.)*N;
            }
            // Southern platform alongside the arriving three-car shuttle.
            // Keep umbrellas closed in both narrow routes, even in heavy rain.
            Oval({-252.9,-209.46,.95},{-188.1,-209.46,.95},.44,34,1.92f,true,false,false);
            Routes.Last().bStation=true;
        }
    }
}

void FWembleyWalkers::Update(const FWembleyFrame& Frame)
{
    using namespace WembleyPromenade;
    if (Parts.Num()!=PartsTotal) return;
    Active=0;
    for (FBatch& B:Parts)
    {
        Swap(B.Last,B.Transforms);
        Swap(B.OldIds,B.Ids);
        Swap(B.OldSwatches,B.Swatches);
        B.Transforms.Reset();
        B.Ids.Reset();
        B.Swatches.Reset();
    }
    const double T=Frame.Time;
    const float Density=FMath::Clamp(Frame.Crowd,0.f,1.f);
    for (int32 Visitor=0;Visitor<Visitors.Num();++Visitor)
    {
        const FPed& Person=Visitors[Visitor];
        if (Person.Rank>=Density) continue;
        const FLoop& Path=Routes[Person.Path];
        const int32 N=Path.Feet.Num();
        const double Now=Person.Offset+T*Path.Pace+.22*FMath::Sin(.51*T+Person.Phase);
        const double U=FMath::Fmod(Now,double(N))+N;
        const int32 I=FMath::FloorToInt(U);
        const double Fraction=U-I;
        const FStep& L=Path.Feet[I%N];
        const FStep& H=Path.Feet[(I+1)%N];
        const double ViewDistance=FVector::DistSquared(Frame.Eye,L.Point);
        if (ViewDistance>FMath::Square(27500.)) continue;
        const bool Far=ViewDistance>FMath::Square(4180.+(Person.Scale-.92)*5300.);
        ++Active;
        const double Size=Person.Scale;
        const bool Wet=Path.bOutside && Frame.Rain>.22f;
        const bool Snow=Path.bOutside && Frame.Snow>.29f;
        const bool Carry=Wet && !Path.bNarrow && Person.Umbrella<Frame.Rain*.79f;
        const auto& JacketColor=Person.Cloth;
        int32 Limb=0;
        auto Add=[&](int32 Part,const FVector& Origin,const FQuat& Rotation,
                      const FLinearColor& Dye,double Stretch=1.)
        {
            FBatch& B=Parts[Part];
            B.Ids.Add(Visitor*2+Limb);
            B.Transforms.Emplace(Rotation,Origin,FVector(Size,Size,Size*Stretch));
            B.Swatches.Add(Dye.R);
            B.Swatches.Add(Dye.G);
            B.Swatches.Add(Dye.B);
            B.Swatches.Add(Person.Tone);
            // Roof height is tested per pixel in the derived material.
            // A closed route is always dry. A canopy covers the upper
            // body, while the shins and shoes still catch road spray.
            const float Shield=Carry && Part!=Umbrella?(Garment[Part]==4.f?.72f:Garment[Part]==3.f?.40f:.12f):1.f;
            B.Swatches.Add(Path.bOutside?Shield*Frame.Rain:0.f);
            B.Swatches.Add(Path.bOutside?Shield*Frame.Snow:0.f);
            B.Swatches.Add(Garment[Part]);
        };
        // Keep a group together while permitting independent foot cadence.
        // Evaluate sway at the contact, not at frame time: planted shoes stay put.
        auto Lane=[&](int32 K)
        {
            const int32 J=K%N;
            const FStep& P=Path.Feet[J];
            const double Wander=FMath::Sin((J*2.*Pi/N)*Path.DriftCycles+Person.Phase);
            const double Drift=Path.bNarrow?(.12*Person.Distance+1.2*Wander):(Person.Distance+7.4*Wander+Person.Side*44.);
            return P.Point+P.Right*(Drift*P.Spread);
        };
        // Both planted feet and the hip share these four exact contacts.
        const FVector Trail[]={Lane(I-1),Lane(I),Lane(I+1),Lane(I+2)};
        const FVector& A=Trail[1];
        const FVector& B=Trail[2];
        const FVector Side=FMath::Lerp(L.Right,H.Right,Fraction).GetSafeNormal2D();
        const FVector Forward(Side.Y,-Side.X,0.);
        const FQuat Yaw=Heading(Side);
        const FVector Up=FVector::UpVector;
        const double Swing=FMath::Sin(Pi*U);
        const double StepBob=FMath::Cos(2.*Pi*U);
        // A central slope estimate makes pitch and pelvis height continuous
        // when a person steps from a stair flight onto a level landing.
        const double Grade=.5*FMath::Lerp(B.Z-Path.Feet[(I+N-1)%N].Point.Z,
                                         Path.Feet[(I+2)%N].Point.Z-A.Z,Fraction);
        const double Lean=Grade*.0042;
        const double Curve=FMath::Min(double(L.Spread),double(H.Spread));
        FVector Centre=FMath::Lerp(A,B,Fraction);
        Centre+=Side*(2.08*Swing*Size);
        const double Slope=FMath::Abs(Grade);
        const double Manner=FMath::Frac(13.76*Size+.711*Person.Phase);
        const double Wind=Path.bOutside?Frame.Wind:0.;
        const double Posture=.058+Lean+Wind*.046+(Wet?.015:0.);
        const FQuat Body=Yaw*FQuat(Up,-.122*Swing)*FQuat(FVector::ForwardVector,.031*FMath::Cos(Pi*U))
                         *FQuat(FVector::RightVector,Posture);
        const int32 CoatIndex=(Snow && Person.Coat!=2)?0:Person.Coat;
        const int32 HeadIndex=Snow && Person.Head!=1?0:Person.Head;
        struct FContact { FVector Ankle; FQuat Rotation; };
        FContact Feet[2];
        double BodyHeight=(87.34+2.48*StepBob)*Size-.115*Slope;
        for (int32 Foot=0;Foot<2;++Foot)
        {
            const int32 Sign=Foot==0?1:-1;
            const int32 Strike=I-((I+Foot)&1);
            const double Phase=U-Strike;
            auto Anchor=[&](int32 K)
            {
                const FVector R=Path.Feet[K%N].Right;
                FVector Contact=Trail[K-I+1]+Size*(Sign*9.4*R-4.6*FVector(R.Y,-R.X,0.));
                if (!Frame.bPark && Contact.Y<-18414. && FMath::Abs(Contact.X)<4550.)
                {
                    const double X=FMath::Abs(Contact.X),Y=-Contact.Y;
                    Contact.Z=Y<37535. && X<2210.?-.4:-2.;
                    // Each shoe samples the narrow raised inlays independently.
                    if (Y>18485. && (FMath::Abs(X-845.)<18. || FMath::Abs(X-1435.)<18.
                                      || FMath::Abs(X-1965.)<18.)) Contact.Z=.5;
                    if (Y>22242. && Y<27758. && (FMath::Abs(X-2220.)<13.
                        || FMath::Abs(X-2248.)<12. || FMath::Abs(X-2714.)<13.)) Contact.Z=.3;
                }
                if (Path.bStation)
                {
                    const FStep& Plant=Path.Feet[K%N];
                    Contact.Z+=Plant.SlopeX*(Contact.X-Plant.Point.X);
                    const double Line=FMath::Abs(Contact.Y-20300.);
                    if (Contact.X<-17800. && Line<930.) Contact.Z=Line>562. && Line<614.?96.35:95.;
                }
                return Contact;
            };
            const FVector From=Anchor(Strike);
            const FVector To=Anchor(Strike+2);
            const double Blend=FMath::Clamp((Phase-.54)/.92,0.,1.);
            const double Rise=To.Z-From.Z;
            const double G0=Path.Feet[Strike%N].SlopeX;
            const double G1=Path.Feet[(Strike+2)%N].SlopeX;
            const bool bRamp=G0!=0. || G1!=0.;
            const double Height=bRamp?0.:FMath::Abs(Rise);
            const double Hold=Height>25.?.084:(Height>3.?.129:0.);
            const double Progress=Smooth((Blend-Hold)/(1.-2.*Hold));
            FVector Sole=FMath::Lerp(From,To,Progress);
            // Lift before crossing an ascending riser. On descent the shoe
            // clears the previous nosing before it starts falling. The final
            // stride at a landing traverses one riser instead of two.
            const double Speed=Height>25.?2.12:3.15;
            if (!bRamp && Rise>3.) Sole.Z=From.Z+Rise*Smooth(Blend*Speed);
            if (!bRamp && Rise<-3.) Sole.Z=From.Z+Rise*Smooth(1.-(1.-Blend)*Speed);
            const double Heel=Smooth(1.-FMath::Abs(Phase-.622)/.251);
            const double Toe=Smooth(1.-FMath::Abs(Phase-1.47)/.209);
            const double Pitch=(.335*Heel-.112*Toe)*(Height>4.?.54:1.);
            const double Lift=(9.18+.121*FMath::Abs(Rise))*FMath::Square(FMath::Sin(Pi*Blend));
            const FQuat Turn=FQuat::Slerp(Heading(Path.Feet[Strike%N].Right),Heading(Path.Feet[(Strike+2)%N].Right),Progress);
            FQuat Face=Turn*FQuat(Up,.057*Sign);
            if (bRamp) Face=FQuat(FVector::RightVector,-FMath::Atan(FMath::Lerp(G0,G1,Progress)))*Face;
            const FQuat Roll(FVector::RightVector,Pitch);
            // Roll around the ball or heel, keeping the tread anchor stationary.
            const FVector Pivot(Pitch>=0.?(Far?18.39:13.7):-8.51,0.,-7.6);
            Sole+=Size*(Up*(7.6+Lift)+Face.RotateVector(Pivot-Roll.RotateVector(Pivot)));
            if (bRamp) Sole+=Size*7.6*(Face.RotateVector(Up)-Up);
            Feet[Foot].Ankle=Sole;
            Feet[Foot].Rotation=Face*Roll;
            // Cap extension using the planted ankle. Especially important for
            // the lead-in / last step and for two walkers on a tight corner.
            const double Reach=FMath::Square(84.*Size)-FVector::DistSquared2D(Centre+Side*(Sign*9.2*Size),Sole);
            const double Limit=FMath::Sqrt(FMath::Max(Reach,0.))+Sole.Z-Centre.Z;
            BodyHeight=FMath::Min(BodyHeight,FMath::Max(77.8*Size,Limit));
        }
        const FVector Pelvis=Centre+BodyHeight*Up;
        Add(Far?int32(FarBody):Jacket+CoatIndex,Pelvis,Body,JacketColor);
        if (!Far)
        {
            // Look into a bend slightly before the stance foot changes.
            // Pairs share a route phase, so offset the two glances.
            const FVector NextSide=FMath::Lerp(H.Right,Path.Feet[(I+2)%N].Right,Fraction);
            const double Ahead=-.30*FVector::DotProduct(Forward,NextSide);
            const double Attention=Smooth((FMath::Sin((.62+.24*Manner)*T+Person.Phase+.84*Person.Side)-.12)/.78);
            const double Glance=Ahead-Person.Side*(.034+.32*Attention)*Curve+
                .091*FMath::Sin((.72+.43*Manner)*T+Person.Phase)+.042*Swing;
            const double Nod=.011*StepBob+.022*Wind+.017*Attention*FMath::Sin(3.91*T+Manner*Pi);
            const FQuat Look=Yaw*FQuat(Up,Glance)*FQuat(FVector::RightVector,Nod);
            Add(Head+HeadIndex,Pelvis+Body.RotateVector(FVector(1.,0.,59.6)*Size),Look,JacketColor);
        }
        for (int32 Foot=0;Foot<2;++Foot)
        {
            Limb=Foot;
            const int32 Sign=Foot==0?1:-1;
            auto Link=[&](int32 Part,const FVector& Origin,const FVector& End,double Rest,const FLinearColor& Dye)
            {
                const FVector D=End-Origin;
                const FQuat Rot=FQuat::FindBetweenNormals(-Up,D.GetSafeNormal())*Yaw;
                Add(Part,Origin,Rot,Dye,D.Size()/(Rest*Size));
            };
            const FVector Hip=Pelvis+Side*(Sign*9.2*Size);
            const FVector Ankle=Feet[Foot].Ankle;
            const FVector Lower=Ankle-Hip;
            const FVector Bend=FVector::VectorPlaneProject(Forward,Lower.GetSafeNormal()).GetSafeNormal();
            const FVector Knee=Hip+.5*Lower+Bend*FMath::Sqrt(FMath::Max(0.,FMath::Square(42.2*Size)-.25*Lower.SizeSquared()));
            Link(Far?FarThigh:Thigh,Hip,Knee,43.8,Person.Denim);
            Link(Far?FarCalf:Calf,Knee,Ankle,42.9,Person.Denim);
            Add(Far?FarShoe:Shoe,Ankle,Feet[Foot].Rotation,Person.Denim);
            const bool Hold=Carry && Sign==-1;
            const FVector Shoulder=Pelvis+Body.RotateVector(FVector(.14,Sign*18.99,47.16)*Size);
            const double Pump=Sign*Swing*(.827+.194*Manner)+.047*StepBob*(Manner-.5);
            const double UpperAngle=Hold?-.046:(-.209+.332*Pump);
            const double SleeveAngle=Hold?1.72:(.431+.39*Pump);
            const FVector Elbow=Shoulder+Yaw.RotateVector(FVector(31.3*FMath::Sin(UpperAngle),Sign*5.1,-31.3*FMath::Cos(UpperAngle))*Size);
            const FVector Hand=Elbow+Yaw.RotateVector(FVector(26.4*FMath::Sin(SleeveAngle),-Sign*2.46,-26.4*FMath::Cos(SleeveAngle))*Size);
            Link(Far?FarUpper:Upper,Shoulder,Elbow,31.3,JacketColor);
            Link(Far?FarSleeve:Sleeve,Elbow,Hand,26.4,JacketColor);
            if (Hold)
            {
                Add(Umbrella,Hand,Yaw*FQuat(FVector::ForwardVector,-.244+.017*Swing-.018*Wind),Person.Canopy);
            }
            else
            {
                Add(Far?FarPalm:Palm,Hand,Yaw*FQuat(FVector::RightVector,-.353-.314*Pump)*FQuat(Up,Sign*.41),JacketColor);
            }
        }
    }
    for (FBatch& Batch:Parts)
    {
        UInstancedStaticMeshComponent* C=Batch.Mesh.Get();
        if (!C) continue;
        const int32 Num=Batch.Transforms.Num();
        const int32 Before=C->GetInstanceCount();
        if (!Num && !Before) continue;
        const bool World=!C->GetComponentTransform().Equals(FTransform::Identity);
        if (!Num || Before-Num>16)
        {
            // A camera cut or a large wardrobe change can retire a whole
            // batch. Clear the previous-transform stream with the current one.
            C->SetHasPerInstancePrevTransforms(false);
            C->ClearInstances();
            C->SetHasPerInstancePrevTransforms(true);
            if (!Num) continue;
            C->AddInstances(Batch.Transforms,false,World,false);
        }
        else if (!Before)
        {
            C->AddInstances(Batch.Transforms,false,World,false);
        }
        else if (Before<Num)
        {
            Batch.Aligned.Reset();
            Batch.Aligned.Append(Batch.Transforms.GetData()+Before,Num-Before);
            C->AddInstances(Batch.Aligned,false,World,false);
        }
        else
        {
            for (int32 J=Before-1;J>=Num;--J) C->RemoveInstance(J);
        }
        if (Before)
        {
            const TArray<FTransform>* Previous=&Batch.Last;
            if (Batch.OldIds!=Batch.Ids)
            {
                // Both ID lists are monotone. Merge once, so temporal AA
                // sees the correct history even after a near/far LOD swap.
                int32 Old=0;
                Batch.Aligned.Reset(Num);
                for (int32 J=0;J<Num;++J)
                {
                    const int32 Key=Batch.Ids[J];
                    while (Old<Batch.OldIds.Num() && Batch.OldIds[Old]<Key) ++Old;
                    const bool Known=Old<Batch.OldIds.Num() && Batch.OldIds[Old]==Key;
                    Batch.Aligned.Add(Known?Batch.Last[Old]:Batch.Transforms[J]);
                }
                Previous=&Batch.Aligned;
            }
            C->BatchUpdateInstancesTransforms(0,Batch.Transforms,*Previous,World,false,false);
        }
        if (Before!=Num || Batch.Swatches!=Batch.OldSwatches)
            C->SetCustomData(0,Num-1,TConstArrayView<float>(Batch.Swatches),false);
        C->MarkRenderInstancesDirty();
    }
}
