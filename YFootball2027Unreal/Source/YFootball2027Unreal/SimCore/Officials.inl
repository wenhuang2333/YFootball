// The AR at positive Y takes the positive X end. They keep their ends at
// half-time, not their teams. Only the referee can influence the moving ball.
void FSimMatchWorld::ResetOfficials()
{
    Ref.Crew={};
    Ref.Crew[0].Pos={-4.7f,-8.65f,0};
    Ref.Crew[0].Yaw=1.08f;
    Ref.Crew[3].Pos={-1.6f,36.12f,0};
    Ref.Crew[3].Yaw=-PI_F*.5f;
    for (int I:{1,2})
    {
        const float S=I==1?1.f:-1.f;
        Ref.Crew[I].Pos={S*30.f,S*(PitchHalfY+.76f),0};
        Ref.Crew[I].Yaw=-S*PI_F*.5f;
    }
}

void FSimMatchWorld::SetFlag(int Side,Laws::Signal Flag,Vec3 Target,int Ticks)
{
    auto& A=Ref.Crew[Side>0?1:2];
    A.Show(Flag,Ticks,Target);
}

void FSimMatchWorld::SignalRestart()
{
    using K=ESetPieceType;
    using S=Laws::Signal;
    using R=Laws::Reason;
    const float D=Attack(SetPieceTeam);
    const Vec3 Toward(D*PitchHalfX,SetPieceSpot.Y*.7f,0);
    auto& U=Ref.Crew[0];
    const int End=SetPieceSpot.X<0?-1:1;
    const int Touch=SetPieceSpot.Y<0?-1:1;
    if (SetPieceType==K::ThrowIn)
    {
        SetFlag(Touch,S::FlagThrow,Toward);
        U.Show(S::Throw,119,Toward);
    }
    else if (SetPieceType==K::GoalKick)
    {
        SetFlag(End,S::FlagGoalKick,SetPieceSpot);
        U.Show(S::GoalKick,119,SetPieceSpot);
    }
    else if (SetPieceType==K::CornerKick)
    {
        SetFlag(End,S::FlagCorner,SetPieceSpot);
        U.Show(S::Corner,119,SetPieceSpot);
    }
    else if (SetPieceType==K::DroppedBall)
        U.Show(S::Whistle,80,SetPieceSpot);
    else if (bIsPenaltyKick)
        U.Show(S::Penalty,128,SetPieceSpot);
    else if (Ref.Indirect)
    {
        if (Ref.LastReason==R::OffsideTouch || Ref.LastReason==R::OffsideDuel || Ref.LastReason==R::OffsideScreen)
            SetFlag(D<0?1:-1,S::Offside,SetPieceSpot,59);
        U.Show(S::Indirect,140,Toward);
    }
    else U.Show(S::Direct,125,Toward);
}

