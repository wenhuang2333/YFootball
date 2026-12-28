#include "UI/SFootballRootWidget.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Data/FootballVenues.h"
#include "YFootball2027Unreal.h"
#include "UI/FYFStyle.h"
#include "Data/YFootballGameInstance.h"
#include "Data/FootballTactics.h"
#include "Data/FootballTeamSpirit.h"
#include "Match3D/FootballMatchManager.h"
#include "Match3D/FootballGachaStageActor.h"
#include "Match3D/MatchdayAtmosphere.h"
#include "Kismet/GameplayStatics.h"
#include "Styling/CoreStyle.h"
#include "Rendering/DrawElements.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Engine/Texture2D.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Containers/Ticker.h"
#include "Framework/Application/SlateApplication.h"
#include "ImageUtils.h"
#include "Engine/Engine.h"

// ============================================================================
// SYFGridBackdrop — Subtle Neo-Brutalist Drafting Grid (50% translucent)
// ============================================================================
int32 SYFGridBackdrop::OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&,
	FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle&, bool) const
{
	const FVector2D Sz = Geo.GetLocalSize();
	const FSlateBrush* W = FYFStyle::WhiteBrush();
		// Minimum cream backdrop — light warm wash behind frosted cards
		FSlateDrawElement::MakeBox(Out, LayerId, Geo.ToPaintGeometry(), W, ESlateDrawEffect::None, FYFStyle::WithAlpha(FYFStyle::BgCream(), 0.28f));
	++LayerId;
	const FLinearColor LineCol = FYFStyle::WithAlpha(FYFStyle::Navy(), 0.055f);
	constexpr float Step = 32.f;
	for (float X = 0.f; X < Sz.X; X += Step)
	{
		FSlateDrawElement::MakeLines(Out, LayerId, Geo.ToPaintGeometry(), TArray<FVector2D>{ { X, 0.f }, { X, Sz.Y } }, ESlateDrawEffect::None, LineCol, true, 1.f);
	}
	for (float Y = 0.f; Y < Sz.Y; Y += Step)
	{
		FSlateDrawElement::MakeLines(Out, LayerId, Geo.ToPaintGeometry(), TArray<FVector2D>{ { 0.f, Y }, { Sz.X, Y } }, ESlateDrawEffect::None, LineCol, true, 1.f);
	}
	return LayerId + 1;
}

// ============================================================================
// FYFViewCtx forwarding
// ============================================================================
const FSlateBrush* FYFViewCtx::GetCardBrush(const FString& CardFile) const { return Root ? Root->GetCardBrush(CardFile) : FYFStyle::WhiteBrush(); }
const FSlateBrush* FYFViewCtx::GetBannerBrush(const FString& BannerFile) const { return Root ? Root->GetBannerBrush(BannerFile) : nullptr; }
const FSlateBrush* FYFViewCtx::GetSquadBrush(const FString& SquadFile) const { return Root ? Root->GetSquadBrush(SquadFile) : nullptr; }
const FSlateBrush* FYFViewCtx::GetHubBrush(const FString& HubFile) const { return Root ? Root->GetHubBrush(HubFile) : nullptr; }
const FSlateBrush* FYFViewCtx::GetCrestBrush(const FString& RelCrestPath) const { return Root ? Root->GetCrestBrush(RelCrestPath) : nullptr; }
const FSlateBrush* FYFViewCtx::GetRemoteBrush(const FString& UrlOrPath) const { return Root ? Root->GetRemoteBrush(UrlOrPath) : FYFStyle::WhiteBrush(); }
void FYFViewCtx::Navigate(EYFPage Page) const { if (Root) Root->NavigateTo(Page); }
void FYFViewCtx::OpenPlayerDetail(int32 OwnedIdx, int32 SlotIdx) const { if (Root) Root->OpenPlayerDetailPage(OwnedIdx, SlotIdx); }
void FYFViewCtx::OpenPlayerProgression(int32 OwnedIdx, int32 SlotIdx) const { if (Root) Root->OpenPlayerProgressionPage(OwnedIdx, SlotIdx); }
void FYFViewCtx::RegisterHubWings(TSharedPtr<SWidget> LeftWing, TSharedPtr<SWidget> RightWing) const { if (Root) Root->RegisterHubWings(MoveTemp(LeftWing), MoveTemp(RightWing)); }
void FYFViewCtx::Refresh() const { if (Root) Root->RefreshAllUI(); }
void FYFViewCtx::Toast(const FString& Msg, bool bError) const { if (Root) Root->SetToast(Msg, bError); }
void FYFViewCtx::OpenAuth(bool bRegister) const { if (Root) Root->OpenAuthModal(bRegister); }
void FYFViewCtx::StartMatch(bool bHumanControl) const { if (Root) Root->StartMatchFromUI(bHumanControl); }

