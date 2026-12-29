// Law 11. Sample at the touch, decide at involvement. These points represent
// the goal-side edge of a playable body/stride, never the hands or the arms.
// Keep two frames: an accidental deflection is a new touch for team B and
// must not erase team A's original eligibility.
Laws::Intervention FSimMatchWorld::ReadIntervention(const FSimPlayer& P, Vec3 Incoming,
                                                    bool Aerial, bool Attempt) const
{
    using I=Laws::Intervention;
    const float Toward=-Attack(P.Team);
    const float ToGoal=PitchHalfX-Ball.Pos.X*Toward;
    // A goal-line clearance is a save even if the defender has plenty of
    // time and executes it perfectly. Use the incoming path before the block.
    if (Incoming.X*Toward>.5f && ToGoal>=-BallRadius && ToGoal<19.f)
    {
        const float T=ToGoal/(Incoming.X*Toward);
        const float Y=std::fabs(Ball.Pos.Y+T*Incoming.Y);
        const float Z=Ball.Pos.Z+T*Incoming.Z-.5f*GravityZ*T*T;
        if ((T<1.25f && Y<GoalHalfY+.44f && Z<GoalHeightZ+.34f) ||
            (T<1.7f && DoesShotHitTarget(Ball.Pos,Incoming,int(Toward)))) return I::Save;
    }
    if (!Attempt || P.StunTimer>0 || P.RecoverTime>0) return I::Deflection;
    const auto& From=Ref.Lines[1-P.Team];
    if (From.Passer<0) return I::Attempt;
    const float Time=(WorldStepCounter-From.Step)*SimFixedDt;
    const float Distance=(Ball.Pos-From.Ball).Len2D();
    const Vec3 Axis(std::cos(P.FacingYawRad),std::sin(P.FacingYawRad),0);
    const float Seen=Vec3::Dot2D(Axis,Incoming.Norm2D()*-1.f);
    const float Reach=(P.Pos-Ball.Pos).Len2D();
    const float Height=Ball.Pos.Z-P.Pos.Z;
    const bool Stretch=Reach>(Aerial?.68f:.90f) || (Aerial && Height>P.Profile.HeightM+.48f);
    const bool Surprised=Seen<-.35f && (Time<.66f || Distance<6.f);
    const float Prepare=(Aerial?.34f:.20f)+.009f*ClampF(Incoming.Len()-11.f,0.f,16.f)+
                        (Seen<.18f?.09f:0.f)+(Stretch?.17f:0.f);
    // An instinctive stretch to meet a fast, unexpected ball is not an
    // opportunity to pass, control or clear. The exit velocity is irrelevant.
    if (Time<Prepare || Surprised || (Stretch && Incoming.Len()>19.f) ||
        (Distance<2.5f && Incoming.Len()>9.f)) return I::Deflection;
    return I::Attempt;
}

void FSimMatchWorld::CaptureLine(const FSimPlayer& P,bool Exempt,Laws::Intervention Touch)
{
    Ref.FromHand=-1;
    auto& L=Ref.Lines[P.Team];
    auto& Prior=Ref.Lines[1-P.Team];
    if (Prior.Passer>=0)
    {
        Ref.LastIntervention={WorldStepCounter,Prior.Step,P.Index,Touch,Prior.Candidates};
        if (Laws::KeepsLine(Touch))
        {
            Prior.Via=P.Index; Prior.ViaAt=WorldStepCounter; Prior.ViaKind=Touch;
        }
    }
    if (!Laws::KeepsLine(Touch))
    {
        // Discard the complete frame. Clearing just the mask could turn
        // an old pass into a spurious onside check after a turnover.
        if (Prior.Passer>=0) Prior={};
        if (Ref.LastArm==P.Index) Ref.DirectArm=false;
        if (Ref.CloseReceipt.Involved>=0 && Ref.CloseReceipt.Involved!=P.Index) Ref.CloseReceipt={};
        if (L.Passer>=0 && L.Passer!=P.Index && (L.Active&(1u<<P.Index)) &&
            !(L.Candidates&(1u<<P.Index)) && L.Edge[P.Index]>PitchHalfX/3.f &&
            L.Line-L.Edge[P.Index]<=1.2f && WorldStepCounter-L.Step<=225u)
        {
            Ref.CloseReceipt=L;
            Ref.CloseReceipt.Involved=P.Index;
            Ref.CloseReceipt.InvolvedAt=WorldStepCounter;
            Ref.CloseReceipt.Spot=P.Pos;
        }
    }
    L={};
    L.Passer=P.Index; L.Step=WorldStepCounter; L.Ball=Ball.Pos;
    L.Direction=Attack(P.Team); L.Defender=-1;
    if (!Exempt)
    {
        float Top=-100, Second=-100;
        int Lead=-1;
        for (const auto& A:Players)
        {
            if (A.Unavailable()) continue;
            L.Active|=1u<<A.Index;
            L.Players[A.Index]=A.Pos;
            // World-space estimates shared by headless simulation and every
            // camera. Project only playable surfaces. Neither sleeves, hair,
            // gloves nor the rendering LOD may decide an offside.
            const int J=A.Index;
            const float H=ClampF(A.Profile.HeightM,1.45f,2.15f);
            const float Base=A.Pos.Z+(A.InRestartWall?A.WallLift():0.f);
            const float Forward=A.Vel.X*L.Direction;
            const float Facing=std::cos(A.FacingYawRad)*L.Direction;
            const bool Slide=A.AnimState==EActionAnim::SlideTackle && A.AnimTimer>0.f;
            const bool Head=A.AnimState==EActionAnim::Header && A.AirLeapTimer>0.f;
            float Front=.11f;
            auto Part=Laws::Playable::Torso;
            float Height=Base+H*(Slide?.18f:.68f);
            const float Lean=Head?.10f*Facing:.016f*ClampF(Forward,-6.f,8.f);
            const float Brow=.096f+Lean;
            if (!Slide && Brow>Front) { Front=Brow; Part=Laws::Playable::Head; Height=Base+H*.94f; }
            const float Stride=std::min(.36f,std::fabs(Forward)*.046f*std::fabs(std::sin(A.StridePhase)));
            const float Boot=Slide?.11f+.42f*H*Facing:.105f+Stride;
            if (Boot>Front) { Front=Boot; Part=Laws::Playable::Foot; Height=Base+.082f; }
            L.Part[J]=Part; L.Height[J]=Height;
            const float X=std::min(PitchHalfX,A.Pos.X*L.Direction+Front);
            L.Edge[A.Index]=X;
            if (A.Team==P.Team) continue;
            if (X>Top) { Second=Top; L.Defender=Lead; Top=X; Lead=A.Index; }
            else if (X>Second) { Second=X; L.Defender=A.Index; }
        }
        L.BallSetsLine=Ball.Pos.X*L.Direction+BallRadius>=Second;
        L.Line=std::max(0.f,std::max(Second,Ball.Pos.X*L.Direction+BallRadius));
        for (int I=P.Team*11;I<P.Team*11+11;++I)
        {
            if (I==P.Index || !(L.Active&(1u<<I)) || L.Edge[I]<=L.Line+.001f) continue;
            L.Candidates|=1u<<I;
            // A runner judges the line by a previous glance. They cannot know
            // the planted foot or the exact millisecond their teammate kicked.
            // Freeze that estimate too so nobody changes their mind mid-flight.
            const auto& A=Players[I];
            const float Read=ClampF((A.Profile.Vision+A.Profile.Positioning-80.f)/120.f,0.f,1.f);
            const float Lag=.175f-.095f*Read;
            const float V=L.BallSetsLine || L.Defender<0?P.Vel.X:Players[L.Defender].Vel.X;
            const float Closing=std::max(0.f,(A.Vel.X-V)*L.Direction);
            const float Room=.11f+.18f*(1.f-Read)+std::min(1.15f,Lag*Closing);
            if (L.Edge[I]-L.Line>Room) L.PullOut|=1u<<I;
        }
    }
    OffsideMask=Ref.Lines[0].Candidates|Ref.Lines[1].Candidates;
}

