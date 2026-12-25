#include "UI/YFViews.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "UI/FYFStyle.h"
#include "Data/YFootballGameInstance.h"
#include "Data/FootballTactics.h"
#include "Match3D/FootballMatchManager.h"
#include "SimCore/TrainingDrillCore.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

namespace
{
	constexpr float TrPitchW = 490.f;
	constexpr float TrPitchH = 590.f;
	constexpr float TrSlotW = 74.f;
	constexpr float TrSlotH = 66.f;

	FVector2D TrNormToPx(float NormX, float NormY)
	{
		const float U = 0.5f - (NormY / 0.92f);
		const float V = (0.44f - NormX) / 0.95f;
		return FVector2D(U * TrPitchW, V * TrPitchH);
	}

	FVector2D TrPxToNorm(const FVector2D& Px)
	{
		const float U = Px.X / FMath::Max(1.f, TrPitchW);
		const float V = Px.Y / FMath::Max(1.f, TrPitchH);
		return FVector2D(0.44f - V * 0.95f, (0.5f - U) * 0.92f);
	}

	FString TrShortName(const FString& Full)
	{
		FString N = Full;
		int32 Dot = INDEX_NONE;
		if (N.Len() > 4 && N.FindLastChar(TEXT('·'), Dot) && Dot < N.Len() - 1) N = N.Mid(Dot + 1);
		return N.Left(5);
	}

	void EnsureTrainingOppInitialized(const FYFViewCtx& Ctx)
	{
		UYFootballGameInstance* GI = Ctx.GI;
		FYFUIState* St = Ctx.State;
		if (!GI || !St) return;
		GI->EnsureTrainingPoolLoaded();
		if (St->bTrainOppInitialized && St->TrainOppXI.Num() >= 11 && St->TrainOppSlots.Num() >= 11) return;

		const FFootballClubInfo Opp = GI->GetClubById(GI->ActiveOpponentClubId);
		St->TrainOppClubName = Opp.NameCN.IsEmpty() ? TEXT("训练假想敌") : Opp.NameCN;
		St->TrainOppTeamId = Opp.TeamIdStr;
		St->TrainOppKitColor = Opp.PrimaryColor.A > 0.1f ? Opp.PrimaryColor : FLinearColor(0.12f, 0.36f, 0.85f, 1.f);
		St->TrainOppXI = GI->GetTrainingDefaultOpponentXI(GI->ActiveOpponentClubId);
		St->TrainOppFormation = EFormationPreset::F_433;
		St->TrainOppSlots = YFTactics::GetFormationPresetSlots(St->TrainOppFormation);
		St->TrainOppCoachId = 0;
		St->TrainSelectedOppSlot = 9;
		St->bTrainOppInitialized = true;
	}

	void DrawSafeLine(FSlateWindowElementList& Out, int32 LayerId, const FGeometry& Geo, const TArray<FVector2D>& Pts, const FLinearColor& Col, float Thick = 1.8f)
	{
		if (Pts.Num() < 2) return;
		const FVector2D Sz = Geo.GetLocalSize();
		if (Sz.X < 2.f || Sz.Y < 2.f) return;
		FSlateDrawElement::MakeLines(Out, LayerId, Geo.ToPaintGeometry(), Pts, ESlateDrawEffect::None, Col, true, Thick);
	}

	void DrawCircle(FSlateWindowElementList& Out, int32 LayerId, const FGeometry& Geo, const FVector2D& Center, float Radius, const FLinearColor& Col, int32 Segs = 24, float Thick = 1.6f)
	{
		if (Radius < 1.f) return;
		TArray<FVector2D> Pts;
		Pts.Reserve(Segs + 1);
		for (int32 i = 0; i <= Segs; ++i)
		{
			const float A = 2.f * PI * i / (float)Segs;
			Pts.Add(Center + FVector2D(FMath::Cos(A), FMath::Sin(A)) * Radius);
		}
		DrawSafeLine(Out, LayerId, Geo, Pts, Col, Thick);
	}

	void MoveTrainOppSlotCoord(FYFUIState* St, int32 SlotIdx, float NewNormX, float NewNormY)
	{
		if (!St || SlotIdx <= 0 || !St->TrainOppSlots.IsValidIndex(SlotIdx)) return;
		const FVector2D Clamped = YFTactics::ClampOutfieldCoord(NewNormX, NewNormY);
		St->TrainOppSlots[SlotIdx].NormX = Clamped.X;
		St->TrainOppSlots[SlotIdx].NormY = Clamped.Y;
		YFTactics::ResolveAntiOverlap(St->TrainOppSlots, SlotIdx);
		const FString Inferred = YFTactics::InferDefaultPositionAtCoord(St->TrainOppSlots[SlotIdx].NormX, St->TrainOppSlots[SlotIdx].NormY, false);
		if (!Inferred.IsEmpty())
		{
			St->TrainOppSlots[SlotIdx].Pos = Inferred;
			St->TrainOppSlots[SlotIdx].Role = YFTactics::GetDefaultRoleForPosition(Inferred);
		}
	}
}

// ============================================================================
// 1. Opponent Tactical Pitch Backdrop & Draggable Position Boxes
// ============================================================================
class SYFTrainOppPitchBackdrop : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SYFTrainOppPitchBackdrop) : _bShowZones(false) {}
		SLATE_ARGUMENT(bool, bShowZones)
	SLATE_END_ARGS()
	void Construct(const FArguments& A) { bShowZones = A._bShowZones; }
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(TrPitchW, TrPitchH); }
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&,
		FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle&, bool) const override
	{
		const FVector2D Sz = Geo.GetLocalSize();
		if (Sz.X < 4.f || Sz.Y < 4.f) return LayerId;
		const FSlateBrush* W = FYFStyle::WhiteBrush();
		constexpr int32 Stripes = 10;
		const float SH = Sz.Y / Stripes;
		for (int32 i = 0; i < Stripes; ++i)
		{
			FSlateDrawElement::MakeBox(Out, LayerId,
				Geo.ToPaintGeometry(FVector2f(Sz.X, SH + 1.f), FSlateLayoutTransform(FVector2f(0.f, i * SH))),
				W, ESlateDrawEffect::None, (i % 2 == 0) ? FYFStyle::PitchLight() : FYFStyle::PitchDark());
		}
		++LayerId;
		if (bShowZones)
		{
			const float AttEndY = (0.44f - 0.17f) / 0.95f * Sz.Y;
			const float MidEndY = (0.44f - (-0.18f)) / 0.95f * Sz.Y;
			FSlateDrawElement::MakeBox(Out, LayerId, Geo.ToPaintGeometry(FVector2f(Sz.X, AttEndY), FSlateLayoutTransform(FVector2f(0.f, 0.f))), W, ESlateDrawEffect::None, FYFStyle::WithAlpha(FYFStyle::Pink(), 0.12f));
			FSlateDrawElement::MakeBox(Out, LayerId, Geo.ToPaintGeometry(FVector2f(Sz.X, MidEndY - AttEndY), FSlateLayoutTransform(FVector2f(0.f, AttEndY))), W, ESlateDrawEffect::None, FYFStyle::WithAlpha(FYFStyle::Lime(), 0.08f));
			FSlateDrawElement::MakeBox(Out, LayerId, Geo.ToPaintGeometry(FVector2f(Sz.X, Sz.Y - MidEndY), FSlateLayoutTransform(FVector2f(0.f, MidEndY))), W, ESlateDrawEffect::None, FYFStyle::WithAlpha(FYFStyle::Lavender(), 0.10f));
			++LayerId;
		}
		const FLinearColor Chalk(0.95f, 0.99f, 0.95f, 0.68f);
		const float Pad = 12.f, PW = Sz.X - Pad * 2.f, PH = Sz.Y - Pad * 2.f;
		DrawSafeLine(Out, LayerId, Geo, { { Pad, Pad }, { Sz.X - Pad, Pad }, { Sz.X - Pad, Sz.Y - Pad }, { Pad, Sz.Y - Pad }, { Pad, Pad } }, Chalk, 2.f);
		DrawSafeLine(Out, LayerId, Geo, { { Pad, Sz.Y * 0.5f }, { Sz.X - Pad, Sz.Y * 0.5f } }, Chalk, 1.5f);
		const float BoxW = PW * 0.52f, BoxH = PH * 0.16f;
		DrawSafeLine(Out, LayerId, Geo, { { Sz.X * 0.5f - BoxW * 0.5f, Pad }, { Sz.X * 0.5f - BoxW * 0.5f, Pad + BoxH }, { Sz.X * 0.5f + BoxW * 0.5f, Pad + BoxH }, { Sz.X * 0.5f + BoxW * 0.5f, Pad } }, Chalk, 1.6f);
		DrawSafeLine(Out, LayerId, Geo, { { Sz.X * 0.5f - BoxW * 0.5f, Sz.Y - Pad }, { Sz.X * 0.5f - BoxW * 0.5f, Sz.Y - Pad - BoxH }, { Sz.X * 0.5f + BoxW * 0.5f, Sz.Y - Pad - BoxH }, { Sz.X * 0.5f + BoxW * 0.5f, Sz.Y - Pad } }, Chalk, 1.6f);
		DrawCircle(Out, LayerId, Geo, Sz * 0.5f, PW * 0.14f, Chalk, 32, 1.5f);
		return LayerId + 1;
	}
private:
	bool bShowZones = false;
};

class SYFTrainOppSlotBox : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SYFTrainOppSlotBox) : _SlotIdx(0), _bEditMode(false) {}
		SLATE_ARGUMENT(int32, SlotIdx)
		SLATE_ARGUMENT(bool, bEditMode)
		SLATE_ARGUMENT(FYFViewCtx, Ctx)
		SLATE_ARGUMENT(TWeakPtr<SOverlay>, PitchOverlayPtr)
		SLATE_DEFAULT_SLOT(FArguments, Content)
	SLATE_END_ARGS()

	void Construct(const FArguments& A)
	{
		SlotIdx = A._SlotIdx; bEditMode = A._bEditMode; Ctx = A._Ctx; PitchWeak = A._PitchOverlayPtr;
		ChildSlot [ A._Content.Widget ];
		SetCursor((bEditMode && SlotIdx > 0) ? EMouseCursor::CardinalCross : EMouseCursor::Hand);
	}
	virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent& E) override
	{
		if (E.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
		if (bEditMode && SlotIdx > 0)
		{
			bDragging = true;
			return FReply::Handled().CaptureMouse(SharedThis(this));
		}
		Ctx.State->TrainSelectedOppSlot = SlotIdx;
		Ctx.Refresh();
		return FReply::Handled();
	}
	virtual FReply OnMouseMove(const FGeometry&, const FPointerEvent& E) override
	{
		if (bDragging && Ctx.State && SlotIdx > 0)
		{
			if (TSharedPtr<SOverlay> PO = PitchWeak.Pin())
			{
				const FVector2D Local = PO->GetCachedGeometry().AbsoluteToLocal(E.GetScreenSpacePosition());
				const FVector2D Norm = TrPxToNorm(Local);
				MoveTrainOppSlotCoord(Ctx.State, SlotIdx, Norm.X, Norm.Y);
				return FReply::Handled();
			}
		}
		return FReply::Unhandled();
	}
	virtual FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent& E) override
	{
		if (bDragging && E.GetEffectingButton() == EKeys::LeftMouseButton)
		{
			bDragging = false;
			if (TSharedPtr<SOverlay> PO = PitchWeak.Pin())
			{
				const FVector2D Local = PO->GetCachedGeometry().AbsoluteToLocal(E.GetScreenSpacePosition());
				const FVector2D Norm = TrPxToNorm(Local);
				MoveTrainOppSlotCoord(Ctx.State, SlotIdx, Norm.X, Norm.Y);
				Ctx.State->TrainSelectedOppSlot = SlotIdx;
				Ctx.Refresh();
			}
			return FReply::Handled().ReleaseMouseCapture();
		}
		return FReply::Unhandled();
	}
