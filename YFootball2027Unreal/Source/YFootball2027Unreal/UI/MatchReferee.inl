// Included inside YFView_Match's private namespace. The diagram freezes the
// pass, even when the player returns onside before becoming involved.
class SOffsideDiagram final : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SOffsideDiagram) {}
        SLATE_ARGUMENT(TWeakObjectPtr<AFootballMatchManager>, Manager)
    SLATE_END_ARGS()
    void Construct(const FArguments& Args)
    {
        Manager=Args._Manager;
        SetVisibility(EVisibility::HitTestInvisible);
        ForceVolatile(true);
    }
    virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
    virtual int32 OnPaint(const FPaintArgs&,const FGeometry& Geo,const FSlateRect&,
        FSlateWindowElementList& Out,int32 Layer,const FWidgetStyle&,bool) const override
    {
        const auto* Match=Manager.Get();
        if (!Match) return Layer;
        const auto& W=Match->GetSimWorld();
        const auto& L=W.Ref.Review;
        using R=YSim::Laws::Reason;
        const auto Why=W.Ref.LastReason;
        if (!W.Reacting() || L.Involved<0 || W.Phase!=YSim::EMatchPhase::SetPiece ||
            (Why!=R::OffsideTouch && Why!=R::OffsideDuel && Why!=R::OffsideScreen)) return Layer;
        const FVector2D Area=Geo.GetLocalSize();
        if (Area.X<465 || Area.Y<305) return Layer;
        const double Width=FMath::Clamp(.28*Area.X,228.,316.);
        const FVector2D Origin(18.,Area.Y-192.);
        const auto Rect=[&](double X,double Y,double DX,double DY) {
            return Geo.ToPaintGeometry(FVector2f(DX,DY),FSlateLayoutTransform(
                FVector2f(Origin+FVector2D(X,Y))));
        };
        auto Box=[&](int32 Z,double X,double Y,double DX,double DY,FLinearColor Col,float Round=0.f) {
            if (DX<.2 || DY<.2) return;
            FSlateDrawElement::MakeBox(Out,Layer+Z,Rect(X,Y,DX,DY),
                Round>0?FYFStyle::RoundedBrush(Round):FYFStyle::WhiteBrush(),ESlateDrawEffect::None,Col);
        };
        auto Text=[&](double X,double Y,const FString& Caption,FLinearColor Col) {
            FSlateDrawElement::MakeText(Out,Layer+9,Rect(X,Y,Width-X,19),Caption,
                FYFStyle::Font(10,true),ESlateDrawEffect::None,Col);
        };
        const auto Ink=FYFStyle::NavyDeep(), White=FLinearColor::White, Lime=FYFStyle::Lime();
        const FLinearColor Red(1.f,.061f,.062f);
        const FLinearColor Chalk(.67f,.94f,.87f,.62f);
        Box(0,0,0,Width,172,FYFStyle::WithAlpha(Ink,.94f),8.f);
        Text(11,5,TEXT("越位示意  ·  出球瞬间"),White);
        Text(Width-67,5,TEXT("进攻  →"),Lime);
        constexpr double Top=27., H=115.;
        const double M=12., XScale=(Width-2*M)/52.5;
        auto X=[&](double V) { return M+V*XScale; };
        auto Y=[&](double V) { return Top+H*(.5+V*L.Direction/68.); };
        Box(1,M,Top,Width-2*M,H,FLinearColor(.013f,.14f,.095f));
        for (int I=0; I<5; ++I) Box(2,X(I*10.5),Top,5.25*XScale,H,FLinearColor(.06f,.28f,.135f,.47f));
        for (double V:{0.,52.5}) Box(3,X(V)-.5,Top,1,H,Chalk);
        for (double V:{-34.,34.}) Box(3,M,Y(V)-.5,Width-2*M,1,Chalk);
        for (double Depth:{16.5,5.5})
        {
            const double Front=X(52.5-Depth), HalfSpan=(3.66+Depth)*H/68.;
            const double Centre=Top+H*.5;
            Box(3,Front,Centre-HalfSpan,1,HalfSpan*2,Chalk);
            for (double S:{-1.,1.}) Box(3,Front,Centre+S*HalfSpan,X(52.5)-Front,1,Chalk);
        }
        const double Line=X(L.Line), Mark=X(L.Edge[L.Involved]);
        Box(4,Line,Top,X(52.5)-Line,H,FLinearColor(.85f,.035f,.08f,.15f));
        Box(5,Line-1,Top,2,H,Lime);
        for (int I=0;I<12;++I) Box(5,Mark-1,Top+10*I,2,5,Red);
        auto Dot=[&](double PX,double PY,double Size,int32 Z,FLinearColor Colour) {
            Box(Z,PX-Size/2.,PY-Size/2.,Size,Size,Colour,Size/2.);
        };
        // Goal-side edges share the very same scale as the two comparison lines.
        for (int I=0; I<22; ++I)
        {
            if (!(L.Active&(1u<<I)) || I==L.Involved || L.Edge[I]<0) continue;
            const bool Key=I==L.Defender && !L.BallSetsLine && L.Line>0;
            const double PX=X(L.Edge[I]), PY=Y(L.Players[I].Y);
            Dot(PX,PY,Key?12:8,6,Key?Lime:Ink);
            Dot(PX,PY,Key?7:6,7,I<11?Match->GetHomeKitColor():Match->GetAwayKitColor());
        }
        const double BX=X(FMath::Max(0.f,L.Ball.X*L.Direction+YSim::BallRadius));
        if (L.Ball.X*L.Direction>=-YSim::BallRadius)
        {
            Dot(BX,Y(L.Ball.Y),10,6,L.BallSetsLine?Lime:Ink);
            Dot(BX,Y(L.Ball.Y),5,7,White);
        }
        Dot(Mark,Y(L.Players[L.Involved].Y),13,8,White);
        Dot(Mark,Y(L.Players[L.Involved].Y),10,9,Red);
        Box(7,12,151,3,12,Lime);
        Text(21,148,L.Line<.001f?TEXT("中线"):L.BallSetsLine?TEXT("球的位置"):TEXT("防守线"),White);
        Box(7,Width-103,151,3,12,Red);
        Text(Width-94,148,TEXT("越位队员"),White);
        return Layer+10;
    }
