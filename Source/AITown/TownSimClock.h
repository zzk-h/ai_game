#pragma once

#include "CoreMinimal.h"

/**
 * Server-authoritative fixed-step simulation clock.
 *
 * This is plain C++ on purpose: no UObject, Actor, ticking engine dependency.
 * The owning server runtime feeds it monotonic real-time deltas; the clock
 * decides how many complete fixed steps are due. Clients never run this.
 */
struct FTownSimClockConfig
{
	int32 SimulationHz = 20;
	int32 GameSecondsPerTick = 3;
	int64 StartGameSeconds = 28800; // Day 1 08:00:00
	int64 MaxFrameDeltaNs = 250000000LL; // 250 ms in one frame
	int32 MaxCatchUpTicksPerFrame = 5;
};

struct FTownClockFrame
{
	int32 TicksToRun = 0;
	bool bHit = false;
	bool bOverrun = false;
	int64 DroppedRealNs = 0;
};

class FTownSimClock
{
public:
	static constexpr int64 NanosecondsPerSecond = 1000000000LL;

	FTownSimClock()
	{
		Configure(FTownSimClockConfig());
		Reset(1);
	}

	void Configure(const FTownSimClockConfig& InConfig)
	{
		Config = InConfig;
		Config.SimulationHz = FMath::Max(1, Config.SimulationHz);
		Config.GameSecondsPerTick = FMath::Max(0, Config.GameSecondsPerTick);
		Config.MaxFrameDeltaNs = FMath::Max<int64>(0, Config.MaxFrameDeltaNs);
		Config.MaxCatchUpTicksPerFrame = FMath::Max(1, Config.MaxCatchUpTicksPerFrame);
		FixedStepNs = FMath::Max<int64>(1, NanosecondsPerSecond / static_cast<int64>(Config.SimulationHz));
		Reset(CurrentEpoch);
	}

	void Reset(int64 InEpoch)
	{
		CurrentEpoch = InEpoch;
		AccumulatorNs = 0;
		ServerTick = 0;
		TotalGameSeconds = Config.StartGameSeconds;
		HitchFrames = 0;
		OverrunFrames = 0;
		DroppedRealNs = 0;
	}

	/**
	 * Add real elapsed nanoseconds and return how many whole fixed steps are due.
	 * Excess whole steps beyond MaxCatchUpTicksPerFrame are dropped and counted,
	 * never queued as unbounded debt.
	 */
	FTownClockFrame AccumulateFrame(int64 RawDeltaNs)
	{
		FTownClockFrame Out;
		if (RawDeltaNs < 0)
		{
			RawDeltaNs = 0;
		}

		int64 ClampedNs = RawDeltaNs;
		if (ClampedNs > Config.MaxFrameDeltaNs)
		{
			Out.bHit = true;
			const int64 HitDropped = ClampedNs - Config.MaxFrameDeltaNs;
			++HitchFrames;
			DroppedRealNs += HitDropped;
			Out.DroppedRealNs += HitDropped;
			ClampedNs = Config.MaxFrameDeltaNs;
		}

		AccumulatorNs += ClampedNs;
		const int64 ReadyTicks = AccumulatorNs / FixedStepNs;
		const int32 RunTicks = static_cast<int32>(FMath::Min<int64>(ReadyTicks, Config.MaxCatchUpTicksPerFrame));
		AccumulatorNs -= static_cast<int64>(RunTicks) * FixedStepNs;

		const int64 UnservedTicks = ReadyTicks - static_cast<int64>(RunTicks);
		if (UnservedTicks > 0)
		{
			const int64 OverrunNs = UnservedTicks * FixedStepNs;
			AccumulatorNs -= OverrunNs;
			DroppedRealNs += OverrunNs;
			Out.DroppedRealNs += OverrunNs;
			Out.bOverrun = true;
			++OverrunFrames;
		}

		AccumulatorNs = FMath::Max<int64>(0, AccumulatorNs);
		Out.TicksToRun = RunTicks;
		return Out;
	}

	/** Call exactly TicksToRun times for each accepted frame. */
	void AdvanceOneTick()
	{
		++ServerTick;
		// The first version has no pause/dilation; integer arithmetic avoids drift.
		TotalGameSeconds = Config.StartGameSeconds + ServerTick * static_cast<int64>(Config.GameSecondsPerTick);
	}

	int64 GetServerTick() const { return ServerTick; }
	int64 GetTotalGameSeconds() const { return TotalGameSeconds; }
	int64 GetEpoch() const { return CurrentEpoch; }
	int32 GetSimulationHz() const { return Config.SimulationHz; }
	int32 GetGameSecondsPerTick() const { return Config.GameSecondsPerTick; }
	int64 GetStartGameSeconds() const { return Config.StartGameSeconds; }
	int64 GetFixedStepNs() const { return FixedStepNs; }
	int64 GetAccumulatorNs() const { return AccumulatorNs; }
	int64 GetHitchFrames() const { return HitchFrames; }
	int64 GetOverrunFrames() const { return OverrunFrames; }
	int64 GetDroppedRealNs() const { return DroppedRealNs; }
	const FTownSimClockConfig& GetConfig() const { return Config; }

private:
	FTownSimClockConfig Config;
	int64 FixedStepNs = 50000000LL;
	int64 CurrentEpoch = 1;
	int64 AccumulatorNs = 0;
	int64 ServerTick = 0;
	int64 TotalGameSeconds = 28800;
	int64 HitchFrames = 0;
	int64 OverrunFrames = 0;
	int64 DroppedRealNs = 0;
};