// ============================================================================
// SFootballRootWidget
// ============================================================================
void SFootballRootWidget::Construct(const FArguments& InArgs)
{
	GIPtr = InArgs._GameInstance;
	MatchMgrPtr = InArgs._MatchManager;
	GAreScreenMessagesEnabled = false;

	if (GIPtr.IsValid())
	{
		UIState.AuthServerUrl = GIPtr->GetServerUrl();
		DataUpdatedHandle = GIPtr->OnDataUpdated.AddLambda([this]() { bPendingRefresh = true; });
		GachaDoneHandle = GIPtr->OnGachaCompleted.AddLambda([this](bool bOk, const TArray<FGachaPullResult>& Res, const FString& Msg)
		{
			UIState.bGachaPullPending = false;
			if (bOk && Res.Num() > 0)
			{
				UIState.LastGachaResults = Res;
				if (MatchMgrPtr.IsValid())
				{
					MatchMgrPtr->StartGachaShowcase(Res);
					if (AFootballGachaStageActor* Stage = MatchMgrPtr->GetGachaStage())
					{
						Stage->OnCloseupChanged.BindLambda([this](int32 PlayerIdx)
						{
							UIState.GachaCloseupIdx = PlayerIdx;
							bPendingRefresh = true;
						});
						Stage->OnSequenceFinished.BindLambda([this]()
						{
							UIState.bGachaAnimating = false;
							UIState.GachaCloseupIdx = -1;
							if (MatchMgrPtr.IsValid()) MatchMgrPtr->EnterHubMode();
							UIState.CurrentPage = EYFPage::GachaSettlement;
							bPendingRefresh = true;
						});
					}
					UIState.bGachaAnimating = true;
					UIState.GachaCloseupIdx = -1;
				}
				else
				{
					UIState.CurrentPage = EYFPage::GachaSettlement;
				}
			}
			else if (!Msg.IsEmpty())
			{
				SetToast(Msg, !bOk);
			}
			bPendingRefresh = true;
		});
		AuthDoneHandle = GIPtr->OnAuthCompleted.AddLambda([this](bool bOk, const FString& Msg)
		{
			UIState.AuthMessage = Msg;
			UIState.bAuthMsgIsError = !bOk;
			if (bOk)
			{
				UIState.bShowAuthModal = false;
				if (GIPtr.IsValid() && !GIPtr->bClubSelected)
				{
					UIState.bShowClubPickerModal = true;
					UIState.PickerLeagueId = TEXT("113");
					UIState.PickerClubId.Reset();
				}
				if (FParse::Param(FCommandLine::Get(), TEXT("YFSpiritDemo")) && GIPtr.IsValid())
				{
					GIPtr->ClubSpiritState.WinStreak = 5;
					GIPtr->ClubSpiritState.ActiveSpirits.Reset();
					YFTeamSpirit::GrantSpirit(GIPtr->ClubSpiritState, YFTeamSpirit::ID_PressAdvantage);
					if (auto* A = YFTeamSpirit::FindActive(GIPtr->ClubSpiritState, YFTeamSpirit::ID_PressAdvantage)) A->ProgressCount = 2;
					YFTeamSpirit::GrantSpirit(GIPtr->ClubSpiritState, YFTeamSpirit::ID_LongAwaitedWin);
					UIState.bShowClubProfileModal = true;
				}
				if (FParse::Param(FCommandLine::Get(), TEXT("YFProgDemo")) && GIPtr.IsValid() && GIPtr->OwnedPlayers.Num() > 0)
				{
					FFootballPlayerCard& DP = GIPtr->OwnedPlayers[0];
					YFTactics::EnsureCardDefaults(DP);
					if (DP.AllocBuckets.Num() == 8 && DP.AllocBuckets[0] == 0) DP.AllocBuckets[0] = 2;
					UIState.ProgPlayerOwnedIdx = 0;
					UIState.ProgBaselineBuckets = DP.AllocBuckets;
					UIState.ProgBaselineSkillPoints = DP.SkillPoints;
					UIState.ProgDraftBuckets = DP.AllocBuckets;
					UIState.ProgDraftBuckets[0] = FMath::Max(0, UIState.ProgDraftBuckets[0] - 1);
					UIState.ProgDraftBuckets[1] = UIState.ProgDraftBuckets[1] + 2;
					UIState.ProgDraftBuckets[2] = UIState.ProgDraftBuckets[2] + 1;
					UIState.ProgDraftSkillPoints = FMath::Max(0, DP.SkillPoints - 2);
					UIState.bProgDraftActive = true;
				}
			}
			SetToast(Msg, !bOk);
			bPendingRefresh = true;
		});

		// Optional command-line real HTTP login + initial page for automated verification
		FString CmdPage, CmdUser, CmdPass;
		if (FParse::Value(FCommandLine::Get(), TEXT("YFPage="), CmdPage))
		{
			if (CmdPage == TEXT("locker")) UIState.CurrentPage = EYFPage::Locker;
			else if (CmdPage == TEXT("squad")) UIState.CurrentPage = EYFPage::Squad;
			else if (CmdPage == TEXT("league")) UIState.CurrentPage = EYFPage::League;
			else if (CmdPage == TEXT("events")) UIState.CurrentPage = EYFPage::Events;
			else if (CmdPage == TEXT("academy")) UIState.CurrentPage = EYFPage::Academy3D;
			else if (CmdPage == TEXT("market")) UIState.CurrentPage = EYFPage::Market;
			else if (CmdPage == TEXT("finance")) UIState.CurrentPage = EYFPage::Finance;
			else if (CmdPage == TEXT("training")) UIState.CurrentPage = EYFPage::Training;
			else if (CmdPage == TEXT("detail")) { UIState.CurrentPage = EYFPage::PlayerDetail; UIState.DetailPlayerOwnedIdx = 0; }
			else if (CmdPage == TEXT("prog")) { UIState.CurrentPage = EYFPage::PlayerProgression; UIState.ProgPlayerOwnedIdx = 0; UIState.bProgDraftActive = false; }
			else if (CmdPage == TEXT("auth")) UIState.bShowAuthModal = true;
#if WITH_EDITOR
			else if (CmdPage == TEXT("register"))
			{
				UIState.bShowAuthModal = UIState.bAuthRegisterMode = true;
				FParse::Value(FCommandLine::Get(), TEXT("YFRegisterVenue="), UIState.RegisterVenue);
			}
#endif
		}
		FString CmdDetailPlayer;
		if (FParse::Value(FCommandLine::Get(), TEXT("YFDetailPlayer="), CmdDetailPlayer) && GIPtr.IsValid())
		{
			for (int32 i = 0; i < GIPtr->OwnedPlayers.Num(); ++i)
			{
				const auto& OP = GIPtr->OwnedPlayers[i];
				if (OP.NameEN.Contains(CmdDetailPlayer, ESearchCase::IgnoreCase) || OP.NameCN.Contains(CmdDetailPlayer, ESearchCase::IgnoreCase))
				{
					UIState.DetailPlayerOwnedIdx = i;
					UIState.ProgPlayerOwnedIdx = i;
					break;
				}
			}
		}
		if (FParse::Param(FCommandLine::Get(), TEXT("YFHubPanorama"))) { UIState.bHubPanoramaMode = true; UIState.HubSlideProgress = 1.f; }
		if (FParse::Param(FCommandLine::Get(), TEXT("YFCalendarModal"))) { UIState.bShowCalendarModal = true; }
		if (FParse::Param(FCommandLine::Get(), TEXT("YFWeatherModal"))) { UIState.bShowWeatherModal = true; }
		if (FParse::Param(FCommandLine::Get(), TEXT("YFClubModal"))) { UIState.bShowClubProfileModal = true; }
		if (FParse::Param(FCommandLine::Get(), TEXT("YFProgDemo")))
		{
			UIState.CurrentPage = EYFPage::PlayerProgression;
			UIState.ProgPlayerOwnedIdx = 0;
		}
		FString CmdDrawer;
		if (FParse::Value(FCommandLine::Get(), TEXT("YFSquadDrawer="), CmdDrawer))
		{
			if (CmdDrawer == TEXT("bench")) UIState.SquadDrawer = ESquadDrawerMode::Bench;
			else if (CmdDrawer == TEXT("locker")) UIState.SquadDrawer = ESquadDrawerMode::Locker;
		}
		if (FParse::Param(FCommandLine::Get(), TEXT("YFCoachModal"))) UIState.bShowCoachModal = true;
#if WITH_EDITOR
        if (FParse::Param(FCommandLine::Get(), TEXT("YFShirtPanel")) &&
            FParse::Param(FCommandLine::Get(), TEXT("YFUseStarterDB")) && GIPtr.IsValid() && GIPtr->StartingXI.Num()==11)
        {
            UIState.bShowCoachModal = UIState.bShirtPanel = true;
            UIState.ShirtSelection=GIPtr->StartingXI[9];
            UIState.ShirtChoice=GIPtr->ShirtNumber(GIPtr->StartingXI[7]);
        }
#endif
		if (FParse::Param(FCommandLine::Get(), TEXT("YFEditPos"))) UIState.bSquadEditPositions = true;
		if (FParse::Param(FCommandLine::Get(), TEXT("YFPlayerPopup")))
		{
			UIState.SquadPopupSlotIdx = 9;
			UIState.SquadPopupOwnedIdx = GIPtr->StartingXI.IsValidIndex(9) ? GIPtr->StartingXI[9] : 0;
		}
		FString CmdPopupMode, CmdDetailMode;
		if (FParse::Value(FCommandLine::Get(), TEXT("YFPopupMode="), CmdPopupMode)) UIState.SquadPopupMode = FCString::Atoi(*CmdPopupMode);
		if (FParse::Value(FCommandLine::Get(), TEXT("YFDetailMode="), CmdDetailMode)) UIState.DetailBottomMode = FCString::Atoi(*CmdDetailMode);
#if WITH_EDITOR
		if (FParse::Param(FCommandLine::Get(), TEXT("YFCoachOff"))) UIState.bDetailHighlightCoach = false;
		if (FParse::Param(FCommandLine::Get(), TEXT("YFOpenClubPicker"))) UIState.bShowClubPickerModal = true;
		FString CmdPickLeague, CmdPickClub;
		if (FParse::Value(FCommandLine::Get(), TEXT("YFPickLeague="), CmdPickLeague)) UIState.PickerLeagueId = CmdPickLeague;
		if (FParse::Value(FCommandLine::Get(), TEXT("YFPickClub="), CmdPickClub) && GIPtr.IsValid())
		{
			FString Err;
			const FString LId = !CmdPickLeague.IsEmpty() ? CmdPickLeague : UIState.PickerLeagueId;
			GIPtr->SelectLeagueAndClub(LId, CmdPickClub, false, Err);
			UIState.PickerClubId = CmdPickClub;
		}
#endif
		if (FParse::Value(FCommandLine::Get(), TEXT("YFLoginUser="), CmdUser) && FParse::Value(FCommandLine::Get(), TEXT("YFLoginPass="), CmdPass))
		{
			GIPtr->LoginPlayer(CmdUser, CmdPass);
		}
		FString CmdMarketTab;
		if (FParse::Value(FCommandLine::Get(), TEXT("YFMarketTab="), CmdMarketTab))
		{
			UIState.MarketTab = FCString::Atoi(*CmdMarketTab);
		}
	}

	ChildSlot
	[
		SAssignNew(ContentHost, SBox)
	];
	RefreshAllUI();
}

SFootballRootWidget::~SFootballRootWidget()
{
	if (GIPtr.IsValid())
	{
		GIPtr->OnDataUpdated.Remove(DataUpdatedHandle);
		GIPtr->OnGachaCompleted.Remove(GachaDoneHandle);
		GIPtr->OnAuthCompleted.Remove(AuthDoneHandle);
	}
}

