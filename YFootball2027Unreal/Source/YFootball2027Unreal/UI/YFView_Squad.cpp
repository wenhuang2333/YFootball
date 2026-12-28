#include "UI/YFViews.h"
#include "UI/FYFStyle.h"
#include "Data/YFootballGameInstance.h"
#include "Data/FootballTactics.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Text/STextBlock.h"
#include "Input/DragAndDrop.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

namespace
{
	constexpr float PitchLogicalW = 640.f;
	constexpr float PitchLogicalH = 790.f;
	constexpr float SlotBoxW = 88.f;
	constexpr float SlotBoxH = 108.f;

	FString ShortPlayerDisplayName(const FString& Full)
	{
		FString N = Full;
		int32 Dot = INDEX_NONE;
		if (N.Len() > 4 && N.FindLastChar(TEXT('·'), Dot) && Dot < N.Len() - 1) N = N.Mid(Dot + 1);
		N.RemoveFromEnd(TEXT("-"));
		N.RemoveFromEnd(TEXT("·"));
		return N.Left(6);
	}

	// Unified Home-attacks-TOP coordinate conversion (+X up, +Y left)
	FVector2D NormToPitchPx(float NormX, float NormY)
	{
		const float U = 0.5f - (NormY / 0.92f);
		const float V = (0.44f - NormX) / 0.95f;
		return FVector2D(U * PitchLogicalW, V * PitchLogicalH);
	}

	FVector2D PitchPxToNorm(const FVector2D& Px)
	{
		const float U = Px.X / PitchLogicalW;
		const float V = Px.Y / PitchLogicalH;
		return FVector2D(0.44f - V * 0.95f, (0.5f - U) * 0.92f);
	}

	FLinearColor ProfColor(int32 Prof)
	{
		if (Prof >= 3) return FYFStyle::Lime();
		if (Prof == 2) return FYFStyle::Gold();
		if (Prof == 1) return FLinearColor::FromSRGBColor(FColor(0xf9, 0x73, 0x16));
		return FYFStyle::Danger();
	}
}

/** Drag payload carrying a player (OwnedIdx) from Bench / Locker drawer or another pitch slot */
class FYFPlayerDragOp : public FDragDropOperation
{
public:
	DRAG_DROP_OPERATOR_TYPE(FYFPlayerDragOp, FDragDropOperation)
	int32 OwnedIdx = -1;
	int32 FromSlotIdx = -1;
	FString PlayerName;

	static TSharedRef<FYFPlayerDragOp> New(int32 InOwnedIdx, int32 InFromSlot, const FString& InName)
	{
		TSharedRef<FYFPlayerDragOp> Op = MakeShared<FYFPlayerDragOp>();
		Op->OwnedIdx = InOwnedIdx;
		Op->FromSlotIdx = InFromSlot;
		Op->PlayerName = InName;
		Op->Construct();
		return Op;
	}

	virtual TSharedPtr<SWidget> GetDefaultDecorator() const override
	{
		return SNew(SYFNeoBox)
			.FillColor(FYFStyle::NavyDeep()).FillAlpha(0.92f)
			.BorderColor(FYFStyle::Lime()).ShadowColor(FYFStyle::Violet())
			.ShadowOffset(FVector2D(2.f, 2.f)).CornerRadius(7.f)
			.ContentPadding(FMargin(10.f, 5.f)).UseBlur(false)
			[
				SNew(STextBlock).Text(FText::FromString(TEXT("⇄  ") + PlayerName))
				.Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Lime())
			];
	}
};

/** Vertical eFootball Pitch Backdrop — own goal bottom (GK), opponent goal top (ATT), zone guide lines during edit */
class SYFVerticalPitchBackdrop : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SYFVerticalPitchBackdrop)
		: _bShowZones(false)
	{}
		SLATE_ARGUMENT(bool, bShowZones)
		SLATE_ARGUMENT(TArray<FVector2D>, NormPositions)
		SLATE_ARGUMENT(TArray<int32>, Stars)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs)
	{
		bShowZones = InArgs._bShowZones;
		PosList = InArgs._NormPositions;
		StarList = InArgs._Stars;
	}

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(PitchLogicalW, PitchLogicalH); }

	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&,
		FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle&, bool) const override
	{
		const FVector2D Sz = Geo.GetLocalSize();
		const FSlateBrush* W = FYFStyle::WhiteBrush();

		// Horizontal mowing stripes for vertical pitch
		constexpr int32 Stripes = 12;
		const float SH = Sz.Y / Stripes;
		for (int32 i = 0; i < Stripes; ++i)
		{
			FSlateDrawElement::MakeBox(Out, LayerId,
				Geo.ToPaintGeometry(FVector2f(Sz.X, SH + 1.f), FSlateLayoutTransform(FVector2f(0.f, i * SH))),
				W, ESlateDrawEffect::None, (i % 2 == 0) ? FYFStyle::PitchLight() : FYFStyle::PitchDark());
		}
		++LayerId;

		// Subtle zone tint guides during Position Edit mode
		if (bShowZones)
		{
			const float AttEndY = (0.44f - 0.17f) / 0.95f * Sz.Y;
			const float MidEndY = (0.44f - (-0.18f)) / 0.95f * Sz.Y;
			FSlateDrawElement::MakeBox(Out, LayerId, Geo.ToPaintGeometry(FVector2f(Sz.X, AttEndY), FSlateLayoutTransform(FVector2f(0.f, 0.f))),
				W, ESlateDrawEffect::None, FYFStyle::WithAlpha(FYFStyle::Pink(), 0.12f));
			FSlateDrawElement::MakeBox(Out, LayerId, Geo.ToPaintGeometry(FVector2f(Sz.X, MidEndY - AttEndY), FSlateLayoutTransform(FVector2f(0.f, AttEndY))),
				W, ESlateDrawEffect::None, FYFStyle::WithAlpha(FYFStyle::Lime(), 0.08f));
			FSlateDrawElement::MakeBox(Out, LayerId, Geo.ToPaintGeometry(FVector2f(Sz.X, Sz.Y - MidEndY), FSlateLayoutTransform(FVector2f(0.f, MidEndY))),
				W, ESlateDrawEffect::None, FYFStyle::WithAlpha(FYFStyle::Lavender(), 0.11f));
			FSlateDrawElement::MakeLines(Out, LayerId, Geo.ToPaintGeometry(), TArray<FVector2D>{ { 0.f, AttEndY }, { Sz.X, AttEndY } }, ESlateDrawEffect::None, FYFStyle::WithAlpha(FYFStyle::Lime(), 0.45f), true, 1.5f);
			FSlateDrawElement::MakeLines(Out, LayerId, Geo.ToPaintGeometry(), TArray<FVector2D>{ { 0.f, MidEndY }, { Sz.X, MidEndY } }, ESlateDrawEffect::None, FYFStyle::WithAlpha(FYFStyle::Lime(), 0.45f), true, 1.5f);
			++LayerId;
		}

		// Crisp vertical chalk markings
		const FLinearColor Chalk(0.95f, 0.99f, 0.95f, 0.68f);
		const float Pad = 16.f;
		const float PW = Sz.X - Pad * 2.f;
		const float PH = Sz.Y - Pad * 2.f;
		// Outer touchlines
		FSlateDrawElement::MakeLines(Out, LayerId, Geo.ToPaintGeometry(),
			TArray<FVector2D>{ { Pad, Pad }, { Sz.X - Pad, Pad }, { Sz.X - Pad, Sz.Y - Pad }, { Pad, Sz.Y - Pad }, { Pad, Pad } },
			ESlateDrawEffect::None, Chalk, true, 2.2f);
		// Halfway line
		FSlateDrawElement::MakeLines(Out, LayerId, Geo.ToPaintGeometry(),
			TArray<FVector2D>{ { Pad, Sz.Y * 0.5f }, { Sz.X - Pad, Sz.Y * 0.5f } },
			ESlateDrawEffect::None, Chalk, true, 1.8f);
		// Top Opponent Penalty Box & Goal
		const float BoxW = PW * 0.52f;
		const float BoxH = PH * 0.16f;
		const float SmallW = PW * 0.24f;
		const float SmallH = PH * 0.06f;
		FSlateDrawElement::MakeLines(Out, LayerId, Geo.ToPaintGeometry(),
			TArray<FVector2D>{ { Sz.X * 0.5f - BoxW * 0.5f, Pad }, { Sz.X * 0.5f - BoxW * 0.5f, Pad + BoxH }, { Sz.X * 0.5f + BoxW * 0.5f, Pad + BoxH }, { Sz.X * 0.5f + BoxW * 0.5f, Pad } },
			ESlateDrawEffect::None, Chalk, true, 1.8f);
		FSlateDrawElement::MakeLines(Out, LayerId, Geo.ToPaintGeometry(),
			TArray<FVector2D>{ { Sz.X * 0.5f - SmallW * 0.5f, Pad }, { Sz.X * 0.5f - SmallW * 0.5f, Pad + SmallH }, { Sz.X * 0.5f + SmallW * 0.5f, Pad + SmallH }, { Sz.X * 0.5f + SmallW * 0.5f, Pad } },
			ESlateDrawEffect::None, Chalk, true, 1.5f);
		// Bottom Own Penalty Box & Goal
		FSlateDrawElement::MakeLines(Out, LayerId, Geo.ToPaintGeometry(),
			TArray<FVector2D>{ { Sz.X * 0.5f - BoxW * 0.5f, Sz.Y - Pad }, { Sz.X * 0.5f - BoxW * 0.5f, Sz.Y - Pad - BoxH }, { Sz.X * 0.5f + BoxW * 0.5f, Sz.Y - Pad - BoxH }, { Sz.X * 0.5f + BoxW * 0.5f, Sz.Y - Pad } },
			ESlateDrawEffect::None, Chalk, true, 1.8f);
		FSlateDrawElement::MakeLines(Out, LayerId, Geo.ToPaintGeometry(),
			TArray<FVector2D>{ { Sz.X * 0.5f - SmallW * 0.5f, Sz.Y - Pad }, { Sz.X * 0.5f - SmallW * 0.5f, Sz.Y - Pad - SmallH }, { Sz.X * 0.5f + SmallW * 0.5f, Sz.Y - Pad - SmallH }, { Sz.X * 0.5f + SmallW * 0.5f, Sz.Y - Pad } },
			ESlateDrawEffect::None, Chalk, true, 1.5f);
		// Center circle
		TArray<FVector2D> Circle;
		const float CR = PW * 0.14f;
		for (int32 i = 0; i <= 36; ++i)
		{
			const float A = 2.f * PI * i / 36.f;
			Circle.Add(Sz * 0.5f + FVector2D(FMath::Cos(A), FMath::Sin(A)) * CR);
		}
		FSlateDrawElement::MakeLines(Out, LayerId, Geo.ToPaintGeometry(), Circle, ESlateDrawEffect::None, Chalk, true, 1.8f);
		++LayerId;

		// Star-tier radiation synergy lines
		for (int32 i = 0; i < PosList.Num(); ++i)
		{
			for (int32 j = i + 1; j < PosList.Num(); ++j)
			{
				const float Dist = FVector2D::Distance(PosList[i], PosList[j]);
				if (Dist > 0.34f || Dist < 0.01f) continue;
				const int32 MinStar = FMath::Min(StarList.IsValidIndex(i) ? StarList[i] : 3, StarList.IsValidIndex(j) ? StarList[j] : 3);
				const FLinearColor LC = MinStar >= 4 ? FYFStyle::WithAlpha(FYFStyle::Lime(), 0.58f)
					: (MinStar == 3 ? FYFStyle::WithAlpha(FYFStyle::Lavender(), 0.42f) : FYFStyle::WithAlpha(FLinearColor::White, 0.20f));
				const FVector2D A = NormToPitchPx(PosList[i].X, PosList[i].Y);
				const FVector2D B = NormToPitchPx(PosList[j].X, PosList[j].Y);
				FSlateDrawElement::MakeLines(Out, LayerId, Geo.ToPaintGeometry(), TArray<FVector2D>{ A, B }, ESlateDrawEffect::None, LC, true, MinStar >= 4 ? 2.4f : 1.4f);
			}
		}
		return LayerId + 1;
	}

