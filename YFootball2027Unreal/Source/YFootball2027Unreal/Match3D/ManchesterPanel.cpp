#include "ManchesterLife.h"
#include "Match3D/FootballMatchManager.h"
#include "UI/FYFStyle.h"
#include "Engine/World.h"
#include "Engine/GameViewportClient.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"

// Scoped to the local viewport. The management UI never owns this widget.
void AManchesterLife::SetPanel(bool bVisible)
{
    UGameViewportClient* Viewport=GetWorld()?GetWorld()->GetGameViewport():nullptr;
    if(Panel.IsValid())
    {
        if(Viewport) Viewport->RemoveViewportWidgetContent(Panel.ToSharedRef());
        Panel.Reset();
    }
    if(!bVisible || !Viewport || !IsLocalView()) return;

    const bool Academy=CampusView();
    const bool Playing=Manager && Manager->GetViewMode()==EAppViewMode::Live3DMatch;
    const TWeakObjectPtr<AManchesterLife> Weak(this);
    const auto White=FLinearColor(.94f,.952f,.967f);
    const auto Sand=FLinearColor(.754f,.797f,.886f);
    auto List=SNew(SVerticalBox);
    auto Header=[&](const TCHAR* Label)
    {
        List->AddSlot().AutoHeight().Padding(2,10,0,5)
        [
            SNew(STextBlock).Text(FText::FromString(Label)).ColorAndOpacity(Sand).Font(FYFStyle::Font(10,true))
        ];
    };
    auto Row=[&]()
    {
        auto Line=SNew(SHorizontalBox);
        List->AddSlot().AutoHeight()[Line];
        return Line;
    };
    auto Item=[&](TSharedRef<SHorizontalBox> Line, const TCHAR* Title,
                  TFunction<bool(const AManchesterLife&)> Selected, TFunction<void(AManchesterLife&)> Run)
    {
        Line->AddSlot().FillWidth(1.f).Padding(2)
        [
            SNew(SButton).HAlign(HAlign_Center).VAlign(VAlign_Center)
            .IsFocusable(false).ContentPadding(FMargin(2,6))
            .ButtonColorAndOpacity_Lambda([Weak,Selected]()
            {
                return FSlateColor(Weak.IsValid() && Selected(*Weak.Get())
                    ? FLinearColor(.74f,.043f,.046f) : FLinearColor(.095f,.117f,.167f));
            })
            .OnClicked_Lambda([Weak,Run]()
            {
                if(Weak.IsValid() && Weak->IsLocalView()) Run(*Weak.Get());
                return FReply::Handled();
            })
            [
                SNew(STextBlock).Font(FYFStyle::Font(10,true))
                .Text(FText::FromString(Title)).ColorAndOpacity(White)
            ]
        ];
    };
    const auto Off=[](const AManchesterLife&){return false;};
    auto Top=Row();
    Top->AddSlot().FillWidth(3).VAlign(VAlign_Center).Padding(2,0)
    [
        SNew(STextBlock).Font(FYFStyle::Font(15,true)).ColorAndOpacity(White)
        .Text(FText::FromString(Academy?TEXT("卡灵顿青训基地"):TEXT("老特拉福特")))
    ];
    Item(Top,TEXT("收起  M"),Off,[](AManchesterLife& A){A.SetPanel(false);});
    Header(TEXT("时段    F6"));
    auto PeriodRow=Row();
    const TCHAR* Times[]={TEXT("早晨"),TEXT("正午"),TEXT("下午"),TEXT("黄昏"),TEXT("夜幕")};
    for(int32 I=0;I<5;++I)
        Item(PeriodRow,Times[I],[I](const AManchesterLife& A){return int(A.Period)==I;},
             [I](AManchesterLife& A){A.FadePeriod(EManchesterTime(I));});
    Header(TEXT("天气    Shift + F6"));
    auto SkyRow=Row();
    const TCHAR* WeatherNames[]={TEXT("晴天"),TEXT("大风"),TEXT("雨天"),TEXT("雪天"),TEXT("阴天")};
    for(int32 I=0;I<5;++I)
        Item(SkyRow,WeatherNames[I],[I](const AManchesterLife& A){return !A.bClearing && A.Climate && int(A.Climate->Weather)==I;},
             [I](AManchesterLife& A){A.SetConditions(EGroundWeather(I));});
    Item(SkyRow,TEXT("雨后"),[](const AManchesterLife& A){return A.bClearing;},
         [](AManchesterLife& A){A.AfterRain();});
    if(!Playing)
    {
        Header(TEXT("参观镜头    F10"));
        auto Cameras=Row();
        const TCHAR* Views[]={Academy?TEXT("入口"):TEXT("广场"),TEXT("车道"),TEXT("全景"),TEXT("场内"),
            Academy?TEXT("训练区"):TEXT("围巾摊"),TEXT("单车区"),Academy?TEXT("候场棚"):TEXT("咖啡亭"),TEXT("返回")};
        auto CloseViews=Row();
        for(int32 I=0;I<8;++I)
            Item(I<4?Cameras:CloseViews,Views[I],[I](const AManchesterLife& A){return A.TourIndex==(I+1)%8;},
                 [I](AManchesterLife& A){A.bPreviewCamera=false;A.Tour((I+1)%8);});
    }
    if(!Academy)
    {
        Header(TEXT("烟花    F7      含闪光"));
        auto Shows=Row();
        const TCHAR* Events[]={TEXT("开场"),TEXT("进球"),TEXT("颁奖"),TEXT("停止")};
        for(int32 I=0;I<4;++I)
            Item(Shows,Events[I],[I](const AManchesterLife& A){return I<3 && int(A.Cue)==I+1;},
                 [I](AManchesterLife& A){A.Preview(EManchesterCue((I+1)%4));});
        Header(TEXT("本次游戏自动燃放    红色表示开启"));
        auto Automatic=Row();
        Item(Automatic,TEXT("主场开场"),[](const AManchesterLife& A){return A.bOpeningShow;},
             [](AManchesterLife& A){A.bOpeningShow=!A.bOpeningShow;});
        Item(Automatic,TEXT("主队进球"),[](const AManchesterLife& A){return A.bGoalShow;},
             [](AManchesterLife& A){A.bGoalShow=!A.bGoalShow;});
    }
    Panel=SNew(SOverlay).Visibility(EVisibility::SelfHitTestInvisible)
        +SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(16)
        [
            SNew(SBox).WidthOverride(314)
            [
                SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(12)).Padding(14)
                .BorderBackgroundColor(FLinearColor(.013f,.021f,.038f,.947f))[ List ]
            ]
        ];
    Viewport->AddViewportWidgetContent(Panel.ToSharedRef(),120);
    UE_LOG(LogTemp,Display,TEXT("MCR controls academy=%d live=%d"),Academy,Playing);
}
