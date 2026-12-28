// Reconstruct attacks from a frozen, unmodified simulation. No RNG, debug
// injection or camera input. A runner's position and involvement are separate.
#include "Fixtures.h"
#include "WhistleTrace.h"
#include "ClockAudit.h"
#include "CrewAudit.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
using namespace YSim;
using B=EBallEventKind;
using C=Laws::Call;
struct Preparation
{
    int actor=-1, target=-1, job=-1;
    unsigned step=0;
    float gap=0, run=0, line=0, dest=0, space=0;
    bool spring=false, stepping=false;
};
// Read older snapshots without inventing evidence for fields they lack.
template<typename Incident> static void detail(std::ostream& out,const Incident& f,C outcome)
{
    if constexpr (requires { f.Benefit; f.Approach; f.Cover; f.Receiver; })
    {
        if (outcome==C::Realised || outcome==C::Recall)
        {
            assert(int(f.Benefit)>0);
            assert(Realised(f.Benefit)==(outcome==C::Realised));
        }
        out<<','<<int(f.Benefit)<<','<<BenefitName(f.Benefit)<<','<<f.BallDistance<<','<<f.GoalDistance
            <<','<<f.CanPlay<<','<<f.Approach<<','<<f.Cover<<','<<f.Receiver<<','<<f.Room;
        if constexpr(requires { f.Arm.Part; })
            out<<','<<int(f.Arm.Part)<<','<<f.Arm.Side<<','<<f.Arm.Point.Z<<','<<f.Arm.Spread
                <<','<<f.Arm.Supporting<<','<<f.Arm.Enlarged;
        else out<<",,,,,,";
    }
    else out<<",,,,,,,,,,,,,,,";
}
static float nearest(const FSimMatchWorld& w,int team,Vec3 point)
{
    float closest=200.f;
    for(const auto& p:w.Players)if(p.Team!=team && !p.bSentOff)closest=std::min(closest,(point-p.Pos).Len2D());
    return closest;
}
template<class World,class Count>
static void assessmentStats(std::ostream& out,const World& w,Count count)
{
    if constexpr (requires { w.TeamStats[0].Assessments; })
    {
        const auto& a=w.TeamStats[0];
        const auto& b=w.TeamStats[1];
        int checks=a.Assessments+b.Assessments, off=a.TemporaryExits+b.TemporaryExits;
        int back=a.ClearedReturns+b.ClearedReturns;
        assert(checks==count("ASSESS") && off==count("TREATMENT") && back==count("REENTER"));
        assert(back<=off && off<=checks);
        out<<','<<checks<<','<<off<<','<<back;
    }
    else out<<",-1,-1,-1";
}
int main(int argc,char** argv)
{
    assert(argc==5);
    const int clubs[]={100,101,173,109,108,102};
    const auto squads=load(argv[1]);
    std::string dir=argv[2];
    std::ofstream runs(dir+"/runs.csv"), calls(dir+"/incidents.csv"), games(dir+"/sample.csv"), ends(dir+"/exits.csv");
    std::ofstream via(dir+"/interventions.csv");
    std::ofstream time(dir+"/whistle.csv");
    assert(runs && calls && games && ends && via && time);
    WhistleTrace::header(time);
    std::ofstream ledger(dir+"/clock.csv");
    assert(ledger);
    ClockAudit::header(ledger);
    std::ofstream views(dir+"/officials.csv");
    assert(views);
    CrewAudit::header(views);
    const char* option=std::getenv("YF_SEQUENCE_CUP");
    const bool cup=option && std::string(option)=="1";
    via<<"seed,half,step,player,kind,release,candidates,retained\n";
    runs<<"seed,half,step,actor,target,wind,job,spring,stepping,initialGap,initialSpeed,space,initialLine,dest,line,edge,speed,hitX,hitY,margin,pulled,ballLine,kind,height,centre,drift\n";
    calls<<"seed,half,step,incident,decision,reason,offender,victim,atX,atY,age,holder,possession,stable,contested,forward,room,penalty,reckless,serious,obvious,promising,persistent,shot,lineStep,gap,deferred,scored,body,reference,via,viaType,affected,involvement,benefit,reasonEnd,ballDistance,goalDistance,canPlay,approach,cover,receiver,nextRoom,armPart,armSide,armHeight,armOffset,supporting,extended\n";
    games<<"seed,seconds,goals,shots,passes,fouls,yellow,red,offside,corners,pk,candidates,target,close,flagDelay,disallowed,goalLineCheck,shotDelay,advantages,realised,recalled,h1,h2,saves,headingClear,disallowedOffside,shootoutReleases,homeGoals,awayGoals,assessments,temporaryExits,readmitted\n";
    ends<<"seed,half,step,wait,decision,index,x,speed,possible,claimedBy,claimX,ballTeam\n";
    const int first=std::atoi(argv[3]), last=first+std::atoi(argv[4]);
    assert(first>=0 && last>first && last<=6000);
    for(int k=first;k<last;++k)
    {
        FSimMatchConfig cfg;
        cfg.RealDurationMinutes=10;cfg.RandomSeed=2027u+3343u*k;cfg.DifficultyTier=2;
        cfg.ExtraTimeIfDraw=cfg.ShootoutIfDraw=cup;
        const auto seed=cfg.RandomSeed;
        cfg.Tactics[0].Style=EPlayStyle(k%4); cfg.Tactics[1].Style=EPlayStyle((k/4+1)%4);
        FSimMatchWorld w;
        start(w,cfg,squads.at({433,clubs[k%6]}),squads.at({433,clubs[(k%6)^1]}));
        WhistleTrace whistle;
        ClockAudit audit;
        CrewAudit positions;
        uint64_t cursor=0;
        size_t signal=0;
        int steps=0,pk=0,tie=0,delays=0,scored=0,checks=0,defShots=0,near=0,targeted=0,candidates=0,cleared=0;
        Preparation prep;
        const auto& ai=w.GetTacticalState();
        const auto& ref=w.Ref;
        while(w.Phase!=EMatchPhase::FullTime && steps<108000)
        {
            const int side=w.Ball.LastTouchTeam;
            const auto prev=w.Clock();
            const auto lastTouch=w.Ball.LastTouchPlayerIdx;
            const float x=w.Ball.Pos.X, vx=w.Ball.Vel.X;
            const auto read=ai.Control;
            const auto oldReview=ref.Review;
            bool flag=ref.DelayedFlag,net=ref.DisallowedGoal,confirm=ref.GoalChecked,flagShot=ref.FlagShot;
            const auto clockBefore=ClockAudit::Observation::read(w);
            w.Step(SimFixedDt,{});
            ++steps;
            audit.record(ledger,seed,steps,clockBefore,w);
            positions.tick(w);
            whistle.record(time,w,seed);
            const auto now=w.WorldStep();
            const int who=w.Ball.OwnerIdx;
            if(who>=0 && w.Players[who].WindTicks>0 && w.Players[who].WindTicks==w.Players[who].WindLength)
            {
                const auto& q=ai.Team[who/11];
                prep={};
                if(q.Passer==who && q.Receiver>=0 && q.Receiver<22)
                {
                    const int i=q.Receiver;
                    const auto& r=w.Players[i];
                    float d=who/11?-float(w.HomeAttackDir):float(w.HomeAttackDir);
                    prep={who,i,int(ai.Orders[i].Job),now,r.Pos.X*d-q.Line,r.Vel.X*d,q.Line,q.Destination.X*d,
                          nearest(w,r.Team,r.Pos),q.Sprinter==i,ai.Team[1-who/11].StepUntil>now};
                }
            }
            const auto& change=ref.LastIntervention;
            if(change.Step==now && change.Prior && change.Player>=0)
                via<<seed<<','<<w.Half<<','<<now<<','<<change.Player<<','<<int(change.Kind)<<','
                   <<change.ReleaseStep<<','<<change.Prior<<','<<Laws::KeepsLine(change.Kind)<<'\n';
            delays+=ref.DelayedFlag&&!flag;
            scored+=ref.DisallowedGoal&&!net;
            checks+=ref.GoalChecked&&!confirm;
            defShots+=ref.FlagShot&&!flagShot;
            bool shot=false;
            while(cursor<w.BallEventSerial())
            {
                const auto* e=w.BallEventAt(++cursor);
                assert(e);
                positions.ballHits+=e->Kind==B::Official;
                if (e->Kind==B::PenaltyRelease)
                {
                    if (w.Shootout.Started) ++tie;
                    else ++pk;
                }
                shot|=e->Kind==B::KickShot || e->Kind==B::KickChip;
                if(e->Kind!=B::KickPass && e->Kind!=B::KickClear && e->Kind!=B::KickHeader)continue;
                const int team=e->Actor/11;
                const auto& frame=ref.Lines[team];
                const auto& plan=ai.Team[team];
                candidates+=frame.Candidates!=0;
                if(e->Kind==B::KickClear && w.Players[e->Actor].AnimState==EActionAnim::Header &&
                   frame.Ball.X*frame.Direction>=PitchHalfX/3.f) ++cleared;
                const int i=plan.Receiver;
                if(i<0 || i>=22 || plan.Passer!=e->Actor || frame.Passer!=e->Actor || !(frame.Active&(1u<<i)))continue;
                const float d=frame.Direction;
                const float delta=frame.Edge[i]-frame.Line;
                targeted+=(frame.Candidates&(1u<<i))!=0;
                near+=std::fabs(delta)<1.5f;
                if(delta< -8.f && plan.Destination.X*d<frame.Line-1.f)continue;
                const auto p=prep.actor==e->Actor && prep.target==i && now-prep.step<90?prep:Preparation{};
                runs<<seed<<','<<w.Half<<','<<now<<','<<e->Actor<<','<<i<<','<<(p.actor<0?0:now-p.step)<<','
                    <<p.job<<','<<p.spring<<','<<p.stepping<<','<<p.gap<<','<<p.run<<','<<p.space<<','<<p.line<<','
                    <<plan.Destination.X*d<<','<<frame.Line<<','<<frame.Edge[i]<<','<<w.Players[i].Vel.X*d<<','
                    <<e->Position.X*d<<','<<e->Position.Y<<','<<delta<<','<<!!(frame.PullOut&(1u<<i))<<','<<frame.BallSetsLine
                    <<','<<int(e->Kind)<<','<<e->PostVel.Z<<','<<frame.Players[i].X*d<<','
                    <<(w.Players[i].Pos-frame.Players[i]).Len2D()<<'\n';
            }
            w.AcknowledgeBallEvents(cursor);
            while(signal<ref.Log.size())
            {
                const auto& decision=ref.Log[signal++];
                const auto& f=decision.F;
                const int t=f.Offender<0 ? 0 : 1-f.Offender/11;
                const float d=t?-float(w.HomeAttackDir):float(w.HomeAttackDir);
                const bool line=Laws::OffsideReason(f.Why);
                const auto& l=flag?oldReview:ref.Review;
                calls<<seed<<','<<w.Half<<','<<now<<','<<f.Step<<','<<int(decision.Outcome)<<','<<Laws::Description(f.Why)
                    <<','<<f.Offender<<','<<f.Victim<<','<<d*f.At.X<<','<<f.At.Y<<','<<now-f.Step<<','<<who<<','
                    <<ai.Possession<<','<<ai.Control.Stable<<','<<ai.Control.Contested<<','<<(w.Ball.Pos.X-f.At.X)*d<<','
                    <<nearest(w,t,w.Ball.Pos)<<','<<f.Penalty<<','<<f.Reckless<<','<<f.Serious<<','<<f.Obvious<<','
                    <<f.Promising<<','<<f.Persistent<<','<<shot<<','<<(line?l.Step:0)<<','
                    <<(line?l.Edge[f.Offender]-l.Line:0)<<','<<(line && flag)<<','<<(line && ref.DisallowedGoal)<<','
                    <<(line?Laws::PartName(l.Part[f.Offender]):"")<<','<<(line?(l.BallSetsLine?-2:l.Defender):-1)<<','
                    <<(line?l.Via:-1)<<','<<(line?int(l.ViaKind):0)<<','<<(line?l.Affected:-1)<<','
                    <<(line?l.InvolvedAt:0);
                detail(calls,f,decision.Outcome);
                calls<<'\n';
                if(line) assert(l.Involved==f.Offender && l.Candidates&(1u<<l.Involved) && l.Step<=f.Step &&
                                 l.InvolvedAt==f.Step && l.Affected==f.Victim && (l.Spot-f.At).Len2D()<.001f);
            }
            if(prev.Announced>=0)
            {
                const auto& clock=w.Clock();
                if(w.Half<=2 && clock.Ticks>=18000+clock.Target && clock.Announced>=0)
                {
                    const int wait=clock.Ticks-18000-clock.Target;
                    const char* label=clock.Whistle!=prev.Whistle?w.WhistleReasonName(clock.Whistle):
                        clock.ExitCounter!=prev.ExitCounter?"counter":clock.ExitThreat!=prev.ExitThreat?"second":
                        clock.ExitReversal!=prev.ExitReversal?"direction":clock.AttacksKept!=prev.AttacksKept?"keep":nullptr;
                    if(label)
                    {
                        const int t=side>=0?side:0;
                        const auto& claim=read.Claim[t];
                        ends<<seed<<','<<w.Half<<','<<now<<','<<wait<<','<<label<<','<<lastTouch<<','<<x<<','<<vx<<','
                            <<read.Advantage<<','<<claim.Player<<','<<claim.Point.X<<','<<side<<'\n';
                    }
                }
            }
        }
        assert(w.Phase==EMatchPhase::FullTime && steps>=660*60 && (w.Half==2 || (cup && w.Half==4)) && !ref.Advantage() && ref.ToBook.empty());
        audit.write(ledger,seed);
        positions.write(views,seed,CrewAudit::tracks<FSimMatchWorld>());
        const auto &h=w.TeamStats[0],&a=w.TeamStats[1];
        assert(h.Advantages+a.Advantages==h.AdvantagesPlayed+a.AdvantagesPlayed+h.AdvantagesRecalled+a.AdvantagesRecalled);
        const auto countEvent=[&](const char* kind) {
            return std::count_if(w.Timeline.begin(),w.Timeline.end(),[&](const auto& e) {return e.Type==kind;});
        };
        assert(h.DisallowedGoals+a.DisallowedGoals==countEvent("DISALLOWED") && scored<=countEvent("DISALLOWED"));
        assert(h.Advantages+a.Advantages==countEvent("ADVANTAGE"));
        assert(h.AdvantagesRecalled+a.AdvantagesRecalled==countEvent("RECALL"));
        const auto wait=[&](int i){ const auto& x=w.Periods[i]; return x.Ticks-18000-x.Target; };
        assert(wait(0)>=0 && wait(1)>=0);
        if (w.Half==4)
        {
            for (int i=2;i<4;++i)
                assert(w.Periods[i].Ticks>=6000+w.Periods[i].Target);
            assert(w.Shootout.Started==(w.HomeGoals==w.AwayGoals));
            if (w.Shootout.Started) assert(w.Shootout.Series.Winner>=0);
        }
        int saves=0;
        for(const auto& p:w.PlayerStats)saves+=p.Saves;
        games<<seed<<','<<steps/60.<<','<<w.HomeGoals+w.AwayGoals<<','<<a.Shots+h.Shots<<','
            <<a.PassesAttempted+h.PassesAttempted<<','<<a.Fouls+h.Fouls<<','<<a.YellowCards+h.YellowCards<<','
            <<a.RedCards+h.RedCards<<','<<a.Offsides+h.Offsides<<','<<a.Corners+h.Corners<<','<<pk<<','
            <<candidates<<','<<targeted<<','<<near<<','<<delays<<','<<a.DisallowedGoals+h.DisallowedGoals<<','<<checks<<','<<defShots<<','
            <<a.Advantages+h.Advantages<<','<<a.AdvantagesPlayed+h.AdvantagesPlayed<<','<<a.AdvantagesRecalled+h.AdvantagesRecalled
            <<','<<wait(0)<<','<<wait(1)<<','<<saves<<','<<cleared<<','<<scored
            <<','<<tie<<','<<w.HomeGoals<<','<<w.AwayGoals;
        assessmentStats(games,w,countEvent);
        games<<'\n';
    }
}
