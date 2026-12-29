#include "UI/YFViews.h"
#include "Data/FootballVenues.h"
#include "UI/FYFStyle.h"
#include "UI/SFootballRootWidget.h"
#include "Data/YFootballGameInstance.h"
#include "Data/FootballTactics.h"
#include "Data/FootballClubAbbr.h"
#include "Match3D/FootballMatchManager.h"
#include "Match3D/MatchBroadcast.h"
#include "SimCore/SimMatchCore.h"
#include "SimCore/MatchView.h"
#include "SimCore/NameOverlay.h"
#include "SimCore/PeriodBreakdown.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Framework/Application/SlateApplication.h"
#include "Fonts/FontMeasure.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBackgroundBlur.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Layout/SUniformGridPanel.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "HAL/PlatformTime.h"

namespace
{
	FString EventMinute(int32 Minute, int32 Added)
    {
        return Added>0 ? FString::Printf(TEXT("%d+%d'"),Minute,1+(Added-1)/60) :
                         FString::Printf(TEXT("%d'"),Minute);
    }

    FString PeriodTitle(int32 Half)
    {
        return Half==1?TEXT("上半场"):Half==2?TEXT("下半场"):Half==3?TEXT("加时上半场"):TEXT("加时下半场");
    }

    FString FormatClockMMSS(const YSim::FSimMatchWorld& W)
	{
		if (W.Clock().Announced>0 || W.AddedSeconds()>0)
        {
            const int A=W.AddedSeconds();
            return FString::Printf(TEXT("%d:00 +%02d:%02d"),W.PeriodEnd(),A/60,A%60);
        }
        const float Clamped = FMath::Max(0.f, W.MatchMinutes);
		const int32 TotalSec = FMath::FloorToInt(Clamped * 60.f);
		return FString::Printf(TEXT("%02d:%02d"), TotalSec / 60, TotalSec % 60);
	}

	FString CameraModeNameCN(int32 Mode)
	{
		switch (Mode)
		{
		case 0: return TEXT("宽景转播");
		case 1: return TEXT("固定全场");
		case 2: return TEXT("我方门后");
		case 3: return TEXT("对方门后");
		case 4: return TEXT("场边跟球");
        case 28: return TEXT("主裁视角");
        case 29: return TEXT("边裁一");
        case 30: return TEXT("边裁二");
        case 31: return TEXT("第四官员");
		default: return Mode>=5 ? TEXT("球员跟踪") : TEXT("宽景转播");
		}
	}

	FString ShortMatchName(const FString& Full)
	{
		FString N = Full;
		N.TrimStartAndEndInline();
		int32 Dot = INDEX_NONE;
		if (N.FindLastChar(TEXT('·'), Dot) && Dot < N.Len() - 1)
		{
			N = N.Mid(Dot + 1);
		}
		else if (N.FindLastChar(TEXT('.'), Dot) && Dot < N.Len() - 1)
		{
			N = N.Mid(Dot + 1);
		}
		return N.Left(8);
	}

    FLinearColor StaminaTint(float Energy)
    {
        return Energy>=100.f?FLinearColor(.03f,.38f,1.f):
            Energy>=70.f?FLinearColor(.04f,.84f,.18f):
            Energy>=40.f?FLinearColor(1.f,.76f,.02f):Energy>0.f?FLinearColor(.96f,.04f,.03f):FLinearColor::Black;
    }

    // Project against the actual camera (including the opening move), then
    // convert back to local Slate coordinates to account for viewport DPI.
    class SMatchPlayerNames final : public SLeafWidget
    {
    public:
        SLATE_BEGIN_ARGS(SMatchPlayerNames) {}
            SLATE_ARGUMENT(TWeakObjectPtr<AFootballMatchManager>, Manager)
        SLATE_END_ARGS()
        void Construct(const FArguments& Args)
        {
            Manager=Args._Manager;
            SetVisibility(EVisibility::HitTestInvisible);
            ForceVolatile(true);
        }
        virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
        virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&,
            FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
        {
            const auto* Match=Manager.Get();
            if (!Match || !Match->GetWorld()) return Layer;
            const auto& Game=Match->GetSimWorld();
            const auto Pair=YSim::MatchNamePair(Game);
            auto* PC=Match->GetWorld()->GetFirstPlayerController();
            if (!PC) return Layer;
            int32 Width=0,Height=0;
            PC->GetViewportSize(Width,Height);
            const FVector2D Size=Geo.GetLocalSize();
            if (Width<=0 || Height<=0 || Size.X<260 || Size.Y<140) return Layer;
            const int Owner=Game.ChargeTarget();
            int Focus=Owner>=0 && Owner<11 ? Owner : Game.HumanControlledIdx;
            if (!Game.ControlsPlayer() && (Owner<0 || Owner>=11))
            {
                const auto& Plan=Game.GetTacticalState().Team[0];
                if (Owner<0 && Plan.Receiver>=0 && Plan.Passer==Game.Ball.LastTouchPlayerIdx)
                    Focus=Plan.Receiver;
                else
                {
                float Best=1.e6f;
                for (int I=1;I<11;++I)
                {
                    const auto& Defender=Game.Players[I];
                    const float D=(Defender.Pos-Game.Ball.Pos).Len2D();
                    if (!Defender.Unavailable() && D<Best) { Best=D; Focus=I; }
                }
                }
            }
            if (Focus>=0 && Focus<11 && !Game.Players[Focus].Unavailable() &&
                Game.Phase!=YSim::EMatchPhase::HalfTime && Game.Phase!=YSim::EMatchPhase::FullTime)
            {
                const auto& Player=Game.Players[Focus];
                const FVector Foot(Player.Pos.X*100.,Player.Pos.Y*100.,3.);
                const FVector Forward(FMath::Cos(Player.FacingYawRad),FMath::Sin(Player.FacingYawRad),0.);
                FVector2D Base,Tip;
                if (PC->ProjectWorldLocationToScreen(Foot,Base,true) &&
                    PC->ProjectWorldLocationToScreen(Foot+Forward*100.,Tip,true))
                {
                    const FVector2D Scale=Size/FVector2D(Width,Height);
                    const FVector2D Centre=Base*Scale;
                    const auto Ink=Game.ControlsPlayer()?FYFStyle::Lime():FLinearColor(.4f,.87f,1.f,.88f);
                    const auto Stroke=[&](TArray<FVector2D> Points,FLinearColor Color,float Weight)
                    {
                        FSlateDrawElement::MakeLines(Out,Layer++,Geo.ToPaintGeometry(),MoveTemp(Points),
                            ESlateDrawEffect::None,Color,true,Weight);
                    };
                    // Project each point on the turf. Perspective, elevation and camera roll
                    // affect the arrow and rim identically.
                    const FVector Right(-Forward.Y,Forward.X,0.);
                    const auto Project=[&](double X,double Y)
                    {
                        FVector2D Pixel;
                        return PC->ProjectWorldLocationToScreen(Foot+X*Forward+Y*Right,Pixel,true)?Pixel*Scale:Centre;
                    };
                    const double R=FMath::Clamp(((Tip-Base)*Scale).Size()*.78,8.,32.);
                    TArray<FVector2D> Ring;
                    for (int J=0;J<=40;++J)
                        Ring.Add(Project(78.*FMath::Cos(J*PI/20.),78.*FMath::Sin(J*PI/20.)));
                    TArray<FVector2D> Arrow{Project(84,-25),Project(129,0),Project(84,25)};
                    Stroke(Ring,FYFStyle::WithAlpha(FYFStyle::NavyDeep(),.82f),4.f);
                    Stroke(Ring,Ink,2.f);
                    Stroke(Arrow,FYFStyle::NavyDeep(),6.f);
                    Stroke(Arrow,Ink,3.f);
                    const float Gauge=Game.HeaderInput.Owner==Focus && Match->ChargeGauge()<0.f ?
                        Game.HeaderInput.Cmd.ChargeRatio : Match->ChargeGauge();
                    if (Gauge>=0.f)
                    {
                        const auto Begin=Centre+FVector2D(-25.,R+16.);
                        Stroke({Begin,Begin+FVector2D(50.,0.)},FYFStyle::NavyDeep(),8.f);
                        Stroke({Begin,Begin+FVector2D(50.*Gauge,0.)},Gauge>.8f?FYFStyle::Gold():FYFStyle::Lime(),4.f);
                    }
                }
            }
            if (Pair[0]<0) return Layer;
            const auto Font=FYFStyle::Font(12,true);
            const auto Measure=FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
            struct FTag
            {
                FVector2D Top, Extent, Head;
                FString Text;
                FLinearColor Kit;
                bool Visible=false;
            };
            FTag Tags[2];
            for(int I=0;I<2;++I)
            {
                if (Pair[I]<0) continue;
                const auto& P=Game.Players[Pair[I]];
                FTag& Tag=Tags[I];
                const FVector Head=FVector(P.Pos.X,P.Pos.Y,P.Pos.Z+P.Profile.HeightM+.10f)*100.;
                FVector2D Pixel;
                if (!PC->ProjectWorldLocationToScreen(Head,Pixel,true) ||
                    Pixel.X<0 || Pixel.X>Width || Pixel.Y<0 || Pixel.Y>Height) continue;
                Tag.Head=Pixel*Size/FVector2D(Width,Height);
                Tag.Text=ShortMatchName(UTF8_TO_TCHAR(P.Profile.Name.c_str()));
                if (Tag.Text.IsEmpty()) Tag.Text=FString::FromInt(Match->ShirtAt(Pair[I]));
                Tag.Kit=P.Team?Match->GetAwayKitColor():Match->GetHomeKitColor();
                Tag.Visible=true;
            }
            const bool Same=Tags[0].Visible && Tags[1].Visible &&
                Tags[0].Text.Equals(Tags[1].Text,ESearchCase::IgnoreCase);
            std::array<YSim::Names::Label,2> Names{};
            for(int I=0;I<2;++I)
            {
                auto& Tag=Tags[I];
                if (!Tag.Visible) continue;
                if (Same)
                {
                    const int32 Number=Match->ShirtAt(Pair[I]);
                    if (Number==Match->ShirtAt(Pair[1-I]))
                        Tag.Text=FString(Game.Players[Pair[I]].Team?TEXT("对 "):TEXT("我 "))+Tag.Text.Left(5);
                    Tag.Text+=FString::Printf(TEXT(" · %d"),Number);
                }
                Tag.Extent=FVector2D(Measure->Measure(Tag.Text,Font))+FVector2D(18,12);
                Tag.Extent.X=FMath::Max(56.,Tag.Extent.X);
                Names[I]={{Tag.Head.X,Tag.Head.Y},Tag.Extent.X,Tag.Extent.Y};
            }
            YSim::Names::Box BallArea;
            FVector2D BallPixel;
            const auto& CentreOfBall=Game.Ball.Pos;
            if (PC->ProjectWorldLocationToScreen(FVector(CentreOfBall.X,CentreOfBall.Y,CentreOfBall.Z)*100.,BallPixel,true))
            {
                BallPixel=BallPixel*Size/FVector2D(Width,Height);
                BallArea={BallPixel.X-10.,BallPixel.Y-10.,20.,20.};
            }
            const auto Layout=YSim::Names::Place({Size.X,Size.Y},Names,BallArea);
            for(int I=0;I<2;++I)
            {
                auto& Tag=Tags[I];
                if (!Tag.Visible || !Layout[I].Visible()) continue;
                Tag.Top=FVector2D(Layout[I].X,Layout[I].Y);
                const auto Rect=[&](FVector2D P,FVector2D S)
                {
                    return Geo.ToPaintGeometry(FVector2f(S),FSlateLayoutTransform(FVector2f(P)));
                };
                const FLinearColor Fill=I==0 ? FYFStyle::Lime() : FYFStyle::WithAlpha(FYFStyle::NavyDeep(),.92f);
                const auto Anchor=Layout[I].Anchor({Tag.Head.X,Tag.Head.Y});
                const FVector2D Centre(Anchor.X,Anchor.Y);
                if ((Centre-Tag.Head).SizeSquared()>1.)
                    FSlateDrawElement::MakeLines(Out,Layer,Geo.ToPaintGeometry(),
                        TArray<FVector2D>{Centre,Tag.Head},ESlateDrawEffect::None,Fill,true,1.8f);
                FSlateDrawElement::MakeBox(Out,Layer+1,Rect(Tag.Top,Tag.Extent),FYFStyle::RoundedBrush(5.f),
                    ESlateDrawEffect::None,Fill);
                FSlateDrawElement::MakeBox(Out,Layer+2,Rect(Tag.Top+FVector2D(4,4),{4,Tag.Extent.Y-14.}),
                    FYFStyle::RoundedBrush(2.f),ESlateDrawEffect::None,Tag.Kit);
                FSlateDrawElement::MakeText(Out,Layer+2,Rect(Tag.Top+FVector2D(11,2),Tag.Extent),
                    Tag.Text,Font,ESlateDrawEffect::None,I==0?FYFStyle::NavyDeep():FLinearColor::White);
                const float Energy=FMath::Clamp(Game.Players[Pair[I]].Stamina,0.f,100.f);
                const auto Origin=Tag.Top+FVector2D(4.,Tag.Extent.Y-7.);
                const double Span=Tag.Extent.X-8.;
                FSlateDrawElement::MakeBox(Out,Layer+2,Rect(Origin,{Span,5}),FYFStyle::WhiteBrush(),
                    ESlateDrawEffect::None,FLinearColor::Black);
                if (Energy>0.f)
                    FSlateDrawElement::MakeBox(Out,Layer+3,Rect(Origin,{Span*Energy*.01,5}),FYFStyle::WhiteBrush(),
                        ESlateDrawEffect::None,StaminaTint(Energy));
            }
            return Layer+4;
        }
    private:
        TWeakObjectPtr<AFootballMatchManager> Manager;
    };

    #include "UI/MatchReferee.inl"

	FString RatingTermLabelCN(const std::string& Key)
	{
		if (Key == "saves")         return TEXT("扑救");
		if (Key == "goals")         return TEXT("进球");
		if (Key == "assists")       return TEXT("助攻");
		if (Key == "tackles")       return TEXT("抢断");
		if (Key == "interceptions") return TEXT("拦截");
		if (Key == "clearances")    return TEXT("解围");
		if (Key == "shotsOnTarget") return TEXT("射正");
		if (Key == "keyPasses")     return TEXT("关键传球");
		if (Key == "passing")       return TEXT("传球质量");
		if (Key == "fouls")         return TEXT("犯规扣分");
		return UTF8_TO_TCHAR(Key.c_str());
	}

	FString RatingGroupLabelCN(const std::string& Group)
	{
		if (Group == "GK")       return TEXT("门将");
		if (Group == "DEFENDER") return TEXT("后卫");
		if (Group == "ATTACKER") return TEXT("进攻");
		return TEXT("中场");
	}

	FLinearColor RatingColor(float R)
	{
		if (R >= 8.5f) return FYFStyle::Lime();
		if (R >= 7.5f) return FLinearColor::FromSRGBColor(FColor(0x4a, 0xde, 0x80));
		if (R >= 6.5f) return FYFStyle::Gold();
		if (R >= 5.5f) return FLinearColor::FromSRGBColor(FColor(0xfb, 0x92, 0x3c));
		return FYFStyle::Danger();
	}

	const FSlateBrush* CircleBrush(const FLinearColor& Fill, float Radius, const FLinearColor& Border, float BorderW)
	{
		static TMap<FString, TSharedPtr<FSlateRoundedBoxBrush>> Pool;
		const FString K = FString::Printf(TEXT("%.2f_%.2f_%.2f_%.2f_%.1f_%.2f_%.2f_%.2f_%.2f_%.1f"),
			Fill.R, Fill.G, Fill.B, Fill.A, Radius, Border.R, Border.G, Border.B, Border.A, BorderW);
		if (auto* F = Pool.Find(K)) return F->Get();
		TSharedPtr<FSlateRoundedBoxBrush> B = MakeShared<FSlateRoundedBoxBrush>(Fill, Radius, Border, BorderW);
		Pool.Add(K, B);
		return B.Get();
	}

	const FSlateBrush* ExactCircleBrush(const FLinearColor& Fill, const FLinearColor& Border, float BorderW)
	{
		static TMap<FString, TSharedPtr<FSlateRoundedBoxBrush>> Pool;
		const FString K = FString::Printf(TEXT("exact_%.2f_%.2f_%.2f_%.2f_%.2f_%.2f_%.2f_%.2f_%.1f"),
			Fill.R, Fill.G, Fill.B, Fill.A, Border.R, Border.G, Border.B, Border.A, BorderW);
		if (auto* F = Pool.Find(K)) return F->Get();
		TSharedPtr<FSlateRoundedBoxBrush> B = MakeShared<FSlateRoundedBoxBrush>(Fill, 100.f, Border, BorderW);
		B->OutlineSettings.RoundingType = ESlateBrushRoundingType::HalfHeightRadius;
		Pool.Add(K, B);
		return B.Get();
	}

	/** Ensures a team color reads crisply as a data bar / badge on light cream or white cards. */
	FLinearColor SafeBarColorOnLight(const FLinearColor& Kit)
	{
		const float Luma = 0.299f * Kit.R + 0.587f * Kit.G + 0.114f * Kit.B;
		if (Luma > 0.72f) return FYFStyle::Navy();
		return Kit;
	}

	/** Ensures Home and Away data bars are always distinguishable from each other and from light cards. */
	void ComputeContrastBarColors(const FLinearColor& HomeKit, const FLinearColor& AwayKit, FLinearColor& OutHome, FLinearColor& OutAway)
	{
		OutHome = SafeBarColorOnLight(HomeKit);
		OutAway = SafeBarColorOnLight(AwayKit);
		if (YFClubAbbr::ColorDistSq(OutHome, OutAway) < 0.28f)
		{
			OutAway = (YFClubAbbr::ColorDistSq(OutHome, FYFStyle::Violet()) >= 0.28f) ? FYFStyle::Violet() : FYFStyle::Navy();
		}
	}

	/** Ensures a light kit color reads crisply against the dark NavyDeep hero card. */
	FLinearColor SafeBarColorOnDark(const FLinearColor& Kit, const FLinearColor& OtherOnDark)
	{
		const float Luma = 0.299f * Kit.R + 0.587f * Kit.G + 0.114f * Kit.B;
		FLinearColor Col = (Luma < 0.18f) ? FYFStyle::Lime() : Kit;
		if (YFClubAbbr::ColorDistSq(Col, OtherOnDark) < 0.26f)
		{
			Col = (YFClubAbbr::ColorDistSq(OtherOnDark, FYFStyle::Lime()) >= 0.26f) ? FYFStyle::Lime() : FLinearColor::White;
		}
		return Col;
	}

