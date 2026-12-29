#include "Server/Core/TownGameModeBase.h"
#include "Server/Core/TownServer.h"
#include "Shared/Network/TownPlayerController.h"
#include "Shared/Character/TownPlayerPawn.h"
#include "Shared/Network/TownGameState.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/PlayerState.h"

ATownGameModeBase::ATownGameModeBase()
{
	DefaultPawnClass = ATownPlayerPawn::StaticClass();
	GameStateClass = ATownGameState::StaticClass();
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	PlayerControllerClass = ATownPlayerController::StaticClass();
	HUDClass = ATownHUD::StaticClass();
}

void ATownGameModeBase::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);

	Runtime = MakeShared<FTownServerRuntime, ESPMode::ThreadSafe>(*this);
	Runtime->Init();
	UWorld* World = GetWorld();
	// v3 has no authored PlayerStart. Keep the fallback on the road in front of the shop.
	if (!TActorIterator<APlayerStart>(World))
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		World->SpawnActor<APlayerStart>(FVector(120, 208, 33), FRotator(0, 54, 0), Params);
		World->SpawnActor<APlayerStart>(FVector(170, 246, 33), FRotator(0, 54, 0), Params);
	}
	UE_LOG(LogTemp, Display, TEXT("[Town] InitGame mode=%s map=%s worldId=%u"), *ToString(GetNetMode()), *MapName,
	       World->GetUniqueID());
}

void ATownGameModeBase::StartPlay()
{
	Runtime->Calendar.Start();
	Super::StartPlay();
	Runtime->Start();
}

void ATownGameModeBase::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (Runtime)
		Runtime->Tick();
}

void ATownGameModeBase::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Runtime)
		Runtime->Stop();
	Runtime.Reset();
	Super::EndPlay(Reason);
}

void ATownGameModeBase::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);
	if (auto* PC = Cast<ATownPlayerController>(NewPlayer))
		Runtime->Sessions.Attach(PC);
	UE_LOG(LogTemp, Display,
	       TEXT("[Town] PostLogin worldId=%u time=%.2f state=%s pc=%s local=%d playerState=%s pawn=%s"),
	       GetWorld()->GetUniqueID(), GetWorld()->GetTimeSeconds(), *GetNameSafe(GameState), *GetNameSafe(NewPlayer),
	       NewPlayer->IsLocalController(), *GetNameSafe(NewPlayer->GetPlayerState<APlayerState>()),
	       *GetNameSafe(NewPlayer->GetPawn()));
}

void ATownGameModeBase::Logout(AController* Exiting)
{
	if (Runtime)
		if (auto* PC = Cast<ATownPlayerController>(Exiting))
			Runtime->Sessions.Detach(PC);
	Super::Logout(Exiting);
}

bool ATownGameModeBase::PlayerCanRestart_Implementation(APlayerController* PC)
{
	return Runtime && Runtime->Sessions.Bound(Cast<ATownPlayerController>(PC)) &&
	       Super::PlayerCanRestart_Implementation(PC);
}

bool ATownGameModeBase::SpawnPlayer(ATownPlayerController* PC)
{
	if (!Runtime || !Runtime->Sessions.Bound(PC))
		return false;
	for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
	{
		bool Busy = false;
		for (auto* Pawn : Runtime->Characters.OnlinePlayers())
			if (FVector::DistSquared2D(Pawn->GetActorLocation(), It->GetActorLocation()) < 36 * 36)
			{
				Busy = true;
				break;
			}
		if (!Busy)
		{
			RestartPlayerAtPlayerStart(PC, *It);
			return PC->GetPawn() != nullptr;
		}
	}
	return false;
}
