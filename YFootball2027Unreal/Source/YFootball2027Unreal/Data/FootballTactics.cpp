#include "Data/FootballTactics.h"

namespace YFTactics
{
	static int32 ClampStat(int32 V) { return FMath::Clamp(V, 1, MaxPlayerStat); }

	const TArray<FCoachInfo>& GetPresetCoaches()
	{
		static TArray<FCoachInfo> Coaches;
		if (Coaches.Num() == 0)
		{
			FCoachInfo C0; C0.Id = 0; C0.NameCN = TEXT("佩普·莫伦蒂斯"); C0.Style = ECoachStyle::Possession;   C0.StyleNameCN = TEXT("控球游戏"); C0.AvatarFile = TEXT("coach_possession.png");   C0.AttackBonus = 1; C0.MidBonus = 3; C0.DefBonus = 1; C0.OVRBoost = 2;
			FCoachInfo C1; C1.Id = 1; C1.NameCN = TEXT("沃尔特·哈里森"); C1.Style = ECoachStyle::LongBall;     C1.StyleNameCN = TEXT("长传反击"); C1.AvatarFile = TEXT("coach_longball.png");     C1.AttackBonus = 2; C1.MidBonus = 1; C1.DefBonus = 3; C1.OVRBoost = 2;
			FCoachInfo C2; C2.Id = 2; C2.NameCN = TEXT("卢卡斯·克鲁斯"); C2.Style = ECoachStyle::QuickCounter; C2.StyleNameCN = TEXT("快速反击"); C2.AvatarFile = TEXT("coach_quickcounter.png"); C2.AttackBonus = 3; C2.MidBonus = 2; C2.DefBonus = 1; C2.OVRBoost = 2;
			FCoachInfo C3; C3.Id = 3; C3.NameCN = TEXT("卡洛斯·安切洛"); C3.Style = ECoachStyle::WingPlay;     C3.StyleNameCN = TEXT("外侧传中"); C3.AvatarFile = TEXT("coach_wingplay.png");     C3.AttackBonus = 3; C3.MidBonus = 1; C3.DefBonus = 2; C3.OVRBoost = 2;
			Coaches = { C0, C1, C2, C3 };
		}
		return Coaches;
	}

	FCoachInfo GetCoachById(int32 CoachId)
	{
		const auto& All = GetPresetCoaches();
		for (const auto& C : All) if (C.Id == CoachId) return C;
		return All[0];
	}

	FString FormationSubLabel(EFormationPreset Preset)
	{
		switch (Preset)
		{
		case EFormationPreset::F_433:  return TEXT("平衡边锋");
		case EFormationPreset::F_4123: return TEXT("双前腰强攻");
		case EFormationPreset::F_4213: return TEXT("双后腰反击");
		case EFormationPreset::F_4231: return TEXT("控制中场");
		case EFormationPreset::F_4222: return TEXT("双前锋压迫");
		case EFormationPreset::F_442:  return TEXT("经典平行");
		case EFormationPreset::F_352:  return TEXT("翼卫横扫");
		case EFormationPreset::F_343:  return TEXT("全攻三叉戟");
		case EFormationPreset::F_532:  return TEXT("铁血防反");
		default: return TEXT("平衡");
		}
	}

	static FSquadSlotConfig MkSlot(float X, float Y, const TCHAR* Pos, const TCHAR* Role = nullptr)
	{
		FSquadSlotConfig S;
		S.NormX = X;
		S.NormY = Y;
		S.Pos = Pos;
		S.Role = Role ? Role : GetDefaultRoleForPosition(Pos);
		return S;
	}

