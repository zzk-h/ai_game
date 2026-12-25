#include "TownNpcPlaceholder.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	const FName FarmerHeroId(TEXT("H01"));
	const FLinearColor FarmerWarmTint(1.0f, 0.80f, 0.51f, 1.0f);
	const FLinearColor StrawBrimColor(0.72f, 0.46f, 0.16f, 1.0f);
	const FLinearColor StrawCrownColor(0.50f, 0.30f, 0.09f, 1.0f);
	constexpr float DefaultFigureScale = 0.26f;
	constexpr float FarmerFigureScale = 0.272f;
	constexpr float ClipReferenceSpeedCmPerSec = 128.0f; // player walk at rate 1.0 uses the same clip
}

ANpcPlaceholderVillager::ANpcPlaceholderVillager()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	USkeletalMeshComponent* Figure = GetMesh();
	Figure->SetRelativeLocation(FVector(0.0, 0.0, -29.0));
	Figure->SetRelativeRotation(FRotator(0.0, -90.0, 0.0));
	Figure->SetRelativeScale3D(FVector(DefaultFigureScale));
	Figure->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Figure->SetCanEverAffectNavigation(false);
	Figure->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	// Be explicit about the model's own cast/receive/contact shadow state.
	Figure->SetCastShadow(true);
	Figure->bCastDynamicShadow = true;
	Figure->bCastContactShadow = true;
	Figure->bCastStaticShadow = false;
	Figure->bAffectDynamicIndirectLighting = true;

	static ConstructorHelpers::FObjectFinder<USkeletalMesh> Farmer(
		TEXT("/Game/AITown/Art/KayKit/Adventurers/TownFarmer/SkeletalMeshes/TownFarmer.TownFarmer"));
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> Traveler(
		TEXT("/Game/AITown/Art/KayKit/Adventurers/TownTraveler/SkeletalMeshes/TownTraveler.TownTraveler"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> Idle(
		TEXT("/Game/AITown/Art/KayKit/Adventurers/TownFarmer/SkeletalMeshes/TownFarmer_Anim.TownFarmer_Anim"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> Walk(
		TEXT("/Game/AITown/Art/KayKit/Adventurers/TownTraveler/SkeletalMeshes/TownTraveler_Anim.TownTraveler_Anim"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(
		TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BasicMaterial(
		TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	FarmerMesh = Farmer.Object;
	TravelerMesh = Traveler.Object;
	IdleClip = Idle.Object;
	WalkClip = Walk.Object;
	HatCylinderMesh = Cylinder.Object;
	HatMaterialSource = BasicMaterial.Object;

	// Lightweight client-only silhouette accessory: brim + crown attached to the
	// Figure's raw mesh coordinates. Hidden for every NPC except H01.
	auto MakeHat = [&](const TCHAR* Name, const FVector& Location, const FVector& Scale)
	{
		UStaticMeshComponent* Hat = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Hat->SetupAttachment(Figure);
		Hat->SetStaticMesh(HatCylinderMesh);
		Hat->SetRelativeLocation(Location);
		Hat->SetRelativeScale3D(Scale);
		Hat->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Hat->SetGenerateOverlapEvents(false);
		Hat->SetCanEverAffectNavigation(false);
		Hat->SetCastShadow(true);
		Hat->bCastDynamicShadow = true;
		Hat->bCastContactShadow = true;
		Hat->bCastStaticShadow = false;
		Hat->SetVisibility(false);
		Hat->SetHiddenInGame(true);
		return Hat;
	};
	HatBrim = MakeHat(TEXT("H01_StrawHatBrim"), FVector(0.0, 0.0, 200.0), FVector(1.08, 1.08, 0.055));
	HatCrown = MakeHat(TEXT("H01_StrawHatCrown"), FVector(0.0, 0.0, 220.0), FVector(0.62, 0.62, 0.36));
}

void ANpcPlaceholderVillager::BeginPlay()
{
	Super::BeginPlay();
	// The component has no independent simulation; Tick is a client-only
	// presentation observer that measures displayed displacement for animation.
	if (HasAuthority())
	{
		SetActorTickEnabled(false);
	}
	else
	{
		LastDisplayedLocation = GetActorLocation();
		SetActorTickEnabled(true);
	}
}

void ANpcPlaceholderVillager::ShowHat(bool bVisible)
{
	for (UStaticMeshComponent* Hat : {HatBrim.Get(), HatCrown.Get()})
	{
		if (Hat)
		{
			Hat->SetVisibility(bVisible);
			Hat->SetHiddenInGame(!bVisible);
		}
	}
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
	const bool bH01 = S.NpcId == FarmerHeroId;
	USkeletalMesh* DesiredMesh = bTraveler ? TravelerMesh.Get() : FarmerMesh.Get();
	if (Figure->GetSkeletalMeshAsset() != DesiredMesh)
	{
		Figure->SetSkeletalMeshAsset(DesiredMesh);
	}
	Figure->SetRelativeScale3D(FVector(bH01 ? FarmerFigureScale : DefaultFigureScale));
	Figure->SetCastShadow(true);
	Figure->bCastDynamicShadow = true;
	Figure->bCastContactShadow = true;
	Figure->bCastStaticShadow = false;

	if (bH01)
	{
		if (!FarmerStyle)
		{
			if (UMaterialInterface* Source = Figure->GetMaterial(0))
			{
				FarmerStyle = UMaterialInstanceDynamic::Create(Source, this);
				Figure->SetMaterial(0, FarmerStyle);
			}
		}
		if (FarmerStyle)
		{
			// Warm ochre farmer clothes, lower roughness for more readable
			// highlights and form shading under the same scene lights.
			FarmerStyle->SetVectorParameterValue(TEXT("BaseColorFactor"), FarmerWarmTint);
			FarmerStyle->SetScalarParameterValue(TEXT("RoughnessFactor"), 0.30f);
			FarmerStyle->SetScalarParameterValue(TEXT("SpecularFactor"), 1.0f);
		}
		if (!HatBrimStyle && HatMaterialSource)
		{
			HatBrimStyle = UMaterialInstanceDynamic::Create(HatMaterialSource, this);
			HatCrownStyle = UMaterialInstanceDynamic::Create(HatMaterialSource, this);
			HatBrimStyle->SetVectorParameterValue(TEXT("Color"), StrawBrimColor);
			HatCrownStyle->SetVectorParameterValue(TEXT("Color"), StrawCrownColor);
			HatBrimStyle->SetScalarParameterValue(TEXT("Roughness"), 0.78f);
			HatCrownStyle->SetScalarParameterValue(TEXT("Roughness"), 0.86f);
			if (HatBrim) HatBrim->SetMaterial(0, HatBrimStyle);
			if (HatCrown) HatCrown->SetMaterial(0, HatCrownStyle);
		}
	}
	ShowHat(bH01);

	// Only initialize the base clip here. Tick decides when to switch between
	// idle/walk from displayed movement speed, so replicated activity changes do
	// not cause hard animation cuts while the proxy is still accel/decelerating.
	if (!bAnimationReady)
	{
		if (IdleClip)
		{
			Figure->PlayAnimation(IdleClip, true);
			Figure->SetPlayRate(1.0f);
		}
		bAnimationReady = true;
		bWalkAnimationActive = false;
		LastDisplayedLocation = GetActorLocation();
		DisplayedSpeedCmPerSec = 0.0f;
		SpeedSampleDistanceCm = 0.0f;
		SpeedSampleTime = 0.0f;
	}
}

void ANpcPlaceholderVillager::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (HasAuthority() || !bAnimationReady || DeltaSeconds <= 0.0f || !WalkClip || !IdleClip)
	{
		return;
	}
	const FVector Now = GetActorLocation();
	const float StepDistance = static_cast<float>(FVector::Dist2D(Now, LastDisplayedLocation));
	LastDisplayedLocation = Now;
	if (StepDistance / DeltaSeconds > 350.0f)
	{
		// Initial replication / teleport correction, not locomotion.
		DisplayedSpeedCmPerSec = 0.0f;
		SpeedSampleDistanceCm = 0.0f;
		SpeedSampleTime = 0.0f;
		return;
	}
	// Actor transform replication/interpolation can deliver a little motion in
	// bursts (and occasional zero-delta render frames). Measure over a short
	// window instead of treating one quiet frame as "stopped".
	SpeedSampleDistanceCm += StepDistance;
	SpeedSampleTime += DeltaSeconds;
	if (SpeedSampleTime < 0.16f)
	{
		return;
	}
	const float WindowSeconds = SpeedSampleTime;
	const float RawSpeed = FMath::Clamp(SpeedSampleDistanceCm / WindowSeconds, 0.0f, 200.0f);
	DisplayedSpeedCmPerSec = FMath::FInterpTo(DisplayedSpeedCmPerSec, RawSpeed, WindowSeconds, 14.0f);
	SpeedSampleDistanceCm = 0.0f;
	SpeedSampleTime = 0.0f;

	USkeletalMeshComponent* Figure = GetMesh();
	if (!bWalkAnimationActive && DisplayedSpeedCmPerSec > 6.0f)
	{
		bWalkAnimationActive = true;
		Figure->PlayAnimation(WalkClip, true);
		UE_LOG(LogTemp, Display, TEXT("[Town][Npc][View] event=ANIM_WALK id=%s displayedSpeed=%.2f clip=Walk"), *GetNpcId().ToString(), DisplayedSpeedCmPerSec);
	}
	else if (bWalkAnimationActive && DisplayedSpeedCmPerSec < 2.5f)
	{
		bWalkAnimationActive = false;
		Figure->PlayAnimation(IdleClip, true);
		Figure->SetPlayRate(1.0f);
		UE_LOG(LogTemp, Display, TEXT("[Town][Npc][View] event=ANIM_IDLE id=%s displayedSpeed=%.2f clip=Idle"), *GetNpcId().ToString(), DisplayedSpeedCmPerSec);
	}
	if (bWalkAnimationActive)
	{
		// The same clip is authored around the player's 128cm/s walk. Matching
		// its rate to actual displayed speed removes the worst foot sliding;
		// low speeds ease down before the idle pose takes over.
		const float Rate = FMath::Clamp(DisplayedSpeedCmPerSec / ClipReferenceSpeedCmPerSec, 0.12f, 1.10f);
		Figure->SetPlayRate(Rate);
	}
}