private:
	int32 SlotIdx = 0;
	bool bEditMode = false;
	bool bDragging = false;
	FYFViewCtx Ctx;
	TWeakPtr<SOverlay> PitchWeak;
};

// ============================================================================
// 2. Full-Viewport Penalty Mouse-Swipe Surface (5.0s cap + Euclidean Length)
// ============================================================================
class SYFPenaltySwipeSurface : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SYFPenaltySwipeSurface) {}
		SLATE_ARGUMENT(TWeakObjectPtr<AFootballMatchManager>, MatchMgr)
	SLATE_END_ARGS()

	void Construct(const FArguments& A)
	{
		MatchMgrPtr = A._MatchMgr;
		SetCursor(EMouseCursor::Crosshairs);
	}
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1280.f, 720.f); }

	virtual void Tick(const FGeometry& Geo, const double, const float) override
	{
		if (!bHolding) return;
		HoldSec = float(FPlatformTime::Seconds() - StartWallSec);
		if (HoldSec >= 5.0f)
		{
			FinishSwipe(Geo, true);
            if(HasMouseCapture()) if(auto User=FSlateApplication::Get().GetCursorUser()) User->ReleaseCursorCapture();
		}
	}

	virtual FReply OnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& E) override
	{
		if (E.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
		if (!MatchMgrPtr.IsValid() || MatchMgrPtr->GetPenaltyDrillState().Phase != EDrillPhase::Ready)
			return FReply::Unhandled();
		bHolding = true;
		HoldSec = 0.f;
		StartWallSec = FPlatformTime::Seconds();
		StartLocal = Geo.AbsoluteToLocal(E.GetScreenSpacePosition());
		CurLocal = StartLocal;
		return FReply::Handled().CaptureMouse(SharedThis(this));
	}

	virtual FReply OnMouseMove(const FGeometry& Geo, const FPointerEvent& E) override
	{
		if (!bHolding) return FReply::Unhandled();
		CurLocal = Geo.AbsoluteToLocal(E.GetScreenSpacePosition());
		HoldSec = float(FPlatformTime::Seconds() - StartWallSec);
		if (HoldSec >= 5.0f)
		{
			FinishSwipe(Geo, true);
			return FReply::Handled().ReleaseMouseCapture();
		}
		return FReply::Handled();
	}

	virtual FReply OnMouseButtonUp(const FGeometry& Geo, const FPointerEvent& E) override
	{
		if (E.GetEffectingButton() == EKeys::LeftMouseButton)
		{
			if (bHolding)
			{
				CurLocal = Geo.AbsoluteToLocal(E.GetScreenSpacePosition());
				HoldSec = float(FPlatformTime::Seconds() - StartWallSec);
				FinishSwipe(Geo, HoldSec >= 5.0f);
			}
			return HasMouseCapture() ? FReply::Handled().ReleaseMouseCapture() : FReply::Handled();
		}
		return FReply::Unhandled();
	}

	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&,
		FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle&, bool) const override
	{
		const FVector2D Sz = Geo.GetLocalSize();
		if (Sz.X < 10.f || Sz.Y < 10.f || !MatchMgrPtr.IsValid()) return LayerId;
		const auto& PS = MatchMgrPtr->GetPenaltyDrillState();
		const FSlateBrush* W = FYFStyle::WhiteBrush();

		if (PS.Phase == EDrillPhase::Ready)
		{
			// Subtle center prompt pill when idle
			if (!bHolding)
			{
				const FString Hint = PS.bUserAttacks
					? TEXT("拖动瞄准，滑得越远力度越大。5 秒后自动射门。")
					: TEXT("拖动选择扑救方向和距离。5 秒后自动扑救。");
				const float BoxW = 540.f, BoxH = 34.f;
				const FVector2f Pos((Sz.X - BoxW) * 0.5f, Sz.Y - 64.f);
				FSlateDrawElement::MakeBox(Out, LayerId, Geo.ToPaintGeometry(FVector2f(BoxW, BoxH), FSlateLayoutTransform(Pos)), W, ESlateDrawEffect::None, FYFStyle::WithAlpha(FYFStyle::NavyDeep(), 0.85f));
				FSlateDrawElement::MakeText(Out, LayerId + 1, Geo.ToPaintGeometry(FVector2f(BoxW, BoxH), FSlateLayoutTransform(Pos + FVector2f(14.f, 8.f))), Hint, FYFStyle::Font(11, true), ESlateDrawEffect::None, FYFStyle::Lime());
			}
			else
			{
				const float RefLen = FMath::Min(Sz.X, Sz.Y) * 0.30f;
				const float Dist = FVector2D::Distance(StartLocal, CurLocal);
				const float Power = FMath::Clamp(Dist / FMath::Max(40.f, RefLen), 0.f, 1.25f);
				const FLinearColor LineCol = Power > 0.90f ? FYFStyle::Danger() : (Power > 0.65f ? FYFStyle::Gold() : FYFStyle::Lime());

				DrawCircle(Out, LayerId, Geo, StartLocal, 12.f, FYFStyle::Lime(), 20, 2.5f);
				DrawSafeLine(Out, LayerId + 1, Geo, { StartLocal, CurLocal }, LineCol, 4.0f);
				DrawCircle(Out, LayerId + 1, Geo, CurLocal, 10.f + Power * 14.f, LineCol, 20, 2.5f);

				// 0..5s countdown bar at bottom center
				const float BarW = 360.f, BarH = 12.f;
				const float RemFrac = FMath::Clamp(1.f - HoldSec / 5.0f, 0.f, 1.f);
				const FVector2f BPos((Sz.X - BarW) * 0.5f, Sz.Y - 58.f);
				FSlateDrawElement::MakeBox(Out, LayerId, Geo.ToPaintGeometry(FVector2f(BarW, BarH), FSlateLayoutTransform(BPos)), W, ESlateDrawEffect::None, FYFStyle::WithAlpha(FYFStyle::NavyDeep(), 0.88f));
				const FLinearColor TimeCol = RemFrac < 0.25f ? FYFStyle::Danger() : (RemFrac < 0.5f ? FYFStyle::Gold() : FYFStyle::Lime());
				FSlateDrawElement::MakeBox(Out, LayerId + 1, Geo.ToPaintGeometry(FVector2f(BarW * RemFrac, BarH), FSlateLayoutTransform(BPos)), W, ESlateDrawEffect::None, TimeCol);
				const FString Readout = FString::Printf(TEXT("剩余 %.1fs  ·  长度 %.0fpx  ·  力度 %.0f%%"), FMath::Max(0.f, 5.0f - HoldSec), Dist, Power * 100.f);
				FSlateDrawElement::MakeText(Out, LayerId + 1, Geo.ToPaintGeometry(FVector2f(BarW, 24.f), FSlateLayoutTransform(BPos + FVector2f(0.f, -24.f))), Readout, FYFStyle::Font(12, true), ESlateDrawEffect::None, FLinearColor::White);
			}
		}
		else if (PS.Phase == EDrillPhase::Settled && !(PS.bShootoutMode && PS.ShootoutScore.Winner >= 0))
		{
			// 60fps auto-advance countdown bar during the 2.8s post-kick display window
			const float BarW = 420.f, BarH = 10.f;
			const float Rem = FMath::Max(0.f, PS.AutoNextDelaySec - PS.SettledWaitSec);
			const float Frac = FMath::Clamp(Rem / FMath::Max(0.1f, PS.AutoNextDelaySec), 0.f, 1.f);
			const FVector2f BPos((Sz.X - BarW) * 0.5f, Sz.Y - 52.f);
			FSlateDrawElement::MakeBox(Out, LayerId, Geo.ToPaintGeometry(FVector2f(BarW, BarH), FSlateLayoutTransform(BPos)), W, ESlateDrawEffect::None, FYFStyle::WithAlpha(FYFStyle::NavyDeep(), 0.88f));
			FSlateDrawElement::MakeBox(Out, LayerId + 1, Geo.ToPaintGeometry(FVector2f(BarW * Frac, BarH), FSlateLayoutTransform(BPos)), W, ESlateDrawEffect::None, FYFStyle::Lime());
			const FString Label = PS.bShootoutMode
				? FString::Printf(TEXT("%.1fs 后自动下一轮（切换为%s）"), Rem, PS.bUserAttacks ? TEXT("防守扑点") : TEXT("进攻主罚"))
				: FString::Printf(TEXT("%.1fs 后自动下一球"), Rem);
			FSlateDrawElement::MakeText(Out, LayerId + 1, Geo.ToPaintGeometry(FVector2f(BarW, 24.f), FSlateLayoutTransform(BPos + FVector2f(0.f, -24.f))), Label, FYFStyle::Font(12, true), ESlateDrawEffect::None, FYFStyle::Lime());
		}
		return LayerId + 2;
	}

private:
	void FinishSwipe(const FGeometry& Geo, bool bTimedOut)
	{
		bHolding = false;
		if (!MatchMgrPtr.IsValid()) return;
		const FVector2D Sz = Geo.GetLocalSize();
		const float RefLen = FMath::Min(Sz.X, Sz.Y) * 0.30f;
		const auto& PS = MatchMgrPtr->GetPenaltyDrillState();
		const auto Swipe = YDrill::EvaluatePenaltySwipe(
			StartLocal.X, StartLocal.Y, CurLocal.X, CurLocal.Y,
			bTimedOut ? 5.0f : HoldSec, RefLen, PS.bUserAttacks);
		MatchMgrPtr->SubmitPenaltyUserSwipe(Swipe);
	}

	TWeakObjectPtr<AFootballMatchManager> MatchMgrPtr;
	bool bHolding = false;
	float HoldSec = 0.f;
	double StartWallSec = 0.0;
	FVector2D StartLocal = FVector2D::ZeroVector;
	FVector2D CurLocal = FVector2D::ZeroVector;
};

