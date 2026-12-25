#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SLeafWidget.h"
#include "Styling/SlateBrush.h"
#include "Data/FootballTypes.h"

class UTexture2D;

/** Exact palette synced with server/admin-web/src/style.css (Neo-Brutalist + Navy #0f1d4d + Violet #6c3ef5) */
namespace FYFStyle
{
	// Core palette
	FLinearColor BgCream();
	FLinearColor SurfaceWhite();
	FLinearColor Ink();
	FLinearColor Muted();
	FLinearColor Lime();
	FLinearColor Pink();
	FLinearColor Lavender();
	FLinearColor Peach();
	FLinearColor Navy();
	FLinearColor NavyDeep();
	FLinearColor NavySoft();
	FLinearColor Violet();
	FLinearColor VioletBright();
	FLinearColor VioletSoft();
	FLinearColor Gold();
	FLinearColor Danger();
	FLinearColor DangerSoft();
	FLinearColor Ok();
	FLinearColor OkSoft();
	FLinearColor PitchLight();
	FLinearColor PitchDark();

	FLinearColor WithAlpha(const FLinearColor& C, float Alpha);
	FLinearColor SeriesAccent(const FString& Series);
	FLinearColor SeriesEdge(const FString& Series);
	FLinearColor StarColor(int32 Star);
	FString FormatEur(int64 Value);

	// Distance-based frosted card background alpha (outer=0.88, inner>=0.52)
	constexpr float AlphaOuter = 0.88f;
	constexpr float AlphaMid   = 0.72f;
	constexpr float AlphaInner = 0.56f;

	FSlateFontInfo Font(int32 Size, bool bBold = false);
	FSlateFontInfo NumFont(int32 Size, bool bBlack = false);
	FSlateFontInfo MonoFont(int32 Size, bool bBold = true);

	const FSlateBrush* RoundedBrush(float Radius = 9.f);
	const FSlateBrush* WhiteBrush();
}

enum class EYFIcon : uint8
{
	Home,
	Locker,
	Pitch,
	League,
	Trophy,
	Academy,
	Market,
	Stadium,
	Finance,
	Calendar,
	Lock,
	Unlock,
	Refresh,
	Orbit,
	Weather,
	User,
	Bolt,
	Star,
	Warning,
	Offline,
	Search,
	Check,
	ArrowLeft,
	ArrowRight,
	Play,
	Pause,
	Settings,
	Logout,
	Panorama,
	Sun,
	Cloud,
	Rain,
	Snow,
	ArrowUp,
	ArrowDown
};

enum class EYFButtonVariant : uint8
{
	Cream,
	Lime,
	Navy,
	Violet,
	Pink,
	Danger,
	DarkGhost
};

/** Clean geometric vector icons drawn with Slate OnPaint (zero missing glyph boxes) */
class SYFVectorIcon : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SYFVectorIcon)
		: _Icon(EYFIcon::Home)
		, _Color(FLinearColor(0.078f, 0.086f, 0.145f, 1.f))
		, _Size(16.f)
	{}
		SLATE_ARGUMENT(EYFIcon, Icon)
		SLATE_ARGUMENT(FLinearColor, Color)
		SLATE_ARGUMENT(float, Size)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(IconSize, IconSize); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	EYFIcon Icon = EYFIcon::Home;
	FLinearColor Color;
	float IconSize = 16.f;
};

