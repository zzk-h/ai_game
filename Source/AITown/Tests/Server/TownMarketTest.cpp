#include "Shared/Rules/TownRobbery.h"
#include "Shared/Rules/TownShop.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownMarketTest,"AITown.Server.Market",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)
bool FTownMarketTest::RunTest(const FString& Parameters)
{
	FTownMarketRules Rules;
	auto M=FTownMerchant::Initial();
	auto& Market=M.Market;
	Market.Refresh(11,Rules);
	auto& B=Market.Board;
	TestTrue(TEXT("Daily range"),B.Left(1)>=10 && B.Left(1)<=30 && B.Price[1]>=6 && B.Price[1]<=10);
	B.Price={8,10}; B.Units={20,20};
	TestTrue(TEXT("Bulk bonus"),B.BulkPrice(2,0)==10 && B.BulkPrice(2,2)==12 && B.BulkPrice(1,2)==9);
	FTownTalk T;
	T.Open(2,M,1,5);
	TestTrue(TEXT("Budget and opening"),T.Bid.Available==8 && T.Bid.Offer==6);
	TestTrue(TEXT("Counter"),T.Quote(2,12) && T.Bid.Offer==8 && T.Bid.Rounds==1);
	auto Rejected=T;
	TestTrue(TEXT("Second refusal"),Rejected.Quote(2,12) && Rejected.Bid.bRefused && !Rejected.Quote(2,9));
	TestTrue(TEXT("Agreed"),T.Quote(2,9) && T.Bid.Fixed());
	auto P=FTownProfile::Create();
	P.ChangeItem(2,5);
	TestFalse(TEXT("Cannot change agreed count"),TownMarket::Exchange(P,M,T.Bid,1,10,Rules));
	TestTrue(TEXT("Sale"),TownMarket::Exchange(P,M,T.Bid,2,10,Rules));
	TestTrue(TEXT("Cash and goods conserved"),P.Coins==38 && M.Data.Coins==32 && P.CountItem(2)==3 && M.Data.CountItem(2)==5 && P.Stamina==5);
	++M.Revision;
	TestFalse(TEXT("Stale bid"),TownMarket::Exchange(P,M,T.Bid,2,12,Rules));
	FTownMarket Loaded;
	TestTrue(TEXT("Persistence"),Loaded.Decode(Market.Encode()) && Loaded.Cargo[1]==5 && Loaded.Due==40 && Loaded.Board.Left(2)==20);
	TestFalse(TEXT("Too early"),TownMarket::Deliver(M,39,Rules));
	TestFalse(TEXT("Five fish and five wheat do not combine"),TownMarket::Deliver(M,40,Rules));
	TestTrue(TEXT("Partial batch unchanged"),M.Data.Coins==32 && B.Left(2)==20 && M.Data.CountItem(2)==5);
	P.ChangeItem(2,2);
	T.Open(2,M,2,5);
	TestTrue(TEXT("Second purchase"),TownMarket::Exchange(P,M,T.Bid,5,41,Rules));
	TestTrue(TEXT("Delivery"),TownMarket::Deliver(M,70,Rules) && M.Data.Coins==122 && B.Left(2)==10 && M.Data.CountItem(2)==0);
	TestFalse(TEXT("No duplicate"),TownMarket::Deliver(M,71,Rules));
	B.Units[1]=9;
	T.Open(2,M,3,5);
	TestTrue(TEXT("Short order closed"),T.Bid.Available==0 && B.BulkPrice(2,2)==0);
	M.Data.Coins=0;
	T.Open(1,M,4,5);
	TestTrue(TEXT("Empty wallet"),T.Bid.Available==0);
	FTownShopPrices Shop;
	Shop.Prices={5,10,5,5};
	Shop.Board=B;Shop.Role=2;
	auto S=FTownProfile::Create();S.Profession=2;
	S.ChangeItem(1,20);S.ChangeItem(2,10);
	TestTrue(TEXT("Small sale always five"),Shop.Apply(S,false,2,1,5).IsEmpty() && S.Coins==25);
	TestFalse(TEXT("No bulk price in small sale"),Shop.Apply(S,false,1,1,9).IsEmpty());
	TestFalse(TEXT("Nine insufficient"),Shop.Apply(S,false,1,9,9,true).IsEmpty());
	TestFalse(TEXT("Order below threshold"),Shop.Apply(S,false,2,10,12,true).IsEmpty());
	TestFalse(TEXT("Mixed mode invalid"),Shop.Apply(S,true,3,10,5,true).IsEmpty());
	TestTrue(TEXT("Eleven merchant wheat"),Shop.Apply(S,false,1,11,9,true).IsEmpty() && S.Coins==124);
	TestTrue(TEXT("Retail remaining"),Shop.Apply(S,false,1,9,5).IsEmpty() && S.Coins==169);
	Shop.Role=0;S.Profession=0;S.ChangeItem(1,10);
	TestTrue(TEXT("Ten nonmerchant wheat"),Shop.Apply(S,false,1,10,8,true).IsEmpty() && S.Coins==249);
	return true;
}
#endif
