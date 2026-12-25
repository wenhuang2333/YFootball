#pragma once

#include "CoreMinimal.h"
#include "Data/FootballTypes.h"
#include "FootballWeather.generated.h"

/**
 * Seasonal calendar & weather system aligned with doc/季节性天气设计.txt.
 * Deliberately decoupled from 3D weather rendering (MatchdayAtmosphere).
 * Player/trait weather stat effects are exposed as a neutral reserved interface only.
 */
UENUM(BlueprintType)
enum class ESeasonType : uint8
{
	Spring = 0, // 2月–5月
	Summer = 1, // 6月–9月
	Autumn = 2, // 10月–11月
	Winter = 3  // 12月–1月
};

UENUM(BlueprintType)
enum class ESeasonWeather : uint8
{
	Sunny    = 0, // 晴
	Overcast = 1, // 阴
	Rain     = 2, // 雨
	Snow     = 3  // 雪
};

USTRUCT(BlueprintType)
struct FWeatherProbabilities
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) int32 SunnyPct = 40;
	UPROPERTY(BlueprintReadOnly) int32 OvercastPct = 20;
	UPROPERTY(BlueprintReadOnly) int32 RainPct = 20;
	UPROPERTY(BlueprintReadOnly) int32 SnowPct = 20;
};

USTRUCT(BlueprintType)
struct FCalendarDateInfo
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) int32 Year = 2026;
	UPROPERTY(BlueprintReadOnly) int32 Month = 9;         // 1..12
	UPROPERTY(BlueprintReadOnly) int32 Day = 1;           // 1..31
	UPROPERTY(BlueprintReadOnly) int32 DayOfSeason = 1;   // 1..365 (1 = Sep 1)
	UPROPERTY(BlueprintReadOnly) int32 Weekday = 0;       // 0=Mon .. 6=Sun
	UPROPERTY(BlueprintReadOnly) ESeasonType Season = ESeasonType::Summer;
	UPROPERTY(BlueprintReadOnly) ESeasonWeather Weather = ESeasonWeather::Sunny;
	UPROPERTY(BlueprintReadOnly) bool bIsMatchDay = false;
	UPROPERTY(BlueprintReadOnly) bool bIsToday = false;
	UPROPERTY(BlueprintReadOnly) int32 RoundNumber = 0;   // >0 if league fixture
	UPROPERTY(BlueprintReadOnly) int32 OpponentClubId = 0;
};

/** Reserved interface payload for future weather -> player stat/trait effects (currently neutral no-op) */
USTRUCT(BlueprintType)
struct FWeatherPlayerModifier
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) float SpeedMul = 1.0f;
	UPROPERTY(BlueprintReadOnly) float PassingMul = 1.0f;
	UPROPERTY(BlueprintReadOnly) float ShootingMul = 1.0f;
	UPROPERTY(BlueprintReadOnly) float StaminaDrainMul = 1.0f;
	UPROPERTY(BlueprintReadOnly) float GripMul = 1.0f;
	UPROPERTY(BlueprintReadOnly) int32 FlatOVRDelta = 0;
	UPROPERTY(BlueprintReadOnly) FString ActiveTraitNote;
};

/** Abstract provider slot for future weather gameplay effects; null = neutral modifiers */
class YFOOTBALL2027UNREAL_API IWeatherEffectProvider
{
public:
	virtual ~IWeatherEffectProvider() = default;
	virtual FWeatherPlayerModifier EvaluatePlayerModifier(const FFootballPlayerCard& Card, ESeasonWeather Weather, ESeasonType Season) const = 0;
};

DECLARE_MULTICAST_DELEGATE_ThreeParams(FYFOnWeatherChanged, ESeasonType /*Season*/, ESeasonWeather /*Weather*/, const FCalendarDateInfo& /*Date*/);

namespace YFWeather
{
	/** Exact doc/季节性天气设计.txt mapping: 2-5=春, 6-9=夏, 10-11=秋, 12-1=冬 */
	ESeasonType GetSeasonForMonth(int32 Month);
	FString SeasonToCN(ESeasonType Season);
	FString WeatherToCN(ESeasonWeather Weather);
	FString WeatherProbSummaryCN(ESeasonType Season);
	FWeatherProbabilities GetProbabilitiesForSeason(ESeasonType Season);

	/** Calendar conversion (Day 1 = Sep 1 of SeasonYear; 365 days/season) */
	int32 GetDaysInMonth(int32 Year, int32 Month);
	int32 GetWeekdayMon0(int32 Year, int32 Month, int32 Day); // 0=周一 .. 6=周日
	void DayOfSeasonToDate(int32 SeasonYear, int32 DayOfSeason, int32& OutYear, int32& OutMonth, int32& OutDay);
	int32 DateToDayOfSeason(int32 SeasonYear, int32 Year, int32 Month, int32 Day);
	void GetSeasonMonthByOrder(int32 SeasonYear, int32 Order0To11, int32& OutYear, int32& OutMonth);
	int32 GetMonthOrderInSeason(int32 SeasonYear, int32 Year, int32 Month);

	/** Random weather roll seeded by click timestamp (matches exact seasonal probability table) */
	ESeasonWeather RollDeterministicWeather(int32 SeasonYear, int32 DayOfSeason, int32 Month);
	ESeasonWeather RollWeatherFromTimestamp(int64 TimestampTicks, ESeasonType Season, int32 Salt = 0);
	ESeasonWeather RollRandomWeather(ESeasonType Season);

	/** Reserved weather -> player modifier hook (returns neutral 1.0/0 until a provider is registered) */
	void RegisterEffectProvider(TSharedPtr<IWeatherEffectProvider> Provider);
	FWeatherPlayerModifier ComputePlayerWeatherModifier(const FFootballPlayerCard& Card, ESeasonWeather Weather, ESeasonType Season);
}
