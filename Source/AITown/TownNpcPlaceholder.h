#pragma once

#include "CoreMinimal.h"
#include "TownNpcBase.h"
#include "TownNpcPlaceholder.generated.h"

class UAnimSequence;
class USkeletalMesh;

/**
 * Thin concrete visual for the first authoritative lifecycle slice.
 * Reuses two already-imported KayKit Rogue variants; role AI/art can be replaced
 * later without changing ANpcBase, the manager, or replication contracts.
 */
UCLASS()
class AITOWN_API ANpcPlaceholderVillager : public ANpcBase
{
	GENERATED_BODY()

public:
	ANpcPlaceholderVillager();

protected:
	virtual void RefreshClientPresentation() override;

private:
	UPROPERTY()
	TObjectPtr<USkeletalMesh> FarmerMesh;

	UPROPERTY()
	TObjectPtr<USkeletalMesh> TravelerMesh;

	UPROPERTY()
	TObjectPtr<UAnimSequence> IdleClip;
};
