#include "TownNpcManager.h"
#include "TownNpcPlaceholder.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	struct FTownNpcSeed
	{
		float X;
		float Y;
		float Yaw;
	};

	// One placeholder resident per home H01-H20. Positions are just outside the
	// home's front door, facing the road; Z matches the existing player capsule.
	// These are the first display positions, not final NPC gameplay homes.
	const FTownNpcSeed GNpcSeeds[20] = {
		{-257.8f, -437.9f, -27.30f}, {-147.2f, -440.7f, 30.90f}, {147.2f, -440.7f, -30.90f}, {257.8f, -437.9f, 27.30f},
		{-308.3f, -353.6f, -94.50f}, {308.4f, -355.1f, 95.40f}, {-550.9f, -96.6f, 33.60f}, {-208.0f, -170.3f, -88.20f},
		{454.0f, -93.5f, 30.00f}, {-443.5f, 81.1f, 28.20f}, {508.2f, 5.8f, 86.40f}, {-208.4f, 164.5f, -95.40f},
		{260.4f, 90.2f, 154.50f}, {457.8f, 91.5f, 152.70f}, {-44.7f, 266.0f, 150.90f}, {308.0f, 347.9f, 89.10f},
		{-257.8f, 437.9f, -152.70f}, {-152.1f, 443.8f, 145.50f}, {153.3f, 444.6f, -144.60f}, {259.1f, 437.2f, 153.60f},
	};

	constexpr float GNpcSpawnZ = 33.0f;
	constexpr int64 GArrivalWaveOffsetSeconds = 0;
	constexpr int64 GDepartureWaveOffsetSeconds = 1800; // demo: first departure 08:30 after 08:00 start
	constexpr int64 GPerNpcStaggerSeconds = 60;
}

void UNpcManager::Initialize(UWorld* InWorld, int64 StartGameSeconds)
{
	check(InWorld);
	World = InWorld;
	Definitions.Reset();
	Records.Reset();
	LiveActors.Reset();
	SpawnCount = 0;
	DestroyCount = 0;

	for (int32 i = 0; i < 20; ++i)
	{
		const int32 Slot = i + 1;
		FTownNpcDefinition Def;
		Def.NpcId = FName(*FString::Printf(TEXT("H%02d"), Slot));
		Def.ArchetypeId = FName(TEXT("Villager.Placeholder"));
		Def.VisualKey = FName((Slot % 2 == 0) ? TEXT("Traveler") : TEXT("Farmer"));
		Def.HomeSlot = Slot;
		Def.SpawnLocation = FVector(GNpcSeeds[i].X, GNpcSeeds[i].Y, GNpcSpawnZ);
		Def.SpawnYaw = GNpcSeeds[i].Yaw;
		Def.SpawnAtGameSeconds = StartGameSeconds + GArrivalWaveOffsetSeconds + static_cast<int64>(i) * GPerNpcStaggerSeconds;
		Def.DespawnAtGameSeconds = StartGameSeconds + GDepartureWaveOffsetSeconds + static_cast<int64>(i) * GPerNpcStaggerSeconds;
		Definitions.Add(Def);

		FTownNpcRuntimeRecord Record;
		Record.NpcId = Def.NpcId;
		Records.Add(Record);
	}

	UE_LOG(LogTemp, Display,
		TEXT("[Town][Npc][Server] event=ManagerInit roster=%d active=0 startGameSeconds=%lld firstSpawnAt=%lld lastSpawnAt=%lld firstDespawnAt=%lld lastDespawnAt=%lld"),
		Definitions.Num(), StartGameSeconds, Definitions[0].SpawnAtGameSeconds, Definitions[19].SpawnAtGameSeconds,
		Definitions[0].DespawnAtGameSeconds, Definitions[19].DespawnAtGameSeconds);
}

void UNpcManager::TickSchedule(int64 ServerTick, int64 TotalGameSeconds)
{
	if (!World)
	{
		return;
	}
	// Stable roster order. Each record changes state at most once per entry.
	for (int32 i = 0; i < Records.Num(); ++i)
	{
		if (Records[i].State == ETownNpcScheduleState::NotSpawned && TotalGameSeconds >= Definitions[i].SpawnAtGameSeconds)
		{
			SpawnNpc(i, ServerTick, TotalGameSeconds);
		}
	}
	for (int32 i = 0; i < Records.Num(); ++i)
	{
		if (Records[i].State == ETownNpcScheduleState::Active && TotalGameSeconds >= Definitions[i].DespawnAtGameSeconds)
		{
			DestroyNpc(i, ServerTick, TotalGameSeconds);
		}
	}
}

