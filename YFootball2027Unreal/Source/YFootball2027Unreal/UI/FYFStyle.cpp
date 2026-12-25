#include "UI/FYFStyle.h"
#include "Styling/CoreStyle.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Rendering/DrawElements.h"
#include "Widgets/Layout/SBackgroundBlur.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"
#include "Framework/Application/SlateApplication.h"
#include "Fonts/FontMeasure.h"
#include "Misc/Paths.h"

static FLinearColor HexCol(uint32 RGB, float A = 1.f)
{
	return FLinearColor::FromSRGBColor(FColor((RGB >> 16) & 0xFF, (RGB >> 8) & 0xFF, RGB & 0xFF, FMath::Clamp(FMath::RoundToInt(A * 255.f), 0, 255)));
}

namespace FYFStyle
{
	FLinearColor BgCream()      { return HexCol(0xf6f5ee); }
	FLinearColor SurfaceWhite() { return HexCol(0xffffff); }
	FLinearColor Ink()          { return HexCol(0x141625); }
	FLinearColor Muted()        { return HexCol(0x565b73); }
	FLinearColor Lime()         { return HexCol(0xc3fa47); }
	FLinearColor Pink()         { return HexCol(0xffafce); }
	FLinearColor Lavender()     { return HexCol(0xc2b2ff); }
	FLinearColor Peach()        { return HexCol(0xffbb91); }
	FLinearColor Navy()         { return HexCol(0x0f1d4d); }
	FLinearColor NavyDeep()     { return HexCol(0x091130); }
	FLinearColor NavySoft()     { return HexCol(0x1a2d73); }
	FLinearColor Violet()       { return HexCol(0x6c3ef5); }
	FLinearColor VioletBright() { return HexCol(0x8b5cf6); }
	FLinearColor VioletSoft()   { return HexCol(0xede8ff); }
	FLinearColor Gold()         { return HexCol(0xf4c542); }
	FLinearColor Danger()       { return HexCol(0xe11d48); }
	FLinearColor DangerSoft()   { return HexCol(0xffe4e8); }
	FLinearColor Ok()           { return HexCol(0x15803d); }
	FLinearColor OkSoft()       { return HexCol(0xdcfce7); }
	FLinearColor PitchLight()   { return HexCol(0x277d46); }
	FLinearColor PitchDark()    { return HexCol(0x1f683a); }

	FLinearColor WithAlpha(const FLinearColor& C, float Alpha)
	{
		return FLinearColor(C.R, C.G, C.B, FMath::Clamp(Alpha, 0.f, 1.f));
	}

	FLinearColor SeriesAccent(const FString& Series)
	{
		if (Series == TEXT("Moment"))   return Navy();
		if (Series == TEXT("Critical")) return Violet();
		if (Series == TEXT("Time"))     return HexCol(0x2f3fb0);
		if (Series == TEXT("History"))  return HexCol(0x4c1d95);
		if (Series == TEXT("Glory"))    return Navy();
		if (Series == TEXT("King"))     return Violet();
		return HexCol(0x64748b);
	}

	FLinearColor SeriesEdge(const FString& Series)
	{
		if (Series == TEXT("Moment"))   return Lime();
		if (Series == TEXT("Critical")) return Pink();
		if (Series == TEXT("Time"))     return HexCol(0x6366f1);
		if (Series == TEXT("History"))  return HexCol(0xa78bfa);
		if (Series == TEXT("Glory"))    return Gold();
		if (Series == TEXT("King"))     return Gold();
		return Ink();
	}

	FLinearColor StarColor(int32 Star)
	{
		if (Star >= 5) return Gold();
		if (Star == 4) return Violet();
		if (Star == 3) return NavySoft();
		return Muted();
	}

	FString FormatEur(int64 Value)
	{
		const bool bNeg = Value < 0;
		const int64 AbsV = FMath::Abs(Value);
		FString S = FString::Printf(TEXT("%lld"), AbsV);
		FString Out;
		int32 Count = 0;
		for (int32 i = S.Len() - 1; i >= 0; --i)
		{
			if (Count > 0 && Count % 3 == 0) Out = TEXT(",") + Out;
			Out = FString::Chr(S[i]) + Out;
			Count++;
		}
		return (bNeg ? TEXT("-€ ") : TEXT("€ ")) + Out;
	}

	static int32 ScaleUIFont(int32 Size)
	{
		if (Size <= 8)  return 11;
		if (Size <= 9)  return 12;
		if (Size <= 10) return 13;
		if (Size <= 11) return 14;
		if (Size <= 12) return 15;
		if (Size <= 13) return 16;
		if (Size <= 15) return FMath::RoundToInt(Size * 1.15f);
		return FMath::RoundToInt(Size * 1.08f);
	}

	FSlateFontInfo Font(int32 Size, bool bBold)
	{
		return FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", ScaleUIFont(Size));
	}

	FSlateFontInfo NumFont(int32 Size, bool bBlack)
	{
		const int32 Scaled = ScaleUIFont(Size);
		static FString RobotoBoldPath = FPaths::EngineContentDir() / TEXT("Slate/Fonts/Roboto-Bold.ttf");
		static FString RobotoBlackPath = FPaths::EngineContentDir() / TEXT("Slate/Fonts/Roboto-Black.ttf");
		const FString& Path = bBlack ? RobotoBlackPath : RobotoBoldPath;
		if (FPaths::FileExists(Path))
		{
			return FSlateFontInfo(Path, Scaled);
		}
		return Font(Size, true);
	}

	FSlateFontInfo MonoFont(int32 Size, bool bBold)
	{
		return NumFont(Size, bBold);
	}

	const FSlateBrush* RoundedBrush(float Radius)
	{
		static TMap<int32, TSharedPtr<FSlateRoundedBoxBrush>> Cache;
		const int32 Key = FMath::RoundToInt(Radius * 2.f);
		if (TSharedPtr<FSlateRoundedBoxBrush>* Found = Cache.Find(Key))
		{
			return Found->Get();
		}
		TSharedPtr<FSlateRoundedBoxBrush> B = MakeShared<FSlateRoundedBoxBrush>(FLinearColor::White, Radius);
		Cache.Add(Key, B);
		return B.Get();
	}

	const FSlateBrush* WhiteBrush()
	{
		return FCoreStyle::Get().GetBrush("WhiteBrush");
	}
}

// ============================================================================
// SYFVectorIcon
// ============================================================================
void SYFVectorIcon::Construct(const FArguments& InArgs)
{
	Icon = InArgs._Icon;
	Color = InArgs._Color;
	IconSize = FMath::Max(16.f, InArgs._Size * 1.25f);
}

