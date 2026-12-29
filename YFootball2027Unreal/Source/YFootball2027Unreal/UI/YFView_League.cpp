#include "UI/YFViews.h"
#include "UI/FYFStyle.h"
#include "Data/YFootballGameInstance.h"
#include "Data/FootballWeather.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Text/STextBlock.h"

static FLinearColor ZoneEdgeColor(const FString& Z)
{
	if (Z == TEXT("UCL"))         return FLinearColor::FromSRGBColor(FColor(11, 61, 145));
	if (Z == TEXT("UEL"))         return FLinearColor::FromSRGBColor(FColor(243, 111, 33));
	if (Z == TEXT("UECL"))        return FLinearColor::FromSRGBColor(FColor(0, 168, 56));
	if (Z == TEXT("ACLE"))        return FLinearColor::FromSRGBColor(FColor(168, 22, 48));
	if (Z == TEXT("ACL2"))        return FLinearColor::FromSRGBColor(FColor(25, 118, 210));
	if (Z == TEXT("REL_PLAYOFF")) return FLinearColor::FromSRGBColor(FColor(230, 150, 20));
	if (Z == TEXT("REL"))         return FYFStyle::Danger();
	if (Z == TEXT("PRO"))         return FYFStyle::Lime();
	if (Z == TEXT("PRO_PLAYOFF")) return FLinearColor::FromSRGBColor(FColor(45, 165, 110));
	return FYFStyle::WithAlpha(FYFStyle::Muted(), 0.35f);
}

static bool CompLogoNeedsDarkBg(const FString& RelCrestPath)
{
	return RelCrestPath.EndsWith(TEXT("101.png"))
		|| RelCrestPath.EndsWith(TEXT("703.png"))
		|| RelCrestPath.EndsWith(TEXT("343.png"));
}

FString YFCompBadgeToCrestPath(const FString& BadgeCode)
{
	if (BadgeCode == TEXT("UCL"))  return TEXT("leagues/901.png");
	if (BadgeCode == TEXT("UEL"))  return TEXT("leagues/902.png");
	if (BadgeCode == TEXT("UECL")) return TEXT("leagues/903.png");
	if (BadgeCode == TEXT("ACLE")) return TEXT("leagues/101.png");
	if (BadgeCode == TEXT("ACL2")) return TEXT("leagues/703.png");
	return TEXT("");
}

TSharedRef<SWidget> YFMakeCompLogoBadge(const FYFViewCtx& Ctx, const FString& RelCrestPath, float Size, const FString& FallbackLabel)
{
	const FSlateBrush* Brush = Ctx.GetCrestBrush(RelCrestPath);
	const float Corner = FMath::Max(4.f, Size * 0.18f);
	const float Pad = FMath::Max(2.f, Size * 0.08f);
	if (Brush)
	{
		const FLinearColor Bg = CompLogoNeedsDarkBg(RelCrestPath)
			? FLinearColor::FromSRGBColor(FColor(15, 23, 42))
			: FLinearColor::FromSRGBColor(FColor(246, 248, 252));
		return SNew(SBox).WidthOverride(Size).HeightOverride(Size)
			[
				SNew(SBorder)
				.BorderImage(FYFStyle::RoundedBrush(Corner))
				.BorderBackgroundColor(Bg)
				.Padding(FMargin(Pad))
				.HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					SNew(SImage).Image(Brush)
				]
			];
	}
	return SNew(SBox).WidthOverride(Size).HeightOverride(Size)
		[
			SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(Corner)).BorderBackgroundColor(FYFStyle::Navy())
			.HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Text(FText::FromString(FallbackLabel.Left(2))).Font(FYFStyle::Font(FMath::Max(8, (int32)(Size * 0.30f)), true)).ColorAndOpacity(FYFStyle::Lime())
			]
		];
}

