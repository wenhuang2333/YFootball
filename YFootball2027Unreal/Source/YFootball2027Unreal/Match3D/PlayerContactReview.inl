#include "PlayerContactReview.h"
#include "PlayerContactWallTrial.h"
#include "HAL/FileManager.h"
#include "PlayerContactStories.inl"
// No cue or SamplePresentation is injected here. Feed fixed positions and
// decisions into the very same presentation stage as a live match.
static void ReviewContactCourse(UWorld* World,ACameraActor* Camera,
    const TArray<TWeakObjectPtr<AFootballPlayerActor>>& Models,const TArray<FString>& Sheets,int32 Index)
{
    using Test=FContactCourse;
    if(!World || !Camera || Index<0 || Models.Num()!=6)return;
    if(FParse::Param(FCommandLine::Get(),TEXT("DuelStories"))){
        ReviewPlayableContact(World,Camera,Models,Index);
        return;
    }
    static TUniquePtr<YSim::FSimMatchWorld> State;
    static TUniquePtr<FPlayerContactStage> Stage;
    static TUniquePtr<FArchive> Trace;
    static TWeakObjectPtr<AFootballBallActor> Ball;
    static const bool Legacy=FParse::Param(FCommandLine::Get(),TEXT("DuelOriginal"));
    static const bool Reverse=FParse::Param(FCommandLine::Get(),TEXT("DuelReverse"));
    static const bool Numeric=FParse::Param(FCommandLine::Get(),TEXT("DuelMeasure"));
    int32 T=Index,Group=-1;
    for(const FString& Line:Sheets){
        const int32 Candidate=FCString::Atoi(*Line);
        static_assert(Test::Count==YWallTrial::First);
        if(Candidate<0 || Candidate>=YWallTrial::First+YWallTrial::Count)return;
        const int32 Span=Candidate>=YWallTrial::First?YWallTrial::Length:Test::Length(Candidate);
        if(T<Span){Group=Candidate;break;}
        T-=Span;
    }
    if(Group<0){
        if(T==0){
            if(Trace){Trace->Close();Trace.Reset();}
            UE_LOG(LogTemp,Display,TEXT("ContactComplete frames=%d original=%d reverse=%d"),Index,Legacy,Reverse);
        }
        return;
    }
    const bool Wall=Group>=YWallTrial::First;
    const auto PlayerId=[&](int K){return Wall?YWallTrial::Role(K):Test::Player(K);};
    if(Index==0){
        Trace.Reset(IFileManager::Get().CreateFileWriter(*(FPaths::ProjectSavedDir()/TEXT("ContactPose.bin"))));
        for(TActorIterator<AFootballBallActor> It(World);It;++It){
            It->SetActorHiddenInGame(true);
            if(!Ball.IsValid())Ball=*It;
        }
        if(!Ball.IsValid())Ball=World->SpawnActor<AFootballBallActor>();
        if(Ball.IsValid())Ball->SetActorHiddenInGame(false);
    }
    if(!T){
        State=MakeUnique<YSim::FSimMatchWorld>();
        Stage=MakeUnique<FPlayerContactStage>();
        if(Wall)YWallTrial::Prepare(*State,Group-YWallTrial::First);
        else Test::Load(*State,Group);
        for(int32 K=0;K<6;++K){
            auto* Actor=Models[K].Get();
            const auto& P=State->Players[PlayerId(K)];
            const bool Hidden=P.bSentOff || (Wall && K>=4);
            Actor->SetActorHiddenInGame(Hidden);
            if(Hidden)continue;
            const FLinearColor Shirt=P.Profile.bIsGK?FLinearColor(.035,.48,.22):
                P.Team?FLinearColor(.88,.87,.83):FLinearColor(.58,.009,.016);
            Actor->ConfigureAppearance(P.Team,P.Profile.bIsGK,P.Profile.HeightM,P.Profile.WeightKg,Shirt,FLinearColor(.02,.025,.048));
            Actor->SetActorLocationAndRotation(FVector(P.Pos.X,P.Pos.Y,P.Pos.Z)*100.,
                FRotator(0,FMath::RadiansToDegrees(P.FacingYawRad),0));
        }
    }
    auto& W=*State;
    if(Wall)YWallTrial::Play(W,Group-YWallTrial::First,T);
    else Test::Step(W,Group,T);
    FPlayerContactStage::Lineup Lineup{};
    for(int32 K=0;K<(Wall?4:6);++K)if(!W.Players[PlayerId(K)].bSentOff)Lineup[PlayerId(K)]=Models[K].Get();
    const FVector Previous=Ball.IsValid()?Ball->GetActorLocation():FVector::ZeroVector;
    constexpr float Dt=1.f/60.f;
    if(!Legacy)Stage->Gather(W,Dt,Lineup);
    if(Ball.IsValid())Ball->SyncFromSim(W.Ball,Dt);
    const int32 Victim=Wall?15:Test::Victim(Group);
    for(int32 Ord=0;Ord<6;++Ord){
        const int32 K=Reverse?5-Ord:Ord;
        const int32 I=PlayerId(K);
        auto* Subject=Lineup[I];
        if(!Subject)continue;
        const auto& P=W.Players[I];const auto& Item=Stage->Actors[I];
        Subject->ObserveMatch(W,I,Dt,Previous,Legacy?nullptr:&Item);
        Subject->LiveBall=FVector(W.Ball.Pos.X,W.Ball.Pos.Y,W.Ball.Pos.Z)*100.;
        Subject->SyncFromSim(P,false,I==W.Ball.OwnerIdx,Dt);
        FVector Location;
        if(Ball.IsValid() && Subject->PresentationBall(Location))Ball->SetActorLocation(Location);
        if(Group==12 && I==Victim && T>=Test::Mark && Item.Full){
            FVector Left,Right;
            const bool Known=Subject->PresentationGloveCenters(Left,Right);
            const FVector Displayed=Ball.IsValid()?Ball->GetActorLocation():FVector::ZeroVector;
            UE_LOG(LogTemp,Display,TEXT("ContactGloves f=%d known=%d span_mm=%.4f ball_mm=%.4f height_cm=%.4f"),
                T,int(Known),Known?10.*(Left-Right).Size():-1.,Known?10.*((Left+Right)*.5-Displayed).Size():-1.,Displayed.Z);
        }
        if(!Trace || !Subject->WriteContactPose(*Trace,Group,T,K))
            UE_LOG(LogTemp,Error,TEXT("ContactReadbackMissing %d %d %d"),Group,T,K);
        const bool Periodic=T%6==0 || T==Test::Mark;
        if(Periodic)UE_LOG(LogTemp,Display,TEXT("ContactRead %d %d %d %s %s %.4f %.4f %.4f %d %d %.4f %.4f %.4f"),
            Group,T,K,*Subject->ShownBodyAction().ToString(),*Item.Take.ToString(),P.Pos.X,P.Pos.Y,P.Profile.HeightM,
            int(P.BodyContacts),int(Item.Interaction.Event.Part),Item.Interaction.Event.Age,
            Item.Interaction.Sides[0].Guard,Item.Interaction.Sides[1].Guard);
    }
    if(Wall){
        const auto Centre=(Lineup[13]->GetActorLocation()+Lineup[14]->GetActorLocation()+
            Lineup[15]->GetActorLocation()+Lineup[16]->GetActorLocation())*.25+FVector(0.,0.,100.);
        const bool ReverseSide=FParse::Param(FCommandLine::Get(),TEXT("DuelFarSide"));
        const FVector Eye=Centre+(ReverseSide?FVector(480.,188.,63.):FVector(-455.,-108.,45.));
        Camera->SetActorLocationAndRotation(Eye,(Centre-Eye).Rotation());
        const auto Sphere=Ball.IsValid()?Ball->GetActorLocation():FVector::ZeroVector;
        UE_LOG(LogTemp,Display,TEXT("WallFlight %d %d %d %.6f %.6f %.6f %.6f %.6f %.6f"),Group,T,
            W.Ball.LastTouchPlayerIdx,W.Ball.Pos.X*100.f,W.Ball.Pos.Y*100.f,W.Ball.Pos.Z*100.f,Sphere.X,Sphere.Y,Sphere.Z);
        if(!Numeric && (T==24 || T==60 || T==74 || T==82 || T==90 || T==94 || T==96 ||
            T==99 || T==106 || T==115 || T==129 || T==155)){
            const FString Shot=FString::Printf(TEXT("Contact_%02d_%03d.png"),Group,T);
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/Shot,false,false);
        }
        return;
    }
    const FVector First=Lineup[Victim]->GetActorLocation();
    const FVector Second=Lineup[14]->GetActorLocation();
    const FVector Opposite=Group<2?Lineup[15]->GetActorLocation():Second;
    const double Wide=FMath::Max(FVector::Dist2D(First,Second),FVector::Dist2D(First,Opposite));
    const bool Follow=T>=72 && Group>=6;
    const FVector Mid=Group<2?(First+Second+Opposite)/3.:(Follow?First*.67+Second*.33:(First+Second)*.5);
    const FVector Target=FVector(Mid.X,Mid.Y,Group==5?127.:91.);
    const FVector Side=Group==0?FVector(1,.18,.18):Group==1?FVector(-1.,-.49,.47):
        Group==2?FVector(.27,1.,.14):Group==3?FVector(.52,-1.,.41):
        Group==4?FVector(1.,-.31,.22):Group==5?FVector(.75,1.,.27):
        Group==6 || Group==7 || Group>=13?FVector(.74,-1.,.43):
        Group==10 || Group==11?FVector(.18,1.,.27):FVector(.43,-.91,.32);
    static const bool OtherSide=FParse::Param(FCommandLine::Get(),TEXT("DuelFarSide"));
    const double Distance=FMath::Max(405.,Wide*1.12+217.);
    const FVector ReverseAngle(-Side.X+.36*Side.Y,-Side.Y-.36*Side.X,.43);
    const FVector Eye=Target+(OtherSide?ReverseAngle:Side).GetSafeNormal()*Distance;
    static const bool Detail=FParse::Param(FCommandLine::Get(),TEXT("DuelDetail"));
    bool Capture=false;
    if(Detail){
        // Audit only. Frame the *pair* from the true joints after both updates.
        auto* Receiver=Lineup[Victim];
        auto* Marker=Lineup[14];
        FVector Centre;
        const bool Low=(Group==6 || Group==7 || Group==13 || Group==14 || Group==17 || Group==19 || Group==20);
        if(Low){
            // Keep both contact candidates in frame. Nearest-ankle order can
            // reverse at the crossing. Follow the chosen axis from one side.
            double Closest=DBL_MAX;
            Centre=Mid;
            for(auto A:{TEXT("foot_l"),TEXT("foot_r")})for(auto B:{TEXT("foot_l"),TEXT("foot_r")}){
                const FVector P=Receiver->PresentationPoint(A),Q=Marker->PresentationPoint(B);
                const double Gap=FVector::DistSquared(P,Q);
                if(Gap<Closest){Closest=Gap;Centre=(P+Q)*.5;}
            }
            Centre.Z=FMath::Max(34.,Centre.Z+17.);
        }else{
            const FName Focus=Group==5 || Group==10 || Group==11 || Group==18 ? TEXT("head") : TEXT("spine_03");
            Centre=(Receiver->PresentationPoint(Focus)+Marker->PresentationPoint(Focus))*.5;
            Centre.Z+=Group==12?-6.:7.;
        }
        FVector SideAxis=FVector::CrossProduct(FVector::UpVector,(First-Second).GetSafeNormal2D());
        if(SideAxis.IsNearlyZero())SideAxis=FVector::RightVector;
        const FVector FaceAt=Receiver->GetActorForwardVector();
        if(FVector::DotProduct(SideAxis,FaceAt)<0.)SideAxis=-SideAxis;
        const double Pull=FMath::Clamp(Wide*.61-39.,0.,175.);
        const FVector Lens=Centre+(SideAxis+FVector::UpVector*(Low?.238:.103)).GetSafeNormal()*
            ((Low?161.:186.)+Pull);
        Camera->SetActorLocationAndRotation(Lens,(Centre-Lens).Rotation());
        Capture=T==30 || T==36 || T==40 || T==42 || T==44 || T==49 || T==54 || T==62 || T==80;
    }else{
        Camera->SetActorLocationAndRotation(Eye,(Target-Eye).Rotation());
        Capture=T==25 || T==33 || T==39 || T==46 || T==57 || T==74 || T==96 ||
            (Test::Length(Group)>121 && (T==110 || T==143 || T==166));
    }
    if(!Numeric && Capture){
        const FString Name=FString::Printf(TEXT("Contact_%02d_%03d.png"),Group,T);
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/Name,false,false);
    }
}
