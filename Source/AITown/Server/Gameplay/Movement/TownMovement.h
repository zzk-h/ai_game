#pragma once

#include "Server/Core/TownModule.h"

class ATownCharacter;
class ATownNpcPawn;
class ATownPlayerController;

enum class ETownGoal : uint8 { Point, Shop, Farm, Lake, Police, Home, Actor };
enum class ETownMoveResult : uint8 { Arrived, Unreachable, Blocked, Interrupted, TargetLost, InvalidState, Cancelled };

struct FTownDestination
{
	ETownGoal Kind = ETownGoal::Point;
	FVector Point = FVector::ZeroVector;
	int64 TargetInstance = 0;
	int32 SiteIndex = INDEX_NONE;
};

struct FTownMovement : FTownModule
{
	using FTownModule::FTownModule;
	int64 MoveTo(ATownNpcPawn& NPC, FTownDestination Goal);
	void Stop(int64 Id, ETownMoveResult Reason = ETownMoveResult::Cancelled);
	bool IsMoving(int64 Id) const;
	void Tick(double Now, float Delta);
	void Shutdown();
	FString Describe(const ATownNpcPawn& NPC) const;
	// Dispatched after iteration. Observers may enqueue the next action safely.
	DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnFinished, int64, int64, ETownMoveResult);
	FOnFinished OnFinished;

private:
	struct FOrder
	{
		int64 Id, Instance, MoveId;
		FTownDestination Goal;
		FVector LastTarget = FVector::ZeroVector;
		FVector End = FVector::ZeroVector;
		int32 Site = INDEX_NONE;
		int32 Retries = 0;
		double CheckAt = 0;
		double SaveAt = 0;
		bool Replan = false;
	};
	struct FCompletion { int64 Id, MoveId; ETownMoveResult Result; };
	int64 Sequence = 0;
	TArray<FOrder> Waiting;
	TMap<int64,FOrder> Active;
	TMap<int64,FCompletion> Last;
	TArray<FCompletion> Finished;
	TMap<int64,double> Dirty;
	bool Allowed(const ATownNpcPawn& NPC) const;
	bool Plan(ATownNpcPawn& NPC, FOrder& Order, TArray<FVector>& Route) const;
	bool Reached(const ATownNpcPawn& NPC, const FOrder& Order) const;
	void Complete(const FOrder& Order, ETownMoveResult Reason);
	void EndActive(int64 Id, ETownMoveResult Reason);
	void Checkpoint(double Now);
	void PublishPaths();
};