	TArray<FSquadSlotConfig> GetFormationPresetSlots(EFormationPreset Preset)
	{
		// Home attacks +X (TOP on vertical screen). +Y = LEFT side, -Y = RIGHT side.
		// Slot 0 is ALWAYS fixed GK at (-0.43, 0.00).
		switch (Preset)
		{
		case EFormationPreset::F_4123:
			return {
				MkSlot(-0.44f,  0.00f, TEXT("GK")),
				MkSlot(-0.22f,  0.34f, TEXT("LB")),
				MkSlot(-0.25f,  0.12f, TEXT("CB")),
				MkSlot(-0.25f, -0.12f, TEXT("CB")),
				MkSlot(-0.22f, -0.34f, TEXT("RB")),
				MkSlot(-0.10f,  0.00f, TEXT("DMF")),
				MkSlot( 0.08f,  0.16f, TEXT("AMF")),
				MkSlot( 0.08f, -0.16f, TEXT("AMF")),
				MkSlot( 0.25f,  0.30f, TEXT("LWF")),
				MkSlot( 0.30f,  0.00f, TEXT("CF")),
				MkSlot( 0.25f, -0.30f, TEXT("RWF"))
			};
		case EFormationPreset::F_4213:
			return {
				MkSlot(-0.44f,  0.00f, TEXT("GK")),
				MkSlot(-0.22f,  0.34f, TEXT("LB")),
				MkSlot(-0.25f,  0.12f, TEXT("CB")),
				MkSlot(-0.25f, -0.12f, TEXT("CB")),
				MkSlot(-0.22f, -0.34f, TEXT("RB")),
				MkSlot(-0.10f,  0.14f, TEXT("DMF")),
				MkSlot(-0.10f, -0.14f, TEXT("DMF")),
				MkSlot( 0.09f,  0.00f, TEXT("AMF")),
				MkSlot( 0.25f,  0.30f, TEXT("LWF")),
				MkSlot( 0.30f,  0.00f, TEXT("CF")),
				MkSlot( 0.25f, -0.30f, TEXT("RWF"))
			};
		case EFormationPreset::F_4231:
			return {
				MkSlot(-0.44f,  0.00f, TEXT("GK")),
				MkSlot(-0.22f,  0.34f, TEXT("LB")),
				MkSlot(-0.25f,  0.12f, TEXT("CB")),
				MkSlot(-0.25f, -0.12f, TEXT("CB")),
				MkSlot(-0.22f, -0.34f, TEXT("RB")),
				MkSlot(-0.10f,  0.14f, TEXT("DMF")),
				MkSlot(-0.10f, -0.14f, TEXT("DMF")),
				MkSlot( 0.07f,  0.31f, TEXT("LMF")),
				MkSlot( 0.09f,  0.00f, TEXT("AMF")),
				MkSlot( 0.07f, -0.31f, TEXT("RMF")),
				MkSlot( 0.29f,  0.00f, TEXT("CF"))
			};
		case EFormationPreset::F_4222:
			return {
				MkSlot(-0.44f,  0.00f, TEXT("GK")),
				MkSlot(-0.22f,  0.34f, TEXT("LB")),
				MkSlot(-0.25f,  0.12f, TEXT("CB")),
				MkSlot(-0.25f, -0.12f, TEXT("CB")),
				MkSlot(-0.22f, -0.34f, TEXT("RB")),
				MkSlot(-0.10f,  0.14f, TEXT("DMF")),
				MkSlot(-0.10f, -0.14f, TEXT("DMF")),
				MkSlot( 0.08f,  0.22f, TEXT("AMF")),
				MkSlot( 0.08f, -0.22f, TEXT("AMF")),
				MkSlot( 0.28f,  0.13f, TEXT("CF")),
				MkSlot( 0.28f, -0.13f, TEXT("CF"))
			};
		case EFormationPreset::F_442:
			return {
				MkSlot(-0.44f,  0.00f, TEXT("GK")),
				MkSlot(-0.22f,  0.34f, TEXT("LB")),
				MkSlot(-0.25f,  0.12f, TEXT("CB")),
				MkSlot(-0.25f, -0.12f, TEXT("CB")),
				MkSlot(-0.22f, -0.34f, TEXT("RB")),
				MkSlot( 0.02f,  0.32f, TEXT("LMF")),
				MkSlot(-0.02f,  0.12f, TEXT("CMF")),
				MkSlot(-0.02f, -0.12f, TEXT("CMF")),
				MkSlot( 0.02f, -0.32f, TEXT("RMF")),
				MkSlot( 0.27f,  0.13f, TEXT("CF")),
				MkSlot( 0.27f, -0.13f, TEXT("CF"))
			};
		case EFormationPreset::F_352:
			return {
				MkSlot(-0.44f,  0.00f, TEXT("GK")),
				MkSlot(-0.24f,  0.23f, TEXT("CB")),
				MkSlot(-0.26f,  0.00f, TEXT("CB")),
				MkSlot(-0.24f, -0.23f, TEXT("CB")),
				MkSlot(-0.10f,  0.00f, TEXT("DMF")),
				MkSlot( 0.03f,  0.34f, TEXT("LMF")),
				MkSlot( 0.06f,  0.15f, TEXT("CMF")),
				MkSlot( 0.06f, -0.15f, TEXT("CMF")),
				MkSlot( 0.03f, -0.34f, TEXT("RMF")),
				MkSlot( 0.27f,  0.13f, TEXT("CF")),
				MkSlot( 0.27f, -0.13f, TEXT("CF"))
			};
		case EFormationPreset::F_343:
			return {
				MkSlot(-0.44f,  0.00f, TEXT("GK")),
				MkSlot(-0.24f,  0.23f, TEXT("CB")),
				MkSlot(-0.26f,  0.00f, TEXT("CB")),
				MkSlot(-0.24f, -0.23f, TEXT("CB")),
				MkSlot( 0.00f,  0.33f, TEXT("LMF")),
				MkSlot(-0.03f,  0.12f, TEXT("CMF")),
				MkSlot(-0.03f, -0.12f, TEXT("CMF")),
				MkSlot( 0.00f, -0.33f, TEXT("RMF")),
				MkSlot( 0.24f,  0.29f, TEXT("LWF")),
				MkSlot( 0.30f,  0.00f, TEXT("CF")),
				MkSlot( 0.24f, -0.29f, TEXT("RWF"))
			};
		case EFormationPreset::F_532:
			return {
				MkSlot(-0.44f,  0.00f, TEXT("GK")),
				MkSlot(-0.19f,  0.35f, TEXT("LB")),
				MkSlot(-0.24f,  0.17f, TEXT("CB")),
				MkSlot(-0.26f,  0.00f, TEXT("CB")),
				MkSlot(-0.24f, -0.17f, TEXT("CB")),
				MkSlot(-0.19f, -0.35f, TEXT("RB")),
				MkSlot( 0.01f,  0.19f, TEXT("CMF")),
				MkSlot(-0.04f,  0.00f, TEXT("DMF")),
				MkSlot( 0.01f, -0.19f, TEXT("CMF")),
				MkSlot( 0.27f,  0.13f, TEXT("CF")),
				MkSlot( 0.27f, -0.13f, TEXT("CF"))
			};
		case EFormationPreset::F_433:
		default:
			return {
				MkSlot(-0.44f,  0.00f, TEXT("GK")),
				MkSlot(-0.22f,  0.34f, TEXT("LB")),
				MkSlot(-0.25f,  0.12f, TEXT("CB")),
				MkSlot(-0.25f, -0.12f, TEXT("CB")),
				MkSlot(-0.22f, -0.34f, TEXT("RB")),
				MkSlot(-0.09f,  0.00f, TEXT("DMF")),
				MkSlot( 0.06f,  0.20f, TEXT("CMF")),
				MkSlot( 0.06f, -0.20f, TEXT("CMF")),
				MkSlot( 0.25f,  0.30f, TEXT("LWF")),
				MkSlot( 0.30f,  0.00f, TEXT("CF")),
				MkSlot( 0.25f, -0.30f, TEXT("RWF"))
			};
		}
	}

	const TArray<FString>& GetAllPositions()
	{
		static const TArray<FString> P = {
			TEXT("GK"), TEXT("CB"), TEXT("LB"), TEXT("RB"),
			TEXT("DMF"), TEXT("CMF"), TEXT("LMF"), TEXT("RMF"),
			TEXT("AMF"), TEXT("LWF"), TEXT("RWF"), TEXT("SS"), TEXT("CF")
		};
		return P;
	}

	FString PosToCN(const FString& Pos)
	{
		if (Pos == TEXT("GK"))  return TEXT("门将");
		if (Pos == TEXT("CB"))  return TEXT("中后卫");
		if (Pos == TEXT("LB"))  return TEXT("左后卫");
		if (Pos == TEXT("RB"))  return TEXT("右后卫");
		if (Pos == TEXT("DMF")) return TEXT("后腰");
		if (Pos == TEXT("CMF")) return TEXT("中前卫");
		if (Pos == TEXT("LMF")) return TEXT("左前卫");
		if (Pos == TEXT("RMF")) return TEXT("右前卫");
		if (Pos == TEXT("AMF")) return TEXT("前腰");
		if (Pos == TEXT("LWF")) return TEXT("左边锋");
		if (Pos == TEXT("RWF")) return TEXT("右边锋");
		if (Pos == TEXT("SS"))  return TEXT("影锋");
		if (Pos == TEXT("CF"))  return TEXT("中锋");
		return TEXT("中前卫");
	}

	FString PosShortCN(const FString& Pos) { return PosToCN(Pos); }

	EFootballZone PosToZone(const FString& Pos)
	{
		if (Pos == TEXT("GK")) return EFootballZone::GK;
		if (Pos == TEXT("CB") || Pos == TEXT("LB") || Pos == TEXT("RB")) return EFootballZone::DEF;
		if (Pos == TEXT("CF") || Pos == TEXT("SS") || Pos == TEXT("LWF") || Pos == TEXT("RWF")) return EFootballZone::ATT;
		return EFootballZone::MID;
	}

