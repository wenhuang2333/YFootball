#pragma once

#include <cstdint>
#include <cmath>
#include <vector>
#include <string>
#include <array>
#include "SimCore/StrikeAccuracy.h"

#include "SimCore/MatchTactics.h"
#include "SimCore/MatchEvents.h"
#include "SimCore/PolicyInterface.h"
#include "SimCore/GoalNet.h"
#include "SimCore/MatchLaws.h"
#include "SimCore/Shootout27.h"

namespace YSim
{
	enum class EMatchPhase : uint8_t
	{
		KickOffWait = 0,
		LivePlay    = 1,
		GoalScored  = 2,
		SetPiece    = 3, // ThrowIn / Corner / GoalKick / FreeKick
		HalfTime    = 4,
		FullTime    = 5
	};

	enum class ERestartStage : uint8_t { None, Reaction, FadeOut, Black, FadeIn, Ready };

    struct FFieldShootout
    {
        // Keep a distinct score, eligible players, keeper warnings and kick
        // history. Nothing here contributes to the ninety / extra time stats.
        Shootout27::Series Series{};
        struct Attempt
        {
            int Player;
            Shootout27::Result Outcome;
            int PlayerId=-1; // stable across cleanup of the field actors
        };
        std::vector<Attempt> History;
        std::vector<int> Selections; // home player IDs, only until the order is confirmed
        std::array<std::array<int,11>,2> Order{};
        std::array<int,2> Warnings{};
        std::array<int,22> Cautions{}; // separate from the four periods
        uint32_t Used=0; // this cycle only, a retake consumes no place
        bool Started=false;
        int End=1, Taker=-1, Keeper=-1;
        int OriginalDirection=1, AttemptNumber=1;
        bool InProgress() const { return Started && Series.Winner<0; }
        int Round() const { return AttemptNumber; }
    };

    enum class EPeriodWhistle : uint8_t { None, DeadBall, Clearance, KeeperLong, SoftLimit, HardLimit };
    // One live referee observation. The review tools copy changes only,
    // never the entire stream into the match report.
    enum class EEndPlay : uint8_t {
        None, InPlay, OldRestart, InArea, Counter, Advantage, Flag, Penalty,
        Official, Shot, Rebound, UnsafeEnd, Reversed, RunOn, SecondBall,
        ConfirmClear, AtStop, AtClearance, AtPunt
    };
    struct FWhistleRead
    {
        EEndPlay Reason = EEndPlay::None;
        uint32_t Step = 0, Release = 0;
        int Team = -1, Receiver = -1, Age = 0;
        EPeriodWhistle Candidate = EPeriodWhistle::None;
    };
    struct FPeriodTime
    {
        // 60 Hz ticks are also the unit of loss. Never round a single delay to minutes.
        int Ticks = 0, Lost = 0, Announced = -1, Target = 0;
        // Preserve the established four-bucket sum in older match readers.
        // Assessment is an itemised part of Routine, never a fifth charge.
        int Routine = 0, Discipline = 0, Substitutions = 0, Goals = 0, Assessment = 0;
        EPeriodWhistle Whistle = EPeriodWhistle::None;
        int AttacksKept = 0;
        int ProtectedArea = 0, ProtectedCounter = 0, ProtectedPenalty = 0;
        int ExitReversal = 0, ExitCounter = 0, ExitThreat = 0;
        bool PenaltyOnly = false;
        int SoftLimitTicks = 0;
        int HardLimitTicks = 0;
        bool bHardLimitPending = false;
        int HardLimitFinishTicks = 0;
    };

	enum class EActionAnim : uint8_t
	{
		Idle = 0,
		Jog,
		Sprint,
		KickPass,
		KickShoot,
		SlideTackle,
		Header,
		GKDiveLeft,
		GKDiveRight,
		SkillDoubleTouch,
		SkillMarseilleTurn,
		SkillRainbowFlick,
		SkillStepOver,
		SkillCruyffTurn,
		Celebrate
	};

	struct FPlayerInputCmd
	{
		float MoveX = 0.f;      // World-space or camera-aligned X (-1..+1)
		float MoveY = 0.f;      // World-space or camera-aligned Y (-1..+1)
		bool bSprint = false;
		bool bPassPressed = false;
		bool bThroughPressed = false;
		bool bShootPressed = false;
		bool bLobPressed = false;
		bool bSkillPressed = false;
		bool bTacklePressed = false;
		bool bSwitchPressed = false;
		float ChargeRatio = 0.45f; // 0..1 power gauge
        bool bCharging=false;
        int ChargingAction=-1;
        bool Kick() const { return bPassPressed || bThroughPressed || bLobPressed || bShootPressed; }
        bool bWaitForOutlet = false; // level, never a latched pass input
	};

	struct FSimPlayerProfile
	{
		int32_t Id = 0;
		std::string Name;
        std::string EnglishName;
		std::string Pos = "CMF";
		int32_t OVR = 75;
		float HeightM = 1.80f;
		float WeightKg = 75.f;
        bool LeftFoot = false;
		bool bIsGK = false;
		int32_t RoleCode = 0; // 0=Bal, 1=Poacher/Runner, 2=Anchor/Def, 3=Playmaker, 4=Winger/Overlap, 5=Target/Build, 6=Destroyer, 7=SweeperGK
		float ProficiencyMul = 1.0f; // 1.00 / 0.93 / 0.85 / 0.76
		float Speed = 72.f;
		float Burst = 72.f;
		float StaminaStat = 76.f;
		float Strength = 72.f;
		float Jumping = 70.f;
		float Heading = 68.f;
		float Balance = 70.f;
		float Positioning = 70.f;
		float FootPower = 72.f;     // 脚下力量（传球速度/旋转、解围远度、射门力道）
		float Agility = 72.f;
		float Dribbling = 72.f;
		float BallControl = 72.f;
		float ShortPass = 72.f;
		float LongPass = 70.f;
		float ThroughPass = 70.f;
		float Crossing = 68.f;
		float Finishing = 68.f;
		float ShotPower = 72.f;
		float Tackling = 65.f;
		float Interception = 66.f;
		float DefAwareness = 64.f;  // 防守意识（协防补位、中前场落位回撤）
		float DefEngagement = 64.f; // 防守参与度（主动拦截、身体对抗、逼抢）
		float Vision = 72.f;
		float GKAwareness = 40.f;
		float GKCatching = 40.f;
		float GKReflexes = 40.f;
		float GKReach = 40.f;
		float GKSaving = 40.f;      // 守门员扑救（扑救成功率、抱住/解出险区、防失误）
		bool bHasDoubleTouch = false;
		bool bHasMarseilleTurn = false;
		bool bHasRainbowFlick = false;
		bool bHasLongShot = false;
		bool bHasCurveShot = false;       // 远距离弧线球
		bool bHasOutsideCurve = false;    // 外部弧线球
		bool bHasPinpointCross = false;   // 精确横传球
		bool bHasPinpointLong = false;    // 精准长传
		bool bHasPenaltySpec = false;     // 点球专家
		bool bHasGKPenalty = false;       // 守门员扑点球
		FStrikeSkills StrikeSkills;
		bool bHasHeadingSkill = false;    // 头球
        float FirstTouch = 70.f, LongShot = 65.f, Marking = 60.f, Sliding = 58.f;
        float InitialStamina = 100.f;
        FPlayerTraits Traits;
        ERoleDetail RoleDetail = ERoleDetail::Default;
        // Resolved once while the full card is available. Never used in simulation.
        std::string PortraitKey;
    };

