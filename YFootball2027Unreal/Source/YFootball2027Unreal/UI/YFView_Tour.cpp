#include "UI/YFViews.h"
#include "Framework/Application/SlateApplication.h"
#include "UI/FYFStyle.h"
#include "Match3D/FootballMatchManager.h"
#include "Match3D/VenueTour.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Text/STextBlock.h"

TSharedRef<SWidget> YFTourButton(const FYFViewCtx& Ctx,bool Campus)
{
    return SNew(SYFNeoButton).Label(TEXT("游览球场")).Variant(EYFButtonVariant::Lime)
        .MinHeight(34.f).FontSize(11).ShadowOffset(2.f).ContentPadding(FMargin(10,4))
        .OnClicked(FOnClicked::CreateLambda([Ctx,Campus]()
        {
            if(!Ctx.MatchMgr || !Ctx.MatchMgr->EnterTour(Campus))
                Ctx.Toast(TEXT("暂时无法进入游览，请稍后重试"),true);
            else Ctx.Refresh();
            FSlateApplication::Get().SetUserFocusToGameViewport(0); return FReply::Handled();
        }));
}

TSharedRef<SWidget> YFBuildTourView(const FYFViewCtx& Ctx)
{
    const auto Tour=Ctx.MatchMgr->GetTour();
    if (Tour->Film) return YFFilm(Ctx);
    auto Action=[](const FString& Text,TFunction<void()> Click,bool Active=false,bool Enabled=true)
    {
        return SNew(SYFNeoButton).Label(Text).Enabled(Enabled).MinHeight(35.f).FontSize(11).ShadowOffset(2.f)
            .ContentPadding(FMargin(12,6)).Variant(Active?EYFButtonVariant::Lime:EYFButtonVariant::Cream)
            .OnClicked(FOnClicked::CreateLambda([Click]()
            {
                Click();
                FSlateApplication::Get().SetUserFocusToGameViewport(0); return FReply::Handled();
            }));
    };
    auto Card=[](TSharedRef<SWidget> Content)
    {
        return SNew(SYFNeoBox).FillColor(FYFStyle::Navy()).FillAlpha(.94f).UseBlur(false)
            .ShadowColor(FYFStyle::Navy()).ShadowOffset(FVector2D(0,0)).ContentPadding(FMargin(16,10))
            [ Content ];
    };
    auto Heading=[](const TCHAR* Text)
    {
        return SNew(STextBlock).Text(FText::FromString(Text)).Font(FYFStyle::Font(13,true))
            .ColorAndOpacity(FYFStyle::Lime());
    };
    auto Stations=SNew(SHorizontalBox);
    for(int K=0;K<FTrainingStations::NumStations;++K)
    {
        const FString Label=FString::Printf(TEXT("%d   %s"),K+1,FTrainingStations::Names()[K]);
        Stations->AddSlot().FillWidth(1.f).Padding(4)[Action(Label,[Tour,K]{Tour->VisitStation(K);})];
    }
    return SNew(SOverlay)
        +SOverlay::Slot()
        [
            SNew(SBorder).BorderImage(FYFStyle::WhiteBrush()).BorderBackgroundColor(FYFStyle::Navy())
            .Visibility_Lambda([Tour]{return Tour->Ready?EVisibility::Collapsed:EVisibility::Visible;})
            .HAlign(HAlign_Center).VAlign(VAlign_Center)
            [
                SNew(STextBlock).Font(FYFStyle::Font(18,true)).ColorAndOpacity(FYFStyle::BgCream())
                .Text_Lambda([Tour]{ return FText::FromString(Tour->Failed?TEXT("场地暂时不可用，请退出游览后重试"):FString(TEXT("正在前往  "))+Tour->Place().Label); })
            ]
        ]
        +SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(22,20)
        [
            Card(SNew(SHorizontalBox)
                +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                [ SNew(STextBlock).Font(FYFStyle::Font(15,true)).ColorAndOpacity(FYFStyle::BgCream())
                    .Text_Lambda([Tour]{return FText::FromString(Tour->Place().Label);}) ]
                +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(18,0,0,0)
                [ SNew(STextBlock).Font(FYFStyle::Font(11,true)).ColorAndOpacity(FYFStyle::Lime())
                    .Text_Lambda([Tour]{return FText::FromString(Tour->Running?TEXT("奔跑"):TEXT("行走"));}) ])
        ]
        +SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(22,20)
        [
            SNew(SHorizontalBox)
            +SHorizontalBox::Slot().AutoWidth().Padding(4,0)
            [SNew(SBox).Visibility_Lambda([Tour]{return Tour->HasCity()?EVisibility::Visible:EVisibility::Collapsed;})
                [Action(TEXT("城市 / 场内  C"),[Tour]{Tour->VisitCity();})]]
            +SHorizontalBox::Slot().AutoWidth().Padding(4,0)[Action(TEXT("训练区  M"),[Tour]{Tour->Menu=!Tour->Menu;},true)]
            +SHorizontalBox::Slot().AutoWidth().Padding(4,0)[Action(TEXT("返回起点  R"),[Tour]{if(Tour->Ready)Tour->Reset();})]
            +SHorizontalBox::Slot().AutoWidth().Padding(4,0)[Action(TEXT("退出游览  退格"),[Ctx]{Ctx.MatchMgr->ExitTour();Ctx.Refresh();})]
        ]
        +SOverlay::Slot().Padding(24,80)
        [
            SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
            .HAlign(HAlign_Center).VAlign(VAlign_Center)
            .Visibility_Lambda([Tour]{return Tour->Menu?EVisibility::SelfHitTestInvisible:EVisibility::Collapsed;})
            [
                SNew(SBox).WidthOverride(940.f)
                [
                    Card(SNew(SVerticalBox)
                        +SVerticalBox::Slot().AutoHeight().Padding(4,7,4,6)
                        [
                            SNew(SHorizontalBox)
                            +SHorizontalBox::Slot().FillWidth(1.f)
                            [SNew(STextBlock).Text(FText::FromString(TEXT("游览球场"))).Font(FYFStyle::Font(19,true)).ColorAndOpacity(FYFStyle::BgCream())]
                            +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                            [SNew(STextBlock).Text(FText::FromString(TEXT("训练日   /   球队经理"))).Font(FYFStyle::Font(12,true)).ColorAndOpacity(FYFStyle::BgCream())]
                        ]
                        +SVerticalBox::Slot().AutoHeight().Padding(4,11,4,4)
                        [
                            SNew(SHorizontalBox)
                            +SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Heading(TEXT("场内训练区"))]
                            +SHorizontalBox::Slot().AutoWidth()
                            [Action(TEXT("场边或园区步道  G"),[Tour]{Tour->VisitWalkway();},true)]
                        ]
                        +SVerticalBox::Slot().AutoHeight().Padding(0,0,0,7)
                        [
                            SNew(SBox).IsEnabled_Lambda([Tour]{return Tour->Ready;})[Stations]
                        ])
                ]
            ]
        ]
        +SOverlay::Slot().VAlign(VAlign_Bottom).HAlign(HAlign_Center).Padding(18,22)
        [
            Card(SNew(STextBlock).Font(FYFStyle::Font(11,true)).ColorAndOpacity(FYFStyle::BgCream())
                .Text_Lambda([Tour]
                {
                    if(Tour->Menu) return FText::FromString(TEXT("选择本场训练区     1–6  直达训练区     M 或 Esc  关闭"));
                    return FText::FromString(Tour->Hint.IsEmpty()?
                        FString(TEXT("WASD  移动    Ctrl  走跑    空格  跳跃    鼠标  环顾    Esc  显示 / 隐藏鼠标    滚轮  缩放    1–6  训练区    E  互动    G  "))+
                        (Tour->Place().Campus()?TEXT("园区步道"):TEXT("场边    V  大门    C  城市")):Tour->Hint);
                }))
        ];
}