// ============================================================================
// 3. Semi-Transparent Overhead Corner Arc Tactical Canvas (3-Curve Overlay!)
// ============================================================================
class SYFCornerArcCanvas : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SYFCornerArcCanvas) {}
		SLATE_ARGUMENT(TWeakObjectPtr<AFootballMatchManager>, MatchMgr)
	SLATE_END_ARGS()

	void Construct(const FArguments& A)
	{
		MatchMgrPtr = A._MatchMgr;
		SetCursor(EMouseCursor::Crosshairs);
	}
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(400.f, 360.f); }

	virtual void Tick(const FGeometry& Geo, const double, const float) override
	{
		if (!bDrawing) return;
		HoldSec = float(FPlatformTime::Seconds() - StartWallSec);
		if (HoldSec >= 5.0f)
		{
			FinishStroke(Geo, true);
		}
	}

	virtual FReply OnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& E) override
	{
		if (E.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
		if (!MatchMgrPtr.IsValid() || MatchMgrPtr->GetCornerDrillState().Phase != EDrillPhase::Ready)
			return FReply::Unhandled();
		bDrawing = true;
		HoldSec = 0.f;
		StartWallSec = FPlatformTime::Seconds();
		RawLocalPts.Reset();
		const FVector2D Loc = Geo.AbsoluteToLocal(E.GetScreenSpacePosition());
		RawLocalPts.Add(Loc);
		return FReply::Handled().CaptureMouse(SharedThis(this));
	}

	virtual FReply OnMouseMove(const FGeometry& Geo, const FPointerEvent& E) override
	{
		if (!bDrawing) return FReply::Unhandled();
		const FVector2D Loc = Geo.AbsoluteToLocal(E.GetScreenSpacePosition());
		if (RawLocalPts.Num() == 0 || FVector2D::Distance(RawLocalPts.Last(), Loc) >= 6.f)
		{
			RawLocalPts.Add(Loc);
		}
		HoldSec = float(FPlatformTime::Seconds() - StartWallSec);
		if (HoldSec >= 5.0f)
		{
			FinishStroke(Geo, true);
			return FReply::Handled().ReleaseMouseCapture();
		}
		return FReply::Handled();
	}

	virtual FReply OnMouseButtonUp(const FGeometry& Geo, const FPointerEvent& E) override
	{
		if (E.GetEffectingButton() == EKeys::LeftMouseButton)
		{
			if (bDrawing)
			{
				const FVector2D Loc = Geo.AbsoluteToLocal(E.GetScreenSpacePosition());
				if (RawLocalPts.Num() == 0 || FVector2D::Distance(RawLocalPts.Last(), Loc) >= 2.f) RawLocalPts.Add(Loc);
				HoldSec = float(FPlatformTime::Seconds() - StartWallSec);
				FinishStroke(Geo, HoldSec >= 5.0f);
			}
			return HasMouseCapture() ? FReply::Handled().ReleaseMouseCapture() : FReply::Handled();
		}
		return FReply::Unhandled();
	}

	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&,
		FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle&, bool) const override
	{
		const FVector2D Sz = Geo.GetLocalSize();
		if (Sz.X < 10.f || Sz.Y < 10.f || !MatchMgrPtr.IsValid()) return LayerId;
		const FSlateBrush* W = FYFStyle::WhiteBrush();
		const auto& CS = MatchMgrPtr->GetCornerDrillState();
		const auto& CW = MatchMgrPtr->GetCornerSimWorld();

		// UE5 left-handed mapping: Goal at top X=52.5, Mid X=26 at bottom; LEFT=-Y on left .. RIGHT=+Y on right
		auto WorldToPx = [&](float WX, float WY) -> FVector2D
		{
			const float U = (35.f + WY) / 70.f;
			const float V = (54.f - WX) / 28.f;
			return FVector2D(U * Sz.X, V * Sz.Y);
		};

		// Turf translucent glass backing
		FSlateDrawElement::MakeBox(Out, LayerId, Geo.ToPaintGeometry(), W, ESlateDrawEffect::None, FYFStyle::WithAlpha(FYFStyle::NavyDeep(), 0.78f));
		++LayerId;

		// Golden danger zone rectangle (X in [40.8..48.8], |Y|<=6.8)
		const FVector2D GTL = WorldToPx(48.8f, -6.8f);
		const FVector2D GBR = WorldToPx(40.8f, 6.8f);
		FSlateDrawElement::MakeBox(Out, LayerId,
			Geo.ToPaintGeometry(FVector2f(GBR.X - GTL.X, GBR.Y - GTL.Y), FSlateLayoutTransform(FVector2f(GTL.X, GTL.Y))),
			W, ESlateDrawEffect::None, FYFStyle::WithAlpha(FYFStyle::Lime(), 0.14f));
		DrawSafeLine(Out, LayerId, Geo, { GTL, FVector2D(GBR.X, GTL.Y), GBR, FVector2D(GTL.X, GBR.Y), GTL }, FYFStyle::WithAlpha(FYFStyle::Lime(), 0.55f), 1.3f);
		++LayerId;

		// Pitch chalk lines
		const FLinearColor Chalk(0.92f, 0.96f, 1.f, 0.55f);
		DrawSafeLine(Out, LayerId, Geo, { WorldToPx(26.f, 34.f), WorldToPx(52.5f, 34.f), WorldToPx(52.5f, -34.f), WorldToPx(26.f, -34.f) }, Chalk, 1.8f);
		// Penalty box (X=36..52.5, |Y|<=20.16)
		DrawSafeLine(Out, LayerId, Geo, { WorldToPx(52.5f, 20.16f), WorldToPx(36.f, 20.16f), WorldToPx(36.f, -20.16f), WorldToPx(52.5f, -20.16f) }, Chalk, 1.5f);
		// 6-yard box (X=47..52.5, |Y|<=9.16)
		DrawSafeLine(Out, LayerId, Geo, { WorldToPx(52.5f, 9.16f), WorldToPx(47.f, 9.16f), WorldToPx(47.f, -9.16f), WorldToPx(52.5f, -9.16f) }, Chalk, 1.3f);
		// Goal mouth
		DrawSafeLine(Out, LayerId, Geo, { WorldToPx(52.5f, 3.66f), WorldToPx(53.8f, 3.66f), WorldToPx(53.8f, -3.66f), WorldToPx(52.5f, -3.66f) }, FLinearColor::White, 2.5f);
		// Corner flag dot
		const YSim::Vec3 CSpot = YDrill::CornerSpotWorld(CS.bLeftCorner, 1.f);
		DrawCircle(Out, LayerId + 1, Geo, WorldToPx(CSpot.X, CSpot.Y), 7.f, FYFStyle::Gold(), 16, 2.4f);

		// Live 22-player dots
		for (int32 i = 0; i < 22; ++i)
		{
			const auto& P = CW.Players[i];
			if (P.Pos.X < 24.f) continue;
			const FVector2D Pt = WorldToPx(P.Pos.X, P.Pos.Y);
			const FLinearColor DotCol = P.Profile.bIsGK ? FLinearColor(0.10f, 0.90f, 0.45f, 1.f)
				: (P.Team == 0 ? FLinearColor(0.95f, 0.25f, 0.28f, 1.f) : FLinearColor(0.24f, 0.56f, 0.98f, 1.f));
			FSlateDrawElement::MakeBox(Out, LayerId + 1,
				Geo.ToPaintGeometry(FVector2f(8.f, 8.f), FSlateLayoutTransform(FVector2f(Pt.X - 4.f, Pt.Y - 4.f))),
				W, ESlateDrawEffect::None, DotCol);
		}
		++LayerId;

		// 3-Curve Comparison Overlay (Raw / Standard / Actual)
		if (CS.bHasPlan)
		{
			auto ConvertVec = [&](const std::vector<YSim::Vec3>& Src)
			{
				TArray<FVector2D> OutPts;
				OutPts.Reserve((int32)Src.size());
				for (const auto& V : Src) OutPts.Add(WorldToPx(V.X, V.Y));
				return OutPts;
			};
			// 1) Raw user curve (Lavender)
			DrawSafeLine(Out, LayerId, Geo, ConvertVec(CS.Plan.RawWorldPts), FYFStyle::WithAlpha(FYFStyle::Lavender(), 0.72f), 2.0f);
			// 2) Standard fitted physical arc (Cyan)
			DrawSafeLine(Out, LayerId, Geo, ConvertVec(CS.Plan.StandardWorldPts), FLinearColor(0.15f, 0.85f, 1.f, 0.90f), 2.4f);
			// 3) Actual executed deviated trajectory (Lime, or Gold if 负负得正!)
			const FLinearColor ActCol = CS.Plan.bDoubleNegative ? FYFStyle::Gold() : FYFStyle::Lime();
			DrawSafeLine(Out, LayerId + 1, Geo, ConvertVec(CS.Plan.ActualWorldPts), ActCol, 3.2f);
			DrawCircle(Out, LayerId + 1, Geo, WorldToPx(CS.Plan.ActualLanding.X, CS.Plan.ActualLanding.Y), 6.f, ActCol, 16, 2.2f);
			DrawCircle(Out, LayerId + 1, Geo, WorldToPx(CS.Plan.StandardLanding.X, CS.Plan.StandardLanding.Y), 4.5f, FLinearColor(0.15f, 0.85f, 1.f, 0.95f), 14, 1.8f);
		}
		if (bDrawing && RawLocalPts.Num() >= 2)
		{
			DrawSafeLine(Out, LayerId + 2, Geo, RawLocalPts, FYFStyle::Lime(), 3.0f);
		}
		// Live Ball dot
		const FVector2D BPx = WorldToPx(CW.Ball.Pos.X, CW.Ball.Pos.Y);
		FSlateDrawElement::MakeBox(Out, LayerId + 3,
			Geo.ToPaintGeometry(FVector2f(7.f, 7.f), FSlateLayoutTransform(FVector2f(BPx.X - 3.5f, BPx.Y - 3.5f))),
			W, ESlateDrawEffect::None, FLinearColor::White);
		return LayerId + 4;
	}

private:
	void FinishStroke(const FGeometry& Geo, bool bTimedOut)
	{
		bDrawing = false;
		if (!MatchMgrPtr.IsValid()) return;
		const FVector2D Sz = Geo.GetLocalSize();
		const auto& CS = MatchMgrPtr->GetCornerDrillState();
		std::vector<YSim::Vec3> WorldPts;
		for (const FVector2D& Pt : RawLocalPts)
		{
			const float WY = (Pt.X / FMath::Max(1.f, Sz.X)) * 70.f - 35.f;
			const float WX = 54.f - (Pt.Y / FMath::Max(1.f, Sz.Y)) * 28.f;
			WorldPts.emplace_back(WX, WY, YSim::BallRadius);
		}
		MatchMgrPtr->SubmitCornerUserStroke(WorldPts, bTimedOut ? 5.0f : HoldSec, false);
		RawLocalPts.Reset();
	}

	TWeakObjectPtr<AFootballMatchManager> MatchMgrPtr;
	bool bDrawing = false;
	float HoldSec = 0.f;
	double StartWallSec = 0.0;
	TArray<FVector2D> RawLocalPts;
};