private:
    TWeakObjectPtr<AFootballMatchManager> Manager;
};

TSharedRef<SWidget> DismissalMark(TWeakObjectPtr<AFootballMatchManager> Manager,int Team)
{
    return SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(2.f)).BorderBackgroundColor(FYFStyle::Danger())
        .Padding(FMargin(3.f,1.f))
        .Visibility_Lambda([Manager,Team](){
            return Manager.IsValid() && Manager->GetSimWorld().TeamStats[Team].RedCards ?
                EVisibility::HitTestInvisible : EVisibility::Collapsed;
        }) [ SNew(STextBlock).Font(FYFStyle::NumFont(9,true)).ColorAndOpacity(FLinearColor::White)
            .Text_Lambda([Manager,Team]() {
                return Manager.IsValid()?FText::AsNumber(Manager->GetSimWorld().TeamStats[Team].RedCards):FText::GetEmpty();
            }) ];
}


// A row is a team and a column is one round. The next live kick is
// outlined in gold. Red crosses and solid green markers remain distinguishable
// without colour. A retake cannot consume a column or advance the taker.
class SKickSequence final : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SKickSequence) {}
        SLATE_ARGUMENT(TWeakObjectPtr<AFootballMatchManager>, Manager)
    SLATE_END_ARGS()
    void Construct(const FArguments& Args)
    {
        Manager=Args._Manager;
        SetVisibility(EVisibility::HitTestInvisible);
        ForceVolatile(true);
    }
    virtual FVector2D ComputeDesiredSize(float) const override { return {247,78}; }
    virtual int32 OnPaint(const FPaintArgs&,const FGeometry& Geo,const FSlateRect&,
        FSlateWindowElementList& Out,int32 Layer,const FWidgetStyle&,bool) const override
    {
        const auto* Match=Manager.Get();
        if (!Match || !Match->GetSimWorld().Shootout.Started || Geo.GetLocalSize().X<240) return Layer;
        using R=Shootout27::Result;
        const auto& T=Match->GetSimWorld().Shootout;
        constexpr int Window=8;
        const int Last=FMath::Max(5,T.Round());
        const int First=FMath::Max(1,Last-Window+1);
        int Seen[2]{}, Result[2][Window]{};
        for (const auto& Kick:T.History)
        {
            if (Kick.Outcome==R::Retake) continue;
            const int Side=Kick.Player/11;
            const int N=++Seen[Side]-First;
            if (N>=0 && N<Window) Result[Side][N]=Kick.Outcome==R::Goal?1:-1;
        }
        const auto Rect=[&](float X,float Y,float W,float H){
            return Geo.ToPaintGeometry(FVector2f(W,H),FSlateLayoutTransform(FVector2f(X,Y)));
        };
        const auto Ink=FYFStyle::WithAlpha(FYFStyle::NavyDeep(),.95f);
        const auto Pale=FYFStyle::Lavender();
        const auto Label=[&](float X,float Y,const FString& Value,FLinearColor Tint,int32 Size) {
            FSlateDrawElement::MakeText(Out,Layer+3,Rect(X,Y,52,19),Value,
                FYFStyle::Font(Size,true),ESlateDrawEffect::None,Tint);
        };
        const auto Disc=[&](float X,float Y,float Radius,FLinearColor Tint,int32 Z) {
            FSlateDrawElement::MakeBox(Out,Layer+Z,Rect(X-Radius,Y-Radius,Radius*2,Radius*2),
                FYFStyle::RoundedBrush(Radius),ESlateDrawEffect::None,Tint);
        };
        FSlateDrawElement::MakeBox(Out,Layer,Rect(0,0,70+22*(Last-First+1),77),
            FYFStyle::RoundedBrush(7.f),ESlateDrawEffect::None,Ink);
        Label(11,4,TEXT("轮次"),Pale,9);
        for (int Row=0;Row<2;++Row)
        {
            const float Y=34.f+25.f*Row;
            const bool Turn=T.InProgress() && T.Taker/11==Row;
            Label(11,Y-9,Row?Match->GetAwayClubAbbr():Match->GetHomeClubAbbr(),
                Turn?FYFStyle::Gold():FLinearColor::White,10);
            for (int N=0;N<=Last-First;++N)
            {
                const int Round=First+N;
                const float X=67.f+22.f*N;
                if (!Row) Label(X-(Round<10?3.5f:7.f),4,FString::FromInt(Round),Pale,9);
                const int K=Result[Row][N];
                if (K==1) Disc(X,Y,6.6f,FYFStyle::Lime(),1);
                else if (K==-1)
                {
                    for (int S:{-1,1})
                        FSlateDrawElement::MakeLines(Out,Layer+2,Geo.ToPaintGeometry(),
                            TArray<FVector2D>{{X-4.8,Y-4.8*S},{X+4.8,Y+4.8*S}},
                            ESlateDrawEffect::None,FLinearColor(1.f,.14f,.17f),true,2.7f);
                }
                else
                {
                    const bool Next=Turn && T.Round()==Round;
                    Disc(X,Y,Next?7.6f:5.7f,Next?FYFStyle::Gold():FYFStyle::WithAlpha(Pale,.47f),1);
                    Disc(X,Y,Next?5.2f:4.2f,FYFStyle::NavyDeep(),2);
                }
            }
        }
        return Layer+4;
    }
