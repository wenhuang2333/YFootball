// Standalone deterministic tests. The 3D renderer is intentionally absent.
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <limits>
#include <vector>
#include <string>
#include <algorithm>
#define private public
#include "SimCore/SimMatchCore.h"
#undef private
#include "SimCore/SimMatchCore.cpp"

using namespace YSim;
using T=EStrikeTechnique;
using F=EStrikeFamily;
bool Near(float a,float b,float tolerance=.0001f){return std::abs(a-b)<tolerance;}
FSimMatchWorld Strike(T tech,float skill,bool left=false,bool shot=false,bool cancel=false,float yaw=0,
                       float side=0,float offset=0,float impact=0,int team=0,unsigned seed=60812)
{
    FSimMatchWorld w;
    w.RngState=seed;
    w.Config.bHumanControlsHome=false;
    w.Phase=EMatchPhase::LivePlay;
    int id=team*11+1;
    float s=team?-1.f:1.f;
    for(int i=0;i<22;++i){
        auto& p=w.Players[i];
        p.Index=i;p.Team=i/11;p.Slot=i%11;p.DecisionTimer=4;
        p.Pos={-30.f+float(i),22.f,0};
    }
    auto& p=w.Players[id];
    p.Profile.LeftFoot=left;
    p.Profile.StrikeSkills.Set(StrikePose(tech).Family,skill);
    p.NextTechnique=tech;
    p.Pos={24.f*s,0,0};
    p.FacingYawRad=yaw+(team?PI_F:0.f);
    p.Vel={1,side,0};
    w.Players[id+1].Pos=p.Pos+Vec3(18.f*s,0.f,0.f);
    w.Ball.OwnerIdx=id;
    w.Ball.Pos=p.Pos+Vec3(.44f*s,left?-.16f*s:.16f*s,BallRadius);
    if(shot)w.ExecuteShot(p,{s,0,0},.71f,1.6f);
    else w.ExecutePass(p,{s,0,0},false,false,.58f,1.4f);
    int n=p.WindTicks;
    assert(n>=10 && p.NextTechnique==T::Auto && !p.AccuracySerial);
    auto v=p.ExitVelocity,spin=p.ExitSpin;
    const auto rng=w.RngState;
    for(int j=0;j<n;++j){
        assert(!p.AccuracySerial && !p.StrikeSerial);
        if(j==n-1){
            if(cancel)p.StunTimer=.25f;
            if(offset)w.Ball.Pos.Y+=offset;
            if(impact){p.ImpactLoad=impact;p.BraceTime=.26f;}
        }
        w.StepAllPlayers(SimFixedDt,{});
    }
    if(cancel){
        assert(!p.AccuracySerial && !p.StrikeSerial && p.PendingStrike.Style==T::Auto);
        return w;
    }
    assert(p.AccuracySerial==1 && p.StrikeSerial==1 && p.PendingStrike.Style==T::Auto);
    assert((shot?w.HomeShots+w.AwayShots:w.HomePasses+w.AwayPasses)==1);
    assert(Near(w.Ball.Vel.Len(),v.Len()) && Near(w.Ball.Vel.Z,v.Z) && Near(w.Ball.Spin.Len(),spin.Len()));
    const auto angle=std::atan2(v.X*w.Ball.Vel.Y-v.Y*w.Ball.Vel.X,Vec3::Dot2D(v,w.Ball.Vel))*180.f/PI_F;
    assert(Near(angle,p.LastAccuracy.AppliedDeg));
    assert(rng==w.RngState);
    return w;
}

