#include "UI/YFViews.h"
#include "UI/FYFStyle.h"
#include "Data/WorldVenues.h"
#include "Data/YFootballGameInstance.h"
#include "Match3D/FootballMatchManager.h"
#include "Match3D/VenueTour.h"
#include "Rendering/DrawElements.h"
#include "Framework/Application/SlateApplication.h"
#include "Fonts/FontMeasure.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace YFWorldMap
{
using V=FVector2D;
static TSharedRef<SWidget> Label(const FString& Text,int Size,FLinearColor Color,bool Bold=false)
{
    return SNew(STextBlock).Text(FText::FromString(Text)).Font(FYFStyle::Font(Size,Bold))
        .AutoWrapText(true).ColorAndOpacity(Color);
}
static TSharedRef<SWidget> Action(const FString& Text,TFunction<void()> Click,bool Active=false,bool Enable=true,bool Locked=false)
{
    return SNew(SYFNeoButton).Label(Text).Enabled(Enable).FontSize(12).HasIcon(Locked).Icon(EYFIcon::Lock).MinHeight(38).ShadowOffset(2)
        .ContentPadding(FMargin(10,5)).Variant(Active?EYFButtonVariant::Lime:EYFButtonVariant::Cream)
        .OnClicked(FOnClicked::CreateLambda([Click]{Click(); return FReply::Handled();}));
}
void RequestVisit(const FYFViewCtx& C,const FString& Id)
{
    if (C.State->WorldFocus!=Id || C.State->ConfirmPass || C.GI->bIsSyncing) return;
    C.GI->ExchangeNotice.Reset();
    if (!C.GI->CanVisit(Id))
        C.State->ConfirmPass=true;
    else if (C.MatchMgr && C.MatchMgr->EnterTour(false,Id))
    {
        C.State->WorldOpen=false;
        C.State->CurrentPage=EYFPage::Hub;
    }
    else C.GI->ExchangeNotice=TEXT("场地暂时无法进入");
    C.Refresh();
}

static bool CanPay(const UYFootballGameInstance& GI)
{
    return !GI.bIsSyncing && !GI.bSavingState && GI.BalanceEur>=UYFootballGameInstance::ExchangePrice;
}

void AnswerPurchase(const FYFViewCtx& C,const FString& Id,bool Buy)
{
    if (!C.State->ConfirmPass || C.State->WorldFocus!=Id) return;
    if (Buy && !CanPay(*C.GI)) return;
    C.State->ConfirmPass=false;
    if (Buy && !C.GI->CanVisit(Id)) C.GI->BuyExchange(Id);
    C.Refresh();
}

static TSharedRef<SWidget> PurchaseDialog(const FYFViewCtx& C,const FString& Id)
{
    const auto Price=UYFootballGameInstance::ExchangePrice;
    const auto Balance=C.GI->BalanceEur;
    const auto White=FLinearColor::White;
    const bool Enough=Balance>=Price;
    const FString Question=FString::Printf(TEXT("是否花费 %s 永久解锁%s的交流资格？"),
        *FYFStyle::FormatEur(Price),*YFVenues::Get(Id).Label);
    auto Panel=SNew(SVerticalBox)
        +SVerticalBox::Slot().AutoHeight()
        [Label(TEXT("购买交流资格"),21,White,true)]
        +SVerticalBox::Slot().AutoHeight().Padding(0,14,0,0)
        [Label(Question,14,FYFStyle::Lavender())]
        +SVerticalBox::Slot().AutoHeight().Padding(0,18,0,0)
        [SNew(SHorizontalBox)
            +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
            [Label(TEXT("俱乐部余额"),14,White)]
            +SHorizontalBox::Slot().AutoWidth()
            [SNew(STextBlock).Font(FYFStyle::Font(16,true)).ColorAndOpacity(Enough?FYFStyle::Lime():FYFStyle::Pink())
                .Text(FText::FromString(FYFStyle::FormatEur(Balance)))]]
        +SVerticalBox::Slot().AutoHeight().Padding(0,24,0,0)
        [SNew(SHorizontalBox)
            +SHorizontalBox::Slot().FillWidth(1).Padding(0,0,6,0)
            [Action(TEXT("取消"),[C,Id]{AnswerPurchase(C,Id,false);})]
            +SHorizontalBox::Slot().FillWidth(1).Padding(6,0,0,0)
            [Action(!Enough?TEXT("余额不足"):CanPay(*C.GI)?TEXT("确认购买"):TEXT("同步中…"),
                [C,Id]{AnswerPurchase(C,Id,true);},true,CanPay(*C.GI))]];
    return SNew(SBorder).BorderImage(FYFStyle::WhiteBrush())
        .BorderBackgroundColor(FLinearColor(0,0,.015f,.70f)).Padding(0)
        [SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
            [SNew(SBox).WidthOverride(1080).HeightOverride(640).HAlign(HAlign_Center).VAlign(VAlign_Center)
                [SNew(SBox).WidthOverride(500)
                    [SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(14))
                        .BorderBackgroundColor(FYFStyle::Navy()).Padding(28)[Panel]]]]];
}