	TSharedRef<SWidget> MakeCrestOrAbbrBadge(const FYFViewCtx& Ctx, const FString& CrestPath, const FString& Abbr, const FLinearColor& KitColor, float Size)
	{
		const FSlateBrush* Brush = (!CrestPath.IsEmpty()) ? Ctx.GetCrestBrush(CrestPath) : nullptr;
		if (Brush)
		{
			return SNew(SBox).WidthOverride(Size).HeightOverride(Size)
				[
					SNew(SImage).Image(Brush).ColorAndOpacity(FLinearColor::White)
				];
		}
		const float Luma = 0.299f * KitColor.R + 0.587f * KitColor.G + 0.114f * KitColor.B;
		const FLinearColor BorderCol = (Luma > 0.72f) ? FYFStyle::Navy() : FLinearColor(1.f, 1.f, 1.f, 0.28f);
		const bool bCompact = (Size <= 26.f);
		const FString FallbackText = bCompact ? Abbr.Left(1) : Abbr;
		return SNew(SBorder)
			.BorderImage(CircleBrush(KitColor, bCompact ? 5.f : 8.f, BorderCol, 1.4f))
			.Padding(0.f)
			[
				SNew(SBox).WidthOverride(Size).HeightOverride(Size).HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(FText::FromString(FallbackText))
					.Font(FYFStyle::NumFont(bCompact ? 10 : FMath::Clamp(FMath::RoundToInt(Size * 0.28f), 9, 18), true))
					.ColorAndOpacity(Luma > 0.55f ? FYFStyle::Ink() : FLinearColor::White)
				]
			];
	}

	void DrawArc(FSlateWindowElementList& Out, int32 LayerId, const FGeometry& Geo,
		const FVector2D& Center, float Radius, float StartRad, float EndRad, int32 Segs, const FLinearColor& Col, float Thick)
	{
		TArray<FVector2D> Pts;
		Pts.Reserve(Segs + 1);
		for (int32 i = 0; i <= Segs; ++i)
		{
			const float T = static_cast<float>(i) / static_cast<float>(Segs);
			const float A = StartRad + (EndRad - StartRad) * T;
			Pts.Add(Center + FVector2D(FMath::Cos(A), FMath::Sin(A)) * Radius);
		}
		FSlateDrawElement::MakeLines(Out, LayerId, Geo.ToPaintGeometry(), Pts, ESlateDrawEffect::None, Col, true, Thick);
	}

	/** Animated searching radar pulse used during Matchmaking transition */
	class SYFMatchmakingPulse : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SYFMatchmakingPulse) : _Found(false) {}
			SLATE_ARGUMENT(bool, Found)
		SLATE_END_ARGS()
		void Construct(const FArguments& InArgs) { bFound = InArgs._Found; }
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(160.f, 160.f); }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&,
			FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle&, bool) const override
		{
			const FVector2D Sz = Geo.GetLocalSize();
			const FVector2D C = Sz * 0.5f;
			const double Now = FPlatformTime::Seconds();
			for (int32 r = 0; r < 3; ++r)
			{
				const float Phase = FMath::Fmod((float)(Now * 0.85 + r * 0.33), 1.0f);
				const float Rad = bFound ? (28.f + r * 20.f) : (18.f + Phase * 56.f);
				const float Alpha = bFound ? (0.85f - r * 0.24f) : (1.f - Phase) * 0.78f;
				const FLinearColor Col = bFound ? FYFStyle::WithAlpha(FYFStyle::Lime(), Alpha) : FYFStyle::WithAlpha(FYFStyle::VioletBright(), Alpha);
				DrawArc(Out, LayerId, Geo, C, Rad, 0.f, 2.f * PI, 32, Col, bFound ? 2.6f : 2.0f);
			}
			const float CoreR = 14.f;
			const FLinearColor CoreCol = bFound ? FYFStyle::Lime() : FYFStyle::Violet();
			FSlateDrawElement::MakeBox(Out, LayerId + 1,
				Geo.ToPaintGeometry(FVector2f(CoreR * 2.f, CoreR * 2.f), FSlateLayoutTransform(FVector2f(C.X - CoreR, C.Y - CoreR))),
				CircleBrush(FLinearColor::White, CoreR, FLinearColor::White, 2.f),
				ESlateDrawEffect::None, CoreCol);
			return LayerId + 2;
		}
	private:
		bool bFound = false;
	};

	using FZoneHeat13 = std::array<int32_t, 13>;

	/** 13-zone touch heat map widget matching 赛后结算统计口径说明.md §7.1 */
	class SYFZoneHeatmap : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SYFZoneHeatmap) {}
			SLATE_ARGUMENT(FZoneHeat13, ZoneCounts)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs) { Counts = InArgs._ZoneCounts; }
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(320.f, 198.f); }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&,
			FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle&, bool) const override
		{
			const FVector2D Sz = Geo.GetLocalSize();
			const float Pad = 10.f;
			const float PW = FMath::Max(10.f, Sz.X - Pad * 2.f);
			const float PH = FMath::Max(10.f, Sz.Y - Pad * 2.f);
			const FSlateBrush* W = FYFStyle::WhiteBrush();

			// Outer pitch base + mowing stripes
			FSlateDrawElement::MakeBox(Out, LayerId++, Geo.ToPaintGeometry(),
				CircleBrush(FLinearColor::White, 8.f, FYFStyle::Navy(), 2.f), ESlateDrawEffect::None, FYFStyle::PitchDark());
			for (int32 i = 0; i < 6; ++i)
			{
				if (i % 2 == 0)
				{
					FSlateDrawElement::MakeBox(Out, LayerId,
						Geo.ToPaintGeometry(FVector2f(PW / 6.f, PH), FSlateLayoutTransform(FVector2f(Pad + i * (PW / 6.f), Pad))),
						W, ESlateDrawEffect::None, FYFStyle::WithAlpha(FYFStyle::PitchLight(), 0.35f));
				}
			}
			LayerId++;

			// Pitch lines
			const FLinearColor LineCol(0.95f, 0.99f, 0.95f, 0.58f);
			FSlateDrawElement::MakeLines(Out, LayerId, Geo.ToPaintGeometry(),
				TArray<FVector2D>{ { Pad, Pad }, { Pad + PW, Pad }, { Pad + PW, Pad + PH }, { Pad, Pad + PH }, { Pad, Pad } },
				ESlateDrawEffect::None, LineCol, true, 1.4f);
			FSlateDrawElement::MakeLines(Out, LayerId, Geo.ToPaintGeometry(),
				TArray<FVector2D>{ { Pad + PW * 0.5f, Pad }, { Pad + PW * 0.5f, Pad + PH } }, ESlateDrawEffect::None, LineCol, true, 1.1f);
			DrawArc(Out, LayerId, Geo, FVector2D(Pad + PW * 0.5f, Pad + PH * 0.5f), PH * 0.14f, 0.f, 2.f * PI, 24, LineCol, 1.1f);
			const float BoxW = PW * (16.5f / 105.f);
			const float BoxH = PH * (40.32f / 68.f);
			const float BoxY = Pad + (PH - BoxH) * 0.5f;
			FSlateDrawElement::MakeLines(Out, LayerId, Geo.ToPaintGeometry(),
				TArray<FVector2D>{ { Pad, BoxY }, { Pad + BoxW, BoxY }, { Pad + BoxW, BoxY + BoxH }, { Pad, BoxY + BoxH } }, ESlateDrawEffect::None, LineCol, true, 1.1f);
			FSlateDrawElement::MakeLines(Out, LayerId, Geo.ToPaintGeometry(),
				TArray<FVector2D>{ { Pad + PW, BoxY }, { Pad + PW - BoxW, BoxY }, { Pad + PW - BoxW, BoxY + BoxH }, { Pad + PW, BoxY + BoxH } }, ESlateDrawEffect::None, LineCol, true, 1.1f);
			LayerId++;

			// Exact 13-zone coordinates from doc §7.1 (x: 0 own goal -> 100 opp goal, y: 0 left -> 100 right)
			static const FVector2f ZoneXY[13] = {
				{  4.f, 50.f }, // GK_ZONE
				{ 12.f, 25.f }, { 12.f, 50.f }, { 12.f, 75.f }, // DEF
				{ 38.f, 22.f }, { 38.f, 50.f }, { 38.f, 78.f }, // MID
				{ 62.f, 24.f }, { 62.f, 50.f }, { 62.f, 76.f }, // ATT
				{ 86.f, 36.f }, { 86.f, 50.f }, { 86.f, 64.f }, // BOX
			};

			int32 MaxC = 0;
			int32 TotalC = 0;
			for (int32 i = 0; i < 13; ++i)
			{
				MaxC = FMath::Max(MaxC, Counts[i]);
				TotalC += Counts[i];
			}

			if (TotalC == 0)
			{
				FSlateDrawElement::MakeText(Out, LayerId,
					Geo.ToPaintGeometry(FVector2f(PW, 22.f), FSlateLayoutTransform(FVector2f(Pad, Pad + PH * 0.5f - 10.f))),
					TEXT("暂无触球热区记录"), FYFStyle::Font(11, true), ESlateDrawEffect::None, FLinearColor(1.f, 1.f, 1.f, 0.72f));
				return LayerId + 1;
			}

			for (int32 i = 0; i < 13; ++i)
			{
				if (Counts[i] <= 0) continue;
				const float Norm = FMath::Clamp((float)Counts[i] / (float)FMath::Max(1, MaxC), 0.15f, 1.0f);
				const FVector2D C(Pad + (ZoneXY[i].X / 100.f) * PW, Pad + (ZoneXY[i].Y / 100.f) * PH);
				const float OuterR = 14.f + Norm * 22.f;
				const float InnerR = 9.f + Norm * 12.f;
				FLinearColor HeatCol = (Norm > 0.72f)
					? FLinearColor::LerpUsingHSV(FYFStyle::Gold(), FYFStyle::Danger(), (Norm - 0.72f) / 0.28f)
					: FLinearColor::LerpUsingHSV(FYFStyle::Lime(), FYFStyle::Gold(), (Norm - 0.15f) / 0.57f);

				FSlateDrawElement::MakeBox(Out, LayerId,
					Geo.ToPaintGeometry(FVector2f(OuterR * 2.f, OuterR * 2.f), FSlateLayoutTransform(FVector2f(C.X - OuterR, C.Y - OuterR))),
					CircleBrush(FLinearColor::White, OuterR, FLinearColor::Transparent, 0.f),
					ESlateDrawEffect::None, FYFStyle::WithAlpha(HeatCol, 0.28f + Norm * 0.22f));
				FSlateDrawElement::MakeBox(Out, LayerId + 1,
					Geo.ToPaintGeometry(FVector2f(InnerR * 2.f, InnerR * 2.f), FSlateLayoutTransform(FVector2f(C.X - InnerR, C.Y - InnerR))),
					CircleBrush(FLinearColor::White, InnerR, FLinearColor::Transparent, 0.f),
					ESlateDrawEffect::None, FYFStyle::WithAlpha(HeatCol, 0.62f + Norm * 0.28f));
				FSlateDrawElement::MakeText(Out, LayerId + 2,
					Geo.ToPaintGeometry(FVector2f(28.f, 14.f), FSlateLayoutTransform(FVector2f(C.X - (Counts[i] >= 10 ? 7.f : 3.5f), C.Y - 6.5f))),
					FString::Printf(TEXT("%d"), Counts[i]), FYFStyle::NumFont(8, true), ESlateDrawEffect::None, FYFStyle::Ink());
			}
			// Tiny attack direction hint at bottom
			FSlateDrawElement::MakeText(Out, LayerId + 2,
				Geo.ToPaintGeometry(FVector2f(120.f, 14.f), FSlateLayoutTransform(FVector2f(Pad + PW - 90.f, Pad + PH - 16.f))),
				TEXT("进攻方向 →"), FYFStyle::Font(8, true), ESlateDrawEffect::None, FLinearColor(1.f, 1.f, 1.f, 0.72f));
			return LayerId + 3;
		}
	private:
		std::array<int32_t, 13> Counts{};
	};

	/** Team totals, possession and on-field decisions, shared by pause and settlement. */
	TSharedRef<SWidget> BuildTeamStatsComparisonWidget(const YSim::FSimMatchWorld& W, const FString& HomeAbbr, const FString& AwayAbbr,
		const FLinearColor& HomeKitCol, const FLinearColor& AwayKitCol)
	{
		const auto& H = W.TeamStats[0];
		const auto& A = W.TeamStats[1];
		const float HPoss = W.GetHomePossessionPct();
		const float APoss = W.GetAwayPossessionPct();

		FLinearColor HomeBar, AwayBar;
		ComputeContrastBarColors(HomeKitCol, AwayKitCol, HomeBar, AwayBar);
		const FLinearColor HomeDarkBar = SafeBarColorOnDark(HomeKitCol, FLinearColor::Transparent);
		const FLinearColor AwayDarkBar = SafeBarColorOnDark(AwayKitCol, HomeDarkBar);

		auto MakeValChip = [](const FString& Text, bool bLead, const FLinearColor& TeamCol) -> TSharedRef<SWidget>
		{
			return SNew(SBox).MinDesiredWidth(92.f)
				[
					SNew(SBorder)
					.BorderImage(CircleBrush(bLead ? FYFStyle::WithAlpha(TeamCol, 0.14f) : FLinearColor::Transparent, 5.f, bLead ? FYFStyle::WithAlpha(TeamCol, 0.45f) : FLinearColor::Transparent, 1.f))
					.Padding(FMargin(8.f, 2.f))
					.HAlign(HAlign_Center).VAlign(VAlign_Center)
					[
						SNew(STextBlock).Text(FText::FromString(Text))
						.Font(FYFStyle::NumFont(11, true))
						.ColorAndOpacity(bLead ? FYFStyle::Navy() : FYFStyle::Muted())
					]
				];
		};

		auto MakeCompactBarRow = [&](const FString& Label, const FString& HText, const FString& AText, float HVal, float AVal, int32 RowIdx) -> TSharedRef<SWidget>
		{
			const float Sum = HVal + AVal;
			const float HRatio = (Sum > 0.001f) ? FMath::Clamp(HVal / Sum, 0.04f, 0.96f) : 0.f;
			const float ARatio = (Sum > 0.001f) ? FMath::Clamp(AVal / Sum, 0.04f, 0.96f) : 0.f;
			const bool bHomeLead = (HVal > AVal + 0.0001f);
			const bool bAwayLead = (AVal > HVal + 0.0001f);
			const FLinearColor RowTint = (RowIdx % 2 == 0) ? FYFStyle::WithAlpha(FYFStyle::Navy(), 0.035f) : FLinearColor::Transparent;

			return SNew(SBorder)
				.BorderImage(FYFStyle::RoundedBrush(6.f))
				.BorderBackgroundColor(RowTint)
				.Padding(FMargin(8.f, 5.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 3.5f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center) [ MakeValChip(HText, bHomeLead, HomeBar) ]
						+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Center).VAlign(VAlign_Center)
						[ SNew(STextBlock).Text(FText::FromString(Label)).Font(FYFStyle::Font(10, true)).ColorAndOpacity(FYFStyle::Ink()) ]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center) [ MakeValChip(AText, bAwayLead, AwayBar) ]
					]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
					[
						SNew(SBox).WidthOverride(396.f).HeightOverride(8.f)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 2.5f, 0.f)
							[
								SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(4.f)).BorderBackgroundColor(FYFStyle::WithAlpha(FYFStyle::Navy(), 0.10f)).Padding(0.f)
								[
									SNew(SHorizontalBox)
									+ SHorizontalBox::Slot().FillWidth(FMath::Max(0.001f, 1.f - HRatio)) [ SNullWidget::NullWidget ]
									+ SHorizontalBox::Slot().FillWidth(FMath::Max(0.001f, HRatio))
									[
										HRatio > 0.f
											? StaticCastSharedRef<SWidget>(SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(4.f)).BorderBackgroundColor(HomeBar))
											: StaticCastSharedRef<SWidget>(SNullWidget::NullWidget)
									]
								]
							]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Fill)
							[ SNew(SBox).WidthOverride(2.f) [ SNew(SBorder).BorderImage(FYFStyle::WhiteBrush()).BorderBackgroundColor(FYFStyle::WithAlpha(FYFStyle::Navy(), 0.25f)) ] ]
							+ SHorizontalBox::Slot().FillWidth(1.f).Padding(2.5f, 0.f, 0.f, 0.f)
							[
								SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(4.f)).BorderBackgroundColor(FYFStyle::WithAlpha(FYFStyle::Navy(), 0.10f)).Padding(0.f)
								[
									SNew(SHorizontalBox)
									+ SHorizontalBox::Slot().FillWidth(FMath::Max(0.001f, ARatio))
									[
										ARatio > 0.f
											? StaticCastSharedRef<SWidget>(SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(4.f)).BorderBackgroundColor(AwayBar))
											: StaticCastSharedRef<SWidget>(SNullWidget::NullWidget)
									]
									+ SHorizontalBox::Slot().FillWidth(FMath::Max(0.001f, 1.f - ARatio)) [ SNullWidget::NullWidget ]
								]
							]
						]
					]
				];
		};

		auto MakeCardHeader = [&](const FString& Kicker, const FString& Title) -> TSharedRef<SWidget>
		{
			return SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
					[ SNew(SBox).WidthOverride(4.f).HeightOverride(18.f) [ SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(2.f)).BorderBackgroundColor(FYFStyle::Violet()) ] ]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
					[ SNew(STextBlock).Text(FText::FromString(Title)).Font(FYFStyle::Font(13, true)).ColorAndOpacity(FYFStyle::Navy()) ]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[ SNew(STextBlock).Text(FText::FromString(Kicker)).Font(FYFStyle::NumFont(9, true)).ColorAndOpacity(FYFStyle::Muted()) ]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 3.f, 0.f)
					[ SNew(SBox).WidthOverride(8.f).HeightOverride(8.f) [ SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(4.f)).BorderBackgroundColor(HomeBar) ] ]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
					[ SNew(STextBlock).Text(FText::FromString(HomeAbbr)).Font(FYFStyle::NumFont(9, true)).ColorAndOpacity(FYFStyle::Navy()) ]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 3.f, 0.f)
					[ SNew(SBox).WidthOverride(8.f).HeightOverride(8.f) [ SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(4.f)).BorderBackgroundColor(AwayBar) ] ]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[ SNew(STextBlock).Text(FText::FromString(AwayAbbr)).Font(FYFStyle::NumFont(9, true)).ColorAndOpacity(FYFStyle::Navy()) ]
				];
		};

		auto MakeDisciplineTile = [&](const FString& Label, int32 HV, int32 AV, bool bCardIcon, const FLinearColor& IconCol) -> TSharedRef<SWidget>
		{
			return SNew(SBorder)
				.BorderImage(CircleBrush(FYFStyle::WithAlpha(FYFStyle::Navy(), 0.045f), 8.f, FYFStyle::WithAlpha(FYFStyle::Navy(), 0.16f), 1.2f))
				.Padding(FMargin(10.f, 10.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 6.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, bCardIcon ? 5.f : 0.f, 0.f)
						[
							bCardIcon
								? StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(10.f).HeightOverride(14.f)[ SNew(SBorder).BorderImage(CircleBrush(IconCol, 2.f, FYFStyle::Ink(), 1.f)) ])
								: StaticCastSharedRef<SWidget>(SNullWidget::NullWidget)
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[ SNew(STextBlock).Text(FText::FromString(Label)).Font(FYFStyle::Font(10, true)).ColorAndOpacity(FYFStyle::Muted()) ]
					]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%d"), HV))).Font(FYFStyle::NumFont(18, true)).ColorAndOpacity(HV > AV ? FYFStyle::Danger() : FYFStyle::Navy()) ]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f)
						[ SNew(STextBlock).Text(FText::FromString(TEXT(":"))).Font(FYFStyle::NumFont(14, true)).ColorAndOpacity(FYFStyle::Muted()) ]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%d"), AV))).Font(FYFStyle::NumFont(18, true)).ColorAndOpacity(AV > HV ? FYFStyle::Danger() : FYFStyle::Navy()) ]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Left)
						[ SNew(SBox).WidthOverride(14.f).HeightOverride(3.f)[ SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(1.5f)).BorderBackgroundColor(HomeBar) ] ]
						+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Right)
						[ SNew(SBox).WidthOverride(14.f).HeightOverride(3.f)[ SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(1.5f)).BorderBackgroundColor(AwayBar) ] ]
					]
				];
		};

		// 1) Hero Possession Strip (Centered, bold, thick 16px capsule bar)
		const float PossSum = FMath::Max(0.1f, HPoss + APoss);
		const float HPossFrac = FMath::Clamp(HPoss / PossSum, 0.08f, 0.92f);
		TSharedRef<SWidget> PossessionHero = SNew(SYFNeoBox)
			.FillColor(FYFStyle::NavyDeep()).FillAlpha(0.95f)
			.BorderColor(FYFStyle::Navy()).ShadowColor(FYFStyle::Violet())
			.BorderWidth(2.f).ShadowOffset(FVector2D(3.f, 3.f)).CornerRadius(10.f)
			.ContentPadding(FMargin(22.f, 12.f)).UseBlur(false)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
					[ SNew(SBox).WidthOverride(10.f).HeightOverride(26.f) [ SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(3.f)).BorderBackgroundColor(HomeDarkBar) ] ]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(FText::FromString(HomeAbbr)).Font(FYFStyle::NumFont(10, true)).ColorAndOpacity(FYFStyle::Lavender()) ]
						+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%.1f%%"), HPoss))).Font(FYFStyle::NumFont(21, true)).ColorAndOpacity(HPoss >= APoss ? FYFStyle::Lime() : FLinearColor::White) ]
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(22.f, 0.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 6.f)
					[ YFMakePill(TEXT("控球率 · POSSESSION"), FYFStyle::NavySoft(), FYFStyle::Lime(), 9, FYFStyle::Violet()) ]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
					[
						SNew(SBox).WidthOverride(420.f).HeightOverride(14.f)
						[
							SNew(SBorder).BorderImage(CircleBrush(FYFStyle::WithAlpha(FLinearColor::White, 0.14f), 7.f, FYFStyle::WithAlpha(FLinearColor::White, 0.25f), 1.f)).Padding(FMargin(2.f))
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().FillWidth(HPossFrac)
								[ SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(5.f)).BorderBackgroundColor(HomeDarkBar) ]
								+ SHorizontalBox::Slot().AutoWidth().Padding(2.f, 0.f)
								[ SNew(SBox).WidthOverride(2.f) [ SNew(SBorder).BorderImage(FYFStyle::WhiteBrush()).BorderBackgroundColor(FLinearColor::White) ] ]
								+ SHorizontalBox::Slot().FillWidth(1.f - HPossFrac)
								[ SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(5.f)).BorderBackgroundColor(AwayDarkBar) ]
							]
						]
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right) [ SNew(STextBlock).Text(FText::FromString(AwayAbbr)).Font(FYFStyle::NumFont(10, true)).ColorAndOpacity(FYFStyle::Lavender()) ]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right) [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%.1f%%"), APoss))).Font(FYFStyle::NumFont(21, true)).ColorAndOpacity(APoss > HPoss ? FYFStyle::Lime() : FLinearColor::White) ]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
					[ SNew(SBox).WidthOverride(10.f).HeightOverride(26.f) [ SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(3.f)).BorderBackgroundColor(AwayDarkBar) ] ]
				]
			];

		// 2) Left Bento Card: Attack & Passing (7 stats)
		TSharedRef<SVerticalBox> LeftRows = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f) [ MakeCardHeader(TEXT("ATTACK & PASSING"), TEXT("进攻与控传")) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 1.5f) [ MakeCompactBarRow(TEXT("射门"), FString::Printf(TEXT("%d"), H.Shots), FString::Printf(TEXT("%d"), A.Shots), (float)H.Shots, (float)A.Shots, 0) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 1.5f) [ MakeCompactBarRow(TEXT("射正"), FString::Printf(TEXT("%d"), H.ShotsOnTarget), FString::Printf(TEXT("%d"), A.ShotsOnTarget), (float)H.ShotsOnTarget, (float)A.ShotsOnTarget, 1) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 1.5f) [ MakeCompactBarRow(TEXT("预期进球 xG"), FString::Printf(TEXT("%.2f"), H.XG), FString::Printf(TEXT("%.2f"), A.XG), H.XG, A.XG, 2) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 1.5f) [ MakeCompactBarRow(TEXT("传球(完/试)"), FString::Printf(TEXT("%d/%d"), H.PassesCompleted, H.PassesAttempted), FString::Printf(TEXT("%d/%d"), A.PassesCompleted, A.PassesAttempted), (float)H.PassesCompleted, (float)A.PassesCompleted, 3) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 1.5f) [ MakeCompactBarRow(TEXT("传球成功率"), FString::Printf(TEXT("%.1f%%"), H.GetPassAccuracyPct()), FString::Printf(TEXT("%.1f%%"), A.GetPassAccuracyPct()), H.GetPassAccuracyPct(), A.GetPassAccuracyPct(), 4) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 1.5f) [ MakeCompactBarRow(TEXT("角球"), FString::Printf(TEXT("%d"), H.Corners), FString::Printf(TEXT("%d"), A.Corners), (float)H.Corners, (float)A.Corners, 5) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 1.5f) [ MakeCompactBarRow(TEXT("越位"), FString::Printf(TEXT("%d"), H.Offsides), FString::Printf(TEXT("%d"), A.Offsides), (float)H.Offsides, (float)A.Offsides, 6) ];

        auto DecisionRow=[&](const TSharedRef<SVerticalBox>& Column, const TCHAR* Label, int32 Home, int32 Away, int32 Index)
        {
            Column->AddSlot().AutoHeight().Padding(0.f,1.5f)
            [ MakeCompactBarRow(Label,FString::FromInt(Home),FString::FromInt(Away),float(Home),float(Away),Index) ];
        };
        DecisionRow(LeftRows,TEXT("任意球"),H.FreeKicks,A.FreeKicks,7);
        DecisionRow(LeftRows,TEXT("界外球"),H.ThrowIns,A.ThrowIns,8);
        DecisionRow(LeftRows,TEXT("球门球"),H.GoalKicks,A.GoalKicks,9);
        if (H.PenaltiesWon+A.PenaltiesWon) DecisionRow(LeftRows,TEXT("获判点球"),H.PenaltiesWon,A.PenaltiesWon,10);

        // 3) Right Bento Card: Defense & Discipline (4 real bars + 3 crisp discipline tiles!)
		int32 HomeClearances = 0, AwayClearances = 0, HomeSaves = 0, AwaySaves = 0;
		for (const auto& PS : W.PlayerStats)
		{
			if (PS.Team == 0) { HomeClearances += PS.Clearances; HomeSaves += PS.Saves; }
			else if (PS.Team == 1) { AwayClearances += PS.Clearances; AwaySaves += PS.Saves; }
		}
		TSharedRef<SVerticalBox> RightRows = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f) [ MakeCardHeader(TEXT("DEFENSE & DISCIPLINE"), TEXT("防守与纪律")) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 1.5f) [ MakeCompactBarRow(TEXT("抢断"), FString::Printf(TEXT("%d"), H.Tackles), FString::Printf(TEXT("%d"), A.Tackles), (float)H.Tackles, (float)A.Tackles, 0) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 1.5f) [ MakeCompactBarRow(TEXT("拦截"), FString::Printf(TEXT("%d"), H.Interceptions), FString::Printf(TEXT("%d"), A.Interceptions), (float)H.Interceptions, (float)A.Interceptions, 1) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 1.5f) [ MakeCompactBarRow(TEXT("解围"), FString::Printf(TEXT("%d"), HomeClearances), FString::Printf(TEXT("%d"), AwayClearances), (float)HomeClearances, (float)AwayClearances, 2) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 1.5f) [ MakeCompactBarRow(TEXT("门将扑救"), FString::Printf(TEXT("%d"), HomeSaves), FString::Printf(TEXT("%d"), AwaySaves), (float)HomeSaves, (float)AwaySaves, 3) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 14.f, 0.f, 8.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
				[ SNew(SBox).WidthOverride(4.f).HeightOverride(14.f) [ SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(2.f)).BorderBackgroundColor(FYFStyle::Gold()) ] ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[ SNew(STextBlock).Text(FText::FromString(TEXT("判罚与红黄牌"))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Navy()) ]
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 5.f, 0.f) [ MakeDisciplineTile(TEXT("犯规"), H.Fouls, A.Fouls, false, FLinearColor::White) ]
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(3.f, 0.f) [ MakeDisciplineTile(TEXT("黄牌"), H.YellowCards, A.YellowCards, true, FYFStyle::Gold()) ]
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(5.f, 0.f, 0.f, 0.f) [ MakeDisciplineTile(TEXT("红牌"), H.RedCards, A.RedCards, true, FYFStyle::Danger()) ]
			]
			+ SVerticalBox::Slot().FillHeight(1.f) [ SNew(SSpacer) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f) [ SNew(SSpacer) ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 5.f, 0.f)
				[ SNew(SBox).WidthOverride(8.f).HeightOverride(8.f) [ SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(4.f)).BorderBackgroundColor(FYFStyle::Violet()) ] ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[ SNew(STextBlock).Text(FText::FromString(TEXT("高亮数值表示该项领先"))).Font(FYFStyle::Font(9, true)).ColorAndOpacity(FYFStyle::Muted()) ]
			];

        DecisionRow(RightRows,TEXT("有利继续"),H.AdvantagesPlayed,A.AdvantagesPlayed,4);
        DecisionRow(RightRows,TEXT("有利吹回"),H.AdvantagesRecalled,A.AdvantagesRecalled,5);
        if (H.DisallowedGoals+A.DisallowedGoals)
            DecisionRow(RightRows,TEXT("进球无效"),H.DisallowedGoals,A.DisallowedGoals,6);
        if (H.Drops+A.Drops) DecisionRow(RightRows,TEXT("获得坠球"),H.Drops,A.Drops,7);

        // A period may last beyond the indicated minimum. Show the reason
        // after the whistle, never before the end of an attack.
        TSharedRef<SVerticalBox> PeriodRows=SNew(SVerticalBox);
        const TCHAR* PeriodNames[]={TEXT("上半场"),TEXT("下半场"),TEXT("加时上半场"),TEXT("加时下半场")};
        for (int32 PeriodIndex=0;PeriodIndex<W.Half && PeriodIndex<4;++PeriodIndex)
        {
            using EReason=YSim::EPeriodWhistle;
            const auto End=W.Periods[PeriodIndex].Whistle;
            if (End==EReason::None) continue;
            const YSim::FPeriodBreakdown Added(W,PeriodIndex);
            const auto Duration=[](int32 Total){
                return FString::Printf(TEXT("%d:%02d"),Total/60,Total%60);
            };
            const auto Cell=[](const FString& Value,FLinearColor Colour){
                return SNew(STextBlock).Text(FText::FromString(Value)).Font(FYFStyle::Font(11,true))
                       .ColorAndOpacity(Colour);
            };
            const auto Reason=End==EReason::KeeperLong?TEXT("门将长开"):
                End==EReason::Clearance?TEXT("解围"):End==EReason::DeadBall?TEXT("死球"):TEXT("本节结束");
            PeriodRows->AddSlot().AutoHeight().Padding(0.f,0.f,0.f,7.f)
            [
                SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(8.f)).BorderBackgroundColor(FYFStyle::NavyDeep()).Padding(FMargin(18.f,9.f))
                [
                    SNew(SHorizontalBox)
                    +SHorizontalBox::Slot().FillWidth(.86f)
                    [ Cell(PeriodNames[PeriodIndex],FLinearColor::White) ]
                    +SHorizontalBox::Slot().FillWidth(.87f)
                    [ Cell(Added.Announced?FString::Printf(TEXT("举牌 +%d′"),Added.Announced):FString(TEXT("未举牌")),FYFStyle::Lavender()) ]
                    +SHorizontalBox::Slot().FillWidth(1.09f)
                    [ Cell(FString(TEXT("新增停顿  "))+Duration(Added.LaterDelays),FLinearColor::White) ]
                    +SHorizontalBox::Slot().FillWidth(1.09f)
                    [ Cell(FString(TEXT("等待吹哨  "))+Duration(Added.AwaitingWhistle),FLinearColor::White) ]
                    +SHorizontalBox::Slot().FillWidth(1.09f)
                    [ Cell(FString(TEXT("实际补时  "))+Duration(Added.Added),FYFStyle::Lime()) ]
                    +SHorizontalBox::Slot().FillWidth(.77f).HAlign(HAlign_Right)
                    [ Cell(Reason,FYFStyle::Lavender()) ]
                ]
            ];
        }
		return SNew(SBox).HAlign(HAlign_Center)
			[
				SNew(SBox).WidthOverride(1020.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f) [ PossessionHero ]
                    + SVerticalBox::Slot().AutoHeight() [ PeriodRows ]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 7.f, 0.f)
						[
							SNew(SYFNeoBox).FillColor(FYFStyle::SurfaceWhite()).FillAlpha(0.96f)
							.BorderColor(FYFStyle::Navy()).ShadowColor(FYFStyle::Violet())
							.BorderWidth(2.f).ShadowOffset(FVector2D(4.f, 4.f)).CornerRadius(12.f)
							.ContentPadding(FMargin(16.f, 14.f)).UseBlur(false)
							[ LeftRows ]
						]
						+ SHorizontalBox::Slot().FillWidth(1.f).Padding(7.f, 0.f, 0.f, 0.f)
						[
							SNew(SYFNeoBox).FillColor(FYFStyle::SurfaceWhite()).FillAlpha(0.96f)
							.BorderColor(FYFStyle::Navy()).ShadowColor(FYFStyle::Navy())
							.BorderWidth(2.f).ShadowOffset(FVector2D(4.f, 4.f)).CornerRadius(12.f)
							.ContentPadding(FMargin(16.f, 14.f)).UseBlur(false)
							[ RightRows ]
						]
					]
				]
			];
	}

	/** Chronological key event timeline (doc §8) */
	TSharedRef<SWidget> BuildTimelineWidget(const YSim::FSimMatchWorld& W)
	{
		TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
		bool bAny = false;
		for (const auto& E : W.Timeline)
		{
			if (E.Type == "KICKOFF") continue;
			bAny = true;
			if (E.Type == "HALF_TIME" || E.Type == "FULL_TIME")
			{
				const FString Label = FString::Printf(TEXT("%s  %d - %d"),
                    UTF8_TO_TCHAR(E.Commentary.c_str()), E.HomeScore, E.AwayScore);
                List->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 8.f)
				[
					YFMakePill(Label, FYFStyle::Navy(), FYFStyle::Lime(), 10, FYFStyle::Violet())
				];
				continue;
			}

			FString Tag = TEXT("事件");
			FLinearColor TagBg = FYFStyle::NavySoft();
			FLinearColor TagFg = FLinearColor::White;
			FString Detail;
			if (E.Type == "GOAL")
			{
				Tag = TEXT("进球");
				TagBg = FYFStyle::Lime();
				TagFg = FYFStyle::Ink();
				Detail = FString::Printf(TEXT("%s (%d-%d)"), *ShortMatchName(UTF8_TO_TCHAR(E.PlayerName.c_str())), E.HomeScore, E.AwayScore);
				if (!E.AssistName.empty()) Detail += FString::Printf(TEXT(" · 助攻 %s"), *ShortMatchName(UTF8_TO_TCHAR(E.AssistName.c_str())));
			}
			else if (E.Type == "CARD")
			{
				if (E.CardType == "RED") { Tag = TEXT("红牌"); TagBg = FYFStyle::Danger(); }
				else if (E.CardType == "YELLOW_RED") { Tag = TEXT("两黄"); TagBg = FYFStyle::Danger(); }
				else { Tag = TEXT("黄牌"); TagBg = FYFStyle::Gold(); TagFg = FYFStyle::Ink(); }
                Detail = UTF8_TO_TCHAR(E.Commentary.c_str());
                int32 Reason=INDEX_NONE;
                if (Detail.FindChar(TEXT('·'),Reason))
                    Detail=ShortMatchName(UTF8_TO_TCHAR(E.PlayerName.c_str()))+TEXT(" ")+Detail.Mid(Reason);
                else Detail=ShortMatchName(UTF8_TO_TCHAR(E.PlayerName.c_str()));
			}
			else if (E.Type == "PENALTY")
			{
				Tag = TEXT("点球"); TagBg = FYFStyle::Violet();
				Detail = UTF8_TO_TCHAR(E.Commentary.c_str());
			}
			else if (E.Type == "SHOT")
			{
				Tag = TEXT("威胁射门"); TagBg = FYFStyle::NavySoft();
				Detail = FString::Printf(TEXT("%s · xG %.2f"), *ShortMatchName(UTF8_TO_TCHAR(E.PlayerName.c_str())), E.XG);
			}
			else if (E.Type == "SUB")
			{
				Tag = TEXT("换人"); TagBg = FYFStyle::OkSoft(); TagFg = FYFStyle::Ok();
				Detail = FString::Printf(TEXT("%s 下 → %s 上"), *ShortMatchName(UTF8_TO_TCHAR(E.AssistName.c_str())), *ShortMatchName(UTF8_TO_TCHAR(E.PlayerName.c_str())));
			}
            else
            {
                if (E.Type=="FOUL") Tag=TEXT("犯规");
                else if (E.Type=="OFFSIDE") Tag=TEXT("越位");
                else if (E.Type=="ADVANTAGE") { Tag=TEXT("有利"); TagBg=FYFStyle::Ok(); }
                else if (E.Type=="RECALL") Tag=TEXT("回吹");
                else if (E.Type=="DISALLOWED") { Tag=TEXT("无效"); TagBg=FYFStyle::Danger(); }
                else if (E.Type=="DROP") Tag=TEXT("坠球");
                else if (E.Type=="ASSESS") Tag=TEXT("评估");
                else if (E.Type=="TREATMENT") Tag=TEXT("离场");
                else if (E.Type=="REENTER") { Tag=TEXT("回场"); TagBg=FYFStyle::Ok(); }
                else if (E.Type=="KEEPER_DELAY" || E.Type=="DELAY") Tag=TEXT("超时");
                else if (E.Type=="KEEPER_CHANGE") Tag=TEXT("换守");
                else if (E.Type=="INFRINGEMENT") Tag=TEXT("违例");
                else if (E.Type=="TIE_KICK" || E.Type=="SHOOTOUT") { Tag=TEXT("决胜"); TagBg=FYFStyle::Violet(); }
                else if (E.Type=="VOID_SHOT") Tag=TEXT("撤销");
                else if (E.Type=="ADDED_TIME") Tag=TEXT("补时");
                else if (E.Type=="ABANDONED") { Tag=TEXT("中止"); TagBg=FYFStyle::Danger(); }
                Detail = UTF8_TO_TCHAR(E.Commentary.c_str());
			}

			TSharedRef<SWidget> Card = SNew(SYFNeoBox)
				.FillColor(FYFStyle::SurfaceWhite()).FillAlpha(0.95f)
				.BorderColor(E.Team == 0 ? FYFStyle::Navy() : FYFStyle::Violet())
				.ShadowOffset(FVector2D(2.f, 2.f)).CornerRadius(7.f)
				.ContentPadding(FMargin(10.f, 6.f)).UseBlur(false)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
					[ SNew(STextBlock).Text(FText::FromString(EventMinute(E.Minute,E.AddedSeconds))).Font(FYFStyle::NumFont(11, true)).ColorAndOpacity(FYFStyle::Violet()) ]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
					[ YFMakePill(Tag, TagBg, TagFg, 9, FYFStyle::Ink()) ]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
                    [ SNew(STextBlock).Text(FText::FromString(Detail)).Font(FYFStyle::Font(11, true)).AutoWrapText(true).ColorAndOpacity(FYFStyle::Navy()) ]
				];

			List->AddSlot().AutoHeight().Padding(0.f, 3.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Right).Padding(0.f, 0.f, 10.f, 0.f)
				[ E.Team != 1 ? Card : StaticCastSharedRef<SWidget>(SNullWidget::NullWidget) ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Fill)
				[ SNew(SBox).WidthOverride(2.f) [ SNew(SBorder).BorderImage(FYFStyle::WhiteBrush()).BorderBackgroundColor(FYFStyle::WithAlpha(FYFStyle::Navy(), 0.28f)) ] ]
				+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Left).Padding(10.f, 0.f, 0.f, 0.f)
				[ E.Team == 1 ? Card : StaticCastSharedRef<SWidget>(SNullWidget::NullWidget) ]
			];
		}

		if (!bAny)
		{
			List->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 36.f)
			[ SNew(STextBlock).Text(FText::FromString(TEXT("本场暂无关键事件"))).Font(FYFStyle::Font(12, true)).ColorAndOpacity(FYFStyle::Muted()) ];
		}
		return List;
	}
}

