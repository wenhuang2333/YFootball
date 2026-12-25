#pragma once
#include "CoreMinimal.h"

#if WITH_EDITOR
// For -game audits only. The normal screenshot path remains available.
namespace BernabeuCapture
{
    void Request(const FString& Name);
}
#endif