	FVector2D ClampOutfieldCoord(float NormX, float NormY)
	{
		// Keep outfield boxes out of GK 6-yard area (X >= -0.35) and inside touchlines
		const float CX = FMath::Clamp(NormX, -0.34f, 0.34f);
		const float CY = FMath::Clamp(NormY, -0.38f, 0.38f);
		return FVector2D(CX, CY);
	}

	void ResolveAntiOverlap(TArray<FSquadSlotConfig>& Slots, int32 MovedSlotIdx)
	{
		if (!Slots.IsValidIndex(MovedSlotIdx) || MovedSlotIdx == 0) return;
		constexpr float MinDist = 0.128f;
		for (int32 Iter = 0; Iter < 6; ++Iter)
		{
			bool bAny = false;
			for (int32 i = 1; i < Slots.Num(); ++i)
			{
				if (i == MovedSlotIdx) continue;
				const FVector2D A(Slots[MovedSlotIdx].NormX, Slots[MovedSlotIdx].NormY);
				const FVector2D B(Slots[i].NormX, Slots[i].NormY);
				FVector2D D = A - B;
				const float Dist = D.Size();
				if (Dist < MinDist)
				{
					bAny = true;
					if (Dist < 0.001f) D = FVector2D(0.08f, 0.08f).GetSafeNormal();
					else D /= Dist;
					const FVector2D Clamped = ClampOutfieldCoord(A.X + D.X * (MinDist - Dist), A.Y + D.Y * (MinDist - Dist));
					Slots[MovedSlotIdx].NormX = Clamped.X;
					Slots[MovedSlotIdx].NormY = Clamped.Y;
				}
			}
			if (!bAny) break;
		}
	}

	TArray<FString> GetAllowedPositionsAtCoord(float NormX, float NormY, bool bIsGKSlot)
	{
		if (bIsGKSlot) return { TEXT("GK") };
		// Defensive third
		if (NormX < -0.18f)
		{
			if (NormY > 0.16f)  return { TEXT("LB"), TEXT("CB"), TEXT("LMF") };
			if (NormY < -0.16f) return { TEXT("RB"), TEXT("CB"), TEXT("RMF") };
			return { TEXT("CB"), TEXT("DMF") };
		}
		// Deep midfield
		if (NormX < -0.05f)
		{
			if (NormY > 0.19f)  return { TEXT("LMF"), TEXT("LB"), TEXT("CMF") };
			if (NormY < -0.19f) return { TEXT("RMF"), TEXT("RB"), TEXT("CMF") };
			return { TEXT("DMF"), TEXT("CMF"), TEXT("CB") };
		}
		// Central midfield
		if (NormX < 0.06f)
		{
			if (NormY > 0.19f)  return { TEXT("LMF"), TEXT("LWF"), TEXT("CMF") };
			if (NormY < -0.19f) return { TEXT("RMF"), TEXT("RWF"), TEXT("CMF") };
			return { TEXT("CMF"), TEXT("AMF"), TEXT("DMF") };
		}
		// Attacking midfield / high wide
		if (NormX < 0.17f)
		{
			if (NormY > 0.17f)  return { TEXT("LWF"), TEXT("LMF"), TEXT("SS") };
			if (NormY < -0.17f) return { TEXT("RWF"), TEXT("RMF"), TEXT("SS") };
			return { TEXT("AMF"), TEXT("SS"), TEXT("CMF") };
		}
		// Attacking third
		if (NormY > 0.17f)  return { TEXT("LWF"), TEXT("SS"), TEXT("LMF") };
		if (NormY < -0.17f) return { TEXT("RWF"), TEXT("SS"), TEXT("RMF") };
		return { TEXT("CF"), TEXT("SS"), TEXT("AMF") };
	}

	FString InferDefaultPositionAtCoord(float NormX, float NormY, bool bIsGKSlot)
	{
		const auto List = GetAllowedPositionsAtCoord(NormX, NormY, bIsGKSlot);
		return List.Num() > 0 ? List[0] : TEXT("CMF");
	}

	const TArray<FString>& GetRolesForPosition(const FString& Pos)
	{
		static const TArray<FString> R_GK  = { TEXT("清道夫门将"), TEXT("防守型门将") };
		static const TArray<FString> R_CB  = { TEXT("建立进攻"), TEXT("破坏者"), TEXT("额外前锋") };
		static const TArray<FString> R_FB  = { TEXT("进攻型边卫"), TEXT("防守型边卫"), TEXT("内切边卫") };
		static const TArray<FString> R_DMF = { TEXT("靠山"), TEXT("指挥官"), TEXT("破坏者") };
		static const TArray<FString> R_CMF = { TEXT("全能中场"), TEXT("指挥官"), TEXT("后插上") };
		static const TArray<FString> R_WM  = { TEXT("高产翼锋"), TEXT("组织核心"), TEXT("全能中场") };
		static const TArray<FString> R_AMF = { TEXT("前插攻击手"), TEXT("古典十号"), TEXT("组织核心") };
		static const TArray<FString> R_WF  = { TEXT("高产翼锋"), TEXT("内切射手"), TEXT("自由边锋") };
		static const TArray<FString> R_SS  = { TEXT("影子前锋"), TEXT("前插攻击手"), TEXT("支点中锋") };
		static const TArray<FString> R_CF  = { TEXT("偷猎者"), TEXT("支点中锋"), TEXT("禁区狐狸"), TEXT("影子前锋") };

		if (Pos == TEXT("GK")) return R_GK;
		if (Pos == TEXT("CB")) return R_CB;
		if (Pos == TEXT("LB") || Pos == TEXT("RB")) return R_FB;
		if (Pos == TEXT("DMF")) return R_DMF;
		if (Pos == TEXT("CMF")) return R_CMF;
		if (Pos == TEXT("LMF") || Pos == TEXT("RMF")) return R_WM;
		if (Pos == TEXT("AMF")) return R_AMF;
		if (Pos == TEXT("LWF") || Pos == TEXT("RWF")) return R_WF;
		if (Pos == TEXT("SS"))  return R_SS;
		return R_CF;
	}

	FString GetDefaultRoleForPosition(const FString& Pos)
	{
		const auto& R = GetRolesForPosition(Pos);
		return R.Num() > 0 ? R[0] : TEXT("全能中场");
	}