// Delay only during a clear, marginal break towards goal. The assistant
// cannot grant another attacking phase, wait for an arbitrary timeout while
// a team recycles possession, or erase a reckless challenge in the meantime.
bool FSimMatchWorld::DelayFlag(const FSimPlayer& P,bool FinishingHeader)
{
    if (Phase!=EMatchPhase::LivePlay || (!FinishingHeader && Ball.OwnerIdx!=P.Index) ||
        Ref.Advantage() || Ref.DelayedFlag || PendingShot.bActive ||
        !ActivePass.bActive || ActivePass.Team!=P.Team || !(OffsideMask&(1u<<P.Index)) ||
        Ref.ContactTeam>=0 || Ref.Delivery.Taker==P.Index) return false;
    const auto& L=Ref.Lines[P.Team];
    const float X=P.Pos.X*L.Direction;
    const float Gap=L.Edge[P.Index]-L.Line;
    if (Gap<=.001f || Gap>.75f || X<24.f || std::fabs(P.Pos.Y)>17.f ||
        (P.Pos-Ball.Pos).Len2D()>1.35f || WorldStepCounter-L.Step>185u) return false;
    const auto Path=Vec3(PitchHalfX*L.Direction,0,0)-P.Pos;
    const auto Axis=Path.Norm2D();
    const float Range=Path.Len2D();
    const float Closing=Vec3::Dot2D(P.Vel,Axis);
    // A direct header is already a finish. Further out an isolated attacker
    // must be running into a clear lane, not collecting with his back to goal.
    if (FinishingHeader)
    {
        if (Range>15.f || P.AnimState!=EActionAnim::Header) return false;
    }
    else if ((Range>12.f && Closing<2.6f) ||
             (X<31.f && (Closing<4.3f || std::fabs(P.Pos.Y)>12.f))) return false;
    if (!FinishingHeader) for (const auto& Q:Players)
    {
        if (Q.Team==P.Team || Q.Profile.bIsGK || Q.Unavailable() || Q.StunTimer>.5f) continue;
        const auto Delta=Q.Pos-P.Pos;
        const float Along=Vec3::Dot2D(Delta,Axis);
        if (Along<=-.75f || Along>=Range+.5f) continue;
        const auto Across=Delta-Axis*Along;
        const float Cover=ClampF(-Vec3::Dot2D(Q.Vel,Across.Norm2D()),0.f,6.f);
        const float Time=ClampF(Along/std::max(4.f,Closing),0.f,.58f);
        if (Across.Len2D()<1.65f+.20f*Along+Time*Cover) return false;
    }
    Ref.Review=L; Ref.Review.Involved=P.Index;
    Ref.FlagSpot=P.Pos; Ref.FlagStep=WorldStepCounter;
    Ref.Review.InvolvedAt=WorldStepCounter; Ref.Review.Spot=P.Pos;
    Ref.DelayedFlag=true;
    Ref.FlagShot=Ref.FlagPassed=Ref.DisallowedGoal=false;
    ActivePass={}; OffsideMask=0;
    return true;
}

bool FSimMatchWorld::ResolveFlag(bool Crossed)
{
    if (!Ref.DelayedFlag) return false;
    Ref.DelayedFlag=false;
    const int Who=Ref.Review.Involved;
    if (Crossed)
    {
        const auto& P=Players[Who];
        ++TeamStats[P.Team].DisallowedGoals;
        RecordTimelineEvent("DISALLOWED",P.Team,P.Profile.Id,P.Profile.Name,-1,"",0,"",95,
                            P.Profile.Name+" · 进球无效，接球越位");
    }
    // The ruling changes the score sheet, not the trajectory. Keep the
    // impact and net nodes until the same black cut as the other restarts.
    if (!Crossed) GoalNet.Reset();
    else if (!GoalNet.End) GoalNet.Enter(Ref.Review.Direction>0?1:-1);
    return CallOffside(Who,Laws::Reason::OffsideTouch,Ref.FlagSpot,Ref.FlagStep,Crossed);
}

bool FSimMatchWorld::Involvement(int Index,Laws::Reason Why,int Affected)
{
    if (Ref.DelayedFlag || Index<0 || !(OffsideMask&(1u<<Index)) || Players[Index].Unavailable()) return false;
    const auto& P=Players[Index];
    if (Ref.Advantage()) { ClearBenefit(Laws::BenefitEnd::Offside); return true; }
    Ref.Review=Ref.Lines[P.Team];
    Ref.Review.Involved=Index;
    Ref.Review.InvolvedAt=WorldStepCounter;
    Ref.Review.Spot=P.Pos;
    Ref.Review.Affected=Affected;
    return CallOffside(Index,Why,P.Pos,WorldStepCounter,false);
}

bool FSimMatchWorld::CallOffside(int Index,Laws::Reason Why,Vec3 At,uint32_t Step,bool Cancelled)
{
    const auto& P=Players[Index];
    const auto& L=Ref.Review;
    const char* Reference=L.Line<=0?"中线":L.BallSetsLine?"球的位置":"倒数第二名对手";
    ++TeamStats[P.Team].Offsides;
    RecordBallEvent(EBallEventKind::Offside,Index,Ball.Vel,Ball.Vel,Ball.Pos);
    Laws::Incident F{Why,Index,L.Affected,At};
    F.Step=Step;
    LogDecision(F,Laws::Call::Stop);
    std::string Note=P.Profile.Name+" · "+Laws::Description(Why)+" · "+Laws::PartName(L.Part[Index])+
        "超出"+Reference+"（估算）";
    if (L.Affected>=0) Note+=" · 影响"+Players[L.Affected].Profile.Name;
    if (L.ViaKind==Laws::Intervention::Save) Note+=" · 救球后仍越位";
    else if (L.ViaKind==Laws::Intervention::Deflection) Note+=" · 折射未解除越位";
    RecordTimelineEvent("OFFSIDE",P.Team,P.Profile.Id,P.Profile.Name,-1,"",0,"",62,Note);
    AwardSetPiece(ESetPieceType::FreeKick,1-P.Team,At,false,Why);
    Ref.DisallowedGoal=Cancelled;
    // Only a ball in the net overturned by the delayed flag warrants the
    // TV signal. Ordinary flag decisions go straight to an indirect kick.
    if (Cancelled && Ref.CardSignals.empty() && !Ref.Abandoned)
        Ref.Crew[0].Show(Laws::Signal::VideoReview,177,At); // lower both arms, then hold through the fade
    if (Ref.CardSignals.empty()) ShowBanner(Cancelled?"进球无效 · 越位":"越位 · 间接任意球",Note,2.5f);
    return true;
}

bool FSimMatchWorld::Screened()
{
    if (!OffsideMask || Ball.OwnerIdx>=0) return false;
    for (const auto& P:Players)
    {
        if (!(OffsideMask&(1u<<P.Index)) || P.Unavailable()) continue;
        const auto& Keeper=Players[(1-P.Team)*11];
        const Vec3 Gap=P.Pos-Keeper.Pos;
        if (PendingShot.bActive && PendingShot.Team==P.Team && !Keeper.Unavailable() &&
            Ball.Vel.X*Attack(P.Team)>4 && Gap.Len2D()<10.f)
        {
            // The eyes drop with the dive. Project onto head, trunk or legs
            // independently. An arm, a player behind the keeper and a player
            // on the far side of the ball cannot screen the flight.
            const float Dive=(Keeper.AnimState==EActionAnim::GKDiveLeft ||
                              Keeper.AnimState==EActionAnim::GKDiveRight) ? (Keeper.LowSave?.31f:.61f) : .86f;
            const Vec3 Eye=Keeper.Pos+Vec3(0,0,Keeper.Profile.HeightM*Dive);
            const Vec3 Path=Ball.Pos-Eye;
            const float U=Vec3::Dot2D(Gap,Path)/std::max(.001f,Vec3::Dot2D(Path,Path));
            const Vec3 Ray=Eye+Path*U;
            const float H=ClampF(P.Profile.HeightM,1.45f,2.15f);
            const float Z=Ray.Z-P.Pos.Z-(P.InRestartWall?P.WallLift():0.f);
            const float Width=Z>H*.85f?.115f:Z>H*.44f?.238f:.17f;
            const bool Down=P.AnimState==EActionAnim::SlideTackle && P.AnimTimer>0;
            const bool CanSee=Vec3::Dot2D(Path.Norm2D(),{std::cos(Keeper.FacingYawRad),
                std::sin(Keeper.FacingYawRad),0.f})>-.2f || Keeper.DiveLead>0.f;
            if (U>.008f && U<.97f && CanSee && Z>0 && Z<(Down?.44f:H) &&
                (Ray-P.Pos).Len2D()<Width && (PendingShot.bHitTarget || Keeper.DiveLead>0.f))
                return Involvement(P.Index,Laws::Reason::OffsideScreen,Keeper.Index);
        }
        // proximity alone is insufficient. Require a visible attempt and
        // an opponent in a position to play the same ball at that instant.
        const Vec3 Reach=Ball.Pos-P.Pos;
        const bool Head=P.AirLeapTimer>0.f && P.AnimState==EActionAnim::Header;
        const bool Slide=P.AnimState==EActionAnim::SlideTackle && P.AnimTimer>0.f;
        if (Reach.Z>P.Profile.HeightM+.32f || Reach.Len2D()>(Slide?1.33f:1.08f) ||
            (!Head && !Slide && (Vec3::Dot2D(P.Vel,Reach.Norm2D())<1.45f || P.TouchCooldown>0)) ||
            P.StunTimer>0) continue;
        for (const auto& D:Players)
        {
            if (D.Team==P.Team || D.Unavailable() || D.StunTimer>0 || D.RecoverTime>0) continue;
            const auto ToBall=Ball.Pos-D.Pos;
            if (ToBall.Len2D()>(D.Profile.bIsGK?1.24f:1.02f) || (D.Pos-P.Pos).Len2D()>1.33f ||
                ToBall.Z>D.Profile.HeightM+(D.Profile.bIsGK?.62f:.29f)) continue;
            const float Facing=Vec3::Dot2D(ToBall.Norm2D(),{std::cos(D.FacingYawRad),std::sin(D.FacingYawRad),0});
            if (ToBall.Len2D()<.42f || Facing>-.1f || Vec3::Dot2D(D.Vel,ToBall.Norm2D())>.65f)
                return Involvement(P.Index,Laws::Reason::OffsideDuel,D.Index);
        }
    }
    return false;
}

