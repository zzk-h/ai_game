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

enum class ETownNpcWorkPhase : uint8
{
	NotStarted,
	Outbound,
	Working,
	Returning,
	Returned,
	Failed
};

struct FTownNpcRuntimeRecord
{
	FName NpcId;
	ETownNpcScheduleState State = ETownNpcScheduleState::NotSpawned;
	TWeakObjectPtr<ANpcBase> Actor;
	ETownNpcWorkPhase WorkPhase = ETownNpcWorkPhase::NotStarted;
	int32 TripStartTick = -1;
	bool bYielding = false;
	FName YieldBlockerId;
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
	void TickSchedule(int64 ServerTick, int64 TotalGameSeconds, float FixedRealDeltaSeconds);
	void Shutdown();

	int32 GetRosterSize() const { return Definitions.Num(); }
	int32 GetActiveCount() const { return LiveActors.Num(); }
	int32 GetSpawnCount() const { return SpawnCount; }
	int32 GetDestroyCount() const { return DestroyCount; }
	const TArray<FTownNpcDefinition>& GetDefinitions() const { return Definitions; }

private:
	bool SpawnNpc(int32 Index, int64 ServerTick, int64 TotalGameSeconds);
	bool BeginTrip(int32 Index, ETownNpcWorkPhase TripPhase, int64 ServerTick, int64 TotalGameSeconds);
	void AdvanceTrip(int32 Index, int64 ServerTick, int64 TotalGameSeconds, float FixedRealDeltaSeconds);
	int32 FindYieldBlocker(int32 Index) const;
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
