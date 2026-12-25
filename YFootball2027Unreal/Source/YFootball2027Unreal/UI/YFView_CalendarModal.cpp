#include "UI/YFViews.h"
#include "UI/FYFStyle.h"
#include "Data/YFootballGameInstance.h"
#include "Data/FootballWeather.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Text/STextBlock.h"

static FString CalCompShort(const FString& CompId, const FString& Fallback)
{
	if (CompId == TEXT("901")) return TEXT("欧冠");
	if (CompId == TEXT("902")) return TEXT("欧联");
	if (CompId == TEXT("903")) return TEXT("欧协");
	if (CompId == TEXT("904")) return TEXT("欧超");
	if (CompId == TEXT("101")) return TEXT("亚精");
	if (CompId == TEXT("703")) return TEXT("亚二");
	if (CompId == TEXT("911")) return TEXT("足总");
	if (CompId == TEXT("912")) return TEXT("联杯");
	if (CompId == TEXT("913")) return TEXT("社区盾");
	if (CompId == TEXT("921")) return TEXT("国王");
	if (CompId == TEXT("922")) return TEXT("西超");
	if (CompId == TEXT("931")) return TEXT("德国杯");
	if (CompId == TEXT("932")) return TEXT("德超");
	if (CompId == TEXT("941")) return TEXT("法国杯");
	if (CompId == TEXT("942")) return TEXT("法超");
	if (CompId == TEXT("951")) return TEXT("意杯");
	if (CompId == TEXT("952")) return TEXT("意超");
	if (CompId == TEXT("961")) return TEXT("足协杯");
	if (CompId == TEXT("962")) return TEXT("中超杯");
	return Fallback.Left(3);
}

static FLinearColor CalCompColor(const FString& CompId)
{
	if (CompId == TEXT("901")) return FLinearColor::FromSRGBColor(FColor(14, 42, 110));
	if (CompId == TEXT("902")) return FLinearColor::FromSRGBColor(FColor(218, 92, 18));
	if (CompId == TEXT("903")) return FLinearColor::FromSRGBColor(FColor(0, 148, 42));
	if (CompId == TEXT("101")) return FLinearColor::FromSRGBColor(FColor(156, 22, 46));
	if (CompId == TEXT("703")) return FLinearColor::FromSRGBColor(FColor(24, 112, 192));
	return FLinearColor::FromSRGBColor(FColor(24, 128, 122));
}

static TSharedRef<SWidget> MakeCalCrest(const FSlateBrush* Brush, float Sz, const FString& Fallback)
{
	if (Brush)
	{
		return SNew(SBox).WidthOverride(Sz).HeightOverride(Sz) [ SNew(SImage).Image(Brush) ];
	}
	return SNew(SBox).WidthOverride(Sz).HeightOverride(Sz)
		[
			SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(4.f)).BorderBackgroundColor(FYFStyle::Navy())
			.HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Text(FText::FromString(Fallback.Left(1))).Font(FYFStyle::Font(10, true)).ColorAndOpacity(FYFStyle::Lime())
			]
		];
}