private:
    TWeakObjectPtr<AFootballMatchManager> Manager;
};

// The VAR frame is the 3D view itself. Both strips use the same frozen,
// goal-side coordinates as the Law 11 decision, never a guessed defender.
class SMatchReplayOverlay final : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SMatchReplayOverlay) {}
        SLATE_ARGUMENT(TWeakObjectPtr<AFootballMatchManager>, Manager)
    SLATE_END_ARGS()
    void Construct(const FArguments& Args)
    {
        Manager=Args._Manager;
        SetVisibility(EVisibility::HitTestInvisible);
        ForceVolatile(true);
    }
    virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
    virtual int32 OnPaint(const FPaintArgs&,const FGeometry& Geo,const FSlateRect&,
        FSlateWindowElementList& Out,int32 Layer,const FWidgetStyle&,bool) const override
    {
        const auto* Match=Manager.Get();
        const auto* Review=Match?Match->ReviewGraphic():nullptr;
        const auto Area=Geo.GetLocalSize();
        if (!Review || !Review->ShowOverlay() || Area.X<300 || Area.Y<180) return Layer;
        const auto Ink=FYFStyle::NavyDeep(), White=FLinearColor::White;
        const FLinearColor Mark=Review->Onside?FYFStyle::Lime():FLinearColor(1.f,.07f,.09f);
        const FLinearColor Cyan(.03f,.83f,1.f);
        const auto Lime=FYFStyle::Lime();
        const auto Rect=[&](double X,double Y,double Width,double Height) {
            return Geo.ToPaintGeometry(FVector2f(Width,Height),FSlateLayoutTransform(FVector2f(X,Y)));
        };
        auto Box=[&](int Z,double X,double Y,double Width,double Height,FLinearColor Colour,float Round=0.f)
        {
            if (Width<.25 || Height<.25) return;
            FSlateDrawElement::MakeBox(Out,Layer+Z,Rect(X,Y,Width,Height),
                Round>0?FYFStyle::RoundedBrush(Round):FYFStyle::WhiteBrush(),ESlateDrawEffect::None,Colour);
        };
        auto Text=[&](double X,double Y,FString Caption,int Size,FLinearColor Colour)
        {
            FSlateDrawElement::MakeText(Out,Layer+10,Rect(X,Y,Area.X-X,24),Caption,
                FYFStyle::Font(Size,true),ESlateDrawEffect::None,Colour);
        };
        const bool VAR=Review->Kind==EFieldReview::Line || Review->Onside;
        auto* PC=Match->GetWorld()?Match->GetWorld()->GetFirstPlayerController():nullptr;
        if (Review->DrawLines && PC)
        {
            int32 W=0,H=0;
            PC->GetViewportSize(W,H);
            if (W<=0 || H<=0) return Layer;
            const auto& L=Review->Line;
            auto Project=[&](double X,double Y,double Z,FVector2D& Screen)
            {
                FVector2D Pixels;
                if (!PC->ProjectWorldLocationToScreen(FVector(X*L.Direction,Y,Z)*100.,Pixels,true)) return false;
                Screen=Pixels*Area/FVector2D(W,H);
                return !Screen.ContainsNaN();
            };
            const auto Stroke=[&](FVector2D A,FVector2D B,FLinearColor Colour,float Width,int Z)
            {
                if ((A-B).SizeSquared()<.03) return;
                FSlateDrawElement::MakeLines(Out,Layer+Z,Geo.ToPaintGeometry(),
                    {FVector2f(A),FVector2f(B)},ESlateDrawEffect::None,Colour,true,Width);
            };
            if (Review->Diagram)
            {
                for (int32 I=0;I<22;++I)
                {
                    if (!(L.Active&(1u<<I))) continue;
                    FVector2D Pt;
                    if (!Project(L.Players[I].X*L.Direction,L.Players[I].Y,.06,Pt)) continue;
                    const auto Colour=I==L.Involved?Mark:I==L.Defender?Cyan:
                        I/11==L.Involved/11?Lime:White;
                    const double R=(I==L.Involved || I==L.Defender)?7.:4.;
                    Box(4,Pt.X-R-1,Pt.Y-R-1,R*2+2,R*2+2,Ink,R+1);
                    Box(5,Pt.X-R,Pt.Y-R,R*2,R*2,Colour,R);
                }
            }
            const double Edge=L.Edge[L.Involved];
            const bool BallLine=L.BallSetsLine || L.Defender<0;
            const bool Halfway=L.Line<=0.f;
            const double DefY=YSim::ReplayLens::ReferenceY(L);
            const double AttY=L.Players[L.Involved].Y;
            // Both stripes lie on the pitch in metres. Bound the extra translucent
            // strokes by their projected size on screen, even for a long separation.
            FVector2D A0,A1,D0,D1;
            const bool Visible=Project(Edge,Review->FirstY,.015,A0) && Project(Edge,Review->LastY,.015,A1) &&
                               Project(L.Line,Review->FirstY,.015,D0) && Project(L.Line,Review->LastY,.015,D1);
            if (Visible)
            {
                const auto MidA=(A0+A1)*.5;
                const auto MidD=(D0+D1)*.5;
                const double Gap=FMath::Abs(MidA.X-MidD.X);
                const int32 Steps=FMath::Clamp(FMath::CeilToInt(Gap/2.),1,48);
                for (int32 I=0; I<Steps && Gap>4.; ++I)
                {
                    const double F=(I+.5)/Steps;
                    Stroke(FMath::Lerp(D0,A0,F),FMath::Lerp(D1,A1,F),
                        FYFStyle::WithAlpha(Mark,.115f),float(Gap/Steps+1.),0);
                }
                Stroke(D0,D1,FYFStyle::WithAlpha(Ink,.64f),5.4f,1);
                Stroke(A0,A1,FYFStyle::WithAlpha(Ink,.64f),5.4f,1);
                Stroke(D0,D1,Cyan,2.65f,2);
                // Never widen the actual player gap for legibility. On close
                // decisions interleave the two colours along the coincident lines.
                if (Gap>3.2) Stroke(A0,A1,Mark,2.65f,2);
                else
                {
                    const double Span=FMath::Max(1.,FMath::Abs(A1.Y-A0.Y));
                    for(double Y=0;Y<Area.Y;Y+=16.)
                    {
                        const double T=(Y-FMath::Min(A0.Y,A1.Y))/Span;
                        if (T<0 || T>1) continue;
                        const auto Low=A0.Y<A1.Y?A0:A1;
                        const auto High=A0.Y<A1.Y?A1:A0;
                        Stroke(FMath::Lerp(Low,High,T),FMath::Lerp(Low,High,FMath::Min(1.,T+8./Span)),Mark,2.65f,3);
                    }
                }
            }
            FVector2D RefPoint,AttPoint;
            if (Project(Edge,AttY,.02,AttPoint) && Project(L.Line,DefY,.02,RefPoint))
            {
                const auto& Simulation=Match->GetSimWorld();
                const auto Measure=FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
                const bool TowardsRight=AttPoint.X>RefPoint.X ||
                    (FMath::Abs(AttPoint.X-RefPoint.X)<1. && L.Direction<0);
                const auto Marker=[&](int32 Index,const FVector2D& Contact,bool Right,FLinearColor Tone)
                {
                    const bool Ball=Index<0;
                    const auto Centre=Ball?L.Ball:L.Players[Index];
                    const double X=Centre.X*L.Direction;
                    const double Radius=Ball?.30:.63;
                    const double MarkerX=Ball?L.Line:L.Edge[Index];
                    const double Height=Ball?L.Ball.Z:L.Height[Index];
                    FVector2D Tip;
                    if (Project(MarkerX,Centre.Y,Height,Tip))
                    {
                        Stroke(Contact,Tip,FYFStyle::WithAlpha(Tone,.9f),1.8f,3);
                        if ((Contact-Tip).Size()>8.)
                        {
                            Box(5,Tip.X-3.5,Tip.Y-3.5,7,7,Ink,3.5f);
                            Box(6,Tip.X-2,Tip.Y-2,4,4,Tone,2.f);
                        }
                    }
                    FVector2D Previous;
                    for (int32 K=0; K<=40; ++K)
                    {
                        const double Angle=2.*PI*K/40.;
                        FVector2D Screen;
                        if (!Project(X+Radius*FMath::Cos(Angle),Centre.Y+Radius*FMath::Sin(Angle),.025,Screen)) break;
                        if (K)
                        {
                            Stroke(Previous,Screen,FYFStyle::WithAlpha(Ink,.83f),4.f,3);
                            Stroke(Previous,Screen,Tone,2.2f,4);
                        }
                        Previous=Screen;
                    }
                    Box(5,Contact.X-5,Contact.Y-5,10,10,Ink,5.f);
                    Box(6,Contact.X-3,Contact.Y-3,6,6,Tone,3.f);
                    if (Area.X<580 || Area.Y<330) return;
                    FString Label=Ball?FString(TEXT("球的位置")):FString(UTF8_TO_TCHAR(Simulation.Players[Index].Profile.Name.c_str()));
                    const auto Face=FYFStyle::Font(11,true);
                    const FString Part=Ball?FString():FString(TEXT(" · "))+UTF8_TO_TCHAR(YSim::Laws::PartName(L.Part[Index]));
                    while (Label.Len()>3 && Measure->Measure(Label+Part,Face).X>163.)
                        Label=Label.Left(Label.Len()-2)+TEXT("…");
                    Label+=Part;
                    const double Width=Measure->Measure(Label,Face).X+24.;
                    const double Top=FMath::Clamp(Contact.Y-45.,22.,Area.Y-132.);
                    const double Offset=FMath::Clamp(Area.X*.061,37.,82.);
                    const double Left=FMath::Clamp(Contact.X+(Right?Offset:-Offset-Width),12.,Area.X-Width-12.);
                    const FVector2D End(Right?Left:Left+Width,Top+12.);
                    const FVector2D Bend((End.X+Contact.X)*.5,Top+12.);
                    Stroke(Contact,Bend,Tone,1.65f,4);
                    Stroke(Bend,End,Tone,1.65f,4);
                    Box(6,Left,Top,Width,24,FYFStyle::WithAlpha(Ink,.94f),4.f);
                    Box(7,Right?Left:Left+Width-3.,Top+3.,3.,18.,Tone,1.5f);
                    Text(Left+12,Top+4,Label,11,White);
                };
                if (!Halfway) Marker(BallLine?-1:L.Defender,RefPoint,!TowardsRight,Cyan);
                Marker(L.Involved,AttPoint,TowardsRight,Mark);
                FVector2D A,B;
                const double Y=FMath::Clamp((AttY+DefY)*.5,-31.,31.);
                if (Project(L.Line,Y,.05,A) && Project(Edge,Y,.05,B) && (A-B).Size()>10.)
                {
                    Stroke(A,B,White,1.5f,4);
                    Stroke(A-FVector2D(0,4),A+FVector2D(0,4),White,1.5f,4);
                    Stroke(B-FVector2D(0,4),B+FVector2D(0,4),White,1.5f,4);
                }
            }
            if (Area.X>840 && L.Passer>=0)
            {
                const auto& Pass=Match->GetSimWorld().Players[L.Passer];
                const auto Name=FString(UTF8_TO_TCHAR(Pass.Profile.Name.c_str()));
                const auto Face=FYFStyle::Font(11,true);
                auto Caption=FString(Review->Diagram?TEXT("出球位置示意  ·  "):
                    Review->ReleaseOnly?TEXT("出球定格  ·  "):TEXT("出球  ·  "))+Name;
                const auto Measure=FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
                while (Caption.Len()>8 && Measure->Measure(Caption,Face).X>196.)
                    Caption=Caption.Left(Caption.Len()-2)+TEXT("…");
                const double X=Measure->Measure(Caption,Face).X+54.;
                Box(7,22,18,X+55.,34,FYFStyle::WithAlpha(Ink,.94f),5.f);
                Box(8,33,26,3,18,Lime);
                Text(44,25,Caption,11,White);
                Text(X,25,Review->Toward>0?TEXT("进攻 →"):TEXT("← 进攻"),11,Lime);
                FVector2D Spot;
                if (!BallLine && Project(L.Ball.X*L.Direction,L.Ball.Y,L.Ball.Z,Spot) &&
                    Spot.X>24. && Spot.X<Area.X-24. && Spot.Y>78. && Spot.Y<Area.Y-104.)
                {
                    const double Radius=13.;
                    for (int32 K=0; K<32; ++K)
                    {
                        if (K%8<2) continue;
                        const double A=K*PI/16.,B=A+PI/16.;
                        Stroke(Spot+FVector2D(FMath::Cos(A),FMath::Sin(A))*Radius,
                            Spot+FVector2D(FMath::Cos(B),FMath::Sin(B))*Radius,Lime,2.25f,4);
                    }
                }
            }
            if (Area.X>555)
            {
                const double X=Area.X-241;
                Box(7,X,Area.Y-54,219,32,FYFStyle::WithAlpha(Ink,.96f),5.f);
                Box(8,X+12,Area.Y-46,4,16,Cyan);
                Text(X+24,Area.Y-47,Halfway?TEXT("中线"):BallLine?TEXT("球的位置"):TEXT("防守线"),11,White);
                Box(8,X+115,Area.Y-46,4,16,Mark);
                Text(X+128,Area.Y-47,Review->Onside?TEXT("进球队员"):TEXT("越位队员"),11,White);
            }
        }
        const double Left=22., Y=Area.Y-97.;
        const double MaxWidth=Area.X-Left-(VAR && Area.X>555?251.:22.);
        const auto Measure=FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
        const auto CaptionFont=FYFStyle::Font(12,true);
        const double Desired=Measure->Measure(Review->Description,CaptionFont).X+44.;
        const double Width=FMath::Min(FMath::Clamp(Desired,420.,630.),MaxWidth);
        Box(7,Left,Y,Width,75,FYFStyle::WithAlpha(Ink,.965f),6.f);
        Box(8,Left+14,Y+13,4,17,VAR?Cyan:Lime);
        Text(Left+27,Y+8,Review->Title,15,VAR?Cyan:Lime);
        const TCHAR* Seats[]={TEXT("主裁"),TEXT("第一助理"),TEXT("第二助理"),TEXT("第四官员")};
        if (Width>265)
        {
            FString Seat=Review->Angle;
            if (Review->Official>=0)
                Seat=FString(Seats[Review->Official])+(Review->AwayFromAction?TEXT(" · 画外"):
                    Review->SightBlocked?TEXT(" · 有遮挡"):TEXT(" · 观察"));
            Text(Left+Width-107,Y+13,Seat,10,White);
        }
        if (!Review->DrawLines && !Review->Verdict && Review->MissingLead)
            Text(Left+12,Y-26,TEXT("从可用画面开始"),10,White);
        FString Body=Review->Description;
        // Protect the ruling and distance on compact screens. Abbreviate
        // the name before dropping any part of the referee's explanation.
        const int32 Divider=Body.Find(TEXT("   ·   "));
        if (VAR && Divider>0 && Desired>Width)
        {
            FString Name=Body.Left(Divider);
            const FString Verdict=Body.Mid(Divider);
            while (Name.Len()>1 && Measure->Measure(Name+TEXT("…")+Verdict,CaptionFont).X>Width-44)
                Name.LeftChopInline(1);
            Body=Name.Len()>1?Name+TEXT("…")+Verdict:Verdict.Mid(7);
        }
        while (Body.Len()>3 && Measure->Measure(Body,CaptionFont).X>Width-44)
            Body=Body.Left(Body.Len()-2)+TEXT("…");
        Text(Left+15,Y+39,Body,12,White);
        Box(9,Left+4,Y+71,Width-8,3,FYFStyle::WithAlpha(White,.2f));
        Box(10,Left+4,Y+71,(Width-8)*Review->Progress,3,VAR?Cyan:Lime);
        return Layer+11;
    }
private:
    TWeakObjectPtr<AFootballMatchManager> Manager;
};