void FSimMatchWorld::MoveOfficials(float Dt)
{
    using S=Laws::Signal;
    using K=ESetPieceType;
    const bool Live=Phase==EMatchPhase::LivePlay;
    const bool Ready=RestartStage==ERestartStage::Ready || RestartStage==ERestartStage::FadeIn;
    const bool Cut=RestartStage==ERestartStage::Black;
    const bool Interval=Phase==EMatchPhase::HalfTime;
    const bool Placed=Cut || Ready || Phase==EMatchPhase::KickOffWait;
    const Vec3 BallAt=Placed?SetPieceSpot:Ball.Pos;
    const bool Kick=Phase==EMatchPhase::KickOffWait;
    // The fourth official stays at the halfway table, clear of both the
    // technical area and the assistant's lane. Face the touchline to signal.
    auto& Fourth=Ref.Crew[3];
    ++Fourth.Age;
    if (Fourth.Hold>0 && !Cut && --Fourth.Hold==0) Fourth.Gesture=S::None;
    const float Look=Fourth.Gesture==S::Board ? -PI_F*.5f :
        -PI_F*.5f+ClampF((BallAt.X-Fourth.Pos.X)*.014f,-.58f,.58f);
    Fourth.Yaw+=ClampF(WrapAngle(Look-Fourth.Yaw),-2.7f*Dt,2.7f*Dt);
    const int Age=int(WorldStepCounter-Ref.SignalStep);
    const bool Goal=Phase==EMatchPhase::GoalScored && !Ref.DisallowedGoal;
    const bool Deciding=Shootout.InProgress();
    const int Lead=Goal?(Attack(SetPieceTeam)<0.f?1:2):Ref.Crew[1].Gesture!=S::None?1:
        Ref.Crew[2].Gesture!=S::None?2:-1;
    const bool Confirm=Reacting() && Lead>=0 && Age>=4 && Age<43 &&
        Ref.CardSignals.empty() && !Deciding;
    const bool SubSignal=Ref.Crew[1].Gesture==S::FlagSub && Ref.Crew[1].Age<46 && !Cut;
    Sight::Look(Fourth,3,SubSignal?Ref.Crew[1].Pos+Vec3(0,0,1.68f):
        Fourth.Gesture==S::Board?Vec3(0,0,1.6f):Sight::Focus(BallAt),Dt,Cut,SubSignal?1:-1);
    if (Reacting() && !Ref.CardSignals.empty() && Age>=16 && (Age-16)%73==0 && (Age-16)/73<int(Ref.CardSignals.size()))
    {
        const int Id=Ref.CardSignals[(Age-16)/73];
        Ref.Crew[0].Show(Id>0?S::Yellow:S::Red,73,Players[std::abs(Id)-1].Pos);
    }
    if (Ready && Ref.Indirect && Ref.Crew[0].Gesture!=S::Indirect)
        Ref.Crew[0].Show(S::Indirect,180,SetPieceSpot+Vec3(Attack(SetPieceTeam)*24.f,0,0));
    if ((Ready || Kick) && (bIsPenaltyKick || Kick) && PhaseTimer<=1.85f && PhaseTimer>1.85f-Dt)
        Ref.Crew[0].Show(S::Whistle,83,BallAt);
    if (Ref.WallSteps>0) --Ref.WallSteps;
    const auto Limit=[](Vec3 V,float Max) { return V*(Max/std::max(Max,V.Len2D())); };
    for (int I=0;I<3;++I)
    {
        auto& U=Ref.Crew[I];
        const float Sgn=I==1?1.f:-1.f;
        if (!(Cut && U.Gesture==S::FlagSub))
        {
            ++U.Age;
            if (U.Hold>0) --U.Hold;
        }
        if (!U.Hold)
        {
            if (U.Gesture==S::Offside)
            {
                const float Lane=U.Target.Y*Sgn;
                U.Show(Lane>PitchHalfY/3?S::Near:Lane<-PitchHalfY/3?S::Far:S::Middle,92,U.Target);
            }
            else if (U.Gesture!=S::Indirect || !Ref.Indirect || (Live && Ref.Delivery.Taker<0))
                U.Gesture=S::None;
        }
        if (Interval && U.Gesture==S::None) { U.Vel={}; continue; }
        const bool Gesture=U.Gesture!=S::None;
        Vec3 Target;
        if (I>0)
        {
            // The line is the nearer of the ball and the second-last opponent
            // to the goal. No player is assumed to be the last defender.
            int Team=HomeAttackDir==Sgn?0:1;
            float X=OffsideLine(Team);
            if (Placed && (bIsPenaltyKick || SetPieceType==K::CornerKick) && Attack(SetPieceTeam)==Sgn)
                X=PitchHalfX-.10f;
            if (Cut && SetPieceType==K::GoalKick && Attack(SetPieceTeam)!=Sgn) X=PitchHalfX-5.5f;
            if (Live && Ref.Holding>=0 && Attack(Players[Ref.Holding].Team)!=Sgn)
                X=PitchHalfX-16.5f;
            if (Goal && Lead==I && !Placed)
            {
                // Confirm a good goal without a flag, then track back
                // towards halfway until the celebration cuts away.
                X=Age<24?U.Pos.X*Sgn:PitchHalfX-27.f;
                if (U.Gesture!=S::None) { U.Gesture=S::None; U.Hold=0; }
            }
            if (Live && Ball.Vel.X*Sgn>0 && BallAt.X*Sgn>X-2)
                X=std::max(X,Sgn*(BallAt.X+.14f*Ball.Vel.X));
            if (Reacting() && U.Gesture==S::FlagThrow) X=SetPieceSpot.X*Sgn;
            if (Reacting() && U.Gesture==S::FlagCorner) X=PitchHalfX-.3f;
            // Leave space for the corner run-up and for a thrower on this side.
            if (Placed && SetPieceType==K::CornerKick && SetPieceSpot.Y*Sgn>0 && X>48.f)
                X=49.f;
            if (Placed && SetPieceType==K::ThrowIn && SetPieceSpot.Y*Sgn>0 && std::fabs(X-Sgn*SetPieceSpot.X)<1.8f)
                X=std::max(0.f,X-2.1f);
            Target={Sgn*ClampF(X,0.f,PitchHalfX-.10f),Sgn*(PitchHalfY+.76f),0};
            // If the line is reviewed, cover a rebound from the spot.
            // Without that aid, watch both the keeper and ball from the
            // penalty-area intersection. A shoot-out has no rebound.
            if (Deciding && float(Shootout.End)==Sgn)
                Target={Sgn*(PitchHalfX+.30f),Sgn*(GoalHalfY+5.5f),0};
            else if (Deciding)
                Target={0,Sgn*8.55f,0};
            else if (Placed && bIsPenaltyKick && Attack(SetPieceTeam)==Sgn)
                Target=Config.bVideoGoalLine ?
                    Vec3(Sgn*(PitchHalfX-11.f),Sgn*(PitchHalfY+.76f),0) :
                    Vec3(Sgn*(PitchHalfX+.30f),Sgn*(GoalHalfY+16.5f),0);
            else if (!Cut && U.Pos.Y*Sgn<PitchHalfY+.55f)
                Target={Sgn*(PitchHalfX+.30f),Sgn*(PitchHalfY+.85f),0};
        }
        else
        {
            // A continuous diagonal avoids abrupt side changes around midfield.
            // Take a wider view when the ball comes down the same touchline.
            const Vec3 Aim=BallAt+Limit(Ball.Vel*.38f,4.7f);
            const float Side=std::tanh(Aim.X*.068f+Aim.Y*.042f);
            const float Heading=Ball.OwnerIdx>=0?Attack(Players[Ball.OwnerIdx].Team):
                Ball.LastTouchTeam>=0?Attack(Ball.LastTouchTeam):Side;
            Target={ClampF(Aim.X*.84f-Heading*6.7f,-38.f,38.f),
                    ClampF(Aim.Y*.64f-Side*10.75f-1.95f,-25.f,25.f),0};
            if (Placed && !Kick)
            {
                const float D=Attack(SetPieceTeam), Y=SetPieceSpot.Y<0?-1.f:1.f;
                if (bIsPenaltyKick) Target={D*38.5f,-9.8f*D,0};
                else if (SetPieceType==K::FreeKick) Target={D*ClampF(D*BallAt.X+1.7f,-39.f,42.f),
                    ClampF(BallAt.Y-Y*10.5f,-24.f,24.f),0};
                else if (SetPieceType==K::CornerKick) Target={D*33.8f,-Y*6.8f,0};
                else if (SetPieceType==K::GoalKick) Target={-D*23.f,8.f*D,0};
                else if (SetPieceType==K::DroppedBall) Target=U.Pos;
            }
            if (Kick) Target={-4.7f,-8.65f,0};
            if ((!Live && !Placed) || (Gesture && !Live && !Cut)) Target=U.Pos;
            if (Reacting() && !Ref.CardSignals.empty() && Age<44 && !Interval)
            {
                const Vec3 Gap=Players[std::abs(Ref.CardSignals.front())-1].Pos-U.Pos;
                if (Gap.Len2D()>5.f) Target=U.Pos+Limit(Gap,3.6f);
            }
        }
        Vec3 Desired=(Target-U.Pos)*(I?4.8f:1.05f);
        if (I==0 && !Interval && (Live || (Placed && SetPieceType!=K::DroppedBall)))
        {
            auto Yield=[&](Vec3 At,float Space) {
                Vec3 Gap=U.Pos+U.Vel*.23f-At;
                const float R=Gap.Len2D();
                if (R<Space) Desired+=Gap.Norm2D()*((Space-R)*5.75f);
            };
            Desired=Limit(Desired,6.6f);
            // Read the changing sightline at 10 Hz, preserve the preferred
            // side across frames and let avoidance / acceleration win.
            if (Live && !Deciding && !Gesture && Ball.Pos.Z<2.25f)
            {
                Vec3 Move=Limit(Ball.Vel*.28f,4.5f); Move.Z=0.f;
                const Vec3 Contact=Sight::Focus(Ball.Pos)+Move;
                if (WorldStepCounter%6==0) U.SightShift=Sight::Shift(*this,U,Contact);
                const auto To=(Contact-U.Pos).Norm2D();
                Desired+=Vec3(-To.Y,To.X,0.f)*U.SightShift;
            }
            else U.SightShift=0.f;
            const auto Sidestep=[&](Vec3 Relative,Vec3 Velocity,float Width,float Time)
            {
                const float Approach=Vec3::Dot2D(Relative,Velocity);
                if (Approach>=0) return;
                const float T=-Approach/std::max(.01f,Vec3::Dot2D(Velocity,Velocity));
                if (T>Time) return;
                const auto Near=Relative+Velocity*T;
                float Distance=Near.Len2D();
                if (Distance>=Width) return;
                const Vec3 Sideways=Distance>.055f?Near.Norm2D():Vec3(-Velocity.Y,Velocity.X,0).Norm2D();
                Desired+=Sideways*std::min(9.f,(Width-Distance)*3.9f*(1.26f-.48f*T/Time));
            };
            Yield(Ball.Pos+Limit(Ball.Vel*.27f,5.6f),4.15f);
            if (Live && Ball.OwnerIdx<0 && Ball.Vel.Len2D()>2.f)
                Sidestep(U.Pos-Ball.Pos,U.Vel-Ball.Vel,2.55f,.85f);
            if (Live && Ball.OwnerIdx>=0)
            {
                // Read the carrier's body, never the unplayed target or RNG.
                const auto& Owner=Players[Ball.OwnerIdx];
                const Vec3 Heading(std::cos(Owner.FacingYawRad),std::sin(Owner.FacingYawRad),0);
                const auto Gap=U.Pos-Ball.Pos;
                const float Forward=Vec3::Dot2D(Gap,Heading);
                if (Forward>.5f && Forward<15.f)
                    Yield(Ball.Pos+Heading*Forward,Owner.WindTicks>0?4.25f:2.75f);
                Yield(Owner.Pos,5.45f);
            }
            for (const auto& P:Players)
            {
                if (P.Unavailable() || std::fabs(P.Pos.X-U.Pos.X)>8 || std::fabs(P.Pos.Y-U.Pos.Y)>8) continue;
                Yield(P.Pos+P.Vel*.29f,2.05f);
                if (Live) Sidestep(U.Pos-P.Pos,U.Vel-P.Vel,1.3f,.49f);
            }
        }
        const float Speed=I?8.35f:7.38f;
        U.Vel+=Limit(Limit(Desired,Speed)-U.Vel,Dt*(I?12.4f:9.6f));
        U.Pos+=U.Vel*Dt;
        if (!I && Live)
        {
            // Give way at shoulder contact. The official may not push a
            // player off the ball or change which team can reach it first.
            for (const auto& P:Players)
            {
                if (P.Unavailable() || std::fabs(P.Pos.X-U.Pos.X)>.60f || std::fabs(P.Pos.Y-U.Pos.Y)>.60f) continue;
                const Vec3 Gap=U.Pos-P.Pos;
                const float R=Gap.Len2D();
                if (R>=.55f || R<.0001f) continue;
                const Vec3 Normal=Gap.Norm2D();
                U.Pos+=Normal*(.55f-R);
                U.Vel=U.Vel-Normal*std::min(0.f,Vec3::Dot2D(U.Vel,Normal));
            }
        }
        if (Cut && (I || SetPieceType!=K::DroppedBall))
        {
            // Clear a crowded patch once, while hidden. Avoid popping the
            // official into a wall, a taker, or a zonal corner mark.
            if (I==0)
            {
                const auto Origin=Target;
                for (int J=0;J<90;++J)
                {
                    const float A=2.4f*J, Radius=.63f*std::sqrt(float(J));
                    Vec3 Test=Origin+Vec3(std::cos(A),std::sin(A),0)*Radius;
                    if (std::fabs(Test.Y)>32.f || std::fabs(Test.X)>48.f || (Test-BallAt).Len2D()<3.25f) continue;
                    bool Clear=true;
                    for (const auto& P:Players)
                        if (!P.Unavailable() && (P.Pos-Test).Len2D()<2.15f) { Clear=false;break; }
                    if (Clear) { Target=Test; break; }
                }
            }
            U.Pos=Target; U.Vel={};
        }
        U.Pos.Z=U.Vel.Z=0;
        if (I)
        {
            U.Pos.X=Sgn*ClampF(Sgn*U.Pos.X,0,PitchHalfX+.30f);
            U.Pos.Y=Sgn*ClampF(Sgn*U.Pos.Y,GoalHalfY+(Deciding?5.5f:16.5f),PitchHalfY+.86f);
            if (Deciding && float(Shootout.End)!=Sgn)
            {
                U.Pos={0,Sgn*8.55f,0}; U.Vel={};
            }
            else if (Sgn*U.Pos.Y<PitchHalfY+.5f) U.Pos.X=Sgn*(PitchHalfX+.30f);
        }
        U.Stride+=Dt*U.Vel.Len2D()*2.25f;
        const bool Signalling=U.Gesture!=S::None;
        Vec3 Focus=Sight::Focus(BallAt);
        int Partner=-1;
        if (Confirm && (I==0 || I==Lead)) Partner=I?0:Lead;
        if (SubSignal && I==1) Partner=3;
        if (Partner>=0) Focus=Ref.Crew[Partner].Pos+Vec3(0,0,Sight::EyeHeight(Partner));
        else if (Deciding && I && float(Shootout.End)!=Sgn) Focus={0,0,1.2f};
        else if (Signalling && (U.Gesture==S::Yellow || U.Gesture==S::Red || U.Gesture==S::Beckon)) Focus=U.Target+Vec3(0,0,1.4f);
        else if (!Live && !Goal && !Cut && Reacting() && I && Signalling)
            Focus=Ref.Crew[0].Pos+Vec3(0,0,1.6f);
        else if (Placed && bIsPenaltyKick && I && Attack(SetPieceTeam)==Sgn &&
                 (!Config.bVideoGoalLine || Deciding)) Focus={PitchHalfX*Sgn,0,.45f};
        Vec3 Body=(Signalling?U.Target:BallAt)-U.Pos;
        if (!I && AssessmentTicks && Reacting() && !Signalling)
            for (const auto& P:Players)
                if (P.Care.Checking())
                {
                    Focus=P.Pos+Vec3(0,0,.58f);
                    Body=P.Pos-U.Pos;
                    break;
                }
        if (I)
        {
            // During a short run the assistant side-steps facing infield.
            // At full speed open the hips without turning away from play.
            const float Travel=Signalling?0.f:ClampF((std::fabs(U.Vel.X)-2.4f)/5.6f,0.f,1.f);
            const float Angle=std::copysign(1.02f*Travel,U.Vel.X);
            Body={std::sin(Angle),-Sgn*std::cos(Angle),0};
        }
        else if (!Signalling && U.Vel.Len2D()>1.6f)
        {
            const auto To=(Focus-U.Pos).Norm2D();
            const float Bias=U.Vel.Len2D()>5.2f?.7f:.42f;
            Body=To*(1.f-Bias)+U.Vel.Norm2D()*Bias;
        }
        const float Yaw=std::atan2(Body.Y,Body.X);
        U.Yaw=Cut?Yaw:WrapAngle(U.Yaw+ClampF(WrapAngle(Yaw-U.Yaw),-Dt*6.5f,Dt*6.5f));
        Sight::Look(U,I,Focus,Dt,Cut,Partner);
    }
}

