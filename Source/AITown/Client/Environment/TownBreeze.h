#pragma once

#include "CoreMinimal.h"

// One per local viewport. No replicated state and no changes to the collision map.
class FTownBreeze
{
public:
	void Initialize(UWorld& World);
	void Tick(class APlayerController& PC, float Delta);
	void TouchWater(FVector Point);

private:
	struct FMark
	{
		FVector Point = FVector::ZeroVector;
		float Age = 10.f;
		float Strength = 0.f;
	};
	TWeakObjectPtr<class UMaterialParameterCollectionInstance> Field;
	TArray<FBox> Water;
	TArray<TWeakObjectPtr<class APawn>> Pawns;
	float Refresh = 0;
	FMark Steps[6], Waves[4];
	int32 NextStep = 0, NextWave = 0;
	float Elapsed = 0, SinceWave = 0;
	bool NearestWater(FVector Point, float Radius, FVector& Hit) const;
};
