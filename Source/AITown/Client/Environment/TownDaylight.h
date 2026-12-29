#pragma once
#include "CoreMinimal.h"

// Local rendering only. The authoritative minute is always read from GameState.
class FTownDaylight
{
public:
	explicit FTownDaylight(UWorld& World);
	void Tick(UWorld& World, float DeltaSeconds);

private:
	TWeakObjectPtr<class UDirectionalLightComponent> Sun;
	TWeakObjectPtr<class USkyLightComponent> Sky;
	TWeakObjectPtr<class APostProcessVolume> Grade;
	float Elapsed = 0;
	float Blend = 1;
	int64 LastMinute = -1;
};
