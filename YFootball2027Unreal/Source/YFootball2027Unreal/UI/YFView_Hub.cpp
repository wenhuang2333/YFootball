#include "UI/YFViews.h"
#include "UI/FYFStyle.h"
#include "Data/YFootballGameInstance.h"
#include "Data/FootballTactics.h"
#include "Data/FootballVenues.h"
#include "Data/FootballWeather.h"
#include "Data/FootballTeamSpirit.h"
#include "Match3D/FootballMatchManager.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SButton.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "UI/SaveBrowser.inl"

namespace
{
	EYFIcon WeatherToIcon(ESeasonWeather W)
	{
		switch (W)
		{
		case ESeasonWeather::Sunny:    return EYFIcon::Sun;
		case ESeasonWeather::Overcast: return EYFIcon::Cloud;
		case ESeasonWeather::Rain:     return EYFIcon::Rain;
		case ESeasonWeather::Snow:     return EYFIcon::Snow;
		default: return EYFIcon::Sun;
		}
	}

	FLinearColor WeatherColor(ESeasonWeather W)
	{
		switch (W)
		{
		case ESeasonWeather::Sunny:    return FYFStyle::Gold();
		case ESeasonWeather::Overcast: return FLinearColor::FromSRGBColor(FColor(0x94, 0xa3, 0xb8));
		case ESeasonWeather::Rain:     return FLinearColor::FromSRGBColor(FColor(0x38, 0xbd, 0xf8));
		case ESeasonWeather::Snow:     return FLinearColor::FromSRGBColor(FColor(0xe2, 0xe8, 0xf0));
		default: return FYFStyle::Gold();
		}
	}

