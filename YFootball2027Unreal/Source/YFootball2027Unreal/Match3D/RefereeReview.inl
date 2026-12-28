#include "Match3D/RefereeCases.h"

void AFootballMatchManager::ReviewOfficials(int Frame)
{
    using namespace YSim;
    if (!MainCameraActor || (MatchOfficials.Num()!=4 && !CastReleased)) return;
    if (FParse::Param(FCommandLine::Get(),TEXT("KeeperHands60")))
    {
        // Use the normal live update after the keeper has caught the ball.
        // Capture the exact marker at 60 fps. Neither game rate nor shot
        // outcomes are driven by the screenshot code.
        if(Frame<45) return;
        const int Scene=(Frame-45)/115;
        const int Age=(Frame-45)%115;
        if(Scene>=5){FPlatformMisc::RequestExit(false);return;}
        auto& Sim=SimWorld;
        if(!Age)
        {
            SetCameraMode(0);
            if(!FOfficialReview::StartHandPlay(Sim,!(Scene%2),Scene>=2))
            {
                UE_LOG(LogTemp,Error,TEXT("Hand60 failed to prepare case=%d"),Scene);
                FPlatformMisc::RequestExit(false);
                return;
            }
        }
        const auto& G=Sim.Players[0];
        const auto& H=G.Distribution;
        if(Scene==4 && Age==16)Sim.Players[14].Pos=Sim.Players[4].Pos;
        const FVector At(G.Pos.X*100.,G.Pos.Y*100.,0.);
        const FVector F(FMath::Cos(G.FacingYawRad),FMath::Sin(G.FacingYawRad),0.);
        const FVector Side(-F.Y,F.X,0.);
        const FVector Eye=At+F*168.+Side*(G.Profile.LeftFoot?-394.:394.)+FVector(0.,0.,126.);
        const FVector Aim=At+F*46.+FVector(0.,0.,117.);
        MainCameraActor->SetActorLocationAndRotation(Eye,(Aim-Eye).Rotation());
        MainCameraActor->GetCameraComponent()->SetFieldOfView(64.f);
        if(H.Contact() && BallActor && AthleteAt(0))
        {
            const FName Take=H.Kind==EHandDelivery::Roll?TEXT("Underarm"):TEXT("KeeperThrow");
            const FVector Released(H.AtRelease.X*100.,H.AtRelease.Y*100.,H.AtRelease.Z*100.);
            FVector Point,Axis;
            const bool Surface=AthleteAt(0)->PresentationContact(Take,0,G.Profile.LeftFoot,Point,Axis);
            UE_LOG(LogTemp,Display,TEXT("Hand60 case=%d frame=%d clip=%s surface=%d glove=%.3f ball=%.3f passes=%d owner=%d speed=%.3f"),
                Scene,H.Frame,*AthleteAt(0)->ShownBodyAction().ToString(),int(Surface),
                Surface?FVector::Dist(Point,Released)-11.:999.,FVector::Dist(BallActor->GetActorLocation(),Released),
                Sim.TeamStats[0].PassesAttempted,Sim.Ball.OwnerIdx,Sim.Ball.Vel.Len());
        }
        if(Scene==4 && Age==34)
            UE_LOG(LogTemp,Display,TEXT("Pull60 declined=%d held=%d owner=%d pending=%d"),
                int(H.Declined),Sim.Ref.HoldSteps,Sim.Ball.OwnerIdx,int(Sim.Ref.FromHand));
        const TCHAR* Moment=H.Contact()?TEXT("out"):H.Holding() && H.Frame==16 && !H.Returning?TEXT("load"):
            H.Released && H.Frame==H.Marker()+7?TEXT("follow"):Scene==4 && Age==34?TEXT("back"):nullptr;
        if(Moment) BernabeuCapture::Request(FString::Printf(TEXT("R54_gk%d_%s"),Scene,Moment));
        return;
    }
    if (FParse::Param(FCommandLine::Get(),TEXT("Director54")))
    {
        ReviewFieldBroadcast();
        return;
    }
    const bool Pilot=FParse::Param(FCommandLine::Get(),TEXT("OfficialsPilot"));
    const int Base=85;
    const int ExtraKeeper=Frame>=Base+7*226?std::min(100,Frame-(Base+7*226-1)):0;
    const int Case=Frame<Base?-1:(Frame-Base-ExtraKeeper)/226;
    const int Age=Case<0?Frame:(Frame-Base)-Case*226-(Case>6?100:0);
    auto& W=SimWorld;
    if (FParse::Param(FCommandLine::Get(),TEXT("OfficialsDecider")))
    {
        // Only jump to the last legal stoppage of extra time. From there,
        // wait for the ordinary end signal, interval, kicks and settlement.
        static int Previous=-1, SinceTurn=0, LastCount=0, EndFrame=-1;
        const auto& Tie=W.Shootout;
        auto Grab=[&](const TCHAR* Label)
        {
            UE_LOG(LogTemp,Display,TEXT("Tie54 %s frame=%d phase=%d stage=%d ticks=%d score=%d-%d attempts=%d shootout=%d-%d taker=%d winner=%d"),
                   Label,Frame,int(W.Phase),int(W.RestartStage),W.Clock().Ticks,W.HomeGoals,W.AwayGoals,
                   int(Tie.History.size()),Tie.Series.Goals[0],Tie.Series.Goals[1],Tie.Taker,Tie.Series.Winner);
            BernabeuCapture::Request(FString(TEXT("R54_"))+Label);
        };
        if (Frame==Base)
        {
            W.Config.ExtraTimeIfDraw=W.Config.ShootoutIfDraw=true;
            W.bAutoResumeHalfTime=true;
            W.HomeGoals=W.AwayGoals=1;
            W.Half=4; W.HomeAttackDir=-1;
            W.ReviewPeriodEnd();
            PeriodPresentation.Update(W,0,{-42,38,0});
        }
        if (Frame==Base+225) Grab(TEXT("tied"));
        if (Tie.Started)
        {
            if (Previous!=W.RestartSerial) { Previous=W.RestartSerial; SinceTurn=0; }
            ++SinceTurn;
            const int N=int(Tie.History.size());
            if (SinceTurn==54 && !N) Grab(TEXT("first"));
            if (SinceTurn==50 && N==1) Grab(TEXT("other"));
            if (!N && W.Phase==EMatchPhase::LivePlay && SinceTurn>54 && W.Ball.Vel.Len()>10.f)
            {
                static bool Taken=false;
                if (!Taken) { Grab(TEXT("shot")); Taken=true; }
            }
            if (N!=LastCount)
            {
                LastCount=N;
                UE_LOG(LogTemp,Display,TEXT("Kick54 n=%d team=%d player=%d result=%d total=%d-%d"),
                    N,Tie.Taker/11,Tie.Taker,int(Tie.History.back().Outcome),Tie.Series.Goals[0],Tie.Series.Goals[1]);
                if (N==1) Grab(TEXT("outcome"));
            }
            if (Tie.Series.Winner>=0)
            {
                if (EndFrame<0) EndFrame=Frame;
                if (Frame-EndFrame==99) Grab(TEXT("celebration"));
                if (Frame-EndFrame==225) Grab(TEXT("winner"));
            }
        }
        if ((EndFrame>=0 && Frame-EndFrame>246) || Frame>18000)
        {
            UE_LOG(LogTemp,Display,TEXT("Finished54 decider=%d frame=%d"),int(Tie.Series.Winner>=0),Frame);
            FPlatformMisc::RequestExit(false);
        }
        return;
    }
    if (Case>=11 || (Pilot && Case==0 && Age>=35))
    {
        UE_LOG(LogTemp,Display,TEXT("Finished54 pilot=%d frame=%d"),int(Pilot),Frame);
        FPlatformMisc::RequestExit(false);
        return;
    }
    if (Case>=0 && Age==0)
    {
        if (Case==3)
        {
            FString Message;
            for (const int32 Bench:LiveBenchOwnedIdx)
                if (QueueHomeSub(6,Bench,Message)) break;
        }
        FOfficialReview::Begin(W,Case);
        SetCameraMode(0);
    }
    auto Close=[&](int Role,float Distance,float Slide,float Height=1.22f)
    {
        const auto& O=W.Ref.Crew[Role];
        const FVector At=FVector(O.Pos.X,O.Pos.Y,0)*100.;
        const FVector F(FMath::Cos(O.Yaw),FMath::Sin(O.Yaw),0);
        const FVector S(-F.Y,F.X,0);
        const FVector Aim=At+FVector(0,0,Height*100.);
        const FVector Eye=At+F*Distance*100.+S*Slide*100.+FVector(0,0,159.);
        MainCameraActor->SetActorLocationAndRotation(Eye,(Aim-Eye).Rotation());
        MainCameraActor->GetCameraComponent()->SetFieldOfView(48.f);
    };
    auto Shot=[&](const TCHAR* Label)
    {
        const auto& C=W.Ref.Crew;
        UE_LOG(LogTemp,Display,TEXT("Image54 %s frame=%d case=%d age=%d phase=%d stage=%d type=%d signal=%d,%d,%d counter=%d dismissal=%d eye=%s"),
            Label,Frame,Case,Age,int(W.Phase),int(W.RestartStage),int(W.SetPieceType),int(C[0].Gesture),int(C[1].Gesture),
            int(C[2].Gesture),W.Ref.Countdown(),int(W.Players[15].bSentOff),*MainCameraActor->GetActorLocation().ToCompactString());
        BernabeuCapture::Request(FString(TEXT("R54_"))+Label);
    };
    if (Case<0)
    {
        if (Age<=37) Close(0,4.78f,-1.41f,1.02f);
        if (Age==13) Shot(TEXT("whistle"));
        if (!Pilot && Age==80) Shot(TEXT("broadcast"));
    }
    if (Case==0 || Case==9 || Case==10)
    {
        if (Age<56) Close(1,6.5f,-2.5f,1.45f);
        if (Case==0 && Age==21) Shot(TEXT("flag"));
        if (Age==49) Shot(Case==0?TEXT("far"):Case==9?TEXT("middle"):TEXT("near"));
        if (Case==0 && Age==67)
        {
            LastCamera=-1;
            UpdateCamera(1.f/30.f);
            Shot(TEXT("offside"));
        }
        if (Case==0 && Age>110 && Age<166) Close(0,5.95f,-1.85f,1.36f);
        if (Case==0 && Age==144) Shot(TEXT("indirect"));
    }
    if (Case==1 || Case==8)
    {
        if (Age<72) Close(0,5.8f,1.43f,1.27f);
        if (Age==30) Shot(Case==1?TEXT("yellow"):TEXT("second"));
        if (Case==8 && Age==63) Shot(TEXT("dismissal"));
        if (Case==1 && Age==127) Shot(TEXT("wall"));
        if (Case==8 && Age==146) Shot(TEXT("ten"));
    }
    if (Case==2)
    {
        if (Age<40) Close(0,4.95f,1.5f);
        if (Age==21) Shot(TEXT("advantage"));
    }
    if (Case==3 || Case==7)
    {
        if (Age<63) Close(1,6.f,-1.75f);
        if (Age==36) Shot(Case==3?TEXT("throw"):TEXT("goalKick"));
        if (Case==3 && Age>=87 && Age<150) Close(1,6.25f,1.45f,1.42f);
        if (Case==3 && Age==164) Close(3,5.85f,.19f,1.39f);
        if (Case==3 && Age==164) Shot(TEXT("board"));
        if (Case==3 && Age==135) Shot(TEXT("sub"));
    }
    if (Case==4)
    {
        if (Age<64) Close(0,4.6f,-1.75f);
        if (Age==37) Shot(TEXT("spot"));
        if (Age==155) Shot(TEXT("penalty"));
    }
    if (Case==5)
    {
        if (Age>103 && Age<182) Close(0,5.4f,2.5f,1.08f);
        if (Age==148) Shot(TEXT("drop"));
    }
    if (Case==6)
    {
        // Play all eight seconds on the same sixty-hertz clock.
        if (Age>=115 && Age<=165) Close(0,4.85f,-2.65f);
        if (Age==143) Shot(TEXT("count"));
        if (Age>=247 && Age<=300) Close(1,6.42f,-2.3f);
        if (Age==277) Shot(TEXT("corner"));
    }
}


