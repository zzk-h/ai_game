#include "Shared/Data/TownProfile.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownMealsTest,"AITown.Server.Meals",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FTownMealsTest::RunTest(const FString& Parameters)
{
	const FTownMealRules Rules;
	auto At=[&](int M){return Rules.At(M);};
	TestTrue(TEXT("Endpoints"),At(359).Id==0 && At(360).Id==1 && At(659).Id==1 && At(660).Id==2 &&
		At(1020).Id==3 && At(1439).Id==3 && At(1440).Id==0 && At(1800).Id==4);
	auto P=FTownProfile::Create();
	auto& M=P.Meals;
	P.ChangeItem(3,2); P.ChangeItem(4,1);
	M.Join(At(480),Rules);
	TestTrue(TEXT("Reject material"),!TownMeals::Eat(P,At(480),2,0,1).IsEmpty());
	TestTrue(TEXT("Reject missing choice"),!TownMeals::Eat(P,At(480),4,0,1).IsEmpty() && P.CountItem(4)==1);
	TestTrue(TEXT("Breakfast"),TownMeals::Eat(P,At(659),3,0,1).IsEmpty() && P.CountItem(3)==1);
	TestTrue(TEXT("Same meal denied"),!TownMeals::Eat(P,At(659),3,0,1).IsEmpty() && P.CountItem(3)==1);
	M.Settle(At(660));
	TestTrue(TEXT("Expired request denied"),!TownMeals::Eat(P,At(660),3,0,1).IsEmpty());
	TestTrue(TEXT("Settled exactly once"),!M.Settle(At(660)) && M.Missed==0);
	M.Settle(At(1020));
	TestTrue(TEXT("Miss lunch"),M.Missed==1 && M.Effective(8,1,Rules,1020)==6);
	TestTrue(TEXT("Dinner removes hunger"),TownMeals::Eat(P,At(1020),4,2,3).IsEmpty() && M.Missed==0 &&
		P.CountItem(4)==0 && M.Effective(12,2,Rules,1020)==14 && M.Effective(19,2,Rules,1020)==20);
	M.Settle(At(1440));
	TestTrue(TEXT("Bonus overnight"),M.Effective(12,2,Rules,1799)==14 && M.Effective(12,2,Rules,1800)==12);
	FTownMeals Reload;
	TestTrue(TEXT("Roundtrip"),Reload.Decode(M.Encode()) && Reload.Fed==3 && Reload.Until==1800 && Reload.Bonus==2);
	Reload.Join(At(4000),Rules);
	TestTrue(TEXT("Offline"),Reload.Missed==0 && !Reload.Bonus && !Reload.Settle(At(4000)));
	M.Settle(At(2460));
	TestTrue(TEXT("Skip two windows"),M.Missed==2 && M.Effective(2,1,Rules,2460)==1);
	M.Settle(At(2880));
	TestTrue(TEXT("Death"),M.Dead() && !TownMeals::Eat(P,At(3240),3,0,7).IsEmpty() && P.CountItem(3)==1);
	FTownMeals Late;
	Late.Join(At(601),Rules);
	Late.Settle(At(660)); Late.Join(At(1019),Rules); Late.Settle(At(1020));
	TestTrue(TEXT("Late arrival once only"),Late.Missed==1 && Late.Grace==1);
	FTownMeals Edge;
	Edge.Join(At(600),Rules); Edge.Settle(At(660)); Edge.Join(At(1440),Rules);
	TestTrue(TEXT("No grace with exactly an hour left, streak frozen offline"),Edge.Missed==1);
	TestTrue(TEXT("Malformed save rejected"),!Reload.Decode(TEXT("[1,0,0,0,4,9,0]")));
	return true;
}
#endif
