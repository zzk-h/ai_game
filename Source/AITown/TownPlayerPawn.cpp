#include "TownPlayerPawn.h"
#include "TownFarm.h"
#include "TownServer.h"
#include "TownGameState.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Net/UnrealNetwork.h"
#include "Camera/CameraComponent.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/SpringArmComponent.h"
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
		const FString Path = FString::Printf(TEXT("/Game/AITown/Art/Residents/%s/SkeletalMeshes/%s.%s"), *Name, *Name, *Name);
		ConstructorHelpers::FObjectFinder<USkeletalMesh> Asset(*Path);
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
	DOREPLIFETIME(ATownCharacter, LookIndex);
	DOREPLIFETIME(ATownCharacter, WorkEnd);
	DOREPLIFETIME(ATownCharacter, bFishing);
}

void ATownCharacter::ApplyLook()
{
	if (GetNetMode() == NM_DedicatedServer) return;
	UpdateClip();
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

void ATownCharacter::UpdateClip()
{
	if (GetNetMode()==NM_DedicatedServer) return;
	const auto& Looks = WorkEnd>0 ? WorkMeshes : ResidentMeshes;
	auto* Look = Looks.IsValidIndex(LookIndex) ? Looks[LookIndex].Get() : nullptr;
	if (!Look) Look = (LookIndex & 1) ? Traveler.Get() : Farmer.Get();
	if (Look!=GetMesh()->GetSkeletalMeshAsset())
	{
		GetMesh()->SetSkeletalMeshAsset(Look);
		UE_LOG(LogTemp, Display, TEXT("[Town] Look pawn=%s index=%d mesh=%s"), *GetName(), LookIndex, *GetNameSafe(Look));
	}
	auto* Clip = bFishing ? CastNet.Get() : Sow.Get();
	if (WorkEnd > 0 && Clip && GetMesh()->GetSkeletalMeshAsset())
	{
		auto* Rig = GetMesh()->GetSkeletalMeshAsset()->GetSkeleton();
		if (!Rig->IsCompatibleForRuntime(Clip->GetSkeleton())) Rig->AddCompatibleSkeleton(Clip->GetSkeleton());
		GetMesh()->PlayAnimation(Clip,!bFishing);
		const double Duration = bFishing ? TownFarm::CastSeconds : TownFarm::PlantSeconds;
		const auto* State = GetWorld()->GetGameState();
		const double Age = State ? FMath::Clamp(Duration+State->GetServerWorldTimeSeconds()-WorkEnd,0.,Duration) : 0.;
		const double Rate = bFishing ? Clip->GetPlayLength()/Duration : 1.;
		GetMesh()->SetPlayRate(Rate);
		GetMesh()->SetPosition(bFishing ? Age*Rate : FMath::Fmod(Age,double(Clip->GetPlayLength())),false);
		UE_LOG(LogTemp,Verbose,TEXT("[Work] look=%d clip=%s"),LookIndex,*Clip->GetName());
	}
	else
	{
		GetMesh()->PlayAnimation(bWalking ? Walk : Idle,true);
		GetMesh()->SetPlayRate(1.f);
	}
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

void ATownCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UE_LOG(LogTemp, Display, TEXT("[Town] PawnEnd pawn=%s reason=%s"), *GetName(), *UEnum::GetValueAsString(EndPlayReason));
	if (HasAuthority() && !Id().IsEmpty())
        if (auto* Runtime=FTownServerRuntime::From(GetWorld()))
        {
            Runtime->Production.Cancel(*this);
            Runtime->Characters.Unregister(*this);
        }
    Super::EndPlay(EndPlayReason);
}

// One timeline for both meshes, including observers joining mid-action. Only the render
// component lunges. Collision capsules remain at the positions checked by the server.
bool ATownCharacter::TickFight()
{
	const auto* GS=GetWorld()->GetGameState<ATownGameState>();
	if (!GS) return false;
	const auto& E=GS->Duel();
	const bool bAttacker=E.Attacker.Get()==this;
	const bool bFight=E.Attacker && E.Merchant && (bAttacker || E.Merchant.Get()==this);
	const double Now=GS->GetServerWorldTimeSeconds();
	const bool bFallen=!bFight && E.Fallen.Get()==this && Now<E.FallAt+1.45;
	auto* Body=GetMesh();
	if (!bFight && !bFallen)
	{
		if (FightClip!=INDEX_NONE)
		{
			Body->SetRelativeLocationAndRotation(FVector(0,0,-29),FRotator(0,-90,0));
			FightClip=INDEX_NONE;
			UpdateClip();
		}
		return false;
	}
	int32 Index=2;
	float Phase=FMath::Clamp(float(Now-E.FallAt)/.7f,0.f,1.f);
	float Reach=0;
	FVector Dir=GetActorForwardVector();
	// An autonomous pawn may keep the yaw from its last movement input.
	// Keep the visual facing of the final exchange when it falls.
	if (bFallen && FightClip!=INDEX_NONE)
		Dir=Body->GetComponentQuat().GetRightVector().GetSafeNormal2D();
	if (bFight)
	{
		const auto* Other=bAttacker?E.Merchant.Get():E.Attacker.Get();
		const FVector Gap=Other->GetActorLocation()-GetActorLocation();
		if (Gap.SizeSquared2D()>1) Dir=Gap.GetSafeNormal2D();
		const float Time=FMath::Clamp(float((Now-E.Start)/E.Rules.Duration),0.f,1.f);
		const float Cycle=FMath::Clamp((Time-.055f)*3.35f,0.f,2.999f);
		const bool Clash=Cycle>=2.f;
		const bool Punch=Clash || (Cycle<1.f)==bAttacker;
		const float Beat=FMath::Frac(Cycle);
		Index=Punch?(bAttacker?0:3):1;
		// Wrist extension peaks at 34% in TownPunch and 32% in TownCounter.
		Phase=FMath::Clamp((Beat-(Punch?(bAttacker?.08f:.10f):.38f))/(Punch?.90f:.61f),0.f,1.f);
		const float Pulse=FMath::SmoothStep(.09f,.38f,Beat)*(1-FMath::SmoothStep(.40f,.76f,Beat));
		const float Recoil=FMath::SmoothStep(.38f,.54f,Beat)*(1-FMath::SmoothStep(.54f,.91f,Beat));
		const float Step=FMath::Clamp(float(Gap.Size2D()-35),-35.f,120.f);
		Reach=Step*.5f*FMath::SmoothStep(0.f,.17f,Time)*(1-FMath::SmoothStep(.83f,1.f,Time))
			+(Punch?(Clash?2.5f:bAttacker?5.f:6.f)*Pulse:-5.f*Recoil);
	}
	if (FightClip!=Index)
	{
		FightClip=Index;
		if (WorkMeshes.IsValidIndex(LookIndex) && WorkMeshes[LookIndex]) Body->SetSkeletalMeshAsset(WorkMeshes[LookIndex]);
		auto* Clip=FightClips[Index].Get();
		if (Clip && Body->GetSkeletalMeshAsset())
		{
			auto* Rig=Body->GetSkeletalMeshAsset()->GetSkeleton();
			if (!Rig->IsCompatibleForRuntime(Clip->GetSkeleton())) Rig->AddCompatibleSkeleton(Clip->GetSkeleton());
			Body->PlayAnimation(Clip,false);
			Body->SetPlayRate(0.f);
		}
	}
	const FVector Local=GetActorRotation().UnrotateVector(Dir);
	Body->SetRelativeLocationAndRotation(FVector(0,0,-29)+Local*Reach,FRotator(0,Local.Rotation().Yaw-90,0));
	if (auto* Clip=FightClips[Index].Get()) Body->SetPosition(Phase*Clip->GetPlayLength(),false);
	return true;
}

void ATownCharacter::SetFighting(bool Value)
{
    bFighting=Value;
    RefreshMovement();
}

void ATownCharacter::RefreshMovement()
{
    if (!HasAuthority()) return;
    auto* Move=GetCharacterMovement();
    if (!CanMove()) { Move->StopMovementImmediately(); Move->DisableMovement(); }
    else if (Move->MovementMode==MOVE_None) Move->SetMovementMode(MOVE_Walking);
}
