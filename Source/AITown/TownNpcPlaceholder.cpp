#include "TownNpcPlaceholder.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "UObject/ConstructorHelpers.h"

ANpcPlaceholderVillager::ANpcPlaceholderVillager()
{
	USkeletalMeshComponent* Figure = GetMesh();
	Figure->SetRelativeLocation(FVector(0.0, 0.0, -29.0));
	Figure->SetRelativeRotation(FRotator(0.0, -90.0, 0.0));
	Figure->SetRelativeScale3D(FVector(0.26));
	Figure->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Figure->SetCanEverAffectNavigation(false);
	Figure->SetAnimationMode(EAnimationMode::AnimationSingleNode);

	static ConstructorHelpers::FObjectFinder<USkeletalMesh> Farmer(
		TEXT("/Game/AITown/Art/KayKit/Adventurers/TownFarmer/SkeletalMeshes/TownFarmer.TownFarmer"));
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> Traveler(
		TEXT("/Game/AITown/Art/KayKit/Adventurers/TownTraveler/SkeletalMeshes/TownTraveler.TownTraveler"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> Idle(
		TEXT("/Game/AITown/Art/KayKit/Adventurers/TownFarmer/SkeletalMeshes/TownFarmer_Anim.TownFarmer_Anim"));
	FarmerMesh = Farmer.Object;
	TravelerMesh = Traveler.Object;
	IdleClip = Idle.Object;
}

void ANpcPlaceholderVillager::RefreshClientPresentation()
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	const FTownNpcReplicatedState& S = GetReplicatedState();
	if (S.NpcId.IsNone())
	{
		return;
	}
	USkeletalMeshComponent* Figure = GetMesh();
	const bool bTraveler = S.VisualKey == FName(TEXT("Traveler"));
	Figure->SetSkeletalMeshAsset(bTraveler ? TravelerMesh.Get() : FarmerMesh.Get());
	if (IdleClip)
	{
		Figure->PlayAnimation(IdleClip.Get(), true);
	}
}
