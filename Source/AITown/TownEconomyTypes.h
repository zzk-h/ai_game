#pragma once

#include "CoreMinimal.h"
#include "TownEconomyTypes.generated.h"

/** Confirmed prototype catalog: rice first, one ordinary fish; no seeds in the new production loop. */
UENUM()
enum class ETownItem : uint8
{
	Rice,
	PlainFish,
	RiceBall,
	Bread,
	CornSoup,
	CreamCake,
	HoneyRoastMeat,
	PanSearedFishSteak,
	Count
};

/** Shop catalog grouping. Produce is sold to the shop; food is purchase-only in this slice. */
UENUM()
enum class ETownItemCategory : uint8
{
	Produce,
	OrdinaryFood,
	PremiumFood
};

UENUM()
enum class ETownProductType : uint8
{
	None,
	Rice
};

/** Replicated on the player pawn so every observer can play the matching work animation. */
UENUM()
enum class ETownPlayerWorkState : uint8
{
	Idle,
	Planting,
	Fishing
};

/** Player intent only: never carries balances, rewards, owner, timestamps or prices. */
UENUM()
enum class ETownEconomyAction : uint8
{
	BeginPlantRice,
	BeginFishing,
	CancelWork,
	HarvestRice,
	CollectFish,
	SellRice,
	SellPlainFish,
	BuyRiceBall,
	BuyBread,
	BuyCornSoup,
	BuyCreamCake,
	BuyHoneyRoastMeat,
	BuyPanSearedFishSteak
};

/** Owner-only replicated wallet, 8-slot inventory (2 produce + 6 foods) and current timed work state. */
USTRUCT()
struct FTownPlayerEconomyView
{
	GENERATED_BODY()

	UPROPERTY() int32 Coins = 0;
	UPROPERTY() TArray<int32> Items;
	UPROPERTY() FString AccountKey;
	UPROPERTY() ETownPlayerWorkState WorkState = ETownPlayerWorkState::Idle;
	UPROPERTY() int32 WorkTarget = INDEX_NONE;
	UPROPERTY() int32 WorkStartTick = 0;
	UPROPERTY() int32 WorkEndTick = 0;
	UPROPERTY() int32 Revision = 0;
};

/**
 * A player-owned rice paddy.  OwnerAccount is reserved at BeginPlant success;
 * Crop becomes Rice only when the 3s work atomically completes.  ReadyTick is
 * the earliest fixed tick at which only that owner may harvest.
 */
USTRUCT()
struct FTownPlotSnapshot
{
	GENERATED_BODY()

	UPROPERTY() ETownProductType Crop = ETownProductType::None;
	UPROPERTY() FString OwnerAccount;
	UPROPERTY() FString OwnerDisplayName;
	UPROPERTY() int32 CompletedTick = 0;
	UPROPERTY() int32 ReadyTick = 0;
	UPROPERTY() int32 Revision = 0;
};

/** One fishing spot is also one globally exclusive owner slot. Fish appears only after work completes. */
USTRUCT()
struct FTownFishingSpotSnapshot
{
	GENERATED_BODY()

	UPROPERTY() FString OwnerAccount;
	UPROPERTY() FString OwnerDisplayName;
	UPROPERTY() int32 CompletedTick = 0;
	UPROPERTY() int32 ReadyTick = 0;
	UPROPERTY() int32 Revision = 0;
};

/** Public world state replicated to every client (no private wallet or request cache here). */
USTRUCT()
struct FTownEconomyWorldView
{
	GENERATED_BODY()

	UPROPERTY() TArray<FTownPlotSnapshot> Plots;
	UPROPERTY() TArray<FTownFishingSpotSnapshot> FishingSpots;
	UPROPERTY() int32 Revision = 0;
};
