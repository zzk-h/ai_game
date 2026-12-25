#pragma once

#include "CoreMinimal.h"
#include "TownEconomyTypes.h"

/** Confirmed MVP balance and world anchors. Values are integers in the authoritative rules. */
namespace TownEconomyRules
{
	inline constexpr int32 StartingCoins = 120;
	inline constexpr int32 NumItems = 7;
	inline constexpr int32 NumPlots = 6;
	inline constexpr int32 NumFishingSpots = 2;

	inline constexpr int32 WheatGrowTicks = 1200;   // 60 real seconds at 20 Hz
	inline constexpr int32 CarrotGrowTicks = 1800;  // 90 real seconds at 20 Hz
	inline constexpr int32 WheatYield = 2;
	inline constexpr int32 CarrotYield = 3;

	inline constexpr int32 BiteWaitMinTicks = 40;   // 2.0 real seconds
	inline constexpr int32 BiteWaitMaxTicks = 80;   // 4.0 real seconds
	inline constexpr int32 HookWindowTicks = 30;    // 1.5 real seconds
	inline constexpr int32 ReelCooldownTicks = 30;  // 1.5 real seconds

	inline constexpr float PlotUseRadiusCm = 230.0f;
	inline constexpr float FishingUseRadiusCm = 240.0f;
	inline constexpr float ShopUseRadiusCm = 330.0f;

	struct FItemDef
	{
		ETownItem Item;
		const TCHAR* Name;
		int32 BuyPrice;
		int32 SellPrice;
	};

	inline const FItemDef GItems[NumItems] = {
		{ETownItem::WheatSeed, TEXT("小麦种子"), 3, 0},
		{ETownItem::CarrotSeed, TEXT("胡萝卜种子"), 5, 0},
		{ETownItem::Wheat, TEXT("小麦"), 0, 6},
		{ETownItem::Carrot, TEXT("胡萝卜"), 0, 6},
		{ETownItem::Crucian, TEXT("鲫鱼"), 0, 5},
		{ETownItem::Carp, TEXT("鲤鱼"), 0, 8},
		{ETownItem::GoldenFish, TEXT("金鳞鱼"), 0, 20},
	};

	inline int32 Index(ETownItem Item) { return static_cast<int32>(Item); }
	inline const FItemDef& Def(ETownItem Item) { return GItems[Index(Item)]; }

	// Six of the authored north-west grain cells become the shared plots. They are
	// on the existing gold field, away from buildings, and remain walkable.
	inline const FVector GPlotLocations[NumPlots] = {
		FVector(-500.0, -519.6, 0.0),
		FVector(-700.0, -519.6, 0.0),
		FVector(-600.0, -346.4, 0.0),
		FVector(-800.0, -346.4, 0.0),
		FVector(-700.0, -173.2, 0.0),
		FVector(-900.0, -173.2, 0.0),
	};

	// Stand points are on authored lakeside road tiles; buoys float visually on
	// the adjacent water cells. The interaction check uses the reachable stand.
	inline const FVector GFishingStands[NumFishingSpots] = {
		FVector(-500.0, 173.2, 0.0),
		FVector(-400.0, 346.4, 0.0),
	};
	inline const FVector GFishingBuoys[NumFishingSpots] = {
		FVector(-600.0, 346.4, 0.0),
		FVector(-500.0, 519.6, 0.0),
	};

	inline const FVector GShopPoint(100.0, 200.0, 0.0);
	inline const FVector GHudWheatColor(0.93f, 0.68f, 0.22f);
	inline const FVector GHudCarrotColor(0.95f, 0.45f, 0.14f);
}
