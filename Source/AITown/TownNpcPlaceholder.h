#pragma once
#include "CoreMinimal.h"
#include "TownNpcBase.h"
#include "TownNpcPlaceholder.generated.h"

class UAnimSequence;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class USkeletalMesh;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * Client-facing visual for the first authoritative lifecycle slice.
 *
 * H01 gets a distinct warm farmer palette, a simple straw hat silhouette and
 * stronger material/shadow settings. All visuals are client-only: no gameplay
 * state or authoritative transform is stored here. Walk playback is driven by
 * the actual displayed proxy displacement speed so accel/brake does not slide
 * at a constant animation rate.
 */
UCLASS()
class AITOWN_API ANpcPlaceholderVillager : public ANpcBase
{
	GENERATED_BODY()

public:
	ANpcPlaceholderVillager();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void RefreshClientPresentation() override;

private:
	void ShowHat(bool bVisible);

	UPROPERTY()
	TObjectPtr<USkeletalMesh> FarmerMesh;

	UPROPERTY()
	TObjectPtr<USkeletalMesh> TravelerMesh;

	UPROPERTY()
	TObjectPtr<UAnimSequence> IdleClip;

	UPROPERTY()
	TObjectPtr<UAnimSequence> WalkClip;

	UPROPERTY()
	TObjectPtr<UStaticMesh> HatCylinderMesh;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> HatMaterialSource;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> HatBrim;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> HatCrown;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> FarmerStyle;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> HatBrimStyle;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> HatCrownStyle;

	// Client-only animation presentation state. Not replicated, no authority.
	bool bAnimationReady = false;
	bool bWalkAnimationActive = false;
	float DisplayedSpeedCmPerSec = 0.0f;
	float SpeedSampleDistanceCm = 0.0f;
	float SpeedSampleTime = 0.0f;
	FVector LastDisplayedLocation = FVector::ZeroVector;
};
