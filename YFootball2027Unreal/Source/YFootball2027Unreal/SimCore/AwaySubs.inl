// Included inside namespace YSim in SimMatchCore.cpp.
void FSimMatchWorld::SetAwayBench(const std::vector<FSimPlayerProfile>& Bench,
                                  const std::vector<float>& StartStamina)
{
    Reserves[1].clear();
    for (int I = 0; I < int(Bench.size()); ++I)
    {
        auto P = Bench[I];
        if (I < int(StartStamina.size())) P.InitialStamina = ClampF(StartStamina[I],15.f,100.f);
        for (int Slot = 1; Slot < 11; ++Slot)
            Reserves[1].push_back({Slot,I,P.Pos,P});
    }
}

bool FSimMatchWorld::QueueTeamSubstitution(int32_t Team, int32_t SlotIdx,
                                           const FSimPlayerProfile& InProfile,
                                           float InStamina, int32_t BenchOwnedIdx,
                                           std::string& OutError)
{
    if (Team == 0)
        return QueueHomeSubstitution(SlotIdx, InProfile, InStamina, BenchOwnedIdx, OutError);
    if (Team != 1)
    {
        OutError = "无效的球队编号";
        return false;
    }
    if (Phase == EMatchPhase::FullTime)
    {
        OutError = "比赛已结束，无法换人";
        return false;
    }
    if (SlotIdx < 0 || SlotIdx >= 11)
    {
        OutError = "无效的场上位置";
        return false;
    }
    if (!WindowAvailable(1)) { OutError="客队换人窗口已用完"; return false; }
    const int32_t WorldIdx = 11 + SlotIdx;
    FSimPlayer& OutP = Players[WorldIdx];
    if (OutP.bSentOff)
    {
        OutError = "被罚下球员无法被替换";
        return false;
    }
    for (int32_t Id : AwaySubbedOutIds)
    {
        if (Id == InProfile.Id)
        {
            OutError = "已被换下的球员无法重新登场";
            return false;
        }
    }
    for (int32_t S = 0; S < 11; ++S)
    {
        if (Players[11 + S].Profile.Id == InProfile.Id)
        {
            OutError = "该球员已在场上";
            return false;
        }
    }
    int32_t ExistingIdx = -1;
    for (int32_t I = 0; I < static_cast<int32_t>(PendingAwaySubs.size()); ++I)
    {
        if (PendingAwaySubs[I].SlotIdx == SlotIdx) { ExistingIdx = I; continue; }
        if (PendingAwaySubs[I].InProfile.Id == InProfile.Id)
        {
            OutError = "该替补已在待换名单中";
            return false;
        }
    }
    const int32_t ProjectedTotal = TeamSubsUsed[1] + static_cast<int32_t>(PendingAwaySubs.size())
        + (ExistingIdx >= 0 ? 0 : 1);
    if (ProjectedTotal > SubstitutionLimit())
    {
        OutError = "当前赛制最多可换 " + std::to_string(SubstitutionLimit()) + " 人";
        return false;
    }

    FSimSubRequest Req;
    Req.SlotIdx = SlotIdx;
    Req.OutPlayerId = OutP.Profile.Id;
    Req.OutName = OutP.Profile.Name;
        Req.OutEnglish=OutP.Profile.EnglishName;
    Req.InProfile = InProfile;
    Req.InProfile.bIsGK = (SlotIdx == 0);
    Req.InStartStamina = ClampF(InStamina, 15.f, 100.f);
    Req.BenchOwnedIdx = BenchOwnedIdx;

    if (ExistingIdx >= 0) PendingAwaySubs[ExistingIdx] = Req;
    else PendingAwaySubs.push_back(Req);
    return true;
}

bool FSimMatchWorld::CancelTeamSubstitution(int32_t Team, int32_t SlotIdx)
{
    if (Team == 0) return CancelHomeSubstitution(SlotIdx);
    if (Team != 1) return false;
    for (auto It = PendingAwaySubs.begin(); It != PendingAwaySubs.end(); ++It)
    {
        if (It->SlotIdx == SlotIdx)
        {
            PendingAwaySubs.erase(It);
            Coaches[1].LastSub = ElapsedMinutes();
            return true;
        }
    }
    return false;
}

