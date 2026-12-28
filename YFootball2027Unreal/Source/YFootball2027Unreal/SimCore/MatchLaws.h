#pragma once
// The officials use the same metre coordinates, fixed steps and player indices as live play.
// These are observations, not validation of a competition, a roster or a season result.
#include "SimCore/MatchTactics.h"
#include <algorithm>
#include <array>
#include <vector>

namespace YSim::Laws
{
    enum class Reason : uint8_t
    {
        None, Trip, Slide, Charge, Late, KeeperChallenge, Handling, KeeperOutside, KeeperRepeat,
        BackPass, ThrowToKeeper, KeeperDelay, SecondTouch, Wall, Encroachment, OffsideTouch,
        OffsideDuel, OffsideScreen, OfficialContact, NoDirectGoal, Dropped, Countdown,
        Reentry, KeeperLine, DangerousPlay, HighKick, ThrowFault, BadPenalty, DoublePenalty, FalseTaker, HandlingGoal,
        Impeding, Blocking, KeeperRush, ThrowNotIn, EarlyEntry, IllegalFeint, Assessment
    };
    enum class Card : uint8_t { None, Caution, Red };
    enum class Call : uint8_t { Stop, Advantage, Realised, Recall, Booking, Dismissal, Warning, PlayOn, Retake, End, Additional };
    enum class Signal : uint8_t
    {
        None, Whistle, Advantage, Direct, Indirect, Corner, GoalKick, Throw, Penalty, Goal, Yellow, Red,
        Count, Drop, End, Offside, Near, Middle, Far, FlagThrow, FlagCorner, FlagGoalKick, FlagSub, Board, VideoReview, Beckon
    };

    inline bool Box(const Vec3& At, float End, float Radius = 0.f)
    {
        const float X=At.X*End;
        const float DX=std::max({0.f,PitchHalfX-16.5f-X,X-PitchHalfX});
        const float DY=std::max(0.f,std::fabs(At.Y)-GoalHalfY-16.5f);
        // A round ball can overlap a line while its centre is outside.
        // At a corner the two independent axis tests alone over-count.
        return DX*DX+DY*DY<=(Radius+.00001f)*(Radius+.00001f);
    }
    inline bool OffsideReason(Reason Why) { return Why==Reason::OffsideScreen || Why==Reason::OffsideTouch || Why==Reason::OffsideDuel; }
    inline bool ReviewableFoul(Reason Why)
    {
        return Why==Reason::Impeding || Why==Reason::Blocking || Why==Reason::KeeperRush ||
            Why==Reason::Trip || Why==Reason::Late || Why==Reason::Charge || Why==Reason::KeeperChallenge || Why==Reason::Slide ||
            Why==Reason::DangerousPlay || Why==Reason::HighKick || Why==Reason::HandlingGoal || Why==Reason::Handling || Why==Reason::KeeperOutside;
    }

    inline bool Indirect(Reason Why)
    {
        switch (Why)
        {
        case Reason::KeeperRepeat: case Reason::BackPass: case Reason::ThrowToKeeper:
        case Reason::SecondTouch: case Reason::Wall: case Reason::OffsideTouch: case Reason::OffsideDuel:
        case Reason::OffsideScreen: case Reason::DangerousPlay: case Reason::Reentry: case Reason::BadPenalty:
        case Reason::DoublePenalty: case Reason::FalseTaker: case Reason::Impeding:
        case Reason::EarlyEntry: case Reason::IllegalFeint:
            return true;
        default: return false;
        }
    }
    const char* Description(Reason Why);

    enum class BenefitEnd : uint8_t
    {
        Pending, Shot, Goal, OpenRun, OpenReceiver, Corner, BetterKick,
        Turnover, NoOpening, UnderPressure, MovingBack, Offside, Out, OriginalFoul, Reentry
    };
    inline bool Realised(BenefitEnd How)
    {
        switch (How)
        {
        case BenefitEnd::Shot: case BenefitEnd::Goal: case BenefitEnd::OpenRun:
        case BenefitEnd::OpenReceiver: case BenefitEnd::Corner: case BenefitEnd::BetterKick:
            return true;
        default: return false;
        }
    }
    inline const char* BenefitName(BenefitEnd How)
    {
        switch (How)
        {
        case BenefitEnd::Shot: return "获得射门机会";
        case BenefitEnd::Goal: return "进球有效";
        case BenefitEnd::OpenRun: return "摆脱防守继续推进";
        case BenefitEnd::OpenReceiver: return "队友接稳并获得空间";
        case BenefitEnd::Corner: return "获得更有利的角球";
        case BenefitEnd::BetterKick: return "随后获得更有利的定位球";
        case BenefitEnd::Turnover: return "对方取得球权";
        case BenefitEnd::NoOpening: return "未形成可利用的机会";
        case BenefitEnd::UnderPressure: return "接应受阻，未能控稳";
        case BenefitEnd::MovingBack: return "被迫回撤";
        case BenefitEnd::Offside: return "接应队员越位";
        case BenefitEnd::Out: return "获益前比赛中断";
        case BenefitEnd::OriginalFoul: return "保留原犯规地点";
        case BenefitEnd::Reentry: return "应被罚下的球员再次参与";
        default: return "观察进攻";
        }
    }