int32 SYFVectorIcon::OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&,
	FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle&, bool) const
{
	const float S = FMath::Min(Geo.GetLocalSize().X, Geo.GetLocalSize().Y);
	// A collapsed login button can receive a zero-sized first paint before layout settles.
    if (!FMath::IsFinite(S) || S < 1.f) return LayerId;
    auto P = [&](float U, float V) { return FVector2D(U * S, V * S); };
	auto Line = [&](std::initializer_list<FVector2D> Pts, float Thick = 1.9f, bool bClose = false)
	{
		TArray<FVector2D> Arr(Pts);
		if (bClose && Arr.Num() > 0) { const FVector2D First = Arr[0]; Arr.Add(First); }
		FSlateDrawElement::MakeLines(Out, LayerId, Geo.ToPaintGeometry(), Arr, ESlateDrawEffect::None, Color, true, Thick);
	};
	auto Box = [&](float X, float Y, float W, float H)
	{
		FSlateDrawElement::MakeBox(Out, LayerId,
			Geo.ToPaintGeometry(FVector2f(W * S, H * S), FSlateLayoutTransform(FVector2f(X * S, Y * S))),
			FYFStyle::WhiteBrush(), ESlateDrawEffect::None, Color);
	};

	switch (Icon)
	{
	case EYFIcon::Home:
		Line({ P(0.12f, 0.50f), P(0.50f, 0.16f), P(0.88f, 0.50f) }, 2.0f);
		Line({ P(0.24f, 0.44f), P(0.24f, 0.84f), P(0.76f, 0.84f), P(0.76f, 0.44f) }, 1.9f);
		break;
	case EYFIcon::Locker:
		Line({ P(0.22f, 0.14f), P(0.78f, 0.14f), P(0.78f, 0.86f), P(0.22f, 0.86f) }, 1.9f, true);
		Line({ P(0.50f, 0.14f), P(0.50f, 0.86f) }, 1.6f);
		Box(0.36f, 0.44f, 0.08f, 0.14f);
		Box(0.56f, 0.44f, 0.08f, 0.14f);
		break;
	case EYFIcon::Pitch:
		Line({ P(0.10f, 0.22f), P(0.90f, 0.22f), P(0.90f, 0.78f), P(0.10f, 0.78f) }, 1.8f, true);
		Line({ P(0.50f, 0.22f), P(0.50f, 0.78f) }, 1.5f);
		Line({ P(0.10f, 0.36f), P(0.26f, 0.36f), P(0.26f, 0.64f), P(0.10f, 0.64f) }, 1.5f);
		Line({ P(0.90f, 0.36f), P(0.74f, 0.36f), P(0.74f, 0.64f), P(0.90f, 0.64f) }, 1.5f);
		break;
	case EYFIcon::League:
		Line({ P(0.18f, 0.24f), P(0.82f, 0.24f) }, 2.1f);
		Line({ P(0.18f, 0.50f), P(0.82f, 0.50f) }, 2.1f);
		Line({ P(0.18f, 0.76f), P(0.62f, 0.76f) }, 2.1f);
		Box(0.70f, 0.70f, 0.14f, 0.12f);
		break;
	case EYFIcon::Trophy:
		Line({ P(0.24f, 0.18f), P(0.76f, 0.18f), P(0.66f, 0.56f), P(0.34f, 0.56f) }, 1.9f, true);
		Line({ P(0.50f, 0.56f), P(0.50f, 0.78f) }, 2.0f);
		Line({ P(0.28f, 0.80f), P(0.72f, 0.80f) }, 2.2f);
		Line({ P(0.24f, 0.26f), P(0.12f, 0.30f), P(0.18f, 0.46f), P(0.30f, 0.46f) }, 1.6f);
		Line({ P(0.76f, 0.26f), P(0.88f, 0.30f), P(0.82f, 0.46f), P(0.70f, 0.46f) }, 1.6f);
		break;
	case EYFIcon::Academy:
		Line({ P(0.50f, 0.18f), P(0.88f, 0.40f), P(0.50f, 0.60f), P(0.12f, 0.40f) }, 1.8f, true);
		Line({ P(0.26f, 0.49f), P(0.26f, 0.74f), P(0.50f, 0.84f), P(0.74f, 0.74f), P(0.74f, 0.49f) }, 1.7f);
		break;
	case EYFIcon::Market:
		Line({ P(0.18f, 0.34f), P(0.82f, 0.34f), P(0.76f, 0.84f), P(0.24f, 0.84f) }, 1.9f, true);
		Line({ P(0.34f, 0.34f), P(0.34f, 0.20f), P(0.66f, 0.20f), P(0.66f, 0.34f) }, 1.8f);
		break;
	case EYFIcon::Stadium:
		Line({ P(0.10f, 0.56f), P(0.22f, 0.28f), P(0.78f, 0.28f), P(0.90f, 0.56f), P(0.80f, 0.78f), P(0.20f, 0.78f) }, 1.9f, true);
		Line({ P(0.20f, 0.54f), P(0.80f, 0.54f) }, 1.6f);
		break;
	case EYFIcon::Finance:
		Line({ P(0.16f, 0.76f), P(0.16f, 0.22f) }, 1.8f);
		Line({ P(0.16f, 0.76f), P(0.88f, 0.76f) }, 1.8f);
		Line({ P(0.26f, 0.62f), P(0.46f, 0.44f), P(0.62f, 0.52f), P(0.84f, 0.28f) }, 2.1f);
		break;
	case EYFIcon::Calendar:
		Line({ P(0.16f, 0.24f), P(0.84f, 0.24f), P(0.84f, 0.84f), P(0.16f, 0.84f) }, 1.8f, true);
		Line({ P(0.16f, 0.44f), P(0.84f, 0.44f) }, 1.6f);
		Line({ P(0.32f, 0.14f), P(0.32f, 0.30f) }, 2.0f);
		Line({ P(0.68f, 0.14f), P(0.68f, 0.30f) }, 2.0f);
		break;
	case EYFIcon::Lock:
		Line({ P(0.24f, 0.46f), P(0.76f, 0.46f), P(0.76f, 0.86f), P(0.24f, 0.86f) }, 1.9f, true);
		Line({ P(0.34f, 0.46f), P(0.34f, 0.26f), P(0.50f, 0.16f), P(0.66f, 0.26f), P(0.66f, 0.46f) }, 1.8f);
		break;
	case EYFIcon::Unlock:
		Line({ P(0.24f, 0.46f), P(0.76f, 0.46f), P(0.76f, 0.86f), P(0.24f, 0.86f) }, 1.9f, true);
		Line({ P(0.34f, 0.46f), P(0.34f, 0.24f), P(0.54f, 0.16f), P(0.70f, 0.26f) }, 1.8f);
		break;
	case EYFIcon::Refresh:
		Line({ P(0.78f, 0.32f), P(0.56f, 0.18f), P(0.24f, 0.28f), P(0.18f, 0.56f), P(0.38f, 0.80f), P(0.72f, 0.76f), P(0.84f, 0.54f) }, 1.9f);
		Line({ P(0.66f, 0.36f), P(0.82f, 0.34f), P(0.78f, 0.18f) }, 1.8f);
		break;
	case EYFIcon::Orbit:
		Line({ P(0.12f, 0.54f), P(0.32f, 0.34f), P(0.68f, 0.34f), P(0.88f, 0.54f), P(0.68f, 0.74f), P(0.32f, 0.74f) }, 1.8f, true);
		Box(0.42f, 0.46f, 0.16f, 0.16f);
		break;
	case EYFIcon::User:
		Line({ P(0.34f, 0.28f), P(0.50f, 0.16f), P(0.66f, 0.28f), P(0.62f, 0.48f), P(0.38f, 0.48f) }, 1.8f, true);
		Line({ P(0.18f, 0.84f), P(0.28f, 0.62f), P(0.72f, 0.62f), P(0.82f, 0.84f) }, 1.9f);
		break;
	case EYFIcon::Bolt:
		Line({ P(0.58f, 0.12f), P(0.22f, 0.54f), P(0.50f, 0.54f), P(0.42f, 0.88f), P(0.78f, 0.44f), P(0.50f, 0.44f) }, 1.9f, true);
		break;
	case EYFIcon::Star:
		Line({ P(0.50f, 0.14f), P(0.61f, 0.38f), P(0.88f, 0.40f), P(0.68f, 0.58f), P(0.74f, 0.84f),
			P(0.50f, 0.70f), P(0.26f, 0.84f), P(0.32f, 0.58f), P(0.12f, 0.40f), P(0.39f, 0.38f) }, 1.7f, true);
		break;
	case EYFIcon::Warning:
	case EYFIcon::Offline:
		Line({ P(0.50f, 0.16f), P(0.88f, 0.82f), P(0.12f, 0.82f) }, 2.0f, true);
		Line({ P(0.50f, 0.38f), P(0.50f, 0.60f) }, 2.1f);
		Box(0.46f, 0.68f, 0.08f, 0.08f);
		break;
	case EYFIcon::Search:
		Line({ P(0.44f, 0.18f), P(0.66f, 0.28f), P(0.66f, 0.56f), P(0.44f, 0.66f), P(0.22f, 0.56f), P(0.22f, 0.28f) }, 1.8f, true);
		Line({ P(0.62f, 0.62f), P(0.86f, 0.86f) }, 2.2f);
		break;
	case EYFIcon::Check:
		Line({ P(0.18f, 0.52f), P(0.42f, 0.76f), P(0.84f, 0.26f) }, 2.3f);
		break;
	case EYFIcon::ArrowLeft:
		Line({ P(0.66f, 0.20f), P(0.32f, 0.50f), P(0.66f, 0.80f) }, 2.2f);
		break;
	case EYFIcon::ArrowRight:
		Line({ P(0.34f, 0.20f), P(0.68f, 0.50f), P(0.34f, 0.80f) }, 2.2f);
		break;
	case EYFIcon::Play:
		Line({ P(0.26f, 0.18f), P(0.82f, 0.50f), P(0.26f, 0.82f) }, 2.0f, true);
		break;
	case EYFIcon::Pause:
		Box(0.26f, 0.20f, 0.16f, 0.60f);
		Box(0.58f, 0.20f, 0.16f, 0.60f);
		break;
	case EYFIcon::Weather:
		Box(0.36f, 0.36f, 0.28f, 0.28f);
		Line({ P(0.50f, 0.12f), P(0.50f, 0.24f) }, 1.8f);
		Line({ P(0.50f, 0.76f), P(0.50f, 0.88f) }, 1.8f);
		Line({ P(0.12f, 0.50f), P(0.24f, 0.50f) }, 1.8f);
		Line({ P(0.76f, 0.50f), P(0.88f, 0.50f) }, 1.8f);
		break;
	case EYFIcon::Logout:
		Line({ P(0.52f, 0.18f), P(0.20f, 0.18f), P(0.20f, 0.82f), P(0.52f, 0.82f) }, 1.9f);
		Line({ P(0.42f, 0.50f), P(0.84f, 0.50f) }, 2.0f);
		Line({ P(0.68f, 0.32f), P(0.86f, 0.50f), P(0.68f, 0.68f) }, 2.0f);
		break;
	case EYFIcon::Panorama:
		Line({ P(0.08f, 0.30f), P(0.08f, 0.18f), P(0.26f, 0.18f) }, 2.0f);
		Line({ P(0.92f, 0.30f), P(0.92f, 0.18f), P(0.74f, 0.18f) }, 2.0f);
		Line({ P(0.08f, 0.70f), P(0.08f, 0.82f), P(0.26f, 0.82f) }, 2.0f);
		Line({ P(0.92f, 0.70f), P(0.92f, 0.82f), P(0.74f, 0.82f) }, 2.0f);
		Line({ P(0.18f, 0.50f), P(0.36f, 0.34f), P(0.64f, 0.34f), P(0.82f, 0.50f), P(0.64f, 0.66f), P(0.36f, 0.66f) }, 1.8f, true);
		Box(0.43f, 0.43f, 0.14f, 0.14f);
		break;
	case EYFIcon::Sun:
		Line({ P(0.50f, 0.30f), P(0.64f, 0.36f), P(0.70f, 0.50f), P(0.64f, 0.64f), P(0.50f, 0.70f), P(0.36f, 0.64f), P(0.30f, 0.50f), P(0.36f, 0.36f) }, 1.9f, true);
		Line({ P(0.50f, 0.10f), P(0.50f, 0.22f) }, 1.9f);
		Line({ P(0.50f, 0.78f), P(0.50f, 0.90f) }, 1.9f);
		Line({ P(0.10f, 0.50f), P(0.22f, 0.50f) }, 1.9f);
		Line({ P(0.78f, 0.50f), P(0.90f, 0.50f) }, 1.9f);
		Line({ P(0.22f, 0.22f), P(0.30f, 0.30f) }, 1.8f);
		Line({ P(0.70f, 0.70f), P(0.78f, 0.78f) }, 1.8f);
		Line({ P(0.78f, 0.22f), P(0.70f, 0.30f) }, 1.8f);
		Line({ P(0.30f, 0.70f), P(0.22f, 0.78f) }, 1.8f);
		break;
	case EYFIcon::Cloud:
		Line({ P(0.22f, 0.72f), P(0.78f, 0.72f), P(0.86f, 0.62f), P(0.82f, 0.48f), P(0.68f, 0.44f), P(0.60f, 0.28f), P(0.40f, 0.28f), P(0.30f, 0.44f), P(0.16f, 0.48f), P(0.14f, 0.62f) }, 1.9f, true);
		break;
	case EYFIcon::Rain:
		Line({ P(0.22f, 0.56f), P(0.78f, 0.56f), P(0.84f, 0.46f), P(0.78f, 0.34f), P(0.66f, 0.32f), P(0.58f, 0.18f), P(0.40f, 0.18f), P(0.30f, 0.32f), P(0.18f, 0.36f), P(0.14f, 0.46f) }, 1.8f, true);
		Line({ P(0.32f, 0.66f), P(0.24f, 0.84f) }, 1.9f);
		Line({ P(0.54f, 0.66f), P(0.46f, 0.84f) }, 1.9f);
		Line({ P(0.74f, 0.66f), P(0.66f, 0.84f) }, 1.9f);
		break;
	case EYFIcon::Snow:
		Line({ P(0.50f, 0.12f), P(0.50f, 0.88f) }, 1.8f);
		Line({ P(0.16f, 0.31f), P(0.84f, 0.69f) }, 1.8f);
		Line({ P(0.16f, 0.69f), P(0.84f, 0.31f) }, 1.8f);
		Box(0.42f, 0.42f, 0.16f, 0.16f);
		break;
	case EYFIcon::ArrowUp:
		Line({ P(0.50f, 0.16f), P(0.86f, 0.72f), P(0.14f, 0.72f) }, 2.2f, true);
		Line({ P(0.50f, 0.32f), P(0.68f, 0.62f), P(0.32f, 0.62f) }, 2.2f, true);
		Box(0.40f, 0.56f, 0.20f, 0.14f);
		break;
	case EYFIcon::ArrowDown:
		Line({ P(0.14f, 0.28f), P(0.86f, 0.28f), P(0.50f, 0.84f) }, 2.2f, true);
		Line({ P(0.32f, 0.38f), P(0.68f, 0.38f), P(0.50f, 0.68f) }, 2.2f, true);
		Box(0.40f, 0.30f, 0.20f, 0.14f);
		break;
	case EYFIcon::Settings:
	default:
		Line({ P(0.28f, 0.20f), P(0.72f, 0.20f), P(0.86f, 0.50f), P(0.72f, 0.80f), P(0.28f, 0.80f), P(0.14f, 0.50f) }, 1.9f, true);
		Box(0.40f, 0.40f, 0.20f, 0.20f);
		break;
	}
	return LayerId + 1;
}