	/** Full-bleed aspect-preserving Bento cover image card with Neo-Brutalist border & offset shadow */
	TSharedRef<SWidget> MakeBentoCoverTile(
		const FSlateBrush* CoverBrush,
		const FString& Kicker,
		const FString& Title,
		const FString& Badge,
		const FLinearColor& Accent,
		FOnClicked OnClick,
		TSharedPtr<SWidget> ExtraBottom = nullptr,
		float BorderWidth = 2.5f)
	{
		TSharedRef<SVerticalBox> OverlayCol = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					Kicker.IsEmpty()
						? StaticCastSharedRef<SWidget>(SNullWidget::NullWidget)
						: StaticCastSharedRef<SWidget>(SNew(STextBlock).Text(FText::FromString(Kicker)).Font(FYFStyle::Font(9, true)).ColorAndOpacity(Accent))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					Badge.IsEmpty()
						? StaticCastSharedRef<SWidget>(SNullWidget::NullWidget)
						: YFMakePill(Badge, Accent, (Accent == FYFStyle::Lime() || Accent == FYFStyle::Gold() || Accent == FYFStyle::Pink()) ? FYFStyle::Ink() : FLinearColor::White, 9, FYFStyle::NavyDeep())
				]
			]
			+ SVerticalBox::Slot().FillHeight(1.f) [ SNew(SSpacer) ]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Text(FText::FromString(Title)).Font(FYFStyle::Font(17, true)).ColorAndOpacity(FLinearColor::White)
			];

		if (ExtraBottom.IsValid())
		{
			OverlayCol->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f) [ ExtraBottom.ToSharedRef() ];
		}

		TSharedRef<SWidget> Inner = SNew(SYFNeoBox)
			.FillColor(FYFStyle::NavyDeep())
			.FillAlpha(0.95f)
			.BorderColor(FYFStyle::Ink())
			.ShadowColor(Accent)
			.BorderWidth(BorderWidth)
			.ShadowOffset(FVector2D(4.f, 4.f))
			.CornerRadius(10.f)
			.ContentPadding(0.f)
			.UseBlur(false)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()
				[
					CoverBrush
						? StaticCastSharedRef<SWidget>(
							SNew(SBox).Clipping(EWidgetClipping::ClipToBounds)
							[
								SNew(SScaleBox).Stretch(EStretch::ScaleToFill)
								[
									SNew(SImage).Image(CoverBrush).ColorAndOpacity(FLinearColor::White)
								]
							])
						: StaticCastSharedRef<SWidget>(SNew(SBorder).BorderImage(FYFStyle::WhiteBrush()).BorderBackgroundColor(FYFStyle::Navy()))
				]
				// Crisp vignette guarantees white text pops sharply over artwork
				+ SOverlay::Slot()
				[
					SNew(SBorder).BorderImage(FYFStyle::WhiteBrush()).BorderBackgroundColor(FYFStyle::WithAlpha(FYFStyle::NavyDeep(), 0.42f))
				]
				+ SOverlay::Slot().Padding(FMargin(12.f, 10.f))
				[
					OverlayCol
				]
			];

		if (!OnClick.IsBound()) return Inner;
		return SNew(SButton)
			.ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder"))
			.ContentPadding(0.f)
			.OnClicked(OnClick)
			[ Inner ];
	}

	FLinearColor SpiritToneColor(ESpiritTone Tone)
	{
		switch (Tone)
		{
		case ESpiritTone::Positive: return FYFStyle::Ok();
		case ESpiritTone::Negative: return FYFStyle::Danger();
		case ESpiritTone::Mixed:
		default: return FYFStyle::Gold();
		}
	}

	/** Weather Announcement Modal shown AFTER advancing to the next day (timestamp-rolled weather) */
	TSharedRef<SWidget> BuildWeatherAnnouncementModal(const FYFViewCtx& Ctx)
	{
		UYFootballGameInstance* GI = Ctx.GI;
		const FCalendarDateInfo D = GI->GetDateInfo(0);
		const FLinearColor WCol = WeatherColor(D.Weather);
		const FString WeatherName = YFWeather::WeatherToCN(D.Weather) + TEXT("天");
		return SNew(SBorder)
			.BorderImage(FYFStyle::WhiteBrush())
			.BorderBackgroundColor(FYFStyle::WithAlpha(FYFStyle::NavyDeep(), 0.64f))
			.HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(380.f)
				[
					SNew(SYFNeoBox)
					.FillColor(FYFStyle::NavyDeep()).FillAlpha(0.96f)
					.BorderColor(FYFStyle::Lime()).ShadowColor(FYFStyle::Violet())
					.ShadowOffset(FVector2D(6.f, 6.f)).CornerRadius(12.f)
					.BlurStrength(16.f).ContentPadding(FMargin(24.f, 20.f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 8.f)
						[
							YFMakePill(FString::Printf(TEXT("今日天气 · %s"), *YFWeather::SeasonToCN(D.Season)), FYFStyle::Violet(), FLinearColor::White, 10, FYFStyle::Lime())
						]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 14.f)
						[
							SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%04d年%02d月%02d日 · 第%d天"), D.Year, D.Month, D.Day, D.DayOfSeason)))
							.Font(FYFStyle::Font(13, true)).ColorAndOpacity(FYFStyle::Lavender())
						]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 12.f)
						[
							SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(14.f))
							.BorderBackgroundColor(FYFStyle::WithAlpha(FYFStyle::NavySoft(), 0.90f))
							.Padding(FMargin(26.f, 18.f))
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 14.f, 0.f)
								[ SNew(SYFVectorIcon).Icon(WeatherToIcon(D.Weather)).Color(WCol).Size(46.f) ]
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
								[ SNew(STextBlock).Text(FText::FromString(WeatherName)).Font(FYFStyle::Font(30, true)).ColorAndOpacity(FLinearColor::White) ]
							]
						]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 16.f)
						[
							D.bIsMatchDay
								? YFMakePill(D.RoundNumber > 0 ? FString::Printf(TEXT("第 %d 轮比赛日"), D.RoundNumber) : TEXT("比赛日"), FYFStyle::Lime(), FYFStyle::Ink(), 10, FYFStyle::Navy())
								: StaticCastSharedRef<SWidget>(SNullWidget::NullWidget)
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(SYFNeoButton).Label(TEXT("确定")).HasIcon(true).Icon(EYFIcon::Check)
							.Variant(EYFButtonVariant::Lime).MinHeight(38.f).FontSize(12)
							.OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->bShowWeatherModal = false; Ctx.Refresh(); return FReply::Handled(); }))
						]
					]
				]
			];
	}

	TSharedRef<SWidget> MakeClubStatCell(const FString& Label, const FString& Value, const FLinearColor& ValueCol)
	{
		return SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(7.f))
			.BorderBackgroundColor(FYFStyle::WithAlpha(FYFStyle::SurfaceWhite(), 0.94f))
			.Padding(FMargin(11.f, 8.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(FText::FromString(Label)).Font(FYFStyle::Font(9, true)).ColorAndOpacity(FYFStyle::Muted()) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f) [ SNew(STextBlock).Text(FText::FromString(Value)).Font(FYFStyle::Font(14, true)).ColorAndOpacity(ValueCol) ]
			];
	}

	/** Club Profile & Team Spirit Modal (doc/球队精神.txt): Team Spirits directly below Club Crest + lifetime stats */
	TSharedRef<SWidget> BuildClubProfileModal(const FYFViewCtx& Ctx)
	{
		UYFootballGameInstance* GI = Ctx.GI;
		const FSlateBrush* CrestBrush = Ctx.GetCrestBrush(GI->UserCrest());
		const int32 Rank = GI->GetUserLeagueRank();

		// Active spirits list directly below crest
		TSharedRef<SVerticalBox> ActiveBox = SNew(SVerticalBox);
		if (GI->ClubSpiritState.ActiveSpirits.Num() == 0)
		{
			ActiveBox->AddSlot().AutoHeight().Padding(0.f, 4.f)
			[
				SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("暂无激活 · 连胜 %d · 连败 %d"), GI->ClubSpiritState.WinStreak, GI->ClubSpiritState.LossStreak)))
				.Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Lavender())
			];
		}
		else
		{
			for (const auto& A : GI->ClubSpiritState.ActiveSpirits)
			{
				const FTeamSpiritDef* Def = YFTeamSpirit::FindSpiritDef(A.SpiritId);
				if (!Def) continue;
				const FLinearColor TCol = SpiritToneColor(Def->Tone);
				const TArray<FString> Effects = YFTeamSpirit::FormatEffectPills(*Def);
				TSharedRef<SHorizontalBox> EffRow = SNew(SHorizontalBox);
                if (Def->Category==TEXT("赞助"))
                {
                    EffRow->AddSlot().FillWidth(1.f)
                        [SNew(STextBlock).Text(FText::FromString(Def->AcquireHint)).AutoWrapText(true)
                         .Font(FYFStyle::Font(10,true)).ColorAndOpacity(FYFStyle::Lavender())];
                }
                else for (int32 i = 0; i < Effects.Num() && i < 6; ++i)
				{
					const bool bNeg = Effects[i].Contains(TEXT("-")) || Effects[i].Contains(TEXT("−"));
					EffRow->AddSlot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)
					[
						YFMakePill(Effects[i], bNeg ? FYFStyle::DangerSoft() : FYFStyle::OkSoft(), bNeg ? FYFStyle::Danger() : FYFStyle::Ok(), 9, bNeg ? FYFStyle::Danger() : FYFStyle::Ok())
					];
				}
				ActiveBox->AddSlot().AutoHeight().Padding(0.f, 3.f)
				[
					SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(7.f))
					.BorderBackgroundColor(FYFStyle::WithAlpha(FYFStyle::NavySoft(), 0.90f))
					.Padding(FMargin(10.f, 7.f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
							[ YFMakePill(Def->Category, TCol, FYFStyle::Ink(), 9, FYFStyle::NavyDeep()) ]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
							[ SNew(STextBlock).Text(FText::FromString(Def->NameCN)).Font(FYFStyle::Font(13, true)).ColorAndOpacity(FLinearColor::White) ]
							+ SHorizontalBox::Slot().FillWidth(1.f) [ SNew(SSpacer) ]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
							[ YFMakePill(YFTeamSpirit::FormatDurationLabel(A, *Def), FYFStyle::NavyDeep(), FYFStyle::Lime(), 9, FYFStyle::Violet()) ]
						]
						+ SVerticalBox::Slot().AutoHeight() [ EffRow ]
					]
				];
			}
		}

		// Base spirits unlock catalog
		TSharedRef<SVerticalBox> CatalogBox = SNew(SVerticalBox);
		for (const auto& Def : YFTeamSpirit::GetAllSpiritDefs())
		{
			if (Def.Category==TEXT("赞助") || YFTeamSpirit::HasSpirit(GI->ClubSpiritState, Def.Id)) continue;
			const FString EffSummary = FString::Join(YFTeamSpirit::FormatEffectPills(Def), TEXT(" · "));
			CatalogBox->AddSlot().AutoHeight().Padding(0.f, 2.f)
			[
				SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(5.f))
				.BorderBackgroundColor(FYFStyle::WithAlpha(FYFStyle::SurfaceWhite(), 0.85f))
				.Padding(FMargin(8.f, 5.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
					[ YFMakePill(Def.NameCN, FYFStyle::Lavender(), FYFStyle::Ink(), 9, FYFStyle::Navy()) ]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
					[ SNew(STextBlock).Text(FText::FromString(Def.AcquireHint)).Font(FYFStyle::Font(9, true)).ColorAndOpacity(FYFStyle::Navy()) ]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[ SNew(STextBlock).Text(FText::FromString(EffSummary)).Font(FYFStyle::Font(9)).ColorAndOpacity(FYFStyle::Muted()) ]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[ SNew(STextBlock).Text(FText::FromString(TEXT("未激活"))).Font(FYFStyle::Font(9, true)).ColorAndOpacity(FYFStyle::Muted()) ]
				]
			];
		}

		return SNew(SBorder)
			.BorderImage(FYFStyle::WhiteBrush())
			.BorderBackgroundColor(FYFStyle::WithAlpha(FYFStyle::NavyDeep(), 0.64f))
			.HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(760.f).MaxDesiredHeight(700.f)
				[
					SNew(SYFNeoBox)
					.FillColor(FYFStyle::BgCream()).FillAlpha(0.96f)
					.BorderColor(FYFStyle::Navy()).ShadowColor(FYFStyle::Violet())
					.ShadowOffset(FVector2D(6.f, 6.f)).CornerRadius(12.f)
					.BlurStrength(16.f).ContentPadding(FMargin(20.f, 16.f))
					[
						SNew(SVerticalBox)
						// Header with Crest
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 14.f, 0.f)
							[
								SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(10.f)).BorderBackgroundColor(FYFStyle::Navy()).Padding(FMargin(3.f))
								[
									CrestBrush
										? StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(60.f).HeightOverride(60.f)[ SNew(SImage).Image(CrestBrush).ColorAndOpacity(FLinearColor::White) ])
										: StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(60.f).HeightOverride(60.f).HAlign(HAlign_Center).VAlign(VAlign_Center)[ SNew(STextBlock).Text(FText::FromString(TEXT("Y"))).Font(FYFStyle::NumFont(24, true)).ColorAndOpacity(FYFStyle::Lime()) ])
								]
							]
							+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
							[
								SNew(SVerticalBox)
								+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(FText::FromString(GI->UserClubNameCN)).Font(FYFStyle::Font(20, true)).ColorAndOpacity(FYFStyle::Navy()) ]
								+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f) [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("联赛排名 #%d  ·  球场 Lv.%d · 容量 %d  ·  账号 %s"), Rank, GI->StadiumLevel, GI->GetStadiumCapacity(), *GI->Backend.LoggedInUser))).Font(FYFStyle::Font(11)).ColorAndOpacity(FYFStyle::Muted()) ]
							]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)
							[
								SNew(SYFNeoButton).Label(TEXT("关闭")).Variant(EYFButtonVariant::Cream).MinHeight(28.f).FontSize(10).ShadowOffset(1.5f)
								.OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->bShowClubProfileModal = false; Ctx.Refresh(); return FReply::Handled(); }))
							]
						]
						// Team Spirits directly below Club Crest (exact doc/球队精神.txt spec!)
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)
						[
							SNew(SYFNeoBox).FillColor(FYFStyle::NavyDeep()).FillAlpha(0.95f).BorderColor(FYFStyle::Violet()).ShadowColor(FYFStyle::Navy()).ShadowOffset(FVector2D(3.f, 3.f)).ContentPadding(FMargin(12.f, 10.f)).UseBlur(false)
							[
								SNew(SVerticalBox)
								+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
								[
									SNew(SHorizontalBox)
									+ SHorizontalBox::Slot().FillWidth(1.f) [ SNew(STextBlock).Text(FText::FromString(TEXT("当前生效的球队精神"))).Font(FYFStyle::Font(12, true)).ColorAndOpacity(FYFStyle::Lime()) ]
									+ SHorizontalBox::Slot().AutoWidth() [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("激活 %d 项"), GI->ClubSpiritState.ActiveSpirits.Num()))).Font(FYFStyle::Font(10, true)).ColorAndOpacity(FYFStyle::Lavender()) ]
								]
								+ SVerticalBox::Slot().AutoHeight() [ SNew(SBox).MaxDesiredHeight(182.f)[ SNew(SScrollBox) + SScrollBox::Slot()[ ActiveBox ] ] ]
							]
						]
						// Lifetime Club Statistics 2x4 Grid
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 4.f, 0.f) [ MakeClubStatCell(TEXT("当前财务"), FYFStyle::FormatEur(GI->BalanceEur), FYFStyle::Navy()) ]
							+ SHorizontalBox::Slot().FillWidth(1.f).Padding(4.f, 0.f) [ MakeClubStatCell(TEXT("累计已获取货币"), FYFStyle::FormatEur(GI->TotalEarnedEur), FYFStyle::Ok()) ]
							+ SHorizontalBox::Slot().FillWidth(1.f).Padding(4.f, 0.f) [ MakeClubStatCell(TEXT("累计已消费货币"), FYFStyle::FormatEur(GI->TotalSpentEur), FYFStyle::Danger()) ]
							+ SHorizontalBox::Slot().FillWidth(1.f).Padding(4.f, 0.f, 0.f, 0.f) [ MakeClubStatCell(TEXT("累计获取球员数"), FString::Printf(TEXT("%d 人"), GI->TotalPlayersAcquired), FYFStyle::Violet()) ]
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 4.f, 0.f) [ MakeClubStatCell(TEXT("当前阵容人数"), FString::Printf(TEXT("%d 人"), GI->OwnedPlayers.Num()), FYFStyle::Navy()) ]
							+ SHorizontalBox::Slot().FillWidth(1.f).Padding(4.f, 0.f) [ MakeClubStatCell(TEXT("累计战绩"), FString::Printf(TEXT("%d / %d / %d"), GI->TotalMatchesWon, GI->TotalMatchesDrawn, GI->TotalMatchesLost), FYFStyle::Navy()) ]
							+ SHorizontalBox::Slot().FillWidth(1.f).Padding(4.f, 0.f) [ MakeClubStatCell(TEXT("当前连胜 / 连败"), FString::Printf(TEXT("%d / %d"), GI->ClubSpiritState.WinStreak, GI->ClubSpiritState.LossStreak), FYFStyle::Violet()) ]
							+ SHorizontalBox::Slot().FillWidth(1.f).Padding(4.f, 0.f, 0.f, 0.f) [ MakeClubStatCell(TEXT("赛后奖金系数"), FString::Printf(TEXT("×%.2f"), YFTeamSpirit::GetMatchBonusMultiplier(GI->ClubSpiritState)), FYFStyle::Ok()) ]
						]
						// Base Team Spirit Unlock Catalog
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
						[ SNew(STextBlock).Text(FText::FromString(TEXT("未解锁条件  /  以下效果均未生效"))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Navy()) ]
						+ SVerticalBox::Slot().FillHeight(1.f) [ SNew(SScrollBox) + SScrollBox::Slot() [ CatalogBox ] ]
					]
				]
			];
	}

	/** Compact 12-month Season Calendar Overlay (NO weather shown in calendar per updated spec!) */
	TSharedRef<SWidget> BuildMonthCalendarModal(const FYFViewCtx& Ctx)
	{
		UYFootballGameInstance* GI = Ctx.GI;
		FYFUIState* St = Ctx.State;
		const FCalendarDateInfo Today = GI->GetDateInfo(0);
		if (St->CalendarViewYear == 0 || St->CalendarViewMonth == 0)
		{
			St->CalendarViewYear = Today.Year;
			St->CalendarViewMonth = Today.Month;
		}
		const int32 CurOrder = YFWeather::GetMonthOrderInSeason(GI->SeasonYear, St->CalendarViewYear, St->CalendarViewMonth);
		const ESeasonType ViewSeason = YFWeather::GetSeasonForMonth(St->CalendarViewMonth);
		const TArray<FCalendarDateInfo> Days = GI->GetMonthCalendar(St->CalendarViewYear, St->CalendarViewMonth);
		const int32 FirstWeekday = Days.Num() > 0 ? Days[0].Weekday : 0; // 0=Mon

		TSharedRef<SVerticalBox> Grid = SNew(SVerticalBox);
		// Weekday headers
		static const TCHAR* WeekCN[7] = { TEXT("一"), TEXT("二"), TEXT("三"), TEXT("四"), TEXT("五"), TEXT("六"), TEXT("日") };
		TSharedRef<SHorizontalBox> WRow = SNew(SHorizontalBox);
		for (int32 i = 0; i < 7; ++i)
		{
			WRow->AddSlot().FillWidth(1.f).Padding(2.f)
			[
				SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(4.f)).BorderBackgroundColor(FYFStyle::Navy())
				.Padding(FMargin(0.f, 4.f)).HAlign(HAlign_Center)
				[ SNew(STextBlock).Text(FText::FromString(WeekCN[i])).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Lime()) ]
			];
		}
		Grid->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f) [ WRow ];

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
					Row->AddSlot().FillWidth(1.f).Padding(2.f) [ SNew(SBox).HeightOverride(60.f) ];
					continue;
				}
				const FCalendarDateInfo& D = Days[DayIdx];
				const FLinearColor Bg = D.bIsToday
					? FYFStyle::Lime()
					: (D.bIsMatchDay ? FYFStyle::VioletSoft() : FYFStyle::WithAlpha(FYFStyle::SurfaceWhite(), 0.92f));
				const FLinearColor Txt = D.bIsToday ? FYFStyle::Ink() : FYFStyle::Navy();
				FString Sub = D.bIsMatchDay
					? (D.RoundNumber > 0 ? FString::Printf(TEXT("R%d 比赛日"), D.RoundNumber) : TEXT("比赛日"))
					: FString::Printf(TEXT("第%d天"), D.DayOfSeason);
				Row->AddSlot().FillWidth(1.f).Padding(2.f)
				[
					SNew(SBox).HeightOverride(56.f)
					[
						SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(6.f)).BorderBackgroundColor(Bg).Padding(FMargin(7.f, 5.f))
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()
							[
								SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%d"), D.Day))).Font(FYFStyle::NumFont(13, true)).ColorAndOpacity(Txt)
							]
							+ SVerticalBox::Slot().FillHeight(1.f) [ SNew(SSpacer) ]
							+ SVerticalBox::Slot().AutoHeight()
							[
								SNew(STextBlock).Text(FText::FromString(Sub)).Font(FYFStyle::Font(9, D.bIsMatchDay || D.bIsToday))
								.ColorAndOpacity(D.bIsToday ? FYFStyle::Navy() : (D.bIsMatchDay ? FYFStyle::Violet() : FYFStyle::Muted()))
							]
						]
					]
				];
			}
			Grid->AddSlot().AutoHeight() [ Row ];
		}

		return SNew(SBorder)
			.BorderImage(FYFStyle::WhiteBrush())
			.BorderBackgroundColor(FYFStyle::WithAlpha(FYFStyle::NavyDeep(), 0.62f))
			.HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(680.f)
				[
					SNew(SYFNeoBox)
					.FillColor(FYFStyle::BgCream()).FillAlpha(0.96f)
					.BorderColor(FYFStyle::Navy()).ShadowColor(FYFStyle::Violet())
					.ShadowOffset(FVector2D(6.f, 6.f)).CornerRadius(12.f)
					.BlurStrength(16.f).ContentPadding(FMargin(20.f, 16.f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
							[
								SNew(SYFNeoButton).Label(TEXT("")).HasIcon(true).Icon(EYFIcon::ArrowLeft).MinWidth(30.f).MinHeight(28.f).ShadowOffset(1.5f)
								.Enabled(CurOrder > 0)
								.OnClicked(FOnClicked::CreateLambda([Ctx, CurOrder]()
								{
									YFWeather::GetSeasonMonthByOrder(Ctx.GI->SeasonYear, FMath::Max(0, CurOrder - 1), Ctx.State->CalendarViewYear, Ctx.State->CalendarViewMonth);
									Ctx.Refresh();
									return FReply::Handled();
								}))
							]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
							[
								SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%04d年 %02d月"), St->CalendarViewYear, St->CalendarViewMonth)))
								.Font(FYFStyle::Font(18, true)).ColorAndOpacity(FYFStyle::Navy())
							]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
							[
								SNew(SYFNeoButton).Label(TEXT("")).HasIcon(true).Icon(EYFIcon::ArrowRight).MinWidth(30.f).MinHeight(28.f).ShadowOffset(1.5f)
								.Enabled(CurOrder < 11)
								.OnClicked(FOnClicked::CreateLambda([Ctx, CurOrder]()
								{
									YFWeather::GetSeasonMonthByOrder(Ctx.GI->SeasonYear, FMath::Min(11, CurOrder + 1), Ctx.State->CalendarViewYear, Ctx.State->CalendarViewMonth);
									Ctx.Refresh();
									return FReply::Handled();
								}))
							]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
							[
								YFMakePill(YFWeather::SeasonToCN(ViewSeason), FYFStyle::Violet(), FLinearColor::White, 10, FYFStyle::Navy())
							]
							+ SHorizontalBox::Slot().FillWidth(1.f) [ SNew(SSpacer) ]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
							[
								SNew(SYFNeoButton).Label(TEXT("关闭")).Variant(EYFButtonVariant::Cream).MinHeight(28.f).FontSize(10).ShadowOffset(1.5f)
								.OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->bShowCalendarModal = false; Ctx.Refresh(); return FReply::Handled(); }))
							]
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
							[
								SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("当前季节：%s · 第 %d 天"), *YFWeather::SeasonToCN(ViewSeason), GI->CalendarDayOfSeason)))
								.Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Muted())
							]
							+ SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f) [ YFMakePill(TEXT("今天"), FYFStyle::Lime(), FYFStyle::Ink(), 9, FYFStyle::Navy()) ]
							+ SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f) [ YFMakePill(TEXT("比赛日"), FYFStyle::VioletSoft(), FYFStyle::Violet(), 9, FYFStyle::Violet()) ]
						]
						+ SVerticalBox::Slot().AutoHeight() [ Grid ]
					]
				]
			];
	}
}

