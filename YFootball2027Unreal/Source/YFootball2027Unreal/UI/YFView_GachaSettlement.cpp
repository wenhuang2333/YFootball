#include "UI/YFViews.h"
#include "UI/FYFStyle.h"
#include "Data/YFootballGameInstance.h"
#include "Match3D/FootballMatchManager.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/SOverlay.h"
#include "Internationalization/Internationalization.h"
#include "Internationalization/Culture.h"
#include "GenericPlatform/GenericPlatformMisc.h"

static FString ResolveLocalizedPlayerName(const FFootballPlayerCard& P)
{
	FString ExplicitCulture;
	if (FParse::Value(FCommandLine::Get(), TEXT("culture="), ExplicitCulture) && !ExplicitCulture.IsEmpty())
	{
		return ExplicitCulture.ToLower().StartsWith(TEXT("zh"))
			? (!P.NameCN.IsEmpty() ? P.NameCN : P.NameEN)
			: (!P.NameEN.IsEmpty() ? P.NameEN : P.NameCN);
	}
	// Query OS system language first: UE5 defaults GetCurrentLanguage() to "en" when no .locres is packaged
	const FString SysLang = FPlatformMisc::GetDefaultLanguage().ToLower();
	const FString SysLoc = FPlatformMisc::GetDefaultLocale().ToLower();
	const FString CurLang = FInternationalization::Get().GetCurrentLanguage()->GetName().ToLower();
	const FString Chosen = !SysLang.IsEmpty() ? SysLang : (!SysLoc.IsEmpty() ? SysLoc : CurLang);
	const bool bPreferCN = Chosen.StartsWith(TEXT("zh"));
	static FString LastLogged;
	const FString Sig = FString::Printf(TEXT("%s|%s|%s"), *SysLang, *SysLoc, *CurLang);
	if (LastLogged != Sig)
	{
		LastLogged = Sig;
		UE_LOG(LogTemp, Display, TEXT("[GACHA_LANG] SysLang=%s SysLoc=%s CurLang=%s -> %s"),
			*SysLang, *SysLoc, *CurLang, bPreferCN ? TEXT("CN") : TEXT("EN"));
	}
	return bPreferCN ? (!P.NameCN.IsEmpty() ? P.NameCN : P.NameEN) : (!P.NameEN.IsEmpty() ? P.NameEN : P.NameCN);
}

FLinearColor YFGetStarRarityColor(int32 Star)
{
	if (Star >= 5) return FLinearColor(0.42f, 0.28f, 0.96f, 1.f); // 5★ 紫蓝 #6B47F5
	if (Star == 4) return FLinearColor(0.14f, 0.64f, 0.96f, 1.f); // 4★ 冰蓝 #24A3F5
	if (Star == 3) return FLinearColor(0.78f, 0.46f, 0.20f, 1.f); // 3★ 暖铜 #C77533
	return FLinearColor(0.50f, 0.56f, 0.64f, 1.f);                // 1★2★ 银灰 #808FA3
}

FLinearColor YFGetStarRarityGlowColor(int32 Star)
{
	if (Star >= 5) return FLinearColor(0.62f, 0.44f, 1.00f, 1.f);
	if (Star == 4) return FLinearColor(0.36f, 0.84f, 1.00f, 1.f);
	if (Star == 3) return FLinearColor(0.95f, 0.64f, 0.30f, 1.f);
	return FLinearColor(0.72f, 0.77f, 0.83f, 1.f);
}

TSharedRef<SWidget> YFMakeStarRow(int32 Star, float FontSize, const FLinearColor& Tint)
{
	const int32 N = FMath::Clamp(Star, 1, 5);
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	for (int32 i = 0; i < N; ++i)
	{
		Row->AddSlot().AutoWidth().Padding(i == 0 ? 0.f : 4.f, 0.f, 0.f, 0.f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("★")))
			.Font(FYFStyle::Font(FMath::RoundToInt(FontSize), true))
			.ColorAndOpacity(Tint)
		];
	}
	return Row;
}

