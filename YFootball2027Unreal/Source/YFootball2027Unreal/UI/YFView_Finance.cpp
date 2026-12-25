#include "UI/YFViews.h"
#include "UI/FYFStyle.h"
#include "Data/YFootballGameInstance.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Text/STextBlock.h"

TSharedRef<SWidget> YFBuildFinanceView(const FYFViewCtx& Ctx)
{
	UYFootballGameInstance* GI = Ctx.GI;
	if (!GI) return SNullWidget::NullWidget;

	// Loans rows
	TSharedRef<SVerticalBox> LoansBox = SNew(SVerticalBox);
	for (int32 i = 0; i < GI->Loans.Num(); ++i)
	{
		const auto& L = GI->Loans[i];
		LoansBox->AddSlot().AutoHeight().Padding(0.f, 3.f)
		[
			SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(6.f)).BorderBackgroundColor(FYFStyle::WithAlpha(FYFStyle::SurfaceWhite(), 0.78f)).Padding(FMargin(10.f, 7.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(FText::FromString(L.Name)).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Navy()) ]
					+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("额度 %s · 月息 %d%%%s"), *FYFStyle::FormatEur(L.PrincipalEur), L.MonthlyRatePct, L.bActive ? *FString::Printf(TEXT(" · 待还 %s"), *FYFStyle::FormatEur(L.RemainingEur)) : TEXT("")))).Font(FYFStyle::Font(9)).ColorAndOpacity(FYFStyle::Muted()) ]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SYFNeoButton).Label(L.bActive ? TEXT("结清") : TEXT("借款")).Variant(L.bActive ? EYFButtonVariant::Pink : EYFButtonVariant::Cream).MinHeight(26.f).FontSize(10).ShadowOffset(1.5f)
					.OnClicked(FOnClicked::CreateLambda([Ctx, i, bActive = L.bActive]()
					{
						FString Msg;
						const bool bOk = bActive ? Ctx.GI->RepayLoan(i, Msg) : Ctx.GI->TakeLoan(i, Msg);
						Ctx.Toast(Msg, !bOk);
						Ctx.Refresh();
						return FReply::Handled();
					}))
				]
			]
		];
	}

	// Sponsors rows
	TSharedRef<SVerticalBox> SpBox = SNew(SVerticalBox);
	for (int32 i = 0; i < GI->Sponsors.Num(); ++i)
	{
		const auto& S = GI->Sponsors[i];
		SpBox->AddSlot().AutoHeight().Padding(0.f, 3.f)
		[
			SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(6.f)).BorderBackgroundColor(FYFStyle::WithAlpha(FYFStyle::SurfaceWhite(), 0.78f)).Padding(FMargin(10.f, 7.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%s · %s"), *S.BrandName, *S.Category))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Ink()) ]
					+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("月结 %s · %s"), *FYFStyle::FormatEur(S.MonthlyIncomeEur), S.bSigned ? *FString::Printf(TEXT("剩余 %d 月"), S.MonthsLeft) : TEXT("待签约")))).Font(FYFStyle::Font(9)).ColorAndOpacity(FYFStyle::Muted()) ]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					S.bSigned
						? YFMakePill(TEXT("生效中"), FYFStyle::Lime(), FYFStyle::Ink(), 9, FYFStyle::Navy())
						: StaticCastSharedRef<SWidget>(SNew(SYFNeoButton).Label(TEXT("签约")).Variant(EYFButtonVariant::Lime).MinHeight(26.f).FontSize(10).ShadowOffset(1.5f)
							.OnClicked(FOnClicked::CreateLambda([Ctx, i]() { FString M; Ctx.Toast(M, !Ctx.GI->SignSponsor(i, M)); Ctx.Refresh(); return FReply::Handled(); })))
				]
			]
		];
	}

	// Ledger rows
	TSharedRef<SVerticalBox> Ledger = SNew(SVerticalBox);
	for (const auto& E : GI->LedgerHistory)
	{
		const bool bPos = E.DeltaEur >= 0;
		Ledger->AddSlot().AutoHeight().Padding(0.f, 2.f)
		[
			SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(5.f)).BorderBackgroundColor(FYFStyle::WithAlpha(FYFStyle::SurfaceWhite(), 0.72f)).Padding(FMargin(10.f, 5.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center) [ SNew(SBox).WidthOverride(156.f) [ SNew(STextBlock).Text(FText::FromString(E.DateStr)).Font(FYFStyle::Font(10, false)).ColorAndOpacity(FYFStyle::Muted()) ] ]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center) [ SNew(STextBlock).Text(FText::FromString(E.Category)).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Ink()) ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f)
				[ SNew(STextBlock).Text(FText::FromString((bPos ? TEXT("+") : TEXT("")) + FYFStyle::FormatEur(E.DeltaEur))).Font(FYFStyle::NumFont(11, true)).ColorAndOpacity(bPos ? FYFStyle::Ok() : FYFStyle::Danger()) ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[ SNew(SBox).WidthOverride(92.f).HAlign(HAlign_Right) [ SNew(STextBlock).Text(FText::FromString(FYFStyle::FormatEur(E.BalanceAfter))).Font(FYFStyle::NumFont(10, false)).ColorAndOpacity(FYFStyle::Navy()) ] ]
			]
		];
	}

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
		[
			YFMakeBannerStrip(Ctx.GetBannerBrush(TEXT("banner_stadium.jpg")), TEXT("STADIUM & CLUB FINANCE"), TEXT("球场扩建与俱乐部财务"),
				FString::Printf(TEXT("Lv.%d · %d 座"), GI->StadiumLevel, GI->GetStadiumCapacity()), 82.f)
		]
		// KPI strip
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 8.f, 0.f)
			[
				SNew(SYFNeoBox).FillColor(FYFStyle::NavyDeep()).FillAlpha(0.86f).BorderColor(FYFStyle::Violet()).ContentPadding(FMargin(12.f, 8.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(FText::FromString(TEXT("俱乐部余额"))).Font(FYFStyle::Font(9, true)).ColorAndOpacity(FYFStyle::Lavender()) ]
					+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(FText::FromString(FYFStyle::FormatEur(GI->BalanceEur))).Font(FYFStyle::NumFont(17, true)).ColorAndOpacity(FYFStyle::Lime()) ]
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 8.f, 0.f)
			[
				SNew(SYFNeoBox).FillColor(FYFStyle::BgCream()).FillAlpha(FYFStyle::AlphaOuter).ContentPadding(FMargin(12.f, 8.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(FText::FromString(TEXT("单场门票预估"))).Font(FYFStyle::Font(9, true)).ColorAndOpacity(FYFStyle::Muted()) ]
					+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(FText::FromString(FYFStyle::FormatEur(GI->EstimateMatchTicketRevenue()))).Font(FYFStyle::NumFont(17, true)).ColorAndOpacity(FYFStyle::Navy()) ]
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 8.f, 0.f)
			[
				SNew(SYFNeoBox).FillColor(FYFStyle::BgCream()).FillAlpha(FYFStyle::AlphaOuter).ContentPadding(FMargin(12.f, 8.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(FText::FromString(TEXT("月赞助收入 / 总负债"))).Font(FYFStyle::Font(9, true)).ColorAndOpacity(FYFStyle::Muted()) ]
					+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%s / %s"), *FYFStyle::FormatEur(GI->GetMonthlySponsorIncome()), *FYFStyle::FormatEur(GI->GetTotalDebtEur())))).Font(FYFStyle::NumFont(12, true)).ColorAndOpacity(FYFStyle::Violet()) ]
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNew(SYFNeoBox).FillColor(FYFStyle::Pink()).FillAlpha(0.84f).BorderColor(FYFStyle::Danger()).ContentPadding(FMargin(12.f, 8.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(FText::FromString(TEXT("6/30 财政公平税预估"))).Font(FYFStyle::Font(9, true)).ColorAndOpacity(FYFStyle::Ink()) ]
					+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(FText::FromString(FYFStyle::FormatEur(GI->EstimateFFPTaxEur()))).Font(FYFStyle::NumFont(17, true)).ColorAndOpacity(FYFStyle::Danger()) ]
				]
			]
		]
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.46f).Padding(0.f, 0.f, 12.f, 0.f)
			[
				SNew(SScrollBox)
				+ SScrollBox::Slot()
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
					[
						SNew(SYFNeoBox).FillColor(FYFStyle::BgCream()).FillAlpha(FYFStyle::AlphaOuter).ContentPadding(FMargin(12.f))
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
								[ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("门票定价 €%d"), GI->TicketPriceEur))).Font(FYFStyle::Font(12, true)).ColorAndOpacity(FYFStyle::Navy()) ]
								+ SHorizontalBox::Slot().AutoWidth().Padding(2.f, 0.f)
								[ SNew(SYFNeoButton).Label(TEXT("-€4")).MinHeight(26.f).FontSize(10).ShadowOffset(1.5f).OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.GI->TicketPriceEur = FMath::Clamp(Ctx.GI->TicketPriceEur - 4, 10, 90); Ctx.Refresh(); return FReply::Handled(); })) ]
								+ SHorizontalBox::Slot().AutoWidth().Padding(2.f, 0.f)
								[ SNew(SYFNeoButton).Label(TEXT("+€4")).MinHeight(26.f).FontSize(10).ShadowOffset(1.5f).OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.GI->TicketPriceEur = FMath::Clamp(Ctx.GI->TicketPriceEur + 4, 10, 90); Ctx.Refresh(); return FReply::Handled(); })) ]
								+ SHorizontalBox::Slot().AutoWidth().Padding(6.f, 0.f, 0.f, 0.f)
								[
									SNew(SYFNeoButton).Label(GI->StadiumLevel < 10 ? FString::Printf(TEXT("扩建 %s"), *FYFStyle::FormatEur(GI->GetStadiumUpgradeCost())) : TEXT("满级"))
									.Variant(EYFButtonVariant::Lime).MinHeight(28.f).FontSize(10).Enabled(GI->StadiumLevel < 10)
									.OnClicked(FOnClicked::CreateLambda([Ctx]() { FString M; Ctx.Toast(M, !Ctx.GI->UpgradeStadium(M)); Ctx.Refresh(); return FReply::Handled(); }))
								]
							]
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
					[
						SNew(SYFNeoBox).FillColor(FYFStyle::BgCream()).FillAlpha(FYFStyle::AlphaMid).ContentPadding(FMargin(12.f))
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f) [ SNew(STextBlock).Text(FText::FromString(TEXT("银行贷款"))).Font(FYFStyle::Font(12, true)).ColorAndOpacity(FYFStyle::Navy()) ]
							+ SVerticalBox::Slot().AutoHeight() [ LoansBox ]
						]
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SYFNeoBox).FillColor(FYFStyle::BgCream()).FillAlpha(FYFStyle::AlphaMid).ContentPadding(FMargin(12.f))
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center) [ SNew(STextBlock).Text(FText::FromString(TEXT("商业赞助"))).Font(FYFStyle::Font(12, true)).ColorAndOpacity(FYFStyle::Navy()) ]
								+ SHorizontalBox::Slot().AutoWidth()
								[
									SNew(SYFNeoButton).Label(GI->bCommercialAssistantAuto ? TEXT("托管：开") : TEXT("托管：关"))
									.Active(GI->bCommercialAssistantAuto).MinHeight(24.f).FontSize(9).ShadowOffset(1.5f)
									.OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.GI->bCommercialAssistantAuto = !Ctx.GI->bCommercialAssistantAuto; Ctx.Refresh(); return FReply::Handled(); }))
								]
							]
							+ SVerticalBox::Slot().AutoHeight() [ SpBox ]
						]
					]
				]
			]
			+ SHorizontalBox::Slot().FillWidth(0.54f)
			[
				SNew(SYFNeoBox).FillColor(FYFStyle::BgCream()).FillAlpha(FYFStyle::AlphaMid).ContentPadding(FMargin(14.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f) [ SNew(STextBlock).Text(FText::FromString(TEXT("资金流水"))).Font(FYFStyle::Font(12, true)).ColorAndOpacity(FYFStyle::Navy()) ]
					+ SVerticalBox::Slot().FillHeight(1.f) [ SNew(SScrollBox) + SScrollBox::Slot() [ Ledger ] ]
				]
			]
		];
}