	struct FSimBall
	{
		Vec3 Pos = { 0.f, 0.f, BallRadius };
		Vec3 Vel = { 0.f, 0.f, 0.f };
		Vec3 Spin = { 0.f, 0.f, 0.f }; // rad/s (Z = sidespin Magnus curve, Y = topspin/backspin)
		int32_t LastTouchPlayerIdx = -1;
		int32_t LastTouchTeam = -1;
		int32_t OwnerIdx = -1;         // soft touch-impulse carrier (-1 if free)
		float FreeKickGraceTimer = 0.f;
        uint32_t LandingSerial = 0;
        Vec3 LandingPos, LandingVel;
	};

    // A one-shot continuation for drills which already determined the result.
    // The solver and display consume the same state even on a slow display frame.
    struct FGoalFlight
    {
        FGoalNet Net;
        FSimBall Ball;
        int Steps=0;
        void Start(const FSimBall& AtLine,int End)
        {
            Net.Enter(End);
            Ball=AtLine;
            Steps=0;
        }
        void AdvanceTo(float Seconds,float Water=0,float Snow=0);
    };

	enum class EWhistleRole : uint8_t { None, Watch, Challenger, Fouled, Collect, Show, Retreat, Salute, Leave };

    // A player waiting for permission is still on the team sheet and
    // remains eligible for a substitution. A dismissal is never cleared here.
    struct FFieldAssessment
    {
        enum class EStage : uint8_t { None, Check, AtLine };
        EStage Stage = EStage::None;
        bool Stay = false, Restarted = false;
        int TicksLeft = 0, CounterpartStat = -1;
        Vec3 Entry{};
        bool Outside() const { return Stage==EStage::AtLine; }
        bool Checking() const { return Stage==EStage::Check; }
    };

    struct FKeeperDelivery
    {
        EHandDelivery Kind = EHandDelivery::None;
        int Receiver=-1, Frame=0;
        Vec3 Target{}, Chest{}, AtRelease{};
        float Yaw=0.f, StartYaw=0.f, ManualPower=-1.f;
        bool Returning=false, Released=false, Declined=false;
        int Marker() const { return Kind==EHandDelivery::Roll?43:34; }
        int Blend() const { return Kind==EHandDelivery::Roll?10:6; }
        bool Visible() const { return Kind!=EHandDelivery::None; }
        bool Holding() const { return Visible() && !Released; }
        bool Contact() const { return Visible() && Frame==Marker() && Released; }
    };

    struct FSimPlayer
	{
		int32_t Index = 0;       // 0..10 Home, 11..21 Away
		int32_t Team = 0;        // 0 = Home, 1 = Away
		int32_t Slot = 0;        // 0 = GK, 1..10 outfield
		FSimPlayerProfile Profile;
        std::array<float,32> FreshStats{}, AppliedStats{};
        bool HasFresh=false;
        void ApplyFatigue();

        // Anchor normalized position (for Home attacking +X)
		float AnchorNormX = 0.f;
		float AnchorNormY = 0.f;
        FTemporaryPost StandIn;
        float ShapeX() const { return StandIn.Active() ? StandIn.X / 105.f : AnchorNormX; }
        float ShapeY() const { return StandIn.Active() ? StandIn.Y / 68.f : AnchorNormY; }

		// Live physics state
		Vec3 Pos = { 0.f, 0.f, 0.f };
		Vec3 Vel = { 0.f, 0.f, 0.f };
		float FacingYawRad = 0.f; // 0 = +X, pi/2 = +Y
		float Stamina = 100.f;

		// Action & micro-animation state
		EActionAnim AnimState = EActionAnim::Idle;
		float AnimTimer = 0.f;
        float HoldTime=0, DiveLead=0, RecoverTime=0;
        FKeeperDelivery Distribution;
        bool LowSave=false, WideCross=false;
        Vec3 DiveTarget;
        float ReboundWindow=0, ScoopTime=0;
        float BraceTime=0, ShoulderSide=0, ImpactLoad=0;
        float AirLeapTimer=0, AirLeapDuration=0, AirLeapHeight=0;
        bool bAirClearPose=false;
        float JostlePhase=0;
        bool bInCornerBoxReady=false, InRestartWall=false;
        // The same authored WallJump frame sets both collision and rendering.
        int WallFrame=-1;
        float ControlDuration=1.15f;
        float GripAge() const { return std::max(0.f,ControlDuration-HoldTime); }
        float WallLift() const
        {
            if (WallFrame<18 || WallFrame>=50) return 0.f;
            const float T=(WallFrame-34.f)/16.f;
            return .35f*(1.f-T*T);
        }
        float Relaxed=0.f;
        EWhistleRole WhistleRole=EWhistleRole::None;
        unsigned SecondSaves=0, BodyContacts=0;
		// 60 Hz strike phase. Compute impulse once, release only at the supplied clip marker.
        int WindTicks=0, WindLength=0, StrikeType=0;
        unsigned StrikeSerial=0;
        // Optional, one-hit technique supplied by future skills. Auto uses the matched motion.
        EStrikeTechnique NextTechnique=EStrikeTechnique::Auto;
        FStrikeContext PendingStrike, LastStrikeContext;
        FStrikeAccuracy LastAccuracy;
        uint32_t AccuracySerial=0;
        Vec3 ExitVelocity, ExitSpin, ContactBall;
        float SettleTime = 0.f;
        float NextTap = 0.f, TapPeriod = .23f;
        float TouchCooldown = 0.f;
		float TackleCooldown = 0.f;
		float StunTimer = 0.f;
		float SkillTimer = 0.f;
        int SkillFrame=0;
        unsigned SkillTouches=0, SkillStarts=0, SkillRetained=0;
        float SkillMiss=0;
        Vec3 SkillDir,SkillContact,SkillPlant,SkillExit;
        int SkillTouchFrame=0;
        float SkillTouchYaw=0;
		uint8_t ActiveSkillType = 0;
		float StridePhase = 0.f;
		float DecisionTimer = 0.f;
		Vec3 CachedAITarget = { 0.f, 0.f, 0.f };
        ESetPieceType StrikeRestart = ESetPieceType::None;
        bool ManualStrike=false; // Only meaningful while WindTicks > 0.
        bool Clearance = false, PenaltyStrike = false;
        int32_t GoalsScored = 0;
		int32_t Assists = 0;
		int32_t StatIdx = -1;     // Index into FSimMatchWorld::PlayerStats
        FFieldAssessment Care;
        bool Unavailable() const { return bSentOff || Care.Outside(); }
		bool bSentOff = false;
	};

