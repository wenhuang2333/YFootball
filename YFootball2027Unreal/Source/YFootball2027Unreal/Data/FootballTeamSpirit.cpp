#include "Data/FootballTeamSpirit.h"
#include "Data/FootballTactics.h"
#include "Data/SponsorCatalog.h"

namespace YFTeamSpirit
{
	const TCHAR* ID_PressAdvantage   = TEXT("press_advantage");
	const TCHAR* ID_VictoriousArmy   = TEXT("victorious_army");
	const TCHAR* ID_RoyalAura        = TEXT("royal_aura");
	const TCHAR* ID_ResilientDefeat  = TEXT("resilient_defeat");
	const TCHAR* ID_DefiantUnderdogs = TEXT("defiant_underdogs");
	const TCHAR* ID_MoraleShaken     = TEXT("morale_shaken");
	const TCHAR* ID_LongAwaitedWin   = TEXT("long_awaited_win");

	static FPlayerMatchStats ZeroStats()
	{
		FPlayerMatchStats S;
		S.Speed = 0; S.Burst = 0; S.Stamina = 0; S.Strength = 0; S.Agility = 0; S.Balance = 0; S.Jumping = 0; S.FootPower = 0;
		S.FirstTouch = 0; S.BallControl = 0; S.Dribbling = 0; S.ShortPass = 0; S.LongPass = 0; S.ThroughPass = 0; S.Crossing = 0;
		S.Finishing = 0; S.ShotPower = 0; S.LongShot = 0; S.Heading = 0;
		S.Tackling = 0; S.Sliding = 0; S.Interception = 0; S.Marking = 0; S.DefAwareness = 0; S.DefEngagement = 0;
		S.Vision = 0; S.Positioning = 0;
		S.GKAwareness = 0; S.GKCatching = 0; S.GKReflexes = 0; S.GKReach = 0; S.GKSaving = 0;
		return S;
	}