void SFootballRootWidget::Tick(const FGeometry& Geo, const double Now, const float Dt)
{
	SCompoundWidget::Tick(Geo, Now, Dt);
	// Smooth cubic slide animation for Hub dual sidebars -> Panorama mode
	const float TargetSlide = (UIState.CurrentPage == EYFPage::Hub && UIState.bHubPanoramaMode) ? 1.f : 0.f;
	if (!FMath::IsNearlyEqual(UIState.HubSlideProgress, TargetSlide, 0.002f))
	{
		UIState.HubSlideProgress = FMath::FInterpConstantTo(UIState.HubSlideProgress, TargetSlide, Dt, 3.4f);
		UpdateHubSlideTransforms();
	}
	else if (UIState.HubSlideProgress != TargetSlide)
	{
		UIState.HubSlideProgress = TargetSlide;
		UpdateHubSlideTransforms();
	}
	if (ToastClearAt > 0.0 && Now >= ToastClearAt)
	{
		ToastClearAt = 0.0;
		UIState.ToastMsg.Reset();
		bPendingRefresh = true;
	}
	// Matchmaking sequence timer: Search (1.6s) -> Found Reveal (1.4s) -> Full-screen Pre-Match Lineup
	if (UIState.bMatchmakingActive)
	{
		UIState.MatchmakingTimer += Dt;
		if (!UIState.bMatchmakingFound && UIState.MatchmakingTimer >= 1.6f)
		{
			UIState.bMatchmakingFound = true;
			bPendingRefresh = true;
		}
		else if (UIState.bMatchmakingFound && UIState.MatchmakingTimer >= 3.0f)
		{
			UIState.bMatchmakingActive = false;
			UIState.bMatchmakingFound = false;
			UIState.bPreMatchHumanControl = UIState.bMatchmakingHumanControl;
			UIState.SquadDrawer = ESquadDrawerMode::Bench;
			UIState.bSquadEditPositions = false;
			UIState.SquadPopupOwnedIdx = -1;
			UIState.CurrentPage = EYFPage::PreMatchLineup;
			bPendingRefresh = true;
		}
	}
	if (MatchMgrPtr.IsValid())
	{
#if WITH_EDITOR
		if (!bAppliedEditorMatchPreview)
		{
			FString MatchPreviewCmd;
			if (FParse::Value(FCommandLine::Get(), TEXT("YFMatchPreview="), MatchPreviewCmd) && GIPtr.IsValid())
			{
				bAppliedEditorMatchPreview = true;
				if (FParse::Param(FCommandLine::Get(), TEXT("YFUseStarterDB")) &&
					FParse::Param(FCommandLine::Get(), TEXT("YFChemistryReview")))
				{
					GIPtr->ReviewChemistry();
				}
				if (FParse::Param(FCommandLine::Get(), TEXT("YFPreviewRealClub")))
				{
					bool bSetHome = false;
					for (const TCHAR* WantHome : { TEXT("利物浦"), TEXT("阿森纳"), TEXT("巴塞罗那"), TEXT("曼联"), TEXT("曼城") })
					{
						for (const auto& C : GIPtr->LeagueClubs)
						{
							const FString ResolvedCrest = !C.UECrest.IsEmpty() ? C.UECrest : GIPtr->ResolveClubCrestPathByName(C.NameCN);
							if (C.NameCN.Contains(WantHome) && !ResolvedCrest.IsEmpty() && ResolvedCrest != TEXT("crest_empty.png"))
							{
								GIPtr->UserClubNumericId = C.Id;
								GIPtr->UserClubNameCN = C.NameCN;
								bSetHome = true;
								UE_LOG(LogYFootball, Display, TEXT("[YFPreviewRealClub] Home=%s (id=%d, crest=%s)"), *C.NameCN, C.Id, *ResolvedCrest);
								break;
							}
						}
						if (bSetHome) break;
					}
					for (const auto& C : GIPtr->LeagueClubs)
					{
						const FString ResolvedCrest = !C.UECrest.IsEmpty() ? C.UECrest : GIPtr->ResolveClubCrestPathByName(C.NameCN);
						if (C.NameCN.Contains(TEXT("皇家马德里")) && !ResolvedCrest.IsEmpty() && ResolvedCrest != TEXT("crest_empty.png"))
						{
							GIPtr->ActiveOpponentClubId = C.Id;
							UE_LOG(LogYFootball, Display, TEXT("[YFPreviewRealClub] Away=%s (id=%d, crest=%s)"), *C.NameCN, C.Id, *ResolvedCrest);
							break;
						}
					}
				}
				MatchMgrPtr->PrepareMatchMetadata(GIPtr->ActiveOpponentClubId);
				FParse::Value(FCommandLine::Get(), TEXT("YFMatchShotDir="), MatchShotDir);
				if (MatchPreviewCmd == TEXT("all") && !MatchShotDir.IsEmpty())
				{
					IFileManager::Get().MakeDirectory(*MatchShotDir, true);
					bMatchShotSeqActive = true;
					MatchShotStep = 0;
					MatchShotWaitFrames = 30;
					SetupMatchPreviewState(TEXT("matching"));
				}
				else
				{
					SetupMatchPreviewState(MatchPreviewCmd);
					if (!MatchShotDir.IsEmpty())
					{
						IFileManager::Get().MakeDirectory(*MatchShotDir, true);
						bMatchShotSeqActive = true;
						MatchShotStep = 999; // single shot mode
						MatchShotWaitFrames = (MatchPreviewCmd == TEXT("hud") || MatchPreviewCmd == TEXT("sub")) ? 80 : 25;
					}
				}
			}
		}
		if (bMatchShotSeqActive)
		{
			static const TCHAR* SeqStates[] = {
				TEXT("matching"), TEXT("matched"), TEXT("prematch"),
				TEXT("hud"), TEXT("sub"), TEXT("pause"),
				TEXT("pause_squad"), TEXT("pause_stats"),
				TEXT("ht_overview"), TEXT("ft_overview"),
				TEXT("ft_stats"), TEXT("ft_events"),
				TEXT("ft_ratings"), TEXT("ft_finance")
			};
			constexpr int32 NumSeq = UE_ARRAY_COUNT(SeqStates);
			if (MatchShotWaitFrames > 0)
			{
				--MatchShotWaitFrames;
			}
			else if (MatchShotStep == 999)
			{
				MatchShotWaitFrames = 999999; // prevent re-entry
				FString SingleName;
				FParse::Value(FCommandLine::Get(), TEXT("YFMatchPreview="), SingleName);
				TWeakPtr<SFootballRootWidget> WeakSelf = StaticCastSharedRef<SFootballRootWidget>(AsShared());
				FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakSelf, SingleName](float)
				{
					if (TSharedPtr<SFootballRootWidget> Self = WeakSelf.Pin())
					{
						Self->SaveRootScreenshot(SingleName + TEXT(".png"));
						Self->bMatchShotSeqActive = false;
						FPlatformMisc::RequestExit(false);
					}
					return false;
				}));
			}
			else if (MatchShotStep >= 0 && MatchShotStep < NumSeq)
			{
				MatchShotWaitFrames = 999999; // prevent re-entry until core ticker completes
				const int32 CurStep = MatchShotStep;
				const FString ShotFile = FString::Printf(TEXT("%02d_%s.png"), CurStep + 1, SeqStates[CurStep]);
				TWeakPtr<SFootballRootWidget> WeakSelf = StaticCastSharedRef<SFootballRootWidget>(AsShared());
				FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakSelf, CurStep, ShotFile](float)
				{
					static const TCHAR* InnerSeqStates[] = {
						TEXT("matching"), TEXT("matched"), TEXT("prematch"),
						TEXT("hud"), TEXT("sub"), TEXT("pause"),
						TEXT("pause_squad"), TEXT("pause_stats"),
						TEXT("ht_overview"), TEXT("ft_overview"),
						TEXT("ft_stats"), TEXT("ft_events"),
						TEXT("ft_ratings"), TEXT("ft_finance")
					};
					constexpr int32 InnerNum = UE_ARRAY_COUNT(InnerSeqStates);
					if (TSharedPtr<SFootballRootWidget> Self = WeakSelf.Pin())
					{
						Self->SaveRootScreenshot(ShotFile);
						const int32 NextStep = CurStep + 1;
						Self->MatchShotStep = NextStep;
						if (NextStep >= InnerNum)
						{
							Self->bMatchShotSeqActive = false;
							FPlatformMisc::RequestExit(false);
						}
						else
						{
							const FString NextState = InnerSeqStates[NextStep];
							Self->SetupMatchPreviewState(NextState);
							Self->MatchShotWaitFrames = (NextState == TEXT("hud")) ? 70 : ((NextState == TEXT("sub")) ? 10 : 8);
						}
					}
					return false;
				}));
			}
		}
		if (!bAppliedEditorGachaPreview)
		{
			bAppliedEditorGachaPreview = true;
			FString GachaStageCmd;
			if (FParse::Value(FCommandLine::Get(), TEXT("YFGachaStage="), GachaStageCmd) && GIPtr.IsValid() && GIPtr->AllPoolPlayers.Num() > 0)
			{
				int32 PullN = 10;
				FParse::Value(FCommandLine::Get(), TEXT("YFGachaPull="), PullN);
				PullN = (PullN == 1) ? 1 : 10;
				int32 GachaIdx = 0;
				FParse::Value(FCommandLine::Get(), TEXT("YFGachaIdx="), GachaIdx);

				// Pick deterministic players covering 5★, 4★, 3★, 2★, 1★ + fallback blank crest!
				TArray<FGachaPullResult> Sample;
				auto PickStar = [&](int32 Star, bool bPreferMissingCrest = false)
				{
					for (const auto& P : GIPtr->AllPoolPlayers)
					{
						if (P.Star == Star)
						{
							if (bPreferMissingCrest && GIPtr->ResolveClubCrestPathByName(P.ClubCN) != TEXT("crest_empty.png")) continue;
							FGachaPullResult R; R.Player = P; Sample.Add(R); return true;
						}
					}
					return false;
				};
				if (PullN == 1)
				{
					if (!PickStar(5)) { FGachaPullResult R; R.Player = GIPtr->AllPoolPlayers[0]; Sample.Add(R); }
				}
				else
				{
					PickStar(5); PickStar(4); PickStar(3); PickStar(2); PickStar(1);
					PickStar(2, true); // ensure blank shield crest sample!
					// If starter DB has no 3-star card, promote one preview entry to 3★ to visually verify warm bronze tier
					bool bHas3 = false;
					for (const auto& S : Sample) if (S.Player.Star == 3) { bHas3 = true; break; }
					if (!bHas3 && Sample.Num() >= 3) Sample[2].Player.Star = 3;
					for (int32 i = 0; i < GIPtr->AllPoolPlayers.Num() && Sample.Num() < PullN; ++i)
					{
						bool bDup = false;
						for (const auto& S : Sample) if (S.Player.Id == GIPtr->AllPoolPlayers[i].Id) { bDup = true; break; }
						if (!bDup) { FGachaPullResult R; R.Player = GIPtr->AllPoolPlayers[i]; Sample.Add(R); }
					}
					if (Sample.Num() >= 4) Sample[3].Player.ClubCN = TEXT("无俱乐部"); // explicitly preview crest_empty.png!
				}
				UIState.LastGachaResults = Sample;
				if (GachaStageCmd == TEXT("settlement"))
				{
					UIState.CurrentPage = EYFPage::GachaSettlement;
					bPendingRefresh = true;
				}
				else
				{
					MatchMgrPtr->StartGachaShowcase(Sample);
					if (AFootballGachaStageActor* Stage = MatchMgrPtr->GetGachaStage())
					{
						Stage->OnCloseupChanged.BindLambda([this](int32 PlayerIdx) { UIState.GachaCloseupIdx = PlayerIdx; bPendingRefresh = true; });
						Stage->OnSequenceFinished.BindLambda([this]() { UIState.bGachaAnimating = false; UIState.GachaCloseupIdx = -1; if (MatchMgrPtr.IsValid()) MatchMgrPtr->EnterHubMode(); UIState.CurrentPage = EYFPage::GachaSettlement; bPendingRefresh = true; });
						Stage->DebugSeekStage(GachaStageCmd, GachaIdx);
						UIState.GachaCloseupIdx = Stage->GetActiveCloseupIndex();
					}
					UIState.bGachaAnimating = true;
					bPendingRefresh = true;
				}
			}
		}