// ============================================================================
// SFootballPitchRadar — Accurate Bottom-Center Broadcast Minimap
// ============================================================================
void SFootballPitchRadar::Construct(const FArguments& InArgs)
{
	MatchManagerPtr = InArgs._MatchManager;
}

int32 SFootballPitchRadar::OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&,
	FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle&, bool) const
{
	const FVector2D Size = Geo.GetLocalSize();
	const FSlateBrush* W = FYFStyle::WhiteBrush();
	const float OuterPad = 10.f;
	const float PW = FMath::Max(20.f, Size.X - OuterPad * 2.f);
	const float PH = FMath::Max(20.f, Size.Y - OuterPad * 2.f);

	// Neo-Brutalist offset shadow & frosted dark-pitch base (pass fill color as InTint!)
	FSlateDrawElement::MakeBox(Out, LayerId++,
		Geo.ToPaintGeometry(FVector2f(Size.X, Size.Y), FSlateLayoutTransform(FVector2f(3.f, 3.f))),
		CircleBrush(FLinearColor::White, 8.f, FLinearColor::Transparent, 0.f),
		ESlateDrawEffect::None, FYFStyle::WithAlpha(FYFStyle::Violet(), 0.90f));
	FSlateDrawElement::MakeBox(Out, LayerId++,
		Geo.ToPaintGeometry(),
		CircleBrush(FLinearColor::White, 8.f, FYFStyle::Lime(), 1.8f),
		ESlateDrawEffect::None, FYFStyle::WithAlpha(FYFStyle::PitchDark(), 0.92f));

	// Subtle turf mowing stripes
	for (int32 s = 0; s < 8; ++s)
	{
		if (s % 2 == 0)
		{
			FSlateDrawElement::MakeBox(Out, LayerId,
				Geo.ToPaintGeometry(FVector2f(PW / 8.f, PH), FSlateLayoutTransform(FVector2f(OuterPad + s * (PW / 8.f), OuterPad))),
				W, ESlateDrawEffect::None, FYFStyle::WithAlpha(FYFStyle::PitchLight(), 0.30f));
		}
	}
	++LayerId;

	auto PitchToRadar = [&](float Xm, float Ym) -> FVector2D
	{
		// Matches Old Trafford South-Stand (+Y) looking North (-Y):
		// +X is RIGHT, -Y is TOP (far touchline), +Y is BOTTOM (near touchline)!
		const float U = FMath::Clamp((Xm + YSim::PitchHalfX) / (YSim::PitchHalfX * 2.f), -0.04f, 1.04f);
		const float V = FMath::Clamp((Ym + YSim::PitchHalfY) / (YSim::PitchHalfY * 2.f), -0.04f, 1.04f);
		return FVector2D(OuterPad + U * PW, OuterPad + V * PH);
	};

	const FLinearColor LineCol(0.96f, 0.99f, 0.96f, 0.80f);
	const float SX = PW / (YSim::PitchHalfX * 2.f);
	const float SY = PH / (YSim::PitchHalfY * 2.f);

	// Outer touchlines & goal lines
	FSlateDrawElement::MakeLines(Out, LayerId, Geo.ToPaintGeometry(),
		TArray<FVector2D>{ { OuterPad, OuterPad }, { OuterPad + PW, OuterPad }, { OuterPad + PW, OuterPad + PH }, { OuterPad, OuterPad + PH }, { OuterPad, OuterPad } },
		ESlateDrawEffect::None, LineCol, true, 1.5f);
	// Halfway line
	FSlateDrawElement::MakeLines(Out, LayerId, Geo.ToPaintGeometry(),
		TArray<FVector2D>{ { OuterPad + PW * 0.5f, OuterPad }, { OuterPad + PW * 0.5f, OuterPad + PH } },
		ESlateDrawEffect::None, LineCol, true, 1.2f);
	// Center circle (9.15m) & center spot
	const FVector2D Mid = PitchToRadar(0.f, 0.f);
	DrawArc(Out, LayerId, Geo, Mid, 9.15f * SX, 0.f, 2.f * PI, 28, LineCol, 1.2f);
	FSlateDrawElement::MakeBox(Out, LayerId,
		Geo.ToPaintGeometry(FVector2f(3.f, 3.f), FSlateLayoutTransform(FVector2f(Mid.X - 1.5f, Mid.Y - 1.5f))),
		CircleBrush(FLinearColor::White, 1.5f, FLinearColor::Transparent, 0.f), ESlateDrawEffect::None, LineCol);

	// Both penalty areas (16.5m x 40.32m), 6-yard boxes (5.5m x 18.32m), penalty spots (11m), arcs & goals
	for (float Side : { -1.f, 1.f })
	{
		const float GX = Side * YSim::PitchHalfX;
		const float BoxX = Side * (YSim::PitchHalfX - 16.5f);
		const float SixX = Side * (YSim::PitchHalfX - 5.5f);
		const float GoalBackX = Side * (YSim::PitchHalfX + 2.2f);

		FSlateDrawElement::MakeLines(Out, LayerId, Geo.ToPaintGeometry(),
			TArray<FVector2D>{ PitchToRadar(GX, -20.16f), PitchToRadar(BoxX, -20.16f), PitchToRadar(BoxX, 20.16f), PitchToRadar(GX, 20.16f) },
			ESlateDrawEffect::None, LineCol, true, 1.15f);
		FSlateDrawElement::MakeLines(Out, LayerId, Geo.ToPaintGeometry(),
			TArray<FVector2D>{ PitchToRadar(GX, -9.16f), PitchToRadar(SixX, -9.16f), PitchToRadar(SixX, 9.16f), PitchToRadar(GX, 9.16f) },
			ESlateDrawEffect::None, LineCol, true, 1.0f);
		// Goal mouth frame outside goal line
		FSlateDrawElement::MakeLines(Out, LayerId, Geo.ToPaintGeometry(),
			TArray<FVector2D>{ PitchToRadar(GX, -YSim::GoalHalfY), PitchToRadar(GoalBackX, -YSim::GoalHalfY), PitchToRadar(GoalBackX, YSim::GoalHalfY), PitchToRadar(GX, YSim::GoalHalfY) },
			ESlateDrawEffect::None, FLinearColor(1.f, 1.f, 1.f, 0.92f), true, 1.4f);

		const FVector2D PenSpot = PitchToRadar(Side * (YSim::PitchHalfX - 11.f), 0.f);
		FSlateDrawElement::MakeBox(Out, LayerId,
			Geo.ToPaintGeometry(FVector2f(2.6f, 2.6f), FSlateLayoutTransform(FVector2f(PenSpot.X - 1.3f, PenSpot.Y - 1.3f))),
			CircleBrush(FLinearColor::White, 1.3f, FLinearColor::Transparent, 0.f), ESlateDrawEffect::None, LineCol);
		const float ArcBase = (Side < 0.f) ? 0.f : PI;
		DrawArc(Out, LayerId, Geo, PenSpot, 9.15f * SX, ArcBase - 0.92f, ArcBase + 0.92f, 14, LineCol, 1.0f);
	}
	// Corner arcs
	const float CR = 1.6f * SX;
	DrawArc(Out, LayerId, Geo, PitchToRadar(-YSim::PitchHalfX, -YSim::PitchHalfY), CR, 0.f, PI * 0.5f, 6, LineCol, 1.0f);
	DrawArc(Out, LayerId, Geo, PitchToRadar(YSim::PitchHalfX, -YSim::PitchHalfY), CR, PI * 0.5f, PI, 6, LineCol, 1.0f);
	DrawArc(Out, LayerId, Geo, PitchToRadar(YSim::PitchHalfX, YSim::PitchHalfY), CR, PI, PI * 1.5f, 6, LineCol, 1.0f);
	DrawArc(Out, LayerId, Geo, PitchToRadar(-YSim::PitchHalfX, YSim::PitchHalfY), CR, PI * 1.5f, PI * 2.f, 6, LineCol, 1.0f);
	++LayerId;

	if (!MatchManagerPtr.IsValid()) return LayerId;
	const AFootballMatchManager* Mgr = MatchManagerPtr.Get();
	const YSim::FSimMatchWorld& World = Mgr->GetSimWorld();
	const FLinearColor HomeCol = Mgr->GetHomeKitColor();
	const FLinearColor AwayCol = Mgr->GetAwayKitColor();

	// Subtle home attack-direction indicator along top center-left/right
	const float DirX = (World.HomeAttackDir > 0) ? (OuterPad + PW * 0.5f + 16.f) : (OuterPad + PW * 0.5f - 16.f);
	const float TipX = DirX + (World.HomeAttackDir > 0 ? 7.f : -7.f);
	FSlateDrawElement::MakeLines(Out, LayerId, Geo.ToPaintGeometry(),
		TArray<FVector2D>{ { DirX, 5.f }, { TipX, 5.f } }, ESlateDrawEffect::None, FYFStyle::Lime(), true, 1.8f);
	FSlateDrawElement::MakeLines(Out, LayerId, Geo.ToPaintGeometry(),
		TArray<FVector2D>{ { TipX - (World.HomeAttackDir > 0 ? 3.f : -3.f), 2.5f }, { TipX, 5.f }, { TipX - (World.HomeAttackDir > 0 ? 3.f : -3.f), 7.5f } },
		ESlateDrawEffect::None, FYFStyle::Lime(), true, 1.5f);

	// 22 players as high-contrast circular markers
	for (int32 i = 0; i < 22; ++i)
	{
		const auto& P = World.Players[i];
		if (P.Unavailable()) continue;
		const FVector2D Pt = PitchToRadar(P.Pos.X, P.Pos.Y);
		const bool bHuman = World.ControlsPlayer() && (i == World.HumanControlledIdx);
		const bool bGK = P.Profile.bIsGK;
		const FLinearColor Fill = (P.Team == 0) ? HomeCol : AwayCol;
		const float Luma = 0.299f * Fill.R + 0.587f * Fill.G + 0.114f * Fill.B;
		const FLinearColor RingCol = bGK ? FYFStyle::Gold() : (Luma > 0.65f ? FYFStyle::Ink() : FLinearColor::White);

		if (bHuman)
		{
			const float HaloD = 16.f;
			FSlateDrawElement::MakeBox(Out, LayerId,
				Geo.ToPaintGeometry(FVector2f(HaloD, HaloD), FSlateLayoutTransform(FVector2f(Pt.X - HaloD * 0.5f, Pt.Y - HaloD * 0.5f))),
				ExactCircleBrush(FLinearColor::White, FYFStyle::Lime(), 1.8f),
				ESlateDrawEffect::None, FYFStyle::WithAlpha(FYFStyle::Lime(), 0.30f));
		}
		const float D = bHuman ? 10.6f : (bGK ? 10.2f : 9.4f);
		FSlateDrawElement::MakeBox(Out, LayerId + 1,
			Geo.ToPaintGeometry(FVector2f(D, D), FSlateLayoutTransform(FVector2f(Pt.X - D * 0.5f, Pt.Y - D * 0.5f))),
			ExactCircleBrush(FLinearColor::White, RingCol, bGK ? 1.8f : 1.0f),
			ESlateDrawEffect::None, Fill);
	}

	// Ball: gold soft halo + crisp white circle with dark outline
	const FVector2D BP = PitchToRadar(World.Ball.Pos.X, World.Ball.Pos.Y);
	const float GlowD = 14.f;
	FSlateDrawElement::MakeBox(Out, LayerId + 2,
		Geo.ToPaintGeometry(FVector2f(GlowD, GlowD), FSlateLayoutTransform(FVector2f(BP.X - GlowD * 0.5f, BP.Y - GlowD * 0.5f))),
		ExactCircleBrush(FLinearColor::White, FLinearColor::Transparent, 0.f),
		ESlateDrawEffect::None, FYFStyle::WithAlpha(FYFStyle::Gold(), 0.48f));
	const float BallD = 7.8f;
	FSlateDrawElement::MakeBox(Out, LayerId + 3,
		Geo.ToPaintGeometry(FVector2f(BallD, BallD), FSlateLayoutTransform(FVector2f(BP.X - BallD * 0.5f, BP.Y - BallD * 0.5f))),
		ExactCircleBrush(FLinearColor::White, FYFStyle::Ink(), 1.2f),
		ESlateDrawEffect::None, FLinearColor::White);

	return LayerId + 4;
}

// ============================================================================
// Matchmaking Overlay
// ============================================================================
TSharedRef<SWidget> YFBuildMatchmakingOverlay(const FYFViewCtx& Ctx)
{
	FYFUIState* St = Ctx.State;
	AFootballMatchManager* Mgr = Ctx.MatchMgr;
	if (!St || !Mgr) return SNullWidget::NullWidget;
	const bool bFound = St->bMatchmakingFound;
	int32 Opponent = 0;
	const FString Ground = Ctx.GI ? Ctx.GI->GroundTitle(Ctx.GI->ResolveMatchVenue(Opponent,Ctx.GI->MatchRequestTicks)) : FString();

	return SNew(SBackgroundBlur)
		.BlurStrength(7.f)
		.Padding(0.f)
		[
			SNew(SBorder)
			.BorderImage(FYFStyle::WhiteBrush())
			.BorderBackgroundColor(FYFStyle::WithAlpha(FYFStyle::NavyDeep(), 0.94f))
			.HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(740.f)
			[
				SNew(SYFNeoBox)
				.FillColor(FYFStyle::NavyDeep()).FillAlpha(0.96f)
				.BorderColor(bFound ? FYFStyle::Lime() : FYFStyle::Violet())
				.ShadowColor(FYFStyle::Violet()).ShadowOffset(FVector2D(6.f, 6.f))
				.CornerRadius(14.f).ContentPadding(FMargin(32.f, 28.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 12.f)
					[
						YFMakePill(bFound ? FString::Printf(TEXT("匹配成功  ·  %s"), *Ground) : FString(TEXT("赛前准备 · 正在确认对手与场地")),
							bFound ? FYFStyle::Lime() : FYFStyle::Violet(),
							bFound ? FYFStyle::Ink() : FLinearColor::White, 11, FYFStyle::Ink())
					]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Fill).Padding(0.f, 8.f)
					[
						bFound
							? StaticCastSharedRef<SWidget>(
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(8.f, 0.f)
								[
									SNew(SVerticalBox)
									+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
									[ MakeCrestOrAbbrBadge(Ctx, Mgr->GetHomeClubCrest(), Mgr->GetHomeClubAbbr(), Mgr->GetHomeKitColor(), 76.f) ]
									+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 8.f, 0.f, 2.f)
									[ SNew(STextBlock).Text(FText::FromString(Mgr->GetHomeClubAbbr())).Font(FYFStyle::NumFont(18, true)).ColorAndOpacity(FYFStyle::Lime()) ]
									+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
									[ SNew(STextBlock).Text(FText::FromString(Mgr->GetHomeClubName())).Font(FYFStyle::Font(13, true)).ColorAndOpacity(FLinearColor::White) ]
									+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 4.f, 0.f, 0.f)
									[ YFMakePill(FString::Printf(TEXT("OVR %d"), Mgr->GetHomeClubOVR()), FYFStyle::NavySoft(), FYFStyle::Lime(), 9, FYFStyle::Lime()) ]
								]
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(24.f, 0.f)
								[
									SNew(SVerticalBox)
									+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
									[ SNew(STextBlock).Text(FText::FromString(TEXT("VS"))).Font(FYFStyle::NumFont(30, true)).ColorAndOpacity(FYFStyle::Gold()) ]
									+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 4.f, 0.f, 0.f)
									[ SNew(STextBlock).Text(FText::FromString(St->bMatchmakingHumanControl ? TEXT("玩家操控") : TEXT("AI 托管"))).Font(FYFStyle::Font(10, true)).ColorAndOpacity(FYFStyle::Lavender()) ]
								]
								+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(8.f, 0.f)
								[
									SNew(SVerticalBox)
									+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
									[ MakeCrestOrAbbrBadge(Ctx, Mgr->GetAwayClubCrest(), Mgr->GetAwayClubAbbr(), Mgr->GetAwayKitColor(), 76.f) ]
									+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 8.f, 0.f, 2.f)
									[ SNew(STextBlock).Text(FText::FromString(Mgr->GetAwayClubAbbr())).Font(FYFStyle::NumFont(18, true)).ColorAndOpacity(FLinearColor::White) ]
									+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
									[ SNew(STextBlock).Text(FText::FromString(Mgr->GetAwayClubName())).Font(FYFStyle::Font(13, true)).ColorAndOpacity(FLinearColor::White) ]
									+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 4.f, 0.f, 0.f)
									[ YFMakePill(FString::Printf(TEXT("OVR %d"), Mgr->GetAwayClubOVR()), FYFStyle::NavySoft(), FLinearColor::White, 9, FYFStyle::Violet()) ]
								])
							: StaticCastSharedRef<SWidget>(
								SNew(SVerticalBox)
								+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
								[ SNew(SYFMatchmakingPulse).Found(false) ]
								+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 8.f, 0.f, 0.f)
								[ SNew(STextBlock).Text(FText::FromString(TEXT("正在检索当前赛程对手与球队状态…"))).Font(FYFStyle::Font(13, true)).ColorAndOpacity(FYFStyle::Lavender()) ])
					]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 18.f, 0.f, 0.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().Padding(6.f, 0.f)
						[
							SNew(SYFNeoButton).Label(TEXT("取消匹配")).Variant(EYFButtonVariant::DarkGhost).MinHeight(38.f).FontSize(11)
							.OnClicked(FOnClicked::CreateLambda([Ctx]()
							{
								Ctx.State->bMatchmakingActive = false;
								Ctx.State->bMatchmakingFound = false;
								Ctx.Refresh();
								return FReply::Handled();
							}))
						]
						+ SHorizontalBox::Slot().AutoWidth().Padding(6.f, 0.f)
						[
							bFound
								? StaticCastSharedRef<SWidget>(
									SNew(SYFNeoButton).Label(TEXT("进入赛前布阵")).HasIcon(true).Icon(EYFIcon::Pitch)
									.Variant(EYFButtonVariant::Lime).MinHeight(38.f).FontSize(12)
									.OnClicked(FOnClicked::CreateLambda([Ctx]()
									{
										Ctx.State->bMatchmakingActive = false;
										Ctx.State->bPreMatchHumanControl = Ctx.State->bMatchmakingHumanControl;
										Ctx.State->SquadDrawer = ESquadDrawerMode::Bench;
										Ctx.State->bSquadEditPositions = false;
										Ctx.State->SquadPopupOwnedIdx = -1;
										Ctx.State->CurrentPage = EYFPage::PreMatchLineup;
										Ctx.Refresh();
										return FReply::Handled();
									})))
								: StaticCastSharedRef<SWidget>(SNullWidget::NullWidget)
						]
					]
				]
			]
		]
	];
}