	const TArray<FTeamSpiritDef>& GetAllSpiritDefs()
	{
		static TArray<FTeamSpiritDef> Defs;
		if (Defs.Num() > 0) return Defs;

		// 1. 剩勇追寇：连续3胜；进攻跑位+1、敏捷+1、视野-1、贴身盯人-1；平/负失去
		{
			FTeamSpiritDef D;
			D.Id = ID_PressAdvantage;
			D.NameCN = TEXT("剩勇追寇");
			D.Category = TEXT("连胜");
			D.AcquireHint = TEXT("连续 3 场胜利");
			D.LoseHint = TEXT("任意平局或失败");
			D.Tone = ESpiritTone::Mixed;
			D.StatDelta = ZeroStats();
			D.StatDelta.Positioning = 1;
			D.StatDelta.Agility = 1;
			D.StatDelta.Vision = -1;
			D.StatDelta.Marking = -1;
			Defs.Add(D);
		}
		// 2. 胜利之师：拥有【剩勇追寇】后再连胜5场；进攻跑位+1、射门终结+1、冲刺速度+1、预判拦截-1、平衡-1、视野-1；平/负失去
		{
			FTeamSpiritDef D;
			D.Id = ID_VictoriousArmy;
			D.NameCN = TEXT("胜利之师");
			D.Category = TEXT("连胜");
			D.AcquireHint = TEXT("持【剩勇追寇】后再连胜 5 场");
			D.LoseHint = TEXT("任意平局或失败");
			D.Tone = ESpiritTone::Mixed;
			D.StatDelta = ZeroStats();
			D.StatDelta.Positioning = 1;
			D.StatDelta.Finishing = 1;
			D.StatDelta.Speed = 1;
			D.StatDelta.Interception = -1;
			D.StatDelta.Balance = -1;
			D.StatDelta.Vision = -1;
			Defs.Add(D);
		}
		// 3. 王者气概：拥有【胜利之师】后再连胜10场；赛后奖金+10%，进攻跑位+2、射门终结+2、冲刺速度+2、起步爆发+2；平/负失去
		{
			FTeamSpiritDef D;
			D.Id = ID_RoyalAura;
			D.NameCN = TEXT("王者气概");
			D.Category = TEXT("连胜");
			D.AcquireHint = TEXT("持【胜利之师】后再连胜 10 场");
			D.LoseHint = TEXT("任意平局或失败");
			D.Tone = ESpiritTone::Positive;
			D.StatDelta = ZeroStats();
			D.StatDelta.Positioning = 2;
			D.StatDelta.Finishing = 2;
			D.StatDelta.Speed = 2;
			D.StatDelta.Burst = 2;
			D.MatchBonusPct = 10;
			Defs.Add(D);
		}
		// 4. 败而不馁：连续3负；进攻跑位+1、突破盘带+1；平/胜失去
		{
			FTeamSpiritDef D;
			D.Id = ID_ResilientDefeat;
			D.NameCN = TEXT("败而不馁");
			D.Category = TEXT("连败");
			D.AcquireHint = TEXT("连续 3 场失败");
			D.LoseHint = TEXT("任意平局或胜利");
			D.Tone = ESpiritTone::Positive;
			D.StatDelta = ZeroStats();
			D.StatDelta.Positioning = 1;
			D.StatDelta.Dribbling = 1;
			Defs.Add(D);
		}
		// 5. 哀兵必胜：拥有【败而不馁】后再负1场；进攻跑位+2、抢断断球+1、预判拦截+1、平衡-1、射门力量-1；平/胜失去
		{
			FTeamSpiritDef D;
			D.Id = ID_DefiantUnderdogs;
			D.NameCN = TEXT("哀兵必胜");
			D.Category = TEXT("连败");
			D.AcquireHint = TEXT("持【败而不馁】后再负 1 场");
			D.LoseHint = TEXT("任意平局或胜利");
			D.Tone = ESpiritTone::Mixed;
			D.StatDelta = ZeroStats();
			D.StatDelta.Positioning = 2;
			D.StatDelta.Tackling = 1;
			D.StatDelta.Interception = 1;
			D.StatDelta.Balance = -1;
			D.StatDelta.ShotPower = -1;
			Defs.Add(D);
		}
		// 6. 军心动摇：拥有【哀兵必胜】后再负1场；赛后奖金-30%，进攻跑位-2、射门力量-2、地面短传-2、长传转移-2、对抗力量-2；平/胜失去
		{
			FTeamSpiritDef D;
			D.Id = ID_MoraleShaken;
			D.NameCN = TEXT("军心动摇");
			D.Category = TEXT("连败");
			D.AcquireHint = TEXT("持【哀兵必胜】后再负 1 场");
			D.LoseHint = TEXT("任意平局或胜利");
			D.Tone = ESpiritTone::Negative;
			D.StatDelta = ZeroStats();
			D.StatDelta.Positioning = -2;
			D.StatDelta.ShotPower = -2;
			D.StatDelta.ShortPass = -2;
			D.StatDelta.LongPass = -2;
			D.StatDelta.Strength = -2;
			D.MatchBonusPct = -30;
			Defs.Add(D);
		}
		// 7. 久违的胜利：拥有【军心动摇】且胜利时获得；下一场全属性+1、比赛奖金+20%
		{
			FTeamSpiritDef D;
			D.Id = ID_LongAwaitedWin;
			D.NameCN = TEXT("久违的胜利");
			D.Category = TEXT("反弹");
			D.AcquireHint = TEXT("持【军心动摇】并取得胜利");
			D.LoseHint = TEXT("下一场比赛结束后失效");
			D.Tone = ESpiritTone::Positive;
			D.DefaultMatches = 1;
			D.StatDelta = ZeroStats();
			D.AllStatsDelta = 1;
			D.MatchBonusPct = 20;
			Defs.Add(D);
		}
        for (int I=0;I<UE_ARRAY_COUNT(YFPartner::Brands);++I)
        for (int Term:{3,12,36})
        {
            const int N=ClubEconomy::Grade(Term);
            FTeamSpiritDef D;
            D.Id=YFPartner::Id(I,Term);
            D.NameCN=YFPartner::Brands[I].Name;
            D.Category=TEXT("赞助");
            D.AcquireHint=YFPartner::Effect(I,Term);
            D.LoseHint=TEXT("到期或解约失效");
            D.StatDelta=ZeroStats();
            auto& B=D.StatDelta;
            switch (I)
            {
                case ClubEconomy::Orbit: D.TrainingExpPct=5*N; break;
                case ClubEconomy::Volt: B.Speed=N; B.Vision=-N; break;
                case ClubEconomy::North:
                    B.Dribbling=B.Balance=B.Interception=N==3?-2:-1;
                    D.Tone=ESpiritTone::Negative; break;
                case ClubEconomy::Glove: B.GKReflexes=2*N; B.GKCatching=-N; break;
                case ClubEconomy::Shield: B.Strength=2*N; B.Tackling=N; B.Agility=-2*N; break;
                case ClubEconomy::Flank: B.Crossing=3*N; B.ShortPass=-N; break;
                case ClubEconomy::Spring: B.Jumping=2*N; B.Heading=N; B.Balance=-2*N; break;
                case ClubEconomy::Range: B.LongShot=3*N; B.ShotPower=N; B.Finishing=-2*N; break;
                case ClubEconomy::Stride: B.Burst=3*N; B.Stamina=-2*N; break;
                case ClubEconomy::Touch: B.BallControl=2*N; B.FirstTouch=N; B.LongPass=-2*N; break;
                case ClubEconomy::Optic: B.Vision=2*N; B.ThroughPass=N; B.Dribbling=-2*N; break;
                case ClubEconomy::Press: B.Interception=2*N; B.DefEngagement=N; B.Marking=-2*N; break;
                case ClubEconomy::Light: D.TrainingExpPct=-5*N; break;
                case ClubEconomy::Rest: D.OffPitchEnergyDelta=N; D.TrainingExpPct=-4*N; break;
                case ClubEconomy::Academy: D.TrainingExpPct=-4*N; break;
                case ClubEconomy::Build: D.MatchBonusPct=-5*N; break;
                case ClubEconomy::Scout: D.MatchBonusPct=-4*N; break;
            }
            Defs.Add(D);
        }
        return Defs;
    }