int32_t FSimMatchWorld::ApplyPendingTeamSubs(int32_t Team)
{
    if (Team == 0) return ApplyPendingHomeSubs();
    if (Team != 1 || PendingAwaySubs.empty() || !WindowAvailable(1)) return 0;

    int32_t Applied = 0;
    const int32_t SubMinute = std::clamp(static_cast<int32_t>(std::floor(MatchMinutes)), 0, 120);
    for (const auto& Req : PendingAwaySubs)
    {
        if (TeamSubsUsed[1] >= SubstitutionLimit()) break;
        if (Req.SlotIdx < 0 || Req.SlotIdx >= 11) continue;
        FSimPlayer& P = Players[11 + Req.SlotIdx];
        if (P.bSentOff || P.Profile.Id!=Req.OutPlayerId) continue;

        if (P.StatIdx >= 0 && P.StatIdx < static_cast<int32_t>(PlayerStats.size()))
        {
            PlayerStats[P.StatIdx].bOnPitch = false;
            PlayerStats[P.StatIdx].SubOutMinute = SubMinute;
        }
        AwaySubbedOutIds.push_back(P.Profile.Id);

        const Vec3 KeepPos = P.Pos;
        const float KeepYaw = P.FacingYawRad;
        const std::string SlotPos = P.Profile.Pos;
        AI.Orders[P.Index] = {};
        AI.Choices[P.Index] = {};
        AI.ShapeIn = 0;
        P.DecisionTimer = P.SettleTime = P.NextTap = P.AirLeapTimer = P.BraceTime = 0.f;
        P.StrikeRestart = ESetPieceType::None;
        P.Clearance = P.PenaltyStrike = false;
        CancelAssessment(P);
        P.Profile = Req.InProfile;
        P.HasFresh=false;
        P.Profile.Pos = SlotPos;
        P.Profile.bIsGK = (Req.SlotIdx == 0);
        P.Pos = KeepPos;
        P.Vel = {0.f, 0.f, 0.f};
        P.FacingYawRad = KeepYaw;
        P.Stamina = ClampF(Req.InStartStamina, 15.f, 100.f);
        P.AnimState = EActionAnim::Idle;
        P.AnimTimer = 0.f;
        P.WindTicks = P.WindLength = P.StrikeType = 0;
        P.PendingStrike = {};
        P.LastAccuracy = {};
        P.LastStrikeContext = {};
        P.NextTechnique = EStrikeTechnique::Auto;
        P.HoldTime = P.DiveLead = P.RecoverTime = P.ReboundWindow = P.ScoopTime = 0.f;
        P.Distribution={};
        P.StunTimer = P.SkillTimer = P.SkillMiss = P.TouchCooldown = P.TackleCooldown = 0.f;
        P.GoalsScored = 0;
        P.Assists = 0;
        P.StatIdx = CreatePlayerStatEntry(P, false);

        ++TeamSubsUsed[1];
        ++Applied;

        FSimSubEvent Ev;
        Ev.Team = 1;
        Ev.SlotIdx = Req.SlotIdx;
        Ev.BenchOwnedIdx = Req.BenchOwnedIdx;
        Ev.AddedSeconds = EventAdded();
        Ev.OutPlayerId = Req.OutPlayerId;
        Ev.InPlayerId = Req.InProfile.Id;
        Ev.OutName = Req.OutName;
        Ev.InName = Req.InProfile.Name;
        Ev.OutEnglish=Req.OutEnglish; Ev.InEnglish=Req.InProfile.EnglishName;
        Ev.Minute = EventMinute();
        CompletedSubEvents.push_back(Ev);

        char Buf[160];
        std::snprintf(Buf, sizeof(Buf), "%s 客队换人: %s 下 / %s 上",
                      EventLabel().c_str(), Req.OutName.c_str(), Req.InProfile.Name.c_str());
        EventLog.push_back(Buf);
        RecordTimelineEvent("SUB", 1, Req.InProfile.Id, Req.InProfile.Name,
                            Req.OutPlayerId, Req.OutName, 0.f, "", 70, Buf);
    }
    PendingAwaySubs.clear();
    if (Applied) WindowUsed(1);
    return Applied;
}