	FString GetRoleDescription(const FString& Role)
	{
		if (Role == TEXT("偷猎者"))     return TEXT("反越位前插，射门欲望极高");
		if (Role == TEXT("支点中锋"))   return TEXT("背身做球牵制，强化头球争顶");
		if (Role == TEXT("禁区狐狸"))   return TEXT("门前抢点灵敏，压缩禁区终结");
		if (Role == TEXT("影子前锋"))   return TEXT("回撤串联中前场，制造直塞空当");
		if (Role == TEXT("高产翼锋"))   return TEXT("拉开边路宽度，高频下底传中");
		if (Role == TEXT("内切射手"))   return TEXT("持球内切寻觅兜射远角机会");
		if (Role == TEXT("自由边锋"))   return TEXT("游走肋部换位接应");
		if (Role == TEXT("前插攻击手")) return TEXT("无球冲击禁区二线抢射");
		if (Role == TEXT("古典十号"))   return TEXT("低位组织调度，强化直塞视野");
		if (Role == TEXT("组织核心"))   return TEXT("主动要球掌控节奏，长短传均衡");
		if (Role == TEXT("全能中场"))   return TEXT("覆盖攻防两端 B2B 高强度奔跑");
		if (Role == TEXT("后插上"))     return TEXT("适时插上禁区弧顶支援进攻");
		if (Role == TEXT("指挥官"))     return TEXT("深层控盘梳理，拦截转移并重");
		if (Role == TEXT("靠山"))       return TEXT("稳坐防线身前，严控对手反击");
		if (Role == TEXT("破坏者"))     return TEXT("强硬上抢逼压，断球果断");
		if (Role == TEXT("建立进攻"))   return TEXT("后场稳健出球，防线统筹补位");
		if (Role == TEXT("额外前锋"))   return TEXT("控球推进时积极前压支援");
		if (Role == TEXT("进攻型边卫")) return TEXT("套边助攻参与传中与压迫");
		if (Role == TEXT("防守型边卫")) return TEXT("收缩保护肋部，稳固边路防守");
		if (Role == TEXT("内切边卫"))   return TEXT("向中路收拢形成后腰出球点");
		if (Role == TEXT("清道夫门将")) return TEXT("主动出击化解单刀直塞");
		if (Role == TEXT("防守型门将")) return TEXT("坚守门线强化近角扑救反应");
		return TEXT("均衡执行当前区域攻防职责");
	}

	int32 RoleToSimCode(const FString& Role)
	{
		// 0=Balanced, 1=GoalPoacher/HolePlayer/BoxRun, 2=Anchor/DefFB/StayBack, 3=Playmaker/Orchest, 4=Winger/Overlap, 5=TargetMan/BuildUp, 6=Destroyer, 7=SweeperGK
		if (Role == TEXT("偷猎者") || Role == TEXT("禁区狐狸") || Role == TEXT("前插攻击手") || Role == TEXT("后插上") || Role == TEXT("额外前锋") || Role == TEXT("内切射手")) return 1;
		if (Role == TEXT("靠山") || Role == TEXT("防守型边卫") || Role == TEXT("防守型门将")) return 2;
		if (Role == TEXT("指挥官") || Role == TEXT("古典十号") || Role == TEXT("组织核心") || Role == TEXT("内切边卫") || Role == TEXT("影子前锋")) return 3;
		if (Role == TEXT("高产翼锋") || Role == TEXT("进攻型边卫") || Role == TEXT("自由边锋")) return 4;
		if (Role == TEXT("支点中锋") || Role == TEXT("建立进攻")) return 5;
		if (Role == TEXT("破坏者")) return 6;
		if (Role == TEXT("清道夫门将")) return 7;
		return 0;
	}

	int32 GetPositionProficiency(const FFootballPlayerCard& Card, const FString& SlotPos)
	{
		if (Card.Pos.Equals(SlotPos, ESearchCase::IgnoreCase)) return 3; // Natural
		const EFootballZone PZ = PosToZone(Card.Pos);
		const EFootballZone SZ = PosToZone(SlotPos);
		if (PZ == EFootballZone::GK || SZ == EFootballZone::GK) return 0; // GK <-> outfield unfit

		auto InSet = [](const FString& P, std::initializer_list<const TCHAR*> L) {
			for (const TCHAR* X : L) if (P.Equals(X, ESearchCase::IgnoreCase)) return true;
			return false;
		};
		// Adjacent natural/playable links
		if (Card.Pos == TEXT("CF")  && InSet(SlotPos, { TEXT("SS"), TEXT("LWF"), TEXT("RWF") })) return SlotPos == TEXT("SS") ? 2 : 1;
		if (Card.Pos == TEXT("SS")  && InSet(SlotPos, { TEXT("CF"), TEXT("AMF"), TEXT("LWF"), TEXT("RWF") })) return 2;
		if (Card.Pos == TEXT("LWF") && InSet(SlotPos, { TEXT("LMF"), TEXT("SS"), TEXT("RWF"), TEXT("CF") })) return SlotPos == TEXT("LMF") ? 2 : 1;
		if (Card.Pos == TEXT("RWF") && InSet(SlotPos, { TEXT("RMF"), TEXT("SS"), TEXT("LWF"), TEXT("CF") })) return SlotPos == TEXT("RMF") ? 2 : 1;
		if (Card.Pos == TEXT("AMF") && InSet(SlotPos, { TEXT("CMF"), TEXT("SS"), TEXT("LMF"), TEXT("RMF") })) return SlotPos == TEXT("CMF") || SlotPos == TEXT("SS") ? 2 : 1;
		if (Card.Pos == TEXT("CMF") && InSet(SlotPos, { TEXT("DMF"), TEXT("AMF"), TEXT("LMF"), TEXT("RMF") })) return (SlotPos == TEXT("DMF") || SlotPos == TEXT("AMF")) ? 2 : 1;
		if (Card.Pos == TEXT("DMF") && InSet(SlotPos, { TEXT("CMF"), TEXT("CB") })) return SlotPos == TEXT("CMF") ? 2 : 1;
		if (Card.Pos == TEXT("LMF") && InSet(SlotPos, { TEXT("LWF"), TEXT("LB"), TEXT("CMF") })) return SlotPos == TEXT("LWF") ? 2 : 1;
		if (Card.Pos == TEXT("RMF") && InSet(SlotPos, { TEXT("RWF"), TEXT("RB"), TEXT("CMF") })) return SlotPos == TEXT("RWF") ? 2 : 1;
		if (Card.Pos == TEXT("LB")  && InSet(SlotPos, { TEXT("LMF"), TEXT("CB"), TEXT("RB") })) return SlotPos == TEXT("LMF") ? 2 : 1;
		if (Card.Pos == TEXT("RB")  && InSet(SlotPos, { TEXT("RMF"), TEXT("CB"), TEXT("LB") })) return SlotPos == TEXT("RMF") ? 2 : 1;
		if (Card.Pos == TEXT("CB")  && InSet(SlotPos, { TEXT("DMF"), TEXT("LB"), TEXT("RB") })) return 1;
		return (PZ == SZ) ? 1 : 0;
	}

