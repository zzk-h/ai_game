#include "Shared/Rules/TownShop.h"
#include "Misc/ConfigCacheIni.h"

bool FTownShopPrices::Load()
{
	Prices.Reset();
	for (const TCHAR* Key : {TEXT("BuyBread"), TEXT("BuyBrioche"), TEXT("SellFish"), TEXT("SellWheat")})
	{
		FString Raw;
		int32 PriceValue = 0;
		if (!GConfig->GetString(TEXT("TownShop"), Key, Raw, GGameIni) ||
			Raw.Len()>9 || !Raw.IsNumeric() || Raw.Contains(TEXT(".")) || !LexTryParseString(PriceValue,*Raw) ||
			PriceValue<1 || PriceValue>TownShop::MaxPrice)
		{
			UE_LOG(LogTemp,Error,TEXT("[Shop] Invalid TownShop.%s; trading disabled"),Key);
			Prices.Reset();
			return false;
		}
		Prices.Add(PriceValue);
	}
	return true;
}

int32 FTownShopPrices::Price(bool bBuy, uint8 Item,bool bBulk) const
{
	if (bBulk) return bBuy?0:Board.BulkPrice(Item,Role);
	if (Prices.Num()!=UE_ARRAY_COUNT(TownShop::Goods)) return 0;
	for (int32 I=bBuy?0:2; I<(bBuy?2:4); ++I)
		if (TownShop::Goods[I]==Item && Prices[I]>0 && Prices[I]<=TownShop::MaxPrice) return Prices[I];
	return 0;
}

int32 FTownShopPrices::Limit(const FTownProfile& P, bool bBuy, uint8 Item,bool bBulk) const
{
	const int32 Unit=Price(bBuy,Item,bBulk);
	if (!Unit) return 0;
	if (bBulk)
	{
		const int32 Max=FMath::Min3(P.CountItem(Item),(MAX_int32-P.Coins)/Unit,Board.Left(Item));
		return Max>=Board.BulkMinimum?Max:0;
	}
	return bBuy ? FMath::Min(P.Coins/Unit,P.RoomFor(Item)) :
		FMath::Min(P.CountItem(Item),(MAX_int32-P.Coins)/Unit);
}

FString FTownShopPrices::Check(const FTownProfile& P, bool bBuy, uint8 Item, int32 Quantity, int32 Quote,bool bBulk) const
{
	if (bBulk)
	{
		if (bBuy || (Item!=1 && Item!=2)) return TEXT("无效的交货请求");
		if (Board.Left(Item)<Board.BulkMinimum) return TEXT("今日已停收");
		if (Quantity<Board.BulkMinimum) return FString::Printf(TEXT("%d 份起交"),Board.BulkMinimum);
		if (Quantity>Board.Left(Item)) return TEXT("订单余量不足");
		if (P.CountItem(Item)<Board.BulkMinimum)
			return FString::Printf(TEXT("还差 %d 份"),Board.BulkMinimum-P.CountItem(Item));
	}
	const int32 Unit=Price(bBuy,Item,bBulk);
	if (!Unit) return TEXT("暂不可交易");
	// Only this item's price affects the quote. Never calculate payment from client input.
	if (Quote!=Unit) return TEXT("价格已更新，请重新确认");
	if (Quantity<1 || Quantity>FTownProfile::Capacity*FTownProfile::StackLimit) return TEXT("数量无效");
	const int32 Total=Unit*Quantity;
	if (bBuy && P.Coins<Total) return TEXT("金币不足");
	if (bBuy && P.RoomFor(Item)<Quantity) return TEXT("背包已满");
	if (!bBuy && P.CountItem(Item)<Quantity) return TEXT("库存不足");
	if (!bBuy && P.Coins>MAX_int32-Total) return TEXT("金币已达上限");
	return {};
}

FString FTownShopPrices::Apply(FTownProfile& P, bool bBuy, uint8 Item, int32 Quantity, int32 Quote,bool bBulk) const
{
	const FString Error=Check(P,bBuy,Item,Quantity,Quote,bBulk);
	if (!Error.IsEmpty()) return Error;
	FTownProfile Next=P;
	if (!Next.ChangeItem(Item,bBuy ? Quantity : -Quantity) ||
		!Next.ChangeCoins(Price(bBuy,Item,bBulk)*(bBuy ? -Quantity : Quantity)) || !Next.IsValid())
		return TEXT("交易失败");
	P=MoveTemp(Next);
	return {};
}