#endif
		const bool bGachaLive = (MatchMgrPtr->GetViewMode() == EAppViewMode::GachaShowcase);
		if (bGachaLive)
		{
			const int32 CurCloseup = MatchMgrPtr->GetGachaCloseupIndex();
			if (CurCloseup != UIState.GachaCloseupIdx)
			{
				UIState.GachaCloseupIdx = CurCloseup;
				bPendingRefresh = true;
			}
		}
		else if (UIState.bGachaAnimating)
		{
			UIState.bGachaAnimating = false;
			UIState.GachaCloseupIdx = -1;
			bPendingRefresh = true;
		}
		const bool bLive = (MatchMgrPtr->GetViewMode() == EAppViewMode::Live3DMatch);
		const bool bTour = MatchMgrPtr->GetViewMode()==EAppViewMode::VenueTour;
        if(bTour!=bLastWasTour) { bLastWasTour=bTour; bPendingRefresh=true; }
        const bool bDrill = (MatchMgrPtr->GetViewMode() == EAppViewMode::TrainingPenalty || MatchMgrPtr->GetViewMode() == EAppViewMode::TrainingCorner);
		const bool bShowResult = bLive && !MatchMgrPtr->WaitingForPeriodPanel();
		const bool bHT = bShowResult && (MatchMgrPtr->GetSimWorld().Phase == YSim::EMatchPhase::HalfTime);
		const bool bFT = bShowResult && (MatchMgrPtr->GetSimWorld().Phase == YSim::EMatchPhase::FullTime);
		const bool bPaused = bLive && MatchMgrPtr->IsMatchPaused();
		const uint32 CurRev = MatchMgrPtr->GetMatchUIRevision();
		if (bLive != bLastWasLiveMatch || bHT != bLastWasHalfTime || bFT != bLastWasFullTime || bPaused != bLastWasPaused || ((bLive && bPaused) || bDrill) && CurRev != LastMatchUIRevision)
		{
			bLastWasLiveMatch = bLive;
            if (bHT && !bLastWasHalfTime && MatchMgrPtr->GetSimWorld().ShootoutDue())
            {
                UIState.bShowHalfTimeSquad=false;
                UIState.SettlementTab=EMatchSettlementTab::Overview;
            }
			bLastWasHalfTime = bHT;
			bLastWasFullTime = bFT;
#if WITH_EDITOR
            if (bPaused && !bLastWasPaused && FParse::Param(FCommandLine::Get(),TEXT("Views46")))
                UIState.PauseSubTab=EPauseSubTab::Camera;
            // Production start tab is unchanged. The single-match capture
            // opens the data comparison after a full game for the clock audit.
            if (bFT && FParse::Param(FCommandLine::Get(),TEXT("Report54")) &&
                !FParse::Param(FCommandLine::Get(),TEXT("Views46")))
                UIState.SettlementTab=EMatchSettlementTab::Stats;
#endif
			bLastWasPaused = bPaused;
			LastMatchUIRevision = CurRev;
			bPendingRefresh = true;
		}
	}
	if (bPendingRefresh)
	{
		bPendingRefresh = false;
		RefreshAllUI();
#if WITH_EDITOR
		if (bMatchShotSeqActive && FSlateApplication::IsInitialized())
		{
			FSlateApplication::Get().InvalidateAllWidgets(true);
		}
#endif
	}
}

FYFViewCtx SFootballRootWidget::MakeCtx()
{
	return FYFViewCtx{ GIPtr.Get(), MatchMgrPtr.Get(), this, &UIState };
}

void SFootballRootWidget::RefreshAllUI()
{
	if (!ContentHost.IsValid()) return;
	ContentHost->SetContent(BuildRootLayout());
}

void SFootballRootWidget::NavigateTo(EYFPage Page)
{
	if (GIPtr.IsValid() && !GIPtr->IsAuthenticated() && Page != EYFPage::Hub)
	{
		OpenAuthModal(false);
		return;
	}
	UIState.CurrentPage = Page;
	if (MatchMgrPtr.IsValid())
	{
		if (Page == EYFPage::Academy3D) MatchMgrPtr->EnterAcademy3DMode();
		else MatchMgrPtr->EnterHubMode();
	}
	if (GIPtr.IsValid() && GIPtr->IsAuthenticated())
	{
		if (Page == EYFPage::Market) GIPtr->RefreshServerPools();
		if (Page == EYFPage::Events) GIPtr->RefreshServerEvents();
	}
	RefreshAllUI();
}

void SFootballRootWidget::SetToast(const FString& Msg, bool bError)
{
	UIState.ToastMsg = Msg;
	UIState.bToastError = bError;
	ToastClearAt = FPlatformTime::Seconds() + 4.5;
	bPendingRefresh = true;
}

void SFootballRootWidget::OpenAuthModal(bool bRegister)
{
	UIState.bShowAuthModal = true;
	UIState.bAuthRegisterMode = bRegister;
	UIState.AuthMessage.Reset();
	if (GIPtr.IsValid()) UIState.AuthServerUrl = GIPtr->GetServerUrl();
	RefreshAllUI();
}

void SFootballRootWidget::OpenPlayerDetailPage(int32 OwnedIdx, int32 SlotIdx)
{
	if (UIState.CurrentPage != EYFPage::PlayerDetail && UIState.CurrentPage != EYFPage::PlayerProgression)
	{
		UIState.DetailReturnPage = UIState.CurrentPage;
	}
	UIState.DetailPlayerOwnedIdx = OwnedIdx;
	UIState.DetailPlayerSlotIdx = SlotIdx;
	UIState.DetailBottomMode = 0;
	UIState.CurrentPage = EYFPage::PlayerDetail;
	RefreshAllUI();
}

void SFootballRootWidget::OpenPlayerProgressionPage(int32 OwnedIdx, int32 SlotIdx)
{
	if (UIState.CurrentPage != EYFPage::PlayerProgression)
	{
		UIState.ProgReturnPage = UIState.CurrentPage;
	}
	UIState.ProgPlayerOwnedIdx = OwnedIdx;
	UIState.ProgPlayerSlotIdx = SlotIdx;
	UIState.bProgDraftActive = false; // Force fresh baseline snapshot upon entering
	UIState.CurrentPage = EYFPage::PlayerProgression;
	RefreshAllUI();
}

void SFootballRootWidget::RegisterHubWings(TSharedPtr<SWidget> LeftWing, TSharedPtr<SWidget> RightWing)
{
	HubLeftWingWidget = MoveTemp(LeftWing);
	HubRightWingWidget = MoveTemp(RightWing);
	UpdateHubSlideTransforms();
}

void SFootballRootWidget::UpdateHubSlideTransforms()
{
	const float T = FMath::Clamp(UIState.HubSlideProgress, 0.f, 1.f);
	const float Ease = 1.f - FMath::Pow(1.f - T, 3.f);
	const float ViewW = (float)GetCachedGeometry().GetLocalSize().X;
	const float SlideDist = FMath::Max(900.f, ViewW * 0.46f) * Ease;
	if (HubLeftWingWidget.IsValid())
	{
		HubLeftWingWidget->SetRenderTransform(FSlateRenderTransform(FVector2f(-SlideDist, 0.f)));
	}
	if (HubRightWingWidget.IsValid())
	{
		HubRightWingWidget->SetRenderTransform(FSlateRenderTransform(FVector2f(SlideDist, 0.f)));
	}
}

void SFootballRootWidget::StartMatchFromUI(bool bHumanControl)
{
	if (!MatchMgrPtr.IsValid() || !GIPtr.IsValid()) return;
#if WITH_EDITOR
	if (FParse::Param(FCommandLine::Get(), TEXT("StadiumSeason")))
	{
		MatchMgrPtr->StartLiveMatch(bHumanControl);
		RefreshAllUI();
		return;
	}
#endif
	if (UIState.CurrentPage != EYFPage::Events)
    {
        GIPtr->PendingEventId.Reset();
        GIPtr->PendingStageId.Reset();
    }
    GIPtr->ResolveMatchVenue(GIPtr->ActiveOpponentClubId);
	MatchMgrPtr->PrepareMatchMetadata(GIPtr->ActiveOpponentClubId);
	UIState.bExtraTimeIfDraw = false;
    UIState.bShootoutIfDraw = false;
    UIState.bExtraTimeSubstitution = false;
    if (GIPtr->PendingEventId.IsEmpty())
    for (const auto& Cup : GIPtr->UserCupFixtures)
    {
        if (Cup.DayOfSeason != GIPtr->CalendarDayOfSeason) continue;
        const auto& Round=Cup.RoundName;
        UIState.bExtraTimeIfDraw = (Round==TEXT("决赛") || Round==TEXT("Final") ||
            Round.Contains(TEXT("单场淘汰"))) && !Round.Contains(TEXT("首回合"));
        UIState.bShootoutIfDraw = UIState.bExtraTimeIfDraw;
        break;
    }
    UIState.PreMatchReturnPage = (UIState.CurrentPage == EYFPage::PreMatchLineup) ? EYFPage::Hub : UIState.CurrentPage;
	UIState.bMatchmakingActive = true;
	UIState.bMatchmakingHumanControl = bHumanControl;
	UIState.bMatchmakingFound = false;
	UIState.MatchmakingTimer = 0.f;
	RefreshAllUI();
}

