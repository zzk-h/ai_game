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
	DOREPLIFETIME(ATownPlayerPawn, WorkState);
}

void ATownPlayerPawn::ApplyLook()
{
	if (GetNetMode() == NM_DedicatedServer) return;
	GetMesh()->SetSkeletalMeshAsset(bCape ? Traveler : Farmer);
	GetMesh()->PlayAnimation(bWalking ? Walk : Idle, true);
}

void ATownPlayerPawn::AuthoritySetWorkState(ETownPlayerWorkState NewState)
{
	if (!HasAuthority() || WorkState == NewState) return;
	WorkState = NewState;
	WorkAnimTime = 0.0f;
	OnRep_WorkState();
	UE_LOG(LogTemp, Display, TEXT("[Town][Work][Pawn] pawn=%s state=%s"), *GetName(), *UEnum::GetValueAsString(WorkState));
}

void ATownPlayerPawn::OnRep_WorkState()
{
	WorkAnimTime = 0.0f;
	bWorkPoseActive = false;
	ApplyLook();
	UE_LOG(LogTemp, Display, TEXT("[Town][Work][Pose] pawn=%s local=%d replicatedState=%s"), *GetName(), IsLocallyControlled() ? 1 : 0, *UEnum::GetValueAsString(WorkState));
}

void ATownPlayerPawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (GetNetMode() != NM_DedicatedServer)
	{
		if (WorkState == ETownPlayerWorkState::Idle)
		{
			if (bWorkPoseActive)
			{
				GetMesh()->SetRelativeLocation(FVector(0, 0, -29));
				GetMesh()->SetRelativeRotation(FRotator(0, -90, 0));
				bWorkPoseActive = false;
				GetMesh()->PlayAnimation(Idle, true);
			}
		}
		else
		{
			WorkAnimTime += DeltaSeconds;
			const float T = WorkAnimTime;
			if (!bWorkPoseActive)
			{
				bWorkPoseActive = true;
				bWalking = false;
				GetMesh()->PlayAnimation(Idle, true);
			}
			if (WorkState == ETownPlayerWorkState::Planting)
			{
				// Bent-over hoeing/sowing pump, visibly different from the upright fishing pull.
				GetMesh()->SetRelativeRotation(FRotator(-27.0f + 10.0f * FMath::Sin(T * 8.0f), -90.0f + 12.0f * FMath::Sin(T * 4.0f), 0.0f));
				GetMesh()->SetRelativeLocation(FVector(0, 0, -31.0f + 2.5f * FMath::Sin(T * 8.0f)));
			}
			else
			{
				// Side-to-side rod-hauling sway with a forward lean and slower cadence.
				GetMesh()->SetRelativeRotation(FRotator(12.0f + 10.0f * FMath::Sin(T * 5.0f), -90.0f + 24.0f * FMath::Sin(T * 3.2f), 0.0f));
				GetMesh()->SetRelativeLocation(FVector(0, 0, -29.0f + 3.5f * FMath::Cos(T * 6.4f)));
			}
		}
	}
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
