#include "Shared/Character/TownNpcPawn.h"

#include "GameFramework/CharacterMovementComponent.h"
#include "Net/UnrealNetwork.h"

ATownNpcPawn::ATownNpcPawn()
{
    AutoPossessAI = EAutoPossessAI::Disabled;
    AIControllerClass = nullptr;
    GetCharacterMovement()->bRunPhysicsWithNoController = true;
}


void ATownNpcPawn::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATownNpcPawn, PublicName);
	DOREPLIFETIME(ATownNpcPawn, DialogueMode);
	DOREPLIFETIME(ATownNpcPawn, bUnavailable);
	DOREPLIFETIME(ATownNpcPawn, TradingLine);
	DOREPLIFETIME(ATownNpcPawn, TradingUntil);
	DOREPLIFETIME(ATownNpcPawn, FoodUntil);
	DOREPLIFETIME(ATownNpcPawn, FoodIcon);
	DOREPLIFETIME(ATownNpcPawn, bPurchased);
}
