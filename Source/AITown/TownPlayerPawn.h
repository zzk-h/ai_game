#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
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

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UFUNCTION()
	void ApplyLook();

	UPROPERTY(ReplicatedUsing=ApplyLook)
	bool bCape = false;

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