	const FTeamSpiritDef* FindSpiritDef(const FString& SpiritId)
	{
		for (const auto& D : GetAllSpiritDefs())
		{
			if (D.Id == SpiritId) return &D;
		}
		return nullptr;
	}

	bool HasSpirit(const FClubSpiritState& State, const FString& SpiritId)
	{
		for (const auto& A : State.ActiveSpirits) if (A.SpiritId == SpiritId) return true;
		return false;
	}

	FActiveTeamSpirit* FindActive(FClubSpiritState& State, const FString& SpiritId)
	{
		for (auto& A : State.ActiveSpirits) if (A.SpiritId == SpiritId) return &A;
		return nullptr;
	}

	void GrantSpirit(FClubSpiritState& State, const FString& SpiritId)
	{
		if (HasSpirit(State, SpiritId)) return;
		const FTeamSpiritDef* Def = FindSpiritDef(SpiritId);
		if (!Def) return;
		FActiveTeamSpirit A;
		A.SpiritId = SpiritId;
		A.bPermanent = Def->bPermanent;
		A.RemainingMatches = Def->DefaultMatches;
		A.RemainingDays = Def->DefaultDays;
		A.ProgressCount = 0;
		State.ActiveSpirits.Add(A);
	}

	void RemoveSpirit(FClubSpiritState& State, const FString& SpiritId)
	{
		State.ActiveSpirits.RemoveAll([&](const FActiveTeamSpirit& A) { return A.SpiritId == SpiritId; });
	}