private:
	bool bShowZones = false;
	TArray<FVector2D> PosList;
	TArray<int32> StarList;
};

/** Interactive player tile inside Bench / Locker 2-column drawer: Click opens popup, Drag swaps onto pitch slot! */
class SYFDrawerPlayerTile : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SYFDrawerPlayerTile)
		: _OwnedIdx(-1)
		, _PlayerName(TEXT(""))
	{}
		SLATE_ARGUMENT(int32, OwnedIdx)
		SLATE_ARGUMENT(FString, PlayerName)
		SLATE_EVENT(FOnClicked, OnClicked)
		SLATE_DEFAULT_SLOT(FArguments, Content)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs)
	{
		OwnedIdx = InArgs._OwnedIdx;
		PlayerName = InArgs._PlayerName;
		OnClickDel = InArgs._OnClicked;
		ChildSlot [ InArgs._Content.Widget ];
		SetCursor(EMouseCursor::Hand);
	}

	virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent& E) override
	{
		if (E.GetEffectingButton() == EKeys::LeftMouseButton)
		{
			return FReply::Handled().DetectDrag(SharedThis(this), EKeys::LeftMouseButton);
		}
		return FReply::Unhandled();
	}

	virtual FReply OnMouseButtonUp(const FGeometry& Geo, const FPointerEvent& E) override
	{
		if (E.GetEffectingButton() == EKeys::LeftMouseButton && Geo.IsUnderLocation(E.GetScreenSpacePosition()))
		{
			if (OnClickDel.IsBound()) return OnClickDel.Execute();
		}
		return FReply::Unhandled();
	}

	virtual FReply OnDragDetected(const FGeometry&, const FPointerEvent&) override
	{
		return FReply::Handled().BeginDragDrop(FYFPlayerDragOp::New(OwnedIdx, -1, PlayerName));
	}

private:
	int32 OwnedIdx = -1;
	FString PlayerName;
	FOnClicked OnClickDel;
};

/** Interactive Pitch Slot Box: Supports BOTH Position Edit coordinate drag AND normal player swap drop / click popup */
class SYFPitchSlotWidget : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SYFPitchSlotWidget)
		: _SlotIdx(0)
		, _OwnedIdx(-1)
		, _bEditMode(false)
		, _PlayerName(TEXT(""))
	{}
		SLATE_ARGUMENT(int32, SlotIdx)
		SLATE_ARGUMENT(int32, OwnedIdx)
		SLATE_ARGUMENT(bool, bEditMode)
		SLATE_ARGUMENT(FString, PlayerName)
		SLATE_ARGUMENT(FYFViewCtx, Ctx)
		SLATE_ARGUMENT(TWeakPtr<SOverlay>, PitchOverlayPtr)
		SLATE_DEFAULT_SLOT(FArguments, Content)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs)
	{
		SlotIdx = InArgs._SlotIdx;
		OwnedIdx = InArgs._OwnedIdx;
		bEditMode = InArgs._bEditMode;
		PlayerName = InArgs._PlayerName;
		Ctx = InArgs._Ctx;
		PitchOverlayWeak = InArgs._PitchOverlayPtr;
		ChildSlot [ InArgs._Content.Widget ];
		SetCursor(bEditMode && SlotIdx > 0 ? EMouseCursor::CardinalCross : EMouseCursor::Hand);
	}

	virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent& E) override
	{
		if (E.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
		if (bEditMode && SlotIdx > 0)
		{
			bDraggingCoord = true;
			DragStartScreen = E.GetScreenSpacePosition();
			return FReply::Handled().CaptureMouse(SharedThis(this));
		}
		return FReply::Handled().DetectDrag(SharedThis(this), EKeys::LeftMouseButton);
	}

	virtual FReply OnMouseMove(const FGeometry&, const FPointerEvent& E) override
	{
		if (bDraggingCoord && Ctx.GI && SlotIdx > 0)
		{
			const TSharedPtr<SOverlay> PO = PitchOverlayWeak.Pin();
			if (PO.IsValid())
			{
				const FVector2D Local = PO->GetCachedGeometry().AbsoluteToLocal(E.GetScreenSpacePosition());
				const FVector2D Norm = PitchPxToNorm(Local);
				Ctx.GI->MoveSquadSlotCoord(SlotIdx, Norm.X, Norm.Y);
				return FReply::Handled();
			}
		}
		return FReply::Unhandled();
	}

	virtual FReply OnMouseButtonUp(const FGeometry& Geo, const FPointerEvent& E) override
	{
		if (bDraggingCoord)
		{
			bDraggingCoord = false;
			if (Ctx.GI && SlotIdx > 0)
			{
				const TSharedPtr<SOverlay> PO = PitchOverlayWeak.Pin();
				if (PO.IsValid())
				{
					const FVector2D Local = PO->GetCachedGeometry().AbsoluteToLocal(E.GetScreenSpacePosition());
					const FVector2D Norm = PitchPxToNorm(Local);
					Ctx.GI->MoveSquadSlotCoord(SlotIdx, Norm.X, Norm.Y);
					const FString NewPos = Ctx.GI->SquadSlots.IsValidIndex(SlotIdx) ? YFTactics::PosToCN(Ctx.GI->SquadSlots[SlotIdx].Pos) : TEXT("");
					Ctx.Toast(FString::Printf(TEXT("已移动至 %s 区域"), *NewPos));
					Ctx.Refresh();
				}
			}
			return FReply::Handled().ReleaseMouseCapture();
		}
		if (E.GetEffectingButton() == EKeys::LeftMouseButton && Geo.IsUnderLocation(E.GetScreenSpacePosition()) && !bEditMode && OwnedIdx >= 0)
		{
			Ctx.State->SquadPopupOwnedIdx = OwnedIdx;
			Ctx.State->SquadPopupSlotIdx = SlotIdx;
			Ctx.State->SquadPopupMode = 0;
			Ctx.Refresh();
			return FReply::Handled();
		}
		return FReply::Unhandled();
	}

	virtual FReply OnDragDetected(const FGeometry&, const FPointerEvent&) override
	{
		if (!bEditMode && OwnedIdx >= 0)
		{
			return FReply::Handled().BeginDragDrop(FYFPlayerDragOp::New(OwnedIdx, SlotIdx, PlayerName));
		}
		return FReply::Unhandled();
	}

	virtual FReply OnDrop(const FGeometry&, const FDragDropEvent& E) override
	{
		if (bEditMode) return FReply::Unhandled();
		const TSharedPtr<FYFPlayerDragOp> Op = E.GetOperationAs<FYFPlayerDragOp>();
		if (!Op.IsValid() || !Ctx.GI) return FReply::Unhandled();
		if (Ctx.GI->SwapStartingPlayer(SlotIdx, Op->OwnedIdx))
		{
			Ctx.GI->SaveLocalClubCache();
			Ctx.GI->PushPlayerStateToServer();
			Ctx.Toast(FString::Printf(TEXT("%s 已上阵"), *Op->PlayerName));
			Ctx.Refresh();
			return FReply::Handled();
		}
		return FReply::Unhandled();
	}

private:
	int32 SlotIdx = 0;
	int32 OwnedIdx = -1;
	bool bEditMode = false;
	bool bDraggingCoord = false;
	FVector2D DragStartScreen = FVector2D::ZeroVector;
	FString PlayerName;
	FYFViewCtx Ctx;
	TWeakPtr<SOverlay> PitchOverlayWeak;
};