	enum class ETouchZone : uint8_t
	{
		GK_ZONE    = 0,
		DEF_LEFT   = 1,
		DEF_CENTER = 2,
		DEF_RIGHT  = 3,
		MID_LEFT   = 4,
		MID_CENTER = 5,
		MID_RIGHT  = 6,
		ATT_LEFT   = 7,
		ATT_CENTER = 8,
		ATT_RIGHT  = 9,
		BOX_LEFT   = 10,
		BOX_CENTER = 11,
		BOX_RIGHT  = 12,
		Count      = 13
	};

	struct FRatingTerm
	{
		std::string Key;
		float Value = 0.f;
	};

	struct FRatingBreakdown
	{
		std::string Position;
		std::string Group; // "GK", "DEFENDER", "MIDFIELDER", "ATTACKER"
		float Base = 6.2f;
		std::vector<FRatingTerm> Terms;
		float ResultMod = 0.f;
		float CardPenalty = 0.f;
		float Subtotal = 6.2f;
		bool bCapped = false;
		float Rating = 6.2f;
	};

	struct FSimTeamStats
	{
		float PossessionSec = 0.f;
		int32_t Shots = 0;
		int32_t ShotsOnTarget = 0;
		float XG = 0.f;
		int32_t Corners = 0;
		int32_t FreeKicks = 0;
		int32_t Offsides = 0;
		int32_t Fouls = 0;
		int32_t YellowCards = 0;
		int32_t RedCards = 0;
		int32_t PassesAttempted = 0;
		int32_t PassesCompleted = 0;
		int32_t Tackles = 0;
		int32_t Interceptions = 0;
		int32_t Clearances = 0; // Internal for defender rating breakdown
        // Field decisions belong to the side gaining the restart or benefit.
        // The beneficiary of an advantage can have only one final outcome.
        int32_t ThrowIns=0, GoalKicks=0, IndirectFreeKicks=0, PenaltiesWon=0, Drops=0;
        int Assessments=0, TemporaryExits=0, ClearedReturns=0;
        int32_t Advantages=0, AdvantagesPlayed=0, AdvantagesRecalled=0, DisallowedGoals=0;

		float GetPassAccuracyPct() const
		{
			if (PassesAttempted <= 0) return 0.f;
			return std::round((1000.f * static_cast<float>(PassesCompleted) / static_cast<float>(PassesAttempted))) * 0.1f;
		}
	};

	struct FSimPlayerMatchStat
	{
		int32_t PlayerId = 0;
		int32_t Team = 0;          // 0 = Home, 1 = Away
		int32_t Slot = 0;          // 0..10
		std::string Name;
        std::string EnglishName;
		std::string Pos = "CMF";
		int32_t OVR = 75;
		bool bIsGK = false;
		bool bStarted = true;
		bool bOnPitch = true;
        bool bAwaitingPermission = false;
		bool bSentOff = false;
		int32_t BenchOwnedIdx = -1;
        float StartEnergy = 100.f, EndEnergy = 100.f;
        int32_t SubInMinute = -1;
		int32_t SubOutMinute = -1;

		int32_t Minutes = 0, PlayedTicks = 0;
		int32_t Goals = 0;
		int32_t Assists = 0;
		int32_t Shots = 0;
		int32_t ShotsOnTarget = 0;
		float XG = 0.f;
		int32_t KeyPasses = 0;
		int32_t PassesAttempted = 0;
		int32_t PassesCompleted = 0;
		int32_t Tackles = 0;
		int32_t Interceptions = 0;
		int32_t Clearances = 0;    // Internal for defender rating
		int32_t Saves = 0;
		int32_t Fouls = 0;
		int32_t YellowCards = 0;
		int32_t RedCards = 0;
        int KeeperWarnings = 0;
        uint32_t PreviousFoul = 0;
        int InfractionsSinceCard = 0;
		std::array<int32_t, 13> ZoneHeat{};
		FRatingBreakdown RatingBreakdown;

		float GetPassAccuracyPct() const
		{
			if (PassesAttempted <= 0) return 0.f;
			return std::round((1000.f * static_cast<float>(PassesCompleted) / static_cast<float>(PassesAttempted))) * 0.1f;
		}
	};

	struct FSimTimelineEvent
	{
		int32_t Sequence = 0;
		int32_t TimestampMs = 0;
		int32_t Minute = 0;
		int32_t Period = 1;        // 1H, 2H, ET1, ET2
        int AddedSeconds = 0;
		std::string Type;          // GOAL, CARD, PENALTY, SHOT, HALF_TIME, FULL_TIME, SUB
		int32_t Team = -1;         // 0 home, 1 away, -1 neutral
		int32_t PlayerId = -1;
		std::string PlayerName;
		int32_t AssistPlayerId = -1;
		std::string AssistName;
		float XG = 0.f;
		std::string CardType;      // YELLOW, RED, YELLOW_RED
		int32_t Importance = 0;
		int32_t HomeScore = 0;
		int32_t AwayScore = 0;
		std::string Commentary;
	};

	struct FSimSubRequest
	{
		int32_t SlotIdx = -1;          // Home slot [0..10]
		int32_t OutPlayerId = 0;
		std::string OutName, OutEnglish;
		FSimPlayerProfile InProfile;
		float InStartStamina = 100.f;
		int32_t BenchOwnedIdx = -1;
	};

	struct FSimSubEvent
	{
        int Team = 0;
        int BenchOwnedIdx = -1, AddedSeconds = 0;
		int32_t SlotIdx = -1;
		int32_t OutPlayerId = 0;
		int32_t InPlayerId = 0;
		std::string OutName, OutEnglish;
		std::string InName, InEnglish;
		int32_t Minute = 0;
	};

	struct FSimEventBanner
	{
		std::string Title;
		std::string Subtitle;
		float RemainingSec = 0.f;
	};

	struct FDifficultyParams
	{
		float ReactionSec = 0.22f;
		float AimNoiseDeg = 4.5f;
		float DecisionTemp = 0.14f;
		float SupportSpeedMul = 0.85f;
		float PressAggression = 0.72f;
		float GKReactionSec = 0.18f;
		float SkillMoveChance = 0.12f;
	};

	enum class ECoachMove { Base, Escape, Shield, Create };
    struct FCoachSequence
    {
        int Team = -1, PressSide = 0, Wing = 0;
        float InitialXG = 0;
        bool Chance = false;
        bool Escaped = false, Advanced = false, Box = false, Lost = false;
    };
    struct FCoachState
    {
        std::array<FCoachSequence, 8> Recent{};
        int Cursor = 0, Side = 0, Trials = 0, Failures = 0, Cooldown = 0;
        int Before = 0, Samples = 0;
        float Start = 0, LastSub = -100;
        ECoachMove Move = ECoachMove::Base;
        bool Alternative = false, HasControlRead = false;
    };
    struct FCoachEvent
    {
        int Team, Side, Before, Samples, Failures, Trials;
        float Minute;
        ECoachMove Move;
        enum EResult { Start, Improved, Revise, Restore, Expired, Safety = 6 } Result;
    };

    struct FOpeningChoice
    {
        int Winner=-1, Kicking=0, HomeDirection=1;
        bool TookKick=false;
    };

