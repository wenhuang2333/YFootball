// Standalone review only. Send the same input events a player uses and read the next frame.
void AMunichMatchday::VerifyPreviewControls()
{
    auto* PC=GetWorld()->GetFirstPlayerController();
    if(!PC || !PC->GetPawn() || !PC->PlayerCameraManager || bStartOnView) return;
    const FKey Keys[]={EKeys::M,EKeys::K,EKeys::F,EKeys::M,
        EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five,
        EKeys::Six,EKeys::Seven,EKeys::Eight,EKeys::Nine,EKeys::Zero,
        EKeys::N,EKeys::N,EKeys::B,EKeys::B,EKeys::P,EKeys::P,
        EKeys::Z,EKeys::X,EKeys::T,EKeys::V,EKeys::Six,EKeys::Four};
    if(ProbeStep<8){++ProbeStep;return;}
    const int32 Index=(ProbeStep-8)/5;
    const int32 Part=(ProbeStep-8)%5;
    if(Index>=int32(UE_ARRAY_COUNT(Keys)))
    {
        UE_LOG(LogTemp,Display,TEXT("MUNICH INPUT %s steps=%d"),bInputPassed?TEXT("VERIFIED"):TEXT("FAILED"),Index);
        ProbeStep=-1;
        return;
    }
    const FKey Key=Keys[Index];
    if(Part==0 || Part==2)
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key,Part==0?IE_Pressed:IE_Released,Part==0?1.f:0.f));
    if(Part==2)
    {
        bool OK=false;
        if(Index<=3)
        {
            const int Expected[]={1,0,-1,0};
            const int View=Expected[Index];
            auto* Desired=Views.IsValidIndex(View)?static_cast<AActor*>(Views[View].Get()):static_cast<AActor*>(PC->GetPawn());
            OK=(SelectedCamera==View && PC->GetViewTarget()==Desired);
            if(Index==2 && Views.IsValidIndex(0)) OK &= FVector::Dist(Desired->GetActorLocation(),Views[0]->GetActorLocation())<150.;
        }
        else if(Index<9) OK=int32(Period)==Index-4;
        else if(Index<14) OK=int32(Weather)==Index-9;
        else if(Index<16) OK=bDeparting==(Index==14);
        else if(Index<18) OK=FMath::IsNearlyEqual(Attendance,Index==16?0.f:.88f);
        else if(Index<20) OK=bPreviewPaused==(Index==18);
        else if(Index<23) OK=int32(ActiveCue)==Index-19 && ShowCount==Index-19;
        else if(Index==23) OK=ActiveCue==EMunichCue::None && Elapsed<0;
        else if(Index==24) OK=Weather==EMunichWeather::Clear;
        else OK=Period==EMunichTime::Dusk;
        bInputPassed &= OK;
        UE_LOG(LogTemp,Display,TEXT("Munich input index=%d key=%s pass=%d view=%d period=%d weather=%d cue=%d attendance=%.2f"),
               Index,*Key.ToString(),int32(OK),SelectedCamera,int32(Period),int32(Weather),int32(ActiveCue),Attendance);
    }
    ++ProbeStep;
}
