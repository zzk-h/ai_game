#include "Shared/Character/TownNpcPawn.h"
#include "Shared/Character/TownCharacter.h"
#include "Shared/World/TownFarm.h"
#include "Server/Core/TownServer.h"
#include "Shared/Network/TownGameState.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Net/UnrealNetwork.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "UObject/ConstructorHelpers.h"

ATownCharacter::ATownCharacter()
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
	static ConstructorHelpers::FObjectFinder<UAnimSequence> SowClip(
		TEXT("/Game/AITown/Art/Residents/TownSow/SkeletalMeshes/TownSow_Anim.TownSow_Anim"));
	Sow = SowClip.Object;
	static ConstructorHelpers::FObjectFinder<UAnimSequence> CastClip(
		TEXT("/Game/AITown/Art/Fishing/TownCastNet/SkeletalMeshes/TownCastNet_Anim.TownCastNet_Anim"));
	CastNet = CastClip.Object;
	for (const TCHAR* Action : {TEXT("TownPunch"),TEXT("TownHit"),TEXT("TownFall"),TEXT("TownCounter")})
	{
		const FString AssetPath=FString::Printf(TEXT("/Game/AITown/Art/Raid/%s/SkeletalMeshes/%s_Anim.%s_Anim"),Action,Action,Action);
		ConstructorHelpers::FObjectFinder<UAnimSequence> Motion(*AssetPath);
		FightClips.Add(Motion.Object);
	}
	for (const TCHAR* LookName : { TEXT("Farmer"), TEXT("Fisher"), TEXT("Merchant"), TEXT("Officer"), TEXT("Bandit") })
	{
		const FString Name = FString(TEXT("Villager")) + LookName;
		const FString MeshPath = FString::Printf(TEXT("/Game/AITown/Art/Residents/%s/SkeletalMeshes/%s.%s"), *Name, *Name, *Name);
		ConstructorHelpers::FObjectFinder<USkeletalMesh> Asset(*MeshPath);
		ResidentMeshes.Add(Asset.Object);
		if (Name==TEXT("VillagerFarmer") || Name==TEXT("VillagerMerchant"))
		{
			const FString FreeHands = FString(TEXT("Hands")) + LookName;
			const FString HandsPath = FString::Printf(TEXT("/Game/AITown/Art/Fishing/%s/SkeletalMeshes/%s.%s"),
				*FreeHands,*FreeHands,*FreeHands);
			ConstructorHelpers::FObjectFinder<USkeletalMesh> Hands(*HandsPath);
			WorkMeshes.Add(Hands.Object);
		}
		else WorkMeshes.Add(Asset.Object);
	}
}

void ATownCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATownCharacter, PublicId);
	DOREPLIFETIME(ATownCharacter, PublicHunger);
	DOREPLIFETIME(ATownCharacter, LookIndex);
	DOREPLIFETIME(ATownCharacter, WorkEnd);
	DOREPLIFETIME(ATownCharacter, bFishing);
}

void ATownCharacter::SetWork(double Until, FVector Target, bool bCast)
{
	if (!HasAuthority()) return;
	WorkEnd = Until;
	bFishing = bCast;
	if (Until > 0)
	{
		GetCharacterMovement()->StopMovementImmediately();
		GetCharacterMovement()->DisableMovement();
		const FVector Direction = (Target-GetActorLocation()).GetSafeNormal2D();
		if (!Direction.IsNearlyZero()) SetActorRotation(Direction.Rotation());
	}
	else RefreshMovement();
	UpdateClip();
	ForceNetUpdate();
}

void ATownCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (GetNetMode()!=NM_DedicatedServer && TickFight()) return;
	const bool bMoving = GetVelocity().SizeSquared2D() > 4;
	if (bWalking == bMoving) return;
	bWalking = bMoving;
	if (!WorkEnd) UpdateClip();
	UE_LOG(LogTemp, Display, TEXT("[Town] Motion pawn=%s local=%d moving=%d pos=%s"), *GetName(),
		IsLocallyControlled(), bMoving, *GetActorLocation().ToString());
}

void ATownCharacter::SetProfessionLook(uint8 Profession)
{
	if (!HasAuthority() || !ResidentMeshes.IsValidIndex(Profession)) return;
	LookIndex = FParse::Param(FCommandLine::Get(), TEXT("TownLegacyLook")) ? 5 + (Profession % 2) : Profession;
	ApplyLook();
	ForceNetUpdate();
}

void ATownCharacter::BeginPlay()
{
	Super::BeginPlay();
	ApplyLook();
	UE_LOG(LogTemp, Display, TEXT("[Town] PawnBegin mode=%s pawn=%s authority=%d look=%d pos=%s gameState=%s"),
		*ToString(GetNetMode()), *GetName(), HasAuthority(), LookIndex, *GetActorLocation().ToString(),
		*GetNameSafe(GetWorld()->GetGameState()));
}

void ATownCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UE_LOG(LogTemp, Display, TEXT("[Town] PawnEnd pawn=%s reason=%s"), *GetName(), *UEnum::GetValueAsString(EndPlayReason));
	if (HasAuthority() && Id() != 0)
        if (auto* Runtime=FTownServerRuntime::From(GetWorld()))
        {
            Runtime->Production.Cancel(*this);
            Runtime->Characters.Unregister(*this);
        }
    Super::EndPlay(EndPlayReason);
}

void ATownCharacter::SetFighting(bool Value)
{
    bFighting=Value;
    RefreshMovement();
}

void ATownCharacter::RefreshMovement()
{
    if (!HasAuthority()) return;
    if (auto* Resident=Cast<ATownNpcPawn>(this)) { Resident->PublicName=Nickname; Resident->bUnavailable=IsDead(); }
    if (bNPC && PublicHunger!=Profile.Meals.Missed) { PublicHunger=uint8(Profile.Meals.Missed); ForceNetUpdate(); }
    auto* Move=GetCharacterMovement();
    if (!CanMove()) { Move->StopMovementImmediately(); Move->DisableMovement(); }
    else if (Move->MovementMode==MOVE_None) Move->SetMovementMode(MOVE_Walking);
}

int32 ATownCharacter::GetEffectivePower() const
{
	if (auto* S=FTownServerRuntime::From(GetWorld()))
		return Profile.Meals.Effective(Profile.Power,1,S->Survival.MealRules,S->Calendar.Clock.Now().TotalMinutes);
	return Profile.Power;
}

int32 ATownCharacter::GetEffectiveSkill() const
{
	if (auto* S=FTownServerRuntime::From(GetWorld()))
		return Profile.Meals.Effective(Profile.Skill,2,S->Survival.MealRules,S->Calendar.Clock.Now().TotalMinutes);
	return Profile.Skill;
}