// Full-viewport direct 3D mouse-swipe surface for Corner Practice (records full polyline + fits along taker facing!)
class SYFCornerSwipeSurface : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SYFCornerSwipeSurface) {}
		SLATE_ARGUMENT(TWeakObjectPtr<AFootballMatchManager>, MatchMgr)
	SLATE_END_ARGS()

	void Construct(const FArguments& A)
	{
		MatchMgrPtr = A._MatchMgr;
		SetCursor(EMouseCursor::Crosshairs);
	}
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1280.f, 720.f); }

	virtual void Tick(const FGeometry& Geo, const double, const float) override
	{
		if (!bDrawing) return;
		HoldSec = float(FPlatformTime::Seconds() - StartWallSec);
		if (HoldSec >= 5.0f)
		{
			FinishSwipe(Geo, true);
		}
	}

	virtual FReply OnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& E) override
	{
		if (E.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
		if (!MatchMgrPtr.IsValid() || MatchMgrPtr->GetCornerDrillState().Phase != EDrillPhase::Ready)
			return FReply::Unhandled();
		bDrawing = true;
		HoldSec = 0.f;
		StartWallSec = FPlatformTime::Seconds();
		RawLocalPts.Reset();
		RawLocalPts.Add(Geo.AbsoluteToLocal(E.GetScreenSpacePosition()));
		return FReply::Handled().CaptureMouse(SharedThis(this));
	}

	virtual FReply OnMouseMove(const FGeometry& Geo, const FPointerEvent& E) override
	{
		if (!bDrawing) return FReply::Unhandled();
		const FVector2D Loc = Geo.AbsoluteToLocal(E.GetScreenSpacePosition());
		if (RawLocalPts.Num() == 0 || FVector2D::Distance(RawLocalPts.Last(), Loc) >= 6.f)
		{
			RawLocalPts.Add(Loc);
		}
		HoldSec = float(FPlatformTime::Seconds() - StartWallSec);
		if (HoldSec >= 5.0f)
		{
			FinishSwipe(Geo, true);
			return FReply::Handled().ReleaseMouseCapture();
		}
		return FReply::Handled();
	}

	virtual FReply OnMouseButtonUp(const FGeometry& Geo, const FPointerEvent& E) override
	{
		if (E.GetEffectingButton() == EKeys::LeftMouseButton)
		{
			if (bDrawing)
			{
				const FVector2D Loc = Geo.AbsoluteToLocal(E.GetScreenSpacePosition());
				if (RawLocalPts.Num() == 0 || FVector2D::Distance(RawLocalPts.Last(), Loc) >= 2.f) RawLocalPts.Add(Loc);
				HoldSec = float(FPlatformTime::Seconds() - StartWallSec);
				FinishSwipe(Geo, HoldSec >= 5.0f);
			}
			return HasMouseCapture() ? FReply::Handled().ReleaseMouseCapture() : FReply::Handled();
		}
		return FReply::Unhandled();
	}

	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&,
		FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle&, bool) const override
	{
		const FVector2D Sz = Geo.GetLocalSize();
		if (Sz.X < 10.f || Sz.Y < 10.f || !MatchMgrPtr.IsValid()) return LayerId;
		const auto& CS = MatchMgrPtr->GetCornerDrillState();
		const FSlateBrush* W = FYFStyle::WhiteBrush();

		if (CS.Phase == EDrillPhase::Ready)
		{
			if (!bDrawing)
			{
				const FString Hint = TEXT("直接滑动 3D 画面发出角球（或右上角雷达画线）· 轨迹结合球员朝向与属性拟合（最长 5 秒）");
				const float BoxW = 590.f, BoxH = 34.f;
				const FVector2f Pos((Sz.X - BoxW) * 0.5f, Sz.Y - 58.f);
				FSlateDrawElement::MakeBox(Out, LayerId, Geo.ToPaintGeometry(FVector2f(BoxW, BoxH), FSlateLayoutTransform(Pos)), W, ESlateDrawEffect::None, FYFStyle::WithAlpha(FYFStyle::NavyDeep(), 0.85f));
				FSlateDrawElement::MakeText(Out, LayerId + 1, Geo.ToPaintGeometry(FVector2f(BoxW, BoxH), FSlateLayoutTransform(Pos + FVector2f(14.f, 8.f))), Hint, FYFStyle::Font(11, true), ESlateDrawEffect::None, FYFStyle::Lime());
			}
			else
			{
				if (RawLocalPts.Num() >= 1) DrawCircle(Out, LayerId, Geo, RawLocalPts[0], 10.f, FYFStyle::Gold(), 18, 2.5f);
				if (RawLocalPts.Num() >= 2)
				{
					DrawSafeLine(Out, LayerId + 1, Geo, RawLocalPts, FYFStyle::Lime(), 4.0f);
					DrawCircle(Out, LayerId + 1, Geo, RawLocalPts.Last(), 12.f, FYFStyle::Lime(), 18, 2.5f);
				}
				const float BarW = 360.f, BarH = 11.f;
				const float RemFrac = FMath::Clamp(1.f - HoldSec / 5.0f, 0.f, 1.f);
				const FVector2f BPos((Sz.X - BarW) * 0.5f, Sz.Y - 56.f);
				FSlateDrawElement::MakeBox(Out, LayerId, Geo.ToPaintGeometry(FVector2f(BarW, BarH), FSlateLayoutTransform(BPos)), W, ESlateDrawEffect::None, FYFStyle::WithAlpha(FYFStyle::NavyDeep(), 0.88f));
				const FLinearColor TimeCol = RemFrac < 0.25f ? FYFStyle::Danger() : (RemFrac < 0.5f ? FYFStyle::Gold() : FYFStyle::Lime());
				FSlateDrawElement::MakeBox(Out, LayerId + 1, Geo.ToPaintGeometry(FVector2f(BarW * RemFrac, BarH), FSlateLayoutTransform(BPos)), W, ESlateDrawEffect::None, TimeCol);
				const FString Readout = FString::Printf(TEXT("剩余 %.1fs  ·  采样点 %d  ·  松手即按朝向拟合开出"), FMath::Max(0.f, 5.0f - HoldSec), RawLocalPts.Num());
				FSlateDrawElement::MakeText(Out, LayerId + 1, Geo.ToPaintGeometry(FVector2f(BarW, 24.f), FSlateLayoutTransform(BPos + FVector2f(0.f, -24.f))), Readout, FYFStyle::Font(12, true), ESlateDrawEffect::None, FLinearColor::White);
			}
		}
		else if (CS.Phase == EDrillPhase::Settled)
		{
			const float BarW = 420.f, BarH = 10.f;
			const float Rem = FMath::Max(0.f, CS.AutoNextDelaySec - CS.SettledWaitSec);
			const float Frac = FMath::Clamp(Rem / FMath::Max(0.1f, CS.AutoNextDelaySec), 0.f, 1.f);
			const FVector2f BPos((Sz.X - BarW) * 0.5f, Sz.Y - 52.f);
			FSlateDrawElement::MakeBox(Out, LayerId, Geo.ToPaintGeometry(FVector2f(BarW, BarH), FSlateLayoutTransform(BPos)), W, ESlateDrawEffect::None, FYFStyle::WithAlpha(FYFStyle::NavyDeep(), 0.88f));
			FSlateDrawElement::MakeBox(Out, LayerId + 1, Geo.ToPaintGeometry(FVector2f(BarW * Frac, BarH), FSlateLayoutTransform(BPos)), W, ESlateDrawEffect::None, FYFStyle::Lime());
			const FString Label = FString::Printf(TEXT("%.1fs 后自动重踢并清空雷达痕迹"), Rem);
			FSlateDrawElement::MakeText(Out, LayerId + 1, Geo.ToPaintGeometry(FVector2f(BarW, 24.f), FSlateLayoutTransform(BPos + FVector2f(0.f, -24.f))), Label, FYFStyle::Font(12, true), ESlateDrawEffect::None, FYFStyle::Lime());
		}
		return LayerId + 2;
	}

private:
	void FinishSwipe(const FGeometry& Geo, bool bTimedOut)
	{
		bDrawing = false;
		if (!MatchMgrPtr.IsValid()) return;
		const FVector2D Sz = Geo.GetLocalSize();
		const auto& CS = MatchMgrPtr->GetCornerDrillState();
		const auto& CW = MatchMgrPtr->GetCornerSimWorld();
		const YSim::Vec3 CSpot = YDrill::CornerSpotWorld(CS.bLeftCorner, 1.f);
		const float FacingYaw = CW.Players[CS.TakerSlotIdx].FacingYawRad;

		std::vector<std::pair<float, float>> ScreenPts;
		ScreenPts.reserve(RawLocalPts.Num());
		for (const FVector2D& Pt : RawLocalPts) ScreenPts.emplace_back(Pt.X, Pt.Y);
		const auto WorldPts = YDrill::MapScreenSwipeToCornerWorldPts(ScreenPts, Sz.X, Sz.Y, CSpot, FacingYaw, CS.bLeftCorner);
		MatchMgrPtr->SubmitCornerUserStroke(WorldPts, bTimedOut ? 5.0f : HoldSec, true);
		RawLocalPts.Reset();
	}

	TWeakObjectPtr<AFootballMatchManager> MatchMgrPtr;
	bool bDrawing = false;
	float HoldSec = 0.f;
	double StartWallSec = 0.0;
	TArray<FVector2D> RawLocalPts;
};

// ============================================================================
// 4. Training Hub & Attacking Match Opponent Editor Page
// ============================================================================
static TSharedRef<SWidget> BuildTrainingHubPanel(const FYFViewCtx& Ctx)
{
	auto LaunchPenalty = [Ctx]()
	{
		if (!Ctx.GI || !Ctx.MatchMgr || Ctx.GI->OwnedPlayers.Num() == 0) return FReply::Handled();
		EnsureTrainingOppInitialized(Ctx);
		TArray<FFootballPlayerCard> UserSquad = Ctx.GI->GetStartingXICards();
		if (UserSquad.Num() == 0) UserSquad = Ctx.GI->OwnedPlayers;
		const TArray<FFootballPlayerCard>& OppSquad = Ctx.State->TrainOppXI;
		const FFootballClubInfo HomeClub = Ctx.GI->GetClubById(Ctx.GI->UserClubNumericId > 0 ? Ctx.GI->UserClubNumericId : 1);
		const int32 DefaultUserTaker = UserSquad.Num() > 9 ? 9 : (UserSquad.Num() > 1 ? 1 : 0);
		const int32 DefaultOppTaker = OppSquad.Num() > 9 ? 9 : (OppSquad.Num() > 1 ? 1 : 0);
		Ctx.State->TrainPenaltyTakerIdx = Ctx.State->bTrainPenaltyAttack ? DefaultUserTaker : DefaultOppTaker;
		Ctx.State->TrainPenaltyKeeperIdx = 0;
		Ctx.MatchMgr->EnterTrainingPenalty(
			UserSquad, OppSquad,
			DefaultUserTaker, 0,
			DefaultOppTaker, 0,
			Ctx.State->bTrainPenaltyAttack, Ctx.State->bTrainPenaltyShootout,
			HomeClub.PrimaryColor, Ctx.State->TrainOppKitColor);
		Ctx.Refresh();
		return FReply::Handled();
	};
	auto LaunchCorner = [Ctx]()
	{
		if (!Ctx.GI || !Ctx.MatchMgr || Ctx.GI->OwnedPlayers.Num() == 0) return FReply::Handled();
		EnsureTrainingOppInitialized(Ctx);
		const TArray<FFootballPlayerCard> HomeXI = Ctx.GI->GetStartingXICards();
		const FFootballClubInfo HomeClub = Ctx.GI->GetClubById(Ctx.GI->UserClubNumericId > 0 ? Ctx.GI->UserClubNumericId : 1);
		Ctx.MatchMgr->EnterTrainingCorner(
			HomeXI, Ctx.State->TrainOppXI,
			Ctx.State->TrainCornerTakerSlot, Ctx.State->bTrainCornerLeft,
			HomeClub.PrimaryColor, Ctx.State->TrainOppKitColor);
		Ctx.Refresh();
		return FReply::Handled();
	};

	auto MakeModeCard = [&](const FString& Kicker, const FString& Title, const FString& Desc, const FString& Badge, const FLinearColor& Accent, FOnClicked OnClick)
	{
		return SNew(SButton)
			.ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder"))
			.ContentPadding(0.f)
			.OnClicked(OnClick)
			[
				SNew(SYFNeoBox)
				.FillColor(FYFStyle::NavyDeep()).FillAlpha(0.94f)
				.BorderColor(FYFStyle::Ink()).ShadowColor(Accent)
				.BorderWidth(2.5f).ShadowOffset(FVector2D(5.f, 5.f))
				.CornerRadius(12.f).ContentPadding(FMargin(22.f, 20.f)).UseBlur(false)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[ SNew(STextBlock).Text(FText::FromString(Kicker)).Font(FYFStyle::Font(10, true)).ColorAndOpacity(Accent) ]
						+ SHorizontalBox::Slot().AutoWidth()
						[ YFMakePill(Badge, Accent, FYFStyle::Ink(), 9, FYFStyle::NavyDeep()) ]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 18.f, 0.f, 8.f)
					[ SNew(STextBlock).Text(FText::FromString(Title)).Font(FYFStyle::Font(24, true)).ColorAndOpacity(FLinearColor::White) ]
					+ SVerticalBox::Slot().FillHeight(1.f)
					[ SNew(STextBlock).Text(FText::FromString(Desc)).Font(FYFStyle::Font(12)).ColorAndOpacity(FYFStyle::Lavender()).AutoWrapText(true) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 16.f, 0.f, 0.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f) [ SNew(SSpacer) ]
						+ SHorizontalBox::Slot().AutoWidth() [ YFMakePill(TEXT("进入练习 →"), FYFStyle::NavySoft(), Accent, 10, Accent) ]
					]
				]
			];
	};

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 16.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 12.f, 0.f)
			[ SNew(STextBlock).Text(FText::FromString(TEXT("训练中心"))).Font(FYFStyle::Font(28, true)).ColorAndOpacity(FYFStyle::Navy()) ]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[ YFMakePill(TEXT("纯内存快照沙盒 · 零损耗不存档"), FYFStyle::Lime(), FYFStyle::Ink(), 10, FYFStyle::Navy()) ]
		]
		+ SVerticalBox::Slot().FillHeight(1.f).Padding(0.f, 8.f, 0.f, 20.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 12.f, 0.f)
			[
				MakeModeCard(
					TEXT("ATTACKING MATCH"), TEXT("进攻练习"),
					TEXT("自定义对手球队阵容：拖拽 11 个位置盒子、从全量俱乐部花名册与核心池按星级/类型筛选并按能力值排序替换球员，配置阵型教练与难度后与当前球队快照自动比赛（AI vs AI）。"),
					TEXT("11v11 自动"), FYFStyle::Lime(),
					FOnClicked::CreateLambda([Ctx]() { EnsureTrainingOppInitialized(Ctx); Ctx.State->TrainingSubTab = 1; Ctx.Refresh(); return FReply::Handled(); }))
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(6.f, 0.f)
			[
				MakeModeCard(
					TEXT("PENALTY DRILL"), TEXT("点球练习"),
					TEXT("自由切换进攻方 / 防守方、自由单球 / 点球大战（每球自动交替攻守与轮换主罚手）、自定义球员与门将。按住鼠标滑动（5秒内松开或超时强制结算），欧氏长度定力度，真实还原漏勺脱手、打飞机、打歪与极限扑救。"),
					TEXT("5s 滑动手势"), FYFStyle::Pink(),
					FOnClicked::CreateLambda(LaunchPenalty))
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(12.f, 0.f, 0.f, 0.f)
			[
				MakeModeCard(
					TEXT("CORNER DRILL"), TEXT("角球练习"),
					TEXT("可选左侧/右侧角球。在俯视战术画板上自由手绘弧线 → 拟合标准马格努斯弧线 → 按弧线球/空中传球数值计算偏差，支持「负负得正」判定与完整 3D 站位争顶、门将摘击、头球/大脚解围。"),
					TEXT("三线弧线对照"), FYFStyle::Gold(),
					FOnClicked::CreateLambda(LaunchCorner))
			]
		];
}

