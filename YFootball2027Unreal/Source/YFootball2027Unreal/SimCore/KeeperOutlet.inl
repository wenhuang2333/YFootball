// Keep the carried ball inside the area, including when facing a boundary.
// The referee still measures elapsed possession from the original catch.
static void MoveWithCatch(FSimPlayer& P,const FPlayerInputCmd& Cmd,float Dt,float AttackDir)
{
    const Vec3 Stick(Cmd.MoveX,Cmd.MoveY,0);
    const float Amount=std::min(1.f,Stick.Len2D());
    if (Amount<=.1f) { P.Vel={}; return; }
    const float Turn=WrapAngle(std::atan2(Stick.Y,Stick.X)-P.FacingYawRad);
    P.FacingYawRad=WrapAngle(P.FacingYawRad+ClampF(Turn,-7.f*Dt,7.f*Dt));
    const auto Before=P.Pos;
    const float Pace=Cmd.bSprint?3.6f+.016f*P.Profile.Speed:2.65f;
    Tactics::Move(P,Stick.Norm2D()*(Pace*Amount),Dt,1.f);
    constexpr float Margin=.35f;
    const float Side=GoalHalfY+16.5f-Margin;
    P.Pos.X=-AttackDir*ClampF(-AttackDir*P.Pos.X,PitchHalfX-16.5f+Margin,PitchHalfX-Margin);
    P.Pos.Y=ClampF(P.Pos.Y,-Side,Side);
    P.Vel=(P.Pos-Before)*(1.f/Dt);
}

// Open-play delivery. A drawn-back arm has not played the ball. Keep the
// clock, ownership and the eight-second count alive until the release frame.
namespace KeeperOutlet
{
    static Vec3 Centre(const FSimPlayer& P,const FKeeperDelivery& Hand,int Frame)
    {
        const float Height=ClampF(P.Profile.HeightM,1.50f,2.20f)/1.80f;
        const float Width=ClampF(std::sqrt(P.Profile.WeightKg/75.f)/std::sqrt(Height),.88f,1.16f);
        const auto& Track=Hand.Kind==EHandDelivery::Roll?HandTrack::Underarm[std::max(0,Frame)]:
            HandTrack::KeeperThrow[std::max(0,Frame)];
        const float Forward=Track[0]*.001f*Width;
        const float Side=Track[1]*.001f*Width*(P.Profile.LeftFoot?-1.f:1.f);
        const float Mix=Frame<0?1.f+float(Frame)/Hand.Blend():1.f;
        const float T=Mix*Mix*(3.f-2.f*Mix);
        const float Yaw=Hand.StartYaw+WrapAngle(Hand.Yaw-Hand.StartYaw)*T;
        const float C=std::cos(Yaw), S=std::sin(Yaw);
        const auto Loaded=P.Pos+Vec3(C*Forward-S*Side,S*Forward+C*Side,Track[2]*.001f*Height);
        return Hand.Chest+(Loaded-Hand.Chest)*T;
    }

    static bool WithinArea(const FSimMatchWorld& W,const FSimPlayer& P,const FKeeperDelivery& Hand)
    {
        const float End=P.Team?float(W.HomeAttackDir):-float(W.HomeAttackDir);
        // Leave a little room when choosing a motion along the goal line.
        // Actual handling decisions still use the whole ball and the line.
        for(int F=-Hand.Blend();F<=Hand.Marker();++F)
        {
            const auto At=Centre(P,Hand,F);
            if(!Laws::Box(At,End) || At.X*End>PitchHalfX-.06f)return false;
        }
        return true;
    }

    static bool Clear(const FSimMatchWorld& W,const FSimPlayer& P,const FKeeperDelivery& Hand)
    {
        const auto& Receiver=W.Players[Hand.Receiver];
        if(Receiver.Unavailable() || Receiver.StunTimer>.1f || Receiver.Team!=P.Team ||
            (Receiver.Pos-Hand.Target).Len2D()>6.f)return false;
        const bool Low=Hand.Kind==EHandDelivery::Roll;
        const auto From=Centre(P,Hand,Hand.Marker());
        const auto Lane=Hand.Target-From;
        const float Length=Lane.Len2D();
        if(Length<4.f)return false;
        const float Delay=(Hand.Marker()-Hand.Frame)*SimFixedDt;
        for(const auto& Q:W.Players)
        {
            if(Q.Unavailable() || Q.Team==P.Team || Q.StunTimer>.5f)continue;
            const Vec3 V=Q.Pos-From;
            const float Along=ClampF(Vec3::Dot2D(V,Lane)/(Length*Length),0.f,1.f);
            const float ETA=Delay+Length*Along/(Low?11.f:17.f);
            const Vec3 Future=Q.Pos+Q.Vel*std::min(.48f,ETA);
            if((Future-Receiver.Pos).Len2D()<(Low?3.1f:2.7f))return false;
            // The overarm arc clears a close marker in the middle of
            // the lane. A blocker at the hand or at the landing still matters.
            if(!Low && Along>.16f && Along<.60f && Length>18.f)continue;
            const auto Segment=Future-From;
            const float U=ClampF(Vec3::Dot2D(Segment,Lane)/(Length*Length),0.f,1.f);
            if((Segment-Lane*U).Len2D()<1.15f+std::min(1.65f,.91f*ETA))return false;
        }
        return true;
    }
}

