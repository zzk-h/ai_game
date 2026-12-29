#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "Shared/World/TownClock.h"
#include "Shared/World/TownFarm.h"
#include "Shared/Rules/TownRobbery.h"
#include "TownGameState.generated.h"

UCLASS()
class AITOWN_API ATownGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	FTownTime GetTownTime() const { return FTownTime{TotalMinutes}; }
	int32 GetClockSpeed() const { return ClockSpeed; }
	const FTownDuel& Duel() const { return Encounter; }
	virtual void BeginPlay() override;
	const TArray<FTownPlot>& GetPlots() const { return Plots; }
	const TArray<FTownBed>& GetBeds() const { return Beds; }
	int32 NearestBed(FVector Location, int64 ResidentId) const;
	const class ATownCharacter* Worker(int32 Index) const;
	bool InReach(int32 Index, FVector Location) const;

private:
	friend struct FTownCalendar;
    friend struct FTownPublisher;
    friend struct FTownCombat;
    friend struct FTownProduction;
    friend struct FTownNpcManager;
	UPROPERTY(Replicated)
	FTownDuel Encounter;
	double InteractionDistanceSquared(int32 Index, FVector Location) const;
	TArray<FTownBed> Beds;
	UPROPERTY(ReplicatedUsing=OnRep_Plots)
	TArray<FTownPlot> Plots;
	UFUNCTION()
	void OnRep_Plots();
	void SetPlot(int32 Index, const FTownPlot& Value);
	void PublishTime(FTownTime Time, int32 Speed);

	UPROPERTY(Replicated)
	int32 ClockSpeed = 1;

	UPROPERTY(ReplicatedUsing=OnRep_TotalMinutes)
	int64 TotalMinutes = -1;

	UFUNCTION()
	void OnRep_TotalMinutes(int64 PreviousMinutes);
};
