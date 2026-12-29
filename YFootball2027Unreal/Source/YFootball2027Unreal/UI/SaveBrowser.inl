// The browser retains summaries only. A reload reads the selected file afresh.
struct FYFSaveBrowser
{
    enum class EConfirm { None, Replace, Delete };
    TArray<FYFCareerFile> Rows;
    FString Selected, NewName;
    EConfirm Confirm=EConfirm::None;
    static void Open(const FYFViewCtx& C,const FString& Select=FString())
    {
        auto Browser=MakeShared<FYFSaveBrowser>();
        Browser->Rows=C.GI->CareerFiles();
        Browser->Selected=Select.IsEmpty()?C.GI->LocalFile:Select;
        if (!Browser->Rows.IsEmpty() && !Browser->Rows.ContainsByPredicate([&](const auto& R){return R.File==Browser->Selected;}))
            Browser->Selected=Browser->Rows[0].File;
        C.State->SaveBrowser=Browser;
    }
    static TSharedRef<SWidget> Build(const FYFViewCtx& C)
    {
        using namespace FYFStyle;
        using Style=EYFButtonVariant;
        const auto B=C.State->SaveBrowser;
        const auto LocalOffset=FTimespan::FromMinutes(FMath::RoundToInt((FDateTime::Now()-FDateTime::UtcNow()).GetTotalMinutes()));
        const bool Playing=C.GI->IsLocalCareer();
        const auto* Choice=B->Rows.FindByPredicate([&](const auto& R){return R.File==B->Selected;});
        const auto Action=[C](const FString& Title,Style Variant,TFunction<void()> Click,bool Enabled=true)
        {
            return SNew(SYFNeoButton).Label(Title).Enabled(Enabled).Variant(Variant).FontSize(12).MinHeight(36)
                .OnClicked(FOnClicked::CreateLambda([C,Click](){Click(); C.Refresh(); return FReply::Handled();}));
        };
        const auto Txt=[](const FString& S,int N,FLinearColor Color)
        {
            return SNew(STextBlock).Text(FText::FromString(S)).Font(Font(N,true)).AutoWrapText(true).ColorAndOpacity(Color);
        };
        auto List=SNew(SScrollBox);
        if (B->Rows.IsEmpty()) List->AddSlot()[Txt(TEXT("暂无本地存档。输入名称即可建立首份生涯。"),14,Lavender())];
        for (const auto& R:B->Rows)
        {
            const auto File=R.File;
            const bool Active=File==C.GI->LocalFile;
            const bool Picked=File==B->Selected;
            auto Line=SNew(SHorizontalBox);
            if (const auto* Crest=C.GetCrestBrush(R.Crest))
                Line->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,12,0)
                [SNew(SBox).WidthOverride(44).HeightOverride(44)[SNew(SImage).Image(Crest)]];
            Line->AddSlot().FillWidth(1)[SNew(SVerticalBox)
                +SVerticalBox::Slot().AutoHeight()[Txt((Active?FString(TEXT("当前  ·  ")):FString())+FPaths::GetBaseFilename(File),14,Navy())]
                +SVerticalBox::Slot().AutoHeight().Padding(0,3)[Txt(R.Valid?R.Club+TEXT("    ")+R.Date:FString(TEXT("无法读取此存档")),11,R.Valid?Navy():Danger())]
                +SVerticalBox::Slot().AutoHeight()[Txt((R.Modified+LocalOffset).ToString(TEXT("%Y-%m-%d  %H:%M:%S")),10,Muted())]];
            List->AddSlot().Padding(0,0,5,7)[SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder"))
                .ContentPadding(0).OnClicked(FOnClicked::CreateLambda([C,B,File](){
                    B->Selected=File; B->Confirm=EConfirm::None; C.Refresh();return FReply::Handled();
                }))[SNew(SBorder).BorderImage(RoundedBrush(8)).BorderBackgroundColor(Picked?Lime():SurfaceWhite()).Padding(12)[Line]]];
        }
        auto Detail=SNew(SVerticalBox);
        const auto Add=[Detail](TSharedRef<SWidget> W){ Detail->AddSlot().AutoHeight().Padding(0,5)[W]; };
        if (Choice)
        {
            const auto R=*Choice;
            Add(Txt(R.File,17,Navy()));
            if (R.Valid)
            {
                Add(Txt(R.Club+TEXT("   /   ")+R.League,15,Violet()));
                Add(Txt(R.Date+TEXT("    ·    ")+R.Venue,12,Navy()));
                Add(Txt(FString::Printf(TEXT("%s    ·    %d 名球员    ·    %d 胜 %d 平 %d 负"),
                    *FormatEur(R.Balance),R.Players,R.W,R.D,R.L),12,Navy()));
            }
            else Add(Txt(TEXT("文件损坏、版本不支持或含特殊卡，已禁止载入。"),12,Danger()));
            Add(Txt(FString::Printf(TEXT("最后修改  %s    ·    %.1f KB"),*(R.Modified+LocalOffset).ToString(TEXT("%Y-%m-%d  %H:%M:%S")),R.Size/1024.),10,Muted()));
            if (B->Confirm!=EConfirm::None)
            {
                const bool Remove=B->Confirm==EConfirm::Delete;
                Add(Txt((Remove?TEXT("确认永久删除 "):TEXT("确认覆盖 "))+R.File+TEXT(" ？"),15,Danger()));
                Add(Txt(Remove?(R.File==C.GI->LocalFile?TEXT("将结束当前生涯并返回存档列表。"):TEXT("删除后无法在游戏内恢复。")):
                    Playing?TEXT("当前球队进度将替换所选文件，后续自动保存也将写入该文件。"):
                    TEXT("接下来选择新球队。确认球队与主场后才会替换原件。"),12,Navy()));
                Add(Action(Remove?TEXT("确认删除"):TEXT("确认覆盖"),Style::Danger,[C,R,Remove,Playing](){
                    FString Error;
                    if (Remove)
                    {
                        const bool Current=C.GI->LocalFile==R.File;
                        if (!C.GI->DeleteCareer(R.File,R.Modified,Error)) { C.Toast(Error,true);return; }
                        if (Current) *C.State=FYFUIState{};
                        Open(C); C.Toast(TEXT("已删除存档")); return;
                    }
                    if (Playing?C.GI->SaveCareerAs(R.File,R.Modified,Error):C.GI->OpenCareer(R.File,R.Modified,true,Error))
                    {
                        if (Playing) {Open(C,R.File); C.Toast(TEXT("已覆盖存档"));}
                    }
                    else C.Toast(Error,true);
                }));
                Add(Action(TEXT("取消"),Style::Cream,[B](){ B->Confirm=EConfirm::None; }));
            }
            else
            {
                if (!Playing) Add(Action(TEXT("载入选中的生涯"),Style::Lime,[C,R](){
                    FString Error;
                    if (!C.GI->OpenCareer(R.File,R.Modified,false,Error)) C.Toast(Error,true);
                },R.Valid));
                auto Controls=SNew(SHorizontalBox);
                Controls->AddSlot().FillWidth(1.6).Padding(0,0,7,0)[Action(Playing?TEXT("覆盖所选存档"):TEXT("新生涯覆盖此档"),
                    Style::Violet,[B](){ B->Confirm=EConfirm::Replace; })];
                Controls->AddSlot().FillWidth(1)[Action(TEXT("删除"),Style::Danger,[B](){B->Confirm=EConfirm::Delete;})];
                Add(Controls);
            }
        }
        if (B->Confirm==EConfirm::None)
        {
            Add(Txt(Playing?TEXT("另存当前进度"):TEXT("建立新文件"),15,Navy()));
            Add(SNew(SEditableTextBox).Font(Font(13)).Text(FText::FromString(B->NewName))
                .HintText(FText::FromString(TEXT("输入存档名称，留空按时间命名")))
                .OnTextChanged(FOnTextChanged::CreateLambda([B](const FText& T){ B->NewName=T.ToString(); })));
            const auto Create=[C,B,Playing](bool Copy){
                FString Name=B->NewName.TrimStartAndEnd();
                Name.RemoveFromEnd(TEXT(".json"));
                if (Name.IsEmpty()) Name=FDateTime::Now().ToString(TEXT("Career_%Y%m%d_%H%M%S"));
                if (Name.Len()>64 || FPaths::MakeValidFileName(Name)!=Name || Name.StartsWith(TEXT(".")))
                { C.Toast(TEXT("请使用 1 至 64 个有效文件名字符"),true);return; }
                Name+=TEXT(".json");
                FString Error;
                if (Copy)
                {
                    const auto* Source=B->Rows.FindByPredicate([&](const auto& Row){return Row.File==B->Selected;});
                    if (Source && C.GI->CopyCareer(*Source,Name,Error)) {Open(C,Name); C.Toast(TEXT("已保存副本"));return;}
                }
                else if (Playing)
                {
                    if (C.GI->SaveCareerAs(Name,{},Error)) {Open(C,Name); C.Toast(TEXT("已另存，自动保存已切换"));return;}
                }
                else if (C.GI->OpenCareer(Name,{},true,Error)) return;
                C.Toast(Error,true);
            };
            Add(Action(Playing?TEXT("另存为新档"):TEXT("新建生涯"),Style::Lime,[Create](){Create(false);}));
            if (!Playing && Choice && Choice->Valid)
                Add(Action(TEXT("把选中存档另存为副本"),Style::Cream,[Create](){Create(true);}));
        }
        return SNew(SBorder).BorderImage(WhiteBrush()).BorderBackgroundColor(WithAlpha(NavyDeep(),.86f)).Padding(30)
        [SNew(SVerticalBox)
            +SVerticalBox::Slot().AutoHeight().Padding(0,0,0,16)[SNew(SHorizontalBox)
                +SHorizontalBox::Slot().FillWidth(1)[Txt(FString::Printf(TEXT("本地存档    /    %d 份"),B->Rows.Num()),22,Lime())]
                +SHorizontalBox::Slot().AutoWidth().Padding(8,0)[Action(TEXT("刷新文件"),Style::Cream,[C,B](){Open(C,B->Selected);})]
                +SHorizontalBox::Slot().AutoWidth()[Action(Playing?TEXT("返回大厅"):TEXT("返回首页"),Style::Lime,[C](){C.State->SaveBrowser.Reset();})]]
            +SVerticalBox::Slot().FillHeight(1)[SNew(SHorizontalBox)
                +SHorizontalBox::Slot().FillWidth(.46f).Padding(0,0,18,0)[List]
                +SHorizontalBox::Slot().FillWidth(.54f)[SNew(SYFNeoBox).FillColor(BgCream()).ContentPadding(FMargin(22))
                    [SNew(SScrollBox)+SScrollBox::Slot()[Detail]]]]
            +SVerticalBox::Slot().AutoHeight().Padding(0,14,0,0)[Txt(Playing?TEXT("当前自动保存文件    ")+C.GI->LocalFile:
                FString(TEXT("Saved/LocalCareers    ·    最近修改的存档排在最前    ·    本地生涯仅限普通球员")),11,Lavender())]];
    }
};
