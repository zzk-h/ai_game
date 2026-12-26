#pragma once

#include "CoreMinimal.h"
#include "TownEconomyTypes.h"

/** Confirmed timed-production defaults. Durations are overridable by server command line for tuning/tests. */
namespace TownEconomyRules
{
	inline constexpr int32 StartingCoins = 120;
	inline constexpr int32 NumItems = 2;
	inline constexpr int32 NumPlots = 6;
	inline constexpr int32 NumFishingSpots = 2;

	inline constexpr int32 PlantingDurationTicks = 60; // 3 real seconds at 20 Hz
	inline constexpr int32 FishingDurationTicks = 60;  // 3 real seconds at 20 Hz
	inline constexpr int32 ProductWaitTicks = 2400;    // tunable demo "next production day" = 120 real seconds

	inline constexpr float PlotUseRadiusCm = 230.0f;
	inline constexpr float FishingUseRadiusCm = 240.0f;
	inline constexpr float ShopUseRadiusCm = 330.0f;
	inline constexpr float WorkMoveCancelCm = 25.0f;
	inline constexpr double ActionPendingTimeoutSeconds = 3.0;

	struct FItemDef
	{
		ETownItem Item;
		const TCHAR* Name;
		int32 SellPrice;
	};
	inline const FItemDef GItems[NumItems] = {
		{ETownItem::Rice, TEXT("水稻"), 6},
		{ETownItem::PlainFish, TEXT("普通鱼"), 5},
	};
	inline int32 Index(ETownItem Item) { return static_cast<int32>(Item); }
	inline const FItemDef& Def(ETownItem Item) { return GItems[Index(Item)]; }

	// Existing six player-field cells in the north-west grain area.
	inline const FVector GPlotLocations[NumPlots] = {
		FVector(-500.0, -519.6, 0.0), FVector(-700.0, -519.6, 0.0),
		FVector(-600.0, -346.4, 0.0), FVector(-800.0, -346.4, 0.0),
		FVector(-700.0, -173.2, 0.0), FVector(-900.0, -173.2, 0.0),
	};
	// Reachable authored road tiles on the lakeside; fish floats at the paired water location.
	inline const FVector GFishingStands[NumFishingSpots] = {
		FVector(-500.0, 173.2, 0.0), FVector(-400.0, 346.4, 0.0),
	};
	inline const FVector GFishingBuoys[NumFishingSpots] = {
		FVector(-600.0, 346.4, 0.0), FVector(-500.0, 519.6, 0.0),
	};
	inline const FVector GShopPoint(100.0, 200.0, 0.0);
}