	float ProficiencyMultiplier(int32 ProfLevel)
	{
		switch (ProfLevel)
		{
		case 3: return 1.00f;
		case 2: return 0.93f;
		case 1: return 0.85f;
		default: return 0.76f;
		}
	}

	FString ProficiencyLabel(int32 ProfLevel)
	{
		switch (ProfLevel)
		{
		case 3: return TEXT("熟练");
		case 2: return TEXT("可用");
		case 1: return TEXT("客串");
		default: return TEXT("不适");
		}
	}

	int32 ComputeRoleWeightedOVR(const FFootballPlayerCard& Card, const FString& SlotPos)
	{
		const auto& S = Card.Stats;
		float Raw = (float)Card.OVR;
		if (SlotPos == TEXT("GK"))
			Raw = S.GKAwareness * 0.22f + S.GKReflexes * 0.22f + S.GKCatching * 0.14f + S.GKReach * 0.16f + S.GKSaving * 0.24f + S.FootPower * 0.02f;
		else if (SlotPos == TEXT("CB"))
			Raw = S.Marking * 0.18f + S.Tackling * 0.18f + S.Interception * 0.14f + S.DefAwareness * 0.12f + S.DefEngagement * 0.07f + S.Strength * 0.12f + S.Heading * 0.09f + S.Jumping * 0.04f + S.Speed * 0.04f + S.FootPower * 0.02f;
		else if (SlotPos == TEXT("LB") || SlotPos == TEXT("RB"))
			Raw = S.Speed * 0.15f + S.Stamina * 0.12f + S.Tackling * 0.13f + S.Interception * 0.11f + S.DefAwareness * 0.08f + S.DefEngagement * 0.07f + S.Crossing * 0.13f + S.ShortPass * 0.09f + S.Dribbling * 0.05f + S.Burst * 0.05f + S.FootPower * 0.02f;
		else if (SlotPos == TEXT("DMF"))
			Raw = S.Interception * 0.16f + S.Tackling * 0.14f + S.DefAwareness * 0.11f + S.DefEngagement * 0.07f + S.ShortPass * 0.14f + S.LongPass * 0.12f + S.Stamina * 0.10f + S.Vision * 0.07f + S.Strength * 0.06f + S.FootPower * 0.03f;
		else if (SlotPos == TEXT("CMF"))
			Raw = S.ShortPass * 0.19f + S.BallControl * 0.14f + S.Vision * 0.13f + S.Stamina * 0.11f + S.LongPass * 0.11f + S.ThroughPass * 0.09f + S.Dribbling * 0.07f + S.Interception * 0.05f + S.DefAwareness * 0.04f + S.DefEngagement * 0.04f + S.FootPower * 0.03f;
		else if (SlotPos == TEXT("LMF") || SlotPos == TEXT("RMF"))
			Raw = S.Speed * 0.15f + S.Dribbling * 0.15f + S.Crossing * 0.15f + S.Stamina * 0.12f + S.ShortPass * 0.11f + S.Burst * 0.11f + S.BallControl * 0.13f + S.DefAwareness * 0.03f + S.DefEngagement * 0.03f + S.FootPower * 0.02f;
		else if (SlotPos == TEXT("AMF"))
			Raw = S.Vision * 0.16f + S.ThroughPass * 0.15f + S.ShortPass * 0.15f + S.BallControl * 0.15f + S.Dribbling * 0.14f + S.Finishing * 0.11f + S.Agility * 0.09f + S.FootPower * 0.02f + S.DefAwareness * 0.015f + S.DefEngagement * 0.015f;
		else if (SlotPos == TEXT("LWF") || SlotPos == TEXT("RWF"))
			Raw = S.Speed * 0.17f + S.Burst * 0.15f + S.Dribbling * 0.17f + S.BallControl * 0.13f + S.Crossing * 0.11f + S.Finishing * 0.14f + S.Agility * 0.09f + S.FootPower * 0.02f + S.DefEngagement * 0.02f;
		else if (SlotPos == TEXT("SS"))
			Raw = S.Finishing * 0.18f + S.BallControl * 0.15f + S.Dribbling * 0.14f + S.Positioning * 0.14f + S.ThroughPass * 0.12f + S.ShortPass * 0.12f + S.Burst * 0.11f + S.FootPower * 0.02f + S.DefAwareness * 0.02f;
		else // CF
			Raw = S.Finishing * 0.25f + S.Positioning * 0.18f + S.ShotPower * 0.13f + S.FootPower * 0.04f + S.Heading * 0.10f + S.Speed * 0.10f + S.Strength * 0.10f + S.BallControl * 0.08f + S.DefEngagement * 0.02f;

		// Anchor smoothly to card's calibrated primary-position rating so natural-pos cards keep authentic OVR (e.g., Alisson GK = 81, Haaland CF = 87)!
		FFootballPlayerCard Tmp = Card;
		const auto& OwnPos = Card.Pos;
		auto RawFor = [&](const FString& Pos) -> float {
			const auto& S = Tmp.Stats;
			if (Pos == TEXT("GK"))  return S.GKAwareness * 0.22f + S.GKReflexes * 0.22f + S.GKCatching * 0.14f + S.GKReach * 0.16f + S.GKSaving * 0.24f + S.FootPower * 0.02f;
			if (Pos == TEXT("CB"))  return S.Marking * 0.18f + S.Tackling * 0.18f + S.Interception * 0.14f + S.DefAwareness * 0.12f + S.DefEngagement * 0.07f + S.Strength * 0.12f + S.Heading * 0.09f + S.Jumping * 0.04f + S.Speed * 0.04f + S.FootPower * 0.02f;
			if (Pos == TEXT("LB") || Pos == TEXT("RB")) return S.Speed * 0.15f + S.Stamina * 0.12f + S.Tackling * 0.13f + S.Interception * 0.11f + S.DefAwareness * 0.08f + S.DefEngagement * 0.07f + S.Crossing * 0.13f + S.ShortPass * 0.09f + S.Dribbling * 0.05f + S.Burst * 0.05f + S.FootPower * 0.02f;
			if (Pos == TEXT("DMF")) return S.Interception * 0.16f + S.Tackling * 0.14f + S.DefAwareness * 0.11f + S.DefEngagement * 0.07f + S.ShortPass * 0.14f + S.LongPass * 0.12f + S.Stamina * 0.10f + S.Vision * 0.07f + S.Strength * 0.06f + S.FootPower * 0.03f;
			if (Pos == TEXT("CMF")) return S.ShortPass * 0.19f + S.BallControl * 0.14f + S.Vision * 0.13f + S.Stamina * 0.11f + S.LongPass * 0.11f + S.ThroughPass * 0.09f + S.Dribbling * 0.07f + S.Interception * 0.05f + S.DefAwareness * 0.04f + S.DefEngagement * 0.04f + S.FootPower * 0.03f;
			if (Pos == TEXT("LMF") || Pos == TEXT("RMF")) return S.Speed * 0.15f + S.Dribbling * 0.15f + S.Crossing * 0.15f + S.Stamina * 0.12f + S.ShortPass * 0.11f + S.Burst * 0.11f + S.BallControl * 0.13f + S.DefAwareness * 0.03f + S.DefEngagement * 0.03f + S.FootPower * 0.02f;
			if (Pos == TEXT("AMF")) return S.Vision * 0.16f + S.ThroughPass * 0.15f + S.ShortPass * 0.15f + S.BallControl * 0.15f + S.Dribbling * 0.14f + S.Finishing * 0.11f + S.Agility * 0.09f + S.FootPower * 0.02f + S.DefAwareness * 0.015f + S.DefEngagement * 0.015f;
			if (Pos == TEXT("LWF") || Pos == TEXT("RWF")) return S.Speed * 0.17f + S.Burst * 0.15f + S.Dribbling * 0.17f + S.BallControl * 0.13f + S.Crossing * 0.11f + S.Finishing * 0.14f + S.Agility * 0.09f + S.FootPower * 0.02f + S.DefEngagement * 0.02f;
			if (Pos == TEXT("SS"))  return S.Finishing * 0.18f + S.BallControl * 0.15f + S.Dribbling * 0.14f + S.Positioning * 0.14f + S.ThroughPass * 0.12f + S.ShortPass * 0.12f + S.Burst * 0.11f + S.FootPower * 0.02f + S.DefAwareness * 0.02f;
			return S.Finishing * 0.25f + S.Positioning * 0.18f + S.ShotPower * 0.13f + S.FootPower * 0.04f + S.Heading * 0.10f + S.Speed * 0.10f + S.Strength * 0.10f + S.BallControl * 0.08f + S.DefEngagement * 0.02f;
		};
		const float Delta = SlotPos.Equals(OwnPos, ESearchCase::IgnoreCase) ? 0.f : (RawFor(SlotPos) - RawFor(OwnPos)) * 0.72f;
		return FMath::Clamp(FMath::RoundToInt(Card.OVR + Delta), 40, MaxPlayerStat);
	}

