#include "Shared/World/TownClock.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownClockTest, "AITown.Server.Clock",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FTownClockTest::RunTest(const FString& Parameters)
{
	FTownClock Clock;
	TestFalse(TEXT("Uninitialized time is unavailable"), Clock.Now().IsReady());
	Clock.Start(3.25);
	TestTrue(TEXT("First morning"), Clock.Now().Day() == 1 && Clock.Now().Hour() == 8 && Clock.Now().Minute() == 0);
	int64 Last = 480;
	int32 Midnights = 0;
	bool bOrdered = true;
	auto Step = [&](FTownTime Time)
	{
		bOrdered &= Time.TotalMinutes == ++Last;
		if (Time.IsMidnight()) ++Midnights;
	};
	Clock.AdvanceTo(4.24, Step);
	TestTrue(TEXT("No early minute"), Last == 480);
	Clock.AdvanceTo(3.25 + 959, Step);
	TestTrue(TEXT("Last minute of day one"), Clock.Now().Day() == 1 && Clock.Now().Hour() == 23 && Clock.Now().Minute() == 59);
	Clock.AdvanceTo(3.25 + 960, Step);
	TestTrue(TEXT("Midnight"), Clock.Now().Day() == 2 && Clock.Now().Hour() == 0 && Clock.Now().Minute() == 0 && Midnights == 1);
	Clock.AdvanceTo(3.25 + 960, Step);
	Clock.AdvanceTo(3.25 + 959, Step);
	TestTrue(TEXT("No duplicate or backward steps"), Last == 1440 && Clock.Now().TotalMinutes == Last && Midnights == 1);
	Clock.AdvanceTo(3.25 + 960 + 1440 + 268, Step);
	TestTrue(TEXT("Catch-up reaches day three 04:28"), Clock.Now().Day() == 3 && Clock.Now().Hour() == 4 && Clock.Now().Minute() == 28);
	TestTrue(TEXT("Every minute exactly once"), bOrdered && Last == 3148 && Midnights == 2);
	Clock.AdvanceTo(2671.75, Step);
	Clock.SetSpeed(2671.75, 0);
	Clock.AdvanceTo(2699, Step);
	TestTrue(TEXT("Paused"), Last == 3148);
	Clock.SetSpeed(2699, 5);
	Clock.AdvanceTo(2699.125, Step);
	TestTrue(TEXT("Resume keeps fractional progress"), Last == 3149);
	Clock.AdvanceTo(2700, Step);
	TestTrue(TEXT("Five minutes in one second"), Last == 3153 && bOrdered);
	return true;
}
#endif