void Focus(const FYFViewCtx& C,const FString& Key)
{
    auto& W=*C.State;
    if (!Key.IsEmpty() && W.WorldFocus==Key)
    {
        if (!C.MatchMgr || !C.MatchMgr->BeginFilm(Key)) C.GI->ExchangeNotice=TEXT("暂时无法播放");
    }
    else
    {
        W.MapFrom=W.MapCentre;
        W.MapFromZoom=W.MapZoom;
        W.MapCentre=Key.IsEmpty()?V::ZeroVector:Get(Key).Location;
        W.MapZoom=Key.IsEmpty()?1.:13.;
        W.WorldFocus=Key;
        W.ZoomStarted=FPlatformTime::Seconds();
        W.ConfirmPass=false;
        C.GI->ExchangeNotice.Reset();
    }
    C.Refresh();
}

class SChart final:public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SChart) : _Flying(false), _Globe(false) {}
        SLATE_ARGUMENT(FYFViewCtx,Context)
        SLATE_ARGUMENT(bool,Flying)
        SLATE_ARGUMENT(bool,Globe)
    SLATE_END_ARGS()
    void Construct(const FArguments& Args)
    {
        C=Args._Context;
        Flight=Args._Flying;
        Small=Args._Globe;
        if (!Small)
        {
            Land=C.GetHubBrush(TEXT("world_land.png"));
            Europe=C.GetHubBrush(TEXT("world_europe.png"));
            Brazil=C.GetHubBrush(TEXT("world_brazil.png"));
        }
        SetClipping(EWidgetClipping::ClipToBounds);
        ForceVolatile(true);
        if (Small) SetToolTipText(FText::FromString(TEXT("世界 · 球场与城市交流")));
    }
    V ComputeDesiredSize(float) const override {return Small?V(42,44):V(660,390);}
    FCursorReply OnCursorQuery(const FGeometry&,const FPointerEvent&) const override
    {
        return FCursorReply::Cursor(Dragging?EMouseCursor::GrabHandClosed:
            Small || Hover!=INDEX_NONE?EMouseCursor::Hand:EMouseCursor::Default);
    }
    int Hit(V Point) const
    {
        int Result=INDEX_NONE;
        double Distance=DBL_MAX;
        for(int I=0;I<Pins.Num();++I)
        {
            const double Dist=(Pins[I]-Point).Size();
            if ((Dist<HitRadius || Labels[I].IsInside(Point)) && Dist<Distance)
            {Distance=Dist; Result=I;}
        }
        if (Result==INDEX_NONE)
        {
            for (int I=0;I<Anchors.Num();++I)
            {
                const double Dist=(Anchors[I]-Point).Size();
                if(Dist<FMath::Min(Distance,HitRadius*.48)) {Distance=Dist;Result=I;}
            }
        }
        return Result;
    }
    static V Units(V Size,bool Half)
    {
        const double X=Size.X/360.,Y=Size.Y/180.;
        return {Half?FMath::Max(X,Y):X,Y};
    }
    void Bound(V Size)
    {
        auto& W=*C.State;
        const V Edge=V(180,90)-Size/(Units(Size,!W.WorldFocus.IsEmpty())*(2.*W.MapZoom));
        W.MapCentre.X=FMath::Clamp(W.MapCentre.X,-FMath::Abs(Edge.X),FMath::Abs(Edge.X));
        W.MapCentre.Y=FMath::Clamp(W.MapCentre.Y,-FMath::Abs(Edge.Y),FMath::Abs(Edge.Y));
        W.ZoomStarted=0;
    }
    void Magnify(double Factor,V Pivot=V::ZeroVector)
    {
        const V Size=GetCachedGeometry().GetLocalSize();
        if (Size.X<1 || Size.Y<1 || Small || Flight) return;
        auto& W=*C.State;
        const double Old=W.MapZoom;
        W.MapZoom=FMath::Clamp(Old*Factor,1.,32.);
        W.MapCentre+=Pivot*V(1,-1)/Units(Size,!W.WorldFocus.IsEmpty())*(1./Old-1./W.MapZoom);
        Bound(Size);
    }
    FReply OnMouseWheel(const FGeometry& G,const FPointerEvent& E) override
    {
        if(Small || Flight) return FReply::Unhandled();
        Magnify(FMath::Pow(1.23,FMath::Clamp(double(E.GetWheelDelta()),-3.,3.)),
                G.AbsoluteToLocal(E.GetScreenSpacePosition())-G.GetLocalSize()*.5);
        return FReply::Handled();
    }
    FReply OnMouseMove(const FGeometry& G,const FPointerEvent& E) override
    {
        const V Point=G.AbsoluteToLocal(E.GetScreenSpacePosition());
        if (HasMouseCapture() && !Small && !Flight)
        {
            Dragging|=(Point-Start).Size()>5.;
            if (Dragging)
            {
                auto& W=*C.State;
                W.MapCentre+=(Last-Point)*V(1,-1)/(Units(G.GetLocalSize(),!W.WorldFocus.IsEmpty())*W.MapZoom);
                Bound(G.GetLocalSize());
                Last=Point;
                Hover=INDEX_NONE;
            }
            return FReply::Handled();
        }
        Hover=Hit(Point);
        return FReply::Unhandled();
    }
    void OnMouseLeave(const FPointerEvent& E) override { Hover=INDEX_NONE; SLeafWidget::OnMouseLeave(E); }
    FReply OnMouseButtonDown(const FGeometry& G,const FPointerEvent& E) override
    {
        if (Flight || E.GetEffectingButton()!=EKeys::LeftMouseButton) return FReply::Unhandled();
        if (Small) { if(C.State->WorldOpen) Focus(C,TEXT("")); else YFOpenWorld(C); return FReply::Handled(); }
        Last=Start=G.AbsoluteToLocal(E.GetScreenSpacePosition());
        Pressed=Hit(Start); Dragging=false;
        return FReply::Handled().CaptureMouse(SharedThis(this));
    }
    FReply OnMouseButtonUp(const FGeometry&,const FPointerEvent& E) override
    {
        if (!HasMouseCapture() || E.GetEffectingButton()!=EKeys::LeftMouseButton) return FReply::Unhandled();
        if (!Dragging && Pressed!=INDEX_NONE) Focus(C,Sites[Pressed].Key);
        Dragging=false;
        return FReply::Handled().ReleaseMouseCapture();
    }
    void OnMouseCaptureLost(const FCaptureLostEvent& E) override { Dragging=false; SLeafWidget::OnMouseCaptureLost(E); }
    int32 OnPaint(const FPaintArgs&,const FGeometry& G,const FSlateRect&,FSlateWindowElementList& Out,
                  int32 Z,const FWidgetStyle&,bool) const override
    {
        const V Size=G.GetLocalSize(),Mid=Size*.5;
        if(Size.X<2 || Size.Y<2) return Z;
        const double Now=FPlatformTime::Seconds();
        const auto Lime=FYFStyle::Lime(),Navy=FYFStyle::NavyDeep(),White=FLinearColor::White;
        auto At=[&](V P,V Ext){return G.ToPaintGeometry(FVector2f(Ext),FSlateLayoutTransform(FVector2f(P)));};
        auto Line=[&](TArray<V> P,FLinearColor Color,float Width=1.f)
        {
            FSlateDrawElement::MakeLines(Out,Z,G.ToPaintGeometry(),MoveTemp(P),ESlateDrawEffect::None,Color,true,Width);
        };
        auto Ring=[&](V P,double R,FLinearColor Color,float Width)
        {
            TArray<V> Points;
            for(int J=0;J<=40;++J) Points.Add(P+V(FMath::Cos(J*PI/20.),FMath::Sin(J*PI/20.))*R);
            Line(MoveTemp(Points),Color,Width);
        };
        auto Disc=[&](V P,double R,FLinearColor Color)
        {
            FSlateDrawElement::MakeBox(Out,Z,At(P-V(R,R),V(2*R,2*R)),FYFStyle::RoundedBrush(R),ESlateDrawEffect::None,Color);
        };
        if(Small)
        {
            const bool Active=IsHovered() || C.State->WorldOpen;
            Disc(Mid,20,Navy);
            ++Z;
            const auto Ink=Active?Lime:White;
            Ring(Mid,15,Ink,1.5f);
            for(int J=0;J<4;++J)
            {
                TArray<V> Arc;
                const double X=FMath::Sin(J*PI/2.+(Active?Now*2.1:.55));
                for(int K=0;K<=16;++K) Arc.Add(Mid+V(X*FMath::Sin(K*PI/16.),FMath::Cos(K*PI/16.))*15.);
                Line(MoveTemp(Arc),Ink,1.2f);
            }
            for(int H:{-7,0,7}) Line({Mid+V(-13,H),Mid+V(13,H)},Ink,1.1f);
            return Z;
        }
        const double Base=FMath::Min(Size.X/360.,Size.Y/180.);
        auto View=[&](const FString& Id){return Id.IsEmpty()?V::ZeroVector:Get(Id).Location;};
        const auto& W=*C.State;
        const double Blend=FMath::SmoothStep(0.,.65,Now-W.ZoomStarted);
        double Zoom=FMath::Lerp(W.MapFromZoom,W.MapZoom,Blend);
        V Centre=FMath::Lerp(W.MapFrom,W.MapCentre,Blend);
        const FString Target=Flight?C.MatchMgr->FlightTo:W.WorldFocus;
        V From=View(Flight?C.MatchMgr->FlightFrom:C.GI->HomeVenue),To=View(Target);
        if (Flight && Target.IsEmpty()) return Z;
        if (Flight)
        {
            Centre=(From+To)*.5;
            Zoom=FMath::Clamp(FMath::Min(Size.X/(FMath::Abs(To.X-From.X)+5.),Size.Y/(FMath::Abs(To.Y-From.Y)+5.))*.68/Base,1.,34.);
        }
        const V Scale=Flight?V(Base,Base)*Zoom:Units(Size,!W.WorldFocus.IsEmpty())*Zoom;
        auto Project=[&](V P){return Mid+(P-Centre)*V(1,-1)*Scale;};
        const V Top=Project({-180,90}),Ext=V(360.,180.)*Scale;
        FSlateDrawElement::MakeBox(Out,Z++,At(V::ZeroVector,Size),FYFStyle::WhiteBrush(),ESlateDrawEffect::None,Navy);
        if (Land) FSlateDrawElement::MakeBox(Out,Z++,At(Top,Ext),Land);
        if (Zoom>5. || (Flight && Zoom>3.5))
        {
            auto Region=[&](const FSlateBrush* Chart,V Corner,V Span)
            {
                const V Min=Project(Corner),Extent=Span*Scale;
                if (!Chart || Min.X>Size.X || Min.Y>Size.Y || Min.X+Extent.X<0 || Min.Y+Extent.Y<0) return;
                FSlateDrawElement::MakeBox(Out,Z++,At(Min,Extent),Chart,ESlateDrawEffect::None,
                    FYFStyle::WithAlpha(White,Flight?1.:FMath::SmoothStep(5.,9.,Zoom)));
            };
            Region(Europe,{-24,68},{56,42});
            Region(Brazil,{-64,-7},{42,32});
        }
        const int Step=Zoom>16?1:Zoom>5?5:30;
        const FLinearColor Grid(.48,.78,1,.11);
        for (int X=-180;X<=180;X+=Step)
        {
            const double A=Project({double(X),0}).X;
            if (A>0 && A<Size.X) Line({{A,0},{A,Size.Y}},Grid);
        }
        for (int Y=-90;Y<=90;Y+=Step)
        {
            const double B=Project({0,double(Y)}).Y;
            if (B>0 && B<Size.Y) Line({{0,B},{Size.X,B}},Grid);
        }
        ++Z;
        if (Flight)
        {
            const V A=Project(From),B=Project(To),D=B-A;
            V Bend=V(D.Y,-D.X).GetSafeNormal()*FMath::Min(90.,.28*D.Size());
            if (Bend.Y>0) Bend=-Bend;
            auto Path=[&](double T){return A+D*T+Bend*(4.*T*(1.-T));};
            const double T=C.MatchMgr->FlightProgress;
            for (int K=0;K<48;K+=2) Line({Path(K/48.),Path((K+1)/48.)},White,2);
            TArray<V> Trail;
            if(T>.001)
            {
                for(int K=0;K<=48;++K) Trail.Add(Path(T*K/48.));
                Line(MoveTemp(Trail),Lime,3);
            }
            Disc(A,6,White); Disc(B,7,Lime); Ring(B,14+6*FMath::Sin(Now*4.),Lime,2);
            ++Z;
            const V P=Path(T),F=(D+Bend*(4.-8.*T)).GetSafeNormal(),Side(-F.Y,F.X);
            Line({P-F*16,P+F*19},White,6);
            Line({P+Side*17-F*6,P+F*4,P-Side*17-F*6},White,5);
            Line({P+Side*7-F*16,P-F*13,P-Side*7-F*16},White,4);
            return Z;
        }
        Pins.Reset(); Anchors.Reset(); Labels.Reset();
        const double K=FMath::Clamp(Size.Y/720.,.8,2.4);
        HitRadius=K*26.;
        const double Spread=1.-FMath::SmoothStep(1.,11.,Zoom);
        const auto Typeface=FYFStyle::Font(FMath::RoundToInt(9.*K),true);
        auto Measure=FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
        for (const auto& S:Sites)
        {
            const V A=Project(S.Location);
            const V P=A+S.LabelOffset*K*Spread;
            Anchors.Add(A); Pins.Add(P-V(0,22*K));
            if((A-P).Size()>2.)
            {
                Line({A,P},FYFStyle::WithAlpha(White,.56f),1.2*K);
                Disc(A,3.3*K,Lime);
            }
        }
        ++Z;
        for(int I=0;I<Pins.Num();++I)
        {
            const auto& S=Sites[I];
            const bool Chosen=Target==S.Key;
            const bool Home=C.GI->bClubSelected?C.GI->HomeVenue==S.Key:
                YFVenues::Locked(FCString::Atoi(*W.PickerClubId))==S.Key;
            const auto Ink=Chosen || Hover==I?Lime:Home?FYFStyle::Gold():FLinearColor(.46f,.92f,1.f);
            const V BasePoint=Pins[I]+V(0,22*K);
            const double R=K*(Chosen?1.28:Hover==I?1.15:1.);
            const double Phase=FMath::Frac(Now*.70+.13*I);
            const double Blink=.5+.5*FMath::Cos(2.*PI*Phase);
            const V O=BasePoint-V(0,(30.+Blink*3.)*R);
            // A hollow teardrop, a luminous centre and two fading silhouettes.
            auto Outline=[&](V CentrePoint,double Radius,FLinearColor Color,double Weight)
            {
                TArray<V> Points;
                for(int J=0;J<=42;++J)
                {
                    const double A=PI*(.833333+1.333333*J/42.);
                    Points.Add(CentrePoint+V(FMath::Cos(A),FMath::Sin(A))*Radius);
                }
                Points.Add(CentrePoint+V(0,1.92*Radius));
                Points.Add(Points[0]+V(.001,0));
                Line(MoveTemp(Points),Color,Weight);
            };
            auto Oval=[&](double ScaleBy,double Opacity)
            {
                TArray<V> Arc;
                for(int J=0;J<=46;++J)
                {
                    const double A=PI*(-.32+1.64*J/46.);
                    Arc.Add(BasePoint+V(18*FMath::Cos(A),5*FMath::Sin(A))*R*ScaleBy);
                }
                Line(MoveTemp(Arc),FYFStyle::WithAlpha(Ink,Opacity),2.2*R);
            };
            Oval(1.+1.2*Phase,.65*(1.-Phase));
            Oval(1.,.96);
            for (double Delay:{0.,.5})
            {
                const double T=FMath::Frac(Phase+Delay);
                Outline(O-V(0,19*T*R),R*(13.5+6*T),FYFStyle::WithAlpha(Ink,.31*(1.-T)),2.*R);
            }
            ++Z;
            Disc(O,13.5*R,FYFStyle::WithAlpha(Navy,.86));
            Outline(O,13.5*R,Navy,5.8*R);
            ++Z;
            Outline(O,13.5*R,FYFStyle::WithAlpha(Ink,.72+.28*Blink),3.1*R);
            Disc(O,(3.8+1.3*Blink)*R,Ink);
            ++Z;
            const FString Caption=S.City;
            const V TextSize(Measure->Measure(Caption,Typeface));
            const V BoxSize=TextSize+V(16,6)*K;
            const V L=BasePoint+V(-BoxSize.X*.5,10*R);
            Labels.Add(FBox2D(L,L+BoxSize));
            FSlateDrawElement::MakeText(Out,Z++,At(L+V(9,4)*K,TextSize),Caption,
                Typeface,ESlateDrawEffect::None,Navy);
            FSlateDrawElement::MakeText(Out,Z,At(L+V(8,3)*K,TextSize),Caption,
                Typeface,ESlateDrawEffect::None,Chosen || Hover==I?Lime:White);
        }
        return Z;
    }
