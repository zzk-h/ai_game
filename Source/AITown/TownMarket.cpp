#include "TownMarket.h"
#include "TownRobbery.h"
#include "Misc/ConfigCacheIni.h"

void FTownMarketRules::Load()
{
	auto Get=[](const TCHAR* Name,int32& V,int32 Lo,int32 Hi){
		GConfig->GetInt(TEXT("TownMarket"),Name,V,GGameIni);
		V=FMath::Clamp(V,Lo,Hi);
	};
	Get(TEXT("BulkMinimum"),BulkMinimum,1,500);
	Get(TEXT("MinUnits"),MinUnits,BulkMinimum,500);Get(TEXT("MaxUnits"),MaxUnits,MinUnits,500);
	Get(TEXT("MinPrice"),MinPrice,2,1000);Get(TEXT("MaxPrice"),MaxPrice,MinPrice,1000);
	Get(TEXT("MerchantBonusPercent"),Bonus,0,200);
	Get(TEXT("ResaleMinutes"),ResaleMinutes,1,1440);
	Get(TEXT("RefusalSeconds"),RefusalSeconds,1,3600);
}

int32 FTownBoard::BulkPrice(uint8 Id,uint8 Role) const
{
	if (Left(Id)<BulkMinimum || Price.Num()!=2) return 0;
	const int32 Base=Price[Id-1];
	return Role==2?int32(int64(Base)*(100+Bonus)/100):Base;
}

void FTownMarket::Refresh(int64 Day,const FTownMarketRules& Rules)
{
	Board.Day=Day;
	Board.Bonus=Rules.Bonus;
	Board.BulkMinimum=Rules.BulkMinimum;
	Board.Price.Reset();Board.Units.Reset();
	for (int I=0;I<2;++I)
	{
		Board.Price.Add(FMath::RandRange(Rules.MinPrice,Rules.MaxPrice));
		Board.Units.Add(FMath::RandRange(Rules.MinUnits,Rules.MaxUnits));
	}
}

FString FTownMarket::Encode() const
{
	if (!Board.Day || Board.Price.Num()!=2 || Board.Units.Num()!=2) return {};
	return FString::Printf(TEXT("%lld,%d,%d,%d,%d,%d,%d,%lld"),Board.Day,Board.Price[0],Board.Price[1],
		Board.Units[0],Board.Units[1],Cargo[0],Cargo[1],Due);
}
bool FTownMarket::Decode(const FString& Raw)
{
	if (Raw.IsEmpty()) return true;
	TArray<FString> Parts;
	Raw.ParseIntoArray(Parts,TEXT(","),false);
	if (Parts.Num()!=8) return false;
	int64 V[8]={};
	for(int I=0;I<8;++I)
		if (!LexTryParseString(V[I],*Parts[I]) || V[I]<0 || (I>0 && I<7 && V[I]>1000)) return false;
	if (!V[0] || !V[1] || !V[2]) return false;
	Board.Day=V[0]; Board.Price={int32(V[1]),int32(V[2])};Board.Units={int32(V[3]),int32(V[4])};
	Cargo[0]=V[5];Cargo[1]=V[6];Due=V[7];
	return true;
}

void FTownTalk::Open(uint8 Item,const FTownMerchant& M,int64 Token,int32 Retail)
{
	Bid=FTownBid{};
	Bid.Version=M.Revision;Bid.Token=Token;Bid.Item=Item;
	const auto& B=M.Market.Board;
	Budget=M.Data.Coins;
	const int32 Gross=B.BulkPrice(Item,M.Data.Profession);
	Ceiling=FMath::Max(0,Gross-1);
	Bid.Offer=Ceiling>Retail?FMath::Max(Retail+1,Gross/2):0;
	const int32 Need=Bid.Offer?FMath::Max(0,B.Left(Item)-M.Data.CountItem(Item)):0;
	Bid.Available=FMath::Min3(Need,M.Data.RoomFor(Item),Budget/FMath::Max(1,Bid.Offer));
	const TCHAR* Name=FTownProfile::ItemName(Item);
	if (!Gross) Bid.Speech=FString::Printf(TEXT("商店今天的%s批量订单已结束，明天再来吧。"),Name);
	else if (!Bid.Offer) Bid.Speech=TEXT("今天的批量价太低，直接卖给商店更合适。");
	else if (!Need) Bid.Speech=FString::Printf(TEXT("这批%s已经够了，等我交完货再来吧。"),Name);
	else if (!Bid.Available) Bid.Speech=Budget<Bid.Offer?TEXT("我手上的金币不够，等我交完货再来吧。"):TEXT("我的背包装不下了。");
	else Bid.Speech=FString::Printf(TEXT("%s我还收 %d 份，先出 %d 金一份。散货也收。"),Name,Bid.Available,Bid.Offer);
	if (Bid.Available) Bid.History=FString::Printf(TEXT("阿福 %d"),Bid.Offer);
}

