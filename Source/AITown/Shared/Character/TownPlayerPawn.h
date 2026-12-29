#pragma once

#include "Shared/Character/TownCharacter.h"
#include "TownPlayerPawn.generated.h"

UCLASS()
class AITOWN_API ATownPlayerPawn : public ATownCharacter
{
	GENERATED_BODY()

public:
	ATownPlayerPawn();
	virtual void BecomeViewTarget(APlayerController* PC) override;
};
