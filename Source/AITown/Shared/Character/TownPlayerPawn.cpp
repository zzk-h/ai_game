#include "Shared/Character/TownPlayerPawn.h"
#include "GameFramework/SpringArmComponent.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"

ATownPlayerPawn::ATownPlayerPawn()
{
	// The boom follows the feet in world space. Turning the pawn never orbits the camera.
	USpringArmComponent* Boom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	Boom->SetupAttachment(RootComponent);
	Boom->SetUsingAbsoluteRotation(true);
	Boom->SetRelativeRotation(FRotator(-41, -126, 0));
	Boom->TargetOffset = FVector(0, 0, 1);
	Boom->TargetArmLength = 1120;
	Boom->bUsePawnControlRotation = false;
	Boom->bDoCollisionTest = false;

	UCameraComponent* Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	Camera->SetupAttachment(Boom, USpringArmComponent::SocketName);
	Camera->bUsePawnControlRotation = false;
	Camera->SetFieldOfView(33);
}

void ATownPlayerPawn::BecomeViewTarget(APlayerController* PC)
{
	Super::BecomeViewTarget(PC);
	if (PC && PC->IsLocalController())
	{
		UE_LOG(LogTemp, Display, TEXT("[Town] LocalView mode=%s pc=%s target=%s controlled=%d playerState=%s gameState=%s"),
			*ToString(GetNetMode()), *GetNameSafe(PC), *GetName(), PC->GetPawn() == this,
			*GetNameSafe(PC->GetPlayerState<APlayerState>()), *GetNameSafe(GetWorld()->GetGameState()));
	}
}
