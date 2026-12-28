#include "Match3D/FootballMatchManager.h"
#include "Data/YFootballGameInstance.h"
#include "SimCore/PeriodBreakdown.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonWriter.h"

// Whitelist the score sheet. No world serialization, frame buffers, tactical
// inputs, account credentials, controller state, transforms or asset paths.
bool AFootballMatchManager::SaveFieldResult(bool bDiagnostic)
{
    using namespace YSim;
    auto& W=SimWorld;
    const auto* Club=Cast<UYFootballGameInstance>(GetGameInstance());
    if (!Club || W.Phase!=EMatchPhase::FullTime || W.Ref.Abandoned || W.Shootout.InProgress()) return false;
    if (!bDiagnostic && (FieldMatchId.IsEmpty() || FieldAccount!=Club->PendingResultFolder() || bTrainingSandbox || bMatchSettlementCommitted || CurrentMode!=EAppViewMode::Live3DMatch)) return false;
    const FString Scope=Club->Backend.LoggedInUser.IsEmpty()?TEXT("local"):
        FGuid::NewDeterministicGuid(Club->Backend.LoggedInUser).ToString(EGuidFormats::Digits);
    const FString Folder=bDiagnostic?FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("Review54")):
        !FieldEventId.IsEmpty() ? Club->PendingResultFolder() :
        FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("MatchResults"),Scope);
    const FString Id=bDiagnostic ? FGuid::NewGuid().ToString(EGuidFormats::Digits) : FieldMatchId;
    const FString Path=FPaths::Combine(Folder,Id+TEXT(".json"));

    int32 Best=-1,BestHome=-1;
    int32 GlobalEntry=-1, HomeEntry=-1;
    W.RecomputeRatingsAndMVP(Best,BestHome,&GlobalEntry,&HomeEntry);
    FString Text;
    auto J=TJsonWriterFactory<TCHAR,TCondensedJsonPrintPolicy<TCHAR>>::Create(&Text);
    const auto UTF=[](const std::string& In){return FString(UTF8_TO_TCHAR(In.c_str()));};
    const auto Rounded=[](float N){return FMath::IsFinite(N)?FMath::RoundToDouble(N*1000.)/1000.:0.;};
    J->WriteObjectStart();
    J->WriteValue(TEXT("version"),2);
    J->WriteValue(TEXT("mvpEntry"),GlobalEntry);
    J->WriteValue(TEXT("homeMvpEntry"),HomeEntry);
    if (!bDiagnostic && !FieldEventId.IsEmpty())
    {
        J->WriteValue(TEXT("eventId"),FieldEventId);
        J->WriteValue(TEXT("stageId"),FieldStageId);
    }
    J->WriteValue(TEXT("id"),Id);
    J->WriteValue(TEXT("season"),Club->SeasonYear);
    J->WriteValue(TEXT("day"),Club->CalendarDayOfSeason);
    int32 Round=0;
    FString Side=TEXT("unspecified");
    if (FieldEventId.IsEmpty())
    {
        for (const auto& Cup : Club->UserCupFixtures)
            if (Cup.DayOfSeason==Club->CalendarDayOfSeason) { Side=Cup.bIsHome?TEXT("home"):TEXT("away"); break; }
        if (Side==TEXT("unspecified"))
        for (const auto& Game : Club->LeagueFixtures)
        {
            if (Game.bPlayed || Game.Round!=Club->CurrentRoundIndex+1) continue;
            const bool Home=Game.HomeClubId==Club->UserClubNumericId && Game.AwayClubId==ActiveOpponentId;
            const bool Away=Game.AwayClubId==Club->UserClubNumericId && Game.HomeClubId==ActiveOpponentId;
            if (Home || Away) { Round=Game.Round; Side=Home?TEXT("home"):TEXT("away"); break; }
        }
    }
    J->WriteValue(TEXT("round"),Round);
    J->WriteValue(TEXT("team0Venue"),Side);
    J->WriteValue(TEXT("homeGoals"),W.HomeGoals);
    J->WriteValue(TEXT("awayGoals"),W.AwayGoals);
    const int Winner=W.Shootout.Started?W.Shootout.Series.Winner:
        W.HomeGoals==W.AwayGoals?-1:W.HomeGoals>W.AwayGoals?0:1;
    J->WriteValue(TEXT("winner"),Winner);
    J->WriteValue(TEXT("mvp"),Best);
    J->WriteValue(TEXT("homeMvp"),BestHome);
    J->WriteArrayStart(TEXT("periods"));
    for (int32 I=0; I<W.Half; ++I)
    {
        J->WriteObjectStart();
        J->WriteValue(TEXT("seconds"),W.PeriodSeconds(I));
        J->WriteValue(TEXT("kickoffTeam"),W.PeriodKicker(I));
        J->WriteValue(TEXT("homeAttackDir"),W.PeriodDirection(I));
        const auto& Opening=W.Openings[I/2];
        if (!(I&1) && Opening.Winner>=0)
        {
            J->WriteValue(TEXT("tossWinner"),Opening.Winner);
            J->WriteValue(TEXT("choseKickoff"),Opening.TookKick);
        }
        J->WriteValue(TEXT("endReason"),UTF(W.WhistleReasonName(W.Periods[I].Whistle)));
        J->WriteValue(TEXT("attacksProtected"),W.Periods[I].AttacksKept);
        const auto& Clock=W.Periods[I];
        J->WriteValue(TEXT("penaltyOnly"), Clock.PenaltyOnly);
        J->WriteValue(TEXT("protectedArea"), Clock.ProtectedArea);
        J->WriteValue(TEXT("protectedCounter"), Clock.ProtectedCounter);
        J->WriteValue(TEXT("protectedPenalty"), Clock.ProtectedPenalty);
        J->WriteValue(TEXT("exitReversal"), Clock.ExitReversal);
        J->WriteValue(TEXT("exitCounter"), Clock.ExitCounter);
        J->WriteValue(TEXT("exitThreat"), Clock.ExitThreat);
        const FPeriodBreakdown Added(W,I);
        J->WriteValue(TEXT("minimumAddedMinutes"),Added.Announced);
        J->WriteValue(TEXT("addedSeconds"),Added.Added);
        J->WriteValue(TEXT("laterDelaySeconds"),Added.LaterDelays);
        J->WriteValue(TEXT("awaitingWhistleSeconds"),Added.AwaitingWhistle);
        J->WriteObjectStart(TEXT("timeLostMs"));
        J->WriteValue(TEXT("routine"),Added.RoutineMs);
        J->WriteValue(TEXT("substitutions"),Added.SubstitutionsMs);
        J->WriteValue(TEXT("goals"),Added.GoalsMs);
        J->WriteValue(TEXT("discipline"),Added.DisciplineMs);
        J->WriteValue(TEXT("assessment"),Added.AssessmentMs);
        J->WriteObjectEnd();
        J->WriteObjectEnd();
    }
    J->WriteArrayEnd();
    J->WriteArrayStart(TEXT("teams"));
    for (int32 T=0; T<2; ++T)
    {
        const auto& S=W.TeamStats[T];
        J->WriteObjectStart();
        J->WriteValue(TEXT("club"),T?ActiveOpponentId:Club->UserClubNumericId);
        J->WriteValue(TEXT("name"),T?AwayClubName:HomeClubName);
        J->WriteValue(TEXT("possessionPct"),Rounded(T?W.GetAwayPossessionPct():W.GetHomePossessionPct()));
        J->WriteValue(TEXT("possessionSeconds"),Rounded(S.PossessionSec));
        J->WriteValue(TEXT("shots"),S.Shots);
        J->WriteValue(TEXT("onTarget"),S.ShotsOnTarget);
        J->WriteValue(TEXT("xG"),Rounded(S.XG));
        J->WriteValue(TEXT("corners"),S.Corners);
        J->WriteValue(TEXT("freeKicks"),S.FreeKicks);
        J->WriteValue(TEXT("indirectTaken"),S.IndirectFreeKicks);
        J->WriteValue(TEXT("throwIns"),S.ThrowIns);
        J->WriteValue(TEXT("goalKicks"),S.GoalKicks);
        J->WriteValue(TEXT("drops"),S.Drops);
        J->WriteValue(TEXT("assessments"),S.Assessments);
        J->WriteValue(TEXT("temporaryExits"),S.TemporaryExits);
        J->WriteValue(TEXT("clearedReturns"),S.ClearedReturns);
        J->WriteValue(TEXT("penaltiesWon"),S.PenaltiesWon);
        J->WriteValue(TEXT("disallowedGoals"),S.DisallowedGoals);
        J->WriteValue(TEXT("advantageShown"),S.Advantages);
        J->WriteValue(TEXT("advantagePlayed"),S.AdvantagesPlayed);
        J->WriteValue(TEXT("advantageRecalled"),S.AdvantagesRecalled);
        J->WriteValue(TEXT("offsides"),S.Offsides);
        J->WriteValue(TEXT("fouls"),S.Fouls);
        J->WriteValue(TEXT("yellow"),S.YellowCards);
        J->WriteValue(TEXT("red"),S.RedCards);
        J->WriteValue(TEXT("passes"),S.PassesAttempted);
        J->WriteValue(TEXT("completed"),S.PassesCompleted);
        J->WriteValue(TEXT("tackles"),S.Tackles);
        J->WriteValue(TEXT("interceptions"),S.Interceptions);
        J->WriteValue(TEXT("clearances"),S.Clearances);
        J->WriteValue(TEXT("subs"),W.TeamSubsUsed[T]);
        J->WriteValue(TEXT("windows"),W.Ref.Windows[T]);
        J->WriteValue(TEXT("windowLimit"),W.WindowLimit());
        J->WriteValue(TEXT("substitutionLimit"),W.SubstitutionLimit());
        J->WriteObjectEnd();
    }
    J->WriteArrayEnd();
    J->WriteArrayStart(TEXT("players"));
    for (const auto& S:W.PlayerStats)
    {
        J->WriteObjectStart();
        J->WriteValue(TEXT("entry"),int32(&S-W.PlayerStats.data()));
        J->WriteValue(TEXT("id"),S.PlayerId);
        J->WriteValue(TEXT("team"),S.Team);
        J->WriteValue(TEXT("name"),UTF(S.Name));
        J->WriteValue(TEXT("position"),UTF(S.Pos));
        J->WriteValue(TEXT("slot"),S.Slot);
        J->WriteValue(TEXT("keeper"),S.bIsGK);
        J->WriteValue(TEXT("onFieldAtEnd"),S.bOnPitch && !S.bSentOff && !S.bAwaitingPermission);
        J->WriteValue(TEXT("started"),S.bStarted);
        J->WriteValue(TEXT("on"),S.SubInMinute);
        J->WriteValue(TEXT("off"),S.SubOutMinute);
        J->WriteValue(TEXT("minutes"),S.Minutes);
        J->WriteValue(TEXT("playedTicks"),S.PlayedTicks);
        J->WriteValue(TEXT("goals"),S.Goals);
        J->WriteValue(TEXT("assists"),S.Assists);
        J->WriteValue(TEXT("shots"),S.Shots);
        J->WriteValue(TEXT("onTarget"),S.ShotsOnTarget);
        J->WriteValue(TEXT("xG"),Rounded(S.XG));
        J->WriteValue(TEXT("keyPasses"),S.KeyPasses);
        J->WriteValue(TEXT("passes"),S.PassesAttempted);
        J->WriteValue(TEXT("completed"),S.PassesCompleted);
        J->WriteValue(TEXT("tackles"),S.Tackles);
        J->WriteValue(TEXT("interceptions"),S.Interceptions);
        J->WriteValue(TEXT("clearances"),S.Clearances);
        J->WriteValue(TEXT("saves"),S.Saves);
        J->WriteValue(TEXT("fouls"),S.Fouls);
        J->WriteValue(TEXT("yellow"),S.YellowCards);
        J->WriteValue(TEXT("red"),S.RedCards);
        J->WriteValue(TEXT("sentOff"),S.bSentOff);
        J->WriteValue(TEXT("keeperWarnings"),S.KeeperWarnings);
        J->WriteValue(TEXT("startEnergy"),Rounded(S.StartEnergy));
        J->WriteValue(TEXT("endEnergy"),Rounded(S.EndEnergy));
        J->WriteArrayStart(TEXT("zones"));
        for (int Samples:S.ZoneHeat) J->WriteValue(Samples);
        J->WriteArrayEnd();
        const auto& R=S.RatingBreakdown;
        J->WriteValue(TEXT("rating"),Rounded(R.Rating));
        J->WriteValue(TEXT("ratingBase"),Rounded(R.Base));
        J->WriteValue(TEXT("ratingResult"),Rounded(R.ResultMod));
        J->WriteValue(TEXT("ratingCard"),Rounded(R.CardPenalty));
        J->WriteValue(TEXT("ratingCapped"),R.bCapped);
        J->WriteArrayStart(TEXT("ratingTerms"));
        for (const auto& Term:R.Terms)
        {
            J->WriteObjectStart();
            J->WriteValue(TEXT("term"),UTF(Term.Key));
            J->WriteValue(TEXT("value"),Rounded(Term.Value));
            J->WriteObjectEnd();
        }
        J->WriteArrayEnd();
        J->WriteObjectEnd();
    }
    J->WriteArrayEnd();
    J->WriteArrayStart(TEXT("events"));
    for (const auto& E:W.Timeline)
    {
        J->WriteObjectStart();
        J->WriteValue(TEXT("type"),UTF(E.Type));
        J->WriteValue(TEXT("sequence"),E.Sequence);
        J->WriteValue(TEXT("importance"),E.Importance);
        J->WriteValue(TEXT("period"),E.Period);
        J->WriteValue(TEXT("minute"),E.Minute);
        J->WriteValue(TEXT("addedSeconds"),E.AddedSeconds);
        J->WriteValue(TEXT("team"),E.Team);
        J->WriteValue(TEXT("player"),E.PlayerId);
        J->WriteValue(TEXT("timestampMs"),E.TimestampMs);
        if (E.AssistPlayerId>=0)
            J->WriteValue(E.Type=="SUB"?TEXT("outPlayer"):E.Type=="FOUL"?TEXT("victim"):
                E.Type=="GOAL"?TEXT("assist"):TEXT("relatedPlayer"),E.AssistPlayerId);
        J->WriteValue(TEXT("card"),UTF(E.CardType));
        J->WriteValue(TEXT("xG"),Rounded(E.XG));
        J->WriteValue(TEXT("home"),E.HomeScore);
        J->WriteValue(TEXT("away"),E.AwayScore);
        J->WriteValue(TEXT("detail"),UTF(E.Commentary));
        J->WriteObjectEnd();
    }
    J->WriteArrayEnd();
    if (W.Shootout.Started)
    {
        using R=Shootout27::Result;
        const auto& Tie=W.Shootout;
        J->WriteObjectStart(TEXT("shootout"));
        J->WriteValue(TEXT("home"),Tie.Series.Goals[0]);
        J->WriteValue(TEXT("away"),Tie.Series.Goals[1]);
        J->WriteValue(TEXT("winner"),Tie.Series.Winner);
        J->WriteArrayStart(TEXT("kicks"));
        for (const auto& K:Tie.History)
        {
            J->WriteObjectStart();
            J->WriteValue(TEXT("team"),K.Player/11);
            J->WriteValue(TEXT("player"),K.PlayerId);
            J->WriteValue(TEXT("result"),K.Outcome==R::Goal?TEXT("goal"):K.Outcome==R::Saved?TEXT("save"):
                K.Outcome==R::Wide?TEXT("miss"):K.Outcome==R::Retake?TEXT("retake"):TEXT("offence"));
            J->WriteObjectEnd();
        }
        J->WriteArrayEnd();
        J->WriteObjectEnd();
    }
    J->WriteObjectEnd();
    // Same-volume move. A partial write must never masquerade as a result.
    auto& Files=IFileManager::Get();
    const FString Tmp=Path+TEXT(".part");
    const bool Ok=J->Close() && Files.MakeDirectory(*Folder,true) &&
        FFileHelper::SaveStringToFile(Text,*Tmp,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) &&
        Files.Move(*Path,*Tmp,false);
    if (!Ok)
    {
        Files.Delete(*Tmp,false);
        UE_LOG(LogTemp,Warning,TEXT("Field result was not saved. Check space in Saved/MatchResults."));
    }
#if WITH_EDITOR
    if (bDiagnostic)
        UE_LOG(LogTemp,Display,TEXT("Transfer58 isolated=%d"),int(UYFootballGameInstance::ReviewResultTransfer()));
    if (bDiagnostic)
        UE_LOG(LogTemp,Display,TEXT("Report54 saved=%d players=%d timeline=%d score=%d-%d"),
            int(Ok),int(W.PlayerStats.size()),int(W.Timeline.size()),W.HomeGoals,W.AwayGoals);
#endif
    return Ok;
}