// Editor-only camera and lifetime audit. No fixture is settled and no
// playback state is supplied to the shot / duel solver.
void AFootballMatchManager::ReviewFieldBroadcast()
{
    using namespace YSim;
    static int Part=0, TickInPart=0, Frames=0;
    static bool Seen=false, First=false, Second=false;
    auto& W=SimWorld;
    auto Next=[&](){
        ++Part; TickInPart=0; Seen=First=Second=false;
    };
    auto Still=[&](const TCHAR* Label) {
        UE_LOG(LogTemp,Display,TEXT("Director54 %s part=%d n=%d tick=%d phase=%d camera=%d replay=%d position=%s"),
            Label,Part,TickInPart,W.Clock().Ticks,int(W.Phase),CameraMode,int(ShowingReview()),
            *MainCameraActor->GetActorLocation().ToCompactString());
        BernabeuCapture::Request(FString(TEXT("R54_"))+Label);
    };
    const int N=++TickInPart;
    if (++Frames>2800 || N>595)
    {
        UE_LOG(LogTemp,Error,TEXT("Director54 stalled part=%d n=%d phase=%d last=%d"),Part,N,int(W.Phase),int(W.Ref.LastReason));
        FPlatformMisc::RequestExit(false);
        return;
    }
    if (Part==0)
    {
        const TCHAR* Names[]={TEXT("referee"),TEXT("assistantA"),TEXT("assistantB"),TEXT("fourth")};
        const int Id=(N-1)/36;
        if (Id<4 && N%36==1) SetCameraMode(28+Id);
        if (Id<4 && N%36==32) Still(Names[Id]);
        if (N==145)
        {
            SetPaused(true);
            const bool Recording=Broadcast && Broadcast->Size>0;
            CycleReplayMode();
            const bool KeyOnly=ShowReplays() && KeyReplaysOnly() && Broadcast;
            CycleReplayMode();
            const bool Freed=!Broadcast && !ShowReplays();
            CycleReplayMode();
            UE_LOG(LogTemp,Display,TEXT("Modes58 key=%d off=%d all=%d"),
                int(KeyOnly),int(Freed),int(ShowReplays() && !KeyReplaysOnly()));
            UE_LOG(LogTemp,Display,TEXT("Toggle54 recording=%d freed=%d restored=%d"),
                   int(Recording),int(Freed),int(ShowReplays()));
            SetPaused(false);
            SetCameraMode(0);
            FOfficialReview::AddTime(W);
        }
        if (N>=157 && N<=204)
        {
            const auto& O=W.Ref.Crew[3];
            const auto At=FVector(O.Pos.X,O.Pos.Y,0)*100.;
            const auto Eye=At+FVector(-47,-532,157);
            MainCameraActor->SetActorLocationAndRotation(Eye,(At+FVector(0,0,138)-Eye).Rotation());
            MainCameraActor->GetCameraComponent()->SetFieldOfView(48.f);
            if (N==198) Still(TEXT("added"));
        }
        if (N==211)
        {
            W.Periods[0]={}; W.MatchMinutes=0;
            Next();
        }
        return;
    }
    if (Part>=1 && Part<=6)
    {
        if (N==1)
        {
            ReleaseBroadcast();
            constexpr int Order[]={11,12,0,13,1,14};
            FOfficialReview::Begin(W,Order[Part-1]);
            SetCameraMode(0);
        }
        if ((Part==2 || Part==6) && N>1 && N<=28 && W.Phase==EMatchPhase::LivePlay)
        {
            if (N<28) FOfficialReview::Approach(W,N-1);
            else FOfficialReview::Contact(W);
        }
        if (const auto* G=ReviewGraphic())
        {
            Seen=true;
            if (Part==6 && Broadcast && Broadcast->RefereeAt>0.f)
            {
                const float At=Broadcast->Age-Broadcast->RefereeAt;
                if (!First && At>0.f) { First=true; }
                if (!Second && At>.15f+float(Broadcast->Key-Broadcast->RefereeFirst+4)/(60.f*Broadcast->Speed))
                {
                    Second=true;
                    Still(TEXT("refPenalty"));
                    UE_LOG(LogTemp,Display,TEXT("Reverse54 angle=%d award=%d clip=%.2f"),G->Official,
                        int(W.bIsPenaltyKick),Broadcast->Duration-Broadcast->RefereeAt);
                }
            }
            else if (Part==5 && G->Progress>.27f) SkipReview();
            else if (Part==4 && G->Cancelled)
            {
                if (G->Verdict && Broadcast)
                {
                    static bool Listening=false, Television=false;
                    const float At=Broadcast->Age-Broadcast->VerdictAt;
                    if (!Listening && At>.48f) { Listening=true; Still(TEXT("earpiece")); }
                    if (!Television && At>1.44f) { Television=true; Still(TEXT("tv")); }
                    return;
                }
                if (!First && !G->DrawLines && Broadcast &&
                    Broadcast->Age>float(Broadcast->Key-Broadcast->First)/(60.f*Broadcast->Speed)+.105f)
                    { First=true; Still(TEXT("flaggedShot")); }
                if (!Second && G->DrawLines && Broadcast && Broadcast->Age>Broadcast->FreezeAt+1.23f)
                {
                    Second=true; Still(TEXT("cancelled"));
                    UE_LOG(LogTemp,Display,TEXT("Denied54 score=%d-%d source=%u pinned=%u receiver=%d diff=%.3f"),
                        W.HomeGoals,W.AwayGoals,G->Line.Step,Broadcast->ReleaseStep,G->Line.Involved,
                        G->Line.Edge[G->Line.Involved]-G->Line.Line);
                }
            }
            else if (Part==1)
            {
                if (!First && G->Progress>.055f) { First=true; Still(TEXT("buildUp")); }
                if (!Second && Broadcast && Broadcast->Age>float(Broadcast->Key-Broadcast->First)/(60.f*Broadcast->Speed)+.105f)
                    { Second=true; Still(TEXT("goal")); }
                if (G->Onside && G->Progress>.78f)
                {
                    static bool Legal=false;
                    if (!Legal) { Legal=true; Still(TEXT("onside")); }
                }
            }
            else if (Part==2)
            {
                if (!First && G->Progress>.33f) { First=true; Still(TEXT("approach")); }
                if (!Second && Broadcast && Broadcast->Age>
                    float(Broadcast->Key-Broadcast->First+3)/(60.f*Broadcast->Speed)+.16f)
                    { Second=true; Still(TEXT("foul")); }
                static int Count=0;
                static float Time=0;
                static bool Stable=true;
                if (Second && Broadcast && Count<43)
                {
                    ++Count;
                    if (Count==3)
                    {
                        HoldReview();
                        Time=Broadcast->Age;
                        SetReviewView(0);
                    }
                    if (Count==11 || Count==19 || Count==27) SetReviewView((Count-3)/8);
                    if (Count>=4 && Count<=34)
                    {
                        Stable&=G->Held && FMath::Abs(Time-Broadcast->Age)<.0001f &&
                            MatchOfficials.IsValidIndex(G->Official) && CameraMode==0;
                        if ((Count-3)%8==6)
                        {
                            const TCHAR* Views[]={TEXT("replayRef"),TEXT("replayAR1"),TEXT("replayAR2"),TEXT("replayFourth")};
                            const int Id=(Count-3)/8;
                            for (int32 K=0;K<4;++K) Stable&=MatchOfficials[K]->IsHidden()==(K==Id);
                            Stable&=G->Official==Id;
                            Still(Views[Id]);
                        }
                    }
                    if (Count==35) NudgeReview(-1);
                    if (Count==37)
                    {
                        Stable&=G->Held && Time>Broadcast->Age;
                        NudgeReview(1);
                    }
                    if (Count==39)
                    {
                        Stable&=FMath::Abs(Broadcast->Age-Time)<.0001f;
                        SetReviewView(-1);
                        RepeatReview();
                    }
                    if (Count==42)
                        UE_LOG(LogTemp,Display,TEXT("Controls54 fixed=%d frame=%.3f replayed=%d returned=%d"),
                            int(Stable),Time,int(!G->Held && Broadcast->Age<.5f),
                            int(G->Official<0 && !MatchOfficials[3]->IsHidden()));
                }
            }
            else if (Part==3 && G->DrawLines && !First && G->Progress>.46f)
            {
                First=true; Still(TEXT("var"));
                UE_LOG(LogTemp,Display,TEXT("Line54 player=%d defender=%d reference=%.4f edge=%.4f pass=%u contact=%u"),
                    G->Line.Involved,G->Line.Defender,G->Line.Line,G->Line.Edge[G->Line.Involved],G->Line.Step,W.Ref.SignalStep);
            }
        }
        else if (Seen && W.RestartStage==ERestartStage::Ready)
        {
            if (Part==3 && !Second) { Second=true;Still(TEXT("return")); }
            Next();
        }
        return;
    }
    if (Part==7)
    {
        if (N==1)
        {
            W.Half=2; W.HomeAttackDir=-1; W.Config.ExtraTimeIfDraw=false;
            W.ReviewPeriodEnd();
            PeriodPresentation.Update(W,0,{-42,38,0});
        }
        if (N==225) Still(TEXT("stats"));
        if (N==240)
        {
            UE_LOG(LogTemp,Display,TEXT("Between54 release=%d entries=%d score=%d-%d"),
                int(CastReleased && !Broadcast && !BallActor && PlayerActors.IsEmpty() && MatchOfficials.IsEmpty()),
                int(W.PlayerStats.size()),W.HomeGoals,W.AwayGoals);
            EndMatchAndReturnToHub(false);
            StartLiveMatch(false);
            Next();
        }
        return;
    }
    if (N==45) Still(TEXT("fresh"));
    if (N==62)
    {
        UE_LOG(LogTemp,Display,TEXT("Fresh54 officials=%d actors=%d goals=%d-%d calls=%d reviews=%d samples=%d"),
            MatchOfficials.Num(),PlayerActors.Num(),W.HomeGoals,W.AwayGoals,int(W.Ref.Log.size()),
            int(ShowingReview()),Broadcast?Broadcast->Size:-1);
        EndMatchAndReturnToHub(false);
        UE_LOG(LogTemp,Display,TEXT("Finished54 director=%d frames=%d"),int(!Broadcast && CastReleased),Frames);
        FPlatformMisc::RequestExit(false);
    }
}