void FSimMatchWorld::TrackDelivery(const FSimPlayer& P,ESetPieceType Kind,bool Penalty)
{
    using K=ESetPieceType;
    if (Kind!=K::None)
    {
        Ref.Delivery={Kind,P.Index,-1,Ref.Indirect,Penalty,WorldStepCounter};
        if (Kind==K::CornerKick) ++TeamStats[P.Team].Corners;
        if (Kind==K::FreeKick && !Penalty) ++TeamStats[P.Team].FreeKicks;
        if (Kind==K::ThrowIn) ++TeamStats[P.Team].ThrowIns;
        if (Kind==K::GoalKick) ++TeamStats[P.Team].GoalKicks;
        if (Kind==K::FreeKick && Ref.Indirect && !Penalty) ++TeamStats[P.Team].IndirectFreeKicks;
        Ref.WallSteps=Kind==K::FreeKick && !Penalty?55:0;
        if (Ref.WallSteps)
        {
            // Only players in the path of a rising strike jump. The frame
            // of the physical block and the frame of WallJump share one clock.
            const float SpeedSq=std::max(.01f,Vec3::Dot2D(Ball.Vel,Ball.Vel));
            for (auto& Defender:Players)
            {
                if (Defender.Unavailable() || !Defender.InRestartWall || Defender.Team==P.Team) continue;
                Defender.WallFrame=-1;
                const float ETA=Vec3::Dot2D(Defender.Pos-Ball.Pos,Ball.Vel)/SpeedSq;
                const Vec3 At=Ball.Pos+Ball.Vel*ETA;
                if (ETA>.09f && ETA<.82f && (At-Defender.Pos).Len2D()<1.62f &&
                    At.Z-.5f*GravityZ*ETA*ETA>1.48f)
                    Defender.WallFrame=std::clamp(34-int(ETA*60.f+.5f),0,17);
            }
        }
        if (Penalty) Ref.Penalty.Taker=P.Index;
    }
    const int Keeper=P.Team*11;
    if (P.Profile.bIsGK)
    {
        // This callback is the actual release, never a preparation or a
        // trap. A clearly attempted kick may go the wrong way. Rehandling
        // after a prior hand release is a separate restriction.
        if (Ref.Holding==P.Index) Ref.Rehandle=P.Index;
        if (P.AnimState!=EActionAnim::Header && (P.StrikeType || P.AnimState==EActionAnim::KickPass ||
            (ActivePass.bActive && ActivePass.PasserIdx==P.Index)))
        {
            Ref.HandsRestricted=-1;
            Ref.Restriction=Laws::Reason::None;
            Ref.Source={};
        }
        return;
    }
    Ref.HandsRestricted=-1;
    Ref.Restriction=Laws::Reason::None;
    Ref.Source={};
    const auto& Plan=AI.Team[P.Team];
    const bool Named=Plan.Receiver==Keeper && (Plan.Passer<0 || Plan.Passer==P.Index);
    const bool OpenBall=ActivePass.bActive && ActivePass.PasserIdx==P.Index &&
        !ActivePass.bIsClearance && P.AnimState!=EActionAnim::Header;
    const auto ToKeeper=Players[Keeper].Pos-Ball.Pos;
    const float Distance=ToKeeper.Len2D();
    // A pass to another named teammate, a header or a clearance travelling
    // towards goal is not evidence of a deliberate foot pass to the keeper.
    // For a manual, untargeted kick require the keeper's actual reach on
    // that trajectory with no nearer teammate receiving it first.
    bool Directed=false;
    if (OpenBall && Plan.Receiver<0 && Distance>1.2f && Ball.Vel.Len2D()>2.f)
    {
        const auto Course=Ball.Vel.Norm2D();
        const float Ahead=Vec3::Dot2D(Course,ToKeeper);
        Directed=Ahead>1.f && (ToKeeper-Course*Ahead).Len2D()<1.2f &&
            Distance<Ball.Vel.Len2D()*2.65f;
        for (const auto& Q:Players)
        {
            if (!Directed) break;
            if (Q.Team!=P.Team || Q.Index==Keeper || Q.Index==P.Index || Q.Unavailable()) continue;
            const auto V=Q.Pos-Ball.Pos;
            const float X=Vec3::Dot2D(V,Course);
            if (X>.6f && X<Ahead && (V-Course*X).Len2D()<1.4f) Directed=false;
        }
    }
    if (Kind==K::ThrowIn || (OpenBall && (Named || Directed)))
    {
        Ref.HandsRestricted=Keeper;
        Ref.Restriction=Kind==K::ThrowIn?Laws::Reason::ThrowToKeeper:Laws::Reason::BackPass;
        Ref.Source={P.Index,WorldStepCounter,Named};
    }
}

bool FSimMatchWorld::CheckTouch(const FSimPlayer& P,bool Controlled,Laws::Intervention Play)
{
    using namespace Laws;
    if (Controlled && Ref.ContactTeam>=0)
    {
        const float D=Attack(P.Team);
        const float X=Ball.Pos.X*D;
        const bool AttackCreated=(Ref.ContactTurn || Ref.ContactTeam!=P.Team) &&
            (X>=PitchHalfX/3.f || (X>0.f && P.Vel.X*D>3.5f)) &&
            (P.Vel.X*D>1.25f || P.WindTicks>0 || X>PitchHalfX-20.f ||
                (Ball.Pos.X-Ref.ContactAt.X)*D>4.f || Ref.ContactTeam!=P.Team);
        if (CheckOfficialContact(P.Team,AttackCreated)) return true;
    }
    if (Involvement(P.Index,Reason::OffsideTouch)) return true;
    if (CheckDismissal(P.Index)) return true;
    // A parry establishes contact but can still spin over the goal line.
    // A secured catch will be resolved on the next step before distribution.
    if (Play==Intervention::None) Play=Controlled?Intervention::Control:Intervention::Deflection;
    if (!(P.Profile.bIsGK && Ref.Penalty.SavedBy==P.Index) && CheckPenalty(P.Index,false,false,Play)) return true;
    if (Ref.Holding>=0 && Ref.Holding!=P.Index) { Ref.Holding=-1; Ref.HoldSteps=0; }
    if (Ref.Rehandle!=P.Index) Ref.Rehandle=-1;
    if (Ref.HandsRestricted!=P.Index)
    {
        Ref.HandsRestricted=-1;
        Ref.Restriction=Reason::None;
        Ref.Source={};
    }
    if (Ref.LastArm!=P.Index) Ref.LastArm=-1;
    auto& R=Ref.Delivery;
    if (R.Kind==ESetPieceType::DroppedBall)
    {
        if (R.First<0) R.First=P.Index;
        else if (R.First!=P.Index) R={};
    }
    else if (R.Taker==P.Index)
    {
        SecondTouch(P);
        return true;
    }
    else if (R.Kind!=ESetPieceType::None)
    {
        R={}; Ref.Indirect=false;
        if (Ref.Crew[0].Gesture==Signal::Indirect) Ref.Crew[0].Hold=0;
    }
    return false;
}

