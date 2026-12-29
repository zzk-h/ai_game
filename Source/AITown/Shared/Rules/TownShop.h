#pragma once
#include "Shared/Data/TownProfile.h"
#include "Shared/Rules/TownMarket.h"
#include "TownShop.generated.h"

namespace TownShop
{
	// Stable inventory IDs. The order here also matches the 2x2 goods atlas.
	inline constexpr uint8 Goods[] = {3,4,2,1};
	inline constexpr uint8 Item(bool bBuy, int32 Row) { return Goods[(bBuy ? 0 : 2) + Row]; }
	inline constexpr int32 MaxPrice = MAX_int32 / (FTownProfile::StackLimit * FTownProfile::Capacity);
}

USTRUCT()
struct FTownShopPrices
{
	GENERATED_BODY()
	UPROPERTY() TArray<int32> Prices;
	UPROPERTY() FTownBoard Board;
	UPROPERTY() uint8 Role=255;
	bool Load();
	int32 Price(bool bBuy, uint8 Item,bool bBulk=false) const;
	int32 Limit(const FTownProfile& P, bool bBuy, uint8 Item,bool bBulk=false) const;
	FString Check(const FTownProfile& P, bool bBuy, uint8 Item, int32 Quantity, int32 Quote,bool bBulk=false) const;
	FString Apply(FTownProfile& P, bool bBuy, uint8 Item, int32 Quantity, int32 Quote,bool bBulk=false) const;
};