TSharedRef<SWidget> YFMakeCompLogoPill(const FYFViewCtx& Ctx, const FString& Label, const FString& RelCrestPath, const FLinearColor& Bg, const FLinearColor& Fg, int32 FontSize, float IconSize)
{
	const FSlateBrush* Brush = Ctx.GetCrestBrush(RelCrestPath);
	if (!Brush)
	{
		return YFMakePill(Label, Bg, Fg, FontSize, FYFStyle::Navy());
	}
	const FLinearColor IconBg = CompLogoNeedsDarkBg(RelCrestPath)
		? FLinearColor::FromSRGBColor(FColor(15, 23, 42))
		: FLinearColor::FromSRGBColor(FColor(248, 250, 253));
	return SNew(SBorder)
		.BorderImage(FYFStyle::RoundedBrush(6.f))
		.BorderBackgroundColor(FYFStyle::Navy())
		.Padding(FMargin(1.5f))
		[
			SNew(SBorder)
			.BorderImage(FYFStyle::RoundedBrush(5.f))
			.BorderBackgroundColor(Bg)
			.Padding(FMargin(4.f, 2.f, 7.f, 2.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)
				[
					SNew(SBox).WidthOverride(IconSize).HeightOverride(IconSize)
					[
						SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(3.f)).BorderBackgroundColor(IconBg).Padding(FMargin(1.f))
						[
							SNew(SImage).Image(Brush)
						]
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(FText::FromString(Label)).Font(FYFStyle::Font(FontSize, true)).ColorAndOpacity(Fg)
				]
			]
		];
}

static TSharedRef<SWidget> MakeLeagueCrestIcon(const FSlateBrush* Brush, float Sz, const FString& Fallback)
{
	if (Brush)
	{
		return SNew(SBox).WidthOverride(Sz).HeightOverride(Sz) [ SNew(SImage).Image(Brush) ];
	}
	return SNew(SBox).WidthOverride(Sz).HeightOverride(Sz)
		[
			SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(5.f)).BorderBackgroundColor(FYFStyle::Navy())
			.HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Text(FText::FromString(Fallback.Left(2))).Font(FYFStyle::Font(10, true)).ColorAndOpacity(FYFStyle::Lime())
			]
		];
}

