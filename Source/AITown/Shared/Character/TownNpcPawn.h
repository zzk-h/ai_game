#pragma once

#include "Shared/Character/TownCharacter.h"
#include "TownNpcPawn.generated.h"

UCLASS()
class AITOWN_API ATownNpcPawn : public ATownCharacter
{
	GENERATED_BODY()

public:
	ATownNpcPawn();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	UPROPERTY(Replicated) FString PublicName;
	UPROPERTY(Replicated) bool bUnavailable = false;
	UPROPERTY(Replicated) FString TradingLine;
	UPROPERTY(Replicated) double TradingUntil = 0;
	UPROPERTY(Replicated) double FoodUntil = 0;
	UPROPERTY(Replicated) uint8 FoodIcon = 0;
	UPROPERTY(Replicated) bool bPurchased = false;
};
