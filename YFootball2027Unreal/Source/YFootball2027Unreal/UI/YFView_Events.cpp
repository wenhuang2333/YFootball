#include "UI/YFViews.h"
#include "UI/FYFStyle.h"
#include "Data/YFootballGameInstance.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SButton.h"
#include "Styling/CoreStyle.h"

static TSharedRef<SWidget> MakeBracketMatch(const FString& Home, const FString& Away, const FString& Score, bool bHighlight)
{
	return SNew(SYFNeoBox)
		.FillColor(bHighlight ? FYFStyle::VioletSoft() : FYFStyle::BgCream())
		.FillAlpha(0.86f)
		.BorderColor(bHighlight ? FYFStyle::Violet() : FYFStyle::Ink())
		.ShadowColor(bHighlight ? FYFStyle::Navy() : FYFStyle::Ink())
		.ShadowOffset(FVector2D(3.f, 3.f))
		.ContentPadding(FMargin(10.f, 7.f))
		.UseBlur(false)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f) [ SNew(STextBlock).Text(FText::FromString(Home)).Font(FYFStyle::Font(11, bHighlight)).ColorAndOpacity(FYFStyle::Ink()) ]
				+ SHorizontalBox::Slot().AutoWidth() [ SNew(STextBlock).Text(FText::FromString(Score)).Font(FYFStyle::NumFont(10, true)).ColorAndOpacity(FYFStyle::Violet()) ]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)
			[
				SNew(STextBlock).Text(FText::FromString(Away)).Font(FYFStyle::Font(11)).ColorAndOpacity(FYFStyle::Muted())
			]
		];
}

