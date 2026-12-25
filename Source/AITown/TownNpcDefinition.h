#pragma once

#include "CoreMinimal.h"

/**
 * Static server-side definition for one logical NPC. Not replicated as a table.
 * Clients derive presentation from the replicated NpcId / VisualKey on the actor.
 */
struct FTownNpcDefinition
{
	FName NpcId;
	FName ArchetypeId;
	FName VisualKey;
	int32 HomeSlot = 0;
	FVector SpawnLocation = FVector::ZeroVector;
	float SpawnYaw = 0.0f;
	int64 SpawnAtGameSeconds = 0;
	int64 DespawnAtGameSeconds = 0;
};