private:
    FYFViewCtx C;
    const FSlateBrush *Land=nullptr,*Europe=nullptr,*Brazil=nullptr;
    int Hover=INDEX_NONE;
    bool Small=false,Flight=false;
    V Start,Last;
    int Pressed=INDEX_NONE;
    bool Dragging=false;
    mutable double HitRadius=0;
    mutable TArray<V> Pins,Anchors;
    mutable TArray<FBox2D> Labels;
};
}

void YFOpenWorld(const FYFViewCtx& C)
{
    C.State->WorldOpen=true;
    C.State->MapCentre=C.State->MapFrom=FVector2D::ZeroVector;
    C.State->MapZoom=C.State->MapFromZoom=1.;
    C.State->ZoomStarted=0;
    C.State->WorldFocus.Reset();
    C.State->ConfirmPass=false;
    C.GI->ExchangeNotice.Reset();
    if (!C.State->bShowClubPickerModal) C.GI->FlushCareer();
    C.Refresh();
}
TSharedRef<SWidget> YFGlobe(const FYFViewCtx& C)
{
    return SNew(YFWorldMap::SChart).Context(C).Globe(true);
}

TSharedRef<SWidget> YFWorld(const FYFViewCtx& C)
{
    using namespace YFWorldMap;
    const auto Lime=FYFStyle::Lime(),White=FLinearColor::White,Light=FYFStyle::Lavender();
    const bool Picker=C.State->bShowClubPickerModal;
    const FString Id=C.State->WorldFocus;
    const auto Lock=YFVenues::Locked(FCString::Atoi(*C.State->PickerClubId));
    const auto Map=SNew(SChart).Context(C);
    auto Icon=[](const TCHAR* Glyph,const TCHAR* Hint,TFunction<void()> Press)
    {
        return SNew(SButton).ButtonStyle(FCoreStyle::Get(),"NoBorder")
            .ContentPadding(FMargin(12,4)).ToolTipText(FText::FromString(Hint))
            .OnClicked_Lambda([Press]{Press();return FReply::Handled();})
            [SNew(STextBlock).Font(FYFStyle::Font(25,true)).ColorAndOpacity(FLinearColor::White)
                .Text(FText::FromString(Glyph))];
    };
    auto MapLayer=SNew(SOverlay)
        +SOverlay::Slot()[Map]
        +SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(26)
        [YFGlobe(C)]
        +SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(24)
        [SNew(SHorizontalBox)
            +SHorizontalBox::Slot().AutoWidth()[Icon(TEXT("−"),TEXT("缩小"),[Map]{Map->Magnify(1./1.5);})]
            +SHorizontalBox::Slot().AutoWidth()[Icon(TEXT("+"),TEXT("放大"),[Map]{Map->Magnify(1.5);})]
            +SHorizontalBox::Slot().AutoWidth()[Icon(TEXT("↺"),TEXT("世界全图"),[C]{Focus(C,TEXT(""));})]];
    auto Exit=Icon(TEXT("×"),Picker?TEXT("返回选队"):TEXT("返回主页"),[C]{
        C.State->WorldOpen=false;
        C.Refresh();
    });
    Exit->SetEnabled(!C.GI->bIsSyncing);
    if (Id.IsEmpty())
    {
        MapLayer->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(24)[Exit];
        return MapLayer;
    }
    auto Side=SNew(SVerticalBox);
    auto Add=[Side](TSharedRef<SWidget> Item,float Gap=6)
    {
        Side->AddSlot().AutoHeight().Padding(0,Gap,0,0)[Item];
    };
    {
        const auto& Info=Get(Id);
        const auto& Ground=YFVenues::Get(Id);
        auto Hosts=SNew(SHorizontalBox);
        Hosts->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,18,0)
            [SNew(STextBlock).Text(FText::FromString(TEXT("锁定俱乐部"))).AutoWrapText(false)
                .Font(FYFStyle::Font(13)).ColorAndOpacity(Light)];
        if (Ground.Hosts.IsEmpty())
            Hosts->AddSlot().AutoWidth().VAlign(VAlign_Center)[Label(TEXT("无"),14,White,true)];
        for(int Host:Ground.Hosts)
        {
            auto* Club=C.GI->AllClubsV2.FindByPredicate([Host](const auto& Row){return FCString::Atoi(*Row.TeamId)==Host;});
            const auto* Crest=Club?C.GetCrestBrush(Club->UECrest):nullptr;
            if (Crest)
                Hosts->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,8,0)
                    [SNew(SBox).WidthOverride(34).HeightOverride(34)
                        [SNew(SScaleBox).Stretch(EStretch::ScaleToFit)[SNew(SImage).Image(Crest)]]];
            Hosts->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,16,0)
                [SNew(STextBlock).Text(FText::FromString(Club?Club->NameCN:FString::FromInt(Host)))
                    .Font(FYFStyle::Font(14,true)).ColorAndOpacity(White)];
        }
        const int Number=&Info-Sites+1;
        auto Adjacent=[C,Number](int Delta)
        {
            constexpr int Count=UE_ARRAY_COUNT(Sites);
            Focus(C,Sites[(Number-1+Delta+Count)%Count].Key);
        };
        Add(SNew(SHorizontalBox)
            +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
            [Label(FString::Printf(TEXT("球场   %02d   /   %02d"),Number,int(UE_ARRAY_COUNT(Sites))),14,Lime,true)]
            +SHorizontalBox::Slot().AutoWidth()[Exit],0);
        Add(Label(Ground.Label,31,White,true),23);
        const V P=Info.Location;
        Add(Label(FString::Printf(TEXT("%s      %.2f°%s   %.2f°%s"),Info.City,FMath::Abs(P.Y),P.Y<0?TEXT("S"):TEXT("N"),
            FMath::Abs(P.X),P.X<0?TEXT("W"):TEXT("E")),14,Lime,true),5);
        Add(Label(Info.Description,15,Light),18);
        Add(Hosts,24);
        Add(Label(FString(TEXT("球队精神         "))+(*Info.Spirit?Info.Spirit:TEXT("")),13,Light),12);
        Add(Action(TEXT("查看"),[C,Id]{Focus(C,Id);},true),24);
        if(Picker)
        {
            const bool Allowed=Lock.IsEmpty() || Lock==Id;
            Add(Action(Allowed?FString(TEXT("选为主场")):TEXT("已绑定 ")+YFVenues::Get(Lock).Label,[C,Id]{
                C.State->RegisterVenue=Id;
                C.State->WorldOpen=false;
                C.Refresh();
            },false,Allowed));
        }
        else
        {
            Add(Action(TEXT("前往交流"),[C,Id]{RequestVisit(C,Id);},
                false,!C.GI->bIsSyncing,!C.GI->CanVisit(Id)),10);
        }
        if (!C.GI->ExchangeNotice.IsEmpty()) Add(Label(C.GI->ExchangeNotice,11,Lime));
        Side->AddSlot().FillHeight(1)[SNullWidget::NullWidget];
        Add(SNew(SHorizontalBox)
            +SHorizontalBox::Slot().FillWidth(1).Padding(0,0,6,0)[Action(TEXT("上一座球场"),[Adjacent]{Adjacent(-1);})]
            +SHorizontalBox::Slot().FillWidth(1).Padding(6,0,0,0)[Action(TEXT("下一座球场"),[Adjacent]{Adjacent(1);})],12);
    }
    auto Details=SNew(SHorizontalBox)
        +SHorizontalBox::Slot().FillWidth(1)[MapLayer]
        +SHorizontalBox::Slot().FillWidth(1)
        [SNew(SBorder).BorderImage(FYFStyle::WhiteBrush()).BorderBackgroundColor(FYFStyle::NavyDeep()).Padding(20)
            [SNew(SScaleBox).Stretch(EStretch::ScaleToFit).HAlign(HAlign_Center).VAlign(VAlign_Center)
                [SNew(SBox).WidthOverride(530).HeightOverride(640)[Side]]]];
    if (Picker || !C.State->ConfirmPass || C.GI->CanVisit(Id)) return Details;
    Details->SetVisibility(EVisibility::HitTestInvisible);
    return SNew(SOverlay)
        +SOverlay::Slot()[Details]
        +SOverlay::Slot()[PurchaseDialog(C,Id)];
}

