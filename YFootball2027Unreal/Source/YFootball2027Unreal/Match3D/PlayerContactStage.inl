// Included once by PlayerPerformance.cpp. Both sides are evaluated before the
// first mesh is touched. No callbacks into the referee or competition simulation.
#include "PlayerContactStage.h"
#include "PlayerContactFit.h"
#include "FootballPlayerActor.h"
namespace ContactBlocking
{
using namespace PlayerContact;
inline V Root(const FFootballClip& C,float T,bool Mirror)
{
    const FVector P=FPlayerMotionBank::Get().At(C,T,Mirror).Root;
    // Bank +Y is forward, +X is left. The athlete component already supplies -90 yaw.
    return V(float(P.Y)*.01f,-float(P.X)*.01f,0.f);
}
inline V Rotate(V N,V Local){return N*Local.X+Right(N)*Local.Y;}
inline V Orient(V From,V To){return V(Dot(From,To),Dot(Right(From),To),0).Norm2D();}
inline float Angle(V N){return std::atan2(N.Y,N.X);}
inline void Upper(FPlayerContactTrack& T,FName Name,float Frame,float Amount,bool Mirror)
{
    if(Amount<.002f || !FPlayerMotionBank::Get().Find(Name))return;
    T.Take=Name; T.Frame=Frame; T.Weight=Unit(Amount);T.Mirror=Mirror;
}
inline void Watch(const World& W,const Player& P,FPlayerContactTrack& T)
{
    const auto& R=T.Interaction.Event;
    T.Attention=R.Spot;
    if(R.Part==Role::Witness){
        T.Look=R.Envelope(.0f,.21f,.73f,1.16f);
        if(R.Sign>0 && R.Strength>.55f && P.Vel.Len2D()<2.55f)
            Upper(T,TEXT("Protest"),(R.Age-R.Delay)*55.f,.48f*R.Envelope(.18f,.41f,.85f,1.28f),P.Profile.LeftFoot);
    }else if(R.Involved() && !R.Benefit){
        const auto& Peer=W.Players[R.Peer];
        const float Ref=R.Envelope(.57f,.93f,1.55f,2.48f);
        T.Attention=Peer.Pos*(1.f-Ref)+W.Ref.Crew[0].Pos*Ref;
        T.Look=R.Envelope(.16f,.51f,1.75f,2.43f);
    }
}
inline void ContinuePlay(const Player& P,FPlayerContactTrack& T)
{
    const auto& R=T.Interaction.Event;
    if(P.Profile.bIsGK || P.WindTicks || P.SkillTimer>0 || P.AirLeapTimer>0 ||
        P.SettleTime>0 || P.AnimState==Anim::SlideTackle || P.AnimState==Anim::Header ||
        (P.StrikeType && (P.AnimState==Anim::KickShoot || P.AnimState==Anim::KickPass)))return;
    const bool Mirror=R.Sign<0;
    const float U=R.Envelope(-.02f,.08f,.23f,R.Duration);
    if(R.Part==Role::Receiver){
        // Advantage preserves the real stance leg and body-to-ball trajectory.
        const bool Low=R.Why==Cause::Trip || R.Why==Cause::Slide;
        const bool Late=R.Why==Cause::Late;
        Upper(T,Low?TEXT("Trip_2"):Late?TEXT("RescueStepsR"):TEXT("Shove_2"),
            (Low?26.f:Late?68.f:15.f)+R.Age*60.f,U*(.29f+.48f*R.Strength),Mirror);
    }else if(R.Part==Role::Challenger && (R.Why==Cause::Charge || R.Why==Cause::Late)){
        Upper(T,TEXT("ShoulderCheck"),15.f+R.Age*54.f,.52f*U,Mirror);
    }
}
inline void LocalContest(const Player& P,FPlayerContactTrack& T)
{
    const auto& F=T.Interaction;
    if(P.Profile.bIsGK || P.StrikeType || P.WindTicks || P.SkillTimer>0 || P.AirLeapTimer>0 ||
       P.AnimState==Anim::SlideTackle || P.SettleTime>0 || F.Guard()<.06f)return;
    const auto& Side=F.Sides[F.Sides[1].Press>=F.Sides[0].Press?1:0];
    if(Side.Kind==Shape::Low || Side.Kind==Shape::Air)return;
    const bool Pinched=F.Sides[0].Rival!=F.Sides[1].Rival && F.Crowd()>.09f;
    const bool Fast=P.Vel.Len2D()>3.7f;
    const bool Attacking=Side.Kind==Shape::Cover;
    const bool Pursuit=Side.Kind==Shape::Chase;
    const bool Rear=Side.Front<-.40f;
    const bool Mirror=Side.Side<0;
    // Blend the two shoulder phrases of the same four-player take across
    // the second defender's arrival without restarting the support leg.
    if(Pinched && Attacking){
        const float Other=std::min(F.Sides[0].Duration,F.Sides[1].Duration);
        Upper(T,TEXT("TrapPair"),35.f+std::min(42.f,60.f*Other),.62f*F.Crowd(),
            F.Sides[0].Duration>F.Sides[1].Duration);
        return;
    }
    if(Side.Press<=.012f)return;
    FName Name;
    if(Attacking)Name=Rear?TEXT("Shield"):Fast?TEXT("Pursuit"):TEXT("Seal");
    else if(Pursuit)Name=Fast?TEXT("Pursuit_2"):Side.Front>.52f?TEXT("Shield_2"):TEXT("Seal_2");
    else if(Side.Kind==Shape::Meet)Name=Side.High?TEXT("Bump"):TEXT("Bump_2");
    else Name=Fast?TEXT("Pursuit"):TEXT("Seal");
    const float Sample=31.f+std::min(21.f,Side.Duration*60.f);
    Upper(T,Name,Sample,Side.Press*(Fast?.30f:.46f),Pursuit?!Mirror:Mirror);
}
}

