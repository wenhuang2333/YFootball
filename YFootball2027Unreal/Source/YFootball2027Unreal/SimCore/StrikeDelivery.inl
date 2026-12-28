// Compiled inside YSim. Choice of receiver, shot target, power and possession belongs to SimMatchCore.
static EStrikeTechnique AuthoredStrike(const FSimPlayer& P,const FSimBall& Ball,int Type,
    float Pressure,ESetPieceType Restart,bool Penalty)
{
    using T=EStrikeTechnique;
    const auto V=Ball.Vel.Len2D(),Z=Ball.Vel.Z;
    const auto Bend=Ball.Spin.Z*(P.Profile.LeftFoot?-1.f:1.f);
    const int Role=P.Profile.RoleCode;
    if(Restart==ESetPieceType::ThrowIn)return T::Auto; // existing hand restart uses the pass routine
    if(P.NextTechnique>T::Auto && P.NextTechnique<T::Count){
        const FStrikePose& Requested=StrikePose(P.NextTechnique);
        // Controlled wind-ups settle the ball on the turf. Reserve aerial cues for
        // direct deliveries with a reachable impact height, or for a replay.
        const bool HeightOK=Ball.OwnerIdx==P.Index?Requested.HeightCm<=32.f:
            std::fabs(Ball.Pos.Z*100.f-Requested.HeightCm)<=30.f;
        if(HeightOK && Requested.Shot==(Type==3))return P.NextTechnique;
    }
    if(Penalty)return V>20?T::SpotPower:Z>4?T::Panenka:T::SpotSide;
    if(Restart==ESetPieceType::KickOff)return T::KickOff;
    // A short ground restart from the six-yard box is struck off a stationary
    // ball. Wind duration and exit speed alone do not imply a first-time touch.
    if(Restart==ESetPieceType::GoalKick)
        return Type==2?T::GoalKick:V>17.f?T::DrivenPass:T::Inside;
    if(Restart==ESetPieceType::FreeKick){
        if(Type==1)return T::FreeShort;
        if(Type==3)return Z<1.5f?T::FreeLow:Bend< -4?T::FreeOutside:Bend>4?T::FreeCurl:T::Knuckle;
    }
    if(P.Profile.bIsGK && Type==2)return T::GoalKick;
    // The delivery has already been chosen. Fit a short, pressured ground
    // release to the foot on which the ball actually lies. Do not create a
    // flourish on a restart, a clearance or a high ball.
    if(Restart==ESetPieceType::None && !P.Profile.bIsGK && !P.Clearance && !P.WideCross &&
       (Type==1 || Type==3) && Ball.OwnerIdx==P.Index && Pressure<2.55f && V>3.2f &&
       V<(Type==1?16.5f:23.5f) && std::fabs(Z)<4.f && P.WindLength<=14 &&
       P.Vel.Len2D()<4.8f && P.Pos.Z<.035f && Ball.Pos.Z<.205f){
        const bool Left=P.Profile.LeftFoot;
        const float Sign=Left?-1.f:1.f;
        const Vec3 D=Ball.Pos-P.Pos;
        const float X=std::cos(P.FacingYawRad),Y=std::sin(P.FacingYawRad);
        const float Ahead=D.X*X+D.Y*Y;
        const float Side=(D.Y*X-D.X*Y)*Sign;
        const float Face=WrapAngle(P.FacingYawRad-std::atan2(Ball.Vel.Y,Ball.Vel.X))*(180.f/PI_F)*Sign;
        const T Heel=Type==1?T::HeelPass:T::Backheel;
        const T Wrap=Type==1?T::RabonaPass:T::RabonaShot;
        if(V<(Type==1?14.25f:18.5f) && Ahead<.18f && Ahead>-.61f && Side>-.035f && Side<.62f &&
           std::fabs(std::remainder(Face-StrikeStanceDeg(Heel,false),360.f))<46.f)return Heel;
        if(V<(Type==1?15.35f:21.5f) && Ahead>.115f && Ahead<.58f && Side<-.29f && Side>-.72f &&
           Pressure<1.88f && P.Vel.Len2D()<4.25f &&
           std::fabs(Face-StrikeStanceDeg(Wrap,false))<21.f)return Wrap;
        if(Ahead>.12f && Ahead<.66f && Side>.28f && Side<.74f &&
           Face< -18.f && Face> -55.f)return Type==1?T::OutsidePass:T::OutsideDrive;
        if(Type==3 && Pressure<1.27f && Ahead>.48f && Ahead<.795f && Side>.035f && Side<.255f &&
           std::fabs(Face)<24.f)return T::Poke;
    }
    if(Type==1)return V>17?T::DrivenPass:P.WindLength<=10 && V<11.5f?T::DeflectPass:
        Role==3?T::ScanPass:Role==5 && Pressure<1.3f?T::ReturnPass:T::Inside;
    if(Type==2)return P.WideCross?T::WingCross:Role==2 && V>18.f && Pressure<2.6f?T::ClearLong:
        Z>7?T::SwitchPlay:Bend< -3.f?T::OutsidePass:V<14.2f?T::ChipPass:T::CurlPass;
    return Ball.Pos.Z>.31f?T::HalfVolley:P.Profile.bHasOutsideCurve && Bend< -5.f?T::OutsideDrive:
        V>25?T::Drive:std::fabs(Ball.Spin.Z)>6?T::CurlShot:V<14.f && Z>4.2f?T::ToeLift:
        Role==1?T::Poach:T::Place;
}
static float NearestStrikeOpponent(const FSimMatchWorld& W,const FSimPlayer& P)
{
    float Range=100.f;
    for(const auto& Other:W.Players)if(Other.Team!=P.Team && !Other.Unavailable())
        Range=std::min(Range,(P.Pos-Other.Pos).Len2D());
    return Range;
}
static FStrikeContext StrikeApproach(const FSimPlayer& P,const FSimBall& Ball,EStrikeTechnique Style,
        const Vec3& Incoming,float Roll,bool Settled)
{
    FStrikeContext C;
    C.Style=Style; C.Roll=Roll; C.SettledRestart=Settled;
    const auto F=Ball.Vel.Norm2D();
    // Measure the turn still required for this technique. Facing away from
    // a target can be exactly right for a heel pass. A crossed foot needs
    // an oblique plant and a conventional push pass is nearly square.
    const float Bias=StrikeStanceDeg(Style,P.Profile.LeftFoot);
    const float Target=std::atan2(F.Y,F.X)+Bias*(PI_F/180.f);
    const float Turn=std::fabs(WrapAngle(Target-P.FacingYawRad))*(180.f/PI_F);
    const float Nimble=StrikeUnit(P.Profile.Agility/100.f);
    const float RecoverySeconds=P.WindLength*SimFixedDt;
    C.TurnDeg=std::max(0.f,Turn-RecoverySeconds*(247.f+98.f*Nimble));
    C.LateralMps=std::max(0.f,std::fabs(P.Vel.Y*F.X-P.Vel.X*F.Y)-RecoverySeconds*(7.f+3.75f*Nimble));
    C.Impact=P.BraceTime>0?P.ImpactLoad:0.f;
    C.IncomingMps=Settled?0.f:Incoming.Len()*std::exp(-.086f*float(P.WindLength));
    return C;
}

