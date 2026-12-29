#pragma once

#include "Server/Core/TownModule.h"
#include "Shared/World/TownClock.h"

DECLARE_MULTICAST_DELEGATE_OneParam(FTownMinuteEvent, FTownTime);
struct FTownCalendar : FTownModule
{
	using FTownModule::FTownModule;
	FTownClock Clock;
	FTownMinuteEvent OnTownMinute;
	FString ClockFile;
	int64 Checkpoint = -1;
	void Start();
	void SaveClock();
	void AdvanceClock(double WorldSeconds);
	FString RunClockCommand(const FString& Command);
};