	int32 ComputeEffectiveSlotOVR(const FFootballPlayerCard& Card, const FString& SlotPos, const FCoachInfo& Coach)
	{
		const int32 BaseRole = ComputeRoleWeightedOVR(Card, SlotPos);
		const int32 Prof = GetPositionProficiency(Card, SlotPos);
		const EFootballZone Z = PosToZone(SlotPos);
		const int32 CoachAdd = Coach.OVRBoost + (Z == EFootballZone::ATT ? Coach.AttackBonus : (Z == EFootballZone::MID ? Coach.MidBonus : Coach.DefBonus)) / 2;
		return FMath::Clamp(FMath::RoundToInt((BaseRole + CoachAdd) * ProficiencyMultiplier(Prof)), 35, MaxPlayerStat);
	}

	FLineBalanceSummary EvaluateLineBalance(
		const TArray<FFootballPlayerCard>& Owned,
		const TArray<int32>& StartingXI,
		const TArray<FSquadSlotConfig>& Slots,
		const FCoachInfo& Coach)
	{
		FLineBalanceSummary Out;
		Out.DefCount = 0; Out.MidCount = 0; Out.AttCount = 0;
		float DefSum = 0, MidSum = 0, AttSum = 0, GKSum = 0;
		int32 GKCnt = 0;
		float TotalSum = 0; int32 TotalCnt = 0;

		for (int32 i = 0; i < StartingXI.Num() && i < Slots.Num(); ++i)
		{
			if (!Owned.IsValidIndex(StartingXI[i])) continue;
			const auto& P = Owned[StartingXI[i]];
			const FString& Pos = Slots[i].Pos;
			const float Eff = (float)ComputeEffectiveSlotOVR(P, Pos, Coach);
			const float EnergyMul = 0.85f + 0.15f * FMath::Clamp(P.Energy / 100.f, 0.f, 1.f);
			const float Val = Eff * EnergyMul;
			TotalSum += Val; TotalCnt++;
			const EFootballZone Z = PosToZone(Pos);
			if (Z == EFootballZone::GK) { GKSum += Val; GKCnt++; }
			else if (Z == EFootballZone::DEF) { DefSum += Val; Out.DefCount++; }
			else if (Z == EFootballZone::MID) { MidSum += Val; Out.MidCount++; }
			else { AttSum += Val; Out.AttCount++; }
		}

		Out.GKRating  = GKCnt > 0 ? GKSum / GKCnt : 60.f;
		Out.DefRating = Out.DefCount > 0 ? DefSum / Out.DefCount : 52.f;
		Out.MidRating = Out.MidCount > 0 ? MidSum / Out.MidCount : 55.f;
		Out.AttRating = Out.AttCount > 0 ? AttSum / Out.AttCount : 52.f;
		Out.EffectiveTeamOVR = TotalCnt > 0 ? TotalSum / TotalCnt : 70.f;

		// Line headcount modifiers (realistic balanced penalty/bonus)
		Out.AttackFactor   = FMath::Clamp(0.80f + Out.AttCount * 0.085f + (Out.AttRating - 72.f) * 0.008f, 0.65f, 1.35f);
		Out.MidfieldFactor = FMath::Clamp(0.76f + Out.MidCount * 0.075f + (Out.MidRating - 72.f) * 0.008f, 0.65f, 1.35f);
		Out.DefenseFactor  = FMath::Clamp(0.70f + Out.DefCount * 0.085f + (Out.DefRating - 72.f) * 0.007f + (Out.GKRating - 72.f) * 0.004f, 0.55f, 1.35f);
		// Severe line-depletion check (e.g., <2 defenders or 0 forwards)
		if (Out.DefCount < 2) Out.DefenseFactor *= 0.78f;
		if (Out.AttCount < 1) Out.AttackFactor  *= 0.72f;
		if (Out.MidCount < 1) Out.MidfieldFactor *= 0.76f;
		return Out;
	}

	// ---- Progression ----
	int32 GetBaseMaxLevelForStar(int32 Star)
	{
		return 10 + 5 * FMath::Clamp(Star, 1, 5); // 1★=15, 2★=20, 3★=25, 4★=30, 5★=35 (matches Go server & doc/13)
	}

	int32 GetSkillPointsForLevel(int32 Star, int32 NewLevel)
	{
		const int32 S = FMath::Clamp(Star, 1, 5);
		// Matches Go server/doc 13 points_per_level: 1.0 / 1.5 / 2.0 / 2.5 / 3.0
		switch (S)
		{
		case 1: return 1;
		case 2: return (NewLevel % 2 == 0) ? 2 : 1;
		case 3: return 2;
		case 4: return (NewLevel % 2 == 0) ? 3 : 2;
		case 5: return 3;
		default: return 2;
		}
	}

