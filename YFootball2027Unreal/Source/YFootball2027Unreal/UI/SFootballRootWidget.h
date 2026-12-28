#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SLeafWidget.h"
#include "Data/FootballTypes.h"
#include "UI/YFViews.h"

class UYFootballGameInstance;
class AFootballMatchManager;
class UTexture2D;

/** Custom 60fps 2D vector pitch radar minimap for live 3D matches */
class SFootballPitchRadar : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SFootballPitchRadar) {}
		SLATE_ARGUMENT(TWeakObjectPtr<AFootballMatchManager>, MatchManager)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override { return FVector2D(288.f, 186.f); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	TWeakObjectPtr<AFootballMatchManager> MatchManagerPtr;
};

/** Subtle translucent graph-paper overlay tint for secondary workbench pages */
class SYFGridBackdrop : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SYFGridBackdrop) {}
	SLATE_END_ARGS()

	void Construct(const FArguments&) {}
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(100.f, 100.f); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
};

/** Master Slate Root UI — Neo-Brutalist modular shell + Live 3D Match Broadcast HUD */
class SFootballRootWidget : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SFootballRootWidget) {}
		SLATE_ARGUMENT(TWeakObjectPtr<UYFootballGameInstance>, GameInstance)
		SLATE_ARGUMENT(TWeakObjectPtr<AFootballMatchManager>, MatchManager)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual ~SFootballRootWidget() override;
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

	void RefreshAllUI();
	void NavigateTo(EYFPage Page);
	void SetToast(const FString& Msg, bool bError = false);
	void OpenAuthModal(bool bRegister = false);
	void OpenPlayerDetailPage(int32 OwnedIdx, int32 SlotIdx = -1);
	void OpenPlayerProgressionPage(int32 OwnedIdx, int32 SlotIdx = -1);
	void RegisterHubWings(TSharedPtr<SWidget> LeftWing, TSharedPtr<SWidget> RightWing);
	void StartMatchFromUI(bool bHumanControl);

	const FSlateBrush* GetCardBrush(const FString& CardFile);
	const FSlateBrush* GetBannerBrush(const FString& BannerFile);
	const FSlateBrush* GetSquadBrush(const FString& SquadFile);
	const FSlateBrush* GetHubBrush(const FString& HubFile);
	const FSlateBrush* GetCrestBrush(const FString& RelCrestPath);
	const FSlateBrush* GetRemoteBrush(const FString& UrlOrPath);

private:
	TWeakObjectPtr<UYFootballGameInstance> GIPtr;
	TWeakObjectPtr<AFootballMatchManager> MatchMgrPtr;

	FYFUIState UIState;
	TMap<FString, TSharedPtr<FSlateBrush>> DynamicCardBrushes;
	TMap<FString, TSharedPtr<FSlateBrush>> DynamicBannerBrushes;
	TMap<FString, TSharedPtr<FSlateBrush>> DynamicSquadBrushes;
	TMap<FString, TSharedPtr<FSlateBrush>> DynamicHubBrushes;
	TMap<FString, TSharedPtr<FSlateBrush>> DynamicCrestBrushes;
	TMap<FString, TSharedPtr<FSlateBrush>> DynamicRemoteBrushes;
	TSharedPtr<SBox> ContentHost;
	TSharedPtr<SWidget> HubLeftWingWidget;
	TSharedPtr<SWidget> HubRightWingWidget;

	FDelegateHandle DataUpdatedHandle;
	FDelegateHandle GachaDoneHandle;
	FDelegateHandle AuthDoneHandle;

	FYFViewCtx MakeCtx();
	TSharedRef<SWidget> BuildRootLayout();
	TSharedRef<SWidget> BuildAuthModalOverlay();
	void UpdateHubSlideTransforms();

	bool bLastWasTour = false;
	bool bLastWasLiveMatch = false;
	bool bLastWasHalfTime = false;
	bool bLastWasFullTime = false;
	bool bLastWasPaused = false;
	uint32 LastMatchUIRevision = 0;
	bool bPendingRefresh = false;
	bool bAppliedEditorGachaPreview = false;
	bool bAppliedEditorMatchPreview = false;
#if WITH_EDITOR
	bool bMatchShotSeqActive = false;
	int32 MatchShotStep = -1;
	int32 MatchShotWaitFrames = 0;
	FString MatchShotDir;
	void SetupMatchPreviewState(const FString& StateName);
	bool SaveRootScreenshot(const FString& FileName);
#endif
	double ToastClearAt = 0.0;
};
