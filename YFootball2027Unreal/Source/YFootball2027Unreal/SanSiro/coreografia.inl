// Included once by SiroDirector.cpp. Tifo only exists in the new Milan
// exhibition map. Instance ownership and attendance stay in SupporterSection.
struct FSiroTifo
{
    TArray<TWeakObjectPtr<UInstancedStaticMeshComponent>> Sections;
    TArray<TWeakObjectPtr<UMaterialInstanceDynamic>> Drivers;
    bool bRaised=false;
    float Progress=0.f;

    void Bind(AActor& Bank)
    {
        if (auto* C=Bank.FindComponentByClass<UInstancedStaticMeshComponent>())
        {
            Sections.Add(C);
        }
    }

    int32 Active() const
    {
        int32 Total=0;
        for (const auto& Ref:Sections)
            if (auto* C=Ref.Get()) Total+=C->GetInstanceCount();
        return Total;
    }

    void Run(float Dt,const TArray<TObjectPtr<UMaterialInstanceDynamic>>& Registered)
    {
        const float Goal=bRaised ? 1.f : 0.f;
        if (Progress==Goal) return;
        // Bind only after the director has installed its shared dynamic
        // instances. The originals still receive the normal Cheer updates.
        if (Drivers.IsEmpty())
        {
            for (const auto& Ref:Sections)
            {
                auto* C=Ref.Get();
                if (!C) continue;
                for (int32 I=0;I<C->GetNumMaterials();++I)
                {
                    auto* M=Cast<UMaterialInstanceDynamic>(C->GetMaterial(I));
                    if (!M) continue;
                    for (const auto& Known:Registered)
                    {
                        if (M!=Known.Get()) continue;
                        Drivers.AddUnique(TWeakObjectPtr<UMaterialInstanceDynamic>(M));
                        break;
                    }
                }
            }
            if (Drivers.IsEmpty())
            {
                UE_LOG(LogTemp,Error,TEXT("SIRO TIFO no registered materials"));
                bRaised=false;
                return;
            }
        }
        // Reversing in mid-flight continues from the current hand position.
        // No controller, transform, or draw call per placard.
        const float Speed=1.f/(bRaised ? 2.72f : 2.28f);
        Progress=FMath::FInterpConstantTo(Progress,Goal,Dt,Speed);
        static const FName Parameter(TEXT("Tifo54"));
        for (const auto& Ref:Drivers)
            if (auto* M=Ref.Get()) M->SetScalarParameterValue(Parameter,Progress);
        if (Progress==Goal)
        {
            UE_LOG(LogTemp,Display,TEXT("SIRO TIFO complete up=%d occupied=%d sections=%d materials=%d"),
                int32(bRaised),Active(),Sections.Num(),Drivers.Num());
        }
    }
};

void ASiroDirector::SetTifo(bool bRaise)
{
    if (!bReady || SiteIndex!=0 || !Tifo || Tifo->bRaised==bRaise) return;
    Tifo->bRaised=bRaise;
    UE_LOG(LogTemp,Display,TEXT("SIRO TIFO request up=%d occupied=%d progress=%.4f"),
        int32(bRaise),Tifo->Active(),Tifo->Progress);
}
