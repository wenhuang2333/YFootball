#include "Data/FootballWeather.h"

namespace YFWeather
{
	namespace
	{
		TSharedPtr<IWeatherEffectProvider> GEffectProvider;

		static const int32 SeasonMonthDays[12] = { 30, 31, 30, 31, 31, 28, 31, 30, 31, 30, 31, 31 }; // Sep..Aug
		static const int32 SeasonMonthNums[12] = { 9, 10, 11, 12, 1, 2, 3, 4, 5, 6, 7, 8 };

		uint32 HashDay(int32 SeasonYear, int32 DayOfSeason)
		{
			uint32 H = (uint32)(SeasonYear * 73856093) ^ (uint32)(DayOfSeason * 19349663) ^ 0x9E3779B9u;
			H ^= H >> 16;
			H *= 0x7FEB352Du;
			H ^= H >> 15;
			H *= 0x846CA68Bu;
			H ^= H >> 16;
			return H;
		}
	}

	ESeasonType GetSeasonForMonth(int32 Month)
	{
		if (Month >= 2 && Month <= 5) return ESeasonType::Spring;
		if (Month >= 6 && Month <= 9) return ESeasonType::Summer;
		if (Month == 10 || Month == 11) return ESeasonType::Autumn;
		return ESeasonType::Winter; // 12, 1
	}

	FString SeasonToCN(ESeasonType Season)
	{
		switch (Season)
		{
		case ESeasonType::Spring: return TEXT("春季");
		case ESeasonType::Summer: return TEXT("夏季");
		case ESeasonType::Autumn: return TEXT("秋季");
		case ESeasonType::Winter: return TEXT("冬季");
		default: return TEXT("夏季");
		}
	}

	FString WeatherToCN(ESeasonWeather Weather)
	{
		switch (Weather)
		{
		case ESeasonWeather::Sunny:    return TEXT("晴");
		case ESeasonWeather::Overcast: return TEXT("阴");
		case ESeasonWeather::Rain:     return TEXT("雨");
		case ESeasonWeather::Snow:     return TEXT("雪");
		default: return TEXT("晴");
		}
	}

	FWeatherProbabilities GetProbabilitiesForSeason(ESeasonType Season)
	{
		FWeatherProbabilities P;
		switch (Season)
		{
		case ESeasonType::Spring: P.SunnyPct = 40; P.OvercastPct = 20; P.RainPct = 20; P.SnowPct = 20; break;
		case ESeasonType::Summer: P.SunnyPct = 60; P.OvercastPct = 10; P.RainPct = 30; P.SnowPct = 0;  break;
		case ESeasonType::Autumn: P.SunnyPct = 50; P.OvercastPct = 10; P.RainPct = 20; P.SnowPct = 20; break;
		case ESeasonType::Winter: P.SunnyPct = 30; P.OvercastPct = 30; P.RainPct = 10; P.SnowPct = 30; break;
		}
		return P;
	}

	FString WeatherProbSummaryCN(ESeasonType Season)
	{
		const FWeatherProbabilities P = GetProbabilitiesForSeason(Season);
		return FString::Printf(TEXT("晴%d%% · 阴%d%% · 雨%d%% · 雪%d%%"), P.SunnyPct, P.OvercastPct, P.RainPct, P.SnowPct);
	}