	TArray<FString> FormatEffectPills(const FTeamSpiritDef& Def)
	{
		TArray<FString> Out;
        if (Def.Category==TEXT("赞助")) {Out.Add(Def.AcquireHint);return Out;}
		if (Def.MatchBonusPct != 0)
		{
			Out.Add(FString::Printf(TEXT("赛后奖金 %+d%%"), Def.MatchBonusPct));
		}
		if (Def.AllStatsDelta != 0)
		{
			Out.Add(FString::Printf(TEXT("全属性 %+d"), Def.AllStatsDelta));
		}
		auto AddIf = [&](const TCHAR* Label, int32 V)
		{
			if (V != 0) Out.Add(FString::Printf(TEXT("%s %+d"), Label, V));
		};
		const auto& S = Def.StatDelta;
		AddIf(TEXT("进攻跑位"), S.Positioning);
		AddIf(TEXT("射门终结"), S.Finishing);
		AddIf(TEXT("射门力量"), S.ShotPower);
		AddIf(TEXT("远射"), S.LongShot);
		AddIf(TEXT("头球"), S.Heading);
		AddIf(TEXT("停球"), S.FirstTouch);
		AddIf(TEXT("控球"), S.BallControl);
		AddIf(TEXT("地面短传"), S.ShortPass);
		AddIf(TEXT("长传转移"), S.LongPass);
		AddIf(TEXT("直塞"), S.ThroughPass);
		AddIf(TEXT("传中"), S.Crossing);
		AddIf(TEXT("突破盘带"), S.Dribbling);
		AddIf(TEXT("敏捷"), S.Agility);
		AddIf(TEXT("平衡"), S.Balance);
		AddIf(TEXT("视野"), S.Vision);
		AddIf(TEXT("冲刺速度"), S.Speed);
		AddIf(TEXT("起步爆发"), S.Burst);
		AddIf(TEXT("体能"), S.Stamina);
		AddIf(TEXT("对抗力量"), S.Strength);
		AddIf(TEXT("弹跳"), S.Jumping);
		AddIf(TEXT("抢断断球"), S.Tackling);
		AddIf(TEXT("滑铲"), S.Sliding);
		AddIf(TEXT("预判拦截"), S.Interception);
		AddIf(TEXT("贴身盯人"), S.Marking);
		return Out;
	}

	FString FormatDurationLabel(const FActiveTeamSpirit& Active, const FTeamSpiritDef& Def)
	{
		if (Def.Category==TEXT("赞助")) return FString::Printf(TEXT("余 %d 期"),Active.ProgressCount);
        if (Active.bPermanent || Def.bPermanent) return TEXT("永久");
		if (Active.RemainingMatches > 0) return FString::Printf(TEXT("剩 %d 场"), Active.RemainingMatches);
		if (Active.RemainingDays > 0) return FString::Printf(TEXT("剩 %d 天"), Active.RemainingDays);
		if (Def.Id == ID_PressAdvantage) return FString::Printf(TEXT("平/负失 · 进阶 %d/5"), Active.ProgressCount);
		if (Def.Id == ID_VictoriousArmy) return FString::Printf(TEXT("平/负失 · 进阶 %d/10"), Active.ProgressCount);
		return Def.LoseHint;
	}

	void ApplySpiritsToStats(FPlayerMatchStats& S, const FClubSpiritState& State)
	{
		auto Cl = [](int32 V) { return FMath::Clamp(V, 1, YFTactics::MaxPlayerStat); };
		for (const auto& A : State.ActiveSpirits)
		{
			const FTeamSpiritDef* Def = FindSpiritDef(A.SpiritId);
			if (!Def) continue;
			const int32 All = Def->AllStatsDelta;
			const auto& D = Def->StatDelta;
			S.Speed = Cl(S.Speed + All + D.Speed);
			S.Burst = Cl(S.Burst + All + D.Burst);
			S.Stamina = Cl(S.Stamina + All + D.Stamina);
			S.Strength = Cl(S.Strength + All + D.Strength);
			S.Agility = Cl(S.Agility + All + D.Agility);
			S.Balance = Cl(S.Balance + All + D.Balance);
			S.Jumping = Cl(S.Jumping + All + D.Jumping);
			S.FootPower = Cl(S.FootPower + All + D.FootPower);
			S.FirstTouch = Cl(S.FirstTouch + All + D.FirstTouch);
			S.BallControl = Cl(S.BallControl + All + D.BallControl);
			S.Dribbling = Cl(S.Dribbling + All + D.Dribbling);
			S.ShortPass = Cl(S.ShortPass + All + D.ShortPass);
			S.LongPass = Cl(S.LongPass + All + D.LongPass);
			S.ThroughPass = Cl(S.ThroughPass + All + D.ThroughPass);
			S.Crossing = Cl(S.Crossing + All + D.Crossing);
			S.Finishing = Cl(S.Finishing + All + D.Finishing);
			S.ShotPower = Cl(S.ShotPower + All + D.ShotPower);
			S.LongShot = Cl(S.LongShot + All + D.LongShot);
			S.Heading = Cl(S.Heading + All + D.Heading);
			S.Tackling = Cl(S.Tackling + All + D.Tackling);
			S.Sliding = Cl(S.Sliding + All + D.Sliding);
			S.Interception = Cl(S.Interception + All + D.Interception);
			S.Marking = Cl(S.Marking + All + D.Marking);
			S.DefAwareness = Cl(S.DefAwareness + All + D.DefAwareness);
			S.DefEngagement = Cl(S.DefEngagement + All + D.DefEngagement);
			S.Vision = Cl(S.Vision + All + D.Vision);
			S.Positioning = Cl(S.Positioning + All + D.Positioning);
			S.GKAwareness = Cl(S.GKAwareness + All + D.GKAwareness);
			S.GKCatching = Cl(S.GKCatching + All + D.GKCatching);
			S.GKReflexes = Cl(S.GKReflexes + All + D.GKReflexes);
			S.GKReach = Cl(S.GKReach + All + D.GKReach);
			S.GKSaving = Cl(S.GKSaving + All + D.GKSaving);
		}
	}

