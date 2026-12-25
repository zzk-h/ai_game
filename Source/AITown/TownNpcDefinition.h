#pragma once

#include "CoreMinimal.h"

/**
 * Static server-side definition for one logical NPC. Not replicated as a table.
 * Clients derive presentation from the replicated NpcId / VisualKey on the actor.
 */
struct FTownNpcDefinition
{
	FName NpcId;
	FString DisplayName;
	FName ArchetypeId;
	FName VisualKey;
	int32 HomeSlot = 0;
	FVector SpawnLocation = FVector::ZeroVector;
	float SpawnYaw = 0.0f;
	int64 SpawnAtGameSeconds = 0;
	int64 DespawnAtGameSeconds = 0;

	// First behavior slice (H01): optional server-authoritative work trip.
	FName WorkplaceId;
	FVector WorkplaceLocation = FVector::ZeroVector;
	int64 DepartToWorkAtGameSeconds = -1;
	int64 LeaveWorkAtGameSeconds = -1;
	float WalkSpeedCmPerSecond = 0.0f;

	bool HasWorkTrip() const
	{
		return !WorkplaceId.IsNone() && DepartToWorkAtGameSeconds >= 0 && WalkSpeedCmPerSecond > 0.0f;
	}

	bool HasReturnTrip() const
	{
		return HasWorkTrip() && LeaveWorkAtGameSeconds > DepartToWorkAtGameSeconds;
	}
};
