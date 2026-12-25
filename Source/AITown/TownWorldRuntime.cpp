#include "TownWorldRuntime.h"
#include "TownGameState.h"
#include "TownNpcManager.h"
#include "TownEconomy.h"
#include "Engine/World.h"
#include "Engine/Engine.h"

int64 UTownWorldRuntime::ToMonotonicNanoseconds(double Seconds)
{
	return static_cast<int64>(Seconds * static_cast<double>(FTownSimClock::NanosecondsPerSecond) + 0.5);
}

void UTownWorldRuntime::Start(UWorld* InWorld)
{
	if (bStarted)
	{
		return;
	}
	check(InWorld);
	World = InWorld;

	FTownSimClockConfig ClockConfig;
	Clock.Configure(ClockConfig);
	const int64 Epoch = static_cast<int64>(FPlatformTime::Cycles64());
	Clock.Reset(Epoch);

	NpcManager = NewObject<UNpcManager>(this, TEXT("TownNpcManager"));
	NpcManager->Initialize(World, Clock.GetStartGameSeconds());
	Economy = NewObject<UTownEconomy>(this, TEXT("TownEconomy"));
	Economy->Initialize(World, Clock.GetStartGameSeconds());

	// The first engine Tick after StartPlay establishes the monotonic baseline.
	// Setup before that point is startup cost, not simulation time debt.
	LastWallSampleNs = 0;
	LastHeartbeatTick = -1;
	bStarted = true;

	PublishClockSnapshot();
	UE_LOG(LogTemp, Display,
		TEXT("[Town][Sim] event=RuntimeStart role=Server epoch=%lld tick=%lld totalGameSeconds=%lld hz=%d gameSecondsPerTick=%d fixedStepNs=%lld startGameSeconds=%lld roster=%d activeNpc=0"),
		Clock.GetEpoch(), Clock.GetServerTick(), Clock.GetTotalGameSeconds(), Clock.GetSimulationHz(),
		Clock.GetGameSecondsPerTick(), Clock.GetFixedStepNs(), Clock.GetStartGameSeconds(),
		NpcManager ? NpcManager->GetRosterSize() : 0);
}

void UTownWorldRuntime::AdvanceWallClock(double NowMonoSeconds)
{
	if (!bStarted)
	{
		return;
	}
	const int64 NowNs = ToMonotonicNanoseconds(NowMonoSeconds);
	if (LastWallSampleNs == 0)
	{
		LastWallSampleNs = NowNs;
		return;
	}
	const int64 RawDeltaNs = FMath::Max<int64>(0, NowNs - LastWallSampleNs);
	LastWallSampleNs = NowNs;

	const FTownClockFrame Frame = Clock.AccumulateFrame(RawDeltaNs);
	if (Frame.bHit)
	{
		UE_LOG(LogTemp, Warning, TEXT("[Town][Sim] event=CLOCK_HITCH tick=%lld rawNs=%lld droppedMs=%.3f hitchFrames=%lld"),
			Clock.GetServerTick(), RawDeltaNs, static_cast<double>(Frame.DroppedRealNs) / 1000000.0, Clock.GetHitchFrames());
	}
	if (Frame.bOverrun)
	{
		UE_LOG(LogTemp, Warning, TEXT("[Town][Sim] event=CLOCK_OVERRUN tick=%lld droppedMs=%.3f overrunFrames=%lld"),
			Clock.GetServerTick(), static_cast<double>(Frame.DroppedRealNs) / 1000000.0, Clock.GetOverrunFrames());
	}

	for (int32 Step = 0; Step < Frame.TicksToRun; ++Step)
	{
		StepOneSimulationTick();
	}
}

void UTownWorldRuntime::StepOneSimulationTick()
{
	// Fixed, documented order. Future systems must be added here explicitly,
	// not as independent per-actor timers that race the authoritative clock.
	Clock.AdvanceOneTick();
	const int64 ServerTick = Clock.GetServerTick();
	const int64 TotalGameSeconds = Clock.GetTotalGameSeconds();

	if (NpcManager)
	{
		NpcManager->TickSchedule(ServerTick, TotalGameSeconds, 1.0f / static_cast<float>(Clock.GetSimulationHz()));
	}
	if (Economy)
	{
		Economy->TickEconomy(ServerTick);
	}

	PublishClockSnapshot();

	if (ServerTick == 1 || ServerTick % 100 == 0)
	{
		UE_LOG(LogTemp, Display,
			TEXT("[Town][Sim] event=Heartbeat tick=%lld gameSeconds=%lld day=%lld secondOfDay=%lld activeNpc=%d hitchFrames=%lld overrunFrames=%lld accumulatorNs=%lld"),
			ServerTick, TotalGameSeconds, TotalGameSeconds / 86400 + 1, TotalGameSeconds % 86400,
			NpcManager ? NpcManager->GetActiveCount() : 0, Clock.GetHitchFrames(), Clock.GetOverrunFrames(), Clock.GetAccumulatorNs());
	}
}

void UTownWorldRuntime::PublishClockSnapshot()
{
	if (!World)
	{
		return;
	}
	ATownGameState* TownState = World->GetGameState<ATownGameState>();
	if (!TownState)
	{
		return;
	}
	FTownClockSnapshot Snapshot;
	Snapshot.ServerTick = Clock.GetServerTick();
	Snapshot.TotalGameSeconds = Clock.GetTotalGameSeconds();
	Snapshot.ClockEpoch = Clock.GetEpoch();
	Snapshot.SimulationHz = Clock.GetSimulationHz();
	Snapshot.GameSecondsPerTick = Clock.GetGameSecondsPerTick();
	Snapshot.StartGameSeconds = Clock.GetStartGameSeconds();
	Snapshot.ConfigRevision = 1;
	TownState->ServerPublishClockSnapshot(Snapshot);
}

void UTownWorldRuntime::Shutdown()
{
	if (!bStarted)
	{
		return;
	}
	if (NpcManager)
	{
		NpcManager->Shutdown();
		NpcManager = nullptr;
	}
	if (Economy)
	{
		Economy->Shutdown();
		Economy = nullptr;
	}
	World = nullptr;
	bStarted = false;
}

int32 UTownWorldRuntime::GetActiveNpcCount() const
{
	return NpcManager ? NpcManager->GetActiveCount() : 0;
}
