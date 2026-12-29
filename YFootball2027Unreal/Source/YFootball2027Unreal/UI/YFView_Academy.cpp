#include "UI/YFViews.h"
#include "UI/FYFStyle.h"
#include "Data/YFootballGameInstance.h"
#include "Match3D/FootballMatchManager.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/SOverlay.h"

static TSharedRef<SWidget> MakeFacilityBar(const FString& Label, int32 Pts, const FLinearColor& Col, int32 SlotIdx, int32 Cat, const FYFViewCtx& Ctx)
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[ SNew(SBox).WidthOverride(50.f) [ SNew(STextBlock).Text(FText::FromString(Label)).Font(FYFStyle::Font(10, true)).ColorAndOpacity(FYFStyle::Ink()) ] ]
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(4.f, 0.f)
		[
			SNew(SYFStatBar).Value(FMath::Clamp(Pts / 150.f, 0.f, 1.f)).Height(10.f).FillColor(Col)
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4.f, 0.f)
		[ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%d"), Pts))).Font(FYFStyle::NumFont(10, true)).ColorAndOpacity(FYFStyle::Navy()) ]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SYFNeoButton).Label(TEXT("+10")).MinWidth(40.f).MinHeight(24.f).FontSize(9).ShadowOffset(1.5f).ContentPadding(FMargin(4.f, 2.f))
			.OnClicked(FOnClicked::CreateLambda([Ctx, SlotIdx, Cat]()
			{
				FString Msg;
				Ctx.GI->AllocateAcademyPoint(SlotIdx, Cat, Msg);
				Ctx.Toast(Msg);
				Ctx.Refresh();
				return FReply::Handled();
			}))
		];
}