void TestGroundContact()
{
    // A ready command is fixed. Only the player's stance and ball side change.
    for(bool left:{false,true})for(int end:{0,1}){
        FSimPlayer player;
        player.Index=5;player.Profile.LeftFoot=left;player.WindLength=10;
        const float side=left?-1.f:1.f;
        player.FacingYawRad=end?PI_F-.08f:-.08f;
        const auto yaw=player.FacingYawRad;
        const Vec3 f(std::cos(yaw),std::sin(yaw),0.f),r(-f.Y,f.X,0.f);
        FSimBall ball;ball.OwnerIdx=5;
        auto sample=[&](float x,float y,float angle,int type=1,float speed=12.f,float d=1.1f,
                        ESetPieceType restart=ESetPieceType::None){
            ball.Pos=player.Pos+f*x+r*(side*y)+Vec3(0,0,BallRadius);
            const float kick=yaw-side*angle*(PI_F/180.f);
            ball.Vel={std::cos(kick)*speed,std::sin(kick)*speed,.75f};
            return AuthoredStrike(player,ball,type,d,restart,false);
        };
        for(int mode:{1,3}){
            assert(sample(-.24,.26,-151,mode)==(mode==1?T::HeelPass:T::Backheel));
            assert(sample(.24,-.42,60,mode)==(mode==1?T::RabonaPass:T::RabonaShot));
            assert(sample(.28,.42,-30,mode)==(mode==1?T::OutsidePass:T::OutsideDrive));
            const auto normal=sample(.44,.16,0,mode);
            assert(StrikePose(normal).Family==F::Ground);
            assert(sample(.24,.42,60,mode)==normal);
            assert(sample(-.24,.26,-151,mode,12.f,6.f)==normal);
            assert(sample(.24,-.42,60,mode,12.f,5.f)==normal);
        }
        assert(sample(.54,.14,18,3)==T::Poke);
        assert(sample(.24,-.42,60,1,12.f,1.1f,ESetPieceType::KickOff)==T::KickOff);
        assert(sample(.24,-.42,60,1,12.f,1.1f,ESetPieceType::FreeKick)==T::FreeShort);
        assert(sample(-.24,.26,-151,1,22.f)==T::DrivenPass);
        assert(sample(-.24,.26,-151,3,30.f)==T::Drive);
        assert(sample(-.24,.26,-151,1)==T::HeelPass);
        const auto faced=StrikeApproach(player,ball,T::HeelPass,{},1.f,false);
        const auto reverse=StrikeApproach(player,ball,T::Inside,{},1.f,false);
        assert(faced.TurnDeg<.1f && reverse.TurnDeg>75.f);
        assert(EvaluateStrike(faced,{}).ExtraHalfAngleDeg>0.f);
        player.Profile.bIsGK=true;
        assert(sample(-.24,.26,-151,1)!=T::HeelPass);
        player.Profile.bIsGK=false;
        player.NextTechnique=T::Inside;
        assert(sample(-.24,.26,-151,1)==T::Inside);
    }
}
void JointReleaseTests()
{
    int fits=0;
    for(int n=1;n<int(T::Count);++n){
        const auto style=T(n);const auto& pose=StrikePose(style);
        for(float height:{1.6f,1.65f,1.8f,1.98f,2.08f})for(float mass:{55.f,75.f,108.f}){
            for(float impact:{0.f,.5f,1.f})for(float side:{-1.f,1.f}){
                for(float z:{11.f,pose.HeightCm,pose.HeightCm+17.f}){
                    const auto j=FitStrikeJoints(style,height,mass,44.f,16.f,z,21.f,48.f,impact,side);
                    if(pose.Family==F::Acrobatic || pose.Family==F::Heading){assert(!j.Valid);continue;}
                    assert(j.Valid && j.LegRatio>=0 && j.LegRatio<=1 && j.KneeDeg<=180.01f);
                    FStrikeContext c;c.Style=style;c.Joints=j;c.Impact=impact;c.Roll=1;
                    const auto base=EvaluateStrike(c,{});
                    FStrikeSkills skills;skills.Grant(pose.Family,1);skills.Grant(style,1);
                    assert(std::isfinite(base.Difficulty) && base.Difficulty>=pose.Difficulty && base.Difficulty<=1.f);
                    assert(Near(EvaluateStrike(c,skills).AppliedDeg,.40f*base.AppliedDeg));
                    if(pose.Difficulty>0.f)assert(EvaluateStrike(c,skills).AppliedDeg>0);
                    ++fits;
                }
            }
        }
    }
    // Changing a single relative measurement at unchanged aim, strength and contact
    // must be sufficient to change an awkward delivery. Proficiency is capped.
    FStrikeContext c;c.Style=T::HeelPass;c.Roll=1;
    c.Joints=FitStrikeJoints(c.Style,1.8f,75.f,44.f,16.f,11.f,13.f,82.f,0.f,0);
    const auto clean=EvaluateStrike(c,{});
    for(float FStrikeJointFit::* field:{&FStrikeJointFit::PlantCm,&FStrikeJointFit::TrunkDeg,
            &FStrikeJointFit::TwistDeg,&FStrikeJointFit::KneeDeg,&FStrikeJointFit::LegRatio,
            &FStrikeJointFit::CrossCm,&FStrikeJointFit::BeyondReachCm}){
        auto load=c;load.Joints.*field=field==&FStrikeJointFit::LegRatio?.995f:field==&FStrikeJointFit::KneeDeg?172.f:54.f;
        assert(EvaluateStrike(load,{}).AppliedDeg>clean.AppliedDeg);
    }
    auto near=c,far=c;
    near.Style=far.Style=T::Backheel;
    near.Joints=FitStrikeJoints(near.Style,1.8f,75.f,44.f,16.f,11.f,13.f,80.f,0.f,0);
    far.Joints=FitStrikeJoints(far.Style,1.8f,75.f,44.f,16.f,24.f,13.f,80.f,0.f,0);
    assert(near.Joints.KneeDeg>far.Joints.KneeDeg+10.f);
    assert(!FitStrikeJoints(T::Auto,1.8f,75.f,44.f,16.f,11.f,15.f,82.f,0.f,0).Valid);
    assert(!FitStrikeJoints(T::Inside,NAN,75.f,44.f,16.f,11.f,15.f,82.f,0.f,0).Valid);
    printf("joint release trials=%d, seven independent geometry probes\n",fits);
}
void Units()
{
    JointReleaseTests();
    TestGroundContact();
    FStrikeContext c;
    FStrikeSkills s;
    for(int i=1;i<int(T::Count);++i){
        c.Style=T(i);c.Roll=1;
        const auto a=EvaluateStrike(c,{});
        assert(a.Style==T(i) && std::isfinite(a.AppliedDeg));
        if(StrikePose(T(i)).Difficulty>0)assert(a.ExtraHalfAngleDeg>0);
        else assert(a.Tier==EPrecisionTier::Clean && a.AppliedDeg==0);
    }
    c.Style=T::HeelPass;
    const auto base=EvaluateStrike(c,{});
    float last=base.ExtraHalfAngleDeg;
    for(int i=0;i<=100;++i){
        s.Set(F::Heel,i*.01f);
        const auto a=EvaluateStrike(c,s);
        assert(a.Tier==base.Tier && a.Relief<=.6001f);
        assert(a.ExtraHalfAngleDeg<=last+.00001f && a.ExtraHalfAngleDeg>=base.ExtraHalfAngleDeg*.3999f);
        last=a.ExtraHalfAngleDeg;
    }
    s.Grant(F::Heel,1.3f);s.Grant(F::Heel,.82f);s.Grant(F::Heel,1.f);
    assert(Near(EvaluateStrike(c,s).ExtraHalfAngleDeg,base.ExtraHalfAngleDeg*.4f));
    s.Set(F::Heel,.5f);s.Grant(T::HeelPass,.85f);s.Grant(T::HeelPass,.26f);
    assert(Near(s.Get(T::HeelPass),.85f) && Near(s.Get(T::Backheel),.5f));
    assert(Near(EvaluateStrike(c,s).Relief,.51f));
    s.Grant(T::HeelPass,1.45f);s.Grant(F::Heel,2.f);
    assert(Near(EvaluateStrike(c,s).ExtraHalfAngleDeg,base.ExtraHalfAngleDeg*.4f));
    s.Set(T::HeelPass,0.f);
    s.Set(F::Heel,-1.f);s.Grant(F::Outside,1);
    assert(EvaluateStrike(c,s).ExtraHalfAngleDeg==base.ExtraHalfAngleDeg);
    s.Set(F::Heel,std::numeric_limits<float>::quiet_NaN());
    assert(EvaluateStrike(c,s).ExtraHalfAngleDeg==base.ExtraHalfAngleDeg);
    c.Style=T::Inside;c.Roll=1;
    assert(!EvaluateStrike(c,s).AppliedDeg);
    for(float FStrikeContext::*member:{&FStrikeContext::TurnDeg,&FStrikeContext::LateralMps,
            &FStrikeContext::Impact,&FStrikeContext::OffsetCm,&FStrikeContext::HeightErrorCm,&FStrikeContext::IncomingMps}){
        c.*member=90.f;assert(EvaluateStrike(c,s).AppliedDeg>0);c.*member=0;
    }
    c.Style=T::Bicycle;c.Roll=-1;
    assert(EvaluateStrike(c,s).Tier==EPrecisionTier::Extreme && EvaluateStrike(c,s).AppliedDeg<0);
    c.Style=T::Count;assert(!EvaluateStrike(c,s).AppliedDeg);
    for(bool shot:{false,true})for(bool left:{false,true})for(int team:{0,1}){
        const int i=1+team*11;
        const T clean=shot?T::Drive:T::Inside;
        const T difficult=shot?T::OutsideDrive:T::RabonaPass;
        auto a=Strike(clean,0,left,shot,false,0,0,0,0,team);
        auto b=Strike(difficult,0,left,shot,false,0,0,0,0,team);
        auto d=Strike(difficult,1,left,shot,false,0,0,0,0,team);
        assert(!a.Players[i].LastAccuracy.AppliedDeg);
        assert(b.Players[i].LastAccuracy.ExtraHalfAngleDeg>0);
        assert(Near(b.Players[i].LastAccuracy.AppliedDeg*.4f,d.Players[i].LastAccuracy.AppliedDeg));
        assert(a.RngState==b.RngState && b.RngState==d.RngState);
        assert(a.Players[i].WindLength==b.Players[i].WindLength);
        assert(Strike(difficult,0,left,shot,false,0,0,0,0,team).Ball.Vel.Y==b.Ball.Vel.Y);
    }
    Strike(T::HeelPass,0,false,false,true);
    const auto low=Strike(T::Bicycle,0,false,true);
    assert(low.Players[1].LastAccuracy.Style!=T::Bicycle);
    const auto wrong=Strike(T::HeelPass,0,false,true);
    assert(wrong.Players[1].LastAccuracy.Style!=T::HeelPass);
    FSimPlayer direct;direct.NextTechnique=T::Bicycle;direct.Index=0;
    FSimBall high;high.OwnerIdx=-1;high.Pos.Z=StrikePose(T::Bicycle).HeightCm*.01f;
    assert(AuthoredStrike(direct,high,3,2,ESetPieceType::None,false)==T::Bicycle);
    assert(AuthoredStrike(direct,high,1,2,ESetPieceType::ThrowIn,false)==T::Auto);
    high.Pos.Z=BallRadius;
    FSimPlayer keeper;
    keeper.Profile.bIsGK=true;
    keeper.WindLength=10;
    FSimBall still;still.Pos.Z=BallRadius;still.Vel={9.f,0,0};
    assert(AuthoredStrike(keeper,still,1,5,ESetPieceType::GoalKick,false)==T::Inside);
    assert(AuthoredStrike(keeper,still,2,5,ESetPieceType::GoalKick,false)==T::GoalKick);
    assert(AuthoredStrike(keeper,still,1,5,ESetPieceType::KickOff,false)==T::KickOff);
    assert(AuthoredStrike(keeper,still,1,5,ESetPieceType::None,false)==T::DeflectPass);
    still.Vel.X=21.f;
    assert(AuthoredStrike(keeper,still,1,5,ESetPieceType::GoalKick,false)==T::DrivenPass);
    assert(AuthoredStrike(direct,high,3,2,ESetPieceType::None,false)!=T::Bicycle);
    auto test=[](float yaw,float side,float miss,float impact){
        return Strike(T::Inside,0,false,false,false,yaw,side,miss,impact).Players[1].LastAccuracy;
    };
    assert(test(PI_F,0,0,0).Instability>test(0,0,0,0).Instability);
    assert(test(0,6,0,0).Instability>0 && test(0,0,.29f,0).Contact>0 && test(0,0,0,.76f).Instability>0);
    assert(Strike(T::RabonaPass,0,false,true).Players[1].LastAccuracy.Style!=T::RabonaPass);
    for(T t:{T::Inside,T::OutsidePass,T::HeelPass,T::RabonaPass,T::OutsideDrive,T::HalfVolley,T::Bicycle}){
        FStrikeContext p;p.Style=t;p.Roll=1;
        FStrikeSkills skilled;skilled.Set(StrikePose(t).Family,1);
        auto a=EvaluateStrike(p,{});
        printf("neutral %s tier=%d difficulty=%.4f extra=%.4f max_skill=%.4f\n",
               StrikePose(t).Name,int(a.Tier),a.Difficulty,a.ExtraHalfAngleDeg,EvaluateStrike(p,skilled).ExtraHalfAngleDeg);
    }
}
// Compact per-contact trace. Group simulation ticks into different display-frame cadences.
std::vector<std::array<float,8>> AtRate(int fps,unsigned seed)
{
    FSimMatchWorld w;
    FSimMatchConfig cfg;
    cfg.bHumanControlsHome=false;cfg.RandomSeed=seed;cfg.RealDurationMinutes=2;
    w.Initialize(cfg,{},{},{},{});w.bAutoResumeHalfTime=true;
    std::array<uint32_t,22> previous{};
    std::vector<std::array<float,8>> events;
    for(int i=0;w.Phase!=EMatchPhase::FullTime && i<600*fps;++i){
        w.Step(1.f/fps,{});
        for(auto& p:w.Players)if(previous[p.Index]!=p.AccuracySerial){
            assert(++previous[p.Index]==p.AccuracySerial);
            auto& a=p.LastAccuracy;
            events.push_back({float(p.Index),float(p.AccuracySerial),float(a.Style),float(a.Tier),a.Difficulty,
                              a.ExtraHalfAngleDeg,a.AppliedDeg,a.Relief});
        }
    }
    assert(w.Phase==EMatchPhase::FullTime && !events.empty());
    // Two actors releasing on the same render frame are visited in squad order.
    std::sort(events.begin(),events.end());
    return events;
}
int main(){
    Units();
    for(unsigned seed:{2027,400,302}){
        const auto reference=AtRate(60,seed);
        for(int fps:{30,120})assert(AtRate(fps,seed)==reference);
        printf("same strike metrics at 30/60/120 fps seed=%u n=%zu\n",seed,reference.size());
    }
    printf("checks passed\n");
    // Neutral reference profiles for the local artwork index. The actual release
    // record includes the other contact and balance terms as well.
    for(int i=1;i<int(T::Count);++i){
        FStrikeContext C;C.Style=T(i);C.Roll=1.f;
        const auto& Pose=StrikePose(C.Style);
        const auto A=EvaluateStrike(C,{});
        FStrikeSkills S;S.Set(C.Style,1.f);
        const auto B=EvaluateStrike(C,S);
        printf("profile,%s,%d,%.6f,%.6f,%.6f\n",Pose.Name,int(A.Tier),A.Difficulty,A.ExtraHalfAngleDeg,B.ExtraHalfAngleDeg);
    }
    // Compare the same delivery in four repeatable circumstances. These rows
    // are synthetic samples from the shipping evaluator, never fixture counts.
    for(int i=1;i<int(T::Count);++i){
        const auto& pose=StrikePose(T(i));
        float floor=0;
        for(int scenario=0;scenario<4;++scenario){
            FStrikeContext c;
            c.Style=T(i);c.Roll=1;
            if(scenario&1){c.TurnDeg=76.f;c.LateralMps=4.6f;c.Impact=.47f;}
            if(scenario&2){c.OffsetCm=14.f;c.HeightErrorCm=7.f;c.IncomingMps=15.f;}
            const auto base=EvaluateStrike(c,{});
            // Compare three measured builds in addition to the reference body. Only
            // upright kicks have this two-foot stance. Keep the release circumstances
            // fixed within each column so the differences come from the joint fit.
            if(pose.Family!=F::Heading && pose.Family!=F::Acrobatic){
                for(float h:{1.65f,1.8f,1.98f}){
                    const float mass=75.f*(h*h/3.24f);
                    auto actual=c;
                    const float z=pose.HeightCm>32.f?pose.HeightCm:11.f;
                    actual.Joints=FitStrikeJoints(c.Style,h,mass,44.f,16.f+c.OffsetCm,z+c.HeightErrorCm,
                        pose.Shot?23.f:12.f,88.f,c.Impact,1.f);
                    const auto& fit=actual.Joints;
                    assert(fit.Valid);
                    const auto live=EvaluateStrike(actual,{});
                    assert(live.Difficulty>=pose.Difficulty);
                    FStrikeSkills maximum;maximum.Grant(c.Style,1.f);
                    const auto limit=EvaluateStrike(actual,maximum);
                    assert(Near(live.ExtraHalfAngleDeg*.4f,limit.ExtraHalfAngleDeg));
                    printf("build,%s,%d,%d,%.2f,%.3f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.3f,%.3f,%.3f,%.3f,%.5f,%.3f,%.3f,%.3f\n",
                        pose.Name,scenario,int(live.Tier),h,mass,live.Anatomy,live.Instability,live.Contact,
                        live.Difficulty,live.ExtraHalfAngleDeg,limit.ExtraHalfAngleDeg,fit.PlantCm,
                        fit.TrunkDeg,fit.TwistDeg,fit.KneeDeg,fit.LegRatio,fit.CrossCm,fit.BeyondReachCm,z+c.HeightErrorCm);
                }
            }
            if(!scenario)floor=base.ExtraHalfAngleDeg;
            assert(base.ExtraHalfAngleDeg>=floor && base.Difficulty>=0 && base.Difficulty<=1);
            assert(base.Tier==EPrecisionTier::Clean ? !base.Difficulty : base.Difficulty>0);
            assert(Near(base.Difficulty,StrikeUnit(base.Anatomy+base.Instability+base.Contact)));
            float previous=base.ExtraHalfAngleDeg;
            for(int level=0;level<=100;++level){
                FStrikeSkills skills;
                skills.Grant(c.Style,.01f*level);
                skills.Grant(pose.Family,.006f*level);
                auto adjusted=EvaluateStrike(c,skills);
                assert(adjusted.Tier==base.Tier && adjusted.ExtraHalfAngleDeg<=previous+.00001f);
                assert(Near(adjusted.ExtraHalfAngleDeg,base.ExtraHalfAngleDeg*(1-.006f*level)));
                assert(adjusted.ExtraHalfAngleDeg>=.39999f*base.ExtraHalfAngleDeg);
                if(base.Difficulty>0)assert(adjusted.ExtraHalfAngleDeg>0);
                previous=adjusted.ExtraHalfAngleDeg;
            }
            printf("case,%s,%d,%d,%.7f,%.7f,%.7f,%.7f,%.7f,%.7f\n",pose.Name,scenario,int(base.Tier),
                base.Anatomy,base.Instability,base.Contact,base.Difficulty,base.ExtraHalfAngleDeg,previous);
        }
    }
    for(unsigned seed:{2027,17,109,302,61,871,3447,1011,87,400,701,928}){
        FSimMatchWorld w;FSimMatchConfig cfg;
        cfg.bHumanControlsHome=false;cfg.RandomSeed=seed;cfg.RealDurationMinutes=2;cfg.DifficultyTier=2;
        w.Initialize(cfg,{},{},{},{});w.bAutoResumeHalfTime=true;
        std::array<uint32_t,22> seen{};
        for(int t=0;t<25000 && w.Phase!=EMatchPhase::FullTime;++t){
            w.Step(SimFixedDt,{});
            for(const auto& p:w.Players){
                if(seen[p.Index]==p.AccuracySerial)continue;
                assert(++seen[p.Index]==p.AccuracySerial);
                auto& a=p.LastAccuracy;auto& c=p.LastStrikeContext;
                assert(std::isfinite(a.AppliedDeg) && std::fabs(a.AppliedDeg)<=a.ExtraHalfAngleDeg);
                printf("sim,%u,%d,%d,%s,%d,%.4f,%.4f,%.3f,%.3f,%.3f,%.3f,%.4f,%.4f,%d\n",
                    seed,t,p.Index,StrikePose(a.Style).Name,int(a.Tier),a.Anatomy,a.Instability,
                    c.TurnDeg,c.LateralMps,c.OffsetCm,c.HeightErrorCm,a.ExtraHalfAngleDeg,a.AppliedDeg,int(c.SettledRestart));
            }
        }
        assert(w.Phase==EMatchPhase::FullTime);
    }
}