    struct FSimMatchConfig
	{
		static constexpr int StandardMinutes = 10;
        int32_t RealDurationMinutes = StandardMinutes; // Alternate lengths for training / diagnostics only.
        // Changes the assistant's station, never the penalty outcome.
        bool bVideoGoalLine = true;
        bool ExtraTimeIfDraw = false;
        // Competition rules. No additional opportunity unless explicitly selected.
        int RegulationSubstitutions = 5, RegulationWindows = 3;
        bool bExtraTimeSubstitution = false;
        bool bDrawEnds = false;
        bool bOfferShootoutOrder = false;
        bool ShootoutIfDraw = false; // explicitly enabled only for a decider
		int32_t DifficultyTier = 2;      // 0..6 (Novice..Legend)
		bool bHumanControlsHome = true;  // false = full Coach-Sim AI vs AI
		uint32_t RandomSeed = 2027001;
		float HomeAttackFactor = 1.0f;
		float HomeMidfieldFactor = 1.0f;
		float HomeDefenseFactor = 1.0f;
        float AwayAttackFactor = 1.f, AwayMidfieldFactor = 1.f, AwayDefenseFactor = 1.f;
        std::array<FTeamTactics, 2> Tactics{};
        int32_t ExtraPlaySoftLimitTicks = 0;   // 0 = disabled (baseline behavior)
        int32_t ExtraPlayHardLimitTicks = 0;   // 0 = disabled (baseline behavior)
        int32_t ExtraPlayMaxFinishTicks = 0;   // 0 = default 180 ticks (3.0s) when HardLimit > 0
        bool bTraceBallEvents = false;         // Opt-in observer export (TacticalSample [144..146]); zero RNG impact
        EPolicyMode PolicyMode = EPolicyMode::Off;
        const IPolicy* Policy = nullptr;       // Read-only non-owning pointer; must outlive match
        int32_t PolicyFallbackLimit = 8;       // Consecutive hard errors before circuit-breaking to Off
        float PolicyBudgetUs = 200.f;          // Per-decision latency budget (microseconds)
        bool bTraceDecisions = false;          // Opt-in single-pass candidate trace capture; zero RNG impact
        // Isolate the pre-update action model for old replays and A/B runs.
        // Disabling the coach alone must still leave the current players active.
        bool bContextualPlay = true;
        bool bEnableTeamShapeTemplates = false; // Default false -> bit-for-bit baseline_34a0a74
        bool bTeamShapeUseGreedy = false;       // A/B toggle: false=Hungarian 10x10, true=deterministic greedy
        bool bEnableShotChainAttribution = true; // S4: preserve shot-chain scorer on GK deflection/spill
        bool bEnableKeeperSafeExit = true;       // S4: 4s near-goal loss risk + anti-loop penalty
        bool bEnableDirectFreeKick = true;        // S4: allow direct Finish() on free kicks <= 32m
        bool bEnableStructuredPenalty = true;     // S4: 5 discrete penalty target buckets + RecordDecision
        bool bEnableStructuredCorner = true;      // S4: 4 discrete corner buckets + RecordDecision
        bool bAdaptiveCoach = true;
        bool bCoachSubstitutions = true; // fixed lineups can still adapt their play
        bool bEnableAwaySubs = false;             // S4: optional dual-team / away auto-subs
        bool bEnableKeeperPolicyHead = false;     // S4: allow Policy to handle Keeper context (opt-in)
    };

	struct FSkillTrack { int First,Second,End; };
    inline constexpr FSkillTrack SkillTrack(int Id){
        // Zero-based clip samples. A02 starts at sample 82 in the right-foot sequence.
        return Id==2?FSkillTrack{18,34,45}:Id==3?FSkillTrack{19,0,32}:
               Id==4?FSkillTrack{35,0,44}:Id==5?FSkillTrack{30,0,39}:FSkillTrack{14,32,41};
    }

    class FSimMatchWorld
	{
	public:
		FSimMatchConfig Config;
#ifdef YF_TRANSITION_REVIEW
        int TransitionReview = 2; // offline paired replay only
#endif
#if defined(YF_BUILDOUT_REVIEW) || defined(YF_TRANSITION_REVIEW)
        int BuildoutReview = 4;
#else
        static constexpr int BuildoutReview = 4;
#endif
        // Older stages also need the historical ball decisions and movement.
        bool HistoricalReplay() const { return BuildoutReview < 4 || !Config.bContextualPlay; }
        // Fixed-size intentions for replays and tests. Never used as a ball constraint.
        const FTacticalState& GetTacticalState() const { return AI; }
        const FDecisionEvent* DecisionAt(unsigned Serial) const
        {
            if (!Serial || Serial > AI.DecisionSerial || AI.DecisionSerial - Serial >= AI.DecisionHistory.size())
                return nullptr;
            const auto& Event = AI.DecisionHistory[Serial % AI.DecisionHistory.size()];
            return Event.Serial == Serial ? &Event : nullptr;
        }
        const FBallEvent* BallEventAt(uint64_t Serial) const { return BallEvents.At(Serial); }
        uint64_t BallEventSerial() const { return BallEvents.HeadSerial; }
        uint64_t BallEventDroppedCount() const
        {
            return BallEvents.HeadSerial > BallEvents.Capacity()
                ? BallEvents.HeadSerial - BallEvents.Capacity() : 0;
        }
        bool CheckBallEventOverrun(uint64_t ConsumerCursor) const
        {
            return ConsumerCursor < BallEvents.HeadSerial &&
                (BallEvents.HeadSerial - ConsumerCursor) > BallEvents.Capacity();
        }
        void AcknowledgeBallEvents(uint64_t UpToSerial);
        const FShotChain* ShotChainAt(uint32_t ShotId) const { return ShotChains.At(ShotId); }
        uint32_t ActiveShotId() const { return CurrentShotId; }
        uint32_t AnomalyMask() const { return AnomalyFlags; }
        const FAnomalyRecord* AnomalyAt(uint64_t Serial) const { return Anomalies.At(Serial); }
        uint64_t AnomalySerial() const { return Anomalies.HeadSerial; }
        uint32_t WorldStep() const { return WorldStepCounter; }
        const char* WhistleReasonName(EPeriodWhistle W) const;
        const FDecisionTrace* DecisionTraceAt(uint64_t Serial) const { return DecisionTraces.At(Serial); }
        uint64_t DecisionTraceSerial() const { return DecisionTraces.HeadSerial; }
        EPolicyMode EffectivePolicyMode() const { return ActivePolicyMode; }
        bool IsPolicyCircuitBroken() const { return PolicyCircuitBroken; }
        uint32_t PolicyFallbacks() const { return PolicyFallbackTotal; }
        FObservationV1 BuildObservationV1(const FSimPlayer& Actor, EDecisionContext Context,
            ESetPieceType Restart, float NearestOppDist, float Pressure, bool bMirrorY = false) const;
        int32_t LastGoalCreditedScorer() const { return LastGoalCreditedScorerIdx; }
        bool LastGoalWasOwnGoal() const { return bLastGoalOwnGoal; }
        bool LastGoalWasKeeperDeflection() const { return bLastGoalKeeperDeflection; }
        int32_t KeeperPassStreak(int32_t Team) const { return (Team == 0 || Team == 1) ? KeeperSafePassStreak[Team] : 0; }
        EMatchPhase Phase = EMatchPhase::KickOffWait;
		ESetPieceType SetPieceType = ESetPieceType::KickOff;
		int32_t SetPieceTeam = 0;
		Vec3 SetPieceSpot = { 0.f, 0.f, BallRadius };
		float PhaseTimer = 1.2f;

