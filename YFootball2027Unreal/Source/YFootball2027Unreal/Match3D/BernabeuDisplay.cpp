#include "Match3D/BernabeuShow.h"
#include "Components/TextRenderComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "ProfilingDebugging/CsvProfiler.h"

namespace MadridType
{
    constexpr TCHAR Symbols[]=TEXT(" 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ-:+./'&");
    int32 Code(TCHAR Ch)
    {
        if(!Ch) return 0;
        const auto* Found=FCString::Strchr(Symbols,FChar::ToUpper(Ch));
        return Found?int32(Found-Symbols):INDEX_NONE;
    }
}

void ABernabeuShow::SetupDisplay()
{
    if(!ScoreFinish) return;
    // Four display faces, one immutable draw section. Local +Y is the left
    // edge when looking straight at the original text component.
    auto* C=NewObject<UProceduralMeshComponent>(this);
    C->SetCanEverAffectNavigation(false);
    C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    C->SetCastShadow(false);
    C->SetupAttachment(Roof);
    ScoreMesh=C;
    ScoreMID=UMaterialInstanceDynamic::Create(ScoreFinish,this);
    C->SetMaterial(0,ScoreMID);
    TArray<FVector> V,N;
    TArray<FVector2D> UV;
    TArray<int32> I;
    for(int32 Side=0;Side<4;++Side)
    {
        const auto& Screen=Screens[Side];
        const FTransform Pose=Screen->GetRelativeTransform();
        const int32 Base=V.Num();
        const float Half=Side%2==0?1515.f:2190.f;
        const float Rise=Side%2==0?201.f:185.f;
        for(FVector2D Tex:{FVector2D(0,0),FVector2D(1,0),FVector2D(1,1),FVector2D(0,1)})
        {
            UV.Add(Tex);
            V.Add(Pose.TransformPosition(FVector(6.,(1.-2.*Tex.X)*Half,(1.-2.*Tex.Y)*Rise)));
            N.Add(Pose.GetUnitAxis(EAxis::X));
        }
        I.Append({Base,Base+1,Base+2,Base+2,Base+3,Base});
    }
    C->CreateMeshSection(0,V,I,N,UV,TArray<FColor>(),TArray<FProcMeshTangent>(),false);
    C->RegisterComponent();
    for(int J=0;J<12;++J)
    {
        ScoreNames[J]=FName(*FString::Printf(TEXT("Strip%d"),J));
        ScoreCodes[J]=FLinearColor(-1,-1,-1,1);
    }
    DisplayLine(TEXT("REAL MADRID"),false);
    UE_LOG(LogTemp,Display,TEXT("MADRID64 scoreboard faces=4 permanent_vertices=%d"),V.Num());
}

void ABernabeuShow::DisplayLine(const FString& Line,bool Flash)
{
    CSV_SCOPED_TIMING_STAT_EXCLUSIVE(MadridScore);
    const int32 Count=Line.Len();
    int32 Codes[36]={};
    bool Supported=ScoreMID && ScoreMesh && Count>0 && Count<=36;
    for(int32 I=0;Supported && I<Count;++I)
    {
        Codes[I]=MadridType::Code(Line[I]);
        Supported=Codes[I]!=INDEX_NONE;
    }
    if(ScoreMesh && ScoreMesh->IsVisible()!=Supported) ScoreMesh->SetVisibility(Supported);
    if(bUseStrip!=Supported)
    {
        for(const auto& Text:Screens) Text->SetVisibility(!Supported);
        bUseStrip=Supported;
    }
    if(!Supported)
    {
        // Localised names and older maps retain their full font support.
        const FText SharedLine=FText::FromString(Line);
        for(const auto& Text:Screens)
        {
            Text->SetText(SharedLine);
            Text->SetTextRenderColor(Flash?FColor(255,190,25):FColor::White);
        }
        return;
    }
    for(int32 J=0;J<12;++J)
    {
        const FLinearColor Next(Codes[J*3],Codes[J*3+1],Codes[J*3+2],1.f);
        if(Next==ScoreCodes[J]) continue;
        ScoreCodes[J]=Next;
        ScoreMID->SetVectorParameterValue(ScoreNames[J],Next);
    }
    if(Count!=DisplayWidth)
    {
        DisplayWidth=Count;
        ScoreMID->SetScalarParameterValue(TEXT("Letters"),float(Count));
    }
    if(bDisplayFlash!=Flash)
    {
        bDisplayFlash=Flash;
        ScoreMID->SetScalarParameterValue(TEXT("Flash"),Flash?1.f:0.f);
    }
}