void FPlayerContactStage::Stop(const YSim::FSimMatchWorld& W,int First,int Second)
{
    using namespace PlayerContact;
    using namespace ContactBlocking;
    auto& A=Actors[First];auto& B=Actors[Second];
    const auto& X=A.Interaction.Event;
    const auto& Y=B.Interaction.Event;
    const float T=X.Age;
    const bool Reverse=X.Sign<0;
    const float Handoff=Reach(.0f,.157f,T);
    const auto Body=[&](int I){
        const auto& K=W.Players[I].Profile;
        auto Sample=ContactFit::Make(K.HeightM,K.WeightKg);
        Sample.Girth=Girth[I];
        return Sample;
    };
    const auto ProfileA=Body(First),ProfileB=Body(Second);
    const bool Severe=X.Reckless || X.Serious;
    const bool Side=std::abs(Y.Angle)<.81f;
    const bool Falls=(X.Serious || (X.Reckless && X.Strength>.78f)) && Y.Speed>2.7f;
    const auto& Bank=FPlayerMotionBank::Get();
    auto Family=[&](FPlayerContactTrack& Track,FName Name,float Mark,bool Mirror,float Rate,float Release,
                    V Direction,bool RootYaw=false){
        const auto* C=Bank.Find(Name);
        if(!C)return;
        const auto& Event=Track.Interaction.Event;
        const float End=FMath::Min(Release,float(C->Frames-1-Mark)/Rate);
        if(End<=0.f)return;
        const float Amount=1.f-Reach(End-.11f,End,T);
        const float Frame=Mark+Rate*std::min(T,End);
        if(Amount>.001f){
            Track.Take=Name; Track.Frame=Frame; Track.Full=true; Track.Mirror=Mirror;
            Track.Weight=Amount;Track.KeepYaw=RootYaw;
        }
        // Stop on the supporting foot before looking at the official. Transfer
        // to a walk after contact, with no snap back to the pre-whistle root.
        const float Scale=(Event.Peer==First?ProfileB:ProfileA).Stature/180.f;
        const V From=Root(*C,Mark,Mirror);
        const V Delta=Rotate(Direction,Root(*C,Frame,Mirror)-From)*Scale;
        // Match incoming velocity, approaching the velocity of the clip.
        // Never reverse a coasting offset on the last frame of the blend.
        const V TakeOff=Rotate(Direction,Root(*C,Mark+1.f,Mirror)-From)*(Scale*Rate);
        const V Coasting=(Event.Velocity-TakeOff)*(.069f*(1.f-std::exp(-T*14.5f)));
        Track.Position=Flat(Event.Start)+Coasting+Delta;
        Track.Facing=Angle(Direction);Track.Draw=true;
        if(T>End){
            const float Drift=std::min(1.f,T-End);
            const V Away=Event.Axis*(Event.Part==Role::Receiver?1.f:-1.f);
            Track.Position+=Away*(.21f*Smooth(Drift));
        }
    };
    // Map the common take using the incident's direction at contact. Both
    // tracks retain their own stride distance and body height.
    auto Paired=[&](FName One,FName Two,float Mark,bool Mirror,float Rate,float End,ContactFit::Take Style){
        const auto* L=Bank.Find(One);const auto* R=Bank.Find(Two);
        if(!L || !R)return;
        const V D=Root(*R,Mark,Mirror)-Root(*L,Mark,Mirror);
        const V Heading=Orient(D.Norm2D(),X.Axis);
        Family(A,One,Mark,Mirror,Rate,End,Heading,true);
        Family(B,Two,Mark,Mirror,Rate,End,Heading,true);
        const bool Snag=Style==ContactFit::Take::Frontal && X.Why==Cause::Trip;
        const float Clearance=ContactFit::OffsetCm(Style,ProfileA,ProfileB)+(Snag?1.75f:.32f);
        const float Gap=std::clamp(D.Len2D()+Clearance*.01f-(X.Start-Y.Start).Len2D(),-.46f,.51f);
        const float Blend=Reach(0.f,.097f,T);
        const V Step=X.Axis*(Gap*Blend);
        const float Share=Balance(W.Players[Second])/(Balance(W.Players[First])+Balance(W.Players[Second]));
        const V Combined=(X.Velocity*(1.f-Share)+Y.Velocity*Share);
        const V Momentum=Combined*(.082f*(1.f-std::exp(-T/.082f)));
        const V Closing=X.Velocity-Y.Velocity;
        const V Own=(Closing-X.Axis*std::max(0.f,Dot(Closing,X.Axis)))*(T*(1.f-Handoff));
        // While both running poses are still blending out, let the rear
        // leg finish outside the carrier's foot and then close the hand gap.
        const bool Back=Style==ContactFit::Take::Shirt || Style==ContactFit::Take::Push;
        const float Check=Reach(.0f,.039f,T)*(1.f-Reach(.039f,.109f,T));
        const V Brake=Back?Right(Heading)*((Mirror?-1.f:1.f)*.082f*Check):V{};
        const V Offset=Step-Own+Brake;
        const float Beat=std::min(float(L->Frames-1),Mark+Rate*T);
        A.Position=Flat(X.Start)+Momentum+Rotate(Heading,Root(*L,Beat,Mirror)-Root(*L,Mark,Mirror))*
            (ProfileA.Stature/180.f)-Offset*Share;
        B.Position=Flat(Y.Start)+Momentum+Rotate(Heading,Root(*R,Beat,Mirror)-Root(*R,Mark,Mirror))*
            (ProfileB.Stature/180.f)+Offset*(1.f-Share);
        if(Style==ContactFit::Take::Frontal){
            // The authored second player already faces the first. Assign his
            // orientation to the actor so a released walk cannot turn by 180°.
            const float RootAngle=float(Bank.At(*R,Beat,Mirror).Rotation(0).Rotator().Yaw);
            B.KeepYaw=false;B.Facing=Angle(Heading)+FMath::DegreesToRadians(RootAngle);
            A.Entry=B.Entry=.130f;
            if(Snag && Beat<57.f){
                // Separate the sleeve contact from the actual snag. Preserve
                // the inside foot, reach with the other, then unload the runner.
                const V Across=Right(Heading)*(Mirror?-1.f:1.f);
                const auto Boot=ContactFit::InstepTarget(ProfileA,ProfileB);
                const auto Pulse=[Beat](float Begin,float Max,float Out,float End){
                    return Reach(Begin,Max,Beat)*(1.f-Reach(Out,End,Beat));
                };
                const float Actual=((X.Start-Y.Start).Len2D()+Gap-D.Len2D())*100.f;
                const V Up(0.f,0.f,1.f);
                const V Sweep=Heading*Boot.Forward+Across*Boot.Right+Up*Boot.Up+X.Axis*Actual;
                const float Lift=(5.42f*Pulse(31.f,36.f,36.f,41.f)+
                    5.8f*Pulse(42.f,46.f,46.f,54.f))*(ProfileA.Stature/180.f);
                A.LeftBoot=Mirror;B.LeftBoot=!Mirror;
                A.AnkleCm=Sweep*Pulse(32.f,41.f,42.f,54.f)+Up*Lift;
                B.AnkleCm=(Across*2.25f+Heading*7.1f+Up*9.6f)*
                    (Pulse(41.f,46.5f,46.5f,56.5f)*(ProfileB.Stature/180.f));
            }
        }
        A.Linked=B.Linked=T<End;
    };
    auto CrossLane=[&](){
        const auto* L=Bank.Find(TEXT("Trip"));
        const auto* R=Bank.Find(TEXT("Trip_2"));
        if(!L || !R)return;
        const auto Fit=ContactFit::Cross(ProfileA,ProfileB);
        const bool Mirror=Dot(Y.Facing,Right(X.Axis))>0.f;
        const float Sign=Mirror?1.f:-1.f;
        const V ToRunner=Right(Y.Facing)*(-Sign);
        // Find the axis of the slide and the place *both* players can reach,
        // allowing the runner to keep moving during the fall.
        const V Aim=(X.Axis+Y.Velocity*.061f).Norm2D();
        const V Heading=(Aim*.56f+ToRunner*.44f).Norm2D();
        const V Run=Right(Heading)*Sign;
        const V Centre(1.978f,-.199f*Sign,0.f);
        const float Start=13.f;
        const float Time=Start+60.f*T;
        const auto OffsetA=[&](float At){
            return Rotate(Heading,Root(*L,At,Mirror)-Centre)*(ProfileA.Stature/180.f);
        };
        const auto OffsetB=[&](float At){
            return Rotate(Heading,Root(*R,At,Mirror)-Centre)*(ProfileB.Stature/180.f)+Run*(Fit.LeadCm*.01f);
        };
        const V Destination=Flat(Y.Start)+Y.Velocity*.146f-OffsetB(27.f);
        const V Launch=Flat(X.Start)+X.Velocity*.057f-OffsetA(27.f);
        const V Spot=Destination*.78f+Launch*.22f;
        const float Entry=Reach(Start,24.f,Time);
        const auto Motion=[&](const Reaction& From,V To){
            const V Before=Flat(From.Start)+From.Velocity*(.082f*(1.f-std::exp(-T/.082f)));
            return Before*(1.f-Entry)+To*Entry;
        };
        Family(A,TEXT("Trip"),Start,Mirror,60.f,1.90f,Heading);
        Family(B,TEXT("Trip_2"),Start,Mirror,60.f,.94f,Run);
        A.Entry=.18f;B.Entry=.153f;
        A.Position=Motion(X,Spot+OffsetA(std::min(Time,float(L->Frames-1))));
        // Trip_2's local root turns by a quarter turn. Run is already the
        // world heading, so do not apply that yaw twice when returning to jog.
        const float Walk=std::max(0.f,Time-61.f);
        const float Continue=std::min(Time,61.f)+13.f*(1.f-std::exp(-Walk/13.f));
        B.Position=Motion(Y,Spot+OffsetB(Continue));
        B.TrailCm=Fit.TrailCm*Reach(22.f,25.5f,Time)*(1.f-Reach(29.f,33.f,Time));
        A.Linked=B.Linked=Time<56.f;
    };
    // A standing reach has a different contact line from a full slide.
    // Match the forward boot to the runner's *trailing* instep. Their body
    // axes remain independent while the runner regains his stride.
    const auto Reaching=[&](){
        const bool Rear=Y.Angle>.73f;
        const bool Mirror=Dot(Y.Facing,Right(X.Axis))>0.f;
        const float Sign=Mirror?1.f:-1.f;
        const float Turn=FMath::DegreesToRadians(Rear?46.f:53.f);
        const float Pivot=FMath::DegreesToRadians(Rear?15.f:90.f);
        const V Run=Rotate(X.Axis,Forward(Sign*Pivot));
        const V Stance=Rotate(X.Axis,Forward(Sign*Turn));
        const float Clock=60.f*T-10.f;
        Family(A,TEXT("Tackling"),8.f,Mirror,60.f,.66f,Stance);
        Family(B,TEXT("Trip_2"),17.f,Mirror,60.f,.94f,Run);
        const float SizeA=ProfileA.Stature/180.f,SizeB=ProfileB.Stature/180.f;
        const float Range=Rear?1.074f*SizeA+.29f*(SizeA-SizeB):
            1.108f*SizeA-.132f*(SizeA-SizeB);
        const V Step=X.Axis*(Range+.006f)-Right(X.Axis)*(Rear?0.f:Sign*.25f*SizeA);
        const V Footfall=Flat(Y.Start)+Y.Velocity*.125f;
        const V Anchor=Footfall*.63f+(Flat(X.Start)+X.Velocity*.032f+Step)*.37f;
        const float Blend=Reach(-10.f,-2.f,Clock);
        const float Stroke=Clock<0.f?.0095f*Clock:.036f*(1.f-std::exp(-Clock/5.f));
        const float Advance=Clock<0.f?.0343f*Clock:Clock<27.f?.044f*Clock:
            1.188f+.59f*(1.f-std::exp((27.f-Clock)/13.41f));
        const V Recovery=X.Axis*(-.20f*Reach(18.f,54.f,Clock));
        A.Position=Flat(X.Start)*(1.f-Blend)+(Anchor-Step+Stance*(SizeA*Stroke)+Recovery)*Blend;
        B.Position=(Flat(Y.Start)+Y.Velocity*T)*(1.f-Blend)+(Anchor+Run*(SizeB*Advance))*Blend;
        A.Entry=.137f;B.Entry=.135f;
        A.Linked=B.Linked=Clock<30.f;
    };
    switch(X.Why){
    case Cause::Slide:
        if(Side){
            CrossLane();
        }else{
            Family(A,TEXT("Trip"),22.f,Reverse,60.f,1.75f,X.Axis);
            Family(B,Falls?TEXT("FellRise"):TEXT("Trip_2"),Falls?69.f:25.f,Reverse,60.f,2.24f,
                Falls?Y.Facing:Right(Y.Facing)*(Reverse?-1.f:1.f),!Falls);
        }
        break;
    case Cause::Trip:
        if(Y.Angle<-.57f){
            Paired(TEXT("Bump"),TEXT("Bump_2"),31.f,Reverse,61.f,1.12f,ContactFit::Take::Frontal);
        }else if(Falls){
            Family(A,TEXT("Tackling"),10.f,Reverse,60.f,.61f,X.Axis);
            Family(B,TEXT("FellRise"),67.f,Reverse,60.f,2.25f,Y.Facing);
        }else Reaching();
        break;
    case Cause::Charge:case Cause::Late:
        if(Y.Angle<-.57f){
            Paired(TEXT("Bump"),TEXT("Bump_2"),31.f,Reverse,Severe?65.f:56.f,1.23f,ContactFit::Take::Frontal);
        }else if(Falls){
            Family(A,TEXT("ShoulderCheck"),14.f,Reverse,58.f,.61f,X.Facing);
            Family(B,TEXT("FellRise"),68.f,Reverse,60.f,2.24f,Y.Facing);
        }else if(Side){
            Paired(TEXT("ShoulderCheck"),TEXT("ShoulderCheck_2"),12.f,Reverse,56.f,.67f,ContactFit::Take::Shoulder);
        }else if(!Severe && Y.Angle>.81f && Y.Angle<.904f && Y.Speed>1.6f){
            Paired(TEXT("HoldShirt"),TEXT("HoldShirt_2"),18.f,Reverse,56.f,.66f,ContactFit::Take::Shirt);
        }else{
            Paired(TEXT("Shove"),TEXT("Shove_2"),13.f,Reverse,Severe?65.f:54.f,.58f,ContactFit::Take::Push);
        }
        break;
    case Cause::HighKick:case Cause::DangerousPlay:
        // The simulation has already cleared the striking player's animation
        // at the whistle. Continue the raised boot into its own landing.
        if(X.Approach!=PlayerContact::Strike::Auto){
            const FName StrikeName(UTF8_TO_TCHAR(YSim::StrikePose(X.Approach).Name));
            if(const auto* C=Bank.Find(StrikeName)){
                Family(A,StrikeName,C->Marker(),W.Players[First].Profile.LeftFoot,60.f,2.08f,X.Facing);
                A.Entry=.038f;
            }
        }else{
            // A late camera cut may have missed the launch. Keep the player
            // on his feet rather than teleporting a standing body into a flip.
            Family(A,TEXT("Tackling"),22.f,Reverse,57.f,.53f,X.Facing);
        }
        if(X.Why==Cause::HighKick && X.Serious)
            Family(B,TEXT("FellRise"),68.f,Reverse,60.f,2.21f,Y.Facing);
        else {
            Family(B,TEXT("WallDuck"),X.Why==Cause::DangerousPlay?17.f:10.f,Reverse,57.f,.90f,Y.Facing);
            B.Position+=X.Axis*((X.Why==Cause::HighKick?.48f:.30f)*Reach(0.f,.34f,T));
        }
        break;
    case Cause::KeeperChallenge:
        Family(A,TEXT("ShoulderCheck"),16.f,Reverse,60.f,.55f,X.Facing);
        // The keeper had control before the challenge. Protect the held
        // ball behind the nearer shoulder through the visible stoppage.
        if(const auto* Catch=Bank.Find(TEXT("Basket"));Catch && !Catch->Cradle.IsEmpty()){
            B.Take=Catch->Name; B.Weight=1.f; B.Full=true; B.Entry=.127f;
            const float Last=float(Catch->CradleStart+Catch->Cradle.Num()-1);
            B.Frame=std::min(Last,31.f+11.5f*Reach(.0f,.28f,T)-5.f*Reach(.58f,1.67f,T));
        }
        B.Position=Flat(Y.Start)+Y.Axis*(.203f*Reach(0.f,.32f,T));
        B.Facing=Angle(Y.Facing)+Y.Sign*(.64f*Reach(.0f,.32f,T)-.25f*Reach(.83f,1.68f,T));
        B.Draw=true;
        break;
    default:return;
    }
    // Do not add a second impact on a booking. The receiver looks back, the
    // challenger withdraws, then one performer responds to the referee.
    const bool Appeal=!Severe || X.Why==Cause::DangerousPlay;
    auto& Speaker=Appeal?A:B;
    const float Delay=Appeal?.82f:.98f;
    if(Speaker.Take.IsNone() && !W.Players[Appeal?First:Second].Profile.bIsGK && !Falls){
        Upper(Speaker,TEXT("Protest"),(T-Delay)*60.f,.66f*X.Envelope(Delay,Delay+.16f,Delay+.89f,Delay+1.33f),Reverse);
    }
}