// Keeper hand privilege follows the ball, not the keeper's feet. A controlled
// return is normally played with the feet by the AI; only actual hand use
// is an infringement. A punch or an uncollected parry is not a release.
bool FSimMatchWorld::CheckHands(const FSimPlayer& P)
{
    using namespace Laws;
    if (CheckOfficialContact(P.Team) || Involvement(P.Index,Reason::OffsideTouch)) return true;
    Reason Why=Reason::None;
    if (!Box(Ball.Pos,-Attack(P.Team),BallRadius)) Why=Reason::KeeperOutside;
    else if (Ref.Delivery.Taker==P.Index) { SecondTouch(P); return true; }
    else if (Ref.Rehandle==P.Index) Why=Reason::KeeperRepeat;
    else if (Ref.HandsRestricted==P.Index) Why=Ref.Restriction;
    if (Why!=Reason::None)
    {
        Laws::Incident F{Why,P.Index,-1,Ball.Pos};
        F.DeliberateHand=Why==Reason::KeeperOutside;
        if (Why==Reason::BackPass || Why==Reason::ThrowToKeeper) F.Source=Ref.Source;
        F.Obvious=F.DeliberateHand && PendingShot.bActive && PendingShot.bHitTarget;
        F.Promising=F.DeliberateHand && IsBreakaway(1-P.Team);
        Incident(F,false);
        return true;
    }
    return CheckPenalty(P.Index,true);
}

void FSimMatchWorld::KeeperControl(FSimPlayer& Keeper)
{
    Keeper.Distribution={};
    const int Margin=(HomeGoals-AwayGoals)*(Keeper.Team==0?1:-1);
    const bool Late=(Half==2 || Half==4) && MatchMinutes>PeriodEnd()-12;
    int Press=0, Outlets=0;
    for (const auto& P:Players)
    {
        if (P.Unavailable() || P.Index==Keeper.Index) continue;
        const float Range=(P.Pos-Keeper.Pos).Len2D();
        if (P.Team!=Keeper.Team) Press+=(Range<15.f);
        else if (Range<29.f && Range>7.f && Vec3::Dot2D(P.Vel,{Attack(P.Team),0,0})>.6f) ++Outlets;
    }
    // Settle a difficult catch, look for an outlet and protect a late lead.
    // Control starts on the catch. Approach, parries and feet do not count.
    const float Setup=1.62f+.62f*std::min(3,Press)+.35f*(Keeper.DiveLead>0);
    const float Duration=Late && Margin>0?Setup+3.3f:
        ((Late && Margin<0) || IsBreakaway(Keeper.Team))?1.15f:Setup-.24f*std::min(2,Outlets);
    Keeper.HoldTime=Keeper.ControlDuration=ClampF(Duration,1.15f,6.8f);
}

// Losing a challenge for the ball is not enough. A second play by the
// original kicker must actually have denied the opponent that opportunity.
void FSimMatchWorld::SecondTouch(const FSimPlayer& P)
{
    Laws::Incident F{Laws::Reason::SecondTouch,P.Index,-1,Ball.Pos};
    const float D=-Attack(P.Team);
    const float Dist=(Vec3(D*PitchHalfX,0,0)-Ball.Pos).Len2D();
    int Cover=0;
    for (const auto& A:Players)
    {
        if (A.Unavailable() || A.Index==P.Index) continue;
        if (A.Team==P.Team)
        {
            if ((A.Pos.X-Ball.Pos.X)*D>.25f && std::fabs(A.Pos.Y-Ball.Pos.Y)<7.f) ++Cover;
            continue;
        }
        if ((A.Pos-Ball.Pos).Len2D()>2.6f || (A.Vel.X*D<.65f && Dist>12.f)) continue;
        F.Victim=A.Index;
    }
    F.Promising=F.Victim>=0 && Dist<38 && Cover<3;
    F.Obvious=F.Victim>=0 && Dist<24 && Cover<=1 && std::fabs(Ball.Pos.Y)<12.f;
    Incident(F,false);
}

bool FSimMatchWorld::CheckHighBoot(const FSimPlayer& T)
{
    // Use the authored foot height at impact. A sliding strike is also
    // acrobatic but has an entirely different contact envelope.
    const auto& Pose=StrikePose(T.PendingStrike.Style);
    if (Pose.Family!=EStrikeFamily::Acrobatic || Pose.HeightCm<132.f) return false;
    const Vec3 Front(std::cos(T.FacingYawRad),std::sin(T.FacingYawRad),0);
    const Vec3 Impact=T.Pos+Front*(Pose.ForwardCm*.01f)+
        Vec3(-Front.Y,Front.X,0)*(Pose.LeftCm*.01f*(T.Profile.LeftFoot?-1.f:1.f));
    for (const auto& Q:Players)
    {
        if (Q.Team==T.Team || Q.Unavailable()) continue;
        const float Height=Q.Pos.Z+.918f*Q.Profile.HeightM;
        const float Gap=(Q.Pos-Impact).Len2D();
        if (Gap>.74f || std::fabs(T.Pos.Z+Pose.HeightCm*.01f-Height)>.42f) continue;
        const bool Contact=Gap<.27f;
        if (!Contact && Q.AirLeapTimer<=0 && Q.AnimState!=EActionAnim::Header &&
            Vec3::Dot2D(Q.Vel,(Impact-Q.Pos).Norm2D())<.65f) continue;
        Laws::Incident F{Contact?Laws::Reason::HighKick:Laws::Reason::DangerousPlay,T.Index,Q.Index,Impact};
        F.PlayedBall=true; F.Reckless=Contact;
        F.Serious=Contact && Gap<.18f && T.ExitVelocity.Len()>20.f;
        Incident(F,false);
        return true;
    }
    return false;
}

bool FSimMatchWorld::CheckKeeperTime()
{
    using namespace Laws;
    const int I=Ball.OwnerIdx;
    if (I<0 || !Players[I].Profile.bIsGK || Players[I].HoldTime<=0)
    {
        if (Ref.Holding>=0 && (I<0 || I==Ref.Holding)) Ref.Rehandle=Ref.Holding;
        Ref.Holding=-1; Ref.HoldSteps=0;
        if (Ref.Crew[0].Gesture==Signal::Count) Ref.Crew[0].Hold=0;
        return false;
    }
    const auto& Keeper=Players[I];
    if (Ref.Holding!=I || !Box(Ball.Pos,-Attack(Keeper.Team),BallRadius))
    {
        if (CheckHands(Keeper)) return true;
        Ref.HoldSteps=0; Ref.Holding=I;
    }
    ++Ref.HoldSteps;
    if (Ref.HoldSteps==180) Ref.Crew[0].Show(Signal::Count,301,Keeper.Pos);
    if (Ref.HoldSteps<=480) return false;
    const Vec3 Spot(-Attack(Keeper.Team)*PitchHalfX,Keeper.Pos.Y<0?-PitchHalfY:PitchHalfY,BallRadius);
    Laws::Incident F{Reason::KeeperDelay,I,-1,Keeper.Pos};
    F.Step=WorldStepCounter;
    LogDecision(F,Call::Stop);
    RecordTimelineEvent("KEEPER_DELAY",Keeper.Team,Keeper.Profile.Id,Keeper.Profile.Name,-1,"",0,"",65,
                        Keeper.Profile.Name+" · 持球超过八秒，判给对方角球");
    AwardSetPiece(ESetPieceType::CornerKick,1-Keeper.Team,Spot,false,F.Why);
    ShowBanner("角球",Keeper.Profile.Name+" · 持球超过八秒",2.5f);
    return true;
}

