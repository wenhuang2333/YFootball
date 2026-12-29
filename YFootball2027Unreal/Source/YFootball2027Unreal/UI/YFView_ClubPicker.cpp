#include "UI/YFViews.h"
#include "UI/FYFStyle.h"
#include "Data/YFootballGameInstance.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Data/FootballVenues.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Text/STextBlock.h"

static FString CompBadgeCN(const FString& Code)
{
	if (Code == TEXT("UCL"))  return TEXT("欧冠");
	if (Code == TEXT("UEL"))  return TEXT("欧联");
	if (Code == TEXT("UECL")) return TEXT("欧协联");
	if (Code == TEXT("ACLE")) return TEXT("亚冠精英");
	if (Code == TEXT("ACL2")) return TEXT("亚冠二级");
	return TEXT("");
}

static FLinearColor CompBadgeBg(const FString& Code)
{
	if (Code == TEXT("UCL"))  return FLinearColor::FromSRGBColor(FColor(11, 31, 82));
	if (Code == TEXT("UEL"))  return FLinearColor::FromSRGBColor(FColor(243, 111, 33));
	if (Code == TEXT("UECL")) return FLinearColor::FromSRGBColor(FColor(0, 148, 22));
	if (Code == TEXT("ACLE")) return FLinearColor::FromSRGBColor(FColor(145, 22, 42));
	if (Code == TEXT("ACL2")) return FLinearColor::FromSRGBColor(FColor(25, 110, 175));
	return FYFStyle::Muted();
}

static TSharedRef<SWidget> MakeCrestImage(const FSlateBrush* Brush, float Size, const FString& FallbackLabel)
{
	if (Brush)
	{
		return SNew(SBox).WidthOverride(Size).HeightOverride(Size)
			[
				SNew(SImage).Image(Brush)
			];
	}
	return SNew(SBox).WidthOverride(Size).HeightOverride(Size)
		[
			SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(6.f)).BorderBackgroundColor(FYFStyle::Navy())
			.HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Text(FText::FromString(FallbackLabel.Left(2))).Font(FYFStyle::Font(FMath::Max(10, (int32)(Size * 0.32f)), true)).ColorAndOpacity(FYFStyle::Lime())
			]
		];
}