	float GetMatchBonusMultiplier(const FClubSpiritState& State)
	{
		float PctSum = 0.f;
		for (const auto& A : State.ActiveSpirits)
		{
			if (const FTeamSpiritDef* Def = FindSpiritDef(A.SpiritId)) PctSum += (float)Def->MatchBonusPct;
		}
		return FMath::Max(0.1f, 1.0f + PctSum / 100.f);
	}

	float GetEnergyRecoveryDelta(const FClubSpiritState& State)
	{
		float Delta = 0.f;
		for (const auto& A : State.ActiveSpirits)
		{
			if (const FTeamSpiritDef* Def = FindSpiritDef(A.SpiritId)) Delta += Def->OffPitchEnergyDelta;
		}
		return Delta;
	}

	float GetTrainingExpMultiplier(const FClubSpiritState& State)
	{
		float Pct = 0.f;
		for (const auto& A : State.ActiveSpirits)
		{
			if (const FTeamSpiritDef* Def = FindSpiritDef(A.SpiritId)) Pct += (float)Def->TrainingExpPct;
		}
		return FMath::Max(0.5f, 1.0f + Pct / 100.f);
	}

	FString ProcessMatchOutcome(FClubSpiritState& State, int32 MatchResult)
	{
		TArray<FString> Events;

		// 1) Consume finite match-count spirits (e.g., 久违的胜利 applied to THIS match, now expires)
		for (int32 i = State.ActiveSpirits.Num() - 1; i >= 0; --i)
		{
			if (State.ActiveSpirits[i].RemainingMatches > 0)
			{
				State.ActiveSpirits[i].RemainingMatches--;
				if (State.ActiveSpirits[i].RemainingMatches == 0)
				{
					if (const FTeamSpiritDef* Def = FindSpiritDef(State.ActiveSpirits[i].SpiritId))
					{
						Events.Add(FString::Printf(TEXT("失去【%s】"), *Def->NameCN));
					}
					State.ActiveSpirits.RemoveAt(i);
				}
			}
		}

		// 2) State transitions per exact doc/球队精神.txt rules
		if (MatchResult > 0) // WIN
		{
			const bool bHadMoraleShaken = HasSpirit(State, ID_MoraleShaken);
			// Any win breaks losing-chain spirits
			if (HasSpirit(State, ID_ResilientDefeat))  { RemoveSpirit(State, ID_ResilientDefeat);  Events.Add(TEXT("失去【败而不馁】")); }
			if (HasSpirit(State, ID_DefiantUnderdogs)) { RemoveSpirit(State, ID_DefiantUnderdogs); Events.Add(TEXT("失去【哀兵必胜】")); }
			if (bHadMoraleShaken)
			{
				RemoveSpirit(State, ID_MoraleShaken);
				Events.Add(TEXT("失去【军心动摇】"));
				GrantSpirit(State, ID_LongAwaitedWin);
				Events.Add(TEXT("获得【久违的胜利】"));
			}
			State.LossStreak = 0;
			State.WinStreak++;

			if (FActiveTeamSpirit* Vic = FindActive(State, ID_VictoriousArmy))
			{
				Vic->ProgressCount++;
				if (Vic->ProgressCount >= 10)
				{
					RemoveSpirit(State, ID_VictoriousArmy);
					GrantSpirit(State, ID_RoyalAura);
					Events.Add(TEXT("进阶【王者气概】"));
				}
			}
			else if (FActiveTeamSpirit* Press = FindActive(State, ID_PressAdvantage))
			{
				Press->ProgressCount++;
				if (Press->ProgressCount >= 5)
				{
					RemoveSpirit(State, ID_PressAdvantage);
					GrantSpirit(State, ID_VictoriousArmy);
					Events.Add(TEXT("进阶【胜利之师】"));
				}
			}
			else if (!HasSpirit(State, ID_RoyalAura) && State.WinStreak >= 3)
			{
				GrantSpirit(State, ID_PressAdvantage);
				Events.Add(TEXT("获得【剩勇追寇】"));
			}
		}
		else if (MatchResult < 0) // LOSS
		{
			// Any loss breaks winning-chain spirits
			if (HasSpirit(State, ID_PressAdvantage)) { RemoveSpirit(State, ID_PressAdvantage); Events.Add(TEXT("失去【剩勇追寇】")); }
			if (HasSpirit(State, ID_VictoriousArmy)) { RemoveSpirit(State, ID_VictoriousArmy); Events.Add(TEXT("失去【胜利之师】")); }
			if (HasSpirit(State, ID_RoyalAura))      { RemoveSpirit(State, ID_RoyalAura);      Events.Add(TEXT("失去【王者气概】")); }
			State.WinStreak = 0;
			State.LossStreak++;

			if (HasSpirit(State, ID_DefiantUnderdogs))
			{
				RemoveSpirit(State, ID_DefiantUnderdogs);
				GrantSpirit(State, ID_MoraleShaken);
				Events.Add(TEXT("恶化为【军心动摇】"));
			}
			else if (HasSpirit(State, ID_ResilientDefeat))
			{
				RemoveSpirit(State, ID_ResilientDefeat);
				GrantSpirit(State, ID_DefiantUnderdogs);
				Events.Add(TEXT("进阶【哀兵必胜】"));
			}
			else if (!HasSpirit(State, ID_MoraleShaken) && State.LossStreak >= 3)
			{
				GrantSpirit(State, ID_ResilientDefeat);
				Events.Add(TEXT("获得【败而不馁】"));
			}
		}
		else // DRAW
		{
			if (HasSpirit(State, ID_PressAdvantage))   { RemoveSpirit(State, ID_PressAdvantage);   Events.Add(TEXT("失去【剩勇追寇】")); }
			if (HasSpirit(State, ID_VictoriousArmy))   { RemoveSpirit(State, ID_VictoriousArmy);   Events.Add(TEXT("失去【胜利之师】")); }
			if (HasSpirit(State, ID_RoyalAura))        { RemoveSpirit(State, ID_RoyalAura);        Events.Add(TEXT("失去【王者气概】")); }
			if (HasSpirit(State, ID_ResilientDefeat))  { RemoveSpirit(State, ID_ResilientDefeat);  Events.Add(TEXT("失去【败而不馁】")); }
			if (HasSpirit(State, ID_DefiantUnderdogs)) { RemoveSpirit(State, ID_DefiantUnderdogs); Events.Add(TEXT("失去【哀兵必胜】")); }
			if (HasSpirit(State, ID_MoraleShaken))     { RemoveSpirit(State, ID_MoraleShaken);     Events.Add(TEXT("失去【军心动摇】")); }
			State.WinStreak = 0;
			State.LossStreak = 0;
		}

		return FString::Join(Events, TEXT(" · "));
	}

	void TickDailySpirits(FClubSpiritState& State)
	{
		for (int32 i = State.ActiveSpirits.Num() - 1; i >= 0; --i)
		{
			if (State.ActiveSpirits[i].RemainingDays > 0)
			{
				State.ActiveSpirits[i].RemainingDays--;
				if (State.ActiveSpirits[i].RemainingDays == 0)
				{
					State.ActiveSpirits.RemoveAt(i);
				}
			}
		}
	}
}
