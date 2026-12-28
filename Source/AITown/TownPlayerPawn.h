#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "TownProfile.h"
#include "TownPlayerPawn.generated.h"

class UAnimSequence;
class USkeletalMesh;

UCLASS(Abstract)
class AITOWN_API ATownCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	ATownCharacter();
    const FString& Id() const { return CharacterId; }
    int64 Instance() const { return PublicId; }
    int64 Version() const {return Revision;}
    const FString& DisplayName() const {return Nickname;}
    const FTownProfile& Stats() const {return Profile;}
    FTownResident Snapshot() const {return {Nickname,Revision,Profile};}
    bool IsDead() const {return Profile.Dead();}
    bool CanStartAction() const {return !CharacterId.IsEmpty() && !IsDead() && WorkEnd<=0 && !bFighting;}
    bool CanMove() const {return CanStartAction() && !bStationary;}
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
	friend struct FTownCharacterManager;
    friend struct FTownCombat;
    int32 ForceRaid=-1;
    double NextRaid=0;
    friend struct FTownCommitter;
    friend struct FTownSurvival;
    friend struct FTownNpcManager;
    // Authority only. Controller.Profile is a projection, never the gameplay source.
    FTownProfile Profile;
    FString CharacterId;
    FString Nickname;
    int64 Revision=0;
    UPROPERTY(Replicated)
    int64 PublicId=0;
    bool bStationary=false;
    bool bFighting=false;
    bool TickFight();
	int32 FightClip=INDEX_NONE;
	UPROPERTY()
	TArray<TObjectPtr<UAnimSequence>> FightClips;
	UPROPERTY(ReplicatedUsing=UpdateClip)
	double WorkEnd = 0;
	UPROPERTY(ReplicatedUsing=UpdateClip)
	bool bFishing = false;
	UPROPERTY()
	TObjectPtr<UAnimSequence> CastNet;
	UFUNCTION()
	void UpdateClip();
	UPROPERTY()
	TObjectPtr<UAnimSequence> Sow;
	UFUNCTION()
	void ApplyLook();

	UPROPERTY(ReplicatedUsing=ApplyLook)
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

UCLASS()
class AITOWN_API ATownPlayerPawn : public ATownCharacter
{
    GENERATED_BODY()
public:
    ATownPlayerPawn();
	virtual void BecomeViewTarget(APlayerController* PC) override;
};

UCLASS()
class AITOWN_API ATownNpcPawn : public ATownCharacter
{
    GENERATED_BODY()
public:
    int64 SafeUntil=0;
    ATownNpcPawn() { AutoPossessAI = EAutoPossessAI::Disabled; AIControllerClass = nullptr; }
};