// ============================================================================
// Full-Screen Pre-Match Lineup Page (Reuses Squad view, NO Locker Room!)
// ============================================================================
TSharedRef<SWidget> YFBuildPreMatchView(const FYFViewCtx& Ctx)
{
	UYFootballGameInstance* GI = Ctx.GI;
	AFootballMatchManager* Mgr = Ctx.MatchMgr;
	FYFUIState* St = Ctx.State;
	if (!GI || !Mgr || !St) return SNullWidget::NullWidget;

	Mgr->PrepareMatchMetadata(GI->ActiveOpponentClubId);

	TSharedRef<SWidget> Header = SNew(SYFNeoBox)
		.FillColor(FYFStyle::NavyDeep()).FillAlpha(0.94f)
		.BorderColor(FYFStyle::Lime()).ShadowColor(FYFStyle::Violet())
		.ShadowOffset(FVector2D(3.f, 3.f)).CornerRadius(10.f)
		.ContentPadding(FMargin(14.f, 8.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 12.f, 0.f)
			[
				SNew(SYFNeoButton).Label(TEXT("返回")).HasIcon(true).Icon(EYFIcon::ArrowLeft)
				.Variant(EYFButtonVariant::DarkGhost).MinHeight(34.f).FontSize(11)
				.OnClicked(FOnClicked::CreateLambda([Ctx]()
				{
					Ctx.State->SquadPopupOwnedIdx = -1;
					Ctx.State->bShowCoachModal = false;
					Ctx.Navigate(Ctx.State->PreMatchReturnPage == EYFPage::PreMatchLineup ? EYFPage::Hub : Ctx.State->PreMatchReturnPage);
					return FReply::Handled();
				}))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 14.f, 0.f)
			[
				YFMakePill(TEXT("赛前布阵 · 仅限首发/替补"), FYFStyle::Violet(), FLinearColor::White, 9, FYFStyle::Lime())
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
				[ SNew(SBox).WidthOverride(6.f).HeightOverride(28.f) [ SNew(SBorder).BorderImage(FYFStyle::WhiteBrush()).BorderBackgroundColor(Mgr->GetHomeKitColor()) ] ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
				[ MakeCrestOrAbbrBadge(Ctx, Mgr->GetHomeClubCrest(), Mgr->GetHomeClubAbbr(), Mgr->GetHomeKitColor(), Mgr->GetHomeClubCrest().IsEmpty() ? 24.f : 30.f) ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
				[ SNew(STextBlock).Text(FText::FromString(Mgr->GetHomeClubAbbr())).Font(FYFStyle::NumFont(16, true)).ColorAndOpacity(FYFStyle::Lime()) ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
				[ SNew(STextBlock).Text(FText::FromString(Mgr->GetHomeClubName())).Font(FYFStyle::Font(12, true)).ColorAndOpacity(FLinearColor::White) ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f)
				[ SNew(STextBlock).Text(FText::FromString(TEXT("VS"))).Font(FYFStyle::NumFont(18, true)).ColorAndOpacity(FYFStyle::Gold()) ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f, 8.f, 0.f)
				[ SNew(STextBlock).Text(FText::FromString(Mgr->GetAwayClubName())).Font(FYFStyle::Font(12, true)).ColorAndOpacity(FLinearColor::White) ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
				[ SNew(STextBlock).Text(FText::FromString(Mgr->GetAwayClubAbbr())).Font(FYFStyle::NumFont(16, true)).ColorAndOpacity(FYFStyle::Lavender()) ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
				[ MakeCrestOrAbbrBadge(Ctx, Mgr->GetAwayClubCrest(), Mgr->GetAwayClubAbbr(), Mgr->GetAwayKitColor(), Mgr->GetAwayClubCrest().IsEmpty() ? 24.f : 30.f) ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[ SNew(SBox).WidthOverride(6.f).HeightOverride(28.f) [ SNew(SBorder).BorderImage(FYFStyle::WhiteBrush()).BorderBackgroundColor(Mgr->GetAwayKitColor()) ] ]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(SYFNeoButton).Label(FString::Printf(TEXT("难度:%s"), *FootballHelpers::DifficultyToCN(GI->SelectedDifficulty)))
				.Variant(EYFButtonVariant::DarkGhost).MinHeight(32.f).FontSize(10).ContentPadding(FMargin(8.f, 4.f))
				.OnClicked(FOnClicked::CreateLambda([Ctx]()
				{
					const int32 Next = ((int32)Ctx.GI->SelectedDifficulty + 1) % 7;
					Ctx.GI->SelectedDifficulty = (EAIDifficulty)Next;
					Ctx.Refresh();
					return FReply::Handled();
				}))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(SYFNeoButton).Label(St->bShootoutIfDraw ? TEXT("加时后点球") : St->bExtraTimeIfDraw ? TEXT("10分 · 平局加时") : TEXT("10分 · 可平局"))
                .Variant(EYFButtonVariant::DarkGhost).MinHeight(32.f).FontSize(10).ContentPadding(FMargin(8.f,4.f))
                .OnClicked(FOnClicked::CreateLambda([Ctx]()
                {
                    const bool Decider=Ctx.State->bExtraTimeIfDraw && !Ctx.State->bShootoutIfDraw;
                    Ctx.State->bExtraTimeIfDraw=!Ctx.State->bShootoutIfDraw;
                    Ctx.State->bShootoutIfDraw=Decider;
                    Ctx.Refresh();
					return FReply::Handled();
				}))
			]
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
            [
                SNew(SYFNeoButton)
                .Visibility(St->bExtraTimeIfDraw ? EVisibility::Visible : EVisibility::Collapsed)
                .Label(St->bExtraTimeSubstitution ? TEXT("加时 +1人 +1次") : TEXT("共用5人3次"))
                .Variant(St->bExtraTimeSubstitution ? EYFButtonVariant::Violet : EYFButtonVariant::DarkGhost)
                .MinHeight(32.f).FontSize(10).ContentPadding(FMargin(6.f,4.f))
                .OnClicked(FOnClicked::CreateLambda([Ctx]()
                {
                    Ctx.State->bExtraTimeSubstitution=!Ctx.State->bExtraTimeSubstitution;
                    Ctx.Refresh();
                    return FReply::Handled();
                }))
            ]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
			[
				SNew(SYFNeoButton).Label(St->bPreMatchHumanControl ? TEXT("玩家操控") : TEXT("AI 托管"))
				.Variant(St->bPreMatchHumanControl ? EYFButtonVariant::Violet : EYFButtonVariant::Cream).MinHeight(32.f).FontSize(10).ContentPadding(FMargin(8.f, 4.f))
				.OnClicked(FOnClicked::CreateLambda([Ctx]()
				{
					Ctx.State->bPreMatchHumanControl = !Ctx.State->bPreMatchHumanControl;
					Ctx.Refresh();
					return FReply::Handled();
				}))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SYFNeoButton).Label(TEXT("开始比赛")).Enabled(GI && (!GI->PendingEventId.IsEmpty() || GI->IsMatchDayToday())).HasIcon(true).Icon(EYFIcon::Play)
				.Variant(EYFButtonVariant::Lime).MinWidth(116.f).MinHeight(38.f).FontSize(13)
				.OnClicked(FOnClicked::CreateLambda([Ctx]()
				{
					Ctx.State->SquadPopupOwnedIdx = -1;
					Ctx.State->bShowCoachModal = false;
					Ctx.State->bSquadEditPositions = false;
					Ctx.State->PauseSubTab = EPauseSubTab::Menu;
					Ctx.State->bPauseConfirmForfeit = false;
					Ctx.State->bShowHalfTimeSquad = false;
					Ctx.State->SettlementTab = EMatchSettlementTab::Overview;
					Ctx.State->SelectedRatingStatIdx = -1;
					Ctx.State->SelectedSubBenchOwnedIdx = -1;
					Ctx.State->CurrentPage = EYFPage::Hub;
					if (Ctx.MatchMgr) Ctx.MatchMgr->StartLiveMatch(Ctx.State->bPreMatchHumanControl, Ctx.State->bExtraTimeIfDraw, Ctx.State->bShootoutIfDraw, Ctx.State->bExtraTimeSubstitution);
					Ctx.Refresh();
					return FReply::Handled();
				}))
			]
		];

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f) [ Header ]
		+ SVerticalBox::Slot().FillHeight(1.f) [ YFBuildSquadViewEx(Ctx, true) ];
}

// ============================================================================
// In-Match / Half-Time Live Squad & Substitution Panel (XI <-> Bench, Max 5!)
// ============================================================================
TSharedRef<SWidget> YFBuildInMatchSquadPanel(const FYFViewCtx& Ctx, bool bHalfTimeContext)
{
	UYFootballGameInstance* GI = Ctx.GI;
	AFootballMatchManager* Mgr = Ctx.MatchMgr;
	FYFUIState* St = Ctx.State;
	if (!GI || !Mgr || !St) return SNullWidget::NullWidget;

	YSim::FSimMatchWorld W = Mgr->GetSimWorld();
	int32 UnusedGlobalMVP = -1, UnusedHomeMVP = -1;
	W.RecomputeRatingsAndMVP(UnusedGlobalMVP, UnusedHomeMVP);
	const int32 SubsUsed = W.HomeSubsUsed;
	const int32 PendingCount = (int32)W.PendingHomeSubs.size();
	const int32 RemainingSubs = FMath::Max(0, W.SubstitutionLimit() - SubsUsed - PendingCount);
	const auto& SlotOwned = Mgr->GetLiveSlotOwnedIdx();
	const auto& BenchOwned = Mgr->GetLiveBenchOwnedIdx();
	const auto& SubbedOutOwned = Mgr->GetLiveSubbedOutOwnedIdx();

	// Bench column (NO Locker Room!)
	TSharedRef<SVerticalBox> BenchList = SNew(SVerticalBox);
	for (int32 OwnedIdx : BenchOwned)
	{
		if (!GI->OwnedPlayers.IsValidIndex(OwnedIdx)) continue;
		const auto& Card = GI->OwnedPlayers[OwnedIdx];
		const bool bPendingIn = Mgr->IsOwnedIdxPendingIn(OwnedIdx);
		const bool bSelected = (St->SelectedSubBenchOwnedIdx == OwnedIdx);
		const FSlateBrush* Brush = Ctx.GetCardBrush(Card.CardFile);
		FVector2f UVMin, UVMax;
		YFGetCardPortraitUV(Card.LeagueCN, UVMin, UVMax);

		BenchList->AddSlot().AutoHeight().Padding(0.f, 3.f)
		[
			SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f)
			.OnClicked(FOnClicked::CreateLambda([Ctx, OwnedIdx, bPendingIn]()
			{
				if (bPendingIn) { Ctx.Toast(TEXT("该替补已在待换名单中")); return FReply::Handled(); }
				Ctx.State->SelectedSubBenchOwnedIdx = (Ctx.State->SelectedSubBenchOwnedIdx == OwnedIdx) ? -1 : OwnedIdx;
				Ctx.Refresh();
				return FReply::Handled();
			}))
			[
				SNew(SYFNeoBox)
				.FillColor(bSelected ? FYFStyle::Lime() : (bPendingIn ? FYFStyle::VioletSoft() : FYFStyle::SurfaceWhite()))
				.FillAlpha(0.96f)
				.BorderColor(bSelected ? FYFStyle::Navy() : (bPendingIn ? FYFStyle::Violet() : FYFStyle::Ink()))
				.ShadowOffset(FVector2D(2.f, 2.f)).CornerRadius(7.f)
				.ContentPadding(FMargin(8.f, 6.f)).UseBlur(false)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
					[ YFMakePortraitRect(Brush, 36.f, 40.f, UVMin, UVMax) ]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[ SNew(STextBlock).Text(FText::FromString(ShortMatchName(Card.NameCN))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Navy()) ]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
							[ SNew(STextBlock).Text(FText::FromString(YFTactics::PosShortCN(Card.Pos))).Font(FYFStyle::Font(9, true)).ColorAndOpacity(FYFStyle::Muted()) ]
							+ SHorizontalBox::Slot().AutoWidth()
							[ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("OVR %d"), Card.OVR))).Font(FYFStyle::NumFont(9, true)).ColorAndOpacity(FYFStyle::Violet()) ]
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						bPendingIn
							? YFMakePill(TEXT("待上↑"), FYFStyle::Violet(), FLinearColor::White, 8, FYFStyle::Ink())
							: (bSelected ? YFMakePill(TEXT("已选"), FYFStyle::Navy(), FYFStyle::Lime(), 8, FYFStyle::Navy())
								: StaticCastSharedRef<SWidget>(SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%.0f%%"), Card.Energy))).Font(FYFStyle::NumFont(9, true)).ColorAndOpacity(FYFStyle::Ok())))
					]
				]
			]
		];
	}
	if (SubbedOutOwned.Num() > 0)
	{
		BenchList->AddSlot().AutoHeight().Padding(0.f, 10.f, 0.f, 4.f)
		[ SNew(STextBlock).Text(FText::FromString(TEXT("已换下（不可重新登场）"))).Font(FYFStyle::Font(9, true)).ColorAndOpacity(FYFStyle::Danger()) ];
		for (int32 OutIdx : SubbedOutOwned)
		{
			if (!GI->OwnedPlayers.IsValidIndex(OutIdx)) continue;
			BenchList->AddSlot().AutoHeight().Padding(0.f, 2.f)
			[
				SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(6.f)).BorderBackgroundColor(FYFStyle::WithAlpha(FYFStyle::Ink(), 0.08f)).Padding(FMargin(8.f, 4.f))
				[ SNew(STextBlock).Text(FText::FromString(ShortMatchName(GI->OwnedPlayers[OutIdx].NameCN) + TEXT(" · 已下场"))).Font(FYFStyle::Font(9)).ColorAndOpacity(FYFStyle::Muted()) ]
			];
		}
	}

	// On-field 11 players list (click to sub selected bench player IN, or cancel queued sub!)
	TSharedRef<SVerticalBox> PitchList = SNew(SVerticalBox);
	for (int32 s = 0; s < 11; ++s)
	{
		const auto& SP = W.Players[s];
		const bool bQueued = Mgr->IsSlotPendingSub(s);
		const FString PendingInName = bQueued ? Mgr->GetPendingInNameForSlot(s) : FString();
		const int32 OwnedIdx = SlotOwned.IsValidIndex(s) ? SlotOwned[s] : -1;
		const FSlateBrush* Brush = (GI->OwnedPlayers.IsValidIndex(OwnedIdx))
			? (Ctx.GetCardBrush(GI->OwnedPlayers[OwnedIdx].CardFile))
			: nullptr;
		int32 Yellow = 0, Red = 0;
		float LiveRating = 6.2f;
		if (SP.StatIdx >= 0 && SP.StatIdx < (int32)W.PlayerStats.size())
		{
			const auto& PS = W.PlayerStats[SP.StatIdx];
			Yellow = PS.YellowCards;
			Red = PS.RedCards;
			LiveRating = PS.RatingBreakdown.Rating;
		}
		const bool bCanDrop = (!SP.bSentOff && St->SelectedSubBenchOwnedIdx >= 0);

		PitchList->AddSlot().AutoHeight().Padding(0.f, 2.5f)
		[
			SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f)
			.OnClicked(FOnClicked::CreateLambda([Ctx, s, bQueued, SP]()
			{
				if (SP.bSentOff)
				{
					Ctx.Toast(TEXT("被罚下球员无法替换"), true);
					return FReply::Handled();
				}
				if (Ctx.State->SelectedSubBenchOwnedIdx >= 0)
				{
					FString Err;
					if (Ctx.MatchMgr->QueueHomeSub(s, Ctx.State->SelectedSubBenchOwnedIdx, Err))
					{
						Ctx.State->SelectedSubBenchOwnedIdx = -1;
						Ctx.Toast(TEXT("已预约换人，将在下次死球自动生效"));
					}
					else
					{
						Ctx.Toast(Err, true);
					}
					Ctx.Refresh();
					return FReply::Handled();
				}
				if (bQueued)
				{
					Ctx.MatchMgr->CancelHomeSub(s);
					Ctx.Toast(TEXT("已取消该位置预约换人"));
					Ctx.Refresh();
					return FReply::Handled();
				}
				return FReply::Handled();
			}))
			[
				SNew(SYFNeoBox)
				.FillColor(SP.bSentOff ? FYFStyle::DangerSoft() : (bQueued ? FYFStyle::VioletSoft() : (bCanDrop ? FYFStyle::OkSoft() : FYFStyle::SurfaceWhite())))
				.FillAlpha(0.95f)
				.BorderColor(SP.bSentOff ? FYFStyle::Danger() : (bQueued ? FYFStyle::Violet() : (bCanDrop ? FYFStyle::Ok() : FYFStyle::Navy())))
				.ShadowOffset(FVector2D(2.f, 2.f)).CornerRadius(7.f)
				.ContentPadding(FMargin(10.f, 5.f)).UseBlur(false)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
					[
						SNew(SBox).WidthOverride(36.f).HAlign(HAlign_Center)
						[ YFMakePill(UTF8_TO_TCHAR(SP.Profile.Pos.c_str()), FYFStyle::Navy(), FYFStyle::Lime(), 8, FYFStyle::Navy()) ]
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
							[ SNew(STextBlock).Text(FText::FromString(ShortMatchName(UTF8_TO_TCHAR(SP.Profile.Name.c_str())))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Navy()) ]
							+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)
							[ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("OVR %d"), SP.Profile.OVR))).Font(FYFStyle::NumFont(9, true)).ColorAndOpacity(FYFStyle::Muted()) ]
							+ SHorizontalBox::Slot().AutoWidth().Padding(2.f, 0.f)
							[ Yellow > 0 ? StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(8.f).HeightOverride(11.f)[ SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(2.f)).BorderBackgroundColor(FYFStyle::Gold()) ]) : StaticCastSharedRef<SWidget>(SNullWidget::NullWidget) ]
							+ SHorizontalBox::Slot().AutoWidth().Padding(2.f, 0.f)
							[ Red > 0 ? StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(8.f).HeightOverride(11.f)[ SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(2.f)).BorderBackgroundColor(FYFStyle::Danger()) ]) : StaticCastSharedRef<SWidget>(SNullWidget::NullWidget) ]
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f, 0.f, 0.f)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
							[ SNew(SBox).WidthOverride(150.f) [ SNew(SYFStatBar).Value(SP.Stamina / 100.f).Height(5.f).FillColor(StaminaTint(SP.Stamina)) ] ]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
							[ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("体力 %.0f%%"), SP.Stamina))).Font(FYFStyle::Font(8, true)).ColorAndOpacity(FYFStyle::Muted()) ]
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
					[
						SP.bSentOff
							? YFMakePill(TEXT("红牌罚下"), FYFStyle::Danger(), FLinearColor::White, 8, FYFStyle::Ink())
                            : (SP.Care.Outside() && !bQueued && !bCanDrop)
                                ? YFMakePill(TEXT("场边评估"), FYFStyle::Navy(), FLinearColor::White, 8, FYFStyle::Ink())
							: (bQueued
								? YFMakePill(FString::Printf(TEXT("待换↓ %s (点取消)"), *ShortMatchName(PendingInName)), FYFStyle::Violet(), FLinearColor::White, 8, FYFStyle::Ink())
								: (bCanDrop
									? YFMakePill(TEXT("点击替换↑"), FYFStyle::Lime(), FYFStyle::Ink(), 8, FYFStyle::Navy())
									: YFMakePill(FString::Printf(TEXT("%.1f"), LiveRating), FYFStyle::NavySoft(), FYFStyle::Lime(), 9, FYFStyle::Navy())))
					]
				]
			]
		];
	}

	// Quick tactics adjustments (synced immediately into SimWorld!)
	auto MakeTacticRow = [&](const FString& Name, int32* ValPtr) -> TSharedRef<SWidget>
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[ SNew(SBox).WidthOverride(38.f) [ SNew(STextBlock).Text(FText::FromString(Name)).Font(FYFStyle::Font(10, true)).ColorAndOpacity(FYFStyle::Navy()) ] ]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.f, 0.f)
			[
				SNew(SYFNeoButton).Label(TEXT("-")).MinWidth(24.f).MinHeight(24.f).FontSize(10).ShadowOffset(1.f).ContentPadding(FMargin(1.f))
				.OnClicked(FOnClicked::CreateLambda([Ctx, ValPtr]()
				{
					*ValPtr = FMath::Clamp(*ValPtr - 5, 10, 95);
					if (Ctx.MatchMgr) Ctx.MatchMgr->ApplyLiveTactics();
					Ctx.Refresh();
					return FReply::Handled();
				}))
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(4.f, 0.f)
			[ SNew(SYFStatBar).Value(*ValPtr / 100.f).Height(7.f).FillColor(FYFStyle::Violet()) ]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(3.f, 0.f)
			[ SNew(SBox).WidthOverride(22.f).HAlign(HAlign_Center) [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%d"), *ValPtr))).Font(FYFStyle::NumFont(10, true)).ColorAndOpacity(FYFStyle::Navy()) ] ]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.f, 0.f)
			[
				SNew(SYFNeoButton).Label(TEXT("+")).MinWidth(24.f).MinHeight(24.f).FontSize(10).ShadowOffset(1.f).ContentPadding(FMargin(1.f))
				.OnClicked(FOnClicked::CreateLambda([Ctx, ValPtr]()
				{
					*ValPtr = FMath::Clamp(*ValPtr + 5, 10, 95);
					if (Ctx.MatchMgr) Ctx.MatchMgr->ApplyLiveTactics();
					Ctx.Refresh();
					return FReply::Handled();
				}))
			];
	};

    const FString HintBanner = FString::Printf(TEXT("已换 %d/%d  ·  待换 %d  ·  剩余 %d  ·  窗口已用 %d/%d  ·  %s"),
        SubsUsed,W.SubstitutionLimit(),PendingCount,RemainingSubs,W.Ref.Windows[0],W.WindowLimit(),
        bHalfTimeContext?TEXT("休息时换人不占窗口"):W.WindowAvailable(0)?TEXT("下次死球时生效"):TEXT("本节窗口已用完"));

	TSharedRef<SWidget> PendingQueueWidget = SNullWidget::NullWidget;
	if (PendingCount == 0)
	{
		PendingQueueWidget = SNew(SBorder)
			.BorderImage(CircleBrush(FYFStyle::WithAlpha(FYFStyle::Navy(), 0.05f), 8.f, FYFStyle::WithAlpha(FYFStyle::Navy(), 0.16f), 1.f))
			.Padding(FMargin(10.f, 12.f)).VAlign(VAlign_Center).HAlign(HAlign_Center)
			[
				SNew(STextBlock)
				.Text(FText::FromString(TEXT("暂无预约换人\n点击左侧替补 → 再点首发\n将在下次死球黑屏生效")))
				.Font(FYFStyle::Font(9, true)).ColorAndOpacity(FYFStyle::Muted())
				.Justification(ETextJustify::Center).AutoWrapText(true)
			];
	}
	else
	{
		TSharedRef<SVerticalBox> QList = SNew(SVerticalBox);
		for (const auto& Sub : W.PendingHomeSubs)
		{
			const FString OutName = ShortMatchName(UTF8_TO_TCHAR(Sub.OutName.c_str()));
			const FString InName = ShortMatchName(UTF8_TO_TCHAR(Sub.InProfile.Name.c_str()));
			const int32 CancelSlot = Sub.SlotIdx;
			QList->AddSlot().AutoHeight().Padding(0.f, 2.5f)
			[
				SNew(SBorder)
				.BorderImage(CircleBrush(FYFStyle::VioletSoft(), 7.f, FYFStyle::Violet(), 1.2f))
				.Padding(FMargin(8.f, 5.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)
					[ SNew(SYFVectorIcon).Icon(EYFIcon::ArrowDown).Color(FYFStyle::Danger()).Size(12.f) ]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(FText::FromString(FString::Printf(TEXT("%s → %s"), *OutName, *InName)))
						.Font(FYFStyle::Font(9, true)).ColorAndOpacity(FYFStyle::Navy())
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SYFNeoButton).Label(TEXT("取消")).MinWidth(40.f).MinHeight(22.f).FontSize(8).ShadowOffset(1.f).ContentPadding(FMargin(5.f, 1.f))
						.Variant(EYFButtonVariant::Danger)
						.OnClicked(FOnClicked::CreateLambda([Ctx, CancelSlot]()
						{
							if (Ctx.MatchMgr) Ctx.MatchMgr->CancelHomeSub(CancelSlot);
							Ctx.Refresh();
							return FReply::Handled();
						}))
					]
				]
			];
		}
		PendingQueueWidget = SNew(SScrollBox) + SScrollBox::Slot() [ QList ];
	}

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				YFMakePill(HintBanner, FYFStyle::Navy(), FYFStyle::Lime(), 10, FYFStyle::Violet())
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
			[
				YFMakePill(TEXT("更衣室已锁定"), FYFStyle::DangerSoft(), FYFStyle::Danger(), 9, FYFStyle::Danger())
			]
		]
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SNew(SHorizontalBox)
			// Left: Bench
			+ SHorizontalBox::Slot().FillWidth(0.30f).Padding(0.f, 0.f, 10.f, 0.f)
			[
				SNew(SYFNeoBox).FillColor(FYFStyle::BgCream()).FillAlpha(0.95f).BorderColor(FYFStyle::Navy()).ShadowOffset(FVector2D(3.f, 3.f)).ContentPadding(FMargin(10.f)).UseBlur(false)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
					[ SNew(STextBlock).Text(FText::FromString(TEXT("替补席（先点选替补再点首发）"))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Navy()) ]
					+ SVerticalBox::Slot().FillHeight(1.f)
					[ SNew(SScrollBox) + SScrollBox::Slot() [ BenchList ] ]
				]
			]
			// Center: On-field 11
			+ SHorizontalBox::Slot().FillWidth(0.46f).Padding(0.f, 0.f, 10.f, 0.f)
			[
				SNew(SYFNeoBox).FillColor(FYFStyle::BgCream()).FillAlpha(0.95f).BorderColor(FYFStyle::Violet()).ShadowOffset(FVector2D(3.f, 3.f)).ContentPadding(FMargin(10.f)).UseBlur(false)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
					[ SNew(STextBlock).Text(FText::FromString(TEXT("场上首发 11 人"))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Navy()) ]
					+ SVerticalBox::Slot().FillHeight(1.f)
					[ SNew(SScrollBox) + SScrollBox::Slot() [ PitchList ] ]
				]
			]
			// Right: Live Tactics
			+ SHorizontalBox::Slot().FillWidth(0.24f)
			[
				SNew(SYFNeoBox).FillColor(FYFStyle::BgCream()).FillAlpha(0.95f).BorderColor(FYFStyle::Navy()).ShadowOffset(FVector2D(3.f, 3.f)).ContentPadding(FMargin(12.f)).UseBlur(false)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
					[ SNew(STextBlock).Text(FText::FromString(TEXT("临场战术与阵型"))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Navy()) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
					[
						SNew(SYFNeoButton).Label(TEXT("阵型: ") + FootballHelpers::FormationToCN(Mgr->GetLiveFormation()))
						.Variant(EYFButtonVariant::Navy).MinHeight(32.f).FontSize(10)
						.OnClicked(FOnClicked::CreateLambda([Ctx]()
						{
							const int32 Next = (int32(Ctx.MatchMgr->GetLiveFormation()) + 1) % 9;
                            Ctx.MatchMgr->SetLiveFormation(EFormationPreset(Next));
                            Ctx.Refresh();
							return FReply::Handled();
						}))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f) [ MakeTacticRow(TEXT("心态"), &Mgr->GetLiveTactics().Mentality) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f) [ MakeTacticRow(TEXT("逼抢"), &Mgr->GetLiveTactics().Pressing) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f) [ MakeTacticRow(TEXT("节奏"), &Mgr->GetLiveTactics().Tempo) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f) [ MakeTacticRow(TEXT("宽度"), &Mgr->GetLiveTactics().Width) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 14.f, 0.f, 6.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[ SNew(STextBlock).Text(FText::FromString(TEXT("待执行换人队列"))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Navy()) ]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[ YFMakePill(FString::Printf(TEXT("%d / %d"), PendingCount, RemainingSubs + PendingCount), PendingCount > 0 ? FYFStyle::Violet() : FYFStyle::NavySoft(), PendingCount > 0 ? FLinearColor::White : FYFStyle::Lavender(), 8, FYFStyle::Ink()) ]
					]
					+ SVerticalBox::Slot().FillHeight(1.f)
					[ PendingQueueWidget ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)
					[ SNew(STextBlock).Text(FText::FromString(TEXT("死球阶段（界外/角球/任意球/进球后）自动淡入黑屏完成换人。"))).Font(FYFStyle::Font(8)).ColorAndOpacity(FYFStyle::Muted()).AutoWrapText(true) ]
				]
			]
		];
}

