#include "TownGameModeBase.h"
#include "Algo/AllOf.h"
#include "TownPlayerPawn.h"
#include "TownPlayerController.h"
#include "TownGameState.h"
#include "TownWorldRuntime.h"
#include "TownEconomy.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/PlayerState.h"

ATownGameModeBase::ATownGameModeBase()
{
	DefaultPawnClass = ATownPlayerPawn::StaticClass();
	PlayerControllerClass = ATownPlayerController::StaticClass();
	HUDClass = ATownHUD::StaticClass();
	GameStateClass = ATownGameState::StaticClass();
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
}

void ATownGameModeBase::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	UWorld* World = GetWorld();
	// v3 has no authored PlayerStart. Keep the fallback on the road in front of the shop.
	if (!TActorIterator<APlayerStart>(World))
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		World->SpawnActor<APlayerStart>(FVector(120, 208, 33), FRotator(0, 54, 0), Params);
		World->SpawnActor<APlayerStart>(FVector(170, 246, 33), FRotator(0, 54, 0), Params);
	}
	UE_LOG(LogTemp, Display, TEXT("[Town] InitGame mode=%s map=%s worldId=%u"),
		*ToString(GetNetMode()), *MapName, World->GetUniqueID());
}

void ATownGameModeBase::StartPlay()
{
	Super::StartPlay();
	if (HasAuthority() && !WorldRuntime)
	{
		WorldRuntime = NewObject<UTownWorldRuntime>(this, TEXT("TownWorldRuntime"));
		WorldRuntime->Start(GetWorld());
	}
}

void ATownGameModeBase::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// The runtime derives fixed steps from its own monotonic wall clock. The
	// engine delta is not the authority for simulation time.
	if (HasAuthority() && WorldRuntime)
	{
		WorldRuntime->AdvanceWallClock(FPlatformTime::Seconds());
	}
}

void ATownGameModeBase::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (WorldRuntime)
	{
		WorldRuntime->Shutdown();
		WorldRuntime = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}

void ATownGameModeBase::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);
	UE_LOG(LogTemp, Display, TEXT("[Town] PostLogin worldId=%u time=%.2f state=%s pc=%s local=%d playerState=%s pawn=%s"),
		GetWorld()->GetUniqueID(), GetWorld()->GetTimeSeconds(), *GetNameSafe(GameState),
		*GetNameSafe(NewPlayer), NewPlayer->IsLocalController(),
		*GetNameSafe(NewPlayer->GetPlayerState<APlayerState>()), *GetNameSafe(NewPlayer->GetPawn()));
}

void ATownGameModeBase::Logout(AController* Exiting)
{
	if (WorldRuntime && WorldRuntime->GetEconomy())
	{
		if (ATownPlayerController* TownPC = Cast<ATownPlayerController>(Exiting))
		{
			WorldRuntime->GetEconomy()->UnregisterPlayer(TownPC);
		}
	}
	Residents.Remove(Exiting);
	UE_LOG(LogTemp, Display, TEXT("[Town] Logout worldId=%u time=%.2f pc=%s"),
		GetWorld()->GetUniqueID(), GetWorld()->GetTimeSeconds(), *GetNameSafe(Exiting));
	Super::Logout(Exiting);
}

bool ATownGameModeBase::PlayerCanRestart_Implementation(APlayerController* Player)
{
	return Residents.Contains(Player) && Super::PlayerCanRestart_Implementation(Player);
}

UTownEconomy* ATownGameModeBase::GetEconomy() const
{
	return WorldRuntime ? WorldRuntime->GetEconomy() : nullptr;
}

void ATownGameModeBase::EnterTown(ATownPlayerController* PC, FString Name, const FString& Code, bool bRegister)
{
	if (Residents.Contains(PC)) return;
	Name.TrimStartAndEndInline();
	if (Name.Len() < 2 || Name.Len() > 12 || !Algo::AllOf(Name, [](TCHAR C) {
		return FChar::IsAlnum(C) || (C >= 0x4e00 && C <= 0x9fff) || C == '_';
	}))
	{
		PC->ClientEntryReply(TEXT("昵称需要 2–12 个汉字、字母、数字或下划线"), false);
		return;
	}
	if (Code.Len() != 4 || !Algo::AllOf(Code, [](TCHAR C) { return C >= '0' && C <= '9'; }))
	{
		PC->ClientEntryReply(TEXT("请输入 4 位数字测试码"), false);
		return;
	}
	const FString Key = Name.ToLower();
	const FString* SavedCode = TestCodes.Find(Key);
	if (bRegister)
	{
		if (SavedCode || TestCodes.Num() >= 128)
		{
			PC->ClientEntryReply(SavedCode ? TEXT("昵称已注册，请直接登录") : TEXT("本次测试名额已满"), false);
			return;
		}
		TestCodes.Add(Key, Code);
		UE_LOG(LogTemp, Display, TEXT("[Town] Registered pc=%s"), *PC->GetName());
		PC->ClientEntryReply(TEXT("注册成功，点击登录进入小镇"), true);
		return;
	}
	if (!SavedCode || *SavedCode != Code)
	{
		PC->ClientEntryReply(TEXT("昵称或测试码有误，首次进入请先注册"), false);
		return;
	}
	if (Residents.FindKey(Key))
	{
		PC->ClientEntryReply(TEXT("该居民已在小镇中"), false);
		return;
	}
	// Connections can cache the same StartSpot before either player logs in.
	// Players may pass each other on narrow roads, but should spawn apart.
	APlayerStart* FreeStart = nullptr;
	for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
	{
		bool bOccupied = false;
		for (const auto& Resident : Residents)
		{
			APawn* Pawn = Resident.Key->GetPawn();
			if (Pawn && FVector::DistSquared2D(Pawn->GetActorLocation(), It->GetActorLocation()) < 36*36)
			{
				bOccupied = true;
				break;
			}
		}
		if (!bOccupied) { FreeStart = *It; break; }
	}
	if (!FreeStart)
	{
		PC->ClientEntryReply(TEXT("入口有人，请稍后重试"), false);
		return;
	}
	Residents.Add(PC, Key);
	RestartPlayerAtPlayerStart(PC, FreeStart);
	if (!PC->GetPawn())
	{
		Residents.Remove(PC);
		PC->ClientEntryReply(TEXT("暂时无法进入，请重试"), false);
		return;
	}
	ChangeName(PC, Name, true);
	PC->InitTestVitals();
	if (WorldRuntime && WorldRuntime->GetEconomy())
	{
		WorldRuntime->GetEconomy()->RegisterPlayer(PC, Key);
	}
	UE_LOG(LogTemp, Display, TEXT("[Town] Enter pc=%s pawn=%s"), *PC->GetName(), *PC->GetPawn()->GetName());
}
