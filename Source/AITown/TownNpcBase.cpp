#include "TownNpcBase.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Net/UnrealNetwork.h"

ANpcBase::ANpcBase()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	bAlwaysRelevant = true;
	bNetLoadOnClient = true;
	AutoPossessAI = EAutoPossessAI::Disabled;
	AIControllerClass = nullptr;
	SetCanBeDamaged(false);
	SetReplicateMovement(false);

	GetCapsuleComponent()->InitCapsuleSize(12.0f, 29.0f);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	GetCharacterMovement()->SetMovementMode(MOVE_None);
}

void ANpcBase::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ANpcBase, State);
}

void ANpcBase::AuthorityInitializeFromDefinition(const FTownNpcDefinition& Definition, const FTransform& SpawnTransform)
{
	check(HasAuthority());
	checkf(Lifecycle == ETownNpcAuthorityLifecycle::Uninitialized, TEXT("NPC %s initialized twice"), *Definition.NpcId.ToString());
	check(!Definition.NpcId.IsNone());

	State.NpcId = Definition.NpcId;
	State.ArchetypeId = Definition.ArchetypeId;
	State.VisualKey = Definition.VisualKey;
	State.HomeSlot = Definition.HomeSlot;
	State.StateRevision = 1;
	Lifecycle = ETownNpcAuthorityLifecycle::Active;

	SetActorTransform(SpawnTransform, false, nullptr, ETeleportType::TeleportPhysics);
	UE_LOG(LogTemp, Display,
		TEXT("[Town][Npc][Authority] event=Initialized id=%s actor=%s archetype=%s visual=%s slot=%d pos=%s"),
		*State.NpcId.ToString(), *GetName(), *State.ArchetypeId.ToString(), *State.VisualKey.ToString(),
		State.HomeSlot, *SpawnTransform.GetLocation().ToString());
}

void ANpcBase::AuthorityMarkActive(int64 SpawnTick)
{
	check(HasAuthority());
	check(Lifecycle == ETownNpcAuthorityLifecycle::Active);
	OnAuthorityActivated(SpawnTick);
}

void ANpcBase::AuthorityBeginTeardown(ETownNpcDestroyReason Reason, int64 ServerTick)
{
	check(HasAuthority());
	if (Lifecycle != ETownNpcAuthorityLifecycle::Active)
	{
		UE_LOG(LogTemp, Warning, TEXT("[Town][Npc][Authority] event=IgnoredTeardown id=%s actor=%s tick=%lld reason=NotActive"),
			*State.NpcId.ToString(), *GetName(), ServerTick);
		return;
	}
	Lifecycle = ETownNpcAuthorityLifecycle::PendingDestroy;
	LastDestroyReason = Reason;
	OnAuthorityTeardown(Reason, ServerTick);
	UE_LOG(LogTemp, Display, TEXT("[Town][Npc][Authority] event=TeardownPrepared id=%s actor=%s tick=%lld reason=%d"),
		*State.NpcId.ToString(), *GetName(), ServerTick, static_cast<int32>(Reason));
}

void ANpcBase::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority())
	{
		UE_LOG(LogTemp, Display, TEXT("[Town][Npc][Authority] event=Begun id=%s actor=%s authority=1"),
			*State.NpcId.ToString(), *GetName());
	}
	else
	{
		RefreshClientPresentation();
	}
}

void ANpcBase::OnRep_ReplicatedState()
{
	if (HasAuthority())
	{
		return;
	}
	if (!State.NpcId.IsNone())
	{
		if (!bClientViewBound)
		{
			bClientViewBound = true;
			UE_LOG(LogTemp, Display,
				TEXT("[Town][Npc][View] event=BOUND id=%s actor=%s archetype=%s visual=%s slot=%d localMono=%.6f"),
				*State.NpcId.ToString(), *GetName(), *State.ArchetypeId.ToString(), *State.VisualKey.ToString(),
				State.HomeSlot, FPlatformTime::Seconds());
		}
		RefreshClientPresentation();
	}
}

void ANpcBase::EndPlay(const EEndPlayReason::Type Reason)
{
	if (!HasAuthority() && bClientViewBound)
	{
		UE_LOG(LogTemp, Display,
			TEXT("[Town][Npc][View] event=UNBOUND id=%s actor=%s reason=%s localMono=%.6f"),
			*State.NpcId.ToString(), *GetName(), *UEnum::GetValueAsString(Reason), FPlatformTime::Seconds());
		bClientViewBound = false;
	}
	Super::EndPlay(Reason);
}

void ANpcBase::RefreshClientPresentation()
{
	// Base has no visual recipe. A concrete subclass maps VisualKey -> mesh/UI.
}