// ============================================================================
// Pause Menu Overlay (Screenshot 2 layout + Neo-Brutalist Project Style)
// ============================================================================
TSharedRef<SWidget> YFBuildPauseOverlay(const FYFViewCtx& Ctx)
{
	UYFootballGameInstance* GI = Ctx.GI;
	AFootballMatchManager* Mgr = Ctx.MatchMgr;
	FYFUIState* St = Ctx.State;
	if (!GI || !Mgr || !St) return SNullWidget::NullWidget;

	YSim::FSimMatchWorld W = Mgr->GetSimWorld();
	int32 UnusedGlobalMVP = -1, UnusedHomeMVP = -1;
	W.RecomputeRatingsAndMVP(UnusedGlobalMVP, UnusedHomeMVP);
	const int32 SubsUsed = W.HomeSubsUsed;
	const int32 PendingCount = (int32)W.PendingHomeSubs.size();

	// Top header matching Screenshot 2's balanced crest / score+clock / crest composition
	TSharedRef<SWidget> Header = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[ MakeCrestOrAbbrBadge(Ctx, Mgr->GetHomeClubCrest(), Mgr->GetHomeClubAbbr(), Mgr->GetHomeKitColor(), 66.f) ]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 6.f, 0.f, 0.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
				[ YFMakePill(Mgr->GetHomeClubAbbr(), Mgr->GetHomeKitColor(), (0.299f * Mgr->GetHomeKitColor().R + 0.587f * Mgr->GetHomeKitColor().G + 0.114f * Mgr->GetHomeKitColor().B) > 0.55f ? FYFStyle::Ink() : FLinearColor::White, 9, FYFStyle::Ink()) ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[ SNew(STextBlock).Text(FText::FromString(Mgr->GetHomeClubName())).Font(FYFStyle::Font(14, true)).ColorAndOpacity(FLinearColor::White) ]
			]
		]
		+ SHorizontalBox::Slot().AutoWidth().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(30.f, 0.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[ SNew(STextBlock).Text(FText::FromString(FormatClockMMSS(W))).Font(FYFStyle::NumFont(16, true)).ColorAndOpacity(FYFStyle::Lime()) ]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 2.f)
			[ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%d - %d"), W.HomeGoals, W.AwayGoals))).Font(FYFStyle::NumFont(36, true)).ColorAndOpacity(FLinearColor::White) ]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[ YFMakePill(PeriodTitle(W.Half) + TEXT(" · 已暂停"), FYFStyle::Violet(), FLinearColor::White, 9, FYFStyle::Lime()) ]
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[ MakeCrestOrAbbrBadge(Ctx, Mgr->GetAwayClubCrest(), Mgr->GetAwayClubAbbr(), Mgr->GetAwayKitColor(), 66.f) ]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 6.f, 0.f, 0.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
				[ YFMakePill(Mgr->GetAwayClubAbbr(), Mgr->GetAwayKitColor(), (0.299f * Mgr->GetAwayKitColor().R + 0.587f * Mgr->GetAwayKitColor().G + 0.114f * Mgr->GetAwayKitColor().B) > 0.55f ? FYFStyle::Ink() : FLinearColor::White, 9, FYFStyle::Ink()) ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[ SNew(STextBlock).Text(FText::FromString(Mgr->GetAwayClubName())).Font(FYFStyle::Font(14, true)).ColorAndOpacity(FLinearColor::White) ]
			]
		];

	auto MakeBigCard = [&](const FString& Title, const FString& Sub, EYFIcon Icon, const FLinearColor& Accent, EPauseSubTab TargetTab) -> TSharedRef<SWidget>
	{
		return SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f)
			.OnClicked(FOnClicked::CreateLambda([Ctx, TargetTab]()
			{
				Ctx.State->PauseSubTab = TargetTab;
				Ctx.State->bPauseConfirmForfeit = false;
				Ctx.Refresh();
				return FReply::Handled();
			}))
			[
				SNew(SYFNeoBox)
				.FillColor(FYFStyle::BgCream()).FillAlpha(0.95f)
				.BorderColor(FYFStyle::Navy()).ShadowColor(Accent)
				.BorderWidth(2.2f).ShadowOffset(FVector2D(5.f, 5.f)).CornerRadius(12.f)
				.ContentPadding(FMargin(22.f, 22.f)).UseBlur(false)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 16.f, 0.f)
					[
						SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(10.f)).BorderBackgroundColor(FYFStyle::NavyDeep()).Padding(FMargin(12.f))
						[ SNew(SYFVectorIcon).Icon(Icon).Color(Accent == FYFStyle::Violet() ? FYFStyle::Lime() : Accent).Size(28.f) ]
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[ SNew(STextBlock).Text(FText::FromString(Title)).Font(FYFStyle::Font(17, true)).ColorAndOpacity(FYFStyle::Navy()) ]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
						[ SNew(STextBlock).Text(FText::FromString(Sub)).Font(FYFStyle::Font(10, true)).ColorAndOpacity(FYFStyle::Muted()) ]
					]
				]
			];
	};

	TSharedRef<SWidget> CenterBody = SNullWidget::NullWidget;
	if (St->PauseSubTab == EPauseSubTab::Menu)
	{
		CenterBody = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0,0,0,12)
            [
                SNew(SYFNeoButton).Label(W.Config.bHumanControlsHome ? TEXT("玩家操控   /   切换至 AI 托管") : TEXT("AI 托管   /   切换至玩家操控"))
                .Variant(EYFButtonVariant::Lime).MinHeight(36.f).FontSize(12)
                .OnClicked(FOnClicked::CreateLambda([Ctx]() {
                    if (Ctx.MatchMgr) Ctx.MatchMgr->ToggleControlModeInMatch();
                    Ctx.Refresh();
                    return FReply::Handled();
                }))
            ]
            + SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 14.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 8.f, 0.f)
				[ MakeBigCard(TEXT("球队阵容"), FString::Printf(TEXT("已换 %d/%d · 待换 %d · 战术调整"), SubsUsed, W.SubstitutionLimit(), PendingCount), EYFIcon::Pitch, FYFStyle::Lime(), EPauseSubTab::Squad) ]
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(4.f, 0.f)
				[ MakeBigCard(TEXT("指令表"), TEXT("键盘 / 手柄操作指南"), EYFIcon::Search, FYFStyle::Violet(), EPauseSubTab::Controls) ]
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(8.f, 0.f, 0.f, 0.f)
				[ MakeBigCard(TEXT("视角与模式"), FString::Printf(TEXT("%s · %s"), *CameraModeNameCN(Mgr->GetCameraMode()), W.Config.bHumanControlsHome ? TEXT("玩家操控") : TEXT("AI 托管")), EYFIcon::Orbit, FYFStyle::Gold(), EPauseSubTab::Camera) ]
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 8.f, 0.f)
				[ MakeBigCard(TEXT("比赛设置"), FString::Printf(TEXT("难度 %s · 雷达与提示开关"), *FootballHelpers::DifficultyToCN((EAIDifficulty)W.Config.DifficultyTier)), EYFIcon::Settings, FYFStyle::Violet(), EPauseSubTab::Settings) ]
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(4.f, 0.f)
				[ MakeBigCard(TEXT("实时数据"), FString::Printf(TEXT("控球 %.0f%% · 射门 %d:%d"), W.GetHomePossessionPct(), W.HomeShots, W.AwayShots), EYFIcon::Finance, FYFStyle::Lime(), EPauseSubTab::Stats) ]
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(8.f, 0.f, 0.f, 0.f)
				[ SNew(SSpacer) ]
			];
	}
	else
	{
		TSharedRef<SWidget> SubContent = SNullWidget::NullWidget;
		FString SubTitle;
		if (St->PauseSubTab == EPauseSubTab::Squad)
		{
			SubTitle = TEXT("球队阵容与临场换人");
			SubContent = YFBuildInMatchSquadPanel(Ctx, false);
		}
		else if (St->PauseSubTab == EPauseSubTab::Controls)
		{
			SubTitle = TEXT("指令表（键盘 / 手柄）");
			TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
			const TPair<FString, FString> Keys[] = {
				{ TEXT("WASD / 方向键 / 左摇杆"), TEXT("点按碎步，长按带球，托管中可直接接管") },
				{ TEXT("Shift / RT"), TEXT("冲刺跑动") },
				{ TEXT("J / 手柄 A"), TEXT("蓄力短传 / 手抛球，无球贴抢") },
				{ TEXT("K / 手柄 Y"), TEXT("蓄力直塞，无球铲球") },
				{ TEXT("L / 空格 / 手柄 X"), TEXT("蓄力射门（松开起脚）") },
				{ TEXT("I / 手柄 B"), TEXT("蓄力长传 / 解围，松开出球") },
				{ TEXT("E / RB"), TEXT("触发花式动作") },
				{ TEXT("Q / LB"), TEXT("切换当前控制球员") },
				{ TEXT("C  /  1 – 5"), TEXT("循环或直选镜头，暂停后可跟踪任一在场球员") },
				{ TEXT("Tab"), TEXT("实时切换 玩家操控 / AI 托管") },
				{ TEXT("Esc / P"), TEXT("暂停 / 返回比赛") },
			};
			for (const auto& K : Keys)
			{
				Rows->AddSlot().AutoHeight().Padding(0.f, 3.5f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[ SNew(SBox).WidthOverride(190.f) [ YFMakePill(K.Key, FYFStyle::NavyDeep(), FYFStyle::Lime(), 10, FYFStyle::Navy()) ] ]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(12.f, 0.f, 0.f, 0.f)
					[ SNew(STextBlock).Text(FText::FromString(K.Value)).Font(FYFStyle::Font(12, true)).ColorAndOpacity(FYFStyle::Navy()) ]
				];
			}
			SubContent = SNew(SYFNeoBox).FillColor(FYFStyle::BgCream()).FillAlpha(0.95f).ContentPadding(FMargin(20.f)).UseBlur(false)
				[ SNew(SScrollBox) + SScrollBox::Slot() [ Rows ] ];
		}
		else if (St->PauseSubTab == EPauseSubTab::Camera)
		{
			SubTitle = TEXT("视角与操控模式");
			TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
			Box->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
			[ SNew(STextBlock).Text(FText::FromString(TEXT("选择比赛镜头视角"))).Font(FYFStyle::Font(12, true)).ColorAndOpacity(FYFStyle::Navy()) ];
			TSharedRef<SHorizontalBox> CamRow = SNew(SHorizontalBox);
			for (int32 m = 0; m < 5; ++m)
			{
				CamRow->AddSlot().FillWidth(1.f).Padding(3.f, 0.f)
				[
					SNew(SYFNeoButton).Label(CameraModeNameCN(m)).Active(Mgr->GetCameraMode() == m).MinHeight(44.f).FontSize(11)
					.OnClicked(FOnClicked::CreateLambda([Ctx, m]() { Ctx.MatchMgr->SetCameraMode(m); Ctx.Refresh(); return FReply::Handled(); }))
				];
			}
			Box->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f) [ CamRow ];
            const auto RefRow=SNew(SHorizontalBox);
            for (int32 Mode=28; Mode<=31; ++Mode)
                RefRow->AddSlot().FillWidth(1.f).Padding(3.f,0.f)
                [
                    SNew(SYFNeoButton).Label(CameraModeNameCN(Mode)).Active(Mgr->GetCameraMode()==Mode).MinHeight(36.f).FontSize(11)
                    .OnClicked(FOnClicked::CreateLambda([Ctx,Mode]() {
                        Ctx.MatchMgr->SetCameraMode(Mode); Ctx.Refresh(); return FReply::Handled();
                    }))
                ];
            RefRow->AddSlot().FillWidth(1.f).Padding(3.f,0.f)
            [
                SNew(SYFNeoButton).Label(!Mgr->ShowReplays()?TEXT("回放  关"):Mgr->KeyReplaysOnly()?TEXT("回放  关键"):TEXT("回放  全部"))
                .Active(Mgr->ShowReplays()).MinHeight(36.f).FontSize(11)
                .OnClicked(FOnClicked::CreateLambda([Ctx]() {
                    Ctx.MatchMgr->CycleReplayMode(); Ctx.Refresh(); return FReply::Handled();
                }))
            ];
            Box->AddSlot().AutoHeight().Padding(0.f,0.f,0.f,12.f)[RefRow];
            Box->AddSlot().AutoHeight().Padding(0,0,0,6)
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot().FillWidth(1.f).Padding(0,0,4,0)
                [
                    SNew(SYFNeoButton).Label(TEXT("跟球员  ·  换下后回转播")).Active(!Mgr->IsTrackingSlot()).MinHeight(32.f).FontSize(10)
                    .OnClicked(FOnClicked::CreateLambda([Ctx](){
                        Ctx.MatchMgr->SetTrackSlot(false); Ctx.Refresh(); return FReply::Handled();
                    }))
                ]
                + SHorizontalBox::Slot().FillWidth(1.f).Padding(4,0,0,0)
                [
                    SNew(SYFNeoButton).Label(TEXT("跟位置  ·  继续跟接替者")).Active(Mgr->IsTrackingSlot()).MinHeight(32.f).FontSize(10)
                    .OnClicked(FOnClicked::CreateLambda([Ctx](){
                        Ctx.MatchMgr->SetTrackSlot(true); Ctx.Refresh(); return FReply::Handled();
                    }))
                ]
            ];
            for (int Row=0; Row<6; ++Row)
            {
                const int Team=Row/3;
                auto Names=SNew(SHorizontalBox);
                Names->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,8,0)
                [ SNew(STextBlock).Text(FText::FromString(Team?TEXT("对方"):TEXT("我方"))).Font(FYFStyle::Font(10,true)).ColorAndOpacity(FYFStyle::Navy()) ];
                for (int Col=0;Col<4;++Col)
                {
                    const int Slot=(Row%3)*4+Col;
                    const int I=11*Team+Slot;
                    if (Slot>=11 || W.Players[I].bSentOff) { Names->AddSlot().FillWidth(1)[ SNew(SSpacer) ]; continue; }
                    const auto& Athlete=W.Players[I].Profile;
                    const FString Name=FString::Printf(TEXT("%s  %s"),UTF8_TO_TCHAR(Athlete.Pos.c_str()),*ShortMatchName(UTF8_TO_TCHAR(Athlete.Name.c_str())));
                    Names->AddSlot().FillWidth(1).Padding(3,1)
                    [
                        SNew(SYFNeoButton).Label(Name).MinHeight(34.f).FontSize(10).Active(Mgr->GetCameraMode()==5+I)
                        .OnClicked(FOnClicked::CreateLambda([Ctx,I](){
                            Ctx.MatchMgr->SetCameraMode(5+I); Ctx.Refresh(); return FReply::Handled();
                        }))
                    ];
                }
                Box->AddSlot().AutoHeight().Padding(0,0,0,Row%3==2?10:2)[ Names ];
            }
			Box->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
			[ SNew(STextBlock).Text(FText::FromString(TEXT("操控模式"))).Font(FYFStyle::Font(12, true)).ColorAndOpacity(FYFStyle::Navy()) ];
			Box->AddSlot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 10.f, 0.f)
				[
					SNew(SYFNeoButton).Label(TEXT("玩家操控")).Active(W.Config.bHumanControlsHome).MinWidth(180.f).MinHeight(44.f).FontSize(12)
					.OnClicked(FOnClicked::CreateLambda([Ctx]() { if (!Ctx.MatchMgr->GetSimWorld().Config.bHumanControlsHome) Ctx.MatchMgr->ToggleControlModeInMatch(); Ctx.Refresh(); return FReply::Handled(); }))
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SYFNeoButton).Label(TEXT("AI 托管（随时接管）")).Active(!W.Config.bHumanControlsHome).MinWidth(180.f).MinHeight(44.f).FontSize(12)
					.OnClicked(FOnClicked::CreateLambda([Ctx]() { if (Ctx.MatchMgr->GetSimWorld().Config.bHumanControlsHome) Ctx.MatchMgr->ToggleControlModeInMatch(); Ctx.Refresh(); return FReply::Handled(); }))
				]
			];
			SubContent = SNew(SYFNeoBox).FillColor(FYFStyle::BgCream()).FillAlpha(0.95f).ContentPadding(FMargin(18.f)).UseBlur(false) [ SNew(SScrollBox) + SScrollBox::Slot()[ Box ] ];
		}
		else if (St->PauseSubTab == EPauseSubTab::Settings)
		{
			SubTitle = TEXT("比赛设置");
			TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
			Box->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
			[ SNew(STextBlock).Text(FText::FromString(TEXT("AI 难度档位（实时生效）"))).Font(FYFStyle::Font(12, true)).ColorAndOpacity(FYFStyle::Navy()) ];
			TSharedRef<SHorizontalBox> DiffRow = SNew(SHorizontalBox);
			for (int32 d = 0; d < 7; ++d)
			{
				DiffRow->AddSlot().FillWidth(1.f).Padding(3.f, 0.f)
				[
					SNew(SYFNeoButton).Label(FootballHelpers::DifficultyToCN((EAIDifficulty)d))
					.Active(W.Config.DifficultyTier == d).MinHeight(40.f).FontSize(11)
					.OnClicked(FOnClicked::CreateLambda([Ctx, d]() { Ctx.MatchMgr->SetMatchDifficulty((EAIDifficulty)d); Ctx.Refresh(); return FReply::Handled(); }))
				];
			}
			Box->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 20.f) [ DiffRow ];
			Box->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
			[ SNew(STextBlock).Text(FText::FromString(TEXT("比赛内 HUD 显示"))).Font(FYFStyle::Font(12, true)).ColorAndOpacity(FYFStyle::Navy()) ];
			Box->AddSlot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SYFNeoButton).Label(St->bShowMatchRadar ? TEXT("雷达图：显示") : TEXT("雷达图：隐藏"))
					.Active(St->bShowMatchRadar).MinWidth(160.f).MinHeight(40.f).FontSize(11)
					.OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->bShowMatchRadar = !Ctx.State->bShowMatchRadar; Ctx.Refresh(); return FReply::Handled(); }))
				]
			];
			SubContent = SNew(SYFNeoBox).FillColor(FYFStyle::BgCream()).FillAlpha(0.95f).ContentPadding(FMargin(18.f)).UseBlur(false) [ SNew(SScrollBox) + SScrollBox::Slot()[ Box ] ];
		}
		else // Stats
		{
			SubTitle = TEXT("实时技术统计");
			SubContent = SNew(SYFNeoBox).FillColor(FYFStyle::BgCream()).FillAlpha(0.95f).ContentPadding(FMargin(14.f)).UseBlur(false)
				[
					SNew(SScrollBox) + SScrollBox::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(FMargin(6.f, 8.f))
					[ BuildTeamStatsComparisonWidget(W, Mgr->GetHomeClubAbbr(), Mgr->GetAwayClubAbbr(), Mgr->GetHomeKitColor(), Mgr->GetAwayKitColor()) ]
				];
		}

		CenterBody = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 10.f, 0.f)
				[
					SNew(SYFNeoButton).Label(TEXT("返回暂停菜单")).HasIcon(true).Icon(EYFIcon::ArrowLeft)
					.Variant(EYFButtonVariant::Cream).MinHeight(34.f).FontSize(11)
					.OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->PauseSubTab = EPauseSubTab::Menu; Ctx.State->SelectedSubBenchOwnedIdx = -1; Ctx.Refresh(); return FReply::Handled(); }))
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[ SNew(STextBlock).Text(FText::FromString(SubTitle)).Font(FYFStyle::Font(16, true)).ColorAndOpacity(FYFStyle::Lime()) ]
			]
			+ SVerticalBox::Slot().FillHeight(1.f) [ SubContent ];
	}

	// Bottom bar matching Screenshot 2 (Left Resume, Center Forfeit with inline confirm, Right ESC hint)
	TSharedRef<SWidget> BottomBar = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SYFNeoButton).Label(TEXT("返回比赛")).HasIcon(true).Icon(EYFIcon::Play)
			.Variant(EYFButtonVariant::Lime).MinWidth(150.f).MinHeight(42.f).FontSize(13)
			.OnClicked(FOnClicked::CreateLambda([Ctx]()
			{
				Ctx.State->PauseSubTab = EPauseSubTab::Menu;
				Ctx.State->bPauseConfirmForfeit = false;
				Ctx.State->SelectedSubBenchOwnedIdx = -1;
				if (Ctx.MatchMgr) Ctx.MatchMgr->SetPaused(false);
				Ctx.Refresh();
				return FReply::Handled();
			}))
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			St->bPauseConfirmForfeit
				? StaticCastSharedRef<SWidget>(
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f)
					[
						SNew(SYFNeoButton).Label(Ctx.MatchMgr && Ctx.MatchMgr->IsTrainingSandbox() ? TEXT("返回训练中心（不记战绩）") : TEXT("确认弃赛 · 判负 0 : 3"))
						.Variant(EYFButtonVariant::Danger).MinHeight(40.f).FontSize(11)
						.OnClicked(FOnClicked::CreateLambda([Ctx]()
						{
							Ctx.State->bPauseConfirmForfeit = false;
							Ctx.State->PauseSubTab = EPauseSubTab::Menu;
							const bool bWasTrain = Ctx.MatchMgr && Ctx.MatchMgr->IsTrainingSandbox();
							if (Ctx.MatchMgr) Ctx.MatchMgr->ForfeitMatch();
							if (bWasTrain) Ctx.Navigate(EYFPage::Training);
							else Ctx.Refresh();
							return FReply::Handled();
						}))
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f)
					[
						SNew(SYFNeoButton).Label(TEXT("取消")).Variant(EYFButtonVariant::Cream).MinHeight(40.f).FontSize(11)
						.OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->bPauseConfirmForfeit = false; Ctx.Refresh(); return FReply::Handled(); }))
					])
				: StaticCastSharedRef<SWidget>(
					SNew(SYFNeoButton).Label(TEXT("放弃比赛")).Variant(EYFButtonVariant::Danger).MinWidth(148.f).MinHeight(40.f).FontSize(12)
					.OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->bPauseConfirmForfeit = true; Ctx.Refresh(); return FReply::Handled(); })))
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			YFMakePill(TEXT("ESC / P 继续"), FYFStyle::NavySoft(), FYFStyle::Lavender(), 10, FYFStyle::Violet())
		];

	return SNew(SBackgroundBlur)
		.BlurStrength(5.f)
		.Padding(0.f)
		[
			SNew(SBorder)
			.BorderImage(FYFStyle::WhiteBrush())
			.BorderBackgroundColor(FYFStyle::WithAlpha(FYFStyle::NavyDeep(), 0.78f))
			.Padding(FMargin(44.f, 28.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 20.f) [ Header ]
				+ SVerticalBox::Slot().FillHeight(1.f).VAlign(St->PauseSubTab == EPauseSubTab::Menu ? VAlign_Center : VAlign_Fill) [ CenterBody ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 18.f, 0.f, 0.f) [ BottomBar ]
			]
		];
}

