#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "TownEconomyRules.h"
#include "TownEconomy.generated.h"

class ATownPlayerController;
class ATownGameState;

/** Result of one idempotent economy intent; kept in the session for duplicate RequestIds. */
struct FTownEconomyAck
{
	bool bAccepted = false;
	FString Code;
	FString Message;
	int32 Revision = 0;
	int32 DeltaCoins = 0;
	int32 ItemIndex = INDEX_NONE;
	int32 DeltaItem = 0;
};

/**
 * Server-only authoritative player livelihood:
 *   per-account wallet/inventory, shared crops growing on fixed server ticks,
 *   fishing cast/bite/reel, and the central shop's buy/sell rules.
 * It is owned by UTownWorldRuntime and is never replicated as an object;
 * only filtered views are published through GameState/PlayerController.
 */
UCLASS()
class AITOWN_API UTownEconomy : public UObject
{
	GENERATED_BODY()

public:
	void Initialize(UWorld* InWorld, int64 StartGameSeconds);
	void TickEconomy(int64 ServerTick);
	void Shutdown();

	void RegisterPlayer(ATownPlayerController* PC, const FString& AccountKey);
	void UnregisterPlayer(ATownPlayerController* PC);
	FTownEconomyAck HandleAction(ATownPlayerController* PC, ETownEconomyAction Action, int32 TargetIndex, const FGuid& RequestId);

	int32 GetAcceptedCount() const { return AcceptedCount; }
	int32 GetRejectedCount() const { return RejectedCount; }
	int32 GetReplayCount() const { return ReplayCount; }
	int32 GetWorkCompletedCount() const { return WorkCompletedCount; }
	int32 GetWorkCancelledCount() const { return WorkCancelledCount; }
	int32 GetTrackedAccountCount() const { return Players.Num(); }
	int32 GetWorldRevision() const { return WorldView.Revision; }
	bool GetPlayerViewCopy(const FString& AccountKey, FTownPlayerEconomyView& OutView) const;

private:
	struct FPlayerRecord
	{
		FString AccountKey;
		TWeakObjectPtr<ATownPlayerController> Owner;
		FTownPlayerEconomyView View;
		TMap<FGuid, FTownEconomyAck> Acks;
		FString DisplayName;
		FVector WorkOrigin = FVector::ZeroVector;
		int32 AcceptedCount = 0;
		int32 RejectedCount = 0;
	};

	FPlayerRecord* FindByOwner(const ATownPlayerController* PC);
	const FPlayerRecord* FindByOwner(const ATownPlayerController* PC) const;
	void PushPlayer(FPlayerRecord& Record);
	void PublishWorld();
	FTownEconomyAck Reject(const TCHAR* Code, const FString& Message, FPlayerRecord& Record);
	FTownEconomyAck Accept(FPlayerRecord& Record, const TCHAR* Code, const FString& Message);
	void LogAction(const TCHAR* Outcome, const FString& AccountKey, ETownEconomyAction Action, int32 Target, const FTownEconomyAck& Ack) const;

	UPROPERTY()
	TObjectPtr<UWorld> World;

	TArray<FPlayerRecord> Players;
	TMap<FString, int32> PlayerIndexByKey;
	FTownEconomyWorldView WorldView;
	int32 AcceptedCount = 0;
	int32 RejectedCount = 0;
	int32 ReplayCount = 0;
	int32 LastServerTick = 0;
	int32 PlantingTicks = TownEconomyRules::PlantingDurationTicks;
	int32 FishingTicks = TownEconomyRules::FishingDurationTicks;
	int32 ProductWaitTicks = TownEconomyRules::ProductWaitTicks;
	int32 WorkCompletedCount = 0;
	int32 WorkCancelledCount = 0;
	bool bInitialized = false;
};