// Swept tests are evaluated once per 120 Hz ball segment, before scoring.
// The wall's position, jump and height are shared with the players on screen.
// Entitlement immediately BEFORE interference. A clear pass, an imminent
// restart and a loose ball are distinct. Do not use who won the ricochet.
static int PossessionBeforeContact(const FSimMatchWorld& W,Vec3 Point,Vec3 V)
{
    const int Last=W.Ball.LastTouchTeam;
    const auto& C=W.GetTacticalState().Control;
    const auto Crossing=[](float X,float Speed,float Limit) {
        return std::fabs(Speed)<.5f?99.f:(Limit-std::copysign(1.f,Speed)*X)/std::fabs(Speed);
    };
    const float Goal=Crossing(Point.X,V.X,PitchHalfX+BallRadius);
    const float Side=Crossing(Point.Y,V.Y,PitchHalfY+BallRadius);
    const float Exit=std::min(Goal,Side);
    const auto Time=[&](int Team) {
        const auto& A=C.Claim[Team];
        if (A.Player<0 || A.ClosingOnly || W.Players[A.Player].Unavailable() ||
            A.ContactSec>2.4f || std::fabs(A.Point.X)>PitchHalfX+BallRadius ||
            std::fabs(A.Point.Y)>PitchHalfY+BallRadius) return 99.f;
        const auto Gap=A.Point-Point;
        const auto N=V.Norm2D();
        const float Along=Vec3::Dot2D(Gap,N);
        if (Along<-.5f || (Gap-N*Along).Len2D()>1.f+.06f*Along) return 99.f;
        return A.ContactSec;
    };
    const float Home=Time(0), Away=Time(1);
    if (Exit>=0.f && Exit<.52f && std::min(Home,Away)>Exit+.08f &&
        (Side<Goal || std::fabs(Point.Y+V.Y*Goal)>GoalHalfY+BallRadius))
        return 1-Last;
    if (std::min(Home,Away)<2.4f && !C.Contested && std::fabs(Home-Away)>.19f)
    {
        const int First=Home<Away?0:1;
        if (C.Advantage==First || std::max(Home,Away)>2.4f) return First;
    }
    return Last;
}