// ============================================================================
// Half-Time & Full-Time Settlement Overlay (doc: 赛后结算统计口径说明.md)
// ============================================================================
static TSharedRef<SWidget> YFShootoutOrder(const FYFViewCtx& Ctx, const YSim::FSimMatchWorld& W)
{
    // Keep buttons still as ranks change so a second click cannot select a different athlete.
    const auto Players=W.ShootoutQueue(0,false), Queue=W.ShootoutQueue(0);
    const int32 Picked=int32(W.Shootout.Selections.size());
    const int32 Eligible=int32(std::find(Queue.begin(),Queue.end(),-1)-Queue.begin());
    auto Grid=SNew(SUniformGridPanel).SlotPadding(FMargin(3.f));
    const TWeakObjectPtr<AFootballMatchManager> Manager=Ctx.MatchMgr;
    for(int32 I=0;I<Eligible;++I)
    {
        const auto& P=W.Players[Players[I]];
        const int32 Id=P.Profile.Id;
        const int32 Rank=1+int32(std::find(Queue.begin(),Queue.end(),P.Index)-Queue.begin());
        const FString Name=UTF8_TO_TCHAR(P.Profile.Name.c_str());
        const FString Line=FString::Printf(TEXT("%02d   %s   %s  射术 %.0f   力量 %.0f   体能 %.0f"),
            Rank,*Name.Left(18),P.Profile.bHasPenaltySpec?TEXT("点球专长"):P.Profile.bIsGK?TEXT("门将"):TEXT(""),
            P.Profile.Finishing,P.Profile.ShotPower,P.Stamina);
        Grid->AddSlot(I%2,I/2)
        [
            SNew(SYFNeoButton).Label(Line).MinHeight(33.f).ShadowOffset(1.f).FontSize(11)
            .ContentPadding(FMargin(6.f,3.f))
            .Variant(Rank<=Picked?EYFButtonVariant::Violet:EYFButtonVariant::Cream)
            .OnClicked(FOnClicked::CreateLambda([Ctx,Manager,Id]()
            {
                if (Manager.IsValid() && Manager->SelectShootoutTaker(Id)) Ctx.Refresh();
                return FReply::Handled();
            }))
        ];
    }
    return SNew(SScrollBox)
        + SScrollBox::Slot().Padding(4.f,0.f,4.f,6.f)
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
            [
                SNew(STextBlock).Text(FText::FromString(FString::Printf(
                    TEXT("按主罚顺序点选，再点取消。已选 %d / %d 人，其余按射术、点球专长、力量和体能推荐，门将靠后。"),
                    Picked,Eligible))).Font(FYFStyle::Font(11,true)).AutoWrapText(true).ColorAndOpacity(FYFStyle::Navy())
            ]
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f,0.f)
            [
                SNew(STextBlock).Font(FYFStyle::Font(12,true)).ColorAndOpacity(FYFStyle::Violet())
                .Text_Lambda([Manager]()
                {
                    if (!Manager.IsValid()) return FText::GetEmpty();
                    return FText::FromString(FString::Printf(TEXT("%d 秒后开罚"),
                        (Manager->GetSimWorld().IntervalTicks+59)/60));
                })
            ]
            + SHorizontalBox::Slot().AutoWidth()
            [
                SNew(SYFNeoButton).Label(TEXT("恢复推荐")).MinHeight(32.f).FontSize(11).Enabled(Picked>0)
                .OnClicked(FOnClicked::CreateLambda([Ctx,Manager]()
                {
                    if (Manager.IsValid() && Manager->SelectShootoutTaker(-1)) Ctx.Refresh();
                    return FReply::Handled();
                }))
            ]
        ]
        + SScrollBox::Slot() [ Grid ];
}