// ============================================================================
// Transparent overlay during 3D Gacha Animation (Skip button + right-side name)
// ============================================================================
TSharedRef<SWidget> YFBuildGachaOverlay(const FYFViewCtx& Ctx)
{
	FYFUIState* St = Ctx.State;
	if (!St) return SNullWidget::NullWidget;

	TSharedRef<SOverlay> Overlay = SNew(SOverlay);

	// Full-screen invisible click-catcher to advance player close-up cleanly
	Overlay->AddSlot()
	[
		SNew(SButton)
		.ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder"))
		.ContentPadding(FMargin(0.f))
		.OnClicked(FOnClicked::CreateLambda([Ctx]()
		{
			if (Ctx.MatchMgr) Ctx.MatchMgr->AdvanceGachaShowcase();
			return FReply::Handled();
		}))
		[
			SNew(SBorder)
			.BorderImage(FYFStyle::WhiteBrush())
			.BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.f))
		]
	];

	// Minimal top-right Skip button
	Overlay->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(FMargin(0.f, 24.f, 32.f, 0.f))
	[
		SNew(SYFNeoButton)
		.Label(TEXT("跳过"))
		.Variant(EYFButtonVariant::DarkGhost)
		.MinWidth(92.f)
		.MinHeight(42.f)
		.FontSize(14)
		.ShadowOffset(2.5f)
		.OnClicked(FOnClicked::CreateLambda([Ctx]()
		{
			if (Ctx.MatchMgr) Ctx.MatchMgr->SkipGachaShowcase();
			return FReply::Handled();
		}))
	];

	// Player close-up: player 3D model is on LEFT; crisp player name text on RIGHT!
	const int32 Idx = St->GachaCloseupIdx;
	if (Idx >= 0 && St->LastGachaResults.IsValidIndex(Idx))
	{
		const FFootballPlayerCard& P = St->LastGachaResults[Idx].Player;
		const FLinearColor RarCol = YFGetStarRarityColor(P.Star);
		const FLinearColor GlowCol = YFGetStarRarityGlowColor(P.Star);

		const FString DisplayName = ResolveLocalizedPlayerName(P);
		const FString CrestRel = Ctx.GI ? Ctx.GI->ResolveClubCrestPathByName(P.ClubCN) : TEXT("crest_empty.png");
		const FSlateBrush* CrestBrush = Ctx.GetCrestBrush(CrestRel);
		if (!CrestBrush) CrestBrush = Ctx.GetCrestBrush(TEXT("crest_empty.png"));

		const int32 NamePt = (DisplayName.Len() >= 18) ? 28 : (DisplayName.Len() >= 13 ? 32 : (DisplayName.Len() >= 9 ? 36 : 42));
		const FLinearColor NameCol = FLinearColor::LerpUsingHSV(FLinearColor::White, GlowCol, 0.20f);

		TSharedRef<SVerticalBox> RightInfo = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0.f, 0.f, 0.f, 18.f)
			[
				YFMakeStarRow(P.Star, 30.f, GlowCol)
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0.f, 0.f, 0.f, 22.f)
			[
				SNew(SBox).WidthOverride(180.f).HeightOverride(4.f)
				[
					SNew(SBorder)
					.BorderImage(FYFStyle::WhiteBrush())
					.BorderBackgroundColor(GlowCol)
				]
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 22.f, 0.f)
				[
					SNew(STextBlock)
					.Text(FText::FromString(FString::Printf(TEXT("%d"), P.OVR)))
					.Font(FYFStyle::NumFont(82, true))
					.ColorAndOpacity(GlowCol)
					.ShadowOffset(FVector2D(0.f, 4.f))
					.ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.85f))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 16.f, 0.f)
				[
					YFMakePill(P.Pos, RarCol, FLinearColor::White, 16, GlowCol)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					CrestBrush
						? StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(68.f).HeightOverride(68.f)[ SNew(SImage).Image(CrestBrush) ])
						: StaticCastSharedRef<SWidget>(SNullWidget::NullWidget)
				]
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0.f, 20.f, 0.f, 0.f)
			[
				SNew(SBox).WidthOverride(360.f).HeightOverride(2.f)
				[
					SNew(SBorder)
					.BorderImage(FYFStyle::WhiteBrush())
					.BorderBackgroundColor(FYFStyle::WithAlpha(RarCol, 0.55f))
				]
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0.f, 18.f, 0.f, 0.f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(DisplayName))
				.Font(FYFStyle::Font(NamePt, true))
				.ColorAndOpacity(NameCol)
				.AutoWrapText(false)
				.ShadowOffset(FVector2D(0.f, 3.f))
				.ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.85f))
			];

		Overlay->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 88.f, 0.f))
		[
			SNew(SBox).WidthOverride(560.f)
			[
				RightInfo
			]
		];
	}

	return Overlay;
}