// ============================================================================
// SYFNeoBox — Frosted Background Layer (Alpha 0.50..0.88) + 100% Solid Content
// ============================================================================
void SYFNeoBox::Construct(const FArguments& InArgs)
{
	const float ClampedAlpha = FMath::Clamp(InArgs._FillAlpha, 0.50f, 1.0f);
	const FLinearColor FillCol = FYFStyle::WithAlpha(InArgs._FillColor, ClampedAlpha);
	const FLinearColor ShadowCol = InArgs._ShadowColor;
	const FLinearColor BorderCol = InArgs._BorderColor;
	const float BorderW = InArgs._BorderWidth;
	const float Radius = InArgs._CornerRadius;
	const FVector2D ShOff = InArgs._ShadowOffset;

	static TMap<FString, TSharedPtr<FSlateRoundedBoxBrush>> BrushPool;
	auto GetCachedBrush = [](const FLinearColor& Fill, float Rad, const FLinearColor& Border, float BW) -> const FSlateBrush*
	{
		const FString K = FString::Printf(TEXT("%.3f_%.3f_%.3f_%.3f_%.1f_%.3f_%.3f_%.3f_%.3f_%.1f"),
			Fill.R, Fill.G, Fill.B, Fill.A, Rad, Border.R, Border.G, Border.B, Border.A, BW);
		if (TSharedPtr<FSlateRoundedBoxBrush>* Found = BrushPool.Find(K)) return Found->Get();
		TSharedPtr<FSlateRoundedBoxBrush> B = MakeShared<FSlateRoundedBoxBrush>(Fill, Rad, Border, BW);
		BrushPool.Add(K, B);
		return B.Get();
	};
	const FSlateBrush* CachedShadow = GetCachedBrush(ShadowCol, Radius, FLinearColor::Transparent, 0.f);
	const FSlateBrush* CachedFill = GetCachedBrush(FillCol, Radius, BorderCol, BorderW);

	TSharedRef<SWidget> InnerBg = InArgs._UseBlur
		? StaticCastSharedRef<SWidget>(
			SNew(SBackgroundBlur)
			.BlurStrength(InArgs._BlurStrength)
			.CornerRadius(FVector4(Radius, Radius, Radius, Radius))
			.Padding(0.f)
			[
				SNew(SBorder)
				.BorderImage(CachedFill)
				.Padding(InArgs._ContentPadding)
				[
					InArgs._Content.Widget
				]
			])
		: StaticCastSharedRef<SWidget>(
			SNew(SBorder)
			.BorderImage(CachedFill)
			.Padding(InArgs._ContentPadding)
			[
				InArgs._Content.Widget
			]);

	ChildSlot
	[
		SNew(SOverlay)
		// Hard offset shadow strictly underneath
		+ SOverlay::Slot()
		.Padding(FMargin(FMath::Max(0.f, ShOff.X), FMath::Max(0.f, ShOff.Y), 0.f, 0.f))
		[
			SNew(SBorder)
			.BorderImage(CachedShadow)
			.Visibility(ShOff.SizeSquared() > 0.1f ? EVisibility::HitTestInvisible : EVisibility::Collapsed)
		]
		// Main frosted card container (children are 100% opaque — never SetRenderOpacity!)
		+ SOverlay::Slot()
		.Padding(FMargin(0.f, 0.f, FMath::Max(0.f, ShOff.X), FMath::Max(0.f, ShOff.Y)))
		[
			InnerBg
		]
	];
}

