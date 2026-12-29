#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Shared/Data/TownProfile.h"
#include "Shared/Movement/TownPathFollower.h"
#include "TownCharacter.generated.h"

class UAnimSequence;
class USkeletalMesh;

UCLASS(Abstract)
class AITOWN_API ATownCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	ATownCharacter();
	int64 Id() const { return CharacterId; }
	int64 Instance() const { return PublicId; }
	int64 Version() const { return Revision; }
	const FString& DisplayName() const { return Nickname; }
	const FTownProfile& Stats() const { return Profile; }
	FTownResident Snapshot() const { return {Nickname, Revision, Profile, CharacterId, SafeUntil, GetActorLocation(), GetActorRotation().Yaw, bNPC}; }
	int32 GetEffectivePower() const;
	int32 GetEffectiveSkill() const;
	uint8 HungerLevel() const { return PublicHunger; }
	bool IsDead() const { return Profile.Dead(); }
	bool CanStartAction() const { return CharacterId != 0 && !IsDead() && WorkEnd <= 0 && !bFighting; }
	bool CanMove() const { return CanStartAction(); }
	FTownPathFollower Path;
	int64 SafeUntil = 0;
	void SetFighting(bool Value);
	void RefreshMovement();
	void SetProfessionLook(uint8 Profession);
	void SetWork(double Until, FVector Target, bool bCast = false);
	double GetWorkEnd() const { return WorkEnd; }
	uint8 GetLookIndex() const { return LookIndex; }

	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	int32 ForceRaid = -1;
	double NextRaid = 0;

	friend struct FTownCharacterManager;
	friend struct FTownCombat;
	friend struct FTownCommitter;
	friend struct FTownSurvival;
	friend struct FTownNpcManager;

	// Authority only. Controller.Profile is a projection, never the gameplay source.
	FTownProfile Profile;
	int64 CharacterId = 0;
	bool bNPC = false;
	UPROPERTY(Replicated)
	uint8 PublicHunger = 0;
	FString Nickname;
	int64 Revision = 0;
	UPROPERTY(Replicated)
	int64 PublicId = 0;
	bool bFighting = false;
	bool TickFight();
	int32 FightClip = INDEX_NONE;
	UPROPERTY()
	TArray<TObjectPtr<UAnimSequence>> FightClips;
	UPROPERTY(ReplicatedUsing = UpdateClip)
	double WorkEnd = 0;
	UPROPERTY(ReplicatedUsing = UpdateClip)
	bool bFishing = false;
	UPROPERTY()
	TObjectPtr<UAnimSequence> CastNet;
	UFUNCTION()
	void UpdateClip();
	UPROPERTY()
	TObjectPtr<UAnimSequence> Sow;
	UFUNCTION()
	void ApplyLook();

	UPROPERTY(ReplicatedUsing = ApplyLook)
	uint8 LookIndex = 0;

	// Public appearance only. The rest of the account stays on the owning controller.
	UPROPERTY()
	TArray<TObjectPtr<USkeletalMesh>> ResidentMeshes;
	UPROPERTY()
	TArray<TObjectPtr<USkeletalMesh>> WorkMeshes;

	friend struct FTownEntryTest;

	bool bWalking = false;
	UPROPERTY()
	TObjectPtr<USkeletalMesh> Farmer;
	UPROPERTY()
	TObjectPtr<USkeletalMesh> Traveler;
	UPROPERTY()
	TObjectPtr<UAnimSequence> Walk;

	UPROPERTY()
	TObjectPtr<UAnimSequence> Idle;
};