TSharedRef<SWidget> YFBuildEventsView(const FYFViewCtx& Ctx)
{
	UYFootballGameInstance* GI = Ctx.GI;
	FYFUIState* St = Ctx.State;
	if (!GI || !St) return SNullWidget::NullWidget;

	if (GI->IsLocalCareer()) St->EventsTab=1;
    TSharedRef<SHorizontalBox> TabRow = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)
		[
			SNew(SYFNeoButton).Visibility(GI->IsOnline()?EVisibility::Visible:EVisibility::Collapsed).Label(FString::Printf(TEXT("限时活动 %d"), GI->ServerEvents.Num())).Active(St->EventsTab == 0).MinHeight(32.f)
			.OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->EventsTab = 0; Ctx.GI->RefreshServerEvents(); Ctx.Refresh(); return FReply::Handled(); }))
		]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SYFNeoButton).Label(TEXT("赛季杯赛签表")).Active(St->EventsTab == 1).MinHeight(32.f)
			.OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->EventsTab = 1; Ctx.Refresh(); return FReply::Handled(); }))
		]
		+ SHorizontalBox::Slot().FillWidth(1.f) [ SNew(STextBlock).Text(FText::FromString(GI->EventSyncStatus)).Justification(ETextJustify::Center).Font(FYFStyle::Font(11)).ColorAndOpacity(FYFStyle::Ink()) ]
        + SHorizontalBox::Slot().AutoWidth()
        [
            SNew(SYFNeoButton).Visibility(GI->IsOnline()?EVisibility::Visible:EVisibility::Collapsed).HasIcon(true).Icon(EYFIcon::Refresh).Label(TEXT("刷新活动")).Variant(EYFButtonVariant::Navy).MinHeight(32.f)
			.OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.GI->RetryEventResults(); Ctx.GI->RefreshServerEvents(); Ctx.Refresh(); return FReply::Handled(); }))
		];

	TSharedRef<SWidget> Body = SNullWidget::NullWidget;
	if (St->EventsTab == 1)
	{
		// Clean 3-round knockout bracket preview
		const FString U = GI->UserClubNameCN;
		const FString C1 = GI->LeagueClubs.IsValidIndex(1) ? GI->LeagueClubs[1].NameCN : TEXT("皇家马德里");
		const FString C2 = GI->LeagueClubs.IsValidIndex(2) ? GI->LeagueClubs[2].NameCN : TEXT("曼城");
		const FString C3 = GI->LeagueClubs.IsValidIndex(3) ? GI->LeagueClubs[3].NameCN : TEXT("巴塞罗那");
		const FString C4 = GI->LeagueClubs.IsValidIndex(4) ? GI->LeagueClubs[4].NameCN : TEXT("利物浦");
		const FString C5 = GI->LeagueClubs.IsValidIndex(5) ? GI->LeagueClubs[5].NameCN : TEXT("阿森纳");
		const FString C6 = GI->LeagueClubs.IsValidIndex(6) ? GI->LeagueClubs[6].NameCN : TEXT("拜仁慕尼黑");
		const FString C7 = GI->LeagueClubs.IsValidIndex(7) ? GI->LeagueClubs[7].NameCN : TEXT("国际米兰");

		// Real cup/competition logo strip (user active cups, fallback to all continental cups)
		TArray<FCupV2Info> ShowCups = GI->ActiveUserCups;
		if (ShowCups.Num() == 0)
		{
			for (const auto& CP : GI->AllCupsV2)
			{
				if (CP.Type.Contains(TEXT("洲际")) || CP.CompId == TEXT("904"))
				{
					ShowCups.Add(CP);
				}
			}
		}
		TSharedRef<SHorizontalBox> CupLogoBar = SNew(SHorizontalBox);
		for (int32 ci = 0; ci < ShowCups.Num(); ++ci)
		{
			const auto& CP = ShowCups[ci];
			CupLogoBar->AddSlot().FillWidth(1.f).Padding(ci > 0 ? 6.f : 0.f, 0.f, 0.f, 0.f)
			[
				SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(8.f))
				.BorderBackgroundColor(FYFStyle::WithAlpha(FYFStyle::SurfaceWhite(), 0.94f))
				.Padding(FMargin(10.f, 8.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
					[
						YFMakeCompLogoBadge(Ctx, CP.UECrest, 36.f, CP.NameCN)
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock).Text(FText::FromString(CP.NameCN))
							.Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Navy())
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)
						[
							SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%s · %d队 · %d轮"), *CP.Type, CP.TeamCount, CP.RoundsCount)))
							.Font(FYFStyle::Font(9, false)).ColorAndOpacity(FYFStyle::Muted())
						]
					]
				]
			];
		}

		Body = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
			[
				SNew(SYFNeoBox).FillColor(FYFStyle::BgCream()).FillAlpha(FYFStyle::AlphaMid).ContentPadding(FMargin(14.f, 10.f))
				[
					CupLogoBar
				]
			]
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				SNew(SYFNeoBox).FillColor(FYFStyle::BgCream()).FillAlpha(FYFStyle::AlphaMid).ContentPadding(FMargin(20.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 16.f, 0.f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f) [ YFMakePill(TEXT("八强战"), FYFStyle::Navy(), FYFStyle::Lime(), 10, FYFStyle::Navy()) ]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f) [ MakeBracketMatch(U, C4, TEXT("待战"), true) ]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f) [ MakeBracketMatch(C1, C5, TEXT("2:1"), false) ]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 14.f, 0.f, 6.f) [ MakeBracketMatch(C2, C6, TEXT("1:0"), false) ]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f) [ MakeBracketMatch(C3, C7, TEXT("3:2"), false) ]
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 16.f, 0.f).VAlign(VAlign_Center)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f) [ YFMakePill(TEXT("半决赛"), FYFStyle::Violet(), FLinearColor::White, 10, FYFStyle::Navy()) ]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 22.f) [ MakeBracketMatch(TEXT("待定胜者"), C1, TEXT("—"), false) ]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 34.f) [ MakeBracketMatch(C2, C3, TEXT("—"), false) ]
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f) [ YFMakePill(TEXT("决赛 · € 120,000"), FYFStyle::Gold(), FYFStyle::Ink(), 10, FYFStyle::Navy()) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeBracketMatch(TEXT("半决赛胜者 A"), TEXT("半决赛胜者 B"), TEXT("FINAL"), true) ]
					]
				]
			];
	}
	else if (!GI->IsOnline() && GI->ServerEvents.Num() == 0)
	{
		const FString ErrTitle = GI->LastEventError.bHasError ? GI->LastEventError.Title : TEXT("离线");
		const FString ErrMsg = GI->LastEventError.bHasError ? GI->LastEventError.Message : TEXT("无法连接服务器");
		const FString ErrHint = GI->LastEventError.bHasError ? GI->LastEventError.ActionHint : TEXT("");
		Body = YFMakeErrorCard(ErrTitle, ErrMsg, ErrHint,
			FOnClicked::CreateLambda([Ctx]() { Ctx.GI->ProbeServerAndRestoreSession(); Ctx.GI->RefreshServerEvents(); Ctx.Refresh(); return FReply::Handled(); }),
			FOnClicked::CreateLambda([Ctx]() { Ctx.State->EventsTab = 1; Ctx.Refresh(); return FReply::Handled(); }),
			TEXT("查看杯赛签表"));
	}
	else if (GI->ServerEvents.Num() == 0)
	{
		Body = SNew(SYFNeoBox).FillColor(FYFStyle::BgCream()).FillAlpha(FYFStyle::AlphaMid).ContentPadding(FMargin(28.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center) [ SNew(SYFVectorIcon).Icon(EYFIcon::Trophy).Color(FYFStyle::Violet()).Size(36.f) ]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 10.f, 0.f, 0.f) [ SNew(STextBlock).Text(FText::FromString(TEXT("暂无限时活动"))).Font(FYFStyle::Font(15, true)).ColorAndOpacity(FYFStyle::Navy()) ]
			];
	}
	else
	{
		St->SelectedEventIdx = FMath::Clamp(St->SelectedEventIdx, 0, GI->ServerEvents.Num() - 1);
		TSharedRef<SVerticalBox> EvList = SNew(SVerticalBox);
		for (int32 i = 0; i < GI->ServerEvents.Num(); ++i)
		{
			const auto& Ev = GI->ServerEvents[i];
			const bool bSel = (St->SelectedEventIdx == i);
			EvList->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
			[
				SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f)
				.OnClicked(FOnClicked::CreateLambda([Ctx, i]() { Ctx.State->SelectedEventIdx = i; Ctx.Refresh(); return FReply::Handled(); }))
				[
					SNew(SYFNeoBox).FillColor(bSel ? FYFStyle::VioletSoft() : FYFStyle::BgCream()).FillAlpha(0.86f)
					.BorderColor(bSel ? FYFStyle::Violet() : FYFStyle::Ink()).ContentPadding(FMargin(12.f)).UseBlur(false)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().FillWidth(1.f) [ SNew(STextBlock).Text(FText::FromString(Ev.Name)).Font(FYFStyle::Font(13, true)).ColorAndOpacity(FYFStyle::Navy()) ]
							+ SHorizontalBox::Slot().AutoWidth() [ YFMakePill(Ev.State, Ev.State == TEXT("开放中") ? FYFStyle::Lime() : FYFStyle::Lavender(), FYFStyle::Ink(), 9, FYFStyle::Navy()) ]
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
						[ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%d 关 · 全通奖 %s"), Ev.StagesCount, *FYFStyle::FormatEur(Ev.BonusEur)))).Font(FYFStyle::Font(10)).ColorAndOpacity(FYFStyle::Muted()) ]
					]
				]
			];
		}

		const auto& ActiveEv = GI->ServerEvents[St->SelectedEventIdx];
		TSharedRef<SVerticalBox> StageBox = SNew(SVerticalBox);
		for (const auto& Sg : ActiveEv.Stages)
		{
			const FString PKey = ActiveEv.Id + TEXT(":") + Sg.Id;
			const FServerStageProgress* PG = GI->EventStageProgress.Find(PKey);
			const bool bCleared = PG && PG->bCleared;
			StageBox->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
			[
				SNew(SYFNeoBox).FillColor(bCleared ? FYFStyle::OkSoft() : FYFStyle::BgCream()).FillAlpha(0.88f)
				.BorderColor(bCleared ? FYFStyle::Ok() : FYFStyle::Navy()).ShadowColor(FYFStyle::Ink()).ContentPadding(FMargin(12.f)).UseBlur(false)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f) [ SNew(STextBlock).Text(FText::FromString(Sg.Name)).Font(FYFStyle::Font(13, true)).ColorAndOpacity(FYFStyle::Navy()) ]
							+ SHorizontalBox::Slot().AutoWidth() [ YFMakePill(bCleared ? TEXT("已首通") : Sg.Condition, bCleared ? FYFStyle::Lime() : FYFStyle::Lavender(), FYFStyle::Ink(), 9, FYFStyle::Navy()) ]
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f, 0.f, 0.f)
						[
							SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("对手 %s · %s · 战力 %d · %d 分钟  |  首通 %s · 重复 %s"),
								*Sg.Team, *Sg.Formation, Sg.Power, Sg.Minutes, *FYFStyle::FormatEur(Sg.FirstRewardEur), *FYFStyle::FormatEur(Sg.RepeatRewardEur)))).Font(FYFStyle::Font(10)).ColorAndOpacity(FYFStyle::Muted())
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SYFNeoButton).Label(TEXT("挑战")).HasIcon(true).Icon(EYFIcon::Play).Variant(EYFButtonVariant::Lime).MinHeight(32.f).FontSize(11)
						.OnClicked(FOnClicked::CreateLambda([Ctx, EvId = ActiveEv.Id, StId = Sg.Id]()
						{
							Ctx.GI->PendingEventId = EvId;
							Ctx.GI->PendingStageId = StId;
							Ctx.StartMatch(true);
							return FReply::Handled();
						}))
					]
				]
			];
		}

		Body = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.35f).Padding(0.f, 0.f, 12.f, 0.f)
			[
				SNew(SYFNeoBox).FillColor(FYFStyle::BgCream()).FillAlpha(FYFStyle::AlphaOuter).ContentPadding(FMargin(12.f))
				[ SNew(SScrollBox) + SScrollBox::Slot() [ EvList ] ]
			]
			+ SHorizontalBox::Slot().FillWidth(0.65f)
			[
				SNew(SYFNeoBox).FillColor(FYFStyle::BgCream()).FillAlpha(FYFStyle::AlphaMid).ContentPadding(FMargin(14.f))
				[ SNew(SScrollBox) + SScrollBox::Slot() [ StageBox ] ]
			];
	}

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
		[
			YFMakeBannerStrip(Ctx.GetBannerBrush(TEXT("banner_events.jpg")), TEXT("EVENTS & CUP TOURNAMENTS"), TEXT("赛事与限时活动"),
				GI->IsOnline() ? TEXT("在线") : TEXT("离线"), 82.f)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
		[
			SNew(SYFNeoBox).FillColor(FYFStyle::BgCream()).FillAlpha(FYFStyle::AlphaOuter).ContentPadding(FMargin(12.f, 7.f)) [ TabRow ]
		]
		+ SVerticalBox::Slot().FillHeight(1.f) [ Body ];
}