static TSharedRef<SWidget> MakeCompactTacticBar(const FString& Label, int32* ValPtr, const FYFViewCtx& Ctx)
{
	const int32 Val = *ValPtr;
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[ SNew(SBox).WidthOverride(34.f) [ SNew(STextBlock).Text(FText::FromString(Label)).Font(FYFStyle::Font(10, true)).ColorAndOpacity(FYFStyle::Ink()) ] ]
		+ SHorizontalBox::Slot().AutoWidth().Padding(2.f, 0.f)
		[
			SNew(SYFNeoButton).Label(TEXT("-")).MinWidth(20.f).MinHeight(20.f).FontSize(10).ShadowOffset(1.f).ContentPadding(FMargin(1.f))
			.OnClicked(FOnClicked::CreateLambda([ValPtr, Ctx]() { *ValPtr = FMath::Clamp(*ValPtr - 5, 10, 95); Ctx.GI->SaveLocalClubCache(); Ctx.Refresh(); return FReply::Handled(); }))
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(4.f, 0.f)
		[
			SNew(SYFStatBar).Value(Val / 100.f).Height(7.f).FillColor(Val > 70 ? FYFStyle::Violet() : FYFStyle::Navy())
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(2.f, 0.f)
		[ SNew(SBox).WidthOverride(22.f).HAlign(HAlign_Right) [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%d"), Val))).Font(FYFStyle::NumFont(9, true)).ColorAndOpacity(FYFStyle::Navy()) ] ]
		+ SHorizontalBox::Slot().AutoWidth().Padding(2.f, 0.f)
		[
			SNew(SYFNeoButton).Label(TEXT("+")).MinWidth(20.f).MinHeight(20.f).FontSize(10).ShadowOffset(1.f).ContentPadding(FMargin(1.f))
			.OnClicked(FOnClicked::CreateLambda([ValPtr, Ctx]() { *ValPtr = FMath::Clamp(*ValPtr + 5, 10, 95); Ctx.GI->SaveLocalClubCache(); Ctx.Refresh(); return FReply::Handled(); }))
		];
}

// Mini formation dot diagram inside Coach & Formation Modal
static TSharedRef<SWidget> MakeMiniFormationPreview(EFormationPreset Preset)
{
	const auto Slots = YFTactics::GetFormationPresetSlots(Preset);
	TSharedRef<SOverlay> Ov = SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(4.f)).BorderBackgroundColor(FYFStyle::PitchDark())
		];
	constexpr float MW = 64.f;
	constexpr float MH = 72.f;
	for (const auto& S : Slots)
	{
		const float X = (0.5f - S.NormY / 0.92f) * MW - 3.f;
		const float Y = (0.44f - S.NormX) / 0.95f * MH - 3.f;
		Ov->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(FMath::Clamp(X, 2.f, MW - 8.f), FMath::Clamp(Y, 2.f, MH - 8.f), 0.f, 0.f))
		[
			SNew(SBox).WidthOverride(6.f).HeightOverride(6.f)
			[ SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(3.f)).BorderBackgroundColor(S.Pos == TEXT("GK") ? FYFStyle::Gold() : FYFStyle::Lime()) ]
		];
	}
	return SNew(SBox).WidthOverride(MW).HeightOverride(MH) [ Ov ];
}

#include "SquadShirts.inl"

static TSharedRef<SWidget> BuildCoachFormationModal(const FYFViewCtx& Ctx)
{
	UYFootballGameInstance* GI = Ctx.GI;
	if (Ctx.State->bShirtPanel) return BuildShirtPanel(Ctx);
	const auto& Coaches = YFTactics::GetPresetCoaches();

	TSharedRef<SHorizontalBox> CoachRow = SNew(SHorizontalBox);
	for (const auto& C : Coaches)
	{
		const bool bSel = (GI->ActiveCoachId == C.Id);
		const FSlateBrush* CBrush = Ctx.GetSquadBrush(C.AvatarFile);
		CoachRow->AddSlot().FillWidth(1.f).Padding(4.f, 0.f)
		[
			SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f)
			.OnClicked(FOnClicked::CreateLambda([Ctx, Cid = C.Id]()
			{
				Ctx.GI->SetCoach(Cid);
				Ctx.GI->SaveLocalClubCache();
				Ctx.GI->PushPlayerStateToServer();
				Ctx.Toast(TEXT("已切换主教练战术风格"));
				Ctx.Refresh();
				return FReply::Handled();
			}))
			[
				SNew(SYFNeoBox)
				.FillColor(bSel ? FYFStyle::VioletSoft() : FYFStyle::BgCream()).FillAlpha(0.95f)
				.BorderColor(bSel ? FYFStyle::Violet() : FYFStyle::Ink()).ShadowColor(bSel ? FYFStyle::Navy() : FYFStyle::Ink())
				.BorderWidth(bSel ? 3.f : 2.f).ShadowOffset(FVector2D(3.f, 3.f)).ContentPadding(FMargin(8.f)).UseBlur(false)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
					[
						SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(7.f)).BorderBackgroundColor(bSel ? FYFStyle::Lime() : FYFStyle::Navy()).Padding(2.f)
						[
							CBrush
								? StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(68.f).HeightOverride(68.f)[ SNew(SImage).Image(CBrush).ColorAndOpacity(FLinearColor::White) ])
								: StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(68.f).HeightOverride(68.f)[ SNew(SYFVectorIcon).Icon(EYFIcon::User).Size(28.f) ])
						]
					]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 5.f, 0.f, 1.f)
					[ SNew(STextBlock).Text(FText::FromString(C.NameCN)).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Navy()) ]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
					[ YFMakePill(C.StyleNameCN, bSel ? FYFStyle::Lime() : FYFStyle::Navy(), bSel ? FYFStyle::Ink() : FLinearColor::White, 8, FYFStyle::Navy()) ]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 4.f, 0.f, 0.f)
					[ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("攻+%d 中+%d 守+%d"), C.AttackBonus, C.MidBonus, C.DefBonus))).Font(FYFStyle::Font(9)).ColorAndOpacity(FYFStyle::Muted()) ]
				]
			]
		];
	}

	TSharedRef<SWrapBox> FormGrid = SNew(SWrapBox).UseAllottedSize(true);
	for (int32 f = 0; f < 9; ++f)
	{
		const EFormationPreset FP = (EFormationPreset)f;
		const bool bAct = (GI->ActiveFormation == FP);
		FormGrid->AddSlot().Padding(FMargin(5.f))
		[
			SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f)
			.OnClicked(FOnClicked::CreateLambda([Ctx, FP]()
			{
				Ctx.GI->SetFormation(FP);
				Ctx.GI->SaveLocalClubCache();
				Ctx.GI->PushPlayerStateToServer();
				Ctx.State->bShowCoachModal = false;
				Ctx.Toast(FString::Printf(TEXT("已切换 %s 并自动配置最佳首发"), *FootballHelpers::FormationToCN(FP)));
				Ctx.Refresh();
				return FReply::Handled();
			}))
			[
				SNew(SYFNeoBox)
				.FillColor(bAct ? FYFStyle::Lime() : FYFStyle::SurfaceWhite()).FillAlpha(0.95f)
				.BorderColor(bAct ? FYFStyle::Violet() : FYFStyle::Ink()).ShadowColor(bAct ? FYFStyle::Navy() : FYFStyle::Ink())
				.BorderWidth(bAct ? 3.f : 2.f).ShadowOffset(FVector2D(3.f, 3.f)).ContentPadding(FMargin(8.f)).UseBlur(false)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center) [ MakeMiniFormationPreview(FP) ]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 5.f, 0.f, 1.f)
					[ SNew(STextBlock).Text(FText::FromString(FootballHelpers::FormationToCN(FP))).Font(FYFStyle::NumFont(12, true)).ColorAndOpacity(FYFStyle::Navy()) ]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
					[ SNew(STextBlock).Text(FText::FromString(YFTactics::FormationSubLabel(FP))).Font(FYFStyle::Font(9)).ColorAndOpacity(FYFStyle::Muted()) ]
				]
			]
		];
	}

	return SNew(SBorder)
		.BorderImage(FYFStyle::WhiteBrush())
		.BorderBackgroundColor(FYFStyle::WithAlpha(FYFStyle::NavyDeep(), 0.62f))
		.HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(740.f)
			[
				SNew(SYFNeoBox)
				.FillColor(FYFStyle::BgCream()).FillAlpha(0.96f)
				.BorderColor(FYFStyle::Navy()).ShadowColor(FYFStyle::Violet())
				.ShadowOffset(FVector2D(6.f, 6.f)).BlurStrength(16.f).ContentPadding(FMargin(18.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[ SNew(STextBlock).Text(FText::FromString(TEXT("主教练与预设阵型"))).Font(FYFStyle::Font(15, true)).ColorAndOpacity(FYFStyle::Navy()) ]
						+ SHorizontalBox::Slot().AutoWidth().Padding(0,0,8,0)
						[ SNew(SYFNeoButton).Label(TEXT("球衣号码")).Variant(EYFButtonVariant::Lime).MinHeight(26.f).FontSize(10)
						    .OnClicked(FOnClicked::CreateLambda([Ctx] {
						        Ctx.State->bShirtPanel=true;
						        Ctx.State->ShirtChoice=0;
						        Ctx.Refresh();
						        return FReply::Handled();
						    })) ]
						+ SHorizontalBox::Slot().AutoWidth()
						[ SNew(SYFNeoButton).Label(TEXT("关闭")).MinHeight(26.f).FontSize(10).ShadowOffset(1.5f).OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->bShowCoachModal = false; Ctx.Refresh(); return FReply::Handled(); })) ]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f) [ CoachRow ]
					+ SVerticalBox::Slot().AutoHeight() [ FormGrid ]
				]
			]
		];
}

