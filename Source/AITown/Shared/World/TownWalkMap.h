#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TownWalkMap.generated.h"

// Both residential maps derive movement collision from the same level data on both peers.
UCLASS()
class UTownWalkMap : public UWorldSubsystem
{
	GENERATED_BODY()
public:
	virtual void OnWorldBeginPlay(UWorld& World) override;
	double LayoutScale() const { return Scale; }
	bool AtShop(FVector Point) const;
	TOptional<FVector> ShopStep;
	bool FindRoute(FVector Start, FVector Goal, TArray<FVector>& Out) const;
	bool IsNearWater(FVector Position, double Radius) const;
private:
	TArray<FBox> Water;
	double Scale = 1.0;
	TArray<FBox> Clearance;
	TSet<FIntPoint> Blocked;
	bool Clear(FVector A, FVector B) const;
};
