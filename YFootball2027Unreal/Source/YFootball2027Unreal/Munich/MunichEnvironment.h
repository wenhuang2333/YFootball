// Local, scene-only layers. All distances are in Unreal centimetres.
#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MunichEnvironment.generated.h"

UENUM(BlueprintType)
enum class EMunichTime : uint8 { Morning, Noon, Afternoon, Dusk, Night };

UENUM(BlueprintType)
enum class EMunichWeather : uint8 { Clear, Overcast, Wind, Rain, Snow };

UENUM(BlueprintType)
enum class EMunichCue : uint8 { None, Opening, Goal, Trophy };

struct FMunichFrame
{
    EMunichTime Period = EMunichTime::Noon;
    EMunichWeather Weather = EMunichWeather::Clear;
    EMunichCue Cue = EMunichCue::None;
    double Seconds = 0.;       // Scene clock, seconds. Can seek in editor.
    double CueSeconds = -1.;   // Elapsed since most recent Play, negative when idle.
    int32 CueSerial = 0;
    float DeltaSeconds = 0.f;
    float Darkness = 0.f;      // 0..1 daylight to night
    float Crowd = 1.f;         // 0..1 density
    float Attendance = .88f;
    float Traffic = 1.f;       // 0..1 density
    bool bDeparting = false;
    bool bReset = false;       // first sample or explicit seek
    FVector Wind = FVector::ZeroVector; // world cm/s
    FVector Eye = FVector::ZeroVector;  // advisory culling only
    bool bHasEye = false;
};

UCLASS(Abstract)
class YFOOTBALL2027UNREAL_API AMunichLayer : public AActor
{
    GENERATED_BODY()
public:
    AMunichLayer();
    virtual void ApplyFrame(const FMunichFrame& Frame) {}
};