static void ScatterStrike(FSimPlayer& P,FStrikeContext C,Vec3& Velocity,Vec3& Spin)
{
    C.Impact=std::max(C.Impact,P.BraceTime>0?P.ImpactLoad:0.f);
    P.LastStrikeContext=C;
    P.LastAccuracy=EvaluateStrike(C,P.Profile.StrikeSkills);
    ++P.AccuracySerial;
    if(P.LastAccuracy.AppliedDeg==0.f)return;
    // Reuse the original aim draw. Preserve the horizontal magnitude, launch elevation,
    // spin relative to travel and the match RNG stream. Do not perturb unassisted clean kicks.
    const float Angle=P.LastAccuracy.AppliedDeg*(PI_F/180.f);
    const float Cs=std::cos(Angle),Sn=std::sin(Angle);
    auto Turn=[&](Vec3& V){
        const float Old=V.X;
        V.X=Old*Cs-V.Y*Sn;
        V.Y=Old*Sn+V.Y*Cs;
    };
    Turn(Velocity);
    Turn(Spin);
}

static void ReleaseAccuracy(FSimPlayer& P,const Vec3& Contact,Vec3& Velocity,Vec3& Spin)
{
    FStrikeContext C=P.PendingStrike;
    P.PendingStrike={};
    const auto& Pose=StrikePose(C.Style);
    if(C.Style==EStrikeTechnique::Auto){P.LastAccuracy={};P.LastStrikeContext={};return;}
    const Vec3 F(std::cos(P.FacingYawRad),std::sin(P.FacingYawRad),0);
    const Vec3 Delta=Contact-P.Pos;
    const float Forward=Vec3::Dot2D(Delta,F)*100.f;
    const float Right=(P.Profile.LeftFoot?-1.f:1.f)*(Delta.Y*F.X-Delta.X*F.Y)*100.f;
    // Preserve the solver's 44 x 16 cm plant convention. The contact offset captured from the
    // authored action is already covered by the normal reach of the planted foot. Only count
    // displacement from that convention and the portion beyond comfortable leg extension.
    const float Misplant=std::hypot(Forward-44.f,Right-16.f);
    C.Impact=std::max(C.Impact,P.BraceTime>0?P.ImpactLoad:0.f);
    C.Joints=FitStrikeJoints(C.Style,P.Profile.HeightM,P.Profile.WeightKg,Forward,Right,Delta.Z*100.f,
                            Velocity.Len2D(),P.Stamina,C.Impact,P.ShoulderSide);
    const float LegReserve=std::max(0.f,1.f-(C.Joints.Valid?C.Joints.LegRatio:Pose.LegRatio))*23.f;
    const float Reach=std::hypot(Forward-Pose.ForwardCm,Right+Pose.LeftCm);
    const float Planned=std::hypot(44.f-Pose.ForwardCm,16.f+Pose.LeftCm);
    C.OffsetCm=std::max(0.f,.72f*Misplant+.28f*(Reach-Planned)-LegReserve);
    C.HeightErrorCm=std::max(0.f,std::fabs(Delta.Z*100.f-Pose.HeightCm)-
                           std::min(4.5f,std::fabs(Pose.HeightCm-BallRadius*100.f)));
    ScatterStrike(P,C,Velocity,Spin);
}

