// Editor -game only. Compare actual component socket locations, including the
// handedness conversion and root offsets, with a separately evaluated master.
static void ReviewGreeting60(UWorld* World,ACameraActor* Lens,
    const TArray<TWeakObjectPtr<AFootballPlayerActor>>& Models,const TArray<FString>& Shots,int32 N)
{
    if(!World || !Lens || Models.Num()!=6 || N<0)return;
    constexpr int32 Span=57;
    const int32 I=N/Span,T=N%Span;
    if(N==Span*Shots.Num())UE_LOG(LogTemp,Display,TEXT("Grip60 complete pairs=%d"),I);
    if(!Shots.IsValidIndex(I))return;
    TArray<FString> Row;
    Shots[I].ParseIntoArrayWS(Row);
    if(Row.Num()!=28){UE_LOG(LogTemp,Error,TEXT("Grip60 bad pair row %d"),I);return;}
    const bool Mirror=FCString::Atoi(*Row[1])!=0;
    const FVector Center(782.,560.,0.);
    if(!T){
        if(!N)for(TActorIterator<AFootballBallActor> B(World);B;++B)B->SetActorHiddenInGame(true);
        for(int32 K=0;K<2;++K){
            const int32 Start=4+12*K;
            auto Read=[&](int32 Off){return FCString::Atof(*Row[Start+Off]);};
            AFootballPlayerActor* A=Models[K].Get();
            if(!A)return;
            A->ConfigureAppearance(K!=0,false,Read(1)*.01f,Read(2),K?FLinearColor(.81,.82,.737):FLinearColor(.59,.009,.016),FLinearColor(.022,.028,.046));
            TArray<float> Values;
            for(int32 J=6;J<12;++J)Values.Add(Read(J));
            if(!A->SetPlayerBodyProfile(Read(3),Read(4),0.f,0.f,Values)){
                UE_LOG(LogTemp,Error,TEXT("Grip60 bad size %s"),*Row[Start]);return;
            }
            A->SetPresentationNumber(K?4:7);
            A->SetActorLocationAndRotation(Center,FRotator::ZeroRotator);
            A->SetActorHiddenInGame(false);
        }
    }
    if(!Models[0]->SampleGreetingWith(Models[1].Get(),T/60.f,Mirror)){
        UE_LOG(LogTemp,Error,TEXT("Grip60 failed sample %d %d"),I,T);return;
    }
    FVector Hands=FVector::ZeroVector,Forearms=FVector::ZeroVector;
    for(int32 K=0;K<2;++K){
        auto* A=Models[K].Get();
        FString Points;
        int32 Joint=0;
        for(const TCHAR* Stem:{TEXT("upperarm"),TEXT("lowerarm"),TEXT("hand"),TEXT("thumb_03"),TEXT("index_03"),TEXT("middle_03"),TEXT("pinky_03")}){
            const FName Bone(*FString::Printf(TEXT("%s_%s"),Stem,Mirror?TEXT("l"):TEXT("r")));
            const FVector P=A->PresentationPoint(Bone)-Center;
            Points+=FString::Printf(TEXT(" %.5f %.5f %.5f"),-P.Y,P.X,P.Z);
            if(Joint==1)Forearms+=P*.5;
            if(Joint==2)Hands+=P*.5;
            ++Joint;
        }
        UE_LOG(LogTemp,Display,TEXT("Grip60 pose %d %d %d%s"),I,T,K,*Points);
    }
    const double Flip=Mirror?-1.:1.;
    FVector Focus=Center+FVector(48.,20.*Flip,104.),Offset(-155.,395.*Flip,27.);
    if(T>=16 && T<37){
        const bool Above=(I%4)<2;
        Focus=Center+Hands-FVector(0.,0.,4.6);
        Offset=Above?FVector(-12.,42.*Flip,34.):FVector(17.,-55.*Flip,6.9);
    }else if(T>=37){
        if(I%4<2){
            const FVector Knee=Models[0]->PresentationPoint(Mirror?TEXT("calf_l"):TEXT("calf_r"));
            Focus=Knee+FVector(0.,0.,I%2?12.:-19.);
            Offset=FVector(61.,86.*Flip,I%2?9.:-2.);
        }else{
            Focus=Center+.28*Hands+.72*Forearms;
            Offset=FVector(-43.,107.*Flip,8.);
        }
    }
    Lens->SetActorLocationAndRotation(Focus+Offset,(-Offset).Rotation());
    if(T==13 || T==26 || T==48){
        const FString Name=FString::Printf(TEXT("Perf34_Greeting_%02d_%02d"),I,T+1);
        if(FParse::Param(FCommandLine::Get(),TEXT("PlayerMeasureOnly"))){UE_LOG(LogTemp,Display,TEXT("PlayerMeasure %s"),*Name);}
        else{FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/(Name+TEXT(".png")),false,false);}
    }
}