// 2026/27 countdown begins only once the referee has judged a delay. Neither
// blackout nor the planned, real-time throwing / planting routine counts.
bool FSimMatchWorld::RestartDelay()
{
    using K=ESetPieceType;
    Ref.RestartObstructed=false;
    const bool Throw=SetPieceType==K::ThrowIn;
    if (RestartStage!=ERestartStage::Ready || Phase!=EMatchPhase::SetPiece ||
        (SetPieceType!=K::GoalKick && !Throw)) return false;
    // Only actual, avoidable waiting is fed to this function. Ordinary
    // preparation, assisted retrieval and the committed delivery are exempt.
    if (Ball.OwnerIdx<0 || Players[Ball.OwnerIdx].WindTicks || QueuedOwner>=0 ||
        (PhaseTimer<=(Throw?.94f:1.22f) && !AwaitingRestartInput())) return false;
    for (const auto& Q:Players)
    {
        if (Q.Team==SetPieceTeam || Q.Unavailable()) continue;
        if (Throw ? (Q.Pos-SetPieceSpot).Len2D()>=2.f : !Laws::Box(Q.Pos,-Attack(SetPieceTeam))) continue;
        // Do not reverse a restart because an opponent is blocking it.
        // CheckRelease will deal with the opponent if still in the way.
        Ref.RestartObstructed=true;
        Ref.DelaySteps=0;
        if (Ref.Crew[0].Gesture==Laws::Signal::Count) Ref.Crew[0].Hold=0;
        return false;
    }
    if (++Ref.DelaySteps==301)
    {
        Ref.Crew[0].Show(Laws::Signal::Count,300,SetPieceSpot);
        ShowBanner("请尽快开球","裁判开始五秒倒计时",1.6f);
    }
    if (Ref.DelaySteps<=600) return false;
    const auto Spot=SetPieceSpot;
    const auto NewSpot=Throw?Spot:Vec3(-Attack(SetPieceTeam)*PitchHalfX,Spot.Y<0?-PitchHalfY:PitchHalfY,BallRadius);
    Laws::Incident F{Laws::Reason::Countdown,Ball.OwnerIdx,-1,Spot};
    F.Step=WorldStepCounter;
    LogDecision(F,Laws::Call::Stop);
    RecordTimelineEvent("DELAY",SetPieceTeam,-1,"",-1,"",0,"",51,"拖延重开球");
    AwardSetPiece(Throw?K::ThrowIn:K::CornerKick,1-SetPieceTeam,NewSpot,false,F.Why);
    ShowBanner("拖延重开球",Throw?"界外球改由对方掷出":"判给对方角球",2.5f);
    return true;
}

bool FSimMatchWorld::CheckRelease()
{
    using K=ESetPieceType;
    using namespace Laws;
    if (Ball.OwnerIdx<0) return false;
    const auto& T=Players[Ball.OwnerIdx];
    const float D=Attack(SetPieceTeam);
    if (bIsPenaltyKick)
    {
        auto& Check=Ref.Penalty;
        Check={};
        Check.Taker=T.Index;
        const auto& GK=Players[(1-T.Team)*11];
        const auto Feet=RestartPose::OnGoalLine(GK);
        Check.LeftGap=Feet.L.AtLine(D);
        Check.RightGap=Feet.R.AtLine(D);
        Check.ReleaseStep=WorldStepCounter;
        Check.KeeperAdvanced=!Feet.OnLine(D);
        // A miss alone is not evidence that the keeper interfered. This
        // part requires an actual intrusion into the taker's launch area.
        const auto ToKicker=GK.Pos-T.Pos;
        Check.InfluencedKicker=Check.KeeperAdvanced && ToKicker.Len2D()<2.25f &&
            std::fabs(ToKicker.Y)<1.22f && ToKicker.X*D>-.2f;
        for (const auto& P:Players)
        {
            if (P.Unavailable() || P.Index==T.Index || P.Index==GK.Index || Shootout.InProgress()) continue;
            const float Ahead=Vec3::Dot2D(P.Vel,(SetPieceSpot-P.Pos).Norm2D());
            // Record the position before anyone chases a rebound; a late
            // whistle there must not move the free kick to the next touch.
            if (P.Pos.X*D>SetPieceSpot.X*D || Box(P.Pos,D) || (P.Pos-SetPieceSpot).Len2D()<9.15f ||
                std::fabs(P.Pos.Y)>PitchHalfY || std::fabs(P.Pos.X)>PitchHalfX)
            {
                Check.Early|=1u<<P.Index;
                Vec3 Entry=P.Pos;
                if (Ahead>0.f)
                {
                    // Intersect the observed run with the first forbidden
                    // boundary. Keep a stationary intruder's measured spot.
                    const auto Inside=[&](Vec3 At) {
                        return Box(At,D) || (At-SetPieceSpot).Len2D()<9.15f ||
                            At.X*D>SetPieceSpot.X*D;
                    };
                    float A=0.f,B=.6f;
                    if (Inside(P.Pos) && !Inside(P.Pos-P.Vel*B))
                    {
                        for (int J=0;J<10;++J)
                        {
                            const float Mid=(A+B)*.5f;
                            if (Inside(P.Pos-P.Vel*Mid)) A=Mid; else B=Mid;
                        }
                        Entry=P.Pos-P.Vel*A;
                    }
                }
                Check.Positions.push_back({P.Index,Entry});
                // A premature run alone is immaterial. Record actual obstruction
                // of the kicker or keeper here and participation on a rebound later.
                const auto View=P.Pos-GK.Pos;
                const auto Sight=SetPieceSpot-GK.Pos;
                const float Along=Vec3::Dot2D(View,Sight.Norm2D());
                const bool BlocksView=Along>.05f && Along<2.9f &&
                    (View-Sight.Norm2D()*Along).Len2D()<.32f;
                const auto Lane=P.Pos-T.Pos;
                const bool StepsAcross=Lane.X*D>0.f && Lane.X*D<1.42f && std::fabs(Lane.Y)<.58f;
                if (P.Team==T.Team && (BlocksView || View.Len2D()<.72f))
                    Check.InterferingAttacker=P.Index;
                if (P.Team!=T.Team && (StepsAcross || Lane.Len2D()<.72f))
                    Check.InterferingDefender=P.Index;
            }
        }
        return false;
    }
    if (SetPieceType==K::ThrowIn)
    {
        const RestartPose::Frame Pose(T);
        if (!RestartPose::AtTouchline(Pose).Legal(SetPieceSpot,Pose))
        {
            const auto Spot=SetPieceSpot;
            Laws::Incident F{Reason::ThrowFault,T.Index,-1,T.Pos};
            F.Step=WorldStepCounter;
            LogDecision(F,Call::Stop);
            AwardSetPiece(K::ThrowIn,1-T.Team,Spot,false,Reason::ThrowFault);
            ShowBanner("掷界外球违例","由对方掷球",2.5f);
            return true;
        }
        for (const auto& P:Players)
            if (!P.Unavailable() && P.Team!=T.Team && (P.Pos-SetPieceSpot).Len2D()<2.f)
            {
                const auto Spot=SetPieceSpot;
                AwardSetPiece(K::ThrowIn,T.Team,Spot,false,Reason::Encroachment);
                IssueCard(Players[P.Index],false);
                return true;
            }
    }
    if (SetPieceType==K::KickOff || SetPieceType==K::CornerKick || SetPieceType==K::GoalKick ||
        (SetPieceType==K::FreeKick && Box(SetPieceSpot,-D)))
    {
        for (const auto& Q:Players)
        {
            if (Q.Unavailable() || Q.Index==T.Index) continue;
            const bool Opponent=Q.Team!=T.Team;
            bool Wrong=false;
            if (SetPieceType==K::KickOff)
                Wrong=Q.Pos.X*Attack(Q.Team)>.001f || (Opponent && Q.Pos.Len2D()<9.149f);
            else if (SetPieceType==K::CornerKick)
                Wrong=Opponent && (Q.Pos-Vec3(D*PitchHalfX,SetPieceSpot.Y>0?PitchHalfY:-PitchHalfY,0)).Len2D()<10.149f;
            else Wrong=Opponent && Box(Q.Pos,-D);
            if (Wrong)
            {
                const auto Spot=SetPieceSpot;
                const bool WasIndirect=Ref.Indirect;
                LogDecision({Reason::Encroachment,Q.Index,-1,Q.Pos},Call::Retake);
                AwardSetPiece(SetPieceType,T.Team,Spot,false,Reason::Encroachment);
                Ref.Indirect=WasIndirect;
                ShowBanner("重开","未按规定退至合法位置",2.35f);
                return true;
            }
        }
    }
    if (SetPieceType!=K::FreeKick) return false;
    int Count=0;
    for (const auto& P:Players) if (P.InRestartWall && !P.Unavailable() && P.Team!=T.Team) ++Count;
    int Early=-1;
    float Closest=9.149f;
    for (const auto& Q:Players)
    {
        if (Q.Unavailable() || Q.Team==T.Team) continue;
        const float Gap=(Q.Pos-SetPieceSpot).Len2D();
        const bool BetweenPosts=Q.Pos.X*D>=PitchHalfX-.01f && std::fabs(Q.Pos.Y)<=GoalHalfY;
        if (Gap<Closest && !BetweenPosts) { Early=Q.Index; Closest=Gap; }
        if (Count<3 || !Q.InRestartWall) continue;
        for (const auto& P:Players)
            if (!P.Unavailable() && P.Team==T.Team && (P.Pos-Q.Pos).Len2D()<1.f)
            {
                LogDecision({Reason::Wall,P.Index,Q.Index,P.Pos},Call::Stop);
                AwardSetPiece(K::FreeKick,Q.Team,P.Pos,false,Reason::Wall);
                ShowBanner("间接任意球","进攻方距人墙不足一米",2.4f);
                return true;
            }
    }
    if (Early>=0)
    {
        Laws::Incident F{Reason::Encroachment,Early,T.Index,SetPieceSpot};
        F.Step=WorldStepCounter;
        F.RetakeFreeKick=true;
        F.WasIndirect=Ref.Indirect;
        F.GoalDistance=(SetPieceSpot-Vec3(D*PitchHalfX,0,0)).Len2D();
        // These are ceremonial restarts. At contact a player who has broken
        // from the wall must not erase a goal or a useful delivery.
        const bool Committed=T.StrikeRestart==K::FreeKick && T.ExitVelocity.X*D>1.f;
        const bool DirectChance=!F.WasIndirect && T.StrikeType==3 &&
            DoesShotHitTarget(Ball.Pos,T.ExitVelocity,int(D));
        if (Committed && Closest>2.f && (CardsDue(Early)==0 || DirectChance) && !Ref.Advantage())
        {
            OfferBenefit(F);
            return false;
        }
        Penalise(F);
        return true;
    }
    return false;
}

