#include "UI/YFViews.h"
#include "UI/FYFStyle.h"
#include "Data/YFootballGameInstance.h"
#include "Data/FootballTactics.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	void EnsureProgDraftInitialized(const FYFViewCtx& Ctx)
	{
		UYFootballGameInstance* GI = Ctx.GI;
		FYFUIState* St = Ctx.State;
		if (!GI || !St || GI->OwnedPlayers.Num() == 0) return;

		St->ProgPlayerOwnedIdx = FMath::Clamp(St->ProgPlayerOwnedIdx, 0, GI->OwnedPlayers.Num() - 1);
		FFootballPlayerCard& P = GI->OwnedPlayers[St->ProgPlayerOwnedIdx];
		YFTactics::EnsureCardDefaults(P);

		if (!St->bProgDraftActive || St->ProgDraftBuckets.Num() != YFTactics::NumProgressionBuckets)
		{
			const FCoachInfo Coach = GI->GetActiveCoach();
			St->ProgBaselineBuckets = P.AllocBuckets;
			St->ProgBaselineSkillPoints = P.SkillPoints;
			St->ProgBaselineOVR = P.OVR;
			St->ProgBaselineStats = St->bProgHighlightCoach ? YFTactics::GetDisplayStatsWithCoach(P, Coach) : P.Stats;

			St->ProgDraftBuckets = P.AllocBuckets;
			St->ProgDraftSkillPoints = P.SkillPoints;
			St->bProgDraftActive = true;
		}
	}

	FFootballPlayerCard BuildPreviewCard(const FFootballPlayerCard& RealCard, const TArray<int32>& DraftBuckets, int32 DraftSkillPoints, const FCoachInfo& Coach, bool bIncludeCoach)
	{
		FFootballPlayerCard Preview = RealCard;
		Preview.AllocBuckets = DraftBuckets;
		Preview.SkillPoints = DraftSkillPoints;
		YFTactics::RebuildCardStatsFromBase(Preview, nullptr);
		if (bIncludeCoach)
		{
			Preview.Stats = YFTactics::GetDisplayStatsWithCoach(Preview, Coach);
		}
		return Preview;
	}

	// Orange-red downward arrow color + Green upward arrow color matching user prompt
	FLinearColor UpArrowGreen()     { return FLinearColor::FromSRGBColor(FColor(0x22, 0xc5, 0x5e)); }
	FLinearColor DownArrowOrange()  { return FLinearColor::FromSRGBColor(FColor(0xff, 0x5a, 0x1f)); }

	TSharedRef<SWidget> MakeProgStatRow(const FString& Label, int32 Val, int32 BaselineVal)
	{
		const int32 Diff = Val - BaselineVal;
		const bool bElite100 = YFTactics::IsEliteStat(Val);
		const FLinearColor ValCol = YFTactics::GetStatTierColor(Val, true);

		TSharedRef<SWidget> DeltaWidget = SNullWidget::NullWidget;
		if (Diff > 0)
		{
			DeltaWidget = SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 2.f, 0.f)
				[
					SNew(SYFVectorIcon).Icon(EYFIcon::ArrowUp).Color(UpArrowGreen()).Size(11.f)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("+%d"), Diff))).Font(FYFStyle::NumFont(10, true)).ColorAndOpacity(UpArrowGreen())
				];
		}
		else if (Diff < 0)
		{
			DeltaWidget = SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 2.f, 0.f)
				[
					SNew(SYFVectorIcon).Icon(EYFIcon::ArrowDown).Color(DownArrowOrange()).Size(11.f)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%d"), Diff))).Font(FYFStyle::NumFont(10, true)).ColorAndOpacity(DownArrowOrange())
				];
		}

		return SNew(SBox).Padding(FMargin(6.f, 4.5f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(STextBlock).Text(FText::FromString(Label)).Font(FYFStyle::Font(12, false))
						.ColorAndOpacity(Diff > 0 ? FLinearColor::White : (Diff < 0 ? FLinearColor::FromSRGBColor(FColor(0xfd, 0xba, 0x74)) : FLinearColor::FromSRGBColor(FColor(0xcb, 0xd5, 0xe1))))
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
					[
						DeltaWidget
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						bElite100
							? StaticCastSharedRef<SWidget>(
								SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(4.f))
								.BorderBackgroundColor(FLinearColor::FromSRGBColor(FColor(0x0f, 0x1d, 0x4d)))
								.Padding(FMargin(6.f, 1.f))
								[
									SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%d"), Val))).Font(FYFStyle::NumFont(14, true)).ColorAndOpacity(ValCol)
								])
							: StaticCastSharedRef<SWidget>(
								SNew(SBox).WidthOverride(34.f).HAlign(HAlign_Right)
								[
									SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%d"), Val))).Font(FYFStyle::NumFont(14, true)).ColorAndOpacity(ValCol)
								])
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
				[
					SNew(SBox).HeightOverride(1.f)
					[ SNew(SBorder).BorderImage(FYFStyle::WhiteBrush()).BorderBackgroundColor(Diff > 0 ? FYFStyle::WithAlpha(UpArrowGreen(), 0.35f) : (Diff < 0 ? FYFStyle::WithAlpha(DownArrowOrange(), 0.35f) : FLinearColor(1.f, 1.f, 1.f, 0.06f))) ]
				]
			];
	}
}

