// Part of the coach dialog. Changing a busy number needs a second, explicit
// confirmation showing both names. No editable digits can leak partial values.
static TSharedRef<SWidget> BuildShirtPanel(const FYFViewCtx& Ctx)
{
    auto* GI = Ctx.GI;
    auto* State = Ctx.State;
    TArray<int32> Registered = GI->StartingXI;
    Registered.Append(GI->BenchIndices);
    int32 Owner[100];
    for (int32& I : Owner) I = INDEX_NONE;
    for (int32 I : Registered) Owner[GI->ShirtNumber(I)] = I;
    if (!Registered.Contains(State->ShirtSelection))
    {
        State->ShirtSelection = Registered.IsEmpty() ? INDEX_NONE : Registered[0];
        State->ShirtChoice = 0;
    }
    const int32 Player = State->ShirtSelection;
    const int32 Current = GI->ShirtNumber(Player);
    const int32 Wanted = FMath::Clamp(State->ShirtChoice, 0, 99);
    const int32 Other = Owner[Wanted];
    auto Label = [](const FString& S, int Size)
    {
        return SNew(STextBlock).Text(FText::FromString(S)).Font(FYFStyle::Font(Size,true)).ColorAndOpacity(FYFStyle::Navy());
    };
    auto Name = [GI](int32 I) -> FString
    {
        if (!GI->OwnedPlayers.IsValidIndex(I)) return TEXT("暂无球员");
        const auto& P = GI->OwnedPlayers[I];
        return ShortPlayerDisplayName(P.NameCN.IsEmpty() ? P.NameEN : P.NameCN);
    };
    TSharedRef<SHorizontalBox> Players = SNew(SHorizontalBox);
    for (int Col = 0; Col < 2; ++Col)
    {
        auto Column = SNew(SVerticalBox);
        Column->AddSlot().AutoHeight().Padding(3,0,0,5)[Label(Col ? TEXT("替补") : TEXT("首发"),11)];
        for (int32 I : (Col ? GI->BenchIndices : GI->StartingXI))
        {
            Column->AddSlot().AutoHeight().Padding(2,2)
            [
                SNew(SYFNeoButton).MinHeight(25).FontSize(10).ShadowOffset(1).ContentPadding(FMargin(3,2))
                .Label(FString::Printf(TEXT("%02d   %s"), GI->ShirtNumber(I), *Name(I)))
                .Variant(I==Player ? EYFButtonVariant::Violet : EYFButtonVariant::Cream)
                .OnClicked(FOnClicked::CreateLambda([Ctx,I] {
                    Ctx.State->ShirtSelection=I;
                    Ctx.State->ShirtChoice=0;
                    Ctx.Refresh();
                    return FReply::Handled();
                }))
            ];
        }
        Players->AddSlot().FillWidth(1).Padding(0,0,5,0)[Column];
    }

    auto Grid = SNew(SVerticalBox);
    for (int Row=0; Row<9; ++Row)
    {
        auto Line = SNew(SHorizontalBox);
        for (int Col=0; Col<11; ++Col)
        {
            const int32 N=Row*11+Col+1;
            const bool Busy=Owner[N]!=INDEX_NONE;
            Line->AddSlot().FillWidth(1).Padding(2)
            [
                SNew(SYFNeoButton).MinHeight(26).FontSize(10).ShadowOffset(1).ContentPadding(FMargin(1))
                .Label(FString::FromInt(N))
                .Variant(N==Wanted ? EYFButtonVariant::Lime : N==Current ? EYFButtonVariant::Violet :
                    Busy ? EYFButtonVariant::Navy : EYFButtonVariant::Cream)
                .ToolTipText(FText::FromString(Busy ? Name(Owner[N]) : TEXT("可用")))
                .OnClicked(FOnClicked::CreateLambda([Ctx,N] {
                    Ctx.State->ShirtChoice=N;
                    Ctx.Refresh();
                    return FReply::Handled();
                }))
            ];
        }
        Grid->AddSlot().AutoHeight()[Line];
    }
    const bool CanApply=Current && Wanted && Current!=Wanted;
    const bool Exchange=CanApply && Other!=INDEX_NONE;
    const FString Summary = Exchange ?
        FString::Printf(TEXT("%s  %d → %d      %s  %d → %d"), *Name(Player),Current,Wanted,*Name(Other),Wanted,Current) :
        CanApply ? FString::Printf(TEXT("%s  %d → %d"),*Name(Player),Current,Wanted) :
        TEXT("选择号码，深色号码可与队友互换");
    return SNew(SBorder).BorderImage(FYFStyle::WhiteBrush())
        .BorderBackgroundColor(FYFStyle::WithAlpha(FYFStyle::NavyDeep(),.72f))
        .HAlign(HAlign_Center).VAlign(VAlign_Center)
        [
            SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
            [
                SNew(SBox).WidthOverride(810)
                [
                    SNew(SYFNeoBox).FillColor(FYFStyle::BgCream()).BorderColor(FYFStyle::Navy())
                    .ContentPadding(FMargin(18)).ShadowColor(FYFStyle::Violet())
                    [
                        SNew(SVerticalBox)
                        + SVerticalBox::Slot().AutoHeight().Padding(0,0,0,10)
                        [
                            SNew(SHorizontalBox)
                            + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Label(TEXT("球衣号码"),16)]
                            + SHorizontalBox::Slot().AutoWidth().Padding(0,0,6,0)
                            [ SNew(SYFNeoButton).Label(TEXT("教练与阵型")).FontSize(10).MinHeight(28)
                              .OnClicked(FOnClicked::CreateLambda([Ctx]{Ctx.State->bShirtPanel=false; Ctx.Refresh(); return FReply::Handled();})) ]
                            + SHorizontalBox::Slot().AutoWidth()
                            [ SNew(SYFNeoButton).Label(TEXT("关闭")).FontSize(10).MinHeight(28)
                              .OnClicked(FOnClicked::CreateLambda([Ctx]{Ctx.State->bShowCoachModal=false; Ctx.State->bShirtPanel=false; Ctx.Refresh(); return FReply::Handled();})) ]
                        ]
                        + SVerticalBox::Slot().AutoHeight()
                        [
                            SNew(SHorizontalBox)
                            + SHorizontalBox::Slot().FillWidth(.42f)[Players]
                            + SHorizontalBox::Slot().FillWidth(.58f).Padding(12,0,0,0)
                            [
                                SNew(SVerticalBox)
                                + SVerticalBox::Slot().AutoHeight().Padding(0,0,0,5)
                                [ Label(FString::Printf(TEXT("%s   ·   当前 %d 号"),*Name(Player),Current),12) ]
                                + SVerticalBox::Slot().AutoHeight()[Grid]
                                + SVerticalBox::Slot().AutoHeight().Padding(0,8,0,6)[Label(Summary,10)]
                                + SVerticalBox::Slot().AutoHeight()
                                [
                                    SNew(SYFNeoButton).Label(Exchange ? TEXT("确认互换") : TEXT("确认改号"))
                                    .Variant(EYFButtonVariant::Lime).Enabled(CanApply).MinHeight(33)
                                    .OnClicked(FOnClicked::CreateLambda([Ctx,Player,Wanted,Other,Current] {
                                        const bool Ok=Ctx.GI->ShirtNumber(Player)==Current &&
                                            Ctx.GI->ChangeShirtNumber(Player,Wanted,Other);
                                        Ctx.State->ShirtChoice=0;
                                        Ctx.Toast(Ok ? TEXT("已更新球衣号码") : TEXT("阵容已变动，请重新选择"));
                                        Ctx.Refresh();
                                        return FReply::Handled();
                                    }))
                                ]
                            ]
                        ]
                        + SVerticalBox::Slot().AutoHeight().Padding(2,10,0,0)
                        [ Label(TEXT("首发与替补共用 1–99 号。球员移入更衣室时释放号码，重返阵容时自动补号。"),10) ]
                    ]
                ]
            ]
        ];
}
