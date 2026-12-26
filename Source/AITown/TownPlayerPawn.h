#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "TownEconomyTypes.h"
#include "TownPlayerPawn.generated.h"

class UAnimSequence;
class USkeletalMesh;
class UStaticMeshComponent;

UCLASS()
class AITOWN_API ATownPlayerPawn : public ACharacter
{
	GENERATED_BODY()

public:
	ATownPlayerPawn();
	virtual void BecomeViewTarget(APlayerController* PC) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
	void AuthoritySetWorkState(ETownPlayerWorkState NewState);
	ETownPlayerWorkState GetWorkState() const { return WorkState; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UFUNCTION()
	void ApplyLook();
	UFUNCTION()
	void OnRep_WorkState();
	/** Picks the single-node loop for the current replicated WorkState / walk state and only restarts on a real clip change. */
	void RefreshClip();
	/** Binds the real Created fishing rod to the posed right hand bone with the authored grip offset. */
	void AttachFishingRod();

	UPROPERTY(ReplicatedUsing=ApplyLook)
	bool bCape = false;

	bool bWalking = false;
	/** 0 = none yet, 1 = Idle, 2 = Walk, 3 = Planting, 4 = Fishing. Client-side presentation only. */
	uint8 ActiveClip = 0;
	/** Optional `-TownArtProbe` diagnostics: prints real bone positions while a work clip plays. Off by default. */
	bool bArtProbe = false;
	float ArtProbeTimer = 0.0f;
	/** Optional art-review dev flags: `-TownArtReview` pulls the follow camera closer, `-TownArtShots` saves extra
	 *  work-phase frames. Both are off by default and never touch gameplay/replication. */
	bool bArtReview = false;
	bool bArtShots = false;
	float ArtClipTime = 0.0f;
	int32 ArtShotIndex = 0;
	UPROPERTY(ReplicatedUsing=OnRep_WorkState)
	ETownPlayerWorkState WorkState = ETownPlayerWorkState::Idle;
	UPROPERTY()
	TObjectPtr<USkeletalMesh> Farmer;
	UPROPERTY()
	TObjectPtr<USkeletalMesh> Traveler;
	UPROPERTY()
	TObjectPtr<UAnimSequence> Walk;
	UPROPERTY()
	TObjectPtr<UAnimSequence> Idle;
	/**
	 * Original 3.000 s bone animations authored by anim-artist. The raw FBX files carry the animation in
	 * Y-up / metre space (not the local bone frames of the existing glTF-imported TownFarmer skeleton), so
	 * the delivered skinned GLB fallbacks were imported instead: same actions, converted by UE's glTF
	 * importer to root-identity / Z-up / centimetre tracks. Both loop; Idle/Walk stay the stock clips.
	 */
	UPROPERTY()
	TObjectPtr<UAnimSequence> WorkPlanting;
	UPROPERTY()
	TObjectPtr<UAnimSequence> WorkFishing;
	/** Created Prop_FishingRod_Core.glb static mesh, attached to hand_r only while the Fishing clip plays. */
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> FishingRod;
};