static TSharedRef<SWidget> BuildPlayerActionModal(const FYFViewCtx& Ctx, bool bPreMatchMode = false)
{
	UYFootballGameInstance* GI = Ctx.GI;
	FYFUIState* St = Ctx.State;
	const int32 OwnedIdx = St->SquadPopupOwnedIdx;
	if (!GI->OwnedPlayers.IsValidIndex(OwnedIdx)) return SNullWidget::NullWidget;
	FFootballPlayerCard& P = GI->OwnedPlayers[OwnedIdx];
	YFTactics::EnsureCardDefaults(P);
	const int32 SlotIdx = St->SquadPopupSlotIdx;
	const FCoachInfo Coach = GI->GetActiveCoach();
	const FString SlotPos = GI->SquadSlots.IsValidIndex(SlotIdx) ? GI->SquadSlots[SlotIdx].Pos : P.Pos;
	const int32 EffOVR = YFTactics::ComputeEffectiveSlotOVR(P, SlotPos, Coach);
	const int32 Prof = YFTactics::GetPositionProficiency(P, SlotPos);
	const FSlateBrush* CardBrush = !P.ArtUrl.IsEmpty() ? Ctx.GetRemoteBrush(P.ArtUrl) : Ctx.GetCardBrush(P.CardFile);

	TSharedRef<SVerticalBox> RightPane = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(FText::FromString(P.NameCN)).Font(FYFStyle::Font(17, true)).ColorAndOpacity(FYFStyle::Navy()) ]
				+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%s · %s · %s"), *YFTactics::PosToCN(SlotPos), *YFTactics::ProficiencyLabel(Prof), *P.TacticalRole))).Font(FYFStyle::Font(10)).ColorAndOpacity(FYFStyle::Muted()) ]
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SYFNeoButton).Label(TEXT("关闭")).MinHeight(26.f).FontSize(10).ShadowOffset(1.5f)
				.OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->SquadPopupOwnedIdx = -1; Ctx.Refresh(); return FReply::Handled(); }))
			]
		];

	if (!bPreMatchMode && St->SquadPopupMode == 0)
	{
        if (!GI->StartingXI.Contains(OwnedIdx))
        {
            const bool Active=GI->BenchIndices.Contains(OwnedIdx);
            const bool Full=GI->BenchIndices.Num()>=YFTactics::BenchSlotCount;
            const int32 Number=GI->ShirtNumber(OwnedIdx);
            const FString Text=Active ? FString::Printf(TEXT("移入更衣室 · 释放 %d 号"),Number) :
                Full ? TEXT("替补已满，请先移出一人") : TEXT("加入替补 · 自动分配号码");
            RightPane->AddSlot().AutoHeight().Padding(0.f,4.f)
            [
                SNew(SYFNeoButton).Label(Text).HasIcon(true).Icon(EYFIcon::Locker)
                .MinHeight(36.f).FontSize(11).Variant(EYFButtonVariant::Cream).Enabled(Active || !Full)
                .OnClicked(FOnClicked::CreateLambda([Ctx,OwnedIdx,Active,Number]{
                    if (Ctx.GI->ShirtNumber(OwnedIdx)==Number && Ctx.GI->SetBenchRegistration(OwnedIdx,!Active))
                    {
                        Ctx.Toast(Active ? FString::Printf(TEXT("已移入更衣室，%d 号可用"),Number) :
                            FString::Printf(TEXT("已加入替补，分配 %d 号"),Ctx.GI->ShirtNumber(OwnedIdx)));
                    }
                    else Ctx.Toast(TEXT("阵容已变动，请重新选择"));
                    Ctx.State->SquadPopupOwnedIdx=INDEX_NONE;
                    Ctx.Refresh();
                    return FReply::Handled();
                }))
            ];
        }
		// Clean action menu (Detailed Info / Role & Position / Progression)
		RightPane->AddSlot().AutoHeight().Padding(0.f, 6.f)
		[
			SNew(SYFNeoButton).Label(TEXT("详细信息")).HasIcon(true).Icon(EYFIcon::User).Variant(EYFButtonVariant::Lime).MinHeight(42.f)
			.OnClicked(FOnClicked::CreateLambda([Ctx, OwnedIdx, SlotIdx]()
			{
				Ctx.State->SquadPopupOwnedIdx = -1;
				Ctx.OpenPlayerDetail(OwnedIdx, SlotIdx);
				return FReply::Handled();
			}))
		];
		RightPane->AddSlot().AutoHeight().Padding(0.f, 6.f)
		[
			SNew(SYFNeoButton).Label(TEXT("球员位置与战术角色")).HasIcon(true).Icon(EYFIcon::Pitch).Variant(EYFButtonVariant::Navy).MinHeight(42.f)
			.OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->SquadPopupMode = 1; Ctx.Refresh(); return FReply::Handled(); }))
		];
		RightPane->AddSlot().AutoHeight().Padding(0.f, 6.f)
		[
			SNew(SYFNeoButton).Label(FString::Printf(TEXT("球员加点 · Lv.%d/%d · %d 点"), P.Level, P.MaxLevel, P.SkillPoints)).HasIcon(true).Icon(EYFIcon::Bolt).Variant(EYFButtonVariant::Violet).MinHeight(42.f)
			.OnClicked(FOnClicked::CreateLambda([Ctx, OwnedIdx, SlotIdx]()
			{
				Ctx.State->SquadPopupOwnedIdx = -1;
				Ctx.OpenPlayerProgression(OwnedIdx, SlotIdx);
				return FReply::Handled();
			}))
		];
		RightPane->AddSlot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)
		[
			SNew(SYFNeoBox).FillColor(FYFStyle::NavyDeep()).FillAlpha(0.90f).BorderColor(FYFStyle::Violet()).ShadowOffset(FVector2D(2.f, 2.f)).ContentPadding(FMargin(12.f, 8.f)).UseBlur(false)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f) [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("槽位有效评分  %d"), EffOVR))).Font(FYFStyle::Font(12, true)).ColorAndOpacity(FYFStyle::Lime()) ]
				+ SHorizontalBox::Slot().AutoWidth() [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("精力 %.0f%%"), P.Energy))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FLinearColor::White) ]
			]
		];
	}
	else if (bPreMatchMode || St->SquadPopupMode == 1)
	{
		if (!bPreMatchMode)
		{
			RightPane->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
			[
				SNew(SYFNeoButton).Label(TEXT("← 返回选项")).MinHeight(26.f).FontSize(10).ShadowOffset(1.5f)
				.OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->SquadPopupMode = 0; Ctx.Refresh(); return FReply::Handled(); }))
			];
		}
		// Allowed coordinate positions (when opened from an outfield pitch slot)
		if (SlotIdx > 0 && GI->SquadSlots.IsValidIndex(SlotIdx))
		{
			const auto& S = GI->SquadSlots[SlotIdx];
			const auto Allowed = YFTactics::GetAllowedPositionsAtCoord(S.NormX, S.NormY, false);
			TSharedRef<SHorizontalBox> PosRow = SNew(SHorizontalBox);
			for (const FString& AP : Allowed)
			{
				PosRow->AddSlot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
				[
					SNew(SYFNeoButton).Label(YFTactics::PosToCN(AP) + TEXT(" ") + AP).Active(S.Pos == AP).MinHeight(30.f).FontSize(10)
					.OnClicked(FOnClicked::CreateLambda([Ctx, SlotIdx, AP]()
					{
						Ctx.GI->SetSlotPosition(SlotIdx, AP);
						Ctx.GI->SaveLocalClubCache();
						Ctx.GI->PushPlayerStateToServer();
						Ctx.Toast(TEXT("已切换：") + YFTactics::PosToCN(AP));
						Ctx.Refresh();
						return FReply::Handled();
					}))
				];
			}
			RightPane->AddSlot().AutoHeight().Padding(0.f, 4.f, 0.f, 4.f) [ SNew(STextBlock).Text(FText::FromString(TEXT("位置"))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Navy()) ];
			RightPane->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f) [ PosRow ];
		}
		// Independent tactical playstyles/roles
		const auto& Roles = YFTactics::GetRolesForPosition(SlotPos);
		RightPane->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f) [ SNew(STextBlock).Text(FText::FromString(TEXT("战术角色"))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Navy()) ];
		for (const FString& R : Roles)
		{
			const bool bCur = (P.TacticalRole == R);
			RightPane->AddSlot().AutoHeight().Padding(0.f, 3.f)
			[
				SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f)
				.OnClicked(FOnClicked::CreateLambda([Ctx, OwnedIdx, R]()
				{
					Ctx.GI->SetPlayerTacticalRole(OwnedIdx, R);
					Ctx.GI->SaveLocalClubCache();
					Ctx.GI->PushPlayerStateToServer();
					Ctx.Toast(TEXT("已切换球员角色：") + R);
					Ctx.Refresh();
					return FReply::Handled();
				}))
				[
					SNew(SYFNeoBox).FillColor(bCur ? FYFStyle::Lime() : FYFStyle::SurfaceWhite()).FillAlpha(0.95f)
					.BorderColor(bCur ? FYFStyle::Violet() : FYFStyle::Ink()).ShadowOffset(FVector2D(2.f, 2.f)).ContentPadding(FMargin(10.f, 6.f)).UseBlur(false)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f) [ SNew(STextBlock).Text(FText::FromString(R)).Font(FYFStyle::Font(12, true)).ColorAndOpacity(FYFStyle::Navy()) ]
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center) [ SNew(STextBlock).Text(FText::FromString(YFTactics::GetRoleDescription(R))).Font(FYFStyle::Font(10)).ColorAndOpacity(FYFStyle::Muted()) ]
					]
				]
			];
		}
	}
	else
	{
		// Mode 2: Player Progression (Escalating Skill Points, free across all 8 buckets!)
		RightPane->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(SYFNeoButton).Label(TEXT("← 返回选项")).MinHeight(26.f).FontSize(10).ShadowOffset(1.5f)
				.OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->SquadPopupMode = 0; Ctx.Refresh(); return FReply::Handled(); }))
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
			[
				YFMakePill(FString::Printf(TEXT("可用 %d 点"), P.SkillPoints), FYFStyle::Lime(), FYFStyle::Ink(), 10, FYFStyle::Navy())
			]
			+ SHorizontalBox::Slot().FillWidth(1.f) [ SNew(SSpacer) ]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)
			[
				SNew(SYFNeoButton).Label(FString::Printf(TEXT("训练 %d/2"), P.DailyTrainCount)).Variant(EYFButtonVariant::Navy).MinHeight(26.f).FontSize(10).ShadowOffset(1.5f)
				.OnClicked(FOnClicked::CreateLambda([Ctx, OwnedIdx]() { FString M; const bool Ok = Ctx.GI->TrainPlayerDaily(OwnedIdx, M); Ctx.Toast(M, !Ok); Ctx.Refresh(); return FReply::Handled(); }))
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)
			[
				SNew(SYFNeoButton).Label(TEXT("推荐")).Variant(EYFButtonVariant::Violet).MinHeight(26.f).FontSize(10).ShadowOffset(1.5f)
				.OnClicked(FOnClicked::CreateLambda([Ctx, OwnedIdx]() { YFTactics::ApplyRecommendedBuckets(Ctx.GI->OwnedPlayers[OwnedIdx]); Ctx.GI->SaveLocalClubCache(); Ctx.GI->PushPlayerStateToServer(); Ctx.Refresh(); return FReply::Handled(); }))
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SYFNeoButton).Label(TEXT("重置")).Variant(EYFButtonVariant::Danger).MinHeight(26.f).FontSize(10).ShadowOffset(1.5f)
				.OnClicked(FOnClicked::CreateLambda([Ctx, OwnedIdx]() { YFTactics::ResetBuckets(Ctx.GI->OwnedPlayers[OwnedIdx]); Ctx.GI->SaveLocalClubCache(); Ctx.GI->PushPlayerStateToServer(); Ctx.Refresh(); return FReply::Handled(); }))
			]
		];

		for (int32 b = 0; b < YFTactics::NumProgressionBuckets; ++b)
		{
			const int32 Lv = P.AllocBuckets[b];
			const int32 NextCost = YFTactics::GetBucketLevelCost(Lv);
			RightPane->AddSlot().AutoHeight().Padding(0.f, 2.f)
			[
				SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(5.f)).BorderBackgroundColor(FYFStyle::WithAlpha(FYFStyle::SurfaceWhite(), 0.85f)).Padding(FMargin(8.f, 4.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center) [ SNew(SBox).WidthOverride(64.f) [ SNew(STextBlock).Text(FText::FromString(YFTactics::GetBucketName(b))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Navy()) ] ]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center) [ SNew(STextBlock).Text(FText::FromString(YFTactics::GetBucketHint(b))).Font(FYFStyle::Font(9)).ColorAndOpacity(FYFStyle::Muted()) ]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4.f, 0.f) [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("耗%d点"), NextCost))).Font(FYFStyle::Font(9, true)).ColorAndOpacity(FYFStyle::Violet()) ]
					+ SHorizontalBox::Slot().AutoWidth().Padding(2.f, 0.f)
					[
						SNew(SYFNeoButton).Label(TEXT("-")).MinWidth(22.f).MinHeight(22.f).FontSize(10).ShadowOffset(1.f).ContentPadding(FMargin(1.f)).Enabled(Lv > 0)
						.OnClicked(FOnClicked::CreateLambda([Ctx, OwnedIdx, b]() { YFTactics::TryDecrementBucket(Ctx.GI->OwnedPlayers[OwnedIdx], b); Ctx.GI->SaveLocalClubCache(); Ctx.Refresh(); return FReply::Handled(); }))
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4.f, 0.f)
					[ SNew(SBox).WidthOverride(24.f).HAlign(HAlign_Center) [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("+%d"), Lv))).Font(FYFStyle::NumFont(11, true)).ColorAndOpacity(FYFStyle::Navy()) ] ]
					+ SHorizontalBox::Slot().AutoWidth().Padding(2.f, 0.f)
					[
						SNew(SYFNeoButton).Label(TEXT("+")).Variant(P.SkillPoints >= NextCost ? EYFButtonVariant::Lime : EYFButtonVariant::Cream)
						.MinWidth(22.f).MinHeight(22.f).FontSize(10).ShadowOffset(1.f).ContentPadding(FMargin(1.f))
						.OnClicked(FOnClicked::CreateLambda([Ctx, OwnedIdx, b]() { FString Err; if (!YFTactics::TryAllocateBucket(Ctx.GI->OwnedPlayers[OwnedIdx], b, Err)) Ctx.Toast(Err, true); else { Ctx.GI->SaveLocalClubCache(); Ctx.GI->PushPlayerStateToServer(); } Ctx.Refresh(); return FReply::Handled(); }))
					]
				]
			];
		}
	}

	return SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SButton)
			.ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder"))
			.ContentPadding(0.f)
			.OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->SquadPopupOwnedIdx = -1; Ctx.Refresh(); return FReply::Handled(); }))
			[
				SNew(SBorder)
				.BorderImage(FYFStyle::WhiteBrush())
				.BorderBackgroundColor(FYFStyle::WithAlpha(FYFStyle::NavyDeep(), 0.66f))
			]
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(700.f)
			[
				SNew(SYFNeoBox)
				.FillColor(FYFStyle::BgCream()).FillAlpha(0.97f)
				.BorderColor(FYFStyle::Navy()).ShadowColor(FYFStyle::Violet())
				.ShadowOffset(FVector2D(6.f, 6.f)).BlurStrength(16.f).ContentPadding(FMargin(18.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 20.f, 0.f)
					[
						SNew(SYFNeoBox)
						.FillColor(FYFStyle::NavyDeep()).FillAlpha(0.95f)
						.BorderColor(FYFStyle::SeriesEdge(P.Series)).ShadowColor(FYFStyle::Ink())
						.BorderWidth(2.5f).ShadowOffset(FVector2D(3.f, 3.f)).CornerRadius(10.f)
						.ContentPadding(FMargin(4.f)).UseBlur(false)
						[
							SNew(SOverlay)
							+ SOverlay::Slot() [ YFMakeCardArtBox(CardBrush, 222.f, 296.f) ]
							+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(8.f)
							[
								SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(5.f)).BorderBackgroundColor(FYFStyle::WithAlpha(FYFStyle::NavyDeep(), 0.94f)).Padding(FMargin(7.f, 3.f))
								[ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%d"), P.OVR))).Font(FYFStyle::NumFont(18, true)).ColorAndOpacity(FYFStyle::Lime()) ]
							]
						]
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center) [ RightPane ]
				]
			]
		];
}

