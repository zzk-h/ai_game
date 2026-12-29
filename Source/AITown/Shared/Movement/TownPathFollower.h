#pragma once

#include "CoreMinimal.h"

class APawn;
class UTownWalkMap;

enum class ETownPathStep : uint8 { Walking, Arrived, Stalled };

// Local planning state. Only the owning client (player) or authority (NPC) advances it.
struct FTownPathFollower
{
	TArray<FVector> Route;
	FVector LastPoint = FVector::ZeroVector;
	float Stalled = 0;

	void Begin(FVector Start, TArray<FVector> Points);
	void Reset();
	ETownPathStep Advance(APawn& Pawn, float DeltaSeconds);
};

namespace TownDestination
{
	// The shop stair lies inside the collision proxy. Try street points in interaction range.
	TArray<FVector> Shop(const UTownWalkMap& Grid);
}
