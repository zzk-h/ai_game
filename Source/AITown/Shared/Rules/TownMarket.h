#pragma once
#include "Shared/Data/TownProfile.h"
#include "TownMarket.generated.h"

struct FTownMarketRules
{
	int32 MinUnits=10,MaxUnits=30,MinPrice=6,MaxPrice=10,Bonus=20,ResaleMinutes=30,RefusalSeconds=60;
	int32 BulkMinimum=10;
	void Load();
};

// Index zero is wheat and index one is fish. No NPC cash or inventory is public.
USTRUCT()
struct FTownBoard
{
	GENERATED_BODY()
	UPROPERTY() int64 Day=0;
	UPROPERTY() int64 Version=0;
	UPROPERTY() int32 Bonus=0;
	UPROPERTY() int32 BulkMinimum=10;
	UPROPERTY() TArray<int32> Units;
	UPROPERTY() TArray<int32> Price;
	int32 Left(uint8 Id) const {return (Id==1 || Id==2) && Units.Num()==2?Units[Id-1]:0;}
	int32 BulkPrice(uint8 Id,uint8 Role) const;
};

struct FTownMarket
{
	FTownBoard Board;
	int32 Cargo[2]={};
	int64 Due=0;
	void Refresh(int64 Day,const FTownMarketRules& Rules);
	FString Encode() const;
	bool Decode(const FString& Raw);
};

USTRUCT()
struct FTownBid
{
	GENERATED_BODY()
	UPROPERTY() int64 Version=0;
	UPROPERTY() int64 Token=0;
	UPROPERTY() uint8 Item=0;
	UPROPERTY() int32 Available=0;
	UPROPERTY() int32 Offer=0;
	UPROPERTY() int32 LockedCount=0;
	UPROPERTY() int32 Rounds=0;
	UPROPERTY() FString Speech;
	UPROPERTY() FString History;
	UPROPERTY() bool bRefused=false;
	bool Fixed() const {return LockedCount>0;}
	int32 Limit(const FTownProfile& P) const {return FMath::Min(P.CountItem(Item),Available);}
};

struct FTownTalk
{
	FTownBid Bid;
	double BlockedUntil=0;
	int32 Ceiling=0;
	int32 Budget=0;
	FString BuyerName=TEXT("阿福");
	bool bPersonal=false;
	void OpenPersonal(uint8 Item,const FTownProfile& Buyer,const FString& Name,int64 Version,int64 Token,
		int32 Need,int32 Price,int32 Maximum);
	void Open(uint8 Item,const struct FTownMerchant& M,int64 Token,int32 Retail);
	bool Quote(int32 Qty,int32 Price);
};

namespace TownMarket
{
	bool Deliver(struct FTownMerchant& M,int64 Now,const FTownMarketRules& Rules);
	bool Transfer(FTownProfile& Seller, FTownProfile& Buyer, const FTownBid& Bid, int64 Version, int32 Qty);
	bool Exchange(FTownProfile& Seller,struct FTownMerchant& M,const FTownBid& Bid,int32 Qty,int64 Now,const FTownMarketRules& Rules);
}
