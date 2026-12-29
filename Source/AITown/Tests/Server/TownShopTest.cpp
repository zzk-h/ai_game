#include "Shared/Rules/TownShop.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownShopTest, "AITown.Server.Shop",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FTownShopTest::RunTest(const FString& Parameters)
{
	FTownShopPrices Shop;
	TestTrue(TEXT("Read server prices"),Shop.Load());
	Shop.Prices={5,10,5,5};
	auto P=FTownProfile::Create();
	TestEqual(TEXT("Affordable"),Shop.Limit(P,true,4),2);
	TestTrue(TEXT("Wrong quote"),!Shop.Apply(P,true,4,1,1).IsEmpty());
	TestTrue(TEXT("Negative quantity"),!Shop.Apply(P,true,3,-1,5).IsEmpty());
	TestTrue(TEXT("Overflow quantity"),!Shop.Apply(P,true,3,MAX_int32,5).IsEmpty());
	TestTrue(TEXT("Cannot buy fish"),!Shop.Apply(P,true,2,1,5).IsEmpty());
	TestTrue(TEXT("Rejected writes leave bag and coins intact"),P.Coins==20 && P.Bag.IsEmpty());
	TestTrue(TEXT("Buy two brioche"),Shop.Apply(P,true,4,2,10).IsEmpty() && P.Coins==0 && P.CountItem(4)==2);
	TestTrue(TEXT("Cannot resell"),!Shop.Apply(P,false,4,1,10).IsEmpty());
	TestTrue(TEXT("No coins"),!Shop.Apply(P,true,3,1,5).IsEmpty() && P.CountItem(3)==0);
	P.ChangeItem(2,3);
	TestTrue(TEXT("Sell two fish"),Shop.Apply(P,false,2,2,5).IsEmpty() && P.Coins==10 && P.CountItem(2)==1);
	TestTrue(TEXT("No oversell"),!Shop.Apply(P,false,2,2,5).IsEmpty() && P.Coins==10 && P.CountItem(2)==1);
	P.ChangeItem(1,6*99);
	TestTrue(TEXT("No room"),!Shop.Apply(P,true,3,1,5).IsEmpty() && P.Coins==10);
	TestTrue(TEXT("Can fill existing stack"),Shop.Apply(P,true,4,1,10).IsEmpty() && P.CountItem(4)==3);
	Shop.Prices[3]=7;
	TestTrue(TEXT("Price from config"),Shop.Apply(P,false,1,99,7).IsEmpty() && P.Coins==693);
	P.Coins=MAX_int32;
	TestTrue(TEXT("Coin overflow"),!Shop.Apply(P,false,2,1,5).IsEmpty() && P.CountItem(2)==1);
	return true;
}
#endif
