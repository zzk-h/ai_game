#pragma once

#include "CoreMinimal.h"

struct FTownServerRuntime;

struct FTownModule
{
	explicit FTownModule(FTownServerRuntime& Owner) : R(Owner) {}
	FTownServerRuntime& R;
};
