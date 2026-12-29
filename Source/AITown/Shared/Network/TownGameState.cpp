#include "Shared/Network/TownGameState.h"
#include "Net/UnrealNetwork.h"

void ATownGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATownGameState, TotalMinutes);
	DOREPLIFETIME(ATownGameState, ClockSpeed);
	DOREPLIFETIME(ATownGameState, Plots);
	DOREPLIFETIME(ATownGameState, Encounter);
}

void ATownGameState::PublishTime(FTownTime Time, int32 Speed)
{
	check(HasAuthority());
	TotalMinutes = Time.TotalMinutes;
	ClockSpeed = Speed;
	ForceNetUpdate();
}

void ATownGameState::OnRep_TotalMinutes(int64 PreviousMinutes)
{
	const FTownTime Time = GetTownTime();
	if (PreviousMinutes < 0 || FTownTime{PreviousMinutes}.Day() != Time.Day())
	{
		UE_LOG(LogTemp, Display, TEXT("[TownClock] Client day=%lld %02d:%02d total=%lld previous=%lld"),
			Time.Day(), Time.Hour(), Time.Minute(), TotalMinutes, PreviousMinutes);
	}
}
