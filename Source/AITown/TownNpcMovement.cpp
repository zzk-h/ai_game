#include "TownNpcMovement.h"
#include "TownNpcBase.h"

UTownNpcMovementComponent::UTownNpcMovementComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

ANpcBase* UTownNpcMovementComponent::GetOwnerNpc() const
{
	return Cast<ANpcBase>(GetOwner());
}

void UTownNpcMovementComponent::ResetMotion()
{
	Route.Reset();
	NextPoint = 0;
	ArrivalTick = -1;
	CurrentSpeed = 0.0f;
	MaxSpeed = 0.0f;
	TimeSinceProgress = 0.0f;
	ProgressDistanceCm = 0.0f;
	bFollowingRoute = false;
	bYieldRequested = false;
}

bool UTownNpcMovementComponent::StartRoute(const TArray<FVector>& InRoute, float InMaxSpeedCmPerSecond)
{
	ANpcBase* Npc = GetOwnerNpc();
	if (!Npc || !Npc->HasAuthority() || InRoute.IsEmpty() || InMaxSpeedCmPerSecond <= 0.0f)
	{
		return false;
	}
	ResetMotion();
	Route = InRoute;
	MaxSpeed = InMaxSpeedCmPerSecond;
	bFollowingRoute = true;
	return true;
}

float UTownNpcMovementComponent::GetRemainingDistanceCm() const
{
	const ANpcBase* Npc = GetOwnerNpc();
	if (!Npc || !bFollowingRoute || !Route.IsValidIndex(NextPoint))
	{
		return 0.0f;
	}
	const FVector Location = Npc->GetActorLocation();
	float Distance = static_cast<float>(FVector::Dist2D(Location, Route[NextPoint]));
	for (int32 Point = NextPoint + 1; Point < Route.Num(); ++Point)
	{
		Distance += static_cast<float>(FVector::Dist2D(Route[Point - 1], Route[Point]));
	}
	return Distance;
}

void UTownNpcMovementComponent::SetYieldRequested(bool bRequested)
{
	if (bYieldRequested == bRequested)
	{
		return;
	}
	bYieldRequested = bRequested;
	TimeSinceProgress = 0.0f;
	ProgressDistanceCm = 0.0f;
}

FVector UTownNpcMovementComponent::GetVelocityCmPerSec() const
{
	const ANpcBase* Npc = GetOwnerNpc();
	if (!Npc || !bFollowingRoute || CurrentSpeed <= KINDA_SMALL_NUMBER || !Route.IsValidIndex(NextPoint))
	{
		return FVector::ZeroVector;
	}
	FVector ToNext = Route[NextPoint] - Npc->GetActorLocation();
	ToNext.Z = 0.0;
	return ToNext.GetSafeNormal() * CurrentSpeed;
}

void UTownNpcMovementComponent::SmoothFacing(float DesiredYawDeg, float FixedDeltaSeconds)
{
	ANpcBase* Npc = GetOwnerNpc();
	if (!Npc)
	{
		return;
	}
	const float CurrentYaw = Npc->GetActorRotation().Yaw;
	const float DeltaYaw = FMath::FindDeltaAngleDegrees(CurrentYaw, DesiredYawDeg);
	const float MaxStep = MaxTurnRateDegPerSec * FixedDeltaSeconds;
	const float NewYaw = FRotator::NormalizeAxis(CurrentYaw + FMath::Clamp(DeltaYaw, -MaxStep, MaxStep));
	Npc->SetActorRotation(FRotator(0.0f, NewYaw, 0.0f), ETeleportType::None);
}

ETownNpcMotionResult UTownNpcMovementComponent::FinishArrival()
{
	ANpcBase* Npc = GetOwnerNpc();
	if (Npc && Route.Num() > 0)
	{
		FVector Final = Route.Last();
		Final.Z = Npc->GetActorLocation().Z;
		Npc->SetActorLocation(Final, false, nullptr, ETeleportType::None);
	}
	CurrentSpeed = 0.0f;
	bFollowingRoute = false;
	return ETownNpcMotionResult::Arrived;
}

