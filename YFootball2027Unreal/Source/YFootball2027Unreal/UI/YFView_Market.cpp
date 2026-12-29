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
#include "Widgets/Layout/SScrollBox.h"

TSharedRef<SWidget> YFBuildMarketView(const FYFViewCtx& Ctx)
{
	UYFootballGameInstance* GI = Ctx.GI;
	FYFUIState* St = Ctx.State;
	if (!GI || !St) return SNullWidget::NullWidget;

	const auto* Pool=GI->IsOnline()?GI->ServerPools.FindByPredicate([St](const auto& P){return St->PoolKey==P.Id;}):nullptr;
    const FString Key=Pool?Pool->Id:FString(TEXT("normal"));
    const bool Free=!Pool && GI->HasFreeTen();
    const int64 Single=Pool?Pool->Price:10000;
    const int64 Ten=Pool?(Pool->TenPrice>0?Pool->TenPrice:10*Single):(Free?0:90000);
    auto Tabs=SNew(SScrollBox).Orientation(Orient_Horizontal);
    auto Tab=[&](FString Id,FString Label){
        Tabs->AddSlot().Padding(4,2)[SNew(SYFNeoButton).Label(Label).MinHeight(34).FontSize(12)
            .Variant(Key==Id?EYFButtonVariant::Lime:EYFButtonVariant::Navy)
            .OnClicked(FOnClicked::CreateLambda([Ctx,Id]{Ctx.State->PoolKey=Id;Ctx.Refresh();return FReply::Handled();}))];
    };
    Tab(TEXT("normal"),Free?TEXT("普通球员 · 首胜十连可用"):TEXT("普通球员"));
    if (GI->IsOnline()) for(const auto& P:GI->ServerPools) Tab(P.Id,P.Name+TEXT(" · ")+P.State);
    auto Targets=SNew(SScrollBox).Orientation(Orient_Horizontal);
    if (Pool) for(const auto& T:Pool->Targets)
    {
        Targets->AddSlot().Padding(6,2)[SNew(SHorizontalBox)
            +SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(54).HeightOverride(72)[SNew(SImage).Image(Ctx.GetCardBrush(T.CardFile))]]
            +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8,0)
            [SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%s · %s\n%s   OVR %d   %.3f%%"),*T.Name,*T.Series,*T.Pos,T.OVR,T.ProbUnits/100000.))).Font(FYFStyle::Font(11,true)).ColorAndOpacity(FLinearColor::White)]];
    }
    const FSlateBrush* CoverBrush = Ctx.GetBannerBrush(TEXT("banner_market.jpg"));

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

	const bool bCanAfford1  = (GI->BalanceEur >= Single);
	const bool bCanAfford10 = Free || GI->BalanceEur >= Ten;

	auto MakePullHandler = [Ctx,Single,Ten,Key](int32 Count) -> FOnClicked
	{
		return FOnClicked::CreateLambda([Ctx, Count,Single,Ten,Key]()
		{
			if (!Ctx.GI || !Ctx.State) return FReply::Handled();
			if (Ctx.State->bGachaPullPending || Ctx.State->bGachaAnimating) return FReply::Handled();

			const int64 Cost = (Count == 10) ? Ten : Single;
			if (Cost>0 && Ctx.GI->BalanceEur < Cost)
			{
				Ctx.Toast(TEXT("余额不足"), true);
				return FReply::Handled();
			}

			if (Ctx.GI->IsOnline())
			{
				Ctx.State->bGachaPullPending = true;
				Ctx.GI->PullGachaAsync(Key, Count, Ctx.GI->GachaTargetZone);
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
					.Enabled(!Pool || (!Pool->bPaused && Pool->State==TEXT("开放中"))).Label(TEXT("单抽   ")+FYFStyle::FormatEur(Single))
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
					.Enabled(!Pool || (!Pool->bPaused && Pool->State==TEXT("开放中"))).Label(Free?FString(TEXT("首胜 · 免费十连")):TEXT("十抽   ")+FYFStyle::FormatEur(Ten))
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
			+ SVerticalBox::Slot().AutoHeight().Padding(0,0,0,6)[SNew(SBox).HeightOverride(48)[Tabs]]
            + SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).AutoWrapText(true).Font(FYFStyle::Font(11)).ColorAndOpacity(FLinearColor::White)
                .Text(FText::FromString(Pool?Pool->Intro+TEXT("  ")+Pool->Rules:GI->FirstWinTen.IsEmpty()?FString(TEXT("首次赢得比赛可获一次普通球员免费十连")):FString()))]
            + SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(Pool?88:0)[Targets]]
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