// ============================================================================
// SYFNeoButton
// ============================================================================
void SYFNeoButton::Construct(const FArguments& InArgs)
{
	OnClickedDelegate = InArgs._OnClicked;
	Variant = InArgs._Variant;
	ShadowOff = InArgs._ShadowOffset;
	bEnabled = InArgs._Enabled;
	bActive = InArgs._Active;

	BorderCol = FYFStyle::Ink();
	ShadowCol = FYFStyle::Ink();
	TextCol = FYFStyle::Ink();
	switch (Variant)
	{
	case EYFButtonVariant::Lime:
		BaseBg = FYFStyle::Lime(); HoverBg = HexCol(0xd4ff6b); TextCol = FYFStyle::Ink(); ShadowCol = FYFStyle::Navy(); break;
	case EYFButtonVariant::Navy:
		BaseBg = FYFStyle::Navy(); HoverBg = FYFStyle::NavySoft(); TextCol = FLinearColor::White; BorderCol = FYFStyle::Navy(); ShadowCol = FYFStyle::Violet(); break;
	case EYFButtonVariant::Violet:
		BaseBg = FYFStyle::Violet(); HoverBg = FYFStyle::VioletBright(); TextCol = FLinearColor::White; ShadowCol = FYFStyle::Navy(); break;
	case EYFButtonVariant::Pink:
		BaseBg = FYFStyle::Pink(); HoverBg = HexCol(0xffc6dd); TextCol = FYFStyle::Ink(); ShadowCol = FYFStyle::Navy(); break;
	case EYFButtonVariant::Danger:
		BaseBg = FYFStyle::DangerSoft(); HoverBg = FYFStyle::Danger(); TextCol = HexCol(0x9f1239); BorderCol = FYFStyle::Danger(); ShadowCol = FYFStyle::Ink(); break;
	case EYFButtonVariant::DarkGhost:
		BaseBg = FYFStyle::WithAlpha(FYFStyle::NavyDeep(), 0.78f); HoverBg = FYFStyle::NavySoft(); TextCol = FLinearColor::White; BorderCol = FYFStyle::Violet(); ShadowCol = FYFStyle::Ink(); break;
	case EYFButtonVariant::Cream:
	default:
		BaseBg = bActive ? FYFStyle::Lime() : FYFStyle::BgCream();
		HoverBg = bActive ? HexCol(0xd4ff6b) : FYFStyle::VioletSoft();
		TextCol = FYFStyle::Ink();
		ShadowCol = bActive ? FYFStyle::Navy() : FYFStyle::Ink();
		break;
	}
	if (!bEnabled)
	{
		BaseBg = FYFStyle::WithAlpha(BaseBg, 0.45f);
		TextCol = FYFStyle::WithAlpha(TextCol, 0.55f);
	}

	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	if (InArgs._HasIcon)
	{
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, InArgs._Label.IsEmpty() ? 0.f : 6.f, 0.f)
		[
			SNew(SYFVectorIcon).Icon(InArgs._Icon).Color(TextCol).Size(FMath::Max(15.f, (float)InArgs._FontSize + 4.f))
		];
	}
	if (!InArgs._Label.IsEmpty())
	{
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(STextBlock)
			.Text(FText::FromString(InArgs._Label))
			.Font(FYFStyle::Font(InArgs._FontSize, true))
			.ColorAndOpacity(TextCol)
		];
	}

	ChildSlot
	[
		SNew(SBox)
		.MinDesiredWidth(InArgs._MinWidth)
		.MinDesiredHeight(FMath::Max(34.f, InArgs._MinHeight + 4.f))
		.Padding(FMargin(0.f, 0.f, ShadowOff, ShadowOff))
		[
			SNew(SBox)
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			.Padding(InArgs._ContentPadding)
			[
				Row
			]
		]
	];
	SetCursor(bEnabled ? EMouseCursor::Hand : EMouseCursor::Default);
}

