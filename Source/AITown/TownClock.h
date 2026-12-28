#pragma once

#include "CoreMinimal.h"

// Minute zero is midnight at the beginning of day one.
struct FTownTime
{
	static constexpr int64 MinutesPerDay = 24 * 60;
	int64 TotalMinutes = -1;

	bool IsReady() const { return TotalMinutes >= 0; }
	int64 Day() const { return TotalMinutes / MinutesPerDay + 1; }
	int32 Hour() const { return static_cast<int32>(TotalMinutes / 60 % 24); }
	int32 Minute() const { return static_cast<int32>(TotalMinutes % 60); }
	bool IsMidnight() const { return TotalMinutes % MinutesPerDay == 0; }
};

class FTownClock
{
public:
	void Start(double WorldSeconds, int64 InitialMinute = 8 * 60)
	{
		EpochSeconds = WorldSeconds;
		StartMinute = InitialMinute;
		Current.TotalMinutes = InitialMinute;
		Fraction = 0;
	}

	FTownTime Now() const { return Current; }
	int32 Speed() const { return Rate; }

	// Call after advancing to WorldSeconds so the old rate is accounted for.
	void SetSpeed(double WorldSeconds, int32 NewRate)
	{
		Fraction = FMath::Max(0.0, TargetAt(WorldSeconds) - Current.TotalMinutes);
		EpochSeconds = WorldSeconds;
		StartMinute = Current.TotalMinutes;
		Rate = NewRate;
	}

	// Anchor to the world timeline. A late frame must not skip a scheduled minute.
	void AdvanceTo(double WorldSeconds, TFunctionRef<void(FTownTime)> OnMinute)
	{
		if (!Current.IsReady()) return;
		const int64 Target = FMath::FloorToInt64(TargetAt(WorldSeconds));
		while (Current.TotalMinutes < Target)
		{
			++Current.TotalMinutes;
			OnMinute(Current);
		}
	}

private:
	double TargetAt(double WorldSeconds) const
	{
		return StartMinute + Fraction + (WorldSeconds - EpochSeconds) * Rate / SecondsPerMinute;
	}
	int32 Rate = 1;
	double Fraction = 0;
	static constexpr double SecondsPerMinute = 1.0;
	double EpochSeconds = 0.0;
	int64 StartMinute = 0;
	FTownTime Current;
};