const FSlateBrush* SFootballRootWidget::GetCardBrush(const FString& CardFile)
{
	if (CardFile.IsEmpty() || !GIPtr.IsValid()) return FYFStyle::WhiteBrush();
	if (auto* F = DynamicCardBrushes.Find(CardFile)) return F->Get();
	UTexture2D* Tex = GIPtr->GetOrLoadCardTexture(CardFile);
	if (!Tex) return FYFStyle::WhiteBrush();
	TSharedPtr<FSlateBrush> B = MakeShared<FSlateBrush>();
	B->SetResourceObject(Tex);
	B->ImageSize = FVector2D(150.f, 200.f);
	B->DrawAs = ESlateBrushDrawType::Image;
	DynamicCardBrushes.Add(CardFile, B);
	return B.Get();
}

const FSlateBrush* SFootballRootWidget::GetBannerBrush(const FString& BannerFile)
{
	if (BannerFile.IsEmpty() || !GIPtr.IsValid()) return nullptr;
	if (auto* F = DynamicBannerBrushes.Find(BannerFile)) return F->Get();
	UTexture2D* Tex = GIPtr->GetOrLoadBannerTexture(BannerFile);
	if (!Tex) return nullptr;
	TSharedPtr<FSlateBrush> B = MakeShared<FSlateBrush>();
	B->SetResourceObject(Tex);
	B->ImageSize = FVector2D(1280.f, 720.f);
	B->DrawAs = ESlateBrushDrawType::Image;
	DynamicBannerBrushes.Add(BannerFile, B);
	return B.Get();
}

const FSlateBrush* SFootballRootWidget::GetSquadBrush(const FString& SquadFile)
{
	if (SquadFile.IsEmpty() || !GIPtr.IsValid()) return nullptr;
	if (auto* F = DynamicSquadBrushes.Find(SquadFile)) return F->Get();
	UTexture2D* Tex = GIPtr->GetOrLoadSquadTexture(SquadFile);
	if (!Tex) return nullptr;
	TSharedPtr<FSlateBrush> B = MakeShared<FSlateBrush>();
	B->SetResourceObject(Tex);
	B->ImageSize = FVector2D(512.f, 512.f);
	B->DrawAs = ESlateBrushDrawType::Image;
	DynamicSquadBrushes.Add(SquadFile, B);
	return B.Get();
}

const FSlateBrush* SFootballRootWidget::GetHubBrush(const FString& HubFile)
{
	if (HubFile.IsEmpty() || !GIPtr.IsValid()) return nullptr;
	if (auto* F = DynamicHubBrushes.Find(HubFile)) return F->Get();
	UTexture2D* Tex = GIPtr->GetOrLoadHubTexture(HubFile);
	if (!Tex) return nullptr;
	TSharedPtr<FSlateBrush> B = MakeShared<FSlateBrush>();
	B->SetResourceObject(Tex);
	B->ImageSize = FVector2D((float)Tex->GetSizeX(), (float)Tex->GetSizeY());
	B->DrawAs = ESlateBrushDrawType::Image;
	DynamicHubBrushes.Add(HubFile, B);
	return B.Get();
}

const FSlateBrush* SFootballRootWidget::GetCrestBrush(const FString& RelCrestPath)
{
	if (RelCrestPath.IsEmpty() || !GIPtr.IsValid()) return nullptr;
	if (auto* F = DynamicCrestBrushes.Find(RelCrestPath)) return F->Get();
	UTexture2D* Tex = GIPtr->GetOrLoadCrestTexture(RelCrestPath);
	if (!Tex) return nullptr;
	TSharedPtr<FSlateBrush> B = MakeShared<FSlateBrush>();
	B->SetResourceObject(Tex);
	B->ImageSize = FVector2D((float)Tex->GetSizeX(), (float)Tex->GetSizeY());
	B->DrawAs = ESlateBrushDrawType::Image;
	DynamicCrestBrushes.Add(RelCrestPath, B);
	return B.Get();
}

const FSlateBrush* SFootballRootWidget::GetRemoteBrush(const FString& UrlOrPath)
{
	if (UrlOrPath.IsEmpty() || !GIPtr.IsValid()) return FYFStyle::WhiteBrush();
	if (auto* F = DynamicRemoteBrushes.Find(UrlOrPath)) return F->Get();
	UTexture2D* Tex = GIPtr->GetOrLoadRemoteTexture(UrlOrPath);
	if (!Tex) return FYFStyle::WhiteBrush();
	TSharedPtr<FSlateBrush> B = MakeShared<FSlateBrush>();
	B->SetResourceObject(Tex);
	B->ImageSize = FVector2D(150.f, 200.f);
	B->DrawAs = ESlateBrushDrawType::Image;
	DynamicRemoteBrushes.Add(UrlOrPath, B);
	return B.Get();
}