	void EnsureCardDefaults(FFootballPlayerCard& Card)
	{
		if (Card.AllocBuckets.Num() != NumProgressionBuckets)
		{
			Card.AllocBuckets.SetNumZeroed(NumProgressionBuckets);
		}
		if (Card.MaxLevel < 10) Card.MaxLevel = GetBaseMaxLevelForStar(Card.Star);
		if (Card.Level < 1) Card.Level = 1;
		if (!Card.bHasBaseStats)
		{
			Card.BaseStats = Card.Stats;
			Card.BaseOVR = Card.OVR;
			Card.bHasBaseStats = true;
		}
		if (Card.TacticalRole.IsEmpty())
		{
			Card.TacticalRole = GetDefaultRoleForPosition(Card.Pos);
		}
	}

	int32 GetExpForNextLevel(int32 CurrentLevel)
	{
		return 100 + FMath::Max(0, CurrentLevel - 1) * 45;
	}

	void GrantPlayerExp(FFootballPlayerCard& Card, int32 Amount)
	{
		EnsureCardDefaults(Card);
		if (Amount <= 0 || Card.Level >= Card.MaxLevel) return;
		Card.Exp += Amount;
		while (Card.Level < Card.MaxLevel)
		{
			const int32 Need = GetExpForNextLevel(Card.Level);
			if (Card.Exp < Need) break;
			Card.Exp -= Need;
			Card.Level++;
			Card.SkillPoints += GetSkillPointsForLevel(Card.Star, Card.Level);
		}
		if (Card.Level >= Card.MaxLevel) Card.Exp = 0;
	}

	int32 GetBucketLevelCost(int32 CurrentBucketLevel)
	{
		if (CurrentBucketLevel < 4) return 1;
		if (CurrentBucketLevel < 8) return 2;
		if (CurrentBucketLevel < 12) return 3;
		return 4;
	}

	int32 GetBucketTotalCost(int32 BucketLevel)
	{
		int32 Sum = 0;
		for (int32 i = 0; i < BucketLevel; ++i) Sum += GetBucketLevelCost(i);
		return Sum;
	}

	int32 GetTotalSpentSkillPoints(const FFootballPlayerCard& Card)
	{
		int32 Total = 0;
		for (int32 L : Card.AllocBuckets) Total += GetBucketTotalCost(FMath::Max(0, L));
		return Total;
	}

	FString GetBucketName(int32 BucketIdx)
	{
		switch (BucketIdx)
		{
		case 0: return TEXT("射门");
		case 1: return TEXT("传球");
		case 2: return TEXT("盘带");
		case 3: return TEXT("敏捷");
		case 4: return TEXT("下肢力量");
		case 5: return TEXT("空中力量");
		case 6: return TEXT("防守");
		case 7: return TEXT("门将");
		default: return TEXT("综合");
		}
	}

	FString GetBucketHint(int32 BucketIdx)
	{
		switch (BucketIdx)
		{
		case 0: return TEXT("终结/射力/远射");
		case 1: return TEXT("短传/长传/直塞/传中");
		case 2: return TEXT("停球/控球/盘带");
		case 3: return TEXT("爆发/敏捷/平衡/跑位/视野");
		case 4: return TEXT("速度/体能/射力/脚力");
		case 5: return TEXT("头球/弹跳/力量");
		case 6: return TEXT("抢断/铲球/拦截/盯人/防意/参防");
		case 7: return TEXT("门意/接球/反应/臂展/扑救");
		default: return TEXT("");
		}
	}

	void RebuildCardStatsFromBase(FFootballPlayerCard& Card, const FCoachInfo* OptionalCoach)
	{
		EnsureCardDefaults(Card);
		FPlayerMatchStats S = Card.BaseStats;
		const auto& B = Card.AllocBuckets;
		// 0: Shooting
		S.Finishing    = ClampStat(S.Finishing + B[0]);
		S.ShotPower    = ClampStat(S.ShotPower + B[0]);
		S.LongShot     = ClampStat(S.LongShot  + B[0]);
		// 1: Passing
		S.ShortPass    = ClampStat(S.ShortPass   + B[1]);
		S.LongPass     = ClampStat(S.LongPass    + B[1]);
		S.ThroughPass  = ClampStat(S.ThroughPass + B[1]);
		S.Crossing     = ClampStat(S.Crossing    + B[1]);
		// 2: Dribbling
		S.FirstTouch   = ClampStat(S.FirstTouch  + B[2]);
		S.BallControl  = ClampStat(S.BallControl + B[2]);
		S.Dribbling    = ClampStat(S.Dribbling   + B[2]);
		// 3: Dexterity
		S.Burst        = ClampStat(S.Burst       + B[3]);
		S.Agility      = ClampStat(S.Agility     + B[3]);
		S.Balance      = ClampStat(S.Balance     + B[3]);
		S.Positioning  = ClampStat(S.Positioning + B[3]);
		S.Vision       = ClampStat(S.Vision      + B[3]);
		// 4: Lower Body (avoid full double-count of ShotPower with Bucket 0 Shooting)
		S.Speed        = ClampStat(S.Speed       + B[4]);
		S.Stamina      = ClampStat(S.Stamina     + B[4]);
		S.ShotPower    = ClampStat(S.ShotPower   + B[4] / 2);
		S.FootPower    = ClampStat(S.FootPower   + B[4]);
		// 5: Aerial Strength
		S.Heading      = ClampStat(S.Heading     + B[5]);
		S.Jumping      = ClampStat(S.Jumping     + B[5]);
		S.Strength     = ClampStat(S.Strength    + B[5]);
		// 6: Defending
		S.Tackling      = ClampStat(S.Tackling      + B[6]);
		S.Sliding       = ClampStat(S.Sliding       + B[6]);
		S.Interception  = ClampStat(S.Interception  + B[6]);
		S.Marking       = ClampStat(S.Marking       + B[6]);
		S.DefAwareness  = ClampStat(S.DefAwareness  + B[6]);
		S.DefEngagement = ClampStat(S.DefEngagement + B[6]);
		// 7: Goalkeeping
		S.GKAwareness  = ClampStat(S.GKAwareness + B[7]);
		S.GKCatching   = ClampStat(S.GKCatching  + B[7]);
		S.GKReflexes   = ClampStat(S.GKReflexes  + B[7]);
		S.GKReach      = ClampStat(S.GKReach     + B[7]);
		S.GKSaving     = ClampStat(S.GKSaving    + B[7]);

		Card.Stats = S;

		// Compute delta on primary position weighted rating so Card.OVR tracks progression dynamically!
		FFootballPlayerCard BaseTemp = Card;
		BaseTemp.Stats = Card.BaseStats;
		BaseTemp.OVR = Card.BaseOVR;
		const int32 BaseRole = ComputeRoleWeightedOVR(BaseTemp, Card.Pos);
		const int32 NewRole  = ComputeRoleWeightedOVR(Card, Card.Pos);
		const int32 Delta = NewRole - BaseRole;
		const int32 CoachAdd = OptionalCoach ? OptionalCoach->OVRBoost : 0;
		Card.OVR = FMath::Clamp(Card.BaseOVR + Delta + CoachAdd, 40, MaxPlayerStat);
	}

