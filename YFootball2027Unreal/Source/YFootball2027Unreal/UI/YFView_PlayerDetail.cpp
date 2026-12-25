#include "UI/YFViews.h"
#include "UI/FYFStyle.h"
#include "Data/YFootballGameInstance.h"
#include "Data/FootballTactics.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Rendering/DrawElements.h"

/** Mini vertical position-proficiency heatmap pitch (eFootball ref image 3 style) */
class SYFPosHeatmap : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SYFPosHeatmap) {}
		SLATE_ARGUMENT(FFootballPlayerCard, Card)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs) { Card = InArgs._Card; }
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(150.f, 176.f); }

	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&,
		FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle&, bool) const override
	{
		const FVector2D Sz = Geo.GetLocalSize();
		const FSlateBrush* W = FYFStyle::WhiteBrush();
		FSlateDrawElement::MakeBox(Out, LayerId, Geo.ToPaintGeometry(), W, ESlateDrawEffect::None, FLinearColor::FromSRGBColor(FColor(0x09, 0x16, 0x26)));
		++LayerId;

		// 13 position zone rectangles matching vertical pitch (top=ATT, bottom=GK)
		struct FZoneRect { const TCHAR* Pos; float X, Y, W, H; };
		static const FZoneRect Zones[] = {
			{ TEXT("LWF"), 0.05f, 0.06f, 0.27f, 0.20f },
			{ TEXT("CF"),  0.34f, 0.04f, 0.32f, 0.14f },
			{ TEXT("SS"),  0.34f, 0.19f, 0.32f, 0.13f },
			{ TEXT("RWF"), 0.68f, 0.06f, 0.27f, 0.20f },
			{ TEXT("LMF"), 0.05f, 0.30f, 0.27f, 0.26f },
			{ TEXT("AMF"), 0.34f, 0.34f, 0.32f, 0.14f },
			{ TEXT("CMF"), 0.34f, 0.49f, 0.32f, 0.14f },
			{ TEXT("RMF"), 0.68f, 0.30f, 0.27f, 0.26f },
			{ TEXT("DMF"), 0.34f, 0.64f, 0.32f, 0.13f },
			{ TEXT("LB"),  0.05f, 0.60f, 0.27f, 0.25f },
			{ TEXT("CB"),  0.34f, 0.78f, 0.32f, 0.11f },
			{ TEXT("RB"),  0.68f, 0.60f, 0.27f, 0.25f },
			{ TEXT("GK"),  0.34f, 0.90f, 0.32f, 0.08f },
		};
		for (const auto& Z : Zones)
		{
			const int32 Prof = YFTactics::GetPositionProficiency(Card, Z.Pos);
			if (Prof <= 0) continue;
			const FLinearColor Col = (Prof == 3)
				? FLinearColor::FromSRGBColor(FColor(0x16, 0xa3, 0x4a))
				: (Prof == 2 ? FLinearColor::FromSRGBColor(FColor(0x4a, 0xde, 0x80, 175)) : FLinearColor::FromSRGBColor(FColor(0x86, 0xef, 0xac, 95)));
			FSlateDrawElement::MakeBox(Out, LayerId,
				Geo.ToPaintGeometry(FVector2f(Z.W * Sz.X, Z.H * Sz.Y), FSlateLayoutTransform(FVector2f(Z.X * Sz.X, Z.Y * Sz.Y))),
				W, ESlateDrawEffect::None, Col);
		}
		++LayerId;

		// White chalk pitch lines over heatmap
		const FLinearColor Chalk(1.f, 1.f, 1.f, 0.48f);
		FSlateDrawElement::MakeLines(Out, LayerId, Geo.ToPaintGeometry(), TArray<FVector2D>{ { 4.f, 4.f }, { Sz.X - 4.f, 4.f }, { Sz.X - 4.f, Sz.Y - 4.f }, { 4.f, Sz.Y - 4.f }, { 4.f, 4.f } }, ESlateDrawEffect::None, Chalk, true, 1.3f);
		FSlateDrawElement::MakeLines(Out, LayerId, Geo.ToPaintGeometry(), TArray<FVector2D>{ { 4.f, Sz.Y * 0.5f }, { Sz.X - 4.f, Sz.Y * 0.5f } }, ESlateDrawEffect::None, Chalk, true, 1.1f);
		FSlateDrawElement::MakeLines(Out, LayerId, Geo.ToPaintGeometry(), TArray<FVector2D>{ { Sz.X * 0.25f, 4.f }, { Sz.X * 0.25f, Sz.Y * 0.17f }, { Sz.X * 0.75f, Sz.Y * 0.17f }, { Sz.X * 0.75f, 4.f } }, ESlateDrawEffect::None, Chalk, true, 1.0f);
		FSlateDrawElement::MakeLines(Out, LayerId, Geo.ToPaintGeometry(), TArray<FVector2D>{ { Sz.X * 0.25f, Sz.Y - 4.f }, { Sz.X * 0.25f, Sz.Y * 0.83f }, { Sz.X * 0.75f, Sz.Y * 0.83f }, { Sz.X * 0.75f, Sz.Y - 4.f } }, ESlateDrawEffect::None, Chalk, true, 1.0f);
		return LayerId + 1;
	}

