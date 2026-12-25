#include "UI/YFViews.h"
#include "UI/FYFStyle.h"
#include "Data/YFootballGameInstance.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/SOverlay.h"

static TSharedRef<SWidget> MakeStatBar(const FString& Label, int32 Val)
{
	const FLinearColor BarCol = Val >= 85 ? FYFStyle::Lime() : (Val >= 75 ? FYFStyle::Violet() : (Val >= 65 ? FYFStyle::NavySoft() : FYFStyle::Muted()));
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(56.f)
			[
				SNew(STextBlock).Text(FText::FromString(Label)).Font(FYFStyle::Font(10, true)).ColorAndOpacity(FYFStyle::Muted())
			]
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(4.f, 0.f)
		[
			SNew(SYFStatBar).Value(FMath::Clamp(Val / 100.f, 0.f, 1.f)).Height(8.f).FillColor(BarCol)
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(30.f).HAlign(HAlign_Right)
			[
				SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%d"), Val))).Font(FYFStyle::NumFont(11, true)).ColorAndOpacity(FYFStyle::Navy())
			]
		];
}

TSharedRef<SWidget> YFBuildLockerView(const FYFViewCtx& Ctx)
{
	UYFootballGameInstance* GI = Ctx.GI;
	FYFUIState* St = Ctx.State;
	if (!GI || !St) return SNullWidget::NullWidget;

	// Build filtered & sorted indices
	TArray<int32> Filtered;
	const FString Q = St->LockerSearch.TrimStartAndEnd().ToLower();
	for (int32 i = 0; i < GI->OwnedPlayers.Num(); ++i)
	{
		const auto& P = GI->OwnedPlayers[i];
		const bool bStarter = GI->StartingXI.Contains(i);
		if (St->LockerScope == 1 && !bStarter) continue;
		if (St->LockerScope == 2 && bStarter) continue;
		if (St->LockerZoneFilter >= 0 && (int32)P.Zone != St->LockerZoneFilter) continue;
		if (St->LockerStarFilter > 0 && P.Star != St->LockerStarFilter) continue;
		if (St->LockerSeriesFilter != TEXT("全部") && P.Series != St->LockerSeriesFilter) continue;
		if (!Q.IsEmpty() && !P.NameCN.ToLower().Contains(Q) && !P.NameEN.ToLower().Contains(Q) && !P.Pos.ToLower().Contains(Q) && !P.ClubCN.ToLower().Contains(Q))
			continue;
		Filtered.Add(i);
	}
	Filtered.Sort([&](int32 A, int32 B)
	{
		const auto& PA = GI->OwnedPlayers[A];
		const auto& PB = GI->OwnedPlayers[B];
		switch (St->LockerSort)
		{
		case 1: return PA.Star != PB.Star ? PA.Star > PB.Star : PA.OVR > PB.OVR;
		case 2: return PA.Energy > PB.Energy;
		case 3: return PA.MarketValueEur > PB.MarketValueEur;
		default: return PA.OVR != PB.OVR ? PA.OVR > PB.OVR : PA.Star > PB.Star;
		}
	});

	if (Filtered.Num() > 0 && !Filtered.Contains(St->SelectedOwnedIdx))
	{
		St->SelectedOwnedIdx = Filtered[0];
	}

	// Filter Bar
	TSharedRef<SHorizontalBox> FilterRow = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
		[
			SNew(SBox).WidthOverride(186.f)
			[
				SNew(SEditableTextBox)
				.HintText(FText::FromString(TEXT("搜索球员/位置…")))
				.Text(FText::FromString(St->LockerSearch))
				.Font(FYFStyle::Font(11))
				.OnTextCommitted(FOnTextCommitted::CreateLambda([Ctx](const FText& T, ETextCommit::Type)
				{
					Ctx.State->LockerSearch = T.ToString();
					Ctx.State->LockerPage = 0;
					Ctx.Refresh();
				}))
			]
		];

	const TCHAR* Scopes[3] = { TEXT("全部"), TEXT("首发"), TEXT("替补") };
	for (int32 s = 0; s < 3; ++s)
	{
		FilterRow->AddSlot().AutoWidth().Padding(2.f, 0.f)
		[
			SNew(SYFNeoButton).Label(Scopes[s]).Active(St->LockerScope == s).MinHeight(28.f).FontSize(10).ShadowOffset(2.f)
			.ContentPadding(FMargin(8.f, 3.f))
			.OnClicked(FOnClicked::CreateLambda([Ctx, s]() { Ctx.State->LockerScope = s; Ctx.State->LockerPage = 0; Ctx.Refresh(); return FReply::Handled(); }))
		];
	}
	const TCHAR* Zones[5] = { TEXT("全区"), TEXT("ATT"), TEXT("MID"), TEXT("DEF"), TEXT("GK") };
	for (int32 z = -1; z < 4; ++z)
	{
		FilterRow->AddSlot().AutoWidth().Padding(2.f, 0.f)
		[
			SNew(SYFNeoButton).Label(Zones[z + 1]).Active(St->LockerZoneFilter == z).MinHeight(28.f).FontSize(10).ShadowOffset(2.f)
			.ContentPadding(FMargin(8.f, 3.f))
			.OnClicked(FOnClicked::CreateLambda([Ctx, z]() { Ctx.State->LockerZoneFilter = z; Ctx.State->LockerPage = 0; Ctx.Refresh(); return FReply::Handled(); }))
		];
	}
	FilterRow->AddSlot().FillWidth(1.f) [ SNew(SSpacer) ];
	const TCHAR* Sorts[4] = { TEXT("OVR↓"), TEXT("星级↓"), TEXT("精力↓"), TEXT("身价↓") };
	for (int32 s = 0; s < 4; ++s)
	{
		FilterRow->AddSlot().AutoWidth().Padding(2.f, 0.f)
		[
			SNew(SYFNeoButton).Label(Sorts[s]).Variant(St->LockerSort == s ? EYFButtonVariant::Navy : EYFButtonVariant::Cream).MinHeight(28.f).FontSize(10).ShadowOffset(2.f)
			.ContentPadding(FMargin(8.f, 3.f))
			.OnClicked(FOnClicked::CreateLambda([Ctx, s]() { Ctx.State->LockerSort = s; Ctx.Refresh(); return FReply::Handled(); }))
		];
	}

	// Card Grid (12 per page)
	constexpr int32 PerPage = 12;
	const int32 TotalPages = FMath::Max(1, (Filtered.Num() + PerPage - 1) / PerPage);
	St->LockerPage = FMath::Clamp(St->LockerPage, 0, TotalPages - 1);
	const int32 StartIdx = St->LockerPage * PerPage;
	const int32 EndIdx = FMath::Min(Filtered.Num(), StartIdx + PerPage);

	TSharedRef<SWrapBox> Grid = SNew(SWrapBox).UseAllottedSize(true);
	for (int32 k = StartIdx; k < EndIdx; ++k)
	{
		const int32 OwnedIdx = Filtered[k];
		const auto& P = GI->OwnedPlayers[OwnedIdx];
		const FSlateBrush* Brush = !P.ArtUrl.IsEmpty() ? Ctx.GetRemoteBrush(P.ArtUrl) : Ctx.GetCardBrush(P.CardFile);
		Grid->AddSlot().Padding(FMargin(6.f))
		[
			YFMakeCardTile(P, Brush, St->SelectedOwnedIdx == OwnedIdx, GI->StartingXI.Contains(OwnedIdx),
				FOnClicked::CreateLambda([Ctx, OwnedIdx]() { Ctx.State->SelectedOwnedIdx = OwnedIdx; Ctx.Refresh(); return FReply::Handled(); }),
				144.f, 224.f, 0.90f)
		];
	}

	// Right 4-Tab Player Inspector (Doc 29)
	TSharedRef<SVerticalBox> Inspector = SNew(SVerticalBox);
	if (GI->OwnedPlayers.IsValidIndex(St->SelectedOwnedIdx))
	{
		const int32 SelIdx = St->SelectedOwnedIdx;
		const auto& SP = GI->OwnedPlayers[SelIdx];
		const FSlateBrush* BigBrush = !SP.ArtUrl.IsEmpty() ? Ctx.GetRemoteBrush(SP.ArtUrl) : Ctx.GetCardBrush(SP.CardFile);

		Inspector->AddSlot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 12.f, 0.f)
			[
				SNew(SBox).WidthOverride(120.f).HeightOverride(160.f)
				[
					SNew(SOverlay)
					+ SOverlay::Slot() [ SNew(SImage).Image(BigBrush).ColorAndOpacity(FLinearColor::White) ]
					+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(6.f)
					[
						SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(5.f)).BorderBackgroundColor(FYFStyle::NavyDeep()).Padding(FMargin(6.f, 2.f))
						[
							SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%d"), SP.OVR))).Font(FYFStyle::NumFont(16, true)).ColorAndOpacity(FYFStyle::Lime())
						]
					]
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)
				[
					YFMakePill(SP.Series, FYFStyle::SeriesAccent(SP.Series), FLinearColor::White, 9, FYFStyle::SeriesEdge(SP.Series))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
				[
					SNew(STextBlock).Text(FText::FromString(SP.NameCN)).Font(FYFStyle::Font(15, true)).ColorAndOpacity(FYFStyle::Navy())
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock).Text(FText::FromString(SP.NameEN)).Font(FYFStyle::Font(9)).ColorAndOpacity(FYFStyle::Muted())
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
				[
					SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%s · %d★ · %s"), *SP.Pos, SP.Star, SP.bLeftFoot ? TEXT("左脚") : TEXT("右脚")))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Ink())
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)
				[
					SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%dcm / %dkg · %d岁"), SP.HeightCm, SP.WeightKg, SP.Age))).Font(FYFStyle::Font(10)).ColorAndOpacity(FYFStyle::Muted())
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
				[
					SNew(STextBlock).Text(FText::FromString(FYFStyle::FormatEur(SP.MarketValueEur))).Font(FYFStyle::NumFont(12, true)).ColorAndOpacity(FYFStyle::Violet())
				]
			]
		];

		// 4 Detail Tabs
		TSharedRef<SHorizontalBox> DTabs = SNew(SHorizontalBox);
		const TCHAR* TNames[4] = { TEXT("雷达"), TEXT("属性"), TEXT("技能"), TEXT("生涯") };
		for (int32 t = 0; t < 4; ++t)
		{
			DTabs->AddSlot().FillWidth(1.f).Padding(2.f, 0.f)
			[
				SNew(SYFNeoButton).Label(TNames[t]).Active(St->DetailTab == t).MinHeight(28.f).FontSize(10).ShadowOffset(2.f)
				.ContentPadding(FMargin(4.f, 3.f))
				.OnClicked(FOnClicked::CreateLambda([Ctx, t]() { Ctx.State->DetailTab = t; Ctx.Refresh(); return FReply::Handled(); }))
			];
		}
		Inspector->AddSlot().AutoHeight().Padding(0.f, 10.f, 0.f, 8.f) [ DTabs ];

		if (St->DetailTab == 0)
		{
			TArray<float> Vals = {
				SP.Stats.Speed / 99.f,
				SP.Stats.Dribbling / 99.f,
				SP.Stats.ShortPass / 99.f,
				SP.Stats.Finishing / 99.f,
				SP.Stats.Tackling / 99.f,
				SP.Stats.Stamina / 99.f
			};
			Inspector->AddSlot().AutoHeight().HAlign(HAlign_Center)
			[
				SNew(SYFRadarChart).Size(170.f).Values(Vals)
			];
			Inspector->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f) [ MakeStatBar(TEXT("精力"), (int32)SP.Energy) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f) [ MakeStatBar(TEXT("速度"), SP.Stats.Speed) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f) [ MakeStatBar(TEXT("盘带"), SP.Stats.Dribbling) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f) [ MakeStatBar(TEXT("短传"), SP.Stats.ShortPass) ]
			];
		}
		else if (St->DetailTab == 1)
		{
			Inspector->AddSlot().FillHeight(1.f)
			[
				SNew(SScrollBox)
				+ SScrollBox::Slot()
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f) [ MakeStatBar(TEXT("速度"), SP.Stats.Speed) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f) [ MakeStatBar(TEXT("爆发"), SP.Stats.Burst) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f) [ MakeStatBar(TEXT("体能"), SP.Stats.Stamina) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f) [ MakeStatBar(TEXT("力量"), SP.Stats.Strength) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f) [ MakeStatBar(TEXT("敏捷"), SP.Stats.Agility) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f) [ MakeStatBar(TEXT("控球"), SP.Stats.BallControl) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f) [ MakeStatBar(TEXT("盘带"), SP.Stats.Dribbling) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f) [ MakeStatBar(TEXT("短传"), SP.Stats.ShortPass) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f) [ MakeStatBar(TEXT("长传"), SP.Stats.LongPass) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f) [ MakeStatBar(TEXT("直塞"), SP.Stats.ThroughPass) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f) [ MakeStatBar(TEXT("终结"), SP.Stats.Finishing) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f) [ MakeStatBar(TEXT("射力"), SP.Stats.ShotPower) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f) [ MakeStatBar(TEXT("抢断"), SP.Stats.Tackling) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f) [ MakeStatBar(TEXT("拦截"), SP.Stats.Interception) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f) [ MakeStatBar(TEXT("视野"), SP.Stats.Vision) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f) [ MakeStatBar(TEXT("门反"), SP.Stats.GKReflexes) ]
				]
			];
		}
		else if (St->DetailTab == 2)
		{
			TSharedRef<SWrapBox> SkillsWrap = SNew(SWrapBox).UseAllottedSize(true);
			for (const FString& S : SP.Skills)
			{
				SkillsWrap->AddSlot().Padding(3.f) [ YFMakePill(S, FYFStyle::VioletSoft(), FYFStyle::Navy(), 10, FYFStyle::Violet()) ];
			}
			for (const FString& T : SP.AITraits)
			{
				SkillsWrap->AddSlot().Padding(3.f) [ YFMakePill(T, FYFStyle::Lavender(), FYFStyle::Ink(), 10, FYFStyle::Navy()) ];
			}
			if (SP.Skills.Num() == 0 && SP.AITraits.Num() == 0)
			{
				SkillsWrap->AddSlot() [ SNew(STextBlock).Text(FText::FromString(TEXT("暂无技能"))).Font(FYFStyle::Font(11)).ColorAndOpacity(FYFStyle::Muted()) ];
			}
			Inspector->AddSlot().FillHeight(1.f) [ SkillsWrap ];
		}
		else
		{
			Inspector->AddSlot().FillHeight(1.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f) [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("原属：%s · %s"), *SP.ClubCN, *SP.LeagueCN))).Font(FYFStyle::Font(11)).ColorAndOpacity(FYFStyle::Ink()) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f) [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("等级 Lv.%d · 名望 %d"), SP.Level, SP.Fame))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Navy()) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f) [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("本季出场 %d · 进球 %d · 助攻 %d"), SP.SeasonApps, SP.SeasonGoals, SP.SeasonAssists))).Font(FYFStyle::Font(11)).ColorAndOpacity(FYFStyle::Ink()) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f) [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("解约返还预估：%s"), *FYFStyle::FormatEur(FMath::Max<int64>(800, SP.MarketValueEur * 8 / 100))))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Danger()) ]
			];
		}

		// Actions row
		Inspector->AddSlot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 4.f, 0.f)
				[
					SNew(SYFNeoButton).Label(TEXT("完整详情")).HasIcon(true).Icon(EYFIcon::User).Variant(EYFButtonVariant::Lime).MinHeight(34.f)
					.OnClicked(FOnClicked::CreateLambda([Ctx, SelIdx]()
					{
						Ctx.OpenPlayerDetail(SelIdx, Ctx.GI->StartingXI.Find(SelIdx));
						return FReply::Handled();
					}))
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(4.f, 0.f, 0.f, 0.f)
				[
					SNew(SYFNeoButton).Label(TEXT("自由加点")).HasIcon(true).Icon(EYFIcon::Bolt).Variant(EYFButtonVariant::Violet).MinHeight(34.f)
					.OnClicked(FOnClicked::CreateLambda([Ctx, SelIdx]()
					{
						Ctx.OpenPlayerProgression(SelIdx, Ctx.GI->StartingXI.Find(SelIdx));
						return FReply::Handled();
					}))
				]
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 4.f, 0.f)
				[
					SNew(SYFNeoButton).Label(SP.bLocked ? TEXT("解锁") : TEXT("锁定")).HasIcon(true).Icon(SP.bLocked ? EYFIcon::Unlock : EYFIcon::Lock)
					.Variant(EYFButtonVariant::Cream).MinHeight(32.f)
					.OnClicked(FOnClicked::CreateLambda([Ctx, SelIdx]()
					{
						Ctx.GI->TogglePlayerLock(SelIdx);
						Ctx.Refresh();
						return FReply::Handled();
					}))
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(4.f, 0.f, 0.f, 0.f)
				[
					SNew(SYFNeoButton).Label(TEXT("解约")).Variant(EYFButtonVariant::Danger).MinHeight(32.f)
					.OnClicked(FOnClicked::CreateLambda([Ctx, SelIdx]()
					{
						FString Msg;
						const bool bOk = Ctx.GI->ReleasePlayer(SelIdx, Msg);
						Ctx.Toast(Msg, !bOk);
						Ctx.Refresh();
						return FReply::Handled();
					}))
				]
			]
		];
	}

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
		[
			YFMakeBannerStrip(Ctx.GetBannerBrush(TEXT("banner_locker.jpg")), TEXT("CLUBHOUSE · PLAYER WAREHOUSE"), TEXT("球员更衣室"),
				FString::Printf(TEXT("%d / %d"), Filtered.Num(), GI->OwnedPlayers.Num()), 78.f)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
		[
			SNew(SYFNeoBox).FillColor(FYFStyle::BgCream()).FillAlpha(FYFStyle::AlphaOuter).ContentPadding(FMargin(10.f, 7.f))
			[ FilterRow ]
		]
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.69f).Padding(0.f, 0.f, 12.f, 0.f)
			[
				SNew(SYFNeoBox).FillColor(FYFStyle::SurfaceWhite()).FillAlpha(0.84f).ContentPadding(FMargin(10.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().FillHeight(1.f) [ SNew(SScrollBox) + SScrollBox::Slot() [ Grid ] ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth()
						[
							SNew(SYFNeoButton).HasIcon(true).Icon(EYFIcon::ArrowLeft).Label(TEXT("上一页")).MinHeight(28.f).FontSize(10)
							.Enabled(St->LockerPage > 0)
							.OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->LockerPage = FMath::Max(0, Ctx.State->LockerPage - 1); Ctx.Refresh(); return FReply::Handled(); }))
						]
						+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Center).VAlign(VAlign_Center)
						[
							SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%d / %d"), St->LockerPage + 1, TotalPages))).Font(FYFStyle::NumFont(12, true)).ColorAndOpacity(FYFStyle::Navy())
						]
						+ SHorizontalBox::Slot().AutoWidth()
						[
							SNew(SYFNeoButton).HasIcon(true).Icon(EYFIcon::ArrowRight).Label(TEXT("下一页")).MinHeight(28.f).FontSize(10)
							.Enabled(St->LockerPage + 1 < TotalPages)
							.OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->LockerPage++; Ctx.Refresh(); return FReply::Handled(); }))
						]
					]
				]
			]
			+ SHorizontalBox::Slot().FillWidth(0.31f)
			[
				SNew(SYFNeoBox).FillColor(FYFStyle::BgCream()).FillAlpha(FYFStyle::AlphaOuter).BorderColor(FYFStyle::Navy()).ShadowColor(FYFStyle::Violet()).ContentPadding(FMargin(14.f))
				[ Inspector ]
			]
		];
}