		// Match clock & score
		int32_t Half = 1;
        float MatchMinutes = 0.f; // Regulation value, also used by weather and statistics.
        float TimeScaleMatchMinPerSec = .15f;
        std::array<FPeriodTime,4> Periods{};
        float ElapsedMinutes() const
        {
            // The scoreboard supplies regulation time, including a resumed
            // clock. Add only time actually played beyond each period.
            int Added=0;
            for (int I=0; I<Half; ++I)
                Added+=std::max(0,Periods[I].Ticks-(I<2?45:15)*TicksPerMinute());
            return MatchMinutes+float(Added)/TicksPerMinute();
        }
        int EventMinute() const
        {
            return std::min(PeriodEnd(),PeriodStart()+std::max(1,(Clock().Ticks+TicksPerMinute()-1)/TicksPerMinute()));
        }
        int EventAdded() const
        {
            const int Extra=Clock().Ticks-(PeriodEnd()-PeriodStart())*TicksPerMinute();
            return Extra>0 ? (Extra*60+TicksPerMinute()-1)/TicksPerMinute() : 0;
        }
        std::string EventLabel() const
        {
            const int Added=EventAdded();
            return std::to_string(EventMinute())+(Added>0?"+"+std::to_string((Added+59)/60):"")+"'";
        }
        int PeriodStart() const { return Half <= 2 ? (Half-1)*45 : 90+(Half-3)*15; }
        int PeriodEnd() const { return PeriodStart()+(Half<=2 ? 45 : 15); }
        const FPeriodTime& Clock() const { return Periods[Half-1]; }
        bool IsClockRunning() const { return ClockRunning; }
        int InputOwner() const
        {
            return Phase==EMatchPhase::KickOffWait && Ball.OwnerIdx<0 ? KickOffTaker(SetPieceTeam) : Ball.OwnerIdx;
        }
        struct FPreparedHeader
        {
            int Owner=-1, Source=-1, Age=0;
            FPlayerInputCmd Cmd;
            float Timing(int I) const { return I>=0 && Owner==I?std::min(.20f,.006f*Age):0.f; }
        } HeaderInput;
        int ChargeTarget() const;
        void ReadHeader(const FPlayerInputCmd& Cmd);
        void Forfeit();
        bool Forfeited=false;
        bool ControlsPlayer() const { return HeaderInput.Owner>=0 || Config.bHumanControlsHome || OverrideTicks>0 || QueuedOwner>=0; }
        // A restart belongs to one taker. Only a release for that taker may
        // start the run-up. Once the foot is swinging the action is committed.
        bool AwaitingRestartInput() const
        {
            if (!ControlsPlayer() || SetPieceTeam!=0 || SetPieceType==ESetPieceType::DroppedBall ||
                (Phase!=EMatchPhase::KickOffWait && Phase!=EMatchPhase::SetPiece) ||
                (RestartStage!=ERestartStage::None && RestartStage!=ERestartStage::Ready)) return false;
            const int I=InputOwner();
            return I>=0 && I<11 && !Players[I].WindTicks && QueuedOwner!=I;
        }
        bool CanWaitForOutlet(bool Preview=false) const
        {
            if ((!Preview && !ControlsPlayer()) || Ball.OwnerIdx<0 || Ball.OwnerIdx>=11 ||
                Shootout.Started || Ref.Abandoned) return false;
            const auto& Taker=Players[Ball.OwnerIdx];
            if (Taker.WindTicks || Taker.Unavailable() || Taker.Distribution.Holding()) return false;
            if (Phase==EMatchPhase::LivePlay) return Taker.Profile.bIsGK && Taker.HoldTime>0.f;
            return Phase==EMatchPhase::SetPiece && SetPieceTeam==0 &&
                RestartStage==ERestartStage::Ready && QueuedOwner<0 &&
                (SetPieceType==ESetPieceType::ThrowIn || SetPieceType==ESetPieceType::GoalKick);
        }
        int TicksPerMinute() const;
        int AddedSeconds() const;
        int PeriodSeconds(int Index) const
        {
            if (Index<0 || Index>=Half || Index>=int(Periods.size())) return 0;
            return int((int64_t(Periods[Index].Ticks)*60)/TicksPerMinute());
        }
        int IntervalTicks = 0;
        bool ResumeRequested = false;
        ERestartStage RestartStage = ERestartStage::None;
        int RestartTicks = 0, RestartSerial = 0;
        float Blackout() const;
        bool Reacting() const { return RestartStage==ERestartStage::Reaction || RestartStage==ERestartStage::FadeOut; }
        Laws::Referee Ref;
        FWhistleRead WhistleRead;
        FFieldShootout Shootout;
        std::array<int,11> ShootoutQueue(int Team,bool IncludeSelected=true) const;
        bool SelectShootoutTaker(int PlayerId);
        bool ShootoutDue() const
        {
            return Half==4 && Config.ShootoutIfDraw && !Shootout.Started && !Ref.Abandoned &&
                HomeGoals==AwayGoals && Clock().Whistle!=EPeriodWhistle::None;
        }
        static constexpr int SubWindows = 3;
        bool ExtraSubActive() const;
        int SubstitutionLimit() const;
        int WindowLimit() const;
        bool WindowAvailable(int Team) const;
        bool ShowingDismissal(int Index) const
        {
            return (Ref.SentThisStop & (1<<Index)) != 0 && (Reacting() ||
                Phase==EMatchPhase::FullTime || Phase==EMatchPhase::HalfTime);
        }
        int PenaltyViewTicks = 0;
        int32_t HomeGoals = 0;
		int32_t AwayGoals = 0;
		int32_t HomeShots = 0;
		int32_t AwayShots = 0;
		int32_t HomePasses = 0;
		int32_t AwayPasses = 0;
		float HomePossessionSec = 0.f;
		float AwayPossessionSec = 0.f;
        float UnsettledSec = 0.f;         // live time neither side has secured
        int32_t HomeAttackDir = 1;
        std::array<FOpeningChoice,2> Openings{}; // Regulation and extra time only.
        int PeriodKicker(int Index) const { return Openings[Index/2].Kicking ^ (Index&1); }
        int PeriodDirection(int Index) const { return Openings[Index/2].HomeDirection * ((Index&1)?-1:1); }
        bool bAutoResumeHalfTime = false; // Wait for the coach unless automatic continuation was requested.
        bool bIsPenaltyKick = false;