TSharedRef<SWidget> YFBuildAcademyView(const FYFViewCtx& Ctx)
{
	UYFootballGameInstance* GI = Ctx.GI;
	FYFUIState* St = Ctx.State;
	if (!GI || !St || !GI->Academies.IsValidIndex(St->SelectedAcademySlot)) return SNullWidget::NullWidget;

	const int32 SlotIdx = St->SelectedAcademySlot;
	const FYouthAcademyBase& B = GI->Academies[SlotIdx];
	const int32 Delta = GI->GetAcademyImbalanceDelta(SlotIdx);

	TSharedRef<SHorizontalBox> BaseTabs = SNew(SHorizontalBox);
	for (int32 i = 0; i < GI->Academies.Num(); ++i)
	{
		BaseTabs->AddSlot().FillWidth(1.f).Padding(2.f, 0.f)
		[
			SNew(SYFNeoButton).Label(FString::Printf(TEXT("基地 %d%s"), i + 1, GI->Academies[i].bOwned ? TEXT("") : TEXT("·未购")))
			.Active(SlotIdx == i).MinHeight(30.f).FontSize(10).ShadowOffset(2.f).ContentPadding(FMargin(6.f, 3.f))
			.OnClicked(FOnClicked::CreateLambda([Ctx, i]() { Ctx.State->SelectedAcademySlot = i; Ctx.Refresh(); return FReply::Handled(); }))
		];
	}

	TSharedRef<SVerticalBox> Panel = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f) [ BaseTabs ]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[ SNew(STextBlock).Text(FText::FromString(B.BaseName)).Font(FYFStyle::Font(14, true)).ColorAndOpacity(FYFStyle::Navy()) ]
			+ SHorizontalBox::Slot().AutoWidth()
			[ YFMakePill(B.bOwned ? FString::Printf(TEXT("Lv.%d"), B.Level) : TEXT("未购"), B.bOwned ? FYFStyle::Lime() : FYFStyle::Lavender(), FYFStyle::Ink(), 10, FYFStyle::Navy()) ]
		];

	if (!B.bOwned)
	{
		Panel->AddSlot().AutoHeight().Padding(0.f, 14.f)
		[
			SNew(SYFNeoButton).Label(FString::Printf(TEXT("购置青训基地 · %s"), *FYFStyle::FormatEur(GI->GetAcademyBuyCost(SlotIdx))))
			.Variant(EYFButtonVariant::Lime).MinHeight(40.f)
			.OnClicked(FOnClicked::CreateLambda([Ctx, SlotIdx]()
			{
				FString Msg;
				const bool bOk = Ctx.GI->BuyAcademyBase(SlotIdx, Msg);
				Ctx.Toast(Msg, !bOk);
				Ctx.Refresh();
				return FReply::Handled();
			}))
		];
	}
	else
	{
		Panel->AddSlot().AutoHeight().Padding(0.f, 6.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f) [ YFMakePill(FString::Printf(TEXT("冷却底线 %d天"), B.GetMaxCooldownDays()), FYFStyle::Navy(), FLinearColor::White, 9, FYFStyle::Navy()) ]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f) [ YFMakePill(FString::Printf(TEXT("可用点数 %d"), B.FreeBuildPoints), FYFStyle::VioletSoft(), FYFStyle::Navy(), 9, FYFStyle::Violet()) ]
			+ SHorizontalBox::Slot().AutoWidth() [ YFMakePill(FString::Printf(TEXT("偏科 Δ%d"), Delta), Delta >= 6 ? FYFStyle::DangerSoft() : FYFStyle::OkSoft(), Delta >= 6 ? FYFStyle::Danger() : FYFStyle::Ok(), 9, Delta >= 6 ? FYFStyle::Danger() : FYFStyle::Ok()) ]
		];

		Panel->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 4.f) [ MakeFacilityBar(TEXT("A 训练"), B.PointsA_Training, FYFStyle::Lime(), SlotIdx, 0, Ctx) ];
		Panel->AddSlot().AutoHeight().Padding(0.f, 3.f) [ MakeFacilityBar(TEXT("B 医疗"), B.PointsB_Medical, FYFStyle::Navy(), SlotIdx, 1, Ctx) ];
		Panel->AddSlot().AutoHeight().Padding(0.f, 3.f) [ MakeFacilityBar(TEXT("C 球探"), B.PointsC_Scouting, FYFStyle::Violet(), SlotIdx, 2, Ctx) ];
		Panel->AddSlot().AutoHeight().Padding(0.f, 3.f, 0.f, 8.f) [ MakeFacilityBar(TEXT("D 生活"), B.PointsD_Living, FYFStyle::Gold(), SlotIdx, 3, Ctx) ];

		Panel->AddSlot().AutoHeight().Padding(0.f, 4.f, 0.f, 8.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 4.f, 0.f)
			[
				SNew(SYFNeoButton).Label(B.Level < 10 ? FString::Printf(TEXT("升级 Lv.%d · %s"), B.Level + 1, *FYFStyle::FormatEur(GI->GetAcademyUpgradeCost(B.Level))) : TEXT("已满级"))
				.Variant(EYFButtonVariant::Navy).MinHeight(34.f).FontSize(10).Enabled(B.Level < 10)
				.OnClicked(FOnClicked::CreateLambda([Ctx, SlotIdx]() { FString M; Ctx.Toast(M, !Ctx.GI->UpgradeAcademyBase(SlotIdx, M)); Ctx.Refresh(); return FReply::Handled(); }))
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SlotIdx > 0
					? StaticCastSharedRef<SWidget>(SNew(SYFNeoButton).Label(TEXT("出售")).Variant(EYFButtonVariant::Danger).MinHeight(34.f).FontSize(10)
						.OnClicked(FOnClicked::CreateLambda([Ctx, SlotIdx]() { FString M; Ctx.Toast(M, !Ctx.GI->SellAcademyBase(SlotIdx, M)); Ctx.Refresh(); return FReply::Handled(); })))
					: StaticCastSharedRef<SWidget>(SNullWidget::NullWidget)
			]
		];

		// 7-tier Scout dispatch
		Panel->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 4.f)
		[
			SNew(STextBlock).Text(FText::FromString(B.ScoutDaysLeft > 0
				? FString::Printf(TEXT("球探外出中 · %d档 · 剩余 %d 天"), B.ScoutTier, B.ScoutDaysLeft)
				: TEXT("派遣球探"))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Navy())
		];
		Panel->AddSlot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 3.f, 0.f)
			[ SNew(SYFNeoButton).Label(TEXT("2档 €16k")).Variant(EYFButtonVariant::Cream).MinHeight(30.f).FontSize(10).OnClicked(FOnClicked::CreateLambda([Ctx, SlotIdx]() { FString M; Ctx.GI->DispatchScout(SlotIdx, 2, M); Ctx.Toast(M); Ctx.Refresh(); return FReply::Handled(); })) ]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(3.f, 0.f)
			[ SNew(SYFNeoButton).Label(TEXT("5档 €100k")).Variant(EYFButtonVariant::Violet).MinHeight(30.f).FontSize(10).OnClicked(FOnClicked::CreateLambda([Ctx, SlotIdx]() { FString M; Ctx.GI->DispatchScout(SlotIdx, 5, M); Ctx.Toast(M); Ctx.Refresh(); return FReply::Handled(); })) ]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(3.f, 0.f, 0.f, 0.f)
			[ SNew(SYFNeoButton).Label(TEXT("7档 €196k")).Variant(EYFButtonVariant::Pink).MinHeight(30.f).FontSize(10).OnClicked(FOnClicked::CreateLambda([Ctx, SlotIdx]() { FString M; Ctx.GI->DispatchScout(SlotIdx, 7, M); Ctx.Toast(M); Ctx.Refresh(); return FReply::Handled(); })) ]
		];

		if (B.bHasGraduateReady)
		{
			Panel->AddSlot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)
			[
				SNew(SYFNeoButton).Label(FString::Printf(TEXT("签约毕业生 · %s · %d星 OVR %d"), *B.ReadyGraduate.NameCN, B.ReadyGraduate.Star, B.ReadyGraduate.OVR))
				.Variant(EYFButtonVariant::Lime).MinHeight(40.f).FontSize(11)
				.OnClicked(FOnClicked::CreateLambda([Ctx, SlotIdx]() { FString M; Ctx.GI->ClaimAcademyGraduate(SlotIdx, M); Ctx.Toast(M); Ctx.Refresh(); return FReply::Handled(); }))
			];
		}

		Panel->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)
		[
			SNew(SYFNeoButton).Label(TEXT("推进最多 5 天")).Enabled(!GI->IsMatchDayToday()).Variant(EYFButtonVariant::Cream).MinHeight(30.f).FontSize(10)
			.OnClicked(FOnClicked::CreateLambda([Ctx]() { for (int32 i = 0; i < 5 && !Ctx.GI->IsMatchDayToday(); ++i) Ctx.GI->AdvanceOneDay(); Ctx.GI->FlushCareer(); Ctx.Refresh(); return FReply::Handled(); }))
		];
	}

	// Orbit controls for 3D Carrington campus
	Panel->AddSlot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 3.f, 0.f)
		[ YFTourButton(Ctx,true) ]
        + SHorizontalBox::Slot().FillWidth(1.f).Padding(3.f,0)
        [ SNew(SYFNeoButton).Label(TEXT("左旋")).Variant(EYFButtonVariant::DarkGhost).MinHeight(28.f).FontSize(10).OnClicked(FOnClicked::CreateLambda([Ctx]() { if (Ctx.MatchMgr) Ctx.MatchMgr->AddAcademyOrbit(-30.f, 0.f); return FReply::Handled(); })) ]
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(3.f, 0.f)
		[ SNew(SYFNeoButton).Label(TEXT("右旋")).Variant(EYFButtonVariant::DarkGhost).MinHeight(28.f).FontSize(10).OnClicked(FOnClicked::CreateLambda([Ctx]() { if (Ctx.MatchMgr) Ctx.MatchMgr->AddAcademyOrbit(30.f, 0.f); return FReply::Handled(); })) ]
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(3.f, 0.f, 0.f, 0.f)
		[ SNew(SYFNeoButton).Label(TEXT("缩放")).Variant(EYFButtonVariant::DarkGhost).MinHeight(28.f).FontSize(10).OnClicked(FOnClicked::CreateLambda([Ctx]() { if (Ctx.MatchMgr) Ctx.MatchMgr->AddAcademyOrbit(0.f, -1200.f); return FReply::Handled(); })) ]
	];

	// Keep left 68% completely open for 3D Carrington training centre!
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f) [ SNew(SSpacer) ]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(FMargin(0.f, 66.f, 18.f, 0.f))
		[
			SNew(SBox).WidthOverride(372.f)
			[
				SNew(SYFNeoBox)
				.FillColor(FYFStyle::BgCream())
				.FillAlpha(FYFStyle::AlphaOuter)
				.BorderColor(FYFStyle::Navy())
				.ShadowColor(FYFStyle::Violet())
				.BlurStrength(14.f)
				.ContentPadding(FMargin(16.f))
				[ Panel ]
			]
		];
}