/** Transparent drag/wheel surface occupying the hollow Hub center (and full screen in Panorama mode) */
class SYFHubOrbitSurface : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SYFHubOrbitSurface) {}
		SLATE_ARGUMENT(TWeakObjectPtr<AFootballMatchManager>, MatchMgr)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs) { MatchMgrPtr = InArgs._MatchMgr; SetCursor(EMouseCursor::GrabHand); }
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(100.f, 100.f); }
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry&, const FSlateRect&, FSlateWindowElementList&, int32 LayerId, const FWidgetStyle&, bool) const override { return LayerId; }

	virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent& E) override
	{
		if (E.GetEffectingButton() == EKeys::LeftMouseButton || E.GetEffectingButton() == EKeys::RightMouseButton)
		{
			bDragging = true;
			LastPos = E.GetScreenSpacePosition();
			if (MatchMgrPtr.IsValid() && MatchMgrPtr->IsHubAutoOrbit())
			{
				MatchMgrPtr->ToggleHubAutoOrbit();
			}
			return FReply::Handled().CaptureMouse(SharedThis(this));
		}
		return FReply::Unhandled();
	}
	virtual FReply OnMouseMove(const FGeometry&, const FPointerEvent& E) override
	{
		if (bDragging && MatchMgrPtr.IsValid())
		{
			const FVector2D Delta = E.GetScreenSpacePosition() - LastPos;
			LastPos = E.GetScreenSpacePosition();
			MatchMgrPtr->AddHubOrbit(Delta.X * 0.35f, -Delta.Y * 18.f, 0.f);
			return FReply::Handled();
		}
		return FReply::Unhandled();
	}
	virtual FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent& E) override
	{
		if (bDragging && (E.GetEffectingButton() == EKeys::LeftMouseButton || E.GetEffectingButton() == EKeys::RightMouseButton))
		{
			bDragging = false;
			return FReply::Handled().ReleaseMouseCapture();
		}
		return FReply::Unhandled();
	}
	virtual FReply OnMouseWheel(const FGeometry&, const FPointerEvent& E) override
	{
		if (MatchMgrPtr.IsValid())
		{
			MatchMgrPtr->AddHubOrbit(0.f, 0.f, -E.GetWheelDelta() * 900.f);
			return FReply::Handled();
		}
		return FReply::Unhandled();
	}