void FPlayerContactStage::Yield(const YSim::FSimMatchWorld& W,float Dt)
{
    using namespace PlayerContact;
    // Jacobi projection avoids ordering the correction by slot. Only contacts
    // with the two performers take part. An uninvolved passer-by can step around
    // a fallen player, without changing his real position on the pitch.
    for(int Pass=0;Pass<4;++Pass){
        std::array<V,Count> Corrections{};
        for(int I=0;I<Count;++I){
            const auto& P=W.Players[I];
            if(P.Unavailable() && !W.ShowingDismissal(I))continue;
            const auto& A=Actors[I];
            for(int J=I+1;J<Count;++J){
                const auto& Q=W.Players[J];
                if(Q.Unavailable() && !W.ShowingDismissal(J))continue;
                const auto& B=Actors[J];
                const bool InA=A.Interaction.Event.Stopped(),InB=B.Interaction.Event.Stopped();
                if(!InA && !InB)continue;
                if(A.Linked && B.Linked && A.Interaction.Event.Peer==J && B.Interaction.Event.Peer==I)continue;
                const V Difference=Flat(B.Position-A.Position);
                if(Dot(Difference,Difference)>1.69f)continue;
                const float Gap=Difference.Len2D();
                const auto& R=InA?A.Interaction.Event:B.Interaction.Event;
                const bool Low=R.Why==Cause::Slide || R.Why==Cause::HighKick;
                float Limit=.60f+Width(P)+Width(Q)-.41f;
                if(InA && InB){
                    if(R.Why==Cause::DangerousPlay){
                        const auto Technique=R.Part==Role::Challenger?R.Approach:B.Interaction.Event.Approach;
                        Limit=Technique==Strike::Bicycle?1.134f:.957f;
                    }else if(R.Why==Cause::HighKick)Limit=std::max(.806f,Limit+.11f);
                    else if(R.Why==Cause::KeeperChallenge)Limit+=.27f;
                    else if(Low)Limit+=.12f-.18f*R.Envelope(.1f,.32f,.55f,.87f);
                    else if(R.Why==Cause::Charge || R.Why==Cause::Late)
                        Limit+=.080f+.036f*R.Envelope(.0f,.04f,.28f,.51f);
                }else {
                    // A third player steps around extended arms and the
                    // footprint of a fallen body before crossing its centre.
                    const bool Down=Low || R.Serious || R.Why==Cause::Trip;
                    Limit+=Down?.49f:.245f;
                }
                if(Gap>=Limit)continue;
                const V N=Gap>.001f?Difference*(1.f/Gap):R.Axis;
                const float WeightA=Balance(P)*(InA?2.45f:1.f),WeightB=Balance(Q)*(InB?2.45f:1.f);
                const V Push=N*(Limit-Gap)*.91f;
                Corrections[I]=Corrections[I]-Push*(WeightB/(WeightA+WeightB));
                Corrections[J]+=Push*(WeightA/(WeightA+WeightB));
            }
        }
        // A bystander brushing either participant moves the common anchor.
        // Keep both matched soles together while the third body gives way.
        for(int I=0;I<Count;++I){
            const int J=Actors[I].Interaction.Event.Peer;
            if(!Actors[I].Linked || J<=I || !Valid(J) || !Actors[J].Linked ||
               Actors[J].Interaction.Event.Peer!=I)continue;
            const float A=Balance(W.Players[I]),B=Balance(W.Players[J]);
            const V Mean=(Corrections[I]*A+Corrections[J]*B)*(1.f/(A+B));
            Corrections[I]=Corrections[J]=Mean;
        }
        for(int I=0;I<Count;++I){
            auto& A=Actors[I];
            if(Corrections[I].Len2D()<.0001f)continue;
            if(!A.Draw)A.Facing=W.Players[I].FacingYawRad;
            A.Position+=Corrections[I]*std::min(1.f,Dt*3.6f/Corrections[I].Len2D());
            A.Draw=true;
        }
    }
}