int32 SYFNeoButton::OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& MyRect,
	FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle& Style, bool bParentEnabled) const
{
	const FVector2D Size = Geo.GetLocalSize();
	const float W = FMath::Max(4.f, Size.X - ShadowOff);
	const float H = FMath::Max(4.f, Size.Y - ShadowOff);
	const float Shift = bPressed ? ShadowOff * 0.7f : (bHovered ? -1.f : 0.f);

	static TMap<FString, TSharedPtr<FSlateRoundedBoxBrush>> BtnBrushes;
	auto GetB = [](const FLinearColor& Fill, const FLinearColor& Border, float BW) -> const FSlateBrush*
	{
		const FString K = FString::Printf(TEXT("%.3f_%.3f_%.3f_%.3f_%.3f_%.3f_%.3f_%.1f"),
			Fill.R, Fill.G, Fill.B, Fill.A, Border.R, Border.G, Border.B, BW);
		if (auto* F = BtnBrushes.Find(K)) return F->Get();
		TSharedPtr<FSlateRoundedBoxBrush> B = MakeShared<FSlateRoundedBoxBrush>(Fill, 7.f, Border, BW);
		BtnBrushes.Add(K, B);
		return B.Get();
	};

	if (bEnabled && !bPressed && ShadowOff > 0.f)
	{
		FSlateDrawElement::MakeBox(Out, LayerId,
			Geo.ToPaintGeometry(FVector2f(W, H), FSlateLayoutTransform(FVector2f(ShadowOff, ShadowOff))),
			GetB(FLinearColor::White, FLinearColor::Transparent, 0.f), ESlateDrawEffect::None, ShadowCol);
	}
	++LayerId;
	const FLinearColor Bg = (bEnabled && bHovered) ? HoverBg : BaseBg;
	const FLinearColor Bdr = (bEnabled && bHovered && Variant == EYFButtonVariant::Cream) ? FYFStyle::Navy() : BorderCol;
	FSlateDrawElement::MakeBox(Out, LayerId,
		Geo.ToPaintGeometry(FVector2f(W, H), FSlateLayoutTransform(FVector2f(Shift, Shift))),
		GetB(FLinearColor::White, Bdr, 2.f), ESlateDrawEffect::None, Bg);
	++LayerId;
	return SCompoundWidget::OnPaint(Args, Geo, MyRect, Out, LayerId, Style, bParentEnabled);
}

void SYFNeoButton::OnMouseEnter(const FGeometry& G, const FPointerEvent& E) { bHovered = true; SCompoundWidget::OnMouseEnter(G, E); }
void SYFNeoButton::OnMouseLeave(const FPointerEvent& E) { bHovered = false; bPressed = false; SCompoundWidget::OnMouseLeave(E); }
FReply SYFNeoButton::OnMouseButtonDown(const FGeometry&, const FPointerEvent& E)
{
	if (!bEnabled || E.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
	bPressed = true;
	return FReply::Handled().CaptureMouse(SharedThis(this));
}
FReply SYFNeoButton::OnMouseButtonUp(const FGeometry&, const FPointerEvent& E)
{
	if (bPressed && E.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		bPressed = false;
		FReply R = FReply::Handled().ReleaseMouseCapture();
		if (bEnabled && bHovered && OnClickedDelegate.IsBound()) OnClickedDelegate.Execute();
		return R;
	}
	return FReply::Unhandled();
}

// ============================================================================
// Pill / ProgressRing / RadarChart
// ============================================================================
TSharedRef<SWidget> YFMakePill(const FString& Text, const FLinearColor& Bg, const FLinearColor& TextCol, int32 FontSize, const FLinearColor& BorderCol)
{
	static TMap<FString, TSharedPtr<FSlateRoundedBoxBrush>> PillBrushes;
	const FString K = FString::Printf(TEXT("%.3f_%.3f_%.3f_%.3f_%.3f_%.3f_%.3f"), Bg.R, Bg.G, Bg.B, Bg.A, BorderCol.R, BorderCol.G, BorderCol.B);
	if (!PillBrushes.Contains(K)) PillBrushes.Add(K, MakeShared<FSlateRoundedBoxBrush>(Bg, 9.f, BorderCol, 1.5f));
	return SNew(SBorder)
		.BorderImage(PillBrushes[K].Get())
		.Padding(FMargin(10.f, 3.5f))
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(STextBlock)
			.Text(FText::FromString(Text))
			.Font(FYFStyle::Font(FontSize, true))
			.ColorAndOpacity(TextCol)
		];
}

void SYFProgressRing::Construct(const FArguments& InArgs)
{
	Value = FMath::Clamp(InArgs._Value, 0.f, 1.f);
	Previous = FMath::Clamp(InArgs._Previous, 0.f, 1.f);
	Diameter = InArgs._Diameter;
	Thickness = InArgs._Thickness;
	ArcColor = InArgs._ArcColor;
	TrackColor = InArgs._TrackColor;
	CenterText = InArgs._CenterText;
	SubText = InArgs._SubText;
	TextColor = InArgs._TextColor;
}

int32 SYFProgressRing::OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&,
	FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle&, bool) const
{
	const FVector2D Size = Geo.GetLocalSize();
	const FVector2D C = Size * 0.5f;
	const float R = FMath::Min(Size.X, Size.Y) * 0.5f - Thickness * 0.7f;
	constexpr int32 Segs = 40;
	TArray<FVector2D> TrackPts;
	for (int32 i = 0; i <= Segs; ++i)
	{
		const float A = -PI * 0.5f + (2.f * PI * i / Segs);
		TrackPts.Add(C + FVector2D(FMath::Cos(A), FMath::Sin(A)) * R);
	}
	FSlateDrawElement::MakeLines(Out, LayerId, Geo.ToPaintGeometry(), TrackPts, ESlateDrawEffect::None, TrackColor, true, Thickness);
	++LayerId;
	if (Previous > Value && R > 0.f)
	{
		const auto Point = [&](float T)
		{
			const float Angle = 2.f * PI * T - PI * .5f;
			return C + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * R;
		};
		const int32 Dashes = FMath::Max(1, FMath::CeilToInt((Previous - Value) * 30.f));
		const float Step = (Previous - Value) / Dashes;
		for (int32 I = 0; I < Dashes; ++I)
		{
			const float End = Previous - I * Step;
			TArray<FVector2D> Dash{ Point(End - .62f * Step), Point(End) };
			FSlateDrawElement::MakeLines(Out, LayerId, Geo.ToPaintGeometry(), Dash, ESlateDrawEffect::None,
				FLinearColor(1.f, .58f, .16f), true, Thickness * .76f);
		}
		++LayerId;
	}
	if (Value > 0.005f)
	{
		const int32 VSegs = FMath::Max(2, FMath::RoundToInt(Segs * Value));
		TArray<FVector2D> ArcPts;
		for (int32 i = 0; i <= VSegs; ++i)
		{
			const float A = -PI * 0.5f + (2.f * PI * Value * i / VSegs);
			ArcPts.Add(C + FVector2D(FMath::Cos(A), FMath::Sin(A)) * R);
		}
		FSlateDrawElement::MakeLines(Out, LayerId, Geo.ToPaintGeometry(), ArcPts, ESlateDrawEffect::None, ArcColor, true, Thickness);
		++LayerId;
	}
	const TSharedRef<FSlateFontMeasure> FM = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	if (!CenterText.IsEmpty())
	{
		const FSlateFontInfo CF = FYFStyle::NumFont(FMath::RoundToInt(Diameter * 0.24f), true);
		const FVector2D Measured = FM->Measure(CenterText, CF);
		const float TY = SubText.IsEmpty() ? (C.Y - Measured.Y * 0.5f) : (C.Y - Measured.Y * 0.85f);
		FSlateDrawElement::MakeText(Out, LayerId,
			Geo.ToPaintGeometry(FVector2f(Measured.X + 4.f, Measured.Y + 4.f), FSlateLayoutTransform(FVector2f(C.X - Measured.X * 0.5f, TY))),
			CenterText, CF, ESlateDrawEffect::None, TextColor);
	}
	if (!SubText.IsEmpty())
	{
		const FSlateFontInfo SF = FYFStyle::Font(9, true);
		const FVector2D SM = FM->Measure(SubText, SF);
		FSlateDrawElement::MakeText(Out, LayerId,
			Geo.ToPaintGeometry(FVector2f(SM.X + 4.f, SM.Y + 4.f), FSlateLayoutTransform(FVector2f(C.X - SM.X * 0.5f, C.Y + 4.f))),
			SubText, SF, ESlateDrawEffect::None, TextColor == FLinearColor::White ? FYFStyle::Lavender() : FYFStyle::Muted());
	}
	return LayerId + 1;
}