		// Full statistics & events (aligned with 赛后结算统计口径说明.md)
		static constexpr int32_t MaxSubstitutions = 5;
		std::array<FSimTeamStats, 2> TeamStats{};
		std::vector<FSimPlayerMatchStat> PlayerStats;
		std::vector<FSimTimelineEvent> Timeline;
		std::array<FCoachState, 2> Coaches{};
        FCoachSequence CoachSequence{};
        std::vector<FCoachEvent> CoachHistory;
        bool CoachActive(int Team) const
        {
            return Config.bAdaptiveCoach && BuildoutReview >= 4 && (Team != 0 || !Config.bHumanControlsHome);
        }
        int32_t HomeSubsUsed = 0;
		std::vector<FSimSubRequest> PendingHomeSubs;
		std::vector<int32_t> SubbedOutPlayerIds;
		std::vector<FSimSubEvent> CompletedSubEvents; // Consumed by MatchManager for 3s top-center banner
		std::array<int32_t, 2> TeamSubsUsed{};
		std::vector<FSimSubRequest> PendingAwaySubs;
		std::vector<int32_t> AwaySubbedOutIds;
		struct FReserve
        {
            int Slot, Owned;
            std::string Natural;
            FSimPlayerProfile Profile;
        };
        std::array<std::vector<FReserve>,2> Reserves;
        int RecommendSub(int Team, float Threshold = -1.f) const;
        int CoachStoppage();

		int32_t HumanControlledIdx = 9; // index in [0..10]
		FSimBall Ball;
        FGoalNet GoalNet;
        float Water=0, LooseSnow=0;
        void SetSurface(float Wet,float Snow){ Water=Wet; LooseSnow=Snow; }
		std::array<FSimPlayer, 22> Players;
		FSimEventBanner Banner;
		std::vector<std::string> EventLog;

		void Initialize(
			const FSimMatchConfig& InConfig,
			const std::vector<FSimPlayerProfile>& HomeXI,
			const std::vector<FSimPlayerProfile>& AwayXI,
			const std::vector<std::pair<float, float>>& HomeAnchors,
			const std::vector<std::pair<float, float>>& AwayAnchors);

		void Step(float Dt, const FPlayerInputCmd& HumanCmd);
        // Controller charges must not survive a whistle, pause or a mode change
        // even if the same squad slot is selected on both sides of the cut.
        uint32_t InputEpoch=0;
        void DiscardBufferedInput()
        {
            ++InputEpoch;
            LatchedInput={}; OverrideTicks=QueuedTicks=MoveTicks=0;
            QueuedOwner=MoveOwner=-1; LastStick={}; HeaderInput={};
        }
        // Called only once the field is gone. The score, timed periods, roster
        // statistics, goals, shootout results and textual report remain readable.
        void ReleasePlaybackData();
#if defined(WITH_EDITOR) && WITH_EDITOR
        friend struct FOfficialReview;
        void ReviewDecision(ESetPieceType Type,int Team,const Vec3& Spot,bool Penalty) { AwardSetPiece(Type, Team, Spot, Penalty); }
        void ReviewPeriodEnd()
        {
            auto& C=Periods[Half-1];
            const int T=TicksPerMinute();
            C.Announced=(C.Lost+T-1)/T;
            C.Target=C.Announced*T;
            C.Ticks=(PeriodEnd()-PeriodStart())*T+C.Target;
            MatchMinutes=float(PeriodEnd());
            ClockRunning=true;
            AwardSetPiece(ESetPieceType::GoalKick,0,{-47.f*HomeAttackDir,0,BallRadius});
            CheckPeriodWhistle();
        }
#endif
        void ResolveContact(FSimPlayer& A,FSimPlayer& B);
        void ExecuteSkillMove(FSimPlayer& P, uint8_t SkillId, const Vec3& DesiredDir);
        void AdvanceSkill(FSimPlayer& P);
		void SetDifficulty(int32_t Tier0To6);
		void SetHumanControl(bool bEnabled);
		void ResumeSecondHalf();
		void UpdateHomeAnchors(const std::vector<std::pair<float, float>>& HomeAnchors, const std::vector<std::string>& HomeSlotPos);
		float GetHomePossessionPct() const;
		float GetAwayPossessionPct() const;
		bool IsDeadBallForSub() const;
		bool HasPendingSubs() const { return !PendingHomeSubs.empty(); }
		bool IsSlotQueuedForSub(int32_t SlotIdx) const;
		bool IsPlayerSubbedOut(int32_t PlayerId) const;
		bool IsBenchPlayerQueued(int32_t PlayerId) const;
		bool QueueHomeSubstitution(int32_t SlotIdx, const FSimPlayerProfile& InProfile, float InStamina, int32_t BenchOwnedIdx, std::string& OutError);
		bool CancelHomeSubstitution(int32_t SlotIdx);
		int32_t ApplyPendingHomeSubs();
		void SetAwayBench(const std::vector<FSimPlayerProfile>& Bench, const std::vector<float>& StartStamina = {});
		bool QueueTeamSubstitution(int32_t Team, int32_t SlotIdx, const FSimPlayerProfile& InProfile, float InStamina, int32_t BenchOwnedIdx, std::string& OutError);
		bool CancelTeamSubstitution(int32_t Team, int32_t SlotIdx);
		int32_t ApplyPendingTeamSubs(int32_t Team);
		int32_t QueueAutoAwaySubs(float StaminaThreshold = 45.f);
		void RecomputeRatingsAndMVP(int32_t& OutGlobalMVPPlayerId, int32_t& OutHomeMVPPlayerId, int32_t* GlobalEntry=nullptr, int32_t* HomeEntry=nullptr);
		static FDifficultyParams GetDifficultyParams(int32_t Tier0To6);

	private:
		struct FActivePassState
		{
			bool bActive = false;
			int32_t PasserIdx = -1;
			int32_t PasserStatIdx = -1;
			int32_t Team = -1;
			bool bIsClearance = false;
            EPeriodWhistle Exit = EPeriodWhistle::None;
            uint32_t ExitStep = 0, ThreatStep = 0;
            bool Watching = false;
			float TimestampMin = -10.f;
		};

		struct FPendingShotState
		{
			bool bActive = false;
			int32_t ShooterIdx = -1;
			int32_t ShooterStatIdx = -1;
			int32_t Team = -1;
			float XG = 0.f;
			bool bHitTarget = false;
			float TimerSec = 0.f;
            float KeeperReadSec = 0.f;
            float PenaltyLean = 0.f, CommitSec = 0.f;
            uint32_t ShotId = 0;
		};

