#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TownTileRework.generated.h"

/**
 * Client-only, non-destructive visual slice for the tile-rework art pass (P12 follow-up, 2026-12-27).
 *
 * It NEVER edits the map, raw KayKit assets, collision, navigation, NPCs or server rules. On the locally controlled
 * client only, it finds the original ground StaticMeshActors in a small foreground slice around the village forecourt
 * (centre world XY 150,360 cm; radius 430 cm), hides their RENDERING via AActor::SetActorHiddenInGame(true), keeps the
 * original actors/collision untouched, and spawns transient visual-only StaticMeshActors at the exact same transforms
 * using the merged + vertex-coloured game-ready tile meshes. Default: enabled. Command line: -TownTileReworkOff disables
 * the whole appearance layer (originals stay visible, nothing is spawned).
 */
UCLASS()
class AITOWN_API ATownTileReworkLayer : public AActor
{
	GENERATED_BODY()

public:
	ATownTileReworkLayer();
	virtual ~ATownTileReworkLayer();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	bool IsEnabled() const;
	bool IsDisabledByCommandLine() const;
	int32 GetSpawnedActorCount() const;
	int32 GetHiddenOriginalCount() const;
	int32 GetVisualTriangleCount() const;
	FString GetSummary() const;

private:
	struct FImpl;
	FImpl* Impl = nullptr;
};
