#include "Shared/Rules/TownRobbery.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownRaidTest, "AITown.Server.Robbery",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FTownRaidTest::RunTest(const FString& Parameters)
{
	const FTownRobRules Rules;
	TestEqual(TEXT("Even fight"),Rules.Odds(8,8,0),50);
	TestEqual(TEXT("Bandit bonus"),Rules.Odds(8,8,4),60);
	TestEqual(TEXT("Ceiling"),Rules.Odds(19,1,4),90);
	TestEqual(TEXT("Floor"),Rules.Odds(1,19,1),10);
	FTownRaid Initial;
	Initial.Attacker.Profile=FTownProfile::Create();
	Initial.Defender.Profile=FTownMerchant::Initial().Data;
	auto Win=Initial;
	TestTrue(TEXT("Win"),Win.Prepare(Rules,true).IsEmpty() && Win.Id.IsValid());
	const auto& P=Win.Attacker.Profile;
	const auto& N=Win.Defender.Profile;
	TestTrue(TEXT("Conserve gold"),P.Coins==45 && N.Coins==25);
	TestTrue(TEXT("Conserve goods"),P.CountItem(1)==2 && N.CountItem(1)==3 && P.CountItem(2)==1 && N.CountItem(2)==2);
	TestTrue(TEXT("Bread stays"),N.CountItem(3)==2 && P.CountItem(3)==0);
	TestTrue(TEXT("Win costs"),P.Stamina==4 && P.Crimes==1 && !P.Dead());
	auto Loss=Initial;
	TestTrue(TEXT("Capture"),Loss.Prepare(Rules,false).IsEmpty() && Loss.Attacker.Profile.bArrested && Loss.Attacker.Profile.Dead());
	TestTrue(TEXT("No loot on loss"),Loss.Defender.Profile.Coins==50 && Loss.Attacker.Profile.Coins==20 && Loss.Attacker.Profile.Stamina==4);
	TestFalse(TEXT("Cannot rob when dead"),Loss.Prepare(Rules,true).IsEmpty());
	auto Empty=Initial;
	Empty.Attacker.Profile.Stamina=0;
	TestFalse(TEXT("No stamina"),Empty.Prepare(Rules,true).IsEmpty());
	auto Full=Initial;
	Full.Attacker.Profile.ChangeItem(3,8*99);
	TestTrue(TEXT("Capacity checked before charging"),!Full.Prepare(Rules,true).IsEmpty() && Full.Attacker.Profile.Stamina==5);
	return true;
}
#endif
