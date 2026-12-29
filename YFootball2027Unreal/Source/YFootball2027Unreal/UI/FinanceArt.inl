// Original vector artwork in a 320 x 180 design space. No venue streaming,
// render targets or network image requests while navigating the club office.
class SOfficeArt final : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SOfficeArt) {}
        SLATE_ARGUMENT(int32,Kind)
        SLATE_ARGUMENT(FString,Ground)
        SLATE_ARGUMENT(TArray<FVector2D>,Bars)
    SLATE_END_ARGS()
    void Construct(const FArguments& A)
    {
        Kind=A._Kind; Ground=A._Ground; Bars=A._Bars;
        SetVisibility(EVisibility::HitTestInvisible);
    }
    FVector2D ComputeDesiredSize(float) const override { return {180,135}; }
    int32 OnPaint(const FPaintArgs&,const FGeometry& G,const FSlateRect&,FSlateWindowElementList& Out,
                  int32 Z,const FWidgetStyle&,bool) const override
    {
        using V=FVector2D;
        const V Size=G.GetLocalSize();
        const double K=FMath::Min(Size.X/320.,Size.Y/180.);
        if (K<.02) return Z;
        const V Origin=(Size-V(320.,180.)*K)*.5;
        const auto Line=[&](TArray<V> Points,FLinearColor Color,double Weight=2.)
        {
            for (auto& P:Points) P=Origin+K*P;
            FSlateDrawElement::MakeLines(Out,Z,G.ToPaintGeometry(),MoveTemp(Points),ESlateDrawEffect::None,Color,true,K*Weight);
        };
        const auto Box=[&](double X,double Y,double W,double H,FLinearColor Color)
        {
            if (H<=0 || W<=0) return;
            FSlateDrawElement::MakeBox(Out,Z,G.ToPaintGeometry(FVector2f(V(W,H)*K),
                FSlateLayoutTransform(FVector2f(Origin+K*V(X,Y)))),FYFStyle::WhiteBrush(),ESlateDrawEffect::None,Color);
        };
        const auto Oval=[&](V Centre,double W,double H,FLinearColor Color,double Weight=2.,double Power=1.)
        {
            TArray<V> Ring;
            auto Bend=[Power](double A){return FMath::Sign(A)*FMath::Pow(FMath::Abs(A),Power);};
            for (int J=0;J<=64;++J) Ring.Add(Centre+V(W*Bend(FMath::Cos(J*PI/32.)),H*Bend(FMath::Sin(J*PI/32.))));
            Line(MoveTemp(Ring),Color,Weight);
        };
        const auto Ice=FYFStyle::Lavender(), Lime=FYFStyle::Lime(), White=FLinearColor::White;
        const auto Purple=FYFStyle::VioletBright(), Dark=FYFStyle::NavyDeep(), Gold=FYFStyle::Gold();
        if (Kind==6)
        {
            const double Power=Ground==TEXT("old_trafford")?.31:Ground==TEXT("san_siro")?.43:
                Ground==TEXT("bernabeu")?.58:Ground==TEXT("camp_nou")?.8:1.;
            const auto Trim=Ground==TEXT("munich") || Ground==TEXT("old_trafford")?FYFStyle::Pink():
                Ground==TEXT("maracana")?Gold:Ice;
            for (int I=-1;I<6;++I)
                Line({{10,68.+I*20},{307,6.+I*20}},FYFStyle::NavySoft(),.7);
            for (int I=0;I<7;++I) Oval({160.,111.-I*5},134,55,I%2?Trim:Purple,4.5,Power);
            for (int I=0;I<5;++I) Oval({160.,81.},129-I*9,53-I*5, I?Purple:White,4,Power);
            for (int I=0;I<10;++I) Box(89.+I*14,58,14,50,I%2?FYFStyle::PitchLight():FYFStyle::PitchDark());
            Line({{91,60},{227,60},{227,106},{91,106},{91,60}},White,1.2);
            Line({{159,60},{159,106}},White,1.1);
            Oval({159,83},14,6,White,1.);
            for (double X:{92.,207.}) Line({{X,70},{X+19,70},{X+19,96},{X,96},{X,70}},White,1.);
            if (Ground==TEXT("wembley")) Line({{24,75},{60,35},{115,12},{190,6},{250,28},{291,70}},White,4);
            if (Ground==TEXT("san_siro")) for (double X:{35.,285.})
                for (int I=0;I<12;++I) Oval({X,128.-I*5},12,5,Ice,3);
        }
        else if (Kind==7)
        {
            double Peak=1.;
            for (auto A:Bars) Peak=FMath::Max(Peak,A.X+A.Y);
            for (int I=0;I<5;++I) Box(10,164.-I*36,300,1,FYFStyle::NavySoft());
            const double Step=300./FMath::Max(1,Bars.Num());
            for (int I=0;I<Bars.Num();++I)
            {
                const V B=Bars[I]*(144./Peak);
                Box(12+I*Step,164-B.X,Step*.70,B.X,Lime);
                Box(12+I*Step,164-B.X-B.Y,Step*.70,B.Y,Gold);
            }
        }
        else if (Kind==8)
        {
            for (double X:{76.,116.,156.,196.,236.}) Box(X,71,12,64,Ice);
            Box(58,140,206,7,White); Box(48,153,226,6,Purple);
            Line({{49,61},{161,13},{273,61},{49,61}},Lime,6);
            Oval({161,41},9,9,Gold,5);
        }
        else
        {
            const FLinearColor Tints[]={Ice,Lime,FLinearColor(.1f,.8f,1.f),FLinearColor(.1f,.94f,.56f),FYFStyle::Pink(),Gold};
            const auto C=Tints[Kind%UE_ARRAY_COUNT(Tints)];
            Oval({160,90},78,78,FYFStyle::NavySoft(),1);
            Oval({160,90},64,64,FYFStyle::NavySoft(),1);
            Line({{23,144},{293,36}},Purple,1.6);
            if (Kind==9)
            {
                Line({{131,27},{95,35},{60,79},{95,95},{111,72},{111,152},{209,152},{209,72},
                      {225,95},{260,79},{225,35},{189,27},{171,45},{149,45},{131,27}},C,5);
                Line({{154,73},{182,73},{156,128}},White,9);
            }
            if (Kind==10)
            {
                Oval({160,90},68,68,C,5);
                Line({{160,59},{191,81},{179,116},{141,116},{129,81},{160,59},{160,22}},White,4);
                Line({{129,81},{95,70}},C,4); Line({{191,81},{225,70}},C,4);
                Line({{141,116},{120,145}},C,4); Line({{179,116},{200,145}},C,4);
            }
            if (Kind==11)
            {
                for (int R=0;R<4;++R) for (int J=0;J<4-R%2;++J)
                    Box(53+54*J+27*(R%2),35+28*R,49,23,R%2?C:White);
            }
            if (Kind==12)
            {
                for (double X:{102.,218.})
                {
                    Oval({X,92},44,36,C,6,.75);
                    Line({{X-21,88},{X-8,77}},White,5);
                }
                Line({{146,83},{160,79},{174,83}},White,5);
            }
            if (Kind==13)
            {
                Oval({153,80},58,58,C,5); Oval({177,62},49,49,Dark,19);
                Line({{193,51},{228,51},{193,88},{228,88}},White,4);
                Box(73,149,174,7,C);
            }
            if (Kind==14)
            {
                Box(50,44,220,83,C);
                for (int W=0;W<5;++W) Box(59+42*W,55,34,37,Dark);
                for (double X:{98.,222.}) Oval({X,130},13,13,White,7);
                Box(60,101,200,5,Purple);
            }
            if (Kind==15)
            {
                Line({{77,66},{119,66},{174,28},{174,151},{119,112},{77,112},{77,66}},C,6);
                for (double X:{194.,219.,244.}) Line({{X,57},{X+11,90},{X,123}},White,4);
            }
            if (Kind==16)
            {
                Box(54,42,212,96,C); Box(63,51,194,78,Dark);
                for (int X=77;X<172;X+=8) Box(X,68,2+X%4,45,White);
                for (int Y=52;Y<122;Y+=14) Box(192,Y,4,9,C);
                Oval({226,89},17,17,C,4);
            }
            if (Kind==0)
            {
                Oval({160,90},92,29,C,3);
                Box(139,17,42,145,Purple); Box(128,57,64,66,C); Box(133,62,54,56,Dark);
                Line({{135,92},{148,92},{155,72},{162,106},{171,87},{184,87}},Lime,3);
            }
            if (Kind==1 || Kind==5)
            {
                const double Neck=Kind==1?42:57;
                Line({{128,154},{128,Neck+13},{149,Neck},{149,19},{171,19},{171,Neck},
                    {192,Neck+13},{192,154},{128,154}},C,4);
                Box(145,14,30,8,C); Box(132,Neck+20,56,65,Kind==1?Purple:Gold);
                if (Kind==1) Line({{169,69},{145,97},{170,97},{150,120}},Lime,6);
                else Line({{144,130},{144,89},{176,130},{176,89}},Dark,5);
            }
            if (Kind==2)
            {
                Line({{48,116},{130,80},{101,28},{125,24},{177,66},{251,44},{270,51},{249,69},
                      {189,89},{153,151},{126,158},{145,100},{72,126},{48,116}},C,5);
                Line({{75,105},{50,82},{84,99}},C,4);
            }
            if (Kind==3)
            {
                Line({{160,22},{221,46},{210,110},{160,155},{110,110},{99,46},{160,22}},C,6);
                Line({{127,84},{151,107},{193,62}},White,9);
            }
            if (Kind==4)
            {
                Line({{62,56},{92,48},{130,71},{145,50},{201,89},{248,103},{259,121},
                      {241,132},{68,132},{55,116},{62,56}},C,5);
                Line({{60,117},{234,117}},White,2);
                for (int I=0;I<3;++I) Line({{146.+I*16,67.+I*9},{112.+I*16,104.}},C,5);
                for (double X:{77.,98.,185.,210.,233.}) Box(X,132,9,10,Ice);
            }
        }
        return Z+1;
    }
private:
    int32 Kind=0;
    FString Ground;
    TArray<FVector2D> Bars;
};
