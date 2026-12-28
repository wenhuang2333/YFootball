// Rehearse all controlled incidents before the more expensive stadium shots.
#define WITH_EDITOR 1
#include "Match3D/RefereeCases.h"
#include "Match3D/ReplayLens.h"
#include "SimCore/SimMatchCore.cpp"
#include "Fixtures.h"
#include <cassert>
#include <cstdio>

using namespace YSim;

int main(int argc,char** argv)
{
    if (argc!=2) return 2;
    const auto Data=load(argv[1]);
    for (int Script=0;Script<2;++Script)
    {
        FSimMatchWorld W;
        FSimMatchConfig C;
        C.RealDurationMinutes=10; C.RandomSeed=2027;
        const auto& Home=Data.at({433,100});
        const auto& Away=Data.at({433,101});
        start(W,C,Home,Away);
        W.bAutoResumeHalfTime=true;
        auto Tick=[&](){ W.Step(1.f/30.f,{}); };
        for (int I=0;I<85;++I) Tick();
        for (int Stage=0;Stage<(Script?6:11);++Stage)
        {
            constexpr int Order[]={11,12,0,13,1,14};
            const int Which=Script?Order[Stage]:Stage;
            FOfficialReview::Begin(W,Which);
            bool Shot=false;
            const auto Beginning=W.Ref.Log.size();
            if (Which==2) assert(W.Ref.Advantage() && W.Ref.Crew[0].Gesture==Laws::Signal::Advantage);
            const auto Base=W.WorldStep();
            for (int I=1; I<=(Which==6?326:226);++I)
            {
                Tick();
                if ((Which==12 || Which==14) && I<=27)
                {
                    assert(W.Phase==EMatchPhase::LivePlay);
                    if (I<27) FOfficialReview::Approach(W,I);
                    else FOfficialReview::Contact(W);
                }
                if (I==29 && Which==14)
                {
                    std::array<Vec3,26> cast{};
                    for (const auto& P:W.Players) cast[P.Index]=P.Pos;
                    assert(ReplayLens::ClearSight(W.Ref.Crew[0].Pos,{cast[15],cast[9]},
                        cast,0x3fffffu,15,9));
                }
                if (I==143 && Which==6) assert(W.Ref.Countdown()>0);
                if (I==63 && Which==8) assert(W.Players[15].bSentOff);
                if (!Shot && W.RestartStage==ERestartStage::FadeOut && W.RestartTicks<=12)
                {
                    Shot=true;
                    std::printf("case=%d time=%u key=%u phase=%d kind=%d cause=%s cards=%d-%d goal=%d net=%d\n",Which,W.WorldStep()-Base,
                        W.Ref.SignalStep-Base,int(W.Phase),int(W.SetPieceType),Laws::Description(W.Ref.LastReason),
                        W.TeamStats[1].YellowCards,W.TeamStats[1].RedCards,W.HomeGoals,W.GoalNet.End);
                    std::fflush(stdout);
                    if (Which==11) assert(W.Phase==EMatchPhase::GoalScored && W.HomeGoals==1 && W.GoalNet.End==1 && W.Ref.GoalChecked);
                    if (Which==13)
                    {
                        assert(W.Ref.DisallowedGoal && W.Ref.Indirect && W.HomeGoals==1 && W.Ref.Review.Involved==9);
                        assert(W.GoalNet.End==1 && W.GoalNet.Touched && !W.GoalNet.Points.empty());
                        assert(W.TeamStats[0].DisallowedGoals==1);
                    }
                    if (Which==12 || Which==14)
                    {
                        assert(W.Ref.LastReason==Laws::Reason::Charge && W.bIsPenaltyKick==(Which==14));
                        assert(W.TeamStats[0].PenaltiesWon==int(Which==14));
                    }
                    if (Which==0) assert(W.Ref.LastReason==Laws::Reason::OffsideTouch && W.Ref.Review.Defender==12);
                    if (Which==6) assert(W.Ref.LastReason==Laws::Reason::KeeperDelay);
                }
                if (Script && Shot && W.RestartStage==ERestartStage::Ready) break;
            }
            if (Which!=2) assert(Shot);
            if (Which==13) assert(W.GoalNet.End==0 && W.HomeGoals==1);
            if (Which==2)
            {
                bool Played=false;
                for(size_t N=Beginning;N<W.Ref.Log.size();++N)
                    if(W.Ref.Log[N].Outcome==Laws::Call::Realised && W.Ref.Log[N].F.Why==Laws::Reason::Charge)
                        Played=true;
                assert(Played);
            }
            std::printf("verified script=%d stage=%d case=%d\n",Script,Stage,Which);
        }
        W.Half=2;
        W.HomeAttackDir=-1;
        W.ReviewPeriodEnd();
        assert(W.Phase==EMatchPhase::FullTime);
        const auto Stats=W.PlayerStats.size(), Entries=W.Timeline.size();
        const int Goals=W.HomeGoals;
        int32_t beforeMvp=-1,beforeHome=-1;
        W.RecomputeRatingsAndMVP(beforeMvp,beforeHome);
        const auto players=W.PlayerStats;
        const FSimTeamStats summaries[]={W.TeamStats[0],W.TeamStats[1]};
        W.ReleasePlaybackData();
        int32_t afterMvp=-1,afterHome=-1;
        W.RecomputeRatingsAndMVP(afterMvp,afterHome);
        assert(afterMvp==beforeMvp && afterHome==beforeHome);
        assert(W.GetTacticalState().DecisionSerial==0 && W.Ref.Log.capacity()==0 && W.Reserves[0].capacity()==0 && W.Reserves[1].capacity()==0);
        for (size_t i=0;i<players.size();++i)
        {
            const auto& p=W.PlayerStats[i];
            assert(players[i].PlayerId==p.PlayerId && players[i].RatingBreakdown.Rating==p.RatingBreakdown.Rating);
            assert(players[i].ZoneHeat==p.ZoneHeat && players[i].Goals==p.Goals && players[i].RedCards==p.RedCards);
        }
        for (int Team:{0,1})
        {
            const auto& Total=W.TeamStats[Team];
            const auto& Before=summaries[Team];
            assert(Before.Fouls==Total.Fouls && Before.YellowCards==Total.YellowCards && Before.RedCards==Total.RedCards);
            assert(Before.PenaltiesWon==Total.PenaltiesWon && Before.DisallowedGoals==Total.DisallowedGoals);
            assert(Before.Advantages==Total.Advantages && Total.Advantages==Total.AdvantagesPlayed+Total.AdvantagesRecalled);
        }
        assert(!W.BallEventSerial() && !W.DecisionTraceSerial() && W.Ref.Log.empty());
        assert(W.HomeGoals==Goals && Stats>=22 && W.PlayerStats.size()==Stats && Entries==W.Timeline.size());
        assert(W.GoalNet.Points.empty() && W.Ref.Review.Involved<0);
        start(W,C,Home,Away);
        assert(!W.HomeGoals && !W.AwayGoals && !W.Ref.Abandoned && W.Ref.Log.empty() && !W.Shootout.Started);
    }
    std::puts("Rehearsal and clean restart passed.");
}
