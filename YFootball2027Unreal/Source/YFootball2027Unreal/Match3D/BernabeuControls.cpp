#include "Match3D/BernabeuClimate.h"
#include "Match3D/BernabeuShow.h"
#include "Match3D/MatchdayAtmosphere.h"
#include "Match3D/FootballMatchManager.h"
#include "Match3D/FootballPlayerController.h"
#include "UI/FYFStyle.h"
#include "Engine/GameViewportClient.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/PlayerController.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/SBoxPanel.h"
#include "Styling/CoreStyle.h"

void ABernabeuClimate::SetLens(FVector Eye,FVector Target,float Fov)
{
    APlayerController* PC=GetWorld()->GetFirstPlayerController();
    if(!PC) return;
    if(!Lens.IsValid())
    {
        FActorSpawnParameters Spawn;
        Spawn.Owner=this;
        Spawn.OverrideLevel=GetLevel();
        Spawn.ObjectFlags|=RF_Transient;
        Lens=GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(),Eye,(Target-Eye).Rotation(),Spawn);
    }
    if(!Lens.IsValid()) return;
    Lens->GetCameraComponent()->bConstrainAspectRatio=false;
    Lens->GetCameraComponent()->SetFieldOfView(Fov);
    Lens->SetActorLocationAndRotation(Eye,(Target-Eye).Rotation());
    if(PC->GetViewTarget()!=Lens.Get())
    {
        FormerView=PC->GetViewTarget();
        PC->SetViewTarget(Lens.Get());
    }
}
void ABernabeuClimate::LeaveLens()
{
    FocusPoint=0;
    if(!Lens.IsValid()) return;
    auto* PC=GetWorld()->GetFirstPlayerController();
    if(PC && PC->GetViewTarget()==Lens.Get() && FormerView.IsValid()) PC->SetViewTarget(FormerView.Get());
    Lens->Destroy();
    Lens.Reset();
    FormerView.Reset();
}
void ABernabeuClimate::LookFrom(int32 Choice)
{
    FocusPoint=Choice;
    if(bCampus)
    {
        switch(Choice)
        {
            case 1: SetLens({3100,125600,490},{0,123100,490},69);break;
            case 2: SetLens({17600,106100,2090},{24100,99600,450},66);break;
            case 3: SetLens({9700,152500,28600},{0,119100,200},86);break;
            case 4: SetLens({1364,124605,164},{540,123640,218},64);break;
            case 5: SetLens({2460,128880,157},{1512,128040,161},61);break;
            case 6: SetLens({3930,124913,159},{3537,124560,66},56);break;
            case 7: SetLens({11393,123126,116},{11211,122521,86},67);break;
            case 8: SetLens({10013,123801,114},{10565,123580,48},62);break;
            case 9: SetLens({13222,123326,124},{13083,123547,57},48);break;
            case 10: SetLens({17349,120586,139},{18106,120000,131},58);break;
            case 11: SetLens({14273,122806,172},{14100,123528,110},72);break;
            case 12: SetLens({14413,118847,542},{12791,115959,203},81);break;
            default: LeaveLens();
        }
    }
    else switch(Choice)
    {
        case 1: SetLens({4700,11640,201},{2100,10860,224},69);break;
        case 2: SetLens({7900,17910,211},{-1500,18430,117},54);break;
        case 3: SetLens({19500,26320,14200},{0,0,8230},64);break;
        case 4: SetLens({0,3010,530},{0,-1930,4170},91);break;
        case 5: SetLens({1100,18400,773},{3560,18991,24},71);break;
        case 6: SetLens({1900,17096,164},{2920,17354,141},56);break;
        case 7: SetLens({0,3110,2500},{0,-3000,3100},84);break;
        case 8: SetLens({-11630,8030,1040},{-16430,3800,1180},62);break;
        case 9: SetLens({-4400,-24700,7530},{0,0,11020},73);break;
        case 10: SetLens({9285,12415,184},{8700,11750,182},66);break;
        case 11: SetLens({5855,6600,7532},{1495,5140,6900},69);break;
        case 12: SetLens({-5700,36100,13400},{253600,12500,14400},29);break;
        case 13: SetLens({410,4030,245},{720,4350,195},48);break;
        case 14: SetLens({1350,980,4010},{0,-4640,5660},53);break;
        case 15: SetLens({7473,17839,124},{6982,17722,91},63);break;
        case 16: SetLens({-2796,12731,6818},{-20159,27316,6760},57);break;
        case 17: SetLens({-22400,32600,21100},{4400,-1200,7000},62);break;
        case 18: SetLens({3850,3300,182},{5500,1750,396},74);break;
        case 19: SetLens({16300,16400,16500},{0,0,5200},57);break;
        case 20: SetLens({-1328,16753,174},{-1963,17080,177},64);break;
        case 21: SetLens({1974,16997,139},{2421,17292,110},61);break;
        case 22: SetLens({-3980,5344,941},{-4083,5899,854},62);break;
        case 23: SetLens({-215,9522,5211},{200,10130,5102},61);break;
        case 24: SetLens({720,5670,5840},{1225,5000,6270},58);break;
        default: LeaveLens();
    }
}