bool FTownTalk::Quote(int32 Qty,int32 Price)
{
	if (Bid.Fixed() || Bid.bRefused || Qty<1 || Qty>Bid.Available || Price<=Bid.Offer || Price>9999) return false;
	++Bid.Rounds;
	Bid.History+=FString::Printf(TEXT("  ·  你 %d"),Price);
	const int32 Top=FMath::Min(Budget/Qty,FMath::Max(Bid.Offer,Ceiling-(Qty>=3?0:1)));
	// Leave room to trade a second offer before conceding the last gold.
	if (Price<=Top && (Bid.Rounds==2 || Price<Top || Price==Bid.Offer+1))
	{
		Bid.LockedCount=Qty; Bid.Offer=Price;
		Bid.Speech=FString::Printf(TEXT("成交价每份 %d 金，一共 %d 份。你点头我就付钱。"),Price,Qty);
		Bid.History+=TEXT("  ·  谈妥");
	}
	else if (Bid.Rounds==1)
	{
		Bid.Offer=FMath::Min(Top,(Bid.Offer+Top+1)/2);
		Bid.Available=FMath::Min(Bid.Available,Budget/Bid.Offer);
		Bid.History+=FString::Printf(TEXT("  ·  阿福 %d"),Bid.Offer);
		Bid.Speech=FString::Printf(TEXT("这个价太高了。我能出 %d 金一份，再谈一次？"),Bid.Offer);
	}
	else
	{
		Bid.bRefused=true;
		Bid.History+=TEXT("  ·  谢绝");
		Bid.Speech=TEXT("这价我实在接不住，过会儿再谈吧。");
	}
	return true;
}

bool TownMarket::Exchange(FTownProfile& Seller,FTownMerchant& M,const FTownBid& Bid,int32 Qty,int64 Now,const FTownMarketRules& Rules)
{
	const uint8 Id=Bid.Item;
	if ((Id!=1 && Id!=2) || Bid.Version!=M.Revision || Bid.bRefused || Bid.Offer<1 || Bid.Offer>9999 ||
		Qty<1 || Qty>Bid.Limit(Seller) || (Bid.Fixed() && Qty!=Bid.LockedCount) ||
		!M.Market.Board.BulkPrice(Id,M.Data.Profession) || Qty+M.Data.CountItem(Id)>M.Market.Board.Left(Id) || Seller.Dead()) return false;
	auto S=Seller,N=M.Data;
	const int32 Sum=Qty*Bid.Offer;
	if (!N.ChangeCoins(-Sum) || !S.ChangeCoins(Sum) || !S.ChangeItem(Id,-Qty) || !N.ChangeItem(Id,Qty) ||
		!S.IsValid() || !N.IsValid()) return false;
	M.Data=MoveTemp(N); Seller=MoveTemp(S);
	M.Market.Cargo[Id-1]=M.Data.CountItem(Id);
	if (!M.Market.Due) M.Market.Due=Now+Rules.ResaleMinutes;
	return true;
}

bool TownMarket::Deliver(FTownMerchant& M,int64 Now,const FTownMarketRules& Rules)
{
	auto& Market=M.Market;
	if (!Market.Due || Now<Market.Due) return false;
	bool Changed=false;
	for (uint8 Id=1;Id<=2;++Id)
	{
		auto& Held=Market.Cargo[Id-1];
		if (Held>0) Held=M.Data.CountItem(Id);
		const int32 N=FMath::Min(Held,Market.Board.Left(Id));
		if (N<Market.Board.BulkMinimum) continue;
		const int32 Sum=N*Market.Board.BulkPrice(Id,M.Data.Profession);
		if (Sum>0 && M.Data.Coins<=MAX_int32-Sum && M.Data.ChangeItem(Id,-N))
		{
			M.Data.ChangeCoins(Sum); Held-=N; Market.Board.Units[Id-1]-=N; Changed=true;
		}
	}
	Market.Due=Market.Cargo[0]+Market.Cargo[1]?Now+Rules.ResaleMinutes:0;
	return Changed || !Market.Due;
}
