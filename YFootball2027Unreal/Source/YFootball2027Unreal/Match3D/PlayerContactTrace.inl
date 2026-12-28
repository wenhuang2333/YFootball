// Only in the independent 22-player audit. Keep every rendered sample of a
// close group, including a third player who did not receive a foul decision.
// No stepping, selecting of positions, camera movements or match mutations.
void FPlayerContactStage::ObserveSurfaces(const YSim::FSimMatchWorld& W,const Lineup& Players)
{
    using namespace PlayerContact;
    if(W.Phase==YSim::EMatchPhase::FullTime){
        if(ClosePairs){
            ClosePairs->Close();ClosePairs.Reset();
            UE_LOG(LogTemp,Display,TEXT("ContactField end records=%d missed=%d frames=%d"),Recorded,Missed,Passage);
        }
        return;
    }
    const int32 Label=++Passage;
    if(W.Half!=TracePeriod){
        TracePeriod=W.Half;
        UE_LOG(LogTemp,Display,TEXT("ContactField period=%d start=%d records=%d"),TracePeriod,Label,Recorded);
    }
    const bool Playing=W.Phase==YSim::EMatchPhase::LivePlay && W.RestartStage==YSim::ERestartStage::None;
    if(!Playing && !VisiblePause(W))return;
    std::array<FVector,Count> Position;
    uint32 Shown=0,Near=0;
    bool Whistle=false;
    for(int I=0;I<Count;++I){
        const auto* P=Players[I];
        if(!P || P->IsHidden())continue;
        Shown|=1u<<I;Position[I]=P->GetActorLocation();
        if(Actors[I].Interaction.Event.Stopped()){Near|=1u<<I;Whistle=true;}
    }
    if(!Playing && !Whistle)return;
    for(int I=0;I<Count;++I)if(Shown&(1u<<I)){
        for(int J=I+1;J<Count;++J)if(Shown&(1u<<J)){
            const double Window=Actors[I].Full || Actors[J].Full?189.:127.;
            if(FVector::DistSquared2D(Position[I],Position[J])<Window*Window)
                Near|=(1u<<I)|(1u<<J);
        }
    }
    if(!Near)return;
    if(!ClosePairs){
        const auto File=FPaths::ProjectSavedDir()/TEXT("ContactField.bin");
        ClosePairs=MakeShareable(IFileManager::Get().CreateFileWriter(*File));
        if(!ClosePairs){UE_LOG(LogTemp,Error,TEXT("Cannot record contact field"));return;}
    }
    // Independent of the simulation clock. At a high refresh rate two
    // presented poses can share one world step. Never discard either pose.
    const int32 Phase=Playing?100:101;
    for(int I=0;I<Count;++I)if(Near&(1u<<I)){
        const int32 Slot=I+(W.Players[I].Profile.bIsGK?32:0);
        if(Players[I]->WriteContactPose(*ClosePairs,Phase,Label,Slot,Recorded==0))++Recorded;
        else ++Missed;
    }
    if((Label&31)==0 || Whistle){
        UE_LOG(LogTemp,Display,TEXT("ContactField sample=%d step=%u half=%d team=%d ball=%d near=%u records=%d missed=%d"),
            Label,W.WorldStep(),W.Half,W.Ball.LastTouchTeam,W.Ball.OwnerIdx,Near,Recorded,Missed);
    }
    if((Label&127)==0)ClosePairs->Flush();
}