TSharedRef<SWidget> YFBuildMatchSettlementOverlay(const FYFViewCtx& Ctx, bool bHalfTime)
{
	UYFootballGameInstance* GI = Ctx.GI;
	AFootballMatchManager* Mgr = Ctx.MatchMgr;
	FYFUIState* St = Ctx.State;
	if (!GI || !Mgr || !St) return SNullWidget::NullWidget;

	// If user clicked "中场阵容调整" on Half-Time screen, show interactive XI <-> Bench sub panel!
	if (bHalfTime && St->bShowHalfTimeSquad && !Mgr->GetSimWorld().ShootoutDue())
	{
		return SNew(SBackgroundBlur)
			.BlurStrength(7.f)
			.Padding(0.f)
			[
				SNew(SBorder)
				.BorderImage(FYFStyle::WhiteBrush())
				.BorderBackgroundColor(FYFStyle::WithAlpha(FYFStyle::NavyDeep(), 0.90f))
				.Padding(FMargin(36.f, 24.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 12.f, 0.f)
						[
							SNew(SYFNeoButton).Label(TEXT("返回中场统计")).HasIcon(true).Icon(EYFIcon::ArrowLeft)
							.Variant(EYFButtonVariant::Cream).MinHeight(36.f).FontSize(11)
							.OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->bShowHalfTimeSquad = false; Ctx.State->SelectedSubBenchOwnedIdx = -1; Ctx.Refresh(); return FReply::Handled(); }))
						]
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[ SNew(STextBlock).Text_Lambda([Weak=TWeakObjectPtr<AFootballMatchManager>(Mgr)](){
                            if (!Weak.IsValid()) return FText::GetEmpty();
                            const auto& G=Weak->GetSimWorld();
                            return FText::FromString(G.Half==1?FString::Printf(TEXT("阵容与换人  ·  %d 秒后自动开球"),(G.IntervalTicks+59)/60):FString(TEXT("阵容与换人")));
                        }).Font(FYFStyle::Font(17, true)).ColorAndOpacity(FYFStyle::Lime()) ]
						+ SHorizontalBox::Slot().AutoWidth()
						[
							SNew(SYFNeoButton).Label(Mgr->GetSimWorld().Half==1?TEXT("立即开始下半场"):Mgr->GetSimWorld().ShootoutDue()?TEXT("进入点球决胜"):TEXT("立即继续")).HasIcon(true).Icon(EYFIcon::Play)
							.Variant(EYFButtonVariant::Lime).MinHeight(38.f).FontSize(12)
							.OnClicked(FOnClicked::CreateLambda([Ctx]()
							{
								Ctx.State->bShowHalfTimeSquad = false;
								Ctx.State->SelectedSubBenchOwnedIdx = -1;
								if (Ctx.MatchMgr) Ctx.MatchMgr->ResumeSecondHalfWithFade();
								Ctx.Refresh();
								return FReply::Handled();
							}))
						]
					]
					+ SVerticalBox::Slot().FillHeight(1.f) [ YFBuildInMatchSquadPanel(Ctx, true) ]
				]
			];
	}

	// Recompute V2 Ratings + Dual MVP cleanly before rendering
	YSim::FSimMatchWorld WorldCopy = Mgr->GetSimWorld();
	int32 GlobalMVPId = -1;
	int32 HomeMVPId = -1;
	int32 GlobalEntry = -1;
	WorldCopy.RecomputeRatingsAndMVP(GlobalMVPId, HomeMVPId, &GlobalEntry);
	    const bool Ordering=bHalfTime && WorldCopy.ShootoutDue() && WorldCopy.Config.bOfferShootoutOrder;
    const bool ShowFinance=!bHalfTime && !WorldCopy.Ref.Abandoned && !Mgr->IsEventFixture() && !Mgr->IsTrainingSandbox();
    if (!ShowFinance && St->SettlementTab == EMatchSettlementTab::Finance)
	{
		St->SettlementTab = EMatchSettlementTab::Overview;
	}

	const FString HomeAbbr = Mgr->GetHomeClubAbbr();
	const FString AwayAbbr = Mgr->GetAwayClubAbbr();
	const FLinearColor HomeCol = Mgr->GetHomeKitColor();
	const FLinearColor AwayCol = Mgr->GetAwayKitColor();

	const auto* GlobalMVP = GlobalEntry >= 0 ? &WorldCopy.PlayerStats[GlobalEntry] : nullptr;

    // Scoreband header
	TSharedRef<SWidget> ScoreBand = SNew(SYFNeoBox)
		.FillColor(FYFStyle::NavyDeep()).FillAlpha(0.95f)
		.BorderColor(FYFStyle::Lime()).ShadowColor(FYFStyle::Violet())
		.ShadowOffset(FVector2D(3.f, 3.f)).CornerRadius(10.f)
		.ContentPadding(FMargin(20.f, 12.f)).UseBlur(false)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).HAlign(HAlign_Right)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
					[ SNew(STextBlock).Text(FText::FromString(Mgr->GetHomeClubName())).Font(FYFStyle::Font(15, true)).ColorAndOpacity(FLinearColor::White) ]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
					[ SNew(STextBlock).Text(FText::FromString(HomeAbbr)).Font(FYFStyle::NumFont(11, true)).ColorAndOpacity(FYFStyle::Lime()) ]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[ MakeCrestOrAbbrBadge(Ctx, Mgr->GetHomeClubCrest(), HomeAbbr, HomeCol, 48.f) ]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(26.f, 0.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
				[ YFMakePill(bHalfTime ? (WorldCopy.ShootoutDue()?TEXT("加时战平 · 准备点球"):WorldCopy.Half==1?TEXT("中场休息"):WorldCopy.Half==2?TEXT("常规时间战平 · 准备加时"):TEXT("加时赛中场")) : (WorldCopy.Ref.Abandoned?TEXT("不足七人 · 比赛中止"):WorldCopy.Shootout.Started?TEXT("点球决胜"):WorldCopy.Half==4?TEXT("加时赛结束"):TEXT("全场结束")), bHalfTime ? FYFStyle::Violet() : FYFStyle::Lime(), bHalfTime ? FLinearColor::White : FYFStyle::Ink(), 10, FYFStyle::Ink()) ]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 4.f, 0.f, 2.f)
				[ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%d  -  %d"), WorldCopy.HomeGoals, WorldCopy.AwayGoals))).Font(FYFStyle::NumFont(34, true)).ColorAndOpacity(FLinearColor::White) ]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
				[ SNew(STextBlock).Text_Lambda([Weak=TWeakObjectPtr<AFootballMatchManager>(Mgr)](){
                    if (!Weak.IsValid()) return FText::GetEmpty();
                    const auto& Game=Weak->GetSimWorld();
                    if (Game.Shootout.Started)
                        return FText::FromString(FString::Printf(TEXT("点球  %d – %d   ·   %s胜出"),
                            Game.Shootout.Series.Goals[0],Game.Shootout.Series.Goals[1],
                            Game.Shootout.Series.Winner==0?TEXT("我方"):TEXT("对方")));
                    const auto Clock=FormatClockMMSS(Game);
                    if (Game.Phase!=YSim::EMatchPhase::HalfTime) return FText::FromString(Clock);
                    return FText::FromString(Clock + (Game.IntervalTicks>0 ?
                        (Game.Half==1 ? FString::Printf(TEXT("   ·   %d 秒后自动开球"),(Game.IntervalTicks+59)/60) : FString(TEXT("   ·   可继续比赛"))) :
                        FString(TEXT("   ·   可继续比赛"))));
                }).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Lavender()) ]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).HAlign(HAlign_Left)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[ MakeCrestOrAbbrBadge(Ctx, Mgr->GetAwayClubCrest(), AwayAbbr, AwayCol, 48.f) ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f, 0.f, 0.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)
					[ SNew(STextBlock).Text(FText::FromString(Mgr->GetAwayClubName())).Font(FYFStyle::Font(15, true)).ColorAndOpacity(FLinearColor::White) ]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)
					[ SNew(STextBlock).Text(FText::FromString(AwayAbbr)).Font(FYFStyle::NumFont(11, true)).ColorAndOpacity(FYFStyle::Lavender()) ]
				]
			]
		];

	// Tab buttons
	auto MakeTabBtn = [&](const FString& Label, EMatchSettlementTab Tab) -> TSharedRef<SWidget>
	{
		return SNew(SYFNeoButton).Label(Label).Active(St->SettlementTab == Tab).MinHeight(34.f).FontSize(11).ContentPadding(FMargin(14.f, 5.f))
			.OnClicked(FOnClicked::CreateLambda([Ctx, Tab]() { Ctx.State->SettlementTab = Tab; Ctx.Refresh(); return FReply::Handled(); }));
	};

	TSharedRef<SHorizontalBox> TabBar = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f) [ MakeTabBtn(Ordering?TEXT("主罚顺序"):TEXT("总览"), EMatchSettlementTab::Overview) ]
		+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f) [ MakeTabBtn(TEXT("数据对比"), EMatchSettlementTab::Stats) ]
		+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f) [ MakeTabBtn(TEXT("关键事件（精选）"), EMatchSettlementTab::Events) ]
		+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f) [ MakeTabBtn(TEXT("球员评分"), EMatchSettlementTab::Ratings) ];
	if (ShowFinance)
	{
		TabBar->AddSlot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f) [ MakeTabBtn(TEXT("本场财务"), EMatchSettlementTab::Finance) ];
	}

	// Tab Content
	TSharedRef<SWidget> TabBody = SNullWidget::NullWidget;
    if (Ordering && St->SettlementTab==EMatchSettlementTab::Overview)
        TabBody=YFShootoutOrder(Ctx,WorldCopy);
	else if (St->SettlementTab == EMatchSettlementTab::Overview)
	{
		auto MakeKPI = [&](const FString& K, const FString& V, const FString& Sub) -> TSharedRef<SWidget>
		{
			return SNew(SYFNeoBox).FillColor(FYFStyle::SurfaceWhite()).FillAlpha(0.96f).BorderColor(FYFStyle::Navy()).ShadowOffset(FVector2D(3.f, 3.f)).ContentPadding(FMargin(14.f, 12.f)).UseBlur(false)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(FText::FromString(K)).Font(FYFStyle::Font(10, true)).ColorAndOpacity(FYFStyle::Muted()) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 2.f) [ SNew(STextBlock).Text(FText::FromString(V)).Font(FYFStyle::NumFont(20, true)).ColorAndOpacity(FYFStyle::Navy()) ]
					+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(FText::FromString(Sub)).Font(FYFStyle::Font(9)).ColorAndOpacity(FYFStyle::Violet()) ]
				];
		};

		const auto& H = WorldCopy.TeamStats[0];
		const auto& A = WorldCopy.TeamStats[1];
		TSharedRef<SWidget> MvpCard = SNew(SYFNeoBox).FillColor(FYFStyle::NavyDeep()).FillAlpha(0.95f).BorderColor(FYFStyle::Gold()).ShadowColor(FYFStyle::Violet()).ShadowOffset(FVector2D(4.f, 4.f)).ContentPadding(FMargin(18.f, 14.f)).UseBlur(false)
			[
				GlobalMVP
					? StaticCastSharedRef<SWidget>(
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 14.f, 0.f)
						[
							SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(10.f)).BorderBackgroundColor(RatingColor(GlobalMVP->RatingBreakdown.Rating)).Padding(FMargin(14.f, 8.f))
							[ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%.1f"), GlobalMVP->RatingBreakdown.Rating))).Font(FYFStyle::NumFont(26, true)).ColorAndOpacity(FYFStyle::Ink()) ]
						]
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f) [ YFMakePill(TEXT("MVP · 全场最佳"), FYFStyle::Gold(), FYFStyle::Ink(), 9, FYFStyle::Ink()) ]
								+ SHorizontalBox::Slot().AutoWidth() [ YFMakePill(GlobalMVP->Team == 0 ? HomeAbbr : AwayAbbr, GlobalMVP->Team == 0 ? HomeCol : AwayCol, FLinearColor::White, 9, FYFStyle::Ink()) ]
							]
							+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 5.f, 0.f, 2.f)
							[ SNew(STextBlock).Text(FText::FromString(UTF8_TO_TCHAR(GlobalMVP->Name.c_str()))).Font(FYFStyle::Font(18, true)).ColorAndOpacity(FLinearColor::White) ]
							+ SVerticalBox::Slot().AutoHeight()
							[
								SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%s · 出场 %d' · 进球 %d · 助攻 %d · 射正 %d · 扑救 %d · 抢断 %d"),
									UTF8_TO_TCHAR(GlobalMVP->Pos.c_str()), GlobalMVP->Minutes, GlobalMVP->Goals, GlobalMVP->Assists, GlobalMVP->ShotsOnTarget, GlobalMVP->Saves, GlobalMVP->Tackles)))
								.Font(FYFStyle::Font(10)).ColorAndOpacity(FYFStyle::Lavender())
							]
						])
					: StaticCastSharedRef<SWidget>(SNew(STextBlock).Text(FText::FromString(TEXT("暂无 MVP 评分数据"))).Font(FYFStyle::Font(12)).ColorAndOpacity(FYFStyle::Lavender()))
			];

		// Compact highlight timeline + quick side-by-side summary so Overview feels rich & balanced
		TSharedRef<SVerticalBox> KeyEvBox = SNew(SVerticalBox);
		int32 ShownEv = 0;
        if (WorldCopy.Shootout.Started)
        {
            KeyEvBox->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0.f,4.f)
            [ SNew(SKickSequence).Manager(TWeakObjectPtr<AFootballMatchManager>(Mgr)) ];
            for (auto It=WorldCopy.Timeline.rbegin();It!=WorldCopy.Timeline.rend();++It)
            {
                if (It->Type!="TIE_KICK") continue;
                KeyEvBox->AddSlot().AutoHeight().Padding(0.f,3.f)
                [ SNew(STextBlock).Text(FText::FromString(UTF8_TO_TCHAR(It->Commentary.c_str())))
                    .Font(FYFStyle::Font(10,true)).ColorAndOpacity(FYFStyle::Navy()).AutoWrapText(true) ];
                break;
            }
            ShownEv=4;
        }
		for (const auto& E : WorldCopy.Timeline)
		{
			if (E.Type != "GOAL" && E.Type != "CARD" && E.Type != "SUB" && E.Type != "PENALTY") continue;
			if (ShownEv >= 4) break;
			++ShownEv;
			FString Tag = TEXT("进球");
			FLinearColor TagBg = FYFStyle::Lime(), TagFg = FYFStyle::Ink();
			FString Desc;
			if (E.Type == "GOAL")
			{
				Desc = FString::Printf(TEXT("%s (%d-%d)"), *ShortMatchName(UTF8_TO_TCHAR(E.PlayerName.c_str())), E.HomeScore, E.AwayScore);
			}
			else if (E.Type == "CARD")
			{
				Tag = (E.CardType == "RED" || E.CardType == "YELLOW_RED") ? TEXT("红牌") : TEXT("黄牌");
				TagBg = (E.CardType == "RED" || E.CardType == "YELLOW_RED") ? FYFStyle::Danger() : FYFStyle::Gold();
				TagFg = (E.CardType == "RED" || E.CardType == "YELLOW_RED") ? FLinearColor::White : FYFStyle::Ink();
				Desc = ShortMatchName(UTF8_TO_TCHAR(E.PlayerName.c_str()));
			}
			else if (E.Type == "SUB")
			{
				Tag = TEXT("换人"); TagBg = FYFStyle::OkSoft(); TagFg = FYFStyle::Ok();
				Desc = FString::Printf(TEXT("%s → %s"), *ShortMatchName(UTF8_TO_TCHAR(E.AssistName.c_str())), *ShortMatchName(UTF8_TO_TCHAR(E.PlayerName.c_str())));
			}
			else
			{
				Tag = TEXT("点球"); TagBg = FYFStyle::Violet(); TagFg = FLinearColor::White;
				Desc = ShortMatchName(UTF8_TO_TCHAR(E.PlayerName.c_str()));
			}
			KeyEvBox->AddSlot().AutoHeight().Padding(0.f, 2.5f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
				[ SNew(SBox).WidthOverride(51.f) [ SNew(STextBlock).Text(FText::FromString(EventMinute(E.Minute,E.AddedSeconds))).Font(FYFStyle::NumFont(10, true)).ColorAndOpacity(FYFStyle::Violet()) ] ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
				[ YFMakePill(Tag, TagBg, TagFg, 8, FYFStyle::Ink()) ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
				[ SNew(SBox).WidthOverride(4.f).HeightOverride(12.f) [ SNew(SBorder).BorderImage(FYFStyle::WhiteBrush()).BorderBackgroundColor(E.Team == 0 ? HomeCol : AwayCol) ] ]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[ SNew(STextBlock).Text(FText::FromString(Desc)).Font(FYFStyle::Font(10, true)).ColorAndOpacity(FYFStyle::Navy()) ]
			];
		}
		if (ShownEv == 0)
		{
			KeyEvBox->AddSlot().AutoHeight().Padding(0.f, 12.f)
			[ SNew(STextBlock).Text(FText::FromString(TEXT("暂无进球或红黄牌关键事件"))).Font(FYFStyle::Font(10)).ColorAndOpacity(FYFStyle::Muted()) ];
		}

		TSharedRef<SWidget> BottomSummary = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.56f).Padding(0.f, 0.f, 7.f, 0.f)
			[
				SNew(SYFNeoBox).FillColor(FYFStyle::SurfaceWhite()).FillAlpha(0.96f).BorderColor(FYFStyle::Navy()).ShadowColor(FYFStyle::Violet()).ShadowOffset(FVector2D(3.f, 3.f)).CornerRadius(10.f).ContentPadding(FMargin(14.f, 12.f)).UseBlur(false)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[ SNew(STextBlock).Text(FText::FromString(TEXT("关键时刻摘要"))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Navy()) ]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("共 %d 条事件"), (int32)WorldCopy.Timeline.size()))).Font(FYFStyle::Font(9, true)).ColorAndOpacity(FYFStyle::Muted()) ]
					]
					+ SVerticalBox::Slot().AutoHeight() [ KeyEvBox ]
				]
			]
			+ SHorizontalBox::Slot().FillWidth(0.44f).Padding(7.f, 0.f, 0.f, 0.f)
			[
				SNew(SYFNeoBox).FillColor(FYFStyle::SurfaceWhite()).FillAlpha(0.96f).BorderColor(FYFStyle::Navy()).ShadowColor(FYFStyle::Navy()).ShadowOffset(FVector2D(3.f, 3.f)).CornerRadius(10.f).ContentPadding(FMargin(14.f, 12.f)).UseBlur(false)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
					[ SNew(STextBlock).Text(FText::FromString(TEXT("攻防速览"))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Navy()) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f)
					[ SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f) [ SNew(STextBlock).Text(FText::FromString(TEXT("抢断"))).Font(FYFStyle::Font(10)).ColorAndOpacity(FYFStyle::Muted()) ]
						+ SHorizontalBox::Slot().AutoWidth() [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%d : %d"), H.Tackles, A.Tackles))).Font(FYFStyle::NumFont(11, true)).ColorAndOpacity(FYFStyle::Navy()) ] ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f)
					[ SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f) [ SNew(STextBlock).Text(FText::FromString(TEXT("拦截"))).Font(FYFStyle::Font(10)).ColorAndOpacity(FYFStyle::Muted()) ]
						+ SHorizontalBox::Slot().AutoWidth() [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%d : %d"), H.Interceptions, A.Interceptions))).Font(FYFStyle::NumFont(11, true)).ColorAndOpacity(FYFStyle::Navy()) ] ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f)
					[ SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f) [ SNew(STextBlock).Text(FText::FromString(TEXT("角球"))).Font(FYFStyle::Font(10)).ColorAndOpacity(FYFStyle::Muted()) ]
						+ SHorizontalBox::Slot().AutoWidth() [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%d : %d"), H.Corners, A.Corners))).Font(FYFStyle::NumFont(11, true)).ColorAndOpacity(FYFStyle::Navy()) ] ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f)
					[ SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f) [ SNew(STextBlock).Text(FText::FromString(TEXT("犯规 / 黄牌"))).Font(FYFStyle::Font(10)).ColorAndOpacity(FYFStyle::Muted()) ]
						+ SHorizontalBox::Slot().AutoWidth() [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%d:%d  /  %d:%d"), H.Fouls, A.Fouls, H.YellowCards, A.YellowCards))).Font(FYFStyle::NumFont(11, true)).ColorAndOpacity(FYFStyle::Navy()) ] ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
					[ YFMakePill(FString::Printf(TEXT("本场已换人 %d / %d"), WorldCopy.HomeSubsUsed, WorldCopy.SubstitutionLimit()), FYFStyle::VioletSoft(), FYFStyle::Navy(), 9, FYFStyle::Violet()) ]
				]
			];

		TabBody = SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(980.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 6.f, 0.f) [ MakeKPI(TEXT("控球率"), FString::Printf(TEXT("%.1f%% : %.1f%%"), WorldCopy.GetHomePossessionPct(), WorldCopy.GetAwayPossessionPct()), TEXT("按实时控球秒数折算")) ]
						+ SHorizontalBox::Slot().FillWidth(1.f).Padding(6.f, 0.f) [ MakeKPI(TEXT("射门数"), FString::Printf(TEXT("%d : %d"), H.Shots, A.Shots), FString::Printf(TEXT("射正 %d : %d"), H.ShotsOnTarget, A.ShotsOnTarget)) ]
						+ SHorizontalBox::Slot().FillWidth(1.f).Padding(6.f, 0.f) [ MakeKPI(TEXT("预期进球 xG"), FString::Printf(TEXT("%.2f : %.2f"), H.XG, A.XG), TEXT("射门前机会估算，不含决胜点球")) ]
						+ SHorizontalBox::Slot().FillWidth(1.f).Padding(6.f, 0.f, 0.f, 0.f) [ MakeKPI(TEXT("传球成功率"), FString::Printf(TEXT("%.1f%% : %.1f%%"), H.GetPassAccuracyPct(), A.GetPassAccuracyPct()), FString::Printf(TEXT("%d/%d vs %d/%d"), H.PassesCompleted, H.PassesAttempted, A.PassesCompleted, A.PassesAttempted)) ]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f) [ MvpCard ]
					+ SVerticalBox::Slot().AutoHeight() [ BottomSummary ]
				]
			];
	}
	else if (St->SettlementTab == EMatchSettlementTab::Stats)
	{
		TabBody = SNew(SScrollBox) + SScrollBox::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(FMargin(8.f, 8.f))
			[ BuildTeamStatsComparisonWidget(WorldCopy, HomeAbbr, AwayAbbr, HomeCol, AwayCol) ];
	}
	else if (St->SettlementTab == EMatchSettlementTab::Events)
	{
		FLinearColor HBadgeCol, ABadgeCol;
		ComputeContrastBarColors(HomeCol, AwayCol, HBadgeCol, ABadgeCol);
		TabBody = SNew(SBox).HAlign(HAlign_Center)
			[
				SNew(SBox).WidthOverride(1000.f)
				[
					SNew(SYFNeoBox).FillColor(FYFStyle::SurfaceWhite()).FillAlpha(0.95f)
					.BorderColor(FYFStyle::Navy()).ShadowColor(FYFStyle::Violet()).ShadowOffset(FVector2D(4.f, 4.f))
					.CornerRadius(12.f).ContentPadding(FMargin(18.f, 14.f)).UseBlur(false)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(0.f, 0.f, 12.f, 0.f)
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
								[ SNew(STextBlock).Text(FText::FromString(HomeAbbr)).Font(FYFStyle::NumFont(12, true)).ColorAndOpacity(FYFStyle::Navy()) ]
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
								[ SNew(SBox).WidthOverride(10.f).HeightOverride(10.f) [ SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(5.f)).BorderBackgroundColor(HBadgeCol) ] ]
							]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
							[ YFMakePill(TEXT("MATCH TIMELINE · 关键事件"), FYFStyle::NavyDeep(), FYFStyle::Lime(), 9, FYFStyle::Violet()) ]
							+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(12.f, 0.f, 0.f, 0.f)
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
								[ SNew(SBox).WidthOverride(10.f).HeightOverride(10.f) [ SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(5.f)).BorderBackgroundColor(ABadgeCol) ] ]
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
								[ SNew(STextBlock).Text(FText::FromString(AwayAbbr)).Font(FYFStyle::NumFont(12, true)).ColorAndOpacity(FYFStyle::Navy()) ]
							]
						]
						+ SVerticalBox::Slot().FillHeight(1.f)
						[ SNew(SScrollBox) + SScrollBox::Slot().Padding(FMargin(4.f, 4.f)) [ BuildTimelineWidget(WorldCopy) ] ]
					]
				]
			];
	}
	else if (St->SettlementTab == EMatchSettlementTab::Ratings)
	{
		TArray<int32> SortedIndices;
		for (int32 i = 0; i < (int32)WorldCopy.PlayerStats.size(); ++i)
		{
			const auto& PS = WorldCopy.PlayerStats[i];
			if (PS.Minutes > 0 || PS.bOnPitch || PS.SubOutMinute >= 0) SortedIndices.Add(i);
		}
		SortedIndices.Sort([&](int32 A, int32 B)
		{
			const auto& PA = WorldCopy.PlayerStats[A];
			const auto& PB = WorldCopy.PlayerStats[B];
			if (St->RatingSortMode == 1) return PA.Goals != PB.Goals ? PA.Goals > PB.Goals : PA.RatingBreakdown.Rating > PB.RatingBreakdown.Rating;
			if (St->RatingSortMode == 2) return PA.Assists != PB.Assists ? PA.Assists > PB.Assists : PA.RatingBreakdown.Rating > PB.RatingBreakdown.Rating;
			if (St->RatingSortMode == 3) return PA.Team != PB.Team ? PA.Team < PB.Team : PA.Slot < PB.Slot;
			return PA.RatingBreakdown.Rating > PB.RatingBreakdown.Rating;
		});
		if (!SortedIndices.Contains(St->SelectedRatingStatIdx) && SortedIndices.Num() > 0)
		{
			St->SelectedRatingStatIdx = SortedIndices[0];
		}

		TSharedRef<SVerticalBox> LeftList = SNew(SVerticalBox);
		for (int32 Idx : SortedIndices)
		{
			const auto& PS = WorldCopy.PlayerStats[Idx];
			const bool bSel = (St->SelectedRatingStatIdx == Idx);
			const bool bGlobalMVP = (Idx == GlobalEntry);
			LeftList->AddSlot().AutoHeight().Padding(0.f, 2.f)
			[
				SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f)
				.OnClicked(FOnClicked::CreateLambda([Ctx, Idx]() { Ctx.State->SelectedRatingStatIdx = Idx; Ctx.Refresh(); return FReply::Handled(); }))
				[
					SNew(SYFNeoBox)
					.FillColor(bSel ? FYFStyle::VioletSoft() : FYFStyle::SurfaceWhite()).FillAlpha(0.95f)
					.BorderColor(bSel ? FYFStyle::Violet() : (PS.Team == 0 ? FYFStyle::Navy() : FYFStyle::Muted()))
					.ShadowOffset(FVector2D(1.5f, 1.5f)).CornerRadius(6.f).ContentPadding(FMargin(8.f, 5.f)).UseBlur(false)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 5.f, 0.f)
						[ SNew(SBox).WidthOverride(4.f).HeightOverride(22.f)[ SNew(SBorder).BorderImage(FYFStyle::WhiteBrush()).BorderBackgroundColor(PS.Team == 0 ? HomeCol : AwayCol) ] ]
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)
								[ SNew(STextBlock).Text(FText::FromString(ShortMatchName(UTF8_TO_TCHAR(PS.Name.c_str())))).Font(FYFStyle::Font(10, true)).ColorAndOpacity(FYFStyle::Navy()) ]
								+ SHorizontalBox::Slot().AutoWidth()
								[ bGlobalMVP ? YFMakePill(TEXT("MVP"), FYFStyle::Gold(), FYFStyle::Ink(), 7, FYFStyle::Ink()) : StaticCastSharedRef<SWidget>(SNullWidget::NullWidget) ]
							]
							+ SVerticalBox::Slot().AutoHeight()
							[ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%s · %s · %d'"), PS.Team == 0 ? *HomeAbbr : *AwayAbbr, UTF8_TO_TCHAR(PS.Pos.c_str()), PS.Minutes))).Font(FYFStyle::Font(8)).ColorAndOpacity(FYFStyle::Muted()) ]
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(5.f)).BorderBackgroundColor(RatingColor(PS.RatingBreakdown.Rating)).Padding(FMargin(6.f, 2.f))
							[ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%.1f"), PS.RatingBreakdown.Rating))).Font(FYFStyle::NumFont(11, true)).ColorAndOpacity(FYFStyle::Ink()) ]
						]
					]
				]
			];
		}

		TSharedRef<SWidget> RightDetail = SNullWidget::NullWidget;
		if (St->SelectedRatingStatIdx >= 0 && St->SelectedRatingStatIdx < (int32)WorldCopy.PlayerStats.size())
		{
			const auto& PS = WorldCopy.PlayerStats[St->SelectedRatingStatIdx];
			const auto& RB = PS.RatingBreakdown;

			// 1) Rating breakdown rows
			TSharedRef<SVerticalBox> BdBox = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
				[ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("评分构成（%s · %s）"), UTF8_TO_TCHAR(RB.Position.c_str()), *RatingGroupLabelCN(RB.Group)))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Navy()) ];
			auto AddBdRow = [&](const FString& Label, const FString& ValStr, const FLinearColor& Col)
			{
				BdBox->AddSlot().AutoHeight().Padding(0.f, 1.5f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f) [ SNew(STextBlock).Text(FText::FromString(Label)).Font(FYFStyle::Font(10)).ColorAndOpacity(FYFStyle::Muted()) ]
					+ SHorizontalBox::Slot().AutoWidth() [ SNew(STextBlock).Text(FText::FromString(ValStr)).Font(FYFStyle::NumFont(10, true)).ColorAndOpacity(Col) ]
				];
			};
			AddBdRow(TEXT("基础分"), FString::Printf(TEXT("%.2f"), RB.Base), FYFStyle::Navy());
			for (const auto& T : RB.Terms)
			{
				AddBdRow(RatingTermLabelCN(T.Key), FString::Printf(TEXT("%+.2f"), T.Value), T.Value >= 0.f ? FYFStyle::Ok() : FYFStyle::Danger());
			}
			AddBdRow(TEXT("胜负修正"), FString::Printf(TEXT("%+.2f"), RB.ResultMod), RB.ResultMod >= 0.f ? FYFStyle::Ok() : FYFStyle::Danger());
			if (RB.CardPenalty > 0.f) AddBdRow(TEXT("红黄牌扣分"), FString::Printf(TEXT("-%.2f"), RB.CardPenalty), FYFStyle::Danger());
			BdBox->AddSlot().AutoHeight().Padding(0.f, 2.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f) [ SNew(STextBlock).Text(FText::FromString(TEXT("合计 / 最终评分"))).Font(FYFStyle::Font(10, true)).ColorAndOpacity(FYFStyle::Navy()) ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center) [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%.2f"), RB.Subtotal))).Font(FYFStyle::NumFont(10, true)).ColorAndOpacity(FYFStyle::Muted()) ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4.f, 0.f) [ SNew(STextBlock).Text(FText::FromString(TEXT("→"))).Font(FYFStyle::Font(10, true)).ColorAndOpacity(FYFStyle::Violet()) ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center) [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%.1f"), RB.Rating))).Font(FYFStyle::NumFont(11, true)).ColorAndOpacity(FYFStyle::Violet()) ]
			];
			if (RB.bCapped)
			{
				BdBox->AddSlot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
				[ YFMakePill(TEXT("未达 9.0 成色门槛，封顶 8.9"), FYFStyle::Gold(), FYFStyle::Ink(), 8, FYFStyle::Ink()) ];
			}

			// 2) Exact 15 player stat tiles (doc §12.2)
			const TPair<FString, FString> Tiles[15] = {
				{ TEXT("出场分钟"), FString::Printf(TEXT("%d'"), PS.Minutes) },
				{ TEXT("进球"), FString::Printf(TEXT("%d"), PS.Goals) },
				{ TEXT("助攻"), FString::Printf(TEXT("%d"), PS.Assists) },
				{ TEXT("射门"), FString::Printf(TEXT("%d"), PS.Shots) },
				{ TEXT("射正"), FString::Printf(TEXT("%d"), PS.ShotsOnTarget) },
				{ TEXT("xG"), FString::Printf(TEXT("%.2f"), PS.XG) },
				{ TEXT("关键传球"), FString::Printf(TEXT("%d"), PS.KeyPasses) },
				{ TEXT("传球(完/试)"), FString::Printf(TEXT("%d/%d"), PS.PassesCompleted, PS.PassesAttempted) },
				{ TEXT("传球成功率"), FString::Printf(TEXT("%.1f%%"), PS.GetPassAccuracyPct()) },
				{ TEXT("抢断"), FString::Printf(TEXT("%d"), PS.Tackles) },
				{ TEXT("拦截"), FString::Printf(TEXT("%d"), PS.Interceptions) },
				{ TEXT("扑救"), FString::Printf(TEXT("%d"), PS.Saves) },
				{ TEXT("犯规"), FString::Printf(TEXT("%d"), PS.Fouls) },
				{ TEXT("黄牌"), FString::Printf(TEXT("%d"), PS.YellowCards) },
				{ TEXT("红牌"), FString::Printf(TEXT("%d"), PS.RedCards) },
			};
			TSharedRef<SVerticalBox> TileGrid = SNew(SVerticalBox);
			for (int32 r = 0; r < 3; ++r)
			{
				TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
				for (int32 c = 0; c < 5; ++c)
				{
					const auto& Tile = Tiles[r * 5 + c];
					Row->AddSlot().FillWidth(1.f).Padding(2.f)
					[
						SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(5.f)).BorderBackgroundColor(FYFStyle::WithAlpha(FYFStyle::Navy(), 0.08f)).Padding(FMargin(6.f, 5.f))
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center) [ SNew(STextBlock).Text(FText::FromString(Tile.Key)).Font(FYFStyle::Font(8)).ColorAndOpacity(FYFStyle::Muted()) ]
							+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center) [ SNew(STextBlock).Text(FText::FromString(Tile.Value)).Font(FYFStyle::NumFont(11, true)).ColorAndOpacity(FYFStyle::Navy()) ]
						]
					];
				}
				TileGrid->AddSlot().AutoHeight() [ Row ];
			}

			RightDetail = SNew(SScrollBox) + SScrollBox::Slot()
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(STextBlock).Text(FText::FromString(UTF8_TO_TCHAR(PS.Name.c_str()))).Font(FYFStyle::Font(17, true)).ColorAndOpacity(FYFStyle::Navy())
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(8.f)).BorderBackgroundColor(RatingColor(RB.Rating)).Padding(FMargin(12.f, 4.f))
						[ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%.1f"), RB.Rating))).Font(FYFStyle::NumFont(18, true)).ColorAndOpacity(FYFStyle::Ink()) ]
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(0.46f).Padding(0.f, 0.f, 10.f, 0.f)
					[
						SNew(SYFNeoBox).FillColor(FYFStyle::SurfaceWhite()).FillAlpha(0.95f).ShadowOffset(FVector2D(2.f, 2.f)).ContentPadding(FMargin(10.f)).UseBlur(false)
						[ BdBox ]
					]
					+ SHorizontalBox::Slot().FillWidth(0.54f)
					[
						SNew(SYFNeoBox).FillColor(FYFStyle::SurfaceWhite()).FillAlpha(0.95f).ShadowOffset(FVector2D(2.f, 2.f)).ContentPadding(FMargin(10.f)).UseBlur(false)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
							[ SNew(STextBlock).Text(FText::FromString(TEXT("13 区触球热区"))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Navy()) ]
							+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
							[ SNew(SYFZoneHeatmap).ZoneCounts(PS.ZoneHeat) ]
						]
					]
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SYFNeoBox).FillColor(FYFStyle::SurfaceWhite()).FillAlpha(0.95f).ShadowOffset(FVector2D(2.f, 2.f)).ContentPadding(FMargin(10.f)).UseBlur(false)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
						[ SNew(STextBlock).Text(FText::FromString(TEXT("本场数据（15 项）"))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Navy()) ]
						+ SVerticalBox::Slot().AutoHeight() [ TileGrid ]
					]
				]
			];
		}

		TabBody = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.28f).Padding(0.f, 0.f, 10.f, 0.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(2.f, 0.f) [ SNew(SYFNeoButton).Label(TEXT("评分")).Active(St->RatingSortMode == 0).MinHeight(26.f).FontSize(9).ShadowOffset(1.f).ContentPadding(FMargin(6.f, 3.f)).OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->RatingSortMode = 0; Ctx.Refresh(); return FReply::Handled(); })) ]
					+ SHorizontalBox::Slot().AutoWidth().Padding(2.f, 0.f) [ SNew(SYFNeoButton).Label(TEXT("进球")).Active(St->RatingSortMode == 1).MinHeight(26.f).FontSize(9).ShadowOffset(1.f).ContentPadding(FMargin(6.f, 3.f)).OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->RatingSortMode = 1; Ctx.Refresh(); return FReply::Handled(); })) ]
					+ SHorizontalBox::Slot().AutoWidth().Padding(2.f, 0.f) [ SNew(SYFNeoButton).Label(TEXT("助攻")).Active(St->RatingSortMode == 2).MinHeight(26.f).FontSize(9).ShadowOffset(1.f).ContentPadding(FMargin(6.f, 3.f)).OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->RatingSortMode = 2; Ctx.Refresh(); return FReply::Handled(); })) ]
					+ SHorizontalBox::Slot().AutoWidth().Padding(2.f, 0.f) [ SNew(SYFNeoButton).Label(TEXT("位置")).Active(St->RatingSortMode == 3).MinHeight(26.f).FontSize(9).ShadowOffset(1.f).ContentPadding(FMargin(6.f, 3.f)).OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->RatingSortMode = 3; Ctx.Refresh(); return FReply::Handled(); })) ]
				]
				+ SVerticalBox::Slot().FillHeight(1.f) [ SNew(SScrollBox) + SScrollBox::Slot() [ LeftList ] ]
			]
			+ SHorizontalBox::Slot().FillWidth(0.72f) [ RightDetail ];
	}
	else // Finance (Full-Time only)
	{
		const int64 Ticket = Mgr->EstimateLiveMatchTicketRev();
		const int64 Bonus = Mgr->EstimateLiveMatchResultBonus();
		const int64 Total = Ticket + Bonus;
		const float Mul = Mgr->GetCachedSpiritBonusMul();
		TabBody = SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(940.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 14.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 8.f, 0.f)
						[
							SNew(SYFNeoBox).FillColor(FYFStyle::SurfaceWhite()).FillAlpha(0.96f).ShadowOffset(FVector2D(3.f, 3.f)).CornerRadius(10.f).ContentPadding(FMargin(20.f, 18.f)).UseBlur(false)
							[
								SNew(SVerticalBox)
								+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(FText::FromString(TEXT("预计门票收入"))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Muted()) ]
								+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f) [ SNew(STextBlock).Text(FText::FromString(FYFStyle::FormatEur(Ticket))).Font(FYFStyle::NumFont(24, true)).ColorAndOpacity(FYFStyle::Navy()) ]
							]
						]
						+ SHorizontalBox::Slot().FillWidth(1.f).Padding(4.f, 0.f)
						[
							SNew(SYFNeoBox).FillColor(FYFStyle::SurfaceWhite()).FillAlpha(0.96f).ShadowOffset(FVector2D(3.f, 3.f)).CornerRadius(10.f).ContentPadding(FMargin(20.f, 18.f)).UseBlur(false)
							[
								SNew(SVerticalBox)
								+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("赛果奖金（精神 ×%.2f）"), Mul))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Muted()) ]
								+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f) [ SNew(STextBlock).Text(FText::FromString(FYFStyle::FormatEur(Bonus))).Font(FYFStyle::NumFont(24, true)).ColorAndOpacity(FYFStyle::Violet()) ]
							]
						]
						+ SHorizontalBox::Slot().FillWidth(1.f).Padding(8.f, 0.f, 0.f, 0.f)
						[
							SNew(SYFNeoBox).FillColor(FYFStyle::NavyDeep()).FillAlpha(0.96f).BorderColor(FYFStyle::Lime()).ShadowColor(FYFStyle::Violet()).ShadowOffset(FVector2D(3.f, 3.f)).CornerRadius(10.f).ContentPadding(FMargin(20.f, 18.f)).UseBlur(false)
							[
								SNew(SVerticalBox)
								+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(FText::FromString(TEXT("本场合计入账"))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Lavender()) ]
								+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f) [ SNew(STextBlock).Text(FText::FromString(FYFStyle::FormatEur(Total))).Font(FYFStyle::NumFont(24, true)).ColorAndOpacity(FYFStyle::Lime()) ]
							]
						]
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SYFNeoBox).FillColor(FYFStyle::SurfaceWhite()).FillAlpha(0.96f).BorderColor(FYFStyle::Navy()).ShadowOffset(FVector2D(3.f, 3.f)).CornerRadius(10.f).ContentPadding(FMargin(20.f, 16.f)).UseBlur(false)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
								[ SNew(SBox).WidthOverride(4.f).HeightOverride(16.f) [ SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(2.f)).BorderBackgroundColor(FYFStyle::Lime()) ] ]
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
								[ SNew(STextBlock).Text(FText::FromString(TEXT("结算写入清单"))).Font(FYFStyle::Font(12, true)).ColorAndOpacity(FYFStyle::Navy()) ]
							]
							+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)
							[ SNew(SHorizontalBox) + SHorizontalBox::Slot().FillWidth(1.f) [ SNew(STextBlock).Text(FText::FromString(TEXT("财务账本"))).Font(FYFStyle::Font(11)).ColorAndOpacity(FYFStyle::Muted()) ] + SHorizontalBox::Slot().AutoWidth() [ SNew(STextBlock).Text(FText::FromString(TEXT("返回俱乐部后入账（预计 ") + FYFStyle::FormatEur(Total) + TEXT("）"))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Navy()) ] ]
							+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)
							[ SNew(SHorizontalBox) + SHorizontalBox::Slot().FillWidth(1.f) [ SNew(STextBlock).Text(FText::FromString(TEXT("球队精神与联赛积分"))).Font(FYFStyle::Font(11)).ColorAndOpacity(FYFStyle::Muted()) ] + SHorizontalBox::Slot().AutoWidth() [ SNew(STextBlock).Text(FText::FromString(TEXT("按本场赛果与当前倍率实时结算"))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Navy()) ] ]
							+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)
							[ SNew(SHorizontalBox) + SHorizontalBox::Slot().FillWidth(1.f) [ SNew(STextBlock).Text(FText::FromString(TEXT("球员经验与精力消耗"))).Font(FYFStyle::Font(11)).ColorAndOpacity(FYFStyle::Muted()) ] + SHorizontalBox::Slot().AutoWidth() [ SNew(STextBlock).Text(FText::FromString(TEXT("按实际出场分钟与评分结算"))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Navy()) ] ]
						]
					]
				]
			];
	}

	// Bottom CTA bar
	TSharedRef<SHorizontalBox> Footer = SNew(SHorizontalBox);
	if (bHalfTime)
	{
		Footer->AddSlot().FillWidth(1.f) [ SNew(SSpacer) ];
        if (!WorldCopy.ShootoutDue())
		Footer->AddSlot().AutoWidth().Padding(0.f, 0.f, 10.f, 0.f)
		[
			SNew(SYFNeoButton).Label(FString::Printf(TEXT("中场阵容调整（已换 %d/%d）"), WorldCopy.HomeSubsUsed, WorldCopy.SubstitutionLimit()))
			.HasIcon(true).Icon(EYFIcon::Pitch).Variant(EYFButtonVariant::Navy).MinHeight(42.f).FontSize(12)
			.OnClicked(FOnClicked::CreateLambda([Ctx]() { Ctx.State->bShowHalfTimeSquad = true; Ctx.Refresh(); return FReply::Handled(); }))
		];
		Footer->AddSlot().AutoWidth()
		[
			SNew(SYFNeoButton).Label(Mgr->GetSimWorld().Half==1?TEXT("立即开始下半场"):Mgr->GetSimWorld().ShootoutDue()?TEXT("进入点球决胜"):TEXT("立即继续")).HasIcon(true).Icon(EYFIcon::Play)
			.Variant(EYFButtonVariant::Lime).MinWidth(156.f).MinHeight(42.f).FontSize(13)
			.OnClicked(FOnClicked::CreateLambda([Ctx]()
			{
				if (Ctx.MatchMgr) Ctx.MatchMgr->ResumeSecondHalfWithFade();
				Ctx.Refresh();
				return FReply::Handled();
			}))
		];
	}
	else
	{
		Footer->AddSlot().FillWidth(1.f).VAlign(VAlign_Center).HAlign(HAlign_Left)
		[
			WorldCopy.Ref.Abandoned ? YFMakePill(TEXT("场上人数不足七人，本场不结算，可重新比赛"), FYFStyle::VioletSoft(), FYFStyle::Navy(), 10, FYFStyle::Muted()) :
            Mgr->ReportNeedsRetry() ? YFMakePill(TEXT("赛报保存失败，返回时重试，尚未结算"), FYFStyle::VioletSoft(), FYFStyle::Danger(), 10, FYFStyle::Muted()) :
            Mgr->IsEventFixture() ? YFMakePill(TEXT("活动赛不推进联赛，返回后在活动页查看结算状态"), FYFStyle::VioletSoft(), FYFStyle::Navy(), 10, FYFStyle::Muted()) :
            HomeMVPId >= 0
                ? YFMakePill(TEXT("本队已达成单场 MVP 评定标准（队内最高且 ≥ 7.5）"), FYFStyle::OkSoft(), FYFStyle::Ok(), 9, FYFStyle::Ok())
				: YFMakePill(TEXT("本队暂无球员达到 ≥ 7.5 名望 MVP 门槛"), FYFStyle::VioletSoft(), FYFStyle::Muted(), 9, FYFStyle::Muted())
		];
		Footer->AddSlot().AutoWidth()
		[
			SNew(SYFNeoButton).Label(Ctx.MatchMgr && Ctx.MatchMgr->IsTrainingSandbox() ? TEXT("返回训练中心（不记战绩）") : TEXT("返回俱乐部")).HasIcon(true).Icon(EYFIcon::Home)
			.Variant(EYFButtonVariant::Lime).MinWidth(160.f).MinHeight(42.f).FontSize(13)
			.OnClicked(FOnClicked::CreateLambda([Ctx]()
			{
				const bool bWasTrain = Ctx.MatchMgr && Ctx.MatchMgr->IsTrainingSandbox();
				Ctx.State->SettlementTab = EMatchSettlementTab::Overview;
				Ctx.State->SelectedRatingStatIdx = -1;
				if (Ctx.MatchMgr) Ctx.MatchMgr->EndMatchAndReturnToHub(!bWasTrain);
				if (bWasTrain) Ctx.Navigate(EYFPage::Training);
				else Ctx.Refresh();
				return FReply::Handled();
			}))
		];
	}

	return SNew(SBackgroundBlur)
		.BlurStrength(5.f)
		.Padding(0.f)
		[
			SNew(SBorder)
			.BorderImage(FYFStyle::WhiteBrush())
			.BorderBackgroundColor(FYFStyle::WithAlpha(FYFStyle::NavyDeep(), 0.78f))
			.Padding(FMargin(64.f, 36.f))
			[
				SNew(SYFNeoBox)
				.FillColor(FYFStyle::BgCream()).FillAlpha(0.97f)
				.BorderColor(FYFStyle::Navy()).ShadowColor(FYFStyle::Violet())
				.ShadowOffset(FVector2D(6.f, 6.f)).CornerRadius(14.f)
				.ContentPadding(FMargin(22.f, 18.f)).UseBlur(false)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f) [ ScoreBand ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f) [ TabBar ]
					+ SVerticalBox::Slot().FillHeight(1.f) [ TabBody ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 12.f, 0.f, 0.f) [ Footer ]
				]
			]
		];
}