TSharedRef<SWidget> YFBuildClubPickerModal(const FYFViewCtx& Ctx)
{
	UYFootballGameInstance* GI = Ctx.GI;
	FYFUIState* St = Ctx.State;
	if (!GI || !St) return SNullWidget::NullWidget;

	const TArray<FLeagueV2Info> Leagues = GI->GetSelectableLeaguesV2();
	if (St->PickerLeagueId.IsEmpty() && Leagues.Num() > 0)
	{
		St->PickerLeagueId = Leagues[0].LeagueId;
	}
	const FLeagueV2Info CurLeague = GI->GetLeagueV2ById(St->PickerLeagueId);
	const TArray<FClubV2CatalogEntry> Clubs = GI->GetClubsForLeagueV2(CurLeague.LeagueId);

	const FClubV2CatalogEntry* SelectedClub = nullptr;
	for (const auto& C : Clubs)
	{
		if (C.TeamId == St->PickerClubId) { SelectedClub = &C; break; }
	}
	const FString Locked=SelectedClub ? YFVenues::Locked(FCString::Atoi(*SelectedClub->TeamId)) : FString();
    auto Grounds=SNew(SWrapBox).UseAllottedSize(true);
    if (SelectedClub)
    {
        Grounds->AddSlot().Padding(4,6)[SNew(STextBlock).Text(FText::FromString(Locked.IsEmpty()?TEXT("② 选择主场"):TEXT("② 专属主场 · 已锁定"))).Font(FYFStyle::Font(13,true)).ColorAndOpacity(FYFStyle::Navy())];
        Grounds->AddSlot().Padding(3,2)[SNew(SYFNeoButton).Label(St->RegisterVenue.IsEmpty()?FString(TEXT("展开世界地图")):
            YFVenues::Get(St->RegisterVenue).Label+TEXT(" · 查看地图")).FontSize(11).MinHeight(34)
            .Variant(EYFButtonVariant::Navy)
            .OnClicked(FOnClicked::CreateLambda([Ctx]{YFOpenWorld(Ctx);return FReply::Handled();}))];
    }

	// Step 1: League Tabs
	TSharedRef<SHorizontalBox> LeagueBar = SNew(SHorizontalBox);
	for (const auto& L : Leagues)
	{
		const bool bActive = (L.LeagueId == CurLeague.LeagueId);
		const FString LIdCopy = L.LeagueId;
		LeagueBar->AddSlot().FillWidth(1.f).Padding(3.f, 0.f)
		[
			SNew(SButton)
			.ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder"))
			.ContentPadding(FMargin(0.f))
			.OnClicked(FOnClicked::CreateLambda([Ctx, LIdCopy]()
			{
				Ctx.State->PickerLeagueId = LIdCopy;
				Ctx.State->PickerClubId.Reset(); Ctx.State->ClubSearch.Reset();
				Ctx.Refresh();
				return FReply::Handled();
			}))
			[
				SNew(SBorder)
				.BorderImage(FYFStyle::RoundedBrush(10.f))
				.BorderBackgroundColor(bActive ? FYFStyle::Navy() : FYFStyle::SurfaceWhite())
				.Padding(FMargin(12.f, 10.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
					[
						YFMakeCompLogoBadge(Ctx, L.UECrest, 40.f, L.ShortCN)
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock).Text(FText::FromString(L.ShortCN))
							.Font(FYFStyle::Font(14, true))
							.ColorAndOpacity(bActive ? FYFStyle::Lime() : FYFStyle::Navy())
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%d队 · %d轮"), L.TeamCount, L.Matchdays)))
							.Font(FYFStyle::Font(10, false))
							.ColorAndOpacity(bActive ? FLinearColor(0.88f, 0.92f, 0.96f, 1.f) : FYFStyle::Muted())
						]
					]
				]
			]
		];
	}

	FString QuotaStr;
	if (CurLeague.UCLSpots > 0)
	{
		QuotaStr = FString::Printf(TEXT("欧冠前%d · 欧联%d · 欧协联%d · 降级末%d名%s"),
			CurLeague.UCLSpots, CurLeague.UELSpots, CurLeague.UECLSpots, CurLeague.AutoRel,
			CurLeague.bRelPlayoff ? TEXT(" + 附加赛") : TEXT(""));
	}
	else
	{
		QuotaStr = FString::Printf(TEXT("亚冠精英%d · 亚冠二级%d · 降级末%d名"),
			CurLeague.ACLEliteSpots, CurLeague.ACL2Spots, CurLeague.AutoRel);
	}

	auto Grid=SNew(SVerticalBox);
	for (int32 i = 0; i < Clubs.Num(); ++i)
	{
		const auto& C = Clubs[i];
		const bool bPicked = (SelectedClub && SelectedClub->TeamId == C.TeamId);
		const FSlateBrush* CBrush = Ctx.GetCrestBrush(C.UECrest);
		const FString BadgeCN = CompBadgeCN(C.Season1CompBadge);
		const FString LIdCopy = CurLeague.LeagueId;
		const FString CIdCopy = C.TeamId;
		const FLinearColor CardBg = bPicked ? FLinearColor::FromSRGBColor(FColor(224, 248, 174)) : FYFStyle::SurfaceWhite();
		const FLinearColor BorderCol = bPicked ? FYFStyle::Navy() : FYFStyle::WithAlpha(FYFStyle::Navy(), 0.25f);

		if (!C.bSelectable) continue;
        FString Key=(C.NameCN+C.NameEN+C.TeamId).Replace(TEXT(" "),TEXT(""));
        if (C.TeamId==TEXT("100")) Key+=TEXT("曼彻斯特联");
        if (C.TeamId==TEXT("109")) Key+=TEXT("皇马");
        if (C.TeamId==TEXT("108")) Key+=TEXT("巴萨");
        if (C.TeamId==TEXT("119")) Key+=TEXT("国米");
        Grid->AddSlot().AutoHeight().Padding(2,3)
		[
			SNew(SButton).Visibility_Lambda([St,Key]{
                const FString Query=St->ClubSearch.Replace(TEXT(" "),TEXT(""));
                return Query.IsEmpty() || Key.Contains(Query)?EVisibility::Visible:EVisibility::Collapsed;
            })
			.ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder"))
			.ContentPadding(FMargin(0.f))
			.OnClicked(FOnClicked::CreateLambda([Ctx, LIdCopy, CIdCopy]()
			{
				Ctx.State->PickerLeagueId = LIdCopy;
				Ctx.State->PickerClubId = CIdCopy;
                Ctx.State->RegisterVenue=YFVenues::Locked(FCString::Atoi(*CIdCopy));
                YFOpenWorld(Ctx);
				return FReply::Handled();
			}))
			[
				SNew(SBorder)
				.BorderImage(FYFStyle::RoundedBrush(10.f))
				.BorderBackgroundColor(BorderCol)
				.Padding(FMargin(bPicked ? 3.f : 1.5f))
				[
					SNew(SBorder)
					.BorderImage(FYFStyle::RoundedBrush(8.f))
					.BorderBackgroundColor(CardBg)
					.Padding(FMargin(14.f, 12.f))
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 14.f, 0.f)
						[
							MakeCrestImage(CBrush, 56.f, C.NameCN)
						]
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()
							[
								SNew(STextBlock).Text(FText::FromString(C.NameCN))
								.Font(FYFStyle::Font(14, true)).ColorAndOpacity(FYFStyle::Navy())
							]
							+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f, 0.f, 5.f)
							[
								SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("对手参考 OVR %.1f · %d星 · %d人"), C.Best11OVR, C.StarRating, C.SquadCount)))
								.Font(FYFStyle::Font(10, true)).ColorAndOpacity(bPicked ? FYFStyle::Navy() : FYFStyle::Muted())
							]
							+ SVerticalBox::Slot().AutoHeight()
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, C.bIsPlaceholder ? 6.f : 0.f, 0.f)
								[
									C.bIsPlaceholder
										? StaticCastSharedRef<SWidget>(YFMakePill(TEXT("待补名单"),
											FLinearColor::FromSRGBColor(FColor(255, 243, 205)),
											FLinearColor::FromSRGBColor(FColor(140, 88, 0)),
											9, FYFStyle::WithAlpha(FYFStyle::Navy(), 0.2f)))
										: StaticCastSharedRef<SWidget>(SNullWidget::NullWidget)
								]
								+ SHorizontalBox::Slot().AutoWidth()
								[
									!BadgeCN.IsEmpty()
										? YFMakeCompLogoPill(Ctx, BadgeCN, YFCompBadgeToCrestPath(C.Season1CompBadge), CompBadgeBg(C.Season1CompBadge), FLinearColor::White, 9, 14.f)
										: StaticCastSharedRef<SWidget>(SNullWidget::NullWidget)
								]
							]
						]
					]
				]
			]
		];
	}

	const FString ConfirmLeagueId = CurLeague.LeagueId;
	const FString ConfirmClubId = SelectedClub ? SelectedClub->TeamId : TEXT("");
	const FString ConfirmLabel = SelectedClub
		? FString::Printf(TEXT("确认执教 %s"), *SelectedClub->NameCN)
		: TEXT("请选择俱乐部");

	return SNew(SBorder)
		.BorderImage(FYFStyle::WhiteBrush())
		.BorderBackgroundColor(FYFStyle::WithAlpha(FYFStyle::NavyDeep(), 0.72f))
		.HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(1300.f).HeightOverride(810.f)
			[
				SNew(SYFNeoBox)
				.FillColor(FYFStyle::BgCream())
				.FillAlpha(0.98f)
				.BorderColor(FYFStyle::Navy())
				.ShadowColor(FYFStyle::Violet())
				.ShadowOffset(FVector2D(6.f, 6.f))
				.BlurStrength(18.f)
				.ContentPadding(FMargin(22.f, 18.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()
							[
								SNew(STextBlock).Text(FText::FromString(TEXT("① 选择执教球队 · 随机 23 名三星普通球员 · 首胜送普通十连")))
								.Font(FYFStyle::Font(20, true)).ColorAndOpacity(FYFStyle::Navy())
							]
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							!GI->bIsSyncing
                                ? StaticCastSharedRef<SWidget>(SNew(SYFNeoButton).Label(TEXT("返回首页")).MinHeight(34.f).FontSize(11).ShadowOffset(1.5f)
									.OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->bShowClubPickerModal = false; Ctx.GI->LogoutPlayer(); Ctx.Refresh(); return FReply::Handled(); })))
								: StaticCastSharedRef<SWidget>(SNullWidget::NullWidget)
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f) [ LeagueBar ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
					[
						SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(8.f)).BorderBackgroundColor(FYFStyle::NavyDeep()).Padding(FMargin(14.f, 9.f))
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 12.f, 0.f)
							[
								YFMakeCompLogoBadge(Ctx, CurLeague.UECrest, 34.f, CurLeague.ShortCN)
							]
							+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
							[
								SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%s · %s · %s · 均值 OVR %.1f"), *CurLeague.NameCN, *CurLeague.Country, *QuotaStr, CurLeague.ClubMeanOVR)))
								.Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Lime())
							]
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0,0,0,6)
                    [ SNew(SEditableTextBox).Text(FText::FromString(St->ClubSearch)).Font(FYFStyle::Font(13))
                        .HintText(FText::FromString(TEXT("在当前联赛搜索中文名、英文名或球队编号")))
                        .OnTextChanged(FOnTextChanged::CreateLambda([St](const FText& T){St->ClubSearch=T.ToString();})) ]
                    + SVerticalBox::Slot().FillHeight(1.f)
                    [
                        SNew(SScrollBox)
						+ SScrollBox::Slot() [ Grid ]
                    ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0,5)[Grounds]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 12.f, 0.f, 0.f)
					[
						SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(10.f)).BorderBackgroundColor(FYFStyle::SurfaceWhite()).Padding(FMargin(16.f, 12.f))
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 12.f, 0.f)
							[
								SelectedClub
									? MakeCrestImage(Ctx.GetCrestBrush(SelectedClub->UECrest), 48.f, SelectedClub->NameCN)
									: StaticCastSharedRef<SWidget>(SNullWidget::NullWidget)
							]
							+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
							[
								SNew(SVerticalBox)
								+ SVerticalBox::Slot().AutoHeight()
								[
									SNew(SHorizontalBox)
									+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
									[
										SNew(STextBlock).Text(FText::FromString(SelectedClub ? SelectedClub->NameCN : TEXT("")))
										.Font(FYFStyle::Font(16, true)).ColorAndOpacity(FYFStyle::Navy())
									]
									+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
									[
										(SelectedClub && !SelectedClub->Season1CompBadge.IsEmpty())
											? YFMakeCompLogoPill(Ctx, CompBadgeCN(SelectedClub->Season1CompBadge), YFCompBadgeToCrestPath(SelectedClub->Season1CompBadge), CompBadgeBg(SelectedClub->Season1CompBadge), FLinearColor::White, 9, 15.f)
											: StaticCastSharedRef<SWidget>(SNullWidget::NullWidget)
									]
								]
							]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
							[
								SNew(SYFNeoButton).Label(GI->bIsSyncing?FString(TEXT("正在绑定…")):ConfirmLabel).Enabled(!GI->bIsSyncing && SelectedClub && !St->RegisterVenue.IsEmpty()).Variant(EYFButtonVariant::Lime).MinHeight(44.f).FontSize(13)
								.OnClicked(FOnClicked::CreateLambda([Ctx, ConfirmLeagueId, ConfirmClubId]()
								{
									if (ConfirmClubId.IsEmpty()) return FReply::Handled();
									FString Err;
									if (Ctx.GI->SelectLeagueAndClub(ConfirmLeagueId, ConfirmClubId, true, Err, Ctx.State->RegisterVenue))
									{
										if(Ctx.GI->IsOnline()){Ctx.Refresh();return FReply::Handled();}
                                        Ctx.State->bShowClubPickerModal = false;
										Ctx.Toast(FString::Printf(TEXT("欢迎入主 %s"), *Ctx.GI->UserClubNameCN));
										Ctx.Navigate(EYFPage::League);
									}
									else
									{
										Ctx.Toast(Err, true);
									}
									Ctx.Refresh();
									return FReply::Handled();
								}))
							]
						]
					]
				]
			]
		];
}
