#pragma once
#include "SimCore/SimMatchCore.h"
#include <algorithm>
#include <cmath>
#include <ostream>

// Same observer for current and previous sources. No peeking at the referee's
// chosen step or tactical plan. Sample every six ticks, aggregate per match.
struct CrewAudit
{
    int sample=0, lost=0, maxLost=0, close=0, slight=0, blocked=0, ballHits=0;
    int nearOwner=0, standingInLane=0, movingToward=0;
    int front=0, facing=0, sprint=0, facingSprint=0, gaze=0, exchanges=0, partial=0;
    float nearest=100.f;
    double distance=0, line=0;
    static void header(std::ostream& out)
    {
        out<<"seed,samples,blocked,partial,maxBlockedSteps,near15,near15Blocked,nearestOwner,"
            "ownerInside06,shootLane,passApproach,hits,ballMetres,lineMetres,arSamples,faceField,"
            "sprints,sprintFaceField,refFacesBall,exchange\n";
    }
    template<class O>
    void observe(const O& main,const YSim::Vec3& aim)
    {
        if constexpr (requires { main.Observing; main.Partner; main.EyeYaw; })
        {
            exchanges+=main.Partner>=0;
            gaze+=std::cos(main.EyeYaw)*aim.X+std::sin(main.EyeYaw)*aim.Y>.57f;
        }
    }
    void tick(const YSim::FSimMatchWorld& w)
    {
        using namespace YSim;
        if (w.WorldStep()%6) return;
        const auto& main=w.Ref.Crew[0];
        if (w.Phase!=EMatchPhase::LivePlay || w.Shootout.Started || !w.IsClockRunning())
        {
            observe(main,{});
            lost=0;
            return;
        }
        ++sample;
        const auto b=w.Ball.Pos;
        const auto Aim=b-main.Pos;
        const float range=Aim.Len2D();
        distance+=range;
        const auto dir=Aim.Norm2D();
        observe(main,dir);
        if (w.Ball.OwnerIdx>=0)
        {
            const auto& owner=w.Players[w.Ball.OwnerIdx];
            const auto gap=main.Pos-owner.Pos;
            nearest=std::min(nearest,gap.Len2D());
            nearOwner+=gap.Len2D()<.6f;
            const Vec3 forward(std::cos(owner.FacingYawRad),std::sin(owner.FacingYawRad),0.f);
            const float x=Vec3::Dot2D(gap,forward);
            if(x>.5f && x<12.f && (gap-forward*x).Len2D()<.84f) ++standingInLane;
        }
        else if (w.Ball.Vel.Len2D()>4.f && b.Z<2.f)
        {
            const auto relative=w.Ball.Vel-main.Vel;
            const float time=-Vec3::Dot2D(Aim,relative)/std::max(.01f,Vec3::Dot2D(relative,relative));
            if(time>0.f && time<.55f && (Aim+relative*time).Len2D()<.73f) ++movingToward;
        }
        // Independent corridor around the line to the ball/contact area.
        float clearance=2.f;
        for(const auto& p:w.Players)
        {
            if(p.bSentOff || p.Index==w.Ball.OwnerIdx) continue;
            const auto gap=p.Pos-main.Pos;
            const float x=Vec3::Dot2D(gap,dir);
            if(x<.18f || x>range-1.05f) continue;
            const float z=1.69f+(std::max(b.Z,.60f)-1.69f)*(x/range)-p.Pos.Z;
            const float top=(p.AnimState==EActionAnim::SlideTackle || p.RecoverTime>.35f)?.60f:p.Profile.HeightM;
            if (z<-.04f || z>top) continue;
            const float radius=z>top-.21f?.155f:z>.77f?.288f:.205f;
            clearance=std::min(clearance,std::fabs(gap.X*dir.Y-gap.Y*dir.X)-radius);
        }
        const bool obscured=clearance<0.f;
        blocked+=obscured;
        partial+=clearance>=0.f && clearance<.10f;
        close+=range<=15.f;slight+=range<=15.f && obscured;
        lost=obscured?lost+6:0;
        maxLost=std::max(maxLost,lost);
        for(int j:{1,2})
        {
            ++front;
            const auto& a=w.Ref.Crew[j];
            const float s=j==1?1.f:-1.f;
            const bool inward=std::sin(a.Yaw)*s<-.40f;
            facing+=inward;
            if(a.Vel.Len2D()>=5.f) { ++sprint; facingSprint+=inward; }
            float x1=-100.f,x2=-100.f;
            for(const auto& p:w.Players)
            {
                if(p.bSentOff || p.Team!=(w.HomeAttackDir==s)) continue;
                const float x=p.Pos.X*s;
                x2=std::max(x2,std::min(x,x1));x1=std::max(x1,x);
            }
            line+=std::fabs(a.Pos.X*s-std::max({x2,b.X*s,0.f}));
        }
    }
    void write(std::ostream& out,unsigned seed,bool observed) const
    {
        out<<seed<<','<<sample<<','<<blocked<<','<<partial<<','<<maxLost<<','<<close<<','<<slight<<','
           <<nearest<<','<<nearOwner<<','<<standingInLane<<','<<movingToward<<','<<ballHits<<','
           <<distance<<','<<line<<','<<front<<','<<facing<<','<<sprint<<','<<facingSprint<<',';
        if(observed) out<<gaze<<','<<exchanges;else out<<',';
        out<<'\n';
    }
    template<typename W> static constexpr bool tracks()
    {
        return requires(W w){ w.Ref.Crew[0].Observing; };
    }
};