// Shared 60 Hz SpotPower, SpotSide, SpotPause and Panenka contact
// markers. Test the moving ball against the other boot, in mirrored
// centimetres. No RNG, and no dependency on a visible skeletal mesh.
void FSimMatchWorld::CheckSupportFoot(const FSimPlayer& Taker,const Vec3& Velocity)
{
    const auto& Strike=Taker.LastStrikeContext;
    using Style=EStrikeTechnique;
    if (!Strike.Joints.Valid || Ref.Penalty.Taker!=Taker.Index ||
        !(Strike.Style==Style::SpotPower || Strike.Style==Style::SpotSide ||
          Strike.Style==Style::SpotPause || Strike.Style==Style::Panenka)) return;
    const float V=std::clamp(Taker.Profile.HeightM,1.50f,2.2f)/1.8f;
    const float H=std::clamp(std::sqrt(std::max(0.f,Taker.Profile.WeightKg)/(75.f*V)),.88f,1.16f);
    const float Side=Taker.Profile.LeftFoot?-1.f:1.f;
    const Vec3 Forward(std::cos(Taker.FacingYawRad),std::sin(Taker.FacingYawRad),0);
    const auto Local=[&](Vec3 Offset) {
        return Vec3((Forward.Y*Offset.X-Forward.X*Offset.Y)*Side,Vec3::Dot2D(Offset,Forward),Offset.Z)*100.f;
    };
    const auto& Pose=StrikePose(Strike.Style);
    Vec3 At=Local(Ball.Pos-Taker.Pos);
    const Vec3 Shift(At.X-Pose.LeftCm*H,At.Y-Pose.ForwardCm*H,0);
    At=At-Shift*std::min(1.f,31.f/std::max(.001f,Shift.Len2D()));
    const Vec3 Ankle(16.f*H,0,9.824f*V), Toe(17.443f*H,13.724f*H,3.724f*V);
    const Vec3 Axis=Toe-Ankle, Path=Local(Velocity)*(2.f*SimFixedDt);
    const auto Dot=[](Vec3 A,Vec3 B){return Vec3::Dot2D(A,B)+A.Z*B.Z;};
    const float Radius=BallRadius*100.f+4.5f*H;
    for (int I=0;I<=4;++I)
    {
        const Vec3 Delta=At+Path*(.25f*I)-Ankle;
        const float Along=ClampF(Dot(Delta,Axis)/Dot(Axis,Axis),0.f,1.f);
        if ((Delta-Axis*Along).Len()<=Radius)
        {
            Ref.Penalty.Double=true;
            RecordTimelineEvent("SUPPORT_TOUCH",Taker.Team,Taker.Profile.Id,Taker.Profile.Name,
                -1,"",0,"",72,"点球触及支撑脚，等待罚球结果");
            return;
        }
    }
}

bool FSimMatchWorld::PenaltyStrikeFault(const FSimPlayer& Taker)
{
    using namespace Laws;
    const bool WrongPlayer=Ref.Nominated>=0 && Ref.Nominated!=Taker.Index;
    const bool Feint=Ref.FakeAfterPlant;
    if (!WrongPlayer && !Feint && Taker.ExitVelocity.X*Attack(Taker.Team)>0.f) return false;
    const auto Why=WrongPlayer?Reason::FalseTaker:Feint?Reason::IllegalFeint:Reason::BadPenalty;
    const auto Spot=SetPieceSpot;
    if (Shootout.InProgress())
    {
        ShootoutSanction(Taker.Index,Why);
        EndShootoutKick(Shootout27::Result::Offence);
        return true;
    }
    Laws::Incident F{Why,Taker.Index,-1,Spot};
    F.Step=WorldStepCounter;
    LogDecision(F,Call::Stop);
    RecordTimelineEvent("INFRINGEMENT",Taker.Team,Taker.Profile.Id,Taker.Profile.Name,-1,"",0,"",78,
                        std::string(Description(Why))+" · 间接任意球");
    AwardSetPiece(ESetPieceType::FreeKick,1-Taker.Team,Spot,false,Why);
    if (WrongPlayer || Feint) IssueCard(Players[Taker.Index],false);
    else ShowBanner("间接任意球","点球未向前踢出",2.5f);
    return true;
}

void FSimMatchWorld::UndoPenaltyShot()
{
    auto& Check=Ref.Penalty;
    if (!Check.Shot || Check.Taker<0) return;
    const auto& Player=Players[Check.Taker];
    const auto Revoke=[&](auto& Stats)
    {
        if (Stats.Shots>0) --Stats.Shots;
        if (Check.SaveCredited && Stats.ShotsOnTarget>0) --Stats.ShotsOnTarget;
        Stats.XG=std::max(0.f,std::round((Stats.XG-Check.TakenXG)*100.f)*.01f);
    };
    auto& Count=Player.Team==0?HomeShots:AwayShots;
    if (Count>0) --Count;
    Revoke(TeamStats[Player.Team]);
    if (Player.StatIdx>=0) Revoke(PlayerStats[Player.StatIdx]);
    if (Check.SaveCredited && Check.SavedBy>=0)
    {
        const int Stat=Players[Check.SavedBy].StatIdx;
        if (Stat>=0 && PlayerStats[Stat].Saves>0) --PlayerStats[Stat].Saves;
    }
    if (auto* Chain=ShotChains.MutableAt(PendingShot.ShotId);
        Chain && Chain->bPenalty && Chain->OriginalShooter==Check.Taker)
    {
        Chain->bVoided=true;
        Chain->SavedByStat=-1;
        Chain->bTargetCounted=false;
    }
    // Keep the physical touch history but revoke the official shot record.
    // Sequences are already consumed by the live feed, so don't renumber them.
    for (auto It=Timeline.rbegin();It!=Timeline.rend();++It)
        if (It->Type=="SHOT" && It->PlayerId==Player.Profile.Id && It->Team==Player.Team)
        {
            It->Type="VOID_SHOT"; It->XG=0; It->Commentary="罚球作废";
            break;
        }
    PendingShot.bActive=false;
    Check.Shot=false;
}