TSharedRef<SWidget> YFBuildSquadView(const FYFViewCtx& Ctx)
{
	return YFBuildSquadViewEx(Ctx, false);
}

TSharedRef<SWidget> YFBuildSquadViewEx(const FYFViewCtx& Ctx, bool bPreMatchMode)
{
	UYFootballGameInstance* GI = Ctx.GI;
	FYFUIState* St = Ctx.State;
	if (!GI || !St) return SNullWidget::NullWidget;
	GI->EnsureSquadIntegrity();
	if (bPreMatchMode && St->SquadDrawer == ESquadDrawerMode::Locker)
	{
		St->SquadDrawer = ESquadDrawerMode::Bench;
	}

	const FCoachInfo Coach = GI->GetActiveCoach();
	const FLineBalanceSummary Bal = GI->GetSquadLineBalance();
	const FSlateBrush* CrestBrush = Ctx.GetSquadBrush(TEXT("club_crest.png"));
	const FSlateBrush* CoachBrush = Ctx.GetSquadBrush(Coach.AvatarFile);

	// ---- 1. Left Compact Sidebar (Crest / Coach / Bench / Locker) ----
	TSharedRef<SVerticalBox> LeftRail = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 8.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[
				SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(9.f)).BorderBackgroundColor(FYFStyle::Navy()).Padding(2.f)
				[
					CrestBrush
						? StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(64.f).HeightOverride(64.f)[ SNew(SImage).Image(CrestBrush).ColorAndOpacity(FLinearColor::White) ])
						: StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(64.f).HeightOverride(64.f).HAlign(HAlign_Center).VAlign(VAlign_Center)[ SNew(STextBlock).Text(FText::FromString(TEXT("FC"))).Font(FYFStyle::NumFont(20, true)).ColorAndOpacity(FYFStyle::Lime()) ])
				]
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 4.f, 0.f, 0.f)
			[ SNew(STextBlock).Text(FText::FromString(GI->UserClubNameCN.Left(8))).Font(FYFStyle::Font(10, true)).ColorAndOpacity(FYFStyle::Navy()) ]
		]
		// Clickable Coach Avatar opens Preset Formation + Coach popup!
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 10.f)
		[
			SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f)
			.OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->bShirtPanel = false; Ctx.State->bShowCoachModal = true; Ctx.Refresh(); return FReply::Handled(); }))
			[
				SNew(SYFNeoBox).FillColor(FYFStyle::NavyDeep()).FillAlpha(0.90f).BorderColor(FYFStyle::Lime()).ShadowColor(FYFStyle::Violet()).ShadowOffset(FVector2D(3.f, 3.f)).ContentPadding(FMargin(6.f)).UseBlur(false)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
					[
						CoachBrush
							? StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(74.f).HeightOverride(74.f)[ SNew(SImage).Image(CoachBrush).ColorAndOpacity(FLinearColor::White) ])
							: StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(74.f).HeightOverride(74.f)[ SNew(SYFVectorIcon).Icon(EYFIcon::User).Color(FYFStyle::Lime()).Size(32.f) ])
					]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 4.f, 0.f, 0.f)
					[ SNew(STextBlock).Text(FText::FromString(ShortPlayerDisplayName(Coach.NameCN))).Font(FYFStyle::Font(10, true)).ColorAndOpacity(FLinearColor::White) ]
				]
			]
		]
		// Bench Toggle Button (expands 2-col drawer)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
		[
			SNew(SYFNeoButton).Label(FString::Printf(TEXT("替补 %d/12"), GI->BenchIndices.Num())).HasIcon(true).Icon(EYFIcon::User)
			.Active(St->SquadDrawer == ESquadDrawerMode::Bench).MinHeight(40.f).FontSize(10).ContentPadding(FMargin(8.f, 6.f))
			.OnClicked(FOnClicked::CreateLambda([Ctx]()
			{
				Ctx.State->SquadDrawer = (Ctx.State->SquadDrawer == ESquadDrawerMode::Bench) ? ESquadDrawerMode::None : ESquadDrawerMode::Bench;
				Ctx.Refresh();
				return FReply::Handled();
			}))
		]
		// Locker Reserve Drawer Toggle Button (strictly disabled in Pre-Match Lineup!)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
		[
			bPreMatchMode
				? StaticCastSharedRef<SWidget>(
					SNew(SYFNeoBox).FillColor(FYFStyle::NavyDeep()).FillAlpha(0.72f)
					.BorderColor(FYFStyle::Muted()).ShadowOffset(FVector2D(0.f, 0.f)).CornerRadius(7.f)
					.ContentPadding(FMargin(8.f, 7.f)).UseBlur(false)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 5.f, 0.f)
						[ SNew(SYFVectorIcon).Icon(EYFIcon::Lock).Color(FYFStyle::Lavender()).Size(12.f) ]
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[ SNew(STextBlock).Text(FText::FromString(TEXT("更衣室已锁定"))).Font(FYFStyle::Font(9, true)).ColorAndOpacity(FYFStyle::Lavender()) ]
					])
				: StaticCastSharedRef<SWidget>(
					SNew(SYFNeoButton).Label(FString::Printf(TEXT("更衣室 %d"), GI->GetLockerReserveIndices().Num())).HasIcon(true).Icon(EYFIcon::Locker)
					.Active(St->SquadDrawer == ESquadDrawerMode::Locker).MinHeight(40.f).FontSize(10).ContentPadding(FMargin(8.f, 6.f))
					.OnClicked(FOnClicked::CreateLambda([Ctx]()
					{
						Ctx.State->SquadDrawer = (Ctx.State->SquadDrawer == ESquadDrawerMode::Locker) ? ESquadDrawerMode::None : ESquadDrawerMode::Locker;
						Ctx.Refresh();
						return FReply::Handled();
					})))
		]
		+ SVerticalBox::Slot().FillHeight(1.f) [ SNew(SSpacer) ]
		+ SVerticalBox::Slot().AutoHeight()
		[
			YFMakePill(FootballHelpers::FormationToCN(GI->ActiveFormation), FYFStyle::Navy(), FYFStyle::Lime(), 10, FYFStyle::Violet())
		];

	// ---- 2. Expandable Left-to-Right 2-Column Drawer (Bench or Locker Reserves) ----
	TSharedRef<SWidget> DrawerWidget = SNullWidget::NullWidget;
	if (St->SquadDrawer != ESquadDrawerMode::None)
	{
		const bool bIsBench = (St->SquadDrawer == ESquadDrawerMode::Bench);
		const TArray<int32> DrawerList = bIsBench ? GI->BenchIndices : GI->GetLockerReserveIndices();
		TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
		for (int32 i = 0; i < DrawerList.Num(); i += 2)
		{
			TSharedRef<SHorizontalBox> Pair = SNew(SHorizontalBox);
			for (int32 k = 0; k < 2; ++k)
			{
				const int32 PosIdx = i + k;
				if (PosIdx < DrawerList.Num() && GI->OwnedPlayers.IsValidIndex(DrawerList[PosIdx]))
				{
					const int32 OIdx = DrawerList[PosIdx];
					const auto& P = GI->OwnedPlayers[OIdx];
					const FSlateBrush* Brush = !P.ArtUrl.IsEmpty() ? Ctx.GetRemoteBrush(P.ArtUrl) : Ctx.GetCardBrush(P.CardFile);
					FVector2f UVMin, UVMax;
					YFGetCardPortraitUV(P.LeagueCN, UVMin, UVMax);
					Pair->AddSlot().FillWidth(1.f).Padding(3.f)
					[
						SNew(SYFDrawerPlayerTile).OwnedIdx(OIdx).PlayerName(P.NameCN)
						.OnClicked(FOnClicked::CreateLambda([Ctx, OIdx]()
						{
							Ctx.State->SquadPopupOwnedIdx = OIdx;
							Ctx.State->SquadPopupSlotIdx = -1;
							Ctx.State->SquadPopupMode = 0;
							Ctx.Refresh();
							return FReply::Handled();
						}))
						[
							SNew(SYFNeoBox).FillColor(FYFStyle::NavyDeep()).FillAlpha(0.94f)
							.BorderColor(FYFStyle::SeriesEdge(P.Series)).ShadowColor(FYFStyle::Ink())
							.BorderWidth(2.f).ShadowOffset(FVector2D(2.f, 2.f)).CornerRadius(7.f).ContentPadding(FMargin(3.f)).UseBlur(false)
							[
								SNew(SVerticalBox)
								// Top slim POS + OVR strip (never obstructs portrait)
								+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(2.f, 0.f, 2.f, 2.f))
								[
									SNew(SHorizontalBox)
									+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
									[ SNew(STextBlock).Text(FText::FromString(bIsBench ? FString::Printf(TEXT("%s  #%d"), *YFTactics::PosShortCN(P.Pos), GI->ShirtNumber(OIdx)) : YFTactics::PosShortCN(P.Pos))).Font(FYFStyle::Font(7, true)).ColorAndOpacity(FYFStyle::Lavender()) ]
									+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
									[ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%d"), P.OVR))).Font(FYFStyle::NumFont(11, true)).ColorAndOpacity(P.OVR >= 100 ? FLinearColor::FromSRGBColor(FColor(0x93, 0xc5, 0xfd)) : FYFStyle::Lime()) ]
								]
								// Full 3:4 card when art exists (name already printed inside card); fallback box + short name otherwise
								+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
								[
									(Brush && Brush != FYFStyle::WhiteBrush())
										? StaticCastSharedRef<SWidget>(YFMakeCardArtBox(Brush, 72.f, 96.f))
										: StaticCastSharedRef<SWidget>(
											SNew(SBorder).BorderImage(FYFStyle::WhiteBrush()).BorderBackgroundColor(FYFStyle::WithAlpha(FLinearColor::Black, 0.45f)).Padding(FMargin(1.f))
											[
												YFMakePortraitRect(Brush, 72.f, 76.f, UVMin, UVMax)
											])
								]
								+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 2.f, 0.f, 0.f)
								[
									(Brush && Brush != FYFStyle::WhiteBrush())
										? StaticCastSharedRef<SWidget>(SNullWidget::NullWidget)
										: StaticCastSharedRef<SWidget>(SNew(STextBlock).Text(FText::FromString(ShortPlayerDisplayName(P.NameCN))).Font(FYFStyle::Font(8, true)).ColorAndOpacity(FLinearColor::White))
								]
							]
						]
					];
				}
				else
				{
					Pair->AddSlot().FillWidth(1.f).Padding(3.f) [ SNew(SSpacer) ];
				}
			}
			Rows->AddSlot().AutoHeight() [ Pair ];
		}

		DrawerWidget = SNew(SBox).WidthOverride(220.f).Padding(FMargin(8.f, 0.f, 0.f, 0.f))
		[
			SNew(SYFNeoBox).FillColor(FYFStyle::SurfaceWhite()).FillAlpha(0.88f).BorderColor(FYFStyle::Violet()).ShadowColor(FYFStyle::Navy()).ShadowOffset(FVector2D(3.f, 3.f)).BlurStrength(12.f).ContentPadding(FMargin(8.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[ SNew(STextBlock).Text(FText::FromString(bIsBench ? TEXT("替补席") : TEXT("更衣室"))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Navy()) ]
					+ SHorizontalBox::Slot().AutoWidth()
					[ SNew(SYFNeoButton).Label(TEXT("×")).MinWidth(22.f).MinHeight(20.f).FontSize(10).ShadowOffset(1.f).ContentPadding(FMargin(1.f)).OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->SquadDrawer = ESquadDrawerMode::None; Ctx.Refresh(); return FReply::Handled(); })) ]
				]
				+ SVerticalBox::Slot().FillHeight(1.f) [ SNew(SScrollBox) + SScrollBox::Slot() [ Rows ] ]
			]
		];
	}

	// ---- 3. Full-Height Vertical Football Pitch (SScaleBox preserves exact ratio!) ----
	TArray<FVector2D> NormPositions;
	TArray<int32> Stars;
	for (int32 i = 0; i < GI->SquadSlots.Num(); ++i)
	{
		NormPositions.Add(FVector2D(GI->SquadSlots[i].NormX, GI->SquadSlots[i].NormY));
		Stars.Add(GI->StartingXI.IsValidIndex(i) && GI->OwnedPlayers.IsValidIndex(GI->StartingXI[i]) ? GI->OwnedPlayers[GI->StartingXI[i]].Star : 2);
	}

	TSharedRef<SOverlay> PitchOverlay = SNew(SOverlay)
		+ SOverlay::Slot() [ SNew(SYFVerticalPitchBackdrop).bShowZones(St->bSquadEditPositions).NormPositions(NormPositions).Stars(Stars) ]
		// Top-left formation badge & Top-right playstyle badge (matching ref images 1 & 2)
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(22.f, 20.f))
		[ YFMakePill(FootballHelpers::FormationToCN(GI->ActiveFormation), FYFStyle::WithAlpha(FYFStyle::NavyDeep(), 0.85f), FYFStyle::Lime(), 10, FYFStyle::Lime()) ]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(FMargin(22.f, 20.f))
		[ YFMakePill(Coach.StyleNameCN, FYFStyle::WithAlpha(FYFStyle::NavyDeep(), 0.85f), FLinearColor::White, 10, FYFStyle::Violet()) ];

	for (int32 s = 0; s < GI->SquadSlots.Num() && s < GI->StartingXI.Num(); ++s)
	{
		const auto& SlotCfg = GI->SquadSlots[s];
		const int32 OwnedIdx = GI->StartingXI[s];
		if (!GI->OwnedPlayers.IsValidIndex(OwnedIdx)) continue;
		const auto& P = GI->OwnedPlayers[OwnedIdx];
		const int32 Prof = YFTactics::GetPositionProficiency(P, SlotCfg.Pos);
		const int32 EffOVR = YFTactics::ComputeEffectiveSlotOVR(P, SlotCfg.Pos, Coach);
		const FSlateBrush* Brush = !P.ArtUrl.IsEmpty() ? Ctx.GetRemoteBrush(P.ArtUrl) : Ctx.GetCardBrush(P.CardFile);
		FVector2f UVMin, UVMax;
		YFGetCardPortraitUV(P.LeagueCN, UVMin, UVMax);
		const FVector2D Px = NormToPitchPx(SlotCfg.NormX, SlotCfg.NormY);
		const bool bLockedGK = (s == 0 && St->bSquadEditPositions);

		PitchOverlay->AddSlot()
		.HAlign(HAlign_Left).VAlign(VAlign_Top)
		.Padding(FMargin(
			FMath::Clamp(Px.X - SlotBoxW * 0.5f, 4.f, PitchLogicalW - SlotBoxW - 4.f),
			FMath::Clamp(Px.Y - SlotBoxH * 0.5f, 4.f, PitchLogicalH - SlotBoxH - 12.f), 0.f, 0.f))
		[
			SNew(SYFPitchSlotWidget).SlotIdx(s).OwnedIdx(OwnedIdx).bEditMode(St->bSquadEditPositions)
			.PlayerName(P.NameCN).Ctx(Ctx).PitchOverlayPtr(PitchOverlay)
			[
				SNew(SYFNeoBox)
				.FillColor(St->bSquadEditPositions && s > 0 ? FYFStyle::VioletSoft() : FYFStyle::NavyDeep())
				.FillAlpha(0.94f)
				.BorderColor(bLockedGK ? FYFStyle::Gold() : (St->bSquadEditPositions ? FYFStyle::Lime() : ProfColor(Prof)))
				.ShadowColor(FYFStyle::Ink()).BorderWidth(St->bSquadEditPositions ? 2.5f : 2.f)
				.ShadowOffset(FVector2D(3.f, 3.f)).CornerRadius(8.f).ContentPadding(FMargin(3.f, 2.f)).UseBlur(false)
				[
					SNew(SBox).WidthOverride(SlotBoxW - 6.f)
					[
						SNew(SVerticalBox)
						// Top slim POS + EffOVR header strip (portrait remains 100% unobstructed)
						+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(2.f, 0.f, 2.f, 1.f))
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
							[
								SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%s  #%d"), *YFTactics::PosShortCN(SlotCfg.Pos), GI->ShirtNumber(OwnedIdx))))
								.Font(FYFStyle::Font(7, true))
								.ColorAndOpacity(St->bSquadEditPositions && s > 0 ? FYFStyle::Navy() : FYFStyle::Lavender())
							]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, bLockedGK ? 2.f : 0.f, 0.f)
							[
								SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%d"), EffOVR)))
								.Font(FYFStyle::NumFont(11, true))
								.ColorAndOpacity(EffOVR >= 100 ? FLinearColor::FromSRGBColor(FColor(0x93, 0xc5, 0xfd)) : (St->bSquadEditPositions && s > 0 ? FYFStyle::Navy() : FYFStyle::Lime()))
							]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
							[
								bLockedGK
									? StaticCastSharedRef<SWidget>(SNew(SYFVectorIcon).Icon(EYFIcon::Lock).Color(FYFStyle::Gold()).Size(10.f))
									: StaticCastSharedRef<SWidget>(SNullWidget::NullWidget)
							]
						]
						// Full 3:4 card when art exists (name is already printed inside image); fallback portrait + name otherwise
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
						[
							(Brush && Brush != FYFStyle::WhiteBrush())
								? StaticCastSharedRef<SWidget>(YFMakeCardArtBox(Brush, 66.f, 88.f))
								: StaticCastSharedRef<SWidget>(
									SNew(SBorder).BorderImage(FYFStyle::WhiteBrush()).BorderBackgroundColor(FYFStyle::WithAlpha(FLinearColor::Black, 0.48f)).Padding(FMargin(1.f))
									[
										YFMakePortraitRect(Brush, 64.f, 66.f, UVMin, UVMax)
									])
						]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 2.f, 0.f, 1.f)
						[
							(Brush && Brush != FYFStyle::WhiteBrush())
								? StaticCastSharedRef<SWidget>(SNullWidget::NullWidget)
								: StaticCastSharedRef<SWidget>(
									SNew(STextBlock).Text(FText::FromString(ShortPlayerDisplayName(P.NameCN)))
									.Font(ShortPlayerDisplayName(P.NameCN).Len() >= 6 ? FCoreStyle::GetDefaultFontStyle("Bold", 9) : FYFStyle::Font(8, true))
									.ColorAndOpacity(St->bSquadEditPositions && s > 0 ? FYFStyle::Ink() : FLinearColor::White))
						]
					]
				]
			]
		];
	}

	// Bottom-right Position Edit / Save Button anchored inside pitch overlay!
	PitchOverlay->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(FMargin(14.f))
	[
		SNew(SYFNeoButton)
		.Label(St->bSquadEditPositions ? TEXT("位置保存") : TEXT("位置编辑"))
		.HasIcon(true).Icon(St->bSquadEditPositions ? EYFIcon::Check : EYFIcon::Pitch)
		.Variant(St->bSquadEditPositions ? EYFButtonVariant::Lime : EYFButtonVariant::Violet)
		.MinHeight(34.f).FontSize(11)
		.OnClicked(FOnClicked::CreateLambda([Ctx]()
		{
			Ctx.State->bSquadEditPositions = !Ctx.State->bSquadEditPositions;
			if (!Ctx.State->bSquadEditPositions)
			{
				Ctx.GI->SaveLocalClubCache();
				Ctx.GI->PushPlayerStateToServer();
				Ctx.Toast(TEXT("已保存站位"));
			}
			Ctx.Refresh();
			return FReply::Handled();
		}))
	];

	// ---- 4. Right Balanced Summary & Tactics Rail (mirrors eFootball ref image 2) ----
	const int32 TeamStrengthScore = FMath::RoundToInt(Bal.EffectiveTeamOVR * 38.5f);
	const auto Chem = GI->PreviewChemistry();
	const float DisplayScore = FMath::FloorToFloat(Chem.Score * 10.f) / 10.f;
	const bool Changed = Chem.Replaced + Chem.Moved > 0;
	const FString EditLabel = Changed
		? FString::Printf(TEXT("换人 %d · 换位 %d"), Chem.Replaced, Chem.Moved)
		: TEXT("首发稳定");
	const FString DeltaLabel = Changed
		? FString::Printf(TEXT("完赛扣 %.1f"), Chem.Previous - Chem.Score)
		: FString::Printf(TEXT("完赛 +%.1f"), Chem.After() - Chem.Score);
	const FString ChemHelp = FString::Printf(TEXT("实线为本场磨合度，虚线为预扣部分，完赛时结算。换回原阵容可撤销。\n每满 20%%，传球与视野提升 0.5%%，最高 2.5%%。\n换位按换人的 20%% 计算。多人调整或换下核心会扣得更多。\n调整前 %.1f%%    本场 %.1f%%    完赛后 %.1f%%"), Chem.Previous, DisplayScore, Chem.After());
	TSharedRef<SVerticalBox> RightRail = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
		[
			SNew(SYFNeoBox).FillColor(FYFStyle::NavyDeep()).FillAlpha(0.90f).BorderColor(FYFStyle::Violet()).ShadowColor(FYFStyle::Navy()).ContentPadding(FMargin(9.f, 12.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
				[ YFMakePill(FString::Printf(TEXT("实力 %d · 均评 %.1f"), TeamStrengthScore, Bal.EffectiveTeamOVR), FYFStyle::NavySoft(), FLinearColor::White, 9, FYFStyle::Lime()) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)
				[
					SNew(SHorizontalBox).ToolTipText(FText::FromString(ChemHelp))
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[ SNew(SYFProgressRing).Diameter(66.f).Thickness(5.f).Value(Chem.Score / 100.f).Previous(Chem.Previous / 100.f)
						.ArcColor(FYFStyle::Lime()).TrackColor(FYFStyle::WithAlpha(FLinearColor::White, .14f))
						.TextColor(FLinearColor::White).CenterText(FString::Printf(TEXT("%d/5"), Chem.Tier())) ]
					+ SHorizontalBox::Slot().FillWidth(1.f).Padding(8, 0, 0, 0).VAlign(VAlign_Center)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("磨合度 %.1f%%"), DisplayScore))).Font(FYFStyle::Font(11,true)).ColorAndOpacity(FLinearColor::White) ]
						+ SVerticalBox::Slot().AutoHeight()
						[ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("传球视野 +%.1f%%"), Chem.BonusPct()))).Font(FYFStyle::Font(9,true)).ColorAndOpacity(FYFStyle::Lime()) ]
						+ SVerticalBox::Slot().AutoHeight()
						[ SNew(STextBlock).Text(FText::FromString(EditLabel)).Font(FYFStyle::Font(9)).ColorAndOpacity(FYFStyle::Lavender()) ]
						+ SVerticalBox::Slot().AutoHeight()
						[ SNew(STextBlock).Text(FText::FromString(DeltaLabel)).Font(FYFStyle::Font(9,true)).ColorAndOpacity(Changed ? FLinearColor(1.f,.58f,.16f) : FYFStyle::Lavender()) ]
					]
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
		[
			SNew(SYFNeoBox).FillColor(FYFStyle::BgCream()).FillAlpha(FYFStyle::AlphaOuter).ContentPadding(FMargin(12.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f) [ SNew(STextBlock).Text(FText::FromString(TEXT("三区配置"))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Navy()) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f) [ SNew(SHorizontalBox) + SHorizontalBox::Slot().FillWidth(1.f) [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("前锋 %d"), Bal.AttCount))).Font(FYFStyle::Font(10, true)).ColorAndOpacity(FYFStyle::Ink()) ] + SHorizontalBox::Slot().AutoWidth() [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%.0f · ×%.2f"), Bal.AttRating, Bal.AttackFactor))).Font(FYFStyle::NumFont(10, true)).ColorAndOpacity(FYFStyle::Danger()) ] ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 1.f, 0.f, 5.f) [ SNew(SYFStatBar).Value(Bal.AttRating / 105.f).Height(6.f).FillColor(FYFStyle::Danger()) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f) [ SNew(SHorizontalBox) + SHorizontalBox::Slot().FillWidth(1.f) [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("中场 %d"), Bal.MidCount))).Font(FYFStyle::Font(10, true)).ColorAndOpacity(FYFStyle::Ink()) ] + SHorizontalBox::Slot().AutoWidth() [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%.0f · ×%.2f"), Bal.MidRating, Bal.MidfieldFactor))).Font(FYFStyle::NumFont(10, true)).ColorAndOpacity(FYFStyle::Violet()) ] ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 1.f, 0.f, 5.f) [ SNew(SYFStatBar).Value(Bal.MidRating / 105.f).Height(6.f).FillColor(FYFStyle::Violet()) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f) [ SNew(SHorizontalBox) + SHorizontalBox::Slot().FillWidth(1.f) [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("后防 %d"), Bal.DefCount))).Font(FYFStyle::Font(10, true)).ColorAndOpacity(FYFStyle::Ink()) ] + SHorizontalBox::Slot().AutoWidth() [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%.0f · ×%.2f"), Bal.DefRating, Bal.DefenseFactor))).Font(FYFStyle::NumFont(10, true)).ColorAndOpacity(FYFStyle::Navy()) ] ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 1.f, 0.f, 0.f) [ SNew(SYFStatBar).Value(Bal.DefRating / 105.f).Height(6.f).FillColor(FYFStyle::Navy()) ]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
		[
			SNew(SYFNeoBox).FillColor(FYFStyle::BgCream()).FillAlpha(FYFStyle::AlphaOuter).ContentPadding(FMargin(12.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f) [ SNew(STextBlock).Text(FText::FromString(TEXT("战术参数"))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Navy()) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f) [ MakeCompactTacticBar(TEXT("心态"), &GI->Tactics.Mentality, Ctx) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f) [ MakeCompactTacticBar(TEXT("逼抢"), &GI->Tactics.Pressing, Ctx) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f) [ MakeCompactTacticBar(TEXT("节奏"), &GI->Tactics.Tempo, Ctx) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f) [ MakeCompactTacticBar(TEXT("宽度"), &GI->Tactics.Width, Ctx) ]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
		[
			bPreMatchMode
				? StaticCastSharedRef<SWidget>(SNullWidget::NullWidget)
				: StaticCastSharedRef<SWidget>(
					SNew(SYFNeoButton).Label(TEXT("自动配置球员")).HasIcon(true).Icon(EYFIcon::Refresh).Variant(EYFButtonVariant::Lime).MinHeight(38.f)
					.OnClicked(FOnClicked::CreateLambda([Ctx]()
					{
						Ctx.GI->AutoPickBestLineup();
						Ctx.GI->SaveLocalClubCache();
						Ctx.GI->PushPlayerStateToServer();
						Ctx.Toast(TEXT("已自动配置最佳首发"));
						Ctx.Refresh();
						return FReply::Handled();
					})))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SYFNeoButton).Label(TEXT("更换教练 / 阵型")).HasIcon(true).Icon(EYFIcon::Settings).Variant(EYFButtonVariant::Navy).MinHeight(36.f)
			.OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->bShirtPanel = false; Ctx.State->bShowCoachModal = true; Ctx.Refresh(); return FReply::Handled(); }))
		]
		+ SVerticalBox::Slot().FillHeight(1.f) [ SNew(SSpacer) ];

	TSharedRef<SOverlay> Root = SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SHorizontalBox)
			// Left slim club/coach/bench/locker rail (full height)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Fill)
			[
				SNew(SBox).WidthOverride(158.f)
				[
					SNew(SYFNeoBox).FillColor(FYFStyle::BgCream()).FillAlpha(FYFStyle::AlphaOuter).BorderColor(FYFStyle::Navy()).ShadowColor(FYFStyle::Violet()).ShadowOffset(FVector2D(3.f, 3.f)).BlurStrength(12.f).ContentPadding(FMargin(10.f))
					[ LeftRail ]
				]
			]
			// Expandable 2-col Bench / Locker drawer
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Fill)
			[ DrawerWidget ]
			// Center full-height vertical pitch (exact aspect ratio via SScaleBox, dead-centered!)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Fill).HAlign(HAlign_Fill).Padding(FMargin(12.f, 0.f))
			[
				SNew(SYFNeoBox).FillColor(FYFStyle::NavyDeep()).FillAlpha(0.86f).BorderColor(FYFStyle::Navy()).ShadowColor(FYFStyle::Violet()).ShadowOffset(FVector2D(4.f, 4.f)).ContentPadding(FMargin(6.f)).UseBlur(false)
				[
					SNew(SScaleBox).Stretch(EStretch::ScaleToFit).HAlign(HAlign_Center).VAlign(VAlign_Center)
					[
						SNew(SBox).WidthOverride(PitchLogicalW).HeightOverride(PitchLogicalH)
						[ PitchOverlay ]
					]
				]
			]
			// Right compact summary & tactics rail (clears floating top-right Home icon only in regular Squad page)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Fill).Padding(FMargin(0.f, bPreMatchMode ? 0.f : 46.f, 0.f, 0.f))
			[
				SNew(SBox).WidthOverride(228.f) [ RightRail ]
			]
		];

	if (St->bShowCoachModal) Root->AddSlot() [ BuildCoachFormationModal(Ctx) ];
	else if (St->SquadPopupOwnedIdx >= 0)
	{
		if (!GI->OwnedPlayers.IsValidIndex(St->SquadPopupOwnedIdx)) St->SquadPopupOwnedIdx = -1;
		else Root->AddSlot() [ BuildPlayerActionModal(Ctx, bPreMatchMode) ];
	}
	return Root;
}
