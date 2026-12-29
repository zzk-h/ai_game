#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "TownGameModeBase.generated.h"

struct FTownServerRuntime;

UCLASS()
class AITOWN_API ATownGameModeBase : public AGameModeBase
{
	GENERATED_BODY()

public:
	ATownGameModeBase();
	virtual void StartPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    bool SpawnPlayer(class ATownPlayerController* PC);
    FTownServerRuntime* Server() const {return Runtime.Get();}
	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void PostLogin(APlayerController* NewPlayer) override;
	virtual void Logout(AController* Exiting) override;
	virtual bool PlayerCanRestart_Implementation(APlayerController* Player) override;

private:
    TSharedPtr<FTownServerRuntime, ESPMode::ThreadSafe> Runtime;
};