// Encroachment matters if it hinders the keeper / kicker or affects play on
// the rebound. A parry may still spin into goal. Resolve the outcome first.
bool FSimMatchWorld::CheckPenalty(int Index,bool Save,bool Goal,Laws::Intervention Play)
{
    using namespace Laws;
    auto& Check=Ref.Penalty;
    if (Check.Taker<0) return false;
    const int Team=Players[Check.Taker].Team, Keeper=(1-Team)*11;
    if (Index==Check.Taker && !Check.Double && Ref.Delivery.Taker==Index &&
        WorldStepCounter-Ref.Delivery.Step<=2 && (Ball.Pos-Players[Index].ContactBall).Len2D()<.95f)
    {
        // Accidental simultaneous contact with the support foot. No new
        // scoring opportunity or ball ownership is created by this contact.
        Check.Double=true;
        Ref.Delivery.Taker=-1;
        return false;
    }
    if (Save && Index==Keeper)
    {
        // The keeper can legally touch a ball which was already going
        // wide. Sample the incoming flight before the save changes it.
        if (Check.SavedBy<0)
        {
            const int End=Shootout.InProgress()?Shootout.End:int(Attack(Team));
            Check.PreventedGoal=DoesShotHitTarget(Ball.Pos,Ball.Vel,End);
        }
        Check.SavedBy=Keeper;
        return false;
    }
    const bool Line=!Goal && Check.KeeperAdvanced && (Check.PreventedGoal || Check.InfluencedKicker);
    int Attacking=Check.InterferingAttacker, Defending=Check.InterferingDefender;
    // Encroachment alone is insufficient. Distinguish a harmless loose
    // ball out near the touchline from a close rebound, shot or denial.
    if (Index>=0 && Index<22 && Index!=Keeper && Check.Early)
    {
        const float Direction=Attack(Team);
        const auto GoalAt=Vec3(PitchHalfX*Direction,0,0);
        const float Depth=PitchHalfX-Ball.Pos.X*Direction;
        const float Lateral=std::fabs(Ball.Pos.Y);
        const bool InReach=Depth>=-.1f && (GoalAt-Ball.Pos).Len2D()<=16.5f &&
            Lateral<12.f && Ball.Pos.Z<=2.36f;
        const bool GoalBound=Play==Intervention::Save ||
            (Ball.Vel.X*Direction>.5f && Depth>=0.f && Depth<20.f &&
             DoesShotHitTarget(Ball.Pos,Ball.Vel,int(Direction)));
        const bool Intentional=Play==Intervention::Control || Play==Intervention::Attempt;
        // Is there an actual second attacker ready to play this rebound?
        // The taker cannot play a rebound off the frame until another player touches it.
        int Runner=-1;
        for (const auto& Q:Players)
        {
            if (Q.Unavailable() || Q.Team!=Team || Q.Profile.bIsGK || Q.Index==Index ||
                (Q.Index==Check.Taker && Check.SavedBy<0 && Ref.Delivery.Taker==Q.Index)) continue;
            const auto Gap=Ball.Pos-Q.Pos;
            const float Towards=Vec3::Dot2D(Q.Vel,Gap.Norm2D());
            if (Gap.Len2D()<1.42f+.28f*std::max(0.f,Towards) && Q.StunTimer<.18f &&
                Q.RecoverTime<.18f && Ball.Pos.Z<Q.Profile.HeightM+.28f && Q.Pos.X*Direction>32.f)
            { Runner=Q.Index; break; }
        }
        for (const auto& Q:Players)
        {
            if (!(Check.Early&(1u<<Q.Index)) || Q.Unavailable()) continue;
            const auto ToBall=Ball.Pos-Q.Pos;
            const bool Plays=Q.Index==Index;
            const bool Duel=!Plays && Players[Index].Team!=Q.Team &&
                ToBall.Len2D()<1.15f && Ball.Pos.Z<Q.Profile.HeightM+.28f &&
                (Vec3::Dot2D(ToBall.Norm2D(),Q.Vel)>.55f || Q.TackleCooldown>.2f);
            if (!Plays && !Duel) continue;
            const bool Attempt=Q.WindTicks && Q.StrikeType==3;
            const bool ChanceForOther=Runner>=0 && Depth>=0.f && Depth<20.f && Lateral<16.f;
            if (Q.Team==Team)
            {
                // Position inside the box alone says nothing about impact.
                // A blocked shot, controlled close finish or a teammate put
                // through count; a passive glance away from goal does not.
                const bool CanFinish=InReach && ((Plays && Intentional) ||
                    (Duel && (GoalBound || Ball.OwnerIdx==Q.Index)));
                if (CanFinish || Attempt || (Plays && GoalBound) ||
                    (ChanceForOther && (Duel || (Plays && Intentional))))
                    Attacking=Q.Index;
            }
            else if (GoalBound || (ChanceForOther && (Duel || (Plays && Intentional))) ||
                     (Duel && InReach && Players[Index].Team==Team))
                Defending=Q.Index;
        }
    }
    const bool Attacker=Attacking>=0;
    const bool Defender=Defending>=0 || Line;
    const bool Retake=(Attacker && Defender) || (Goal?(Attacker || Check.Double):Defender);
    if (!Retake && (Goal || (!Check.Double && !Attacker)))
    {
        // An onside encroacher may still be involved after the keeper parries.
        if (Goal || Index<0 || Index!=Keeper || Ball.OwnerIdx==Keeper) Check={};
        return false;
    }
    const auto Why=Line?Reason::KeeperLine:Check.Double?Reason::DoublePenalty:Reason::EarlyEntry;
    const int Who=Line?Keeper:Check.Double?Check.Taker:Attacker?Attacking:Defending;
    const auto& P=Players[Who];
    const Vec3 Spot=Check.Double?Vec3(Attack(Team)*(PitchHalfX-11.f),0,BallRadius):Check.Position(Who,P.Pos);
    Laws::Incident F{Why,Who,-1,Spot};
    F.Step=WorldStepCounter;
    F.LeftGap=Check.LeftGap; F.RightGap=Check.RightGap; F.PenaltyStep=Check.ReleaseStep;
    LogDecision(F,Retake?Call::Retake:Call::Stop);
    if (Retake || Check.Double) UndoPenaltyShot();
    RecordTimelineEvent("INFRINGEMENT",P.Team,P.Profile.Id,P.Profile.Name,-1,"",0,"",78,
                        std::string(Description(Why))+(Retake?" · 重罚":" · 间接任意球"));
    if (Retake)
        AwardSetPiece(ESetPieceType::FreeKick,Team,{(PitchHalfX-11.f)*Attack(Team),0,BallRadius},true,Why);
    else AwardSetPiece(ESetPieceType::FreeKick,1-Team,Spot,false,Why);
    if (Line && P.StatIdx>=0 && ++PlayerStats[P.StatIdx].KeeperWarnings>1)
        IssueCard(Players[Keeper],false);
    else ShowBanner(Retake?"点球重罚":"间接任意球",Description(Why),2.5f);
    return true;
}

