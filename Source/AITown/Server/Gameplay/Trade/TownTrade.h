#pragma once

#include "Server/Core/TownModule.h"
#include "Shared/Rules/TownShop.h"
#include "Shared/Rules/TownRobbery.h"

class ATownCharacter;
class ATownNpcPawn;

struct FTownDemand
{
	int32 Left=0, Price=0, Maximum=0;
};

struct FTownTradeSession
{
	int64 Seller=0, Buyer=0; // Live instance IDs, also invalidated on reload.
	double Expires=0;
	FTownTalk Talk;
};

struct FTownTrade : FTownModule
{
	using FTownModule::FTownModule;
	FTownShopPrices ShopPrices;
	FTownMarketRules MarketRules;
	FTownMarket Market;
	TMap<int64,FTownTradeSession> Sessions;
	TMap<FString,double> Cooldowns;
	TMap<int64,TMap<uint8,FTownDemand>> Demands;
	TMap<int64,FString> Results;
	TMap<int64,FString> History;
	FString SetDemand(ATownNpcPawn& Buyer,uint8 Item,FTownDemand Demand);
	FString DemandInfo(const ATownNpcPawn& A) const;
	FString Describe(const ATownNpcPawn& A) const;
	using FResult = TFunction<void(bool,const FString&)>;
	FString Respond(ATownNpcPawn& A,int32 Count,int32 Ask,int64 Token,FResult Done = {});
	void Close(int64 Seller, const FString& Reason);
	void Interrupt(int64 Instance);
	void TickSessions(double Now);
	using FBidResult=TFunction<void(const FTownBid&,const FString&,bool)>;
	void Negotiate(ATownCharacter& Seller,ATownNpcPawn& Buyer,uint8 Item,int32 Count,int32 Ask,int64 Token,FBidResult Reply);
	void Say(ATownCharacter& A,const FString& Text);
	void Face(ATownCharacter& A,ATownCharacter& B);
	bool HasBuyer();
	int64 NewToken = 0;
	double MarketRetry = 0;
	FTownMerchant Snapshot() const;
	void ApplyMarket(const FTownMarket& Data);
	void TickMarket(double Now);
	bool MarketGM(ATownCharacter& Actor, const FString& Arg);
	void WriteMarket(FTownMerchant Next, ATownCharacter* Sender = nullptr);
	void CommitSale(ATownCharacter& Actor, FTownResident Seller, FTownMerchant Next, int64 Request, FString Receipt,
	                bool bToNPC, TFunction<void(bool,const FString&)> Done = {});
	void Bargain(ATownCharacter& Actor, int64 Request, uint8 Item, int32 Count, int32 Ask, int64 Token);
	void Trade(ATownCharacter& Actor, int64 Request, bool bBuy, uint8 Item, int32 Quantity, int32 Quote, bool bBulk, FResult Done = {});
};