void SYFRadarChart::Construct(const FArguments& InArgs)
{
	ChartSize = InArgs._Size;
	Values = InArgs._Values;
	Labels = InArgs._Labels;
	if (Values.Num() != 6) Values = { 0.7f, 0.7f, 0.7f, 0.7f, 0.7f, 0.7f };
	if (Labels.Num() != 6) Labels = { TEXT("速度"), TEXT("盘带"), TEXT("传球"), TEXT("射门"), TEXT("防守"), TEXT("体能") };
}

int32 SYFRadarChart::OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&,
	FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle&, bool) const
{
	const FVector2D Size = Geo.GetLocalSize();
	const FVector2D C = Size * 0.5f;
	const float MaxR = FMath::Min(Size.X, Size.Y) * 0.34f;
	auto Pt = [&](int32 Idx, float Ratio)
	{
		const float A = -PI * 0.5f + Idx * (2.f * PI / 6.f);
		return C + FVector2D(FMath::Cos(A), FMath::Sin(A)) * (MaxR * Ratio);
	};

	for (float Ring : { 0.33f, 0.66f, 1.0f })
	{
		TArray<FVector2D> Poly;
		for (int32 i = 0; i <= 6; ++i) Poly.Add(Pt(i % 6, Ring));
		FSlateDrawElement::MakeLines(Out, LayerId, Geo.ToPaintGeometry(), Poly, ESlateDrawEffect::None,
			FYFStyle::WithAlpha(FYFStyle::Navy(), Ring == 1.0f ? 0.55f : 0.22f), true, Ring == 1.0f ? 1.8f : 1.0f);
	}
	for (int32 i = 0; i < 6; ++i)
	{
		FSlateDrawElement::MakeLines(Out, LayerId, Geo.ToPaintGeometry(), { C, Pt(i, 1.0f) }, ESlateDrawEffect::None,
			FYFStyle::WithAlpha(FYFStyle::Navy(), 0.20f), true, 1.0f);
	}
	++LayerId;

	TArray<FVector2D> DataPoly;
	for (int32 i = 0; i <= 6; ++i) DataPoly.Add(Pt(i % 6, FMath::Clamp(Values[i % 6], 0.12f, 1.0f)));
	FSlateDrawElement::MakeLines(Out, LayerId, Geo.ToPaintGeometry(), DataPoly, ESlateDrawEffect::None, FYFStyle::Violet(), true, 2.6f);
	++LayerId;

	for (int32 i = 0; i < 6; ++i)
	{
		const FVector2D VP = Pt(i, FMath::Clamp(Values[i], 0.12f, 1.0f));
		FSlateDrawElement::MakeBox(Out, LayerId,
			Geo.ToPaintGeometry(FVector2f(7.f, 7.f), FSlateLayoutTransform(FVector2f(VP.X - 3.5f, VP.Y - 3.5f))),
			FYFStyle::WhiteBrush(), ESlateDrawEffect::None, FYFStyle::Lime());
		const FVector2D LP = Pt(i, 1.28f);
		FSlateDrawElement::MakeText(Out, LayerId,
			Geo.ToPaintGeometry(FVector2f(42.f, 16.f), FSlateLayoutTransform(FVector2f(LP.X - 18.f, LP.Y - 8.f))),
			Labels[i], FYFStyle::Font(9, true), ESlateDrawEffect::None, FYFStyle::Navy());
	}
	return LayerId + 1;
}

// ============================================================================
// SYFStatBar — Proportional Percentage Bar
// ============================================================================
void SYFStatBar::Construct(const FArguments& InArgs)
{
	Value = FMath::Clamp(InArgs._Value, 0.f, 1.f);
	BarHeight = InArgs._Height;
	FillColor = InArgs._FillColor;
	TrackColor = InArgs._TrackColor;
}

int32 SYFStatBar::OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&,
	FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle&, bool) const
{
	const FVector2D Sz = Geo.GetLocalSize();
	const float Rad = FMath::Min(Sz.Y * 0.5f, 4.f);
	const FSlateBrush* B = FYFStyle::RoundedBrush(Rad);
	FSlateDrawElement::MakeBox(Out, LayerId, Geo.ToPaintGeometry(), B, ESlateDrawEffect::None, TrackColor);
	++LayerId;
	const float FW = FMath::Max(Value > 0.005f ? 4.f : 0.f, Sz.X * Value);
	if (FW > 0.f)
	{
		FSlateDrawElement::MakeBox(Out, LayerId,
			Geo.ToPaintGeometry(FVector2f(FW, Sz.Y), FSlateLayoutTransform(FVector2f(0.f, 0.f))),
			B, ESlateDrawEffect::None, FillColor);
	}
	return LayerId + 1;
}

namespace
{
	/** Renders a sub-rect UV crop of a Slate brush with cover scaling and zero aspect distortion. */
	class SYFCroppedPortrait : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SYFCroppedPortrait)
			: _CardBrush(nullptr)
			, _Width(68.f)
			, _Height(68.f)
			, _UVMin(FVector2f(0.230f, 0.205f))
			, _UVMax(FVector2f(0.770f, 0.610f))
		{}
			SLATE_ARGUMENT(const FSlateBrush*, CardBrush)
			SLATE_ARGUMENT(float, Width)
			SLATE_ARGUMENT(float, Height)
			SLATE_ARGUMENT(FVector2f, UVMin)
			SLATE_ARGUMENT(FVector2f, UVMax)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			W = FMath::Max(1.f, InArgs._Width);
			H = FMath::Max(1.f, InArgs._Height);
			if (InArgs._CardBrush)
			{
				BrushCopy = *InArgs._CardBrush;
				const float CardAspect = (BrushCopy.ImageSize.Y > 0.f) ? (BrushCopy.ImageSize.X / BrushCopy.ImageSize.Y) : 0.75f;
				const float TargetAspect = W / H;
				float U0 = FMath::Clamp(InArgs._UVMin.X, 0.f, 0.95f);
				float V0 = FMath::Clamp(InArgs._UVMin.Y, 0.f, 0.95f);
				float U1 = FMath::Clamp(InArgs._UVMax.X, U0 + 0.05f, 1.f);
				float V1 = FMath::Clamp(InArgs._UVMax.Y, V0 + 0.05f, 1.f);
				const float CurW = U1 - U0;
				const float CurH = V1 - V0;
				const float CurAspect = (CurW * CardAspect) / CurH;
				if (CurAspect > TargetAspect)
				{
					const float NewW = (TargetAspect * CurH) / CardAspect;
					const float MidU = (U0 + U1) * 0.5f;
					U0 = FMath::Clamp(MidU - NewW * 0.5f, 0.f, 1.f);
					U1 = FMath::Clamp(MidU + NewW * 0.5f, 0.f, 1.f);
				}
				else if (CurAspect < TargetAspect)
				{
					const float NewH = (CurW * CardAspect) / TargetAspect;
					const float MidV = (V0 + V1) * 0.5f;
					V0 = FMath::Clamp(MidV - NewH * 0.5f, 0.f, 1.f);
					V1 = FMath::Clamp(MidV + NewH * 0.5f, 0.f, 1.f);
				}
				BrushCopy.DrawAs = ESlateBrushDrawType::Image;
				BrushCopy.SetUVRegion(FBox2f(FVector2f(U0, V0), FVector2f(U1, V1)));
				BrushCopy.ImageSize = FVector2D(W, H);
				bValid = true;
			}
		}

		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(W, H); }

		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&,
			FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle&, bool) const override
		{
			if (bValid)
			{
				FSlateDrawElement::MakeBox(Out, LayerId, Geo.ToPaintGeometry(), &BrushCopy, ESlateDrawEffect::None, FLinearColor::White);
			}
			return LayerId + 1;
		}

	private:
		FSlateBrush BrushCopy;
		float W = 68.f;
		float H = 68.f;
		bool bValid = false;
	};
}

