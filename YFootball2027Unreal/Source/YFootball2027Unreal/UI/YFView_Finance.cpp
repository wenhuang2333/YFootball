#include "UI/YFViews.h"
#include "UI/FYFStyle.h"
#include "Data/YFootballGameInstance.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Text/STextBlock.h"
#include "Data/SponsorCatalog.h"
#include "Widgets/Images/SImage.h"
#include "Rendering/DrawElements.h"

namespace ClubOffice
{
using namespace FYFStyle;
using Button=EYFButtonVariant;
using Widget=TSharedRef<SWidget>;
using Column=TSharedRef<SVerticalBox>;
using Row=TSharedRef<SHorizontalBox>;
#include "FinanceArt.inl"

static Widget Label(const FString& S,int Size=12,FLinearColor InkColor=Navy(),bool Strong=false)
{
    return SNew(STextBlock).Text(FText::FromString(S)).Font(Font(Size,Strong))
        .ColorAndOpacity(InkColor).AutoWrapText(true);
}
static Widget Panel(Widget Content,FLinearColor Color=BgCream(),int Pad=16)
{
    return SNew(SYFNeoBox).FillColor(Color).FillAlpha(.99f).BorderColor(Navy()).UseBlur(false)
        .ShadowOffset({3.f,3.f}).CornerRadius(12).ContentPadding(FMargin(Pad))[Content];
}
static Widget Scroll(Widget W) {return SNew(SScrollBox)+SScrollBox::Slot()[W];}
static void Add(Column Stack,Widget W,float Gap=5) { Stack->AddSlot().AutoHeight().Padding(0,Gap)[W]; }
static void Cell(Row Line,Widget W,float Flex=1) {Line->AddSlot().FillWidth(Flex).Padding(4,0)[W];}
static Widget Action(const FYFViewCtx& C,const FString& Title,TFunction<void()> Do,Button Style=Button::Cream,bool Enabled=true)
{
    return SNew(SYFNeoButton).Label(Title).MinHeight(36).Variant(Style).Enabled(Enabled)
        .FontSize(11).ShadowOffset(1.5).ContentPadding(FMargin(7,5))
        .OnClicked(FOnClicked::CreateLambda([C,Do](){ Do(); C.Refresh(); return FReply::Handled(); }));
}
static Widget Metric(const FString& Caption,const FString& Value,FLinearColor Color=Lime())
{
    auto Stack=SNew(SVerticalBox);
    Add(Stack,Label(Caption,10,Lavender(),true),1);
    Add(Stack,Label(Value,17,Color,true),2);
    return Panel(Stack,NavyDeep(),12);
}
static Widget Bar(float Value,FLinearColor Color)
{
    return SNew(SYFStatBar).Value(FMath::Clamp(Value,0.f,1.f)).Height(9.f).FillColor(Color);
}

static Widget Lobby(const FYFViewCtx& C)
{
    const auto* G=C.GI;
    auto Grid=SNew(SHorizontalBox);
    const FString Names[]={TEXT("球场管理"),TEXT("财务"),TEXT("交易所")};
    const FString Keys[]={TEXT("01    MATCHDAY"),TEXT("02    TREASURY"),TEXT("03    PARTNERS")};
    const FString Texts[]={G->GroundTitle(G->HomeVenue),TEXT("银行信贷与资金流水"),TEXT("商务谈判与赞助履约")};
    const FString Stats[]={FString::Printf(TEXT("%d 座   /   单场 %s"),G->GetStadiumCapacity(),*FormatEur(G->EstimateMatchTicketRevenue())),
        TEXT("未偿本金   ")+FormatEur(G->GetTotalDebtEur()),TEXT("预计月款   ")+FormatEur(G->GetMonthlySponsorIncome())};
    for (int I=0;I<3;++I)
    {
        auto Stack=SNew(SVerticalBox);
        Add(Stack,Label(Keys[I],11,Lavender(),true));
        Add(Stack,Label(Names[I],25,FLinearColor::White,true));
        Stack->AddSlot().FillHeight(1)[SNew(SOfficeArt).Kind(I==0?6:I==1?8:1).Ground(G->HomeVenue)];
        Add(Stack,Label(Texts[I],15,Lime(),true));
        Add(Stack,Label(Stats[I],12,FLinearColor::White));
        Add(Stack,Action(C,TEXT("进入")+Names[I],[C,I](){
            auto& U=*C.State;
            U.FinancePage=I+1; U.bReviewDeal=false; U.Ask=0;
            U.GatePrice[0]=C.GI->TicketPriceEur; U.GatePrice[1]=C.GI->MonthlyPrice; U.GatePrice[2]=C.GI->SeasonPrice;
        },I==0?Button::Lime:I==1?Button::Cream:Button::Pink),12);
        Cell(Grid,Panel(Stack,NavyDeep(),20));
    }
    return Grid;
}

static Widget Venue(const FYFViewCtx& C)
{
    auto* G=C.GI;
    auto* Prices=C.State->GatePrice;
    const auto Preview=G->ForecastGate(Prices[0],Prices[1],Prices[2]);
    const auto Saved=G->ForecastGate(G->TicketPriceEur,G->MonthlyPrice,G->SeasonPrice);
    auto Grid=SNew(SHorizontalBox);
    auto Map=SNew(SVerticalBox);
    Add(Map,Label(TEXT("HOME GROUND    /    主场示意"),10,Lavender(),true));
    Add(Map,Label(G->GroundTitle(G->HomeVenue),21,FLinearColor::White,true));
    Add(Map,Label(FString::Printf(TEXT("Lv.%d     %d 个开放座位"),G->StadiumLevel,G->GetStadiumCapacity()),13,Lime()));
    Map->AddSlot().FillHeight(1)[SNew(SOfficeArt).Kind(6).Ground(G->HomeVenue)];
    Add(Map,Label(FString::Printf(TEXT("预计上座率   %.1f%%"),100.*Preview.Crowd()/G->GetStadiumCapacity()),16,Lime(),true));
    Add(Map,Bar(float(Preview.Crowd())/G->GetStadiumCapacity(),Lime()));
    Add(Map,Action(C,G->StadiumLevel<10?TEXT("扩建  +7,500 座      ")+FormatEur(G->GetStadiumUpgradeCost()):FString(TEXT("容量已满级")),
        [C](){ FString M; const bool Ok=C.GI->UpgradeStadium(M); if (Ok) C.GI->FlushCareer(); C.Toast(M,!Ok); },Button::Lime,G->StadiumLevel<10));
    Cell(Grid,Panel(Map,NavyDeep()),.43f);
    auto Tickets=SNew(SVerticalBox);
    auto Metrics=SNew(SHorizontalBox);
    Cell(Metrics,Metric(TEXT("预估到场人数  /  较现价"),FString::Printf(TEXT("%d  (%+d)"),Preview.Crowd(),Preview.Crowd()-Saved.Crowd())));
    Cell(Metrics,Metric(TEXT("主场净收入  /  较现价"),FString::Printf(TEXT("%s  (%+lld)"),*FormatEur(Preview.Net()),int64(Preview.Net()-Saved.Net())),Gold()));
    Add(Tickets,Metrics);
    const TCHAR* Types[]={TEXT("单场票"),TEXT("月票  /  2 场"),TEXT("季票  /  19 场")};
    const int Step[]={2,6,18},Low[]={10,0,0},High[]={90,180,1710};
    const FLinearColor Colors[]={Violet(),Ok(),Navy()};
    for (int I=0;I<3;++I)
    {
        auto Box=SNew(SVerticalBox);
        auto Control=SNew(SHorizontalBox);
        Cell(Control,Label(Types[I],14,Navy(),true),1.4f);
        for (int D:{-1,0,1})
        {
            if (!D) Cell(Control,Label(Prices[I]?FormatEur(Prices[I]):FString(TEXT("停售")),15,Violet(),true));
            else Cell(Control,Action(C,FString::Printf(TEXT("%+d"),D*Step[I]),
                [Prices,I,D,Step,Low,High](){Prices[I]=FMath::Clamp(Prices[I]+D*Step[I],Low[I],High[I]);},
                Button::Cream,D<0?Prices[I]>Low[I]:Prices[I]<High[I]),.68f);
        }
        Add(Box,Control,2);
        Add(Box,Label(FString::Printf(TEXT("%d 人   ·   每场分摊净收入 %s"),Preview.Count[I],*FormatEur(Preview.Income[I])),11,Colors[I],true),3);
        Add(Box,Bar(float(Preview.Count[I])/G->GetStadiumCapacity(),Colors[I]),2);
        Add(Tickets,Panel(Box,SurfaceWhite(),10));
    }
    Add(Tickets,Label(TEXT("月票和季票调到 0 可停售。套票优先留座，每场按票面分摊额的 15% 计入俱乐部，再扣除签约分成。客场不收门票。"),11,Muted()));
    auto Save=SNew(SHorizontalBox);
    Cell(Save,Action(C,TEXT("恢复当前票价"),[G,Prices](){Prices[0]=G->TicketPriceEur;Prices[1]=G->MonthlyPrice;Prices[2]=G->SeasonPrice;}));
    Cell(Save,Action(C,TEXT("确认执行新票价"),[C,G,Prices](){
        G->TicketPriceEur=Prices[0];G->MonthlyPrice=Prices[1];G->SeasonPrice=Prices[2];
        G->FlushCareer(); C.Toast(TEXT("已更新主场票价"));
    },Button::Lime));
    Add(Tickets,Save);
    Cell(Grid,Panel(Scroll(Tickets)),.57f);
    return Grid;
}

static Widget Bank(const FYFViewCtx& C)
{
    auto* G=C.GI;
    auto Grid=SNew(SHorizontalBox);
    const int Id=C.State->LoanChoice;
    if (!G->Loans.IsValidIndex(Id)) return Label(TEXT("暂无可用贷款"));
    const auto& L=G->Loans[Id];
    auto BankPane=SNew(SVerticalBox);
    auto Options=SNew(SHorizontalBox);
    for (int I=0;I<G->Loans.Num();++I)
        Cell(Options,Action(C,G->Loans[I].Name,[C,I](){C.State->LoanChoice=I;},Id==I?Button::Violet:Button::Cream));
    Add(BankPane,Label(TEXT("银行   /   等额本金"),17,Navy(),true));
    Add(BankPane,Options);
    int64 Left=L.bActive?L.RemainingEur:L.PrincipalEur,Cost=0;
    const int64 First=ClubEconomy::PrincipalDue(L.PrincipalEur,Left)+ClubEconomy::Interest(Left,L.MonthlyRatePct);
    TArray<FVector2D> Bars;
    while (Left>0 && Bars.Num()<12)
    {
        const int64 P=ClubEconomy::PrincipalDue(L.PrincipalEur,Left);
        const int64 Interest=ClubEconomy::Interest(Left,L.MonthlyRatePct);
        Bars.Add(FVector2D(P,Interest)); Cost+=Interest; Left-=P;
    }
    Add(BankPane,Label(FString::Printf(TEXT("%s %s   ·   月利率 %d%%   ·   %d 期"),
        L.bActive?TEXT("剩余本金"):TEXT("申请额度"),*FormatEur(L.bActive?L.RemainingEur:L.PrincipalEur),L.MonthlyRatePct,Bars.Num()),13,Navy(),true));
    auto Plot=SNew(SVerticalBox);
    auto Legend=SNew(SHorizontalBox);
    Cell(Legend,Label(TEXT("■  本金"),11,Lime(),true));
    Cell(Legend,Label(TEXT("■  利息"),11,Gold(),true));
    Cell(Legend,Label(TEXT("首期  →  末期"),11,Lavender()));
    Add(Plot,Legend);
    Plot->AddSlot().FillHeight(1)[SNew(SOfficeArt).Kind(7).Bars(Bars)];
    BankPane->AddSlot().FillHeight(1).Padding(0,7)[Panel(Plot,NavyDeep(),9)];
    Add(BankPane,Label(TEXT("次月首日扣款 ")+FormatEur(First)+TEXT("    /    待付总利息 ")+FormatEur(Cost),12,Navy(),true));
    Add(BankPane,Label(TEXT("按未清本金计息，提前结清免收后续利息。不同额度贷款可同时持有。"),10,Muted()));
    Add(BankPane,Action(C,L.bActive?TEXT("提前结清   ")+FormatEur(L.RemainingEur):TEXT("确认借入   ")+FormatEur(L.PrincipalEur),
        [C,Id](){ FString M; const bool Ok=C.GI->Loans[Id].bActive?C.GI->RepayLoan(Id,M):C.GI->TakeLoan(Id,M); C.Toast(M,!Ok);},Button::Lime));
    Cell(Grid,Panel(BankPane),1.1);
    auto Ledger=SNew(SVerticalBox);
    Add(Ledger,Label(TEXT("收支明细   /   最近 40 笔"),17,Navy(),true));
    int64 In=0,Out=0;
    auto Items=SNew(SVerticalBox);
    for (const auto& E:G->LedgerHistory)
    {
        if (E.DeltaEur>0) In+=E.DeltaEur; else Out-=E.DeltaEur;
        auto Line=SNew(SHorizontalBox);
        Cell(Line,Label(E.Category,11,Navy(),true),1.6f);
        Cell(Line,Label((E.DeltaEur>0?TEXT("+"):TEXT(""))+FormatEur(E.DeltaEur),12,E.DeltaEur<0?Danger():Ok(),true));
        Add(Items,Line,2);
        Add(Items,Label(E.DateStr+TEXT("   /   余额 ")+FormatEur(E.BalanceAfter),10,Muted()),3);
    }
    Add(Ledger,Label(TEXT("流入 ")+FormatEur(In)+TEXT("    /    流出 ")+FormatEur(Out),12,Violet(),true));
    Add(Ledger,SNew(SYFStatBar).TrackColor(DangerSoft()).FillColor(Ok()).Height(12).Value(float(In)/FMath::Max<int64>(1,In+Out)));
    Ledger->AddSlot().FillHeight(1).Padding(0,9)[Scroll(Items)];
    Cell(Grid,Panel(Ledger));
    return Grid;
}

static Widget Exchange(const FYFViewCtx& C)
{
    auto* G=C.GI;
    auto& U=*C.State;
    TArray<int32> Visible=G->SponsorInvites;
    for (const auto& Deal:G->Sponsors) if (Deal.bSigned) Visible.AddUnique(Deal.SlotIndex);
    if (Visible.IsEmpty()) return Label(TEXT("暂无合作公司"));
    if (!Visible.Contains(U.Partner))
    {
        U.Partner=Visible[0];
        U.bReviewDeal=false;
        U.Ask=0;
    }
    const int I=U.Partner;
    const auto& S=G->Sponsors[I];
    const auto& Brand=YFPartner::Brands[I];
    auto Grid=SNew(SHorizontalBox);
    auto Companies=SNew(SVerticalBox);
    Add(Companies,Label(FString::Printf(TEXT("本季邀约  %d / %d"),G->SponsorInvites.Num(),ClubEconomy::InviteLimit),15,Navy(),true));
    Add(Companies,Label(TEXT("新赛季更新名单"),10,Muted()),4);
    for (int K=0;K<Visible.Num();++K)
    {
        if (K==G->SponsorInvites.Num()) Add(Companies,Label(TEXT("跨季履约"),15,Navy(),true),10);
        const int J=Visible[K];
        const auto& Other=G->Sponsors[J];
        Add(Companies,Action(C,Other.BrandName,[C,J](){
            C.State->Partner=J;C.State->bReviewDeal=false; C.State->Ask=0;
        },J==I?Button::Violet:Button::Cream),3);
        Add(Companies,Label(Other.bSigned?FString::Printf(TEXT("履约中 · 余 %d 期"),Other.MonthsLeft):
            Other.Rounds?(Other.Offer?TEXT("已报价 · 待签"):TEXT("下月重新开放")):Other.Category,10,Other.bSigned?Ok():Muted(),true),3);
    }
    Cell(Grid,Panel(Scroll(Companies),BgCream(),10),.19);
    const int Months=S.bSigned || S.Rounds?S.Term:U.Term;
    const int Low=ClubEconomy::Opening(I,Months), High=ClubEconomy::MaxAsk(I,Months);
    const int Offered=S.bSigned?int(S.MonthlyIncomeEur):FMath::Max(Low,S.Offer);
    const int Ask=FMath::Clamp(U.Ask?U.Ask:Low+(High-Low)/200*100,Offered,High);
    auto Showcase=SNew(SVerticalBox);
    Add(Showcase,Label(Brand.Mark,25,Lime(),true));
    Add(Showcase,Label(Brand.Product,12,FLinearColor::White,true));
    Showcase->AddSlot().FillHeight(1)[SNew(SOfficeArt).Kind(Brand.Art)];
    Add(Showcase,Label(Brand.Story,12,Lavender()));
    Add(Showcase,Label(FString(Brand.Name)+TEXT("  ×  ")+G->UserClubNameCN,13,Lime(),true));
    Add(Showcase,Label(Brand.Right,11,FLinearColor::White));
    Cell(Grid,Panel(Showcase,NavyDeep()),.34);
    auto Desk=SNew(SVerticalBox);
    const bool Contract=U.bReviewDeal || S.bSigned;
    Add(Desk,Label(Contract?TEXT("商业赞助合同"):TEXT("赞助谈判"),21,Navy(),true));
    if (Contract)
    {
        Add(Desk,Label(FString::Printf(TEXT("甲方  %s     /     乙方  %s"),Brand.Name,*G->UserClubNameCN),13,Navy(),true));
        Add(Desk,Label(FString::Printf(TEXT("第一条   %s授权，共 %d 期，从 %s 起生效。"),Brand.Slot,Months,
            S.bSigned?*S.SignedDate:*G->GetFormattedDateString())));
        Add(Desk,Label(Brand.Right));
        Add(Desk,Label(FString::Printf(TEXT("第二条   每期支付 %s，足额履约共计 %s。按每赛季 12 期分摊，每期届满后入账，期满不自动续约。"),
            *FormatEur(Offered),*FormatEur(Offered*Months))));
    }
    else
    {
        auto Terms=SNew(SHorizontalBox);
        for (int T:{3,12,36})
            Cell(Terms,Action(C,T==3?TEXT("三个月"):T==12?TEXT("一赛季"):TEXT("三赛季"),
                [C,T](){C.State->Term=T; C.State->Ask=0;},Months==T?Button::Violet:Button::Cream,!S.Rounds));
        Add(Desk,Terms);
        Add(Desk,Label(FString::Printf(TEXT("月费区间   %s  —  %s"),*FormatEur(Low),*FormatEur(High)),14,Navy(),true));
        Add(Desk,Label(TEXT("首轮出价后锁定期限。对方有独立预算，最多三轮还价。接受或达到轮次上限后只保留最终报价，未签方案于下月首日重置。"),11,Muted()));
        if (S.Rounds==3 && !S.Offer)
            Add(Desk,Label(TEXT("本月谈判破裂，对方已撤回报价。下月首日可重新谈判。"),13,Danger(),true));
        else if (S.Rounds)
            Add(Desk,Label(FString::Printf(TEXT("第 %d 轮   ·   我方 %s     对方 %s"),S.Rounds,*FormatEur(S.LastAsk),*FormatEur(S.Offer)),13,Violet(),true));
        if (S.Rounds==2)
            Add(Desk,Label(TEXT("最后一轮若加价超过 500 且超出对方预算，本月报价将全部撤回。也可以直接接受当前还价。"),11,Danger(),true));
        if (S.Rounds<3)
        {
            auto Controls=SNew(SHorizontalBox);
            Cell(Controls,Action(C,TEXT("− 500"),[C,Ask,Offered](){C.State->Ask=FMath::Max(Offered,Ask-500);},Button::Cream,Ask>Offered));
            Cell(Controls,Label(FormatEur(Ask),17,Navy(),true),1.35f);
            Cell(Controls,Action(C,TEXT("+ 500"),[C,Ask,High](){C.State->Ask=FMath::Min(High,Ask+500);},Button::Cream,Ask<High));
            Add(Desk,Controls);
            Add(Desk,Bar(float(Ask-Low)/(High-Low),Violet()));
            Add(Desk,Action(C,TEXT("提交报价"),[C,I,Months,Ask](){
                FString M; const bool Ok=C.GI->Negotiate(I,Months,Ask,M);
                C.State->Ask=0; C.Toast(M,!Ok);
            },Button::Violet));
        }
    }
    auto Effects=SNew(SVerticalBox);
    Add(Effects,Label(Contract?TEXT("第三条   球队精神与履约责任"):TEXT("签约后生效的球队精神"),12,Navy(),true));
    Add(Effects,Label(FString(TEXT("球队精神 · "))+Brand.Name,15,Navy(),true));
    Add(Effects,Label(YFPartner::Effect(I,Months),14,Navy(),true));
    if (ClubEconomy::Objective(I))
    {
        Add(Effects,Label(FString::Printf(TEXT("当期未达标仅支付 50%%。累计 %d 次违约立即解除合同，乙方赔付月费的 %d%%。"),
            ClubEconomy::StrikeLimit(Offered),ClubEconomy::DamagePct(Offered)),11,Danger(),true));
        if (S.bSigned)
        {
            const int Need=ClubEconomy::Target(I,ClubEconomy::Grade(Months));
            Add(Effects,Bar(float(S.Progress)/Need,Ok()));
            Add(Effects,Label(FString::Printf(TEXT("当期进度 %d / %d     累计违约 %d 次"),S.Progress,Need,S.Breaches),11,Navy(),true));
        }
    }
    Add(Desk,Panel(Effects,VioletSoft(),10),9);
    if (S.bSigned)
    {
        const int Days=((S.Term-S.MonthsLeft+1)*365+11)/12-S.ContractDays;
        Add(Desk,Label(FString::Printf(TEXT("双方已签署    /    剩余 %d 期    /    %d 天后结算"),S.MonthsLeft,Days),13,Ok(),true));
    }
    else if (Contract)
    {
        Add(Desk,Label(TEXT("甲方已确认报价。点击签署后立即生效，期间不可单方撤销。"),11,Muted()));
        auto Sign=SNew(SHorizontalBox);
        Cell(Sign,Action(C,TEXT("返回谈判"),[C](){C.State->bReviewDeal=false;}));
        Cell(Sign,Action(C,TEXT("代表球队签署合同"),[C,I,Months,Offered](){
            FString M; const bool Ok=C.GI->SignSponsor(I,Months,Offered,M);
            C.Toast(M,!Ok); C.State->bReviewDeal=false;
        },Button::Lime),1.7f);
        Add(Desk,Sign);
    }
    else if (S.Rounds && S.Offer)
        Add(Desk,Action(C,TEXT("按 ")+FormatEur(Offered)+TEXT(" / 月审阅合同"),[C](){C.State->bReviewDeal=true;},Button::Lime));
    Cell(Grid,Panel(Scroll(Desk),SurfaceWhite()),.47);
    return Grid;
}

static Widget Build(const FYFViewCtx& C)
{
    if (!C.GI || !C.State) return SNullWidget::NullWidget;
    const int Page=C.State->FinancePage;
    auto Shell=SNew(SVerticalBox);
    auto Head=SNew(SHorizontalBox);
    if (const auto* Crest=C.GetCrestBrush(C.GI->UserCrest()))
        Head->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,12,0)[SNew(SBox).HeightOverride(44).WidthOverride(44)[SNew(SImage).Image(Crest)]];
    const TCHAR* Titles[]={TEXT("财务与交易所"),TEXT("球场管理"),TEXT("财务与银行"),TEXT("赞助交易所")};
    Head->AddSlot().FillWidth(1).VAlign(VAlign_Center)[Label(Titles[Page],20,FLinearColor::White,true)];
    Head->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,16,0)
        [SNew(STextBlock).Text(FText::FromString(C.GI->GetFormattedDateString())).Font(Font(12,true)).ColorAndOpacity(Lavender())];
    if (Page) Head->AddSlot().AutoWidth().VAlign(VAlign_Center)[Action(C,TEXT("返回经营首页"),[C](){C.State->FinancePage=0;},Button::Lime)];
    Head->AddSlot().AutoWidth()[SNew(SSpacer).Size(FVector2D(58,42))];
    Shell->AddSlot().AutoHeight().Padding(3,0,3,10)[Panel(Head,NavyDeep(),13)];
    auto Metrics=SNew(SHorizontalBox);
    Cell(Metrics,Metric(TEXT("可用资金"),FormatEur(C.GI->BalanceEur)));
    Cell(Metrics,Metric(TEXT("赞助月费  /  足额履约"),FormatEur(C.GI->GetMonthlySponsorIncome()),FLinearColor::White));
    Cell(Metrics,Metric(TEXT("未偿本金"),FormatEur(C.GI->GetTotalDebtEur()),Gold()));
    Cell(Metrics,Metric(TEXT("赛季末预计财政税"),FormatEur(C.GI->EstimateFFPTaxEur()),Pink()));
    Shell->AddSlot().AutoHeight().Padding(0,0,0,10)[Metrics];
    Shell->AddSlot().FillHeight(1).Padding(0,0,0,4)[Page==1?Venue(C):Page==2?Bank(C):Page==3?Exchange(C):Lobby(C)];
    return Shell;
}
}

TSharedRef<SWidget> YFBuildFinanceView(const FYFViewCtx& Ctx) { return ClubOffice::Build(Ctx); }
