#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "TownNpcDefinition.h"
#include "TownNpcBase.generated.h"

class UTownNpcMovementComponent;

UENUM(BlueprintType)
enum class ETownNpcActivity : uint8
{
	AtHome,
	HeadingToWork,
	Working,
	HeadingHome,
	Blocked
};

/** Public read-only identity/appearance state replicated from the authoritative NPC actor. */
USTRUCT(BlueprintType)
struct FTownNpcReplicatedState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Town|Npc")
	FName NpcId;

	UPROPERTY(BlueprintReadOnly, Category = "Town|Npc")
	FString DisplayName;

	UPROPERTY(BlueprintReadOnly, Category = "Town|Npc")
	FName ArchetypeId;

	UPROPERTY(BlueprintReadOnly, Category = "Town|Npc")
	FName VisualKey;

	UPROPERTY(BlueprintReadOnly, Category = "Town|Npc")
	int32 HomeSlot = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Town|Npc")
	ETownNpcActivity Activity = ETownNpcActivity::AtHome;

	UPROPERTY(BlueprintReadOnly, Category = "Town|Npc")
	int32 StateRevision = 0;
};

enum class ETownNpcAuthorityLifecycle : uint8
{
	Uninitialized,
	Active,
	PendingDestroy
};

enum class ETownNpcDestroyReason : uint8
{
	None,
	ScheduleDeparture,
	WorldShutdown
};

/**
 * Server-authoritative, replicated NPC actor base.
 *
 * The global UNpcManager decides when to create/destroy NPCs. This base owns only
 * replicated identity/appearance and the client view lifecycle. It never ticks
 * gameplay decisions and exposes no client RPC that can spawn/destroy/set state.
 */
UCLASS(Abstract)
class AITOWN_API ANpcBase : public ACharacter
{
	GENERATED_BODY()

public:
	ANpcBase();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	const FTownNpcReplicatedState& GetReplicatedState() const { return State; }
	FName GetNpcId() const { return State.NpcId; }
	bool IsAuthoritativelyActive() const { return HasAuthority() && Lifecycle == ETownNpcAuthorityLifecycle::Active; }
	UTownNpcMovementComponent* GetLocomotion() const { return MovementComponent; }

	// Authority-only lifecycle methods. They are ordinary C++ methods, NOT RPCs.
	void AuthorityInitializeFromDefinition(const FTownNpcDefinition& Definition, const FTransform& SpawnTransform);
	void AuthorityMarkActive(int64 SpawnTick);
	void AuthoritySetActivity(ETownNpcActivity NewActivity, int64 ServerTick);
	void AuthorityBeginTeardown(ETownNpcDestroyReason Reason, int64 ServerTick);
	ETownNpcAuthorityLifecycle GetAuthorityLifecycle() const { return Lifecycle; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	UFUNCTION()
	void OnRep_ReplicatedState();

	/** Idempotent, read-only presentation refresh. Concrete visuals override this. */
	virtual void RefreshClientPresentation();
	virtual void OnAuthorityActivated(int64 SpawnTick) {}
	virtual void OnAuthorityTeardown(ETownNpcDestroyReason Reason, int64 ServerTick) {}

private:
	UPROPERTY(ReplicatedUsing = OnRep_ReplicatedState)
	FTownNpcReplicatedState State;

	UPROPERTY()
	TObjectPtr<UTownNpcMovementComponent> MovementComponent;

	ETownNpcAuthorityLifecycle Lifecycle = ETownNpcAuthorityLifecycle::Uninitialized;
	ETownNpcDestroyReason LastDestroyReason = ETownNpcDestroyReason::None;
	bool bClientViewBound = false;
	ETownNpcActivity LastObservedActivity = ETownNpcActivity::AtHome;
};