bool FSimMatchWorld::PrepareHandDelivery(FSimPlayer& P,const FBallChoice& Choice)
{
    if(HistoricalReplay() || Phase!=EMatchPhase::LivePlay || !P.Profile.bIsGK ||
       Ref.Holding!=P.Index || Ref.HandsRestricted==P.Index || Ref.Rehandle==P.Index ||
       Ref.Delivery.Taker==P.Index || Ball.OwnerIdx!=P.Index || Ball.Pos.Z<.72f ||
       P.Distribution.Declined || P.Distribution.Visible() || P.WindTicks || P.RecoverTime>0.f ||
       Choice.Receiver<0 || Choice.Receiver>=22 || Choice.Receiver==P.Index ||
       Choice.Action==EChoice::Clear || Choice.Action==EChoice::Shoot || Choice.Safety<.56f)return false;
    const Vec3 Lane=Choice.Target-P.Pos;
    const float Length=Lane.Len2D();
    if(Length<6.5f || Length>27.f || Lane.X*Attack(P.Team)<1.4f)return false;
    FKeeperDelivery Hand;
    Hand.Kind=Length<=15.5f?EHandDelivery::Roll:EHandDelivery::Throw;
    if(Hand.Kind==EHandDelivery::Throw && Choice.Safety<.63f)return false;
    Hand.Receiver=Choice.Receiver;
    Hand.Target=Choice.Target;
    Hand.Chest=Ball.Pos;
    Hand.StartYaw=P.FacingYawRad;
    Hand.Yaw=std::atan2(Lane.Y,Lane.X);
    Hand.Frame=-Hand.Blend();
    if(std::fabs(WrapAngle(Hand.Yaw-Hand.StartYaw))>1.30f ||
       Ref.HoldSteps+Hand.Marker()+Hand.Blend()>=478 ||
       !KeeperOutlet::WithinArea(*this,P,Hand) || !KeeperOutlet::Clear(*this,P,Hand))return false;
    P.Distribution=Hand;
    P.HoldTime=SimFixedDt;
    P.StrikeType=0; P.StrikeRestart=ESetPieceType::None;
    P.Clearance=P.WideCross=false;
    P.AnimState=EActionAnim::Idle; P.AnimTimer=0;
    Ball.Vel={}; Ball.Spin={};
    return true;
}

void FSimMatchWorld::AdvanceHandDelivery(FSimPlayer& P,float Noise)
{
    auto& H=P.Distribution;
    P.Vel={};
    // An obstruction while a choice is reversible brings the ball back
    // into the chest. No new catch and no reset of the referee's count.
    if(!H.Returning && H.Frame<H.Marker()-8 && (H.Frame%3==0 || H.Frame==H.Marker()-9) &&
       !KeeperOutlet::Clear(*this,P,H)) H.Returning=true;
    H.Frame+=H.Returning?-1:1;
    H.Frame=std::max(H.Frame,-H.Blend());
    const float T=H.Frame<0?1.f+float(H.Frame)/H.Blend():1.f;
    P.FacingYawRad=H.StartYaw+WrapAngle(H.Yaw-H.StartYaw)*T*T*(3.f-2.f*T);
    Ball.Pos=KeeperOutlet::Centre(P,H,H.Frame);
    if(H.Returning && H.Frame<=-H.Blend())
    {
        H={}; H.Declined=true;
        P.ContactBall=Ball.Pos;
        P.HoldTime=.11f;
        P.DecisionTimer=0.f;
        return;
    }
    if(H.Frame<H.Marker())return;
    if(!Laws::Box(Ball.Pos,-Attack(P.Team),BallRadius) && CheckHands(P))return;
    const bool Roll=H.Kind==EHandDelivery::Roll;
    const float Skill=ClampF((.55f*P.Profile.GKCatching+.45f*P.Profile.ShortPass)/100.f,.30f,.99f);
    const float Error=RandRange(-1.f,1.f)*Noise*(1.12f-.67f*Skill)*(PI_F/180.f);
    const float Distance=(H.Target-Ball.Pos).Len2D();
    const float Aim=std::atan2(H.Target.Y-Ball.Pos.Y,H.Target.X-Ball.Pos.X)+Error;
    const Vec3 Forward(std::cos(Aim),std::sin(Aim),0.f);
    const float Pace=H.ManualPower<0?1.f:ClampF(.72f+.48f*H.ManualPower+.0025f*(P.Profile.Strength-65.f),.66f,1.24f);
    float Travel=0.f;
    if(Roll)
    {
        const float Speed=ClampF(6.7f+Distance*.45f,8.5f,14.1f)*Pace;
        Ball.Vel=Forward*Speed+Vec3(0,0,-1.38f);
        Ball.Spin=Vec3(-Forward.Y,Forward.X,0.f)*(.72f*Speed/BallRadius);
        Travel=Distance/(Speed*.85f);
    }
    else
    {
        Travel=ClampF(Distance/16.4f,.96f,1.70f)/Pace;
        Ball.Spin={Forward.Y*4.f,-Forward.X*4.f,0};
        Vec3 Target=Forward*Distance;
        Target.Z=.33f-Ball.Pos.Z;
        Ball.Vel=PlanFlight(Target,Ball.Spin,Travel,(18.3f+3.5f*Skill)*Pace);
    }
    H.Released=true;
    H.AtRelease=Ball.Pos;
    Ball.OwnerIdx=-1;
    Ball.LastTouchPlayerIdx=P.Index; Ball.LastTouchTeam=P.Team;
    P.HoldTime=0.f; P.TouchCooldown=.28f;
    auto& Plan=AI.Team[P.Team];
    Plan.Directed=H.ManualPower>=0;
    Plan.Passer=P.Index; Plan.Receiver=H.Receiver;
    Plan.PassAge=0.f; Plan.Flight=Travel; Plan.Destination=H.Target;
    AI.ShapeIn=0;
    OnPassReleased(P,Ball.Vel,false);
}
