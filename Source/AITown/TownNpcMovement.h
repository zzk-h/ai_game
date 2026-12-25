#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TownNpcMovement.generated.h"

class ANpcBase;

UENUM(BlueprintType)
enum class ETownNpcMotionResult : uint8
{
	Idle,
	Moving,
	Yielding,
	Arrived,
	Stuck
};

/**
 * Reusable server-authoritative NPC route follower.
 *
 * The component has no Tick of its own. UTownWorldRuntime's fixed simulation
 * loop asks UNpcManager to call AdvanceFixedStep for every moving NPC, so
 * allocation/determinism stays in one place. It only moves the owning actor on
 * the server; clients receive the result through replicated movement.
 */
UCLASS(ClassGroup = (Town), meta = (BlueprintSpawnableComponent))
class AITOWN_API UTownNpcMovementComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTownNpcMovementComponent();

	/** Stop following, forget the route, zero local speed. No transform reset. */
	void ResetMotion();

	/** Begin a route. Points are XY cm with any Z replaced by the actor's current Z. */
	bool StartRoute(const TArray<FVector>& InRoute, float InMaxSpeedCmPerSecond);

	/** Called exactly once per authoritative simulation step while a trip is active. */
	ETownNpcMotionResult AdvanceFixedStep(float FixedDeltaSeconds, int64 ServerTick);
	/** External server traffic rule: decelerate and wait in place without losing the route. */
	void SetYieldRequested(bool bRequested);

	bool IsFollowingRoute() const { return bFollowingRoute; }
	float GetCurrentSpeedCmPerSecond() const { return CurrentSpeed; }
	float GetMaxSpeedCmPerSecond() const { return MaxSpeed; }
	float GetBrakingDeceleration() const { return BrakingDecelerationCmPerSec2; }
	int32 GetNextWaypointIndex() const { return NextPoint; }
	int32 GetRoutePointCount() const { return Route.Num(); }
	float GetRemainingDistanceCm() const;
	int32 GetArrivalTick() const { return ArrivalTick; }
	FVector GetVelocityCmPerSec() const;

	// Tunable local-motion parameters (fixed-step compatible defaults).
	float AccelerationCmPerSec2 = 160.0f;
	float BrakingDecelerationCmPerSec2 = 180.0f;
	float MaxTurnRateDegPerSec = 270.0f;
	float ArrivalToleranceCm = 1.0f;
	float StuckTimeoutSeconds = 1.5f;
	float MinProgressCm = 1.0f;

private:
	ANpcBase* GetOwnerNpc() const;
	ETownNpcMotionResult FinishArrival();
	void SmoothFacing(float DesiredYawDeg, float FixedDeltaSeconds);

	TArray<FVector> Route;
	int32 NextPoint = 0;
	int32 ArrivalTick = -1;
	float CurrentSpeed = 0.0f;
	float MaxSpeed = 0.0f;
	float TimeSinceProgress = 0.0f;
	float ProgressDistanceCm = 0.0f;
	bool bFollowingRoute = false;
	bool bYieldRequested = false;
};
