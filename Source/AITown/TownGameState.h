#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "TownEconomyTypes.h"
#include "TownGameState.generated.h"

class UDirectionalLightComponent;
class USkyLightComponent;

/**
 * Authoritative time snapshot replicated from the dedicated server.
 * All fields are integers so the clock can be verified without float drift.
 */
USTRUCT(BlueprintType)
struct FTownClockSnapshot
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Town|Clock")
	int64 ServerTick = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Town|Clock")
	int64 TotalGameSeconds = 28800;

	UPROPERTY(BlueprintReadOnly, Category = "Town|Clock")
	int64 ClockEpoch = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Town|Clock")
	int32 SimulationHz = 20;

	UPROPERTY(BlueprintReadOnly, Category = "Town|Clock")
	int32 GameSecondsPerTick = 3;

	UPROPERTY(BlueprintReadOnly, Category = "Town|Clock")
	int64 StartGameSeconds = 28800;

	UPROPERTY(BlueprintReadOnly, Category = "Town|Clock")
	int32 ConfigRevision = 1;
};

/**
 * Public, server-owned snapshot carrier. The server writes ClockSnapshot.
 * Clients never write it: they anchor local smooth extrapolation on receipt.
 * Authority for NPC lifecycle remains the server simulation tick only.
 */
UCLASS()
class AITOWN_API ATownGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	ATownGameState();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** Server only. Assigning the replicated property marks it dirty for connected clients. */
	void ServerPublishClockSnapshot(const FTownClockSnapshot& InSnapshot);
	void ServerPublishEconomySnapshot(const FTownEconomyWorldView& InView);
	const FTownEconomyWorldView& GetEconomyWorldView() const { return EconomyWorldView; }

	/** Raw last authoritative values received from server (server itself: latest published). */
	const FTownClockSnapshot& GetClockSnapshot() const { return ClockSnapshot; }
	bool HasClockSnapshot() const { return bHasClockSnapshot; }

	/**
	 * Local presentation estimate in total game seconds. On clients this uses
	 * the last replicated snapshot plus a short, bounded local extrapolation.
	 * It is NEVER sent to the server or used for NPC decisions.
	 * Returns -1 while no snapshot is available.
	 */
	double GetEstimatedGameSeconds() const;
	int64 GetEstimatedServerTick() const;
	double GetGameSecondsPerRealSecond() const;
	static constexpr double MaxExtrapolationSeconds = 0.5;

private:
	UFUNCTION()
	void OnRep_ClockSnapshot();
	UFUNCTION()
	void OnRep_EconomyWorldView();

	UPROPERTY(ReplicatedUsing = OnRep_ClockSnapshot)
	FTownClockSnapshot ClockSnapshot;
	UPROPERTY(ReplicatedUsing = OnRep_EconomyWorldView)
	FTownEconomyWorldView EconomyWorldView;

	bool bHasClockSnapshot = false;
	double LocalAnchorPlatformSeconds = 0.0;

	// Local logging only; never replicated and never used in the mapping.
	int64 LastAnchorLogTick = -1;
	int64 LastAnchorLogEpoch = -1;

	// Client-only visual atmosphere. These references and modifiers never leave
	// this process and are not part of the replicated clock or server state.
	void InitializeClientAtmosphere();
	void ApplyClientAtmosphere();
	TWeakObjectPtr<UDirectionalLightComponent> SunLight;
	TWeakObjectPtr<USkyLightComponent> SkyLight;
	FRotator BaseSunRotation = FRotator::ZeroRotator;
	float PreviewAtmosphereHour = -1.0f;
	bool bAtmosphereReady = false;
	bool bAtmosphereInitLogged = false;
};