bool ABernabeuClimate::Highlight(int32 Group,int32 Option) const
{
    if(!Settings || !Sky.IsValid()) return false;
    if(Group==0) return Option==int32(Period);
    if(Group==1) return Option==int32(Sky->Weather);
    if(Group==2) return Option==FocusPoint;
    if(Group==3) return Option==3 && !Settings->bEffects;
    if(Group==4 && Option>=2 && Show.IsValid())
    {
        const float Destination=Option==4?.5f:Option==3?1.f:0.f;
        return FMath::IsNearlyEqual(Show->TargetCoverage,Destination);
    }
    return Option==0 && Settings->Period<0 && Settings->Conditions<0;
}
void ABernabeuClimate::SelectControl(int32 Group,int32 Option)
{
    if(!Settings || !bOwner) return;
    switch(Group)
    {
        case 0: SetTimeOfDay(EMadridTime(Option));break;
        case 1: OverrideWeather(Option);break;
        case 2: LookFrom(Option);break;
        case 3:
            if(!Show.IsValid()) return;
            if(Option==3) SetFireworksEnabled(!Settings->bEffects);
            else if(Option==4) Show->StopCelebration();
            else if(Settings->bEffects) Show->PlayCelebration(EMadridCelebration(Option));
            break;
        case 4:
            if(!Option) UseMatchCalendar();
            else if(Option==1) TogglePanel();
            else if(Option==4 && Show.IsValid()) Show->TravelTo(.5f);
            else if(Show.IsValid()) Show->SetRoofClosed(Option==3);
            break;
    }
}
void ABernabeuClimate::TogglePanel()
{
    UGameViewportClient* Viewport=GetWorld()->GetGameViewport();
    if(Controls)
    {
        if(Viewport) Viewport->RemoveViewportWidgetContent(Controls.ToSharedRef());
        Controls.Reset();
        LeaveLens();
        if(auto Wrapper=Hud.Pin())
        {
            Wrapper->SetRenderOpacity(FormerOpacity);
            Wrapper->SetVisibility(bHudWasVisible?EVisibility::Visible:EVisibility::SelfHitTestInvisible);
        }
        Hud.Reset();
        return;
    }
    if(!Viewport || !bOwner) return;
    const TWeakObjectPtr<ABernabeuClimate> Weak(this);
    auto Stack=SNew(SVerticalBox);
    auto Title=[&](FString Text,bool Main=false)
    {
        Stack->AddSlot().AutoHeight().Padding(3,Main?0:9,0,4)
        [SNew(STextBlock).Text(FText::FromString(Text)).Font(FYFStyle::Font(Main?16:11,true))
            .ColorAndOpacity(Main?FYFStyle::Lime():FLinearColor(.628,.747,.989))];
    };
    auto Row=[&](int32 Group,std::initializer_list<const TCHAR*> Options,int32 Start=0)
    {
        auto Buttons=SNew(SHorizontalBox);
        int32 Next=Start;
        for(const TCHAR* Name:Options)
        {
            const int32 I=Next++;
            auto Selected=[Weak,Group,I](){return Weak.IsValid() && Weak->Highlight(Group,I);};
            Buttons->AddSlot().FillWidth(1.f).Padding(2,2)
            [
                SNew(SButton).IsFocusable(false)
                .ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder"))
                .ContentPadding(0).HAlign(HAlign_Fill)
                .IsEnabled_Lambda([Weak,Group,I](){return Weak.IsValid() &&
                    (Group!=3 || I>=3 || (Weak->Settings && Weak->Settings->bEffects));})
                .OnClicked_Lambda([Weak,Group,I]()
                {
                    if(Weak.IsValid()) Weak->SelectControl(Group,I);
                    return FReply::Handled();
                })
                [
                    SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(5.f)).HAlign(HAlign_Center).Padding(FMargin(0,7))
                    .BorderBackgroundColor_Lambda([Selected]()
                    {return FSlateColor(Selected()?FYFStyle::Lime():FLinearColor(.042,.084,.196));})
                    [
                        SNew(STextBlock).Font(FYFStyle::Font(11,true))
                        .ColorAndOpacity_Lambda([Selected](){return FSlateColor(Selected()?FYFStyle::Navy():FLinearColor::White);})
                        .Text_Lambda([Weak,Group,I,Text=FText::FromString(Name)]()
                        {
                            if(Group==3 && I==3 && Weak.IsValid() && Weak->Settings)
                                return FText::FromString(Weak->Settings->bEffects?TEXT("禁用"):TEXT("启用"));
                            return Text;
                        })
                    ]
                ]
            ];
        }
        Stack->AddSlot().AutoHeight()[Buttons];
    };
    Title(bCampus?TEXT("巴尔德贝巴斯  /  青训基地"):TEXT("伯纳乌  /  比赛日"),true);
    Title(TEXT("时段    F6"));
    Row(0,{TEXT("早晨"),TEXT("正午"),TEXT("下午"),TEXT("黄昏"),TEXT("夜幕")});
    Title(TEXT("天气    F7"));
    Row(1,{TEXT("晴天"),TEXT("大风"),TEXT("下雨"),TEXT("降雪"),TEXT("阴天")});
    Title(TEXT("观景机位"));
    if(bCampus)
    {
        Row(2,{TEXT("默认"),TEXT("入口"),TEXT("校舍"),TEXT("全景")});
        Row(2,{TEXT("门牌"),TEXT("车棚"),TEXT("单车"),TEXT("传接球"),TEXT("器材")},4);
        Row(2,{TEXT("球车"),TEXT("球网"),TEXT("替补席"),TEXT("小看台")},9);
    }
    else
    {
        Row(2,{TEXT("默认"),TEXT("广场"),TEXT("大道"),TEXT("全景"),TEXT("场内")});
        Row(2,{TEXT("路口"),TEXT("站台"),TEXT("看台"),TEXT("住宅"),TEXT("天际线")},5);
        Row(2,{TEXT("商铺"),TEXT("检修道"),TEXT("北城"),TEXT("观众"),TEXT("环屏")},10);
        Row(2,{TEXT("树池"),TEXT("双塔"),TEXT("远景"),TEXT("场边"),TEXT("屋面")},15);
        Row(2,{TEXT("地铁口"),TEXT("下客"),TEXT("通道"),TEXT("包厢"),TEXT("吊架")},20);
        Title(TEXT("烟花    选择全景可看完整焰火"));
        Row(3,{TEXT("开场"),TEXT("进球"),TEXT("捧杯"),TEXT("禁用"),TEXT("停止")});
        Title(TEXT("屋顶    F8"));
        Row(4,{TEXT("开启屋顶"),TEXT("合上屋顶"),TEXT("半开")},2);
    }
    Stack->AddSlot().AutoHeight().Padding(0,10,0,0)[SNew(SBox)];
    Row(4,{TEXT("跟随赛程"),TEXT("退出观景    0")});
    Controls=SNew(SBox).HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(18)
        .Visibility(EVisibility::SelfHitTestInvisible)
        [
            SNew(SBox).WidthOverride(332)
            [
                SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(12.f))
                .BorderBackgroundColor(FLinearColor(.004,.011,.045,.967)).Padding(15)
                [
                    SNew(SBox).MaxDesiredHeight(610.f)
                    [
                        SNew(SScrollBox)
                        +SScrollBox::Slot()[Stack]
                    ]
                ]
            ]
        ];
    Viewport->AddViewportWidgetContent(Controls.ToSharedRef(),244);
    if(!bLive)
    {
        if(auto* Local=Cast<AFootballPlayerController>(GetWorld()->GetFirstPlayerController()))
        {
            auto Wrapper=Local->MainHudLayer().Pin();
            if(Wrapper && (Wrapper->GetVisibility()==EVisibility::Visible ||
                           Wrapper->GetVisibility()==EVisibility::SelfHitTestInvisible))
            {
                Hud=Wrapper;
                bHudWasVisible=Wrapper->GetVisibility()==EVisibility::Visible;
                FormerOpacity=Wrapper->GetRenderOpacity();
                Wrapper->SetRenderOpacity(0.f);
                Wrapper->SetVisibility(EVisibility::Collapsed);
            }
        }
    }
}
void ABernabeuClimate::UpdateControls()
{
    const auto* PC=GetWorld()->GetFirstPlayerController();
    if(!PC || !Match.IsValid()) return;
    const auto State=Match->GetViewMode();
    const bool Supported=State==EAppViewMode::HubStadiumVista || State==EAppViewMode::Live3DMatch ||
                         State==EAppViewMode::YouthAcademy3D
#if __has_include("Match3D/VenueTour.h")
                         || State==EAppViewMode::VenueTour
#endif
                         ;
    if(!Supported)
    {
        if(Controls) TogglePanel();
        return;
    }
    if(PC->WasInputKeyJustPressed(EKeys::Zero)) TogglePanel();
    if(PC->WasInputKeyJustPressed(EKeys::F6)) SetTimeOfDay(EMadridTime((int(Period)+1)%5));
    if(PC->WasInputKeyJustPressed(EKeys::F7)) OverrideWeather((int(Sky->Weather)+1)%5);
    if(Controls && Lens.IsValid() && PC->GetViewTarget()!=Lens.Get()) LeaveLens();
}