TSharedRef<SWidget> SFootballRootWidget::BuildRootLayout()
{
    if(MatchMgrPtr.IsValid() && MatchMgrPtr->GetViewMode()==EAppViewMode::VenueTour)
        return YFBuildTourView(MakeCtx());
	if (MatchMgrPtr.IsValid() && MatchMgrPtr->GetViewMode() == EAppViewMode::Live3DMatch)
	{
		return YFBuildLiveMatchHUD(MakeCtx());
	}
	if (MatchMgrPtr.IsValid() && MatchMgrPtr->GetViewMode() == EAppViewMode::TrainingPenalty)
	{
		return YFBuildTrainingPenaltyOverlay(MakeCtx());
	}
	if (MatchMgrPtr.IsValid() && MatchMgrPtr->GetViewMode() == EAppViewMode::TrainingCorner)
	{
		return YFBuildTrainingCornerOverlay(MakeCtx());
	}
	if (MatchMgrPtr.IsValid() && MatchMgrPtr->GetViewMode() == EAppViewMode::GachaShowcase)
	{
		return YFBuildGachaOverlay(MakeCtx());
	}

	UYFootballGameInstance* GI = GIPtr.Get();
	const bool bEditorPreview =
#if WITH_EDITOR
		FParse::Param(FCommandLine::Get(), TEXT("YFUseStarterDB")) &&
		(UIState.CurrentPage == EYFPage::PlayerDetail || UIState.CurrentPage == EYFPage::PlayerProgression || UIState.CurrentPage == EYFPage::League || UIState.CurrentPage == EYFPage::Squad || UIState.CurrentPage == EYFPage::Market || UIState.CurrentPage == EYFPage::GachaSettlement || UIState.CurrentPage == EYFPage::PreMatchLineup || UIState.CurrentPage == EYFPage::Training);
#else
		false;
#endif
	const bool bAuth = (GI && GI->IsAuthenticated()) || bEditorPreview;
	const EYFPage EffectivePage = bAuth ? UIState.CurrentPage : EYFPage::Hub;

	if (MatchMgrPtr.IsValid())
	{
		if (EffectivePage == EYFPage::Academy3D && MatchMgrPtr->GetViewMode() != EAppViewMode::YouthAcademy3D)
			MatchMgrPtr->EnterAcademy3DMode();
		else if (EffectivePage != EYFPage::Academy3D && MatchMgrPtr->GetViewMode() == EAppViewMode::YouthAcademy3D)
			MatchMgrPtr->EnterHubMode();
	}

	const FYFViewCtx Ctx = MakeCtx();
	HubLeftWingWidget.Reset();
	HubRightWingWidget.Reset();
	TSharedRef<SWidget> PageWidget = SNullWidget::NullWidget;
	switch (EffectivePage)
	{
	case EYFPage::Locker:            PageWidget = YFBuildLockerView(Ctx); break;
	case EYFPage::Squad:             PageWidget = YFBuildSquadView(Ctx); break;
	case EYFPage::League:            PageWidget = YFBuildLeagueView(Ctx); break;
	case EYFPage::Events:            PageWidget = YFBuildEventsView(Ctx); break;
	case EYFPage::Academy3D:         PageWidget = YFBuildAcademyView(Ctx); break;
	case EYFPage::Market:            PageWidget = YFBuildMarketView(Ctx); break;
	case EYFPage::Finance:           PageWidget = YFBuildFinanceView(Ctx); break;
	case EYFPage::PlayerDetail:      PageWidget = YFBuildPlayerDetailView(Ctx); break;
	case EYFPage::PlayerProgression: PageWidget = YFBuildPlayerProgressionView(Ctx); break;
	case EYFPage::GachaSettlement:   PageWidget = YFBuildGachaSettlementView(Ctx); break;
	case EYFPage::PreMatchLineup:    PageWidget = YFBuildPreMatchView(Ctx); break;
	case EYFPage::Training:          PageWidget = YFBuildTrainingView(Ctx); break;
	case EYFPage::Hub:
	default:                         PageWidget = YFBuildHubView(Ctx); break;
	}

	const bool bIsHub = (EffectivePage == EYFPage::Hub);
	const bool bIsSettlement = (EffectivePage == EYFPage::GachaSettlement);
	const bool bIsPreMatch = (EffectivePage == EYFPage::PreMatchLineup);
	const bool bFullScreenBackdrop = (!bIsHub && !bIsSettlement && EffectivePage != EYFPage::Market && EffectivePage != EYFPage::Academy3D);
	// True full-screen across ALL secondary pages (zero top bar, zero bottom bar, zero 1240px clamp!)
	TSharedRef<SWidget> BodyLayer = bFullScreenBackdrop
		? StaticCastSharedRef<SWidget>(
			SNew(SOverlay)
			+ SOverlay::Slot() [ SNew(SYFGridBackdrop) ]
			+ SOverlay::Slot().Padding(FMargin(16.f, 14.f, 16.f, 14.f)) [ PageWidget ])
		: PageWidget;

	TSharedRef<SOverlay> RootOverlay = SNew(SOverlay)
		+ SOverlay::Slot() [ BodyLayer ];

	// Floating Top-Right Home Icon (+ Back on Detail / Progression pages) on every secondary page
	if (!bIsHub && !bIsSettlement && !bIsPreMatch)
	{
		TSharedRef<SHorizontalBox> CornerNav = SNew(SHorizontalBox);
		if (EffectivePage == EYFPage::PlayerDetail || EffectivePage == EYFPage::PlayerProgression)
		{
			const EYFPage RetPage = (EffectivePage == EYFPage::PlayerProgression) ? UIState.ProgReturnPage : UIState.DetailReturnPage;
			CornerNav->AddSlot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(SYFNeoButton).Label(TEXT("返回")).HasIcon(true).Icon(EYFIcon::ArrowLeft)
				.Variant(EYFButtonVariant::Cream).MinHeight(34.f).FontSize(11).ShadowOffset(2.5f)
				.ContentPadding(FMargin(10.f, 4.f))
				.OnClicked(FOnClicked::CreateLambda([this, RetPage]() { NavigateTo(RetPage); return FReply::Handled(); }))
			];
		}
		CornerNav->AddSlot().AutoWidth()
		[
			SNew(SYFNeoButton).Label(TEXT("")).HasIcon(true).Icon(EYFIcon::Home)
			.Variant(EYFButtonVariant::Lime).MinWidth(40.f).MinHeight(36.f).FontSize(12).ShadowOffset(2.5f)
			.ContentPadding(FMargin(8.f, 4.f))
			.OnClicked(FOnClicked::CreateLambda([this]() { NavigateTo(EYFPage::Hub); return FReply::Handled(); }))
		];
		const bool bBannerPage = (EffectivePage == EYFPage::Locker || EffectivePage == EYFPage::League || EffectivePage == EYFPage::Events || EffectivePage == EYFPage::Market || EffectivePage == EYFPage::Finance);
		const FMargin CornerPad = bBannerPage ? FMargin(0.f, 34.f, 28.f, 0.f) : (EffectivePage == EYFPage::Squad ? FMargin(0.f, 14.f, 18.f, 0.f) : FMargin(0.f, 22.f, 26.f, 0.f));
		RootOverlay->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(CornerPad)
		[ CornerNav ];
	}

	// Floating Top-Center Toast notification pill (replaces bottom bar toast!)
	if (!UIState.ToastMsg.IsEmpty())
	{
		RootOverlay->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(FMargin(0.f, 16.f, 0.f, 0.f))
		[
			SNew(SYFNeoBox)
			.FillColor(UIState.bToastError ? FYFStyle::DangerSoft() : FYFStyle::NavyDeep())
			.FillAlpha(0.95f)
			.BorderColor(UIState.bToastError ? FYFStyle::Danger() : FYFStyle::Lime())
			.ShadowColor(FYFStyle::Violet()).ShadowOffset(FVector2D(3.f, 3.f))
			.CornerRadius(9.f).ContentPadding(FMargin(16.f, 8.f)).UseBlur(true).BlurStrength(10.f)
			[
				SNew(STextBlock).Text(FText::FromString(UIState.ToastMsg))
				.Font(FYFStyle::Font(12, true))
				.ColorAndOpacity(UIState.bToastError ? FYFStyle::Danger() : FYFStyle::Lime())
			]
		];
	}

	if (UIState.bShowAuthModal)
	{
		RootOverlay->AddSlot() [ BuildAuthModalOverlay() ];
	}
	if (UIState.bShowClubPickerModal)
	{
		RootOverlay->AddSlot() [ YFBuildClubPickerModal(MakeCtx()) ];
	}
	if (UIState.bShowCalendarModal)
	{
		RootOverlay->AddSlot() [ YFBuildCalendarModal(MakeCtx()) ];
	}
	if (UIState.bMatchmakingActive)
	{
		return YFBuildMatchmakingOverlay(MakeCtx());
	}
	return RootOverlay;
}

TSharedRef<SWidget> SFootballRootWidget::BuildAuthModalOverlay()
{
	const bool bReg = UIState.bAuthRegisterMode;
	auto VenueButtons = SNew(SWrapBox).UseAllottedSize(true);
	if (bReg) for (const auto& Venue : YFVenues::All())
	{
		VenueButtons->AddSlot().Padding(2,3)
		[ SNew(SYFNeoButton).Label(Venue.Label).Variant(UIState.RegisterVenue == Venue.Id ? EYFButtonVariant::Lime : EYFButtonVariant::Navy)
		  .MinHeight(32).FontSize(11).OnClicked(FOnClicked::CreateLambda([this, Id=Venue.Id](){
			UIState.RegisterVenue = Id; RefreshAllUI(); return FReply::Handled();
		  })) ];
	}
	return SNew(SBorder)
		.BorderImage(FYFStyle::WhiteBrush())
		.BorderBackgroundColor(FYFStyle::WithAlpha(FYFStyle::NavyDeep(), 0.56f))
		.HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(420.f)
			[
				SNew(SYFNeoBox)
				.FillColor(FYFStyle::BgCream())
				.FillAlpha(0.95f)
				.BorderColor(FYFStyle::Navy())
				.ShadowColor(FYFStyle::Violet())
				.ShadowOffset(FVector2D(6.f, 6.f))
				.BlurStrength(16.f)
				.ContentPadding(FMargin(24.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[ SNew(STextBlock).Text(FText::FromString(bReg ? TEXT("注册") : TEXT("登录"))).Font(FYFStyle::Font(17, true)).ColorAndOpacity(FYFStyle::Navy()) ]
						+ SHorizontalBox::Slot().AutoWidth()
						[ SNew(SYFNeoButton).Label(TEXT("关闭")).MinHeight(26.f).FontSize(10).ShadowOffset(1.5f).OnClicked(FOnClicked::CreateLambda([this]() { UIState.bShowAuthModal = false; RefreshAllUI(); return FReply::Handled(); })) ]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 12.f, 0.f, 4.f)
					[ SNew(STextBlock).Text(FText::FromString(TEXT("服务器地址"))).Font(FYFStyle::Font(10, true)).ColorAndOpacity(FYFStyle::Muted()) ]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SEditableTextBox).Text(FText::FromString(UIState.AuthServerUrl)).Font(FYFStyle::NumFont(11, false))
						.OnTextChanged(FOnTextChanged::CreateLambda([this](const FText& T) { UIState.AuthServerUrl = T.ToString(); }))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f, 0.f, 4.f)
					[ SNew(STextBlock).Text(FText::FromString(TEXT("账号"))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Muted()) ]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SEditableTextBox).Text(FText::FromString(UIState.AuthUsername)).Font(FYFStyle::Font(12))
						.OnTextChanged(FOnTextChanged::CreateLambda([this](const FText& T) { UIState.AuthUsername = T.ToString(); }))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f, 0.f, 4.f)
					[ SNew(STextBlock).Text(FText::FromString(TEXT("密码"))).Font(FYFStyle::Font(11, true)).ColorAndOpacity(FYFStyle::Muted()) ]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SEditableTextBox).IsPassword(true).Text(FText::FromString(UIState.AuthPassword)).Font(FYFStyle::Font(12))
						.OnTextChanged(FOnTextChanged::CreateLambda([this](const FText& T) { UIState.AuthPassword = T.ToString(); }))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)
					[
						SNew(SHorizontalBox).Visibility(bReg ? EVisibility::Visible : EVisibility::Collapsed)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,12,0)
						[ SNew(STextBlock).Text(FText::FromString(TEXT("主场"))).Font(FYFStyle::Font(12,true)).ColorAndOpacity(FYFStyle::Navy()) ]
						+ SHorizontalBox::Slot().FillWidth(1)[ VenueButtons ]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0,4,0,0)
					[
						!UIState.AuthMessage.IsEmpty()
							? StaticCastSharedRef<SWidget>(SNew(STextBlock).Text(FText::FromString(UIState.AuthMessage)).Font(FYFStyle::Font(11, true)).ColorAndOpacity(UIState.bAuthMsgIsError ? FYFStyle::Danger() : FYFStyle::Ok()).AutoWrapText(true))
							: StaticCastSharedRef<SWidget>(SNullWidget::NullWidget)
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 14.f, 0.f, 0.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 6.f, 0.f)
						[
							SNew(SYFNeoButton).Label(bReg ? TEXT("注册") : TEXT("登录")).Variant(EYFButtonVariant::Lime).MinHeight(38.f)
							.OnClicked(FOnClicked::CreateLambda([this]()
							{
								if (!GIPtr.IsValid()) return FReply::Handled();
								UIState.AuthMessage = TEXT("正在连接服务器…");
								UIState.bAuthMsgIsError = false;
								if (UIState.bAuthRegisterMode)
									GIPtr->RegisterPlayer(UIState.AuthUsername, UIState.AuthPassword, TEXT(""), UIState.AuthServerUrl, UIState.RegisterVenue);
								else
									GIPtr->LoginPlayer(UIState.AuthUsername, UIState.AuthPassword, UIState.AuthServerUrl);
								RefreshAllUI();
								return FReply::Handled();
							}))
						]
						+ SHorizontalBox::Slot().AutoWidth()
						[
							SNew(SYFNeoButton).Label(bReg ? TEXT("去登录") : TEXT("注册")).Variant(EYFButtonVariant::Navy).MinHeight(38.f)
							.OnClicked(FOnClicked::CreateLambda([this]() { UIState.bAuthRegisterMode = !UIState.bAuthRegisterMode; UIState.AuthMessage.Reset(); RefreshAllUI(); return FReply::Handled(); }))
						]
					]
				]
			]
		];
}

