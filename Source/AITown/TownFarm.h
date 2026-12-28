#pragma once

#include "CoreMinimal.h"
#include "TownFarm.generated.h"

namespace TownFarm
{
	// Calendar speed affects growth only.
	inline constexpr double PlantSeconds = 10.0;
	inline constexpr int64 GrowMinutes = 60;
	inline constexpr double Reach = 85.0; // cm from the nearest planting position
	inline constexpr int32 StaminaCost = 1;
	inline constexpr uint8 Wheat = 1;
	inline constexpr int32 Yield = 1;
	inline constexpr double CastSeconds = 10.;
	inline constexpr int64 FishingMinutes = 60;
	inline constexpr double ShoreReach = 142.; // Along the bank, match a nearby fishing site.
	inline constexpr double MaxBankDistance = 42.; // cm to the water, before pawn clearance
	inline constexpr uint8 Fish = 2;
}

UENUM()
enum class ETownSiteStage : uint8 { Empty, Working, Waiting, Ready };

USTRUCT()
struct FTownPlot
{
	GENERATED_BODY()
	UPROPERTY() ETownSiteStage Stage = ETownSiteStage::Empty;
	UPROPERTY() FString OwnerName;
    UPROPERTY() TObjectPtr<class ATownCharacter> ActiveWorker=nullptr;
	UPROPERTY() int64 ReadyMinute = 0;
};

struct FTownBed
{
	bool bFishing = false;
	TWeakObjectPtr<class ATownNetView> Net;
	double Duration() const { return bFishing ? TownFarm::CastSeconds : TownFarm::PlantSeconds; }
	double Radius() const { return bFishing ? TownFarm::ShoreReach : TownFarm::Reach; }
	TWeakObjectPtr<class ATownScenery> Actor;
	TArray<FVector> Roots;
	FVector Center = FVector::ZeroVector;
	FBox Bounds{ForceInit};
	ETownSiteStage Shown = ETownSiteStage::Empty;
	double DistanceSquared(FVector Position) const;
};
