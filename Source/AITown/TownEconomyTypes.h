#pragma once

#include "CoreMinimal.h"
#include "TownEconomyTypes.generated.h"

/** Stable item ids; array indexes in the player's authoritative inventory. */
UENUM()
enum class ETownItem : uint8
{
	WheatSeed,
	CarrotSeed,
	Wheat,
	Carrot,
	Crucian,
	Carp,
	GoldenFish,
	Count
};

UENUM()
enum class ETownCropType : uint8
{
	None,
	Wheat,
	Carrot
};

UENUM()
enum class ETownFishingPhase : uint8
{
	Idle,
	Waiting,
	Biting,
	Cooldown
};

/** Player intent only. It never carries coins, prices, rewards, or ownership. */
UENUM()
enum class ETownEconomyAction : uint8
{
	BuyWheatSeed,
	BuyCarrotSeed,
	SellWheat,
	SellCarrot,
	SellCrucian,
	SellCarp,
	SellGoldenFish,
	PlantWheat,
	PlantCarrot,
	Harvest,
	CastLine,
	Reel
};

/** Owner-only replicated wallet/inventory/fishing view. All fields are server written. */
USTRUCT()
struct FTownPlayerEconomyView
{
	GENERATED_BODY()

	UPROPERTY() int32 Coins = 0;
	UPROPERTY() TArray<int32> Items;
	UPROPERTY() ETownFishingPhase FishingPhase = ETownFishingPhase::Idle;
	UPROPERTY() int32 FishingSpot = INDEX_NONE;
	UPROPERTY() int32 LastCatchItem = INDEX_NONE;
	UPROPERTY() int32 Revision = 0;
};

/** One of the shared field plots. Timing is in authoritative 20 Hz server ticks. */
USTRUCT()
struct FTownPlotSnapshot
{
	GENERATED_BODY()

	UPROPERTY() ETownCropType Crop = ETownCropType::None;
	UPROPERTY() int32 StartedTick = 0;
	UPROPERTY() int32 MatureTick = 0;
	UPROPERTY() int32 Revision = 0;
};

/** Public world state replicated on GameState to every client. */
USTRUCT()
struct FTownEconomyWorldView
{
	GENERATED_BODY()

	UPROPERTY() TArray<FTownPlotSnapshot> Plots;
	UPROPERTY() int32 Revision = 0;
};
