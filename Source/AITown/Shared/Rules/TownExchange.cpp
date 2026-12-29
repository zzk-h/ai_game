#include "Shared/Rules/TownMarket.h"

void FTownTalk::OpenPersonal(uint8 Item,const FTownProfile& Buyer,const FString& Name,int64 Version,
	int64 Token,int32 Need,int32 Price,int32 Maximum)
{
	Bid={};
	BuyerName=Name;
	bPersonal=true;
	Bid.Version=Version;
	Bid.Token=Token;
	Bid.Item=Item;
	Budget=Buyer.Coins;
	Ceiling=Maximum;
	if (Price<1 || Price>Maximum || Maximum>9999 || Need<1)
	{
		Bid.Speech=TEXT("暂时没有收购需求");
		return;
	}
	Bid.Offer=Price;
	Bid.Available=FMath::Min3(Need,Buyer.RoomFor(Item),Budget/Price);
	if (!Bid.Available) Bid.Speech=Budget<Price ? TEXT("买家金币不足") : TEXT("买家背包已满");
	else
	{
		Bid.History=FString::Printf(TEXT("%s %d"),*Name,Price);
		Bid.Speech=FString::Printf(TEXT("每份 %d 金，收 %d 份"),Price,Bid.Available);
	}
}

bool TownMarket::Transfer(FTownProfile& Seller, FTownProfile& Buyer,const FTownBid& Bid,int64 Version,int32 Qty)
{
	const uint8 Item=Bid.Item;
	if (&Seller==&Buyer || Seller.Dead() || Buyer.Dead() || (Item!=1 && Item!=2) ||
		Bid.Version!=Version || Bid.bRefused || Bid.Offer<1 || Bid.Offer>9999 ||
		Qty<1 || Qty>Bid.Limit(Seller) || (Bid.Fixed() && Qty!=Bid.LockedCount)) return false;
	auto S=Seller,B=Buyer;
	const int32 Total=Qty*Bid.Offer;
	if (!B.ChangeCoins(-Total) || !S.ChangeCoins(Total) || !S.ChangeItem(Item,-Qty) ||
		!B.ChangeItem(Item,Qty) || !S.IsValid() || !B.IsValid()) return false;
	Seller=MoveTemp(S);
	Buyer=MoveTemp(B);
	return true;
}