    enum class ArmPart : uint8_t { None, Upper, Forearm, Hand };
    struct ArmContact
    {
        ArmPart Part = ArmPart::None;
        Vec3 Point{};
        float Spread = 0.f;
        int Side = 0;
        bool Supporting = false, Enlarged = false;
    };
    inline const char* ArmName(ArmPart Part)
    {
        switch (Part)
        {
        case ArmPart::Upper: return "上臂";
        case ArmPart::Forearm: return "前臂";
        case ArmPart::Hand: return "手部";
        default: return "";
        }
    }
    struct KeeperReturn
    {
        int From=-1;
        uint32_t Delivered=0;
        bool Named=false;
    };

    struct Incident
    {
        Reason Why = Reason::None;
        int Offender = -1, Victim = -1;
        Vec3 At{};
        bool Reckless = false, Serious = false, PlayedBall = false;
        bool Promising = false, Obvious = false, Persistent = false, Penalty = false;
        bool DeliberateHand = false;
        float Closing = 0;
        uint32_t Step = 0;
        BenefitEnd Benefit = BenefitEnd::Pending;
        float BallDistance = 0, GoalDistance = 0, Approach = 0, Room = 0;
        int Cover = -1, Receiver = -1;
        bool CanPlay = false;
        ArmContact Arm{};
        KeeperReturn Source{};
        float LeftGap=0,RightGap=0;
        uint32_t PenaltyStep=0;
        bool RetakeFreeKick=false, WasIndirect=false;
        bool ChanceEnded = false; // won by the defending team before a subsequent, unrelated goal
    };

    inline Card Sanction(const Incident& F, bool Benefit, bool Goal = false)
    {
        if (F.Serious) return Card::Red;
        if (F.RetakeFreeKick) return Card::Caution;
        const bool Mitigation = F.Penalty && (F.PlayedBall || (F.Why==Reason::Handling && !F.DeliberateHand));
        if (F.Obvious && !Benefit && !Mitigation) return Card::Red;
        if (F.Reckless || F.Persistent || (F.Obvious && !Goal) ||
            (F.Promising && !Benefit && !Mitigation)) return Card::Caution;
        return Card::None;
    }

    struct Decision
    {
        Incident F{};
        Call Outcome = Call::Stop;
        uint32_t AtStep = 0;
        int Period = 0, Tick = 0, Stat = -1;
    };

    // Judge the opportunity to play separately from possession. A mistimed
    // clearance can still be deliberate. A save preserves the original line.
    enum class Intervention : uint8_t { None, Control, Attempt, Deflection, Save };
    inline bool KeepsLine(Intervention Kind)
    {
        return Kind==Intervention::Deflection || Kind==Intervention::Save;
    }
    enum class Playable : uint8_t { Torso, Head, Foot };
    inline const char* PartName(Playable Part)
    {
        return Part==Playable::Foot?"脚部":Part==Playable::Head?"头部":"躯干";
    }

    struct LineFrame
    {
        // Attack coordinates on the X axis, world coordinates for the frozen picture.
        std::array<Vec3,22> Players{};
        std::array<float,22> Edge{}, Height{};
        std::array<Playable,22> Part{};
        // The release frame never moves. Additional evidence records which
        // opponent was affected, where involvement began and how the ball arrived.
        int Affected = -1, Via = -1;
        uint32_t InvolvedAt = 0, ViaAt = 0;
        Vec3 Spot{};
        Intervention ViaKind = Intervention::None;
        Vec3 Ball{};
        uint32_t Step = 0, Active = 0, Candidates = 0;
        uint32_t PullOut = 0; // players who saw themselves clearly ahead; never used to adjudicate
        int Passer = -1, Defender = -1, Involved = -1;
        float Line = 0, Direction = 1;
        bool BallSetsLine = false;
    };

    struct Official
    {
        Vec3 Pos{}, Vel{};
        float Yaw = 0, Stride = 0;
        float EyeYaw=0, Pitch=0, SightShift=0;
        int Partner=-1, Acknowledge=0, Fingers=0;
        bool Observing=false;
        Signal Gesture = Signal::None;
        int Age = 0, Hold = 0;
        Vec3 Target{};
        uint32_t Cue = 0;
        int BoardOut = 0, BoardIn = 0; // No outgoing number means added minutes.
        void Show(Signal S, int Steps, Vec3 To)
        {
            Gesture = S; Age = 0; Hold = Steps; Target = To; ++Cue;
        }
    };

