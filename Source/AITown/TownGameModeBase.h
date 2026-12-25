#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "TownGameModeBase.generated.h"

UCLASS()
class AITOWN_API ATownGameModeBase : public AGameModeBase
{
	GENERATED_BODY()

public:
	ATownGameModeBase();
	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void StartPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void PostLogin(APlayerController* NewPlayer) override;
	virtual void Logout(AController* Exiting) override;
	virtual bool PlayerCanRestart_Implementation(APlayerController* Player) override;
	void EnterTown(class ATownPlayerController* PC, FString Name, const FString& Code, bool bRegister);
	class UTownEconomy* GetEconomy() const;

private:
	UPROPERTY()
	TObjectPtr<class UTownWorldRuntime> WorldRuntime;

	// Local playtest only. No durable accounts, credentials or session state.
	TMap<FString, FString> TestCodes;
	TMap<AController*, FString> Residents;
};
