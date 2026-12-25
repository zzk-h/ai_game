#pragma once

#include "CoreMinimal.h"
#include "TownNpcDefinition.h"

/**
 * Loads immutable NPC profiles from Content/AITown/Data/NpcProfiles.json.
 * Offsets in the file are relative to the configured server day start.
 */
class FTownNpcCatalog
{
public:
	static bool LoadFromContent(int64 StartGameSeconds, TArray<FTownNpcDefinition>& OutDefinitions, FString& OutError);
	static FString GetContentPath();
};
