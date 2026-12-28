// Included inside WITH_EDITOR, used only by the opt-in StadiumSeason audit.
// Observe the public ball stream. No changes to match controls, camera or time.
namespace BoxReview
{
    static void Observe(const YSim::FSimMatchWorld& W, int32 Frame)
    {
        using Kind = YSim::EBallEventKind;
        static uint64 Cursor = 0;
        static int32 Captures[6] = {};
        static int32 Last = -30;
        if (!Frame || Cursor > W.BallEventSerial())
        {
            Cursor = 0;
            Last = -30;
            for (int32& N : Captures) N = 0;
        }
        const auto& B = W.Ball;
        const auto& C = W.GetTacticalState().Control;
        const bool Inside = FMath::Abs(B.Pos.X) >= YSim::PitchHalfX - 16.5f &&
                            FMath::Abs(B.Pos.X) <= YSim::PitchHalfX &&
                            FMath::Abs(B.Pos.Y) <= YSim::GoalHalfY + 16.5f;
        const int32 Team = B.Pos.X * W.HomeAttackDir > 0 ? 0 : 1;
        int32 Near[2] = {};
        if (Inside)
            for (const auto& P : W.Players)
                if (!P.Unavailable() && !P.Profile.bIsGK && (P.Pos - B.Pos).Len2D() < 4.f) ++Near[P.Team];
        int32 Cue = -1;
        if (Inside && B.OwnerIdx >= 0 && B.OwnerIdx / 11 == Team && !W.Players[B.OwnerIdx].Profile.bIsGK)
            Cue = Near[0] >= 2 && Near[1] >= 2 ? 1 : 0;
        if (Inside && B.OwnerIdx < 0 && Near[0] && Near[1] &&
            (C.Kind == YSim::EBallSituation::Loose || C.Kind == YSim::EBallSituation::Rebound)) Cue = 5;
        while (Cursor < W.BallEventSerial())
        {
            const auto* E = W.BallEventAt(++Cursor);
            if (!E || E->Kind == Kind::GroundBounce) continue;
            const auto* Shot = W.ShotChainAt(E->ShotId);
            const bool Launch = Shot && Shot->LaunchEventId == Cursor;
            const auto& At = E->Position;
            const bool Area = FMath::Abs(At.X) >= YSim::PitchHalfX - 16.5f &&
                              FMath::Abs(At.X) <= YSim::PitchHalfX && FMath::Abs(At.Y) <= YSim::GoalHalfY + 16.5f;
            if (!Area && !Launch) continue;
            UE_LOG(LogTemp, Display, TEXT("Box64 event %d step %u kind %d actor %d area %d launch %d spot %.3f %.3f id %u penalty %d att %d"),
                   Frame, E->WorldStep, int32(E->Kind), E->Actor, int32(Area), int32(Launch), At.X, At.Y,
                   E->ShotId, int32(Launch && Shot->bPenalty), int32(At.X * W.HomeAttackDir > 0 ? 0 : 1));
            if (!Area) continue;
            if (Launch && !Shot->bPenalty) Cue = 3;
            else if (E->Kind == Kind::BlockDeflect || E->Kind == Kind::DuelSqueeze ||
                     E->Kind == Kind::KeeperSpill || E->Kind == Kind::KeeperPunch || E->Kind == Kind::PostOrBar ||
                     E->Kind == Kind::KeeperParryWide) Cue = 4;
            else if (E->Kind == Kind::KickPass && E->Actor >= 0 && E->Actor / 11 == Team) Cue = 2;
        }
        if (Cue < 0 || Captures[Cue] >= 4 || W.Phase != YSim::EMatchPhase::LivePlay ||
            FScreenshotRequest::IsScreenshotRequested() || Frame % 825 == 325 || Frame == 45 || Frame == 160 ||
            Frame - Last < (Cue < 2 ? 65 : 3)) return;
        Last = Frame;
        ++Captures[Cue];
        const FString Name = FString::Printf(TEXT("Box64_%d_%d"), Cue, Frame);
        UE_LOG(LogTemp, Display, TEXT("Box64 photo %s step %u minute %.3f ball %.2f %.2f %.2f owner %d near %d %d"),
               *Name, W.WorldStep(), W.MatchMinutes, B.Pos.X, B.Pos.Y, B.Pos.Z, B.OwnerIdx, Near[0], Near[1]);
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / Name, false, false);
    }
}