// Score all legal pairs together. The explicit threshold API retains its
// contract for callers requesting immediate replacements of exhausted players.
int FSimMatchWorld::RecommendSub(int T, float Threshold) const
{
    if (!WindowAvailable(T) || Phase == EMatchPhase::FullTime || (T && !Config.bEnableAwaySubs)) return -1;
    const auto& Pending = T ? PendingAwaySubs : PendingHomeSubs;
    const auto& Out = T ? AwaySubbedOutIds : SubbedOutPlayerIds;
    const bool Auto = Threshold < 0;
    if ((T ? TeamSubsUsed[1] : HomeSubsUsed) + int(Pending.size()) >= SubstitutionLimit() ||
        (Auto && (!Pending.empty() || MatchMinutes < 45 || ElapsedMinutes() - Coaches[T].LastSub < 7))) return -1;
    const int Lead = T ? AwayGoals - HomeGoals : HomeGoals - AwayGoals;
    const auto Style = Config.Tactics[T].Style;
    const auto& C = Coaches[T];
    int Best = -1;
    float BestScore = Auto ? 8.f : -1.e6f;
    for (int N=0; N<int(Reserves[T].size()); ++N)
    {
        const auto& R = Reserves[T][N];
        const auto& B = R.Profile;
        if (R.Slot <= 0 || R.Slot >= 11 || B.bIsGK || !B.Id) continue;
        const auto& P = Players[11*T+R.Slot];
        const auto& A = P.Profile;
        if (P.bSentOff || A.bIsGK || (!Auto && P.Stamina >= Threshold)) continue;
        bool Used = std::find(Out.begin(),Out.end(),B.Id) != Out.end();
        for (int I=11*T; I<11*T+11; ++I) Used |= Players[I].Profile.Id == B.Id;
        for (const auto& Q : Pending) Used |= Q.SlotIdx == R.Slot || Q.InProfile.Id == B.Id;
        if (Used) continue;
        const bool Exact = R.Natural == A.Pos;
        const float Fresh = B.InitialStamina - P.Stamina;
        if (Auto && ((!Exact && (B.Pos != A.Pos || B.ProficiencyMul < .92f)) ||
                     Fresh < 9.f || B.InitialStamina < 50.f)) continue;
        const auto* Stat = P.StatIdx >= 0 && P.StatIdx < int(PlayerStats.size()) ? &PlayerStats[P.StatIdx] : nullptr;
        if (Auto && Stat && !Stat->bStarted && Stat->PlayedTicks < 20*TicksPerMinute()) continue;
        const bool Back = Tactics::FullBack(P) || Tactics::CentreBack(P) || Tactics::Pivot(P);
        const bool NeedCover = Back && (Lead > 0 || (C.Move == ECoachMove::Shield && C.Side*P.ShapeY()>0));
        const bool NeedGoal = !Back && (Lead < 0 || C.Move == ECoachMove::Create);
        auto Fit = [&](const FSimPlayerProfile& V) {
            if (NeedCover) return (V.DefAwareness+V.Tackling+V.Speed)/3.f;
            if (C.Move == ECoachMove::Escape || Style == EPlayStyle::Possession)
                return (V.Vision+V.ShortPass+V.BallControl)/3.f;
            if (Style == EPlayStyle::WingPlay && !Tactics::Striker(P)) return .5f*(V.Speed+V.Crossing);
            if (Style == EPlayStyle::LongBall) return Back ? V.LongPass : .5f*(V.Heading+V.Strength);
            return (V.Speed+V.Positioning+(NeedGoal ? V.Finishing : V.ThroughPass))/3.f;
        };
        const bool Booking = Stat && Stat->YellowCards > 0;
        if (Auto && P.Stamina > 60 && MatchMinutes < 58) continue;
        if (Auto && P.Stamina > 76 && !Booking && !NeedGoal && !NeedCover) continue;
        float Score = .48f*Fresh + .62f*(B.OVR-A.OVR) + .30f*(Fit(B)-Fit(A)) -
                      (Exact ? 0.f : 4.f) + 4.f*Booking + 2.f*(NeedCover || NeedGoal);
        if (Stat && Stat->PassesAttempted >= 5 && Stat->GetPassAccuracyPct() < 55) Score += 3;
        if (Stat && Stat->Goals+Stat->Assists > 0 && Lead <= 0 && P.Stamina > 55) Score -= 4;
        if (Score > BestScore) { BestScore = Score; Best = N; }
    }
    return Best;
}

int32_t FSimMatchWorld::QueueAutoAwaySubs(float Threshold)
{
    int Queued = 0;
    for (;;)
    {
        const int I = RecommendSub(1,Threshold);
        if (I < 0) break;
        const auto& R = Reserves[1][I];
        std::string Error;
        if (!QueueTeamSubstitution(1,R.Slot,R.Profile,R.Profile.InitialStamina,R.Owned,Error)) break;
        ++Queued;
    }
    return Queued;
}

int FSimMatchWorld::CoachStoppage()
{
    CompleteDismissals();
    int Count = 0;
    for (int T=0; T<2; ++T)
    {
        if (T && !Config.bEnableAwaySubs) continue;
        // Training preserves the selected opponents. Always apply a user's
        // pending substitutions even if the coach cannot make new ones.
        const int I = Config.bCoachSubstitutions && CoachActive(T) ? RecommendSub(T) : -1;
        if (I >= 0)
        {
            const auto& R = Reserves[T][I];
            std::string Error;
            QueueTeamSubstitution(T,R.Slot,R.Profile,R.Profile.InitialStamina,R.Owned,Error);
        }
        const int Applied = ApplyPendingTeamSubs(T);
        if (Applied) Coaches[T].LastSub = ElapsedMinutes();
        Count += Applied;
    }
    return Count;
}
