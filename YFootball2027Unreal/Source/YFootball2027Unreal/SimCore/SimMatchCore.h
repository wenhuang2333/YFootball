#pragma once

#include <cstdint>
#include <cmath>
#include <vector>
#include <string>
#include <array>
#include "SimCore/StrikeAccuracy.h"

#include "SimCore/MatchTactics.h"
#include "SimCore/GoalNet.h"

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

    enum class EPeriodWhistle : uint8_t { None, DeadBall, Clearance, KeeperLong };
    struct FPeriodTime
    {
        // 60 Hz ticks are also the unit of loss. Never round a single delay to minutes.
        int Ticks = 0, Lost = 0, Announced = -1, Target = 0;
        int Routine = 0, Discipline = 0, Substitutions = 0, Goals = 0;
        EPeriodWhistle Whistle = EPeriodWhistle::None;
        int AttacksKept = 0;
    };

    enum class ESetPieceType : uint8_t
	{
		None = 0,
		KickOff,
		ThrowIn,
		CornerKick,
		GoalKick,
		FreeKick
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
	};

	struct FSimPlayerProfile
	{
		int32_t Id = 0;
		std::string Name;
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

	struct FSimPlayer
	{
		int32_t Index = 0;       // 0..10 Home, 11..21 Away
		int32_t Team = 0;        // 0 = Home, 1 = Away
		int32_t Slot = 0;        // 0 = GK, 1..10 outfield
		FSimPlayerProfile Profile;

		// Anchor normalized position (for Home attacking +X)
		float AnchorNormX = 0.f;
		float AnchorNormY = 0.f;

		// Live physics state
		Vec3 Pos = { 0.f, 0.f, 0.f };
		Vec3 Vel = { 0.f, 0.f, 0.f };
		float FacingYawRad = 0.f; // 0 = +X, pi/2 = +Y
		float Stamina = 100.f;

		// Action & micro-animation state
		EActionAnim AnimState = EActionAnim::Idle;
		float AnimTimer = 0.f;
        float HoldTime=0, DiveLead=0, RecoverTime=0;
        bool LowSave=false, WideCross=false;
        Vec3 DiveTarget;
        float ReboundWindow=0, ScoopTime=0;
        float BraceTime=0, ShoulderSide=0, ImpactLoad=0;
        float AirLeapTimer=0, AirLeapDuration=0, AirLeapHeight=0;
        bool bAirClearPose=false;
        float JostlePhase=0;
        bool bInCornerBoxReady=false, InRestartWall=false;
        float Relaxed=0.f;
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
        bool Clearance = false, PenaltyStrike = false;
        int32_t GoalsScored = 0;
		int32_t Assists = 0;
		int32_t StatIdx = -1;     // Index into FSimMatchWorld::PlayerStats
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
		std::string Pos = "CMF";
		int32_t OVR = 75;
		bool bIsGK = false;
		bool bStarted = true;
		bool bOnPitch = true;
		bool bSentOff = false;
		int32_t SubInMinute = -1;
		int32_t SubOutMinute = -1;

		int32_t Minutes = 0;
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
		std::string OutName;
		FSimPlayerProfile InProfile;
		float InStartStamina = 100.f;
		int32_t BenchOwnedIdx = -1;
	};

	struct FSimSubEvent
	{
        int BenchOwnedIdx = -1, AddedSeconds = 0;
		int32_t SlotIdx = -1;
		int32_t OutPlayerId = 0;
		int32_t InPlayerId = 0;
		std::string OutName;
		std::string InName;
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

	struct FSimMatchConfig
	{
		static constexpr int StandardMinutes = 10;
        int32_t RealDurationMinutes = StandardMinutes; // Alternate lengths for training / diagnostics only.
        bool ExtraTimeIfDraw = false;
		int32_t DifficultyTier = 2;      // 0..6 (Novice..Legend)
		bool bHumanControlsHome = true;  // false = full Coach-Sim AI vs AI
		uint32_t RandomSeed = 2027001;
		float HomeAttackFactor = 1.0f;
		float HomeMidfieldFactor = 1.0f;
		float HomeDefenseFactor = 1.0f;
        float AwayAttackFactor = 1.f, AwayMidfieldFactor = 1.f, AwayDefenseFactor = 1.f;
        std::array<FTeamTactics, 2> Tactics{};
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
        // Fixed-size intentions for replays and tests. Never used as a ball constraint.
        const FTacticalState& GetTacticalState() const { return AI; }
        const FDecisionEvent* DecisionAt(unsigned Serial) const
        {
            if (!Serial || Serial > AI.DecisionSerial || AI.DecisionSerial - Serial >= AI.DecisionHistory.size())
                return nullptr;
            const auto& Event = AI.DecisionHistory[Serial % AI.DecisionHistory.size()];
            return Event.Serial == Serial ? &Event : nullptr;
        }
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
        int PeriodStart() const { return Half <= 2 ? (Half-1)*45 : 90+(Half-3)*15; }
        int PeriodEnd() const { return PeriodStart()+(Half<=2 ? 45 : 15); }
        const FPeriodTime& Clock() const { return Periods[Half-1]; }
        bool IsClockRunning() const { return ClockRunning; }
        int AddedSeconds() const;
        int IntervalTicks = 0;
        bool ResumeRequested = false;
        ERestartStage RestartStage = ERestartStage::None;
        int RestartTicks = 0, RestartSerial = 0;
        float Blackout() const;
        bool Reacting() const { return RestartStage==ERestartStage::Reaction || RestartStage==ERestartStage::FadeOut; }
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
        int32_t HomeAttackDir = 1;        // +1 in 1st half, -1 in 2nd half
        bool bAutoResumeHalfTime = false; // Wait for the coach unless automatic continuation was requested.
        bool bIsPenaltyKick = false;

		// Full statistics & events (aligned with 赛后结算统计口径说明.md)
		static constexpr int32_t MaxSubstitutions = 5;
		std::array<FSimTeamStats, 2> TeamStats{};
		std::vector<FSimPlayerMatchStat> PlayerStats;
		std::vector<FSimTimelineEvent> Timeline;
		int32_t HomeSubsUsed = 0;
		std::vector<FSimSubRequest> PendingHomeSubs;
		std::vector<int32_t> SubbedOutPlayerIds;
		std::vector<FSimSubEvent> CompletedSubEvents; // Consumed by MatchManager for 3s top-center banner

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
#if defined(WITH_EDITOR) && WITH_EDITOR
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
		void RecomputeRatingsAndMVP(int32_t& OutGlobalMVPPlayerId, int32_t& OutHomeMVPPlayerId);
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
		};

		uint32_t RngState = 2027001;
		float Accumulator = 0.f;
        FPlayerInputCmd LatchedInput;
        int32_t PrevPasserIdx = -1;
		int32_t PrevPasserStatIdx = -1;
		float PrevPassTimestamp = -10.f;
		int32_t LastWholeMinute = 0;
        int DeadTicks = 0, AllowanceTicks = 0, SubDelay = 0;
        bool ClockRunning = false, WaitingPenalty = false;
        int TicksPerMinute() const;
        void AdvanceClock();
        bool ProtectedRestart = false;
        bool IsBreakaway(int Team) const;
        void CheckPeriodWhistle();
        void StartPeriod();
        void AwardSetPiece(ESetPieceType Type,int Team,const Vec3& Spot,bool Penalty=false);
        void StartReaction();
        bool StepTransition(float Dt);
        void ArrangeRestart(int Taker);
        Vec3 RunStart,RunPlant;
        void StepRunUp(FSimPlayer& P,float Dt);
        void AdvanceStrike(FSimPlayer& P,float Dt);
        void FinishRestart();
        void ReleaseThrow(FSimPlayer& P);
		int32_t NextEventSeq = 1;
		FActivePassState ActivePass;
        // Independent of pass completion. A deflection or a save does not
        // reset the attacking side's eligibility for the rebound.
        uint32_t OffsideMask = 0;
        FTacticalState AI;
        void RecordDecision(int Actor, const FBallChoice& Proposed, EDecisionContext Context);
        void ResetPlay();
        void PlanTeams(float Dt);
        void AssignShape(int Team);
        FControlRead ReadControl() const;
        void ForecastClaims(FControlRead& Read) const;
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
        uint32_t OffsideAtRelease(const FSimPlayer& Passer) const;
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
		void UpdateGoalkeeperAI(FSimPlayer& GK, float Dt, const FDifficultyParams& Diff);
        void ExecutePass(FSimPlayer& P, const Vec3& AimDir, bool bThrough, bool bLob, float Power, float NoiseDeg,
                         ESetPieceType Restart = ESetPieceType::None, const FBallChoice* Intent = nullptr);
        void ExecuteShot(FSimPlayer& P, const Vec3& AimDir, float Power, float NoiseDeg,
                         bool RestartPenalty = false, const FBallChoice* Intent = nullptr);

        void ExecuteTackle(FSimPlayer& P, bool bSlide);
		void ApplyTouchImpulseDribble(FSimPlayer& P, const Vec3& MoveDir, bool bSprint, float Dt);
		void AutoSwitchHumanPlayer(bool bForceManual);
		int32_t FindBestPassTarget(const FSimPlayer& P, const Vec3& PreferDir, bool bThrough, float& OutScore) const;
		void ShowBanner(const std::string& Title, const std::string& Sub, float Duration = 2.6f);

		// Stats / event / rating helpers
		int32_t CreatePlayerStatEntry(const FSimPlayer& P, bool bStarted);
		int32_t ComputeAttackZone(const Vec3& Pos, int32_t Team) const;
		float ComputeShotXG(const Vec3& FromPos, int32_t Team, bool bPenalty) const;
        void ResolveSave(const FSimPlayer& Player);
        bool DoesShotHitTarget(const Vec3& FromPos, const Vec3& ShotVel, int32_t AttackDir) const;

        void RecordTouch(int32_t PlayerIdx, bool Controlled = true);
        void OnPassReleased(FSimPlayer& P, const Vec3& ReleaseVel, bool bIsClearance,
                            ESetPieceType Restart = ESetPieceType::None);
        void OnShotReleased(FSimPlayer& P, const Vec3& ReleaseVel, bool bIsPenalty);
		void IssueCard(FSimPlayer& P, bool bDirectRed);
		void RecordTimelineEvent(const std::string& Type, int32_t Team, int32_t PlayerId, const std::string& PlayerName,
			int32_t AssistPlayerId, const std::string& AssistName, float XG, const std::string& CardType, int32_t Importance, const std::string& Commentary);
		FRatingBreakdown ComputePlayerRatingV2(const FSimPlayerMatchStat& S, int32_t OwnGoals, int32_t OppGoals) const;
	};
}
