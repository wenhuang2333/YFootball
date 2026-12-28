#pragma once
// Read-only, for the editor's opt-in match trace and the standalone observer.
// Decimal integers avoid locale-dependent JSON and keep an entire game compact.
#include <cmath>
#include <string>
#include "SimCore/SimMatchCore.h"

namespace YSim::Observer
{
    // Opening values from the actual, post-lineup profile. Older logs do not
    // have these fields. Never reconstruct them from a later roster.
    template <class Card> std::string Attributes(const Card& A)
    {
        std::string Rows = "[";
        for (float Value : {A.Vision, A.FirstTouch, A.ShortPass, A.LongPass, A.ThroughPass, A.BallControl,
                            A.Positioning, A.Finishing, A.Speed, A.Burst, A.Crossing, A.Tackling, A.Interception,
                            A.DefAwareness, A.Strength, A.Balance, A.Heading, A.Jumping, A.GKAwareness,
                            A.GKCatching, A.GKReflexes, A.GKReach, A.ProficiencyMul * 100.f, float(A.RoleDetail)})
        {
            Rows += std::to_string(int(std::round(Value)));
            Rows += ',';
        }
        Rows.back() = ']';
        return Rows;
    }
    template <class World> std::string Sample(const World& W)
    {
        std::string S = "[";
        S.reserve(432);
        auto Add = [&](int I)
        {
            S += std::to_string(I);
            S += ',';
        };
        auto Point = [&](const Vec3& V)
        {
            Add(int(std::round(10 * V.X)));
            Add(int(std::round(10 * V.Y)));
        };
        const auto& B = W.Ball;
        const int Focus = B.OwnerIdx < 0 ? B.LastTouchPlayerIdx : B.OwnerIdx;
        Add(int(std::round(100 * W.MatchMinutes)));
        Add(W.Half);
        Add(int(W.Phase));
        Add(W.HomeGoals);
        Add(W.AwayGoals);
        Add(B.OwnerIdx);
        Add(B.LastTouchPlayerIdx);
        Point(B.Pos);
        Add(int(std::round(10 * B.Pos.Z)));
        for (const auto& Team : W.TeamStats)
        {
            Add(Team.PassesAttempted);
            Add(Team.PassesCompleted);
            Add(Team.Shots);
        }
        // [16..27] phases, possession, last ball action, recipient, target,
        // assessed route safety, primary pressure, cover, decision counter, run.
        if constexpr (requires { W.GetTacticalState(); })
        {
            const auto& State = W.GetTacticalState();
            Add(int(State.Team[0].Phase));
            Add(int(State.Team[1].Phase));
            Add(State.Possession);
            const bool Valid = Focus >= 0 && Focus < 22 && int(W.Phase) == 1;
            const auto& C = State.Choices[Valid ? Focus : 0];
            const bool Chosen = Valid && (B.OwnerIdx >= 0 || State.Team[Focus / 11].Passer == Focus ||
                                          W.Players[Focus].StrikeType == 3 ||
                                          (W.Players[Focus].AirLeapTimer > 0 && !W.Players[Focus].Profile.bIsGK));
            Add(Chosen ? (C.Chip ? 13 : int(C.Action)) : 0);
            Add(Chosen ? C.Receiver : -1);
            Point(Chosen ? C.Target : Vec3{});
            Add(Chosen ? int(100 * C.Safety + .5f) : -1);
            const auto& Opp = State.Team[State.Possession == 0 ? 1 : 0];
            Add(Opp.Presser);
            Add(Opp.Cover);
            Add(int(State.DecisionSerial));
            Add(Opp.Chaser);
        }
        else
        {
            for (int K = 0; K < 12; ++K) Add(-1);
        }
        // [28..] 22 groups of x, y, task, stamina, all in field coordinates.
        for (const auto& P : W.Players)
        {
            Point(P.Pos);
            int Job = 0;
            if constexpr (requires { W.GetTacticalState(); })
            {
                const auto& A = W.GetTacticalState();
                Job = int(A.Orders[P.Index].Job);
                if (A.Team[P.Team].Chaser == P.Index && B.OwnerIdx < 0) Job = A.Possession == P.Team ? 14 : 13;
            }
            Add(P.Unavailable() ? -1 : Job);
            Add(int(P.Stamina + .5f));
        }
        // [116..132] current control, both challenges, second-ball support,
        // predicted playable point and the official possession clocks.
        if constexpr (requires { W.GetTacticalState(); })
        {
            const auto& A = W.GetTacticalState();
            const auto& C = A.Control;
            Add(int(C.Kind));
            Add(C.Advantage);
            Add(int(std::round(C.HomeShare * 100.f)));
            Add(C.Contested);
            Add(C.Stable);
            Add(C.Claim[0].Player);
            Add(C.Claim[1].Player);
            Add(A.Team[0].Second);
            Add(A.Team[1].Second);
            Point(C.Point);
            for (const auto& Claim : C.Claim) Add(Claim.Player < 0 ? -1 : int(Claim.ContactSec * 100.f + .5f));
            Add(int(A.Turnovers));
            Add(int(W.UnsettledSec * 10.f + .5f));
            Add(int(W.HomePossessionSec * 10.f + .5f));
            Add(int(W.AwayPossessionSec * 10.f + .5f));
            // [133..138] physical approach point and attainability per team.
            for (const auto& Claim : C.Claim)
            {
                Point(Claim.Point);
                Add(Claim.ClosingOnly);
            }
            // [139..142] whether the receiver has preselected an outlet.
            for (const auto& Plan : A.Team)
            {
                Add(Plan.Scanning);
                Add(Plan.Outlet);
            }
            // [143] The regulation minute stays at 45/90 throughout injury
            // time. Keep earlier match traces readable without this column.
            if constexpr (requires { W.AddedSeconds(); }) Add(W.AddedSeconds());
            // [144..146] Opt-in S0 diagnostic columns (gated by bTraceBallEvents so legacy 144-col readers stay intact).
            if constexpr (requires { W.Config.bTraceBallEvents; W.Clock().Whistle; W.ActiveShotId(); W.AnomalyMask(); })
            {
                if (W.Config.bTraceBallEvents)
                {
                    Add(int(W.Clock().Whistle));
                    Add(int(W.ActiveShotId()));
                    Add(int(W.AnomalyMask()));
                }
            }
        }
        S.back() = ']';
        return S;
    }
}
