// Decision and realised contact tests. Only the initial dead ball is injected.
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#define private public
#include "SimCore/SimMatchCore.h"
#undef private
#include "SimCore/SimMatchCore.cpp"
#include "Fixtures.h"

int main(int argc, char **argv)
{
    if (argc < 3) return 2;
    const auto teams = load(argv[1]);
    const int n = std::atoi(argv[2]);
    puts("case,seed,dir,team,style,tier,spotX,spotY,taker,foot,choice,to,targetY,z,lean,vx,vy,vz,first,who,score,shot,"
         "save,frame");
    for (int trial = 0; trial < n; ++trial)
        for (int kind = 0; kind < 9; kind++)
        {
            const int side = (trial >> 1) % 2, dir = (trial % 2) ? 1 : -1;
            const float flank = ((trial >> 2) % 2) ? 1.f : -1.f;
            const float d = side ? -dir : dir;
            const int style = (trial / 4) % 5;
            const int seed = 359003 + trial * 10111;
            FSimMatchConfig cfg;
            cfg.RandomSeed = seed;
            cfg.bTraceDecisions = true;
            cfg.DifficultyTier = (trial / 7) % 7;
            cfg.Tactics[side].Style = EPlayStyle(style);
            cfg.Tactics[1 - side].Pressing = trial % 3 == 0 ? 32.f : 76.f;
            FSimMatchWorld w;
            start(w, cfg, teams.at({433, 100}), teams.at({4231, 101}));
            w.HomeAttackDir = dir;
            if (trial % 5 == 1) w.Players[7].bSentOff = w.Players[14].bSentOff = true;
            for (auto &p : w.Players)
            {
                p.Profile.LeftFoot = trial % 4 < 2;
                if (kind == 3 && p.Team == side)
                {
                    p.Profile.LongShot = p.Profile.ShotPower = p.Profile.Finishing = 101.f;
                    p.Profile.bHasCurveShot = true;
                }
            }
            const bool corner = kind <= 1, pk = kind == 6;
            const bool throwIn = kind == 7, goalKick = kind == 8;
            const auto set = throwIn    ? ESetPieceType::ThrowIn
                             : goalKick ? ESetPieceType::GoalKick
                             : corner   ? ESetPieceType::CornerKick
                                        : ESetPieceType::FreeKick;
            const Vec3 spot = throwIn    ? Vec3(d * ((trial / 8) % 5 - 2) * 24.f, PitchHalfY * flank, BallRadius)
                              : goalKick ? Vec3(-47.f * d, flank * 3.5f, BallRadius)
                              : corner   ? Vec3(51.9f * d, 33.4f * (kind ? -flank : flank), BallRadius)
                                         : Vec3((pk          ? 41.5f
                                                 : kind == 4 ? 12.f
                                                 : kind == 3 ? 31.5f
                                                             : 28.f) *
                                                    d,
                                                pk          ? 0.f
                                                : kind == 4 ? flank * 20.f
                                                            : flank * 5.5f,
                                                BallRadius);
            w.SetupSetPiece(set, side, spot, pk);
            const int who = w.Ball.OwnerIdx;
            assert(who >= 0 && who / 11 == side && !w.Players[who].bSentOff);
            const auto &taker = w.Players[who];
            if (kind == 5) w.Ref.Indirect = true;
            for (auto &p : w.Players)
                if (!p.bSentOff && p.Team != side)
                {
                    if (throwIn)
                        assert((p.Pos - w.SetPieceSpot).Len2D() >= 2.f);
                    else if (goalKick)
                        assert(p.Pos.X * d >= -36.f || std::fabs(p.Pos.Y) > 20.16f);
                    else if (!pk && !corner)
                        assert((p.Pos - w.SetPieceSpot).Len2D() >= 9.15f);
                    if (corner)
                        assert((p.Pos - Vec3(d * PitchHalfX, Tactics::Sign(spot.Y) * PitchHalfY, 0)).Len2D() > 10.15f);
                }
            int step = 0;
            auto serial = w.BallEventSerial();
            std::array<Vec3, 22> before;
            for (const auto &p : w.Players)
                before[p.Index] = p.Pos;
            while (w.Phase != EMatchPhase::LivePlay && step++ < 241)
            {
                w.Step(SimFixedDt, {});
                if (throwIn)
                {
                    for (const auto &p : w.Players)
                        if (!p.bSentOff && p.Index != who)
                        {
                            if (p.Team != side) assert((p.Pos - w.SetPieceSpot).Len2D() >= 2.f);
                            for (const auto &o : w.Players)
                                if (!o.bSentOff && p.Index > o.Index) assert((o.Pos - p.Pos).Len2D() >= .86f);
                        }
                }
            }
            if (throwIn)
            {
                int moving = 0, defending = 0;
                for (const auto &p : w.Players)
                    if (!p.bSentOff && p.Index != who && (p.Pos - before[p.Index]).Len2D() > .25f)
                    {
                        if (p.Team == side)
                            ++moving;
                        else
                            ++defending;
                    }
                assert(moving > 0 && defending > 0);
            }
            assert(w.Phase == EMatchPhase::LivePlay && w.Ball.OwnerIdx < 0 && w.BallEventSerial() == serial + 1);
            auto e = *w.BallEventAt(++serial);
            auto dec = w.GetTacticalState().Choices[who];
            const bool direct = dec.Action == EChoice::Shoot;
            assert(e.Actor == who && w.GetTacticalState().DecisionSerial);
            if (throwIn || goalKick)
            {
                assert(!direct && !w.OffsideMask);
                assert(w.AI.Team[side].Receiver != who);
                if (throwIn)
                {
                    assert(e.Kind == EBallEventKind::ThrowInRelease);
                    assert(e.PostVel.Y * flank < 0.f);
                    assert(w.AI.Team[side].Receiver >= 0);
                }
                else
                {
                    assert(who % 11 == 0);
                    assert(e.PostVel.X * d > 0.f);
                }
            }
            else if (corner)
            {
                assert(dec.Receiver >= 0 && dec.Receiver / 11 == side && !w.Players[dec.Receiver].bSentOff);
                assert((e.PostVel.Z < 1.f) == (dec.Action == EChoice::Pass));
                assert(!w.OffsideMask);
            }
            else if (pk)
            {
                assert(direct && e.Kind == EBallEventKind::PenaltyRelease);
                assert(w.PendingShot.bActive && w.PendingShot.CommitSec > 0);
                auto other = w;
                other.Ball.Vel.Y = -w.Ball.Vel.Y * 1.2f;
                other.Ball.Vel.Z = w.Ball.Vel.Z + 1.f;
                const auto &k = w.Players[(1 - side) * 11];
                const auto &r = other.Players[k.Index];
                auto witness = w;
                const auto &q = witness.Players[k.Index];
                for (int j = 0; j < 8; j++)
                {
                    witness.Step(SimFixedDt, {});
                    other.Step(SimFixedDt, {});
                    assert((q.Pos - r.Pos).Len2D() < .0001f);
                }
            }
            else
            {
                if (kind >= 4) assert(!direct);
                if (direct) assert(w.TeamStats[side].Shots == 1 && w.Players[who].LastStrikeContext.SettledRestart);
            }
            auto lean = w.PendingShot.PenaltyLean;
            int first = 0, actor = -1, save = 0, post = 0;
            for (int t = 0; t < 180 && w.Phase == EMatchPhase::LivePlay; ++t)
            {
                w.Step(SimFixedDt, {});
                while (serial < w.BallEventSerial())
                {
                    auto &event = *w.BallEventAt(++serial);
                    if (!first)
                    {
                        first = int(event.Kind);
                        actor = event.Actor;
                    }
                    post += event.Kind == EBallEventKind::PostOrBar;
                    save += event.Kind >= EBallEventKind::KeeperCatch && event.Kind <= EBallEventKind::KeeperSpill;
                }
            }
            std::printf("%d,%d,%d,%d,%d,%d,%.1f,%.1f,%d,%d,%d,%d,%.2f,%.2f,%.0f,%.2f,%.2f,%.2f,%d,%d,%d,%d,%d,%d\n",
                        kind, seed, dir, side, style, cfg.DifficultyTier, d * spot.X, spot.Y, who,
                        taker.Profile.LeftFoot, int(dec.Action), dec.Receiver, dec.Target.Y, dec.Target.Z, lean,
                        e.PostVel.X * d, e.PostVel.Y, e.PostVel.Z, first, actor, side ? w.AwayGoals : w.HomeGoals,
                        w.TeamStats[side].Shots, save, post);
        }
}
