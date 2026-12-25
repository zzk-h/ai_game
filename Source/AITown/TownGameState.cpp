#include "TownGameState.h"
#include "Net/UnrealNetwork.h"

ATownGameState::ATownGameState()
{
	PrimaryActorTick.bCanEverTick = false;
	SetNetUpdateFrequency(20.0f);
	SetMinNetUpdateFrequency(10.0f);
}

void ATownGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATownGameState, ClockSnapshot);
}

void ATownGameState::ServerPublishClockSnapshot(const FTownClockSnapshot& InSnapshot)
{
	if (!HasAuthority())
	{
		return;
	}
	ClockSnapshot = InSnapshot;
	bHasClockSnapshot = true;
}

void ATownGameState::OnRep_ClockSnapshot()
{
	bHasClockSnapshot = true;
	LocalAnchorPlatformSeconds = FPlatformTime::Seconds();

	if (!HasAuthority())
	{
		const bool bNewEpoch = LastAnchorLogEpoch != ClockSnapshot.ClockEpoch;
		const bool bNewOrRewind = LastAnchorLogTick < 0 || ClockSnapshot.ServerTick < LastAnchorLogTick;
		const bool bPeriodic = ClockSnapshot.ServerTick - LastAnchorLogTick >= 100;
		if (bNewEpoch || bNewOrRewind || bPeriodic)
		{
			UE_LOG(LogTemp, Display,
				TEXT("[Town][Clock][Anchor] role=Client epoch=%lld tick=%lld gameSeconds=%lld hz=%d gameSecPerTick=%d recvMono=%.6f"),
				ClockSnapshot.ClockEpoch, ClockSnapshot.ServerTick, ClockSnapshot.TotalGameSeconds,
				ClockSnapshot.SimulationHz, ClockSnapshot.GameSecondsPerTick, LocalAnchorPlatformSeconds);
		}
		LastAnchorLogEpoch = ClockSnapshot.ClockEpoch;
		LastAnchorLogTick = ClockSnapshot.ServerTick;
	}
}

double ATownGameState::GetGameSecondsPerRealSecond() const
{
	return static_cast<double>(ClockSnapshot.SimulationHz) * static_cast<double>(ClockSnapshot.GameSecondsPerTick);
}

double ATownGameState::GetEstimatedGameSeconds() const
{
	if (!bHasClockSnapshot || ClockSnapshot.SimulationHz <= 0)
	{
		return -1.0;
	}
	if (HasAuthority())
	{
		return static_cast<double>(ClockSnapshot.TotalGameSeconds);
	}

	// Presentation only: bounded extrapolation from the last authoritative anchor.
	const double Elapsed = FMath::Clamp(
		FPlatformTime::Seconds() - LocalAnchorPlatformSeconds, 0.0, MaxExtrapolationSeconds);
	return static_cast<double>(ClockSnapshot.TotalGameSeconds) + Elapsed * GetGameSecondsPerRealSecond();
}

int64 ATownGameState::GetEstimatedServerTick() const
{
	if (!bHasClockSnapshot || ClockSnapshot.SimulationHz <= 0)
	{
		return -1;
	}
	if (HasAuthority())
	{
		return ClockSnapshot.ServerTick;
	}
	const double Elapsed = FMath::Clamp(
		FPlatformTime::Seconds() - LocalAnchorPlatformSeconds, 0.0, MaxExtrapolationSeconds);
	return ClockSnapshot.ServerTick + static_cast<int64>(FMath::FloorToDouble(Elapsed * ClockSnapshot.SimulationHz));
}
