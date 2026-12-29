#include "Shared/Movement/TownPathFollower.h"
#include "GameFramework/Pawn.h"
#include "Shared/World/TownWalkMap.h"

void FTownPathFollower::Begin(FVector Start, TArray<FVector> Points)
{
	Route = MoveTemp(Points);
	LastPoint = Start;
	Stalled = 0;
}

void FTownPathFollower::Reset()
{
	Route.Reset();
	Stalled = 0;
}

ETownPathStep FTownPathFollower::Advance(APawn& Pawn, float DeltaSeconds)
{
	const FVector Here = Pawn.GetActorLocation();
	while (!Route.IsEmpty() && FVector::DistSquared2D(Here, Route[0]) < 36.)
		Route.RemoveAt(0, 1, EAllowShrinking::No);
	if (Route.IsEmpty()) return ETownPathStep::Arrived;
	if (FVector::DistSquared2D(Here, LastPoint) > 4.)
	{
		LastPoint = Here;
		Stalled = 0;
	}
	else if ((Stalled += DeltaSeconds) > .8f)
	{
		Reset();
		return ETownPathStep::Stalled;
	}
	Pawn.AddMovementInput((Route[0] - Here).GetSafeNormal2D());
	return ETownPathStep::Walking;
}

TArray<FVector> TownDestination::Shop(const UTownWalkMap& Grid)
{
	TArray<FVector> Points;
	if (Grid.ShopStep)
		for (double Y : {36., 48., 54.})
			for (double X : {0., -18., 18., -30., 30.})
			{
				const FVector Goal = Grid.ShopStep.GetValue() + FVector(X, Y, 0);
				if (Grid.AtShop(Goal)) Points.Add(Goal);
			}
	return Points;
}
