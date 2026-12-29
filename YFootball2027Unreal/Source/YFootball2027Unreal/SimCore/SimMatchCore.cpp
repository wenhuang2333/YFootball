#include "SimCore/SimMatchCore.h"
#include "SimCore/KeeperHandTrack.h"
#include "SimCore/WhistleMotion.h"
#include "SimCore/RestartPose.h"
#include "SimCore/OfficialSight.h"
#include "SimCore/TrainingDrillCore.h"
#include <algorithm>
#include <chrono>
#include <cstdio>

namespace YSim
{
	static constexpr float PI_F = 3.14159265359f;

	static float ClampF(float v, float lo, float hi)
	{
		return v < lo ? lo : (v > hi ? hi : v);
	}

	static float LerpF(float a, float b, float t)
	{
		return a + (b - a) * t;
	}

	static float WrapAngle(float rad)
	{
		while (rad > PI_F) rad -= 2.f * PI_F;
		while (rad < -PI_F) rad += 2.f * PI_F;
		return rad;
	}

	#include "SimCore/StrikeDelivery.inl"

	float FSimMatchWorld::Rand01()
	{
		uint32_t x = RngState;
		x ^= x << 13;
		x ^= x >> 17;
		x ^= x << 5;
		RngState = x ? x : 2463534242u;
		return static_cast<float>(RngState & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
	}

	float FSimMatchWorld::RandRange(float Lo, float Hi)
	{
		return Lo + (Hi - Lo) * Rand01();
	}

	FDifficultyParams FSimMatchWorld::GetDifficultyParams(int32_t Tier0To6)
	{
        // 7 Non-Cheating Difficulty Tiers (doc/06 & doc/18):
        // Tier 0 Novice -> Tier 6 Legend: reaction latency, aim noise, decision noise, press sync, skill triggers
        static const FDifficultyParams Table[7] = {
            // React   Noise  Temp   SuppSpd  Press  GKReact  Skill
            {0.42f, 10.5f, 0.44f, 0.58f, 0.38f, 0.38f, 0.02f}, // 0: 新手
            {0.34f, 8.0f, 0.32f, 0.66f, 0.48f, 0.32f, 0.04f},  // 1: 简单
            {0.25f, 5.5f, 0.20f, 0.76f, 0.60f, 0.25f, 0.08f},  // 2: 中等
            {0.19f, 3.8f, 0.12f, 0.84f, 0.72f, 0.19f, 0.14f},  // 3: 困难
            {0.14f, 2.5f, 0.08f, 0.91f, 0.82f, 0.14f, 0.20f},  // 4: 超级
            {0.10f, 1.6f, 0.05f, 0.96f, 0.90f, 0.11f, 0.26f},  // 5: 巨星
            {0.07f, 1.0f, 0.02f, 1.00f, 0.96f, 0.08f, 0.34f},  // 6: 传奇
        };
        return Table[std::clamp(Tier0To6, 0, 6)];
    }

	void FSimMatchWorld::SetDifficulty(int32_t Tier0To6)
	{
		Config.DifficultyTier = std::clamp(Tier0To6, 0, 6);
	}

	void FSimMatchWorld::SetHumanControl(bool bEnabled)
	{
		Config.bHumanControlsHome = bEnabled;
        const float LastSub = Coaches[0].LastSub;
        Coaches[0] = {};
        Coaches[0].LastSub = LastSub;
        CoachSequence = {};
        AI.ManualLock = 0;
        DiscardBufferedInput();
        AI.ShapeIn = 0;
        for (int I = 0; I < 11; ++I)
        {
            AI.Choices[I] = {};
            if (!Players[I].WindTicks) Players[I].DecisionTimer = 0;
        }
        if (bEnabled)
        {
            TakeOverPossession();
            AutoSwitchHumanPlayer(false);
        }
    }

	float FSimMatchWorld::GetHomePossessionPct() const
	{
		const float Total = HomePossessionSec + AwayPossessionSec;
		return (Total > 0.1f) ? std::round(1000.f * HomePossessionSec / Total) * 0.1f : 50.f;
	}

	float FSimMatchWorld::GetAwayPossessionPct() const
	{
		const float Total = HomePossessionSec + AwayPossessionSec;
		return (Total > 0.1f) ? std::round(1000.f * (1.f - HomePossessionSec / Total)) * 0.1f : 50.f;
	}

	bool FSimMatchWorld::IsDeadBallForSub() const
	{
        if (Shootout.Started || ShootoutDue()) return false;
		return Phase == EMatchPhase::KickOffWait
			|| Phase == EMatchPhase::SetPiece
			|| Phase == EMatchPhase::GoalScored
			|| Phase == EMatchPhase::HalfTime;
	}

	bool FSimMatchWorld::IsSlotQueuedForSub(int32_t SlotIdx) const
	{
		for (const auto& R : PendingHomeSubs)
		{
			if (R.SlotIdx == SlotIdx) return true;
		}
		return false;
	}

	bool FSimMatchWorld::IsPlayerSubbedOut(int32_t PlayerId) const
	{
		for (int32_t Id : SubbedOutPlayerIds)
		{
			if (Id == PlayerId) return true;
		}
		return false;
	}

	bool FSimMatchWorld::IsBenchPlayerQueued(int32_t PlayerId) const
	{
		for (const auto& R : PendingHomeSubs)
		{
			if (R.InProfile.Id == PlayerId) return true;
		}
		return false;
	}

	bool FSimMatchWorld::QueueHomeSubstitution(int32_t SlotIdx, const FSimPlayerProfile& InProfile, float InStamina, int32_t BenchOwnedIdx, std::string& OutError)
	{
		if (Phase == EMatchPhase::FullTime)
		{
			OutError = "比赛已结束，无法换人";
			return false;
		}
		if (SlotIdx < 0 || SlotIdx >= 11)
		{
			OutError = "无效的场上位置";
			return false;
		}
		FSimPlayer& OutP = Players[SlotIdx];
		if (OutP.bSentOff)
		{
			OutError = "被罚下球员无法被替换";
			return false;
		}
		if (!WindowAvailable(0)) { OutError="当前没有可用的换人窗口"; return false; }
        if (IsPlayerSubbedOut(InProfile.Id))
		{
			OutError = "已被换下的球员无法重新登场";
			return false;
		}
		for (int32_t i = 0; i < 11; ++i)
		{
			if (Players[i].Profile.Id == InProfile.Id)
			{
				OutError = "该球员已在场上";
				return false;
			}
		}
		// Allow replacing an existing pending request on the SAME slot without using an extra slot count
		int32_t ExistingIdx = -1;
		for (int32_t i = 0; i < (int32_t)PendingHomeSubs.size(); ++i)
		{
			if (PendingHomeSubs[i].SlotIdx == SlotIdx) { ExistingIdx = i; continue; }
			if (PendingHomeSubs[i].InProfile.Id == InProfile.Id)
			{
				OutError = "该替补已在待换名单中";
				return false;
			}
		}
		const int32_t ProjectedTotal = HomeSubsUsed + (int32_t)PendingHomeSubs.size() + (ExistingIdx >= 0 ? 0 : 1);
		if (ProjectedTotal > SubstitutionLimit())
		{
			OutError = "当前赛制最多可换 " + std::to_string(SubstitutionLimit()) + " 人";
			return false;
		}

		FSimSubRequest Req;
		Req.SlotIdx = SlotIdx;
		Req.OutPlayerId = OutP.Profile.Id;
		Req.OutName = OutP.Profile.Name;
        Req.OutEnglish=OutP.Profile.EnglishName;
		Req.InProfile = InProfile;
		Req.InProfile.bIsGK = (SlotIdx == 0);
		Req.InStartStamina = ClampF(InStamina, 15.f, 100.f);
		Req.BenchOwnedIdx = BenchOwnedIdx;

		if (ExistingIdx >= 0) PendingHomeSubs[ExistingIdx] = Req;
		else PendingHomeSubs.push_back(Req);
		return true;
	}

	bool FSimMatchWorld::CancelHomeSubstitution(int32_t SlotIdx)
	{
		for (auto It = PendingHomeSubs.begin(); It != PendingHomeSubs.end(); ++It)
		{
			if (It->SlotIdx == SlotIdx)
			{
				PendingHomeSubs.erase(It);
                Coaches[0].LastSub = ElapsedMinutes();
				return true;
			}
		}
		return false;
	}

	int32_t FSimMatchWorld::CreatePlayerStatEntry(const FSimPlayer& P, bool bStarted)
	{
		FSimPlayerMatchStat S;
		S.StartEnergy = S.EndEnergy = P.Stamina;
        S.PlayerId = P.Profile.Id;
		S.Team = P.Team;
		S.Slot = P.Slot;
		S.Name = P.Profile.Name;
		S.Pos = P.Profile.Pos;
		S.OVR = P.Profile.OVR;
		S.bIsGK = P.Profile.bIsGK;
		S.bStarted = bStarted;
		S.bOnPitch = true;
		S.SubInMinute = bStarted ? -1 : static_cast<int32_t>(std::floor(MatchMinutes));
		S.ZoneHeat.fill(0);
		PlayerStats.push_back(S);
		return static_cast<int32_t>(PlayerStats.size()) - 1;
	}

	int32_t FSimMatchWorld::ApplyPendingHomeSubs()
	{
		int32_t Applied = 0;
		const int32_t SubMinute = std::clamp(static_cast<int32_t>(std::floor(MatchMinutes)), 0, 120);
		if (!WindowAvailable(0)) return 0;
        for (const auto& Req : PendingHomeSubs)
		{
			if (HomeSubsUsed >= SubstitutionLimit()) break;
			if (Req.SlotIdx < 0 || Req.SlotIdx >= 11) continue;
			FSimPlayer& P = Players[Req.SlotIdx];
            if (P.bSentOff || P.Profile.Id!=Req.OutPlayerId) continue;

			// Close out departing player's stat row
			if (P.StatIdx >= 0 && P.StatIdx < (int32_t)PlayerStats.size())
			{
				PlayerStats[P.StatIdx].bOnPitch = false;
				PlayerStats[P.StatIdx].SubOutMinute = SubMinute;
			}
			SubbedOutPlayerIds.push_back(P.Profile.Id);

			// Swap in fresh substitute while preserving tactical slot/anchor/position on pitch
			const Vec3 KeepPos = P.Pos;
			const float KeepYaw = P.FacingYawRad;
			const std::string SlotPos = P.Profile.Pos;
            AI.Orders[P.Index] = {};
            AI.Choices[P.Index] = {};
            AI.ShapeIn = 0;
            P.DecisionTimer = P.SettleTime = P.NextTap = P.AirLeapTimer = P.BraceTime = 0;
            P.StrikeRestart = ESetPieceType::None;
            P.Clearance = P.PenaltyStrike = false;
            CancelAssessment(P);
            P.Profile = Req.InProfile;
        P.HasFresh=false;
            P.Profile.Pos = SlotPos;
			P.Profile.bIsGK = (Req.SlotIdx == 0);
			P.Pos = KeepPos;
			P.Vel = { 0.f, 0.f, 0.f };
			P.FacingYawRad = KeepYaw;
			P.Stamina = ClampF(Req.InStartStamina, 15.f, 100.f);
			P.AnimState = EActionAnim::Idle;
			P.AnimTimer = 0.f;
			P.WindTicks = P.WindLength = P.StrikeType = 0;
            P.PendingStrike={}; P.LastAccuracy={}; P.LastStrikeContext={};
            P.NextTechnique=EStrikeTechnique::Auto;
			P.HoldTime = P.DiveLead = P.RecoverTime = P.ReboundWindow = P.ScoopTime = 0.f;
			P.Distribution={};
			P.StunTimer = P.SkillTimer = P.SkillMiss = P.TouchCooldown = P.TackleCooldown = 0.f;
			P.GoalsScored = 0;
			P.Assists = 0;
			P.StatIdx = CreatePlayerStatEntry(P, false);

			PlayerStats[P.StatIdx].BenchOwnedIdx = Req.BenchOwnedIdx;
            HomeSubsUsed++;
            TeamSubsUsed[0] = HomeSubsUsed;
			Applied++;

			FSimSubEvent Ev;
			Ev.SlotIdx = Req.SlotIdx;
            Ev.BenchOwnedIdx = Req.BenchOwnedIdx;
            Ev.AddedSeconds = EventAdded();
			Ev.OutPlayerId = Req.OutPlayerId;
			Ev.InPlayerId = Req.InProfile.Id;
			Ev.OutName = Req.OutName;
			Ev.InName = Req.InProfile.Name;
        Ev.OutEnglish=Req.OutEnglish; Ev.InEnglish=Req.InProfile.EnglishName;
			Ev.Minute = EventMinute();
			CompletedSubEvents.push_back(Ev);

			char Buf[160];
			std::snprintf(Buf, sizeof(Buf), "%s 换人: %s 下 / %s 上", EventLabel().c_str(), Req.OutName.c_str(), Req.InProfile.Name.c_str());
			EventLog.push_back(Buf);
			RecordTimelineEvent("SUB", 0, Req.InProfile.Id, Req.InProfile.Name, Req.OutPlayerId, Req.OutName, 0.f, "", 70, Buf);
		}
		PendingHomeSubs.clear();
        if (Applied) WindowUsed(0);
		return Applied;
	}

	#include "SimCore/MatchTiming.inl"

    void FSimMatchWorld::UpdateHomeAnchors(const std::vector<std::pair<float, float>>& HomeAnchors, const std::vector<std::string>& HomeSlotPos)
	{
        AI.ShapeIn = 0;
        for (int32_t s = 0; s < 11; ++s)
        {
            if (Players[s].bSentOff) continue;
            if (s < (int32_t)HomeAnchors.size())
            {
				Players[s].AnchorNormX = HomeAnchors[s].first;
				Players[s].AnchorNormY = HomeAnchors[s].second;
			}
			if (s < (int32_t)HomeSlotPos.size() && !HomeSlotPos[s].empty())
			{
				Players[s].Profile.Pos = HomeSlotPos[s];
				if (Players[s].StatIdx >= 0 && Players[s].StatIdx < (int32_t)PlayerStats.size())
				{
					PlayerStats[Players[s].StatIdx].Pos = HomeSlotPos[s];
				}
			}
        }
    }

	int32_t FSimMatchWorld::ComputeAttackZone(const Vec3& Pos, int32_t Team) const
	{
		const float TeamDir = (Team == 0) ? (float)HomeAttackDir : (float)(-HomeAttackDir);
		// Attacking frame: X 0=own goal -> 100=opp goal, Y 0=left -> 100=right
		const float NormX = ClampF(((Pos.X * TeamDir) + PitchHalfX) / (2.f * PitchHalfX) * 100.f, 0.f, 100.f);
		const float NormY = ClampF(((-Pos.Y * TeamDir) + PitchHalfY) / (2.f * PitchHalfY) * 100.f, 0.f, 100.f);
		const int32_t Lane = (NormY < 33.3f) ? 0 : ((NormY > 66.6f) ? 2 : 1);
		if (NormX < 10.f) return static_cast<int32_t>(ETouchZone::GK_ZONE);
		if (NormX < 28.f) return static_cast<int32_t>(ETouchZone::DEF_LEFT) + Lane;
		if (NormX < 55.f) return static_cast<int32_t>(ETouchZone::MID_LEFT) + Lane;
		if (NormX < 80.f) return static_cast<int32_t>(ETouchZone::ATT_LEFT) + Lane;
		return static_cast<int32_t>(ETouchZone::BOX_LEFT) + Lane;
	}

#include "SimCore/ShotQuality.inl"

    void FSimMatchWorld::AcknowledgeBallEvents(uint64_t UpToSerial)
    {
        bBallEventConsumerActive = true;
        if (UpToSerial > BallEvents.HeadSerial) UpToSerial = BallEvents.HeadSerial;
        if (UpToSerial > BallEventAckCursor) BallEventAckCursor = UpToSerial;
        if (BallEvents.HeadSerial - BallEventAckCursor <= BallEvents.Capacity())
            bOverrunFlagged = false;
    }

    const char* FSimMatchWorld::WhistleReasonName(EPeriodWhistle W) const
    {
        switch (W)
        {
        case EPeriodWhistle::None:       return "none";
        case EPeriodWhistle::DeadBall:   return "dead_ball";
        case EPeriodWhistle::Clearance:  return "clearance";
        case EPeriodWhistle::KeeperLong: return "keeper_long";
        case EPeriodWhistle::SoftLimit:  return "soft_limit";
        case EPeriodWhistle::HardLimit:  return "hard_limit";
        }
        return "none";
    }

    uint64_t FSimMatchWorld::RecordBallEvent(EBallEventKind Kind, int32_t Actor, const Vec3& PreVel,
        const Vec3& PostVel, const Vec3& Pos, uint64_t CauseId, uint32_t ShotId,
        EKeeperContactClass KeeperClass)
    {
        FBallEvent Evt;
        Evt.EventId = BallEvents.HeadSerial + 1;
        Evt.CauseId = CauseId ? CauseId : LastBallEventId;
        Evt.ShotId = ShotId ? ShotId : CurrentShotId;
        Evt.Tick = Clock().Ticks;
        Evt.Half = Half;
        Evt.WorldStep = WorldStepCounter;
        Evt.Kind = Kind;
        Evt.KeeperClass = KeeperClass;
        Evt.Actor = Actor;
        Evt.LastTouch = Ball.LastTouchPlayerIdx;
        Evt.PossessionTeam = AI.Possession;
        Evt.PreVel = PreVel;
        Evt.PostVel = PostVel;
        Evt.Position = Pos;
        const uint64_t Serial = BallEvents.Push(Evt);
        LastBallEventId = Serial;
        if (bBallEventConsumerActive && !bOverrunFlagged && Serial >= BallEventAckCursor &&
            (Serial - BallEventAckCursor) > BallEvents.Capacity())
        {
            bOverrunFlagged = true;
            RecordAnomaly(EAnomalyFlags::EventRingOverrun, Serial, Evt.ShotId,
                int32_t(Serial - BallEventAckCursor));
        }
        return Serial;
    }

    void FSimMatchWorld::AppendShotImpact(uint32_t ShotId, uint64_t EventId, int32_t Actor,
        EBallEventKind Kind, EKeeperContactClass KeeperClass, const Vec3& PreVel, const Vec3& PostVel)
    {
        FShotChain* Chain = ShotChains.MutableAt(ShotId);
        if (!Chain || Chain->bClosed) return;
        if (!HistoricalReplay() && Config.bEnableShotChainAttribution && !Chain->bLaunchOnTarget &&
            Actor>=0 && Actor<22 && Players[Actor].Team!=Chain->ShootingTeam &&
            (Kind==EBallEventKind::BlockDeflect || Kind==EBallEventKind::DuelSqueeze ||
                (KeeperClass!=EKeeperContactClass::None && KeeperClass!=EKeeperContactClass::ClearCatch)))
        {
            // Use the same flight integration as the shot-on-target test.
            // A fingertip touch that does not change the destination keeps
            // the original author of a decisive block.
            const int End = Chain->ShootingTeam ? -HomeAttackDir : HomeAttackDir;
            if (!DoesShotHitTarget(Ball.Pos,PostVel,End)) Chain->RedirectedBy=-1;
            else if (Chain->RedirectedBy<0) Chain->RedirectedBy=Actor;
        }
        if (Chain->ImpactCount < FShotChain::MaxImpacts)
        {
            FImpactEntry Entry;
            Entry.EventId = EventId;
            Entry.Actor = Actor;
            Entry.Kind = Kind;
            Entry.KeeperClass = KeeperClass;
            Entry.Tick = Clock().Ticks;
            Entry.PreVel = PreVel;
            Entry.PostVel = PostVel;
            Chain->Impacts[Chain->ImpactCount++] = Entry;
        }
        else
        {
            Chain->bImpactTruncated = true;
        }
    }

    void FSimMatchWorld::CloseActiveShotChain()
    {
        if (CurrentShotId == 0) return;
        if (FShotChain* Chain = ShotChains.MutableAt(CurrentShotId))
            Chain->bClosed = true;
        CurrentShotId = 0;
    }

    void FSimMatchWorld::RecordAnomaly(EAnomalyFlags Flag, uint64_t TriggerEventId,
        uint32_t ShotId, int32_t Detail)
    {
        const uint32_t Bits = static_cast<uint32_t>(Flag);
        AnomalyFlags |= Bits;
        FAnomalyRecord Rec;
        Rec.Flags = Bits;
        Rec.WorldStep = WorldStepCounter;
        Rec.Half = Half;
        Rec.ClockTicks = Clock().Ticks;
        Rec.TriggerEventId = TriggerEventId;
        Rec.ShotId = ShotId;
        Rec.Detail = Detail;
        Anomalies.Push(Rec);
    }

    void FSimMatchWorld::ResolveSave(const FSimPlayer& Player)
    {
        if (!PendingShot.bActive) return;
        if (Shootout.InProgress() || Ref.DelayedFlag) { PendingShot.bActive=false; return; }
        if (Player.Profile.bIsGK && Player.Team != PendingShot.Team && PendingShot.bHitTarget)
        {
            if (Ref.Penalty.Shot && Ref.Penalty.Taker==PendingShot.ShooterIdx)
                Ref.Penalty.SaveCredited=true;
            if (auto* Shot = ShotChains.MutableAt(PendingShot.ShotId))
            {
                Shot->bTargetCounted = true;
                Shot->SavedByStat = Player.StatIdx;
            }
            ++TeamStats[PendingShot.Team].ShotsOnTarget;
            const int Shooter = PendingShot.ShooterStatIdx;
            if (Shooter >= 0 && Shooter < int(PlayerStats.size())) ++PlayerStats[Shooter].ShotsOnTarget;
            if (Player.StatIdx >= 0 && Player.StatIdx < int(PlayerStats.size()))
                ++PlayerStats[Player.StatIdx].Saves;
        }
        PendingShot.bActive = false;
    }

    bool FSimMatchWorld::HasFinalPass(const FSimPlayer& Receiver) const
    {
        return PassRecipient == Receiver.Index && PrevPasserIdx >= 0 && PrevPasserIdx < 22 &&
            PrevPasserIdx != Receiver.Index && Players[PrevPasserIdx].Team == Receiver.Team &&
            Players[PrevPasserIdx].StatIdx == PrevPasserStatIdx && PrevPasserStatIdx >= 0 &&
            PrevPasserStatIdx < int(PlayerStats.size()) && ElapsedMinutes() - PrevPassTimestamp < 3.5f;
    }

    void FSimMatchWorld::RecordTouch(int32_t PlayerIdx, bool Controlled, Laws::Intervention Touch)
    {
		if (PlayerIdx < 0 || PlayerIdx >= 22) return;
		FSimPlayer& P = Players[PlayerIdx];
		if (P.Unavailable()) return;
        if (Shootout.InProgress()) return;
		if (P.StatIdx >= 0 && P.StatIdx < (int32_t)PlayerStats.size())
		{
			const int32_t Zone = ComputeAttackZone(Ball.Pos, P.Team);
			if (Zone >= 0 && Zone < 13)
			{
				PlayerStats[P.StatIdx].ZoneHeat[Zone]++;
			}
		}
        if (Ref.DelayedFlag || (Controlled && DelayFlag(P))) return;
        if (CheckTouch(P,Controlled && !Laws::KeepsLine(Touch),Touch)) return;
        if (ExtendedKeeper>=0 && PlayerIdx!=ExtendedKeeper && Phase==EMatchPhase::LivePlay &&
            !(Ref.Penalty.Double && PlayerIdx==Ref.Penalty.Taker && WorldStepCounter-Ref.Delivery.Step<=2))
        {
            Periods[Half-1].Whistle=EPeriodWhistle::DeadBall;
            ClosePeriod();
            return;
        }
        if (Touch==Laws::Intervention::None)
            Touch=Controlled?Laws::Intervention::Control:Laws::Intervention::Deflection;
        if (Touch==Laws::Intervention::Control && !Ref.ToBook.empty())
            for (auto& Waiting:Ref.ToBook)
                if (P.Team==Players[Waiting.Offender].Team) Waiting.ChanceEnded=true;
        CaptureLine(P,false,Touch);
        if (KeeperDistTeam >= 0 && P.Team != KeeperDistTeam && !bKeeperDistFlagged)
        {
            const uint32_t Elapsed = WorldStepCounter >= KeeperDistStep ? WorldStepCounter - KeeperDistStep : 241u;
            if (Elapsed <= 240u)
            {
                const float DefGoalX = (KeeperDistTeam == 0 ? -float(HomeAttackDir) : float(HomeAttackDir)) * PitchHalfX;
                if (std::fabs(Ball.Pos.X - DefGoalX) <= 23.f)
                {
                    bKeeperDistFlagged = true;
                    RecordAnomaly(EAnomalyFlags::KeeperNearLoss, LastBallEventId, CurrentShotId, int32_t(Elapsed));
                }
            }
            KeeperDistTeam = -1;
        }
        if (!Controlled)
        {
            if (PendingShot.bActive || P.Profile.bIsGK) AI.ReboundTime = std::max(1.15f, PendingShot.TimerSec);
            ActivePass.bActive = false;
            AI.ShapeIn = 0;
            return;
        }
        if (BackPassTeam >= 0 && P.Team != BackPassTeam)
        {
            BackPassTeam = -1;
            BackPassStreak = 0;
            bBackPassFlagged = false;
        }
        AI.ReboundTime = 0;
        if (PrevPasserIdx >= 0 && (Players[PrevPasserIdx].Team != P.Team ||
            (Config.bEnableShotChainAttribution && !HistoricalReplay() && PassRecipient != PlayerIdx)))
        {
            PrevPasserIdx = PrevPasserStatIdx = -1;
        }
        // Evaluate active pass completion / interception / offside
        if (ActivePass.bActive && PlayerIdx == ActivePass.PasserIdx)
        {
            // Regaining one's own heavy touch is never a completed pass.
            ActivePass.bActive = false;
        }
        if (ActivePass.bActive)
        {
			if (P.Team == ActivePass.Team)
			{
                auto& Plan = AI.Team[P.Team];
                Plan.ExchangeCount = Plan.CombinationLeft > 0 && Plan.LastPasser == PlayerIdx &&
                                             Plan.LastReceiver == ActivePass.PasserIdx
                                         ? Plan.ExchangeCount + 1
                                         : 0;
                Plan.LastPasser = ActivePass.PasserIdx;
                Plan.LastReceiver = PlayerIdx;
                Plan.CombinationLeft = 3.6f;
                const float X = P.Pos.X * (P.Team ? -HomeAttackDir : HomeAttackDir);
                if (X >= Plan.HighWater + 4.f)
                {
                    Plan.HighWater = X;
                    Plan.Recycles = 0;
                }
                else
                {
                    Plan.Recycles = std::min(7, Plan.Recycles + 1);
                    Plan.HighWater = std::max(X, Plan.HighWater - 1.2f);
                }
                TeamStats[ActivePass.Team].PassesCompleted++;
                if (ActivePass.PasserStatIdx >= 0 && ActivePass.PasserStatIdx < (int32_t)PlayerStats.size())
				{
					PlayerStats[ActivePass.PasserStatIdx].PassesCompleted++;
				}
                if (BackPassTeam != P.Team)
                {
                    BackPassTeam = P.Team;
                    const float PasserDir = P.Team ? -float(HomeAttackDir) : float(HomeAttackDir);
                    BackPassAnchorX = (ActivePass.PasserIdx >= 0 && ActivePass.PasserIdx < 22)
                        ? Players[ActivePass.PasserIdx].Pos.X * PasserDir : X;
                    BackPassStreak = (X >= BackPassAnchorX + 5.f) ? 0 : 1;
                    if (BackPassStreak == 0) BackPassAnchorX = X;
                    bBackPassFlagged = false;
                }
                else if (X >= BackPassAnchorX + 5.f)
                {
                    BackPassAnchorX = X;
                    BackPassStreak = 0;
                    bBackPassFlagged = false;
                }
                else
                {
                    ++BackPassStreak;
                    if (BackPassStreak >= 8 && !bBackPassFlagged)
                    {
                        bBackPassFlagged = true;
                        RecordAnomaly(EAnomalyFlags::InfiniteBackPass, LastBallEventId, 0, BackPassStreak);
                    }
                }
				PassRecipient = PlayerIdx;
				PrevPasserIdx = ActivePass.PasserIdx;
				PrevPasserStatIdx = ActivePass.PasserStatIdx;
				PrevPassTimestamp = ActivePass.TimestampMin;
			}
			else
			{
				// Opponent intercepted a live pass!
				if (!ActivePass.bIsClearance)
				{
					TeamStats[P.Team].Interceptions++;
					if (P.StatIdx >= 0 && P.StatIdx < (int32_t)PlayerStats.size())
					{
						PlayerStats[P.StatIdx].Interceptions++;
					}
				}
			}
			ActivePass.bActive = false;
		}
	}

    void FSimMatchWorld::OnPassReleased(FSimPlayer& P, const Vec3& ReleaseVel, bool bIsClearance,
                                        ESetPieceType Restart)
    {
        if (Ref.DelayedFlag) { Ref.FlagPassed=true; return; }
        if (Config.bEnableShotChainAttribution && !HistoricalReplay())
            PassRecipient = PrevPasserIdx = PrevPasserStatIdx = -1;
		if (P.Team == 0) HomePasses++;
		else             AwayPasses++;
		TeamStats[P.Team].PassesAttempted++;
		if (P.StatIdx >= 0 && P.StatIdx < (int32_t)PlayerStats.size())
		{
			PlayerStats[P.StatIdx].PassesAttempted++;
			if (bIsClearance)
			{
				TeamStats[P.Team].Clearances++;
				PlayerStats[P.StatIdx].Clearances++;
			}
		}
		ActivePass.bActive = true;
		ActivePass.PasserIdx = P.Index;
		ActivePass.PasserStatIdx = P.StatIdx;
		ActivePass.Team = P.Team;
		ActivePass.bIsClearance = bIsClearance;
		ActivePass.TimestampMin = ElapsedMinutes();
        AI.ReboundTime = 0;
        const bool Direct = Restart == ESetPieceType::ThrowIn || Restart == ESetPieceType::CornerKick ||
                            Restart == ESetPieceType::GoalKick;
        // An aerial contact is both a reception and a release. RecordTouch
        // has already judged it using the incoming ball, before redirection.
        const auto& Frame=Ref.Lines[P.Team];
        const bool Sampled=P.AnimState==EActionAnim::Header && Frame.Step==WorldStepCounter &&
                           Frame.Passer==P.Index && Restart==ESetPieceType::None;
        if (!Sampled) CaptureLine(P,Direct);
        TrackDelivery(P,Restart,false);
        PendingShot.bActive = false;
        AI.ShapeIn = 0;
        // A genuine high, long clearance by the keeper, never a catch,
        // roll-out, short pass or ordinary outfield long pass.
        const float Forward=P.Team ? -float(HomeAttackDir) : float(HomeAttackDir);
        const bool FromHand=P.Profile.bIsGK && P.Distribution.Contact();
        if (FromHand) Ref.FromHand=P.Index;
        const bool Punt=!FromHand && P.Profile.bIsGK && P.StrikeType==2 &&
            ReleaseVel.X*Forward>=13.f && ReleaseVel.Len2D()>=16.f && ReleaseVel.Z>2.f;
        ActivePass.Exit=EPeriodWhistle::None;
        ActivePass.ExitStep=WorldStepCounter;
        ActivePass.ThreatStep=0;
        ActivePass.Watching=false;
        const auto& Plan=AI.Team[P.Team];
        const bool Outlet=Plan.Passer==P.Index && Plan.Receiver>=0 &&
            (Plan.Destination.X*Forward>=PitchHalfX/3.f || ActiveCounter(P.Team));
        const bool Reflex=Sampled && Ref.LastIntervention.Step==WorldStepCounter &&
            Ref.LastIntervention.Player==P.Index && Laws::KeepsLine(Ref.LastIntervention.Kind);
        if (!Outlet && !Reflex && (Punt || (bIsClearance && !P.Profile.bIsGK)) &&
            (Restart==ESetPieceType::None || Restart==ESetPieceType::GoalKick))
            ActivePass.Exit=Punt ? EPeriodWhistle::KeeperLong : EPeriodWhistle::Clearance;
        CloseActiveShotChain();
        const EBallEventKind PassEvKind =
            Restart == ESetPieceType::ThrowIn ? EBallEventKind::ThrowInRelease :
            Restart == ESetPieceType::CornerKick ? EBallEventKind::CornerRelease :
            Restart == ESetPieceType::FreeKick ? EBallEventKind::FreeKickRelease :
            bIsClearance ? EBallEventKind::KickClear :
            (P.AnimState == EActionAnim::Header ? EBallEventKind::KickHeader : EBallEventKind::KickPass);
        const uint64_t PassEvId = RecordBallEvent(PassEvKind, P.Index, Vec3{}, ReleaseVel, Ball.Pos);
        if (P.Profile.bIsGK)
        {
            if (FromHand)
                if (auto* Pass=BallEvents.MutableAt(PassEvId)) Pass->Hand=P.Distribution.Kind;
            KeeperDistTeam = P.Team;
            KeeperDistStep = WorldStepCounter;
            KeeperDistEventId = PassEvId;
            bKeeperDistFlagged = false;
        }
    }

	void FSimMatchWorld::OnShotReleased(FSimPlayer& P, const Vec3& ReleaseVel, bool bIsPenalty)
	{
        if (bIsPenalty) CheckSupportFoot(P,ReleaseVel);
        if (Shootout.InProgress()) { ShootoutRelease(P,ReleaseVel); return; }
        if (Ref.DelayedFlag)
        {
            // Let the legal physical sequence play out. Never credit a shot,
            // assist, xG, save or goal after the stored offside involvement.
            Ref.FlagShot=true;
            PendingShot={};
            PendingShot.bActive=true; PendingShot.TimerSec=2.4f;
            PendingShot.Team=P.Team; PendingShot.ShooterIdx=P.Index;
            PendingShot.bHitTarget=DoesShotHitTarget(Ball.Pos,ReleaseVel,int(Attack(P.Team)));
            ReadShot(P);
            return;
        }
        AI.ReboundTime = 0;
        const auto& Frame=Ref.Lines[P.Team];
        if (P.AnimState!=EActionAnim::Header || Frame.Step!=WorldStepCounter || Frame.Passer!=P.Index)
            CaptureLine(P);
        // A free kick that a defender rushes is the original incident.
        // Its mere release is not a second, freely taken shot.
        if (Ref.Advantage() && P.Team!=Players[Ref.Pending.Offender].Team &&
            !(Ref.Pending.RetakeFreeKick && Ref.Pending.Step==WorldStepCounter))
            ClearBenefit(Laws::BenefitEnd::Shot);
        TrackDelivery(P,Phase==EMatchPhase::SetPiece?SetPieceType:ESetPieceType::None,bIsPenalty);
        if (P.Team == 0)
            HomeShots++;
        else             AwayShots++;
		const float XG = ComputeShotXG(Ball.Pos, P.Team, bIsPenalty, P.AnimState == EActionAnim::Header);
		const int32_t AttackDir = (P.Team == 0) ? HomeAttackDir : (-HomeAttackDir);
		const bool bOnTarget = DoesShotHitTarget(Ball.Pos, ReleaseVel, AttackDir);

		TeamStats[P.Team].Shots++;
		TeamStats[P.Team].XG = std::round((TeamStats[P.Team].XG + XG) * 100.f) * 0.01f;
		if (P.StatIdx >= 0 && P.StatIdx < (int32_t)PlayerStats.size())
		{
			PlayerStats[P.StatIdx].Shots++;
			PlayerStats[P.StatIdx].XG = std::round((PlayerStats[P.StatIdx].XG + XG) * 100.f) * 0.01f;
		}
        const bool TrackCreator = Config.bEnableShotChainAttribution && !HistoricalReplay();
        const bool FinalPass = !bIsPenalty && (TrackCreator ? HasFinalPass(P) :
            (PrevPasserIdx >= 0 && PrevPasserIdx != P.Index && Players[PrevPasserIdx].Team == P.Team &&
             ElapsedMinutes() - PrevPassTimestamp < 3.5f && PrevPasserStatIdx >= 0 &&
             PrevPasserStatIdx < int(PlayerStats.size())));
        if (FinalPass) ++PlayerStats[PrevPasserStatIdx].KeyPasses;
		PendingShot.bActive = true;
		PendingShot.ShooterIdx = P.Index;
		PendingShot.ShooterStatIdx = P.StatIdx;
		PendingShot.Team = P.Team;
		PendingShot.XG = XG;
		PendingShot.bHitTarget = bOnTarget;
        PendingShot.TimerSec = 2.4f;
        if (bIsPenalty)
        {
            Ref.Penalty.TakenXG=XG;
            Ref.Penalty.Shot=true;
        }
        CloseActiveShotChain();
        BackPassTeam = -1;
        BackPassStreak = 0;
        bBackPassFlagged = false;
        FShotChain NewChain;
        NewChain.ShotId = static_cast<uint32_t>(ShotChains.HeadSerial + 1);
        NewChain.OriginalShooter = P.Index;
        NewChain.ShootingTeam = P.Team;
        NewChain.LaunchTick = Clock().Ticks;
        NewChain.LaunchStep = WorldStepCounter;
        NewChain.XG = XG;
        NewChain.bPenalty = bIsPenalty;
        NewChain.bLaunchOnTarget = bOnTarget;
        if (TrackCreator)
        {
            if (FinalPass)
            {
                NewChain.Creator = PrevPasserIdx;
                NewChain.CreatorStat = PrevPasserStatIdx;
            }
            PassRecipient = PrevPasserIdx = PrevPasserStatIdx = -1;
        }
        const EBallEventKind ShotEvKind = bIsPenalty ? EBallEventKind::PenaltyRelease :
            (P.AnimState == EActionAnim::Header ? EBallEventKind::KickHeader : EBallEventKind::KickShot);
        const uint64_t ShotEvId = RecordBallEvent(ShotEvKind, P.Index, Vec3{}, ReleaseVel, Ball.Pos, 0, NewChain.ShotId);
        NewChain.LaunchEventId = ShotEvId;
        CurrentShotId = static_cast<uint32_t>(ShotChains.Push(NewChain));
        PendingShot.ShotId = CurrentShotId;
        RecentShotSteps[RecentShotCount % RecentShotSteps.size()] = WorldStepCounter;
        ++RecentShotCount;
        if (RecentShotCount >= RecentShotSteps.size())
        {
            const uint32_t OldestShotStep = RecentShotSteps[RecentShotCount % RecentShotSteps.size()];
            const uint32_t SpanSteps = WorldStepCounter >= OldestShotStep ? WorldStepCounter - OldestShotStep : 999u;
            if (SpanSteps <= 150u)
                RecordAnomaly(EAnomalyFlags::RapidShotBurst, ShotEvId, CurrentShotId, int32_t(SpanSteps));
        }
        ReadShot(P, bIsPenalty);
		ActivePass.bActive = false;

		// Only high-importance shots enter keyTimeline (doc §8.1: importance >= 75)
		if (bIsPenalty || XG >= 0.25f)
		{
			char Buf[128];
			std::snprintf(Buf, sizeof(Buf), "%s %s 威胁射门 (xG %.2f)", EventLabel().c_str(), P.Profile.Name.c_str(), XG);
			RecordTimelineEvent("SHOT", P.Team, P.Profile.Id, P.Profile.Name, -1, "", XG, "", 80, Buf);
		}
	}

    void FSimMatchWorld::ReadShot(const FSimPlayer& P, bool bIsPenalty)
    {
        // Only after the strike can the keeper read the new trajectory.
        // A runner between eyes and ball can delay that first directional step.
        const auto& Keeper = Players[(1 - P.Team) * 11];
        const Vec3 Sight = Ball.Pos - Keeper.Pos;
        const float Range = Sight.Len2D();
        const Vec3 Axis = Sight.Norm2D();
        float Screen = 0;
        for (const auto& Other : Players)
        {
            if (Other.Index == Keeper.Index || Other.Index == P.Index || Other.Unavailable()) continue;
            const Vec3 Offset = Other.Pos - Keeper.Pos;
            const float Along = Vec3::Dot2D(Offset, Axis);
            if (Along < .8f || Along > Range - .65f) continue;
            const float Distance = (Offset - Axis * Along).Len2D();
            Screen = std::max(Screen, ClampF((.85f - Distance) / .56f, 0.f, 1.f));
        }
        const int Tier = Config.bHumanControlsHome && Keeper.Team == 0 ? std::max(3, Config.DifficultyTier)
                                                                      : Config.DifficultyTier;
        const float Reflex = ClampF((Keeper.Profile.GKReflexes - 38.f) / 55.f, 0.f, 1.f);
        const float Read = ClampF((Keeper.Profile.GKAwareness - 38.f) / 55.f, 0.f, 1.f);
        PendingShot.KeeperReadSec = .035f + GetDifficultyParams(Tier).GKReactionSec * (.97f - .60f * Reflex) +
                                    (.030f + .068f * Screen) * (1.f - .57f * Read);
        PendingShot.CommitSec = PendingShot.PenaltyLean = 0.f;
        if (bIsPenalty && Config.bEnableStructuredPenalty && !HistoricalReplay())
        {
            // Reuse the keeper's pre-kick decision, including a manual choice.
            PendingShot.PenaltyLean = Ref.KeeperPlan / 2.67f;
            PendingShot.CommitSec = .32f - .075f*Read - .042f*Keeper.Profile.bHasGKPenalty;
            PendingShot.KeeperReadSec = .035f + .045f*(1.f-Reflex);
        }
    }

	void FSimMatchWorld::IssueCard(FSimPlayer& P, bool bDirectRed)
	{
		if (P.bSentOff || P.StatIdx < 0 || P.StatIdx >= (int32_t)PlayerStats.size()) return;
		FSimPlayerMatchStat& S = PlayerStats[P.StatIdx];
		S.InfractionsSinceCard = 0;
		std::string CardType = "YELLOW";
		if (bDirectRed)
		{
			S.RedCards++;
			TeamStats[P.Team].RedCards++;
			P.bSentOff = true;
			S.bSentOff = true;
			S.bOnPitch = false;
			S.SubOutMinute = static_cast<int32_t>(std::floor(MatchMinutes));
			if (Ball.OwnerIdx == P.Index) Ball.OwnerIdx = -1;
			if (HumanControlledIdx == P.Index)
			{
				for (int32_t s = 1; s < 11; ++s)
				{
					if (!Players[s].Unavailable()) { HumanControlledIdx = s; break; }
				}
			}
			CardType = "RED";
			ShowBanner("RED CARD", P.Profile.Name + " 红牌罚下!", 2.4f);
		}
		else
		{
			S.YellowCards++;
			TeamStats[P.Team].YellowCards++;
			if (S.YellowCards >= 2)
			{
				S.RedCards++;
				TeamStats[P.Team].RedCards++;
				P.bSentOff = true;
				S.bSentOff = true;
				S.bOnPitch = false;
				S.SubOutMinute = static_cast<int32_t>(std::floor(MatchMinutes));
				if (Ball.OwnerIdx == P.Index) Ball.OwnerIdx = -1;
				if (HumanControlledIdx == P.Index)
				{
					for (int32_t s = 1; s < 11; ++s)
					{
						if (!Players[s].Unavailable()) { HumanControlledIdx = s; break; }
					}
				}
				CardType = "YELLOW_RED";
				ShowBanner("SENT OFF", P.Profile.Name + " 两黄变一红罚下!", 2.4f);
			}
			else
			{
				ShowBanner("YELLOW CARD", P.Profile.Name + " 黄牌警告", 1.8f);
			}
		}
		char Buf[128];
		std::snprintf(Buf, sizeof(Buf), "%s %s (%s)", EventLabel().c_str(), P.Profile.Name.c_str(),
			CardType == "YELLOW" ? "黄牌" : (CardType == "RED" ? "红牌" : "两黄变红"));
		RecordTimelineEvent("CARD", P.Team, P.Profile.Id, P.Profile.Name, -1, "", 0.f, CardType, 85, Buf);
        // Signed one-based slot keeps two cautions followed by a red in the correct order.
        if (!bDirectRed) Ref.CardSignals.push_back(P.Index+1);
        if (P.bSentOff)
        {
            CancelAssessment(P);
            Ref.CardSignals.push_back(-P.Index-1);
            Ref.SentThisStop|=1<<P.Index;
            CancelTeamSubstitution(P.Team,P.Slot);
            int Left=0;
            for (const auto& Q:Players) Left+=Q.Team==P.Team && !Q.bSentOff;
            if (Left<7 && !Ref.Abandoned)
            {
                Ref.Abandoned=true;
                Ref.SignalStep=WorldStepCounter;
                Ref.Crew[0].Show(Laws::Signal::End,120,{});
                Phase=EMatchPhase::FullTime; ClockRunning=false;
                RestartStage=ERestartStage::None;
                SetPieceType=ESetPieceType::None;
                Ball.OwnerIdx=-1; Ball.Vel={};
                Ref.Pending={};
                const std::string Message=std::string(P.Team?"客队":"主队")+"场上不足七人，比赛中止";
                RecordTimelineEvent("ABANDONED",P.Team,-1,"",-1,"",0,"",100,Message);
                ShowBanner("比赛中止",Message,6.f);
            }
        }
        if (RestartStage==ERestartStage::Reaction)
        {
            RestartTicks=std::max(RestartTicks,18+73*int(Ref.CardSignals.size())-int(WorldStepCounter-Ref.SignalStep));
            PhaseTimer=RestartTicks*SimFixedDt;
        }
	}

	void FSimMatchWorld::RecordTimelineEvent(const std::string& Type, int32_t Team, int32_t PlayerId, const std::string& PlayerName,
		int32_t AssistPlayerId, const std::string& AssistName, float XG, const std::string& CardType, int32_t Importance, const std::string& Commentary)
	{
		FSimTimelineEvent E;
		E.Sequence = NextEventSeq++;
		E.TimestampMs = PeriodStart()*60000 + int32_t(int64_t(Clock().Ticks)*60000/TicksPerMinute());
        E.Minute = EventMinute();
        E.Period = Half;
        E.AddedSeconds = EventAdded();
        E.Type = Type;
		E.Team = Team;
		E.PlayerId = PlayerId;
		E.PlayerName = PlayerName;
		E.AssistPlayerId = AssistPlayerId;
		E.AssistName = AssistName;
		E.XG = XG;
		E.CardType = CardType;
		E.Importance = Importance;
		E.HomeScore = HomeGoals;
		E.AwayScore = AwayGoals;
		E.Commentary = Commentary;
		Timeline.push_back(E);
	}

	static std::string PosToRatingGroup(const std::string& Pos, bool bIsGK)
	{
		if (bIsGK || Pos == "GK") return "GK";
		if (Pos == "CB" || Pos == "LCB" || Pos == "RCB" || Pos == "LB" || Pos == "RB" || Pos == "LWB" || Pos == "RWB" || Pos == "DMF") return "DEFENDER";
		if (Pos == "CF" || Pos == "ST" || Pos == "SS" || Pos == "LWF" || Pos == "RWF" || Pos == "LW" || Pos == "RW" || Pos == "AMF") return "ATTACKER";
		return "MIDFIELDER";
	}

	FRatingBreakdown FSimMatchWorld::ComputePlayerRatingV2(const FSimPlayerMatchStat& S, int32_t OwnGoals, int32_t OppGoals) const
	{
		FRatingBreakdown B;
		B.Position = S.Pos;
		B.Group = PosToRatingGroup(S.Pos, S.bIsGK);
		B.Base = 6.2f;
		const float PassRate01 = (S.PassesAttempted > 0)
			? (static_cast<float>(S.PassesCompleted) / static_cast<float>(S.PassesAttempted))
			: ((B.Group == "DEFENDER") ? 0.74f : 0.76f);

		auto AddTerm = [&](const char* K, float V)
		{
			if (std::fabs(V) > 0.0005f) B.Terms.push_back({ K, std::round(V * 100.f) * 0.01f });
		};

		float Sum = B.Base;
		if (B.Group == "GK")
		{
			const float Sv = S.Saves * 0.26f;
			const float Gl = S.Goals * 1.0f;
			AddTerm("saves", Sv);
			AddTerm("goals", Gl);
			Sum += Sv + Gl;
		}
		else if (B.Group == "DEFENDER")
		{
			const float Tk = S.Tackles * 0.13f;
			const float In = S.Interceptions * 0.11f;
			const float Cl = S.Clearances * 0.04f;
			const float Gl = S.Goals * 0.45f;
			const float As = S.Assists * 0.28f;
			const float Pa = 0.5f * (PassRate01 - 0.74f);
			const float Fl = -S.Fouls * 0.06f;
			AddTerm("tackles", Tk);
			AddTerm("interceptions", In);
			AddTerm("clearances", Cl);
			AddTerm("goals", Gl);
			AddTerm("assists", As);
			AddTerm("passing", Pa);
			AddTerm("fouls", Fl);
			Sum += Tk + In + Cl + Gl + As + Pa + Fl;
		}
		else
		{
			const float Gl = S.Goals * 0.85f;
			const float As = S.Assists * 0.45f;
			const float SoT = S.ShotsOnTarget * 0.08f;
			const float Kp = S.KeyPasses * 0.10f;
			const float Pa = 0.5f * (PassRate01 - 0.76f);
			const float Fl = -S.Fouls * 0.05f;
			AddTerm("goals", Gl);
			AddTerm("assists", As);
			AddTerm("shotsOnTarget", SoT);
			AddTerm("keyPasses", Kp);
			AddTerm("passing", Pa);
			AddTerm("fouls", Fl);
			Sum += Gl + As + SoT + Kp + Pa + Fl;
		}

		B.ResultMod = (OwnGoals > OppGoals) ? 0.2f : ((OwnGoals < OppGoals) ? -0.2f : 0.f);
		B.CardPenalty = S.YellowCards * 0.25f + S.RedCards * 0.9f;
		B.Subtotal = std::round((Sum + B.ResultMod - B.CardPenalty) * 100.f) * 0.01f;

		float R = ClampF(B.Subtotal, 4.5f, 9.6f);
		R = std::round(R * 10.f) * 0.1f;

		// 9.0 Quality Gate (doc §6.2)
		if (R > 8.9f)
		{
			const bool bWon = (OwnGoals > OppGoals);
			const bool bClean = (OppGoals == 0);
			bool bQualified = false;
			if (B.Group == "GK")            bQualified = bClean && S.Saves >= 5;
			else if (B.Group == "DEFENDER") bQualified = bClean && (S.Tackles + S.Interceptions) >= 8;
			else if (B.Group == "ATTACKER") bQualified = bWon && (S.Goals >= 2 || (S.Goals >= 1 && S.XG >= 0.8f));
			else                            bQualified = bWon && S.Assists >= 2;
			if (!bQualified)
			{
				R = 8.9f;
				B.bCapped = true;
			}
		}
		B.Rating = R;
		return B;
	}

	void FSimMatchWorld::RecomputeRatingsAndMVP(int32_t& OutGlobalMVPPlayerId, int32_t& OutHomeMVPPlayerId, int32_t* GlobalEntry, int32_t* HomeEntry)
    {
        if (GlobalEntry) *GlobalEntry=-1;
        if (HomeEntry) *HomeEntry=-1;
		OutGlobalMVPPlayerId = -1;
		OutHomeMVPPlayerId = -1;
		float BestGlobal = -1.f;
		float BestHome = -1.f;
		for (auto& S : PlayerStats)
		{
			const int32_t OwnG = (S.Team == 0) ? HomeGoals : AwayGoals;
			const int32_t OppG = (S.Team == 0) ? AwayGoals : HomeGoals;
			S.RatingBreakdown = ComputePlayerRatingV2(S, OwnG, OppG);
			if (S.Minutes > 0 || S.bOnPitch)
			{
				if (S.RatingBreakdown.Rating > BestGlobal)
				{
					BestGlobal = S.RatingBreakdown.Rating;
					OutGlobalMVPPlayerId = S.PlayerId;
                    if (GlobalEntry) *GlobalEntry=int32_t(&S-PlayerStats.data());
				}
				if (S.Team == 0 && S.RatingBreakdown.Rating >= 7.5f && S.RatingBreakdown.Rating > BestHome)
				{
					BestHome = S.RatingBreakdown.Rating;
					OutHomeMVPPlayerId = S.PlayerId;
                    if (HomeEntry) *HomeEntry=int32_t(&S-PlayerStats.data());
				}
			}
		}
	}

	void FSimMatchWorld::ShowBanner(const std::string& Title, const std::string& Sub, float Duration)
	{
		Banner.Title = Title;
		Banner.Subtitle = Sub;
		Banner.RemainingSec = Duration;
	}

	void FSimMatchWorld::Initialize(
		const FSimMatchConfig& InConfig,
		const std::vector<FSimPlayerProfile>& HomeXI,
		const std::vector<FSimPlayerProfile>& AwayXI,
		const std::vector<std::pair<float, float>>& HomeAnchors,
		const std::vector<std::pair<float, float>>& AwayAnchors)
	{
		Config = InConfig; Forfeited=false; HeaderInput={};
        AI = {};
        RngState = InConfig.RandomSeed ? InConfig.RandomSeed : 2027001u;
		TimeScaleMatchMinPerSec = 90.f / static_cast<float>(std::max(1, Config.RealDurationMinutes) * 60);
		Half = 1;
        Periods = {};
        IntervalTicks = RestartTicks = RestartSerial = DeadTicks = AllowanceTicks = SubDelay = PenaltyViewTicks = 0;
        ExtendedKeeper=-1;
        StoppageChecked=false;
        ClockRunning = WaitingPenalty = ResumeRequested = ProtectedRestart = false;
        RestartStage = ERestartStage::None;
        Banner = {};
        MatchMinutes = 0.f;
		HomeGoals = 0;
		AwayGoals = 0;
		HomeShots = 0;
		AwayShots = 0;
		HomePasses = 0;
		AwayPasses = 0;
        UnsettledSec = 0;
        HomePossessionSec = 0.f;
        AwayPossessionSec = 0.f;
        RestartRuns={};
        Openings={};
        DecideOpening(0);
        HomeAttackDir = PeriodDirection(0);
        bIsPenaltyKick = false;
		Accumulator = 0.f;
		PassRecipient = PrevPasserIdx = -1;
		PrevPasserStatIdx = -1;
		PrevPassTimestamp = -10.f;
		LastWholeMinute = 0;
		NextEventSeq = 1;
		ActivePass = FActivePassState();
        WhistleRead={};
		PendingShot = FPendingShotState();
		BallEvents.Clear();
		ShotChains.Clear();
		Anomalies.Clear();
		DecisionTraces.Clear();
		PendingDecisionTrace = {};
		bHasPendingDecisionTrace = false;
		ActivePolicyMode = Config.PolicyMode;
		PolicyFallbackStreak = 0;
		PolicyFallbackTotal = 0;
		PolicyCircuitBroken = false;
		WorldStepCounter = 0;
        Ref = {}; Shootout = {};
        AssessmentTicks=AtLineCount=0;
        ResetOfficials();
		CurrentShotId = 0;
		LastBallEventId = 0;
		BallEventAckCursor = 0;
		bBallEventConsumerActive = false;
		bOverrunFlagged = false;
		AnomalyFlags = 0;
		ExtraPlayRunawayHalfMask = 0;
		StaticBallTicks = 0;
		RecentShotSteps = {};
		RecentShotCount = 0;
		BackPassTeam = -1;
		BackPassStreak = 0;
		BackPassAnchorX = 0.f;
		bBackPassFlagged = false;
		KeeperDistTeam = -1;
		KeeperDistStep = 0;
		KeeperDistEventId = 0;
		bKeeperDistFlagged = false;
		TeamStats[0] = FSimTeamStats();
		TeamStats[1] = FSimTeamStats();
		PlayerStats.clear();
		Timeline.clear();
		Coaches = {};
        CoachSequence = {};
        CoachHistory.clear();
        HomeSubsUsed = 0;
		PendingHomeSubs.clear();
		SubbedOutPlayerIds.clear();
		CompletedSubEvents.clear();
		TeamSubsUsed = {};
		PendingAwaySubs.clear();
		AwaySubbedOutIds.clear();
		Reserves = {};
		KeeperSafePassStreak = {};
		LastGoalCreditedScorerIdx = -1;
		bLastGoalOwnGoal = false;
		bLastGoalKeeperDeflection = false;
		EventLog.clear();

		for (int32_t i = 0; i < 22; ++i)
		{
			FSimPlayer& P = Players[i];
			P = FSimPlayer();
			P.Index = i;
			P.Team = (i < 11) ? 0 : 1;
			P.Slot = i % 11;
			if (P.Team == 0 && P.Slot < (int32_t)HomeXI.size()) P.Profile = HomeXI[P.Slot];
			else if (P.Team == 1 && P.Slot < (int32_t)AwayXI.size()) P.Profile = AwayXI[P.Slot];
			P.Profile.bIsGK = (P.Slot == 0);
            P.Stamina = ClampF(P.Profile.InitialStamina, 15.f, 100.f);
            if (P.Slot >= int(P.Team ? AwayXI.size() : HomeXI.size()))
            {
                static const char* Names[] = {"GK",  "LB",  "CB",  "CB", "RB", "DMF",
                                              "CMF", "CMF", "LWF", "CF", "RWF"};
                static constexpr int Roles[] = {7, 4, 5, 5, 4, 2, 0, 0, 4, 1, 4};
                P.Profile.Pos = Names[P.Slot];
                P.Profile.RoleCode = Roles[P.Slot];
            }

            if (P.Team == 0 && P.Slot < (int32_t)HomeAnchors.size())
			{
				P.AnchorNormX = HomeAnchors[P.Slot].first;
				P.AnchorNormY = HomeAnchors[P.Slot].second;
			}
			else if (P.Team == 1 && P.Slot < (int32_t)AwayAnchors.size())
			{
				P.AnchorNormX = AwayAnchors[P.Slot].first;
				P.AnchorNormY = AwayAnchors[P.Slot].second;
			}
			else
			{
                static constexpr float X[] = {-.44f, -.22f, -.25f, -.25f, -.22f, -.09f,
                                              .06f,  .06f,  .25f,  .30f,  .25f};
                static constexpr float Y[] = {0, .34f, .12f, -.12f, -.34f, 0, .20f, -.20f, .30f, 0, -.30f};
                P.AnchorNormX = X[P.Slot];
                P.AnchorNormY = Y[P.Slot];
            }
			P.DecisionTimer = RandRange(0.02f, 0.16f);
			P.StatIdx = CreatePlayerStatEntry(P, true);
		}

        SetupKickOff(PeriodKicker(0));
        ShowBanner("KICK OFF", Config.bDrawEnds ? OpeningLabel() : "上半场比赛开始", 2.f);
	}

    namespace Tactics { static void ReadNumbers(FSimMatchWorld&, FTacticalState&); }

    int FSimMatchWorld::KickOffTaker(int Team) const
    {
        int Best = 11 * Team;
        float Score = -1000;
        for (int I = Team * 11 + 1; I < Team * 11 + 11; ++I)
        {
            const auto& P = Players[I];
            if (P.Unavailable()) continue;
            const float Value = (P.Profile.Pos == "CF" ? 3.f : 0.f) + P.ShapeX() - std::fabs(P.ShapeY()) +
                                .002f * P.Profile.ShortPass;
            if (Value > Score)
            {
                Score = Value;
                Best = I;
            }
        }
        return Best;
    }

    void FSimMatchWorld::SetupKickOff(int32_t KickOffTeam)
    {
        ResetPlay();
        Ref.Indirect=false;
        bIsPenaltyKick = false;
        SetPieceSpot={0,0,BallRadius};
        if (!HistoricalReplay()) Tactics::ReadNumbers(*this, AI);
        const int Taker = KickOffTaker(KickOffTeam);
        for(auto& Athlete:Players) { Athlete.WindTicks=Athlete.StrikeType=Athlete.WindLength=0; Athlete.PendingStrike={}; Athlete.NextTechnique=EStrikeTechnique::Auto; Athlete.HoldTime=Athlete.DiveLead=Athlete.RecoverTime=Athlete.ScoopTime=Athlete.ReboundWindow=Athlete.BraceTime=0; }
        Phase = EMatchPhase::KickOffWait;
		SetPieceType = ESetPieceType::KickOff;
		SetPieceTeam = KickOffTeam;
		PhaseTimer = 2.1f;

		Ball = FSimBall();
        GoalNet.Reset();
		Ball.Pos = { 0.f, 0.f, BallRadius };

		for (int32_t i = 0; i < 22; ++i)
		{
			FSimPlayer& P = Players[i];
			if (P.Unavailable())
			{
				P.Vel = { 0.f, 0.f, 0.f };
				P.Pos = P.Care.Outside()?P.Care.Entry:Vec3(P.Team == 0 ? -4.f : 4.f, PitchHalfY + 3.5f, 0.f);
				continue;
			}
			const float TeamDir = (P.Team == 0) ? (float)HomeAttackDir : (float)(-HomeAttackDir);
			// Place everyone inside their own half for kickoff
			float X = P.ShapeX() * (PitchHalfX * 2.f) * TeamDir;
            // Keep midfielders separated from the forwards at a restart.
            if (P.Slot && P.ShapeX() > -.18f) X = -TeamDir * ClampF(14.f - 39.f * P.ShapeX(), 2.5f, 20.f);
            float Y = P.ShapeY() * (PitchHalfY * 2.f) * TeamDir;
			if (TeamDir > 0.f) X = std::min(X, -2.5f);
			else               X = std::max(X,  2.5f);

			if (P.Slot == 0)
			{
				X = -TeamDir * (PitchHalfX - 4.0f);
				Y = 0.f;
			}
            else if (P.Index == Taker)
            {
                X = -TeamDir * .55f;
                Y = 0.f;
            }
            else
			{
				// Keep non-kickoff team outside center circle (9.15m)
				const float Dist = std::sqrt(X * X + Y * Y);
				if (P.Team != KickOffTeam && Dist < 9.5f)
				{
					X = -TeamDir * 9.8f;
				}
			}

			P.Pos = { ClampF(X, -PitchHalfX + 1.f, PitchHalfX - 1.f), ClampF(Y, -PitchHalfY + 1.f, PitchHalfY - 1.f), 0.f };
			P.Vel = { 0.f, 0.f, 0.f };
			P.FacingYawRad = (TeamDir > 0.f) ? 0.f : PI_F;
			P.AnimState = EActionAnim::Idle;
			P.AnimTimer = 0.f;
			P.StunTimer = 0.f;
			P.SkillTimer = P.SkillMiss = 0.f;
            P.Relaxed=0; P.WhistleRole=EWhistleRole::None; P.bInCornerBoxReady=P.InRestartWall=false;
		}

        HumanControlledIdx = KickOffTaker(0);
    }

    #include "SimCore/ManualInput.inl"
    #include "SimCore/PlayerReadiness.inl"
    #include "SimCore/Restart.inl"

    void FSimMatchWorld::SetupSetPiece(ESetPieceType Type, int32_t Team, const Vec3& Spot, bool bPenalty)
	{
        ResetPlay();
        Phase = EMatchPhase::SetPiece;
        SetPieceType = Type;
		SetPieceTeam = Team;
		bIsPenaltyKick = bPenalty;
		SetPieceSpot = { ClampF(Spot.X,-PitchHalfX,PitchHalfX), ClampF(Spot.Y,-PitchHalfY,PitchHalfY), BallRadius };
		// The final plant and swing add 10–23 native ticks. Direct deliveries
        // include the contact frame in the preparation itself.
        PhaseTimer = bPenalty ? 2.5f : Type==ESetPieceType::ThrowIn ? 2.4f :
            Type==ESetPieceType::CornerKick ? 2.65f : 2.3f;
        if (Type==ESetPieceType::CornerKick)
            SetPieceSpot=YDrill::CornerSpotWorld(Spot.Y<0,Team==0?HomeAttackDir:-HomeAttackDir);
        Ball = FSimBall();
        GoalNet.Reset();
		ActivePass.bActive = false;
		PendingShot.bActive = false;

		// Count restarts at release in TrackDelivery, never during positioning.

		for(auto& Athlete:Players) { Athlete.WindTicks=Athlete.StrikeType=Athlete.WindLength=0; Athlete.PendingStrike={}; Athlete.NextTechnique=EStrikeTechnique::Auto; Athlete.HoldTime=Athlete.DiveLead=Athlete.RecoverTime=Athlete.ScoopTime=Athlete.ReboundWindow=Athlete.BraceTime=0; Athlete.SkillTimer=Athlete.SkillMiss=0; Athlete.AirLeapTimer=0; Athlete.bInCornerBoxReady=false; Athlete.bAirClearPose=false; }
        Ball.Pos = SetPieceSpot;
        if (Type==ESetPieceType::DroppedBall) { SetupDrop(); return; }
		Ball.Vel = { 0.f, 0.f, 0.f };
		Ball.Spin = { 0.f, 0.f, 0.f };
		Ball.OwnerIdx = -1;

		// Pick best corner taker (Curve + AerialPass) for corners, or nearest outfielder otherwise
		int32_t TakerIdx = (Team == 0) ? 0 : 11;
		int32_t TakerSlotLocal = 0;
		if (Type == ESetPieceType::CornerKick)
		{
			float BestScore = -1e9f;
			for (int32_t s = 1; s < 11; ++s)
			{
				const int32_t idx = Team * 11 + s;
				if (Players[idx].Unavailable()) continue;
				const auto DR = YDrill::ComputeDrillRatings(Players[idx].Profile);
				const float sc = DR.CurveSkill * 0.6f + DR.AerialPassSkill * 0.4f;
				if (sc > BestScore) { BestScore = sc; TakerIdx = idx; TakerSlotLocal = s; }
			}
		}
        else if (bPenalty)
        {
            TakerIdx=PenaltyCandidate(Team);
            TakerSlotLocal=TakerIdx-Team*11;
        }
        else if (Type != ESetPieceType::GoalKick || Players[TakerIdx].Unavailable())
        {
			float BestD = 1e9f;
			for (int32_t s = 1; s < 11; ++s)
			{
				const int32_t idx = Team * 11 + s;
				if (Players[idx].Unavailable()) continue;
				const auto& A = Players[idx].Profile;
                float d = (Players[idx].Pos - SetPieceSpot).Len2D();
                if (Type == ESetPieceType::ThrowIn && !HistoricalReplay())
                {
                    const bool Full = A.Pos == "LB" || A.Pos == "RB";
                    if (Full) d -= 5.8f;
                    if (A.Pos == "CB" && std::fabs(SetPieceSpot.X) < 40.f) d += 7.4f;
                }
                if (Type == ESetPieceType::FreeKick && !bPenalty && Config.bEnableDirectFreeKick && !HistoricalReplay())
                {
                    const float Dir = Team ? -float(HomeAttackDir) : float(HomeAttackDir);
                    const float Range = (Vec3(Dir * PitchHalfX,0,0) - SetPieceSpot).Len2D();
                    if (Range < 41.f)
                    {
                        const float Delivery = .55f*A.Crossing + .45f*A.LongPass + 4.f*A.bHasPinpointCross;
                        const float Shot = .42f*A.LongShot + .26f*A.ShotPower + .32f*A.Finishing +
                                           5.f*A.bHasCurveShot + 3.f*A.bHasLongShot;
                        const float Direct = ClampF((33.f-Range)*.15f,0.f,1.f) *
                                             ClampF((20.f-std::fabs(SetPieceSpot.Y))*.11f,0.f,1.f);
                        d = -LerpF(Delivery,Shot,Direct) * (.83f+.17f*A.ProficiencyMul) -
                            .04f*Players[idx].Stamina + .035f*d;
                    }
                }
				if (d < BestD) { BestD = d; TakerIdx = idx; TakerSlotLocal = s; }
			}
		}

		const float TeamDir = (Team == 0) ? (float)HomeAttackDir : (float)(-HomeAttackDir);
		if (Type == ESetPieceType::CornerKick)
		{
			const float SideSign = (SetPieceSpot.Y >= 0.f) ? 1.f : -1.f;
			std::vector<FSimPlayerProfile> AttXI(11), DefXI(11);
			for (int32_t s = 0; s < 11; ++s)
			{
				AttXI[s] = Players[Team * 11 + s].Profile;
				DefXI[s] = Players[(1 - Team) * 11 + s].Profile;
			}
			const auto AttSlots = YDrill::BuildAttackingCornerSlots(TeamDir, SideSign, TakerSlotLocal, AttXI);
			const auto DefSlots = YDrill::BuildDefendingCornerSlots(TeamDir, SideSign, DefXI, AttSlots, TakerSlotLocal);
			for (int32_t s = 0; s < 11; ++s)
			{
				FSimPlayer& AP = Players[Team * 11 + s];
				if (!AP.Unavailable())
				{
					AP.Pos = AttSlots[s].Pos;
					AP.Vel = { 0.f, 0.f, 0.f };
					AP.FacingYawRad = AttSlots[s].FacingYaw;
					AP.bInCornerBoxReady = AttSlots[s].bBoxReady;
					AP.JostlePhase = RandRange(0.f, 6.28f);
				}
				FSimPlayer& DP = Players[(1 - Team) * 11 + s];
				if (!DP.Unavailable())
				{
					DP.Pos = DefSlots[s].Pos;
					DP.Vel = { 0.f, 0.f, 0.f };
					DP.FacingYawRad = DefSlots[s].FacingYaw;
					DP.bInCornerBoxReady = DefSlots[s].bBoxReady;
					DP.JostlePhase = RandRange(0.f, 6.28f);
				}
			}
			Ball.OwnerIdx = TakerIdx;
			if (Team == 0) HumanControlledIdx = TakerIdx;
		}
		else
		{
			Players[TakerIdx].Pos = { SetPieceSpot.X - TeamDir * 0.6f, SetPieceSpot.Y, 0.f };
			Players[TakerIdx].Vel = { 0.f, 0.f, 0.f };
			Players[TakerIdx].FacingYawRad = std::atan2(-SetPieceSpot.Y * 0.4f, TeamDir * 10.f);
			Ball.OwnerIdx = TakerIdx;
			if (Team == 0) HumanControlledIdx = TakerIdx;

        }
        if (Shootout.InProgress())
        {
            Ball.OwnerIdx=TakerIdx=Shootout.Taker;
            if (Team==0) HumanControlledIdx=TakerIdx;
        }
        // Settle on a side during the run-up. Neither the kicker's final
        // target nor the real exit velocity exists yet. Staying central is
        // a third choice, especially against a less accurate taker.
        if (bPenalty)
        {
            const auto& Kicker=Players[TakerIdx].Profile;
            const float Hold=ClampF(.27f-.0018f*Kicker.Finishing,.095f,.22f);
            const float Preference=Kicker.LeftFoot?.46f:.54f;
            Ref.KeeperPlan=Rand01()<Hold?0.f:(Rand01()<Preference?1.f:-1.f)*TeamDir*RandRange(2.05f,2.95f);
            Ref.LowDive=Rand01()<.61f;
        }
        Ref.Nominated=TakerIdx;
        if (Type == ESetPieceType::CornerKick && Config.bEnableStructuredCorner && !HistoricalReplay())
            PrepareCornerSupport(TakerIdx);
        ArrangeRestart(TakerIdx);

		switch (Type)
		{
		case ESetPieceType::CornerKick: ShowBanner("CORNER KICK", Team == 0 ? "主队角球" : "客队角球", 1.5f); break;
		case ESetPieceType::GoalKick:   ShowBanner("GOAL KICK",   Team == 0 ? "主队球门球" : "客队球门球", 1.3f); break;
		case ESetPieceType::ThrowIn:    ShowBanner("THROW IN",    Team == 0 ? "主队界外球" : "客队界外球", 1.2f); break;
		case ESetPieceType::FreeKick:
            if (Ref.Indirect) { ShowBanner("间接任意球",Team?"客队 · 须经另一人触球":"主队 · 须经另一人触球",2.5f); break; }
            ShowBanner(bPenalty ? "PENALTY!" : "FREE KICK", bPenalty ? (Team == 0 ? "主队点球!" : "客队点球!") : (Team == 0 ? "主队任意球" : "客队任意球"), bPenalty ? 2.0f : 1.6f); break;
		default: break;
		}
	}


	void FSimMatchWorld::Step(float Dt, const FPlayerInputCmd& HumanCmd)
	{
		Dt = ClampF(Dt, 0.f, 0.1f);
		Accumulator += Dt;
        // A tap between simulation ticks must survive a fast display, and a
        // slow frame must not turn a single manual switch into several switches.
        {
            // Preserve a direction tap shorter than one physics step.
            if (HumanCmd.MoveX*HumanCmd.MoveX+HumanCmd.MoveY*HumanCmd.MoveY>.01f && !LatchedInput.Kick())
            {
                LatchedInput.MoveX=HumanCmd.MoveX;
                LatchedInput.MoveY=HumanCmd.MoveY;
            }
            LatchedInput.bPassPressed |= HumanCmd.bPassPressed;
            LatchedInput.bThroughPressed |= HumanCmd.bThroughPressed;
            LatchedInput.bLobPressed |= HumanCmd.bLobPressed;
            LatchedInput.bShootPressed |= HumanCmd.bShootPressed;
            LatchedInput.bSkillPressed |= HumanCmd.bSkillPressed;
            LatchedInput.bTacklePressed |= HumanCmd.bTacklePressed;
            LatchedInput.bSwitchPressed |= HumanCmd.bSwitchPressed;
            if (HumanCmd.bPassPressed || HumanCmd.bThroughPressed || HumanCmd.bLobPressed ||
                HumanCmd.bShootPressed || HumanCmd.bSkillPressed)
            {
                LatchedInput.MoveX = HumanCmd.MoveX;
                LatchedInput.MoveY = HumanCmd.MoveY;
                LatchedInput.ChargeRatio = HumanCmd.ChargeRatio;
            }
        }
        int32_t SubSteps = 0;
        while (Accumulator >= SimFixedDt && SubSteps++ < 6)
        {
            auto Cmd = LatchedInput;
            LatchedInput = {};
            if (!(Cmd.bPassPressed || Cmd.bThroughPressed || Cmd.bLobPressed || Cmd.bShootPressed ||
                  Cmd.bSkillPressed) && Cmd.MoveX==0.f && Cmd.MoveY==0.f)
            {
                Cmd.MoveX = HumanCmd.MoveX;
                Cmd.MoveY = HumanCmd.MoveY;
            }
            Cmd.bSprint = HumanCmd.bSprint;
            Cmd.bCharging = HumanCmd.bCharging;
            if (Cmd.bCharging && !Cmd.Kick())
            {
                Cmd.ChargingAction=HumanCmd.ChargingAction;
                Cmd.ChargeRatio=HumanCmd.ChargeRatio;
            }
            Cmd.bWaitForOutlet = HumanCmd.bWaitForOutlet;
            // Players react to the first read immediately. A same-step
            // whistle can end a duel before a live turnover is established.
            // Settle the event per simulation tick, independent of render Hz.
            const auto ChangesBefore = AI.Turnovers;
            FixedTick(SimFixedDt, Cmd);
            if (Phase != EMatchPhase::LivePlay && AI.Turnovers != ChangesBefore)
                AI.Turnovers = ChangesBefore;
            Accumulator -= SimFixedDt;
        }
    }

	void FSimMatchWorld::FixedTick(float Dt, const FPlayerInputCmd& HumanCmd)
	{
		if (Banner.RemainingSec > 0.f)
		{
			Banner.RemainingSec = std::max(0.f, Banner.RemainingSec - Dt);
		}
		if (Ball.FreeKickGraceTimer > 0.f)
		{
			Ball.FreeKickGraceTimer = std::max(0.f, Ball.FreeKickGraceTimer - Dt);
		}

		if (Phase == EMatchPhase::FullTime)
		{
			return;
		}
		if (!HistoricalReplay()) for (auto& P:Players) P.ApplyFatigue();
        if (Phase!=EMatchPhase::HalfTime) ReadControls(HumanCmd);
        ++WorldStepCounter;
        MoveOfficials(Dt);
        if (Ref.Throwing>=0 && Phase==EMatchPhase::LivePlay)
        {
            WaitForEntry(Dt);
            return;
        }
        if (Shootout.InProgress() && Phase==EMatchPhase::LivePlay && RestartStage==ERestartStage::None)
        {
            StepShootoutBall(Dt);
            return;
        }
        if (!Shootout.Started && Config.bAdaptiveCoach && BuildoutReview >= 4) ObserveCoach();

		if (Phase == EMatchPhase::HalfTime)
        {
            if (IntervalTicks > 0) --IntervalTicks;
            PhaseTimer = IntervalTicks / 60.f;
            if (!IntervalTicks && (bAutoResumeHalfTime || ResumeRequested || ShootoutDue())) StartPeriod();
            return;
        }
        if (PenaltyViewTicks > 0) --PenaltyViewTicks;
        if (ClockRunning && !Shootout.Started)
        {
            AdvanceClock();
            if (RestartStage==ERestartStage::Reaction && !StoppageChecked)
            {
                CheckPeriodWhistle();
                if (Phase==EMatchPhase::HalfTime || Phase==EMatchPhase::FullTime) return;
            }
            else if (RestartStage!=ERestartStage::None && Clock().Announced>=0 &&
                     Clock().Ticks>=(PeriodEnd()-PeriodStart())*TicksPerMinute()+Clock().Target)
            {
                // The minimum can expire during the transition. Give this time
                // a reason, without re-opening a decision or cutting the run-up.
                WhistleRead={EEndPlay::OldRestart,WorldStepCounter};
                WhistleRead.Team=SetPieceTeam;
                WhistleRead.Age=DeadTicks;
            }
        }
        if (StepTransition(Dt))
        {
            if (!Shootout.Started && Config.ExtraPlayHardLimitTicks > 0 && ClockRunning)
                CheckPeriodWhistle();
            return;
        }

        if (Phase == EMatchPhase::KickOffWait || Phase == EMatchPhase::SetPiece)
        {
            if (SetPieceType==ESetPieceType::DroppedBall) { DropBall(); return; }
            const bool Waiting=AwaitingRestartInput();
            const bool Throw=SetPieceType==ESetPieceType::ThrowIn;
            const bool Timed=Throw || SetPieceType==ESetPieceType::GoalKick;
            if (Waiting && (!Timed || PhaseTimer<=(Throw?1.f:1.28f)))
            {
                auto& Taker=Players[InputOwner()];
                Taker.Vel={};
                Taker.AnimState=EActionAnim::Idle;
                // Keep the referee clock even when taking over from the AI
                // mid-approach. A whistle may change possession, never pass.
                if (Timed && CanWaitForOutlet())
                {
                    if (RestartDelay()) return;
                    if (!Ref.RestartObstructed) SearchForOutlet(Dt);
                }
                return;
            }
            else if (Ref.DelaySteps)
            {
                Ref.DelaySteps=0;
                if (Ref.Crew[0].Gesture==Laws::Signal::Count) Ref.Crew[0].Hold=0;
            }
            if (QueuedOwner>=0 && QueuedOwner==InputOwner())
            {
                // The player already chose the delivery. Keep the actual
                // throw / approach / plant, skip the AI's initial look around.
                const float Lead=SetPieceType==ESetPieceType::KickOff?.12f:
                    Throw?1.f:bIsPenaltyKick?1.47f:1.22f;
                PhaseTimer=std::min(PhaseTimer,Lead);
            }
            if (bIsPenaltyKick && ControlsPlayer() && SetPieceTeam==1 &&
                std::fabs(HumanCmd.MoveY)>.3f)
                Ref.KeeperPlan=std::copysign(2.55f,HumanCmd.MoveY);
            if (bIsPenaltyKick && Ball.OwnerIdx>=0 && ControlsPlayer() && !SetPieceTeam &&
                HumanCmd.bSkillPressed)
            {
                const auto& Kicker=Players[Ball.OwnerIdx];
                if (Kicker.WindTicks>0)
                    Ref.FakeAfterPlant=true;
                else if (!Ref.Feinted && PhaseTimer<1.45f)
                {
                    Ref.Feinted=true;
                    Ref.HesitateTicks=14;
                }
            }
            // Only the approach and off-ball runs advance.
            // No challenges for the ball, clock or loss until actual release.
            StepRestartRuns(Dt);
            if (bIsPenaltyKick && Ball.OwnerIdx>=0)
            {
                const auto& Shooter=Players[Ball.OwnerIdx];
                const float Until=std::max(0.f,RestartPose::UntilPenalty(Shooter,PhaseTimer)-Dt);
                PreparePenaltyLine(Dt,Until);
            }
            if (Ball.OwnerIdx>=0 && Players[Ball.OwnerIdx].WindTicks>0)
            {
                auto& K=Players[Ball.OwnerIdx];
                K.AnimTimer=std::max(0.f,K.AnimTimer-Dt);
                AdvanceStrike(K,Dt);
                if (RestartStage==ERestartStage::Reaction) return;
                PhaseTimer=K.WindTicks*SimFixedDt;
                if (!K.WindTicks) FinishRestart();
                return;
            }
            float Approach=Dt;
            if (bIsPenaltyKick && Ref.HesitateTicks>0)
            {
                // A change of pace during the approach is legal. Preserve
                // normal swing speed and advance neither clock while planting.
                const float Beat=float(15-Ref.HesitateTicks)*3.14159265f/15.f;
                Approach*=1.f-.78f*std::sin(Beat);
                --Ref.HesitateTicks;
            }
            PhaseTimer=std::max(0.f,PhaseTimer-Approach);
            if (Phase==EMatchPhase::SetPiece && Ball.OwnerIdx>=0)
                StepRunUp(Players[Ball.OwnerIdx],Dt);
            if (PhaseTimer<.0001f)
            {
                // A throw or corner is released immediately. A planted kick
                // is checked at its actual strike marker below in AdvanceStrike.
                if ((SetPieceType==ESetPieceType::ThrowIn || SetPieceType==ESetPieceType::CornerKick) &&
                    CheckRelease()) return;
                if (SetPieceType == ESetPieceType::KickOff)
				{
                    const int32_t Kicker = KickOffTaker(SetPieceTeam);
                    Ball.OwnerIdx = Kicker;
					Ball.LastTouchPlayerIdx = Kicker;
					Ball.LastTouchTeam = SetPieceTeam;
                    PlanTeams(0);
                    if (QueuedOwner==Kicker)
                    {
                        auto& T=Players[Kicker];
                        ExecutePass(T,FacingAim(T,QueuedKick),QueuedKick.bThroughPressed,QueuedKick.bLobPressed,QueuedKick.ChargeRatio,1.4f,SetPieceType);
                        QueuedOwner=-1;
                    }
                    else PlanRestart(Players[Kicker], SetPieceType);
                }
				else if (Ball.OwnerIdx >= 0)
				{
					FSimPlayer& Taker = Players[Ball.OwnerIdx];
                    PlanTeams(0);
                    const float TeamDir = (Taker.Team == 0) ? (float)HomeAttackDir : (float)(-HomeAttackDir);
					if (QueuedOwner==Taker.Index && SetPieceType!=ESetPieceType::ThrowIn && !bIsPenaltyKick)
                    {
                        const auto Aim=FacingAim(Taker,QueuedKick,.50f);
                        if (QueuedKick.bShootPressed && SetPieceType==ESetPieceType::FreeKick)
                            ExecuteShot(Taker,Aim,QueuedKick.ChargeRatio,1.6f);
                        else ExecutePass(Taker,Aim,QueuedKick.bThroughPressed,QueuedKick.bLobPressed || QueuedKick.bShootPressed,
                                         QueuedKick.ChargeRatio,1.4f,SetPieceType);
                        QueuedOwner=-1;
                    }
                    else if (SetPieceType == ESetPieceType::CornerKick && Config.bEnableStructuredCorner && !HistoricalReplay())
                    {
                        ChooseCorner(Taker);
                    }
                    else if (SetPieceType == ESetPieceType::CornerKick)
					{
						// Use shared Magnus curve corner delivery targeting near/central/far zones
						const bool bLeftC = (SetPieceSpot.Y < 0.f);
						const float SideSign = bLeftC ? 1.f : -1.f;
						const Vec3 LocalCorner = YDrill::CornerSpotWorld(bLeftC, 1.f);
						Vec3 TargetZone;
						TargetZone = Vec3(RandRange(42.5f, 47.6f), RandRange(-4.2f, 4.2f), 0.f);
						std::vector<Vec3> Stroke;
						for (int k = 0; k <= 8; ++k)
						{
							const float t = k / 8.f;
							Vec3 pt = LocalCorner * (1.f - t) + TargetZone * t;
							pt.X += std::sin(t * PI_F) * (Taker.Profile.LeftFoot == bLeftC ? -2.2f : 2.8f);
							Stroke.push_back(pt);
						}
						YDrill::FRng Drng(RngState ^ 0xC091E5u);
						const auto Plan = YDrill::BuildCornerDeliveryPlan(Taker.Profile, bLeftC, Stroke, 1.6f, Drng);
						RngState = Drng.State;
						Ball.OwnerIdx = -1;
						Ball.LastTouchPlayerIdx = Taker.Index;
						Ball.LastTouchTeam = Taker.Team;
						Ball.Pos = { TeamDir * LocalCorner.X, LocalCorner.Y, BallRadius };
						Ball.Vel = { TeamDir * Plan.ActualLaunchVel.X, Plan.ActualLaunchVel.Y, Plan.ActualLaunchVel.Z };
						Ball.Spin = { 0.f, -2.5f, TeamDir * Plan.ActualSpinZ };
						Taker.TouchCooldown = 0.45f;
						Taker.AnimState = EActionAnim::KickPass;
						Taker.AnimTimer = 0.35f;
						for (auto& A : Players) A.bInCornerBoxReady = false;
                        OnPassReleased(Taker, Ball.Vel, false, SetPieceType);
                        (void)SideSign;
					}
					else if (SetPieceType == ESetPieceType::ThrowIn)
                    {
                        ReleaseThrow(Taker);
                    }
                    else if (SetPieceType == ESetPieceType::FreeKick && bIsPenaltyKick)
					{
                        if (QueuedOwner==Taker.Index && QueuedKick.bShootPressed)
                        {
                            Ref.Aimed=true;
                            Ref.Aim=ClampF(QueuedKick.MoveY,-1.f,1.f);
                            Ref.Power=ClampF(QueuedKick.ChargeRatio,0.f,1.f);
                            QueuedOwner=-1;
                        }
                        if (Shootout.InProgress() || (Taker.Team==0 && Ref.Aimed))
                            PlacePenalty(Taker);
                        else if (Config.bEnableStructuredPenalty && !HistoricalReplay())
                            ChoosePenalty(Taker);
                        else
                        {
                            PlacePenalty(Taker);
                        }
					}
					else
					{
                        PlanRestart(Taker, SetPieceType);
                    }
                }
                if (Ball.OwnerIdx>=0 && Players[Ball.OwnerIdx].WindTicks>0)
                    PhaseTimer=Players[Ball.OwnerIdx].WindTicks*SimFixedDt;
                else FinishRestart();
            }
            if (!Shootout.Started && Config.ExtraPlayHardLimitTicks > 0 && ClockRunning)
                CheckPeriodWhistle();
			return;
		}

		// ---- LivePlay ----
		ClockRunning = true;
        if (WaitingPenalty && !PendingShot.bActive && (Ball.OwnerIdx<0 || !Players[Ball.OwnerIdx].PenaltyStrike))
            WaitingPenalty = false;

        if (PendingShot.bActive)
		{
			PendingShot.TimerSec -= Dt;
            PendingShot.CommitSec = std::max(0.f, PendingShot.CommitSec - Dt);
            PendingShot.KeeperReadSec = std::max(0.f, PendingShot.KeeperReadSec - Dt);
			if (PendingShot.TimerSec <= 0.f) PendingShot.bActive = false;
		}

        if (Ref.Penalty.NeedsRuling() && (Ball.OwnerIdx>=0 || (Ball.Vel.Len()<.16f && Ball.Pos.Z<.15f)) &&
            CheckPenalty(Ball.OwnerIdx)) { CheckPeriodWhistle(); return; }
        if (ExtendedKeeper>=0 && (Ball.OwnerIdx>=0 || (Ball.Vel.Len()<.14f && Ball.Pos.Z<=BallRadius+.012f)))
        {
            CheckPeriodWhistle();
            return;
        }
        if (CheckKeeperTime() || Screened()) { CheckPeriodWhistle(); return; }
        StepAllPlayers(Dt, HumanCmd);
        if (Phase != EMatchPhase::LivePlay)
        {
            CheckPeriodWhistle(); // foul or offside during a duel
            return;
        }
        AssessBenefit();
        if (Phase!=EMatchPhase::LivePlay) { CheckPeriodWhistle(); return; }
        const unsigned Landings = Ball.LandingSerial;
        const float PreviousRebound = AI.ReboundTime;
        // The glove reaches its release marker at the end of this step.
        // Integrating a full flight step here would start 20-30 cm ahead
        // of the hand in both the picture and the referee's observation.
        const bool JustThrown=Ref.FromHand>=0 && ActivePass.ExitStep==WorldStepCounter &&
            Players[Ref.FromHand].Distribution.Contact();
        if (!JustThrown) StepBall120Hz(Dt);
        HandleBallBoundariesAndGoals();
        // A kick, body contact, deflection or rebound in the player/ball
        // loop changes the observable situation before this tick is shown.
        if (Phase == EMatchPhase::LivePlay &&
            (Ball.OwnerIdx != AI.Owner || Ball.LastTouchPlayerIdx != AI.LastTouch ||
             AI.ReboundTime != PreviousRebound || Ball.LandingSerial != Landings ||
             (AI.Control.Kind == EBallSituation::KeeperHands && Ball.OwnerIdx >= 0 &&
              Players[Ball.OwnerIdx].HoldTime <= 0) ||
             (Ball.OwnerIdx >= 0 && Players[Ball.OwnerIdx].BraceTime >= .45f)))
            PlanTeams(0);
        // Evaluate only after a complete live tick, including a possible
        // goal. Never revisit an old stoppage during its cut or run-up.
        if (KeeperDistTeam >= 0 && WorldStepCounter >= KeeperDistStep && WorldStepCounter - KeeperDistStep > 240u)
            KeeperDistTeam = -1;
        if (Phase == EMatchPhase::LivePlay && Ball.OwnerIdx < 0 &&
            Ball.Vel.Len2D() < 0.15f && Ball.Pos.Z <= BallRadius + 0.02f)
        {
            ++StaticBallTicks;
            if (StaticBallTicks == 48)
                RecordAnomaly(EAnomalyFlags::BallStaticUnclaimed, LastBallEventId, CurrentShotId, StaticBallTicks);
        }
        else
        {
            StaticBallTicks = 0;
        }
        CheckPeriodWhistle();
    }

    // Same drag and Magnus model for kick planning and the 120 Hz simulation.
    static Vec3 ComputeAccel(const Vec3& V, const Vec3& Spin)
    {
        const float Speed=V.Len();
        const float Cd=.46f-.25f*ClampF(Speed/19.f,0.f,1.f);
        Vec3 A=V*(-.042f*Cd*Speed)+Vec3::Cross(Spin,V)*.0115f;
        A.Z-=GravityZ;
        return A;
    }

    static Vec3 PlanFlight(Vec3 Delta,Vec3 Spin,float Seconds,float Limit)
    {
        Vec3 Launch=Delta*(1.f/Seconds);
        Launch.Z+=.5f*GravityZ*Seconds;
        const float H=Seconds/32.f, Decay=std::exp(-.55f*H);
        for (int Pass=0;Pass<5;++Pass)
        {
            Vec3 V=Launch, S=Spin, D{};
            for (int I=0;I<32;++I)
            {
                const Vec3 Mid=V+ComputeAccel(V,S)*(.5f*H);
                D+=Mid*H;
                V+=ComputeAccel(Mid,S)*H;
                S=S*Decay;
            }
            Launch+=(Delta-D)*(1.12f/Seconds);
        }
        return Launch*(Limit/std::max(Limit,Launch.Len()));
    }

	static float StandingWater(const Vec3& Pos,float Wet)
    {
        const float Patch=.5f+.25f*std::sin(Pos.X*1.7f+.38f*Pos.Y)+.25f*std::sin(Pos.Y*2.1f);
        return Wet*Wet*ClampF((Patch-.59f)*3.6f,0.f,1.f);
    }

#include "SimCore/BallPath.inl"
#include "SimCore/Referee.inl"
#include "SimCore/LiveLaws.inl"
#include "SimCore/Officials.inl"
#include "SimCore/FieldAssessment.inl"
#include "SimCore/FieldShootout.inl"
    // Shared by the pass planner and the strike. Planning knows the expected
    // direction only. Execution still uses the final flight and plant foot.
    static int StrikeDelay(const FSimPlayer& P, const FSimBall& Ball, int Type, Vec3 F)
    {
        const Vec3 Side(-F.Y,F.X,0);
        const int Steps=int(std::ceil(((Ball.Pos-P.Pos)-F*.44f-Side*(P.Profile.LeftFoot?-.16f:.16f)).Len2D()*60.f/5.5f));
        // These clips are ground strikes. A controlled high ball needs a settling phase.
        const float Drop=std::max(0.f,Ball.Pos.Z-BallRadius);
        const int FallTicks=1+int(std::ceil(std::sqrt(2.f*Drop/GravityZ)/SimFixedDt));
        return std::max(FallTicks,std::max(Type==1?10:(Type==2?18:RestartPose::StrikeTicks),std::min(23,Steps)));
    }

#include "SimCore/TeamShape.inl"
#include "SimCore/Coach.inl"
#include "SimCore/TeamShapeTemplates.inl"
#include "SimCore/KeeperAttribution.inl"
#include "SimCore/AwaySubs.inl"
#include "SimCore/PolicyObservation.inl"
#include "SimCore/BallDecisions.inl"
#include "SimCore/SetPlay.inl"
#include "SimCore/ShotDefence.inl"
#include "SimCore/KeeperOutlet.inl"

    void FSimMatchWorld::StepBall120Hz(float FullDt)
    {
        if (Ball.OwnerIdx >= 0 && Players[Ball.OwnerIdx].HoldTime > 0) return;
        const bool Trap = Ball.OwnerIdx >= 0 && Players[Ball.OwnerIdx].WindTicks > 0;
        for (int Substep = 0; Substep < 2; ++Substep)
        {
            const Vec3 From = Ball.Pos;
            const Vec3 SubPreVel = Ball.Vel;
            if (AdvanceBall(Ball, FullDt * .5f, Water, LooseSnow, Trap, &GoalNet))
            {
                AI.ReboundTime = std::max(1.15f, PendingShot.TimerSec);
                const uint64_t PostEvId = RecordBallEvent(EBallEventKind::PostOrBar, -1, SubPreVel, Ball.Vel, Ball.Pos);
                if (CurrentShotId != 0)
                    AppendShotImpact(CurrentShotId, PostEvId, -1, EBallEventKind::PostOrBar,
                        EKeeperContactClass::None, SubPreVel, Ball.Vel);
            }
            if (Phase!=EMatchPhase::LivePlay || GoalNet.End || Shootout.InProgress()) continue;
            // Only the first whole-ball crossing counts. For a diagonal exit
            // near a corner, do not let the second substep change the restart.
            auto Crossing=[](float Start,float End,float Limit)
            {
                if (std::fabs(End)<=Limit) return 2.f;
                return ClampF((Limit-std::copysign(1.f,End)*Start)/
                    std::max(.00001f,std::copysign(1.f,End)*(End-Start)),0.f,1.f);
            };
            const float GoalFraction=Crossing(From.X,Ball.Pos.X,PitchHalfX+BallRadius);
            const float SideFraction=Crossing(From.Y,Ball.Pos.Y,PitchHalfY+BallRadius);
            const float Fraction=std::min(GoalFraction,SideFraction);
            if (Fraction<=1.f)
            {
                Ball.Pos=From+(Ball.Pos-From)*Fraction;
                if (GoalFraction<=SideFraction)
                    Ball.Pos.X=std::copysign(PitchHalfX+BallRadius+.0001f,Ball.Pos.X);
                else
                {
                    Ball.Pos.Y=std::copysign(PitchHalfY+BallRadius+.0001f,Ball.Pos.Y);
                    Ball.Pos.X=ClampF(Ball.Pos.X,-PitchHalfX-BallRadius,PitchHalfX+BallRadius);
                }
            }
            if (FieldContacts(From) || Fraction<=1.f) break;
        }
    }

    void FSimMatchWorld::HandleBallBoundariesAndGoals()
    {
		if (Phase != EMatchPhase::LivePlay) return;

        if (Ref.DelayedFlag)
        {
            const int I=Ref.Review.Involved;
            const bool Across=GoalNet.End || std::fabs(Ball.Pos.X)>PitchHalfX+BallRadius;
            const bool Goal=Across && (GoalNet.End || InsideGoalMouth(Ball.Pos)) &&
                            Ball.Pos.X*Ref.Review.Direction>0;
            const bool Lost=Ball.OwnerIdx>=0 && Ball.OwnerIdx!=I;
            const uint32_t Age=WorldStepCounter-Ref.FlagStep;
            // A runner still bearing down on goal or already planting for
            // the finish keeps the delayed decision. A pass, turn away,
            // tackle or rebound ends that phase before a second attack.
            const float Toward=Ref.Review.Direction;
            const float Gain=(Players[I].Pos.X-Ref.FlagSpot.X)*Toward;
            const bool Shooting=Players[I].WindTicks>0 && Players[I].StrikeType==3;
            const bool Continuing=Players[I].Vel.X*Toward>.1f && (Age<=144 || Gain>Age*SimFixedDt*1.45f);
            const bool Over=Ref.FlagShot ? (!PendingShot.bActive &&
                (Ball.OwnerIdx>=0 || Ball.Vel.X*Toward<.5f || Age>288)) :
                (!Shooting && Age>25 && !Continuing);
            if (Across || std::fabs(Ball.Pos.Y)>PitchHalfY+BallRadius || Lost || Over || Ref.FlagPassed)
                ResolveFlag(Goal);
            return;
        }
        if (Ref.Delivery.Kind==ESetPieceType::DroppedBall && Ref.Delivery.First<0 && Ref.Delivery.Taker<0 &&
            (GoalNet.End || std::fabs(Ball.Pos.X)>PitchHalfX+BallRadius || std::fabs(Ball.Pos.Y)>PitchHalfY+BallRadius))
        {
            const auto At=SetPieceSpot;
            GoalNet.Reset();
            LogDecision({Laws::Reason::Dropped,-1,-1,At},Laws::Call::Retake);
            AwardSetPiece(ESetPieceType::DroppedBall,SetPieceTeam,At,false,Laws::Reason::Dropped);
            ShowBanner("重新坠球","无人触及，球已出界",2.3f);
            return;
        }
		// 1) Check Goal Scored (whole ball crosses X = ±52.5 inside goalposts & below crossbar)
		if (GoalNet.End || std::fabs(Ball.Pos.X) > PitchHalfX + BallRadius)
		{
            // ReviewGoal adjudicates untouched throws and indirect restarts.
            const bool bInsideGoalMouth = GoalNet.End || InsideGoalMouth(Ball.Pos);
            if (bInsideGoalMouth)
            {
				const int32_t GoalEndSign = (Ball.Pos.X > 0.f) ? 1 : -1;
                // A direct placement/deflection can already be across the line at
                // the start of a tick. Preserve an existing contact if we swept it.
                if(!GoalNet.End) GoalNet.Enter(GoalEndSign);
				// If ball crossed Home's attack end, Home scored!
				const int32_t ScoringTeam = (GoalEndSign == HomeAttackDir) ? 0 : 1;
                if (ReviewGoal(ScoringTeam)) return;
                // A closed chain can belong to an earlier possession or half.
                const uint32_t GoalShotId = CurrentShotId;
                FShotChain* GoalChain = GoalShotId ? ShotChains.MutableAt(GoalShotId) : nullptr;
                const uint64_t GoalEvId = RecordBallEvent(EBallEventKind::GoalLineCross, -1, Ball.Vel, Ball.Vel, Ball.Pos, 0, GoalShotId);
                if (CurrentShotId != 0)
                {
                    if (GoalChain) GoalChain->GoalPlaneCrossTick = Clock().Ticks;
                    AppendShotImpact(CurrentShotId, GoalEvId, -1, EBallEventKind::GoalLineCross,
                        EKeeperContactClass::None, Ball.Vel, Ball.Vel);
                }
                if (Ball.LastTouchPlayerIdx >= 0 && Ball.LastTouchPlayerIdx < 22 &&
                    Players[Ball.LastTouchPlayerIdx].Team == (1 - ScoringTeam) &&
                    Players[Ball.LastTouchPlayerIdx].Profile.bIsGK)
                {
                    RecordAnomaly(EAnomalyFlags::KeeperTouchGoal, GoalEvId, GoalShotId, Ball.LastTouchPlayerIdx);
                }
                int32_t AttrScorerIdx = Ball.LastTouchPlayerIdx;
                bool bAttrOwnGoal = false;
                bool bAttrKeeperDeflect = false;
                if (Config.bEnableShotChainAttribution && !HistoricalReplay())
                {
                    KeeperAttr::ResolveShotChainGoalAttribution(
                        Players, GoalChain, ScoringTeam, Ball.LastTouchPlayerIdx,
                        AttrScorerIdx, bAttrOwnGoal, bAttrKeeperDeflect);
                    LastGoalCreditedScorerIdx = AttrScorerIdx;
                    bLastGoalOwnGoal = bAttrOwnGoal;
                    bLastGoalKeeperDeflection = bAttrKeeperDeflect;
                }
                if (CurrentShotId != 0) CloseActiveShotChain();
				if (ScoringTeam == 0) HomeGoals++;
				else                  AwayGoals++;

				std::string ScorerName = (ScoringTeam == 0) ? "主队球员" : "客队球员";
				int32_t ScorerId = -1;
				int32_t AssistId = -1;
				std::string AssistName;
				float GoalXG = bAttrOwnGoal ? 0.f : PendingShot.bActive ? PendingShot.XG : (GoalChain ? GoalChain->XG : 0.f);
				if (Config.bEnableShotChainAttribution && !HistoricalReplay())
				{
					// Shot-chain attribution: preserves OriginalShooter after GK parry/spill without mutating LastTouch.
					if (AttrScorerIdx >= 0 && AttrScorerIdx < 22)
					{
						FSimPlayer& Credited = Players[AttrScorerIdx];
						ScorerId = Credited.Profile.Id;
						if (bAttrOwnGoal)
						{
							ScorerName = Credited.Profile.Name + " (乌龙)";
						}
						else
						{
							ScorerName = Credited.Profile.Name;
							Credited.GoalsScored++;
							Credited.AnimState = EActionAnim::Celebrate;
							Credited.AnimTimer = 2.6f;
							if (Credited.StatIdx >= 0 && Credited.StatIdx < (int32_t)PlayerStats.size())
							{
								PlayerStats[Credited.StatIdx].Goals++;
                                if (GoalChain && GoalChain->bTargetCounted &&
                                    GoalChain->OriginalShooter == Credited.Index)
                                {
                                    const int Keeper = GoalChain->SavedByStat;
                                    if (Keeper >= 0 && Keeper < int(PlayerStats.size()) && PlayerStats[Keeper].Saves > 0)
                                        --PlayerStats[Keeper].Saves;
                                    GoalChain->SavedByStat = -1;
                                }
                                else
                                {
                                    ++PlayerStats[Credited.StatIdx].ShotsOnTarget;
                                    ++TeamStats[ScoringTeam].ShotsOnTarget;
                                }
								if (!GoalChain && (!PendingShot.bActive || PendingShot.ShooterIdx != Credited.Index))
								{
									++TeamStats[ScoringTeam].Shots;
									++PlayerStats[Credited.StatIdx].Shots;
									if (ScoringTeam == 0) ++HomeShots;
									else ++AwayShots;
								}
							}
							const int Creator = GoalChain ? GoalChain->Creator :
							    HasFinalPass(Credited) ? PrevPasserIdx : -1;
							const int Stat = GoalChain ? GoalChain->CreatorStat : PrevPasserStatIdx;
							if (Creator >= 0 && Creator < 22 && Creator != Credited.Index &&
							    Players[Creator].Team == ScoringTeam && Players[Creator].StatIdx == Stat &&
							    Stat >= 0 && Stat < int(PlayerStats.size()))
							{
							    ++Players[Creator].Assists;
							    AssistId = Players[Creator].Profile.Id;
							    AssistName = Players[Creator].Profile.Name;
							    ++PlayerStats[Stat].Assists;
							}
						}
					}
				}
				else if (Ball.LastTouchPlayerIdx >= 0 && Ball.LastTouchPlayerIdx < 22)
				{
					FSimPlayer& Scorer = Players[Ball.LastTouchPlayerIdx];
					ScorerName = Scorer.Profile.Name;
					ScorerId = Scorer.Profile.Id;
					if (Scorer.Team == ScoringTeam)
					{
						Scorer.GoalsScored++;
						Scorer.AnimState = EActionAnim::Celebrate;
						Scorer.AnimTimer = 2.6f;
						if (Scorer.StatIdx >= 0 && Scorer.StatIdx < (int32_t)PlayerStats.size())
						{
							PlayerStats[Scorer.StatIdx].Goals++;
							PlayerStats[Scorer.StatIdx].ShotsOnTarget++;
							TeamStats[ScoringTeam].ShotsOnTarget++;
                            // Count an unscheduled finish from a dribble or cross
                            // once, even if earlier attempts were off target.
                            if (!PendingShot.bActive || PendingShot.ShooterIdx != Scorer.Index)
                            {
                                ++TeamStats[ScoringTeam].Shots;
                                ++PlayerStats[Scorer.StatIdx].Shots;
                                if (ScoringTeam == 0)
                                    ++HomeShots;
                                else
                                    ++AwayShots;
                            }
                        }
						if (PrevPasserIdx >= 0 && PrevPasserIdx != Scorer.Index &&
							Players[PrevPasserIdx].Team == ScoringTeam && (ElapsedMinutes() - PrevPassTimestamp) < 3.5f)
						{
							Players[PrevPasserIdx].Assists++;
							AssistId = Players[PrevPasserIdx].Profile.Id;
							AssistName = Players[PrevPasserIdx].Profile.Name;
							if (PrevPasserStatIdx >= 0 && PrevPasserStatIdx < (int32_t)PlayerStats.size())
							{
								PlayerStats[PrevPasserStatIdx].Assists++;
							}
						}
					}
					else if (PendingShot.bActive && PendingShot.Team == ScoringTeam &&
						PendingShot.ShooterIdx >= 0 && PendingShot.ShooterIdx < 22)
					{
						// GK fingertip deflection / defender deflection still credits the goal & on-target to the shooter!
						FSimPlayer& Shooter = Players[PendingShot.ShooterIdx];
						ScorerName = Shooter.Profile.Name;
						ScorerId = Shooter.Profile.Id;
						Shooter.GoalsScored++;
						Shooter.AnimState = EActionAnim::Celebrate;
						Shooter.AnimTimer = 2.6f;
						if (Shooter.StatIdx >= 0 && Shooter.StatIdx < (int32_t)PlayerStats.size())
						{
							PlayerStats[Shooter.StatIdx].Goals++;
							PlayerStats[Shooter.StatIdx].ShotsOnTarget++;
							TeamStats[ScoringTeam].ShotsOnTarget++;
						}
						if (PrevPasserIdx >= 0 && PrevPasserIdx != Shooter.Index &&
							Players[PrevPasserIdx].Team == ScoringTeam && (ElapsedMinutes() - PrevPassTimestamp) < 3.5f)
						{
							Players[PrevPasserIdx].Assists++;
							AssistId = Players[PrevPasserIdx].Profile.Id;
							AssistName = Players[PrevPasserIdx].Profile.Name;
							if (PrevPasserStatIdx >= 0 && PrevPasserStatIdx < (int32_t)PlayerStats.size())
							{
								PlayerStats[PrevPasserStatIdx].Assists++;
							}
						}
					}
				}
				PendingShot.bActive = false;
				ActivePass.bActive = false;

				char Buf[128];
				std::snprintf(Buf, sizeof(Buf), "%s %s (%d - %d)", EventLabel().c_str(), ScorerName.c_str(), HomeGoals, AwayGoals);
				EventLog.push_back(Buf);
				RecordTimelineEvent("GOAL", ScoringTeam, ScorerId, ScorerName, AssistId, AssistName, GoalXG, "", 100, Buf);

				Phase = EMatchPhase::GoalScored;
                ResetPlay();
                SetPieceTeam = 1 - ScoringTeam; // Conceding team restarts at center
                SetPieceType = ESetPieceType::KickOff;
                bIsPenaltyKick = false;
                Ref.Indirect=false; Ref.LastReason=Laws::Reason::None;
                Ref.Crew[0].Show(Laws::Signal::Goal,94,{});
                StartReaction();
                Ball.OwnerIdx = -1;
				ShowBanner("GOAL!", Buf, 2.5f);
				return;
			}

            if (Ref.Penalty.NeedsRuling() && CheckPenalty(-1)) return;
			// Otherwise End-Line out -> Corner Kick or Goal Kick
			RecordBallEvent(EBallEventKind::BoundaryOut, -1, Ball.Vel, Ball.Vel, Ball.Pos);
			CloseActiveShotChain();
			const int32_t EndSign = (Ball.Pos.X > 0.f) ? 1 : -1;
			const int32_t DefendingTeam = (EndSign == HomeAttackDir) ? 1 : 0;
			const int32_t AttackingTeam = 1 - DefendingTeam;
			if (Ball.LastTouchTeam == DefendingTeam)
			{
				// Corner kick
				const float CornerY = (Ball.Pos.Y >= 0.f) ? (PitchHalfY - 0.6f) : (-PitchHalfY + 0.6f);
				AwardSetPiece(ESetPieceType::CornerKick, AttackingTeam, Vec3(EndSign * (PitchHalfX - 0.6f), CornerY, BallRadius));
			}
			else
			{
				// Goal kick
				AwardSetPiece(ESetPieceType::GoalKick, DefendingTeam, Vec3(EndSign * (PitchHalfX - 5.5f), (Ball.Pos.Y >= 0.f ? 3.5f : -3.5f), BallRadius));
			}
			return;
		}

		// 2) Touchline Out -> Throw-In
		if (std::fabs(Ball.Pos.Y) > PitchHalfY + BallRadius)
		{
            if (Ref.Penalty.NeedsRuling() && CheckPenalty(-1)) return;
			RecordBallEvent(EBallEventKind::BoundaryOut, -1, Ball.Vel, Ball.Vel, Ball.Pos);
			CloseActiveShotChain();
			const int32_t AwardTeam = (Ball.LastTouchTeam == 0) ? 1 : 0;
			const float SideY = (Ball.Pos.Y > 0.f) ? PitchHalfY : -PitchHalfY;
			AwardSetPiece(ESetPieceType::ThrowIn, AwardTeam, Vec3(ClampF(Ball.Pos.X, -PitchHalfX + .4f, PitchHalfX - .4f), SideY, BallRadius));
		}
	}

	void FSimMatchWorld::AutoSwitchHumanPlayer(bool bForceManual)
	{
		if (!ControlsPlayer()) return;
		if (Ball.OwnerIdx >= 0 && Ball.OwnerIdx < 11)
		{
			HumanControlledIdx = Ball.OwnerIdx;
			return;
		}

        if (HeaderInput.Owner>=0 && !bForceManual) return;
        if (!bForceManual && !Players[HumanControlledIdx].Unavailable())
        {
            if (AI.ManualLock > 0) return;
            // Keep the player free to run off the ball. Teammates can go
            // to the pass themselves before possession transfers on touch.
            if (Ball.OwnerIdx < 0 && ActivePass.bActive && ActivePass.Team == 0) return;
            // An opponent's pass or a loose ball can run past the nearest player.
            // Keep the current selection on close races and respect manual locks.
            const auto& Race = AI.Control.Claim[0];
            if (Ball.OwnerIdx < 0 && AI.Control.Holder < 0 && Race.Player > 0 && Race.Player < 11 &&
                !Players[Race.Player].Unavailable())
            {
                const float Current = Tactics::Arrival(Players[HumanControlledIdx], Race.Point);
                const float First = Tactics::Arrival(Players[Race.Player], Race.Point);
                if (First + .29f < Current) HumanControlledIdx = Race.Player;
                return;
            }
        }
        // Pick closest Home outfield player to ball (exclude current if manual switch requested)
        int32_t BestIdx = HumanControlledIdx;
		float BestDist = 1e9f;
		for (int32_t i = 1; i < 11; ++i)
		{
            if (Players[i].Unavailable() || (bForceManual && i == HumanControlledIdx)) continue;
            const float D = (Players[i].Pos - Ball.Pos).Len2D();
			if (D < BestDist)
			{
				BestDist = D;
				BestIdx = i;
			}
		}

		if (bForceManual)
        {
            AI.ManualLock = .70f;
            HumanControlledIdx = BestIdx;
        }
        else
		{
			// Auto-switch with hysteresis (only switch if another teammate is >3.5m closer)
			const float CurrDist = (Players[HumanControlledIdx].Pos - Ball.Pos).Len2D();
            if (Players[HumanControlledIdx].Unavailable() || BestDist + 3.5f < CurrDist)
            {
				HumanControlledIdx = BestIdx;
			}
		}
	}

	void FSimMatchWorld::StepAllPlayers(float Dt, const FPlayerInputCmd& HumanCmd)
	{
		const auto EntryPhase=Phase;
        if (ControlsPlayer())
		{
            AI.ManualLock = std::max(0.f, AI.ManualLock - Dt);
            AutoSwitchHumanPlayer(HumanCmd.bSwitchPressed);
        }

		// Check if current ball owner lost proximity
		if (Ball.OwnerIdx >= 0)
		{
			const float D = (Players[Ball.OwnerIdx].Pos - Ball.Pos).Len2D();
			if (Players[Ball.OwnerIdx].HoldTime<=0 && (D > 1.75f || Ball.Pos.Z > 1.5f))
			{
				Ball.OwnerIdx = -1;
			}
		}

        const bool DrivenShot = !HistoricalReplay() && PendingShot.bActive && Ball.OwnerIdx < 0 &&
                                Ball.Vel.Len() > 14.5f && AI.ReboundTime <= 0.f;
        if (DrivenShot && BlockShot() && Phase != EMatchPhase::LivePlay) return;
        if (!DrivenShot && !HistoricalReplay() && CollectLowBall() && Phase != EMatchPhase::LivePlay) return;
		// Free-ball capture & aerial/ground interception check
		if (!DrivenShot && Ball.OwnerIdx < 0 && Ball.FreeKickGraceTimer <= 0.f && Ball.Pos.Z < 1.35f)
		{
			int32_t BestClaimer = -1;
            int Boots[2] = {-1, -1};
            float Cost[2] = {99, 99};
            for (int32_t i = 0; i < 22; ++i)
            {
                FSimPlayer& P = Players[i];
				if ((P.InRestartWall && Ref.WallSteps>0) || P.Unavailable() || P.TouchCooldown > 0.f || P.StunTimer > 0.f || (P.Profile.bIsGK && P.ReboundWindow>0)) continue;
				const float Reach = Tactics::FootReach(P);
				const float D = (P.Pos - Ball.Pos).Len2D();
                if (D < Reach && D < 1.05f)
                {
                    // High-speed shots can only be caught by GK dive logic or blocked by defender body
                    const float BallSpd = Ball.Vel.Len();
                    // Feet cannot pull back a released ball already travelling
                    // away. A fast pass just brushing a team-mate carries on.
                    const float Along = Vec3::Dot2D(P.Pos - Ball.Pos, Ball.Vel.Norm2D());
                    const auto& Route=AI.Team[P.Team];
                    if (ActivePass.bActive && ActivePass.Team==P.Team && Route.Directed &&
                        Route.Passer==Ball.LastTouchPlayerIdx && Route.Receiver>=0 &&
                        Route.Receiver!=i && BallSpd>6.f &&
                        Vec3::Dot2D(Route.Destination-P.Pos,Ball.Vel.Norm2D())>2.f)
                        continue;
                    if (BallSpd > 4.f && Along < -.07f && D > .28f) continue;
                    if (ActivePass.bActive && P.Team == ActivePass.Team && !P.Profile.bIsGK &&
                        AI.Team[P.Team].Receiver >= 0 && AI.Team[P.Team].Receiver != i &&
                        AI.Team[P.Team].Chaser != i && BallSpd > 6.f && D > .38f)
                        continue;
                    if (!P.Profile.bIsGK && BallSpd > 8.f && P.Team != Ball.LastTouchTeam)
                    {
                        const float Lateral = std::sqrt(std::max(0.f, D * D - Along * Along));
                        const float Read = Tactics::Ability(P.Profile.Interception);
                        if (Lateral > .41f + .26f * Read) continue;
                    }
                    const bool BackPass = ActivePass.bActive && P.Team == ActivePass.Team;
                    if (P.Profile.bIsGK &&
                        (P.RecoverTime > 0 ||
                         (!BackPass &&
                          (BallSpd > 17.5f || Ball.Vel.X * (P.Team ? HomeAttackDir : -HomeAttackDir) > 7.5f))))
                    {
						continue; // Handled by dedicated 3D dive/parry logic in UpdateGoalkeeperAI
					}
					if (BallSpd > 21.f && !P.Profile.bIsGK && !(BackPass && Route.Directed && Route.Receiver==i))
					{
						// Deflection block only if really square in path (<0.55m)
						if (D < 0.55f)
						{
							const Vec3 BlockPreVel = Ball.Vel;
							Ball.Vel = Ball.Vel * -0.35f + Vec3(RandRange(-3.f, 3.f), RandRange(-3.f, 3.f), 2.5f);
							P.TouchCooldown = 0.28f;
							Ball.LastTouchPlayerIdx = i;
							Ball.LastTouchTeam = P.Team;
                            const uint64_t BlockEvId = RecordBallEvent(EBallEventKind::BlockDeflect, i, BlockPreVel, Ball.Vel, Ball.Pos);
                            if (CurrentShotId != 0)
                                AppendShotImpact(CurrentShotId, BlockEvId, i, EBallEventKind::BlockDeflect,
                                    EKeeperContactClass::None, BlockPreVel, Ball.Vel);
                            RecordTouch(i, false,ReadIntervention(P,BlockPreVel,false,false));
                            if (Phase!=EntryPhase) return;
                            Boots[0] = Boots[1] = -1;
                            break;
                        }
						continue;
					}
                    // Two boots in reach on the same tick are compared as
                    // contacts, not according to their order in Players.
                    const float Touch = Tactics::ControlCost(P, Ball.Pos - P.Pos, Ball.Vel, false, false);
                    const float Set = D + .6f * Touch - .055f * Tactics::Ability(P.Profile.Balance);
                    if (Set < Cost[P.Team])
                    {
                        Cost[P.Team] = Set;
                        Boots[P.Team] = i;
                    }
                }
            }

            BestClaimer = Cost[0] <= Cost[1] ? Boots[0] : Boots[1];
            if (Boots[0] >= 0 && Boots[1] >= 0 && std::fabs(Cost[0] - Cost[1]) < .072f)
            {
                auto& A = Players[Boots[0]];
                auto& B = Players[Boots[1]];
                const Vec3 Line = (B.Pos - A.Pos).Norm2D();
                const Vec3 Across(-Line.Y, Line.X, 0);
                const float Closing = std::max(0.f, Vec3::Dot2D(A.Vel - B.Vel, Line));
                const float Balance = Vec3::Dot2D(Across, Ball.Vel + (A.Vel + B.Vel) * .35f);
                const bool BothSides = Vec3::Dot2D(A.Pos - Ball.Pos, B.Pos - Ball.Pos) < 0;
                if (BothSides && Closing > 1.5f && !A.Profile.bIsGK && !B.Profile.bIsGK)
                {
                    // Opposed moving feet can squeeze a ball out sideways.
                    // Both must recover. Neither receives a pass or a tackle.
                    const float SignSide =
                        std::fabs(Balance) > .2f ? Tactics::Sign(Balance) : (Rand01() < .5f ? 1.f : -1.f);
                    const Vec3 SqueezePreVel = Ball.Vel;
                    Ball.Vel = Ball.Vel * .24f + Across * (SignSide * ClampF(.38f * Closing, 1.9f, 5.3f));
                    Ball.Vel.Z = ClampF(.13f * Closing, .3f, 1.65f);
                    A.TouchCooldown = B.TouchCooldown = .17f;
                    Ball.LastTouchPlayerIdx = Boots[Rand01() < .5f ? 0 : 1];
                    Ball.LastTouchTeam = Players[Ball.LastTouchPlayerIdx].Team;
                    const uint64_t SqueezeEvId = RecordBallEvent(EBallEventKind::DuelSqueeze,
                        Ball.LastTouchPlayerIdx, SqueezePreVel, Ball.Vel, Ball.Pos);
                    if (CurrentShotId != 0)
                        AppendShotImpact(CurrentShotId, SqueezeEvId, Ball.LastTouchPlayerIdx,
                            EBallEventKind::DuelSqueeze, EKeeperContactClass::None, SqueezePreVel, Ball.Vel);
                    RecordTouch((OffsideMask & (1u << A.Index))   ? A.Index
                                : (OffsideMask & (1u << B.Index)) ? B.Index
                                                                  : Ball.LastTouchPlayerIdx,
                                false);
                    if (Phase!=EntryPhase) return;
                    BestClaimer = -1;
                }
                else
                {
                    const float Odds =
                        .5f + 5.f * (Cost[1] - Cost[0]) + .0018f * (A.Profile.Strength - B.Profile.Strength);
                    BestClaimer = Boots[Rand01() < ClampF(Odds, .06f, .94f) ? 0 : 1];
                }
            }

            if (BestClaimer >= 0)
            {
                FSimPlayer& Claimer = Players[BestClaimer];
                Ball.OwnerIdx = BestClaimer;
				Ball.LastTouchPlayerIdx = BestClaimer;
				Ball.LastTouchTeam = Claimer.Team;
                auto& Route = AI.Team[Claimer.Team];
                const bool PassArrival=ActivePass.bActive;
                const bool Expected = ActivePass.bActive && Route.Receiver == BestClaimer && Route.PassAge > .30f;
                if (!HistoricalReplay() && Expected && Route.Scanning == BestClaimer &&
                    !(ControlsPlayer() && Claimer.Team == 0))
                {
                    const float Out = Claimer.Team ? -float(HomeAttackDir) : float(HomeAttackDir);
                    Route.Opening = Tactics::OpenBody(*this, Claimer, Ball.Pos, 0, Out, Route.Outlet);
                }
                RecordTouch(BestClaimer);
                if (Phase!=EntryPhase) return;
                BeginReception(Claimer, Expected);
                ResolveSave(Claimer);
                // Soft first-touch damping proportional to BallControl/FirstTouch
                const float Skill = .55f * Claimer.Profile.BallControl + .45f * Claimer.Profile.FirstTouch;
                float TrapQuality = ClampF(Skill * .01f, .45f, .96f);
                if (!HistoricalReplay() && !Claimer.Profile.bIsGK)
                {
                    // A prepared touch can take pace off the ball. Receiving
                    // across the body on tired legs increases the rebound.
                    const float Set = Expected && Route.Scanning == BestClaimer ? 1.f : 0.f;
                    const float Turn = Tactics::Unit(.5f + .5f * Tactics::Facing(Claimer, Ball.Vel.Norm2D()));
                    const float Fatigue = Tactics::Unit((67.f - Claimer.Stamina) / 58.f);
                    const float Base = Skill <= 80.f ? Skill * .01f : .80f + (Skill - 80.f) * .0056f;
                    TrapQuality = ClampF(Base + .028f * Set - .055f * Fatigue - .074f * Turn * (1.f - .60f * Set),
                                         .38f, .98f);
                }
                const Vec3 Relative=Ball.Vel-Claimer.Vel;
                const float Impact=ClampF(Relative.Len()/20.f,0.f,1.f);
                const float ArrivalPace=PassArrival && !HistoricalReplay()?Tactics::Unit((Relative.Len()-10.f)/14.f):0.f;
                const float Excess=ArrivalPace*(1.f-TrapQuality);
                const float Retain=.055f+(.22f+.19f*Impact)*(1.f-TrapQuality)+.09f*Excess;
                const Vec3 ClaimPreVel = Ball.Vel;
                Ball.Vel=Claimer.Vel+Relative*Retain;
                Ball.Vel.Z=Ball.Pos.Z>.25f ? -1.25f-1.9f*Impact : .18f*Impact;
                Ball.Spin=Ball.Spin*.17f;
                const uint64_t ClaimEvId = RecordBallEvent(EBallEventKind::GroundTouch, BestClaimer,
                    ClaimPreVel, Ball.Vel, Ball.Pos);
                if (CurrentShotId != 0)
                {
                    AppendShotImpact(CurrentShotId, ClaimEvId, BestClaimer, EBallEventKind::GroundTouch,
                        EKeeperContactClass::None, ClaimPreVel, Ball.Vel);
                    CloseActiveShotChain();
                }
                Claimer.SettleTime=.044f+Impact*(.20f-.14f*TrapQuality)+.10f*Excess;
                if (Expected && Route.Scanning == BestClaimer && !(ControlsPlayer() && Claimer.Team == 0))
                {
                    // A single, bounded contact into space. The ball stays
                    // ballistic after this touch, including on a poor read.
                    const float Feel = HistoricalReplay() ? Tactics::Ability(Claimer.Profile.FirstTouch) :
                                                             Tactics::TechniqueLevel(Claimer.Profile.FirstTouch);
                    const float Set = Feel * Tactics::Unit((.87f - Ball.Pos.Z) / .60f);
                    if (HistoricalReplay())
                        Ball.Vel += (Route.Opening - Ball.Vel.Norm2D() * .36f) * (.78f * Set);
                    else
                    {
                        const float Composure = Tactics::Awareness(Claimer);
                        const float Space = Tactics::Space(*this, Claimer.Team, Ball.Pos + Route.Opening * 1.8f, .22f);
                        const float Positive = Tactics::Unit((Space - 1.5f) / 4.f);
                        const float Pace = .55f + .72f * Positive + .28f * Composure;
                        const Vec3 Flat(Ball.Vel.X, Ball.Vel.Y, 0);
                        Ball.Vel += (Route.Opening * Pace - (Flat - Claimer.Vel) * .32f) * Set;
                    }
                    Claimer.SettleTime *= 1.f - Set * (Claimer.Profile.Traits.OneTouch ? .39f : .18f);
                }
                Claimer.NextTap=0.f;
				if (Claimer.Team == 0 && ControlsPlayer())
				{
					HumanControlledIdx = BestClaimer;
				}
            }
        }

        // Airborne aerial duel check (headers, headed clearances, GK high claim/punch!)
		if (!DrivenShot && Ball.OwnerIdx < 0 && Ball.Pos.Z >= 1.35f && Ball.Pos.Z <= 3.05f && Ball.Vel.Len() < 30.f)
		{
			const int32_t LastTeam = (Ball.LastTouchTeam == 0 || Ball.LastTouchTeam == 1) ? Ball.LastTouchTeam : 0;
			const float AttackDir = (LastTeam == 0) ? (float)HomeAttackDir : (float)(-HomeAttackDir);
			// Find closest attacking outfielder, defending outfielder, and defending GK in aerial envelope
			int32_t AttIdx = -1, DefIdx = -1, DefGKIdx = (1 - LastTeam) * 11;
            float AttBest = 1.08f, DefBest = 1.04f;
            for (int32_t i = 0; i < 22; ++i)
			{
				const FSimPlayer& P = Players[i];
                // A passive first touch at the feet is allowed. A headed shot
                // or clearance by the selected player needs a prepared action.
                if (ControlsPlayer() && i==HumanControlledIdx && HeaderInput.Owner!=i) continue;
                if ((P.InRestartWall && Ref.WallSteps>0) || P.Unavailable() || P.TouchCooldown > 0.f || P.StunTimer > 0.f || P.Profile.bIsGK) continue;
				const float MaxReachZ = !HistoricalReplay() ? Tactics::AirHeight(P, false) :
                    P.Profile.HeightM + 0.55f + (P.Profile.Jumping / 100.f) * 0.65f;
                if (Ball.Pos.Z > MaxReachZ || P.AirLeapTimer > 0) continue;
                if (Ball.Vel.Z > 2.3f && P.Team == LastTeam) continue;
                if (Ball.Vel.Z > 0 && Ball.LastTouchPlayerIdx == i) continue;
                const float D2 = (P.Pos - Ball.Pos).Len2D();
				if (!HistoricalReplay() && D2 > Tactics::AirWidth(P, Ball.Pos.Z, false)) continue;
                if (P.Team == LastTeam && D2 < AttBest) { AttBest = D2; AttIdx = i; }
				else if (P.Team != LastTeam && D2 < DefBest) { DefBest = D2; DefIdx = i; }
			}
            const auto& AerialKeeper = Players[DefGKIdx];
            const bool bGKReady = !AerialKeeper.Unavailable() && AerialKeeper.TouchCooldown <= 0 &&
                                  AerialKeeper.StunTimer <= 0 && AerialKeeper.AirLeapTimer <= 0 &&
                                  AerialKeeper.RecoverTime <= 0 && std::fabs(Ball.Pos.Y) < 20.16f &&
                                  !PendingShot.bActive;
            const bool InReach = HistoricalReplay() ||
                (Keeping::InArea(Ball.Pos, -AttackDir) && Ball.Pos.Z <= AerialKeeper.Profile.HeightM +
                    .73f + .005f * AerialKeeper.Profile.GKReach && Ball.LastTouchTeam != AerialKeeper.Team &&
                 (AerialKeeper.Pos - Ball.Pos).Len2D() <= Tactics::AirWidth(AerialKeeper, Ball.Pos.Z, true));
            const float GKDist = bGKReady && InReach ? (Players[DefGKIdx].Pos - Ball.Pos).Len2D() : 99.f;
            // Leave an uncontested high pass to drop to the feet away from
            // goal. Force a headed contest only with a marker or real danger.
            const bool NearGoal = std::fabs(Ball.Pos.X) > 33.f && std::fabs(Ball.Pos.Y) < 19.f;
            const bool FreeArrival = !HistoricalReplay() && NearGoal && AttIdx >= 0 && DefIdx < 0 &&
                GKDist > 2.3f && !PendingShot.bActive && Tactics::WaitForDrop(Players[AttIdx], Ball.Pos, AttackDir);
            if ((!NearGoal || FreeArrival) && Ball.Vel.Z < 0 && (AttIdx < 0 || DefIdx < 0) &&
                Tactics::Space(*this, AttIdx >= 0 ? LastTeam : 1 - LastTeam, Ball.Pos, .22f) > 3.f)
            {
                const int Alone = AttIdx >= 0 ? AttIdx : DefIdx;
                // A free jump is optional only if the ball will still be
                // playable below the chest. A fast ball going past needs a
                // header now, even with no marker at the current height.
                if (HistoricalReplay() || Alone < 0 || (Alone!=HeaderInput.Owner && Tactics::CanBringDown(Players[Alone], Ball)))
                    AttIdx = DefIdx = -1;
            }
            if (AttIdx >= 0 || DefIdx >= 0 || (bGKReady && GKDist <= 2.3f))
            {
				YSim::FSimPlayerProfile DummyAtt{}, DummyDef{};
				const auto& AttP = (AttIdx >= 0) ? Players[AttIdx].Profile : DummyAtt;
				const auto& DefP = (DefIdx >= 0) ? Players[DefIdx].Profile : DummyDef;
				const float AttTiming = (AttIdx >= 0) ? ClampF(1.f + HeaderInput.Timing(AttIdx) - AttBest / 2.2f, 0.25f, 1.f) : 0.f;
				const float DefTiming = (DefIdx >= 0) ? ClampF(1.f + HeaderInput.Timing(DefIdx) - DefBest / 2.2f, 0.25f, 1.f) : 0.f;
				const float AttFat = (AttIdx >= 0) ? ClampF(0.75f + 0.25f * (Players[AttIdx].Stamina / 100.f), 0.72f, 1.f) : 0.f;
				const float DefFat = (DefIdx >= 0) ? ClampF(0.75f + 0.25f * (Players[DefIdx].Stamina / 100.f), 0.72f, 1.f) : 0.f;
				YDrill::FRng Drng(RngState ^ 0xAE91A1u);
				const Vec3 NormBall(AttackDir * Ball.Pos.X, Ball.Pos.Y, Ball.Pos.Z);
                auto Duel = YDrill::ResolveAerialDuel(
                    AttIdx, AttP, AttTiming, AttFat, DefIdx, DefP, DefTiming, DefFat, DefGKIdx,
                    bGKReady ? &Players[DefGKIdx].Profile : nullptr, GKDist, NormBall, 1.f, Drng);
                RngState = Drng.State;
                bool Cushion = false;
                if (Duel.WinnerIdx >= 0 && !Players[Duel.WinnerIdx].Profile.bIsGK)
                {
                    const auto& Winner = Players[Duel.WinnerIdx];
                    const bool bCollectHeader = Config.bTraceDecisions || ActivePolicyMode != EPolicyMode::Off;
                    FDecisionCollector HeaderCollector;
                    const float WinDir = Winner.Team ? -float(HomeAttackDir) : float(HomeAttackDir);
                    HeaderCollector.Reset(bCollectHeader, WinDir, Winner.Team);
                    uint32_t HeaderBestCid = UINT32_MAX;
                    float HeaderNearest = 40.f, HeaderPressure = 0.f;
                    const uint32_t HeaderRngBefore = RngState;
                    FBallChoice Choice = Tactics::Header(
                        *this, Winner, Duel.LoserIdx >= 0, OffsideLine(Winner.Team),
                        bCollectHeader ? &HeaderCollector : nullptr, &HeaderBestCid,
                        &HeaderNearest, &HeaderPressure, Duel.LoserIdx);
                    if (bCollectHeader)
                    {
                        Choice = FinalizeDecisionCollector(
                            Winner, EDecisionContext::Header, ESetPieceType::None, HeaderCollector,
                            Choice, HeaderBestCid, HeaderRngBefore, RngState, HeaderNearest, HeaderPressure);
                    }
                    const bool Prepared=HeaderInput.Owner==Winner.Index;
                    if (Prepared)
                    {
                        const auto& Input=HeaderInput.Cmd;
                        const float Power=ClampF(Input.ChargeRatio,.05f,1.f);
                        const auto Aim=FacingAim(Winner,Input,1.35f);
                        Choice={};
                        Choice.Power=Power;
                        if (Input.bShootPressed)
                        {
                            Choice.Action=EChoice::Shoot;
                            const float AimY=ClampF(Aim.Y*3.35f+.12f*Winner.Pos.Y,-3.45f,3.45f);
                            Choice.Target={WinDir*52.5f,AimY,.28f+1.55f*Power};
                        }
                        else
                        {
                            Choice.Action=Input.bThroughPressed?EChoice::Through:Input.bLobPressed?EChoice::Loft:EChoice::Pass;
                            float Score=0;
                            Choice.Receiver=FindBestPassTarget(Winner,Aim,Input.bThroughPressed,Score,Power,Input.bLobPressed);
                            Choice.Target=Choice.Receiver>=0?Players[Choice.Receiver].Pos:Ball.Pos+Aim*(4.f+12.f*Power);
                            if (Input.bThroughPressed) Choice.Target+=Aim*(1.f+3.f*Power);
                            Choice.Target.Z=Input.bLobPressed?1.55f:.3f;
                        }
                    }
                    AI.Choices[Winner.Index] = Choice;
                    RecordDecision(Winner.Index, Choice, EDecisionContext::Header);
                    const bool Finish = Choice.Action == EChoice::Shoot;
                    const bool Clear = Choice.Action == EChoice::Clear;
                    Cushion = Choice.Action == EChoice::Carry;
                    using Result = YDrill::EAerialOutcome;
                    Duel.Outcome = Finish  ? Result::AttackHeaderShot
                                   : Clear ? Result::DefHeaderClear
                                           : Result::AttackFlickOn;
                    Vec3 Gap = Choice.Target - Ball.Pos;
                    float Pace =
                        Finish  ? 13.f + .066f * Winner.Profile.Heading + .022f * Winner.Profile.Strength
                        : Clear ? 14.f + .06f * Winner.Profile.Strength
                                : 11.5f;
                    if (!HistoricalReplay() && Finish)
                    {
                        // Directional control depends on meeting the ball at the
                        // apex. A glancing header retains some incoming momentum.
                        const auto& A = Winner.Profile;
                        const float Aim = Tactics::TechniqueLevel(.62f*A.Heading+.22f*A.Jumping+.16f*A.Balance);
                        const float Body = Tactics::Unit((Winner.Pos - Ball.Pos).Len2D() / .82f);
                        const float Stretch = Tactics::Unit((Ball.Pos.Z - A.HeightM - .20f) / .52f);
                        const float DuelCost = Tactics::Unit((2.05f - Tactics::Space(*this, Winner.Team, Ball.Pos)) / 1.6f);
                        const float Incoming = Tactics::Unit((Ball.Vel.Len() - 9.f) / 16.f);
                        const float Cost = .28f * Body + .25f * Stretch + .25f * DuelCost + .22f * Incoming;
                        const float Error = .047f + .216f * (1.f - Aim) + .29f * Cost;
                        const float Length = Gap.Len2D();
                        const Vec3 Forward = Gap.Norm2D();
                        const Vec3 Side(-Forward.Y, Forward.X, 0);
                        const float Glance = .13f * Vec3::Dot2D(Side, Ball.Vel.Norm2D()) * Cost;
                        Gap += Side * (Length * (Error * RandRange(-1.f,1.f) + Glance));
                        Gap.Z += Length * Error * RandRange(-.51f,.85f);
                        Pace = 8.2f + .037f * A.Heading + .027f * A.Strength +
                               .135f * std::min(24.f, Ball.Vel.Len()) - 1.8f * Cost;
                    }
                    if (Prepared) Pace*=.55f+.72f*Choice.Power+.08f*HeaderInput.Timing(Winner.Index);
                    const float Flight = Cushion ? .57f : ClampF(Gap.Len2D() / Pace, .26f, 1.45f);
                    const Vec3 Spin(0, Gap.X >= 0 ? 3.f : -3.f, 0);
                    const Vec3 Exit = PlanFlight(Gap, Spin, Flight, Pace * 1.12f);
                    // ResolveAerialDuel returns components in the incoming team's frame.
                    Duel.ExitVel = {AttackDir * Exit.X, Exit.Y, Exit.Z};
                    Duel.ExitSpin = Spin;
                    if (!Clear && !Finish && !Cushion)
                    {
                        auto& Plan = AI.Team[Winner.Team];
                        Plan.Directed=false;
                        Plan.Passer = Winner.Index;
                        Plan.Receiver = Choice.Receiver;
                        Plan.Destination = Choice.Target;
                        Plan.PassAge = 0;
                        Plan.Flight = Flight;
                    }
                }

                if (Duel.Outcome != YDrill::EAerialOutcome::None && Duel.WinnerIdx >= 0)
				{
					FSimPlayer& W = Players[Duel.WinnerIdx];
                    HeaderInput={};
					W.TouchCooldown = 0.42f;
					W.AirLeapDuration = 0.56f;
					W.AirLeapTimer = 0.56f;
					W.AirLeapHeight = ClampF(Ball.Pos.Z - W.Profile.HeightM + 0.12f, 0.28f, 0.78f);
					W.bAirClearPose = (Duel.Outcome == YDrill::EAerialOutcome::DefHeaderClear || Duel.Outcome == YDrill::EAerialOutcome::GKPunch);
					W.AnimState = EActionAnim::Header;
					W.AnimTimer = 0.56f;
					Ball.LastTouchPlayerIdx = Duel.WinnerIdx;
					Ball.LastTouchTeam = W.Team;
                    if (Duel.LoserIdx>=0 && Involvement(Duel.LoserIdx,Laws::Reason::OffsideDuel,Duel.WinnerIdx)) return;
                    if ((Duel.Outcome==YDrill::EAerialOutcome::GKClaim || Duel.Outcome==YDrill::EAerialOutcome::GKPunch)
                        && CheckHands(W)) return;
                    if (Duel.Outcome==YDrill::EAerialOutcome::AttackHeaderShot) DelayFlag(W,true);
                    const auto TouchRule=Duel.Outcome==YDrill::EAerialOutcome::GKClaim ?
                        Laws::Intervention::Control : ReadIntervention(W,Ball.Vel,true,true);
                    RecordTouch(Duel.WinnerIdx, Duel.Outcome != YDrill::EAerialOutcome::GKPunch,TouchRule);
                    if (Phase!=EntryPhase) return;
                    if (Duel.LoserIdx >= 0)
					{
						FSimPlayer& L = Players[Duel.LoserIdx];
						L.TouchCooldown = Tactics::OutjumpedCooldown;
						L.AirLeapDuration = 0.48f;
						L.AirLeapTimer = 0.48f;
						L.AirLeapHeight = ClampF(W.AirLeapHeight * 0.76f, 0.22f, 0.62f);
						L.AnimState = EActionAnim::Header;
						L.AnimTimer = 0.48f;
					}
					if (Duel.Outcome == YDrill::EAerialOutcome::GKClaim)
					{
						const Vec3 GkClaimPreVel = Ball.Vel;
						Ball.OwnerIdx = DefGKIdx;
						Ball.Vel = { 0.f, 0.f, 0.f };
						Ball.Spin = { 0.f, 0.f, 0.f };
                        Players[DefGKIdx].ContactBall = Ball.Pos;
                        KeeperControl(Players[DefGKIdx]);
                        Players[DefGKIdx].AnimState = EActionAnim::Idle;
                        const uint64_t GkClaimEvId = RecordBallEvent(EBallEventKind::KeeperClaim, DefGKIdx,
                            GkClaimPreVel, Ball.Vel, Ball.Pos, 0, 0, EKeeperContactClass::ClearCatch);
                        if (CurrentShotId != 0)
                        {
                            AppendShotImpact(CurrentShotId, GkClaimEvId, DefGKIdx, EBallEventKind::KeeperClaim,
                                EKeeperContactClass::ClearCatch, GkClaimPreVel, Ball.Vel);
                            CloseActiveShotChain();
                        }
					}
					else
					{
						Ball.OwnerIdx = -1;
						const Vec3 Incoming=Ball.Vel;
                        Ball.Vel = { AttackDir * Duel.ExitVel.X, Duel.ExitVel.Y, Duel.ExitVel.Z };
						Ball.Spin = { Duel.ExitSpin.X, Duel.ExitSpin.Y, AttackDir * Duel.ExitSpin.Z };
						// Reuse the existing delivery seed. No extra RNG calls in the aerial duel.
                        using Outcome=YDrill::EAerialOutcome;
                        if(Duel.Outcome==Outcome::AttackHeaderShot || Duel.Outcome==Outcome::AttackFlickOn){
                            const auto Motion=Duel.Outcome==Outcome::AttackHeaderShot?
                                EStrikeTechnique::HeadGoal:EStrikeTechnique::HeadLay;
                            const float Roll=2.f*float(RngState&0xFFFFFFu)/16777216.f-1.f;
                            AerialAccuracy(W,Ball,Incoming,Motion,Roll);
                        }
                        if (Duel.Outcome == YDrill::EAerialOutcome::AttackHeaderShot)
						{
							OnShotReleased(W, Ball.Vel, false);
						}
                        else if (Cushion)
                        {
                            // The incoming pass has already been resolved by
                            // RecordTouch. This touch starts another open race.
                            ResolveSave(W);
                            CloseActiveShotChain();
                            AI.ShapeIn = 0;
                            RecordBallEvent(EBallEventKind::HeadTouch, W.Index, Incoming, Ball.Vel, Ball.Pos);
                        }
                        else if (Duel.Outcome == YDrill::EAerialOutcome::AttackFlickOn)
                        {
                            OnPassReleased(W, Ball.Vel, false);
                        }
                        else if (Duel.Outcome == YDrill::EAerialOutcome::DefHeaderClear ||
                                 Duel.Outcome == YDrill::EAerialOutcome::DefFootClear)
                        {
							OnPassReleased(W, Ball.Vel, true);
						}
                        else if (Duel.Outcome == YDrill::EAerialOutcome::GKPunch)
                        {
                            const uint64_t PunchEvId = RecordBallEvent(EBallEventKind::KeeperPunch, DefGKIdx,
                                Incoming, Ball.Vel, Ball.Pos, 0, 0, EKeeperContactClass::Deflection);
                            if (CurrentShotId != 0)
                                AppendShotImpact(CurrentShotId, PunchEvId, DefGKIdx, EBallEventKind::KeeperPunch,
                                    EKeeperContactClass::Deflection, Incoming, Ball.Vel);
                        }
					}
				}
			}
		}

        PlanTeams(Dt);
        CountControl(Dt);
        // Update each player
        const int Planting = Ball.OwnerIdx >= 0 && Players[Ball.OwnerIdx].WindTicks > 0 &&
            Players[Ball.OwnerIdx].StrikeRestart != ESetPieceType::None ? Ball.OwnerIdx : -1;
        const FDifficultyParams AwayDiff = GetDifficultyParams(Config.DifficultyTier);
		// Friendly AI teammates play at balanced smart level (at least Tier 3 so teammates feel helpful & responsive!)
		const FDifficultyParams HomeAIDiff = GetDifficultyParams(Config.bHumanControlsHome ? std::max(3, Config.DifficultyTier) : Config.DifficultyTier);

		// A planted kick is released after both sides finish this movement
        // step. Otherwise shirts with a lower slot number have already run
        // up to 15 cm when the assistant takes the Law 11 snapshot, while
        // the rest of the line is still one tick behind. A tackle that wins
        // the ball during the plant still cancels the kick below.
        const int Contact = !HistoricalReplay() && Ball.OwnerIdx>=0 &&
            Players[Ball.OwnerIdx].WindTicks==1 ? Ball.OwnerIdx : -1;
        for (int32_t order=0; order<22; ++order)
        {
            const int32_t i=Contact<0 || order<Contact ? order : (order==21 ? Contact : order+1);
            FSimPlayer& P = Players[i];
			if (P.Unavailable())
			{
				// Stay at the entry point until the referee permits a return.
				P.Vel = { 0.f, 0.f, 0.f };
				P.Pos = P.Care.Outside()?P.Care.Entry:Vec3(P.Team == 0 ? -4.f : 4.f, PitchHalfY + 3.5f, 0.f);
				P.AnimState = EActionAnim::Idle;
				continue;
			}
			if (Planting>=0 && i!=Planting) continue;
            if (P.InRestartWall && Ref.WallSteps>0 && ((P.WallFrame>=0 && P.WallFrame<49) ||
                (Ref.Delivery.Taker>=0 && Ball.Vel.Len2D()>5 && (Ball.Pos-P.Pos).Len2D()<13.f)))
            {
                P.Vel={};
                if (P.WallFrame>=0) ++P.WallFrame;
                P.TouchCooldown=std::max(0.f,P.TouchCooldown-Dt);
                continue;
            }
            P.InRestartWall=false;
            P.WallFrame=-1;
            P.BraceTime=std::max(0.f,P.BraceTime-Dt);
            P.ScoopTime=std::max(0.f,P.ScoopTime-Dt);
            P.ReboundWindow=std::max(0.f,P.ReboundWindow-Dt);
            P.RecoverTime=std::max(0.f,P.RecoverTime-Dt);
            if(Ball.OwnerIdx!=i)
            {
                P.HoldTime=0;
                if(P.Distribution.Holding()) P.Distribution={};
            }
            P.SettleTime = std::max(0.f,P.SettleTime-Dt);
            P.NextTap=std::max(0.f,P.NextTap-Dt);
            P.TouchCooldown = std::max(0.f, P.TouchCooldown - Dt);
			P.TackleCooldown = std::max(0.f, P.TackleCooldown - Dt);
			P.StunTimer = std::max(0.f, P.StunTimer - Dt);
			P.SkillMiss=std::max(0.f,P.SkillMiss-Dt);
			if (P.AirLeapTimer > 0.f)
			{
				P.AirLeapTimer = std::max(0.f, P.AirLeapTimer - Dt);
				const float NormT = 1.f - (P.AirLeapTimer / std::max(0.1f, P.AirLeapDuration));
				P.Pos.Z = std::sin(NormT * PI_F) * P.AirLeapHeight;
				if (P.AirLeapTimer <= 0.f) { P.Pos.Z = 0.f; P.bAirClearPose = false; }
			}
			P.JostlePhase += Dt * 3.8f;
			if (P.AnimTimer > 0.f)
			{
				P.AnimTimer = std::max(0.f, P.AnimTimer - Dt);
				if (P.AnimTimer <= 0.f) P.AnimState = EActionAnim::Idle;
			}

            if(P.WindTicks>0)
            {
                if(Ball.OwnerIdx!=i || P.StunTimer>0.f)
                {
                    P.WindTicks=0;P.StrikeType=0;P.AnimTimer=0.f;P.PendingStrike={};
                }
                else
                {
                    AdvanceStrike(P,Dt);
                    if (Phase!=EntryPhase) return;
                    continue;
                }
            }
            // Keep the support leg planted through impact. Avoid an immediate AI turn
            // in the second solver step of the same rendered frame.
            if(P.StrikeType && P.AnimTimer>.18f && P.StunTimer<=0 && Ball.OwnerIdx!=i &&
               (P.AnimState==EActionAnim::KickPass || P.AnimState==EActionAnim::KickShoot))
            {
                P.Vel={};
                continue;
            }
            if(P.StunTimer>0 && P.SkillTimer>0) AdvanceSkill(P);
            if (P.StunTimer > 0.f)
            {
				P.Vel = P.Vel * std::exp(-5.f * Dt);
				P.Pos += P.Vel * Dt;
				continue;
			}

			if(P.SkillTimer>0) AdvanceSkill(P);
            else if (P.Profile.bIsGK)
			{
				UpdateGoalkeeperAI(P, Dt, P.Team == 0 ? HomeAIDiff : AwayDiff,
                    Ball.OwnerIdx==P.Index && !P.Team && (HumanCmd.bCharging || (HumanCmd.bWaitForOutlet && CanWaitForOutlet())), HumanCmd);
			}
			else if (ControlsPlayer() && i == HumanControlledIdx)
			{
				UpdateHumanPlayer(P, Dt, HumanCmd);
			}
			else
			{
				UpdateAIPlayer(P, Dt, P.Team == 0 ? HomeAIDiff : AwayDiff);
			}

            if (Phase!=EntryPhase) return;
            // Clamp to playable apron & integrate stride animation phase
            P.Pos.X = ClampF(P.Pos.X, -PitchHalfX - 1.5f, PitchHalfX + 1.5f);
			P.Pos.Y = ClampF(P.Pos.Y, -PitchHalfY - 1.5f, PitchHalfY + 1.5f);
			if (P.AirLeapTimer <= 0.f) P.Pos.Z = 0.f;

			const float Spd = P.Vel.Len2D();
			P.StridePhase += Spd * Dt * 2.25f;
			if (P.AnimTimer <= 0.f)
			{
				P.AnimState = (Spd > 6.4f) ? EActionAnim::Sprint : ((Spd > 0.45f) ? EActionAnim::Jog : EActionAnim::Idle);
			}

			// Stamina drain normalized to match-minutes (doc/16 §4.2)
			const float MatchDtMin = TimeScaleMatchMinPerSec * Dt;
			const float DrainRate = (Spd > 6.4f) ? 1.15f : ((Spd > 2.5f) ? 0.35f : -0.25f);
			const float StamRes = 1.25f - 0.0055f * P.Profile.StaminaStat;
			P.Stamina = ClampF(P.Stamina - DrainRate * StamRes * MatchDtMin, 0.f, 100.f);
            if (P.StatIdx >= 0 && P.StatIdx < int(PlayerStats.size()))
                PlayerStats[P.StatIdx].EndEnergy = P.Stamina;
		}

		// Soft player-player body collision & shoulder-barge separation (doc/07 & doc/24)
		for (int32_t a = 0; a < 22; ++a)
		{
			for (int32_t b = a + 1; b < 22; ++b)
			{
				ResolveContact(Players[a],Players[b]);
                if (Phase!=EntryPhase) return;
			}
		}
	}

	void FSimMatchWorld::ResolveContact(FSimPlayer& A,FSimPlayer& B)
    {
        if(A.Unavailable() || B.Unavailable()) return;
        const Vec3 D=B.Pos-A.Pos;
        const float D2=Vec3::Dot2D(D,D);
        if (D2>1.05f*1.05f || std::fabs(D.Z)>.7f) return;
        const bool Touching=D2<.58f*.58f;
        if (ActivePass.bActive && A.Team!=B.Team && Ball.OwnerIdx<0 &&
            ReviewObstruction(A,B,Touching) && Phase!=EMatchPhase::LivePlay) return;
        if (!Touching) return;
        const float Distance=std::sqrt(D2);
        const Vec3 N=Distance>.0001f?D*(1.f/Distance):Vec3(1,0,0);
        const Vec3 Normal(N.X,N.Y,0);
        auto Planted=[](const FSimPlayer& P){
            return P.HoldTime>0 || (P.StrikeType && P.WindTicks<=3 && P.AnimTimer>.18f &&
                (P.AnimState==EActionAnim::KickPass || P.AnimState==EActionAnim::KickShoot));
        };
        const bool PlantA=Planted(A),PlantB=Planted(B);
        const float MassA=std::max(40.f,A.Profile.WeightKg),MassB=std::max(40.f,B.Profile.WeightKg);
        auto Balance=[](const FSimPlayer& P){return .62f+.004f*P.Profile.Strength+.001f*P.Stamina;};
        const float WA=MassA*Balance(A),WB=MassB*Balance(B);
        const float Share=PlantA==PlantB?WB/(WA+WB):PlantA?0.f:1.f;
        A.Pos=A.Pos-Normal*((.58f-Distance)*Share);
        B.Pos+=Normal*((.58f-Distance)*(1.f-Share));
        const float Closing=Vec3::Dot2D(A.Vel-B.Vel,Normal);
        ReviewCharge(A,B,Closing,Normal);
        if (Closing>10.6f) CheckImpact(A,B,Closing);
        if (Phase!=EMatchPhase::LivePlay) return;
        if(Closing<=0 || PlantA || PlantB || A.Profile.bIsGK || B.Profile.bIsGK ||
           A.AnimState==EActionAnim::SlideTackle || B.AnimState==EActionAnim::SlideTackle) return;
        const float Impulse=Closing*(1.06f-.04f*Water)/(1.f/MassA+1.f/MassB);
        A.Vel=A.Vel-Normal*(Impulse/MassA);
        B.Vel+=Normal*(Impulse/MassB);
        if(A.Team==B.Team || Closing<1.25f) return;
        auto Brace=[&](FSimPlayer& P,float Side,float Mass){
            if(P.BraceTime>0 || P.WindTicks || P.StunTimer>0) return;
            const Vec3 Right(-std::sin(P.FacingYawRad),std::cos(P.FacingYawRad),0);
            const float Lateral=Vec3::Dot2D(Right,Normal)*Side;
            if(std::fabs(Lateral)<.36f) return;
            P.ShoulderSide=Lateral;
            P.ImpactLoad=ClampF(Impulse/(Mass*4.5f*Balance(P))*(1.f+.14f*Water+.18f*LooseSnow),.14f,1.f);
            P.BraceTime=.46f;
            if(P.ImpactLoad>.55f){
                P.NextTap=std::max(P.NextTap,.19f*P.ImpactLoad);
                if(P.SkillTimer>0) AdvanceSkill(P);
            }
            ++P.BodyContacts;
            if(P.ImpactLoad>.84f) P.StunTimer=.085f*P.ImpactLoad;
        };
        Brace(A,1,MassA); Brace(B,-1,MassB);
    }

    void FSimMatchWorld::ApplyTouchImpulseDribble(FSimPlayer& P, const Vec3& MoveDir, bool bSprint, float /*Dt*/)
    {
		if (Ball.OwnerIdx != P.Index) return;
		if (P.SkillTimer > 0.f) return; // Skill move owns the ball trajectory briefly

        if (P.SettleTime>0.f || Ball.Pos.Z>.32f || P.NextTap>0.f || P.SkillMiss>0) return;
        if((Ball.Pos-P.Pos).Len2D()>1.08f) return;
        const float Speed=P.Vel.Len2D(), Skill=ClampF(P.Profile.Dribbling*.01f,.35f,.99f);
        const Vec3 Dir=MoveDir.Len2D()>.1f?MoveDir.Norm2D():Vec3(std::cos(P.FacingYawRad),std::sin(P.FacingYawRad),0.f);
        // Preserve time for the next support step. A long push needs more recovery than a close tap.
        const float Cut=Speed>.5f?ClampF(1.f-Vec3::Dot2D(Dir,P.Vel.Norm2D()),0.f,1.f):0.f;
        const bool CloseStep=ControlsPlayer() && P.Index==HumanControlledIdx && MoveTicks>0 && MoveTicks<=7;
        const float Interval=CloseStep?.135f:ClampF(.30f-.012f*Speed-.055f*Skill+(bSprint?.08f:0.f)
            +.04f*Cut+.045f*Water+.035f*LooseSnow,.16f,.38f);
        const float Reach=CloseStep?ClampF(Vec3::Dot2D(Ball.Pos-P.Pos,Dir)+.18f,.29f,.72f):.36f+.045f*Speed+(bSprint?.16f:0.f)-.13f*Cut;
        Vec3 Error=P.Pos+Dir*Reach+Vec3(-Dir.Y,Dir.X,0)*((P.Profile.LeftFoot?-.048f:.048f)+.048f*std::sin(P.StridePhase))-Ball.Pos;
        Error.Z=0.f;
        const Vec3 Wanted=P.Vel+Error*(.78f/Interval)+Dir*(Speed>.5f?1.35f*Interval:0.f);
        Vec3 Impulse=Wanted-Ball.Vel;
        Impulse.Z=0.f;
        const float MaxImpulse=3.8f+Skill*3.6f;
        Ball.Vel+=Impulse*(MaxImpulse/std::max(MaxImpulse,Impulse.Len2D()));
        CaptureLine(P);
        P.NextTap=Interval;
        P.TapPeriod=Interval;

	}

	void FSimMatchWorld::UpdateHumanPlayer(FSimPlayer& P, float Dt, const FPlayerInputCmd& Cmd)
	{
		const float MaxSpdBase = 5.4f + (P.Profile.Speed / 100.f) * 3.55f; // ~7.8 - 8.95 m/s
		const float FatigueMul = 0.78f + 0.22f * (P.Stamina / 100.f);
		const float CarryMul = (Ball.OwnerIdx == P.Index) ? (0.86f + 0.0012f * P.Profile.Dribbling) : 1.0f;
		const float FullSpeed = (Cmd.bSprint ? MaxSpdBase : (MaxSpdBase * 0.72f)) * FatigueMul * CarryMul;

		if (HeaderInput.Owner==P.Index && Ball.OwnerIdx<0)
        {
            // Approach the predicted descending contact, leaving the stick free for aim.
            auto Path=Ball;
            for (int I=0;I<60 && (Path.Vel.Z>0.f || Path.Pos.Z>P.Profile.HeightM+.28f);++I)
                AdvanceBall(Path,2.f*SimFixedDt,Water,LooseSnow);
            const auto Gap=Path.Pos-P.Pos;
            Tactics::Move(P,Gap.Norm2D()*std::min(MaxSpdBase*FatigueMul,Gap.Len2D()*6.f),Dt,1.f-.1f*Water-.15f*LooseSnow);
            const auto Turn=FacingAim(P,HeaderInput.Cmd,Dt*(4.f+P.Profile.Agility*.044f));
            P.FacingYawRad=std::atan2(Turn.Y,Turn.X);
            return;
        }
        Vec3 InputDir(Cmd.MoveX, Cmd.MoveY, 0.f);
		const float InputMag = ClampF(InputDir.Len2D(), 0.f, 1.f);
		const bool HasBall=Ball.OwnerIdx==P.Index;
        const bool Moving=InputMag>.10f;
        const bool Fresh=Moving && (P.Index!=MoveOwner || MoveTicks==0 || Vec3::Dot2D(InputDir.Norm2D(),LastStick)<.65f);
        MoveOwner=P.Index;
        MoveTicks=Moving?(Fresh?1:std::min(60,MoveTicks+1)):0;
        LastStick=Moving?InputDir.Norm2D():Vec3{};
        const float CarryBlend=Tactics::Unit((MoveTicks-6)/9.f);
        const float TargetSpeed=HasBall?LerpF(2.05f,FullSpeed,CarryBlend):FullSpeed;
        Vec3 DesiredVel = (InputMag > 0.10f) ? (InputDir.Norm2D() * (TargetSpeed * InputMag)) : Vec3(0.f, 0.f, 0.f);

		Tactics::Move(P, DesiredVel, Dt, 1.f - .10f * Water - .15f * LooseSnow);

		if (InputMag > 0.1f)
		{
			const float DesiredYaw = std::atan2(InputDir.Y, InputDir.X);
			const float DiffYaw = WrapAngle(DesiredYaw - P.FacingYawRad);
			const float TurnRate = 8.5f + 0.06f * P.Profile.Agility;
			P.FacingYawRad = WrapAngle(P.FacingYawRad + ClampF(DiffYaw, -TurnRate * Dt, TurnRate * Dt));
		}

		const auto& Action=QueuedOwner==P.Index?QueuedKick:Cmd;
        const Vec3 AimDir=FacingAim(P,Action);

		if (Ball.OwnerIdx == P.Index)
		{
			if (P.SettleTime>0.f || Ball.Pos.Z>.48f) return;
            if (Action.Kick()) QueuedOwner=-1;
            if (Action.bShootPressed)
            {
                ExecuteShot(P,AimDir,ClampF(Action.ChargeRatio,.05f,1.f),1.6f);
			}
			else if (Action.bPassPressed || Action.bThroughPressed || Action.bLobPressed)
			{
				ExecutePass(P,AimDir,Action.bThroughPressed,Action.bLobPressed,ClampF(Action.ChargeRatio,.05f,1.f),1.4f);
			}
			else if (Cmd.bSkillPressed && P.SkillTimer <= 0.f)
			{
				// Pick player's signature skill move or cycle crisp dribbling feints!
				uint8_t SkillId = 1; // DoubleTouch
				if (P.Profile.bHasRainbowFlick && Cmd.bSprint) SkillId = 3;
				else if (P.Profile.bHasMarseilleTurn) SkillId = 2;
				else if (P.Profile.bHasDoubleTouch) SkillId = 1;
				else SkillId = 1 + (static_cast<uint8_t>(RngState) % 5);
				ExecuteSkillMove(P, SkillId, AimDir);
			}
			else
			{
				if (!Moving)
                {
                    // A single cushion on reception, then let friction stop the ball.
                    // Brake a rolling carry without kicking it forward every few ticks.
                    if (Ball.Pos.Z<.3f && (Ball.Pos-P.Pos).Len2D()<.94f && P.NextTap<=0 && Ball.Vel.Len2D()>.32f)
                    {
                        Ball.Vel.X*=.18f; Ball.Vel.Y*=.18f;
                        P.NextTap=P.TapPeriod=.14f;
                        CaptureLine(P);
                    }
                }
                else
                {
                    if (Fresh && !P.SkillMiss) P.NextTap=std::min(P.NextTap,.035f);
                    ApplyTouchImpulseDribble(P,LastStick,Cmd.bSprint && CarryBlend>.7f,Dt);
                }
			}
		}
		else
		{
			// Defensive controls when off the ball
			if (Cmd.bTacklePressed && P.TackleCooldown <= 0.f)
			{
				ExecuteTackle(P, true); // Slide tackle
			}
			else if (Cmd.bPassPressed && P.TackleCooldown <= 0.f)
			{
				// Standing poke / press assist toward ball
				Vec3 ToBall = (Ball.Pos - P.Pos);
				if (ToBall.Len2D() < 2.2f)
				{
					ExecuteTackle(P, false);
				}
				else
				{
					P.Vel = ToBall.Norm2D() * (MaxSpdBase * 0.92f);
				}
			}
		}
	}

    // Aim assistance is limited to the user's chosen cone. It may
    // distinguish between two receivers but never reverses a manual pass.
    int32_t FSimMatchWorld::FindBestPassTarget(const FSimPlayer& P, const Vec3& Aim, bool Through,
                                               float& OutScore,float Power,bool Lob) const
    {
        const float Range=Lob?54.f:Through?39.f:32.f;
        const float Wanted=LerpF(Lob?7.f:3.f,Range,Tactics::Unit(Power*(.82f+.0026f*P.Profile.FootPower)));
        const float Dir = P.Team ? -float(HomeAttackDir) : float(HomeAttackDir);
        int Winner = -1;
        OutScore = -1e5f;
        for (int I = P.Team * 11; I < P.Team * 11 + 11; ++I)
        {
            const auto& Mate = Players[I];
            if (I == P.Index || Mate.Unavailable()) continue;
            const Vec3 Toward = Mate.Pos - P.Pos;
            const float D = Toward.Len2D();
            const float Align = Vec3::Dot2D(Toward.Norm2D(), Aim);
            if (D < (Lob?6.f:2.4f) || D>Range+5.f || Align<.78f) continue;
            const Vec3 To=Mate.Pos+Mate.Vel*(Through?.64f:.25f);
            const float T=D/Tactics::GroundSpeed(P,D,Power,LooseSnow);
            const float Safety=Tactics::Lane(*this,P.Team,Ball.Pos,To,T,.16f,Lob);
            float Score=6.f*Align+.48f*Safety-.116f*std::fabs(D-Wanted);
            if (Mate.Pos.X*Dir>OffsideLine(P.Team) && Mate.Pos.X*Dir>std::max(0.f,Ball.Pos.X*Dir)) Score-=1.6f;
            if (Score > OutScore)
            {
                OutScore = Score;
                Winner = I;
            }
        }
        return Winner;
    }

    static bool PrepareStrike(FSimPlayer& P, FSimBall& Ball, int Type, Vec3 Incoming = {}, float Roll = 0.f,
                              float Pressure = 100.f, ESetPieceType Restart = ESetPieceType::None,
                              bool RestartPenalty = false)
    {
        P.StrikeType=Type;
        P.StrikeRestart = Restart;
        P.PenaltyStrike = RestartPenalty;
        P.PendingStrike={};
        if(Ball.OwnerIdx!=P.Index){
            P.WindLength=0;
            const auto Style=AuthoredStrike(P,Ball,Type,Pressure,Restart,RestartPenalty);
            P.NextTechnique=EStrikeTechnique::Auto;
            P.PendingStrike=StrikeApproach(P,Ball,Style,Incoming,Roll,Restart!=ESetPieceType::None);
            ReleaseAccuracy(P,Ball.Pos,Ball.Vel,Ball.Spin);
            return false;
        }
        P.ContactBall=Ball.Pos; P.ExitSpin=Ball.Spin; P.ExitVelocity=Ball.Vel;
        P.WindTicks=P.WindLength=StrikeDelay(P,Ball,Type,Ball.Vel.Norm2D());
        const auto Style=AuthoredStrike(P,Ball,Type,Pressure,Restart,RestartPenalty);
        P.NextTechnique=EStrikeTechnique::Auto;
        P.PendingStrike=StrikeApproach(P,Ball,Style,Incoming,Roll,Restart!=ESetPieceType::None);
        P.AnimTimer=P.WindTicks/60.f+.31f;
        P.AnimState=Type==3?EActionAnim::KickShoot:EActionAnim::KickPass;
        P.Vel={}; Ball.Vel={}; Ball.Spin={};
        return true;
    }

    void FSimMatchWorld::ExecutePass(FSimPlayer& P, const Vec3& AimDir, bool bThrough, bool bLob, float Power,
                                     float NoiseDeg, ESetPieceType Restart, const FBallChoice* Intent)
    {
        const Vec3 Incoming=Ball.Vel;
		float DummyScore = 0.f;
        int32_t TargetIdx = Intent ? Intent->Receiver : FindBestPassTarget(P,AimDir,bThrough,DummyScore,Power,bLob);
        const float Forward=P.Team==0?float(HomeAttackDir):-float(HomeAttackDir);
        const bool Cross =
            Intent ? Intent->Action == EChoice::Cross
                   : bLob && std::fabs(P.Pos.Y) > 16.f && P.Pos.X * Forward > 23.f && AimDir.Y * P.Pos.Y < 0.f;
        Vec3 TargetPos;
        float Dist=0.f;
        if (Intent) TargetPos=Intent->Target;
        else if (TargetIdx>=0)
        {
            const auto& Mate=Players[TargetIdx];
            const float Lead=bLob?ClampF((Mate.Pos-P.Pos).Len2D()*.037f,.38f,1.65f):bThrough?.65f:.25f;
            TargetPos=Mate.Pos+Mate.Vel*Lead;
            if (bThrough) TargetPos+=AimDir*(1.6f+Power*4.8f);
        }
        else TargetPos=P.Pos+AimDir*(5.f+Power*(bLob?49.f:30.f));

        TargetPos.X=ClampF(TargetPos.X,-52.f,52.f);
        TargetPos.Y=ClampF(TargetPos.Y,-33.6f,33.6f);
        Dist=(TargetPos-Ball.Pos).Len2D();
        Vec3 Dir = (TargetPos - Ball.Pos).Norm2D();
        if (!Intent)
        {
            // Leading a runner and clipping at a sideline must not pull the
            // pass behind the player. A clearance can leave the field.
            const float Axis=std::atan2(AimDir.Y,AimDir.X);
            const float Off=WrapAngle(std::atan2(Dir.Y,Dir.X)-Axis);
            const float Yaw=Axis+ClampF(Off,-.62f,.62f);
            Dir={std::cos(Yaw),std::sin(Yaw),0};
            if (TargetIdx<0) Dist=5.f+Power*(bLob?49.f:30.f);
            TargetPos=Ball.Pos+Dir*Dist;
        }
		// Apply non-cheating motor scatter scaled by Passing stat + Proficiency + Midfield Line Balance
        const float PassMul = ClampF(P.Profile.ProficiencyMul *
                                         (P.Team == 0 ? Config.HomeMidfieldFactor : Config.AwayMidfieldFactor),
                                     0.72f, 1.25f);
        const float StatAcc =
            ClampF((1.35f - ((Cross  ? P.Profile.Crossing
                              : bLob ? P.Profile.LongPass
                                     : (bThrough ? P.Profile.ThroughPass : P.Profile.ShortPass)) /
                             100.f) *
                                0.75f) /
                       PassMul,
                   0.38f, 1.30f);
        const float AimRoll = RandRange(-1.f, 1.f);
		const float RadNoise = (NoiseDeg * StatAcc * AimRoll) * (PI_F / 180.f);
		const float Cs = std::cos(RadNoise), Sn = std::sin(RadNoise);
		Vec3 FinalDir(Dir.X * Cs - Dir.Y * Sn, Dir.X * Sn + Dir.Y * Cs, 0.f);

		// Crisp eFootball ground pass speed calibration scaled by FootPower (velocity + spin + clearance reach)
		const float FootSpeedMul = ClampF(0.84f + (P.Profile.FootPower / 100.f) * 0.28f, 0.86f, 1.15f);
		const float FootSpinMul  = ClampF(0.72f + (P.Profile.FootPower / 100.f) * 0.55f, 0.75f, 1.32f);
        if (bLob)
        {
            const float Time=Tactics::AirTime(Dist,Power,Cross)*(Intent?1.f:
                ClampF(1.20f-.34f*Power-.0014f*(P.Profile.FootPower-70),.78f,1.22f));
            const float Bend=Cross?(P.Pos.Y>0?1.f:-1.f)*Forward*15.f:RandRange(-5.f,5.f);
            Ball.Spin=Vec3(FinalDir.Y*10.f,-FinalDir.X*10.f,Bend)*FootSpinMul;
            Vec3 Delta=FinalDir*Dist;
            // The strike routine settles a dropped ball before foot contact.
            const float ContactZ = P.Profile.bIsGK && Ball.OwnerIdx == P.Index ? BallRadius : Ball.Pos.Z;
            Delta.Z=(Cross?1.16f:.27f)-ContactZ;
            Ball.Vel=PlanFlight(Delta,Ball.Spin,Time,FootSpeedMul*(28.f+6.f*Power));
        }
        else
        {
            const float Speed = Intent?Tactics::GroundSpeed(P,Dist,Power,LooseSnow):
                ClampF((4.8f+.30f*Dist+12.2f*Power+.06f*LooseSnow*Dist)*FootSpeedMul,5.f,30.f);
            Ball.Vel=FinalDir*Speed;
            Ball.Vel.Z=.26f;
            Ball.Spin=Vec3(0,0,RandRange(-3.f,3.f)*FootSpinMul);
        }
		P.WideCross=Cross;
        P.Clearance = Intent ? Intent->Action == EChoice::Clear
                             : bLob && Restart == ESetPieceType::None && P.Pos.X * Forward < -32.5f;
        auto& Plan = AI.Team[P.Team];
        Plan.Directed=!Intent && TargetIdx>=0;
        Plan.Passer = P.Index;
        Plan.Receiver = TargetIdx;
        Plan.Destination = TargetPos;
        Plan.PassAge = 0;
        Plan.Flight = bLob ? Tactics::AirTime(Dist, Power, Cross)*(Intent?1.f:ClampF(1.20f-.34f*Power-.0014f*(P.Profile.FootPower-70),.78f,1.22f)) : Dist / std::max(3.f, Ball.Vel.Len2D() * .84f);
        AI.ShapeIn = 0;
        P.ManualStrike=!Intent;
        if(PrepareStrike(P,Ball,bLob?2:1,Incoming,AimRoll,NearestStrikeOpponent(*this,P),Restart)) return;
        Ball.OwnerIdx = -1;
		Ball.LastTouchPlayerIdx = P.Index;
		Ball.LastTouchTeam = P.Team;
		P.TouchCooldown = 0.24f;
		P.FacingYawRad = std::atan2(FinalDir.Y, FinalDir.X);
		P.AnimState = EActionAnim::KickPass;
		P.AnimTimer = 0.26f;

        OnPassReleased(P, Ball.Vel, P.Clearance, Restart);
    }

    void FSimMatchWorld::ExecuteShot(FSimPlayer& P, const Vec3& AimDir, float Power, float NoiseDeg,
                                     bool RestartPenalty, const FBallChoice* Intent)
    {
        const Vec3 Incoming=Ball.Vel;
		const float TeamDir = (P.Team == 0) ? (float)HomeAttackDir : (float)(-HomeAttackDir);
		const float OppGoalX = TeamDir * PitchHalfX;
        float CornerBias=Intent?Intent->Target.Y:0.f;
        if (!Intent)
        {
            const Vec3 Centre=Vec3(OppGoalX,0,0)-Ball.Pos;
            const float Depth=std::max(.7f,std::fabs(Centre.X));
            const float Angle=Depth/std::max(Depth,Centre.Len2D());
            const float Lateral=ClampF((AimDir.Y*Depth+Ball.Pos.Y*AimDir.X*TeamDir)/
                                        std::max(.75f,AimDir.X*TeamDir),-3.3f,3.3f);
            const float Pressure=Tactics::Unit((3.2f-NearestStrikeOpponent(*this,P))/2.8f);
            const float Accuracy=Tactics::TechniqueLevel(LerpF(P.Profile.Finishing,P.Profile.LongShot,
                                                   Tactics::Unit((Centre.Len2D()-12.f)/12.f)));
            const float Read=(.18f+.40f*Accuracy)*(.64f+.36f*Angle)*(1.f-.55f*Pressure);
            const float Open=Players[(1-P.Team)*11].Pos.Y>=0?-2.85f:2.85f;
            CornerBias=ClampF(LerpF(Lateral,Open,Read),-3.24f,3.24f);
        }
        const Vec3 GoalTarget(OppGoalX, CornerBias, 0.f);

		Vec3 ToGoal = (GoalTarget - P.Pos).Norm2D();

        const float FinishAcc =
            ClampF((1.35f - (P.Profile.Finishing / 100.f) * 0.85f) /
                       ClampF(P.Profile.ProficiencyMul *
                                  (P.Team == 0 ? Config.HomeAttackFactor : Config.AwayAttackFactor),
                              0.72f, 1.25f),
                   0.35f, 1.35f);
        const float AimRoll = RandRange(-1.f, 1.f);
        // Long-range technique, footing and a closing opponent all matter
        // at execution. A low difficulty cannot grant better shooting attributes.
        const float Range = (GoalTarget - Ball.Pos).Len2D();
        const float Long = Tactics::Unit((Range - 12.f) / 12.f);
        const float Rating = LerpF(P.Profile.Finishing, P.Profile.LongShot, Long);
        const float Technique = HistoricalReplay() ? Tactics::Ability(Rating) : Tactics::TechniqueLevel(Rating);
        const float Pressure = Tactics::Unit((3.2f - NearestStrikeOpponent(*this, P)) / 2.8f);
        const float Turn = Tactics::Unit((.94f - Tactics::Facing(P, ToGoal)) * .65f);
        const float Running = Tactics::Unit((P.Vel.Len2D() - 1.2f) / 6.f);
        const float Strain = .43f * Pressure + .32f * Turn + .17f * Running + .20f * (1.f - P.Stamina * .01f);
        const bool Chip = Intent && Intent->Chip;
        const float Spread =
            Intent ? (.60f * NoiseDeg + 1.10f + 4.6f * (1.f - Technique) + 3.4f * Strain + 1.4f * Long) *
                         ClampF(FinishAcc + .22f, .79f, 1.35f)
                   : NoiseDeg*FinishAcc*(1.f+1.55f*Strain+.58f*Long)+2.1f*Turn+1.6f*Pressure+.64f*(1.f-Technique);
        const bool Direct = !RestartPenalty && Phase==EMatchPhase::SetPiece &&
                            SetPieceType==ESetPieceType::FreeKick && Config.bEnableDirectFreeKick;
        const bool Spot = RestartPenalty && Intent && Config.bEnableStructuredPenalty;
        const float Accuracy = Direct ? SetPlay::Precision(P.Profile) :
            Tactics::Unit((P.Profile.Finishing-40.f)/65.f+.16f*P.Profile.bHasPenaltySpec);
        const float AimError = Direct ? 4.2f-2.5f*Accuracy : Spot ? 5.8f-3.1f*Accuracy : Spread;
        const float RadNoise = AimError * AimRoll * (PI_F / 180.f);
        const float Cs = std::cos(RadNoise), Sn = std::sin(RadNoise);
		Vec3 ShotDir(ToGoal.X * Cs - ToGoal.Y * Sn, ToGoal.X * Sn + ToGoal.Y * Cs, 0.f);

		const float EffShotPower = 0.75f * P.Profile.ShotPower + 0.25f * P.Profile.FootPower;
        const float ShotSpd =
            (Intent ? ClampF(12.f + .13f * EffShotPower + Power * 8.f, 20.f, 35.f)
                    : ClampF((9.f+.113f*EffShotPower+16.f*Power)*(1.f-.12f*Strain),12.f,37.f)) *
            ClampF(0.90f + 0.10f * P.Profile.ProficiencyMul, 0.88f, 1.05f);
        const float FlightT = Direct ? SetPlay::FlightTime(Range,Power) : Chip ? ClampF(1.32f + .017f * Range, 1.43f, 1.75f)
                                   : std::max(.125f, Range * (1.f + .0057f * Range) / ShotSpd);
        Ball.Spin =
            Vec3(ShotDir.Y * 5.f, -ShotDir.X * 5.f, Chip ? 0.f : TeamDir * (CornerBias > 0.f ? -9.f : 9.f));
        if (Direct) Ball.Spin = SetPlay::Bend(P.Profile,ShotDir);
        const float LiftError = Direct ? 1.12f-.64f*Accuracy : Spot ? .83f-.44f*Accuracy : .40f + .91f * (1.f - Technique) + .81f * Strain + .44f * Long;
        const float Elevation = Intent ? ClampF(Intent->Target.Z + LiftError * RandRange(-1.f, 1.24f), .12f, 4.5f)
                                       : ClampF(.23f + Power * 1.25f + RandRange(-.22f, .32f), .16f, 2.3f);
        if (Chip) P.NextTechnique = EStrikeTechnique::ToeLift;
        const Vec3 Offset=GoalTarget-Ball.Pos;
        Vec3 Delta(Offset.X*Cs-Offset.Y*Sn,Offset.X*Sn+Offset.Y*Cs,Elevation-Ball.Pos.Z);
        Ball.Vel=PlanFlight(Delta,Ball.Spin,FlightT,ShotSpd*1.04f);

		P.ManualStrike=!Intent || (RestartPenalty && Ref.Aimed);
        if(PrepareStrike(P,Ball,3,Incoming,AimRoll,NearestStrikeOpponent(*this,P),
                         (RestartPenalty||Direct)?ESetPieceType::FreeKick:ESetPieceType::None,RestartPenalty)) return;
        Ball.OwnerIdx = -1;
		Ball.LastTouchPlayerIdx = P.Index;
		Ball.LastTouchTeam = P.Team;
		P.TouchCooldown = 0.30f;
		P.FacingYawRad = std::atan2(ShotDir.Y, ShotDir.X);
		P.AnimState = EActionAnim::KickShoot;
		P.AnimTimer = 0.34f;

        OnShotReleased(P, Ball.Vel, RestartPenalty);
    }

	    void FSimMatchWorld::ExecuteSkillMove(FSimPlayer& P, uint8_t SkillId, const Vec3& DesiredDir)
    {
        if(Ball.OwnerIdx!=P.Index || P.SkillTimer>0 || P.SkillMiss>0 || P.WindTicks || P.StunTimer>0 ||
           P.SettleTime>0 || Ball.Pos.Z>.32f || (Ball.Pos-P.Pos).Len2D()>1.12f) return;
        if(SkillId<1 || SkillId>5) return;
        static constexpr EActionAnim Actions[]={EActionAnim::Idle,EActionAnim::SkillDoubleTouch,
            EActionAnim::SkillMarseilleTurn,EActionAnim::SkillRainbowFlick,EActionAnim::SkillStepOver,EActionAnim::SkillCruyffTurn};
        P.ActiveSkillType=SkillId;
        P.SkillDir=DesiredDir.Len2D()>.1f?DesiredDir.Norm2D():Vec3(std::cos(P.FacingYawRad),std::sin(P.FacingYawRad),0);
        P.SkillFrame=0;
        ++P.SkillStarts;
        P.SkillTouchFrame=0;
        P.SkillMiss=0;
        P.SkillTimer=P.AnimTimer=SkillTrack(SkillId).End*SimFixedDt;
        P.AnimState=Actions[SkillId];
        P.StrikeType=0;
    }

    // One call per 60 Hz simulation tick. Ball integration remains in StepBall120Hz.
    void FSimMatchWorld::AdvanceSkill(FSimPlayer& P)
    {
        const int Id=P.ActiveSkillType;
        const auto Track=SkillTrack(Id);
        const int Frame=++P.SkillFrame;
        auto Cancel=[&](){
            P.SkillTimer=P.AnimTimer=0;
            P.DecisionTimer=0;
            if(Id==1 && Frame>Track.First && Frame<=Track.Second) P.SkillMiss=.22f;
        };
        if(P.StunTimer>0 || P.WindTicks || P.Unavailable() || (P.BraceTime>0 && P.ImpactLoad>.55f) ||
           (Ball.OwnerIdx!=P.Index && !(Id==3 && Frame>Track.First))){
            Cancel();return;
        }
        P.SkillTimer=std::max(0,Track.End-Frame)*SimFixedDt;
        if(Frame==Track.End && Ball.OwnerIdx==P.Index)++P.SkillRetained;
        const Vec3 F=P.SkillDir, R(-F.Y,F.X,0);
        const float Foot=(Id==1 && P.Profile.LeftFoot)?-1.f:1.f;
        const int Next=Frame<=Track.First?Track.First:(Frame<=Track.Second?Track.Second:0);
        const bool Second=Next==Track.Second;
        const float Forward=Id==3?-.047f:Id==5?.266f:Id==2?(Second?-.316f:.381f):Second?.488f:.453f;
        const float Side=Id==3?-.094f:Id==5?.073f:Id==2?(Second?.171f:.131f):Id==4?.214f:Second?-.292f:.262f;
        const Vec3 Offset=(F*Forward+R*(Side*Foot))*ClampF(P.Profile.HeightM/1.8f,.88f,1.15f);
        const Vec3 Gap=Ball.Pos-P.Pos-Offset;
        if(Next>=Frame){
            const float Time=(Next-Frame+1)*SimFixedDt;
            Vec3 Wanted=Ball.Vel+Gap*(1.f/std::max(.055f,Time));
            Wanted.Z=0;
            Wanted=Wanted*(7.7f/std::max(7.7f,Wanted.Len2D()));
            const Vec3 Change=Wanted-P.Vel;
            const float MaxChange=(10.f+.085f*P.Profile.Agility)*(1.f-.15f*Water-.16f*LooseSnow)*SimFixedDt;
            P.Vel+=Change*(MaxChange/std::max(MaxChange,Change.Len2D()));
            P.FacingYawRad=std::atan2(F.Y,F.X);
        }
        // V3_2 catalog.py bakes the roulette into the removed root. Reconstruct
        // its yaw around the grounded ball, keeping translation in the solver.
        if(Id==2){
            const float T=ClampF((Frame-19.f)/26.f,0.f,1.f);
            P.FacingYawRad=std::atan2(F.Y,F.X)+292.f*(PI_F/180.f)*T*T*(3.f-2.f*T);
        }
        if(!Next){
            const Vec3 Delta=P.SkillExit-P.Vel;
            const float Step=(12.f+.075f*P.Profile.Agility)*(1.f-.16f*Water-.21f*LooseSnow)*SimFixedDt;
            P.Vel+=Delta*(Step/std::max(Step,Delta.Len2D()));
            if(Id!=2 && P.Vel.Len2D()>.3f)P.FacingYawRad=std::atan2(P.Vel.Y,P.Vel.X);
        }
        P.Pos+=P.Vel*SimFixedDt;
        if(Frame!=Next)return;
        const float Error=(Ball.Pos-P.Pos-Offset).Len2D();
        if(Ball.Pos.Z>.34f || Error>.21f+.001f*P.Profile.BallControl){
            Cancel();P.TouchCooldown=.13f;
            if(Ball.OwnerIdx==P.Index)Ball.OwnerIdx=-1;
            return;
        }
        P.SkillContact=Ball.Pos;
        P.SkillPlant=P.Pos;
        P.SkillTouchYaw=P.FacingYawRad;
        P.SkillTouchFrame=Frame;
        ++P.SkillTouches;
        Ball.LastTouchPlayerIdx=P.Index;Ball.LastTouchTeam=P.Team;
        RecordTouch(P.Index);
        if (Phase!=EMatchPhase::LivePlay) return;
        if(Track.Second && Frame==Track.First){
            // Lead the receiving boot from the measured first contact, including
            // the player's lateral momentum. Apply one impulse, never steer a
            // rolling ball back to its owner between contacts.
            const float Span=(Track.Second-Track.First)*SimFixedDt;
            const float Size=ClampF(P.Profile.HeightM/1.8f,.88f,1.15f);
            const Vec3 Receive=(Id==2?F*(-.316f)+R*.171f:F*.488f-R*(.292f*Foot))*Size;
            float Along=Vec3::Dot2D(P.Vel,F);
            float SideSpeed=Vec3::Dot2D(P.Vel,R);
            if(Id==2){
                Along=ClampF(Along*.68f,.85f,4.6f);
                SideSpeed*=.45f;
            }else{
                // Push off the outside foot to get the hips across the marker.
                SideSpeed=ClampF(SideSpeed*.68f-1.55f*Foot,-3.4f,3.4f);
            }
            Vec3 Roll=(P.Pos+Receive-Ball.Pos)*(1.f/Span)+F*Along+R*SideSpeed;
            Roll.Z=0;
            const float Pool=StandingWater(Ball.Pos,Water);
            const float Drag=2.45f-.56f*Water+LooseSnow*1.78f+Pool*(1.3f+.23f*Roll.Len2D());
            Ball.Vel=Roll.Len2D()>.01f?Roll.Norm2D()*std::min(8.6f,Roll.Len2D()+Drag*Span*.5f):Vec3{};
            return;
        }
        // Re-evaluate both lanes after the first defender has moved.
        float LeftRoom=8.f,RightRoom=8.f;
        for(const auto& D:Players){
            if(D.Team==P.Team || D.Unavailable())continue;
            const Vec3 Ahead=D.Pos+D.Vel*.22f-Ball.Pos-F*1.7f;
            LeftRoom=std::min(LeftRoom,(Ahead+R*1.05f).Len2D());
            RightRoom=std::min(RightRoom,(Ahead-R*1.05f).Len2D());
        }
        const bool Crowded=std::max(LeftRoom,RightRoom)<1.5f;
        float Lateral=Id==4?-.82f:Id==2?-.56f:.55f*Foot;
        if(std::fabs(LeftRoom-RightRoom)>.4f)Lateral=LeftRoom>RightRoom?-.72f:.72f;
        Vec3 Exit=(F*(Id==5?-.88f:1.f)+R*Lateral).Norm2D();
        const float Speed=Crowded?1.3f:ClampF(P.Vel.Len2D()+.9f,2.6f,6.8f);
        // The ball can turn instantly. The carrier needs the push-off and
        // follow-through before accelerating onto the new line.
        P.SkillExit=Exit*Speed;
        Ball.Vel=Exit*(Speed+(Crowded?.18f:.72f));
        if(Id==3){
            Ball.Vel=F*7.4f;Ball.Vel.Z=6.55f;
            Ball.Spin=R*16.f;Ball.OwnerIdx=-1;P.TouchCooldown=.35f;
        }
        P.NextTap=.16f;
        P.DecisionTimer=Crowded?0.f:.12f;
        if (!Crowded && Ball.OwnerIdx == P.Index && !(ControlsPlayer() && P.Team == 0))
        {
            // Follow the open exit after the final touch rather than braking
            // back to half speed while the carrier scans for another pass.
            const Vec3 To = Tactics::Inside(P.Pos + Exit * 4.6f);
            AI.Choices[P.Index] = {EChoice::Carry, -1, To, .78f, .87f, .97f};
            P.DecisionTimer = .24f;
        }
    }

void FSimMatchWorld::ExecuteTackle(FSimPlayer& P, bool bSlide)
	{
        if (Ball.OwnerIdx >= 0 && (Players[Ball.OwnerIdx].Team == P.Team || Players[Ball.OwnerIdx].HoldTime > 0))
            return;
        const Vec3 Approach=P.Vel;
        P.TackleCooldown = bSlide ? 1.15f : 0.55f;
        Vec3 ToBall = (Ball.Pos - P.Pos);
        const float Dist = ToBall.Len2D();
        Vec3 Dir = (Dist > 0.05f) ? ToBall.Norm2D() : Vec3(std::cos(P.FacingYawRad), std::sin(P.FacingYawRad), 0.f);
		const bool ReadContact = !HistoricalReplay() && Ball.OwnerIdx >= 0;
        const auto Contact = ReadContact ? Tactics::WinContact(*this,P,Dir,Dist,bSlide) : Tactics::FWonContact{};
        P.FacingYawRad = std::atan2(Dir.Y, Dir.X);

		if (bSlide)
		{
			P.StrikeType=0;
            P.Vel = Dir * 9.8f;
            Ref.SlideUntil=WorldStepCounter+28;
			P.AnimState = EActionAnim::SlideTackle;
			P.AnimTimer = 0.46f;
		}
		else
		{
			P.StrikeType=0;
            P.Vel = Dir * 6.5f;
			P.AnimState = EActionAnim::KickPass;
			P.AnimTimer = 0.22f;
		}

		const float Reach = bSlide ? 2.15f : 1.45f;
		if (Dist < Reach && Ball.Pos.Z < 1.0f)
		{
			// Technique determines whether the boot reaches the ball.
            const float DefMul = ClampF(P.Profile.ProficiencyMul *
                                            (P.Team == 0 ? Config.HomeDefenseFactor : Config.AwayDefenseFactor) *
                                            (P.Profile.RoleCode == 6 ? 1.08f : 1.0f),
                                        0.72f, 1.28f);
            // Contact quality matters on both sides. A heavy touch and an
            // off-balance carrier expose the ball. A defender reaching
            // through the carrier's body risks a foul instead.
            float Exposure = 0;
            if (Ball.OwnerIdx >= 0)
            {
                const auto& Carrier = Players[Ball.OwnerIdx];
                const float Shield = Tactics::BetweenBallAndTackler(Carrier, P, Ball.Pos) ? .21f : 0.f;
                const auto& A = Carrier.Profile;
                const float Protect =
                    Tactics::Ability(.42f * A.Balance + .32f * A.Strength + .26f * A.BallControl);
                Exposure = .12f * Tactics::Unit(((Ball.Pos - Carrier.Pos).Len2D() - .52f) / .65f) +
                           .08f * Tactics::Unit(Carrier.BraceTime * 2.f) * Carrier.ImpactLoad - Shield +
                           .12f * (Tactics::Ability(P.Profile.Strength) - Protect);
            }
            const float CleanProb =
                ClampF(.40f + Exposure + (bSlide ? P.Profile.Sliding : P.Profile.Tackling) * .0045f * DefMul -
                           (bSlide ? .12f : 0.f),
                       .18f, .94f);
            const bool Reached=Rand01()<CleanProb;
            if (Ball.OwnerIdx>=0)
            {
                const auto& H=Players[Ball.OwnerIdx];
                const Vec3 Delta=H.Pos-P.Pos;
                const float Along=Vec3::Dot2D(Delta,Dir);
                const float Lateral=(Delta-Dir*Along).Len2D();
                const float Behind=Vec3::Dot2D(Delta.Norm2D(),{std::cos(H.FacingYawRad),std::sin(H.FacingYawRad),0});
                const float Closing=Vec3::Dot2D(Approach-H.Vel,Delta.Norm2D());
                // The swept boot can catch the planted leg on either side of contact.
                const bool Across=Along>.12f && Along<Dist+(bSlide?.39f:.23f) && Lateral<(bSlide?.44f:.32f);
                const bool Through=Across && Along<Dist-.10f && Lateral<.245f;
                const bool Dangerous=bSlide && Across && Closing>7.7f && Approach.Len2D()>5.3f;
                if (Dangerous || Through || (Across && !Reached) ||
                    (bSlide && Across && Behind>.56f && Closing>2.f))
                {
                    Laws::Incident F;
                    F.Offender=P.Index; F.Victim=H.Index;
                    F.Why=bSlide?Laws::Reason::Slide:Laws::Reason::Trip;
                    F.At=H.Pos-Delta.Norm2D()*.13f;
                    F.PlayedBall=!Through || Behind<.55f;
                    F.Closing=Closing;
                    F.Serious=Dangerous && (Through || Behind>.60f || Closing>10.5f);
                    F.Reckless=Dangerous || (bSlide && (Behind>.42f || Closing>4.5f || Through)) ||
                        (Through && Closing>5.7f);
                    Ref.ContactA=P.Index; Ref.ContactB=H.Index;
                    Ref.CollisionLock=WorldStepCounter+24;
                    Incident(F);
                    if (Phase==EMatchPhase::LivePlay)
                    {
                        P.TouchCooldown=.53f;
                        P.Vel=P.Vel*.36f;
                        Players[H.Index].BraceTime=.38f;
                        Players[H.Index].ImpactLoad=bSlide?.72f:.42f;
                    }
                    return;
                }
                if (H.Team!=P.Team && (Across || Reached || Dist<1.3f) && CheckDismissal(P.Index)) return;
            }
            if (Reached)
			{
				if (Ball.OwnerIdx >= 0 && Ball.OwnerIdx != P.Index)
				{
					const bool bOpp = (Players[Ball.OwnerIdx].Team != P.Team);
                    Players[Ball.OwnerIdx].StunTimer = bSlide ? .55f : Contact.Loose ? .15f : .30f;
                    Players[Ball.OwnerIdx].TackleCooldown = std::max(.67f, Players[Ball.OwnerIdx].TackleCooldown);
                    Players[Ball.OwnerIdx].TouchCooldown = Contact.Loose && !bSlide ? .24f : .50f;
					if (bOpp)
					{
						TeamStats[P.Team].Tackles++;
						if (P.StatIdx >= 0 && P.StatIdx < (int32_t)PlayerStats.size())
						{
							PlayerStats[P.StatIdx].Tackles++;
						}
					}
				}
                if (ReadContact)
                {
                    const Vec3 Before = Ball.Vel;
                    Ball.OwnerIdx = Contact.Loose ? -1 : P.Index;
                    Ball.LastTouchPlayerIdx = P.Index;
                    Ball.LastTouchTeam = P.Team;
                    Ball.Vel = Contact.Out;
                    const auto Event = Contact.Loose ? EBallEventKind::DuelSqueeze : EBallEventKind::GroundTouch;
                    RecordBallEvent(Event, P.Index, Before, Ball.Vel, Ball.Pos);
                    RecordTouch(P.Index, !Contact.Loose, Contact.Loose ?
                        ReadIntervention(P,Before,false,true):Laws::Intervention::Control);
                    if (Phase != EMatchPhase::LivePlay) return;
                    if (Contact.Loose)
                        P.TouchCooldown = std::max(P.TouchCooldown, Contact.Settle);
                    else
                    {
                        P.SettleTime = Contact.Settle;
                        BeginReception(P,false);
                    }
                    return;
                }
				Ball.OwnerIdx = P.Index;
				Ball.LastTouchPlayerIdx = P.Index;
				Ball.LastTouchTeam = P.Team;
				RecordTouch(P.Index);
                if (Phase!=EMatchPhase::LivePlay) return;
                BeginReception(P, false);
                Ball.Vel = Dir * (bSlide ? 7.5f : 3.2f);
                Ball.Vel.Z = 0.2f;
				if (bSlide) Ball.OwnerIdx = -1; // Poke ball free on slide
			}

		}
	}

	void FSimMatchWorld::UpdateGoalkeeperAI(FSimPlayer& GK, float Dt, const FDifficultyParams& Diff, bool Wait, const FPlayerInputCmd& Cmd)
	{
		const float TeamDir = (GK.Team == 0) ? (float)HomeAttackDir : (float)(-HomeAttackDir);
		const float OwnGoalX = -TeamDir * PitchHalfX;

		// If GK holds the ball, distribute cleanly forward after brief pause
        if (GK.Distribution.Released && ++GK.Distribution.Frame>GK.Distribution.Marker()+19)
            GK.Distribution={};
        if (Ball.OwnerIdx == GK.Index)
        {
            if (GK.Distribution.Holding())
            {
                AdvanceHandDelivery(GK,Diff.AimNoiseDeg);
                return;
            }
            const bool Player=GK.Team==0 && ControlsPlayer();
            const bool Manual=QueuedOwner==GK.Index;
            if (GK.HoldTime>0)
            {
                // Catch recovery is physical. The outlet timer is only an AI
                // decision. A manual keeper stays in hand possession until a
                // deliberate delivery or a whistle, even with no keys down.
                if (Player)
                    GK.HoldTime=std::max(SimFixedDt,GK.HoldTime-Dt);
                else
                {
                    const float Pace=!HistoricalReplay() && GK.HoldTime<.49f && GK.RecoverTime<=0.f ?
                        std::max(Ref.HoldSteps>420?1.f:0.f,Keeping::DistributionPace(*this,GK,TeamDir)):1.f;
                    if (!Wait || GK.HoldTime>.5f) GK.HoldTime=std::max(0.f,GK.HoldTime-Dt*Pace);
                }
                const float t=ClampF(GK.GripAge()/.52f,0.f,1.f);
                const bool Ready=GK.RecoverTime<=0 && GK.ScoopTime<=0 && t>=.78f;
                if (Player && Ready && !Manual)
                    MoveWithCatch(GK,Cmd,Dt,TeamDir);
                else GK.Vel={};
                if (!Player && t>.65f)
                {
                    const float Turn=WrapAngle(std::atan2(-.30f*GK.Pos.Y,18.f*TeamDir)-GK.FacingYawRad);
                    GK.FacingYawRad=WrapAngle(GK.FacingYawRad+ClampF(Turn,-5.f*Dt,5.f*Dt));
                }
                const Vec3 Chest=GK.Pos+Vec3(.32f*std::cos(GK.FacingYawRad),.32f*std::sin(GK.FacingYawRad),1.21f*GK.Profile.HeightM/1.8f);
                Ball.Pos=GK.ContactBall+(Chest-GK.ContactBall)*(t*t*(3.f-2.f*t));
                if (Manual && Ready) GK.HoldTime=0;
                if (GK.HoldTime>0) return;
                GK.DecisionTimer=0;
            }
            else if (Player && !Manual)
            {
                // A back-pass gives the keeper ordinary foot controls.
                UpdateHumanPlayer(GK,Dt,Cmd);
                return;
            }
            else
            {
                if (GK.SettleTime>0 || Ball.Pos.Z>.48f) return;
                GK.DecisionTimer=Manual?0.f:GK.DecisionTimer-Dt;
            }
			if (GK.DecisionTimer <= 0.f)
			{
				GK.DecisionTimer = 0.55f;
                if (QueuedOwner==GK.Index)
                {
                    QueuedOwner=-1;
                    const auto Aim=FacingAim(GK,QueuedKick,.43f);
                    const float Power=QueuedKick.ChargeRatio;
                    const bool High=QueuedKick.bLobPressed || QueuedKick.bShootPressed;
                    if (!High && Ref.Holding==GK.Index)
                    {
                        FBallChoice Throw;
                        Throw.Action=EChoice::Pass; Throw.Power=Power;
                        Throw.Receiver=HandTarget(GK,Aim,Power,false);
                        Throw.Safety=1.f;
                        if (Throw.Receiver>=0)
                        {
                            Throw.Target=Players[Throw.Receiver].Pos;
                            if (PrepareHandDelivery(GK,Throw))
                            {
                                GK.Distribution.ManualPower=Power;
                                return;
                            }
                        }
                    }
                    ExecutePass(GK,Aim,QueuedKick.bThroughPressed,High,Power,1.35f);
                    return;
                }
                const auto Choice = ReadPlay(GK, Diff);
                if (PrepareHandDelivery(GK,Choice))
                {
                    AI.Choices[GK.Index]=Choice;
                    RecordDecision(GK.Index,Choice,EDecisionContext::Keeper);
                    return;
                }
                if (Config.bEnableKeeperSafeExit && !HistoricalReplay())
                {
                    const bool bShortDangerExit = !Choice.Lofted() &&
                        std::fabs(Choice.Target.X - OwnGoalX) <= 23.f &&
                        (Choice.Target - GK.Pos).Len2D() < 20.f;
                    if (bShortDangerExit) ++KeeperSafePassStreak[GK.Team];
                    else KeeperSafePassStreak[GK.Team] = 0;
                }
                AI.Choices[GK.Index] = Choice;
                RecordDecision(GK.Index, Choice, EDecisionContext::Keeper);
                DeliverChoice(GK, Choice, Diff.AimNoiseDeg);
            }
			return;
		}

		// Shot trajectory 3D interception & dive check (doc/18 §5)
		const bool Diving=GK.AnimState==EActionAnim::GKDiveLeft || GK.AnimState==EActionAnim::GKDiveRight;
        // After spilling, track the ball while rising. An incoming second shot may interrupt recovery.
        if(GK.ReboundWindow>0 && Ball.OwnerIdx>=0) GK.ReboundWindow=0;
        const bool Retry=GK.ReboundWindow>0 && GK.TouchCooldown<=0 && !Diving && Ball.OwnerIdx<0;
        if(Retry && Keeping::InArea(Ball.Pos,TeamDir) && Ball.Vel.Len()<8.f)
        {
            const Vec3 Gap=Ball.Pos-GK.Pos;
            if(Gap.Len2D()<5.6f && Gap.X*TeamDir>-.45f){
                const Vec3 Aim=Gap.Norm2D();
                // Match the receding ball before braking for a two-handed scoop.
                const float Away=std::max(0.f,Vec3::Dot2D(Ball.Vel,Aim));
                const float Speed=ClampF((Gap.Len2D()-.43f)*6.f+Away,0.f,3.4f+GK.Profile.GKReflexes*.027f);
                GK.Vel=GK.Vel+(Aim*Speed-GK.Vel)*ClampF(Dt*13.f,0.f,1.f);
                GK.Pos+=GK.Vel*Dt;
                GK.FacingYawRad=std::atan2(Aim.Y,Aim.X);
                if(Gap.Len2D()<.62f+.0016f*GK.Profile.GKReach && Ball.Pos.Z<.54f && Ball.Vel.Len()<6.2f){
                    if (CheckHands(GK)) return;
                    GK.ContactBall=Ball.Pos;
                    KeeperControl(GK);GK.ScoopTime=.46f;GK.ReboundWindow=GK.RecoverTime=0;
                    GK.Vel={};GK.TouchCooldown=.45f;GK.AnimTimer=0;GK.AnimState=EActionAnim::Idle;
                    ++GK.SecondSaves;
                    const Vec3 ScoopPreVel = Ball.Vel;
                    RecordTouch(GK.Index);
                    if (Phase!=EMatchPhase::LivePlay) return;
                    Ball.OwnerIdx=Ball.LastTouchPlayerIdx=GK.Index;
                    Ball.LastTouchTeam=GK.Team;Ball.Spin={};Ball.Vel={};
                    const uint64_t ScoopEvId = RecordBallEvent(EBallEventKind::KeeperCatch, GK.Index,
                        ScoopPreVel, Ball.Vel, Ball.Pos, 0, 0, EKeeperContactClass::ClearCatch);
                    if (CurrentShotId != 0)
                    {
                        AppendShotImpact(CurrentShotId, ScoopEvId, GK.Index, EBallEventKind::KeeperCatch,
                            EKeeperContactClass::ClearCatch, ScoopPreVel, Ball.Vel);
                        CloseActiveShotChain();
                    }
                    ShowBanner("SECOND SAVE!",GK.Profile.Name+" 二次扑救抱稳!",1.2f);
                }
                return;
            }
        }
        if(GK.RecoverTime>0 && !Diving && !Retry){GK.Vel={};return;}
        // Receive a deliberate back-pass with the feet. Do not misclassify
        // a firm return toward the keeper as a shot and dive to catch it.
        const bool BackPass = (ActivePass.bActive && ActivePass.Team == GK.Team) ||
                              (!HistoricalReplay() && Ball.LastTouchTeam == GK.Team && !PendingShot.bActive &&
                               Ball.LastTouchPlayerIdx != GK.Index);
        const auto& Race = AI.Team[GK.Team];
        const float Goalward = Ball.Vel.X * (-TeamDir);
        const float UntilLine = std::fabs(Ball.Pos.X - OwnGoalX) / std::max(Goalward, .1f);
        const bool Threat = Goalward > 7.5f && UntilLine < 1.5f &&
                            std::fabs(Ball.Pos.Y + Ball.Vel.Y * UntilLine) < GoalHalfY + 2.3f;
        const auto& Claim = AI.Control.Claim[GK.Team];
        const auto& Rival = AI.Control.Claim[1-GK.Team];
        const bool ReadCross = !HistoricalReplay() && Claim.Player == GK.Index && !Claim.ClosingOnly &&
                               !BackPass && Claim.High && Claim.ContactSec < 1.65f &&
                               Claim.ContactSec <= Rival.ContactSec + .08f &&
                               Keeping::InArea(Claim.Point, TeamDir);
        const bool Sweep = (Race.Chaser == GK.Index || ReadCross) && !PendingShot.bActive && !Threat &&
                           AI.Control.Claim[GK.Team].ContactSec < 1.85f &&
                           ((ReadCross ? Claim.Point : Race.ChasePoint) - GK.Pos).Len2D() <
                               (GK.Profile.RoleCode == 7 ? 12.f : ReadCross ? 8.f : 6.5f);
        if (((BackPass && Race.Receiver == GK.Index) || Sweep) && Ball.OwnerIdx < 0 && !Diving &&
            GK.RecoverTime <= 0)
        {
            const float Dist = (Ball.Pos - GK.Pos).Len2D();
            const float Time = Tactics::Unit(Dist / std::max(4.f, Ball.Vel.Len2D()));
            const Vec3 Anticipate = Tactics::Inside(Ball.Pos + Ball.Vel * Time, .75f);
            const Vec3 Gap = (ReadCross ? Claim.Point : Sweep ? Race.ChasePoint : Anticipate) - GK.Pos;
            Tactics::Move(GK, Gap.Norm2D() * std::min(6.f, Gap.Len2D() * 5.f), Dt, 1.f);
            Tactics::Face(GK, Ball.Pos - GK.Pos, Dt);
            return;
        }
        const auto Angle = !HistoricalReplay() && PendingShot.bActive && PendingShot.Team != GK.Team &&
                           Ref.Penalty.Taker < 0 && PendingShot.CommitSec <= 0.f && Ball.OwnerIdx < 0
            ? Keeping::ReadAngle(Ball, GK, TeamDir, UntilLine) : Keeping::FShotPlane{};
        const bool bShotIncoming = !BackPass && (Threat || Angle.Angled || (PendingShot.bActive && Goalward > 7.5f)) &&
                                   std::fabs(Ball.Pos.X - OwnGoalX) < 34.f;
        if (bShotIncoming && Ball.OwnerIdx < 0)
		{
			const float TimeToLine = (OwnGoalX - Ball.Pos.X) / Ball.Vel.X;
			// The keeper may be ON the line for a penalty. The final 20 ms
            // still count until the entire ball has passed the plane.
            if (TimeToLine > (HistoricalReplay() ? .02f : -BallRadius/Goalward) && TimeToLine < 1.35f)
			{
				const float ETA=Angle.Angled ? Angle.ETA : ClampF((GK.Pos.X+TeamDir*.4f-Ball.Pos.X)/Ball.Vel.X,0.f,std::max(0.f,TimeToLine));
                const Vec3 Acc=ComputeAccel(Ball.Vel,Ball.Spin);
                const bool Commit=PendingShot.bActive && PendingShot.CommitSec>0.f;
                const float PredY=Commit ? 2.67f*PendingShot.PenaltyLean : ClampF(Ball.Pos.Y+Ball.Vel.Y*ETA+.5f*Acc.Y*ETA*ETA,-GoalHalfY-.5f,GoalHalfY+.5f);
                const float PredZ=Commit ? .85f : std::max(BallRadius,Ball.Pos.Z+Ball.Vel.Z*ETA+.5f*Acc.Z*ETA*ETA);
                // Hold the intercept plane on a shot. Turning and retreating
                // to a fixed point on the line wastes almost the whole dive.
                const float Retreat = std::min(.45f, std::max(0.f, (GK.Pos.X - OwnGoalX) * TeamDir - 1.3f));
                const bool SpotKick=Ref.Penalty.Taker>=0 && Ref.Penalty.SavedBy<0 &&
                    GK.Team!=Players[Ref.Penalty.Taker].Team;
                // After push-off the keeper can adjust an arm or torso but
                // cannot re-accelerate into a dive on the opposite side.
                const float Correction=SpotKick?.24f+.002f*GK.Profile.GKReflexes:0.f;
                const float DiveY=SpotKick?Ref.KeeperPlan+ClampF(PredY-Ref.KeeperPlan,-Correction,Correction):(!HistoricalReplay() && Diving ? GK.DiveTarget.Y : PredY);
                Vec3 TargetPos(GK.Pos.X - TeamDir * Retreat, DiveY, 0.f);
                if (Angle.Angled)
                {
                    TargetPos = Diving ? GK.DiveTarget : Angle.Meet;
                    TargetPos.Z = 0;
                }
                const Vec3 ToT = TargetPos - GK.Pos;
                const float DiveSpeed = 3.65f + .025f * GK.Profile.GKReflexes;
                if (PendingShot.bActive && PendingShot.KeeperReadSec>0 && !Diving &&
                    !(SpotKick && std::fabs(Ref.KeeperPlan)>.5f))
                {
                    // Position and reach still count for a reflex block.
                    GK.Vel = GK.Vel * std::exp(-12.f * Dt);
                    GK.Pos += GK.Vel * Dt;
                }
                else if (ToT.Len2D() > 0.15f)
				{
                    GK.Vel = ToT.Norm2D() * std::min(DiveSpeed, ToT.Len2D() / Dt);
                    GK.Pos += GK.Vel * Dt;
					const float Across = Angle.Angled ? Vec3::Dot2D(ToT, Angle.Side) : ToT.Y * TeamDir;
                    if (!Diving && std::fabs(Across)>.52f && ETA<.39f && ETA>0 && GK.TouchCooldown<=0)
					{
						GK.AnimState = (Across < 0.f) ? EActionAnim::GKDiveLeft : EActionAnim::GKDiveRight;
						GK.LowSave=SpotKick?Ref.LowDive:PredZ<1.04f;
                        GK.DiveTarget=Angle.Angled ? Vec3(TargetPos.X,TargetPos.Y,PredZ) :
                            Vec3(GK.Pos.X+TeamDir*.4f,DiveY,PredZ);
                        GK.DiveLead=ETA;
                        GK.AnimTimer=ETA+.32f;
                        GK.RecoverTime=GK.AnimTimer+.5f;
					}
				}
				// Reach & GKSaving reliability: clean catch vs safe parry wide/out vs spill/blunder
				const float SaveReach = 0.88f + (GK.Profile.GKReach / 100.f) * 0.48f;
				const float Forward=Angle.Angled ? Vec3::Dot2D(Ball.Pos-GK.Pos, Angle.Facing)
                                                  : (Ball.Pos.X-GK.Pos.X)*TeamDir;
                const float Side=std::fabs(Angle.Angled ? Vec3::Dot2D(Ball.Pos-GK.Pos, Angle.Side)
                                                        : Ball.Pos.Y-GK.Pos.Y);
                const float MaxHeight=GK.Profile.HeightM*(Diving && GK.LowSave?.82f:1.27f);
                // A committed dive covers an ellipse around the gloves. A
                // low push-off cannot simultaneously cover the top corner, nor
                // can the trailing leg cover the entire space behind the dive.
                bool Reachable=Side<SaveReach*(Diving?1.27f:.74f) && Ball.Pos.Z<MaxHeight;
                if (SpotKick && Diving)
                {
                    const float Scale=GK.Profile.HeightM/1.84f;
                    const float Toward=(Ball.Pos.Y-GK.Pos.Y)*(Ref.KeeperPlan<0?-1.f:1.f);
                    const float Height=Ball.Pos.Z/Scale;
                    const float Horizontal=(Toward-.38f)/(SaveReach+.02f);
                    const float Vertical=(Height-(GK.LowSave?.54f:1.46f))/(GK.LowSave?.69f:.92f);
                    const bool Body=Toward>-.79f && Toward<.34f && Height>.17f && Height<(GK.LowSave?.85f:1.37f);
                    Reachable=Body || Horizontal*Horizontal+Vertical*Vertical<=1.f;
                }
                if ((HistoricalReplay() || Keeping::InArea(Ball.Pos,TeamDir)) && GK.TouchCooldown<=0 && Forward>-.14f && Forward<.54f && Reachable)
				{
					const float BallSpd = Ball.Vel.Len();
					if (CheckHands(GK)) return;
                    const float SavNorm = ClampF(GK.Profile.GKSaving / 100.f, 0.20f, 0.99f);
                    const float Stretch = Tactics::Unit((Side / SaveReach - .60f) * 1.42f);
                    const float Impact = Tactics::Unit((BallSpd - 19.f) / 13.f);
                    const float AtEdge = Tactics::Unit((Ball.Pos.Z - 1.55f) / .88f);
                    const float SaveSuccessProb = !HistoricalReplay() ?
                        ClampF(.89f + .12f * SavNorm - .048f * Water - .20f * Stretch -
                               .11f * Impact - .055f * AtEdge, .42f, .993f) :
                        ClampF(.65f - .065f * Water + SavNorm * .37f - .13f * Stretch -
                                                             ClampF((BallSpd - 22.f) * .017f, 0.f, .21f),
                                                         .28f, .97f);
                    const float SideSign = (Ball.Pos.Y >= 0.f) ? 1.f : -1.f;
					Ball.LastTouchPlayerIdx = GK.Index;
					Ball.LastTouchTeam = GK.Team;
					GK.TouchCooldown = 0.35f;
                    const bool FollowUp=GK.ReboundWindow>0;
                    GK.ReboundWindow=0;
                    GK.DiveTarget=Ball.Pos;
                    if(Diving) GK.AnimTimer=.32f;

					if (Rand01() > SaveSuccessProb)
					{
						// Low GKSaving blunder / weak fingertip deflection still heading toward goal
                        const Vec3 GkPreVel = Ball.Vel;
                        RecordTouch(GK.Index, false,Laws::Intervention::Save);
                        if (Phase!=EMatchPhase::LivePlay) return;
                        Ball.Vel = Vec3(Ball.Vel.X * 0.84f, Ball.Vel.Y * 0.92f + SideSign * RandRange(0.4f, 1.4f),
                                        Ball.Vel.Z * 0.85f);
                        const uint64_t GkEvId = RecordBallEvent(EBallEventKind::KeeperBlunder, GK.Index,
                            GkPreVel, Ball.Vel, Ball.Pos, 0, 0,
                            KeeperAttr::ClassifyKeeperContact(GkPreVel, Ball.Vel, Vec3{-TeamDir, 0.f, 0.f}, false, false));
                        if (CurrentShotId != 0)
                            AppendShotImpact(CurrentShotId, GkEvId, GK.Index, EBallEventKind::KeeperBlunder,
                                KeeperAttr::ClassifyKeeperContact(GkPreVel, Ball.Vel, Vec3{-TeamDir, 0.f, 0.f}, false, false),
                                GkPreVel, Ball.Vel);
                        GK.TouchCooldown = 0.45f;
					}
					else if (BallSpd < 23.5f + GK.Profile.GKSaving * 0.08f && Rand01() < ClampF(.18f + (GK.Profile.GKCatching - 45.f) * .012f - .08f * Water -
                                                .1f * Stretch, .08f, .72f))
					{
						if(FollowUp) ++GK.SecondSaves;
                        // Clean secure catch: zero rebound danger!
                        const Vec3 GkPreVel = Ball.Vel;
						Ball.OwnerIdx = GK.Index;
						Ball.Vel = { 0.f, 0.f, 0.f };
						Ball.Spin = { 0.f, 0.f, 0.f };
						GK.ContactBall=Ball.Pos; KeeperControl(GK);
                        GK.DecisionTimer = 0.55f;
                        const uint64_t GkEvId = RecordBallEvent(EBallEventKind::KeeperCatch, GK.Index,
                            GkPreVel, Ball.Vel, Ball.Pos, 0, 0, EKeeperContactClass::ClearCatch);
                        if (CurrentShotId != 0)
                        {
                            AppendShotImpact(CurrentShotId, GkEvId, GK.Index, EBallEventKind::KeeperCatch,
                                EKeeperContactClass::ClearCatch, GkPreVel, Ball.Vel);
                            CloseActiveShotChain();
                        }
                        ResolveSave(GK);
                        RecordTouch(GK.Index);
                        if (Phase!=EMatchPhase::LivePlay) return;
                        ShowBanner("SECURE CATCH!", GK.Profile.Name + " 稳稳抱球!", 1.2f);
					}
					else if (Rand01() < ClampF(0.32f + (GK.Profile.GKSaving - 45.f) * 0.011f, 0.20f, 0.88f))
					{
						if(FollowUp) ++GK.SecondSaves;
                        // Safe parry wide / tipped past goal line out of danger
                        const Vec3 GkPreVel = Ball.Vel;
						if (!HistoricalReplay())
                        {
                            const float Aim = Rand01();
                            const float Pace = Rand01();
                            const float Up = Rand01();
                            Ball.Vel = Keeping::Parry(GK, Ball, TeamDir, SideSign, Stretch, Aim, Pace, Up);
                            Ball.Spin = Ball.Spin * .31f;
                        }
                        else
                            Ball.Vel = Vec3(TeamDir * RandRange(1.5f, 4.5f), SideSign * RandRange(9.5f, 14.0f), RandRange(2.2f, 4.8f));
                        const uint64_t GkEvId = RecordBallEvent(EBallEventKind::KeeperParryWide, GK.Index,
                            GkPreVel, Ball.Vel, Ball.Pos, 0, 0, EKeeperContactClass::Deflection);
                        if (CurrentShotId != 0)
                            AppendShotImpact(CurrentShotId, GkEvId, GK.Index, EBallEventKind::KeeperParryWide,
                                EKeeperContactClass::Deflection, GkPreVel, Ball.Vel);
                        ResolveSave(GK);
                        RecordTouch(GK.Index, false,Laws::Intervention::Save);
                        if (Phase!=EMatchPhase::LivePlay) return;
                        ShowBanner("GREAT SAVE!", GK.Profile.Name + " 化解险情!", 1.3f);
					}
					else
					{
						// Spill into box (higher risk for low GKSaving keepers)
                        const Vec3 GkPreVel = Ball.Vel;
						Ball.Vel = Vec3(TeamDir * RandRange(2.0f, 4.8f), SideSign * RandRange(1.5f, 4.2f), RandRange(1.2f, 2.8f));
                        const uint64_t GkEvId = RecordBallEvent(EBallEventKind::KeeperSpill, GK.Index,
                            GkPreVel, Ball.Vel, Ball.Pos, 0, 0, EKeeperContactClass::Rebound);
                        if (CurrentShotId != 0)
                            AppendShotImpact(CurrentShotId, GkEvId, GK.Index, EBallEventKind::KeeperSpill,
                                EKeeperContactClass::Rebound, GkPreVel, Ball.Vel);
						GK.ReboundWindow=2.25f;
                        ResolveSave(GK);
                        RecordTouch(GK.Index, false,Laws::Intervention::Save);
                        if (Phase!=EMatchPhase::LivePlay) return;
                        ShowBanner("PARRY!", GK.Profile.Name + " 脱手扑出!", 1.1f);
					}
				}
				GK.FacingYawRad = (TeamDir > 0.f) ? 0.f : PI_F;
				return;
			}
		}

		if(Diving){GK.Vel=GK.Vel*std::exp(-9.f*Dt); GK.Pos+=GK.Vel*Dt;return;}
        if (!HistoricalReplay())
        {
            const Vec3 Spot = Keeping::SetPosition(*this, GK, TeamDir);
            const Vec3 Gap = Spot - GK.Pos;
            const float Pace = std::min(6.2f, Gap.Len2D() * 3.4f);
            Tactics::Move(GK, Gap.Norm2D() * Pace, Dt, 1.15f);
            Tactics::Face(GK, Ball.Pos - GK.Pos, Dt);
            return;
        }
        // Historical sweeper starting depth.
		const float BallDistFromGoal = std::fabs(Ball.Pos.X - OwnGoalX);
        const bool Sweeper = GK.Profile.RoleCode == 7;
        const float Ready = Tactics::Ability(GK.Profile.GKAwareness);
        const float AdvanceX = ClampF(1.3f + .034f * BallDistFromGoal +
                                          std::max(0.f, BallDistFromGoal - 15.f) * (Sweeper ? .156f : .055f),
                                      1.45f, Sweeper ? 12.5f : 8.f);
        const float TrackY =
            ClampF(Ball.Pos.Y * (AdvanceX / std::max(4.f, BallDistFromGoal)) * (.8f + .28f * Ready),
                   -GoalHalfY * .81f, GoalHalfY * .81f);
        const Vec3 HomePos(OwnGoalX + TeamDir * AdvanceX, TrackY, 0.f);
		Vec3 DiffPos = HomePos - GK.Pos;
		const float Dist = DiffPos.Len2D();
		if (Dist > 0.15f)
		{
			GK.Vel = DiffPos.Norm2D() * std::min(Dist * 4.5f, 6.2f);
			GK.Pos += GK.Vel * Dt;
		}
		else
		{
			GK.Vel = { 0.f, 0.f, 0.f };
		}
		GK.FacingYawRad = std::atan2(Ball.Pos.Y - GK.Pos.Y, Ball.Pos.X - GK.Pos.X);
	}


}
