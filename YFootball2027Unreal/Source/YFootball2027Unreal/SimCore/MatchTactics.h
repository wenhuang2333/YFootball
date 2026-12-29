#pragma once
#include <array>
#include <cstdint>
#include "SimCore/Pitch.h"

namespace YSim
{
    enum class EPlayStyle : uint8_t
    {
        Possession,
        LongBall,
        QuickCounter,
        WingPlay,
        Balanced
    };
    enum class ESetPieceType : uint8_t
    {
        None = 0,
        KickOff,
        ThrowIn,
        CornerKick,
        GoalKick,
        FreeKick,
        DroppedBall
    };
    struct FTeamTactics
    {
        EPlayStyle Style = EPlayStyle::Balanced;
        float Mentality = 55, Pressing = 58, Tempo = 52, Width = 54;
    };

    // The existing role code captures the primary duty. These variations
    // disambiguate same-position roles that share a code in the squad UI.
    enum class ERoleDetail : uint8_t
    {
        Default,
        BoxFinisher,
        RoamingWing,
        ClassicTen,
        DeepBuilder,
        LateArrival
    };
    struct FPlayerTraits
    {
        bool OneTouch = false, TakeOn = false, LongBall = false, PowerShot = false;
        bool Speedster = false, Flair = false, CutInside = false, EarlyCross = false;
    };

    // A match-only assignment after a sending-off. Coordinates are metres
    // in the team's attacking frame. A card profile is never repurposed.
    enum class EStandIn : uint8_t { Native, Centre, Side, Screen, Middle, High };
    struct FTemporaryPost
    {
        EStandIn Job = EStandIn::Native;
        float X = 0.f, Y = 0.f;
        bool Active() const { return Job != EStandIn::Native; }
    };