static TSharedRef<SWidget> BuildAttackingSetupPanel(const FYFViewCtx& Ctx)
{
	UYFootballGameInstance* GI = Ctx.GI;
	FYFUIState* St = Ctx.State;
	EnsureTrainingOppInitialized(Ctx);

	TSharedRef<SOverlay> PitchOverlay = SNew(SOverlay);
	PitchOverlay->AddSlot() [ SNew(SYFTrainOppPitchBackdrop).bShowZones(St->bTrainEditPositions) ];
	const FCoachInfo OppCoach = YFTactics::GetCoachById(St->TrainOppCoachId);

	for (int32 s = 0; s < 11 && s < St->TrainOppSlots.Num() && s < St->TrainOppXI.Num(); ++s)
	{
		const FSquadSlotConfig& SlotCfg = St->TrainOppSlots[s];
		const FFootballPlayerCard& P = St->TrainOppXI[s];
		const FVector2D Px = TrNormToPx(SlotCfg.NormX, SlotCfg.NormY);
		const bool bSel = (St->TrainSelectedOppSlot == s);
		const int32 EffOVR = YFTactics::ComputeEffectiveSlotOVR(P, SlotCfg.Pos, OppCoach);
		const FLinearColor BorderCol = bSel ? FYFStyle::Lime() : (s == 0 ? FYFStyle::Gold() : FYFStyle::Navy());

		PitchOverlay->AddSlot()
			.HAlign(HAlign_Left).VAlign(VAlign_Top)
			.Padding(FMargin(Px.X - TrSlotW * 0.5f, Px.Y - TrSlotH * 0.5f, 0.f, 0.f))
			[
				SNew(SBox).WidthOverride(TrSlotW).HeightOverride(TrSlotH)
				[
					SNew(SYFTrainOppSlotBox)
					.SlotIdx(s).bEditMode(St->bTrainEditPositions).Ctx(Ctx).PitchOverlayPtr(PitchOverlay)
					[
						SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(7.f))
						.BorderBackgroundColor(FYFStyle::WithAlpha(FYFStyle::NavyDeep(), 0.92f))
						.Padding(FMargin(2.f))
						[
							SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(5.f))
							.BorderBackgroundColor(bSel ? FYFStyle::WithAlpha(FYFStyle::Lime(), 0.25f) : FYFStyle::WithAlpha(BorderCol, 0.25f))
							.Padding(FMargin(4.f, 3.f))
							[
								SNew(SVerticalBox)
								+ SVerticalBox::Slot().AutoHeight()
								[
									SNew(SHorizontalBox)
									+ SHorizontalBox::Slot().FillWidth(1.f) [ SNew(STextBlock).Text(FText::FromString(SlotCfg.Pos)).Font(FYFStyle::Font(8, true)).ColorAndOpacity(bSel ? FYFStyle::Lime() : FYFStyle::Lavender()) ]
									+ SHorizontalBox::Slot().AutoWidth() [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%d"), EffOVR))).Font(FYFStyle::NumFont(10, true)).ColorAndOpacity(FYFStyle::Lime()) ]
								]
								+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)
								[ SNew(STextBlock).Text(FText::FromString(TrShortName(P.NameCN))).Font(FYFStyle::Font(9, true)).ColorAndOpacity(FLinearColor::White) ]
								+ SVerticalBox::Slot().AutoHeight()
								[ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%d★"), P.Star))).Font(FYFStyle::Font(8, true)).ColorAndOpacity(YFGetStarRarityColor(P.Star)) ]
							]
						]
					]
				]
			];
	}

	// Build filtered & sorted training player pool
	const auto& Pool = GI->GetTrainingPoolPlayers();
	const auto& Clubs = GI->GetTrainingPoolClubs();
	const FString Q = St->TrainPoolSearch.TrimStartAndEnd().ToLower();
	const FString FilterClub = (St->TrainPoolClubIdx >= 0 && Clubs.IsValidIndex(St->TrainPoolClubIdx)) ? Clubs[St->TrainPoolClubIdx] : FString();

	TArray<int32> Filtered;
	Filtered.Reserve(Pool.Num());
	for (int32 i = 0; i < Pool.Num(); ++i)
	{
		const auto& P = Pool[i];
		if (St->TrainPoolZoneFilter >= 0 && (int32)P.Zone != St->TrainPoolZoneFilter) continue;
		if (St->TrainPoolStarFilter > 0 && P.Star != St->TrainPoolStarFilter) continue;
		if (!FilterClub.IsEmpty() && P.ClubCN != FilterClub) continue;
		if (!Q.IsEmpty() && !P.NameCN.ToLower().Contains(Q) && !P.NameEN.ToLower().Contains(Q) && !P.Pos.ToLower().Contains(Q) && !P.ClubCN.ToLower().Contains(Q))
			continue;
		Filtered.Add(i);
	}
	Filtered.Sort([&](int32 A, int32 B)
	{
		const auto& PA = Pool[A]; const auto& PB = Pool[B];
		switch (St->TrainPoolSort)
		{
		case 1: return PA.Star != PB.Star ? PA.Star > PB.Star : PA.OVR > PB.OVR;
		case 2: return PA.Stats.Speed > PB.Stats.Speed;
		case 3: return PA.Stats.Finishing > PB.Stats.Finishing;
		case 4: return PA.Stats.ShortPass + PA.Stats.LongPass > PB.Stats.ShortPass + PB.Stats.LongPass;
		case 5: return PA.Stats.DefAwareness + PA.Stats.Tackling > PB.Stats.DefAwareness + PB.Stats.Tackling;
		case 6: return PA.Stats.GKSaving + PA.Stats.GKReflexes > PB.Stats.GKSaving + PB.Stats.GKReflexes;
		case 7: return PA.HeightCm > PB.HeightCm;
		default: return PA.OVR != PB.OVR ? PA.OVR > PB.OVR : PA.Star > PB.Star;
		}
	});

	constexpr int32 PageSize = 18;
	const int32 TotalPages = FMath::Max(1, (Filtered.Num() + PageSize - 1) / PageSize);
	St->TrainPoolPage = FMath::Clamp(St->TrainPoolPage, 0, TotalPages - 1);
	const int32 StartIdx = St->TrainPoolPage * PageSize;
	const int32 EndIdx = FMath::Min(Filtered.Num(), StartIdx + PageSize);

	TSharedRef<SVerticalBox> PlayerList = SNew(SVerticalBox);
	for (int32 k = StartIdx; k < EndIdx; ++k)
	{
		const FFootballPlayerCard& P = Pool[Filtered[k]];
		const int32 SelSlot = FMath::Clamp(St->TrainSelectedOppSlot, 0, 10);
		PlayerList->AddSlot().AutoHeight().Padding(0.f, 2.f)
		[
			SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(6.f))
			.BorderBackgroundColor(FYFStyle::WithAlpha(FYFStyle::SurfaceWhite(), 0.94f))
			.Padding(FMargin(8.f, 5.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
				[ YFMakePill(P.Pos, FYFStyle::Navy(), FYFStyle::Lime(), 9, FYFStyle::Navy()) ]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f) [ SNew(STextBlock).Text(FText::FromString(P.NameCN)).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Navy()) ]
						+ SHorizontalBox::Slot().AutoWidth() [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%d★"), P.Star))).Font(FYFStyle::Font(10, true)).ColorAndOpacity(YFGetStarRarityColor(P.Star)) ]
					]
					+ SVerticalBox::Slot().AutoHeight()
					[ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%s · OVR %d · 速%d 射%d 传%d 防%d 门%d · %dcm"), *P.ClubCN, P.OVR, P.Stats.Speed, P.Stats.Finishing, P.Stats.LongPass, P.Stats.Tackling, P.Stats.GKSaving, P.HeightCm))).Font(FYFStyle::Font(9)).ColorAndOpacity(FYFStyle::Muted()) ]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SYFNeoButton).Label(FString::Printf(TEXT("放入 #%d"), SelSlot + 1)).Variant(EYFButtonVariant::Lime).MinHeight(26.f).FontSize(9).ShadowOffset(1.5f)
					.OnClicked(FOnClicked::CreateLambda([Ctx, SelSlot, Card = P]()
					{
						if (Ctx.State->TrainOppXI.IsValidIndex(SelSlot))
						{
							Ctx.State->TrainOppXI[SelSlot] = Card;
							Ctx.Toast(FString::Printf(TEXT("已将 %s 放入对手 #%d (%s)"), *Card.NameCN, SelSlot + 1, *Ctx.State->TrainOppSlots[SelSlot].Pos));
							Ctx.Refresh();
						}
						return FReply::Handled();
					}))
				]
			]
		];
	}

	// Selected Slot Role/Pos Controls
	const int32 SelSlot = FMath::Clamp(St->TrainSelectedOppSlot, 0, 10);
	const FSquadSlotConfig& CurSlotCfg = St->TrainOppSlots[SelSlot];
	const TArray<FString> AllowedPos = YFTactics::GetAllowedPositionsAtCoord(CurSlotCfg.NormX, CurSlotCfg.NormY, SelSlot == 0);
	TSharedRef<SHorizontalBox> PosRow = SNew(SHorizontalBox);
	for (const FString& AP : AllowedPos)
	{
		PosRow->AddSlot().AutoWidth().Padding(2.f, 0.f)
		[
			SNew(SYFNeoButton).Label(AP).Active(CurSlotCfg.Pos == AP).MinHeight(22.f).FontSize(8).ShadowOffset(1.f).ContentPadding(FMargin(6.f, 2.f))
			.OnClicked(FOnClicked::CreateLambda([Ctx, SelSlot, AP]()
			{
				if (Ctx.State->TrainOppSlots.IsValidIndex(SelSlot))
				{
					Ctx.State->TrainOppSlots[SelSlot].Pos = AP;
					Ctx.State->TrainOppSlots[SelSlot].Role = YFTactics::GetDefaultRoleForPosition(AP);
					Ctx.Refresh();
				}
				return FReply::Handled();
			}))
		];
	}

	const TCHAR* Zones[5] = { TEXT("全区"), TEXT("ATT"), TEXT("MID"), TEXT("DEF"), TEXT("GK") };
	TSharedRef<SHorizontalBox> ZoneRow = SNew(SHorizontalBox);
	for (int32 z = -1; z < 4; ++z)
	{
		ZoneRow->AddSlot().AutoWidth().Padding(2.f, 0.f)
		[
			SNew(SYFNeoButton).Label(Zones[z + 1]).Active(St->TrainPoolZoneFilter == z).MinHeight(24.f).FontSize(9).ShadowOffset(1.f).ContentPadding(FMargin(6.f, 2.f))
			.OnClicked(FOnClicked::CreateLambda([Ctx, z]() { Ctx.State->TrainPoolZoneFilter = z; Ctx.State->TrainPoolPage = 0; Ctx.Refresh(); return FReply::Handled(); }))
		];
	}
	TSharedRef<SHorizontalBox> StarRow = SNew(SHorizontalBox);
	for (int32 st = 0; st <= 5; ++st)
	{
		StarRow->AddSlot().AutoWidth().Padding(2.f, 0.f)
		[
			SNew(SYFNeoButton).Label(st == 0 ? TEXT("全星") : FString::Printf(TEXT("%d★"), st)).Active(St->TrainPoolStarFilter == st).MinHeight(24.f).FontSize(9).ShadowOffset(1.f).ContentPadding(FMargin(6.f, 2.f))
			.OnClicked(FOnClicked::CreateLambda([Ctx, st]() { Ctx.State->TrainPoolStarFilter = st; Ctx.State->TrainPoolPage = 0; Ctx.Refresh(); return FReply::Handled(); }))
		];
	}
	const TCHAR* Sorts[8] = { TEXT("OVR↓"), TEXT("星级↓"), TEXT("速度↓"), TEXT("射门↓"), TEXT("传球↓"), TEXT("防守↓"), TEXT("门将↓"), TEXT("身高↓") };
	TSharedRef<SHorizontalBox> SortRow = SNew(SHorizontalBox);
	for (int32 so = 0; so < 8; ++so)
	{
		SortRow->AddSlot().AutoWidth().Padding(2.f, 0.f)
		[
			SNew(SYFNeoButton).Label(Sorts[so]).Active(St->TrainPoolSort == so).MinHeight(24.f).FontSize(9).ShadowOffset(1.f).ContentPadding(FMargin(6.f, 2.f))
			.OnClicked(FOnClicked::CreateLambda([Ctx, so]() { Ctx.State->TrainPoolSort = so; Ctx.State->TrainPoolPage = 0; Ctx.Refresh(); return FReply::Handled(); }))
		];
	}

	return SNew(SVerticalBox)
		// Header bar
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)
			[ SNew(SYFNeoButton).Label(TEXT("← 训练大厅")).Variant(EYFButtonVariant::Cream).MinHeight(30.f).FontSize(10).OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->TrainingSubTab = 0; Ctx.Refresh(); return FReply::Handled(); })) ]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
			[ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("进攻练习 · 对手：%s"), *St->TrainOppClubName))).Font(FYFStyle::Font(17, true)).ColorAndOpacity(FYFStyle::Navy()) ]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(SYFNeoButton).Label(St->bTrainEditPositions ? TEXT("✓ 完成位置拖拽") : TEXT("编辑位置盒子")).Active(St->bTrainEditPositions).MinHeight(28.f).FontSize(10)
				.OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->bTrainEditPositions = !Ctx.State->bTrainEditPositions; Ctx.Refresh(); return FReply::Handled(); }))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(SYFNeoButton).Label(FString::Printf(TEXT("阵型: %s"), *FootballHelpers::FormationToCN(St->TrainOppFormation))).Variant(EYFButtonVariant::Cream).MinHeight(28.f).FontSize(10)
				.OnClicked(FOnClicked::CreateLambda([Ctx]()
				{
					int32 Next = ((int32)Ctx.State->TrainOppFormation + 1) % 9;
					Ctx.State->TrainOppFormation = (EFormationPreset)Next;
					Ctx.State->TrainOppSlots = YFTactics::GetFormationPresetSlots(Ctx.State->TrainOppFormation);
					Ctx.Refresh();
					return FReply::Handled();
				}))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(SYFNeoButton).Label(FString::Printf(TEXT("教练: %s"), *OppCoach.NameCN)).Variant(EYFButtonVariant::Cream).MinHeight(28.f).FontSize(10)
				.OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->TrainOppCoachId = (Ctx.State->TrainOppCoachId + 1) % 4; Ctx.Refresh(); return FReply::Handled(); }))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(SYFNeoButton).Label(FString::Printf(TEXT("时长: %d分"), Ctx.State->TrainDurationMin)).Variant(EYFButtonVariant::Cream).MinHeight(28.f).FontSize(10)
				.OnClicked(FOnClicked::CreateLambda([Ctx]()
				{
					static const int32 Durs[] = { 2, 4, 6, 8, 10 };
					int32 Cur = 1;
					for (int32 i = 0; i < 5; ++i) if (Durs[i] == Ctx.State->TrainDurationMin) { Cur = i; break; }
					Ctx.State->TrainDurationMin = Durs[(Cur + 1) % 5];
					Ctx.Refresh(); return FReply::Handled();
				}))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(SYFNeoButton).Label(FString::Printf(TEXT("难度: %s"), *FootballHelpers::DifficultyToCN(St->TrainDifficulty))).Variant(EYFButtonVariant::Cream).MinHeight(28.f).FontSize(10)
				.OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->TrainDifficulty = (EAIDifficulty)(((int32)Ctx.State->TrainDifficulty + 1) % 7); Ctx.Refresh(); return FReply::Handled(); }))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SYFNeoButton).Label(TEXT("恢复默认")).Variant(EYFButtonVariant::Cream).MinHeight(28.f).FontSize(10)
				.OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->bTrainOppInitialized = false; EnsureTrainingOppInitialized(Ctx); Ctx.Refresh(); return FReply::Handled(); }))
			]
			+ SHorizontalBox::Slot().FillWidth(1.f) [ SNew(SSpacer) ]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 52.f, 0.f)
			[
				SNew(SYFNeoButton).Label(TEXT("▶ 开始自动比赛 (AI vs AI)")).Variant(EYFButtonVariant::Lime).MinHeight(34.f).FontSize(11).ShadowOffset(2.5f)
				.OnClicked(FOnClicked::CreateLambda([Ctx]()
				{
					if (Ctx.MatchMgr)
					{
						Ctx.MatchMgr->StartTrainingAttackMatch(
							Ctx.State->TrainOppXI, Ctx.State->TrainOppSlots,
							Ctx.State->TrainOppCoachId, Ctx.State->TrainDifficulty,
							Ctx.State->TrainDurationMin, Ctx.State->TrainOppClubName, Ctx.State->TrainOppKitColor);
						Ctx.Refresh();
					}
					return FReply::Handled();
				}))
			]
		]
		// Body split: Pitch Editor (Left) + Full Filter/Sort Player Pool (Right)
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 12.f, 0.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight() [ SNew(SBox).WidthOverride(TrPitchW).HeightOverride(TrPitchH) [ PitchOverlay ] ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
				[
					SNew(SYFNeoBox).FillColor(FYFStyle::NavyDeep()).FillAlpha(0.92f).BorderColor(FYFStyle::Lime()).ContentPadding(FMargin(10.f, 7.f)).UseBlur(false)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
							[ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("选中 #%d (%s):"), SelSlot + 1, *CurSlotCfg.Pos))).Font(FYFStyle::Font(10, true)).ColorAndOpacity(FYFStyle::Lime()) ]
							+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center) [ PosRow ]
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
							[ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("风格: %s"), *CurSlotCfg.Role))).Font(FYFStyle::Font(9, true)).ColorAndOpacity(FYFStyle::Lavender()) ]
							+ SHorizontalBox::Slot().AutoWidth()
							[
								SNew(SYFNeoButton).Label(TEXT("切换风格")).Variant(EYFButtonVariant::DarkGhost).MinHeight(20.f).FontSize(8).ShadowOffset(1.f).ContentPadding(FMargin(6.f, 1.f))
								.OnClicked(FOnClicked::CreateLambda([Ctx, SelSlot]()
								{
									if (Ctx.State->TrainOppSlots.IsValidIndex(SelSlot))
									{
										const auto Roles = YFTactics::GetRolesForPosition(Ctx.State->TrainOppSlots[SelSlot].Pos);
										if (Roles.Num() > 0)
										{
											int32 Idx = Roles.IndexOfByKey(Ctx.State->TrainOppSlots[SelSlot].Role);
											Ctx.State->TrainOppSlots[SelSlot].Role = Roles[(Idx + 1) % Roles.Num()];
											Ctx.Refresh();
										}
									}
									return FReply::Handled();
								}))
							]
						]
					]
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNew(SYFNeoBox).FillColor(FYFStyle::BgCream()).FillAlpha(0.92f).BorderColor(FYFStyle::Navy()).ShadowColor(FYFStyle::Violet()).ShadowOffset(FVector2D(4.f, 4.f)).ContentPadding(FMargin(12.f, 10.f)).UseBlur(false)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
						[
							SNew(SBox).WidthOverride(200.f)
							[
								SNew(SEditableTextBox)
								.HintText(FText::FromString(TEXT("搜索球员 / 俱乐部 / 位置...")))
								.Text(FText::FromString(St->TrainPoolSearch))
								.Font(FYFStyle::Font(10))
								.OnTextCommitted(FOnTextCommitted::CreateLambda([Ctx](const FText& T, ETextCommit::Type) { Ctx.State->TrainPoolSearch = T.ToString(); Ctx.State->TrainPoolPage = 0; Ctx.Refresh(); }))
							]
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
						[
							SNew(SYFNeoButton).Label(FilterClub.IsEmpty() ? TEXT("全部俱乐部") : FilterClub).Variant(EYFButtonVariant::Cream).MinHeight(26.f).FontSize(9).ShadowOffset(1.f)
							.OnClicked(FOnClicked::CreateLambda([Ctx, ClubCount = Clubs.Num()]()
							{
								if (ClubCount > 0) Ctx.State->TrainPoolClubIdx = (Ctx.State->TrainPoolClubIdx + 1 >= ClubCount) ? -1 : Ctx.State->TrainPoolClubIdx + 1;
								Ctx.State->TrainPoolPage = 0; Ctx.Refresh(); return FReply::Handled();
							}))
						]
						+ SHorizontalBox::Slot().FillWidth(1.f) [ SNew(SSpacer) ]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("共 %d 名球员 · 第 %d/%d 页"), Filtered.Num(), St->TrainPoolPage + 1, TotalPages))).Font(FYFStyle::Font(10, true)).ColorAndOpacity(FYFStyle::Muted()) ]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f) [ ZoneRow ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f) [ StarRow ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 6.f) [ SortRow ]
					+ SVerticalBox::Slot().FillHeight(1.f) [ SNew(SScrollBox) + SScrollBox::Slot() [ PlayerList ] ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
						[ SNew(SYFNeoButton).Label(TEXT("◀ 上一页")).Enabled(St->TrainPoolPage > 0).MinHeight(26.f).FontSize(9).OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->TrainPoolPage = FMath::Max(0, Ctx.State->TrainPoolPage - 1); Ctx.Refresh(); return FReply::Handled(); })) ]
						+ SHorizontalBox::Slot().AutoWidth()
						[ SNew(SYFNeoButton).Label(TEXT("下一页 ▶")).Enabled(St->TrainPoolPage + 1 < TotalPages).MinHeight(26.f).FontSize(9).OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->TrainPoolPage++; Ctx.Refresh(); return FReply::Handled(); })) ]
					]
				]
			]
		];
}