TSharedRef<SWidget> YFBuildCalendarModal(const FYFViewCtx& Ctx)
{
	UYFootballGameInstance* GI = Ctx.GI;
	FYFUIState* St = Ctx.State;
	if (!GI || !St) return SNullWidget::NullWidget;

	const FCalendarDateInfo Today = GI->GetDateInfo(0);
	if (St->CalendarViewYear == 0 || St->CalendarViewMonth == 0)
	{
		St->CalendarViewYear = Today.Year;
		St->CalendarViewMonth = Today.Month;
	}
	const int32 CurOrder = YFWeather::GetMonthOrderInSeason(GI->SeasonYear, St->CalendarViewYear, St->CalendarViewMonth);
	const ESeasonType ViewSeason = YFWeather::GetSeasonForMonth(St->CalendarViewMonth);
	const TArray<FCalendarDateInfo> Days = GI->GetMonthCalendar(St->CalendarViewYear, St->CalendarViewMonth);
	const int32 FirstWeekday = Days.Num() > 0 ? Days[0].Weekday : 0;
	const int32 UserNumId = GI->UserClubNumericId;
	const FLeagueV2Info CurLeague = GI->GetLeagueV2ById(GI->UserLeagueId);

	TSharedRef<SVerticalBox> Grid = SNew(SVerticalBox);
	static const TCHAR* WeekCN[7] = { TEXT("星期一"), TEXT("星期二"), TEXT("星期三"), TEXT("星期四"), TEXT("星期五"), TEXT("星期六"), TEXT("星期日") };
	TSharedRef<SHorizontalBox> WRow = SNew(SHorizontalBox);
	for (int32 i = 0; i < 7; ++i)
	{
		WRow->AddSlot().FillWidth(1.f).Padding(3.f)
		[
			SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(6.f)).BorderBackgroundColor(FYFStyle::Navy())
			.Padding(FMargin(0.f, 8.f)).HAlign(HAlign_Center)
			[
				SNew(STextBlock).Text(FText::FromString(WeekCN[i])).Font(FYFStyle::Font(12, true)).ColorAndOpacity(FYFStyle::Lime())
			]
		];
	}
	Grid->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f) [ WRow ];

	int32 Cell = 0;
	const int32 TotalCells = ((FirstWeekday + Days.Num() + 6) / 7) * 7;
	for (int32 r = 0; r < TotalCells / 7; ++r)
	{
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		for (int32 c = 0; c < 7; ++c, ++Cell)
		{
			const int32 DayIdx = Cell - FirstWeekday;
			if (DayIdx < 0 || DayIdx >= Days.Num())
			{
				Row->AddSlot().FillWidth(1.f).Padding(3.f)
				[
					SNew(SBox).HeightOverride(112.f)
					[
						SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(8.f)).BorderBackgroundColor(FYFStyle::WithAlpha(FYFStyle::NavyDeep(), 0.08f))
					]
				];
				continue;
			}
			const FCalendarDateInfo& D = Days[DayIdx];

			// Collect matches on this exact day
			TArray<FLeagueFixture> DayLeague;
			for (const auto& F : GI->LeagueFixtures)
			{
				if (F.DayOfSeason == D.DayOfSeason && (F.HomeClubId == UserNumId || F.AwayClubId == UserNumId))
				{
					DayLeague.Add(F);
				}
			}
			const TArray<FCupCalendarFixture> DayCups = GI->GetCupFixturesForDay(D.DayOfSeason);
			const bool bHasMatch = (DayLeague.Num() > 0 || DayCups.Num() > 0);

			const FLinearColor CellBg = D.bIsToday
				? FLinearColor::FromSRGBColor(FColor(224, 248, 174))
				: (bHasMatch ? FLinearColor::FromSRGBColor(FColor(238, 234, 255)) : FYFStyle::SurfaceWhite());
			const FLinearColor CellBorder = D.bIsToday
				? FYFStyle::Navy()
				: (bHasMatch ? FYFStyle::Violet() : FYFStyle::WithAlpha(FYFStyle::Navy(), 0.16f));

			TSharedRef<SVerticalBox> EventsBox = SNew(SVerticalBox);
			for (const auto& LF : DayLeague)
			{
				const bool bHome = (LF.HomeClubId == UserNumId);
				const int32 OppId = bHome ? LF.AwayClubId : LF.HomeClubId;
				const FFootballClubInfo Opp = GI->GetClubById(OppId);
				const FString ScoreStr = LF.bPlayed
					? FString::Printf(TEXT("%d:%d"), bHome ? LF.HomeGoals : LF.AwayGoals, bHome ? LF.AwayGoals : LF.HomeGoals)
					: (bHome ? TEXT("主") : TEXT("客"));
				EventsBox->AddSlot().AutoHeight().Padding(0.f, 2.f)
				[
					SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(5.f)).BorderBackgroundColor(FYFStyle::Navy()).Padding(FMargin(5.f, 4.f))
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 5.f, 0.f)
						[
							MakeCalCrest(Ctx.GetCrestBrush(Opp.UECrest), 24.f, Opp.NameCN)
						]
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()
							[
								SNew(STextBlock).Text(FText::FromString(Opp.NameCN))
								.Font(FYFStyle::Font(9, true)).ColorAndOpacity(FLinearColor::White)
							]
							+ SVerticalBox::Slot().AutoHeight()
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)
								[
									YFMakeCompLogoBadge(Ctx, CurLeague.UECrest, 13.f, CurLeague.ShortCN)
								]
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
								[
									SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%s · %s"), *CurLeague.ShortCN, *ScoreStr)))
									.Font(FYFStyle::Font(8, true)).ColorAndOpacity(FYFStyle::Lime())
								]
							]
						]
					]
				];
			}
			for (const auto& CF : DayCups)
			{
				const FString CompShort = CalCompShort(CF.CompId, CF.CompNameCN);
				EventsBox->AddSlot().AutoHeight().Padding(0.f, 2.f)
				[
					SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(5.f)).BorderBackgroundColor(CalCompColor(CF.CompId)).Padding(FMargin(5.f, 4.f))
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 5.f, 0.f)
						[
							MakeCalCrest(Ctx.GetCrestBrush(!CF.OpponentCrest.IsEmpty() ? CF.OpponentCrest : CF.CompCrest), 22.f, CompShort)
						]
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()
							[
								SNew(STextBlock).Text(FText::FromString(CF.OpponentLabel))
								.Font(FYFStyle::Font(9, true)).ColorAndOpacity(FLinearColor::White)
							]
							+ SVerticalBox::Slot().AutoHeight()
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)
								[
									YFMakeCompLogoBadge(Ctx, CF.CompCrest, 13.f, CompShort)
								]
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
								[
									SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%s · %s"), *CompShort, CF.bIsHome ? TEXT("主") : TEXT("客"))))
									.Font(FYFStyle::Font(8, true)).ColorAndOpacity(FLinearColor::FromSRGBColor(FColor(255, 240, 180)))
								]
							]
						]
					]
				];
			}

			Row->AddSlot().FillWidth(1.f).Padding(3.f)
			[
				SNew(SBox).HeightOverride(112.f)
				[
					SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(8.f)).BorderBackgroundColor(CellBorder).Padding(FMargin(bHasMatch || D.bIsToday ? 2.f : 1.f))
					[
						SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(6.5f)).BorderBackgroundColor(CellBg).Padding(FMargin(7.f, 5.f))
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
								[
									SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%d"), D.Day)))
									.Font(FYFStyle::Font(16, true)).ColorAndOpacity(FYFStyle::Navy())
								]
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
								[
									D.bIsToday
										? StaticCastSharedRef<SWidget>(YFMakePill(TEXT("今天"), FYFStyle::Navy(), FYFStyle::Lime(), 8, FYFStyle::Navy()))
										: StaticCastSharedRef<SWidget>(SNullWidget::NullWidget)
								]
							]
							+ SVerticalBox::Slot().FillHeight(1.f).Padding(0.f, 3.f, 0.f, 0.f)
							[
								EventsBox
							]
						]
					]
				]
			];
		}
		Grid->AddSlot().AutoHeight().Padding(0.f, 1.f) [ Row ];
	}

	return SNew(SBorder)
		.BorderImage(FYFStyle::WhiteBrush())
		.BorderBackgroundColor(FYFStyle::WithAlpha(FYFStyle::NavyDeep(), 0.72f))
		.HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(1320.f).HeightOverride(810.f)
			[
				SNew(SYFNeoBox)
				.FillColor(FYFStyle::BgCream()).FillAlpha(0.98f)
				.BorderColor(FYFStyle::Navy()).ShadowColor(FYFStyle::Violet())
				.ShadowOffset(FVector2D(6.f, 6.f)).CornerRadius(14.f)
				.BlurStrength(18.f).ContentPadding(FMargin(22.f, 18.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
						[
							SNew(SYFNeoButton).Label(TEXT("")).HasIcon(true).Icon(EYFIcon::ArrowLeft).MinWidth(42.f).MinHeight(38.f).ShadowOffset(2.f)
							.Enabled(CurOrder > 0)
							.OnClicked(FOnClicked::CreateLambda([Ctx, CurOrder]()
							{
								YFWeather::GetSeasonMonthByOrder(Ctx.GI->SeasonYear, FMath::Max(0, CurOrder - 1), Ctx.State->CalendarViewYear, Ctx.State->CalendarViewMonth);
								Ctx.Refresh();
								return FReply::Handled();
							}))
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 12.f, 0.f)
						[
							SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%04d年 %02d月"), St->CalendarViewYear, St->CalendarViewMonth)))
							.Font(FYFStyle::Font(22, true)).ColorAndOpacity(FYFStyle::Navy())
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 12.f, 0.f)
						[
							SNew(SYFNeoButton).Label(TEXT("")).HasIcon(true).Icon(EYFIcon::ArrowRight).MinWidth(42.f).MinHeight(38.f).ShadowOffset(2.f)
							.Enabled(CurOrder < 11)
							.OnClicked(FOnClicked::CreateLambda([Ctx, CurOrder]()
							{
								YFWeather::GetSeasonMonthByOrder(Ctx.GI->SeasonYear, FMath::Min(11, CurOrder + 1), Ctx.State->CalendarViewYear, Ctx.State->CalendarViewMonth);
								Ctx.Refresh();
								return FReply::Handled();
							}))
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
						[
							YFMakePill(YFWeather::SeasonToCN(ViewSeason), FYFStyle::Violet(), FLinearColor::White, 11, FYFStyle::Navy())
						]
						+ SHorizontalBox::Slot().FillWidth(1.f) [ SNew(SSpacer) ]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4.f, 0.f) [ YFMakePill(TEXT("今天"), FYFStyle::Lime(), FYFStyle::Ink(), 10, FYFStyle::Navy()) ]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4.f, 0.f) [ YFMakeCompLogoPill(Ctx, CurLeague.ShortCN.IsEmpty() ? TEXT("联赛") : CurLeague.ShortCN, CurLeague.UECrest, FYFStyle::Navy(), FYFStyle::Lime(), 10, 16.f) ]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4.f, 0.f, 14.f, 0.f) [ YFMakePill(TEXT("杯赛"), FLinearColor::FromSRGBColor(FColor(156, 22, 46)), FLinearColor::White, 10, FYFStyle::Navy()) ]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							SNew(SYFNeoButton).Label(TEXT("关闭")).Variant(EYFButtonVariant::Cream).MinHeight(38.f).FontSize(12).ShadowOffset(2.f)
							.OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->bShowCalendarModal = false; Ctx.Refresh(); return FReply::Handled(); }))
						]
					]
					+ SVerticalBox::Slot().FillHeight(1.f)
					[
						SNew(SScrollBox)
						+ SScrollBox::Slot() [ Grid ]
					]
				]
			]
		];
}