// ============================================================================
// Pure White Settlement Page — 4 Cards per Row (一行四个)
// ============================================================================
static TSharedRef<SWidget> MakeSettlementCard(const FYFViewCtx& Ctx, const FGachaPullResult& R)
{
	const FFootballPlayerCard& P = R.Player;
	const FLinearColor RarCol = YFGetStarRarityColor(P.Star);
	const FLinearColor GlowCol = YFGetStarRarityGlowColor(P.Star);

	const FSlateBrush* Portrait = nullptr;
	if (!P.ArtUrl.IsEmpty())
	{
		const FSlateBrush* RB = Ctx.GetRemoteBrush(P.ArtUrl);
		if (RB && RB != FYFStyle::WhiteBrush()) Portrait = RB;
	}
	if (!Portrait && !P.CardFile.IsEmpty())
	{
		const FSlateBrush* CB = Ctx.GetCardBrush(P.CardFile);
		if (CB && CB != FYFStyle::WhiteBrush()) Portrait = CB;
	}

	const FString CrestRel = Ctx.GI ? Ctx.GI->ResolveClubCrestPathByName(P.ClubCN) : TEXT("crest_empty.png");
	const FSlateBrush* CrestBrush = Ctx.GetCrestBrush(CrestRel);
	if (!CrestBrush) CrestBrush = Ctx.GetCrestBrush(TEXT("crest_empty.png"));

	TSharedRef<SWidget> MediaArea = Portrait
		? StaticCastSharedRef<SWidget>(
			SNew(SImage).Image(Portrait))
		: StaticCastSharedRef<SWidget>(
			SNew(SBorder)
			.BorderImage(FYFStyle::WhiteBrush())
			.BorderBackgroundColor(FLinearColor::LerpUsingHSV(FLinearColor(0.94f, 0.95f, 0.97f, 1.f), RarCol, 0.18f))
			.HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				CrestBrush
					? StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(108.f).HeightOverride(108.f)[ SNew(SImage).Image(CrestBrush) ])
					: StaticCastSharedRef<SWidget>(SNullWidget::NullWidget)
			]);

	const FString DisplayName = P.NameCN.IsEmpty() ? P.NameEN : P.NameCN;

	return SNew(SBox).WidthOverride(244.f).HeightOverride(368.f)
		[
			SNew(SYFNeoBox)
			.FillColor(FLinearColor::White)
			.FillAlpha(1.0f)
			.BorderColor(RarCol)
			.ShadowColor(FYFStyle::WithAlpha(RarCol, 0.36f))
			.ShadowOffset(FVector2D(4.f, 4.f))
			.CornerRadius(14.f)
			.ContentPadding(FMargin(10.f))
			.UseBlur(false)
			[
				SNew(SVerticalBox)
				// Top OVR / Pos / Club Crest strip
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(FText::FromString(FString::Printf(TEXT("%d"), P.OVR)))
						.Font(FYFStyle::NumFont(24, true))
						.ColorAndOpacity(RarCol)
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
					[
						YFMakePill(P.Pos, RarCol, FLinearColor::White, 10, RarCol)
					]
					+ SHorizontalBox::Slot().FillWidth(1.f) [ SNew(SSpacer) ]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						CrestBrush
							? StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(30.f).HeightOverride(30.f)[ SNew(SImage).Image(CrestBrush) ])
							: StaticCastSharedRef<SWidget>(SNullWidget::NullWidget)
					]
				]
				// Exact 3:4 Portrait / Crest visual window (matches 384x512 card PNGs with zero stretching!)
				+ SVerticalBox::Slot().FillHeight(1.f).HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					SNew(SBox).WidthOverride(Portrait ? 204.f : 192.f).HeightOverride(Portrait ? 272.f : 256.f)
					[
						SNew(SBorder)
						.BorderImage(FYFStyle::RoundedBrush(8.f))
						.BorderBackgroundColor(FYFStyle::WithAlpha(RarCol, 0.14f))
						.Padding(FMargin(2.f))
						[
							MediaArea
						]
					]
				]
				// Name only shown on placeholder cards lacking printed portrait art
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, Portrait ? 0.f : 8.f, 0.f, Portrait ? 0.f : 2.f)
				[
					Portrait
						? StaticCastSharedRef<SWidget>(SNullWidget::NullWidget)
						: StaticCastSharedRef<SWidget>(
							SNew(STextBlock)
							.Text(FText::FromString(DisplayName))
							.Font(FYFStyle::Font(17, true))
							.ColorAndOpacity(FLinearColor(0.08f, 0.10f, 0.16f, 1.f)))
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, Portrait ? 8.f : 2.f, 0.f, 0.f)
				[
					YFMakeStarRow(P.Star, 17.f, GlowCol)
				]
			]
		];
}

