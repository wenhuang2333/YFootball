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
        float Share(int Team) const { return Team == 0 ? HomeShare : 1.f - HomeShare; }
    };
    struct FTeamPlan
    {
        ETeamPhase Phase = ETeamPhase::Block;
        float Risk = 0, Press = .5f, Tempo = .5f, Width = 1, Direct = 0, Wide = 0;
        float Line = 0, NearSide = 0;
        int Presser = -1, Cover = -1, Chaser = -1;
        int Second = -1, Link = -1;
        Vec3 ChasePoint;
        Vec3 PressPoint;
        float ReadIn = 0;
        // Ticket issued by this team's passer. It is never consulted by the defence.
        int Passer = -1, Receiver = -1;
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
    };
}
