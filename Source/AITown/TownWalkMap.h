#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TownWalkMap.generated.h"

// Residential v3 has decorative meshes only. Derive the same collision on both peers.
UCLASS()
class UTownWalkMap : public UWorldSubsystem
{
	GENERATED_BODY()
public:
	virtual void OnWorldBeginPlay(UWorld& World) override;
	bool FindRoute(FVector Start, FVector Goal, TArray<FVector>& Out) const;
private:
	TArray<FBox> Clearance;
	TSet<FIntPoint> Blocked;
	bool Clear(FVector A, FVector B) const;
};