static void AerialAccuracy(FSimPlayer& Player,FSimBall& Ball,const Vec3& Incoming,
    EStrikeTechnique Style,float Roll)
{
    auto C=StrikeApproach(Player,Ball,Style,Incoming,Roll,false);
    // An aerial duel uses its own timed contact, without any ground-strike wind-up.
    C.TurnDeg=std::max(0.f,std::fabs(WrapAngle(std::atan2(Ball.Vel.Y,Ball.Vel.X)-
        Player.FacingYawRad))*(180.f/PI_F)-51.f);
    C.IncomingMps=Incoming.Len();
    // The duel trigger precedes the visual apex. A player can step under the dropping
    // ball, bow at the hip, or jump. Only residuals beyond that envelope add scatter.
    const Vec3 ToBall=Ball.Pos-Player.Pos;
    const Vec3 Approach=Incoming-Player.Vel;
    const float ToApex=std::min(.26f,.47f*Player.AirLeapDuration);
    const float T=ClampF(-Vec3::Dot2D(ToBall,Approach)/std::max(.5f,Vec3::Dot2D(Approach,Approach)),0.f,ToApex);
    const Vec3 Closest=ToBall+Approach*T;
    const float Step=std::min(42.f,21.f+Player.Vel.Len2D()*3.4f);
    C.LateralMps=std::max(0.f,std::fabs(Player.Vel.Y*Ball.Vel.Norm2D().X-Player.Vel.X*Ball.Vel.Norm2D().Y)-1.82f);
    C.OffsetCm=std::max(0.f,Closest.Len2D()*100.f-StrikePose(Style).ForwardCm-Step);
    const float RelativeHeight=Ball.Pos.Z+Incoming.Z*T-.5f*GravityZ*T*T-Player.Profile.HeightM+.12f;
    C.HeightErrorCm=100.f*(RelativeHeight-ClampF(RelativeHeight,-.30f,std::max(Player.AirLeapHeight,.56f)+.055f));
    ScatterStrike(Player,C,Ball.Vel,Ball.Spin);
}
