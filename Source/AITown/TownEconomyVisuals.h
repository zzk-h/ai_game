#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TownEconomyVisuals.generated.h"

class UMaterialInstanceDynamic;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * Client-only readable geometry for plots and fishing buoys. Never authoritative.
 *
 * Art integration (P9-art): the six plots now show the project-original Created production art imported
 * from Art/Created/Production (Rice / Fishing raw GLBs -> Content/AITown/Art/Created). Each planted plot
 * carries three real paddy-bowl rice models at the original three plant offsets; they swap from the
 * unripe green paddy to the ripe golden paddy when the replicated ReadyTick is reached. Completed catches
 * are real fish meshes floating at the lake's actual waterline instead of ellipsoid placeholders.
 * Plot read models, timers, ownership and replication are untouched: this actor only reads the replicated
 * world view + estimated server tick, exactly like before.
 */
UCLASS()
class AITOWN_API ATownEconomyVisuals : public AActor
{
	GENERATED_BODY()

public:
	ATownEconomyVisuals();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY()
	TObjectPtr<USceneComponent> SceneRoot;
	/** Dark tilled-soil disc that keeps an empty plot readable before anything is planted. */
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> PlotSoils;
	/** Three paddy pieces per plot (plot index * 3 + plant index): unripe or mature Created rice mesh. */
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> PlotCrops;
	/** One real fish per fishing spot: unripe or ripe Created fish mesh at the waterline. */
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> FishingBuoys;
	UPROPERTY()
	TObjectPtr<UStaticMesh> RiceUnripeMesh;
	UPROPERTY()
	TObjectPtr<UStaticMesh> RiceMatureMesh;
	UPROPERTY()
	TObjectPtr<UStaticMesh> FishUnripeMesh;
	UPROPERTY()
	TObjectPtr<UStaticMesh> FishRipeMesh;
	/**
	 * Optional `-TownArtWarmup` (art-capture runs only): for the first ~24 rendered frames after the local pawn
	 * exists, the unripe fish is drawn once above the player so its on-demand shader permutation is compiled and
	 * cached in-process before a real catch appears. Pure render preload; no gameplay/replication state is involved.
	 */
	bool bArtWarmup = false;
	int32 ArtWarmupFramesLeft = 0;
};
