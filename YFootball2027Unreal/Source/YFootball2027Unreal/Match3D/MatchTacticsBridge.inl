// The game owns cards and presets. The fixed-step simulation receives a snapshot.
namespace YFMatchPlan
{
    static YSim::FTeamTactics Instructions(const FCoachInfo& Coach, const FClubTactics& Knobs)
    {
        YSim::FTeamTactics Out;
        switch (Coach.Style)
        {
        case ECoachStyle::Possession:
            Out.Style = YSim::EPlayStyle::Possession;
            break;
        case ECoachStyle::LongBall:
            Out.Style = YSim::EPlayStyle::LongBall;
            break;
        case ECoachStyle::QuickCounter:
            Out.Style = YSim::EPlayStyle::QuickCounter;
            break;
        case ECoachStyle::WingPlay:
            Out.Style = YSim::EPlayStyle::WingPlay;
            break;
        }
        Out.Mentality = Knobs.Mentality;
        Out.Pressing = Knobs.Pressing;
        Out.Tempo = Knobs.Tempo;
        Out.Width = Knobs.Width;
        return Out;
    }

    // Both arrays of individual labels and older semicolon-grouped roster
    // exports occur in Content/Data. Normalize only the temporary match copy.
    static void Expand(TArray<FString>& Labels)
    {
        TArray<FString> Out;
        for (const auto& Label : Labels)
        {
            TArray<FString> Parts;
            Label.Replace(TEXT("；"), TEXT(";")).ParseIntoArray(Parts, TEXT(";"), true);
            for (auto& Part : Parts) Out.AddUnique(Part.TrimStartAndEnd());
        }
        Labels = MoveTemp(Out);
    }

    static void InSlot(YSim::FSimPlayerProfile& P, const FFootballPlayerCard& Card, const FSquadSlotConfig& Slot,
                       const FCoachInfo& Coach, bool UseSlotRole = false)
    {
        P.Pos = TCHAR_TO_UTF8(*Slot.Pos);
        P.bIsGK = Slot.Pos == TEXT("GK");
        const FString& Role = UseSlotRole || !YFTactics::GetRolesForPosition(Slot.Pos).Contains(Card.TacticalRole)
                                  ? Slot.Role
                                  : Card.TacticalRole;
        P.RoleCode =
            YFTactics::RoleToSimCode(Role.IsEmpty() ? YFTactics::GetDefaultRoleForPosition(Slot.Pos) : Role);
        using Detail = YSim::ERoleDetail;
        P.RoleDetail = Role == TEXT("禁区狐狸")   ? Detail::BoxFinisher
                       : Role == TEXT("自由边锋") ? Detail::RoamingWing
                       : Role == TEXT("古典十号") ? Detail::ClassicTen
                       : Role == TEXT("指挥官")   ? Detail::DeepBuilder
                       : Role == TEXT("后插上")   ? Detail::LateArrival
                                                  : Detail::Default;
        P.ProficiencyMul = YFTactics::ProficiencyMultiplier(YFTactics::GetPositionProficiency(Card, Slot.Pos));
        P.OVR = YFTactics::ComputeEffectiveSlotOVR(Card, Slot.Pos, Coach);
    }

    static YSim::FXISelection Select(const TArray<FFootballPlayerCard>& Pool,
                                     const TArray<FSquadSlotConfig>& Slots,
                                     const TArray<FSquadSlotConfig>* Previous = nullptr)
    {
        if (Slots.Num() != 11 || Pool.Num() < 11) return {};
        std::vector<YSim::FSlotFit> Scores(Pool.Num());
        for (int32 I = 0; I < Pool.Num(); ++I)
        {
            const auto& Card = Pool[I];
            for (int32 S = 0; S < 11; ++S)
            {
                const auto& Slot = Slots[S];
                const int32 Fit = YFTactics::GetPositionProficiency(Card, Slot.Pos);
                const float Rating = YFTactics::ComputeRoleWeightedOVR(Card, Slot.Pos);
                const bool Keeper = Previous ? I == 0 : Card.Zone == EFootballZone::GK;
                float Score =
                    (S == 0) == Keeper ? Rating * YFTactics::ProficiencyMultiplier(Fit) + Fit * 1.5f : -10000.f;
                if (Previous && Previous->IsValidIndex(I))
                {
                    const auto& Old = (*Previous)[I];
                    Score -= 12.f * FMath::Abs(Old.NormY - Slot.NormY) + 6.f * FMath::Abs(Old.NormX - Slot.NormX);
                }
                Scores[I][S] = Score;
            }
        }
        return YSim::FitXI(Scores);
    }