#if WITH_EDITOR
void SFootballRootWidget::SetupMatchPreviewState(const FString& StateName)
{
	if (!MatchMgrPtr.IsValid() || !GIPtr.IsValid()) return;
	auto PopulateSampleStats = [&](bool bFullTime)
	{
		auto& W = const_cast<YSim::FSimMatchWorld&>(MatchMgrPtr->GetSimWorld());
		W.Timeline.clear();
		W.Phase = bFullTime ? YSim::EMatchPhase::FullTime : YSim::EMatchPhase::HalfTime;
		W.MatchMinutes = bFullTime ? 90.f : 45.f;
		W.Half = bFullTime ? 2 : 1;
		W.HomeGoals = bFullTime ? 2 : 1;
		W.AwayGoals = bFullTime ? 1 : 0;
		W.TeamStats[0] = YSim::FSimTeamStats{};
		W.TeamStats[1] = YSim::FSimTeamStats{};
		if (!bFullTime)
		{
			W.TeamStats[0].Shots = 7; W.TeamStats[1].Shots = 4;
			W.TeamStats[0].ShotsOnTarget = 3; W.TeamStats[1].ShotsOnTarget = 2;
			W.TeamStats[0].XG = 1.24f; W.TeamStats[1].XG = 0.61f;
			W.TeamStats[0].PassesAttempted = 214; W.TeamStats[0].PassesCompleted = 186;
			W.TeamStats[1].PassesAttempted = 178; W.TeamStats[1].PassesCompleted = 141;
			W.HomePossessionSec = 140.f; W.AwayPossessionSec = 110.f;
			W.TeamStats[0].Tackles = 9; W.TeamStats[1].Tackles = 7;
			W.TeamStats[0].Interceptions = 6; W.TeamStats[1].Interceptions = 5;
			W.TeamStats[0].Corners = 4; W.TeamStats[1].Corners = 2;
			W.TeamStats[0].Offsides = 1; W.TeamStats[1].Offsides = 0;
			W.TeamStats[0].Fouls = 5; W.TeamStats[1].Fouls = 6;
			W.TeamStats[0].YellowCards = 1; W.TeamStats[1].YellowCards = 1;
			for (auto& PS : W.PlayerStats)
			{
				PS.Minutes = 45; PS.PassesAttempted = 18; PS.PassesCompleted = 15;
				PS.ZoneHeat = {};
				PS.ZoneHeat[4] = 3; PS.ZoneHeat[5] = 4; PS.ZoneHeat[8] = 6; PS.ZoneHeat[11] = 3;
			}
			if (W.PlayerStats.size() > 9) { W.PlayerStats[9].Goals = 1; W.PlayerStats[9].Shots = 3; W.PlayerStats[9].ShotsOnTarget = 2; W.PlayerStats[9].XG = 0.62f; }
			if (W.PlayerStats.size() > 8) { W.PlayerStats[8].Assists = 1; W.PlayerStats[8].KeyPasses = 2; }
			YSim::FSimTimelineEvent Ev; Ev.Minute = 27; Ev.Period = 1; Ev.Type = "GOAL"; Ev.Team = 0; Ev.HomeScore = 1; Ev.AwayScore = 0;
			if (W.Players.size() > 9) Ev.PlayerName = W.Players[9].Profile.Name;
			if (W.Players.size() > 8) Ev.AssistName = W.Players[8].Profile.Name;
			W.Timeline.push_back(Ev);
			YSim::FSimTimelineEvent HT; HT.Minute = 45; HT.Period = 1; HT.Type = "HALF_TIME"; HT.Team = -1; HT.HomeScore = 1; HT.AwayScore = 0;
			W.Timeline.push_back(HT);
		}
		else
		{
			W.TeamStats[0].Shots = 14; W.TeamStats[1].Shots = 8;
			W.TeamStats[0].ShotsOnTarget = 7; W.TeamStats[1].ShotsOnTarget = 3;
			W.TeamStats[0].XG = 2.18f; W.TeamStats[1].XG = 0.94f;
			W.TeamStats[0].PassesAttempted = 468; W.TeamStats[0].PassesCompleted = 409;
			W.TeamStats[1].PassesAttempted = 392; W.TeamStats[1].PassesCompleted = 318;
			W.HomePossessionSec = 280.f; W.AwayPossessionSec = 200.f;
			W.TeamStats[0].Tackles = 16; W.TeamStats[1].Tackles = 14;
			W.TeamStats[0].Interceptions = 11; W.TeamStats[1].Interceptions = 9;
			W.TeamStats[0].Corners = 6; W.TeamStats[1].Corners = 3;
			W.TeamStats[0].Offsides = 2; W.TeamStats[1].Offsides = 1;
			W.TeamStats[0].Fouls = 9; W.TeamStats[1].Fouls = 11;
			W.TeamStats[0].YellowCards = 1; W.TeamStats[1].YellowCards = 2;
			W.TeamStats[0].RedCards = 0; W.TeamStats[1].RedCards = 0;
			for (size_t i = 0; i < W.PlayerStats.size(); ++i)
			{
				auto& PS = W.PlayerStats[i];
				PS.Minutes = 90; PS.PassesAttempted = 34; PS.PassesCompleted = 29;
				PS.Tackles = (i % 4 == 0) ? 3 : 1;
				PS.Interceptions = (i % 3 == 0) ? 2 : 1;
				PS.ZoneHeat = {};
				PS.ZoneHeat[2] = 2; PS.ZoneHeat[4] = 5; PS.ZoneHeat[5] = 8;
				PS.ZoneHeat[8] = 9; PS.ZoneHeat[10] = 6; PS.ZoneHeat[11] = 4; PS.ZoneHeat[12] = 3;
			}
				if (W.PlayerStats.size() > 9) { W.PlayerStats[9].Goals = 2; W.PlayerStats[9].Shots = 5; W.PlayerStats[9].ShotsOnTarget = 4; W.PlayerStats[9].XG = 1.15f; W.PlayerStats[9].KeyPasses = 2; }
			if (W.PlayerStats.size() > 8) { W.PlayerStats[8].Assists = 2; W.PlayerStats[8].KeyPasses = 4; }
			if (W.PlayerStats.size() > 11) { W.PlayerStats[11].Saves = 5; }
			if (W.PlayerStats.size() > 13) { W.PlayerStats[0].Saves = 2; W.PlayerStats[2].Clearances = 6; W.PlayerStats[13].Clearances = 8; }
			YSim::FSimTimelineEvent G1; G1.Minute = 22; G1.Period = 1; G1.Type = "GOAL"; G1.Team = 0; G1.HomeScore = 1; G1.AwayScore = 0;
			if (W.Players.size() > 9) G1.PlayerName = W.Players[9].Profile.Name;
			if (W.Players.size() > 8) G1.AssistName = W.Players[8].Profile.Name;
			W.Timeline.push_back(G1);
			YSim::FSimTimelineEvent Y1; Y1.Minute = 38; Y1.Period = 1; Y1.Type = "CARD"; Y1.CardType = "YELLOW"; Y1.Team = 1; Y1.HomeScore = 1; Y1.AwayScore = 0;
			if (W.Players.size() > 15) Y1.PlayerName = W.Players[15].Profile.Name;
			W.Timeline.push_back(Y1);
			YSim::FSimTimelineEvent HT; HT.Minute = 45; HT.Period = 1; HT.Type = "HALF_TIME"; HT.Team = -1; HT.HomeScore = 1; HT.AwayScore = 0;
			W.Timeline.push_back(HT);
			YSim::FSimTimelineEvent G2; G2.Minute = 61; G2.Period = 2; G2.Type = "GOAL"; G2.Team = 1; G2.HomeScore = 1; G2.AwayScore = 1;
			if (W.Players.size() > 20) G2.PlayerName = W.Players[20].Profile.Name;
			W.Timeline.push_back(G2);
			YSim::FSimTimelineEvent SUB; SUB.Minute = 68; SUB.Period = 2; SUB.Type = "SUB"; SUB.Team = 0; SUB.HomeScore = 1; SUB.AwayScore = 1;
			if (W.Players.size() > 10) SUB.AssistName = W.Players[10].Profile.Name;
			if (W.Players.size() > 12) SUB.PlayerName = W.Players[12].Profile.Name;
			W.Timeline.push_back(SUB);
			YSim::FSimTimelineEvent G3; G3.Minute = 82; G3.Period = 2; G3.Type = "GOAL"; G3.Team = 0; G3.HomeScore = 2; G3.AwayScore = 1;
			if (W.Players.size() > 9) G3.PlayerName = W.Players[9].Profile.Name;
			if (W.Players.size() > 8) G3.AssistName = W.Players[8].Profile.Name;
			W.Timeline.push_back(G3);
			YSim::FSimTimelineEvent FT; FT.Minute = 90; FT.Period = 2; FT.Type = "FULL_TIME"; FT.Team = -1; FT.HomeScore = 2; FT.AwayScore = 1;
			W.Timeline.push_back(FT);
		}
		int32_t GlobalMVPId = -1, HomeMVPId = -1;
		W.RecomputeRatingsAndMVP(GlobalMVPId, HomeMVPId);
	};

	if (StateName == TEXT("matching"))
	{
		MatchMgrPtr->EnterHubMode();
		UIState.bMatchmakingActive = true;
		UIState.bMatchmakingFound = false;
		UIState.MatchmakingTimer = 0.f;
		bPendingRefresh = true;
	}
	else if (StateName == TEXT("matched"))
	{
		MatchMgrPtr->EnterHubMode();
		UIState.bMatchmakingActive = true;
		UIState.bMatchmakingFound = true;
		UIState.MatchmakingTimer = 1.7f;
		bPendingRefresh = true;
	}
	else if (StateName == TEXT("prematch"))
	{
		MatchMgrPtr->EnterHubMode();
		UIState.bMatchmakingActive = false;
		UIState.bMatchmakingFound = false;
		UIState.SquadDrawer = ESquadDrawerMode::Bench;
		UIState.CurrentPage = EYFPage::PreMatchLineup;
		bPendingRefresh = true;
	}
	else if (StateName == TEXT("hud"))
	{
		UIState.bMatchmakingActive = false;
		UIState.CurrentPage = EYFPage::Hub;
		MatchMgrPtr->StartLiveMatch(false); // AI vs AI so kickoff progresses naturally for lively radar & clock preview
		MatchMgrPtr->SetPaused(false);
		bPendingRefresh = true;
	}
	else if (StateName == TEXT("sub"))
	{
		if (MatchMgrPtr->GetViewMode() != EAppViewMode::Live3DMatch) MatchMgrPtr->StartLiveMatch(false);
		MatchMgrPtr->SetPaused(false);
		FString OutN = GIPtr->OwnedPlayers.Num() > 0 ? GIPtr->OwnedPlayers[0].NameCN : TEXT("拉什福德");
		FString InN = GIPtr->OwnedPlayers.Num() > 11 ? GIPtr->OwnedPlayers[11].NameCN : TEXT("加纳乔");
		MatchMgrPtr->DebugPushSubBanner(OutN, InN, 62);
		bPendingRefresh = true;
	}
	else if (StateName == TEXT("pause"))
	{
		if (MatchMgrPtr->GetViewMode() != EAppViewMode::Live3DMatch) MatchMgrPtr->StartLiveMatch(false);
		MatchMgrPtr->SetPaused(true);
		UIState.PauseSubTab = EPauseSubTab::Menu;
		bPendingRefresh = true;
	}
	else if (StateName == TEXT("pause_squad"))
	{
		if (MatchMgrPtr->GetViewMode() != EAppViewMode::Live3DMatch) MatchMgrPtr->StartLiveMatch(false);
		MatchMgrPtr->SetPaused(true);
		if (MatchMgrPtr->GetSimWorld().PendingHomeSubs.empty() && MatchMgrPtr->GetLiveBenchOwnedIdx().Num() > 0)
		{
			FString DummyErr;
			MatchMgrPtr->QueueHomeSub(9, MatchMgrPtr->GetLiveBenchOwnedIdx()[0], DummyErr);
		}
		UIState.PauseSubTab = EPauseSubTab::Squad;
		bPendingRefresh = true;
	}
	else if (StateName == TEXT("pause_stats"))
	{
		if (MatchMgrPtr->GetViewMode() != EAppViewMode::Live3DMatch) MatchMgrPtr->StartLiveMatch(false);
		MatchMgrPtr->SetPaused(true);
		auto& W = const_cast<YSim::FSimMatchWorld&>(MatchMgrPtr->GetSimWorld());
		if (W.TeamStats[0].Shots == 0 && W.TeamStats[1].Shots == 0)
		{
			W.TeamStats[0].Shots = 5; W.TeamStats[1].Shots = 3;
			W.TeamStats[0].ShotsOnTarget = 2; W.TeamStats[1].ShotsOnTarget = 1;
			W.TeamStats[0].XG = 0.84f; W.TeamStats[1].XG = 0.42f;
			W.TeamStats[0].PassesAttempted = 152; W.TeamStats[0].PassesCompleted = 128;
			W.TeamStats[1].PassesAttempted = 136; W.TeamStats[1].PassesCompleted = 109;
			W.HomePossessionSec = 95.f; W.AwayPossessionSec = 82.f;
			W.TeamStats[0].Tackles = 7; W.TeamStats[1].Tackles = 6;
			W.TeamStats[0].Interceptions = 5; W.TeamStats[1].Interceptions = 4;
			W.TeamStats[0].Corners = 2; W.TeamStats[1].Corners = 1;
			W.TeamStats[0].Fouls = 3; W.TeamStats[1].Fouls = 4;
			W.TeamStats[0].YellowCards = 1; W.TeamStats[1].YellowCards = 0;
			if (W.PlayerStats.size() > 11) { W.PlayerStats[1].Clearances = 4; W.PlayerStats[0].Saves = 1; W.PlayerStats[11].Saves = 2; }
			if (W.PlayerStats.size() > 13) { W.PlayerStats[13].Clearances = 3; }
		}
		UIState.PauseSubTab = EPauseSubTab::Stats;
		bPendingRefresh = true;
	}
	else if (StateName == TEXT("ht") || StateName == TEXT("ht_overview"))
	{
		if (MatchMgrPtr->GetViewMode() != EAppViewMode::Live3DMatch) MatchMgrPtr->StartLiveMatch(true);
		MatchMgrPtr->SetPaused(false);
		PopulateSampleStats(false);
		UIState.SettlementTab = EMatchSettlementTab::Overview;
		bPendingRefresh = true;
	}
	else if (StateName == TEXT("ft") || StateName == TEXT("ft_overview"))
	{
		if (MatchMgrPtr->GetViewMode() != EAppViewMode::Live3DMatch) MatchMgrPtr->StartLiveMatch(true);
		MatchMgrPtr->SetPaused(false);
		PopulateSampleStats(true);
		UIState.SettlementTab = EMatchSettlementTab::Overview;
		bPendingRefresh = true;
	}
	else if (StateName == TEXT("ft_stats"))
	{
		if (MatchMgrPtr->GetViewMode() != EAppViewMode::Live3DMatch) MatchMgrPtr->StartLiveMatch(true);
		MatchMgrPtr->SetPaused(false);
		PopulateSampleStats(true);
		UIState.SettlementTab = EMatchSettlementTab::Stats;
		bPendingRefresh = true;
	}
	else if (StateName == TEXT("ft_events"))
	{
		if (MatchMgrPtr->GetViewMode() != EAppViewMode::Live3DMatch) MatchMgrPtr->StartLiveMatch(true);
		MatchMgrPtr->SetPaused(false);
		PopulateSampleStats(true);
		UIState.SettlementTab = EMatchSettlementTab::Events;
		bPendingRefresh = true;
	}
	else if (StateName == TEXT("ft_ratings"))
	{
		if (MatchMgrPtr->GetViewMode() != EAppViewMode::Live3DMatch) MatchMgrPtr->StartLiveMatch(true);
		MatchMgrPtr->SetPaused(false);
		PopulateSampleStats(true);
		UIState.SettlementTab = EMatchSettlementTab::Ratings;
		bPendingRefresh = true;
	}
	else if (StateName == TEXT("ft_finance"))
	{
		if (MatchMgrPtr->GetViewMode() != EAppViewMode::Live3DMatch) MatchMgrPtr->StartLiveMatch(true);
		MatchMgrPtr->SetPaused(false);
		PopulateSampleStats(true);
		UIState.SettlementTab = EMatchSettlementTab::Finance;
		bPendingRefresh = true;
	}
}