void FPlayerContactStage::Read(const YSim::FSimMatchWorld& W,float Dt,
                               const std::array<float,PlayerContact::Count>* Facing)
{
    using namespace PlayerContact;
    using namespace ContactBlocking;
    const bool Reset=Reader.Restart!=W.RestartSerial || Reader.Half!=W.Half ||
        W.WorldStep()<Reader.LastStep || Dt>.28f;
    Reader.Update(W,Dt,Facing);
    if(Reset)Steps={};
    Approach(W,Reader.Frame,Steps,Dt);
    struct FPrior {V Position{},Velocity{};bool Draw=false,Involved=false;};
    std::array<FPrior,Count> Prior{};
    if(VisiblePause(W))for(int I=0;I<Count;++I){
        const auto& P=Actors[I];
        Prior[I]={P.Position,P.Velocity,P.Draw,P.Interaction.Event.Involved()};
    }
    Actors={};
    bool Blocked=false;
    for(int I=0;I<Count;++I){
        auto& T=Actors[I];const auto& P=W.Players[I];
        T.Interaction=Reader.Frame[I];
        T.Check=Steps[I];
        T.Position=P.Pos;T.Velocity=P.Vel;T.Facing=P.FacingYawRad;
        const auto& R=T.Interaction.Event;
        if(R.Part!=Role::None)Watch(W,P,T);
        if(R.Involved() && R.Benefit)ContinuePlay(P,T);
        else if(R.Part==Role::None && W.Phase==YSim::EMatchPhase::LivePlay)LocalContest(P,T);
    }
    for(int I=0;I<Count;++I){
        const auto& R=Actors[I].Interaction.Event;
        if(!R.Stopped() || R.Part!=Role::Challenger || !Valid(R.Peer) ||
            Actors[R.Peer].Interaction.Event.Peer!=I)continue;
        Stop(W,I,R.Peer);
        Blocked=true;
    }
    if(!Blocked)return;
    const float Step=std::clamp(Dt,0.f,.12f);
    for(int I=0;I<Count;++I){
        auto& T=Actors[I];
        if(T.Draw && T.Check.Moving())T.Position+=T.Check.Shift;
        if(!Reset && !T.Draw && Prior[I].Draw && !Prior[I].Involved){
            V Delta=Flat(Prior[I].Position+W.Players[I].Vel*Step-T.Position);
            if(Delta.Len2D()>.004f && Delta.Len2D()<1.6f){
                T.Draw=true;T.Position+=Delta*std::exp(-6.f*Step);
            }
        }
    }
    Yield(W,Step);
    for(int I=0;I<Count;++I){
        auto& T=Actors[I];
        if(!T.Draw || Reset || Step<.0001f)continue;
        const V D=Flat(T.Position-Prior[I].Position);
        if(D.Len2D()>1.6f)continue;
        const float Cap=std::max(8.5f,Prior[I].Velocity.Len2D()+.7f);
        T.Velocity=D*(1.f/Step);
        if(T.Velocity.Len2D()>Cap)T.Velocity=T.Velocity.Norm2D()*Cap;
    }
}

