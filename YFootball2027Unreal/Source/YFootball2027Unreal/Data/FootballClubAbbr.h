#pragma once

#include "CoreMinimal.h"

namespace YFClubAbbr
{
	/** Returns an authentic uppercase 2-4 letter English abbreviation (e.g. MUN, RMA, BAR, BVB). */
	inline FString GetClubAbbr(const FString& NameEN, const FString& NameCN = TEXT(""), const FString& TeamIdStr = TEXT(""))
	{
		static const TMap<FString, FString> ExactMap = {
			// England
			{ TEXT("manchester united"), TEXT("MUN") },
			{ TEXT("manchester city"), TEXT("MCI") },
			{ TEXT("liverpool"), TEXT("LIV") },
			{ TEXT("arsenal"), TEXT("ARS") },
			{ TEXT("chelsea"), TEXT("CHE") },
			{ TEXT("tottenham hotspur"), TEXT("TOT") },
			{ TEXT("tottenham"), TEXT("TOT") },
			{ TEXT("newcastle united"), TEXT("NEW") },
			{ TEXT("aston villa"), TEXT("AVL") },
			{ TEXT("west ham united"), TEXT("WHU") },
			{ TEXT("brighton"), TEXT("BHA") },
			{ TEXT("everton"), TEXT("EVE") },
			{ TEXT("nottingham forest"), TEXT("NFO") },
			{ TEXT("fulham"), TEXT("FUL") },
			{ TEXT("brentford"), TEXT("BRE") },
			{ TEXT("crystal palace"), TEXT("CRY") },
			{ TEXT("wolverhampton"), TEXT("WOL") },
			{ TEXT("bournemouth"), TEXT("BOU") },
			{ TEXT("leicester city"), TEXT("LEI") },
			{ TEXT("leeds united"), TEXT("LEE") },
			{ TEXT("southampton"), TEXT("SOU") },
			{ TEXT("ipswich town"), TEXT("IPS") },
			{ TEXT("sunderland"), TEXT("SUN") },
			{ TEXT("burnley"), TEXT("BUR") },
			// Spain
			{ TEXT("real madrid"), TEXT("RMA") },
			{ TEXT("barcelona"), TEXT("BAR") },
			{ TEXT("fc barcelona"), TEXT("BAR") },
			{ TEXT("atletico madrid"), TEXT("ATM") },
			{ TEXT("atlético madrid"), TEXT("ATM") },
			{ TEXT("sevilla"), TEXT("SEV") },
			{ TEXT("valencia"), TEXT("VAL") },
			{ TEXT("villarreal"), TEXT("VIL") },
			{ TEXT("real sociedad"), TEXT("RSO") },
			{ TEXT("athletic bilbao"), TEXT("ATH") },
			{ TEXT("athletic club"), TEXT("ATH") },
			{ TEXT("real betis"), TEXT("BET") },
			{ TEXT("girona"), TEXT("GIR") },
			{ TEXT("celta vigo"), TEXT("CEL") },
			{ TEXT("osasuna"), TEXT("OSA") },
			{ TEXT("getafe"), TEXT("GET") },
			{ TEXT("mallorca"), TEXT("MLL") },
			{ TEXT("espanyol"), TEXT("ESP") },
			// Germany
			{ TEXT("bayern munich"), TEXT("BAY") },
			{ TEXT("fc bayern"), TEXT("BAY") },
			{ TEXT("borussia dortmund"), TEXT("BVB") },
			{ TEXT("bayer 04 leverkusen"), TEXT("B04") },
			{ TEXT("bayer leverkusen"), TEXT("B04") },
			{ TEXT("rb leipzig"), TEXT("RBL") },
			{ TEXT("eintracht frankfurt"), TEXT("SGE") },
			{ TEXT("vfb stuttgart"), TEXT("VFB") },
			{ TEXT("borussia monchengladbach"), TEXT("BMG") },
			{ TEXT("borussia mönchengladbach"), TEXT("BMG") },
			{ TEXT("wolfsburg"), TEXT("WOB") },
			{ TEXT("sc freiburg"), TEXT("SCF") },
			{ TEXT("werder bremen"), TEXT("SVW") },
			{ TEXT("hoffenheim"), TEXT("TSG") },
			{ TEXT("mainz"), TEXT("M05") },
			{ TEXT("union berlin"), TEXT("FCU") },
			{ TEXT("augsburg"), TEXT("FCA") },
			{ TEXT("schalke"), TEXT("S04") },
			// Italy
			{ TEXT("inter milan"), TEXT("INT") },
			{ TEXT("inter"), TEXT("INT") },
			{ TEXT("internazionale"), TEXT("INT") },
			{ TEXT("ac milan"), TEXT("ACM") },
			{ TEXT("juventus"), TEXT("JUV") },
			{ TEXT("napoli"), TEXT("NAP") },
			{ TEXT("as roma"), TEXT("ROM") },
			{ TEXT("roma"), TEXT("ROM") },
			{ TEXT("lazio"), TEXT("LAZ") },
			{ TEXT("atalanta"), TEXT("ATA") },
			{ TEXT("fiorentina"), TEXT("FIO") },
			{ TEXT("bologna"), TEXT("BOL") },
			{ TEXT("torino"), TEXT("TOR") },
			{ TEXT("udinese"), TEXT("UDI") },
			{ TEXT("como"), TEXT("COM") },
			// France
			{ TEXT("paris saint-germain"), TEXT("PSG") },
			{ TEXT("paris saint germain"), TEXT("PSG") },
			{ TEXT("psg"), TEXT("PSG") },
			{ TEXT("olympique de marseille"), TEXT("OM") },
			{ TEXT("marseille"), TEXT("OM") },
			{ TEXT("olympique lyonnais"), TEXT("OL") },
			{ TEXT("lyon"), TEXT("OL") },
			{ TEXT("as monaco"), TEXT("ASM") },
			{ TEXT("monaco"), TEXT("ASM") },
			{ TEXT("lille"), TEXT("LIL") },
			{ TEXT("nice"), TEXT("NIC") },
			{ TEXT("lens"), TEXT("RCL") },
			{ TEXT("rennes"), TEXT("REN") },
			// Other Europe & China
			{ TEXT("1. fc koln"), TEXT("KOE") },
			{ TEXT("1. fc köln"), TEXT("KOE") },
			{ TEXT("fc koln"), TEXT("KOE") },
			{ TEXT("fc köln"), TEXT("KOE") },
			{ TEXT("hamburger sv"), TEXT("HSV") },
			{ TEXT("sv elversberg"), TEXT("ELV") },
			{ TEXT("mainz 05"), TEXT("M05") },
			{ TEXT("schalke 04"), TEXT("S04") },
			{ TEXT("benfica"), TEXT("SLB") },
			{ TEXT("porto"), TEXT("POR") },
			{ TEXT("sporting cp"), TEXT("SCP") },
			{ TEXT("ajax"), TEXT("AJA") },
			{ TEXT("psv"), TEXT("PSV") },
			{ TEXT("feyenoord"), TEXT("FEY") },
			{ TEXT("celtic"), TEXT("CEL") },
			{ TEXT("rangers"), TEXT("RAN") },
			{ TEXT("spark athletic fc"), TEXT("SPK") },
			{ TEXT("shanghai port"), TEXT("SHP") },
			{ TEXT("shanghai shenhua"), TEXT("SHS") },
			{ TEXT("beijing guoan"), TEXT("BJG") },
			{ TEXT("shandong taishan"), TEXT("SDT") },
			{ TEXT("chengdu rongcheng"), TEXT("CDR") },
		};

		FString Lower = NameEN.TrimStartAndEnd().ToLower();
		if (const FString* Found = ExactMap.Find(Lower))
		{
			return *Found;
		}
		for (const auto& KV : ExactMap)
		{
			if (!Lower.IsEmpty() && Lower.Contains(KV.Key))
			{
				return KV.Value;
			}
		}

		// Clean generic club prefixes/suffixes and extract 3 uppercase ASCII letters
		TArray<FString> RawWords;
		NameEN.ParseIntoArrayWS(RawWords);
		static const TSet<FString> SkipTokens = {
			TEXT("fc"), TEXT("cf"), TEXT("ac"), TEXT("sc"), TEXT("as"), TEXT("cd"), TEXT("ud"),
			TEXT("sv"), TEXT("vfb"), TEXT("vfl"), TEXT("tsg"), TEXT("ss"), TEXT("rc"), TEXT("us"),
			TEXT("fk"), TEXT("bk"), TEXT("sk"), TEXT("afc"), TEXT("ssc"), TEXT("rcd"), TEXT("sd"),
			TEXT("club"), TEXT("de"), TEXT("la"), TEXT("el"), TEXT("del"), TEXT("di"), TEXT("04"), TEXT("1899")
		};
		TArray<FString> Words;
		for (const FString& W : RawWords)
		{
			FString Clean;
			for (TCHAR C : W)
			{
				if ((C >= 'A' && C <= 'Z') || (C >= 'a' && C <= 'z') || (C >= '0' && C <= '9'))
				{
					Clean.AppendChar(FChar::ToUpper(C));
				}
			}
			if (Clean.IsEmpty()) continue;
			bool bAllDigits = true;
			for (TCHAR C : Clean) { if (!FChar::IsDigit(C)) { bAllDigits = false; break; } }
			if ((SkipTokens.Contains(Clean.ToLower()) || bAllDigits) && RawWords.Num() > 1) continue;
			Words.Add(Clean);
		}
		if (Words.Num() == 0 && RawWords.Num() > 0)
		{
			for (const FString& W : RawWords)
			{
				FString Clean;
				for (TCHAR C : W)
				{
					if ((C >= 'A' && C <= 'Z') || (C >= 'a' && C <= 'z')) Clean.AppendChar(FChar::ToUpper(C));
				}
				if (!Clean.IsEmpty()) Words.Add(Clean);
			}
		}

		if (Words.Num() >= 3)
		{
			return FString::Printf(TEXT("%c%c%c"), Words[0][0], Words[1][0], Words[2][0]);
		}
		if (Words.Num() == 2)
		{
			if (Words[0].Len() >= 2)
				return FString::Printf(TEXT("%c%c%c"), Words[0][0], Words[0][1], Words[1][0]);
			if (Words[1].Len() >= 2)
				return FString::Printf(TEXT("%c%c%c"), Words[0][0], Words[1][0], Words[1][1]);
			return Words[0] + Words[1];
		}
		if (Words.Num() == 1)
		{
			return Words[0].Left(3).ToUpper();
		}

		// Deterministic fallback for Chinese-only placeholder club names
		if (NameCN.Contains(TEXT("星火"))) return TEXT("SPK");
		if (NameCN.Contains(TEXT("皇马")) || NameCN.Contains(TEXT("皇家马德里"))) return TEXT("RMA");
		if (NameCN.Contains(TEXT("巴萨")) || NameCN.Contains(TEXT("巴塞罗那"))) return TEXT("BAR");
		if (NameCN.Contains(TEXT("曼联"))) return TEXT("MUN");
		if (NameCN.Contains(TEXT("曼城"))) return TEXT("MCI");
		if (NameCN.Contains(TEXT("利物浦"))) return TEXT("LIV");
		if (NameCN.Contains(TEXT("阿森纳"))) return TEXT("ARS");
		if (NameCN.Contains(TEXT("切尔西"))) return TEXT("CHE");
		if (NameCN.Contains(TEXT("热刺"))) return TEXT("TOT");
		if (NameCN.Contains(TEXT("拜仁"))) return TEXT("BAY");
		if (NameCN.Contains(TEXT("多特"))) return TEXT("BVB");
		if (NameCN.Contains(TEXT("尤文"))) return TEXT("JUV");
		if (NameCN.Contains(TEXT("国米")) || NameCN.Contains(TEXT("国际米兰"))) return TEXT("INT");
		if (NameCN.Contains(TEXT("米兰"))) return TEXT("ACM");
		if (NameCN.Contains(TEXT("巴黎"))) return TEXT("PSG");

		if (!TeamIdStr.IsEmpty())
		{
			return (TEXT("C") + TeamIdStr.Right(2)).ToUpper();
		}
		return TEXT("CLB");
	}

	/** Computes perceptual RGB distance squared in sRGB space for kit clash checks. */
	inline float ColorDistSq(const FLinearColor& A, const FLinearColor& B)
	{
		const float DR = A.R - B.R;
		const float DG = A.G - B.G;
		const float DB = A.B - B.B;
		return 2.0f * DR * DR + 4.0f * DG * DG + 3.0f * DB * DB;
	}

	/** Guarantees readable, non-clashing radar marker color for the away side. */
	inline FLinearColor PickContrastingAwayColor(const FLinearColor& HomePrimary, const FLinearColor& AwayPrimary, const FLinearColor& AwaySecondary)
	{
		if (ColorDistSq(HomePrimary, AwayPrimary) >= 0.42f) return AwayPrimary;
		if (ColorDistSq(HomePrimary, AwaySecondary) >= 0.42f) return AwaySecondary;
		const float Luma = 0.299f * HomePrimary.R + 0.587f * HomePrimary.G + 0.114f * HomePrimary.B;
		return (Luma > 0.5f) ? FLinearColor(0.10f, 0.18f, 0.56f, 1.f) : FLinearColor(0.95f, 0.96f, 0.99f, 1.f);
	}
}
