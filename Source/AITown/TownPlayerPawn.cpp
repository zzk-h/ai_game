#include "TownPlayerPawn.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Net/UnrealNetwork.h"
#include "Camera/CameraComponent.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/SpringArmComponent.h"
#include "UObject/ConstructorHelpers.h"

ATownPlayerPawn::ATownPlayerPawn()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicateMovement(true);
	bUseControllerRotationYaw = false;
	GetCapsuleComponent()->InitCapsuleSize(12, 29);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bOrientRotationToMovement = true;
	Move->RotationRate.Yaw = 620;
	Move->MaxWalkSpeed = 128;
	Move->MaxStepHeight = 4;
	Move->BrakingDecelerationWalking = 2400;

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

	USkeletalMeshComponent* Figure = GetMesh();
	Figure->SetRelativeLocation(FVector(0, 0, -29));
	Figure->SetRelativeRotation(FRotator(0, -90, 0));
	Figure->SetRelativeScale3D(FVector(0.26));
	Figure->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Figure->SetCanEverAffectNavigation(false);
	Figure->SetAnimationMode(EAnimationMode::AnimationSingleNode);

	static ConstructorHelpers::FObjectFinder<USkeletalMesh> BaseMesh(
		TEXT("/Game/AITown/Art/KayKit/Adventurers/TownFarmer/SkeletalMeshes/TownFarmer.TownFarmer"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> IdleClip(
		TEXT("/Game/AITown/Art/KayKit/Adventurers/TownFarmer/SkeletalMeshes/TownFarmer_Anim.TownFarmer_Anim"));
	Figure->SetSkeletalMeshAsset(BaseMesh.Object);
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> CapeMesh(
		TEXT("/Game/AITown/Art/KayKit/Adventurers/TownTraveler/SkeletalMeshes/TownTraveler.TownTraveler"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> WalkClip(
		TEXT("/Game/AITown/Art/KayKit/Adventurers/TownTraveler/SkeletalMeshes/TownTraveler_Anim.TownTraveler_Anim"));
	Farmer = BaseMesh.Object;
	Traveler = CapeMesh.Object;
	Walk = WalkClip.Object;
	Idle = IdleClip.Object;
}

void ATownPlayerPawn::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATownPlayerPawn, bCape);
}

void ATownPlayerPawn::ApplyLook()
{
	if (GetNetMode() == NM_DedicatedServer) return;
	GetMesh()->SetSkeletalMeshAsset(bCape ? Traveler : Farmer);
	GetMesh()->PlayAnimation(bWalking ? Walk : Idle, true);
}

void ATownPlayerPawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const bool bMoving = GetVelocity().SizeSquared2D() > 4;
	if (bWalking == bMoving) return;
	bWalking = bMoving;
	if (GetNetMode() != NM_DedicatedServer) GetMesh()->PlayAnimation(bMoving ? Walk : Idle, true);
	UE_LOG(LogTemp, Display, TEXT("[Town] Motion pawn=%s local=%d moving=%d pos=%s"), *GetName(),
		IsLocallyControlled(), bMoving, *GetActorLocation().ToString());
}

void ATownPlayerPawn::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority()) bCape = FMath::RandBool();
	ApplyLook();
	UE_LOG(LogTemp, Display, TEXT("[Town] PawnBegin mode=%s pawn=%s authority=%d cape=%d pos=%s gameState=%s"),
		*ToString(GetNetMode()), *GetName(), HasAuthority(), bCape, *GetActorLocation().ToString(),
		*GetNameSafe(GetWorld()->GetGameState()));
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

void ATownPlayerPawn::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UE_LOG(LogTemp, Display, TEXT("[Town] PawnEnd pawn=%s reason=%s"), *GetName(), *UEnum::GetValueAsString(EndPlayReason));
	Super::EndPlay(EndPlayReason);
}