private:
	FFootballPlayerCard Card;
};

static TSharedRef<SWidget> MakeDetailStatRow(const FString& Label, int32 Val, int32 Delta)
{
	const bool bElite100 = YFTactics::IsEliteStat(Val);
	const FLinearColor ValCol = YFTactics::GetStatTierColor(Val, true);
	return SNew(SBox).Padding(FMargin(6.f, 4.5f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(FText::FromString(Label)).Font(FYFStyle::Font(12, false)).ColorAndOpacity(FLinearColor::FromSRGBColor(FColor(0xcb, 0xd5, 0xe1)))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4.f, 0.f)
				[
					Delta > 0
						? StaticCastSharedRef<SWidget>(SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("+%d"), Delta))).Font(FYFStyle::NumFont(10, true)).ColorAndOpacity(FYFStyle::Lime()))
						: StaticCastSharedRef<SWidget>(SNullWidget::NullWidget)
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
							SNew(SBox).WidthOverride(36.f).HAlign(HAlign_Right)
							[
								SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%d"), Val))).Font(FYFStyle::NumFont(14, true)).ColorAndOpacity(ValCol)
							])
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
			[
				SNew(SBox).HeightOverride(1.f)
				[ SNew(SBorder).BorderImage(FYFStyle::WhiteBrush()).BorderBackgroundColor(FLinearColor(1.f, 1.f, 1.f, 0.06f)) ]
			]
		];
}