    enum class ETeamPhase : uint8_t
    {
        BuildUp,
        Advance,
        FinalThird,
        Counter,
        CounterPress,
        Recover,
        Block,
        Contest
    };
    enum class ETask : uint8_t
    {
        Shape,
        Support,
        RunBehind,
        Overlap,
        Underlap,
        NearPost,
        FarPost,
        Cutback,
        Guard,
        Press,
        Cover,
        Mark,
        Receive,
        Intercept,
        Chase,
        Carry,
        GiveAndGo,
        SecondBall,
        BetweenLines
    };
    enum class EChoice : uint8_t
    {
        Wait,
        Carry,
        Protect,
        TakeOn,
        Pass,
        Layoff,
        Through,
        Switch,
        Loft,
        Cross,
        Cutback,
        Clear,
        Shoot
    };
    struct FAssignment
    {
        Vec3 Target;
        ETask Job = ETask::Shape;
        float Effort = .7f;
        int Opponent = -1;
    };
    struct FBallChoice
    {
        EChoice Action = EChoice::Wait;
        int Receiver = -1;
        Vec3 Target;
        float Score = -100.f, Safety = 0, Power = .55f;
        uint8_t Skill = 0;
        bool Chip = false;
        bool Lofted() const
        {
            return Action == EChoice::Loft || Action == EChoice::Switch || Action == EChoice::Cross ||
                   Action == EChoice::Clear;
        }
    };
    // Kind, current physical control, and the predicted next touch are
    // deliberately independent. An airborne pass can also be a 50/50.
    enum class EBallSituation : uint8_t
    {
        Dead,
        Controlled,
        KeeperHands,
        GroundPass,
        Loose,
        BodyDuel,
        Aerial,
        Shot,
        Rebound
    };
    struct FBallClaim
    {
        int Player = -1;
        Vec3 Point;
        float ContactSec = 99.f; // earliest playable contact for this side
        float ControlSec = 99.f; // time, including turning and controlling
        bool High = false;
        bool ClosingOnly = false; // best effort after missing the playable flight
    };
    struct FControlRead
    {
        EBallSituation Kind = EBallSituation::Dead;
        std::array<FBallClaim, 2> Claim{};
        Vec3 Point;
        int Holder = -1;       // may have a heavy touch or be under challenge
        int Advantage = -1;    // immediate edge, -1 while too close to call
        float HomeShare = .5f; // bounded heuristic, not a calibrated probability
        bool Contested = false;
        bool Stable = false;
        bool NearReception = false; // provisional low-pass read, never confirmed control
        float Share(int Team) const { return Team == 0 ? HomeShare : 1.f - HomeShare; }
    };
    // One player is about to receive or is on the ball. No knowledge is
    // shared with other players when the observer changes. Ticks are offset
    // by one so an unseen outlet and a glance at kickoff are distinct.
    struct FFieldScan
    {
        int Viewer = -1;
        uint32_t Active = 0, Next = 0, Check = 0, GlanceEnd = 0;
        int Shoulder = 0;
        Vec3 Direction;
        float Cosine = 0;
        bool Checking = false;
        uint16_t Behind = 0;
        std::array<uint32_t, 11> Seen{};
        unsigned Age(int Player, uint32_t Step) const
        {
            if (Player < 0 || Viewer < 0 || Player / 11 != Viewer / 11) return 999u;
            const uint32_t When = Seen[Player % 11];
            return When ? Step + 1u - When : 999u;
        }
        bool Visible(int Player, uint32_t Step) const { return Age(Player, Step) < 20u; }
        // Presentation reads a live cue, never a retained memory of a different player.
        int GlanceSide(int Player, uint32_t Step) const
        {
            return Player >= 0 && Viewer == Player && Checking && Active == Step + 1u && Active < GlanceEnd ? Shoulder : 0;
        }
    };
    struct FTeamPlan
    {
        FFieldScan Look;
        int Available = 11, Extra = 0;
        ETeamPhase Phase = ETeamPhase::Block;
        float Risk = 0, Press = .5f, Tempo = .5f, Width = 1, Direct = 0, Wide = 0;
        float Line = 0, NearSide = 0;
        uint32_t StepUntil = 0, NextStep = 0;
        float StepDepth = 0;
        int Sprinter = -1, Bending = -1;
        // During the same incoming pass one runner reserves one channel.
        int ChannelRunner = -1;
        float ChannelY = 0.f;
        uint32_t SpringStart = 0, SpringAgain = 0;
        uint32_t ScanAt = 0, PreviousScan = 0;
        float SeenLine = 0, PreviousLine = 0, SeenSpeed = 0, PreviousSpeed = 0;
        // Depth and forward velocity, measured at the same glance as the line.
        // These are tactical observations, independent of the assistant's evidence.
        struct FRunRead { float Depth = 0, Speed = 0; };
        std::array<FRunRead, 11> SeenRuns{}, PreviousRuns{};
        bool SawLine = false;
        bool DelayCounter = false, PressTrigger = false;
        int Presser = -1, Cover = -1, Chaser = -1;
        int Second = -1, Link = -1;
        Vec3 ChasePoint;
        Vec3 PressPoint;
        float ReadIn = 0;
        float ReboundRead = 0; // seconds the same chaser has tracked a reachable second ball
        // Ticket issued by this team's passer. It is never consulted by the defence.
        int Passer = -1, Receiver = -1;
        bool Directed=false; // let an explicitly targeted ball run past nearer teammates
        Vec3 Destination;
        float PassAge = 0, Flight = 0;
        // A provisional exit, refreshed from the public flight and rechecked at contact.
        int Scanning = -1, Outlet = -1;
        Vec3 Opening;
        int LastPasser = -1, LastReceiver = -1;
        float CombinationLeft = 0;
        int ExchangeCount = 0, Recycles = 0;
        float HighWater = -PitchHalfX;
    };
    enum class EDecisionContext : uint8_t { OpenPlay, Restart, Header, Keeper };
    enum class EShapeTemplate : uint8_t
    {
        BaseOriginal = 0,
        HighPress = 1,
        DelayedCover = 2,
        WeakSideSwitch = 3
    };
    struct FDecisionEvent
    {
        unsigned Serial = 0;
        int Actor = -1, Half = 0, ClockTicks = 0;
        EDecisionContext Context = EDecisionContext::OpenPlay;
        Vec3 BallPosition;
        FBallChoice Proposed;
    };
    struct FTacticalState
    {
        std::array<FTeamPlan, 2> Team{};
        std::array<FAssignment, 22> Orders{};
        std::array<FBallChoice, 22> Choices{};
        FControlRead Control;
        uint64_t ControlEvent = 0; // a new ball event always cancels a pursuit tie-break
        // Last side to establish control. A block, header or prediction
        // alone cannot create an additional turnover or restart its timer.
        int Possession = -1, Owner = -1, LastTouch = -1;
        unsigned Turnovers = 0;
        int ShapeIn = 0;
        float Transition = 0, OnBall = 0, ManualLock = 0;
        float ReboundTime = 0; // response to a block, post or crossbar, independent of shot credit
        int PreScannedPlayer = -1;
        unsigned DecisionSerial = 0;
        std::array<FDecisionEvent, 64> DecisionHistory{};
        // Steering only. Neither the possession read nor an assignment is delayed.
        std::array<uint32_t, 22> CheckRunUntil{};
        std::array<int32_t, 22> TaskDwellTicks{};
        std::array<ETask, 22> LastAssignedTask{};
        std::array<EShapeTemplate, 2> SelectedTemplate{};
        std::array<uint32_t, 2> LastShapeStep{};
        std::array<uint32_t, 2> LastShapeTurnovers{};
    };
}