    struct Release
    {
        ESetPieceType Kind = ESetPieceType::None;
        int Taker = -1, First = -1;
        bool Indirect = false, Penalty = false;
        uint32_t Step = 0;
    };
    struct InfringementSpot
    {
        int Player=-1;
        Vec3 At{};
    };

    struct PenaltyCheck
    {
        int Taker = -1;
        uint32_t Early = 0;
        std::vector<InfringementSpot> Positions;
        bool InfluencedKicker=false;
        Vec3 Position(int Index,Vec3 Fallback) const
        {
            for (const auto& P:Positions) if (P.Player==Index) return P.At;
            return Fallback;
        }
        bool KeeperAdvanced = false;
        float LeftGap=0,RightGap=0;
        uint32_t ReleaseStep=0;
        int InterferingAttacker = -1, InterferingDefender = -1;
        bool Double = false;
        int SavedBy = -1;
        bool PreventedGoal = false;
        float TakenXG=0;
        bool Shot=false, SaveCredited=false;
        bool NeedsRuling() const { return Double || InfluencedKicker || InterferingAttacker>=0 || InterferingDefender>=0 || SavedBy>=0; }
    };
    struct Referee
    {
        // Signals survive the play reset so the reaction camera sees the decision.
        std::array<Official,4> Crew{};
        std::array<LineFrame,2> Lines{};
        LineFrame Review{}, CloseReceipt{};
        struct InterventionRead
        {
            uint32_t Step = 0, ReleaseStep = 0;
            int Player = -1;
            Intervention Kind = Intervention::None;
            uint32_t Prior = 0;
        } LastIntervention{};
        // Only a tight, legal pass to the eventual scorer can be replayed
        // as an onside check. A deliberate change of possession ends it.
        bool GoalChecked=false;
        // Law 11 delayed flag. Only the first actionable offence owns the
        // line and restart. No provisional goal is added to the score sheet.
        bool DelayedFlag=false, FlagShot=false, FlagPassed=false, DisallowedGoal=false;
        Vec3 FlagSpot{};
        uint32_t FlagStep=0;
        std::vector<Decision> Log;
        std::vector<Incident> ToBook;
        Incident Pending{};
        int ControlledTicks = 0, ControlledBy = -1, AdvantageEvent = -1;
        // Simultaneous contacts elsewhere must not disappear behind the
        // first pair's separation cooldown.
        int ContactA = -1, ContactB = -1;
        bool Advantage() const { return Pending.Offender >= 0; }
        std::array<int,2> SlotSwaps{{-1,-1}};
        bool Abandoned = false;
        bool CloseAfterSignal = false;
        int SentThisStop = 0;
        uint32_t LastStop = 0;
        std::array<int,2> Windows{};
        std::array<int,2> LastWindow{{-1,-1}};
        int HoldSteps = 0, Holding = -1, Rehandle = -1;
        int HandsRestricted = -1, FromHand = -1;
        Reason Restriction = Reason::None;
        KeeperReturn Source{};
        Release Delivery{};
        PenaltyCheck Penalty{};
        int DropTo = -1, DelaySteps = 0, Throwing = -1;
        bool RestartObstructed = false;
        int HesitateTicks=0;
        bool Feinted=false, FakeAfterPlant=false;
        bool Indirect = false;
        int WallSteps = 0;
        int Nominated = -1;
        bool Aimed = false, LowDive = false;
        float Aim=0, Power=0, KeeperPlan=0;
        uint32_t HandContact = 0;
        int LastArm = -1;
        bool DirectArm = false;
        uint32_t SlideUntil = 0;
        Vec3 ArmAt{};
        ArmContact Arm{};
        int LastOfficial = -1000, ContactTeam = -1, ContactLast = -1;
        Vec3 ContactAt{};
        bool CounterAtContact=false;
        bool ContactTurn = false; // pass redirected upfield or into a different lane
        int ContactRole = -1;
        uint32_t CollisionLock = 0;
        Reason LastReason = Reason::None;
        uint32_t SignalStep = 0;
        std::vector<int> CardSignals;
        bool NeedsKeeperChange() const { return SlotSwaps[0]>=0 || SlotSwaps[1]>=0; }
        int Countdown() const
        {
            if (Crew[0].Gesture!=Signal::Count || Crew[0].Hold<=0) return 0;
            const int Remaining=Holding>=0?480-HoldSteps:600-DelaySteps;
            return std::clamp((Remaining+59)/60,1,5);
        }
    };
}
