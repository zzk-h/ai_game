#include "TownNpcManager.h"
#include "TownNpcCatalog.h"
#include "TownNpcMovement.h"
#include "TownNpcPlaceholder.h"
#include "TownWalkMap.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	// Server traffic rule: lower roster priority yields before a higher-priority
	// moving resident's path. Hysteresis prevents start/resume right on a threshold.
	constexpr float GYieldTriggerRadiusCm = 110.0f;
	constexpr float GYieldResumeRadiusCm = 130.0f;
	constexpr float GYieldClosingSpeedEpsilon = 2.0f;

	const TCHAR* WorkPhaseName(ETownNpcWorkPhase Phase)
	{
		switch (Phase)
		{
		case ETownNpcWorkPhase::NotStarted: return TEXT("NotStarted");
		case ETownNpcWorkPhase::Outbound: return TEXT("Outbound");
		case ETownNpcWorkPhase::Working: return TEXT("Working");
		case ETownNpcWorkPhase::Returning: return TEXT("Returning");
		case ETownNpcWorkPhase::Returned: return TEXT("Returned");
		case ETownNpcWorkPhase::Failed: return TEXT("Failed");
		default: return TEXT("Unknown");
		}
	}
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

	FString Error;
	if (!FTownNpcCatalog::LoadFromContent(StartGameSeconds, Definitions, Error))
	{
		UE_LOG(LogTemp, Error, TEXT("[Town][Npc][Server] event=CatalogLoadFailed path=%s error=%s"),
			*FTownNpcCatalog::GetContentPath(), *Error);
		return;
	}

	for (const FTownNpcDefinition& Def : Definitions)
	{
		FTownNpcRuntimeRecord Record;
		Record.NpcId = Def.NpcId;
		Records.Add(Record);
	}

	UE_LOG(LogTemp, Display,
		TEXT("[Town][Npc][Server] event=ManagerInit roster=%d active=0 catalog=%s startGameSeconds=%lld"),
		Definitions.Num(), *FTownNpcCatalog::GetContentPath(), StartGameSeconds);
	for (const FTownNpcDefinition& Def : Definitions)
	{
		if (Def.HasWorkTrip())
		{
			UE_LOG(LogTemp, Display,
				TEXT("[Town][Npc][Server] event=ProfileLoaded id=%s name=%s archetype=%s spawnAt=%lld departAt=%lld leaveWorkAt=%lld despawnAt=%lld workplace=%s workplacePos=%s walkSpeed=%.1f"),
				*Def.NpcId.ToString(), *Def.DisplayName, *Def.ArchetypeId.ToString(), Def.SpawnAtGameSeconds,
				Def.DepartToWorkAtGameSeconds, Def.LeaveWorkAtGameSeconds, Def.DespawnAtGameSeconds,
				*Def.WorkplaceId.ToString(), *Def.WorkplaceLocation.ToString(), Def.WalkSpeedCmPerSecond);
		}
	}
}