// Match the shoulder clip's rise, loaded phase and release. Use swept
// segments below the armpit, never a box covering both shoulders. This
// is an estimate of the action in metres, independent of rendered LOD.
static Laws::ArmContact ReadArmContact(const FSimPlayer& P,Vec3 From,Vec3 To)
{
    using namespace Laws;
    ArmContact Hit;
    const bool Sliding=P.AnimState==EActionAnim::SlideTackle && P.AnimTimer>0.f;
    if ((!Sliding && (P.BraceTime<=0.f || P.ImpactLoad<.25f || std::fabs(P.ShoulderSide)<.2f ||
        (P.StrikeType && P.AnimTimer>.1f) || P.WindTicks)) || P.Profile.bIsGK) return Hit;
    const Vec3 Axis(std::cos(P.FacingYawRad),std::sin(P.FacingYawRad),0);
    const Vec3 Right(-Axis.Y,Axis.X,0);
    const float Height=ClampF(P.Profile.HeightM,1.45f,2.20f);
    const float Age=.46f-(Sliding?P.AnimTimer:P.BraceTime);
    const float Side=Vec3::Dot2D(To-P.Pos,Right)<0.f?-1.f:1.f;
    if (!Sliding && Side*P.ShoulderSide<0.f) return Hit;
    const bool Support=Sliding && Side>0.f;
    const auto Ease=[](float T) { T=ClampF(T,0.f,1.f); return T*T*(3.f-2.f*T); };
    const float Drop=Sliding?Ease(Age/.23f):0.f;
    const float Load=Sliding?Ease(Age/.12f):Ease(Age/.065f)*(1.f-Ease((Age-.18f)/.28f))*P.ImpactLoad;
    const Vec3 Base=P.Pos-Axis*(.20f*Drop);
    const auto Position=[&](float Spread,float Forward,float Z) {
        return Base+(Right*(Side*Spread)+Axis*Forward+Vec3(0,0,Z))*Height;
    };
    // Drop the supporting arm toward the ground in a slide, retaining
    // the free arm on the other side. The shoulder is always excluded.
    const Vec3 Top=Position(.12f,.005f,.757f-.32f*Drop);
    const Vec3 Elbow=Position(.148f+.105f*Load,-.018f,.62f+.081f*Load-(Support?.45f:.31f)*Drop);
    const Vec3 Wrist=Position(.145f+(Support?.073f:.19f)*Load,.047f,
        .461f+.175f*Load-(Support?.595f:.19f)*Drop);
    const Vec3 Flight=To-From;
    const auto Dot=[](Vec3 A,Vec3 B) {return Vec3::Dot2D(A,B)+A.Z*B.Z;};
    const float Length2=Dot(Flight,Flight);
    float Earliest=2.f;
    const auto Sweep=[&](Vec3 Start,Vec3 End,float Radius,bool Upper) {
        const auto Arm=End-Start;
        const float Arm2=Dot(Arm,Arm);
        if (Arm2<.0001f) return;
        const float Reach=Radius+BallRadius;
        // First intersection with the bone capsule, including both caps.
        // The closest approach may already be inside the *next* segment.
        const auto Entry=[&](Vec3 Delta,Vec3 Motion,float Speed2) {
            const float C0=Dot(Delta,Delta)-Reach*Reach;
            if (C0<=0.f) return 0.f;
            const float B0=Dot(Delta,Motion);
            const float Discriminant=B0*B0-Speed2*C0;
            if (Speed2<=1.e-10f || B0>=0.f || Discriminant<0.f) return 2.f;
            return C0/(-B0+std::sqrt(Discriminant));
        };
        const Vec3 Gap=From-Start;
        const float Advance=Dot(Flight,Arm)/Arm2;
        const float Origin=Dot(Gap,Arm)/Arm2;
        const auto Cross=Flight-Arm*Advance;
        float T=Entry(Gap-Arm*Origin,Cross,Dot(Cross,Cross));
        const float Span=Origin+T*Advance;
        if (Span<0.f || Span>1.f) T=2.f;
        T=std::min(T,std::min(Entry(Gap,Flight,Length2),Entry(From-End,Flight,Length2)));
        if (T>1.f || T>=Earliest) return;
        const float Along=ClampF(Origin+T*Advance,0.f,1.f);
        if (Upper && Along<.12f) return;
        const auto Centre=Start+Arm*Along;
        const auto Surface=From+Flight*T-Centre;
        const auto Point=Centre+Surface*(Radius/std::max(.002f,Surface.Len()));
        const float Offset=std::fabs(Vec3::Dot2D(Point-P.Pos,Right));
        if (Point.Z>Top.Z+.008f || Offset<Height*.148f || (Point.Z<P.Pos.Z+.08f && !Support)) return;
        Hit.Part=Upper?ArmPart::Upper:Along>.78f?ArmPart::Hand:ArmPart::Forearm;
        Hit.Point=Point; Hit.Side=Side>0.f?1:-1;
        Hit.Supporting=Support; Hit.Spread=Offset;
        // Bracing close to the body and supporting a fall are natural.
        // Do not infer deliberate movement from the size of the rebound.
        // Judge the projecting surface, including an extended elbow.
        Hit.Enlarged=!Support && Load>.68f && Offset>.226f*Height;
        Earliest=T;
    };
    Sweep(Top,Elbow,.054f,true);
    Sweep(Elbow,Wrist,.047f,false);
    return Hit;
}