TSharedRef<SWidget> YFBuildPlayerProgressionView(const FYFViewCtx& Ctx)
{
	UYFootballGameInstance* GI = Ctx.GI;
	FYFUIState* St = Ctx.State;
	if (!GI || !St || GI->OwnedPlayers.Num() == 0) return SNullWidget::NullWidget;

	EnsureProgDraftInitialized(Ctx);

	const int32 OwnedIdx = St->ProgPlayerOwnedIdx;
	FFootballPlayerCard& RealP = GI->OwnedPlayers[OwnedIdx];
	const FCoachInfo Coach = GI->GetActiveCoach();

	// Recompute baseline when toggling coach boost so comparison always stays apples-to-apples!
	const FFootballPlayerCard BaselinePreview = BuildPreviewCard(RealP, St->ProgBaselineBuckets, St->ProgBaselineSkillPoints, Coach, St->bProgHighlightCoach);
	const FFootballPlayerCard DraftPreview = BuildPreviewCard(RealP, St->ProgDraftBuckets, St->ProgDraftSkillPoints, Coach, St->bProgHighlightCoach);
	const FPlayerMatchStats& Shown = DraftPreview.Stats;
	const FPlayerMatchStats& Base = BaselinePreview.Stats;

	const int32 OvrDiff = DraftPreview.OVR - BaselinePreview.OVR;
	const bool bDirty = (St->ProgDraftBuckets != RealP.AllocBuckets || St->ProgDraftSkillPoints != RealP.SkillPoints);
	const FSlateBrush* CardBrush = !RealP.ArtUrl.IsEmpty() ? Ctx.GetRemoteBrush(RealP.ArtUrl) : Ctx.GetCardBrush(RealP.CardFile);

	// ---- TOP IDENTITY BAR (leaves right room for global floating Back + Home buttons) ----
	TSharedRef<SWidget> HeaderBand = SNew(SYFNeoBox)
		.FillColor(FYFStyle::NavyDeep()).FillAlpha(0.92f).BorderColor(FYFStyle::Violet()).ShadowColor(FYFStyle::Ink())
		.ShadowOffset(FVector2D(4.f, 4.f)).ContentPadding(FMargin(16.f, 10.f)).UseBlur(true).BlurStrength(12.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 14.f, 0.f)
			[
				YFMakeCardArtBox(CardBrush, 58.f, 77.f)
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
					[ SNew(STextBlock).Text(FText::FromString(RealP.NameCN + TEXT(" · 球员加点"))).Font(FYFStyle::Font(21, true)).ColorAndOpacity(FLinearColor::White) ]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
					[ YFMakePill(YFTactics::PosToCN(RealP.Pos) + TEXT(" ") + RealP.Pos, FYFStyle::Lime(), FYFStyle::Ink(), 10, FYFStyle::Navy()) ]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
					[ YFMakePill(RealP.TacticalRole, FYFStyle::Violet(), FLinearColor::White, 10, FYFStyle::Lime()) ]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[ YFMakePill(FString::Printf(TEXT("Lv.%d / %d"), RealP.Level, RealP.MaxLevel), FYFStyle::NavySoft(), FYFStyle::Lime(), 10, FYFStyle::Violet()) ]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
					[ SNew(STextBlock).Text(FText::FromString(TEXT("预计总评"))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Lavender()) ]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
					[ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%d"), DraftPreview.OVR))).Font(FYFStyle::NumFont(20, true)).ColorAndOpacity(OvrDiff > 0 ? UpArrowGreen() : (OvrDiff < 0 ? DownArrowOrange() : FYFStyle::Lime())) ]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 16.f, 0.f)
					[
						OvrDiff != 0
							? StaticCastSharedRef<SWidget>(
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 2.f, 0.f)
								[ SNew(SYFVectorIcon).Icon(OvrDiff > 0 ? EYFIcon::ArrowUp : EYFIcon::ArrowDown).Color(OvrDiff > 0 ? UpArrowGreen() : DownArrowOrange()).Size(13.f) ]
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
								[ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%+d"), OvrDiff))).Font(FYFStyle::NumFont(12, true)).ColorAndOpacity(OvrDiff > 0 ? UpArrowGreen() : DownArrowOrange()) ])
							: StaticCastSharedRef<SWidget>(SNullWidget::NullWidget)
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
					[
						SNew(SYFNeoButton).Label(St->bProgHighlightCoach ? TEXT("教练加成：开") : TEXT("教练加成：关"))
						.Variant(St->bProgHighlightCoach ? EYFButtonVariant::Violet : EYFButtonVariant::DarkGhost)
						.MinHeight(26.f).FontSize(10).ShadowOffset(1.5f)
						.OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->bProgHighlightCoach = !Ctx.State->bProgHighlightCoach; Ctx.Refresh(); return FReply::Handled(); }))
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
					[
						SNew(SYFNeoButton).Label(FString::Printf(TEXT("每日训练 %d/2"), RealP.DailyTrainCount))
						.Variant(EYFButtonVariant::Lime).MinHeight(26.f).FontSize(10).ShadowOffset(1.5f)
						.OnClicked(FOnClicked::CreateLambda([Ctx, OwnedIdx]()
						{
							FString M;
							const int32 OldSP = Ctx.GI->OwnedPlayers[OwnedIdx].SkillPoints;
							const bool Ok = Ctx.GI->TrainPlayerDaily(OwnedIdx, M);
							if (Ok)
							{
								const int32 Gain = Ctx.GI->OwnedPlayers[OwnedIdx].SkillPoints - OldSP;
								Ctx.State->ProgDraftSkillPoints += Gain;
								Ctx.State->ProgBaselineSkillPoints += Gain;
							}
							Ctx.Toast(M, !Ok);
							Ctx.Refresh();
							return FReply::Handled();
						}))
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						bDirty
							? StaticCastSharedRef<SWidget>(YFMakePill(TEXT("未保存"), FYFStyle::Gold(), FYFStyle::Ink(), 10, FYFStyle::Navy()))
							: StaticCastSharedRef<SWidget>(SNullWidget::NullWidget)
					]
				]
			]
			// Reserved space for floating Back + Home icon overlay in top-right corner
			+ SHorizontalBox::Slot().AutoWidth() [ SNew(SBox).WidthOverride(132.f) ]
		];

	// ---- LEFT PANEL (~60%): Full 3-column 7-tier colored attributes table with live green ↑ / orange-red ↓ ----
	TSharedRef<SWidget> LeftStats = SNew(SYFNeoBox)
		.FillColor(FYFStyle::NavyDeep()).FillAlpha(0.92f).BorderColor(FYFStyle::Violet()).ShadowColor(FYFStyle::Navy())
		.ContentPadding(FMargin(16.f, 12.f)).UseBlur(true).BlurStrength(14.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
			[
				SNew(STextBlock).Text(FText::FromString(TEXT("属性预览"))).Font(FYFStyle::Font(13, true)).ColorAndOpacity(FYFStyle::Lime())
			]
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				SNew(SScrollBox)
				+ SScrollBox::Slot()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 10.f, 0.f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(4.f, 2.f) [ SNew(STextBlock).Text(FText::FromString(TEXT("进攻"))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Lime()) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeProgStatRow(TEXT("进攻跑位"), Shown.Positioning, Base.Positioning) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeProgStatRow(TEXT("射门终结"), Shown.Finishing,   Base.Finishing) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeProgStatRow(TEXT("射门力量"), Shown.ShotPower,   Base.ShotPower) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeProgStatRow(TEXT("远射弧线"), Shown.LongShot,    Base.LongShot) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeProgStatRow(TEXT("头球争顶"), Shown.Heading,     Base.Heading) ]
						+ SVerticalBox::Slot().AutoHeight().Padding(4.f, 8.f, 4.f, 2.f) [ SNew(STextBlock).Text(FText::FromString(TEXT("传控"))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Lime()) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeProgStatRow(TEXT("停球"),     Shown.FirstTouch,  Base.FirstTouch) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeProgStatRow(TEXT("控球"),     Shown.BallControl, Base.BallControl) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeProgStatRow(TEXT("地面短传"), Shown.ShortPass,   Base.ShortPass) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeProgStatRow(TEXT("长传转移"), Shown.LongPass,    Base.LongPass) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeProgStatRow(TEXT("穿透直塞"), Shown.ThroughPass, Base.ThroughPass) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeProgStatRow(TEXT("边路传中"), Shown.Crossing,    Base.Crossing) ]
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).Padding(6.f, 0.f, 10.f, 0.f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(4.f, 2.f) [ SNew(STextBlock).Text(FText::FromString(TEXT("盘带与视野"))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Lime()) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeProgStatRow(TEXT("突破盘带"), Shown.Dribbling,   Base.Dribbling) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeProgStatRow(TEXT("敏捷"),     Shown.Agility,     Base.Agility) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeProgStatRow(TEXT("平衡"),     Shown.Balance,     Base.Balance) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeProgStatRow(TEXT("视野"),     Shown.Vision,      Base.Vision) ]
						+ SVerticalBox::Slot().AutoHeight().Padding(4.f, 8.f, 4.f, 2.f) [ SNew(STextBlock).Text(FText::FromString(TEXT("身体"))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Lime()) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeProgStatRow(TEXT("冲刺速度"), Shown.Speed,       Base.Speed) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeProgStatRow(TEXT("起步爆发"), Shown.Burst,       Base.Burst) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeProgStatRow(TEXT("体能耐力"), Shown.Stamina,     Base.Stamina) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeProgStatRow(TEXT("对抗力量"), Shown.Strength,    Base.Strength) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeProgStatRow(TEXT("弹跳"),     Shown.Jumping,     Base.Jumping) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeProgStatRow(TEXT("脚下力量"), Shown.FootPower,   Base.FootPower) ]
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).Padding(6.f, 0.f, 0.f, 0.f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(4.f, 2.f) [ SNew(STextBlock).Text(FText::FromString(TEXT("防守"))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Lime()) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeProgStatRow(TEXT("抢断断球"),   Shown.Tackling,      Base.Tackling) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeProgStatRow(TEXT("滑铲"),       Shown.Sliding,       Base.Sliding) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeProgStatRow(TEXT("预判拦截"),   Shown.Interception,  Base.Interception) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeProgStatRow(TEXT("贴身盯人"),   Shown.Marking,       Base.Marking) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeProgStatRow(TEXT("防守意识"),   Shown.DefAwareness,  Base.DefAwareness) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeProgStatRow(TEXT("防守参与度"), Shown.DefEngagement, Base.DefEngagement) ]
						+ SVerticalBox::Slot().AutoHeight().Padding(4.f, 8.f, 4.f, 2.f) [ SNew(STextBlock).Text(FText::FromString(TEXT("门将"))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Lime()) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeProgStatRow(TEXT("守门员意识"), Shown.GKAwareness, Base.GKAwareness) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeProgStatRow(TEXT("守门员接球"), Shown.GKCatching,  Base.GKCatching) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeProgStatRow(TEXT("守门员反应"), Shown.GKReflexes,  Base.GKReflexes) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeProgStatRow(TEXT("守门员臂展"), Shown.GKReach,     Base.GKReach) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeProgStatRow(TEXT("守门员扑救"), Shown.GKSaving,    Base.GKSaving) ]
					]
				]
			]
		];

	// ---- RIGHT PANEL (~40%): Staged Draft Progression Controls ----
	TSharedRef<SVerticalBox> BucketList = SNew(SVerticalBox);
	for (int32 b = 0; b < YFTactics::NumProgressionBuckets; ++b)
	{
		const int32 Lv = St->ProgDraftBuckets[b];
		const int32 BaseLv = St->ProgBaselineBuckets.IsValidIndex(b) ? St->ProgBaselineBuckets[b] : Lv;
		const int32 LvDiff = Lv - BaseLv;
		const int32 NextCost = YFTactics::GetBucketLevelCost(Lv);
		const bool bCanAdd = (St->ProgDraftSkillPoints >= NextCost);

		BucketList->AddSlot().AutoHeight().Padding(0.f, 3.5f)
		[
			SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(7.f))
			.BorderBackgroundColor(LvDiff > 0 ? FYFStyle::WithAlpha(UpArrowGreen(), 0.16f) : (LvDiff < 0 ? FYFStyle::WithAlpha(DownArrowOrange(), 0.16f) : FYFStyle::WithAlpha(FYFStyle::SurfaceWhite(), 0.90f)))
			.Padding(FMargin(12.f, 8.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
						[ SNew(STextBlock).Text(FText::FromString(YFTactics::GetBucketName(b))).Font(FYFStyle::Font(13, true)).ColorAndOpacity(FYFStyle::Navy()) ]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%d 点"), NextCost))).Font(FYFStyle::Font(9, true)).ColorAndOpacity(FYFStyle::Violet()) ]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 4.f)
					[
						SNew(STextBlock).Text(FText::FromString(YFTactics::GetBucketHint(b))).Font(FYFStyle::Font(9)).ColorAndOpacity(FYFStyle::Muted())
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SYFStatBar).Value(Lv / 18.f).Height(6.f)
						.FillColor(LvDiff > 0 ? UpArrowGreen() : (LvDiff < 0 ? DownArrowOrange() : FYFStyle::Violet()))
						.TrackColor(FYFStyle::WithAlpha(FYFStyle::Navy(), 0.12f))
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f, 3.f, 0.f)
				[
					SNew(SYFNeoButton).Label(TEXT("-")).MinWidth(30.f).MinHeight(30.f).FontSize(13).ShadowOffset(1.5f).ContentPadding(FMargin(1.f))
					.Enabled(Lv > 0)
					.OnClicked(FOnClicked::CreateLambda([Ctx, b]()
					{
						if (Ctx.State->ProgDraftBuckets[b] > 0)
						{
							Ctx.State->ProgDraftBuckets[b]--;
							Ctx.State->ProgDraftSkillPoints += YFTactics::GetBucketLevelCost(Ctx.State->ProgDraftBuckets[b]);
							Ctx.Refresh();
						}
						return FReply::Handled();
					}))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4.f, 0.f)
				[
					SNew(SBox).WidthOverride(42.f).HAlign(HAlign_Center)
					[
						SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("+%d"), Lv)))
						.Font(FYFStyle::NumFont(14, true))
						.ColorAndOpacity(LvDiff > 0 ? UpArrowGreen() : (LvDiff < 0 ? DownArrowOrange() : FYFStyle::Navy()))
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(3.f, 0.f, 0.f, 0.f)
				[
					SNew(SYFNeoButton).Label(TEXT("+"))
					.Variant(bCanAdd ? EYFButtonVariant::Lime : EYFButtonVariant::Cream)
					.MinWidth(30.f).MinHeight(30.f).FontSize(13).ShadowOffset(1.5f).ContentPadding(FMargin(1.f))
					.Enabled(bCanAdd)
					.OnClicked(FOnClicked::CreateLambda([Ctx, b]()
					{
						const int32 Cost = YFTactics::GetBucketLevelCost(Ctx.State->ProgDraftBuckets[b]);
						if (Ctx.State->ProgDraftSkillPoints >= Cost)
						{
							Ctx.State->ProgDraftSkillPoints -= Cost;
							Ctx.State->ProgDraftBuckets[b]++;
							Ctx.Refresh();
						}
						return FReply::Handled();
					}))
				]
			]
		];
	}

	TSharedRef<SWidget> RightPanel = SNew(SYFNeoBox)
		.FillColor(FYFStyle::BgCream()).FillAlpha(0.92f).BorderColor(FYFStyle::Navy()).ShadowColor(FYFStyle::Violet())
		.ShadowOffset(FVector2D(4.f, 4.f)).ContentPadding(FMargin(16.f, 12.f)).UseBlur(true).BlurStrength(12.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(FText::FromString(TEXT("能力加点"))).Font(FYFStyle::Font(14, true)).ColorAndOpacity(FYFStyle::Navy()) ]
					+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("EXP %d / %d"), RealP.Exp, YFTactics::GetExpForNextLevel(RealP.Level)))).Font(FYFStyle::Font(10)).ColorAndOpacity(FYFStyle::Muted()) ]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					YFMakePill(FString::Printf(TEXT("剩余 %d 点"), St->ProgDraftSkillPoints), St->ProgDraftSkillPoints > 0 ? FYFStyle::Lime() : FYFStyle::Lavender(), FYFStyle::Ink(), 11, FYFStyle::Navy())
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 4.f, 0.f)
				[
					SNew(SYFNeoButton).Label(TEXT("推荐")).Variant(EYFButtonVariant::Violet).MinHeight(30.f).FontSize(10).ShadowOffset(1.5f)
					.OnClicked(FOnClicked::CreateLambda([Ctx, OwnedIdx]()
					{
						FFootballPlayerCard Temp = Ctx.GI->OwnedPlayers[OwnedIdx];
						Temp.AllocBuckets = Ctx.State->ProgDraftBuckets;
						Temp.SkillPoints = Ctx.State->ProgDraftSkillPoints;
						YFTactics::ApplyRecommendedBuckets(Temp);
						Ctx.State->ProgDraftBuckets = Temp.AllocBuckets;
						Ctx.State->ProgDraftSkillPoints = Temp.SkillPoints;
						Ctx.Refresh();
						return FReply::Handled();
					}))
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(4.f, 0.f)
				[
					SNew(SYFNeoButton).Label(TEXT("洗点")).Variant(EYFButtonVariant::Danger).MinHeight(30.f).FontSize(10).ShadowOffset(1.5f)
					.OnClicked(FOnClicked::CreateLambda([Ctx, OwnedIdx]()
					{
						FFootballPlayerCard Temp = Ctx.GI->OwnedPlayers[OwnedIdx];
						Temp.AllocBuckets = Ctx.State->ProgDraftBuckets;
						Temp.SkillPoints = Ctx.State->ProgDraftSkillPoints;
						YFTactics::ResetBuckets(Temp);
						Ctx.State->ProgDraftBuckets = Temp.AllocBuckets;
						Ctx.State->ProgDraftSkillPoints = Temp.SkillPoints;
						Ctx.Refresh();
						return FReply::Handled();
					}))
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(4.f, 0.f, 0.f, 0.f)
				[
					SNew(SYFNeoButton).Label(TEXT("撤销")).Variant(EYFButtonVariant::Cream).MinHeight(30.f).FontSize(10).ShadowOffset(1.5f)
					.Enabled(bDirty)
					.OnClicked(FOnClicked::CreateLambda([Ctx]()
					{
						Ctx.State->ProgDraftBuckets = Ctx.State->ProgBaselineBuckets;
						Ctx.State->ProgDraftSkillPoints = Ctx.State->ProgBaselineSkillPoints;
						Ctx.Refresh();
						return FReply::Handled();
					}))
				]
			]
			+ SVerticalBox::Slot().FillHeight(1.f) [ SNew(SScrollBox) + SScrollBox::Slot() [ BucketList ] ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)
			[
				SNew(SYFNeoButton)
				.Label(TEXT("保存"))
				.HasIcon(true).Icon(EYFIcon::Check)
				.Variant(bDirty ? EYFButtonVariant::Lime : EYFButtonVariant::Navy)
				.MinHeight(42.f).FontSize(13)
				.Enabled(bDirty)
				.OnClicked(FOnClicked::CreateLambda([Ctx, OwnedIdx]()
				{
					FFootballPlayerCard& P = Ctx.GI->OwnedPlayers[OwnedIdx];
					P.AllocBuckets = Ctx.State->ProgDraftBuckets;
					P.SkillPoints = Ctx.State->ProgDraftSkillPoints;
					YFTactics::RebuildCardStatsFromBase(P, nullptr);
					Ctx.GI->SaveLocalClubCache();
					Ctx.GI->PushPlayerStateToServer();
					// Reset baseline to newly saved state so arrows clear cleanly
					Ctx.State->bProgDraftActive = false;
					Ctx.Toast(FString::Printf(TEXT("已保存 %s 加点方案 · 总评 %d"), *P.NameCN, P.OVR));
					Ctx.Refresh();
					return FReply::Handled();
				}))
			]
		];

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f) [ HeaderBand ]
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.58f).Padding(0.f, 0.f, 12.f, 0.f) [ LeftStats ]
			+ SHorizontalBox::Slot().FillWidth(0.42f) [ RightPanel ]
		];
}