private:
	TWeakObjectPtr<AFootballMatchManager> MatchMgrPtr;
	bool bDragging = false;
	FVector2D LastPos = FVector2D::ZeroVector;
};

TSharedRef<SWidget> YFBuildHubView(const FYFViewCtx& Ctx)
{
	UYFootballGameInstance* GI = Ctx.GI;
	FYFUIState* St = Ctx.State;
	if (!GI || !St) return SNullWidget::NullWidget;

	if (St->SaveBrowser && !GI->IsOnline()) return FYFSaveBrowser::Build(Ctx);
    // ---- Unauthenticated Gate: center open to admire 3D Stadium + clean right login dock ----
	if (!GI->IsAuthenticated())
	{
		auto Actions=SNew(SVerticalBox);
        auto Action=[&](FString Text,EYFButtonVariant Variant,FOnClicked Click){
            Actions->AddSlot().AutoHeight().Padding(0,4)
                [SNew(SYFNeoButton).Label(Text).Variant(Variant).MinHeight(42).FontSize(13).OnClicked(Click)];
        };
        {
            Action(TEXT("在线登录"),EYFButtonVariant::Lime,FOnClicked::CreateLambda([Ctx]{Ctx.OpenAuth(false);return FReply::Handled();}));
            Action(TEXT("注册在线账号"),EYFButtonVariant::Cream,FOnClicked::CreateLambda([Ctx]{Ctx.OpenAuth(true);return FReply::Handled();}));
            Action(TEXT("本地开始"),EYFButtonVariant::Navy,FOnClicked::CreateLambda([Ctx]{FYFSaveBrowser::Open(Ctx);Ctx.Refresh();return FReply::Handled();}));
            Actions->AddSlot().AutoHeight().Padding(0,12,0,0)[YFTourButton(Ctx,false)];
        }
        return SNew(SOverlay)
			+ SOverlay::Slot() [ SNew(SYFHubOrbitSurface).MatchMgr(Ctx.MatchMgr) ]
			+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 26.f, 0.f))
			[
				SNew(SBox).WidthOverride(330.f)
				[
					SNew(SYFNeoBox).FillColor(FYFStyle::BgCream()).FillAlpha(FYFStyle::AlphaOuter).BorderColor(FYFStyle::Navy()).ShadowColor(FYFStyle::Violet()).ShadowOffset(FVector2D(6.f, 6.f)).BlurStrength(14.f).ContentPadding(FMargin(20.f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)
						[ YFMakePill(TEXT("选择游戏方式"),FYFStyle::Lime(),FYFStyle::Ink(),10,FYFStyle::Navy()) ]
                        + SVerticalBox::Slot().AutoHeight().Padding(0,12,0,6)
                        [ SNew(STextBlock).Text(FText::FromString(TEXT("YFootball 2027"))).Font(FYFStyle::Font(20,true)).ColorAndOpacity(FYFStyle::Navy()) ]
                        + SVerticalBox::Slot().AutoHeight().Padding(0,0,0,12)
                        [ SNew(STextBlock).Text(FText::FromString(TEXT("在线账号可参与限时卡池，进度保存在服务器。本地生涯可离线游玩。"))).AutoWrapText(true).Font(FYFStyle::Font(11)).ColorAndOpacity(FYFStyle::Muted()) ]
                        + SVerticalBox::Slot().AutoHeight()[ Actions ]
					]
				]
			];
	}

	// ---- Authenticated Hub: 40% Left Wing | 20% Hollow 3D Orbit Center | 40% Right Wing (slides off for Panorama!) ----
	const FFootballClubInfo Opp = GI->GetClubById(GI->NextOpponent());
	const int32 DaysToMatch = GI->GetDaysUntilNextMatch();
	const int32 Rank = GI->GetUserLeagueRank();
	const float AvgOVR = GI->GetTeamAverageOVR();
	const float Chem = GI->PreviewChemistry().Score;
	const int32 Alerts = GI->GetPendingAlertsCount();
	int32 ReadyGradCount = 0;
	for (const auto& B : GI->Academies) if (B.bOwned && B.bHasGraduateReady) ReadyGradCount++;

	int32 TotalSpareSP = 0;
	int32 BestSPIdx = 0;
	for (int32 i = 0; i < GI->OwnedPlayers.Num(); ++i)
	{
		TotalSpareSP += GI->OwnedPlayers[i].SkillPoints;
		if (GI->OwnedPlayers[i].SkillPoints > GI->OwnedPlayers[BestSPIdx].SkillPoints) BestSPIdx = i;
	}

	const FCoachInfo Coach = GI->GetActiveCoach();
	const FLineBalanceSummary Bal = GI->GetSquadLineBalance();
	const FCalendarDateInfo TodayInfo = GI->GetDateInfo(0);
	const FString ConnLabel = GI->GetConnStatusLabel();
	const FLinearColor ConnBg = GI->IsOnline() ? FYFStyle::Lime() : FYFStyle::Lavender();

	const FSlateBrush* CrestBrush = Ctx.GetCrestBrush(GI->UserCrest());
	const FSlateBrush* CoachBrush = Ctx.GetSquadBrush(Coach.AvatarFile);
	const FSlateBrush* HubMatchday = Ctx.GetHubBrush(TEXT("hub_matchday.png"));
	const FSlateBrush* HubSquad    = Ctx.GetHubBrush(TEXT("hub_squad.png"));
	const FSlateBrush* HubLocker   = Ctx.GetHubBrush(TEXT("hub_locker.png"));
	const FSlateBrush* HubLeague   = Ctx.GetHubBrush(TEXT("hub_league.png"));
	const FSlateBrush* HubEvents   = Ctx.GetHubBrush(TEXT("hub_events.png"));
	const FSlateBrush* HubAcademy  = Ctx.GetHubBrush(TEXT("hub_academy.png"));
	const FSlateBrush* HubTraining = Ctx.GetHubBrush(TEXT("hub_training.png"));
	const FSlateBrush* HubMarket   = Ctx.GetHubBrush(TEXT("hub_market.png"));
	const FSlateBrush* HubFinance  = Ctx.GetHubBrush(TEXT("hub_finance.png"));

	// ==================== LEFT WING (40% width): Club Core + Relocated Topbar + Bento + Panorama Icon ====================
	TSharedRef<SWidget> LeftWing = SNew(SYFNeoBox)
		.FillColor(FYFStyle::BgCream()).FillAlpha(0.62f)
		.BorderColor(FYFStyle::WithAlpha(FYFStyle::Navy(), 0.72f))
		.ShadowColor(FLinearColor::Transparent).ShadowOffset(FVector2D::ZeroVector)
		.CornerRadius(14.f).BlurStrength(14.f).ContentPadding(FMargin(12.f))
		[
			SNew(SVerticalBox)
			// 1. Club Identity (Clickable -> Club Profile & Team Spirit Modal) + Relocated Top-Bar Account Controls
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
			[
				SNew(SYFNeoBox).FillColor(FYFStyle::BgCream()).FillAlpha(0.92f).BorderColor(FYFStyle::Navy()).ShadowColor(FYFStyle::Violet()).ShadowOffset(FVector2D(3.f, 3.f)).ContentPadding(FMargin(12.f, 9.f)).UseBlur(false)
				[
					SNew(SHorizontalBox)
					 + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,7,0)[YFGlobe(Ctx)]
                    + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f)
						.OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->bShowClubProfileModal = true; Ctx.Refresh(); return FReply::Handled(); }))
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
							[
								SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(8.f)).BorderBackgroundColor(FYFStyle::Navy()).Padding(FMargin(2.f))
								[
									CrestBrush
										? StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(42.f).HeightOverride(42.f)[ SNew(SImage).Image(CrestBrush).ColorAndOpacity(FLinearColor::White) ])
										: StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(42.f).HeightOverride(42.f).HAlign(HAlign_Center).VAlign(VAlign_Center)[ SNew(STextBlock).Text(FText::FromString(TEXT("Y"))).Font(FYFStyle::NumFont(16, true)).ColorAndOpacity(FYFStyle::Lime()) ])
								]
							]
							+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
							[
								SNew(SVerticalBox)
								+ SVerticalBox::Slot().AutoHeight()
								[
									SNew(SHorizontalBox)
									+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
									[ SNew(STextBlock).Text(FText::FromString(GI->UserClubNameCN)).Font(FYFStyle::Font(15, true)).ColorAndOpacity(FYFStyle::Navy()) ]
									+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
									[
										GI->ClubSpiritState.ActiveSpirits.Num() > 0
											? StaticCastSharedRef<SWidget>(YFMakePill(FString::Printf(TEXT("精神 %d"), GI->ClubSpiritState.ActiveSpirits.Num()), FYFStyle::Violet(), FLinearColor::White, 8, FYFStyle::Lime()))
											: StaticCastSharedRef<SWidget>(SNullWidget::NullWidget)
									]
								]
								+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("排名 #%d · %s Lv.%d · %d 卡"), Rank, *GI->GroundTitle(GI->HomeVenue), GI->StadiumLevel, GI->OwnedPlayers.Num()))).Font(FYFStyle::Font(10)).ColorAndOpacity(FYFStyle::Muted()) ]
							]
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f, 6.f, 0.f)
					[
						SNew(SYFNeoButton).Label(ConnLabel).Variant(EYFButtonVariant::Cream).MinHeight(26.f).FontSize(9).ShadowOffset(1.5f).ContentPadding(FMargin(7.f, 2.f))
						.OnClicked(FOnClicked::CreateLambda([Ctx]() { if(Ctx.GI->IsLocalCareer()) FYFSaveBrowser::Open(Ctx); else Ctx.GI->ProbeServerAndRestoreSession(); Ctx.Refresh(); return FReply::Handled(); }))
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SYFNeoButton).HasIcon(true).Icon(EYFIcon::Logout).Label(GI->IsLocalCareer()?FString(TEXT("存档退出")):GI->Backend.LoggedInUser).Variant(EYFButtonVariant::Navy).MinHeight(26.f).FontSize(9).ShadowOffset(1.5f).ContentPadding(FMargin(7.f, 2.f))
						.OnClicked(FOnClicked::CreateLambda([Ctx]() { if (Ctx.GI->IsOnline()) Ctx.GI->FlushCareer(); if (Ctx.GI->bSavingState || Ctx.GI->bIsSyncing || !Ctx.GI->InFlightReport.IsEmpty() || Ctx.State->bGachaPullPending) {Ctx.Toast(TEXT("正在同步，请稍候"));return FReply::Handled();} Ctx.GI->LogoutPlayer(); if(Ctx.GI->IsAuthenticated()) return FReply::Handled(); *Ctx.State=FYFUIState{}; Ctx.Navigate(EYFPage::Hub); return FReply::Handled(); }))
					]
				]
			]
			// 2. Hero Wide Bento Tile: 球队阵容 (with Squad tactical stadium cover!)
			+ SVerticalBox::Slot().FillHeight(0.45f).Padding(0.f, 0.f, 0.f, 10.f)
			[
				MakeBentoCoverTile(
					HubSquad,
					TEXT("SQUAD & TACTICS"),
					TEXT("球队阵容"),
					FootballHelpers::FormationToCN(GI->ActiveFormation),
					FYFStyle::Lime(),
					FOnClicked::CreateLambda([Ctx]() { Ctx.Navigate(EYFPage::Squad); return FReply::Handled(); }),
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
					[
						SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("均评 %.1f"), AvgOVR))).Font(FYFStyle::Font(18, true)).ColorAndOpacity(FYFStyle::Lime())
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						YFMakePill(FString::Printf(TEXT("磨合 %.1f%% · 替补 %d/12"), FMath::FloorToFloat(Chem * 10.f) / 10.f, GI->BenchIndices.Num()), FYFStyle::WithAlpha(FYFStyle::NavyDeep(), 0.85f), FLinearColor::White, 9, FYFStyle::Violet())
					]
				)
			]
			// 3. Asymmetric Bento Row: Taller Locker poster + Stacked Coach/Balance & Progression shortcut
			+ SVerticalBox::Slot().FillHeight(0.55f).Padding(0.f, 0.f, 0.f, 10.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.52f).Padding(0.f, 0.f, 10.f, 0.f)
				[
					MakeBentoCoverTile(
						HubLocker,
						TEXT("LOCKER ROOM"),
						TEXT("球员更衣室"),
						FString::Printf(TEXT("%d 人"), GI->OwnedPlayers.Num()),
						FYFStyle::Violet(),
						FOnClicked::CreateLambda([Ctx]() { Ctx.Navigate(EYFPage::Locker); return FReply::Handled(); }),
						Alerts > 0
							? TSharedPtr<SWidget>(SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%d 项提醒"), Alerts))).Font(FYFStyle::Font(10, true)).ColorAndOpacity(FYFStyle::Pink()))
							: TSharedPtr<SWidget>(nullptr)
					)
				]
				+ SHorizontalBox::Slot().FillWidth(0.48f)
				[
					SNew(SVerticalBox)
					// Coach & ATT/MID/DEF Line Balance Card
					+ SVerticalBox::Slot().FillHeight(0.62f).Padding(0.f, 0.f, 0.f, 10.f)
					[
						SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f)
						.OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->bShowCoachModal = true; Ctx.Navigate(EYFPage::Squad); return FReply::Handled(); }))
						[
							SNew(SYFNeoBox).FillColor(FYFStyle::NavyDeep()).FillAlpha(0.92f).BorderColor(FYFStyle::Violet()).ShadowColor(FYFStyle::Navy()).ShadowOffset(FVector2D(3.f, 3.f)).ContentPadding(FMargin(12.f, 10.f)).UseBlur(false)
							[
								SNew(SVerticalBox)
								+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
								[
									SNew(SHorizontalBox)
									+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
									[
										SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(6.f)).BorderBackgroundColor(FYFStyle::Lime()).Padding(FMargin(1.5f))
										[
											CoachBrush
												? StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(42.f).HeightOverride(42.f)[ SNew(SImage).Image(CoachBrush).ColorAndOpacity(FLinearColor::White) ])
												: StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(42.f).HeightOverride(42.f)[ SNew(SYFVectorIcon).Icon(EYFIcon::User).Color(FYFStyle::Navy()).Size(20.f) ])
										]
									]
									+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
									[
										SNew(SVerticalBox)
										+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(FText::FromString(Coach.NameCN)).Font(FYFStyle::Font(12, true)).ColorAndOpacity(FLinearColor::White) ]
										+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(FText::FromString(Coach.StyleNameCN + TEXT(" · ") + FootballHelpers::FormationToCN(GI->ActiveFormation))).Font(FYFStyle::Font(10, true)).ColorAndOpacity(FYFStyle::Lime()) ]
									]
								]
								+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 6.f)
								[
									SNew(SHorizontalBox)
									+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f) [ YFMakePill(FString::Printf(TEXT("攻+%d"), Coach.AttackBonus), FYFStyle::NavySoft(), FYFStyle::Pink(), 8, FYFStyle::Pink()) ]
									+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f) [ YFMakePill(FString::Printf(TEXT("中+%d"), Coach.MidBonus), FYFStyle::NavySoft(), FYFStyle::Lime(), 8, FYFStyle::Lime()) ]
									+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f) [ YFMakePill(FString::Printf(TEXT("防+%d"), Coach.DefBonus), FYFStyle::NavySoft(), FYFStyle::Lavender(), 8, FYFStyle::Lavender()) ]
									+ SHorizontalBox::Slot().FillWidth(1.f) [ SNew(SSpacer) ]
								]
								+ SVerticalBox::Slot().FillHeight(1.f) [ SNew(SSpacer) ]
								+ SVerticalBox::Slot().AutoHeight()
								[
									SNew(SHorizontalBox)
									+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 3.f, 0.f) [ YFMakePill(FString::Printf(TEXT("后%d %.0f"), Bal.DefCount, Bal.DefRating), FYFStyle::NavySoft(), FLinearColor::White, 8, FYFStyle::Lavender()) ]
									+ SHorizontalBox::Slot().FillWidth(1.f).Padding(2.f, 0.f) [ YFMakePill(FString::Printf(TEXT("中%d %.0f"), Bal.MidCount, Bal.MidRating), FYFStyle::NavySoft(), FLinearColor::White, 8, FYFStyle::Lime()) ]
									+ SHorizontalBox::Slot().FillWidth(1.f).Padding(3.f, 0.f, 0.f, 0.f) [ YFMakePill(FString::Printf(TEXT("前%d %.0f"), Bal.AttCount, Bal.AttRating), FYFStyle::NavySoft(), FLinearColor::White, 8, FYFStyle::Pink()) ]
								]
							]
						]
					]
					// Youth Academy Quick Entry Card (swapped from Player Progression per Hub layout update)
					+ SVerticalBox::Slot().FillHeight(0.38f)
					[
						SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f)
						.OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.Navigate(EYFPage::Academy3D); return FReply::Handled(); }))
						[
							SNew(SYFNeoBox).FillColor(FYFStyle::Lime()).FillAlpha(0.95f).BorderColor(FYFStyle::Navy()).ShadowColor(FYFStyle::Violet()).ShadowOffset(FVector2D(3.f, 3.f)).ContentPadding(FMargin(14.f, 10.f)).UseBlur(false)
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
								[ SNew(SYFVectorIcon).Icon(EYFIcon::Academy).Color(FYFStyle::Navy()).Size(22.f) ]
								+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
								[
									SNew(SVerticalBox)
									+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(FText::FromString(TEXT("青训"))).Font(FYFStyle::Font(15, true)).ColorAndOpacity(FYFStyle::Navy()) ]
									+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f) [ SNew(STextBlock).Text(FText::FromString(ReadyGradCount > 0 ? FString::Printf(TEXT("%d 名毕业生可签"), ReadyGradCount) : TEXT("3D 沙盘 · 基地管理"))).Font(FYFStyle::Font(10, true)).ColorAndOpacity(FYFStyle::Ink()) ]
								]
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
								[ SNew(SYFVectorIcon).Icon(EYFIcon::ArrowRight).Color(FYFStyle::Navy()).Size(15.f) ]
							]
						]
					]
				]
			]
			// 4. Bottom-Left Controls: Panoramic View icon + Orbit toggle
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)
				[
					YFTourButton(Ctx,false)
                ]
                + SHorizontalBox::Slot().AutoWidth().Padding(0,0,6,0)
                [
                    SNew(SYFNeoButton).Label(TEXT("全景观赏")).HasIcon(true).Icon(EYFIcon::Panorama)
					.Variant(EYFButtonVariant::Navy).MinHeight(34.f).FontSize(11).ShadowOffset(2.5f)
					.OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->bHubPanoramaMode = true; Ctx.Refresh(); return FReply::Handled(); }))
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SYFNeoButton)
					.Label(Ctx.MatchMgr && Ctx.MatchMgr->IsHubAutoOrbit() ? TEXT("暂停环绕") : TEXT("自动环绕"))
					.HasIcon(true).Icon(EYFIcon::Orbit).Variant(EYFButtonVariant::Cream).MinHeight(34.f).FontSize(10).ShadowOffset(2.f)
					.OnClicked(FOnClicked::CreateLambda([Ctx]() { if (Ctx.MatchMgr) Ctx.MatchMgr->ToggleHubAutoOrbit(); Ctx.Refresh(); return FReply::Handled(); }))
				]
				+ SHorizontalBox::Slot().FillWidth(1.f) [ SNew(SSpacer) ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					YFMakePill(FString::Printf(TEXT("球场容量 %d"), GI->GetStadiumCapacity()), FYFStyle::Lavender(), FYFStyle::Ink(), 9, FYFStyle::Navy())
				]
			]
		];

	// ==================== RIGHT WING (40% width): Season Calendar + Advance + Staggered Bento + Finance ====================
	TSharedRef<SHorizontalBox> SevenDayStrip = SNew(SHorizontalBox);
	for (int32 off = 0; off < 7; ++off)
	{
		const FCalendarDateInfo D = GI->GetDateInfo(off);
		const bool bToday = (off == 0);
		SevenDayStrip->AddSlot().FillWidth(1.f).Padding(2.f, 0.f)
		[
			SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f)
			.OnClicked(FOnClicked::CreateLambda([Ctx, D]()
			{
				Ctx.State->CalendarViewYear = D.Year;
				Ctx.State->CalendarViewMonth = D.Month;
				Ctx.State->bShowCalendarModal = true;
				Ctx.Refresh();
				return FReply::Handled();
			}))
			[
				SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(5.f))
				.BorderBackgroundColor(bToday ? FYFStyle::Lime() : (D.bIsMatchDay ? FYFStyle::Violet() : FYFStyle::WithAlpha(FYFStyle::NavySoft(), 0.72f)))
				.Padding(FMargin(2.f, 6.f)).HAlign(HAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
					[ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%d日"), D.Day))).Font(FYFStyle::Font(9, true)).ColorAndOpacity(bToday ? FYFStyle::Ink() : FLinearColor::White) ]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 1.f, 0.f, 0.f)
					[ SNew(STextBlock).Text(FText::FromString(bToday ? TEXT("今天") : (D.bIsMatchDay ? TEXT("比赛") : TEXT("·")))).Font(FYFStyle::Font(8, bToday || D.bIsMatchDay)).ColorAndOpacity(bToday ? FYFStyle::Navy() : (D.bIsMatchDay ? FYFStyle::Lime() : FYFStyle::Lavender())) ]
				]
			]
		];
	}

	TSharedRef<SWidget> RightWing = SNew(SYFNeoBox)
		.FillColor(FYFStyle::BgCream()).FillAlpha(0.62f)
		.BorderColor(FYFStyle::WithAlpha(FYFStyle::Navy(), 0.72f))
		.ShadowColor(FLinearColor::Transparent).ShadowOffset(FVector2D::ZeroVector)
		.CornerRadius(14.f).BlurStrength(14.f).ContentPadding(FMargin(12.f))
		[
			SNew(SVerticalBox)
			// 1. TOP SEASON CALENDAR + ADVANCE CONTROLS + BALANCE
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
			[
				SNew(SYFNeoBox).FillColor(FYFStyle::NavyDeep()).FillAlpha(0.92f).BorderColor(FYFStyle::Violet()).ShadowColor(FYFStyle::Navy()).ShadowOffset(FVector2D(3.f, 3.f)).ContentPadding(FMargin(12.f, 9.f)).UseBlur(false)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[
							SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f)
							.OnClicked(FOnClicked::CreateLambda([Ctx, TodayInfo]()
							{
								Ctx.State->CalendarViewYear = TodayInfo.Year;
								Ctx.State->CalendarViewMonth = TodayInfo.Month;
								Ctx.State->bShowCalendarModal = true;
								Ctx.Refresh();
								return FReply::Handled();
							}))
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
								[ SNew(SYFVectorIcon).Icon(EYFIcon::Calendar).Color(FYFStyle::Lime()).Size(15.f) ]
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
								[
									SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%02d/%02d · %s · 第%d天"), TodayInfo.Month, TodayInfo.Day, *YFWeather::SeasonToCN(TodayInfo.Season), TodayInfo.DayOfSeason)))
									.Font(FYFStyle::Font(11, true)).ColorAndOpacity(FLinearColor::White)
								]
							]
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 5.f, 0.f)
						[
							YFMakePill(FYFStyle::FormatEur(GI->BalanceEur), FYFStyle::NavySoft(), FYFStyle::Lime(), 10, FYFStyle::Lime())
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)
						[
							SNew(SYFNeoButton).Label(TEXT("推进下一天")).Enabled(!GI->IsMatchDayToday())
                            .Variant(EYFButtonVariant::Lime).MinHeight(30.f).MinWidth(136.f).FontSize(11).ShadowOffset(1.5f)
                            .OnClicked(FOnClicked::CreateLambda([Ctx]()
                            {
                                Ctx.GI->AdvanceOneDay();
                                Ctx.GI->FlushCareer();
								Ctx.State->bShowWeatherModal = true;
								Ctx.Refresh();
								return FReply::Handled();
							}))
						]
					]
					+ SVerticalBox::Slot().AutoHeight() [ SevenDayStrip ]
				]
			]
			// 2. HERO MATCHDAY COVER CARD
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
			[
				SNew(SBox).HeightOverride(140.f)
				[
					MakeBentoCoverTile(
						HubMatchday,
						DaysToMatch==0 ? TEXT("今日比赛  ·  完赛后可推进") : FString::Printf(TEXT("距下场比赛  ·  %d 天"), DaysToMatch),
						FString::Printf(TEXT("%s  VS  %s"), *GI->UserClubNameCN, *Opp.NameCN),
						FootballHelpers::DifficultyToCN(GI->SelectedDifficulty),
						FYFStyle::Lime(),
						FOnClicked(),
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 6.f, 0.f)
						[
							SNew(SYFNeoButton).Label(TEXT("3D 人机对战")).Enabled(GI->IsMatchDayToday()).HasIcon(true).Icon(EYFIcon::Play).Variant(EYFButtonVariant::Lime).MinHeight(32.f).FontSize(11).ShadowOffset(2.f)
							.OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.StartMatch(true); return FReply::Handled(); }))
						]
						+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
						[
							SNew(SYFNeoButton).Label(TEXT("观战")).Enabled(GI->IsMatchDayToday()).Variant(EYFButtonVariant::DarkGhost).MinHeight(32.f).FontSize(10).ShadowOffset(2.f)
							.OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.StartMatch(false); return FReply::Handled(); }))
						]
						+ SHorizontalBox::Slot().AutoWidth()
						[
							SNew(SYFNeoButton).Label(TEXT("速模")).Enabled(GI->IsMatchDayToday()).Variant(EYFButtonVariant::Violet).MinHeight(32.f).FontSize(10).ShadowOffset(2.f)
							.OnClicked(FOnClicked::CreateLambda([Ctx]()
							{
								if (Ctx.GI)
								{
									auto R = Ctx.GI->RunQuickSimMatch();
									FString Msg = FString::Printf(TEXT("完赛 %d - %d vs %s"), R.HomeGoals, R.AwayGoals, *R.OpponentNameCN);
									if (!Ctx.GI->LastSpiritChangeMsg.IsEmpty()) Msg += TEXT(" · ") + Ctx.GI->LastSpiritChangeMsg;
									Ctx.Toast(Msg);
								}
								Ctx.Refresh();
								return FReply::Handled();
							}))
						]
					)
				]
			]
			// 3. ASYMMETRIC BENTO ROW 1: League (0.44) + Events (0.56)
			+ SVerticalBox::Slot().FillHeight(1.f).Padding(0.f, 0.f, 0.f, 10.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.44f).Padding(0.f, 0.f, 10.f, 0.f)
				[
					MakeBentoCoverTile(HubLeague, TEXT("LEAGUE"), TEXT("联赛"), FString::Printf(TEXT("#%d"), Rank), FYFStyle::Gold(),
						FOnClicked::CreateLambda([Ctx]() { Ctx.Navigate(EYFPage::League); return FReply::Handled(); }))
				]
				+ SHorizontalBox::Slot().FillWidth(0.56f)
				[
					MakeBentoCoverTile(HubEvents, TEXT("EVENTS & CUP"), TEXT("赛事"), GI->ServerEvents.Num() > 0 ? FString::Printf(TEXT("%d 活动"), GI->ServerEvents.Num()) : TEXT("杯赛"), FYFStyle::Pink(),
						FOnClicked::CreateLambda([Ctx]() { Ctx.Navigate(EYFPage::Events); return FReply::Handled(); }))
				]
			]
			// 4. ASYMMETRIC BENTO ROW 2: Training Ground (0.56) + Market (0.44)
			+ SVerticalBox::Slot().FillHeight(1.f).Padding(0.f, 0.f, 0.f, 10.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.56f).Padding(0.f, 0.f, 10.f, 0.f)
				[
					MakeBentoCoverTile(HubTraining ? HubTraining : HubAcademy, TEXT("TRAINING GROUND"), TEXT("训练"), TEXT("3 模式"), FYFStyle::Lime(),
						FOnClicked::CreateLambda([Ctx]() { Ctx.State->TrainingSubTab = 0; Ctx.Navigate(EYFPage::Training); return FReply::Handled(); }))
				]
				+ SHorizontalBox::Slot().FillWidth(0.44f)
				[
					MakeBentoCoverTile(HubMarket, TEXT("SCOUT & MARKET"), TEXT("市场"), GI->HasFreeTen()?FString(TEXT("首胜免费十连")):GI->ServerPools.Num() > 0 ? FString::Printf(TEXT("%d 限时"), GI->ServerPools.Num()) : TEXT("招募"), FYFStyle::VioletBright(),
						FOnClicked::CreateLambda([Ctx]() { Ctx.Navigate(EYFPage::Market); return FReply::Handled(); }))
				]
			]
			// 5. BOTTOM WIDE STOCK EXCHANGE & FINANCE TILE
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBox).HeightOverride(88.f)
				[
					MakeBentoCoverTile(HubFinance, TEXT("EXCHANGE & CLUB FINANCE"), TEXT("财务与交易所"), FString::Printf(TEXT("球场 Lv.%d"), GI->StadiumLevel), FYFStyle::Lime(),
						FOnClicked::CreateLambda([Ctx]() { Ctx.State->FinancePage=0; Ctx.Navigate(EYFPage::Finance); return FReply::Handled(); }),
						SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("赞助 %s/月  ·  负债 %s"), *FYFStyle::FormatEur(GI->GetMonthlySponsorIncome()), *FYFStyle::FormatEur(GI->GetTotalDebtEur())))).Font(FYFStyle::Font(10, true)).ColorAndOpacity(FYFStyle::Lime()))
				]
			]
		];

	Ctx.RegisterHubWings(LeftWing, RightWing);

	TSharedRef<SOverlay> Root = SNew(SOverlay)
		+ SOverlay::Slot() [ SNew(SYFHubOrbitSurface).MatchMgr(Ctx.MatchMgr) ]
		+ SOverlay::Slot().Padding(FMargin(12.f, 12.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.40f).VAlign(VAlign_Fill) [ LeftWing ]
			// Completely open 20% middle viewport — zero opaque fill, freely orbits 3D stadium!
			+ SHorizontalBox::Slot().FillWidth(0.20f) [ SNew(SSpacer) ]
			+ SHorizontalBox::Slot().FillWidth(0.40f).VAlign(VAlign_Fill) [ RightWing ]
		];

	// Panorama Mode Bottom-Left Restore & Orbit Toggle Dock
	if (St->bHubPanoramaMode)
	{
		Root->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(FMargin(20.f, 0.f, 0.f, 20.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)
			[
				YFTourButton(Ctx,false)
            ]
            + SHorizontalBox::Slot().AutoWidth().Padding(0,0,8,0)
            [
                SNew(SYFNeoButton).Label(TEXT("恢复界面")).HasIcon(true).Icon(EYFIcon::Panorama)
				.Variant(EYFButtonVariant::Lime).MinHeight(38.f).FontSize(12).ShadowOffset(3.f)
				.OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->bHubPanoramaMode = false; Ctx.Refresh(); return FReply::Handled(); }))
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SYFNeoButton)
				.Label(Ctx.MatchMgr && Ctx.MatchMgr->IsHubAutoOrbit() ? TEXT("暂停环绕") : TEXT("自动环绕"))
				.HasIcon(true).Icon(EYFIcon::Orbit).Variant(EYFButtonVariant::Navy).MinHeight(38.f).FontSize(11).ShadowOffset(3.f)
				.OnClicked(FOnClicked::CreateLambda([Ctx]() { if (Ctx.MatchMgr) Ctx.MatchMgr->ToggleHubAutoOrbit(); Ctx.Refresh(); return FReply::Handled(); }))
			]
		];
	}

	if (St->bShowClubProfileModal)
	{
		Root->AddSlot() [ BuildClubProfileModal(Ctx) ];
	}
	else if (St->bShowWeatherModal)
	{
		Root->AddSlot() [ BuildWeatherAnnouncementModal(Ctx) ];
	}
	return Root;
}