void YFGetCardPortraitUV(const FString& LeagueCN, FVector2f& OutUVMin, FVector2f& OutUVMax)
{
	// Calibrated against the 7 template layouts in card/普通卡/code/template_config.py (1752x2336)
	if (LeagueCN.Contains(TEXT("意大利")) || LeagueCN.Contains(TEXT("意甲")))
	{
		OutUVMin = FVector2f(0.230f, 0.205f);
		OutUVMax = FVector2f(0.770f, 0.612f);
	}
	else if (LeagueCN.Contains(TEXT("法国")) || LeagueCN.Contains(TEXT("法甲")))
	{
		OutUVMin = FVector2f(0.210f, 0.215f);
		OutUVMax = FVector2f(0.790f, 0.685f);
	}
	else if (LeagueCN.Contains(TEXT("德国")) || LeagueCN.Contains(TEXT("德甲")))
	{
		OutUVMin = FVector2f(0.210f, 0.215f);
		OutUVMax = FVector2f(0.790f, 0.680f);
	}
	else if (LeagueCN.Contains(TEXT("中国")) || LeagueCN.Contains(TEXT("中超")))
	{
		OutUVMin = FVector2f(0.200f, 0.220f);
		OutUVMax = FVector2f(0.800f, 0.708f);
	}
	else if (LeagueCN.Contains(TEXT("西班牙")) || LeagueCN.Contains(TEXT("西甲")))
	{
		OutUVMin = FVector2f(0.230f, 0.215f);
		OutUVMax = FVector2f(0.770f, 0.640f);
	}
	else
	{
		// Premier League, General, Moment, Critical, and other 3:4 cards
		OutUVMin = FVector2f(0.220f, 0.200f);
		OutUVMax = FVector2f(0.780f, 0.638f);
	}
}

TSharedRef<SWidget> YFMakePortraitRect(const FSlateBrush* CardBrush, float Width, float Height, const FVector2f& UVMin, const FVector2f& UVMax)
{
	return SNew(SBox)
		.WidthOverride(Width)
		.HeightOverride(Height)
		.Clipping(EWidgetClipping::ClipToBounds)
		[
			SNew(SYFCroppedPortrait)
			.CardBrush(CardBrush)
			.Width(Width)
			.Height(Height)
			.UVMin(UVMin)
			.UVMax(UVMax)
		];
}

TSharedRef<SWidget> YFMakeBustPortrait(const FSlateBrush* CardBrush, float Size, const FVector2f& UVMin, const FVector2f& UVMax)
{
	return YFMakePortraitRect(CardBrush, Size, Size, UVMin, UVMax);
}

TSharedRef<SWidget> YFMakeCardArtBox(const FSlateBrush* CardBrush, float Width, float Height)
{
	// Always keep natural 3:4 proportions centered inside target slot with zero horizontal/vertical distortion
	const float Aspect = 0.75f;
	float DrawW = Width;
	float DrawH = DrawW / Aspect;
	if (DrawH > Height)
	{
		DrawH = Height;
		DrawW = DrawH * Aspect;
	}
	return SNew(SBox).WidthOverride(Width).HeightOverride(Height).HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(DrawW).HeightOverride(DrawH)
			[
				SNew(SImage).Image(CardBrush).ColorAndOpacity(FLinearColor::White)
			]
		];
}

// ============================================================================
// Card Tile (7-series edge + 100% opaque art + dynamic top-left OVR badge)
// ============================================================================
TSharedRef<SWidget> YFMakeCardTile(
	const FFootballPlayerCard& P,
	const FSlateBrush* ImgBrush,
	bool bSelected,
	bool bStarter,
	FOnClicked OnClick,
	float Width,
	float Height,
	float FillAlpha)
{
	const FLinearColor EdgeCol = bSelected ? FYFStyle::Violet() : (bStarter ? FYFStyle::Lime() : FYFStyle::SeriesEdge(P.Series));
	const FLinearColor ShadowCol = bSelected ? FYFStyle::Navy() : (bStarter ? FYFStyle::Navy() : FYFStyle::Ink());
	const FLinearColor EnergyCol = P.Energy >= 75.f ? FYFStyle::Ok() : (P.Energy >= 55.f ? FYFStyle::Gold() : FYFStyle::Danger());

	return SNew(SButton)
		.ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder"))
		.ContentPadding(0.f)
		.OnClicked(OnClick)
		[
			SNew(SYFNeoBox)
			.FillColor(bSelected ? FYFStyle::VioletSoft() : FYFStyle::BgCream())
			.FillAlpha(FillAlpha)
			.BorderColor(EdgeCol)
			.ShadowColor(ShadowCol)
			.BorderWidth(bSelected ? 3.f : 2.f)
			.ShadowOffset(FVector2D(bSelected ? 5.f : 3.f, bSelected ? 5.f : 3.f))
			.CornerRadius(9.f)
			.ContentPadding(FMargin(5.f))
			.UseBlur(false)
			[
				SNew(SBox).WidthOverride(Width)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SBox).HeightOverride(Height - 44.f)
						[
							SNew(SOverlay)
							// 100% opaque 3:4 aspect-preserving player card artwork
							+ SOverlay::Slot()
							[
								YFMakeCardArtBox(ImgBrush, Width, Height - 44.f)
							]
							// Top-left dynamic OVR safe-zone overlay (Doc 29)
							+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(6.f, 5.f))
							[
								SNew(SBorder)
								.BorderImage(FYFStyle::RoundedBrush(5.f))
								.BorderBackgroundColor(FYFStyle::WithAlpha(FYFStyle::NavyDeep(), 0.90f))
								.Padding(FMargin(5.f, 2.f))
								[
									SNew(STextBlock)
									.Text(FText::FromString(FString::Printf(TEXT("%d"), P.OVR)))
									.Font(FYFStyle::NumFont(13, true))
									.ColorAndOpacity(FYFStyle::Lime())
								]
							]
							// Top-right starter / lock pill
							+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(FMargin(4.f, 5.f))
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 2.f, 0.f)
								[
									P.bLocked
										? StaticCastSharedRef<SWidget>(SNew(SYFVectorIcon).Icon(EYFIcon::Lock).Color(FYFStyle::Gold()).Size(12.f))
										: StaticCastSharedRef<SWidget>(SNullWidget::NullWidget)
								]
								+ SHorizontalBox::Slot().AutoWidth()
								[
									bStarter
										? YFMakePill(TEXT("首发"), FYFStyle::Lime(), FYFStyle::Ink(), 8, FYFStyle::Navy())
										: StaticCastSharedRef<SWidget>(SNullWidget::NullWidget)
								]
							]
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(2.f, 4.f, 2.f, 0.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)
						[
							(ImgBrush && ImgBrush != FYFStyle::WhiteBrush())
								? StaticCastSharedRef<SWidget>(SNew(SSpacer))
								: StaticCastSharedRef<SWidget>(
									SNew(SBox).Clipping(EWidgetClipping::ClipToBounds)
									[
										SNew(STextBlock)
										.Text(FText::FromString([&]() {
											FString N = P.NameCN;
											int32 Dot = INDEX_NONE;
											if (N.Len() > 5 && N.FindLastChar(TEXT('·'), Dot) && Dot < N.Len() - 1) N = N.Mid(Dot + 1);
											N.RemoveFromEnd(TEXT("-"));
											return N.Left(6);
										}()))
										.Font(FYFStyle::Font(9, true))
										.ColorAndOpacity(FYFStyle::Ink())
										.AutoWrapText(false)
									])
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							YFMakePill(P.Pos, FYFStyle::Navy(), FLinearColor::White, 8, FYFStyle::Navy())
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(2.f, 2.f, 2.f, 0.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Text(FText::FromString(FString::Printf(TEXT("%d星"), P.Star)))
							.Font(FYFStyle::Font(9, true))
							.ColorAndOpacity(FYFStyle::StarColor(P.Star))
						]
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(6.f, 0.f, 0.f, 0.f)
						[
							SNew(SBox).HeightOverride(4.f)
							[
								SNew(SOverlay)
								+ SOverlay::Slot()
								[
									SNew(SBorder).BorderImage(FYFStyle::WhiteBrush()).BorderBackgroundColor(FYFStyle::WithAlpha(FYFStyle::Ink(), 0.16f))
								]
								+ SOverlay::Slot().HAlign(HAlign_Left)
								[
									SNew(SBox).WidthOverride(Width - 38.f)
									[
										SNew(SYFStatBar).Value(P.Energy / 100.f).Height(4.f).FillColor(EnergyCol).TrackColor(FLinearColor::Transparent)
									]
								]
							]
						]
					]
				]
			]
		];
}