		TRingBuffer<FBallEvent, 256> BallEvents{};
		TRingBuffer<FShotChain, 16> ShotChains{};
		TRingBuffer<FAnomalyRecord, 64> Anomalies{};
		TRingBuffer<FDecisionTrace, 64> DecisionTraces{};
		FDecisionTrace PendingDecisionTrace{};
		bool bHasPendingDecisionTrace = false;
		EPolicyMode ActivePolicyMode = EPolicyMode::Off;
		int32_t PolicyFallbackStreak = 0;
		uint32_t PolicyFallbackTotal = 0;
		bool PolicyCircuitBroken = false;
		std::array<int32_t, 2> KeeperSafePassStreak{};
		int32_t LastGoalCreditedScorerIdx = -1;
		bool bLastGoalOwnGoal = false;
		bool bLastGoalKeeperDeflection = false;
		FBallChoice FinalizeDecisionCollector(const FSimPlayer& Actor, EDecisionContext Context,
			ESetPieceType Restart, FDecisionCollector& Collector, const FBallChoice& LegacySelected,
			uint32_t LegacyHintId, uint32_t RngBefore, uint32_t RngAfter,
			float NearestOppDist, float Pressure);
		uint32_t WorldStepCounter = 0;
		uint32_t CurrentShotId = 0;
		uint64_t LastBallEventId = 0;
		uint64_t BallEventAckCursor = 0;
		bool bBallEventConsumerActive = false;
		bool bOverrunFlagged = false;
		uint32_t AnomalyFlags = 0;
		uint8_t ExtraPlayRunawayHalfMask = 0;
		int32_t StaticBallTicks = 0;
		std::array<uint32_t, 3> RecentShotSteps{};
		uint8_t RecentShotCount = 0;
		int32_t BackPassTeam = -1;
		int32_t BackPassStreak = 0;
		float BackPassAnchorX = 0.f;
		bool bBackPassFlagged = false;
		int32_t KeeperDistTeam = -1;
		uint32_t KeeperDistStep = 0;
		uint64_t KeeperDistEventId = 0;
		bool bKeeperDistFlagged = false;
		uint64_t RecordBallEvent(EBallEventKind Kind, int32_t Actor, const Vec3& PreVel, const Vec3& PostVel,
			const Vec3& Pos, uint64_t CauseId = 0, uint32_t ShotId = 0,
			EKeeperContactClass KeeperClass = EKeeperContactClass::None);
		void AppendShotImpact(uint32_t ShotId, uint64_t EventId, int32_t Actor, EBallEventKind Kind,
			EKeeperContactClass KeeperClass, const Vec3& PreVel, const Vec3& PostVel);
		void CloseActiveShotChain();
		void RecordAnomaly(EAnomalyFlags Flag, uint64_t TriggerEventId, uint32_t ShotId, int32_t Detail);

		uint32_t RngState = 2027001;
		float Accumulator = 0.f;
        void TakeOverPossession();
        FPlayerInputCmd LatchedInput, QueuedKick;
        int OverrideTicks=0,QueuedOwner=-1,QueuedTicks=0,MoveTicks=0,MoveOwner=-1;
        Vec3 LastStick{};
        void ReadControls(const FPlayerInputCmd& Cmd);
        int HandTarget(const FSimPlayer& P,const Vec3& Aim,float Power,bool Touchline) const;
        int32_t PrevPasserIdx = -1;
        int32_t PassRecipient = -1;
        bool HasFinalPass(const FSimPlayer& Receiver) const;
		int32_t PrevPasserStatIdx = -1;
		float PrevPassTimestamp = -10.f;
		int32_t LastWholeMinute = 0;
        int DeadTicks = 0, AllowanceTicks = 0, SubDelay = 0;
        bool ClockRunning = false, WaitingPenalty = false;
        void AdvanceClock();
        void RequestAssessment(int Player,bool Exempt);
        void AssessChallenge(const Laws::Incident& F);
        void CheckImpact(const FSimPlayer& A,const FSimPlayer& B,float Closing);
        void ExitForAssessment();
        void CheckPermission(bool AtBreak=false);
        void AllowReturn(FSimPlayer& P,bool AtBreak,bool PairedSub=false);
        void CancelAssessment(FSimPlayer& P);
        int AssessmentTicks = 0, AtLineCount = 0;
        int PenaltyCandidate(int Team) const;
        bool ProtectedRestart = false;
        void PrepareCornerSupport(int Taker);
        void PrepareFreeKick(int Taker);
        void PrepareTouchline(int Taker);
        void MoveThrowOffers(float Dt);
        void SearchForOutlet(float Dt);
        void PrepareGoalKick(int Taker);
        void ChooseCorner(FSimPlayer& Taker);
        void ChoosePenalty(FSimPlayer& Taker);
        FBallChoice DirectAttempt(const FSimPlayer& Taker, float Dir, FDecisionCollector& Choices,
                                  uint32_t& CandidateId) const;
        bool IsBreakaway(int Team) const;
        bool ActiveCounter(int Team) const;
        bool StoppageChecked = false;
        int ExtendedKeeper = -1;
        void CheckSupportFoot(const FSimPlayer& Taker, const Vec3& Velocity);
        void CheckPeriodWhistle();
        void ClosePeriod();
        void StartPeriod();
        void AwardSetPiece(ESetPieceType Type,int Team,const Vec3& Spot,bool Penalty=false,
                           Laws::Reason Reason=Laws::Reason::None);
        float Attack(int Team) const { return Team ? -float(HomeAttackDir) : float(HomeAttackDir); }
        void LogDecision(const Laws::Incident& F,Laws::Call Call);
        void Incident(Laws::Incident F,bool Offer=true);
        void Penalise(const Laws::Incident& F,bool Recall=false);
        void Discipline(const Laws::Incident& F,bool Benefit,bool Goal=false);
        void FlushCards(int GoalFor=-1);
        void OfferBenefit(const Laws::Incident& F);
        void ClearBenefit(Laws::BenefitEnd How,int GoalFor=-1);
        int CardsDue(int Player) const;
        bool CheckDismissal(int Player);
        void AssessBenefit();
        void CompleteDismissals();
        void WindowUsed(int Team);
        void DecideOpening(int Index);
        std::string OpeningLabel() const;
        bool ReviewObstruction(FSimPlayer& A,FSimPlayer& B,bool Contact);
        void ReviewCharge(const FSimPlayer& A,const FSimPlayer& B,float Closing,Vec3 Normal);
        void CaptureLine(const FSimPlayer& P,bool Exempt=false,Laws::Intervention Touch=Laws::Intervention::Control);
        Laws::Intervention ReadIntervention(const FSimPlayer& P, Vec3 Incoming, bool Aerial, bool Attempt) const;
        bool AvoidOffside(int Index) const
        {
            return (OffsideMask & Ref.Lines[Players[Index].Team].PullOut & (1u<<Index))!=0;
        }
        bool Involvement(int Index,Laws::Reason Why,int Affected=-1);
        bool DelayFlag(const FSimPlayer& P,bool FinishingHeader=false);
        bool ResolveFlag(bool Crossed=false);
        bool CallOffside(int Index,Laws::Reason Why,Vec3 At,uint32_t Step,bool Cancelled);
        bool Screened();
        void TrackDelivery(const FSimPlayer& P,ESetPieceType Kind,bool Penalty);
        bool CheckTouch(const FSimPlayer& P,bool Controlled=true,
                        Laws::Intervention Play=Laws::Intervention::None);
        bool CheckHands(const FSimPlayer& P);
        bool CheckRelease();
        bool PenaltyStrikeFault(const FSimPlayer& Taker);
        bool CheckHighBoot(const FSimPlayer& Taker);
        void KeeperControl(FSimPlayer& Keeper);
        bool PrepareHandDelivery(FSimPlayer& Keeper,const FBallChoice& Choice);
        void AdvanceHandDelivery(FSimPlayer& Keeper,float Noise);
        void SecondTouch(const FSimPlayer& Taker);
        void UndoPenaltyShot();
        bool CheckKeeperTime();
        bool ReviewGoal(int ScoringTeam);
        bool CheckPenalty(int Index,bool Save=false,bool Goal=false,
                          Laws::Intervention Play=Laws::Intervention::Control);
        bool RestartDelay();
        void DropBall();
        void SetupDrop();
        void ResetOfficials();
        void MoveOfficials(float Dt);
        void StartShootout();
        void PrepareShootoutKick();
        void ShootoutSanction(int Offender,Laws::Reason Why);
        void PlacePenalty(FSimPlayer& Taker);
        void StepShootoutBall(float Dt);
        void EndShootoutKick(Shootout27::Result Outcome);
        void ShootoutRelease(const FSimPlayer& Taker,const Vec3& Velocity);
        void SignalRestart();
        bool FieldContacts(Vec3 From);
        bool CheckOfficialContact(int Team,bool AttackStarts=false);
        void SetFlag(int Side,Laws::Signal Flag,Vec3 Target,int Ticks=136);
        void StartReaction();
        bool StepTransition(float Dt);
        void ArrangeRestart(int Taker);
        Vec3 RunStart,RunPlant;
        struct FDeadBallRun {
            Vec3 Start{}, Delta{};
            float Lead=0, Pace=0;
            int Mark=-1;
        };
        std::array<FDeadBallRun,22> RestartRuns{};
        void DesignRuns(int Taker);
        void StepRestartRuns(float Dt);
        void StepRunUp(FSimPlayer& P,float Dt);
        void AdvanceStrike(FSimPlayer& P,float Dt);
        void FinishRestart();
        void PreparePenaltyLine(float Dt,float Remaining);
        void WaitForEntry(float Dt);
        void ReleaseThrow(FSimPlayer& P);
		int32_t NextEventSeq = 1;
		FActivePassState ActivePass;
        // Independent of pass completion. A deflection or a save does not
        // reset the attacking side's eligibility for the rebound.
        uint32_t OffsideMask = 0;
        FTacticalState AI;
        void ObserveCoach();
        void ReviewSequence(int Team, const FCoachSequence& Sequence);
        void ApplyCoach(int Team, FTeamPlan& Plan) const;
        void RecordDecision(int Actor, const FBallChoice& Proposed, EDecisionContext Context);
        void ResetPlay();
        void PlanTeams(float Dt);
        void AssignShape(int Team);
        void ApplyTeamShapeTemplates(int Team);
        FControlRead ReadControl() const;
        void ForecastClaims(FControlRead& Read) const;
        void ReadLastStride(FControlRead& Read) const;
        void AssignContest(int Team);
        void ScanReception(int Team);
        void CountControl(float Dt);
        void MoveToTask(FSimPlayer& P, float Dt, const FDifficultyParams& Diff);
        FBallChoice ReadPlay(const FSimPlayer& P, const FDifficultyParams& Diff,
                             ESetPieceType Restart = ESetPieceType::None);
        void DeliverChoice(FSimPlayer& P, const FBallChoice& Choice, float NoiseDeg,
                           ESetPieceType Restart = ESetPieceType::None);
        void BeginReception(FSimPlayer& P, bool Expected);
        void PlanRestart(FSimPlayer& P, ESetPieceType Restart);
        int KickOffTaker(int Team) const;
        float OffsideLine(int Team) const;
        FPendingShotState PendingShot;

