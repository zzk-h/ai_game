#pragma once

#include "CoreMinimal.h"

struct FTownServerRuntime;
class ATownNpcPawn;

namespace TownGM
{
	// Called only after checking GM permissions and parsing the command.
	FString ReplyToQuote(FTownServerRuntime& Server,ATownNpcPawn& NPC,int32 Count,int32 Ask,int64 Token);
}