TSharedRef<SWidget> YFBuildGachaSettlementView(const FYFViewCtx& Ctx)
{
	FYFUIState* St = Ctx.State;
	if (!St) return SNullWidget::NullWidget;

	TSharedRef<SVerticalBox> RowsBox = SNew(SVerticalBox);
	const int32 Total = St->LastGachaResults.Num();
	constexpr int32 Cols = 4;

	for (int32 RowStart = 0; RowStart < Total; RowStart += Cols)
	{
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		Row->AddSlot().FillWidth(1.f) [ SNew(SSpacer) ];
		const int32 RowCount = FMath::Min(Cols, Total - RowStart);
		for (int32 c = 0; c < RowCount; ++c)
		{
			Row->AddSlot().AutoWidth().Padding(c == 0 ? 0.f : 22.f, 0.f, 0.f, 0.f)
			[
				MakeSettlementCard(Ctx, St->LastGachaResults[RowStart + c])
			];
		}
		Row->AddSlot().FillWidth(1.f) [ SNew(SSpacer) ];
		RowsBox->AddSlot().AutoHeight().Padding(0.f, RowStart == 0 ? 0.f : 28.f, 0.f, 0.f)
		[
			Row
		];
	}

	return SNew(SBorder)
		.BorderImage(FYFStyle::WhiteBrush())
		.BorderBackgroundColor(FLinearColor::White)
		.Padding(FMargin(40.f, 28.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 24.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("过江之鲫")))
					.Font(FYFStyle::Font(28, true))
					.ColorAndOpacity(FLinearColor(0.08f, 0.10f, 0.16f, 1.f))
				]
				+ SHorizontalBox::Slot().FillWidth(1.f) [ SNew(SSpacer) ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SYFNeoButton)
					.Label(TEXT("返回市场"))
					.Variant(EYFButtonVariant::Navy)
					.MinWidth(136.f)
					.MinHeight(46.f)
					.FontSize(15)
					.ShadowOffset(3.f)
					.OnClicked(FOnClicked::CreateLambda([Ctx]()
					{
						Ctx.Navigate(EYFPage::Market);
						return FReply::Handled();
					}))
				]
			]
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				SNew(SScrollBox)
				.Orientation(Orient_Vertical)
				.ScrollBarAlwaysVisible(false)
				+ SScrollBox::Slot().VAlign(VAlign_Top).Padding(FMargin(8.f, 8.f, 8.f, 24.f))
				[
					RowsBox
				]
			]
		];
}