void UNpcManager::TickSchedule(int64 ServerTick, int64 TotalGameSeconds, float FixedRealDeltaSeconds)
{
	if (!World || Records.Num() != Definitions.Num() || Records.IsEmpty())
	{
		return;
	}

	// One fixed simulation step, stable roster order:
	// 1) due spawns, 2) start due outbound/return trips, 3) advance each trip through
	// the NPC's fixed-step movement component, 4) destroy NPCs whose window ended.
	for (int32 i = 0; i < Records.Num(); ++i)
	{
		if (Records[i].State == ETownNpcScheduleState::NotSpawned && TotalGameSeconds >= Definitions[i].SpawnAtGameSeconds)
		{
			SpawnNpc(i, ServerTick, TotalGameSeconds);
		}
	}
	for (int32 i = 0; i < Records.Num(); ++i)
	{
		FTownNpcRuntimeRecord& Record = Records[i];
		const FTownNpcDefinition& Def = Definitions[i];
		if (Record.State != ETownNpcScheduleState::Active)
		{
			continue;
		}
		if (Def.HasWorkTrip() && Record.WorkPhase == ETownNpcWorkPhase::NotStarted &&
			TotalGameSeconds >= Def.DepartToWorkAtGameSeconds)
		{
			BeginTrip(i, ETownNpcWorkPhase::Outbound, ServerTick, TotalGameSeconds);
		}
		if (Def.HasReturnTrip() && Record.WorkPhase == ETownNpcWorkPhase::Working &&
			TotalGameSeconds >= Def.LeaveWorkAtGameSeconds)
		{
			BeginTrip(i, ETownNpcWorkPhase::Returning, ServerTick, TotalGameSeconds);
		}
	}
	for (int32 i = 0; i < Records.Num(); ++i)
	{
		FTownNpcRuntimeRecord& Record = Records[i];
		if (Record.State == ETownNpcScheduleState::Active &&
			(Record.WorkPhase == ETownNpcWorkPhase::Outbound || Record.WorkPhase == ETownNpcWorkPhase::Returning))
		{
			AdvanceTrip(i, ServerTick, TotalGameSeconds, FixedRealDeltaSeconds);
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
	Records[Index].WorkPhase = ETownNpcWorkPhase::NotStarted;
	Records[Index].TripStartTick = -1;
	Records[Index].bYielding = false;
	Records[Index].YieldBlockerId = NAME_None;
	LiveActors.Add(Actor);
	++SpawnCount;

	UE_LOG(LogTemp, Display,
		TEXT("[Town][Npc][Server] event=SPAWNED tick=%lld gameSeconds=%lld id=%s name=%s actor=%s class=%s visual=%s slot=%d activity=AtHome pos=%s reason=ScheduleArrival activeCount=%d"),
		ServerTick, TotalGameSeconds, *Def.NpcId.ToString(), *Def.DisplayName, *Actor->GetName(), *Actor->GetClass()->GetName(),
		*Def.VisualKey.ToString(), Def.HomeSlot, *Def.SpawnLocation.ToString(), LiveActors.Num());
	return true;
}

bool UNpcManager::BeginTrip(int32 Index, ETownNpcWorkPhase TripPhase, int64 ServerTick, int64 TotalGameSeconds)
{
	check(World);
	FTownNpcRuntimeRecord& Record = Records[Index];
	const FTownNpcDefinition& Def = Definitions[Index];
	const bool bOutbound = TripPhase == ETownNpcWorkPhase::Outbound;
	ANpcBase* Actor = Record.Actor.Get();
	if (!IsValid(Actor))
	{
		Record.WorkPhase = ETownNpcWorkPhase::Failed;
		UE_LOG(LogTemp, Warning, TEXT("[Town][Npc][Server] event=ROUTE_FAILED id=%s tick=%lld phase=%s reason=ActorInvalid"),
			*Def.NpcId.ToString(), ServerTick, WorkPhaseName(TripPhase));
		return false;
	}

	TArray<FVector> Points;
	UTownWalkMap* WalkMap = World->GetSubsystem<UTownWalkMap>();
	const FVector Goal = bOutbound ? Def.WorkplaceLocation : Def.SpawnLocation;
	UTownNpcMovementComponent* Motion = Actor->GetLocomotion();
	if (!WalkMap || !WalkMap->FindRoute(Actor->GetActorLocation(), Goal, Points) || Points.IsEmpty())
	{
		Record.WorkPhase = ETownNpcWorkPhase::Failed;
		UE_LOG(LogTemp, Error,
			TEXT("[Town][Npc][Server] event=ROUTE_FAILED id=%s tick=%lld phase=%s from=%s goal=%s reason=NoWalkRoute"),
			*Def.NpcId.ToString(), ServerTick, WorkPhaseName(TripPhase), *Actor->GetActorLocation().ToString(), *Goal.ToString());
		if (!bOutbound)
		{
			Actor->AuthoritySetActivity(ETownNpcActivity::Blocked, ServerTick);
		}
		return false;
	}
	if (!Motion || !Motion->StartRoute(Points, Def.WalkSpeedCmPerSecond))
	{
		Record.WorkPhase = ETownNpcWorkPhase::Failed;
		UE_LOG(LogTemp, Error, TEXT("[Town][Npc][Server] event=ROUTE_FAILED id=%s tick=%lld phase=%s reason=MovementComponentRejectedRoute"),
			*Def.NpcId.ToString(), ServerTick, WorkPhaseName(TripPhase));
		if (!bOutbound)
		{
			Actor->AuthoritySetActivity(ETownNpcActivity::Blocked, ServerTick);
		}
		return false;
	}

	Record.WorkPhase = TripPhase;
	Record.TripStartTick = static_cast<int32>(ServerTick);
	Record.bYielding = false;
	Record.YieldBlockerId = NAME_None;
	float LengthCm = 0.0f;
	FString RouteText;
	FVector Previous = Actor->GetActorLocation();
	for (const FVector& Point : Points)
	{
		LengthCm += static_cast<float>(FVector::Dist2D(Previous, Point));
		Previous = Point;
		RouteText += FString::Printf(TEXT("(%.1f,%.1f)"), Point.X, Point.Y);
	}
	const ETownNpcActivity TravelActivity = bOutbound ? ETownNpcActivity::HeadingToWork : ETownNpcActivity::HeadingHome;
	Actor->AuthoritySetActivity(TravelActivity, ServerTick);
	UE_LOG(LogTemp, Display,
		TEXT("[Town][Npc][Server] event=ROUTE_PLANNED id=%s tick=%lld gameSeconds=%lld phase=%s target=%s from=%s goal=%s waypoints=%d points=%s lengthCm=%.1f speedCmPerSec=%.1f accelCmPerSec2=%.1f brakeCmPerSec2=%.1f turnDegPerSec=%.1f"),
		*Def.NpcId.ToString(), ServerTick, TotalGameSeconds, WorkPhaseName(TripPhase),
		bOutbound ? *Def.WorkplaceId.ToString() : TEXT("Home"), *Actor->GetActorLocation().ToString(), *Goal.ToString(),
		Points.Num(), *RouteText, LengthCm, Def.WalkSpeedCmPerSecond, Motion->AccelerationCmPerSec2,
		Motion->BrakingDecelerationCmPerSec2, Motion->MaxTurnRateDegPerSec);
	return true;
}

int32 UNpcManager::FindYieldBlocker(int32 Index) const
{
	const FTownNpcRuntimeRecord& Self = Records[Index];
	const ANpcBase* SelfActor = Self.Actor.Get();
	const UTownNpcMovementComponent* SelfMotion = SelfActor ? SelfActor->GetLocomotion() : nullptr;
	if (!IsValid(SelfActor) || !SelfMotion)
	{
		return INDEX_NONE;
	}
	const FVector SelfLocation = SelfActor->GetActorLocation();
	for (int32 OtherIndex = 0; OtherIndex < Index; ++OtherIndex)
	{
		const FTownNpcRuntimeRecord& Other = Records[OtherIndex];
		if (Other.State != ETownNpcScheduleState::Active)
		{
			continue;
		}
		const ANpcBase* OtherActor = Other.Actor.Get();
		const UTownNpcMovementComponent* OtherMotion = OtherActor ? OtherActor->GetLocomotion() : nullptr;
		if (!IsValid(OtherActor) || !OtherMotion)
		{
			continue;
		}
		const float DistanceCm = static_cast<float>(FVector::Dist2D(SelfLocation, OtherActor->GetActorLocation()));
		if (Self.bYielding)
		{
			// Once stopped for right-of-way, stay stopped until every higher-
			// priority resident has cleared the resume radius (even if that
			// higher-priority resident has already reached its destination).
			if (DistanceCm < GYieldResumeRadiusCm)
			{
				return OtherIndex;
			}
			continue;
		}
		const bool bOtherMoving = Other.WorkPhase == ETownNpcWorkPhase::Outbound || Other.WorkPhase == ETownNpcWorkPhase::Returning;
		if (!bOtherMoving || DistanceCm >= GYieldTriggerRadiusCm)
		{
			continue;
		}
		const FVector Offset = (SelfLocation - OtherActor->GetActorLocation()).GetSafeNormal2D();
		const FVector RelativeVelocity = SelfMotion->GetVelocityCmPerSec() - OtherMotion->GetVelocityCmPerSec();
		const float ClosingSpeed = static_cast<float>(-FVector::DotProduct(Offset, RelativeVelocity));
		if (ClosingSpeed > GYieldClosingSpeedEpsilon)
		{
			return OtherIndex;
		}
	}
	return INDEX_NONE;
}

void UNpcManager::AdvanceTrip(int32 Index, int64 ServerTick, int64 TotalGameSeconds, float FixedRealDeltaSeconds)
{
	FTownNpcRuntimeRecord& Record = Records[Index];
	const FTownNpcDefinition& Def = Definitions[Index];
	const bool bOutbound = Record.WorkPhase == ETownNpcWorkPhase::Outbound;
	ANpcBase* Actor = Record.Actor.Get();
	UTownNpcMovementComponent* Motion = Actor ? Actor->GetLocomotion() : nullptr;
	const ETownNpcWorkPhase TripPhase = Record.WorkPhase;
	if (!IsValid(Actor) || !Motion)
	{
		Record.WorkPhase = ETownNpcWorkPhase::Failed;
		UE_LOG(LogTemp, Warning, TEXT("[Town][Npc][Server] event=MOVE_ABORTED id=%s tick=%lld phase=%s reason=ActorOrMovementInvalid"),
			*Def.NpcId.ToString(), ServerTick, WorkPhaseName(TripPhase));
		return;
	}

	const int32 BlockerIndex = FindYieldBlocker(Index);
	const bool bShouldYield = BlockerIndex != INDEX_NONE;
	if (bShouldYield != Record.bYielding)
	{
		Record.bYielding = bShouldYield;
		Motion->SetYieldRequested(bShouldYield);
		if (bShouldYield)
		{
			Record.YieldBlockerId = Definitions[BlockerIndex].NpcId;
			UE_LOG(LogTemp, Display,
				TEXT("[Town][Npc][Server] event=YIELD_STARTED id=%s tick=%lld priorityBlocker=%s pos=%s distanceCm=%.1f selfSpeed=%.2f blockerSpeed=%.2f"),
				*Def.NpcId.ToString(), ServerTick, *Record.YieldBlockerId.ToString(), *Actor->GetActorLocation().ToString(),
				static_cast<float>(FVector::Dist2D(Actor->GetActorLocation(), Records[BlockerIndex].Actor->GetActorLocation())),
				Motion->GetCurrentSpeedCmPerSecond(), Records[BlockerIndex].Actor->GetLocomotion()->GetCurrentSpeedCmPerSecond());
		}
		else
		{
			float ResumeDistanceCm = 0.0f;
			for (int32 OtherIndex = 0; OtherIndex < Index; ++OtherIndex)
			{
				if (Definitions[OtherIndex].NpcId == Record.YieldBlockerId && Records[OtherIndex].Actor.IsValid())
				{
					ResumeDistanceCm = static_cast<float>(FVector::Dist2D(Actor->GetActorLocation(), Records[OtherIndex].Actor->GetActorLocation()));
					break;
				}
			}
			UE_LOG(LogTemp, Display, TEXT("[Town][Npc][Server] event=YIELD_RESUMED id=%s tick=%lld previousBlocker=%s pos=%s distanceCm=%.1f"),
				*Def.NpcId.ToString(), ServerTick, *Record.YieldBlockerId.ToString(), *Actor->GetActorLocation().ToString(),
				ResumeDistanceCm);
			Record.YieldBlockerId = NAME_None;
		}
	}
	else if (bShouldYield)
	{
		Record.YieldBlockerId = Definitions[BlockerIndex].NpcId;
	}

	const ETownNpcMotionResult Result = Motion->AdvanceFixedStep(FixedRealDeltaSeconds, ServerTick);
	if (Result == ETownNpcMotionResult::Arrived)
	{
		Record.bYielding = false;
		Record.YieldBlockerId = NAME_None;
		Motion->SetYieldRequested(false);
		const int32 TravelTicks = static_cast<int32>(ServerTick) - Record.TripStartTick;
		if (bOutbound)
		{
			Record.WorkPhase = ETownNpcWorkPhase::Working;
			Actor->AuthoritySetActivity(ETownNpcActivity::Working, ServerTick);
			UE_LOG(LogTemp, Display,
				TEXT("[Town][Npc][Server] event=WORK_ARRIVED id=%s tick=%lld gameSeconds=%lld workplace=%s pos=%s waypoints=%d travelTicks=%d"),
				*Def.NpcId.ToString(), ServerTick, TotalGameSeconds, *Def.WorkplaceId.ToString(),
				*Actor->GetActorLocation().ToString(), Motion->GetRoutePointCount(), TravelTicks);
		}
		else
		{
			Record.WorkPhase = ETownNpcWorkPhase::Returned;
			Actor->AuthoritySetActivity(ETownNpcActivity::AtHome, ServerTick);
			UE_LOG(LogTemp, Display,
				TEXT("[Town][Npc][Server] event=HOME_ARRIVED id=%s tick=%lld gameSeconds=%lld pos=%s waypoints=%d travelTicks=%d"),
				*Def.NpcId.ToString(), ServerTick, TotalGameSeconds, *Actor->GetActorLocation().ToString(),
				Motion->GetRoutePointCount(), TravelTicks);
		}
	}
	else if (Result == ETownNpcMotionResult::Stuck)
	{
		Record.WorkPhase = ETownNpcWorkPhase::Failed;
		Actor->AuthoritySetActivity(ETownNpcActivity::Blocked, ServerTick);
		UE_LOG(LogTemp, Error,
			TEXT("[Town][Npc][Server] event=MOVE_STUCK id=%s tick=%lld phase=%s pos=%s stuckTimeoutSec=%.2f"),
			*Def.NpcId.ToString(), ServerTick, WorkPhaseName(TripPhase), *Actor->GetActorLocation().ToString(), Motion->StuckTimeoutSeconds);
	}
	else if (Result == ETownNpcMotionResult::Yielding)
	{
		const FVector BlockerLocation = Records[BlockerIndex].Actor.IsValid() ? Records[BlockerIndex].Actor->GetActorLocation() : FVector::ZeroVector;
		UE_LOG(LogTemp, Display,
			TEXT("[Town][Npc][Server] event=YIELD_HOLD id=%s tick=%lld waitingFor=%s pos=%s speedCmPerSec=%.2f remainingCm=%.1f blockerPos=%s distanceCm=%.1f"),
			*Def.NpcId.ToString(), ServerTick, *Record.YieldBlockerId.ToString(), *Actor->GetActorLocation().ToString(),
			Motion->GetCurrentSpeedCmPerSecond(), Motion->GetRemainingDistanceCm(), *BlockerLocation.ToString(),
			static_cast<float>(FVector::Dist2D(Actor->GetActorLocation(), BlockerLocation)));
	}
	else if (Result == ETownNpcMotionResult::Moving && (ServerTick == 1 || ServerTick % 20 == 0))
	{
		UE_LOG(LogTemp, Display,
			TEXT("[Town][Npc][Server] event=MOVING id=%s tick=%lld gameSeconds=%lld activity=%s pos=%s speedCmPerSec=%.2f remainingCm=%.1f nextWaypoint=%d/%d"),
			*Def.NpcId.ToString(), ServerTick, TotalGameSeconds, WorkPhaseName(TripPhase), *Actor->GetActorLocation().ToString(),
			Motion->GetCurrentSpeedCmPerSecond(), Motion->GetRemainingDistanceCm(),
			Motion->GetNextWaypointIndex(), Motion->GetRoutePointCount());
	}
	else if (Result == ETownNpcMotionResult::Idle)
	{
		Record.WorkPhase = ETownNpcWorkPhase::Failed;
		UE_LOG(LogTemp, Error, TEXT("[Town][Npc][Server] event=MOVE_ABORTED id=%s tick=%lld phase=%s reason=IdleWhileTripActive"),
			*Def.NpcId.ToString(), ServerTick, WorkPhaseName(TripPhase));
	}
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
	const ETownNpcActivity FinalActivity = Actor->GetReplicatedState().Activity;
	const ETownNpcWorkPhase FinalPhase = Records[Index].WorkPhase;
	Actor->AuthorityBeginTeardown(ETownNpcDestroyReason::ScheduleDeparture, ServerTick);
	LiveActors.Remove(Actor);
	Records[Index].State = ETownNpcScheduleState::Despawned;
	Records[Index].Actor.Reset();
	Records[Index].WorkPhase = ETownNpcWorkPhase::NotStarted;
	Records[Index].bYielding = false;
	Records[Index].YieldBlockerId = NAME_None;
	++DestroyCount;
	Actor->Destroy();

	UE_LOG(LogTemp, Display,
		TEXT("[Town][Npc][Server] event=DESTROYED tick=%lld gameSeconds=%lld id=%s actor=%s activity=%s workPhase=%s reason=ScheduleDeparture activeCount=%d"),
		ServerTick, TotalGameSeconds, *NpcId.ToString(), *ActorName, *UEnum::GetValueAsString(FinalActivity),
		WorkPhaseName(FinalPhase), LiveActors.Num());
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