bool SFootballRootWidget::SaveRootScreenshot(const FString& FileName)
{
	if (!FSlateApplication::IsInitialized() || MatchShotDir.IsEmpty()) return false;
	TArray<FColor> Pixels;
	FIntVector Size(0, 0, 0);
	if (!FSlateApplication::Get().TakeScreenshot(AsShared(), Pixels, Size) || Size.X <= 0 || Size.Y <= 0 || Pixels.Num() == 0)
	{
		UE_LOG(LogYFootball, Warning, TEXT("[YFMatchShot] TakeScreenshot failed for %s"), *FileName);
		return false;
	}
	for (FColor& C : Pixels) { C.A = 255; }
	TArray64<uint8> PngData;
	FImageUtils::PNGCompressImageArray(Size.X, Size.Y, TArrayView64<const FColor>(Pixels.GetData(), Pixels.Num()), PngData);
	const FString OutPath = FPaths::Combine(MatchShotDir, FileName);
	const bool bOk = FFileHelper::SaveArrayToFile(PngData, *OutPath);
	UE_LOG(LogYFootball, Display, TEXT("[YFMatchShot] %s %s (%dx%d, %lld bytes)"), bOk ? TEXT("SAVED") : TEXT("FAILED"), *OutPath, Size.X, Size.Y, (long long)PngData.Num());
	return bOk;
}
#endif