bool UNpcManager::SpawnNpc(int32 Index, int64 ServerTick, int64 TotalGameSeconds)
{
	check(World);
	check(Records.IsValidIndex(Index));
	if (Records[Index].State != ETownNpcScheduleState::NotSpawned)
	{
		return false;
	}
	const FTownNpcDefinition& Def = Definitions[Index];
	const FTransform SpawnTransform(FRotator(0.0f, Def.SpawnYaw, 0.0f), Def.SpawnLocation);
	ANpcBase* Actor = World->SpawnActorDeferred<ANpcBase>(
		ANpcPlaceholderVillager::StaticClass(), SpawnTransform, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Actor)
	{
		UE_LOG(LogTemp, Error, TEXT("[Town][Npc][Server] event=SPAWN_FAILED id=%s tick=%lld"), *Def.NpcId.ToString(), ServerTick);
		return false;
	}

	// Identity is assigned BEFORE FinishSpawning so the initial replication packet carries it.
	Actor->AuthorityInitializeFromDefinition(Def, SpawnTransform);
	UGameplayStatics::FinishSpawningActor(Actor, SpawnTransform);
	Actor->AuthorityMarkActive(ServerTick);

	Records[Index].State = ETownNpcScheduleState::Active;
	Records[Index].Actor = Actor;
	LiveActors.Add(Actor);
	++SpawnCount;

	UE_LOG(LogTemp, Display,
		TEXT("[Town][Npc][Server] event=SPAWNED tick=%lld gameSeconds=%lld id=%s actor=%s class=%s visual=%s slot=%d pos=%s reason=ScheduleArrival activeCount=%d"),
		ServerTick, TotalGameSeconds, *Def.NpcId.ToString(), *Actor->GetName(), *Actor->GetClass()->GetName(),
		*Def.VisualKey.ToString(), Def.HomeSlot, *Def.SpawnLocation.ToString(), LiveActors.Num());
	return true;
}

void UNpcManager::DestroyNpc(int32 Index, int64 ServerTick, int64 TotalGameSeconds)
{
	check(Records.IsValidIndex(Index));
	ANpcBase* Actor = Records[Index].Actor.Get();
	const FName NpcId = Definitions[Index].NpcId;
	if (!IsValid(Actor) || Records[Index].State != ETownNpcScheduleState::Active)
	{
		UE_LOG(LogTemp, Warning, TEXT("[Town][Npc][Server] event=DESTROY_SKIPPED id=%s tick=%lld reason=ActorInvalid"), *NpcId.ToString(), ServerTick);
		Records[Index].State = ETownNpcScheduleState::Despawned;
		Records[Index].Actor.Reset();
		return;
	}

	const FString ActorName = Actor->GetName();
	Actor->AuthorityBeginTeardown(ETownNpcDestroyReason::ScheduleDeparture, ServerTick);
	LiveActors.Remove(Actor);
	Records[Index].State = ETownNpcScheduleState::Despawned;
	Records[Index].Actor.Reset();
	++DestroyCount;
	Actor->Destroy();

	UE_LOG(LogTemp, Display,
		TEXT("[Town][Npc][Server] event=DESTROYED tick=%lld gameSeconds=%lld id=%s actor=%s reason=ScheduleDeparture activeCount=%d"),
		ServerTick, TotalGameSeconds, *NpcId.ToString(), *ActorName, LiveActors.Num());
}

void UNpcManager::Shutdown()
{
	int32 Remaining = 0;
	for (int32 i = 0; i < Records.Num(); ++i)
	{
		if (Records[i].State == ETownNpcScheduleState::Active)
		{
			if (ANpcBase* Actor = Records[i].Actor.Get(); IsValid(Actor))
			{
				Actor->AuthorityBeginTeardown(ETownNpcDestroyReason::WorldShutdown, 0);
				Actor->Destroy();
				++Remaining;
			}
			Records[i].State = ETownNpcScheduleState::Despawned;
			Records[i].Actor.Reset();
		}
	}
	LiveActors.Reset();
	if (Remaining > 0)
	{
		UE_LOG(LogTemp, Display, TEXT("[Town][Npc][Server] event=ManagerShutdown destroyedActive=%d spawnedTotal=%d destroyedBySchedule=%d"),
			Remaining, SpawnCount, DestroyCount);
	}
	World = nullptr;
}