TSharedRef<SWidget> YFBuildPlayerDetailView(const FYFViewCtx& Ctx)
{
	UYFootballGameInstance* GI = Ctx.GI;
	FYFUIState* St = Ctx.State;
	if (!GI || !St || GI->OwnedPlayers.Num() == 0) return SNullWidget::NullWidget;

	St->DetailPlayerOwnedIdx = FMath::Clamp(St->DetailPlayerOwnedIdx, 0, GI->OwnedPlayers.Num() - 1);
	const int32 OwnedIdx = St->DetailPlayerOwnedIdx;
	FFootballPlayerCard& P = GI->OwnedPlayers[OwnedIdx];
	YFTactics::EnsureCardDefaults(P);
	const FCoachInfo Coach = GI->GetActiveCoach();
	const FPlayerMatchStats Shown = St->bDetailHighlightCoach ? YFTactics::GetDisplayStatsWithCoach(P, Coach) : P.Stats;
	const FSlateBrush* CardBrush = !P.ArtUrl.IsEmpty() ? Ctx.GetRemoteBrush(P.ArtUrl) : Ctx.GetCardBrush(P.CardFile);

	// Helper to show top delta relative to card base stats
	auto D = [](int32 Cur, int32 Base) { return FMath::Max(0, Cur - Base); };

	// ---- TOP SECTION (24% height): Left full card art + Right identity metadata ----
	TSharedRef<SWidget> TopBand = SNew(SYFNeoBox)
		.FillColor(FYFStyle::NavyDeep()).FillAlpha(0.92f).BorderColor(FYFStyle::Violet()).ShadowColor(FYFStyle::Ink())
		.ShadowOffset(FVector2D(4.f, 4.f)).ContentPadding(FMargin(16.f, 12.f)).UseBlur(true).BlurStrength(12.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 18.f, 0.f)
			[
				SNew(SOverlay)
				+ SOverlay::Slot() [ YFMakeCardArtBox(CardBrush, 108.f, 144.f) ]
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(4.f)
				[
					SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(4.f)).BorderBackgroundColor(FYFStyle::WithAlpha(FYFStyle::NavyDeep(), 0.92f)).Padding(FMargin(5.f, 1.f))
					[ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%d"), P.OVR))).Font(FYFStyle::NumFont(14, true)).ColorAndOpacity(P.OVR >= 100 ? FLinearColor::FromSRGBColor(FColor(0x93, 0xc5, 0xfd)) : FYFStyle::Lime()) ]
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
					[ SNew(STextBlock).Text(FText::FromString(P.NameCN)).Font(FYFStyle::Font(24, true)).ColorAndOpacity(FLinearColor::White) ]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
					[ YFMakePill(YFTactics::PosToCN(P.Pos) + TEXT(" ") + P.Pos, FYFStyle::Lime(), FYFStyle::Ink(), 10, FYFStyle::Navy()) ]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
					[ YFMakePill(P.TacticalRole, FYFStyle::Violet(), FLinearColor::White, 10, FYFStyle::Lime()) ]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[ YFMakePill(P.Series, FYFStyle::SeriesAccent(P.Series), FLinearColor::White, 9, FYFStyle::SeriesEdge(P.Series)) ]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 8.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 20.f, 0.f) [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("原属：%s"), *P.ClubCN))).Font(FYFStyle::Font(12, true)).ColorAndOpacity(FYFStyle::Lavender()) ]
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 20.f, 0.f) [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("身高：%d 厘米"), P.HeightCm))).Font(FYFStyle::Font(12)).ColorAndOpacity(FLinearColor::White) ]
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 20.f, 0.f) [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("体重：%d 公斤"), P.WeightKg))).Font(FYFStyle::Font(12)).ColorAndOpacity(FLinearColor::White) ]
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 20.f, 0.f) [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("年龄：%d 岁"), P.Age))).Font(FYFStyle::Font(12)).ColorAndOpacity(FLinearColor::White) ]
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 20.f, 0.f) [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("惯用脚：%s"), P.bLeftFoot ? TEXT("左脚") : TEXT("右脚")))).Font(FYFStyle::Font(12)).ColorAndOpacity(FLinearColor::White) ]
					+ SHorizontalBox::Slot().AutoWidth() [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("精力：%.0f%%"), P.Energy))).Font(FYFStyle::Font(12, true)).ColorAndOpacity(P.Energy >= 70.f ? FYFStyle::Lime() : FYFStyle::Pink()) ]
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
					[ YFMakePill(FString::Printf(TEXT("Lv.%d / %d"), P.Level, P.MaxLevel), FYFStyle::NavySoft(), FYFStyle::Lime(), 10, FYFStyle::Violet()) ]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
					[ YFMakePill(FString::Printf(TEXT("可用技能点 %d"), P.SkillPoints), P.SkillPoints > 0 ? FYFStyle::Lime() : FYFStyle::NavySoft(), P.SkillPoints > 0 ? FYFStyle::Ink() : FYFStyle::Lavender(), 10, FYFStyle::Navy()) ]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
					[
						SNew(SYFNeoButton).Label(St->bDetailHighlightCoach ? TEXT("教练加成：开") : TEXT("教练加成：关"))
						.Variant(St->bDetailHighlightCoach ? EYFButtonVariant::Violet : EYFButtonVariant::DarkGhost)
						.MinHeight(26.f).FontSize(10).ShadowOffset(1.5f)
						.OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->bDetailHighlightCoach = !Ctx.State->bDetailHighlightCoach; Ctx.Refresh(); return FReply::Handled(); }))
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SYFNeoButton).Label(FString::Printf(TEXT("每日训练 %d/2"), P.DailyTrainCount)).Variant(EYFButtonVariant::Lime).MinHeight(26.f).FontSize(10).ShadowOffset(1.5f)
						.OnClicked(FOnClicked::CreateLambda([Ctx, OwnedIdx]() { FString M; const bool Ok = Ctx.GI->TrainPlayerDaily(OwnedIdx, M); Ctx.Toast(M, !Ok); Ctx.Refresh(); return FReply::Handled(); }))
					]
					+ SHorizontalBox::Slot().FillWidth(1.f) [ SNew(SSpacer) ]
					+ SHorizontalBox::Slot().AutoWidth() [ SNew(SBox).WidthOverride(132.f) ]
				]
			]
		];

	// ---- BOTTOM SECTION (74%+ height): Left Heatmap & Mode Tabs | Right 3-column 7-tier colored attributes / Progression / Skills ----
	TSharedRef<SWidget> BottomRight = SNullWidget::NullWidget;
	if (St->DetailBottomMode == 0)
	{
		// Exact 3-column layout matching ref image 3 & doc/29 + exact 7-tier colors!
		const auto& B = P.BaseStats;
		BottomRight = SNew(SVerticalBox)
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				SNew(SScrollBox)
				+ SScrollBox::Slot()
				[
					SNew(SHorizontalBox)
					// Col 1: 进攻 + 传控
					+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 16.f, 0.f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(4.f, 2.f) [ SNew(STextBlock).Text(FText::FromString(TEXT("进攻"))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Lime()) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeDetailStatRow(TEXT("进攻跑位"), Shown.Positioning, D(Shown.Positioning, B.Positioning)) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeDetailStatRow(TEXT("射门终结"), Shown.Finishing,   D(Shown.Finishing, B.Finishing)) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeDetailStatRow(TEXT("射门力量"), Shown.ShotPower,   D(Shown.ShotPower, B.ShotPower)) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeDetailStatRow(TEXT("远射弧线"), Shown.LongShot,    D(Shown.LongShot, B.LongShot)) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeDetailStatRow(TEXT("头球争顶"), Shown.Heading,     D(Shown.Heading, B.Heading)) ]
						+ SVerticalBox::Slot().AutoHeight().Padding(4.f, 10.f, 4.f, 2.f) [ SNew(STextBlock).Text(FText::FromString(TEXT("传控"))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Lime()) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeDetailStatRow(TEXT("停球"),     Shown.FirstTouch,  D(Shown.FirstTouch, B.FirstTouch)) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeDetailStatRow(TEXT("控球"),     Shown.BallControl, D(Shown.BallControl, B.BallControl)) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeDetailStatRow(TEXT("地面短传"), Shown.ShortPass,   D(Shown.ShortPass, B.ShortPass)) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeDetailStatRow(TEXT("长传转移"), Shown.LongPass,    D(Shown.LongPass, B.LongPass)) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeDetailStatRow(TEXT("穿透直塞"), Shown.ThroughPass, D(Shown.ThroughPass, B.ThroughPass)) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeDetailStatRow(TEXT("边路传中"), Shown.Crossing,    D(Shown.Crossing, B.Crossing)) ]
					]
					// Col 2: 盘带 + 身体
					+ SHorizontalBox::Slot().FillWidth(1.f).Padding(8.f, 0.f, 16.f, 0.f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(4.f, 2.f) [ SNew(STextBlock).Text(FText::FromString(TEXT("盘带与视野"))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Lime()) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeDetailStatRow(TEXT("突破盘带"), Shown.Dribbling,   D(Shown.Dribbling, B.Dribbling)) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeDetailStatRow(TEXT("敏捷"),     Shown.Agility,     D(Shown.Agility, B.Agility)) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeDetailStatRow(TEXT("平衡"),     Shown.Balance,     D(Shown.Balance, B.Balance)) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeDetailStatRow(TEXT("视野"),     Shown.Vision,      D(Shown.Vision, B.Vision)) ]
						+ SVerticalBox::Slot().AutoHeight().Padding(4.f, 10.f, 4.f, 2.f) [ SNew(STextBlock).Text(FText::FromString(TEXT("身体"))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Lime()) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeDetailStatRow(TEXT("冲刺速度"), Shown.Speed,       D(Shown.Speed, B.Speed)) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeDetailStatRow(TEXT("起步爆发"), Shown.Burst,       D(Shown.Burst, B.Burst)) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeDetailStatRow(TEXT("体能耐力"), Shown.Stamina,     D(Shown.Stamina, B.Stamina)) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeDetailStatRow(TEXT("对抗力量"), Shown.Strength,    D(Shown.Strength, B.Strength)) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeDetailStatRow(TEXT("弹跳"),     Shown.Jumping,     D(Shown.Jumping, B.Jumping)) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeDetailStatRow(TEXT("脚下力量"), Shown.FootPower,   D(Shown.FootPower, B.FootPower)) ]
					]
					// Col 3: 防守 + 门将
					+ SHorizontalBox::Slot().FillWidth(1.f).Padding(8.f, 0.f, 0.f, 0.f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(4.f, 2.f) [ SNew(STextBlock).Text(FText::FromString(TEXT("防守"))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Lime()) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeDetailStatRow(TEXT("抢断断球"),   Shown.Tackling,      D(Shown.Tackling, B.Tackling)) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeDetailStatRow(TEXT("滑铲"),       Shown.Sliding,       D(Shown.Sliding, B.Sliding)) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeDetailStatRow(TEXT("预判拦截"),   Shown.Interception,  D(Shown.Interception, B.Interception)) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeDetailStatRow(TEXT("贴身盯人"),   Shown.Marking,       D(Shown.Marking, B.Marking)) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeDetailStatRow(TEXT("防守意识"),   Shown.DefAwareness,  D(Shown.DefAwareness, B.DefAwareness)) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeDetailStatRow(TEXT("防守参与度"), Shown.DefEngagement, D(Shown.DefEngagement, B.DefEngagement)) ]
						+ SVerticalBox::Slot().AutoHeight().Padding(4.f, 10.f, 4.f, 2.f) [ SNew(STextBlock).Text(FText::FromString(TEXT("门将"))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Lime()) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeDetailStatRow(TEXT("守门员意识"), Shown.GKAwareness, D(Shown.GKAwareness, B.GKAwareness)) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeDetailStatRow(TEXT("守门员接球"), Shown.GKCatching,  D(Shown.GKCatching, B.GKCatching)) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeDetailStatRow(TEXT("守门员反应"), Shown.GKReflexes,  D(Shown.GKReflexes, B.GKReflexes)) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeDetailStatRow(TEXT("守门员臂展"), Shown.GKReach,     D(Shown.GKReach, B.GKReach)) ]
						+ SVerticalBox::Slot().AutoHeight() [ MakeDetailStatRow(TEXT("守门员扑救"), Shown.GKSaving,    D(Shown.GKSaving, B.GKSaving)) ]
					]
				]
			];
	}
	else if (St->DetailBottomMode == 1)
	{
		// Escalating Skill Point Allocation + Experience Progress
		TSharedRef<SVerticalBox> BucketsBox = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("经验 %d / %d  ·  剩余技能点 %d"), P.Exp, YFTactics::GetExpForNextLevel(P.Level), P.SkillPoints)))
					.Font(FYFStyle::Font(12, true)).ColorAndOpacity(FYFStyle::Lime())
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f)
				[ SNew(SYFNeoButton).Label(TEXT("一键推荐加点")).Variant(EYFButtonVariant::Violet).MinHeight(30.f).FontSize(10).OnClicked(FOnClicked::CreateLambda([Ctx, OwnedIdx]() { YFTactics::ApplyRecommendedBuckets(Ctx.GI->OwnedPlayers[OwnedIdx]); Ctx.GI->SaveLocalClubCache(); Ctx.GI->PushPlayerStateToServer(); Ctx.Refresh(); return FReply::Handled(); })) ]
				+ SHorizontalBox::Slot().AutoWidth()
				[ SNew(SYFNeoButton).Label(TEXT("洗点重置")).Variant(EYFButtonVariant::Danger).MinHeight(30.f).FontSize(10).OnClicked(FOnClicked::CreateLambda([Ctx, OwnedIdx]() { YFTactics::ResetBuckets(Ctx.GI->OwnedPlayers[OwnedIdx]); Ctx.GI->SaveLocalClubCache(); Ctx.GI->PushPlayerStateToServer(); Ctx.Refresh(); return FReply::Handled(); })) ]
			];
		for (int32 b = 0; b < YFTactics::NumProgressionBuckets; ++b)
		{
			const int32 Lv = P.AllocBuckets[b];
			const int32 NextCost = YFTactics::GetBucketLevelCost(Lv);
			BucketsBox->AddSlot().AutoHeight().Padding(0.f, 4.f)
			[
				SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(6.f)).BorderBackgroundColor(FYFStyle::WithAlpha(FYFStyle::NavySoft(), 0.72f)).Padding(FMargin(12.f, 8.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center) [ SNew(SBox).WidthOverride(84.f) [ SNew(STextBlock).Text(FText::FromString(YFTactics::GetBucketName(b))).Font(FYFStyle::Font(13, true)).ColorAndOpacity(FLinearColor::White) ] ]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center) [ SNew(STextBlock).Text(FText::FromString(YFTactics::GetBucketHint(b))).Font(FYFStyle::Font(10)).ColorAndOpacity(FYFStyle::Lavender()) ]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f) [ SNew(SBox).WidthOverride(160.f) [ SNew(SYFStatBar).Value(Lv / 18.f).Height(9.f).FillColor(FYFStyle::Lime()).TrackColor(FYFStyle::WithAlpha(FLinearColor::White, 0.16f)) ] ]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f) [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("下级需 %d 点"), NextCost))).Font(FYFStyle::Font(10, true)).ColorAndOpacity(FYFStyle::Gold()) ]
					+ SHorizontalBox::Slot().AutoWidth().Padding(3.f, 0.f) [ SNew(SYFNeoButton).Label(TEXT("-")).MinWidth(28.f).MinHeight(28.f).FontSize(12).ShadowOffset(1.5f).Enabled(Lv > 0).OnClicked(FOnClicked::CreateLambda([Ctx, OwnedIdx, b]() { YFTactics::TryDecrementBucket(Ctx.GI->OwnedPlayers[OwnedIdx], b); Ctx.GI->SaveLocalClubCache(); Ctx.Refresh(); return FReply::Handled(); })) ]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f) [ SNew(SBox).WidthOverride(30.f).HAlign(HAlign_Center) [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("+%d"), Lv))).Font(FYFStyle::NumFont(13, true)).ColorAndOpacity(FYFStyle::Lime()) ] ]
					+ SHorizontalBox::Slot().AutoWidth().Padding(3.f, 0.f) [ SNew(SYFNeoButton).Label(TEXT("+")).Variant(P.SkillPoints >= NextCost ? EYFButtonVariant::Lime : EYFButtonVariant::DarkGhost).MinWidth(28.f).MinHeight(28.f).FontSize(12).ShadowOffset(1.5f).OnClicked(FOnClicked::CreateLambda([Ctx, OwnedIdx, b]() { FString Err; if (!YFTactics::TryAllocateBucket(Ctx.GI->OwnedPlayers[OwnedIdx], b, Err)) Ctx.Toast(Err, true); else { Ctx.GI->SaveLocalClubCache(); Ctx.GI->PushPlayerStateToServer(); } Ctx.Refresh(); return FReply::Handled(); })) ]
				]
			];
		}
		BottomRight = BucketsBox;
	}
	else
	{
		TSharedRef<SWrapBox> Skills = SNew(SWrapBox).UseAllottedSize(true);
		for (const FString& S : P.Skills) Skills->AddSlot().Padding(4.f) [ YFMakePill(S, FYFStyle::Violet(), FLinearColor::White, 11, FYFStyle::Lime()) ];
		for (const FString& T : P.AITraits) Skills->AddSlot().Padding(4.f) [ YFMakePill(T, FYFStyle::NavySoft(), FYFStyle::Lime(), 11, FYFStyle::Lavender()) ];
		BottomRight = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f) [ SNew(STextBlock).Text(FText::FromString(TEXT("技能与 AI 特性"))).Font(FYFStyle::Font(13, true)).ColorAndOpacity(FYFStyle::Lime()) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 16.f) [ Skills ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f) [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("本赛季出场 %d · 进球 %d · 助攻 %d · 身价 %s"), P.SeasonApps, P.SeasonGoals, P.SeasonAssists, *FYFStyle::FormatEur(P.MarketValueEur)))).Font(FYFStyle::Font(12, true)).ColorAndOpacity(FLinearColor::White) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f) [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%s · %s"), *P.TacticalRole, *YFTactics::GetRoleDescription(P.TacticalRole)))).Font(FYFStyle::Font(12)).ColorAndOpacity(FYFStyle::Lavender()) ];
	}

	return SNew(SVerticalBox)
		// Top 26%
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f) [ TopBand ]
		// Bottom 74%+
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SNew(SHorizontalBox)
			// Left compact column: Proficiency heatmap + mode switches
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 12.f, 0.f)
			[
				SNew(SBox).WidthOverride(196.f)
				[
					SNew(SYFNeoBox).FillColor(FYFStyle::NavyDeep()).FillAlpha(0.90f).BorderColor(FYFStyle::Navy()).ShadowColor(FYFStyle::Violet()).ContentPadding(FMargin(14.f)).UseBlur(true).BlurStrength(12.f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 6.f) [ SNew(STextBlock).Text(FText::FromString(TEXT("位置热区"))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Lime()) ]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 12.f) [ SNew(SYFPosHeatmap).Card(P) ]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f) [ SNew(SYFNeoButton).Label(TEXT("能力数值")).Active(St->DetailBottomMode == 0).MinHeight(34.f).FontSize(11).OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->DetailBottomMode = 0; Ctx.Refresh(); return FReply::Handled(); })) ]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f) [ SNew(SYFNeoButton).Label(TEXT("加点")).Variant(EYFButtonVariant::Lime).MinHeight(34.f).FontSize(11).OnClicked(FOnClicked::CreateLambda([Ctx, OwnedIdx]() { Ctx.OpenPlayerProgression(OwnedIdx, Ctx.State->DetailPlayerSlotIdx); return FReply::Handled(); })) ]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f) [ SNew(SYFNeoButton).Label(TEXT("技能与生涯")).Active(St->DetailBottomMode == 2).MinHeight(34.f).FontSize(11).OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->DetailBottomMode = 2; Ctx.Refresh(); return FReply::Handled(); })) ]
						+ SVerticalBox::Slot().FillHeight(1.f) [ SNew(SSpacer) ]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 3.f, 0.f) [ SNew(SYFNeoButton).Label(TEXT("← 上位")).Variant(EYFButtonVariant::DarkGhost).MinHeight(28.f).FontSize(9).ContentPadding(FMargin(4.f, 2.f)).OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->DetailPlayerOwnedIdx = (Ctx.State->DetailPlayerOwnedIdx - 1 + Ctx.GI->OwnedPlayers.Num()) % Ctx.GI->OwnedPlayers.Num(); Ctx.Refresh(); return FReply::Handled(); })) ]
							+ SHorizontalBox::Slot().FillWidth(1.f).Padding(3.f, 0.f, 0.f, 0.f) [ SNew(SYFNeoButton).Label(TEXT("下位 →")).Variant(EYFButtonVariant::DarkGhost).MinHeight(28.f).FontSize(9).ContentPadding(FMargin(4.f, 2.f)).OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->DetailPlayerOwnedIdx = (Ctx.State->DetailPlayerOwnedIdx + 1) % Ctx.GI->OwnedPlayers.Num(); Ctx.Refresh(); return FReply::Handled(); })) ]
						]
					]
				]
			]
			// Right main 70%+ dark navy 3-col attribute table (exact ref image 3 style!)
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNew(SYFNeoBox).FillColor(FYFStyle::NavyDeep()).FillAlpha(0.92f).BorderColor(FYFStyle::Violet()).ShadowColor(FYFStyle::Navy()).ContentPadding(FMargin(18.f, 14.f)).UseBlur(true).BlurStrength(14.f)
				[ BottomRight ]
			]
		];
}
