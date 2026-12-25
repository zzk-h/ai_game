#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "TownNpcDefinition.h"
#include "TownNpcManager.generated.h"

class UWorld;
class ANpcBase;

enum class ETownNpcScheduleState : uint8
{
	NotSpawned,
	Active,
	Despawned
};

struct FTownNpcRuntimeRecord
{
	FName NpcId;
	ETownNpcScheduleState State = ETownNpcScheduleState::NotSpawned;
	TWeakObjectPtr<ANpcBase> Actor;
};

/**
 * Server-only global NPC director. Owned by UTownWorldRuntime, never replicated.
 * It evaluates all NPC definitions in the fixed simulation tick and is the only
 * code allowed to create/destroy authoritative NPC actors for this first slice.
 */
UCLASS()
class AITOWN_API UNpcManager : public UObject
{
	GENERATED_BODY()

public:
	void Initialize(UWorld* InWorld, int64 StartGameSeconds);
	void TickSchedule(int64 ServerTick, int64 TotalGameSeconds);
	void Shutdown();

	int32 GetRosterSize() const { return Definitions.Num(); }
	int32 GetActiveCount() const { return LiveActors.Num(); }
	int32 GetSpawnCount() const { return SpawnCount; }
	int32 GetDestroyCount() const { return DestroyCount; }
	const TArray<FTownNpcDefinition>& GetDefinitions() const { return Definitions; }

private:
	bool SpawnNpc(int32 Index, int64 ServerTick, int64 TotalGameSeconds);
	void DestroyNpc(int32 Index, int64 ServerTick, int64 TotalGameSeconds);

	UPROPERTY()
	TObjectPtr<UWorld> World;

	UPROPERTY()
	TArray<TObjectPtr<ANpcBase>> LiveActors;

	TArray<FTownNpcDefinition> Definitions;
	TArray<FTownNpcRuntimeRecord> Records;
	int32 SpawnCount = 0;
	int32 DestroyCount = 0;
};