// ============================================================================
// Banner Header (100% opaque CC photo + crisp Neo-Brutalist diagonal title)
// ============================================================================
TSharedRef<SWidget> YFMakeBannerStrip(
	const FSlateBrush* BannerBrush,
	const FString& Kicker,
	const FString& Title,
	const FString& RightBadge,
	float Height)
{
	return SNew(SYFNeoBox)
		.FillColor(FYFStyle::Navy())
		.FillAlpha(0.88f)
		.BorderColor(FYFStyle::Navy())
		.ShadowColor(FYFStyle::Violet())
		.ShadowOffset(FVector2D(4.f, 4.f))
		.CornerRadius(10.f)
		.ContentPadding(0.f)
		.UseBlur(false)
		[
			SNew(SBox).HeightOverride(Height).Clipping(EWidgetClipping::ClipToBounds)
			[
				SNew(SOverlay)
				+ SOverlay::Slot().VAlign(VAlign_Center)
				[
					BannerBrush
						? StaticCastSharedRef<SWidget>(SNew(SBox).HeightOverride(560.f)[ SNew(SImage).Image(BannerBrush).ColorAndOpacity(FLinearColor::White) ])
						: StaticCastSharedRef<SWidget>(SNew(SBorder).BorderImage(FYFStyle::WhiteBrush()).BorderBackgroundColor(FYFStyle::Navy()))
				]
				// Translucent navy editorial scrim strictly behind text
				+ SOverlay::Slot()
				[
					SNew(SBorder).BorderImage(FYFStyle::WhiteBrush()).BorderBackgroundColor(FYFStyle::WithAlpha(FYFStyle::NavyDeep(), 0.62f))
				]
				// Left violet accent bar
				+ SOverlay::Slot().HAlign(HAlign_Left)
				[
					SNew(SBox).WidthOverride(7.f)
					[
						SNew(SBorder).BorderImage(FYFStyle::WhiteBrush()).BorderBackgroundColor(FYFStyle::Lime())
					]
				]
				+ SOverlay::Slot().Padding(FMargin(22.f, 12.f, 68.f, 12.f)).VAlign(VAlign_Center)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock).Text(FText::FromString(Kicker)).Font(FYFStyle::NumFont(10, true)).ColorAndOpacity(FYFStyle::Lime())
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)
						[
							SNew(STextBlock).Text(FText::FromString(Title)).Font(FYFStyle::Font(20, true)).ColorAndOpacity(FLinearColor::White)
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						RightBadge.IsEmpty()
							? StaticCastSharedRef<SWidget>(SNullWidget::NullWidget)
							: YFMakePill(RightBadge, FYFStyle::Lime(), FYFStyle::Ink(), 11, FYFStyle::Navy())
					]
				]
			]
		];
}

// ============================================================================
// Friendly Offline / Error Empty State Card
// ============================================================================
TSharedRef<SWidget> YFMakeErrorCard(
	const FString& Title,
	const FString& Message,
	const FString& Hint,
	FOnClicked OnRetry,
	FOnClicked OnSecondary,
	const FString& SecondaryLabel)
{
	return SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(24.f)
		[
			SNew(SBox).MaxDesiredWidth(460.f)
			[
				SNew(SYFNeoBox)
				.FillColor(FYFStyle::BgCream())
				.FillAlpha(0.86f)
				.BorderColor(FYFStyle::Danger())
				.ShadowColor(FYFStyle::Navy())
				.ContentPadding(FMargin(22.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
						[
							SNew(SYFVectorIcon).Icon(EYFIcon::Offline).Color(FYFStyle::Danger()).Size(22.f)
						]
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[
							SNew(STextBlock).Text(FText::FromString(Title)).Font(FYFStyle::Font(16, true)).ColorAndOpacity(FYFStyle::Navy())
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f, 0.f, 6.f)
					[
						SNew(STextBlock).Text(FText::FromString(Message)).Font(FYFStyle::Font(12)).ColorAndOpacity(FYFStyle::Ink()).AutoWrapText(true).WrapTextAt(400.f)
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 14.f)
					[
						Hint.IsEmpty()
							? StaticCastSharedRef<SWidget>(SNullWidget::NullWidget)
							: StaticCastSharedRef<SWidget>(SNew(STextBlock).Text(FText::FromString(Hint)).Font(FYFStyle::Font(10)).ColorAndOpacity(FYFStyle::Muted()).AutoWrapText(true).WrapTextAt(400.f))
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)
						[
							SNew(SYFNeoButton).Label(TEXT("重新连接")).HasIcon(true).Icon(EYFIcon::Refresh).Variant(EYFButtonVariant::Lime).OnClicked(OnRetry)
						]
						+ SHorizontalBox::Slot().AutoWidth()
						[
							SecondaryLabel.IsEmpty()
								? StaticCastSharedRef<SWidget>(SNullWidget::NullWidget)
								: StaticCastSharedRef<SWidget>(SNew(SYFNeoButton).Label(SecondaryLabel).Variant(EYFButtonVariant::Cream).OnClicked(OnSecondary))
						]
					]
				]
			]
		];
}
