#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "TownEconomyTypes.h"
#include "TownPlayerPawn.generated.h"

class UAnimSequence;
class USkeletalMesh;

UCLASS()
class AITOWN_API ATownPlayerPawn : public ACharacter
{
	GENERATED_BODY()

public:
	ATownPlayerPawn();
	virtual void BecomeViewTarget(APlayerController* PC) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
	void AuthoritySetWorkState(ETownPlayerWorkState NewState);
	ETownPlayerWorkState GetWorkState() const { return WorkState; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UFUNCTION()
	void ApplyLook();
	UFUNCTION()
	void OnRep_WorkState();

	UPROPERTY(ReplicatedUsing=ApplyLook)
	bool bCape = false;

	bool bWalking = false;
	bool bWorkPoseActive = false;
	float WorkAnimTime = 0.0f;
	UPROPERTY(ReplicatedUsing=OnRep_WorkState)
	ETownPlayerWorkState WorkState = ETownPlayerWorkState::Idle;
	UPROPERTY()
	TObjectPtr<USkeletalMesh> Farmer;
	UPROPERTY()
	TObjectPtr<USkeletalMesh> Traveler;
	UPROPERTY()
	TObjectPtr<UAnimSequence> Walk;

	UPROPERTY()
	TObjectPtr<UAnimSequence> Idle;
};