    static FCoachInfo BuildVisitors(UYFootballGameInstance& GI, const FFootballClubInfo& Club,
                                    TArray<FFootballPlayerCard>& XI, TArray<FSquadSlotConfig>& Slots,
                                    TArray<FFootballPlayerCard>& Bench)
    {
        TArray<FFootballPlayerCard> Pool;
        if (!Club.TeamIdStr.IsEmpty()) Pool = GI.GetTrainingClubRosterByTeamId(Club.TeamIdStr);
        if (Pool.Num() < 11 ||
            !Pool.ContainsByPredicate([](const FFootballPlayerCard& C) { return C.Zone == EFootballZone::GK; }))
            Pool = GI.BuildOpponentXICards(Club.Id);
        // One roster record can appear twice when the curated pool and a
        // season roster share a card. Keep only one instance per player.
        TSet<FString> Used;
        TArray<FFootballPlayerCard> Unique;
        for (const auto& Card : Pool)
        {
            const FString Name = Card.NameEN.IsEmpty() ? Card.NameCN : Card.NameEN;
            const FString Key = Name.IsEmpty() ? FString::FromInt(Card.Id) : Name.ToLower();
            if (Used.Contains(Key)) continue;
            Used.Add(Key);
            Unique.Add(Card);
        }
        if (Unique.Num() >= 11) Pool = MoveTemp(Unique);
        YSim::FXISelection Best;
        for (int32 K = 0; K <= int32(EFormationPreset::F_532); ++K)
        {
            auto Board = YFTactics::GetFormationPresetSlots(EFormationPreset(K));
            const auto Candidate = Select(Pool, Board);
            if (Candidate.Value > Best.Value)
            {
                Best = Candidate;
                Slots = MoveTemp(Board);
            }
        }
        if (Best.Player[0] < 0 || Slots.Num() != 11) return YFTactics::GetCoachById(0);
        float Merit[4] = {0, 0, 0, 0};
        for (int32 S = 0; S < 11; ++S)
        {
            const auto& Card = Pool[Best.Player[S]];
            XI.Add(Card);
            if (S == 0) continue;
            const auto& A = Card.Stats;
            Merit[0] += A.ShortPass + A.Vision + A.BallControl + A.FirstTouch;
            Merit[1] += A.Heading + A.LongPass + A.FootPower + A.Strength;
            Merit[2] += A.Speed + A.Burst + A.Positioning + A.ThroughPass;
            Merit[3] += A.Crossing + A.Dribbling + A.Agility + A.Speed;
        }
        for (const auto& Candidate : Pool)
        {
            if (Candidate.Zone == EFootballZone::GK || !Candidate.Id ||
                XI.ContainsByPredicate([&](const auto& Starter) { return Starter.Id == Candidate.Id; })) continue;
            Bench.Add(Candidate);
        }
        // Compare relative strengths, centered on the local roster's outfield
        // attribute means. The club records have no manager or formation field.
        constexpr float Mean[4] = {58.09f, 57.29f, 59.44f, 58.47f};
        int32 Strongest = 0;
        for (int32 I = 1; I < 4; ++I)
            if (Merit[I] - 40 * Mean[I] > Merit[Strongest] - 40 * Mean[Strongest]) Strongest = I;
        const FCoachInfo Coach = YFTactics::GetCoachById(Strongest);
        for (int32 I = 1; I < 11; ++I)
        {
            auto& Slot = Slots[I];
            const auto& A = XI[I].Stats;
            if (Slot.Pos == TEXT("CF") && Coach.Style == ECoachStyle::LongBall && A.Heading >= A.Dribbling)
                Slot.Role = TEXT("支点中锋");
            if (Slot.Pos == TEXT("CMF") && Coach.Style == ECoachStyle::Possession && A.Vision >= A.Speed)
                Slot.Role = TEXT("指挥官");
            if ((Slot.Pos == TEXT("LB") || Slot.Pos == TEXT("RB")) && Coach.Style == ECoachStyle::LongBall)
                Slot.Role = TEXT("防守型边卫");
        }
        return Coach;
    }

    static FLineBalanceSummary Balance(const TArray<FFootballPlayerCard>& Cards,
                                       const TArray<FSquadSlotConfig>& Slots, const FCoachInfo& Coach)
    {
        TArray<int32> Indices;
        for (int32 I = 0; I < Cards.Num() && I < 11; ++I) Indices.Add(I);
        return YFTactics::EvaluateLineBalance(Cards, Indices, Slots, Coach);
    }
    static void Setup(YSim::FSimMatchConfig& Cfg, const FCoachInfo& Home, const FClubTactics& Settings,
                      const FCoachInfo& Away, const TArray<FFootballPlayerCard>& Visitors,
                      const TArray<FSquadSlotConfig>& Board)
    {
        Cfg.Tactics[0] = Instructions(Home, Settings);
        Cfg.Tactics[1] = Instructions(Away, FClubTactics{});
        const auto V = Balance(Visitors, Board, Away);
        Cfg.AwayAttackFactor = V.AttackFactor;
        Cfg.AwayMidfieldFactor = V.MidfieldFactor;
        Cfg.AwayDefenseFactor = V.DefenseFactor;
    }
}