/** Hard-bordered Neo-Brutalist card with frosted SBackgroundBlur fill + solid offset shadow + 100% opaque children */
class SYFNeoBox : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SYFNeoBox)
		: _FillColor(FLinearColor(0.965f, 0.961f, 0.933f, 1.f))
		, _FillAlpha(FYFStyle::AlphaOuter)
		, _BorderColor(FLinearColor(0.078f, 0.086f, 0.145f, 1.f))
		, _ShadowColor(FLinearColor(0.078f, 0.086f, 0.145f, 1.f))
		, _BorderWidth(2.f)
		, _ShadowOffset(FVector2D(4.f, 4.f))
		, _CornerRadius(10.f)
		, _BlurStrength(10.f)
		, _ContentPadding(FMargin(12.f))
		, _UseBlur(true)
	{}
		SLATE_ARGUMENT(FLinearColor, FillColor)
		SLATE_ARGUMENT(float, FillAlpha)
		SLATE_ARGUMENT(FLinearColor, BorderColor)
		SLATE_ARGUMENT(FLinearColor, ShadowColor)
		SLATE_ARGUMENT(float, BorderWidth)
		SLATE_ARGUMENT(FVector2D, ShadowOffset)
		SLATE_ARGUMENT(float, CornerRadius)
		SLATE_ARGUMENT(float, BlurStrength)
		SLATE_ARGUMENT(FMargin, ContentPadding)
		SLATE_ARGUMENT(bool, UseBlur)
		SLATE_DEFAULT_SLOT(FArguments, Content)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
};

/** Hard-shadowed Neo-Brutalist button with opaque text/icons */
class SYFNeoButton : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SYFNeoButton)
		: _Label(TEXT(""))
		, _Variant(EYFButtonVariant::Cream)
		, _HasIcon(false)
		, _Icon(EYFIcon::Home)
		, _MinWidth(0.f)
		, _MinHeight(34.f)
		, _FontSize(12)
		, _ShadowOffset(3.f)
		, _ContentPadding(FMargin(12.f, 6.f))
		, _Enabled(true)
		, _Active(false)
	{}
		SLATE_ARGUMENT(FString, Label)
		SLATE_ARGUMENT(EYFButtonVariant, Variant)
		SLATE_ARGUMENT(bool, HasIcon)
		SLATE_ARGUMENT(EYFIcon, Icon)
		SLATE_ARGUMENT(float, MinWidth)
		SLATE_ARGUMENT(float, MinHeight)
		SLATE_ARGUMENT(int32, FontSize)
		SLATE_ARGUMENT(float, ShadowOffset)
		SLATE_ARGUMENT(FMargin, ContentPadding)
		SLATE_ARGUMENT(bool, Enabled)
		SLATE_ARGUMENT(bool, Active)
		SLATE_EVENT(FOnClicked, OnClicked)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual void OnMouseEnter(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseLeave(const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;

private:
	FOnClicked OnClickedDelegate;
	EYFButtonVariant Variant = EYFButtonVariant::Cream;
	float ShadowOff = 3.f;
	bool bEnabled = true;
	bool bActive = false;
	bool bHovered = false;
	bool bPressed = false;
	FLinearColor BaseBg, HoverBg, TextCol, BorderCol, ShadowCol;
};

/** Small status/tag pill */
TSharedRef<SWidget> YFMakePill(const FString& Text, const FLinearColor& Bg, const FLinearColor& TextCol, int32 FontSize = 10, const FLinearColor& BorderCol = FLinearColor(0.078f, 0.086f, 0.145f, 1.f));

/** Radial arc progress ring (gacha pity, chemistry, stadium fill) */
class SYFProgressRing : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SYFProgressRing)
		: _Value(0.f)
		, _Previous(0.f)
		, _Diameter(64.f)
		, _Thickness(7.f)
		, _ArcColor(FLinearColor(0.424f, 0.243f, 0.961f, 1.f))
		, _TrackColor(FLinearColor(0.059f, 0.114f, 0.302f, 0.22f))
		, _CenterText(TEXT(""))
		, _SubText(TEXT(""))
		, _TextColor(FLinearColor(0.078f, 0.086f, 0.145f, 1.f))
	{}
		SLATE_ARGUMENT(float, Value)
		SLATE_ARGUMENT(float, Previous)
		SLATE_ARGUMENT(float, Diameter)
		SLATE_ARGUMENT(float, Thickness)
		SLATE_ARGUMENT(FLinearColor, ArcColor)
		SLATE_ARGUMENT(FLinearColor, TrackColor)
		SLATE_ARGUMENT(FString, CenterText)
		SLATE_ARGUMENT(FString, SubText)
		SLATE_ARGUMENT(FLinearColor, TextColor)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(Diameter, Diameter); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	float Previous = 0.f, Value = 0.f, Diameter = 64.f, Thickness = 7.f;
	FLinearColor ArcColor, TrackColor, TextColor;
	FString CenterText, SubText;
};

