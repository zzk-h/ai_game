#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "TownSimClock.h"
#include "TownWorldRuntime.generated.h"

class UNpcManager;
class UTownEconomy;
class UWorld;

/**
 * Server-only authoritative world simulation runtime.
 * Owned by ATownGameModeBase; not replicated. The GameMode forwards real time
 * from its Tick, and this runtime turns it into fixed simulation steps in one
 * explicit order: clock -> NPC schedule -> public snapshot/logs.
 */
UCLASS()
class AITOWN_API UTownWorldRuntime : public UObject
{
	GENERATED_BODY()

public:
	void Start(UWorld* InWorld);
	void AdvanceWallClock(double NowMonoSeconds);
	void Shutdown();

	const FTownSimClock& GetClock() const { return Clock; }
	UNpcManager* GetNpcManager() const { return NpcManager; }
	UTownEconomy* GetEconomy() const { return Economy; }
	int32 GetActiveNpcCount() const;

private:
	void StepOneSimulationTick();
	void PublishClockSnapshot();
	static int64 ToMonotonicNanoseconds(double Seconds);

	UPROPERTY()
	TObjectPtr<UWorld> World;

	UPROPERTY()
	TObjectPtr<UNpcManager> NpcManager;

	UPROPERTY()
	TObjectPtr<UTownEconomy> Economy;

	FTownSimClock Clock;
	int64 LastWallSampleNs = 0;
	int64 LastHeartbeatTick = -1;
	bool bStarted = false;
};
