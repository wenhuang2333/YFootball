#pragma once
#include <cassert>
#include <cmath>
#include <fstream>
#include <string>

// This is a spectator of the simulation. Keep one row when the reason,
// possession or release changes, and include the first legal end decision.
class WhistleTrace
{
    int lastReason=-1,lastOwner=-1,lastTeam=-1,lastHalf=-1,lastReceiver=-1,lastPhase=-1;
    unsigned lastKick=0;
public:
    static void header(std::ostream& f)
    {
        f<<"seed,period,step,wait,decision,team,direction,owner,receiver,touch,release,deadAge,ballX,ballY,forwardSpeed,forwardRunners,cover,control,homeClaim,awayClaim,destination,phase,scoreHome,scoreAway,pressure,defenders5m\n";
    }
    template<typename W> void record(std::ostream& f,const W& w,unsigned seed)
    {
        if constexpr (requires { w.WhistleRead.Reason; })
        {
            const auto& seen=w.WhistleRead;
            using R=decltype(seen.Reason);
            if (seen.Step!=w.WorldStep() || seen.Reason==R::None) return;
            const auto& p=w.Clock();
            const int wait=p.Ticks-(w.Half<=2?45:15)*w.TicksPerMinute()-p.Target;
            assert(p.Announced>=0 && wait>=0);
            const auto& ai=w.GetTacticalState();
            int team=seen.Team;
            const int owner=w.Ball.OwnerIdx;
            if(team<0)team=owner>=0?w.Players[owner].Team:w.Ball.LastTouchTeam;
            if(team<0 || team>1)team=-1;
            const int dir=team<0?0:(team?-w.HomeAttackDir:w.HomeAttackDir);
            const int receiver=seen.Receiver>=0?seen.Receiver:team<0?-1:ai.Team[team].Receiver;
            if(lastReason==int(seen.Reason) && lastOwner==owner && lastTeam==team &&
                lastHalf==w.Half && lastReceiver==receiver && lastKick==seen.Release && lastPhase==int(w.Phase)) return;
            lastReason=int(seen.Reason);lastOwner=owner;lastTeam=team;lastHalf=w.Half;
            lastReceiver=receiver;lastKick=seen.Release;lastPhase=int(w.Phase);
            const auto label=[&]() {
                switch(seen.Reason)
                {
                case R::InPlay:return "open";
                case R::OldRestart:return "already-stopped";
                case R::InArea:return "attacking-third";
                case R::Counter:return "counter";
                case R::Advantage:return "advantage";
                case R::Flag:return "delayed-flag";
                case R::Penalty:return "penalty";
                case R::Official:return "official";
                case R::Shot:return "shot";
                case R::Rebound:return "rebound";
                case R::UnsafeEnd:return "still-in-danger";
                case R::Reversed:return "direction-or-far-third";
                case R::RunOn:return "runner";
                case R::SecondBall:return "second-ball";
                case R::ConfirmClear:return "watch-flight";
                case R::AtStop:return "stop";
                case R::AtClearance:return "clearance";
                case R::AtPunt:return "punt";
                default:return "unknown";
                }
            };
            if(seen.Reason==R::AtPunt || seen.Reason==R::AtClearance)
            {
                assert(!w.IsClockRunning() && !w.Ref.DelayedFlag && !w.Ref.Advantage() && owner<0);
                assert(std::fabs(w.Ball.Pos.X)<YSim::PitchHalfX/3.f && w.Ball.Vel.X*dir>2.f);
                assert(seen.Release>0 && seen.Release<=seen.Step && seen.Candidate==p.Whistle);
            }
            if(seen.Reason==R::AtStop)assert(!w.IsClockRunning() && (seen.Age<=60 || p.PenaltyOnly));
            int runners=0,cover=0,close=0;
            float nearest=99.f;
            for (const auto& q:w.Players)
            {
                if constexpr (requires { q.Unavailable(); }) { if(q.Unavailable()) continue; }
                else if (q.bSentOff) continue;
                if (owner>=0 && q.Team!=team)
                {
                    const float d=(q.Pos-w.Players[owner].Pos).Len2D();
                    nearest=std::min(nearest,d);
                    close+=d<5.f;
                }
                if ((q.Pos.X-w.Ball.Pos.X)*dir<=0.f) continue;
                if (q.Team==team) runners+=q.Vel.X*dir>2.5f && q.Index!=owner;
                else cover+=!q.Profile.bIsGK;
            }
            f<<seed<<','<<w.Half<<','<<seen.Step<<','<<wait<<','<<label()<<','<<team<<','<<dir<<','<<owner
                <<','<<receiver<<','<<w.Ball.LastTouchPlayerIdx<<','<<seen.Release<<','<<seen.Age
                <<','<<w.Ball.Pos.X<<','<<w.Ball.Pos.Y<<','<<w.Ball.Vel.X*dir<<','<<runners<<','<<cover
                <<','<<ai.Control.Advantage<<','<<ai.Control.Claim[0].Player<<','<<ai.Control.Claim[1].Player
                <<','<<(team<0?0.f:ai.Team[team].Destination.X)<<','<<int(w.Phase)<<','<<w.HomeGoals<<','<<w.AwayGoals
                <<','<<(owner<0?-1.f:nearest)<<','<<close<<'\n';
        }
    }
};