ETownNpcMotionResult UTownNpcMovementComponent::AdvanceFixedStep(float FixedDeltaSeconds, int64 ServerTick)
{
	ANpcBase* Npc = GetOwnerNpc();
	if (!bFollowingRoute || !Npc || !Npc->HasAuthority() || FixedDeltaSeconds <= 0.0f || !Route.IsValidIndex(NextPoint))
	{
		return ETownNpcMotionResult::Idle;
	}

	FVector Location = Npc->GetActorLocation();
	const FVector BeforeLocation = Location;
	float RemainingCm = GetRemainingDistanceCm();
	if (RemainingCm <= ArrivalToleranceCm)
	{
		ArrivalTick = static_cast<int32>(ServerTick);
		return FinishArrival();
	}

	// Trapezoidal speed profile toward the final point:
	// accelerate up to MaxSpeed, then cap speed by the distance needed to brake
	// to zero at the arrival tolerance. No float integration of position over
	// wall time: the budget is consumed inside this fixed call only.
	const float StopDistanceCm = FMath::Max(0.0f, RemainingCm - ArrivalToleranceCm);
	if (bYieldRequested)
	{
		// Traffic rule requested right-of-way stop: brake smoothly, keep the route
		// and wait. This is intentional waiting, not a stuck detection fault.
		CurrentSpeed = FMath::Max(0.0f, CurrentSpeed - BrakingDecelerationCmPerSec2 * FixedDeltaSeconds);
		if (CurrentSpeed <= KINDA_SMALL_NUMBER)
		{
			CurrentSpeed = 0.0f;
			return ETownNpcMotionResult::Yielding;
		}
	}
	else
	{
		const float BrakeLimitedSpeed = FMath::Sqrt(2.0f * BrakingDecelerationCmPerSec2 * StopDistanceCm);
		const float TargetSpeed = FMath::Min(MaxSpeed, BrakeLimitedSpeed);
		if (CurrentSpeed < TargetSpeed)
		{
			CurrentSpeed = FMath::Min(TargetSpeed, CurrentSpeed + AccelerationCmPerSec2 * FixedDeltaSeconds);
		}
		else
		{
			CurrentSpeed = FMath::Max(TargetSpeed, CurrentSpeed - BrakingDecelerationCmPerSec2 * FixedDeltaSeconds);
		}
	}

	float BudgetCm = FMath::Min(CurrentSpeed * FixedDeltaSeconds, StopDistanceCm);
	float DesiredYaw = Npc->GetActorRotation().Yaw;
	while (BudgetCm > KINDA_SMALL_NUMBER && Route.IsValidIndex(NextPoint))
	{
		FVector Target = Route[NextPoint];
		Target.Z = Location.Z;
		FVector Delta = Target - Location;
		Delta.Z = 0.0;
		const float Distance = static_cast<float>(Delta.Size());
		if (Distance <= KINDA_SMALL_NUMBER)
		{
			Location = Target;
			++NextPoint;
			continue;
		}
		const FVector Direction = Delta / Distance;
		DesiredYaw = Direction.Rotation().Yaw;
		if (Distance <= BudgetCm + KINDA_SMALL_NUMBER)
		{
			Location = Target;
			BudgetCm -= Distance;
			++NextPoint;
		}
		else
		{
			Location += Direction * BudgetCm;
			BudgetCm = 0.0f;
		}
	}

	Npc->SetActorLocation(Location, false, nullptr, ETeleportType::None);
	SmoothFacing(DesiredYaw, FixedDeltaSeconds);

	if (!Route.IsValidIndex(NextPoint) || GetRemainingDistanceCm() <= ArrivalToleranceCm)
	{
		ArrivalTick = static_cast<int32>(ServerTick);
		return FinishArrival();
	}
	if (bYieldRequested)
	{
		return ETownNpcMotionResult::Yielding;
	}

	const float ActualMoveCm = static_cast<float>(FVector::Dist2D(BeforeLocation, Location));
	ProgressDistanceCm += ActualMoveCm;
	if (ProgressDistanceCm >= MinProgressCm)
	{
		ProgressDistanceCm = 0.0f;
		TimeSinceProgress = 0.0f;
	}
	else
	{
		TimeSinceProgress += FixedDeltaSeconds;
		if (StuckTimeoutSeconds > 0.0f && TimeSinceProgress >= StuckTimeoutSeconds)
		{
			CurrentSpeed = 0.0f;
			bFollowingRoute = false;
			return ETownNpcMotionResult::Stuck;
		}
	}

	return ETownNpcMotionResult::Moving;
}