	FPlayerMatchStats GetDisplayStatsWithCoach(const FFootballPlayerCard& Card, const FCoachInfo& Coach)
	{
		FPlayerMatchStats S = Card.Stats;
		const int32 AB = Coach.AttackBonus;
		const int32 MB = Coach.MidBonus;
		const int32 DB = Coach.DefBonus;
		S.Finishing = ClampStat(S.Finishing + AB); S.Positioning = ClampStat(S.Positioning + AB);
		S.ShotPower = ClampStat(S.ShotPower + AB); S.LongShot = ClampStat(S.LongShot + AB);
		S.ShortPass = ClampStat(S.ShortPass + MB); S.LongPass = ClampStat(S.LongPass + MB);
		S.ThroughPass = ClampStat(S.ThroughPass + MB); S.BallControl = ClampStat(S.BallControl + MB);
		S.Dribbling = ClampStat(S.Dribbling + MB); S.Vision = ClampStat(S.Vision + MB);
		S.Speed = ClampStat(S.Speed + FMath::Max(AB, MB) / 2); S.Stamina = ClampStat(S.Stamina + MB);
		S.FootPower = ClampStat(S.FootPower + FMath::Max(AB, MB) / 2);
		S.Tackling = ClampStat(S.Tackling + DB); S.Interception = ClampStat(S.Interception + DB);
		S.Marking = ClampStat(S.Marking + DB); S.Sliding = ClampStat(S.Sliding + DB);
		S.DefAwareness = ClampStat(S.DefAwareness + DB); S.DefEngagement = ClampStat(S.DefEngagement + DB);
		S.GKAwareness = ClampStat(S.GKAwareness + DB); S.GKCatching = ClampStat(S.GKCatching + DB);
		S.GKReflexes = ClampStat(S.GKReflexes + DB); S.GKReach = ClampStat(S.GKReach + DB);
		S.GKSaving = ClampStat(S.GKSaving + DB);
		return S;
	}

	bool TryAllocateBucket(FFootballPlayerCard& Card, int32 BucketIdx, FString& OutErr)
	{
		EnsureCardDefaults(Card);
		if (!Card.AllocBuckets.IsValidIndex(BucketIdx)) { OutErr = TEXT("无效能力桶"); return false; }
		const int32 Cur = Card.AllocBuckets[BucketIdx];
		if (Cur >= 18) { OutErr = TEXT("单项加点已达上限"); return false; }
		const int32 Cost = GetBucketLevelCost(Cur);
		if (Card.SkillPoints < Cost)
		{
			OutErr = FString::Printf(TEXT("技能点不足（本级需 %d 点，当前 %d 点）"), Cost, Card.SkillPoints);
			return false;
		}
		Card.SkillPoints -= Cost;
		Card.AllocBuckets[BucketIdx] = Cur + 1;
		RebuildCardStatsFromBase(Card, nullptr);
		return true;
	}

	bool TryDecrementBucket(FFootballPlayerCard& Card, int32 BucketIdx)
	{
		EnsureCardDefaults(Card);
		if (!Card.AllocBuckets.IsValidIndex(BucketIdx) || Card.AllocBuckets[BucketIdx] <= 0) return false;
		Card.AllocBuckets[BucketIdx]--;
		Card.SkillPoints += GetBucketLevelCost(Card.AllocBuckets[BucketIdx]);
		RebuildCardStatsFromBase(Card, nullptr);
		return true;
	}

	void ResetBuckets(FFootballPlayerCard& Card)
	{
		EnsureCardDefaults(Card);
		const int32 Refund = GetTotalSpentSkillPoints(Card);
		Card.AllocBuckets.Init(0, NumProgressionBuckets);
		Card.SkillPoints += Refund;
		RebuildCardStatsFromBase(Card, nullptr);
	}

	void ApplyRecommendedBuckets(FFootballPlayerCard& Card)
	{
		ResetBuckets(Card);
		const EFootballZone Z = PosToZone(Card.Pos);
		TArray<int32> Priority;
		if (Z == EFootballZone::GK)       Priority = { 7, 5, 1 };
		else if (Z == EFootballZone::DEF) Priority = { 6, 5, 4, 1 };
		else if (Z == EFootballZone::MID) Priority = { 1, 2, 3, 4, 6 };
		else                              Priority = { 0, 3, 2, 4, 1 };

		int32 Safety = 0;
		while (Card.SkillPoints > 0 && Safety++ < 80)
		{
			bool bSpent = false;
			for (int32 B : Priority)
			{
				FString Dummy;
				if (Card.AllocBuckets[B] < 10 && TryAllocateBucket(Card, B, Dummy)) { bSpent = true; break; }
			}
			if (!bSpent) break;
		}
	}

	FLinearColor GetStatTierColor(int32 Value, bool bOnDarkBg)
	{
		// Exact user color spec:
		// <40 red, 40-59 orange, 60-69 yellow, 70-79 yellow-green, 80-89 green, 90-99 blue, >=100 deep blue
		if (Value < 40)  return FLinearColor::FromSRGBColor(FColor(0xef, 0x44, 0x44)); // Red
		if (Value < 60)  return FLinearColor::FromSRGBColor(FColor(0xf9, 0x73, 0x16)); // Orange
		if (Value < 70)  return FLinearColor::FromSRGBColor(FColor(0xea, 0xb3, 0x08)); // Yellow
		if (Value < 80)  return FLinearColor::FromSRGBColor(FColor(0x84, 0xcc, 0x16)); // Yellow-Green
		if (Value < 90)  return FLinearColor::FromSRGBColor(FColor(0x22, 0xc5, 0x5e)); // Green
		if (Value < 100) return FLinearColor::FromSRGBColor(FColor(0x3b, 0x82, 0xf6)); // Blue
		return bOnDarkBg
			? FLinearColor::FromSRGBColor(FColor(0x93, 0xc5, 0xfd)) // High-contrast ice text inside deep-blue pill!
			: FLinearColor::FromSRGBColor(FColor(0x0f, 0x1d, 0x4d)); // Deep Blue
	}

	bool IsEliteStat(int32 Value) { return Value >= 100; }
}