bool FSimMatchWorld::ReviewGoal(int ScoringTeam)
{
    using K=ESetPieceType;
    using namespace Laws;
    const auto R=Ref.Delivery;
    const float End=Attack(ScoringTeam);
    const auto Disallow=[&](int Team,K Kind,Vec3 Spot,Reason Why) {
        GoalNet.Reset();
        ++TeamStats[ScoringTeam].DisallowedGoals;
        RecordTimelineEvent("DISALLOWED",ScoringTeam,-1,"",-1,"",0,"",85,Description(Why));
        AwardSetPiece(Kind,Team,Spot,false,Why);
        ShowBanner("进球无效",Description(Why),2.5f);
        return true;
    };
    if (Ref.ContactTeam>=0 && CheckOfficialContact(ScoringTeam,true)) { GoalNet.Reset(); return true; }
    if (Ref.Advantage() && Players[Ref.Pending.Offender].Team==ScoringTeam)
    {
        GoalNet.Reset();
        ClearBenefit(Laws::BenefitEnd::Turnover);
        return true;
    }
    const bool Single=R.Kind==K::DroppedBall;
    const int Source=Single?R.First:R.Taker;
    if (R.Kind!=K::None)
    {
        const int Team=Source>=0?Players[Source].Team:SetPieceTeam;
        if (Team!=ScoringTeam)
            return Disallow(ScoringTeam,K::CornerKick,{End*PitchHalfX,Ball.Pos.Y,BallRadius},Reason::NoDirectGoal);
        if (Single || R.Indirect || R.Kind==K::ThrowIn)
            return Disallow(1-Team,K::GoalKick,{End*(PitchHalfX-5.5f),0,BallRadius},Reason::NoDirectGoal);
    }
    // An open-play throw can go into the keeper's own goal. Only the
    // untouched throw straight into the opponents' net is a goal kick.
    if (Ref.FromHand>=0 && Ref.FromHand==Ball.LastTouchPlayerIdx &&
        Players[Ref.FromHand].Team==ScoringTeam)
        return Disallow(1-ScoringTeam,K::GoalKick,{End*(PitchHalfX-5.5f),0,BallRadius},Reason::NoDirectGoal);
    if (Ref.LastArm>=0 && Players[Ref.LastArm].Team==ScoringTeam &&
        Ball.LastTouchPlayerIdx==Ref.LastArm && (Ref.DirectArm || WorldStepCounter-Ref.HandContact<=90))
    {
        Laws::Incident F{Reason::HandlingGoal,Ref.LastArm,-1,Ref.ArmAt};
        F.Step=Ref.HandContact; F.Arm=Ref.Arm;
        LogDecision(F,Call::Stop);
        return Disallow(1-ScoringTeam,K::FreeKick,Ref.ArmAt,F.Why);
    }
    if (CheckPenalty(-1,false,true)) { GoalNet.Reset(); return true; }
    const auto& L=Ref.CloseReceipt;
    Ref.GoalChecked=L.Involved>=0 && Players[L.Involved].Team==ScoringTeam &&
        (L.Involved==Ball.LastTouchPlayerIdx || (PendingShot.bActive && PendingShot.ShooterIdx==L.Involved)) &&
        WorldStepCounter-L.Step<=235u;
    if (Ref.GoalChecked) Ref.Review=L;
    ClearBenefit(Laws::BenefitEnd::Goal,ScoringTeam);
    FlushCards(ScoringTeam);
    return Ref.Abandoned;
}

// Drop at the point of interference. The receiving team is chosen from the
// claim before contact; inside the area it is always the defending keeper.
bool FSimMatchWorld::CheckOfficialContact(int Team,bool AttackStarts)
{
    if (Ref.ContactTeam<0) return false;
    auto Spot=Ref.ContactAt;
    int Award=Ref.ContactTeam;
    const bool Change=Team!=Ref.ContactLast;
    const int CounterTeam=Ref.CounterAtContact?Award:-1;
    Ref.CounterAtContact=false;
    Ref.ContactTeam=-1;
    if (!Change && !AttackStarts) return false;
    if (Ref.Advantage()) { ClearBenefit(Laws::BenefitEnd::Out); return true; }
    if (Ref.DelayedFlag) return ResolveFlag();
    Spot.X=ClampF(Spot.X,-PitchHalfX,PitchHalfX);
    Spot.Y=ClampF(Spot.Y,-PitchHalfY,PitchHalfY);
    if (Laws::Box(Spot,1.f,BallRadius) || Laws::Box(Spot,-1.f,BallRadius))
        Award=Spot.X*HomeAttackDir>0?1:0;
    Laws::Incident F{Laws::Reason::OfficialContact,-1,-1,Spot};
    F.Step=Ref.LastOfficial;
    LogDecision(F,Laws::Call::Stop);
    ++TeamStats[Award].Drops;
    const std::string Note=std::string(Ref.ContactRole>0?"球碰助理裁判":"球碰主裁判")+
        (Change?"后控球方改变":(GoalNet.End || std::fabs(Ball.Pos.X)>PitchHalfX+BallRadius)?
            "后直接入门，进球无效":"后形成有希望的进攻");
    RecordTimelineEvent("DROP",Award,-1,"",-1,"",0,"",55,Note);
    AwardSetPiece(ESetPieceType::DroppedBall,Award,Spot,false,F.Why);
    if (CounterTeam==Award && SetPieceType==ESetPieceType::DroppedBall) ProtectedRestart=true;
    ShowBanner("坠球",Note,2.5f);
    return true;
}

void FSimMatchWorld::SetupDrop()
{
    const bool Inside=Laws::Box(SetPieceSpot,-Attack(SetPieceTeam),BallRadius);
    int Receiver=SetPieceTeam*11;
    if (!Inside)
    {
        float Min=1.e6f;
        for (const auto& P:Players)
        {
            if (P.Unavailable() || P.Team!=SetPieceTeam || !P.Slot) continue;
            const float Dist=(P.Pos-SetPieceSpot).Len2D();
            if (Dist<Min) { Min=Dist; Receiver=P.Index; }
        }
    }
    Ref.DropTo=Receiver;
    const auto F=SetPieceSpot.Len2D()<.1f?Vec3(1,0,0):(Vec3{}-SetPieceSpot).Norm2D();
    const Vec3 R(-F.Y,F.X,0);
    for (auto& P:Players)
    {
        if (P.Unavailable()) continue;
        if (P.Index==Receiver) P.Pos=SetPieceSpot+F*.65f;
        else if ((P.Pos-SetPieceSpot).Len2D()<4.3f)
        {
            // Keep the exclusion circle on the pitch, including drops by a
            // corner flag. Prefer a small adjustment to the player's own side.
            float Best=1.e6f;
            Vec3 Out=SetPieceSpot+F*4.5f;
            for (int J=0;J<36;++J)
            {
                const float A=J*PI_F/18.f;
                const auto Candidate=SetPieceSpot+(F*std::cos(A)+R*std::sin(A))*4.5f;
                if (std::fabs(Candidate.X)>PitchHalfX-.1f || std::fabs(Candidate.Y)>PitchHalfY-.1f) continue;
                float Cost=(P.Pos-Candidate).Len2D();
                for (const auto& Q:Players)
                    if (Q.Index!=P.Index && !Q.Unavailable() && (Candidate-Q.Pos).Len2D()<.88f) Cost+=12.f;
                if (Cost<Best) { Best=Cost; Out=Candidate; }
            }
            P.Pos=Out;
        }
        P.Pos.Z=0;
        P.Vel={}; P.AnimState=EActionAnim::Idle;
        P.WhistleRole=EWhistleRole::None;
        P.AnimTimer=P.Relaxed=P.TouchCooldown=P.StunTimer=0;
        P.FacingYawRad=std::atan2(SetPieceSpot.Y-P.Pos.Y,SetPieceSpot.X-P.Pos.X);
    }
    auto& U=Ref.Crew[0];
    U.Pos=SetPieceSpot+R*.54f; U.Pos.Z=0; U.Vel={};
    U.Yaw=std::atan2(-R.Y,-R.X);
    U.Show(Laws::Signal::Drop,210,SetPieceSpot);
    Ball.OwnerIdx=-1; Ball.Pos=SetPieceSpot; Ball.Pos.Z=1.18f;
    PhaseTimer=2.35f;
    ShowBanner("坠球",Players[Receiver].Profile.Name+" 接球",2.1f);
}

void FSimMatchWorld::DropBall()
{
    PhaseTimer=std::max(0.f,PhaseTimer-SimFixedDt);
    if (PhaseTimer>.46f) return;
    Ball.Vel.Z-=GravityZ*SimFixedDt;
    Ball.Pos.Z+=Ball.Vel.Z*SimFixedDt;
    for (const auto& P:Players)
    {
        if (P.Unavailable() || (P.Pos-Ball.Pos).Len2D()>.31f || Ball.Pos.Z>P.Profile.HeightM+.12f) continue;
        const auto Spot=SetPieceSpot;
        LogDecision({Laws::Reason::Dropped,P.Index,-1,Spot},Laws::Call::Retake);
        AwardSetPiece(ESetPieceType::DroppedBall,SetPieceTeam,Spot,false,Laws::Reason::Dropped);
        ShowBanner("重新坠球","球落地前被触碰",2.3f);
        return;
    }
    if (Ball.Pos.Z>BallRadius) return; // In play on the ground, not at hand release.
    Ball.Pos.Z=BallRadius;
    Ball.Vel.Z=1.01f;
    Ref.Delivery={ESetPieceType::DroppedBall,-1,-1,false,false,WorldStepCounter};
    Ref.LastOfficial=WorldStepCounter;
    FinishRestart();
}
