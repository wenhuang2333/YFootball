#include "UI/YFViews.h"
#include "UI/FYFStyle.h"
#include "Data/YFootballGameInstance.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Images/SImage.h"
#include "Engine/Texture2D.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/SOverlay.h"

TSharedRef<SWidget> YFBuildMarketView(const FYFViewCtx& Ctx)
{
	UYFootballGameInstance* GI = Ctx.GI;
	FYFUIState* St = Ctx.State;
	if (!GI || !St) return SNullWidget::NullWidget;

	const FSlateBrush* CoverBrush = Ctx.GetBannerBrush(TEXT("market_cover_surging_elites.jpg"));
	if (!CoverBrush) CoverBrush = Ctx.GetBannerBrush(TEXT("market_cover_guojiang.jpg"));
	if (!CoverBrush) CoverBrush = Ctx.GetBannerBrush(TEXT("banner_market.jpg"));

	// Read real texture dimensions so ScaleToFit preserves exact native aspect ratio (GetBannerBrush defaults to 1280x720)
	FVector2D CoverNativeSize(1024.f, 426.f);
	if (CoverBrush)
	{
		if (const UTexture2D* CoverTex = Cast<UTexture2D>(CoverBrush->GetResourceObject()))
		{
			if (CoverTex->GetSizeX() > 0 && CoverTex->GetSizeY() > 0)
			{
				CoverNativeSize = FVector2D((float)CoverTex->GetSizeX(), (float)CoverTex->GetSizeY());
			}
		}
	}

	const bool bCanAfford1  = (GI->BalanceEur >= 10000);
	const bool bCanAfford10 = (GI->BalanceEur >= 90000);

	auto MakePullHandler = [Ctx](int32 Count) -> FOnClicked
	{
		return FOnClicked::CreateLambda([Ctx, Count]()
		{
			if (!Ctx.GI || !Ctx.State) return FReply::Handled();
			if (Ctx.State->bGachaPullPending || Ctx.State->bGachaAnimating) return FReply::Handled();

			const int64 Cost = (Count == 10) ? 90000 : 10000;
			if (Ctx.GI->BalanceEur < Cost)
			{
				Ctx.Toast(TEXT("余额不足"), true);
				return FReply::Handled();
			}

			if (Ctx.GI->IsOnline())
			{
				Ctx.State->bGachaPullPending = true;
				Ctx.GI->PullGachaAsync(TEXT("normal"), Count, Ctx.GI->GachaTargetZone);
			}
			else
			{
				FString Err;
				TArray<FGachaPullResult> Drawn;
				if (!Ctx.GI->PullGacha(Count, Ctx.GI->GachaTargetZone, Drawn, Err))
				{
					Ctx.Toast(Err.IsEmpty() ? TEXT("余额不足") : Err, true);
					return FReply::Handled();
				}
				Ctx.GI->SaveLocalClubCache();
				Ctx.State->LastGachaResults = Drawn;
				Ctx.GI->OnGachaCompleted.Broadcast(true, Drawn, TEXT(""));
			}
			return FReply::Handled();
		});
	};

	// Clean full-bleed cover image at its native aspect ratio — zero overlaid text, scrim, or badges
	TSharedRef<SWidget> CoverSection = SNew(SScaleBox)
		.Stretch(EStretch::ScaleToFit)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SYFNeoBox)
			.FillColor(FLinearColor(0.02f, 0.04f, 0.09f, 1.f))
			.FillAlpha(1.0f)
			.BorderColor(FYFStyle::Navy())
			.ShadowColor(FYFStyle::Violet())
			.ShadowOffset(FVector2D(5.f, 5.f))
			.CornerRadius(14.f)
			.ContentPadding(FMargin(0.f))
			.UseBlur(false)
			[
				SNew(SBox)
				.WidthOverride(CoverNativeSize.X)
				.HeightOverride(CoverNativeSize.Y)
				[
					CoverBrush
						? StaticCastSharedRef<SWidget>(
							SNew(SImage)
							.Image(CoverBrush))
						: StaticCastSharedRef<SWidget>(
							SNew(SBorder).BorderImage(FYFStyle::WhiteBrush()).BorderBackgroundColor(FLinearColor(0.03f, 0.08f, 0.16f, 1.f)))
				]
			]
		];

	// Bottom ~20% holds balance pill on left + Single Pull & Ten Pull buttons centered
	TSharedRef<SWidget> PullBar = SNew(SOverlay)
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(FMargin(8.f, 0.f, 0.f, 0.f))
		[
			YFMakePill(FYFStyle::FormatEur(GI->BalanceEur),
				FYFStyle::WithAlpha(FYFStyle::NavyDeep(), 0.92f),
				FYFStyle::Lime(), 16, FYFStyle::Lime())
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 28.f, 0.f)
			[
				SNew(SBox).WidthOverride(290.f).HeightOverride(84.f)
				[
					SNew(SYFNeoButton)
					.Label(TEXT("单抽   € 10,000"))
					.Variant(bCanAfford1 ? EYFButtonVariant::Navy : EYFButtonVariant::DarkGhost)
					.MinHeight(84.f)
					.FontSize(22)
					.ShadowOffset(4.5f)
					.OnClicked(MakePullHandler(1))
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(320.f).HeightOverride(84.f)
				[
					SNew(SYFNeoButton)
					.Label(TEXT("十抽   € 90,000"))
					.Variant(bCanAfford10 ? EYFButtonVariant::Lime : EYFButtonVariant::DarkGhost)
					.MinHeight(84.f)
					.FontSize(22)
					.ShadowOffset(4.5f)
					.OnClicked(MakePullHandler(10))
				]
			]
		];

	return SNew(SBorder)
		.BorderImage(FYFStyle::WhiteBrush())
		.BorderBackgroundColor(FLinearColor(0.02f, 0.04f, 0.09f, 1.0f))
		.Padding(FMargin(18.f, 16.f, 18.f, 12.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().FillHeight(0.80f).Padding(FMargin(0.f, 0.f, 0.f, 10.f))
			[
				CoverSection
			]
			+ SVerticalBox::Slot().FillHeight(0.20f)
			[
				PullBar
			]
		];
}