// ============================================================================
// Refactored Live Match Broadcast HUD
// ============================================================================
TSharedRef<SWidget> YFBuildLiveMatchHUD(const FYFViewCtx& Ctx)
{
	AFootballMatchManager* Mgr = Ctx.MatchMgr;
	FYFUIState* St = Ctx.State;
	if (!Mgr || !St) return SNullWidget::NullWidget;
	TWeakObjectPtr<AFootballMatchManager> WeakMgr = Mgr;

	const bool bIsFullTime = !Mgr->WaitingForPeriodPanel() && (Mgr->GetSimWorld().Phase == YSim::EMatchPhase::FullTime);
	const bool bIsHalfTime = !Mgr->WaitingForPeriodPanel() && (Mgr->GetSimWorld().Phase == YSim::EMatchPhase::HalfTime);
	const bool bIsPaused = Mgr->IsMatchPaused();
	const bool bShowModalOverlay = (bIsFullTime || bIsHalfTime || bIsPaused);

	TSharedRef<SOverlay> Overlay = SNew(SOverlay);

	// Hide all live in-match HUD elements whenever Pause / Half-Time / Full-Time modal is open (zero bleed-through!)
	if (!bShowModalOverlay)
	{
    const auto Live=SNew(SOverlay);
    Live->SetVisibility(TAttribute<EVisibility>::CreateLambda([WeakMgr](){
        return WeakMgr.IsValid() && WeakMgr->ShowingReview()?EVisibility::Collapsed:EVisibility::SelfHitTestInvisible;
    }));
    Overlay->AddSlot()[Live];
    Live->AddSlot().HAlign(HAlign_Fill).VAlign(VAlign_Fill)
    [
        SNew(SMatchPlayerNames).Manager(WeakMgr)
    ];
    Live->AddSlot()[SNew(SOffsideDiagram).Manager(WeakMgr)];
    Live->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(20.f,62.f,0.f,0.f))
    [
        SNew(SBox).Visibility_Lambda([WeakMgr](){
            return WeakMgr.IsValid() && WeakMgr->GetSimWorld().Shootout.Started ?
                EVisibility::HitTestInvisible:EVisibility::Collapsed;
        }) [ SNew(SKickSequence).Manager(WeakMgr) ]
    ];
    Live->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(20.f,62.f,0.f,0.f))
    [
        SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(4.f)).BorderBackgroundColor(FYFStyle::NavyDeep()).Padding(FMargin(9.f,4.f))
        .Visibility_Lambda([WeakMgr]() {
            if (!WeakMgr.IsValid() || WeakMgr->IsMatchPaused()) return EVisibility::Collapsed;
            const auto& W=WeakMgr->GetSimWorld();
            const bool TakingPenalty=W.bIsPenaltyKick && W.ControlsPlayer() &&
                W.SetPieceTeam==0 && W.RestartStage==YSim::ERestartStage::Ready;
            if (!W.Shootout.Started && W.Phase!=YSim::EMatchPhase::HalfTime && W.Phase!=YSim::EMatchPhase::FullTime)
                for (const auto& P:W.Players)
                    if (P.Care.Outside() || P.Care.Checking()) return EVisibility::HitTestInvisible;
            return W.Ref.Countdown()>0 || W.CanWaitForOutlet() || W.AwaitingRestartInput() || TakingPenalty ?
                EVisibility::HitTestInvisible:EVisibility::Collapsed;
        })
        [
            SNew(STextBlock).Font(FYFStyle::Font(12,true)).ColorAndOpacity(FYFStyle::Lime())
            .Text_Lambda([WeakMgr]() {
                if (!WeakMgr.IsValid()) return FText::GetEmpty();
                const auto& W=WeakMgr->GetSimWorld();
                const auto& Ref=W.Ref;
                if (!Ref.Countdown() && W.AwaitingRestartInput())
                {
                    if (W.bIsPenaltyKick)
                        return FText::FromString(TEXT("方向瞄准  ·  按住射门键蓄力，松开主罚"));
                    return FText::FromString(TEXT("方向瞄准  ·  按住传球键蓄力，松开发球"));
                }
                if (!Ref.Countdown() && !W.CanWaitForOutlet())
                {
                    FString Line;
                    for (const auto& P:W.Players)
                    {
                        if (!P.Care.Outside() && !P.Care.Checking()) continue;
                        if (!Line.IsEmpty()) Line+=TEXT("    ");
                        Line+=ShortMatchName(UTF8_TO_TCHAR(P.Profile.Name.c_str()));
                        if (P.Care.Checking()) Line+=TEXT("  场内评估");
                        else if (!P.Care.Restarted) Line+=TEXT("  场边待复赛");
                        else if (P.Care.TicksLeft>0)
                            Line+=FString::Printf(TEXT("  离场 %d 秒"),(60*P.Care.TicksLeft+W.TicksPerMinute()-1)/W.TicksPerMinute());
                        else Line+=TEXT("  等待回场许可");
                    }
                    if (!Line.IsEmpty() && !(W.bIsPenaltyKick && W.ControlsPlayer() &&
                        W.SetPieceTeam==0 && W.RestartStage==YSim::ERestartStage::Ready))
                        return FText::FromString(Line);
                }
                if (W.bIsPenaltyKick)
                    return FText::FromString(TEXT("E  助跑变速  ·  助跑结束后佯踢将被出示黄牌"));
                if (!Ref.Countdown())
                    return FText::FromString(Ref.Holding>=0?TEXT("方向移动  ·  传球键手抛  ·  长传键大脚"):
                        TEXT("按住传球键蓄力，松开发球"));
                return FText::FromString(FString::Printf(TEXT("%s  ·  %d 秒%s"),
                    Ref.Holding>=0?TEXT("门将持球"):TEXT("请尽快开球"),Ref.Countdown(),
                    W.CanWaitForOutlet()?TEXT("  ·  按传球键发球"):TEXT("")));
            })
        ]
    ];
    Live->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(FMargin(0,66,0,0))
    [
        SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(5.f)).BorderBackgroundColor(FYFStyle::NavyDeep()).Padding(FMargin(10.f,4.f))
        .Visibility_Lambda([WeakMgr]() {
            return WeakMgr.IsValid() && !WeakMgr->IsMatchPaused() && !WeakMgr->GetTrackingNotice().IsEmpty() ?
                EVisibility::HitTestInvisible:EVisibility::Collapsed;
        })
        [
            SNew(STextBlock).Font(FYFStyle::Font(11,true)).ColorAndOpacity(FLinearColor::White)
            .Text_Lambda([WeakMgr](){return WeakMgr.IsValid()?FText::FromString(WeakMgr->GetTrackingNotice()):FText::GetEmpty();})
        ]
    ];
	// 1) Top-Left Broadcast Scorebug: [Color] [Crest] ABBR [H - A] ABBR [Crest] [Color] | MM:SS [1H/2H] [待换N]
	const FLinearColor HomeCol = Mgr->GetHomeKitColor();
	const FLinearColor AwayCol = Mgr->GetAwayKitColor();
	Live->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(20.f, 16.f))
	[
		SNew(SYFNeoBox)
		.FillColor(FYFStyle::NavyDeep()).FillAlpha(0.92f)
		.BorderColor(FYFStyle::Lime()).ShadowColor(FYFStyle::Violet())
		.BorderWidth(1.8f).ShadowOffset(FVector2D(3.f, 3.f)).CornerRadius(8.f)
		.ContentPadding(FMargin(0.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Fill)
			[ SNew(SBox).WidthOverride(5.f) [ SNew(SBorder).BorderImage(FYFStyle::WhiteBrush()).BorderBackgroundColor(HomeCol) ] ]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(8.f, 4.f, 5.f, 4.f))
			[ MakeCrestOrAbbrBadge(Ctx, Mgr->GetHomeClubCrest(), Mgr->GetHomeClubAbbr(), HomeCol, 22.f) ]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 6.f, 8.f, 6.f))
			[ SNew(STextBlock).Text(FText::FromString(Mgr->GetHomeClubAbbr())).Font(FYFStyle::NumFont(14, true)).ColorAndOpacity(FLinearColor::White) ]
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center) [ DismissalMark(WeakMgr,0) ]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 4.f)
			[
				SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(5.f)).BorderBackgroundColor(FYFStyle::NavySoft()).Padding(FMargin(10.f, 3.f))
				[
					SNew(STextBlock).Font(FYFStyle::NumFont(16, true)).ColorAndOpacity(FYFStyle::Lime())
					.Text_Lambda([WeakMgr]()
					{
						if (!WeakMgr.IsValid()) return FText::GetEmpty();
						const auto& W = WeakMgr->GetSimWorld();
						return FText::FromString(FString::Printf(TEXT("%d - %d"), W.HomeGoals, W.AwayGoals));
					})
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(8.f, 6.f, 5.f, 6.f))
			[ SNew(STextBlock).Text(FText::FromString(Mgr->GetAwayClubAbbr())).Font(FYFStyle::NumFont(14, true)).ColorAndOpacity(FLinearColor::White) ]
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center) [ DismissalMark(WeakMgr,1) ]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 4.f, 8.f, 4.f))
			[ MakeCrestOrAbbrBadge(Ctx, Mgr->GetAwayClubCrest(), Mgr->GetAwayClubAbbr(), AwayCol, 22.f) ]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Fill)
			[ SNew(SBox).WidthOverride(5.f) [ SNew(SBorder).BorderImage(FYFStyle::WhiteBrush()).BorderBackgroundColor(AwayCol) ] ]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Fill).Padding(0.f, 4.f)
			[ SNew(SBox).WidthOverride(1.5f) [ SNew(SBorder).BorderImage(FYFStyle::WhiteBrush()).BorderBackgroundColor(FYFStyle::WithAlpha(FYFStyle::Lavender(), 0.35f)) ] ]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(10.f, 6.f, 10.f, 6.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
				[
					SNew(STextBlock).Font(FYFStyle::Font(14, true)).ColorAndOpacity(FLinearColor::White)
					.Text_Lambda([WeakMgr]()
					{
						if (!WeakMgr.IsValid()) return FText::GetEmpty();
						const auto& Current=WeakMgr->GetSimWorld();
                        if (Current.Shootout.Started)
                            return FText::FromString(FString::Printf(TEXT("点球 %d – %d"),
                                Current.Shootout.Series.Goals[0],Current.Shootout.Series.Goals[1]));
                        return FText::FromString(FormatClockMMSS(Current));
					})
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(4.f)).BorderBackgroundColor(FYFStyle::Violet()).Padding(FMargin(5.f, 2.f))
					[
						SNew(STextBlock).Font(FYFStyle::Font(9, true)).ColorAndOpacity(FLinearColor::White)
						.Text_Lambda([WeakMgr]()
						{
							if (!WeakMgr.IsValid()) return FText::GetEmpty();
							const auto& Game=WeakMgr->GetSimWorld();
                            if (Game.Shootout.InProgress())
                            {
                                const auto& S=Game.Shootout;
                                return FText::FromString(FString::Printf(TEXT("第%d轮  %s队"),
                                    S.Round(),S.Taker<11?TEXT("主"):TEXT("客")));
                            }
                            if (Game.ShootoutDue()) return FText::FromString(TEXT("120′"));
                            if (Game.Ref.Abandoned) return FText::FromString(TEXT("中止"));
                            if (Game.Phase==YSim::EMatchPhase::FullTime) return FText::FromString(TEXT("FT"));
                            if (Game.Phase==YSim::EMatchPhase::HalfTime)
                                return FText::FromString(Game.Half==2?TEXT("90′"):TEXT("HT"));
                            const TCHAR* Tag=Game.Half==1?TEXT("1H"):Game.Half==2?TEXT("2H"):Game.Half==3?TEXT("ET1"):TEXT("ET2");
                            return FText::FromString(Game.Clock().Announced>0 ?
                                FString::Printf(TEXT("%s  +%d"),Tag,Game.Clock().Announced) : FString(Tag));
						})
					]
				]
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                [
                    SNew(STextBlock).Font(FYFStyle::Font(10,true)).ColorAndOpacity(FYFStyle::Lime())
                    .Text(FText::FromString(TEXT("  停表")))
                    .Visibility_Lambda([WeakMgr]()
                    {
                        if (!WeakMgr.IsValid()) return EVisibility::Collapsed;
                        const auto& W=WeakMgr->GetSimWorld();
                        const bool Hold=!W.Shootout.Started && !W.IsClockRunning() && W.Phase!=YSim::EMatchPhase::HalfTime &&
                            W.Phase!=YSim::EMatchPhase::FullTime;
                        return Hold?EVisibility::HitTestInvisible:EVisibility::Collapsed;
                    })
                ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(5.f, 0.f, 0.f, 0.f)
				[
					SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(4.f)).BorderBackgroundColor(FYFStyle::Lime()).Padding(FMargin(5.f, 2.f))
                    .Visibility_Lambda([WeakMgr]() { return (WeakMgr.IsValid() && WeakMgr->GetSimWorld().HasPendingSubs()) ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
					[
						SNew(STextBlock).Font(FYFStyle::Font(9, true)).ColorAndOpacity(FYFStyle::Ink())
						.Text_Lambda([WeakMgr]()
						{
							if (!WeakMgr.IsValid()) return FText::GetEmpty();
							return FText::FromString(FString::Printf(TEXT("待换%d"), (int32)WeakMgr->GetSimWorld().PendingHomeSubs.size()));
						})
					]
				]
			]
		]
	];

	// 2) Top-Center Substitution Rectangular Banner: [↓ Red] [Out Name] | [In Name] [↑ Green] (3s each!)
	Live->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(FMargin(0.f, 16.f, 0.f, 0.f))
	[
		SNew(SBox).MinDesiredWidth(300.f)
		.Visibility_Lambda([WeakMgr]()
		{
			FSubBannerDisplay B;
			return (WeakMgr.IsValid() && WeakMgr->GetActiveSubBanner(B)) ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
		})
		[
			SNew(SYFNeoBox)
			.FillColor(FYFStyle::NavyDeep()).FillAlpha(0.94f)
			.BorderColor(FYFStyle::Lime()).ShadowColor(FYFStyle::Violet())
			.BorderWidth(2.f).ShadowOffset(FVector2D(3.f, 3.f)).CornerRadius(6.f)
			.ContentPadding(FMargin(16.f, 8.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
				[ SNew(SYFVectorIcon).Icon(EYFIcon::ArrowDown).Color(FYFStyle::Danger()).Size(18.f) ]
				+ SHorizontalBox::Slot().AutoWidth().HAlign(HAlign_Right).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Font(FYFStyle::Font(13, true)).ColorAndOpacity(FLinearColor::White)
					.Text_Lambda([WeakMgr]()
					{
						FSubBannerDisplay B;
						return (WeakMgr.IsValid() && WeakMgr->GetActiveSubBanner(B)) ? FText::FromString(FString::Printf(TEXT("#%d  %s"), B.OutNumber, *ShortMatchName(B.OutName))) : FText::GetEmpty();
					})
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(14.f, 0.f)
				[
					SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(4.f)).BorderBackgroundColor(FYFStyle::NavySoft()).Padding(FMargin(7.f, 2.f))
					[
						SNew(STextBlock).Font(FYFStyle::NumFont(10, true)).ColorAndOpacity(FYFStyle::Lavender())
						.Text_Lambda([WeakMgr]()
						{
							FSubBannerDisplay B;
							return (WeakMgr.IsValid() && WeakMgr->GetActiveSubBanner(B)) ? FText::FromString(EventMinute(B.Minute,B.AddedSeconds)) : FText::GetEmpty();
						})
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().HAlign(HAlign_Left).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Font(FYFStyle::Font(13, true)).ColorAndOpacity(FYFStyle::Lime())
					.Text_Lambda([WeakMgr]()
					{
						FSubBannerDisplay B;
						return (WeakMgr.IsValid() && WeakMgr->GetActiveSubBanner(B)) ? FText::FromString(FString::Printf(TEXT("#%d  %s"), B.InNumber, *ShortMatchName(B.InName))) : FText::GetEmpty();
					})
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f, 0.f, 0.f)
				[ SNew(SYFVectorIcon).Icon(EYFIcon::ArrowUp).Color(FYFStyle::Lime()).Size(18.f) ]
			]
		]
	];

	// 3) Top-Center Match Event Banner (Goal / Card / Skill / SetPiece — offset cleanly below sub banner)
	Live->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(FMargin(0.f, 74.f, 0.f, 0.f))
	[
		SNew(SYFNeoBox).FillColor(FYFStyle::Violet()).FillAlpha(0.88f).BorderColor(FYFStyle::Lime()).ShadowColor(FYFStyle::NavyDeep()).ContentPadding(FMargin(22.f, 8.f))
		.Visibility_Lambda([WeakMgr]()
		{
			return (WeakMgr.IsValid() && WeakMgr->GetSimWorld().Banner.RemainingSec > 0.f &&
				WeakMgr->GetSimWorld().Phase != YSim::EMatchPhase::HalfTime &&
				WeakMgr->GetSimWorld().Phase != YSim::EMatchPhase::FullTime) ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
		})
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[ SNew(STextBlock).Font(FYFStyle::Font(17, true)).ColorAndOpacity(FYFStyle::Lime()).Text_Lambda([WeakMgr]() { return WeakMgr.IsValid() ? FText::FromString(UTF8_TO_TCHAR(WeakMgr->GetSimWorld().Banner.Title.c_str())) : FText::GetEmpty(); }) ]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[ SNew(STextBlock).Font(FYFStyle::Font(12, true)).ColorAndOpacity(FLinearColor::White).Text_Lambda([WeakMgr]() { return WeakMgr.IsValid() ? FText::FromString(UTF8_TO_TCHAR(WeakMgr->GetSimWorld().Banner.Subtitle.c_str())) : FText::GetEmpty(); }) ]
		]
	];

	Live->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(0.f,16.f,122.f,0.f)
    [
        SNew(SButton).IsFocusable(false).ContentPadding(FMargin(12.f,8.f))
        .ButtonColorAndOpacity(FYFStyle::NavyDeep())
        .Visibility_Lambda([WeakMgr]() {
            return WeakMgr.IsValid() && !WeakMgr->WaitingForPeriodPanel()?EVisibility::Visible:EVisibility::Collapsed;
        })
        .OnClicked(FOnClicked::CreateLambda([WeakMgr]() {
            if (WeakMgr.IsValid()) WeakMgr->ToggleControlModeInMatch();
            return FReply::Handled();
        }))
        [
            SNew(STextBlock).Font(FYFStyle::Font(11,true)).ColorAndOpacity(FYFStyle::Lime())
            .Text_Lambda([WeakMgr](){
                if (!WeakMgr.IsValid()) return FText::GetEmpty();
                const auto& Game=WeakMgr->GetSimWorld();
                return FText::FromString(Game.Config.bHumanControlsHome?TEXT("玩家操控  ⇄"):
                    Game.ControlsPlayer()?TEXT("临时接管  ⇄"):TEXT("AI 托管  ⇄"));
            })
        ]
    ];
    // 4) Top-Right: Clean Pause Button
	Live->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(FMargin(0.f, 16.f, 20.f, 0.f))
	[
		SNew(SYFNeoButton).Label(TEXT("暂停")).HasIcon(true).Icon(EYFIcon::Pause)
            .Visibility_Lambda([WeakMgr]() {
                return WeakMgr.IsValid() && !WeakMgr->WaitingForPeriodPanel() ? EVisibility::Visible : EVisibility::Collapsed;
            })
		.Variant(EYFButtonVariant::Cream).MinHeight(36.f).FontSize(11).ShadowOffset(2.5f)
		.ContentPadding(FMargin(12.f, 6.f))
		.OnClicked(FOnClicked::CreateLambda([Ctx]()
		{
			Ctx.State->PauseSubTab = EPauseSubTab::Menu;
			Ctx.State->bPauseConfirmForfeit = false;
			if (Ctx.MatchMgr) Ctx.MatchMgr->TogglePause();
			Ctx.Refresh();
			return FReply::Handled();
		}))
	];

	// 5) Bottom-Center: Upgraded Accurate Pitch Radar Minimap
	if (St->bShowMatchRadar)
	{
		Live->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(FMargin(0.f, 0.f, 0.f, 18.f))
		[
			SNew(SFootballPitchRadar).MatchManager(WeakMgr)
		];
	}
    Overlay->AddSlot()[SNew(SMatchReplayOverlay).Manager(WeakMgr)];
    // These buttons operate on the in-memory clip only. Keep keyboard focus
    // on the viewport, including after the player clicks to change angles.
    // The overlay starts collapsed. Its first prepass can have zero allotted
    // area. Wrap at the available width without ever scaling text to zero.
    auto ReplayTools=SNew(SWrapBox).UseAllottedSize(true).PreferredSize(820.f)
        .HAlign(HAlign_Right).InnerSlotPadding(FVector2D(4,4))
        .Visibility_Lambda([WeakMgr](){
            const auto* Clip=WeakMgr.IsValid()?WeakMgr->ReviewGraphic():nullptr;
            return Clip && Clip->ShowOverlay()?EVisibility::SelfHitTestInvisible:EVisibility::Collapsed;
        });
    auto Tool=[&](int32 Action,const TCHAR* Label)
    {
        ReplayTools->AddSlot()
        [
            SNew(SButton).IsFocusable(false)
            .ButtonStyle(FCoreStyle::Get(),TEXT("NoBorder"))
            .ContentPadding(FMargin(0))
            .Visibility_Lambda([WeakMgr,Action](){
                const auto* Clip=WeakMgr.IsValid()?WeakMgr->ReviewGraphic():nullptr;
                return Clip && (Action< -1 || Clip->Switchable())?EVisibility::Visible:EVisibility::Collapsed;
            })
            .OnClicked_Lambda([WeakMgr,Action](){
                if (WeakMgr.IsValid())
                {
                    if (Action==-5) WeakMgr->NudgeReview(-1);
                    else if (Action==-4) WeakMgr->NudgeReview(1);
                    else if (Action==-3) WeakMgr->RepeatReview();
                    else if (Action==-2) WeakMgr->HoldReview();
                    else WeakMgr->SetReviewView(Action);
                }
                return FReply::Handled();
            })
            [
                SNew(SBorder).BorderImage(FYFStyle::RoundedBrush(5.f)).Padding(FMargin(10,7))
                .BorderBackgroundColor_Lambda([WeakMgr,Action](){
                    const auto* Clip=WeakMgr.IsValid()?WeakMgr->ReviewGraphic():nullptr;
                    const bool Selected=Clip && ((Action>=-1 && Action==Clip->Official) || (Action==-2 && Clip->Held));
                    return FSlateColor(Selected?FYFStyle::Violet():FYFStyle::WithAlpha(FYFStyle::NavyDeep(),.94f));
                })
                [
                    SNew(STextBlock).Font(FYFStyle::Font(10,true)).ColorAndOpacity(FLinearColor::White)
                    .Text_Lambda([WeakMgr,Action,Label](){
                        const auto* Clip=WeakMgr.IsValid()?WeakMgr->ReviewGraphic():nullptr;
                        return FText::FromString(Action==-2 && Clip && Clip->Held?TEXT("继续"):Label);
                    })
                ]
            ]
        ];
    };
    Tool(-1,TEXT("1 转播")); Tool(0,TEXT("6 主裁")); Tool(1,TEXT("7 第一助理"));
    Tool(2,TEXT("8 第二助理")); Tool(3,TEXT("9 第四官员"));
    Tool(-5,TEXT("前一帧")); Tool(-2,TEXT("暂停")); Tool(-4,TEXT("后一帧")); Tool(-3,TEXT("重看"));
    Overlay->AddSlot().HAlign(HAlign_Fill).VAlign(VAlign_Top).Padding(16,16,164,0)
    [
        ReplayTools
    ];
    Overlay->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(0,16,20,0)
    [
        SNew(SYFNeoButton).Label(TEXT("跳过回放  ↵")).FontSize(11).MinHeight(35)
        .Variant(EYFButtonVariant::Cream).ContentPadding(FMargin(14,6))
        .Visibility_Lambda([WeakMgr](){
            const auto* Clip=WeakMgr.IsValid()?WeakMgr->ReviewGraphic():nullptr;
            return Clip && Clip->ShowOverlay()?EVisibility::Visible:EVisibility::Collapsed;
        })
        .OnClicked(FOnClicked::CreateLambda([WeakMgr](){
            if (WeakMgr.IsValid()) WeakMgr->SkipReview();
            return FReply::Handled();
        }))
    ];
	} // end if (!bShowModalOverlay)

	// 8) Modal Overlays: Pause / Half-Time Settlement / Full-Time Settlement
	if (bIsFullTime)
	{
		Overlay->AddSlot() [ YFBuildMatchSettlementOverlay(Ctx, false) ];
	}
	else if (bIsHalfTime)
	{
		Overlay->AddSlot() [ YFBuildMatchSettlementOverlay(Ctx, true) ];
	}
	else if (Mgr->IsMatchPaused())
	{
		Overlay->AddSlot() [ YFBuildPauseOverlay(Ctx) ];
	}

	// Keep the screen opaque across both the HUD rebuild and the first panel frame.
	Overlay->AddSlot()
	[
		SNew(SBorder)
		.BorderImage(FYFStyle::WhiteBrush())
		.BorderBackgroundColor_Lambda([WeakMgr]()
		{
			const float A = WeakMgr.IsValid() ? WeakMgr->GetSubFadeAlpha() : 0.f;
			return FLinearColor(0.f, 0.f, 0.f, FMath::Clamp(A, 0.f, 1.f));
		})
		.Visibility_Lambda([WeakMgr]()
		{
			if (!WeakMgr.IsValid()) return EVisibility::Collapsed;
			return WeakMgr->GetSubFadeAlpha() > 0.005f ? EVisibility::Visible : EVisibility::Collapsed;
		})
	];

	return Overlay;
}