		float Rand01();
		float RandRange(float Lo, float Hi);
		void FixedTick(float Dt, const FPlayerInputCmd& HumanCmd);
		void SetupKickOff(int32_t KickOffTeam);
		void SetupSetPiece(ESetPieceType Type, int32_t Team, const Vec3& Spot, bool bPenalty = false);
		void StepBall120Hz(float FullDt);
		void HandleBallBoundariesAndGoals();
		void StepAllPlayers(float Dt, const FPlayerInputCmd& HumanCmd);
		void UpdateHumanPlayer(FSimPlayer& P, float Dt, const FPlayerInputCmd& Cmd);
		void UpdateAIPlayer(FSimPlayer& P, float Dt, const FDifficultyParams& Diff);
		void UpdateGoalkeeperAI(FSimPlayer& GK, float Dt, const FDifficultyParams& Diff, bool Wait=false, const FPlayerInputCmd& Cmd={});
        void ExecutePass(FSimPlayer& P, const Vec3& AimDir, bool bThrough, bool bLob, float Power, float NoiseDeg,
                         ESetPieceType Restart = ESetPieceType::None, const FBallChoice* Intent = nullptr);
        void ExecuteShot(FSimPlayer& P, const Vec3& AimDir, float Power, float NoiseDeg,
                         bool RestartPenalty = false, const FBallChoice* Intent = nullptr);

        void ExecuteTackle(FSimPlayer& P, bool bSlide);
		void ApplyTouchImpulseDribble(FSimPlayer& P, const Vec3& MoveDir, bool bSprint, float Dt);
		void AutoSwitchHumanPlayer(bool bForceManual);
		int32_t FindBestPassTarget(const FSimPlayer& P, const Vec3& PreferDir, bool bThrough, float& OutScore, float Power=.45f, bool Lob=false) const;
		void ShowBanner(const std::string& Title, const std::string& Sub, float Duration = 2.6f);

		// Stats / event / rating helpers
		int32_t CreatePlayerStatEntry(const FSimPlayer& P, bool bStarted);
		int32_t ComputeAttackZone(const Vec3& Pos, int32_t Team) const;
		float ComputeShotXG(const Vec3& FromPos, int32_t Team, bool bPenalty, bool Header = false) const;
        bool BlockShot();
        bool CollectLowBall();
        void ResolveSave(const FSimPlayer& Player);
        bool DoesShotHitTarget(const Vec3& FromPos, const Vec3& ShotVel, int32_t AttackDir) const;

        void RecordTouch(int32_t PlayerIdx, bool Controlled = true,
                         Laws::Intervention Touch = Laws::Intervention::None);
        void OnPassReleased(FSimPlayer& P, const Vec3& ReleaseVel, bool bIsClearance,
                            ESetPieceType Restart = ESetPieceType::None);
        void OnShotReleased(FSimPlayer& P, const Vec3& ReleaseVel, bool bIsPenalty);
        void ReadShot(const FSimPlayer& P, bool bIsPenalty = false);
		void IssueCard(FSimPlayer& P, bool bDirectRed);
		void RecordTimelineEvent(const std::string& Type, int32_t Team, int32_t PlayerId, const std::string& PlayerName,
			int32_t AssistPlayerId, const std::string& AssistName, float XG, const std::string& CardType, int32_t Importance, const std::string& Commentary);
		FRatingBreakdown ComputePlayerRatingV2(const FSimPlayerMatchStat& S, int32_t OwnGoals, int32_t OppGoals) const;
	};
}