TSharedRef<SWidget> YFFlight(const FYFViewCtx& C)
{
    using namespace YFWorldMap;
    auto* M=C.MatchMgr;
    const FString Id=M->FlightTo;
    return SNew(SOverlay)
        +SOverlay::Slot()[SNew(SChart).Context(C).Flying(true)]
        +SOverlay::Slot().VAlign(VAlign_Top).HAlign(HAlign_Center).Padding(30)
        [SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%s    →    %s"),Get(M->FlightFrom).City,Get(Id).City)))
            .Font(FYFStyle::Font(21,true)).ColorAndOpacity(FLinearColor::White)];
}

TSharedRef<SWidget> YFFilm(const FYFViewCtx& C)
{
    using namespace YFWorldMap;
    auto T=C.MatchMgr->GetTour();
    auto Switch=[T](int Delta){T->SelectFilm(T->FilmVenue,(T->FilmShot+6+Delta)%6);};
    return SNew(SOverlay)
        +SOverlay::Slot()
        [SNew(SBorder).BorderImage(FYFStyle::WhiteBrush()).BorderBackgroundColor(FYFStyle::NavyDeep())
            .Visibility_Lambda([T]{return T->Ready?EVisibility::Collapsed:EVisibility::Visible;})
            .HAlign(HAlign_Center).VAlign(VAlign_Center)[Label(TEXT("加载中…"),18,FLinearColor::White)]]
        +SOverlay::Slot().VAlign(VAlign_Top).HAlign(HAlign_Right).Padding(22)
        [SNew(SHorizontalBox)
            +SHorizontalBox::Slot().AutoWidth().Padding(4,0)[Action(TEXT("上一镜"),[Switch]{Switch(-1);})]
            +SHorizontalBox::Slot().AutoWidth().Padding(4,0)[Action(TEXT("下一镜"),[Switch]{Switch(1);})]
            +SHorizontalBox::Slot().AutoWidth().Padding(4,0)[Action(TEXT("返回地图   Esc"),[C]{C.MatchMgr->ExitTour();C.Refresh();},true)]];
}
