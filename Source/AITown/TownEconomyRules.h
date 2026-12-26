#pragma once

#include "CoreMinimal.h"
#include "TownEconomyTypes.h"

/** Confirmed timed-production defaults. Durations are overridable by server command line for tuning/tests. */
namespace TownEconomyRules
{
	inline constexpr int32 StartingCoins = 120;
	inline constexpr int32 NumItems = 8;
	inline constexpr int32 NumOrdinaryFoods = 3;
	inline constexpr int32 NumPremiumFoods = 3;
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
		ETownItemCategory Category;
		int32 BuyPrice;
		int32 SellPrice;
	};
	inline const FItemDef GItems[NumItems] = {
		{ETownItem::Rice, TEXT("水稻"), ETownItemCategory::Produce, 0, 6},
		{ETownItem::PlainFish, TEXT("普通鱼"), ETownItemCategory::Produce, 0, 5},
		{ETownItem::RiceBall, TEXT("饭团"), ETownItemCategory::OrdinaryFood, 6, 0},
		{ETownItem::Bread, TEXT("面包"), ETownItemCategory::OrdinaryFood, 8, 0},
		{ETownItem::CornSoup, TEXT("玉米浓汤"), ETownItemCategory::OrdinaryFood, 10, 0},
		{ETownItem::CreamCake, TEXT("奶油蛋糕"), ETownItemCategory::PremiumFood, 24, 0},
		{ETownItem::HoneyRoastMeat, TEXT("蜂蜜烤肉"), ETownItemCategory::PremiumFood, 32, 0},
		{ETownItem::PanSearedFishSteak, TEXT("香煎鱼排"), ETownItemCategory::PremiumFood, 40, 0},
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