	int32 GetDaysInMonth(int32 /*Year*/, int32 Month)
	{
		static const int32 Days[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
		return Days[FMath::Clamp(Month, 1, 12) - 1];
	}

	int32 GetWeekdayMon0(int32 Year, int32 Month, int32 Day)
	{
		// Sakamoto algorithm -> 0=Sun..6=Sat, convert to 0=Mon..6=Sun
		static const int32 T[12] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
		int32 Y = Year;
		if (Month < 3) Y -= 1;
		const int32 Sun0 = (Y + Y / 4 - Y / 100 + Y / 400 + T[FMath::Clamp(Month, 1, 12) - 1] + Day) % 7;
		return (Sun0 + 6) % 7;
	}

	void DayOfSeasonToDate(int32 SeasonYear, int32 DayOfSeason, int32& OutYear, int32& OutMonth, int32& OutDay)
	{
		int32 Rem = FMath::Clamp(DayOfSeason, 1, 365) - 1;
		int32 MIdx = 0;
		while (MIdx < 11 && Rem >= SeasonMonthDays[MIdx])
		{
			Rem -= SeasonMonthDays[MIdx];
			++MIdx;
		}
		OutYear = (MIdx <= 3) ? SeasonYear : (SeasonYear + 1);
		OutMonth = SeasonMonthNums[MIdx];
		OutDay = Rem + 1;
	}

	int32 DateToDayOfSeason(int32 SeasonYear, int32 Year, int32 Month, int32 Day)
	{
		int32 Acc = 0;
		for (int32 i = 0; i < 12; ++i)
		{
			const int32 ExpectedY = (i <= 3) ? SeasonYear : (SeasonYear + 1);
			if (SeasonMonthNums[i] == Month && ExpectedY == Year)
			{
				return FMath::Clamp(Acc + Day, 1, 365);
			}
			Acc += SeasonMonthDays[i];
		}
		return 1;
	}

	void GetSeasonMonthByOrder(int32 SeasonYear, int32 Order0To11, int32& OutYear, int32& OutMonth)
	{
		const int32 Idx = FMath::Clamp(Order0To11, 0, 11);
		OutYear = (Idx <= 3) ? SeasonYear : (SeasonYear + 1);
		OutMonth = SeasonMonthNums[Idx];
	}

	int32 GetMonthOrderInSeason(int32 SeasonYear, int32 Year, int32 Month)
	{
		for (int32 i = 0; i < 12; ++i)
		{
			const int32 ExpectedY = (i <= 3) ? SeasonYear : (SeasonYear + 1);
			if (SeasonMonthNums[i] == Month && ExpectedY == Year) return i;
		}
		return 0;
	}

	static ESeasonWeather PickByPercent(int32 Roll0To99, ESeasonType Season)
	{
		const FWeatherProbabilities P = GetProbabilitiesForSeason(Season);
		if (Roll0To99 < P.SunnyPct) return ESeasonWeather::Sunny;
		if (Roll0To99 < P.SunnyPct + P.OvercastPct) return ESeasonWeather::Overcast;
		if (Roll0To99 < P.SunnyPct + P.OvercastPct + P.RainPct) return ESeasonWeather::Rain;
		return (P.SnowPct > 0) ? ESeasonWeather::Snow : ESeasonWeather::Rain;
	}

	ESeasonWeather RollDeterministicWeather(int32 SeasonYear, int32 DayOfSeason, int32 Month)
	{
		const int32 Roll = (int32)(HashDay(SeasonYear, DayOfSeason) % 100u);
		return PickByPercent(Roll, GetSeasonForMonth(Month));
	}

	ESeasonWeather RollWeatherFromTimestamp(int64 TimestampTicks, ESeasonType Season, int32 Salt)
	{
		// Mix wall-clock click timestamp + CPU cycles + salt via SplitMix64 avalanche
		uint64 Z = (uint64)TimestampTicks ^ ((uint64)FPlatformTime::Cycles64() << 13) ^ ((uint64)(uint32)Salt * 0x9E3779B97F4A7C15ULL);
		Z += 0x9E3779B97F4A7C15ULL;
		Z = (Z ^ (Z >> 30)) * 0xBF58476D1CE4E5B9ULL;
		Z = (Z ^ (Z >> 27)) * 0x94D049BB133111EBULL;
		Z = Z ^ (Z >> 31);
		return PickByPercent((int32)(Z % 100ULL), Season);
	}

	ESeasonWeather RollRandomWeather(ESeasonType Season)
	{
		return PickByPercent(FMath::RandRange(0, 99), Season);
	}

	void RegisterEffectProvider(TSharedPtr<IWeatherEffectProvider> Provider)
	{
		GEffectProvider = MoveTemp(Provider);
	}

	FWeatherPlayerModifier ComputePlayerWeatherModifier(const FFootballPlayerCard& Card, ESeasonWeather Weather, ESeasonType Season)
	{
		if (GEffectProvider.IsValid())
		{
			return GEffectProvider->EvaluatePlayerModifier(Card, Weather, Season);
		}
		// Reserved neutral no-op per doc/季节性天气设计.txt
		return FWeatherPlayerModifier();
	}
}