void FPlayerContactStage::Gather(const YSim::FSimMatchWorld& W,float Dt,const Lineup& Players)
{
    // Read the last completed pose of each close opponent before anyone in
    // this frame is evaluated. Rebase onto today's simulation position so a
    // sprint at 120 Hz and one at 30 Hz see the same centre-to-centre gap.
    using namespace PlayerContact;
    std::array<float,Count> Angles;
    std::array<bool,Count> Known;
    for(int I=0;I<Count;++I){
        const auto* Actor=Players[I];
        const auto& P=W.Players[I];
        Girth[I]=Actor?Actor->PresentationGirth():ContactFit::Make(P.Profile.HeightM,P.Profile.WeightKg).Girth;
        Known[I]=Actor && Reader.Previous[I].Same(P) && !Actor->IsHidden() &&
            (Reader.Previous[I].Pos-P.Pos).Len2D()<1.65f && Reader.Restart==W.RestartSerial;
        Angles[I]=Known[I]?float(FMath::DegreesToRadians(Actor->GetActorRotation().Yaw)):P.FacingYawRad;
    }
    Read(W,Dt,&Angles);
    for(int I=0;I<Count;++I)for(int S=0;S<2;++S){
        const auto& Side=Actors[I].Interaction.Sides[S];
        const int J=Side.Rival;
        if(!Valid(J) || !Known[J] || Side.Guard<.008f || Side.Distance>1.28f)continue;
        auto& Body=Actors[I].Other[S];
        const auto* Target=Players[J];
        const auto& P=W.Players[J];
        const V Place=P.Pos+Actors[J].Check.Shift;
        const FVector Delta=FVector(Place.X,Place.Y,Place.Z)*100.-Target->GetActorLocation();
        const auto At=[&](FName K){return Delta+Target->PresentationPoint(K);};
        const bool NearestRight=Dot(Side.Normal,Right(Forward(Angles[J])))<0.f;
        Body.Skull=At(TEXT("head"));
        Body.Chest=At(TEXT("spine_03"));
        Body.Waist=At(TEXT("pelvis"));
        Body.Arm=At(NearestRight?TEXT("upperarm_r"):TEXT("upperarm_l"));
        Body.Elbow=At(NearestRight?TEXT("lowerarm_r"):TEXT("lowerarm_l"));
        Body.Hand=At(NearestRight?TEXT("hand_r"):TEXT("hand_l"));
        Body.Valid=(Body.Skull-Body.Waist).Size()>30. && (Body.Hand-Body.Elbow).Size()>9.;
    }
}