bool FSimMatchWorld::FieldContacts(Vec3 From)
{
    using namespace Laws;
    if (Ball.OwnerIdx>=0) return false;
    const Vec3 Delta=Ball.Pos-From;
    const float D2=Vec3::Dot2D(Delta,Delta);
    const auto Near=[&](Vec3 At) {
        return From+Delta*ClampF(Vec3::Dot2D(At-From,Delta)/std::max(.000001f,D2),0.f,1.f);
    };
    for (int Role=0;Role<3 && Ball.LastTouchTeam>=0 && int(WorldStepCounter)-Ref.LastOfficial>34;++Role)
    {
        const auto& U=Ref.Crew[Role];
        if (std::fabs(Ball.Pos.X-U.Pos.X)>1.f || std::fabs(Ball.Pos.Y-U.Pos.Y)>1.f) continue;
        const auto Point=Near(U.Pos);
        const float Radius=BallRadius+(Point.Z<.60f?.13f:.215f);
        if (Point.Z>=1.82f || (Point-U.Pos).Len2D()>=Radius || Ball.Vel.Len2D()<=.7f ||
            std::fabs(Point.X)>PitchHalfX+BallRadius || std::fabs(Point.Y)>PitchHalfY+BallRadius) continue;
        const auto N=(From-U.Pos).Norm2D();
        const float Speed=Vec3::Dot2D(N,Ball.Vel);
        if (Speed>=-.1f) continue;
        const auto Old=Ball.Vel;
        Ref.LastOfficial=WorldStepCounter;
        Ref.ContactAt=Point;
        Ref.ContactRole=Role;
        Ref.ContactLast=Ball.LastTouchTeam;
        Ref.ContactTeam=PossessionBeforeContact(*this,Point,Old);
        // The rebound may immediately reverse the pass or cancel its
        // receiver. Keep the advantage of the team interrupted by contact.
        Ref.CounterAtContact=Ref.ContactTeam>=0 && Ref.ContactTeam<2 && ActiveCounter(Ref.ContactTeam);
        Ball.Pos=U.Pos+N*(Radius+.004f); Ball.Pos.Z=Point.Z;
        Ball.Vel=(Old-N*(1.48f*Speed))*.70f;
        RecordBallEvent(EBallEventKind::Official,-1,Old,Ball.Vel,Point);
        const float D=Attack(Ref.ContactLast);
        Ref.ContactTurn=(Ball.Vel.X-Old.X)*D>3.f || Vec3::Dot2D(Old.Norm2D(),Ball.Vel.Norm2D())<.72f;
        // A rebound can still leave the field. Wait for possession, a
        // demonstrable attack or a direct goal before awarding a drop.
        return false;
    }
    const bool Wall=Ref.WallSteps>0;
    if (!Wall && (Ball.Pos.Z>1.91f || Ball.Vel.Len2D()<3.f ||
        (Ball.Pos.Z<.7f && From.Z<.7f && WorldStepCounter>Ref.SlideUntil))) return false;
    for (auto& P:Players)
    {
        if (P.Unavailable() || P.TouchCooldown>0 || P.Profile.bIsGK || P.Index==Ball.LastTouchPlayerIdx ||
            std::fabs(Ball.Pos.X-P.Pos.X)>1.25f || std::fabs(Ball.Pos.Y-P.Pos.Y)>1.25f) continue;
        const bool InWall=Wall && P.InRestartWall;
        const Vec3 Axis(std::cos(P.FacingYawRad),std::sin(P.FacingYawRad),0);
        const Vec3 Right(-Axis.Y,Axis.X,0);
        const auto Point=Near(P.Pos);
        const float Height=P.Profile.HeightM;
        const float Z=Point.Z-P.Pos.Z-(InWall?P.WallLift():0.f);
        const auto Relative=Point-P.Pos;
        const float Across=std::fabs(Vec3::Dot2D(Relative,Right));
        const float Forward=std::fabs(Vec3::Dot2D(Relative,Axis));
        const bool Body=InWall && Z>=-BallRadius && Z<Height+BallRadius &&
            Across<(Z>Height-.25f?.222f:.342f) && Forward<.29f;
        const auto Evidence=InWall?ArmContact{}:ReadArmContact(P,From,Ball.Pos);
        const bool Arm=Evidence.Part!=ArmPart::None;
        if (!Body && !Arm) continue;
        const Vec3 Old=Ball.Vel;
        const int Last=Ball.LastTouchTeam;
        const auto N=(From-(Arm?Evidence.Point:P.Pos)).Norm2D();
        const float Speed=Vec3::Dot2D(N,Old);
        if (Speed>=0.f) continue;
        if (CheckTouch(P,false)) return true;
        Ball.Vel=(Old-N*(Speed*1.55f))*.62f;
        Ball.Vel.Z=ClampF(Ball.Vel.Z+.85f,.33f,4.2f);
        Ball.Pos=Point+N*.04f;
        P.TouchCooldown=.39f;
        const auto Id=RecordBallEvent(EBallEventKind::BlockDeflect,P.Index,Old,Ball.Vel,Point);
        if (CurrentShotId) AppendShotImpact(CurrentShotId,Id,P.Index,EBallEventKind::BlockDeflect,
                                            EKeeperContactClass::None,Old,Ball.Vel);
        Ball.LastTouchTeam=P.Team; Ball.LastTouchPlayerIdx=P.Index;
        CaptureLine(P,false,Arm?Laws::Intervention::Deflection:ReadIntervention(P,Old,false,false));
        ActivePass.bActive=false; AI.ShapeIn=0;
        AI.ReboundTime=std::max(1.f,PendingShot.TimerSec);
        if (Arm)
        {
            Ref.LastArm=P.Index; Ref.DirectArm=true; Ref.ArmAt=Evidence.Point; Ref.HandContact=WorldStepCounter;
            Ref.Arm=Evidence;
            if (Evidence.Enlarged)
            {
                Laws::Incident F{Reason::Handling,P.Index,-1,Evidence.Point};
                F.Arm=Evidence;
                F.Obvious=PendingShot.bActive && PendingShot.Team!=P.Team && PendingShot.bHitTarget &&
                    std::fabs(Point.X)>PitchHalfX-5.5f && std::fabs(Point.Y)<GoalHalfY;
                F.Promising=Last==1-P.Team && (PendingShot.bActive || IsBreakaway(1-P.Team));
                Incident(F,Last!=P.Team);
            }
            else
            {
                Laws::Incident F{Reason::Handling,P.Index,-1,Evidence.Point};
                F.Arm=Evidence; F.Step=WorldStepCounter;
                LogDecision(F,Call::PlayOn);
            }
        }
        return Phase!=EMatchPhase::LivePlay;
    }
    return false;
}