TSharedRef<SWidget> YFBuildLeagueView(const FYFViewCtx& Ctx)
{
	UYFootballGameInstance* GI = Ctx.GI;
	if (!GI) return SNullWidget::NullWidget;

	const FLeagueV2Info CurLeague = GI->GetLeagueV2ById(GI->UserLeagueId);
	const bool bIsCSL = (CurLeague.ACLEliteSpots > 0);
	const int32 UserNumId = GI->UserClubNumericId;

	TArray<FFootballClubInfo> Sorted = GI->LeagueClubs;
	Sorted.Sort([](const FFootballClubInfo& A, const FFootballClubInfo& B)
	{
		if (A.Points != B.Points) return A.Points > B.Points;
		const int32 GDA = A.GoalsFor - A.GoalsAgainst;
		const int32 GDB = B.GoalsFor - B.GoalsAgainst;
		if (GDA != GDB) return GDA > GDB;
		if (A.GoalsFor != B.GoalsFor) return A.GoalsFor > B.GoalsFor;
		if (A.OVR != B.OVR) return A.OVR > B.OVR;
		return A.Id < B.Id;
	});

	TSharedRef<SVerticalBox> Table = SNew(SVerticalBox);
	Table->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
	[
		SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(7.f)).BorderBackgroundColor(FYFStyle::Navy()).Padding(FMargin(12.f, 9.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth() [ SNew(SBox).WidthOverride(38.f) [ SNew(STextBlock).Text(FText::FromString(TEXT("#"))).Font(FYFStyle::NumFont(11, true)).ColorAndOpacity(FYFStyle::Lime()) ] ]
			+ SHorizontalBox::Slot().FillWidth(1.f) [ SNew(STextBlock).Text(FText::FromString(TEXT("俱乐部"))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FLinearColor::White) ]
			+ SHorizontalBox::Slot().AutoWidth() [ SNew(SBox).WidthOverride(42.f).HAlign(HAlign_Center) [ SNew(STextBlock).Text(FText::FromString(TEXT("赛"))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FLinearColor::White) ] ]
			+ SHorizontalBox::Slot().AutoWidth() [ SNew(SBox).WidthOverride(88.f).HAlign(HAlign_Center) [ SNew(STextBlock).Text(FText::FromString(TEXT("胜/平/负"))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FLinearColor::White) ] ]
			+ SHorizontalBox::Slot().AutoWidth() [ SNew(SBox).WidthOverride(54.f).HAlign(HAlign_Center) [ SNew(STextBlock).Text(FText::FromString(TEXT("净胜"))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FLinearColor::White) ] ]
			+ SHorizontalBox::Slot().AutoWidth() [ SNew(SBox).WidthOverride(54.f).HAlign(HAlign_Right) [ SNew(STextBlock).Text(FText::FromString(TEXT("积分"))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Lime()) ] ]
		]
	];

	for (int32 i = 0; i < Sorted.Num(); ++i)
	{
		const auto& C = Sorted[i];
		const bool bUser = (C.Id == UserNumId) || (!GI->UserClubId.IsEmpty() && C.TeamIdStr == GI->UserClubId);
		const FString ZTag = GI->GetZoneLabelForLeagueRank(CurLeague.LeagueId, i + 1);
		const FLinearColor ZoneEdge = ZoneEdgeColor(ZTag);
		const FSlateBrush* CBrush = Ctx.GetCrestBrush(C.UECrest);
		const FString CompBadgeCN = (C.CompBadge == TEXT("UCL")) ? TEXT("欧冠")
			: (C.CompBadge == TEXT("UEL")) ? TEXT("欧联")
			: (C.CompBadge == TEXT("UECL")) ? TEXT("欧协")
			: (C.CompBadge == TEXT("ACLE")) ? TEXT("亚精")
			: (C.CompBadge == TEXT("ACL2")) ? TEXT("亚二") : TEXT("");

		Table->AddSlot().AutoHeight().Padding(0.f, 2.5f)
		[
			SNew(SBorder)
			.BorderImage(FYFStyle::RoundedBrush(6.f))
			.BorderBackgroundColor(bUser ? FYFStyle::VioletSoft() : FYFStyle::WithAlpha(FYFStyle::SurfaceWhite(), 0.86f))
			.Padding(FMargin(0.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SBox).WidthOverride(6.f) [ SNew(SBorder).BorderImage(FYFStyle::WhiteBrush()).BorderBackgroundColor(ZoneEdge) ]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(FMargin(10.f, 8.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center) [ SNew(SBox).WidthOverride(32.f) [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%d"), i + 1))).Font(FYFStyle::NumFont(12, true)).ColorAndOpacity(bUser ? FYFStyle::Violet() : FYFStyle::Navy()) ] ]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f) [ MakeLeagueCrestIcon(CBrush, 28.f, C.NameCN) ]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							SNew(STextBlock).Text(FText::FromString(C.NameCN + (bUser ? TEXT(" [我]") : TEXT(""))))
							.Font(FYFStyle::Font(12, bUser)).ColorAndOpacity(FYFStyle::Ink())
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(7.f, 0.f, 0.f, 0.f)
						[
							!CompBadgeCN.IsEmpty()
								? YFMakeCompLogoPill(Ctx, CompBadgeCN, YFCompBadgeToCrestPath(C.CompBadge), ZoneEdgeColor(C.CompBadge), FLinearColor::White, 8, 14.f)
								: StaticCastSharedRef<SWidget>(SNullWidget::NullWidget)
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center) [ SNew(SBox).WidthOverride(42.f).HAlign(HAlign_Center) [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%d"), C.Played))).Font(FYFStyle::NumFont(11, false)).ColorAndOpacity(FYFStyle::Muted()) ] ]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center) [ SNew(SBox).WidthOverride(88.f).HAlign(HAlign_Center) [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%d/%d/%d"), C.Won, C.Drawn, C.Lost))).Font(FYFStyle::NumFont(11, false)).ColorAndOpacity(FYFStyle::Ink()) ] ]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center) [ SNew(SBox).WidthOverride(54.f).HAlign(HAlign_Center) [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%+d"), C.GoalsFor - C.GoalsAgainst))).Font(FYFStyle::NumFont(11, true)).ColorAndOpacity(FYFStyle::Ink()) ] ]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center) [ SNew(SBox).WidthOverride(54.f).HAlign(HAlign_Right) [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%d"), C.Points))).Font(FYFStyle::NumFont(13, true)).ColorAndOpacity(FYFStyle::Navy()) ] ]
				]
			]
		];
	}

	TSharedRef<SHorizontalBox> LegendRow = SNew(SHorizontalBox);
	if (bIsCSL)
	{
		LegendRow->AddSlot().AutoWidth().Padding(0.f, 0.f, 5.f, 0.f) [ YFMakeCompLogoPill(Ctx, TEXT("亚冠精英"), TEXT("leagues/101.png"), ZoneEdgeColor(TEXT("ACLE")), FLinearColor::White, 8, 14.f) ];
		LegendRow->AddSlot().AutoWidth().Padding(0.f, 0.f, 5.f, 0.f) [ YFMakeCompLogoPill(Ctx, TEXT("亚冠二级"), TEXT("leagues/703.png"), ZoneEdgeColor(TEXT("ACL2")), FLinearColor::White, 8, 14.f) ];
	}
	else
	{
		LegendRow->AddSlot().AutoWidth().Padding(0.f, 0.f, 5.f, 0.f) [ YFMakeCompLogoPill(Ctx, TEXT("欧冠"), TEXT("leagues/901.png"), ZoneEdgeColor(TEXT("UCL")), FLinearColor::White, 8, 14.f) ];
		LegendRow->AddSlot().AutoWidth().Padding(0.f, 0.f, 5.f, 0.f) [ YFMakeCompLogoPill(Ctx, TEXT("欧联"), TEXT("leagues/902.png"), ZoneEdgeColor(TEXT("UEL")), FLinearColor::White, 8, 14.f) ];
		LegendRow->AddSlot().AutoWidth().Padding(0.f, 0.f, 5.f, 0.f) [ YFMakeCompLogoPill(Ctx, TEXT("欧协"), TEXT("leagues/903.png"), ZoneEdgeColor(TEXT("UECL")), FLinearColor::White, 8, 14.f) ];
		if (CurLeague.bRelPlayoff)
		{
			LegendRow->AddSlot().AutoWidth().Padding(0.f, 0.f, 5.f, 0.f) [ YFMakePill(TEXT("保级附加"), ZoneEdgeColor(TEXT("REL_PLAYOFF")), FLinearColor::White, 8, FYFStyle::Navy()) ];
		}
	}
	LegendRow->AddSlot().AutoWidth() [ YFMakePill(TEXT("降级区"), FYFStyle::Danger(), FLinearColor::White, 8, FYFStyle::Danger()) ];

	// Active Cups & Continental Competitions panel
	TSharedRef<SVerticalBox> CupList = SNew(SVerticalBox);
	if (GI->ActiveUserCups.Num() == 0)
	{
		CupList->AddSlot().AutoHeight()
		[
			SNew(STextBlock).Text(FText::FromString(TEXT("暂无杯赛赛程")))
			.Font(FYFStyle::Font(11, false)).ColorAndOpacity(FYFStyle::Muted())
		];
	}
	else
	{
		for (const auto& CP : GI->ActiveUserCups)
		{
			CupList->AddSlot().AutoHeight().Padding(0.f, 3.f)
			[
				SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(7.f)).BorderBackgroundColor(FYFStyle::WithAlpha(FYFStyle::SurfaceWhite(), 0.90f)).Padding(FMargin(10.f, 8.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
					[
						YFMakeCompLogoBadge(Ctx, CP.UECrest, 38.f, CP.NameCN)
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock).Text(FText::FromString(CP.NameCN)).Font(FYFStyle::Font(12, true)).ColorAndOpacity(FYFStyle::Navy())
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%s · %d队 · %d轮"), *CP.Type, CP.TeamCount, CP.RoundsCount)))
							.Font(FYFStyle::Font(9, false)).ColorAndOpacity(FYFStyle::Muted())
						]
					]
				]
			];
		}
	}

	// Difficulty row
	TSharedRef<SHorizontalBox> DiffRow = SNew(SHorizontalBox);
	for (int32 d = 0; d < 7; ++d)
	{
		const EAIDifficulty D = (EAIDifficulty)d;
		DiffRow->AddSlot().FillWidth(1.f).Padding(2.f, 0.f)
		[
			SNew(SYFNeoButton).Label(FootballHelpers::DifficultyToCN(D)).Active(GI->SelectedDifficulty == D)
			.MinHeight(34.f).FontSize(10).ShadowOffset(1.5f).ContentPadding(FMargin(2.f, 4.f))
			.OnClicked(FOnClicked::CreateLambda([Ctx, D]() { Ctx.GI->SelectedDifficulty = D; Ctx.Refresh(); return FReply::Handled(); }))
		];
	}

	auto OpenCalendarToMatch = [Ctx](int32 DayOfSeason)
	{
		int32 Y = Ctx.GI->SeasonYear, M = 9, D = 1;
		YFWeather::DayOfSeasonToDate(Ctx.GI->SeasonYear, FMath::Clamp(DayOfSeason, 1, 365), Y, M, D);
		Ctx.State->CalendarViewYear = Y;
		Ctx.State->CalendarViewMonth = M;
		Ctx.State->bShowCalendarModal = true;
		Ctx.Refresh();
	};

	// Fixtures list with concrete season calendar dates (no R1·D1 codes!)
	TSharedRef<SVerticalBox> FixList = SNew(SVerticalBox);
	int32 FirstUpcomingDay = 5;
	bool bFoundUpcoming = false;
	for (const auto& F : GI->LeagueFixtures)
	{
		if (F.HomeClubId != UserNumId && F.AwayClubId != UserNumId) continue;
		if (!bFoundUpcoming && !F.bPlayed) { FirstUpcomingDay = F.DayOfSeason; bFoundUpcoming = true; }
		const FFootballClubInfo H = GI->GetClubById(F.HomeClubId);
		const FFootballClubInfo A = GI->GetClubById(F.AwayClubId);
		const FString Score = F.bPlayed ? FString::Printf(TEXT("%d : %d"), F.HomeGoals, F.AwayGoals) : TEXT("VS");
		const FString DateCN = GI->FormatSeasonDateCN(F.DayOfSeason);
		const int32 FixDay = F.DayOfSeason;
		FixList->AddSlot().AutoHeight().Padding(0.f, 2.5f)
		[
			SNew(SButton)
			.ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder"))
			.ContentPadding(FMargin(0.f))
			.OnClicked(FOnClicked::CreateLambda([OpenCalendarToMatch, FixDay]() { OpenCalendarToMatch(FixDay); return FReply::Handled(); }))
			[
				SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(6.f))
				.BorderBackgroundColor(F.Round == GI->CurrentRoundIndex + 1 ? FYFStyle::VioletSoft() : FYFStyle::WithAlpha(FYFStyle::SurfaceWhite(), 0.86f))
				.Padding(FMargin(10.f, 8.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SBox).WidthOverride(82.f)
						[
							SNew(STextBlock).Text(FText::FromString(DateCN)).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Violet())
						]
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Right).VAlign(VAlign_Center)
					[
						SNew(STextBlock).Text(FText::FromString(H.NameCN)).Font(FYFStyle::Font(11, F.HomeClubId == UserNumId)).ColorAndOpacity(FYFStyle::Ink())
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f) [ MakeLeagueCrestIcon(Ctx.GetCrestBrush(H.UECrest), 26.f, H.NameCN) ]
					+ SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f).VAlign(VAlign_Center) [ YFMakePill(Score, F.bPlayed ? FYFStyle::Navy() : FYFStyle::Lime(), F.bPlayed ? FLinearColor::White : FYFStyle::Ink(), 9, FYFStyle::Navy()) ]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f) [ MakeLeagueCrestIcon(Ctx.GetCrestBrush(A.UECrest), 26.f, A.NameCN) ]
					+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Left).VAlign(VAlign_Center)
					[
						SNew(STextBlock).Text(FText::FromString(A.NameCN)).Font(FYFStyle::Font(11, F.AwayClubId == UserNumId)).ColorAndOpacity(FYFStyle::Ink())
					]
				]
			]
		];
	}

	const FFootballClubInfo Opp = GI->GetClubById(GI->NextOpponent());

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
		[
			SNew(SYFNeoBox).FillColor(FYFStyle::NavyDeep()).FillAlpha(0.92f).BorderColor(FYFStyle::Navy()).ShadowColor(FYFStyle::Violet()).ContentPadding(FMargin(18.f, 14.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 16.f, 0.f)
				[
					YFMakeCompLogoBadge(Ctx, CurLeague.UECrest, 68.f, CurLeague.ShortCN)
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%s · %s · 2026/27"), *CurLeague.NameEN.ToUpper(), *GI->UserClubNameCN)))
						.Font(FYFStyle::Font(10, true)).ColorAndOpacity(FYFStyle::Lime())
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f, 0.f, 0.f)
					[
						SNew(STextBlock).Text(FText::FromString(CurLeague.NameCN))
						.Font(FYFStyle::Font(21, true)).ColorAndOpacity(FLinearColor::White)
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, GI->bClubLocked ? 52.f : 10.f, 0.f)
				[
					SNew(SYFNeoButton).Label(TEXT("赛季日历")).HasIcon(true).Icon(EYFIcon::Calendar).Variant(EYFButtonVariant::Lime).MinHeight(38.f).FontSize(11)
					.OnClicked(FOnClicked::CreateLambda([OpenCalendarToMatch, FirstUpcomingDay]() { OpenCalendarToMatch(FirstUpcomingDay); return FReply::Handled(); }))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, GI->bClubLocked ? 0.f : 52.f, 0.f)
				[
					!GI->bClubLocked
						? StaticCastSharedRef<SWidget>(SNew(SYFNeoButton).Label(TEXT("选择俱乐部")).Variant(EYFButtonVariant::Navy).MinHeight(38.f).FontSize(11)
							.OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->bShowClubPickerModal = true; Ctx.Refresh(); return FReply::Handled(); })))
						: StaticCastSharedRef<SWidget>(SNullWidget::NullWidget)
				]
			]
		]
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.55f).Padding(0.f, 0.f, 12.f, 0.f)
			[
				SNew(SYFNeoBox).FillColor(FYFStyle::BgCream()).FillAlpha(FYFStyle::AlphaMid).ContentPadding(FMargin(14.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center) [ SNew(STextBlock).Text(FText::FromString(TEXT("积分榜"))).Font(FYFStyle::Font(14, true)).ColorAndOpacity(FYFStyle::Navy()) ]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center) [ LegendRow ]
					]
					+ SVerticalBox::Slot().FillHeight(1.f) [ SNew(SScrollBox) + SScrollBox::Slot() [ Table ] ]
				]
			]
			+ SHorizontalBox::Slot().FillWidth(0.45f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
				[
					SNew(SYFNeoBox).FillColor(FYFStyle::NavyDeep()).FillAlpha(0.90f).BorderColor(FYFStyle::Violet()).ShadowColor(FYFStyle::Navy()).ContentPadding(FMargin(14.f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
							[
								MakeLeagueCrestIcon(Ctx.GetCrestBrush(Opp.UECrest), 34.f, Opp.NameCN)
							]
							+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
							[
								SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("下一场对决 · %s · OVR %d"), *Opp.NameCN, Opp.OVR))).Font(FYFStyle::Font(14, true)).ColorAndOpacity(FYFStyle::Lime())
							]
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 10.f) [ DiffRow ]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 4.f, 0.f)
							[
								SNew(SYFNeoButton).Label(TEXT("3D 人机对战")).Enabled(GI->IsMatchDayToday()).HasIcon(true).Icon(EYFIcon::Play).Variant(EYFButtonVariant::Lime).MinHeight(40.f).FontSize(11)
								.OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.StartMatch(true); return FReply::Handled(); }))
							]
							+ SHorizontalBox::Slot().AutoWidth().Padding(2.f, 0.f)
							[
								SNew(SYFNeoButton).Label(TEXT("观战")).Enabled(GI->IsMatchDayToday()).Variant(EYFButtonVariant::DarkGhost).MinHeight(40.f).FontSize(11)
								.OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.StartMatch(false); return FReply::Handled(); }))
							]
							+ SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f, 0.f, 0.f)
							[
								SNew(SYFNeoButton).Label(TEXT("快模")).Enabled(GI->IsMatchDayToday()).Variant(EYFButtonVariant::Violet).MinHeight(40.f).FontSize(11)
								.OnClicked(FOnClicked::CreateLambda([Ctx]()
								{
									auto R = Ctx.GI->RunQuickSimMatch();
									Ctx.Toast(FString::Printf(TEXT("完赛 %d - %d vs %s"), R.HomeGoals, R.AwayGoals, *R.OpponentNameCN));
									Ctx.Refresh();
									return FReply::Handled();
								}))
							]
						]
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
				[
					SNew(SYFNeoBox).FillColor(FYFStyle::BgCream()).FillAlpha(FYFStyle::AlphaMid).ContentPadding(FMargin(14.f, 10.f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
						[
							SNew(STextBlock).Text(FText::FromString(TEXT("杯赛与洲际赛事")))
							.Font(FYFStyle::Font(13, true)).ColorAndOpacity(FYFStyle::Navy())
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(SBox).MaxDesiredHeight(185.f)
							[
								SNew(SScrollBox)
								+ SScrollBox::Slot() [ CupList ]
							]
						]
					]
				]
				+ SVerticalBox::Slot().FillHeight(1.f)
				[
					SNew(SYFNeoBox).FillColor(FYFStyle::BgCream()).FillAlpha(FYFStyle::AlphaOuter).ContentPadding(FMargin(14.f, 10.f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
								[
									YFMakeCompLogoBadge(Ctx, CurLeague.UECrest, 24.f, CurLeague.ShortCN)
								]
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
								[
									SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%s赛程"), *CurLeague.ShortCN))).Font(FYFStyle::Font(13, true)).ColorAndOpacity(FYFStyle::Navy())
								]
							]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
							[
								SNew(SYFNeoButton).Label(TEXT("展开月历")).HasIcon(true).Icon(EYFIcon::Calendar).Variant(EYFButtonVariant::Navy).MinHeight(30.f).FontSize(10).ShadowOffset(1.5f)
								.OnClicked(FOnClicked::CreateLambda([OpenCalendarToMatch, FirstUpcomingDay]() { OpenCalendarToMatch(FirstUpcomingDay); return FReply::Handled(); }))
							]
						]
						+ SVerticalBox::Slot().FillHeight(1.f) [ SNew(SScrollBox) + SScrollBox::Slot() [ FixList ] ]
					]
				]
			]
		];
}