TSharedRef<SWidget> YFBuildTrainingView(const FYFViewCtx& Ctx)
{
	if (!Ctx.GI || !Ctx.State) return SNullWidget::NullWidget;
	if (Ctx.State->TrainingSubTab == 1) return BuildAttackingSetupPanel(Ctx);
	return BuildTrainingHubPanel(Ctx);
}

// ============================================================================
// 5. Live 3D Penalty Practice Overlay
// ============================================================================
TSharedRef<SWidget> YFBuildTrainingPenaltyOverlay(const FYFViewCtx& Ctx)
{
	UYFootballGameInstance* GI = Ctx.GI;
	AFootballMatchManager* MM = Ctx.MatchMgr;
	FYFUIState* St = Ctx.State;
	if (!GI || !MM || !St) return SNullWidget::NullWidget;
	const auto& PS = MM->GetPenaltyDrillState();
	const auto TR = YDrill::ComputeDrillRatings(PS.TakerProf);
	const auto KR = YDrill::ComputeDrillRatings(PS.KeeperProf);

	auto ReapplyRoster = [Ctx](bool bNewAttack, bool bNewShootout, int32 NewUserTaker, int32 NewUserKeeper, int32 NewOppTaker, int32 NewOppKeeper)
	{
		if (!Ctx.GI || !Ctx.MatchMgr || Ctx.GI->OwnedPlayers.Num() == 0) return;
		EnsureTrainingOppInitialized(Ctx);
		Ctx.State->bTrainPenaltyAttack = bNewAttack;
		Ctx.State->bTrainPenaltyShootout = bNewShootout;
		TArray<FFootballPlayerCard> UserSquad = Ctx.GI->GetStartingXICards();
		if (UserSquad.Num() == 0) UserSquad = Ctx.GI->OwnedPlayers;
		const TArray<FFootballPlayerCard>& OppSquad = Ctx.State->TrainOppXI;
		const FFootballClubInfo HomeClub = Ctx.GI->GetClubById(Ctx.GI->UserClubNumericId > 0 ? Ctx.GI->UserClubNumericId : 1);
		Ctx.MatchMgr->EnterTrainingPenalty(
			UserSquad, OppSquad,
			NewUserTaker, NewUserKeeper, NewOppTaker, NewOppKeeper,
			bNewAttack, bNewShootout,
			HomeClub.PrimaryColor, Ctx.State->TrainOppKitColor);
		Ctx.Refresh();
	};

	const int32 UT = PS.UserTakerIdx;
	const int32 UK = PS.UserKeeperIdx;
	const int32 OT = PS.OppTakerIdx;
	const int32 OK = PS.OppKeeperIdx;

	TSharedRef<SVerticalBox> Panel = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f) [ SNew(STextBlock).Text(FText::FromString(TEXT("点球练习"))).Font(FYFStyle::Font(17, true)).ColorAndOpacity(FYFStyle::Lime()) ]
			+ SHorizontalBox::Slot().AutoWidth() [ YFMakePill(PS.bShootoutMode ? TEXT("点球大战") : TEXT("自由单球"), FYFStyle::Violet(), FLinearColor::White, 8, FYFStyle::Lime()) ]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
		[
			YFMakePill(PS.bUserAttacks ? TEXT("当前控制：主罚球员（AI 门将）") : TEXT("当前控制：守门员（AI 主罚）"),
				PS.bUserAttacks ? FYFStyle::Lime() : FYFStyle::Gold(), FYFStyle::Ink(), 8, FYFStyle::NavyDeep())
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 3.f, 0.f)
			[ SNew(SYFNeoButton).Label(TEXT("进攻方")).Active(PS.bUserAttacks).MinHeight(26.f).FontSize(9).OnClicked(FOnClicked::CreateLambda([=]() { ReapplyRoster(true, PS.bShootoutMode, UT, UK, OT, OK); return FReply::Handled(); })) ]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(3.f, 0.f, 0.f, 0.f)
			[ SNew(SYFNeoButton).Label(TEXT("防守方")).Active(!PS.bUserAttacks).MinHeight(26.f).FontSize(9).OnClicked(FOnClicked::CreateLambda([=]() { ReapplyRoster(false, PS.bShootoutMode, UT, UK, OT, OK); return FReply::Handled(); })) ]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 3.f, 0.f)
			[ SNew(SYFNeoButton).Label(TEXT("自由单球")).Active(!PS.bShootoutMode).MinHeight(24.f).FontSize(9).OnClicked(FOnClicked::CreateLambda([=]() { ReapplyRoster(PS.bUserAttacks, false, UT, UK, OT, OK); return FReply::Handled(); })) ]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(3.f, 0.f, 0.f, 0.f)
			[ SNew(SYFNeoButton).Label(TEXT("点球大战")).Active(PS.bShootoutMode).MinHeight(24.f).FontSize(9).OnClicked(FOnClicked::CreateLambda([=]() { ReapplyRoster(PS.bUserAttacks, true, UT, UK, OT, OK); return FReply::Handled(); })) ]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("主罚: %s (点球%.0f)"), *PS.TakerName, TR.PenaltySkill))).Font(FYFStyle::Font(10, true)).ColorAndOpacity(FLinearColor::White) ]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.f, 0.f) [ SNew(SYFNeoButton).Label(TEXT("◀")).MinWidth(24.f).MinHeight(22.f).FontSize(9).OnClicked(FOnClicked::CreateLambda([=]() { ReapplyRoster(PS.bUserAttacks, PS.bShootoutMode, PS.bUserAttacks ? UT - 1 : UT, UK, PS.bUserAttacks ? OT : OT - 1, OK); return FReply::Handled(); })) ]
			+ SHorizontalBox::Slot().AutoWidth() [ SNew(SYFNeoButton).Label(TEXT("▶")).MinWidth(24.f).MinHeight(22.f).FontSize(9).OnClicked(FOnClicked::CreateLambda([=]() { ReapplyRoster(PS.bUserAttacks, PS.bShootoutMode, PS.bUserAttacks ? UT + 1 : UT, UK, PS.bUserAttacks ? OT : OT + 1, OK); return FReply::Handled(); })) ]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 6.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("门将: %s (扑点%.0f)"), *PS.KeeperName, KR.GKPenaltySkill))).Font(FYFStyle::Font(10, true)).ColorAndOpacity(FYFStyle::Lavender()) ]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.f, 0.f) [ SNew(SYFNeoButton).Label(TEXT("◀")).MinWidth(24.f).MinHeight(22.f).FontSize(9).OnClicked(FOnClicked::CreateLambda([=]() { ReapplyRoster(PS.bUserAttacks, PS.bShootoutMode, UT, PS.bUserAttacks ? UK : UK - 1, OT, PS.bUserAttacks ? OK - 1 : OK); return FReply::Handled(); })) ]
			+ SHorizontalBox::Slot().AutoWidth() [ SNew(SYFNeoButton).Label(TEXT("▶")).MinWidth(24.f).MinHeight(22.f).FontSize(9).OnClicked(FOnClicked::CreateLambda([=]() { ReapplyRoster(PS.bUserAttacks, PS.bShootoutMode, UT, PS.bUserAttacks ? UK : UK + 1, OT, PS.bUserAttacks ? OK + 1 : OK); return FReply::Handled(); })) ]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)
		[
			YFMakePill(FString::Printf(TEXT("进球 %d · 扑出 %d · 漏勺 %d · 失误 %d"), PS.GoalsCount, PS.SavesCount, PS.SpillCount, PS.MissCount), FYFStyle::NavySoft(), FLinearColor::White, 9, FYFStyle::Violet())
		];

	if (PS.bShootoutMode)
	{
		const int32 Used = FMath::Max(PS.ShootoutScore.Kicks[0], PS.ShootoutScore.Kicks[1]);
		const int32 StartIdx = FMath::Max(0, Used - 5 + ((PS.ShootoutScore.Winner < 0 && PS.ShootoutScore.Kicks[0] == PS.ShootoutScore.Kicks[1] && Used >= 5) ? 1 : 0));
		const bool bSuddenDeath = (PS.ShootoutScore.Kicks[0] >= 5 && PS.ShootoutScore.Kicks[1] >= 5 && PS.ShootoutScore.Winner < 0);

		TSharedRef<SVerticalBox> Board = SNew(SVerticalBox);
		Board->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 3.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f) [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("点球比分  我 %d : %d 敌"), PS.ShootoutScore.Goals[0], PS.ShootoutScore.Goals[1]))).Font(FYFStyle::Font(10, true)).ColorAndOpacity(FYFStyle::Gold()) ]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				PS.ShootoutScore.Winner >= 0
					? YFMakePill(PS.ShootoutScore.Winner == 0 ? TEXT("我方胜出") : TEXT("对手胜出"), FYFStyle::Lime(), FYFStyle::Ink(), 8, FYFStyle::Navy())
					: (bSuddenDeath ? YFMakePill(TEXT("突然死亡"), FYFStyle::Danger(), FLinearColor::White, 8, FYFStyle::Navy()) : StaticCastSharedRef<SWidget>(SNullWidget::NullWidget))
			]
		];
		for (int32 TeamIdx = 0; TeamIdx < 2; ++TeamIdx)
		{
			TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
			Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
			[ SNew(STextBlock).Text(FText::FromString(TeamIdx == 0 ? TEXT("我方") : TEXT("对手"))).Font(FYFStyle::Font(9, true)).ColorAndOpacity(TeamIdx == 0 ? FYFStyle::Lime() : FYFStyle::Lavender()) ];
			for (int32 r = 0; r < 5; ++r)
			{
				const int32 K = StartIdx + r;
				const bool bDone = PS.ShootoutMarks[TeamIdx].IsValidIndex(K);
				const FLinearColor C = bDone ? (PS.ShootoutMarks[TeamIdx][K] ? FYFStyle::Lime() : FYFStyle::Danger()) : FYFStyle::NavySoft();
				Row->AddSlot().AutoWidth().Padding(2.f, 0.f)
				[ SNew(SBox).WidthOverride(13.f).HeightOverride(13.f) [ SNew(SBorder).BorderImage(FYFStyle::WhiteBrush()).BorderBackgroundColor(C) ] ];
			}
			Board->AddSlot().AutoHeight().Padding(0.f, 1.f) [ Row ];
		}
		Panel->AddSlot().AutoHeight().Padding(0.f, 4.f) [ Board ];
	}

	if (!PS.LastHeadlineCN.IsEmpty())
	{
		Panel->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 2.f)
		[
			SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(6.f))
			.BorderBackgroundColor(FYFStyle::WithAlpha(PS.LastRes.bKeeperSpill ? FYFStyle::Danger() : (YDrill::IsPenaltyGoal(PS.LastRes.Outcome) ? FYFStyle::Lime() : FYFStyle::Violet()), 0.25f))
			.Padding(FMargin(8.f, 6.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(FText::FromString(PS.LastHeadlineCN)).Font(FYFStyle::Font(13, true)).ColorAndOpacity(FYFStyle::Lime()) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f) [ SNew(STextBlock).Text(FText::FromString(PS.LastDetailCN)).Font(FYFStyle::Font(9)).ColorAndOpacity(FLinearColor::White).AutoWrapText(true) ]
			]
		];
	}
	if (PS.Phase == EDrillPhase::Settled)
	{
		Panel->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
		[
			SNew(SYFNeoButton).Label(PS.bShootoutMode && PS.ShootoutScore.Winner >= 0 ? TEXT("重开点球大战") : TEXT("立即下一球")).Variant(EYFButtonVariant::Lime).MinHeight(32.f).FontSize(11)
			.OnClicked(FOnClicked::CreateLambda([MM, Ctx]() { if (MM->GetPenaltyDrillState().bShootoutMode && MM->GetPenaltyDrillState().ShootoutScore.Winner >= 0) MM->RestartPenaltyDrillShootout(); else MM->AdvancePenaltyDrillNextRound(); Ctx.Refresh(); return FReply::Handled(); }))
		];
	}
	Panel->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
	[
		SNew(SYFNeoButton).Label(TEXT("← 返回训练中心")).Variant(EYFButtonVariant::Cream).MinHeight(28.f).FontSize(10)
		.OnClicked(FOnClicked::CreateLambda([MM, Ctx]() { MM->ExitTrainingDrill(); Ctx.State->TrainingSubTab = 0; Ctx.Navigate(EYFPage::Training); return FReply::Handled(); }))
	];

	return SNew(SOverlay)
		+ SOverlay::Slot() [ SNew(SYFPenaltySwipeSurface).MatchMgr(MM) ]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(16.f, 16.f, 0.f, 0.f))
		[
			SNew(SBox).WidthOverride(296.f)
			[
				SNew(SYFNeoBox).FillColor(FYFStyle::NavyDeep()).FillAlpha(0.90f).BorderColor(FYFStyle::Lime()).ShadowColor(FYFStyle::Violet()).ShadowOffset(FVector2D(4.f, 4.f)).ContentPadding(FMargin(12.f, 10.f)).UseBlur(false)
				[ Panel ]
			]
		];
}

