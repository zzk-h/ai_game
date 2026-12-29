#include "Shared/Data/TownProfile.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownProfileTest, "AITown.Server.Profile",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FTownProfileTest::RunTest(const FString& Parameters)
{
	for (int32 I = 0; I < 200; ++I)
	{
		const auto New = FTownProfile::Create();
		if (!New.IsValid() || New.Skill + New.Power != 20 || New.Hearts != 3 || New.Coins != 20 || New.Stamina != 5 || New.Bag.Num())
		{
			AddError(TEXT("Invalid initial profile"));
			return false;
		}
	}
	auto P = FTownProfile::Create();
	TestTrue(TEXT("Spend stamina"), P.SpendStamina(2) && P.Stamina == 3);
	TestTrue(TEXT("Invalid cost or overdraft"), !P.SpendStamina(0) && !P.SpendStamina(-1) && !P.SpendStamina(4) && P.Stamina == 3);
	TestTrue(TEXT("Exhaustion"), P.SpendStamina(3) && P.IsValid() && !P.SpendStamina(1) && P.Stamina == 0);
	P.Stamina = 6;
	TestFalse(TEXT("Stamina capped"), P.IsValid());
	P.Stamina = FTownProfile::MaxStamina;
	TestTrue(TEXT("Partial stack"), P.ChangeItem(1, 98) && P.ChangeItem(1, 3) && P.Bag.Num() == 2 && P.Bag[1].Count == 2);
	TestTrue(TEXT("Mixed stacks"), P.ChangeItem(2, 594) && P.Bag.Num() == 8);
	TestTrue(TEXT("No partial add on overflow"), !P.ChangeItem(1,98) && P.CountItem(1) == 101);
	TestTrue(TEXT("Reject unknown items and overdraft"), !P.ChangeItem(255,1) && !P.ChangeItem(1,-102) && P.CountItem(1) == 101);
	TestTrue(TEXT("Remove last stack"), P.ChangeItem(1,-101) && P.CountItem(1) == 0 && P.CountItem(2) == 594);
	TestTrue(TEXT("Empty"), P.ChangeItem(2,-594) && P.Bag.IsEmpty());
	TestTrue(TEXT("Coin bounds"), !P.ChangeCoins(-21) && !P.ChangeCoins(MAX_int32) && P.Coins == 20 && P.ChangeCoins(-20) && P.Coins == 0);
	P.Power++;
	TestFalse(TEXT("Reject invalid attribute budget"), P.IsValid());
	return true;
}
#endif