#if WITH_EDITOR
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "PlayerContactTrace.inl"
void FPlayerContactStage::Measure(const YSim::FSimMatchWorld& W,const Lineup& Players)
{
    static const bool Log=FParse::Param(FCommandLine::Get(),TEXT("MatchProfile60")) ||
                          FParse::Param(FCommandLine::Get(),TEXT("DuelTrack"));
    if(!Log)return;
    static const bool Stream=FParse::Param(FCommandLine::Get(),TEXT("DuelTrack"));
    if(Stream)ObserveSurfaces(W,Players);
    for(int I=0;I<PlayerContact::Count;++I){
        const auto& T=Actors[I];const auto& F=T.Interaction;
        const auto& L=F.Sides[0];const auto& R=F.Sides[1];
        const auto* P=Players[I];
        if(!P || P->IsHidden()){LastMode[I]=0;continue;}
        const bool Pinch=F.Crowd()>.40f && L.Rival!=R.Rival;
        const bool Impact=FMath::Max(L.Impact,R.Impact)>.04f;
        const uint8 Mode=(Pinch?1:0)|(Impact?2:0)|(uint8(F.Event.Part)<<2)|(T.Full?16:0);
        if(Mode==LastMode[I])continue;
        LastMode[I]=Mode;
        if(!Mode)continue;
        const FVector Hip=P->PresentationPoint(TEXT("pelvis"));
        const FVector Elbow=P->PresentationPoint(L.Press>R.Press?TEXT("lowerarm_l"):TEXT("lowerarm_r"));
        UE_LOG(LogTemp,Display,TEXT("ContactLive step=%u id=%d mode=%u left=%d right=%d role=%d peer=%d why=%d event=%u advantage=%d take=%s hip=%.2f elbow=%.2f"),
            W.WorldStep(),I,unsigned(Mode),L.Rival,R.Rival,int(F.Event.Part),F.Event.Peer,int(F.Event.Why),F.Event.Step,
            int(F.Event.Benefit),*T.Take.ToString(),Hip.Z,Elbow.Z);
    }
}
#endif
