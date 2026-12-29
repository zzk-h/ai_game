#include "Server/Persistence/TownWriteFence.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownFenceTest, "AITown.Server.WriteFence",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)
bool FTownFenceTest::RunTest(const FString&)
{
	FTownWriteFence Fence;
	const auto Sale = Fence.Reserve({2,1});
	TestTrue(TEXT("owns both roles"),Fence.Owns(Sale,{1,2}));
	TestFalse(TEXT("no concurrent attack"),Fence.Reserve({3,2})!=0);
	TestFalse(TEXT("no partial claim"),Fence.Pending.Contains(3));
	TestFalse(TEXT("no duplicate target"),Fence.Reserve({3,3})!=0);
	TestFalse(TEXT("no overlapping single write"),Fence.Reserve({1})!=0);
	Fence.Release(Sale,{2,1});
	const auto Raid=Fence.Reserve({1,2});
	Fence.Release(Sale,{1,2});
	TestTrue(TEXT("late reply cannot release new operation"),Fence.Owns(Raid,{1,2}));
	Fence.Release(Raid,{1,2});
	TestTrue(TEXT("released"), Fence.Pending.IsEmpty());
	return true;
}
#endif