/** 6-axis hexagonal attribute radar chart for player detail inspection */
class SYFRadarChart : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SYFRadarChart)
		: _Size(168.f)
	{}
		SLATE_ARGUMENT(float, Size)
		SLATE_ARGUMENT(TArray<float>, Values) // 6 normalized 0..1
		SLATE_ARGUMENT(TArray<FString>, Labels)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(ChartSize, ChartSize); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	float ChartSize = 168.f;
	TArray<float> Values;
	TArray<FString> Labels;
};

/** Responsive percentage bar that stretches cleanly to any container width (zero horizontal distortion) */
class SYFStatBar : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SYFStatBar)
		: _Value(0.5f)
		, _Height(8.f)
		, _FillColor(FLinearColor(0.059f, 0.114f, 0.302f, 1.f))
		, _TrackColor(FLinearColor(0.078f, 0.086f, 0.145f, 0.14f))
	{}
		SLATE_ARGUMENT(float, Value)
		SLATE_ARGUMENT(float, Height)
		SLATE_ARGUMENT(FLinearColor, FillColor)
		SLATE_ARGUMENT(FLinearColor, TrackColor)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(60.f, BarHeight); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle& Style, bool bParentEnabled) const override;

private:
	float Value = 0.5f;
	float BarHeight = 8.f;
	FLinearColor FillColor;
	FLinearColor TrackColor;
};

/** Returns the calibrated inner portrait UV crop box (excluding metallic frame, club crest, and name banner) for a card's league. */
void YFGetCardPortraitUV(const FString& LeagueCN, FVector2f& OutUVMin, FVector2f& OutUVMax);

/** Aspect-ratio-preserving cropped player portrait from the inner center window of 3:4 card art (zero frame/banner/stretching) */
TSharedRef<SWidget> YFMakePortraitRect(
	const FSlateBrush* CardBrush,
	float Width,
	float Height,
	const FVector2f& UVMin = FVector2f(0.220f, 0.200f),
	const FVector2f& UVMax = FVector2f(0.780f, 0.638f));

/** Aspect-ratio-preserving square player bust/headshot cropped from the center portrait region of 3:4 card art */
TSharedRef<SWidget> YFMakeBustPortrait(
	const FSlateBrush* CardBrush,
	float Size,
	const FVector2f& UVMin = FVector2f(0.220f, 0.200f),
	const FVector2f& UVMax = FVector2f(0.780f, 0.638f));

/** Aspect-ratio-preserving 3:4 card image box */
TSharedRef<SWidget> YFMakeCardArtBox(const FSlateBrush* CardBrush, float Width, float Height);

/** Full-art player card tile with 7-series edge + opaque image + top-left dynamic OVR safe badge */
TSharedRef<SWidget> YFMakeCardTile(
	const FFootballPlayerCard& Card,
	const FSlateBrush* ImgBrush,
	bool bSelected,
	bool bStarter,
	FOnClicked OnClick,
	float Width = 122.f,
	float Height = 164.f,
	float FillAlpha = 0.88f);

/** Section banner header with real CC photo + diagonal navy/violet title frame */
TSharedRef<SWidget> YFMakeBannerStrip(
	const FSlateBrush* BannerBrush,
	const FString& Kicker,
	const FString& Title,
	const FString& RightBadge = TEXT(""),
	float Height = 92.f);

/** Friendly non-technical error / offline empty state card */
TSharedRef<SWidget> YFMakeErrorCard(
	const FString& Title,
	const FString& Message,
	const FString& Hint,
	FOnClicked OnRetry,
	FOnClicked OnSecondary = FOnClicked(),
	const FString& SecondaryLabel = TEXT(""));