// ============================================================================
// 6. Live 3D Corner Practice Overlay (Tactical Canvas + 3-Curve Comparison)
// ============================================================================
TSharedRef<SWidget> YFBuildTrainingCornerOverlay(const FYFViewCtx& Ctx)
{
	UYFootballGameInstance* GI = Ctx.GI;
	AFootballMatchManager* MM = Ctx.MatchMgr;
	FYFUIState* St = Ctx.State;
	if (!GI || !MM || !St) return SNullWidget::NullWidget;
	const auto& CS = MM->GetCornerDrillState();
	const auto& CW = MM->GetCornerSimWorld();
	const auto TR = YDrill::ComputeDrillRatings(CW.Players[CS.TakerSlotIdx].Profile);
	const bool bLeftFoot = CW.Players[CS.TakerSlotIdx].Profile.LeftFoot;
	const bool bInSwing = (CS.bLeftCorner != bLeftFoot);

	TSharedRef<SVerticalBox> Panel = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f) [ SNew(STextBlock).Text(FText::FromString(TEXT("角球练习"))).Font(FYFStyle::Font(17, true)).ColorAndOpacity(FYFStyle::Lime()) ]
			+ SHorizontalBox::Slot().AutoWidth() [ YFMakePill(CS.bLeftCorner ? TEXT("左侧角球") : TEXT("右侧角球"), FYFStyle::Gold(), FYFStyle::Ink(), 8, FYFStyle::NavyDeep()) ]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 3.f, 0.f)
			[ SNew(SYFNeoButton).Label(TEXT("左侧角球")).Active(CS.bLeftCorner).MinHeight(26.f).FontSize(9).OnClicked(FOnClicked::CreateLambda([MM, Ctx]() { Ctx.State->bTrainCornerLeft = true; MM->ResetCornerDrillKick(true, MM->GetCornerDrillState().TakerSlotIdx); Ctx.Refresh(); return FReply::Handled(); })) ]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(3.f, 0.f, 0.f, 0.f)
			[ SNew(SYFNeoButton).Label(TEXT("右侧角球")).Active(!CS.bLeftCorner).MinHeight(26.f).FontSize(9).OnClicked(FOnClicked::CreateLambda([MM, Ctx]() { Ctx.State->bTrainCornerLeft = false; MM->ResetCornerDrillKick(false, MM->GetCornerDrillState().TakerSlotIdx); Ctx.Refresh(); return FReply::Handled(); })) ]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 6.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(FString::Printf(TEXT("主罚: %s (%s脚·%s)"), *CS.TakerName, bLeftFoot ? TEXT("左") : TEXT("右"), bInSwing ? TEXT("内旋顺") : TEXT("外旋顺"))))
				.Font(FYFStyle::Font(10, true)).ColorAndOpacity(FLinearColor::White).AutoWrapText(true)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(2.f, 0.f)
			[ SNew(SYFNeoButton).Label(TEXT("◀")).MinWidth(24.f).MinHeight(22.f).FontSize(9).OnClicked(FOnClicked::CreateLambda([MM, Ctx]() { int32 N = MM->GetCornerDrillState().TakerSlotIdx - 1; if (N < 1) N = 10; Ctx.State->TrainCornerTakerSlot = N; MM->ResetCornerDrillKick(MM->GetCornerDrillState().bLeftCorner, N); Ctx.Refresh(); return FReply::Handled(); })) ]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[ SNew(SYFNeoButton).Label(TEXT("▶")).MinWidth(24.f).MinHeight(22.f).FontSize(9).OnClicked(FOnClicked::CreateLambda([MM, Ctx]() { int32 N = MM->GetCornerDrillState().TakerSlotIdx + 1; if (N > 10) N = 1; Ctx.State->TrainCornerTakerSlot = N; MM->ResetCornerDrillKick(MM->GetCornerDrillState().bLeftCorner, N); Ctx.Refresh(); return FReply::Handled(); })) ]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 3.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 5.f, 0.f)
			[ YFMakePill(FString::Printf(TEXT("弧线 %.0f · 空传 %.0f"), TR.CurveSkill, TR.AerialPassSkill), FYFStyle::NavySoft(), FYFStyle::Lime(), 9, FYFStyle::Violet()) ]
			+ SHorizontalBox::Slot().AutoWidth()
			[ YFMakePill(FString::Printf(TEXT("破门 %d · 解围 %d · 负负 %d"), CS.GoalCount, CS.ClearCount, CS.DoubleNegCount), FYFStyle::NavySoft(), FLinearColor::White, 9, FYFStyle::Violet()) ]
		];

	if (CS.bHasPlan)
	{
		Panel->AddSlot().AutoHeight().Padding(0.f, 4.f)
		[
			SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(6.f))
			.BorderBackgroundColor(FYFStyle::WithAlpha(CS.Plan.bDoubleNegative ? FYFStyle::Gold() : FYFStyle::Violet(), 0.28f))
			.Padding(FMargin(8.f, 6.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[ SNew(STextBlock).Text(FText::FromString(CS.Plan.bDoubleNegative ? TEXT("★ 负负得正！") : (CS.OutcomeCN.IsEmpty() ? TEXT("飞行与争顶中...") : CS.OutcomeCN))).Font(FYFStyle::Font(13, true)).ColorAndOpacity(CS.Plan.bDoubleNegative ? FYFStyle::Gold() : FYFStyle::Lime()) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)
				[ SNew(STextBlock).Text(FText::FromString(UTF8_TO_TCHAR(CS.Plan.SummaryCN.c_str()))).Font(FYFStyle::Font(9)).ColorAndOpacity(FLinearColor::White).AutoWrapText(true) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)
				[ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("偏差 %.2fm · 旋速差 %.1f rad/s · 手绘 %.0f 分"), CS.Plan.DeviationDistM, CS.Plan.SpinDeviationRad, CS.Plan.RawQualityScore))).Font(FYFStyle::Font(9, true)).ColorAndOpacity(FYFStyle::Lavender()) ]
			]
		];
	}
	Panel->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 4.f, 0.f)
		[ SNew(SYFNeoButton).Label(TEXT("立即重踢")).Variant(EYFButtonVariant::Lime).MinHeight(28.f).FontSize(10).OnClicked(FOnClicked::CreateLambda([MM, Ctx]() { MM->ResetCornerDrillKick(MM->GetCornerDrillState().bLeftCorner, MM->GetCornerDrillState().TakerSlotIdx); Ctx.Refresh(); return FReply::Handled(); })) ]
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(4.f, 0.f, 0.f, 0.f)
		[ SNew(SYFNeoButton).Label(TEXT("返回训练")).Variant(EYFButtonVariant::Cream).MinHeight(28.f).FontSize(10).OnClicked(FOnClicked::CreateLambda([MM, Ctx]() { MM->ExitTrainingDrill(); Ctx.State->TrainingSubTab = 0; Ctx.Navigate(EYFPage::Training); return FReply::Handled(); })) ]
	];

	return SNew(SOverlay)
		// Full-screen direct 3D swipe capture surface (fits polyline + taker facing yaw!)
		+ SOverlay::Slot() [ SNew(SYFCornerSwipeSurface).MatchMgr(MM) ]
		// Top-left control dock (widened so text never overlaps arrows or clips)
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(16.f, 16.f, 0.f, 0.f))
		[
			SNew(SBox).WidthOverride(344.f)
			[
				SNew(SYFNeoBox).FillColor(FYFStyle::NavyDeep()).FillAlpha(0.90f).BorderColor(FYFStyle::Gold()).ShadowColor(FYFStyle::Violet()).ShadowOffset(FVector2D(4.f, 4.f)).ContentPadding(FMargin(12.f, 10.f)).UseBlur(false)
				[ Panel ]
			]
		]
		// Top-right semi-transparent overhead tactical radar (auto-clears on reset; also supports drawing!)
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(FMargin(0.f, 16.f, 16.f, 0.f))
		[
			SNew(SYFNeoBox).FillColor(FYFStyle::NavyDeep()).FillAlpha(0.86f).BorderColor(FYFStyle::Lime()).ShadowColor(FYFStyle::Navy()).ShadowOffset(FVector2D(4.f, 4.f)).ContentPadding(FMargin(8.f)).UseBlur(false)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 2.f)
				[ SNew(STextBlock).Text(FText::FromString(TEXT("在 3D 画面或雷达板滑动开角球（最长 5s）"))).Font(FYFStyle::Font(10, true)).ColorAndOpacity(FYFStyle::Lime()) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
				[ SNew(STextBlock).Text(FText::FromString(TEXT("紫=手绘  青=拟合标准  绿/金=实际（结束自动清痕）"))).Font(FYFStyle::Font(9)).ColorAndOpacity(FYFStyle::Lavender()) ]
				+ SVerticalBox::Slot().AutoHeight()
				[ SNew(SBox).WidthOverride(400.f).HeightOverride(340.f) [ SNew(SYFCornerArcCanvas).MatchMgr(MM) ] ]
			]
		];
}
